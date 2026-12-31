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
constexpr float kAmbushSpacing = 3.0f * 39.37f;		// P15ct.4b: two hunters never hold ambush points closer than this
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

#ifdef TF_DEV_TESTS
extern cvar_t tf_dev_rebel_old_cvar;
static bool tf_dev_rebel_old_on( void ) { return tf_dev_rebel_old_cvar.value > 0.0f; }
#else
static bool tf_dev_rebel_old_on( void ) { return false; }
#endif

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
		m_huntLeader = m_huntHostage = m_strayEnt = m_strayPhase = 0;
		m_huntPick = HuntPick::None;
		m_guardWatchValid = false;
		m_ambushValid = m_ambushArrived = false;
		m_ambushKey = -1;
		m_ambushBadN = 0;
		m_ambushNoHostageN = 0;
		m_ambushArrivedAt = -1.0f;
		m_huntPhase = tf_bot::HuntPhase::Ambush;
		m_hostageLiveAt = -1.0f;
		m_flankWaited = 0.0f;		// P15ct.5
		m_flankWaitSince = -1.0f;
		m_flankPaceState = -1;
		m_flankerPush = false;
		m_leadFightSeenAt = -100.0f;
		SetPlanMode( false );
	}
	if( f.phase != Phase::Live || !pl->IsAlive())
	{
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
		// P15ct.4 (H87, H88): the team split the Rebel bots once: a holder holds a rescue zone from a post (Role::HoldZone), a hunter goes out along the escort route to an ambush and, while a hostage is led
		// by Special Force, chases the leader (Role::HuntRescue). Only a hunter with no enemy in sight takes a Lost or Escaping-alone hostage home. (The P15cq.9 guard of a hostage group stays for tf_dev_rebel_old.)
		// until the team has made the split (the escort routes are searched first, a second or two) a Rebel bot stands where it spawned, it does not roam
		if( !tf_bot_team::HostageSplitDone() && f.hostagesAlive > 0 && now - m_hostageLiveAt < 8.0f && !tf_ghost_server::IsGhost( pl ) && !tf_dev_rebel_old_on())
		{
			if( m_role != Role::None )
				m_role = Role::None;
			RemoveMissionTasks();
			m_tasks.Push( TaskStack::Make( TaskId::Camp ));
			return;
		}
		const int zone = tf_bot_team::HostageHoldZone( m_index );
		const bool hunter = tf_bot_team::HostageHunter( m_index );
		const int hunt = hunter ? tf_bot_team::HostageHunt( m_index ) : 0;
		int hgroup = -1;
		const int hroute = hunter ? tf_bot_team::HostageHuntRoute( m_index, hgroup ) : -1;
		int group = tf_bot_team::HostageGuardGroup( m_index );
		Vector centre;
		bool haveCentre = false;
		Role want = Role::None;
		if( zone >= 0 )
		{
			haveCentre = tf_hostage_server::ZonePoint( zone, centre );
			want = haveCentre ? Role::HoldZone : Role::None;
			group = zone;
		}
		else if( hunter )
		{
			want = Role::HuntRescue;
			group = hgroup;
		}
		else if( group >= 0 && tf_bot_team::HostageGroupCentre( group, centre ))
		{
			haveCentre = true;
			want = Role::GuardHostages;
		}
		const int ambushKey = hunter ? hgroup * 8 + hroute : -1;
		if( want != m_role || group != m_hostageGroup || hunt != m_huntLeader || ambushKey != m_ambushKey )
		{
			ALERT( at_console, "TFBOTH role slot=%d role=%s group=%d hunt=%d zone=%d%s", m_index, tf_bot::RoleName( want ), group, hunt, zone, "\n" );
			RemoveMissionTasks();
			m_campNode = -1;
			m_guardWatchValid = false;
			m_role = want;
			m_hostageGroup = group;
			m_huntLeader = hunt;
			m_huntPhase = tf_bot::HunterPhaseFor( hunt );
			m_huntPick = HuntPick::None;
			m_strayEnt = 0;
			m_strayPhase = 0;
			m_moveCap = 0.0f;
			m_follower.Clear();
			if( ambushKey != m_ambushKey )
			{
				m_ambushKey = ambushKey;
				m_ambushValid = false;
				m_ambushArrived = false;
				m_ambushBadN = 0;
				m_ambushNoHostageN = 0;
				m_ambushArrivedAt = -1.0f;
			}
			SetPlanMode( false );		// the plan mode is the hunter's ambush walk only (ChooseAmbush sets it)
			if( want == Role::HuntRescue && hunt > 0 )
				ALERT( at_console, "TFBOTH hunt slot=%d leader=%d role=hunt-rescue\n", m_index, hunt );
		}
		if( haveCentre )
			m_hostageCentre = centre;
		// H79 (P15ct.4, H88): a hunter with no enemy in sight takes a Lost or Escaping-alone hostage it sees within its ambush area + 20 m home
		auto scanStray = [&]( const Vector &area )
		{
			if( m_strayEnt != 0 || m_pc.seenCount != 0 || now - m_lastSeenAt < kStrayQuietS || now - m_strayAt < 1.0f )
				return;
			m_strayAt = now;
			CBaseEntity *ents[tf_hostage_server::kMaxRecords];
			const int nh = tf_hostage_server::HostageEntitiesFrame( ents, tf_hostage_server::kMaxRecords );
			int best = 0;
			float bd = 1e30f;
			for( int i = 0; i < nh; i++ )
			{
				const tf_hostage_control::Control c = tf_hostage_server::ControlOf( ents[i] );
				if( c != tf_hostage_control::Control::Lost && c != tf_hostage_control::Control::EscapingAlone )
					continue;
				CNpcHostage *h = dynamic_cast<CNpcHostage *>( ents[i] );
				if( !h )
					continue;
				if(( HostageFeet( h ) - area ).Length2D() > kGuardRadius + kStrayReach )
					continue;
				TraceResult tr;
				UTIL_TraceLine( pl->EyePosition(), ( h->pev->absmin + h->pev->absmax ) * 0.5f, ignore_monsters, ignore_glass, pl->edict(), &tr );
				if( tr.flFraction < 0.99f )
					continue;		// not in sight
				bool taken = false;
				for( int b = 1; b <= gpGlobals->maxClients && !taken; b++ )
				{
					CTfBot *mate = b != m_index ? tf_bot_manager::Find( b ) : nullptr;
					taken = mate && mate->StrayEnt() == ents[i]->entindex();
				}
				const float d = ( HostageFeet( h ) - Feet( pl )).Length();
				if( !taken && d < bd )
				{
					bd = d;
					best = ents[i]->entindex();
				}
			}
			if( best )
			{
				m_strayEnt = best;
				m_strayPhase = 0;
				m_strayWaitSince = -1.0f;
				m_strayStartAt = now;
				m_callEnt = 0;
				m_callFails = 0;
				m_callJudgeAt = 0.0f;
				ALERT( at_console, "TFBOTH stray slot=%d ent=%d fetch dist=%.0f\n", m_index, best, bd );
			}
		};
		if( want == Role::HuntRescue )
		{
			if( hunt > 0 )
			{
				SetPlanMode( false );
				HunterDecide( pl, now );
			}
			else
			{
				if( !m_ambushValid )
					ChooseAmbush( pl, hgroup, hroute );
				scanStray( m_ambushPos );
			}
			RemoveMissionTasks();
			m_tasks.Push( TaskStack::Make( TaskId::MoveToPosition ));
			return;
		}
		if( want == Role::HoldZone || want == Role::GuardHostages )
		{
			if( want == Role::GuardHostages )
				scanStray( centre );		// the pre-P15ct.4 guard (tf_dev_rebel_old only): H79 by any guard
			RemoveMissionTasks();
			m_tasks.Push( TaskStack::Make( m_strayEnt ? TaskId::MoveToPosition : TaskId::Camp ));
		}
		return;
	}
	if( team != Team::SpecialForce )
		return;

	// P15ct.5 (H89, H110 to H112): the escort plan of this round gives this bot a role at once (no start spread: the callers call from the first live tick)
	namespace fs = tf_bot_flank_server;
	const bool planOn = fs::Escorting();
	const fs::Role planRole = planOn ? fs::RoleOf( m_index ) : fs::Role::None;
	if( now < m_hostageGoAt && !( planOn && planRole != fs::Role::None ))
		return;		// the first seconds of the round: this bot has not set off yet (see kStartSpreadS)
	// Special Force: what a player sees of every hostage, plus what the bot itself learned
	HostageView v[tf_hostage_server::kMaxRecords];
	const int n = tf_hostage_server::Snapshot( v, tf_hostage_server::kMaxRecords, pl );
	const Vector feet = Feet( pl );
	if( now - m_hostagePathAt >= kUnreachableForgetS )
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
		if( hp && !v[i].following && !v[i].unreachable && now - hp->at >= 3.0f && refreshed < 1 )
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
					cost = path->cost;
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
				else if( planRole == fs::Role::Leader )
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
	const HostageOut o = DecideHostageTask( s, v, n, kCallStand );
	Role role = Role::None;
	if( o.task == HostageTask::LeadOut )
		role = Role::LeadOut;
	else if( o.task == HostageTask::GoTo || o.task == HostageTask::Call || o.task == HostageTask::Return )
		role = Role::Rescue;
	else if( o.task == HostageTask::Hunt && CoverLeader() != nullptr )
		role = Role::Rescue;		// P15cm.7: nothing left to rescue and a teammate leads hostages out: cover him instead of hunting alone (HostageCoverStep); decided before the change test, or the walk is cleared every tick
	else if( planOn && o.task == HostageTask::Hunt )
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
		if( o.targetEnt != m_hostageEnt || role != m_role )
			m_follower.Clear();		// another goal: plan again
	}
	m_hostageTask = o.task;
	m_hostageEnt = o.targetEnt;
	m_followers = o.followers;
	if( role != Role::LeadOut )
	{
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
	if( m_hostageTask == HostageTask::Call )
	{
		HostageCallStep( pl, dt );
		return;
	}
	// GoTo and Return: a walk to the hostage; the last 2 m straight when nothing is in the way
	if( now - m_gotoLastAt > 1.0f )
		m_gotoBestAt = now;		// another task ran (a fight): the clock starts again
	m_gotoLastAt = now;
	const float left = m_follower.Active() ? m_follower.RemainingLength( tf_nav_world::Graph(), tf_nav_world::FromVector( feet )) : flat;	// the way left (a detour does not shrink the straight distance)
	if( m_gotoEnt != m_hostageEnt )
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
	if( !los || dist > kCallStand + 16.0f )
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
			m_callFails = 0;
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

// ==== P15cq.9: the Rebel defence of a hostage round (H63 to H65, H78, H79) ====
namespace
{
constexpr float kHuntShootRange = 1800.0f;		// u: a hunter shoots a hostage within this
constexpr float kHuntArriveDist = 3.0f * 39.37f;	// a hunter stops within this of a leader it does not see
constexpr float kStrayGiveUpS = 90.0f;			// a stray trip that does not end by itself is given up after this
}

// the 10 Hz pick of a hunter: the Special Force leader, or the hostage he leads (tf_bot::HunterPick)
void CTfBot::HunterDecide( CBasePlayer *pl, float now )
{
	CBasePlayer *lp = (CBasePlayer *)UTIL_PlayerByIndex( m_huntLeader );
	m_huntHostage = 0;
	if( !lp || !lp->IsAlive())
	{
		m_huntPick = HuntPick::None;
		return;
	}
	const Vector eye = pl->EyePosition();
	CBaseEntity *ents[tf_hostage_server::kMaxRecords];
	const int nh = tf_hostage_server::HostageEntitiesFrame( ents, tf_hostage_server::kMaxRecords );
	float pfeet[tf_hostage_server::kMaxRecords][3], pheight[tf_hostage_server::kMaxRecords];
	int np = 0;
	CNpcHostage *led = nullptr;
	float ledD = 1e30f;
	for( int i = 0; i < nh; i++ )
	{
		CNpcHostage *h = dynamic_cast<CNpcHostage *>( ents[i] );
		if( !h )
			continue;
		const tf_hostage_control::Control c = tf_hostage_server::ControlOf( ents[i] );
		const Vector hf = HostageFeet( h );
		if( c == tf_hostage_control::Control::LedBySf )
		{
			if( tf_hostage_server::ControlLeaderOf( ents[i]->entindex()) != m_huntLeader )
				continue;
			const float d = ( hf - Feet( pl )).Length();
			if( d < ledD )
			{
				ledD = d;
				led = h;
			}
		}
		else if( tf_bot::RebelProtects( c ) && np < tf_hostage_server::kMaxRecords )
		{
			pfeet[np][0] = hf.x;
			pfeet[np][1] = hf.y;
			pfeet[np][2] = hf.z;
			pheight[np++] = h->pev->maxs.z - h->pev->mins.z;
		}
	}
	HuntPickIn in = { false, false, false, 1e9f };
	bool seesLeader = false;
	for( int k = 0; k < m_pc.seenCount; k++ )
		if( m_pc.seen[k].ent == m_huntLeader )
			seesLeader = true;
	if( seesLeader )
	{
		const Vector lc = lp->pev->origin;
		const float d = ( lc - eye ).Length();
		const float a[3] = { eye.x, eye.y, eye.z }, b[3] = { lc.x, lc.y, lc.z };
		in.leaderShootable = !tf_bot::HostageInLineOfFire( a, b, pfeet, pheight, np, nullptr, tf_bot::HostageAimMargin( d, tf_bot_perception::AimConeFor( pl, d, 2.0f, false )));
	}
	if( led )
	{
		m_huntHostage = led->entindex();
		const Vector hc = ( led->pev->absmin + led->pev->absmax ) * 0.5f;
		const float d = ( hc - eye ).Length();
		TraceResult tr;
		UTIL_TraceLine( eye, hc, dont_ignore_monsters, ignore_glass, pl->edict(), &tr );
		const bool seen = d <= kHuntShootRange && ( tr.flFraction >= 0.99f || tr.pHit == led->edict());
		const float a[3] = { eye.x, eye.y, eye.z }, b[3] = { hc.x, hc.y, hc.z };
		in.hostageShootable = seen && !tf_bot::HostageInLineOfFire( a, b, pfeet, pheight, np, nullptr, tf_bot::HostageAimMargin( d, tf_bot_perception::AimConeFor( pl, d, 2.0f, false )));
		const tf_round_rules::HostageCounts cnt = tf_hostage_server::Counts();
		in.lastHostageWins = cnt.alive == 1 && cnt.rescued == 0;
		in.hostageZoneDist = tf_hostage_server::ZoneDistance( HostageFeet( led ));
	}
	const HuntPick pick = HunterPick( in );
	if( pick != m_huntPick )
	{
		ALERT( at_console, "TFBOTH hunt slot=%d leader=%d pick=%s why=%s\n", m_index, m_huntLeader, HuntPickName( pick ),
			pick == HuntPick::Hostage ? ( in.lastHostageWins ? "last-wins" : "zone" ) : ( pick == HuntPick::Leader ? "leader" : "none" ));
		m_huntPick = pick;
	}
	m_huntTargetAt = now;
}

// aim at the led hostage and fire (a semi-automatic rhythm); out of range or without a line it walks toward it. True when this tick is decided here.
bool CTfBot::HostageShootStep( CBasePlayer *pl, float dt )
{
	CNpcHostage *h = HostageByIndex( m_huntHostage );
	if( !h || m_huntPick != HuntPick::Hostage )
		return false;
	const Vector eye = pl->EyePosition();
	const Vector hc = ( h->pev->absmin + h->pev->absmax ) * 0.5f;
	const float dist = ( hc - eye ).Length();
	TraceResult tr;
	UTIL_TraceLine( eye, hc, dont_ignore_monsters, ignore_glass, pl->edict(), &tr );
	const bool los = tr.flFraction >= 0.99f || tr.pHit == h->edict();
	if( !los || dist > kHuntShootRange )
	{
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
	m_huntTrigger = on && !m_huntTrigger;
	m_triggerDown = m_huntTrigger;
	if( m_huntTrigger && gpGlobals->time >= m_hostageLogAt )
	{
		m_hostageLogAt = gpGlobals->time + 2.0f;
		ALERT( at_console, "TFBOTH hunt slot=%d shoots hostage=%d dist=%.0f\n", m_index, m_huntHostage, dist );
	}
	Send( pl, 0.0f, 0.0f, 0.0f, ButtonsFor( 0, true, m_huntTrigger, false, false, false ), dt );
	return true;
}

// the walk of a hunter: to the leader's server-known position (the bot exemption: bots may know positions), the hostage shot when the pick says so
void CTfBot::HostageHunterStep( CBasePlayer *pl, float dt )
{
	const float now = gpGlobals->time;
	if( m_huntLeader <= 0 )
	{
		// P15ct.4: no hostage is led by Special Force: a stray trip (H88) or the walk to, and the wait at, the ambush point
		if( m_strayEnt )
			GuardStrayMove( pl, dt );
		else
			HunterAmbushStep( pl, dt );
		return;
	}
	if( m_huntPick == HuntPick::Hostage && HostageShootStep( pl, dt ))
		return;
	CBasePlayer *lp = (CBasePlayer *)UTIL_PlayerByIndex( m_huntLeader );
	if( !lp || !lp->IsAlive())
	{
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	}
	const Vector feet = Feet( pl ), lf = Feet( lp );
	if(( lf - feet ).Length2D() < kHuntArriveDist && fabsf( lf.z - feet.z ) < 80.0f )
	{
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );		// at the leader and not seeing him: the next sighting is fought
		return;
	}
	if( now - m_huntMoveAt > 1.0f )
		m_follower.Clear();		// the leader moves: plan to where he stands now
	m_huntMoveAt = now;
	if( now >= m_hostageLogAt )
	{
		m_hostageLogAt = now + 4.0f;
		ALERT( at_console, "TFBOTH hunt slot=%d chase leader=%d dist=%.0f\n", m_index, m_huntLeader, ( lf - feet ).Length());
	}
	WalkTo( pl, lf, dt, false, true );
}

// P15ct.4: the ambush point of a hunter: the route point 15-30 m of path from the hostages (cover preferred, tf_bot::AmbushIndex); a hunter whose group has no escort route ambushes from cover within 15 m of the group
void CTfBot::ChooseAmbush( CBasePlayer *pl, int group, int route )
{
	// the ambush point must be a node this bot can walk to (its own links, not the hostage's): try the route's point, then the points left on the route, then the group's other routes
	const float now = gpGlobals->time;
	Vector centre;
	const bool haveCentre = tf_bot_team::HostageGroupCentre( group, centre );
	float p[3];
	int node = -1;
	bool found = false, byRoute = false, busy = false, hostageWalk = false;
	int bad[16], nbad = 0;
	for( int i = 0; i < m_ambushBadN && nbad < 16; i++ )
		bad[nbad++] = m_ambushBad[i];
	const int routes = tf_bot_escort_routes::RouteCount( group );
	// the hunter first walks the ways a hostage can walk (the escort routes: no ladder, no swim, no long drop; bots stall on ladders), from its spawn; only when no point is reachable that way the player's own links
	for( int pass = 0; pass < 2 && !found && !busy; pass++ )
	{
		const tf_nav::AbilityMask mask = pass == 0 ? tf_hostage_rules::kAbilityHostage : tf_bot_nav::kMask;
		const tf_nav::ILinkCost *cost = pass == 0 ? tf_hostage_server::HostageLinkCost() : nullptr;
		const int from = tf_nav_world::NearestReachableNode( Feet( pl ), mask, m_edict );
		const int fromComp = pass == 0 && from >= 0 ? tf_hostage_server::HostageComponent( from, now ) : -1;
		int searches = 0;
		for( int step = 0; step < routes * 8 && !found && !busy && from >= 0; step++ )
		{
			const int r = ( route + step / 8 ) % routes;
			if( !tf_bot_escort_routes::AmbushPoint( group, r, p, &node, bad, nbad ))
				continue;
			if( tf_bot_team::CampNear( tf_bot_map::Floor( node ), m_index, kAmbushSpacing ))
			{
				if( nbad < 16 )
					bad[nbad++] = node;		// another hunter holds a point within 3 m: it would stand in this one's way (two bodies on one point were the cs_italy no-progress)
				continue;
			}
			if( pass == 0 )
			{
				bool known = false;
				for( int k = 0; k < m_ambushNoHostageN && !known; k++ )
					known = m_ambushNoHostage[k] == node;
				if( known || ( fromComp >= 0 && tf_hostage_server::HostageComponent( node, now ) != fromComp ))
				{
					if( nbad < 16 )
						bad[nbad++] = node;		// another hostage component, or found unreachable before: no search
					continue;
				}
			}
			if( ++searches > 4 )
			{
				busy = true;		// at most 4 searches per call: the rest next tick
				break;
			}
			tf_nav::Path *path = new tf_nav::Path();
			const tf_nav::SearchResult res = tf_nav_world::FindPath( from, node, mask, &m_blacklist, now, *path, cost, (int)pl->m_tfTeam, false );
			delete path;
			if( res == tf_nav::SearchResult::Busy )
			{
				busy = true;
				break;
			}
			if( res == tf_nav::SearchResult::Found )
			{
				found = true;
				byRoute = true;
				hostageWalk = pass == 0;
				m_ambushPos = Vector( p[0], p[1], p[2] );
				if( r != route )
					ALERT( at_console, "TFBOTH ambush slot=%d route=%d unreachable: took route %d" "\n", m_index, route + 1, r + 1 );
			}
			else
			{
				if( pass == 0 && m_ambushNoHostageN < 24 )
					m_ambushNoHostage[m_ambushNoHostageN++] = node;
				ALERT( at_aiconsole, "TFBOTH ambush slot=%d route=%d node=%d not reachable from node %d (%s links): another point" "\n", m_index, r + 1, node, from, pass == 0 ? "hostage" : "player" );
				if( nbad < 16 )
					bad[nbad++] = node;
			}
		}
		if( !found && !busy )
			nbad = m_ambushBadN;		// the second pass starts from the persistent no-progress list only
	}
	if( busy )
		return;		// the search budget is spent this frame: asked again at the next decision
	if( !found )
	{
		node = -1;
		if( haveCentre )
		{
			const int cn = PickCamp( pl, centre );
			node = cn >= 0 ? cn : tf_nav_world::NearestReachableNode( centre, tf_bot_nav::kMask, m_edict );
			m_ambushPos = node >= 0 ? tf_bot_map::Floor( node ) : centre;
		}
		else
			m_ambushPos = pl->pev->origin;
	}
	SetPlanMode( found && hostageWalk );		// the walk to the point uses the abilities and link view of the pass that found it
	m_ambushNode = node;
	if( node >= 0 )
		tf_bot_team::ClaimCamp( node, m_index );
	m_ambushValid = true;
	m_ambushArrived = false;
	m_ambushBest = 1e9f;
	m_ambushBestAt = now;
	m_hostageCentre = m_ambushPos;
	ALERT( at_console, "TFBOTH ambush slot=%d route=%d at=%d group=%d by=%s dist-to-hostages=%.0f\n", m_index, route + 1, node, group, byRoute ? "route" : "centre", haveCentre ? ( m_ambushPos - centre ).Length2D() / 39.37f : -1.0f );
}

// P15ct.4: a hunter with no leader to chase walks to its ambush point and waits there, the view toward the hostages (an enemy in sight is fought by the task above this walk, with no leash)
void CTfBot::HunterAmbushStep( CBasePlayer *pl, float dt )
{
	if( !m_ambushValid )
	{
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	}
	const float now = gpGlobals->time;
	const Vector feet = Feet( pl );
	const float flat = ( m_ambushPos - feet ).Length2D();
	if( flat > 48.0f || fabsf( m_ambushPos.z - feet.z ) > 80.0f )
	{
		m_ambushArrived = false;
		// P15ct.4b: no progress toward the point for 12 s: that node is dropped and the next point of the route is chosen (a node the walk cannot take)
		if( flat < m_ambushBest - 60.0f )
		{
			m_ambushBest = flat;
			m_ambushBestAt = now;
		}
		else if( now - m_ambushBestAt > 12.0f )
		{
			if( m_ambushNode >= 0 && m_ambushBadN < 4 )
				m_ambushBad[m_ambushBadN++] = m_ambushNode;
			ALERT( at_console, "TFBOTH ambush-repick slot=%d node=%d why=no-progress flat=%.0f bad=%d" "\n", m_index, m_ambushNode, flat, m_ambushBadN );
			m_ambushValid = false;
			m_follower.Clear();
			Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
			return;
		}
		WalkTo( pl, m_ambushPos, dt, false, true );
		return;
	}
	if( !m_ambushArrived )
	{
		m_ambushArrived = true;
		m_ambushArrivedAt = m_hostageLiveAt >= 0.0f ? now - m_hostageLiveAt : 0.0f;
		ALERT( at_console, "TFBOTH ambush-arrived slot=%d route=%d at=%d dist=%.0f t=%.1f" "\n", m_index, m_ambushKey >= 0 ? m_ambushKey % 8 + 1 : 0, m_ambushNode, flat, m_ambushArrivedAt );
	}
	Vector centre;
	if( tf_bot_team::HostageGroupCentre( m_hostageGroup, centre ))
		Look( pl, centre + Vector( 0, 0, 36.0f ), dt, 0.5f );
	Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
}

// H79: the guard's trip to a stray: call it (Use within 2 m, the Rebel lead of P15cq.3), lead it to its hold spot (walking when it lags), done when it is Held again
void CTfBot::GuardStrayMove( CBasePlayer *pl, float dt )
{
	const float now = gpGlobals->time;
	auto done = [&]( const char *why )
	{
		ALERT( at_console, "TFBOTH stray slot=%d ent=%d home why=%s\n", m_index, m_strayEnt, why );
		m_strayEnt = 0;
		m_strayPhase = 0;
		m_moveCap = 0.0f;
		m_leadWalking = false;
		m_hostageTask = HostageTask::None;
	};
	CNpcHostage *h = HostageByIndex( m_strayEnt );
	if( !h || now - m_strayStartAt > kStrayGiveUpS )
	{
		done( !h ? "gone" : "timeout" );
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	}
	const tf_hostage_control::Control c = h->ControlNow();
	const Vector feet = Feet( pl );
	if( c == tf_hostage_control::Control::LedByRebel && h->Leader() == pl )
	{
		if( m_strayPhase != 1 )
		{
			m_strayPhase = 1;
			m_strayWaitSince = -1.0f;
			ALERT( at_console, "TFBOTH stray slot=%d ent=%d lead\n", m_index, m_strayEnt );
		}
		const float lag = ( HostageFeet( h ) - feet ).Length();
		m_leadWalking = LeaderWalking( lag, m_leadWalking );
		m_moveCap = m_leadWalking ? tf_speed::kMinMaxSpeed : 0.0f;
		if( lag > kLeadWaitLag )
		{
			if( m_strayWaitSince < 0.0f )
				m_strayWaitSince = now;
			const LagIn in = { lag, false, false, kMaxTurnBacks, now - m_strayWaitSince };
			if( LeaderLagAction( in ) == LagAction::Wait )
			{
				Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
				return;
			}
		}
		else
			m_strayWaitSince = -1.0f;
		const Vector spot = h->HoldSpot();
		WalkTo( pl, spot, dt, ( spot - feet ).Length2D() < 160.0f, ( spot - feet ).Length2D() >= 160.0f );
		return;
	}
	if( c == tf_hostage_control::Control::Lost || c == tf_hostage_control::Control::EscapingAlone )
	{
		m_hostageEnt = m_strayEnt;
		m_hostageTask = HostageTask::Call;
		HostageCallStep( pl, dt );
		return;
	}
	done( c == tf_hostage_control::Control::Held || c == tf_hostage_control::Control::GoingHome ? "held" : "taken" );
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
#ifdef TF_DEV_TESTS
	if( tf_dev_rebel_old_cvar.value > 0.0f )
		return 0;
#endif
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
