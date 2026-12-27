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
#include "bot/tf_bot_mission.h"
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
		m_hostageLiveAt = -1.0f;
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
		// H37: a Rebel dealt to a hostage group holds a spot near it; the others hunt as before
		const int group = tf_bot_team::HostageGuardGroup( m_index );
		Vector centre;
		const Role want = group >= 0 && tf_bot_team::HostageGroupCentre( group, centre ) ? Role::GuardHostages : Role::None;
		if( want != m_role || group != m_hostageGroup )
		{
			ALERT( at_aiconsole, "TFBOTH role slot=%d role=%s group=%d\n", m_index, tf_bot::RoleName( want ), group );
			RemoveMissionTasks();
			m_campNode = -1;
			m_role = want;
			m_hostageGroup = group;
		}
		if( want == Role::GuardHostages )
		{
			m_hostageCentre = centre;
			RemoveMissionTasks();
			m_tasks.Push( TaskStack::Make( TaskId::Camp ));
		}
		return;
	}
	if( team != Team::SpecialForce )
		return;

	if( now < m_hostageGoAt )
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
		HostageCoverStep( pl, dt );		// P15cm.7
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
		m_callJudgeAt = 0.0f;
		if( follows )
			m_callFails = 0;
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
		const float d = ( HostageFeet( h ) - feet ).Length();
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
