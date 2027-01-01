/*
tf_bot_hostage_run.cpp - Tactical Force P15cm.6: the hostage rescue round of one bot (CTfBot members; design H37, H38, H44)
The decision is the pure tf_bot::DecideHostageTask (Special Force) and the team's guard split (tf_bot_team, Rebel); this file turns them into tasks and runs them: walk to a hostage group,
call a hostage (the same Use press, the same 15 m / 2 m rules and rolls as a human: nothing here reads a hostage's characteristic, its roll or whom it refuses), lead the followers to the
nearest rescue zone on the hostage's links (H44: tf_hostage_rules::kAbilityHostage and tf_hostage_server::HostageLinkCost, never a ladder or a jump the hostage cannot take), walk when the
followers lag, go back for a hostage that fled, and hold near a hostage group (a Rebel guard). A fight always wins over the hostage task (the task stack: FightEnemy 85 over MoveToPosition 30).
Bots are multiplayer only.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "gamerules.h"
#include "gamerules/tf_mode.h"
#include "weapons/tf_melee.h"
#include "npc/tf_npc_melee.h"
#include "npc/npc_hostage.h"
#include "tf_hostage_server.h"
#include "tf_hostage_rules.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_nav.h"
#include "bot/tf_bot_steer.h"
#include "bot/tf_bot_team.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_hostage.h"
#include "bot/tf_bot_perception.h"
#include "bot/tf_bot_escort_routes.h"
#include "bot/tf_bot_hostage_intel.h"
#include "bot/tf_bot_escort.h"
#include "bot/tf_bot_flank_run.h"
#include "tf_ghost_server.h"
#include "bot/tf_bot_mission.h"
#include "bot/tf_bot_map.h"
#include "bot/tf_bot_combat.h"
#include "bot/tf_bot_steer.h"
#include "weapons/tf_weapon_registry.h"
#include "nav/tf_nav_world.h"
#include "weapons/tf_speed.h"
#include <math.h>
#include <string.h>

using namespace tf_bot;
using tf_nav::Path;
using tf_nav::SearchResult;

namespace
{
constexpr float kRad2Deg = 180.0f / 3.14159265f;
constexpr float kAimToleranceDeg = 7.0f;		// the view is on the hostage when it is within this angle of its chest
constexpr float kZoneSpotShare = 0.45f, kZoneSpotMax = 72.0f;	// the waiting spot of a leader: this share of the zone's half width from its middle, at most this many u, at an angle of his slot
constexpr float kApproachStretchMax = 8.0f;		// P15cm.7d (H51): the last stretch off the graph, from the approach node into the zone, takes at most this long
constexpr float kZoneStandDist = 28.0f;			// the leader walks on to within this of the zone's middle before he waits (a hostage behind him must be inside the box too)
constexpr float kCallBackoff = 3.0f;			// after a call that did not hold (the hostage cowers in a gunfight) the next one waits this long
constexpr float kZoneRetarget = 4.0f;
constexpr float kZoneSwitchSlack = 150.0f;		// P15cm.7d: and by this much path cost
constexpr float kZoneSwitchFactor = 0.8f;		// another zone replaces the current one only when its path is shorter than this share of the current zone's			// the lead zone is chosen again at most this often
constexpr float kGotoGiveUpS = 25.0f;			// no progress toward a hostage for this long: it is unreachable for this bot (retried after kUnreachableForgetS)
constexpr float kUnreachableForgetS = 20.0f;
constexpr float kCoverDist = 6.0f * 39.37f;		// P15cm.7: a covering bot stays within this of its leader

Vector Feet( CBasePlayer *pl ) { return pl->pev->origin + Vector( 0, 0, pl->pev->mins.z ); }

CNpcHostage *HostageByIndex( int idx )
{
	if( idx <= 0 )
		return nullptr;
	edict_t *e = INDEXENT( idx );
	if( FNullEnt( e ) || e->free )
		return nullptr;
	CBaseEntity *b = CBaseEntity::Instance( e );
	CNpcHostage *h = b ? dynamic_cast<CNpcHostage *>( b ) : nullptr;
	if( !h || h->pev->deadflag != DEAD_NO || h->Rescued() || h->Dying() || ( h->pev->flags & FL_KILLME ))
		return nullptr;
	return h;
}

Vector HostageFeet( const CNpcHostage *h ) { return h->pev->origin + Vector( 0, 0, h->pev->mins.z ); }

// the walked length of a path in u (the nodes' floor points between the two ends); the path COST the search returns is not metres (penalties, heat), the collect ring is measured in metres
float PathLengthU( const Path &p, const Vector &from, const Vector &to )
{
	float len = 0.0f;
	Vector prev = from;
	for( int i = 0; i < p.count; i++ )
	{
		const Vector f = tf_nav_world::ToVector( tf_nav_world::Graph().At( p.nodes[i] ).floor );
		len += ( f - prev ).Length();
		prev = f;
	}
	return len + ( to - prev ).Length();
}

int ClassOf( CBasePlayerItem *it )
{
	if( !it )
		return -1;
	const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindById( it->iWeaponID());
	return we ? (int)we->weaponClass : -1;
}
}

// the plan mode: the hostage's abilities and links while the bot leads hostages (H44), the player's otherwise
void CTfBot::SetPlanMode( bool hostage )
{
	if( hostage == m_planHostage )
		return;
	m_planHostage = hostage;
	m_planMask = hostage ? tf_hostage_rules::kAbilityHostage : tf_nav::kAbilityPlayerLike;
	m_planCost = hostage ? tf_hostage_server::HostageLinkCost() : nullptr;
	m_follower.Clear();
	m_goalNode = -1;
	ALERT( at_aiconsole, "TFBOTH plan-mode slot=%d hostage=%d mask=0x%x\n", m_index, hostage ? 1 : 0, (unsigned)m_planMask );
}


// ---- the 10 Hz decision ----
void CTfBot::HostageMissionStep( CBasePlayer *pl, float now, const MissionFacts &f )
{
	m_hostageActive = true;
	if( f.round != m_round )
	{
		// a new round: what the bot knew, who followed it and whom it gave up on dies with the round
		m_round = f.round;
		ClearKnowledge();
		ClearRerouteRound();
		RemoveMissionTasks();
		m_role = Role::None;
		m_wantC4 = false;
		m_campNode = -1;
		m_follower.Clear();
		m_goalNode = -1;
		m_mine.Clear();
		m_refusedBy.Clear();
		m_unreachable.Clear();
		memset( m_hostagePath, 0, sizeof( m_hostagePath ));
		m_hostageTask = HostageTask::None;
		m_hostageEnt = 0;
		m_hostageGroup = -1;
		m_callFails = 0;
		m_callEnt = 0;
		m_callJudgeAt = 0.0f;
		m_leadZone = -1;
		m_leadWalking = false;
		m_moveCap = 0.0f;
		m_hostagePathAt = -100.0f;
		m_gotoEnt = 0;
		m_guardWatchValid = false;
		m_huntHostage = 0;
		m_rebelGoal = tf_bot::RebelGoal::None;
		m_huntGroupKey = -1;
		m_huntNoRoute = false;
		m_noRouteN = 0;
		m_huntRoutedAt = -100.0f;
		m_hostageLiveAt = -1.0f;
		m_flankWaited = 0.0f;		// P15ct.5
		m_attackPlan = -1;		// P15cx.2
		m_attackPhase = 0;
		m_rescueWaitStart = -1.0f;
		m_hallDone = 0;
		m_hallHeldSince = -1.0f;
		m_flankWaitSince = -1.0f;
		m_flankPaceState = -1;
		m_flankerPush = false;
		m_leadFightSeenAt = -100.0f;
		m_rescueLeash = false;		// P15cx.6
		m_rescuerStrayed = false;
		m_firstFollowAt = -1.0f;
		m_collectEndLogged = false;
		m_ringN = 0;
		for( int k = 0; k < 16; k++ )
			m_gotoProgress[k] = GotoProgress();
		m_stallCall = false;
		m_stallRefAt = -100.0f;
		m_through = false;
		m_zoneEntryValid = false;
		m_guardMove = -1;
		SetPlanMode( false );
	}
	if( f.phase != Phase::Live || !pl->IsAlive())
	{
		m_rescueLeash = false;
		if( m_role != Role::None || m_hostageTask != HostageTask::None )
		{
			RemoveMissionTasks();
			m_role = Role::None;
			m_hostageTask = HostageTask::None;
			m_moveCap = 0.0f;
			SetPlanMode( false );
		}
		return;
	}
	if( m_hostageLiveAt < 0.0f )
	{
		m_hostageLiveAt = now;
		m_hostageGoAt = now + RANDOM_FLOAT( 0.0f, kStartSpreadS );
	}
	const Team team = pl->m_tfTeam == tf_teams::Team::Rebel ? Team::Rebel : ( pl->m_tfTeam == tf_teams::Team::SpecialForce ? Team::SpecialForce : Team::None );
	if( team == Team::Rebel )
	{
		// P15cv.5 (H127): the team split the Rebel bots once (P15ct.4 counts): a holder holds a rescue zone from a post (Role::HoldZone) and shoots a hostage in sight, a hunter goes for the hostage groups first
		// (what it knows: the start places, then only what it saw or heard, tf_bot_hostage_intel), shoots every hostage it sees and hunts Special Force when none is left to find (Role::HuntRescue). No Rebel holds fire for a hostage.
		{
			tf_bot::HostageView hv[tf_hostage_server::kMaxRecords];
			const int nh0 = tf_hostage_server::Snapshot( hv, tf_hostage_server::kMaxRecords, nullptr );
			if( nh0 > 0 )
				tf_bot_hostage_intel::BeginRound( f.round, hv, nh0 );
		}
		tf_bot_hostage_intel::Update( pl, now );
		// until the team has made the split (the escort routes are searched first, a second or two) a Rebel bot stands where it spawned, it does not roam
		if( !tf_bot_team::HostageSplitDone() && f.hostagesAlive > 0 && now - m_hostageLiveAt < 8.0f )
		{
			if( m_role != Role::None )
				m_role = Role::None;
			RemoveMissionTasks();
			m_tasks.Push( TaskStack::Make( TaskId::Camp ));
			return;
		}
		const int zone = tf_bot_team::HostageHoldZone( m_index );
		const bool hunter = tf_bot_team::HostageHunter( m_index );
		int group = hunter ? tf_bot_team::HostageHuntGroup( m_index ) : -1;
		Vector centre;
		bool haveCentre = false;
		Role want = Role::None;
		Vector ambushPos, ambushLook;
		int ambushRoute = -1;
		if( zone >= 0 )
		{
			haveCentre = tf_hostage_server::ZonePoint( zone, centre );
			want = haveCentre ? Role::HoldZone : Role::None;
			group = zone;
		}
		else if( hunter )
			want = Role::HuntRescue;
		else if( tf_bot_team::HostageAmbushSpot( m_index, ambushPos, ambushLook, ambushRoute ))
		{
			want = Role::Ambush;		// P15cx.3 (H141): a close-range ambush on a route Special Force take
			m_ambushPos = ambushPos;
			m_ambushLook = ambushLook;
		}
		m_fireGate = want == Role::Ambush || ( want == Role::HoldZone && tf_bot_team::HostageAnswerZone( m_index ) >= 0 );		// P15cx.3 (H155)
		if( want != m_role || group != m_hostageGroup )
		{
			ALERT( at_console, "TFBOTH role slot=%d role=%s group=%d zone=%d ghost=%d%s", m_index, tf_bot::RoleName( want ), group, zone, tf_ghost_server::IsGhost( pl ) ? 1 : 0, "\n" );
			if( zone >= 0 && tf_bot_team::HostageAnswerZone( m_index ) >= 0 )
				ALERT( at_console, "TFBOTH answer slot=%d zone=%d from-route=%d\n", m_index, zone, ambushRoute );
			m_campArrived = -1;
			RemoveMissionTasks();
			m_campNode = -1;
			m_guardWatchValid = false;
			m_role = want;
			m_hostageGroup = group;
			m_rebelGoal = tf_bot::RebelGoal::None;
			m_huntHostage = 0;
			m_huntGroupKey = -1;
			m_moveCap = 0.0f;
			m_follower.Clear();
			SetPlanMode( false );
		}
		if( haveCentre )
			m_hostageCentre = centre;
		if( want == Role::HuntRescue )
		{
			HunterDecide( pl, now );
			RemoveMissionTasks();
			m_tasks.Push( TaskStack::Make( TaskId::MoveToPosition ));
			return;
		}
		if( want == Role::HoldZone || want == Role::Ambush )
		{
			HunterDecide( pl, now );
			RemoveMissionTasks();
			m_tasks.Push( TaskStack::Make( TaskId::Camp ));
		}
		return;
	}
	if( team != Team::SpecialForce )
		return;

	// P15ct.5 (H89, H110 to H112): the escort plan of this round gives this bot a role at once (no start spread: the callers call from the first live tick)
	namespace fs = tf_bot_flank_server;
	const bool planOn = fs::Escorting();
	const fs::Role planRole = planOn ? fs::RoleOf( m_index ) : fs::Role::None;
	const bool rescuing = fs::Rescuing();		// P15cx.2: the rescue plan (rescuers lead, attackers sweep the routes)
	const bool newRules = rescuing && !fs::RescueOld();		// P15cx.6: fixes 1 to 3, H173 to H175
	m_rescueLeash = false;
	if( rescuing && fs::IsRescuer( m_index ) && ( m_role == Role::Rescue || m_role == Role::LeadOut ) && m_tasks.Has( TaskId::HuntEnemy ))
		m_rescuerStrayed = true;		// P15cx.7 (H181): a rescuer that hunts has left his hostages
	if( rescuing && planRole == fs::Role::Attacker )
	{
		AttackDecide( pl, now );
		return;
	}
	if( newRules && planRole == fs::Role::Guard )
	{
		GuardDecide( pl, now );
		return;
	}
	if( rescuing && planRole == fs::Role::None )
		return;		// a bot the plan has not named yet (0.5 s)
	if( now < m_hostageGoAt && !( planOn && planRole != fs::Role::None ))
		return;		// the first seconds of the round: this bot has not set off yet (see kStartSpreadS)
	// Special Force: what a player sees of every hostage, plus what the bot itself learned
	HostageView v[tf_hostage_server::kMaxRecords];
	const int n = tf_hostage_server::Snapshot( v, tf_hostage_server::kMaxRecords, pl );
	const Vector feet = Feet( pl );
	if( now - m_hostagePathAt >= ( newRules ? kUnreachableForgetNewS : kUnreachableForgetS ))
	{
		m_hostagePathAt = now;
		m_unreachable.Clear();		// a path that failed a while ago may work now (a door opened, a body moved)
	}
	int refreshed = 0;
	for( int i = 0; i < n; i++ )
	{
		if( planOn && v[i].following && v[i].leader != m_index )
		{
			// a hostage a Rebel leads (or whose Special Force leader is gone) needs rescue: a call takes it over (P15cq.3)
			CBasePlayer *lp = v[i].leader > 0 ? (CBasePlayer *)UTIL_PlayerByIndex( v[i].leader ) : nullptr;
			if( !( lp && lp->IsPlayer() && lp->IsAlive() && lp->m_tfTeam == tf_teams::Team::SpecialForce ))
				v[i].following = false;
		}
		if( v[i].following && v[i].leader == m_index )
			m_mine.Add( v[i].ent );
		v[i].wasMine = m_mine.Has( v[i].ent );
		v[i].refusesMe = m_refusedBy.Has( v[i].ent );
		v[i].unreachable = m_unreachable.Has( v[i].ent );
		for( int k = 0; k < m_ringN && newRules; k++ )
			if( m_ringEnt[k] == v[i].ent )
				v[i].ringBefore = true;
		for( int b = 1; b <= gpGlobals->maxClients && !v[i].claimed; b++ )
		{
			CTfBot *mate = b != m_index ? tf_bot_manager::Find( b ) : nullptr;
			CBasePlayer *mp = mate ? (CBasePlayer *)UTIL_PlayerByIndex( b ) : nullptr;
			if( mp && mp->IsAlive() && mp->m_tfTeam == pl->m_tfTeam && mate->HostageEnt() == v[i].ent && mate->HostageTaskNow() != HostageTask::None && mate->HostageTaskNow() != HostageTask::Hunt && mate->HostageTaskNow() != HostageTask::LeadOut )
				v[i].claimed = true;
		}
		HostagePath *hp = nullptr;
		for( int k = 0; k < 16; k++ )
			if( m_hostagePath[k].ent == v[i].ent )
			{
				hp = &m_hostagePath[k];
				break;
			}
		if( !hp )
			for( int k = 0; k < 16 && !hp; k++ )
				if( m_hostagePath[k].ent == 0 )
				{
					hp = &m_hostagePath[k];
					hp->ent = v[i].ent;
					hp->at = -100.0f;
				}
		if( hp && !v[i].following && !v[i].unreachable && now - hp->at >= ( newRules ? 1.0f : 3.0f ) && refreshed < 1 )
		{
			// one path search per tick: the path length from here (a player's links) to the node nearest the hostage (the loose probe: a hostage in a corner has no straight line to a node)
			const Vector at( v[i].pos[0], v[i].pos[1], v[i].pos[2] );
			float cost = -1.0f;
			bool noPath = false;
			const int from = tf_nav_world::NearestReachableNode( feet, tf_bot_nav::kMask, m_edict );
			const int to = tf_bot_nav::NodeNearPoint( at, 300.0f, m_edict );
			if( from >= 0 && to >= 0 )
			{
				Path *path = new Path();
				const SearchResult r = tf_nav_world::FindPath( from, to, tf_bot_nav::kMask, &m_blacklist, now, *path, nullptr, (int)pl->m_tfTeam, false );
				if( r == SearchResult::Found )
					cost = newRules ? PathLengthU( *path, feet, at ) : path->cost;		// P15cx.6 (fix 1): the new collect ring is measured in metres of path, not in cost
				else if( r == SearchResult::NoPath )
					noPath = true;
				delete path;
			}
			hp->at = now;
			hp->len = cost;
			refreshed++;
			if( noPath && tf_bot_nav::Available())
			{
				m_unreachable.Add( v[i].ent );
				v[i].unreachable = true;
				ALERT( at_console, "TFBOTH unreachable slot=%d ent=%d (no path)\n", m_index, v[i].ent );
			}
		}
		v[i].pathToMe = hp ? hp->len : -1.0f;
	}
	if( planOn )
	{
		// who works for which hostage: a fetcher for the one he was named for, a caller for his group, an escort or a flanker for none (they walk the plan); a leader collects as before
		int led = 0;
		for( int i = 0; i < n; i++ )
			if( v[i].following && v[i].leader == m_index )
				led++;
		const int fetchEnt = fs::FetchFor( m_index ), myGroup = fs::GroupOfSlot( m_index );
		if( led == 0 && planRole != fs::Role::None )
			for( int i = 0; i < n; i++ )
			{
				if( fetchEnt )
					v[i].skip = v[i].ent != fetchEnt;
				else if( planRole == fs::Role::Leader || planRole == fs::Role::Rescuer )
					v[i].skip = tf_bot_escort_routes::GroupOf( v[i].ent ) != myGroup;
				else
					v[i].skip = true;
			}
	}
	HostageSelfIn s = {};
	s.sf = true;
	s.me = m_index;
	s.pos[0] = feet.x;
	s.pos[1] = feet.y;
	s.pos[2] = feet.z;
	s.keepEnt = m_hostageTask == HostageTask::GoTo || m_hostageTask == HostageTask::Return ? m_hostageEnt : 0;
	s.strongKeep = now - m_hostageTaskAt < kTargetHoldS;
	// P15cx.6 (fix 1): the collect of a rescuer with followers: the hostage he collects now, the seconds since his first follower, the new rule
	int folN = 0;
	for( int i = 0; i < n; i++ )
		if( v[i].alive && !v[i].rescued && v[i].following && v[i].leader == m_index )
			folN++;
	if( folN > 0 )
	{
		if( m_firstFollowAt < 0.0f )
			m_firstFollowAt = now;
	}
	else
	{
		m_firstFollowAt = -1.0f;
		m_collectEndLogged = false;
	}
	s.newRules = newRules;
	s.sinceFirstFollowerS = folN > 0 ? now - m_firstFollowAt : -1.0f;
	s.collectKeepEnt = newRules && folN > 0 && ( m_hostageTask == HostageTask::GoTo || m_hostageTask == HostageTask::Call ) ? m_hostageEnt : 0;
	const HostageOut o = DecideHostageTask( s, v, n, kCallStand );
	if( newRules && folN > 0 )
	{
		// the hostages in the ring now (the next think's hysteresis)
		m_ringN = 0;
		for( int i = 0; i < n && m_ringN < 16; i++ )
		{
			const HostageView &hv = v[i];
			if( !hv.alive || hv.rescued || hv.following || hv.refusesMe || hv.unreachable || hv.skip )
				continue;
			const float straight = Vector( hv.pos[0] - s.pos[0], hv.pos[1] - s.pos[1], hv.pos[2] - s.pos[2] ).Length();
			if( InCollectRing( hv.pathToMe, straight, hv.ringBefore ))
				m_ringEnt[m_ringN++] = hv.ent;
		}
		if( o.endWhy != 0 && !m_collectEndLogged )
		{
			m_collectEndLogged = true;
			ALERT( at_console, "TFBOTH collect-end slot=%d followers=%d why=%s since-first=%.1f t=%.1f\n", m_index, folN, o.endWhy == 1 ? "cap" : ( o.endWhy == 2 ? "full" : "none-left" ), s.sinceFirstFollowerS, now );
		}
	}
	else
		m_ringN = 0;
	Role role = Role::None;
	if( o.task == HostageTask::LeadOut )
		role = Role::LeadOut;
	else if( o.task == HostageTask::GoTo || o.task == HostageTask::Call || o.task == HostageTask::Return )
		role = Role::Rescue;
	else if( o.task == HostageTask::Hunt && CoverLeader() != nullptr )
		role = Role::Rescue;		// P15cm.7: nothing left to rescue and a teammate leads hostages out: cover him instead of hunting alone (HostageCoverStep); decided before the change test, or the walk is cleared every tick
	else if( rescuing && o.task == HostageTask::Hunt )
		role = fs::HostagesNeedRescue() ? Role::Rescue : Role::None;		// P15cx.2: a rescuer with nothing to call stands by the leader; with no hostage left every Special Force bot hunts
	else if( planOn && !rescuing && o.task == HostageTask::Hunt )
		role = Role::Rescue;		// P15ct.5 (H110): while the escort plan lives nobody hunts: an escort, a flanker, a caller with nothing to call now, a cover bot (HostageEscortStep)
	if( o.task != m_hostageTask || o.targetEnt != m_hostageEnt || role != m_role )
	{
		m_hostageTaskAt = now;
		if( o.task == HostageTask::GoTo || o.task == HostageTask::Return )
		{
			char list[160] = "";
			for( int i = 0; i < n && strlen( list ) < sizeof( list ) - 40; i++ )
				snprintf( list + strlen( list ), sizeof( list ) - strlen( list ), "%s%d:%.0f/%.0f%s", list[0] ? "," : "", v[i].ent, ( Vector( v[i].pos[0], v[i].pos[1], v[i].pos[2] ) - feet ).Length(), v[i].pathToMe, v[i].unreachable ? "u" : ( v[i].following ? "f" : ( v[i].refusesMe ? "r" : "" )));
			ALERT( at_aiconsole, "TFBOTH candidates slot=%d pick=%d (ent:straight/path) %s\n", m_index, o.targetEnt, list );
		}
		ALERT( at_console, "TFBOTH task slot=%d task=%s ent=%d followers=%d hostages=%d alive=%d rescued=%d\n", m_index, HostageTaskName( o.task ), o.targetEnt, o.followers, n, f.hostagesAlive, f.hostagesRescued );
		if( newRules && folN > 0 && now - m_collectLogAt >= 1.0f )
		{
			m_collectLogAt = now;
			ALERT( at_console, "TFBOTH collect slot=%d task=%s keep=%d ent=%d ring=%d followers=%d since-first=%.1f t=%.1f\n", m_index, HostageTaskName( o.task ), s.collectKeepEnt, o.targetEnt, m_ringN, folN, s.sinceFirstFollowerS, now );
		}
		if( o.targetEnt != m_hostageEnt || role != m_role )
			m_follower.Clear();		// another goal: plan again
	}
	m_hostageTask = o.task;
	m_hostageEnt = o.targetEnt;
	m_followers = o.followers;
	if( newRules && fs::IsRescuer( m_index ) && role == Role::Rescue )
	{
		// H173: a rescuer before he leads stays with the hostages (the leash is the group's centre, GuardRole)
		Vector anchor;
		if( fs::RescuerAnchor( m_index, anchor ))
		{
			m_rescueLeash = true;
			m_hostageCentre = anchor;
			m_campNode = -1;
		}
	}
	if( role != Role::LeadOut )
	{
		m_rescueBest = -1.0f;		// P15cx.6: the next lead measures its progress anew
		m_moveCap = 0.0f;
		m_leadWalking = false;
		m_leadBack = false;
		m_leadBackTrips = 0;
		m_leadWaitSince = m_leadCalmSince = -1.0f;
		m_leadRouteBack = true;
		m_leadGoalNode = -1;
		m_leadByNode = false;
		m_leadApproach = m_leadAppReached = false;
		m_leadAppBan = -1;
		m_leadZone = -1;		// the next lead chooses its zone anew
		SetPlanMode( false );
	}
	RemoveMissionTasks();
	m_role = role;
	m_hostageGroup = -1;
	if( role != Role::None )
	{
		Task task = TaskStack::Make( TaskId::MoveToPosition );
		if( role == Role::LeadOut )
		{
			// P15cm.7: a leader avoids a fight where it can: an enemy farther than kFightFirstDist that has not hit it lately is run past (the desire of the C4 carrier's walk); a near enemy or a hit is fought
			float nearest = 1e9f;
			for( int i = 0; i < m_pc.seenCount; i++ )
				if( m_pc.seen[i].dist < nearest )
					nearest = m_pc.seen[i].dist;
			if( nearest > kFightFirstDist && now - m_hitAt >= 1.0f )
				task.desire = kCarryRunDesire;
		}
		m_tasks.Push( task );
	}
}

// P15cm.7: the teammate this bot covers: the nearest living Special Force bot that leads followers
CTfBot *CTfBot::CoverLeader( void )
{
	CBasePlayer *pl = Player();
	if( !pl )
		return nullptr;
	CTfBot *best = nullptr;
	float bd = 1e30f;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CTfBot *b = i != m_index ? tf_bot_manager::Find( i ) : nullptr;
		CBasePlayer *p = b ? (CBasePlayer *)UTIL_PlayerByIndex( i ) : nullptr;
		if( !p || !p->IsAlive() || p->m_tfTeam != pl->m_tfTeam || b->MissionRole() != Role::LeadOut || b->HostageFollowers() <= 0 )
			continue;
		const float d = ( p->pev->origin - pl->pev->origin ).Length();
		if( d < bd )
		{
			bd = d;
			best = b;
		}
	}
	return best;
}

// P15cm.7: walk within kCoverDist of the leader and stand guard (the view along the leader's way; an enemy in view is fought by the task above this walk)
void CTfBot::HostageCoverStep( CBasePlayer *pl, float dt )
{
	CTfBot *leader = CoverLeader();
	CBasePlayer *lp = leader ? leader->Player() : nullptr;
	if( !lp )
	{
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	}
	const Vector feet = Feet( pl );
	const Vector lf = Feet( lp );
	const float flat = ( lf - feet ).Length2D();
	if( gpGlobals->time >= m_hostageLogAt )
	{
		m_hostageLogAt = gpGlobals->time + 4.0f;
		ALERT( at_console, "TFBOTH cover slot=%d leader=%d dist=%.0f\n", m_index, lp->entindex(), flat );
	}
	if( flat > kCoverDist || fabsf( lf.z - feet.z ) > 120.0f )
	{
		WalkTo( pl, lf, dt, false, true );
		return;
	}
	const float yr = lp->pev->v_angle.y / kRad2Deg;
	Look( pl, pl->EyePosition() + Vector( cosf( yr ), sinf( yr ), 0.0f ) * 600.0f, dt, 1.0f );
	Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
}

// ---- the walk of the Rescue and LeadOut roles ----
void CTfBot::HostageMoveStep( CBasePlayer *pl, float dt )
{
	const float now = gpGlobals->time;
	if( tf_bot_flank_server::IsRescuer( m_index ) && GhostPaceGate( pl, dt ))
		return;		// P15cx.11 (H196 G5): the Ghost match group waits for a straggler
	if( m_role == Role::LeadOut )
	{
		HostageLeadStep( pl, dt );
		return;
	}
	if( m_hostageTask == HostageTask::Hunt )
	{
		HostageEscortStep( pl, dt );		// P15ct.5: the escort plan's walk; without a plan the P15cm.7 cover of a leader (HostageCoverStep)
		return;
	}
	if( m_hostageTask == HostageTask::GoTo && FlankStep( pl, dt ))
		return;		// P15cm.7 (H35): the team plan walks this bot (a flanker's hops, a distractor's hold, the second wave's wait) until it pushes in
	CNpcHostage *h = HostageByIndex( m_hostageEnt );
	if( !h )
	{
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	}
	const Vector feet = Feet( pl );
	const Vector hf = HostageFeet( h );
	const float flat = ( hf - feet ).Length2D();
	if( m_hostageTask == HostageTask::Call || ( m_stallCall && now < m_stallCallUntil ))
	{
		HostageCallStep( pl, dt );
		return;
	}
	m_stallCall = false;
	// GoTo and Return: a walk to the hostage; the last 2 m straight when nothing is in the way
	const bool gotoGap = now - m_gotoLastAt > 1.0f;
	if( gotoGap )
		m_gotoBestAt = now;		// another task ran (a fight): the clock starts again
	m_gotoLastAt = now;
	const float left = m_follower.Active() ? m_follower.RemainingLength( tf_nav_world::Graph(), tf_nav_world::FromVector( feet )) : flat;	// the way left (a detour does not shrink the straight distance)
	if( NewRescueRules())
	{
		// P15cx.6 (fix 1): the give-up clock of each hostage (the time walked toward it without gaining ground), a target switch never restarts it
		GotoProgress *gp = nullptr;
		for( int k = 0; k < 16 && !gp; k++ )
			if( m_gotoProgress[k].ent == m_hostageEnt )
				gp = &m_gotoProgress[k];
		if( !gp )
		{
			int oldest = 0;
			for( int k = 0; k < 16 && !gp; k++ )
			{
				if( m_gotoProgress[k].ent == 0 )
					gp = &m_gotoProgress[k];
				else if( m_gotoProgress[k].lastAt < m_gotoProgress[oldest].lastAt )
					oldest = k;
			}
			if( !gp )
				gp = &m_gotoProgress[oldest];
			*gp = GotoProgress();
			gp->ent = m_hostageEnt;
			gp->best = 1e9f;
			gp->lastAt = now;
		}
		const float step = gotoGap || gp->lastAt > now ? 0.0f : now - gp->lastAt;
		gp->lastAt = now;
		// one metric only: the way left along the path being walked (a straight distance and a path length are not comparable: the first ticks have no path yet)
		if( !m_follower.Active())
		{
			// no path this tick (a re-plan): nothing is counted either way
		}
		else if( left < gp->best - 60.0f )
		{
			gp->best = left;
			gp->stalledS = 0.0f;
		}
		else if( left > gp->best + 120.0f )
			gp->best = left;		// a re-plan made the way longer: a new baseline, the time already stalled stays
		else
			gp->stalledS += step;
		if( gp->stalledS > kGotoGiveUpNewS )
		{
			m_unreachable.Add( m_hostageEnt );
			gp->stalledS = 0.0f;
			ALERT( at_console, "TFBOTH unreachable slot=%d ent=%d (no progress for %.0f s, %.0f u away, follower=%d, way left %.0f) forget=%.0f\n", m_index, m_hostageEnt, kGotoGiveUpNewS, flat, m_follower.Active() ? 1 : 0, left, kUnreachableForgetNewS );
			Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
			return;
		}
		// fix 2: the walk gained less than half a metre in 2 s with the hostage in sight within 15 m: call it from here (the same Use press and rolls as a human, H15 to H19)
		// a walk that gains no ground: the straight distance to the hostage did not shrink AND (when a path is being walked both times) the way left along it did not shrink either (a detour that first leads
		// away from a hostage in sight is a walk, not a stall)
		const float straightNow = ( Vector( h->pev->origin ) - pl->pev->origin ).Length();
		const float leftNow = m_follower.Active() ? left : -1.0f;
		if( gotoGap || m_stallRefEnt != m_hostageEnt || m_stallRefAt < 0.0f )
		{
			m_stallRefEnt = m_hostageEnt;
			m_stallRefAt = now;
			m_stallRefLeft = leftNow;
			m_stallRefStraight = straightNow;
		}
		else if( now - m_stallRefAt >= kStallWindowS )
		{
			const float gainedStraight = m_stallRefStraight - straightNow;
			const float gainedPath = m_stallRefLeft >= 0.0f && leftNow >= 0.0f ? m_stallRefLeft - leftNow : -1e9f;
			const float gained = gainedPath > -1e8f && gainedPath > gainedStraight ? gainedPath : gainedStraight;
			const float straight = straightNow;
			bool inSight = false;
			if( straight <= kStallCallRangeU )
			{
				TraceResult str;
				UTIL_TraceLine( pl->EyePosition(), ( h->pev->absmin + h->pev->absmax ) * 0.5f, dont_ignore_monsters, ignore_glass, pl->edict(), &str );
				inSight = str.flFraction >= 0.99f || str.pHit == h->edict();
			}
			if( CallFromStall( gained, now - m_stallRefAt, inSight, straight ) && now >= m_callHoldUntil && !( m_stallBanEnt == m_hostageEnt && now < m_stallBanUntil ) && !h->Cowering())		// a cowering hostage is called from within 2 m only: the walk goes on
			{
				gp->stalledS += kStallWindowS;		// the time he stood calling counts toward the give-up clock: a hostage he cannot get to is given up whatever the calls
				m_stallCall = true;
				m_stallCalls++;
				m_stallCallUntil = now + 6.0f;
				ALERT( at_console, "TFBOTH stall-call slot=%d ent=%d dist=%.1f gained=%.2f t=%.1f\n", m_index, m_hostageEnt, straight / 39.37f, gained / 39.37f, now );
				HostageCallStep( pl, dt );
				return;
			}
			m_stallRefAt = now;
			m_stallRefLeft = leftNow;
			m_stallRefStraight = straightNow;
		}
	}
	else if( m_gotoEnt != m_hostageEnt )
	{
		m_gotoEnt = m_hostageEnt;
		m_gotoBest = left;
		m_gotoBestAt = now;
	}
	else if( left < m_gotoBest - 60.0f )
	{
		m_gotoBest = left;
		m_gotoBestAt = now;
	}
	else if( now - m_gotoBestAt > kGotoGiveUpS )
	{
		m_unreachable.Add( m_hostageEnt );
		m_gotoBestAt = now;
		ALERT( at_console, "TFBOTH unreachable slot=%d ent=%d (no progress for %.0f s, %.0f u away, follower=%d, way left %.0f)\n", m_index, m_hostageEnt, kGotoGiveUpS, flat, m_follower.Active() ? 1 : 0, left );
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	}
	bool direct = false;
	if( flat < 220.0f )
	{
		TraceResult tr;
		UTIL_TraceLine( pl->EyePosition(), hf + Vector( 0, 0, 36.0f ), ignore_monsters, ignore_glass, pl->edict(), &tr );
		direct = tr.flFraction >= 0.99f && fabsf( hf.z - feet.z ) < 40.0f;
	}
	if( now >= m_hostageLogAt )
	{
		m_hostageLogAt = now + 3.0f;
		ALERT( at_aiconsole, "TFBOTH %s slot=%d ent=%d flat=%.0f direct=%d follower=%d\n", m_hostageTask == HostageTask::Return ? "return" : "goto", m_index, m_hostageEnt, flat, direct ? 1 : 0, m_follower.Active() ? 1 : 0 );
	}
	if( direct && flat < kCallStand * 0.8f )
	{
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );		// close enough: the next decision calls
		return;
	}
	WalkTo( pl, hf, dt, direct, !direct );
}

// ---- the call: look at the hostage's chest and press Use (the same press a human makes) ----
void CTfBot::HostageCallStep( CBasePlayer *pl, float dt )
{
	const float now = gpGlobals->time;
	CNpcHostage *h = HostageByIndex( m_hostageEnt );
	if( !h )
	{
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	}
	const Vector eye = pl->EyePosition();
	const Vector centre = ( h->pev->absmin + h->pev->absmax ) * 0.5f;
	const float dist = ( centre - eye ).Length();
	TraceResult tr;
	UTIL_TraceLine( eye, centre, ignore_monsters, ignore_glass, pl->edict(), &tr );
	const bool los = tr.flFraction >= 0.99f;
	const bool stallHere = m_stallCall && now < m_stallCallUntil && dist <= kStallCallRangeU;		// P15cx.6 (fix 2): the walk stalls, he calls from where he stands
	if( !los || ( dist > kCallStand + 16.0f && !stallHere ))
	{
		WalkTo( pl, HostageFeet( h ), dt, dist < 220.0f && los, true );		// not in the call stand yet (or behind a corner): go closer
		m_callAimSince = -1.0f;
		return;
	}
	// judge the last press: did the hostage follow? A close call (inside the 2 m range) makes every hostage follow, unless it refuses this player: two such failures and another bot takes it
	if( m_callJudgeAt > 0.0f && now >= m_callJudgeAt )
	{
		CBaseEntity *l = h->Leader();
		const bool follows = h->Following() && l == pl;
		CBasePlayer *other = l && l->IsPlayer() && l != pl ? (CBasePlayer *)l : nullptr;
		const bool taken = h->Following() && other && other->IsAlive() && other->m_tfTeam == tf_teams::Team::SpecialForce && h->StrictRescuer();	// P15ct.7 (H97): it follows another living Special Force member: the call result is `taken`
		m_callJudgeAt = 0.0f;
		if( follows )
		{
			m_callFails = 0;
			m_stallCall = false;
		}
		else if( m_stallCall && dist > 2.0f * 39.37f && !taken )
		{
			m_callHoldUntil = now + 5.0f;		// a far call that was not answered locks this caller for 5 s (the hostage's rule): no refusal is learned from it, the walk goes on
			m_stallBanEnt = m_callEnt;		// and this hostage is not called from a stall again for 30 s (a coward never follows a far call: the bot walks on to it)
			m_stallBanUntil = now + 30.0f;
			m_stallCall = false;
			m_callFails = 0;
		}
		else if( taken )
		{
			m_refusedBy.Add( m_callEnt );		// judged like a refusal: no lock, it looks for another hostage
			m_callFails = 0;
			ALERT( at_console, "TFBOTH refused slot=%d ent=%d (it follows another Special Force member: taken)\n", m_index, m_callEnt );
		}
		else if( h->Cowering() || h->PausedByFight())
		{
			m_callHoldUntil = now + kCallBackoff;		// it hides again after a gunfight: no refusal, the next call waits until the shooting is over
			m_callFails = 0;
		}
		else if( ++m_callFails >= 2 )
		{
			m_refusedBy.Add( m_callEnt );
			m_callFails = 0;
			ALERT( at_console, "TFBOTH refused slot=%d ent=%d (two close calls did not make it follow)\n", m_index, m_callEnt );
		}
		ALERT( at_console, "TFBOTH call slot=%d ent=%d dist=%.0f result=%s\n", m_index, m_callEnt, dist, follows ? "follow" : ( h->Cowering() ? "none-cowering" : "none" ));
	}
	Look( pl, centre, dt, 1.5f );
	const float yr = m_viewYaw / kRad2Deg, pr = m_viewPitch / kRad2Deg;
	const Vector view( cosf( pr ) * cosf( yr ), cosf( pr ) * sinf( yr ), -sinf( pr ));
	Vector axis = centre - eye;
	if( dist > 1.0f )
		axis = axis * ( 1.0f / dist );
	const float cosAng = DotProduct( view, axis );
	const bool onTarget = acosf( bound( -1.0f, cosAng, 1.0f )) * kRad2Deg <= kAimToleranceDeg;
	unsigned short buttons = 0;
	if( !onTarget )
		m_callAimSince = -1.0f;
	else
	{
		if( m_callAimSince < 0.0f )
			m_callAimSince = now;
		if( now - m_callAimSince >= kCallAimTime && now - m_lastUse >= kCallRepeat && m_callJudgeAt <= 0.0f && now >= m_callHoldUntil )
		{
			buttons = kBtnUse;
			m_lastUse = now;
			m_callJudgeAt = now + kCallJudge;
			m_callEnt = m_hostageEnt;
		}
	}
	Send( pl, 0.0f, 0.0f, 0.0f, buttons, dt );
}

// P15cx.8 (the rescuers-strayed defect): the hunt of a last-known spot, the answer to a heard shot and a long cover do not pull a rescuer away from his hostages
void CTfBot::RescuerTaskGate( void )
{
	namespace fs = tf_bot_flank_server;
	if( m_hostageActive && fs::GroupOn() && tf_ghost_server::MatchOn() && !tf_bot_escort::GhostMayHunt( fs::HostagesNeedRescue()))
		return;		// H199: no hostage left to rescue: the old behaviour
	if( m_hostageActive && fs::GroupOn() && tf_ghost_server::MatchOn() && m_role != Role::None )
	{
		// H199 (human 2027-01-01): a Special Force bot of a Ghost match never leaves the group to hunt a ghost, answer a hit or follow a sound while a hostage needs rescue
		m_ghostEscortAt = gpGlobals->time;
		const char *w2 = nullptr;
		if( m_tasks.Has( TaskId::HuntEnemy ))
		{
			m_tasks.Remove( TaskId::HuntEnemy );
			w2 = "hunt";
		}
		if( m_tasks.Has( TaskId::AnswerHit ))
		{
			m_tasks.Remove( TaskId::AnswerHit );
			w2 = "answer";
		}
		if( w2 && gpGlobals->time >= m_gateLogAt )
		{
			m_gateLogAt = gpGlobals->time + 1.0f;
			ALERT( at_console, "TFBOTH ghost-gate slot=%d refused=%s\n", m_index, w2 );
		}
		return;
	}
	if( !m_hostageActive || !fs::FollowOn() || !fs::IsRescuer( m_index ) || ( m_role != Role::Rescue && m_role != Role::LeadOut ))
	{
		m_gateCoverSince = -1.0f;
		return;
	}
	const float now = gpGlobals->time;
	const char *what = nullptr;
	if( m_tasks.Has( TaskId::HuntEnemy ))
	{
		m_tasks.Remove( TaskId::HuntEnemy );
		what = "hunt";
	}
	if( m_tasks.Has( TaskId::AnswerHit ))
	{
		m_tasks.Remove( TaskId::AnswerHit );
		what = "answer";
	}
	if( m_tasks.Has( TaskId::SeekCover ))
	{
		if( m_gateCoverSince < 0.0f )
			m_gateCoverSince = now;
		else if( now - m_gateCoverSince > 2.0f )
		{
			m_tasks.Remove( TaskId::SeekCover );
			m_gateCoverSince = -1.0f;
			what = "cover-cut";
		}
	}
	else
		m_gateCoverSince = -1.0f;
	if( what && now >= m_gateLogAt )
	{
		m_gateLogAt = now + 1.0f;
		ALERT( at_console, "TFBOTH rescuer-gate slot=%d refused=%s\n", m_index, what );
	}
}

bool CTfBot::NewRescueRules( void ) const
{
	return tf_bot_flank_server::GuardsOn();
}

// ---- P15cx.6 (fix 3): the leader in a zone too small for his file of followers walks through it and on, so every follower passes into it (each is rescued on entry as before) ----
namespace
{
bool FarPoint( CBasePlayer *pl, const Vector &feet, const Vector &dir, float needU, float wantU, Vector &out )
{
	// the farthest point along dir (up to wantU) the player hull reaches; it must pass needU
	TraceResult tr;
	const Vector from = pl->pev->origin;
	const Vector to = from + dir * wantU;
	UTIL_TraceHull( from, to, ignore_monsters, human_hull, pl->edict(), &tr );
	const float reach = wantU * tr.flFraction;
	if( tr.fStartSolid || reach < needU )
		return false;
	out = Vector( tr.vecEndPos.x, tr.vecEndPos.y, feet.z );
	return true;
}

int OutsideFollowers( CBasePlayer *pl )
{
	CBaseEntity *ents[tf_hostage_server::kMaxRecords];
	const int nh = tf_hostage_server::HostageEntitiesFrame( ents, tf_hostage_server::kMaxRecords );
	int out = 0;
	for( int i = 0; i < nh; i++ )
	{
		CNpcHostage *h = dynamic_cast<CNpcHostage *>( ents[i] );
		if( h && h->Following() && h->Leader() == pl && !tf_hostage_server::InRescueZone( h->pev->origin ))
			out++;
	}
	return out;
}
}

bool CTfBot::LeadThroughBegin( CBasePlayer *pl, int followers )
{
	const float now = gpGlobals->time;
	tf_hostage_rules::Zone zs[64];
	const int nz = tf_hostage_server::Zones( zs, 64 );
	if( m_leadZone < 0 || m_leadZone >= nz || m_through )
		return m_through;
	const tf_hostage_rules::Zone &z = zs[m_leadZone];
	const Vector feet = Feet( pl );
	const Vector centre( ( z.mins[0] + z.maxs[0] ) * 0.5f, ( z.mins[1] + z.maxs[1] ) * 0.5f, feet.z );
	Vector dir = centre - m_zoneEntry;
	dir.z = 0.0f;
	if( !m_zoneEntryValid || dir.Length() < 24.0f )
	{
		const float yr = m_viewYaw / kRad2Deg;
		dir = Vector( cosf( yr ), sinf( yr ), 0.0f );
	}
	dir = dir.Normalize();
	float depthIn = m_zoneEntryValid ? DotProduct( feet - m_zoneEntry, dir ) : 0.0f;
	if( depthIn < 0.0f )
		depthIn = 0.0f;
	float exitU = 1e9f;
	if( dir.x > 0.01f )
		exitU = fminf( exitU, ( z.maxs[0] - feet.x ) / dir.x );
	else if( dir.x < -0.01f )
		exitU = fminf( exitU, ( z.mins[0] - feet.x ) / dir.x );
	if( dir.y > 0.01f )
		exitU = fminf( exitU, ( z.maxs[1] - feet.y ) / dir.y );
	else if( dir.y < -0.01f )
		exitU = fminf( exitU, ( z.mins[1] - feet.y ) / dir.y );
	if( exitU < 0.0f || exitU > 4000.0f )
		exitU = 0.0f;
	const bool fits = FileFitsZone( depthIn + exitU, depthIn, followers );
	const int outside = OutsideFollowers( pl );
	const char *why = nullptr;
	if( !fits )
		why = "file";
	else if( outside > 0 )
	{
		if( m_throughWaitAt < 0.0f )
			m_throughWaitAt = now;
		if( now - m_throughWaitAt >= kThroughWaitS )
			why = "wait";
	}
	else
		m_throughWaitAt = -1.0f;
	if( !why )
		return false;
	const float past = WalkThroughPastEdgeU( followers );
	Vector target;
	if( !FarPoint( pl, feet, dir, exitU + 48.0f, exitU + past, target ))
	{
		dir = dir * -1.0f;		// no room on that side: back across the zone the other way
		const float back = depthIn + ( z.maxs[0] - z.mins[0] > z.maxs[1] - z.mins[1] ? z.maxs[0] - z.mins[0] : z.maxs[1] - z.mins[1] );
		if( !FarPoint( pl, feet, dir, 64.0f, back * 0.5f + past, target ))
		{
			if( now >= m_throughLogAt )
			{
				m_throughLogAt = now + 3.0f;
				ALERT( at_console, "TFBOTH lead-through slot=%d zone=%d followers=%d why=%s result=no-room\n", m_index, m_leadZone, followers, why );
			}
			return false;
		}
	}
	m_through = true;
	m_throughCount++;
	m_throughSince = now;
	m_throughTurns = 0;
	m_throughDir = dir;
	m_throughTarget = target;
	m_throughWaitAt = -1.0f;
	ALERT( at_console, "TFBOTH lead-through slot=%d zone=%d followers=%d outside=%d past=%.1f why=%s t=%.1f\n", m_index, m_leadZone, followers, outside, past / 39.37f, why, now );
	return true;
}

bool CTfBot::LeadThroughStep( CBasePlayer *pl, float dt, int followers )
{
	const float now = gpGlobals->time;
	if( !m_through )
		return false;
	const Vector feet = Feet( pl );
	if( followers <= 0 || now - m_throughSince > 10.0f )
	{
		ALERT( at_console, "TFBOTH lead-through-end slot=%d followers=%d turns=%d why=%s\n", m_index, followers, m_throughTurns, followers <= 0 ? "done" : "time" );
		m_through = false;
		return false;
	}
	m_leadStoppedAt = now;
	if(( m_throughTarget - feet ).Length2D() < 40.0f )
	{
		const int outside = OutsideFollowers( pl );
		if( outside > 0 && m_throughTurns < 2 )
		{
			// the file is not all in yet: back across the zone
			Vector dir = m_throughDir * -1.0f, target;
			if( FarPoint( pl, feet, dir, 64.0f, 5.0f * 39.37f, target ))
			{
				m_throughTurns++;
				m_throughDir = dir;
				m_throughTarget = target;
				m_throughSince = now;
				ALERT( at_console, "TFBOTH lead-through slot=%d turn=%d outside=%d\n", m_index, m_throughTurns, outside );
			}
			else
				m_throughTurns = 2;
		}
		else if( outside > 0 && now - m_throughSince < 3.0f )
		{
			Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
			return true;
		}
		else
		{
			ALERT( at_console, "TFBOTH lead-through-end slot=%d followers=%d turns=%d why=reached\n", m_index, followers, m_throughTurns );
			m_through = false;
			return false;
		}
	}
	WalkTo( pl, m_throughTarget, dt, true, false );
	return true;
}

// ---- the lead: to the nearest rescue zone by the hostage's links ----
void CTfBot::HostageLeadStep( CBasePlayer *pl, float dt )
{
	const float now = gpGlobals->time;
	const Vector feet = Feet( pl );
	SetPlanMode( true );		// H44: the abilities and the link cost of a hostage
	// the followers: every living hostage that follows this bot
	CBaseEntity *ents[tf_hostage_server::kMaxRecords];
	const int nh = tf_hostage_server::HostageEntitiesFrame( ents, tf_hostage_server::kMaxRecords );
	float lag = 0.0f;
	Vector farthest = feet, stranded = feet;
	int nf = 0;
	bool hasStranded = false;
	for( int i = 0; i < nh; i++ )
	{
		CNpcHostage *h = dynamic_cast<CNpcHostage *>( ents[i] );
		if( !h || !h->Following() || h->Leader() != pl )
			continue;
		float d = ( HostageFeet( h ) - feet ).Length();
		if( tf_hostage_server::StrictFollowOn())
		{
			// P15ct.7: a follower walks his trail in single file: its lag is how far it is behind its place along the trail (a follower around a corner is not lagging)
			const float straight = d;
			d = tf_hostage_follow::SlotDistance( h->FileOrderNow()) + h->TrailLag();
			if( d > straight )
				d = straight;
		}
		if( h->NoRouteFor( now ) >= tf_hostage_rules::kNoRouteCallBack && !hasStranded )
		{
			hasStranded = true;		// P15cm.6b: a follower has had no route to this bot for 5 s: go back to it (it has a route again once he is near)
			stranded = HostageFeet( h );
		}
		if( nf < 8 )
			m_followerEnt[nf] = ents[i]->entindex();
		nf++;
		if( d >= lag )
		{
			lag = d;
			farthest = HostageFeet( h );
		}
	}
	m_leadLag = lag;
	const bool walk = LeaderWalking( lag, m_leadWalking );
	if( walk != m_leadWalking )
		ALERT( at_console, "TFBOTH lead-pace slot=%d pace=%s lag=%.0f followers=%d\n", m_index, walk ? "walk" : "run", lag, nf );
	m_leadWalking = walk;
	m_moveCap = walk ? tf_speed::kMinMaxSpeed : 0.0f;		// the silent walk: the followers catch up
	// P15cm.7c (H50): a lagging follower. He waits in place first (a follower with a route catches up), turns back at most kMaxTurnBacks times per escort and never for a straggler farther than kTurnBackMaxDist
	// or one he has no hostage route to; else he goes on with the others (the straggler follows by itself, or hops toward him)
	if( nf == 0 )
	{
		m_leadBackTrips = 0;
		m_leadWaitSince = -1.0f;
		m_leadBack = false;
	}
	if( lag <= kLeadLag )
	{
		if( m_leadCalmSince < 0.0f )
			m_leadCalmSince = now;
		if( now - m_leadCalmSince >= kTurnBackReset )
			m_leadBackTrips = 0;
	}
	else
		m_leadCalmSince = -1.0f;
	const bool strandedNow = hasStranded && lag <= kLeadWaitLag;
	float behind = strandedNow ? ( stranded - feet ).Length() : lag;
	const Vector behindPos = strandedNow ? stranded : farthest;
	const bool lagging = strandedNow || lag > kLeadWaitLag;
	if( lagging && !m_leadBack )
	{
		if( m_leadWaitSince < 0.0f )
			m_leadWaitSince = now;
		if( now - m_leadRouteAt >= 2.0f )
		{
			// is there a hostage route from the leader to the straggler at all (a drop behind them cannot be walked back up)?
			m_leadRouteAt = now;
			const int from = tf_nav_world::NearestReachableNode( feet, tf_hostage_rules::kAbilityHostage, m_edict );
			const int to = tf_nav_world::NearestReachableNode( behindPos, tf_hostage_rules::kAbilityHostage, m_edict );
			if( from >= 0 && to >= 0 )
			{
				Path *path = new Path();
				const SearchResult r = tf_nav_world::FindPath( from, to, tf_hostage_rules::kAbilityHostage, &m_blacklist, now, *path, tf_hostage_server::HostageLinkCost(), (int)pl->m_tfTeam, false );
				if( r != SearchResult::Busy )
					m_leadRouteBack = r == SearchResult::Found;
				delete path;
			}
			else
				m_leadRouteBack = false;
		}
		const LagIn in = { behind, strandedNow, m_leadRouteBack, m_leadBackTrips, now - m_leadWaitSince };
		const LagAction act = LeaderLagAction( in );
		if( now >= m_hostageLogAt && act != LagAction::GoBack )
		{
			m_hostageLogAt = now + 3.0f;
			ALERT( at_console, "TFBOTH lead-lag slot=%d action=%s lag=%.0f stranded=%d route=%d trips=%d waited=%.1f followers=%d\n", m_index, LagActionName( act ), behind, strandedNow ? 1 : 0, m_leadRouteBack ? 1 : 0, m_leadBackTrips, now - m_leadWaitSince, nf );
		}
		if( act == LagAction::Wait )
		{
			m_leadStoppedAt = now;
			Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
			return;
		}
		if( act == LagAction::GoBack )
		{
			m_leadBackTrips++;
			m_follower.Clear();
			m_leadBack = true;
			m_leadBackAt = now;
			m_leadBackPos = behindPos;
			ALERT( at_console, "TFBOTH lead-back slot=%d lag=%.0f followers=%d why=%s trip=%d\n", m_index, behind, nf, strandedNow ? "stranded" : "lag", m_leadBackTrips );
		}
	}
	else if( !lagging )
		m_leadWaitSince = -1.0f;
	if( m_leadBack && lagging && now - m_leadBackAt > kTurnBackMaxTime )
	{
		m_leadBack = false;		// this trip did not bring it in line: it is over (the next one, if any is left, is a new trip)
		m_follower.Clear();
	}
	else if( m_leadBack && lagging )
	{
		if(( behindPos - m_leadBackPos ).Length() > 200.0f )
		{
			m_follower.Clear();
			m_leadBackPos = behindPos;
		}
		m_leadStoppedAt = now;		// P15ct.5: his escorts hold while he goes back for a straggler
		WalkTo( pl, m_leadBackPos, dt, false, true );
		return;
	}
	if( m_leadBack )
	{
		m_leadBack = false;
		m_leadWaitSince = -1.0f;
		m_follower.Clear();		// the followers are near again: the route to the zone is planned anew
	}
	// P15cx.2 (H138, H158): a rescuer leads along the route the plan chose (and waits in cover while none is clear)
	if( RescueRouteStep( pl, dt ))
		return;
	if( m_through && LeadThroughStep( pl, dt, nf ))
		return;		// P15cx.6 (fix 3): the walk through a small zone
	if( !tf_hostage_server::InRescueZone( tf_hostage_server::RescuePoint( feet )))
		m_zoneEntryValid = false;
	else if( !m_zoneEntryValid )
	{
		m_zoneEntry = feet;
		m_zoneEntryValid = true;
	}
	// the zone: the nearest by the hostage's path, kept for a while
	if( m_leadZone < 0 || now - m_zoneChosenAt >= kZoneRetarget )
	{
		int best = -1;
		float bestCost = 1e30f, straightBest = 1e30f, costOf[64];
		int straight = -1;
		bool busy = false;
		const int nz = tf_hostage_server::ZoneCount();
		// P15cm.7c (H50): the rescue spot is the nearest node by ROUTE length that lies deep enough inside a zone and that a hostage can both reach and leave (the same hostage component as the leader's node),
		// not the node nearest the zone's middle; no such node (a sparse graph): just inside a zone, then in any component; then the old search to each zone's middle below
		// P15cm.7d (H51): a zone with no waypoint inside (cs_italy: a 128 u box): the stage kStageApproach picks the nearest node by route that has a clear straight walk to the zone's middle (a hostage component node within 10 m);
		// he walks the route to it, then the last stretch off the graph
		bool byNode = false, approach = false;
		int goalNode = -1;
		if( nz > 0 )
		{
			static unsigned char goalFlags[tf_nav::kMaxNodes];
			static int goalZone[tf_nav::kMaxNodes];
			const int fromNode = tf_nav_world::NearestReachableNode( feet, tf_hostage_rules::kAbilityHostage, m_edict );
			for( int stage = 0; stage < tf_hostage_server::kStageCount && fromNode >= 0 && !byNode && !busy; stage++ )
			{
				if( tf_hostage_server::MarkZoneGoals( goalFlags, goalZone, tf_nav::kMaxNodes, stage < tf_hostage_server::kStageInsideAny ? fromNode : -1, stage, now ) <= 0 )
					continue;
				if( stage == tf_hostage_server::kStageApproach && m_leadAppBan >= 0 && m_leadAppBan < tf_nav::kMaxNodes && now < m_leadAppBanUntil )
					goalFlags[m_leadAppBan] = 0;		// an approach node whose last stretch failed a moment ago is not tried again yet
				Path *path = new Path();
				const SearchResult r = tf_nav_world::FindPathToAny( fromNode, goalFlags, tf_hostage_rules::kAbilityHostage, &m_blacklist, now, *path, tf_hostage_server::HostageLinkCost(), (int)pl->m_tfTeam );
				if( r == SearchResult::Busy )
					busy = true;
				if( r == SearchResult::Found && path->count > 0 )
				{
					goalNode = path->nodes[path->count - 1];
					best = goalZone[goalNode];
					bestCost = path->cost;
					byNode = best >= 0;
					approach = byNode && stage == tf_hostage_server::kStageApproach;
					if( byNode && m_leadGoalNode >= 0 && m_leadGoalNode != goalNode && m_leadGoalNode < tf_nav::kMaxNodes && goalFlags[m_leadGoalNode] )
					{
						// two near-equal spots made the leader turn back and forth: the spot he walks to stays unless the other is clearly nearer
						Path *cur = new Path();
						const SearchResult rc = tf_nav_world::FindPath( fromNode, m_leadGoalNode, tf_hostage_rules::kAbilityHostage, &m_blacklist, now, *cur, tf_hostage_server::HostageLinkCost(), (int)pl->m_tfTeam, false );
						// P15cm.7d: on the last stretch off the graph (he walked past the approach node and the nearest node is another one now: the log showed 66 <-> 67 every 4 s, path 0) he never switches; before it,
						// the other spot must be nearer by more than a slack as well
						const bool stay = m_leadApproach && m_leadAppReached;
						if( rc == SearchResult::Found && ( stay || bestCost > cur->cost * kZoneSwitchFactor - kZoneSwitchSlack ))
						{
							goalNode = m_leadGoalNode;
							best = goalZone[goalNode];
							bestCost = cur->cost;
						}
						delete cur;
					}
				}
				delete path;
			}
		}
		for( int z = 0; z < nz && z < 64 && !byNode; z++ )
		{
			costOf[z] = -1.0f;
			Vector pt;
			if( !tf_hostage_server::ZonePoint( z, pt ))
				continue;
			const float sd = ( pt - feet ).Length();
			if( sd < straightBest )
			{
				straightBest = sd;
				straight = z;
			}
			const int from = tf_nav_world::NearestReachableNode( feet, tf_hostage_rules::kAbilityHostage, m_edict );
			const int to = tf_bot_nav::NodeNearPoint( pt, 300.0f, m_edict );
			if( from < 0 || to < 0 )
				continue;
			Path *path = new Path();
			const SearchResult r = tf_nav_world::FindPath( from, to, tf_hostage_rules::kAbilityHostage, &m_blacklist, now, *path, tf_hostage_server::HostageLinkCost(), (int)pl->m_tfTeam, false );
			if( r == SearchResult::Busy )
				busy = true;
			if( r == SearchResult::Found )
				costOf[z] = path->cost;
			if( r == SearchResult::Found && path->cost < bestCost )
			{
				bestCost = path->cost;
				best = z;
			}
			delete path;
		}
		if( busy && best < 0 )
		{
			// the search budget of this frame is spent: keep going (or stand one tick) and choose again next tick
			if( m_leadZone < 0 )
			{
				Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
				return;
			}
			best = m_leadZone;
			bestCost = -1.0f;
		}
		else if( !byNode && best >= 0 && m_leadZone >= 0 && m_leadZone < nz && m_leadZone < 64 && best != m_leadZone && costOf[m_leadZone] >= 0.0f && bestCost > costOf[m_leadZone] * kZoneSwitchFactor )
		{
			best = m_leadZone;		// the other zone is not clearly nearer (two near-equal zones made the leader turn back and forth)
			bestCost = costOf[m_leadZone];
		}
		const bool byPath = best >= 0 && bestCost >= 0.0f;
		if( best < 0 && m_leadZone >= 0 )
		{
			best = m_leadZone;		// no route found this time (a probe from the feet that found no node, a search with no result): the chosen zone stays
			bestCost = -1.0f;
		}
		if( best < 0 )
			best = straight;		// no hostage route to any zone: the straight nearest (the plans then fail and the leader waits: no ladder, no impossible jump)
		if( best != m_leadZone || ( byNode && goalNode != m_leadGoalNode ))
		{
			ALERT( at_console, "TFBOTH lead slot=%d zone=%d by=%s path=%.0f followers=%d abilities=0x%x lag=%.0f node=%d\n", m_index, best, approach ? "approach" : ( byNode ? "route" : ( byPath ? "path" : ( nz ? "straight-no-route" : "none" ))), byPath ? bestCost : -1.0f, nf, (unsigned)m_planMask, lag, byNode ? goalNode : -1 );
			m_follower.Clear();
		}
		if( approach && ( goalNode != m_leadGoalNode || !m_leadApproach ))
		{
			m_leadAppReached = false;
			m_leadAppAt = now;
		}
		m_leadZone = best;
		m_zoneChosenAt = now;
		m_leadByNode = byNode;
		m_leadApproach = approach;
		m_leadGoalNode = byNode ? goalNode : -1;
		if( approach )
		{
			// the route to the approach node, then the spot in the zone on the side away from it (the followers come in behind him)
			m_leadAppFloor = tf_nav_world::ToVector( tf_nav_world::Graph().At( goalNode ).floor );
			Vector middle;
			tf_hostage_server::ZonePoint( best, middle );
			const float mid[3] = { middle.x, middle.y, middle.z }, toward[2] = { m_leadAppFloor.x - middle.x, m_leadAppFloor.y - middle.y };
			float spot[3];
			tf_hostage_rules::ApproachSpot( mid, toward, tf_hostage_server::ZoneHalfWidth( best ), spot );
			m_leadPoint = Vector( spot[0], spot[1], spot[2] );
		}
		else if( byNode )
			m_leadPoint = tf_nav_world::ToVector( tf_nav_world::Graph().At( goalNode ).floor );		// P15cm.7c: the spot itself, deep enough inside the zone for the followers behind him
		else if( best >= 0 )
		{
			tf_hostage_server::ZonePoint( best, m_leadPoint );
			// each leader waits at his own spot of the zone (by his slot): two leaders on the same point blocked the followers of each other
			const float half = tf_hostage_server::ZoneHalfWidth( best );
			const float r = half * kZoneSpotShare < kZoneSpotMax ? half * kZoneSpotShare : kZoneSpotMax;
			const float a = (float)( m_index * 47 % 360 ) / kRad2Deg;
			if( r > 8.0f )
				m_leadPoint = m_leadPoint + Vector( cosf( a ) * r, sinf( a ) * r, 0.0f );
		}
	}
	if( m_leadZone < 0 )
	{
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	}
	const float flat = ( m_leadPoint - feet ).Length2D();
	const Vector hostagePt = tf_hostage_server::RescuePoint( feet );		// P15cm.7d: the height of a hostage's origin, as the rescue test itself (the box is 3D)
	const bool deepEnough = m_leadByNode && !m_leadApproach && tf_hostage_server::ZoneDepth( hostagePt ) >= tf_hostage_server::ZoneStopDepth( m_leadZone );		// P15cm.7c: another leader on the spot does not keep him walking
	if( m_leadApproach && !m_leadAppReached )
	{
		// P15cm.7d (H51): the route ends at the approach node; he stands on it (or already in the zone) before the last stretch
		if(( m_leadAppFloor - feet ).Length2D() < 40.0f && fabsf( m_leadAppFloor.z - feet.z ) < 60.0f )
		{
			m_leadAppReached = true;
			m_leadAppAt = now;
			ALERT( at_console, "TFBOTH lead-approach slot=%d at-node=%d zone=%d flat-to-spot=%.0f\n", m_index, m_leadGoalNode, m_leadZone, flat );
		}
		else if( tf_hostage_server::InRescueZone( hostagePt ) && flat < 160.0f )
			m_leadAppReached = true;
		else
		{
			WalkTo( pl, m_leadAppFloor, dt, false, false );
			return;
		}
	}
	if( m_leadApproach && m_leadAppReached && now - m_leadAppAt > kApproachStretchMax && !tf_hostage_server::InRescueZone( hostagePt ))
	{
		// the straight stretch did not bring him into the box in time (a door, a body, a step): this node is banned for a while and the spot is chosen again
		ALERT( at_console, "TFBOTH lead-approach-fail slot=%d node=%d zone=%d flat-to-spot=%.0f\n", m_index, m_leadGoalNode, m_leadZone, flat );
		m_leadAppBan = m_leadGoalNode;
		m_leadAppBanUntil = now + 30.0f;
		m_leadApproach = m_leadAppReached = false;
		m_zoneChosenAt = -100.0f;
		m_leadGoalNode = -1;
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	}
	if( tf_hostage_server::InRescueZone( hostagePt ) && ( flat < kZoneStandDist || deepEnough ))
	{
		m_leadStoppedAt = now;
		if( nf > 0 && NewRescueRules() && LeadThroughBegin( pl, nf ) && LeadThroughStep( pl, dt, nf ))
			return;		// P15cx.6 (fix 3): the file of followers does not fit the zone: the leader walks through it
		// at the middle of the zone (or deep enough inside it): the followers come in (1.5 to 3 m behind him, so well inside) and are rescued; the leader waits for them
		if( now >= m_hostageLogAt )
		{
			m_hostageLogAt = now + 2.0f;
			ALERT( at_console, "TFBOTH lead-wait slot=%d in-zone followers=%d lag=%.0f\n", m_index, nf, lag );
		}
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	}
	if( m_leadApproach && m_leadAppReached )
	{
		WalkTo( pl, m_leadPoint, dt, true, false );		// P15cm.7d: the last stretch off the graph, straight
		return;
	}
	WalkTo( pl, m_leadPoint, dt, flat < 160.0f && fabsf( m_leadPoint.z - feet.z ) < 60.0f, flat >= 160.0f );
}

// ==== P15cv.5 (H127): the Rebel bots of a hostage round: holders shoot a hostage in sight, hunters go for the hostages ====
namespace
{
constexpr float kHuntShootRange = 1800.0f;		// u: a Rebel shoots a hostage within this
constexpr float kMeleeCloseU = 70.0f;			// a Rebel with the knife in hand walks to this before it swings
}

// the 10 Hz goal of a Rebel holder or hunter (pure tf_bot::RebelHunterGoal / RebelShootsHostage): self-defence first (an SF player within 15 m, or one who hit the bot in the last 2 s), then a hostage in sight
// (any state, the nearest first), then a seen leader (the normal fight), then the nearest known hostage group it can reach, else Special Force
void CTfBot::HunterDecide( CBasePlayer *pl, float now )
{
	const bool holder = m_role == Role::HoldZone;
	const bool ambusher = m_role == Role::Ambush;		// P15cx.3: waits at its spot: it shoots a hostage in sight, fights a threat, never walks to a known group
	const bool ghost = tf_ghost_server::IsGhost( pl );
	const Vector eye = pl->EyePosition();
	bool sfThreat = now - m_hitAt < tf_bot::kSfThreatHitS, leaderSeen = false;
	CBaseEntity *hs[tf_hostage_server::kMaxRecords];
	const int nh = tf_hostage_server::HostageEntitiesFrame( hs, tf_hostage_server::kMaxRecords );
	for( int k = 0; k < m_pc.seenCount; k++ )
	{
		const int e = m_pc.seen[k].ent;
		CBasePlayer *p = e > 0 && e <= gpGlobals->maxClients ? (CBasePlayer *)UTIL_PlayerByIndex( e ) : nullptr;
		if( !p || !p->IsAlive() || p->m_tfTeam != tf_teams::Team::SpecialForce )
			continue;
		if(( p->pev->origin - pl->pev->origin ).Length() <= tf_bot::kSfThreatNearU )
			sfThreat = true;
		for( int i = 0; i < nh && !leaderSeen; i++ )
			if( tf_hostage_server::ControlOf( hs[i] ) == tf_hostage_control::Control::LedBySf && tf_hostage_server::ControlLeaderOf( hs[i]->entindex()) == e )
				leaderSeen = true;
	}
	// the nearest hostage this bot sees now (its own sight pass), in range, with a clear line
	int shootEnt = 0;
	float shootD = 1e30f, shootCentreD = 1e30f;
	for( int i = 0; i < nh && !ghost; i++ )
	{
		CNpcHostage *h = dynamic_cast<CNpcHostage *>( hs[i] );
		if( !h || h->pev->deadflag != DEAD_NO || h->Rescued() || h->Dying() || ( h->pev->flags & FL_KILLME ))
			continue;
		if( !tf_bot_hostage_intel::SeenNow( m_index, hs[i]->entindex(), now ))
			continue;
		const Vector hc = ( h->pev->absmin + h->pev->absmax ) * 0.5f;
		const float d = ( hc - eye ).Length();
		if( d > kHuntShootRange || d >= shootD )
			continue;
		TraceResult tr;
		UTIL_TraceLine( eye, hc, dont_ignore_monsters, ignore_glass, pl->edict(), &tr );
		if( !( tr.flFraction >= 0.99f || tr.pHit == h->edict()))
			continue;
		shootD = d;
		shootEnt = hs[i]->entindex();
		shootCentreD = ( hc - m_hostageCentre ).Length2D();
	}
	const bool shoot = tf_bot::RebelShootsHostage( holder, shootCentreD, shootEnt > 0, sfThreat );
	tf_bot::RebelGoal goal = tf_bot::RebelGoal::None;
	if( holder )
		goal = shoot ? tf_bot::RebelGoal::ShootHostage : tf_bot::RebelGoal::None;
	else
	{
		bool reach = false;
		float c[tf_bot::kMaxHostageGroups][3];
		int cnt[tf_bot::kMaxHostageGroups];
		const int ng = ambusher ? 0 : tf_bot_hostage_intel::KnownGroups( m_index, c, cnt, tf_bot::kMaxHostageGroups );
		if( !shoot && !leaderSeen && !sfThreat && ng > 0 )
			reach = ChooseKnownGroup( pl, now );
		const tf_bot::RebelGoalIn in = { shoot, leaderSeen, sfThreat, ng, reach, ambusher };
		goal = tf_bot::RebelHunterGoal( in );
	}
	m_huntHostage = goal == tf_bot::RebelGoal::ShootHostage ? shootEnt : 0;
	if( goal != m_rebelGoal || ( goal == tf_bot::RebelGoal::ShootHostage && now - m_goalLogAt > 3.0f ))
	{
		m_goalLogAt = now;
		ALERT( at_console, "TFBOTH %s slot=%d goal=%s ent=%d%s", holder ? "holder-goal" : ( ambusher ? "ambusher-goal" : "hunter" ), m_index, tf_bot::RebelGoalName( goal ), m_huntHostage, "\n" );
		if( goal == tf_bot::RebelGoal::ShootHostage && holder )
			ALERT( at_console, "TFBOTH holder-shot slot=%d ent=%d state=%d%s", m_index, shootEnt, (int)tf_hostage_server::ControlOfIndex( shootEnt ), "\n" );
		m_rebelGoal = goal;
	}
	m_huntTargetAt = now;
}

// P15cx.3 (H143): a Special Force player this bot sees now, by its own sight (this think's seen list), who leads at least one hostage; the one nearest to a rescue zone when it sees several. 0 = none.
int CTfBot::SeenSfLeader( Vector &pos )
{
	CBaseEntity *hs[tf_hostage_server::kMaxRecords];
	const int nh = tf_hostage_server::HostageEntitiesFrame( hs, tf_hostage_server::kMaxRecords );
	int best = 0;
	float bestZone = 1e30f;
	for( int k = 0; k < m_pc.seenCount; k++ )
	{
		const int e = m_pc.seen[k].ent;
		CBasePlayer *p = e > 0 && e <= gpGlobals->maxClients ? (CBasePlayer *)UTIL_PlayerByIndex( e ) : nullptr;
		if( !p || !p->IsAlive() || p->m_tfTeam != tf_teams::Team::SpecialForce )
			continue;
		bool leads = false;
		for( int i = 0; i < nh && !leads; i++ )
			if( tf_hostage_server::ControlOf( hs[i] ) == tf_hostage_control::Control::LedBySf && tf_hostage_server::ControlLeaderOf( hs[i]->entindex()) == e )
				leads = true;
		if( !leads )
			continue;
		float dz = 1e30f;
		for( int z = 0; z < tf_hostage_server::ZoneCount(); z++ )
		{
			Vector zp;
			if( tf_hostage_server::ZonePoint( z, zp ) && ( zp - p->pev->origin ).Length() < dz )
				dz = ( zp - p->pev->origin ).Length();
		}
		if( !best || dz < bestZone )
		{
			best = e;
			bestZone = dz;
			pos = p->pev->origin;
		}
	}
	return best;
}

// the nearest known hostage group (its centre) this bot can reach on the player's links; false = none (a group with no route is skipped for good this round: TFBOTH hunt-noroute)
bool CTfBot::ChooseKnownGroup( CBasePlayer *pl, float now )
{
	float c[tf_bot::kMaxHostageGroups][3];
	int cnt[tf_bot::kMaxHostageGroups];
	const int ng = tf_bot_hostage_intel::KnownGroups( m_index, c, cnt, tf_bot::kMaxHostageGroups );
	if( ng <= 0 )
	{
		m_huntGroupKey = -1;
		return false;
	}
	// keep the group being walked to while it is still a known group (no flip-flop between two groups)
	if( m_huntGroupKey >= 0 )
		for( int k = 0; k < ng; k++ )
			if(( Vector( c[k][0], c[k][1], c[k][2] ) - m_huntTarget ).Length2D() < tf_bot::kHostageGroupRadius )
			{
				m_huntTarget = Vector( c[k][0], c[k][1], c[k][2] );
				return true;
			}
	if( now - m_huntRoutedAt < 0.5f )
		return false;
	m_huntRoutedAt = now;
	const Vector feet = Feet( pl );
	bool used[tf_bot::kMaxHostageGroups] = {};
	const int from = tf_nav_world::NearestReachableNode( feet, tf_bot_nav::kMask, m_edict );
	for( int pass = 0; pass < ng; pass++ )
	{
		int best = -1;
		float bd = 1e30f;
		for( int k = 0; k < ng; k++ )
		{
			if( used[k] )
				continue;
			const Vector ck( c[k][0], c[k][1], c[k][2] );
			bool noRoute = false;
			for( int j = 0; j < m_noRouteN; j++ )
				noRoute = noRoute || ( m_noRoutePos[j] - ck ).Length2D() < tf_bot::kHostageGroupRadius;
			if( noRoute )
			{
				used[k] = true;
				continue;
			}
			const float d = ( ck - feet ).Length();
			if( d < bd )
			{
				bd = d;
				best = k;
			}
		}
		if( best < 0 )
			break;
		used[best] = true;
		const Vector ck( c[best][0], c[best][1], c[best][2] );
		const int to = tf_bot_nav::NodeNearPoint( ck, 300.0f, m_edict );
		tf_nav::SearchResult res = tf_nav::SearchResult::NoPath;
		if( from >= 0 && to >= 0 )
		{
			tf_nav::Path *path = new tf_nav::Path();
			res = tf_nav_world::FindPath( from, to, tf_bot_nav::kMask, &m_blacklist, now, *path );
			delete path;
		}
		if( res == tf_nav::SearchResult::Busy )
			return false;		// the search budget is spent this frame: asked again soon
		if( res != tf_nav::SearchResult::Found )
		{
			if( m_noRouteN < 4 )
				m_noRoutePos[m_noRouteN++] = ck;
			ALERT( at_console, "TFBOTH hunt-noroute slot=%d group=%d at=%.0f,%.0f%s", m_index, best, ck.x, ck.y, "\n" );
			continue;
		}
		// the newest place the bot knows within the group says how it knows it (the start place, a sighting, a sound)
		int src = 0;
		float age = 0.0f, newest = -1.0f;
		int ent = 0;
		for( int i = 0; i < tf_bot_hostage_intel::Count( m_index ); i++ )
		{
			const tf_bot_hostage_intel::Entry *e = tf_bot_hostage_intel::At( m_index, i );
			if( !e || !e->valid || e->gone || ( Vector( e->pos[0], e->pos[1], e->pos[2] ) - ck ).Length2D() > tf_bot::kHostageGroupRadius )
				continue;
			if( e->at > newest )
			{
				newest = e->at;
				src = e->source;
				ent = e->ent;
				age = now - e->at;
			}
		}
		m_huntTarget = ck;
		m_huntSource = src;
		m_huntGroupKey = best;
		m_huntNoRoute = false;
		ALERT( at_console, "TFBOTH hunt-target slot=%d group=%d dist=%.0f source=%s ent=%d%s", m_index, best, bd / 39.37f, src == 1 ? "seen" : ( src == 2 ? "heard" : "start" ), ent, "\n" );
		if( src != 0 )
			ALERT( at_console, "TFBOTH hunt-lastknown slot=%d ent=%d source=%s age=%.1f%s", m_index, ent, src == 1 ? "seen" : "heard", age, "\n" );
		return true;
	}
	m_huntNoRoute = true;
	m_huntGroupKey = -1;
	return false;
}

// aim at the hostage the goal names and fire (a semi-automatic rhythm); out of range or without a line a hunter walks toward it (a holder never leaves its area). True when this tick is decided here.
bool CTfBot::HostageShootStep( CBasePlayer *pl, float dt )
{
	CNpcHostage *h = HostageByIndex( m_huntHostage );
	if( !h )
		return false;
	const bool holder = m_role == Role::HoldZone || m_role == Role::Ambush;		// P15cx.3: an ambusher never leaves its spot for a hostage
	const Vector eye = pl->EyePosition();
	const Vector hc = ( h->pev->absmin + h->pev->absmax ) * 0.5f;
	const float dist = ( hc - eye ).Length();
	TraceResult tr;
	UTIL_TraceLine( eye, hc, dont_ignore_monsters, ignore_glass, pl->edict(), &tr );
	const bool los = tr.flFraction >= 0.99f || tr.pHit == h->edict();
	if( !los || dist > kHuntShootRange )
	{
		if( holder )
			return false;
		WalkTo( pl, HostageFeet( h ), dt, false, true );
		return true;
	}
	const bool melee = pl->m_pActiveItem && ClassOf( pl->m_pActiveItem ) == kClassMelee;
	if( melee && dist > kMeleeCloseU && !holder )
	{
		Look( pl, hc, dt, 1.5f );
		WalkTo( pl, HostageFeet( h ), dt, false, true );
		return true;
	}
	Look( pl, hc, dt, 1.5f );
	const float yr = m_viewYaw / kRad2Deg, pr = m_viewPitch / kRad2Deg;
	const Vector view( cosf( pr ) * cosf( yr ), cosf( pr ) * sinf( yr ), -sinf( pr ));
	Vector axis = hc - eye;
	if( dist > 1.0f )
		axis = axis * ( 1.0f / dist );
	const float ang = acosf( bound( -1.0f, DotProduct( view, axis ), 1.0f )) * kRad2Deg;
	const bool on = ang <= fmaxf( 3.0f, atanf( 24.0f / fmaxf( dist, 50.0f )) * kRad2Deg );
	if( melee )
	{
		// P15cz.8 (D8.6): a hunter with the knife in hand uses the same slash / stab rule as every melee attack of a bot
		const tf_melee::Def *md = tf_melee::DefFor( pl->m_pActiveItem->iWeaponID());
		MeleeFireInput mi = {};
		mi.canAim = true;
		mi.inCone = on;
		mi.frozen = tf_mode::RoundFrozen();
		mi.reach = md ? md->slashReach : 48.0f;
		mi.reachDist = tf_npc_melee::ReachDistance( tf_nav::MakeVec3( eye.x, eye.y, eye.z ), tf_nav::MakeVec3( h->pev->absmin.x, h->pev->absmin.y, h->pev->absmin.z ), tf_nav::MakeVec3( h->pev->absmax.x, h->pev->absmax.y, h->pev->absmax.z ));
		const MeleeFireOutput mo = DecideMeleeFire( mi );
		const unsigned short mb = MeleeButtons( pl, h, mi, mo, gpGlobals->time );
		m_huntTrigger = mb != 0;
		m_triggerDown = m_huntTrigger;
		Send( pl, 0.0f, 0.0f, 0.0f, ButtonsFor( 0, true, ( mb & kBtnAttack ) != 0, ( mb & kBtnAttack2 ) != 0, false, false ), dt );
		return true;
	}
	m_huntTrigger = on && !m_huntTrigger;
	m_triggerDown = m_huntTrigger;
	if( m_huntTrigger && gpGlobals->time >= m_hostageLogAt )
	{
		m_hostageLogAt = gpGlobals->time + 2.0f;
		ALERT( at_console, "TFBOTH hunt slot=%d shoots hostage=%d dist=%.0f holder=%d%s", m_index, m_huntHostage, dist, holder ? 1 : 0, "\n" );
	}
	Send( pl, 0.0f, 0.0f, 0.0f, ButtonsFor( 0, true, m_huntTrigger, false, false, false ), dt );
	return true;
}

// the top of RunTask: a Rebel bot whose goal is a hostage in sight shoots it before anything else (a ghost uses the knife: GhostHostageMove)
bool CTfBot::RebelHostageFire( CBasePlayer *pl, float dt )
{
	if( m_rebelGoal != tf_bot::RebelGoal::ShootHostage || m_huntHostage <= 0 || gpGlobals->time - m_huntTargetAt > 0.6f )
		return false;
	return HostageShootStep( pl, dt );
}

// the walk of a hunter: to the known hostage group, else toward where Special Force must come (the rescue zone)
void CTfBot::HostageHunterStep( CBasePlayer *pl, float dt )
{
	const float now = gpGlobals->time;
	if( m_rebelGoal == tf_bot::RebelGoal::ShootHostage && HostageShootStep( pl, dt ))
		return;
	const Vector feet = Feet( pl );
	if( m_rebelGoal == tf_bot::RebelGoal::KnownGroup )
	{
		if(( m_huntTarget - feet ).Length2D() < tf_bot::kGoneReachU * 0.8f && fabsf( m_huntTarget.z - feet.z ) < 80.0f )
		{
			Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );		// at the place: it looks round, the intel marks it gone after 2 s with no hostage in sight
			return;
		}
		if( now >= m_hostageLogAt )
		{
			m_hostageLogAt = now + 4.0f;
			ALERT( at_console, "TFBOTH hunt slot=%d to-group dist=%.0f source=%d%s", m_index, ( m_huntTarget - feet ).Length() / 39.37f, m_huntSource, "\n" );
		}
		WalkTo( pl, m_huntTarget, dt, false, true );
		return;
	}
	if( m_rebelGoal == tf_bot::RebelGoal::HuntSf )
	{
		// nothing is left to find: it goes where the rescue ends, the nearest rescue zone (Special Force must come there)
		Vector zp = feet;
		float bd = 1e30f;
		bool have = false;
		for( int z = 0; z < tf_hostage_server::ZoneCount(); z++ )
		{
			Vector p;
			if( !tf_hostage_server::ZonePoint( z, p ))
				continue;
			const float d = ( p - feet ).Length();
			if( d < bd )
			{
				bd = d;
				zp = p;
				have = true;
			}
		}
		if( now >= m_hostageLogAt )
		{
			m_hostageLogAt = now + 4.0f;
			ALERT( at_console, "TFBOTH hunt slot=%d hunt-sf toward-zone=%d%s", m_index, have ? 1 : 0, "\n" );
		}
		if( have && bd > 5.0f * 39.37f )
		{
			WalkTo( pl, zp, dt, false, true );
			return;
		}
	}
	Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
}

// D9.3: beyond the leash a guard does not follow a seen enemy: it walks back to its post (a guard inside its area with a knife stands). True = handled.
#ifdef TF_DEV_TESTS
extern cvar_t tf_dev_rebel_old_cvar;
#endif
#ifdef TF_DEV_TESTS
static int g_leashBackSteps = 0;
static int g_leashFireSteps = 0;
int TF_Bot_LeashFireSteps( void ) { return g_leashFireSteps; }		// P15ct.4: the walk-back frames in which the trigger was held (R4)
int TF_Bot_LeashBackSteps( void ) { return g_leashBackSteps; }		// P15cq.11: the frames in which a guard walked back because the leash did not allow the chase (tf_test_bot_hostage leash-far / leash-near)
#endif
int CTfBot::GuardLeashStep( CBasePlayer *pl, const tf_bot::Entry &te, float dt )
{
	const Vector target( te.pos.x, te.pos.y, te.pos.z );
	const float myD = ( pl->pev->origin - m_hostageCentre ).Length2D(), tD = ( target - m_hostageCentre ).Length2D();
#ifdef TF_DEV_TESTS
	if( gpGlobals->time >= m_leashEvalAt )
	{
		m_leashEvalAt = gpGlobals->time + 1.0f;
		ALERT( at_aiconsole, "TFBOTH leash-eval slot=%d my=%.1f target=%.1f allowed=%d role=%s\n", m_index, myD / 39.37f, tD / 39.37f, LeashAllowsChase( tD, myD ) ? 1 : 0, tf_bot::RoleName( m_role ));
	}
#endif
	if( LeashAllowsChase( tD, myD ))
		return 0;
	const bool melee = pl->m_pActiveItem && ClassOf( pl->m_pActiveItem ) == kClassMelee;
	if( myD <= kGuardRadius )
	{
		if( !melee )
			return 0;		// a gun fires from its post as usual
		Look( pl, target, dt, 1.0f );
		m_triggerDown = false;
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return 1;
	}
	return 2;		// P15ct.1 (R4): the walk back is made by GuardLeashMove after the fire decision
}

// P15ct.1 (R4): beyond the leash the guard walks back to its post with the view on the target; a shot the normal rules allow (`fire`: within the weapon's useful range) leaves with the walk.
// Only the chase beyond the leash is refused. Task 42 reuses it for the zone holders.
void CTfBot::GuardLeashMove( CBasePlayer *pl, const tf_bot::Entry &te, unsigned short buttons, bool fire, float dist, float dt )
{
	const Vector target( te.pos.x, te.pos.y, te.pos.z );
	const float myD = ( pl->pev->origin - m_hostageCentre ).Length2D(), tD = ( target - m_hostageCentre ).Length2D();
	if( gpGlobals->time >= m_leashLogAt )
	{
		m_leashLogAt = gpGlobals->time + 2.0f;
		ALERT( at_console, "TFBOTH leash slot=%d back dist=%.0f target=%.0f fire=%d\n", m_index, myD / 39.37f, tD / 39.37f, fire ? 1 : 0 );
	}
#ifdef TF_DEV_TESTS
	g_leashBackSteps++;
	if( fire )
		g_leashFireSteps++;
#endif
	(void)dist;
	const Vector post = m_campNode >= 0 ? tf_bot_map::Floor( m_campNode ) : m_hostageCentre;
	const Face saved = m_face;
	m_face.on = true;
	m_face.ent = m_targetEnt;
	m_face.pos = target;
	m_triggerDown = fire;
	if( fire )
		m_extraButtons |= buttons;
	WalkTo( pl, post, dt, false, true );
	m_face = saved;
}

// D9.2: a node within 15 m of the group that sees one of its entrances (cover and camp spots preferred), not one a teammate holds
int CTfBot::PickGuardPost( CBasePlayer *pl, const Vector &centre )
{
	int cand[64];
	const int n = tf_nav_world::Graph().NearestCandidates( tf_nav_world::FromVector( centre ), tf_bot_nav::kMask, kGuardRadius, cand, 64 );
	// my rank among the holders / guards of this zone / group picks the entrance (they watch different ways in)
	const bool holder = m_role == Role::HoldZone;
	int rank = 0;
	for( int i = 1; i < m_index && i < 33; i++ )
		if( holder ? tf_bot_team::HostageHoldZone( i ) == m_hostageGroup : ( tf_bot_team::HostageGuardGroup( i ) == m_hostageGroup && tf_bot_team::HostageHunt( i ) == 0 ))
			rank++;
	float zoneEntr[tf_bot::kMaxEntrances][3];
	const int ne = holder ? tf_bot_escort_routes::ZoneEntrances( m_hostageGroup, zoneEntr, tf_bot::kMaxEntrances ) : tf_bot_team::EntranceCount( m_hostageGroup );
	Vector watch = centre;
	m_guardWatchValid = false;
	if( ne > 0 )
	{
		if( holder )
		{
			watch = Vector( zoneEntr[rank % ne][0], zoneEntr[rank % ne][1], zoneEntr[rank % ne][2] );
			m_guardWatchValid = true;
		}
		else if( tf_bot_team::Entrance( m_hostageGroup, rank % ne, watch ))
			m_guardWatchValid = true;
	}
	int best = -1;
	float bestScore = -1e9f;
	for( int i = 0; i < n; i++ )
	{
		const Vector floor = tf_bot_map::Floor( cand[i] );
		if(( floor - centre ).Length2D() > kGuardRadius || fabsf( floor.z - centre.z ) > 120.0f )
			continue;
		bool camp, sniper, tT, tCt;
		tf_bot_map::NodeFlags( cand[i], camp, sniper, tT, tCt );
		float score = RANDOM_FLOAT( 0.0f, 1.0f ) + ( camp ? 1.0f : 0.0f );
		TraceResult tr;
		UTIL_TraceLine( floor + Vector( 0, 0, 64 ), watch + Vector( 0, 0, 64 ), ignore_monsters, nullptr, &tr );
		if( tr.flFraction >= 0.97f )
			score += 2.0f;
		if( tf_bot_team::CampUsed( cand[i], m_index ) || SpacingNodeTaken( pl, floor ))
			score -= 5.0f;
		if( score > bestScore )
		{
			bestScore = score;
			best = cand[i];
		}
	}
	if( best < 0 )
		best = tf_nav_world::NearestReachableNode( centre, tf_bot_nav::kMask, m_edict );
	tf_bot_team::ClaimCamp( best, m_index );
	if( best >= 0 )
	{
		const Vector f = tf_bot_map::Floor( best );
		if( holder )
			ALERT( at_console, "TFBOTH holdzone slot=%d zone=%d post=%d fromCentre=%.0f entrance=%d/%d sees=%d\n", m_index, m_hostageGroup, best, ( f - centre ).Length2D() / 39.37f, ne > 0 ? rank % ne : -1, ne, m_guardWatchValid ? 1 : 0 );
		else
			ALERT( at_console, "TFBOTH post slot=%d group=%d node=%d fromCentre=%.0f entrance=%d/%d sees=%d\n", m_index, m_hostageGroup, best, ( f - centre ).Length2D() / 39.37f, ne > 0 ? rank % ne : -1, ne, m_guardWatchValid ? 1 : 0 );
	}
	if( m_guardWatchValid )
		m_guardWatch = watch;
	return best;
}
