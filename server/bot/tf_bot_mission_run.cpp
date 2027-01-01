/*
tf_bot_mission_run.cpp - Tactical Force P15o phase C: the bomb-defuse mission of one bot (CTfBot members; design 6.3)
The decision is the pure tf_bot_mission::Decide; this file turns its order into tasks and runs them: walk to the plan site, plant, camp, search, defuse,
escape the blast, fetch the dropped C4, shoot a breakable that blocks the path. It reads only the Memory (the bomb position only when the visibility rule
allowed it), the team board, the map's site table and its own player state. No mission task is ever pushed outside a live round.
Portions ported from SyPB (CCNHsK-Dev), Project SyPB/SyPB_BOT/source/basecode.cpp (RunTask: PlantBomb, DefuseBomb, Camp, EscapeFromBomb; OutOfBombTimer) @4c364fb.
SyPB is GPL-3.0 (repository) with MIT notices (files): Copyright (c) 2003-2023, by HsK-Dev Blog; Copyright (c) 2003-2009, by Yet Another POD-Bot
Development Team. MIT notice: see licenses/NOTICE.txt.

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
#include "entities/tf_planted_c4.h"
#include "tf_bomb.h"
#include "tf_bomb_rules.h"
#include "weapons/tf_weapon_registry.h"
#include "npc/tf_npc_break_server.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_chat_server.h"
#include "bot/tf_bot_map.h"
#include "bot/tf_bot_team.h"
#include "bot/tf_bot_flank_run.h"
#include "bot/tf_bot_nav.h"
#include "bot/tf_bot_steer.h"
#include "bot/tf_bot_mission.h"
#include "bot/tf_bot_dropped_bomb.h"
#include "tf_bomb_drop.h"
#include "tf_bomb_vis.h"
#include "nav/tf_navmesh_spots.h"
#include "bot/tf_bot_goals.h"
#include "bot/tf_bot_vip.h"
#include "nav/tf_nav_learn.h"
#include "nav/tf_nav_world.h"
#include "weapons/tf_speed.h"
#include <math.h>

using namespace tf_bot;

namespace
{
constexpr float kRad2Deg = 180.0f / 3.14159265f;

Vector Feet( CBasePlayer *pl ) { return pl->pev->origin + Vector( 0, 0, pl->pev->mins.z ); }

// P15ba.6: how long the (human) VIP has stood still: one anchor shared by every bot, updated once per frame; reset in a round change and outside Live
struct VipStill { int ent = -1, round = -1; Vector pos = Vector( 0, 0, 0 ); float since = 0.0f, at = -1.0f; } g_vipStill;

float VipStillFor( CBasePlayer *vip, const MissionFacts &f, float now )
{
	if( g_vipStill.at != now )
	{
		g_vipStill.at = now;
		if( vip->entindex() != g_vipStill.ent || f.round != g_vipStill.round || f.phase != Phase::Live || ( vip->pev->origin - g_vipStill.pos ).Length() > 24.0f )
		{
			g_vipStill.ent = vip->entindex();
			g_vipStill.round = f.round;
			g_vipStill.pos = vip->pev->origin;
			g_vipStill.since = now;
		}
	}
	return now - g_vipStill.since;
}

const char *GoalName( VipOrder::Goal g )
{
	static const char *const n[] = { "none", "zone", "vip", "vip-route" };
	return n[(int)g];
}

bool IsMissionTask( TaskId id )
{
	return id == TaskId::MoveToPosition || id == TaskId::Camp || id == TaskId::PlantBomb || id == TaskId::DefuseBomb || id == TaskId::EscapeFromBomb;
}
}

bool CTfBot::HasC4( CBasePlayer *pl )
{
	for( int s = 0; s < MAX_ITEM_TYPES; s++ )
		for( CBasePlayerItem *it = pl->m_rgpPlayerItems[s]; it; it = it->m_pNext )
			if( it->TF_IsBomb())
				return true;
	return false;
}

bool CTfBot::SelectC4( CBasePlayer *pl )
{
	if( pl->m_pActiveItem && pl->m_pActiveItem->TF_IsBomb())
		return true;
	for( int s = 0; s < MAX_ITEM_TYPES; s++ )
		for( CBasePlayerItem *it = pl->m_rgpPlayerItems[s]; it; it = it->m_pNext )
			if( it->TF_IsBomb())
			{
				pl->SelectItem( STRING( it->pev->classname ));
				return false;
			}
	return false;
}

void CTfBot::RemoveMissionTasks( void )
{
	m_tasks.Remove( TaskId::MoveToPosition );
	m_tasks.Remove( TaskId::Camp );
	m_tasks.Remove( TaskId::PlantBomb );
	m_tasks.Remove( TaskId::DefuseBomb );
	m_tasks.Remove( TaskId::EscapeFromBomb );
	if( m_role == Role::Fetch )
		m_tasks.Remove( TaskId::PickupItem );
}

// ---- the 10 Hz mission decision ----
void CTfBot::MissionStep( CBasePlayer *pl, float now )
{
	MissionFacts f = { false, Phase::NoMission, 0, 0.0f, 0, 0.0f };
	ITfGameMode *mode = tf_mode::Active();
	if( mode )
		mode->GetMissionFacts( f );
	if( f.hostageRound )
	{
		HostageMissionStep( pl, now, f );	// P15cm.6: the hostage rescue round (tf_bot_hostage_run.cpp)
		return;
	}
	if( m_hostageActive )
	{
		// left a hostage round (a map change keeps the object only in tests): forget the hostage orders
		m_hostageActive = false;
		m_hostageTask = tf_bot::HostageTask::None;
		SetPlanMode( false );
		m_moveCap = 0.0f;
		RemoveMissionTasks();
		m_role = Role::None;
	}
	if( f.vipRound )
	{
		VipMissionStep( pl, now, f );		// P15ba.6: before the "no bomb sites" return, the bomb table stays untouched
		return;
	}
	if( m_vipActive )
	{
		// left a VIP round (a map change keeps the object only in tests): forget the VIP orders
		m_vipActive = m_isVip = false;
		RemoveMissionTasks();
		if( m_role == Role::Hunt )
			m_tasks.Remove( TaskId::HuntEnemy );
		m_role = Role::None;
	}
	const int sites = tf_bot_map::SiteCount();
	if( !f.hasMission || sites == 0 )
	{
		if( m_role != Role::None )
		{
			RemoveMissionTasks();
			m_role = Role::None;
			m_wantC4 = false;
		}
		return;
	}
	if( f.round != m_round )
	{
		// a new round: what the bot knew and planned dies (SyPB Bot::NewRound)
		m_round = f.round;
		ClearKnowledge();
		ClearRerouteRound();		// P15cg.1: the round's avoids and vetoes end with the round
		m_role = Role::None;
		m_wantC4 = false;
		m_campNode = -1;
		m_escapeNode = -1;
		m_plantAborts = 0;
		m_relocate = false;
		m_plantLogged = m_defuseLogged = false;
		m_follower.Clear();
		m_goalNode = -1;
		m_guardNode = m_guardSeq = m_guardArrived = -1;
		m_toBomb = false;
	}
	SelfState s = {};
	s.team = pl->m_tfTeam == tf_teams::Team::Rebel ? Team::Rebel : ( pl->m_tfTeam == tf_teams::Team::SpecialForce ? Team::SpecialForce : Team::None );
	s.alive = pl->IsAlive();
	s.carriesC4 = HasC4( pl );
	s.inZone = tf_bomb::InZone( pl, nullptr );
	s.pers = m_personality;
	s.defendSite = tf_bot_team::DefendSite( m_index );
	s.shieldCarrier = ShieldCarrier();		// P15bb.6 (D6): a shield carrier leads the push, never guards
	s.hit = now - m_hitAt < 1.0f;
	s.arming = pl->m_tfPlant.arming;
	s.plantLeft = s.arming ? ( tf_bomb_rules::kArmingTime - ( now - pl->m_tfPlant.armedAt )) : 0.0f;
	float nearest = 1e9f;
	for( int i = 0; i < m_pc.seenCount; i++ )
		if( m_pc.seen[i].dist < nearest )
			nearest = m_pc.seen[i].dist;
	s.enemySeen = m_pc.seenCount > 0;
	s.enemyDist = s.enemySeen ? nearest : 0.0f;
	// a duel that lasts (the shots do not decide it: a grate, a prop, equal aim) is no reason for the carrier to stand: after 4 s he runs on
	if(( m_role == Role::Carry || m_role == Role::Rush ) && s.enemySeen && m_targetEnt >= 0 && now - m_targetSince > 4.0f && nearest > 250.0f && !s.hit )
		s.enemySeen = false;
	Vec3 bp = { 0, 0, 0 };
	const bool posKnown = m_mem.BombPos( bp );
	if( posKnown )
		m_bombPos = Vector( bp.x, bp.y, bp.z );
	TeamState t = {};
	t.sites = sites;
	t.planSite = tf_bot_team::PlanSiteFor( m_index, s.carriesC4 );		// P15bb.4: the second attack group has its own site
	t.c4Dropped = m_mem.Bomb() == BombKind::Dropped;
	t.iAmFetcher = tf_bot_team::Fetcher() == m_index;
	t.carrierIsBot = tf_bot_team::CarrierIsBot();
	t.iAmDefuser = tf_bot_team::IsDefuser( m_index );
	t.iAmDropGuard = tf_bot_team::IsDropGuard( m_index );		// P15cf.1
	t.dropGivenUp = tf_bot_team::DropGivenUp();
	t.travelToBomb = tf_bot_team::TravelToBomb( m_index );
	// a defuse in progress is not given up while it can still finish before the blast
	if( m_defuseLogged && m_role == Role::Defuse )
	{
		s.defuseLeft = fmaxf( 0.0f, tf_bomb_rules::kDefuseTime - ( now - m_defuseStartAt ));
		t.travelToBomb = 0.0f;
	}
	// the blast: seconds to get out of the radius (a straight-line estimate x 1.4 of the path), only with a known bomb position
	if( posKnown && f.bombState == 1 )
	{
		const float out = tf_bomb::BombRadius() + 120.0f - ( pl->pev->origin - m_bombPos ).Length();
		m_escapeTime = EscapeTime( out > 0.0f ? out * 1.4f : 0.0f, pl->pev->maxspeed > 1.0f ? pl->pev->maxspeed : tf_speed::kBaseMaxSpeed );
	}
	else
		m_escapeTime = 0.0f;		// no known bomb: no escape order (a Rebel guard always knows it)
	const Order o = Decide( f, s, t, m_mem.Bomb(), posKnown, f.bombLeft, m_escapeTime );
	if( o.role != m_role )
	{
		ALERT( at_aiconsole, "TFBOT mission slot=%d role=%s site=%s\n", m_index, tf_bot::RoleName( o.role ), o.site >= 0 ? tf_bot_map::SiteName( o.site ) : "-" );
		if( o.role == Role::Escape )
			m_escapeNode = -1;
		if( m_role == Role::Defuse )
			m_defuseLogged = false;
	}
	Order oo = o;
	if( m_relocate && ( oo.role == Role::Carry || oo.role == Role::Rush ) && oo.task == TaskId::PlantBomb )
	{
		oo.task = TaskId::MoveToPosition;		// walk to the other node first
		oo.pressAttack = false;
	}
	// P15cm.7 (H36): the retake of a planted bomb follows the team's flank / distract plan until it pushes in; the defuser choice and DefuseFeasible are unchanged and take over after the push
	m_flankCtl = s.team == Team::SpecialForce && f.bombState == 1 && o.role != Role::Escape && o.role != Role::Hunt && tf_bot_flank_server::ObjectiveKind() == tf_bot_flank_server::Objective::Bomb && tf_bot_flank_server::Controls( m_index, now );
	if( m_flankCtl )
	{
		oo.task = TaskId::MoveToPosition;
		oo.pressAttack = false;
	}
	RemoveMissionTasks();
	if( m_role == Role::DropGuard && o.role != Role::DropGuard )
	{
		ALERT( at_console, "TFBOMBDROP guard-end slot=%d role=%s\n", m_index, tf_bot::RoleName( o.role ));
		tf_bot_team::ClaimCamp( -1, m_index );		// the post is free again
		m_guardNode = m_guardSeq = m_guardArrived = -1;
	}
	if( o.toBomb != m_toBomb || ( o.role == Role::Fetch && m_role != Role::Fetch ) || ( o.role == Role::DropGuard && m_role != Role::DropGuard ))
		m_follower.Clear();		// P15cf.1: the walk to the plan site is over: plan the walk to the C4 (a follower still on the old path would run on to the site)
	m_role = o.role;
	m_toBomb = o.toBomb;
	m_missionSite = o.site >= 0 ? o.site : t.planSite;
	if( m_missionSite >= 0 && m_missionSite < 32 && ( m_siteVeto & ( 1u << m_missionSite )))
	{
		// P15cg.1: a site this bot made no progress toward is given up for the round: the nearest site not given up (all given up: the vetoes end, the plan site stays)
		int free = -1;
		float bd = 1e9f;
		for( int s = 0; s < sites && s < 32; s++ )
			if( !( m_siteVeto & ( 1u << s )) && ( tf_bot_map::Centre( s ) - pl->pev->origin ).Length() < bd )
			{
				bd = ( tf_bot_map::Centre( s ) - pl->pev->origin ).Length();
				free = s;
			}
		if( free >= 0 )
			m_missionSite = free;
		else
			m_siteVeto = 0;
	}
	m_wantC4 = o.wantC4;
	if( o.role == Role::Hunt )
	{
		// S2 (Q-B12): the carrier's current position (carried or dropped C4), else the nearest known enemy
		bool have = false;
		if(( m_mem.Bomb() == BombKind::Carried || m_mem.Bomb() == BombKind::Dropped ) && posKnown )
		{
			m_huntPos = m_bombPos;
			m_huntEnt = -1;
			have = true;
		}
		else if( const Entry *e = m_mem.Best( now ))
		{
			m_huntPos = Vector( e->pos.x, e->pos.y, e->pos.z );
			m_huntEnt = e->ent;
			have = true;
		}
		if( have )
		{
			m_huntUntil = now + 2.0f;
			if( !m_tasks.Has( TaskId::HuntEnemy ))
				m_tasks.Push( TaskStack::Make( TaskId::HuntEnemy ));
		}
	}
	if( oo.task != TaskId::Normal && oo.role != Role::Hunt )
	{
		Task task = TaskStack::Make( oo.task );
		if( oo.desire > 0.0f )
			task.desire = oo.desire;
		m_tasks.Push( task );
		if( o.role == Role::Fetch && m_mem.Bomb() == BombKind::Dropped && posKnown )
		{
			m_itemPos = m_bombPos;
			m_itemShield = false; m_itemUntil = now + 3.0f;
		}
	}
}

// ---- P15ba.6: the VIP round (design D2 to D6): the pure decision is tf_bot::DecideVip ----
void CTfBot::VipMissionStep( CBasePlayer *pl, float now, const MissionFacts &f )
{
	ITfGameMode *mode = tf_mode::Active();
	m_vipActive = true;
	if( f.round != m_round )
	{
		// a new round: what the bot knew and planned dies
		m_round = f.round;
		ClearKnowledge();
		ClearRerouteRound();
		m_role = Role::None;
		m_wantC4 = false;
		m_campNode = -1;
		m_follower.Clear();
		m_goalNode = -1;
		m_vipSeenAt = -100.0f;
		m_vipHuntPushAt = 0.0f;
		m_vipGoal = VipOrder::Goal::None;
		m_directUntil = 0.0f;
	}
	m_vipEnt = f.vipEnt;
	m_isVip = mode && mode->IsVip( pl );
	CBasePlayer *vip = f.vipEnt > 0 ? (CBasePlayer *)UTIL_PlayerByIndex( f.vipEnt ) : nullptr;
	if( vip && ( !vip->IsPlayer() || !vip->IsAlive()))
		vip = nullptr;
	VipSelf s = {};
	s.team = pl->m_tfTeam == tf_teams::Team::Rebel ? Team::Rebel : ( pl->m_tfTeam == tf_teams::Team::SpecialForce ? Team::SpecialForce : Team::None );
	s.alive = pl->IsAlive();
	s.isVip = m_isVip;
	s.rusher = m_personality == tf_bot::Personality::Rusher;
	s.guardZone = tf_bot_team::GuardZone( m_index );		// P15bb.4 D5: a Rebel dealt to hold an escape zone
	if( vip && !m_isVip && s.team == Team::SpecialForce )
	{
		s.distToVip = ( vip->pev->origin - pl->pev->origin ).Length();
		if( !FBitSet( vip->pev->flags, FL_FAKECLIENT ))
			s.vipStillFor = VipStillFor( vip, f, now );
	}
	s.hasZone = tf_bot_map::VipZoneNodes( nullptr, 0 ) > 0;
	float nearest = 1e9f;
	for( int i = 0; i < m_pc.seenCount; i++ )
		if( m_pc.seen[i].dist < nearest )
			nearest = m_pc.seen[i].dist;
	s.enemyNear = nearest <= kFightFirstDist || now - m_hitAt < 1.0f;
	// a fight that lasts (several enemies swap the target, so the clock is the fight, not one target): from the first enemy near until 2 s without any
	if( s.enemyNear )
	{
		if( now - m_vipEnemyAt > 2.0f )
			m_vipFightSince = now;
		m_vipEnemyAt = now;
	}
	s.duelLong = m_isVip && s.enemyNear && now - m_vipFightSince > kVipDuelTime;
	const VipOrder o = DecideVip( f, s );
	Role applied = o.role;
	if( s.team == Team::Rebel && !m_isVip )
	{
		// D6: no wallhack for the hunt goal: only where the bot itself last SAW the VIP (the Server source is never used for him)
		const Entry *e = f.vipEnt > 0 ? m_mem.LastKnown( f.vipEnt ) : nullptr;
		if( e && e->src == KnowSource::Seen && now - e->time < 0.3f )
		{
			m_vipSeenPos = Vector( e->pos.x, e->pos.y, e->pos.z );
			m_vipSeenAt = now;
		}
		if( m_vipHuntPushAt > 0.0f && m_huntDoneAt >= m_vipHuntPushAt )
		{
			m_vipSeenAt = -100.0f;		// he got to the spot: the sighting is used up
			m_vipHuntPushAt = 0.0f;
		}
		if( applied == Role::Hunt && now - m_vipSeenAt >= kVipHuntMemory )
			applied = Role::None;
	}
	if( applied != m_role || o.goal != m_vipGoal )
	{
		ALERT( at_aiconsole, "TFBOT mission slot=%d role=%s goal=%s vip=%d\n", m_index, tf_bot::RoleName( applied ), GoalName( o.goal ), f.vipEnt );
		if( m_isVip && applied == Role::VipEscape )
			ALERT( at_console, "TFBOT vip slot=%d heads for the escape zone nodes=%d\n", m_index, tf_bot_map::VipZoneNodes( nullptr, 0 ));
	}
	if( applied == Role::Escort && m_role != Role::Escort && m_vipActive )
	{
		tf_bot_chat_server::PlanDetail pd; pd.why = "escort-vip";
		tf_bot_chat_server::Plan( pl, tf_bot_chat::Event::PlanFollowVip, pd );		// P15co.6
	}
	RemoveMissionTasks();
	if( m_role == Role::Hunt && applied != Role::Hunt )
		m_tasks.Remove( TaskId::HuntEnemy );
	m_role = applied;
	m_vipGoal = applied == Role::None ? VipOrder::Goal::None : o.goal;
	m_vipZone = applied == Role::Guard && s.team == Team::Rebel ? o.zone : -1;
	m_missionSite = -1;
	m_wantC4 = false;
	if( applied == Role::Hunt )
	{
		m_huntPos = m_vipSeenPos;
		m_huntEnt = -1;
		m_huntUntil = now + 2.0f;
		if( !m_tasks.Has( TaskId::HuntEnemy ))
		{
			m_tasks.Push( TaskStack::Make( TaskId::HuntEnemy ));
			m_vipHuntPushAt = now;
		}
	}
	else if( applied != Role::None && o.task != TaskId::Normal )
	{
		Task task = TaskStack::Make( o.task );
		if( o.desire > 0.0f )
			task.desire = o.desire;
		m_tasks.Push( task );
	}
}

// the walk of the VIP round roles: the VIP and a holding guard go to the zone node, an escort to the VIP or along the route
void CTfBot::VipMoveStep( CBasePlayer *pl, float dt )
{
	const float now = gpGlobals->time;
	const Vector feet = Feet( pl );
	if( now - m_vipMoveAt > 0.5f )
		m_follower.Clear();		// another task ran in between: plan again
	m_vipMoveAt = now;
	if( m_isVip && now >= m_vipLogAt )
	{
		m_vipLogAt = now + 3.0f;
		const int node = tf_bot_map::NearestVipZoneNode( feet );
		ALERT( at_console, "TFBOT vip-move slot=%d node=%d dist=%.0f goalnode=%d inzone=%d\n", m_index, node, node >= 0 ? ( tf_bot_map::Floor( node ) - feet ).Length() : -1.0f, m_goalNode, tf_bot_map::InVipZone( feet ) ? 1 : 0 );
	}
	CBasePlayer *vip = m_vipEnt > 0 ? (CBasePlayer *)UTIL_PlayerByIndex( m_vipEnt ) : nullptr;
	if( vip && ( !vip->IsPlayer() || !vip->IsAlive()))
		vip = nullptr;
	VipOrder::Goal goal = m_vipGoal;
	if( m_vipZone >= 0 && goal == VipOrder::Goal::Zone )
	{
		// P15bb.4 D5: a Rebel guard of one escape zone walks to the node nearest its centre and holds it
		const int zn = tf_bot_map::VipZoneNodeOf( m_vipZone );
		if( zn < 0 || ( tf_bot_map::Floor( zn ) - feet ).Length() < 150.0f )
		{
			Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
			return;
		}
		const bool arrived = WalkTo( pl, tf_bot_map::Floor( zn ), dt, false );
		if( now >= m_vipLogAt )
		{
			m_vipLogAt = now + 3.0f;
			ALERT( at_aiconsole, "TFBOT guard-walk slot=%d zone=%d node=%d dist=%.0f follower=%d arrived=%d\n", m_index, m_vipZone, zn, ( tf_bot_map::Floor( zn ) - feet ).Length(), m_follower.Active() ? 1 : 0, arrived ? 1 : 0 );
		}
		return;
	}
	if( goal == VipOrder::Goal::Vip )
	{
		if( !vip )
		{
			Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
			return;
		}
		const Vector vf = Feet( vip );
		if(( vf - feet ).Length() < 150.0f )
		{
			Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );		// close enough: he stays with the VIP
			return;
		}
		if( !m_follower.Active() || ( vf - m_vipPlanPos ).Length() > 200.0f )
		{
			m_follower.Clear();
			m_vipPlanPos = vf;
		}
		WalkTo( pl, m_vipPlanPos, dt, false );
		return;
	}
	// VipRoute: along the route toward the zone and on to the zone node (an escort never stands still ahead of the VIP: in a corridor he would block him)
	const int node = tf_bot_map::NearestVipZoneNodeExcept( feet, m_vipZoneVeto );
	if( node < 0 )
	{
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	}
	if( now < m_directUntil )
	{
		WalkTo( pl, tf_bot_map::VipZoneCentre( feet ), dt, true );		// the goal node may be outside the brush: the last steps straight to its centre
		return;
	}
	if( tf_bot_map::InVipZone( feet ))
	{
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );		// in the zone: the VIP has escaped (the mode ends the round), anybody else just holds
		return;
	}
	m_walkKind = tf_bot_reroute::WalkKind::VipZone;
	if( WalkTo( pl, tf_bot_map::Floor( node ), dt, false ) && m_isVip )
		m_directUntil = now + 4.0f;
}

// ---- walking to the plan site, a search site, the nearest zone ----
void CTfBot::MoveStep( CBasePlayer *pl, float dt )
{
	const float now = gpGlobals->time;
	if( m_hostageActive && ( m_role == Role::Rescue || m_role == Role::LeadOut ))
	{
		HostageMoveStep( pl, dt );		// P15cm.6
		return;
	}
	if( m_hostageActive && m_role == Role::HuntRescue )
	{
		HostageHunterStep( pl, dt );		// P15cq.9 (H65)
		return;
	}
	if( m_hostageActive && m_role == Role::Attack )
	{
		AttackStep( pl, dt );		// P15cx.2 (H137)
		return;
	}
	if( m_hostageActive && m_role == Role::GuardRescue )
	{
		GuardStep( pl, dt );		// P15cx.6 (H175)
		return;
	}
	if( m_flankCtl && FlankStep( pl, dt ))
		return;		// P15cm.7 (H36)
	if( m_vipActive && ( m_role == Role::VipEscape || m_role == Role::Escort || m_role == Role::Guard ))
	{
		VipMoveStep( pl, dt );
		return;
	}
	const Vector feet = Feet( pl );
	if( m_role == Role::Escort && m_toBomb )
	{
		// P15cf.1: the C4 lies on the ground and nobody carries it: walk to it (the fetcher picks it up) and stop within kEscortBombRadius; never on to a site without the bomb
		if( m_mem.Bomb() != BombKind::Dropped || ( m_bombPos - feet ).Length() < tf_bot::kEscortBombRadius )
		{
			Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
			return;
		}
		m_walkKind = tf_bot_reroute::WalkKind::Bomb;
		WalkTo( pl, m_bombPos, dt, false, true );
		return;
	}
	int site = m_missionSite;
	if( m_role == Role::Rush && !tf_bomb::InZone( pl, nullptr ))
	{
		float bd = 1e9f;
		for( int s = 0; s < tf_bot_map::SiteCount(); s++ )
		{
			if( s < 32 && ( m_siteVeto & ( 1u << s )))
				continue;		// P15cg.1: a site given up for the round
			const float d = ( tf_bot_map::Centre( s ) - feet ).Length();
			if( d < bd ) { bd = d; site = s; }
		}
	}
	if( site < 0 )
	{
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	}
	const tf_bot::SiteNodes &sn = tf_bot_map::Nodes( site );
	const Vector centre = tf_bot_map::Centre( site );
	if( m_role == Role::Escort && tf_bot_team::CarrierIsBot())
	{
		CBasePlayer *c = (CBasePlayer *)UTIL_PlayerByIndex( tf_bot_team::CarrierIndex());
		if( c && ( c->pev->origin - pl->pev->origin ).Length() < 256.0f )
		{
			Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );		// staying close to the carrier: no need to run ahead of him
			return;
		}
	}
	// inside a zone with the carrier or the escort: walk straight to the centre for the last steps (a goal node may be outside the brush)
	if( now < m_directUntil )
	{
		WalkTo( pl, centre, dt, true );
		return;
	}
	Vector target = centre;
	if(( m_role == Role::Carry || m_role == Role::Rush ) && m_relocate && sn.count > 0 )
		target = tf_bot_map::Floor( sn.nodes[m_relocK % sn.count] );		// three aborted plants at one spot: another node of the site
	else if( sn.count > 0 )
		target = tf_bot_map::Floor( tf_bot_map::NodeNear( site, feet ));
	m_walkKind = tf_bot_reroute::WalkKind::Site;
	m_walkSite = site;
	if( WalkTo( pl, target, dt, false ))
	{
		if( m_relocate )
		{
			m_relocate = false;
			m_plantAborts = 0;
		}
		if(( m_role == Role::Carry || m_role == Role::Rush ) && !tf_bomb::InZone( pl, nullptr ))
			m_directUntil = now + 6.0f;
	}
}

int CTfBot::PickCamp( CBasePlayer *pl, const Vector &centre )
{
	int cands[32];
	const int n = tf_bot_map::CampAround( centre, cands, 32 );
	Candidate c[32];
	for( int i = 0; i < n; i++ )
	{
		bool camp, sniper, tT, tCt;
		tf_bot_map::NodeFlags( cands[i], camp, sniper, tT, tCt );
		const Vector floor = tf_bot_map::Floor( cands[i] );
		const bool apart = SpacingNodeTaken( pl, floor ) || ( m_spacingBase && tf_bot_team::CampNear( floor, m_index, kSpacingDist ));		// P15bb.5 D6
		c[i] = Candidate{ cands[i], 0.0f, camp, sniper, tT, tCt, tf_bot_team::CampUsed( cands[i], m_index ) || apart, true, tf_nav_learn::CampFavour( floor, (int)pl->m_tfTeam ) };		// P15cb.5: a spot that sees learned danger is favoured
	}
	const Team team = pl->m_tfTeam == tf_teams::Team::Rebel ? Team::Rebel : Team::SpecialForce;
	int node = PickDefendNode( c, n, team, false, RANDOM_FLOAT( 0.0f, 0.9999f ));
	if( node < 0 )
		node = tf_nav_world::NearestReachableNode( centre, tf_bot_nav::kMask, m_edict );
	tf_bot_team::ClaimCamp( node, m_index );
	if( node >= 0 )
	{
		bool camp, sniper, tT, tCt;
		tf_bot_map::NodeFlags( node, camp, sniper, tT, tCt );
		const Vector f = tf_bot_map::Floor( node );
		ALERT( at_console, "TFBOT camp pick slot=%d node=%d camp=%d sniper=%d floor=(%.0f %.0f %.0f) fromSite=%.0f candidates=%d\n", m_index, node, camp ? 1 : 0, sniper ? 1 : 0, f.x, f.y, f.z, ( f - centre ).Length2D(), n );
	}
	return node;
}

// ---- stand on a camp node and watch the site / the bomb ----
void CTfBot::CampStep( CBasePlayer *pl, float dt )
{
	if( m_role == Role::DropGuard )
	{
		DropGuardStep( pl, dt );
		return;
	}
	if( m_role == Role::Ambush && m_hostageActive )
	{
		AmbushCampStep( pl, dt );		// P15cx.3 (H141, H155)
		return;
	}
	const float now = gpGlobals->time;
	Vector centre = m_missionSite >= 0 ? tf_bot_map::Centre( m_missionSite ) : pl->pev->origin;
	if( GuardRole())
		centre = m_hostageCentre;		// P15cm.6: a Rebel guard holds a spot near its hostage group
	if(( m_role == Role::Guard || m_role == Role::Cover ) && m_mem.Bomb() == BombKind::Planted )
		centre = m_bombPos;
	if( m_campNode < 0 || now >= m_campUntil )
	{
		m_campNode = GuardRole() ? PickGuardPost( pl, centre ) : PickCamp( pl, centre );		// P15cq.9 (D9.2): a guard takes a post that sees an entrance
		if( GuardRole() && m_campNode >= 0 && ( tf_bot_map::Floor( m_campNode ) - centre ).Length() > tf_bot::kGuardRadius )
			m_campNode = tf_nav_world::NearestReachableNode( centre, tf_bot_nav::kMask, m_edict );		// P15cm.6: never farther than 15 m from the group
		m_campUntil = now + RANDOM_FLOAT( 15.0f, 30.0f );		// SyPB camp time
		m_scanAt = 0.0f;
	}
	m_campLook = ( GuardRole() && m_guardWatchValid ? m_guardWatch : centre ) + Vector( 0, 0, 36 );
	if( m_campNode >= 0 )
	{
		const Vector node = tf_bot_map::Floor( m_campNode );
		if(( node - Feet( pl )).Length2D() > 48.0f )
		{
			WalkTo( pl, node, dt, false );
			return;
		}
		if( m_campArrived != m_campNode )
		{
			m_campArrived = m_campNode;
			ALERT( at_console, "TFBOT camp arrived slot=%d node=%d dist=%.0f origin=(%.0f %.0f %.0f)\n", m_index, m_campNode, ( node - Feet( pl )).Length2D(), pl->pev->origin.x, pl->pev->origin.y, pl->pev->origin.z );
		}
	}
	// P15bb.5 D6: standing on a node a teammate is too close to: take another one (at most once per 5 s; the pick skips nodes by teammates)
	if( m_campNode >= 0 && m_spacingBase && now - m_campRepickAt > 5.0f && SpacingNodeTaken( pl, tf_bot_map::Floor( m_campNode )))
	{
		m_campRepickAt = now;
		const int again = PickCamp( pl, centre );
		if( again >= 0 && again != m_campNode )
			m_campNode = again;
		return;
	}
	// arrived: stand, look toward the site, sweep a little now and then
	if( now >= m_scanAt )
	{
		m_scanAt = now + RANDOM_FLOAT( 1.5f, 3.5f );
		m_scanYaw = RANDOM_FLOAT( -35.0f, 35.0f );
	}
	Vector d = m_campLook - pl->EyePosition();
	const float yaw = atan2f( d.y, d.x ) * kRad2Deg + m_scanYaw;
	const float pitch = atan2f( -d.z, sqrtf( d.x * d.x + d.y * d.y ) + 1.0f ) * kRad2Deg;
	m_viewYaw = TurnToward( m_viewYaw, yaw, RowFor( m_difficulty ).turnRate * 0.5f, dt );
	m_viewPitch = TurnToward( m_viewPitch, pitch * 0.5f, RowFor( m_difficulty ).turnRate * 0.5f, dt );
	Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
}

// ---- P15cx.3 (H141, H155): the Rebel ambush: walk to the spot on the route, then stand and watch the way Special Force come from, with a small sweep ----
void CTfBot::AmbushCampStep( CBasePlayer *pl, float dt )
{
	const float now = gpGlobals->time;
	if(( m_ambushPos - Feet( pl )).Length2D() > 48.0f || fabsf( m_ambushPos.z - Feet( pl ).z ) > 60.0f )
	{
		WalkTo( pl, m_ambushPos, dt, false );
		return;
	}
	if( m_campArrived != -7 )
	{
		m_campArrived = -7;
		ALERT( at_console, "TFBOTH ambush-arrived slot=%d dist=%.1f origin=(%.0f %.0f %.0f)\n", m_index, ( m_ambushPos - Feet( pl )).Length2D() / 39.37f, pl->pev->origin.x, pl->pev->origin.y, pl->pev->origin.z );
	}
	m_campLook = m_ambushLook + Vector( 0, 0, 36 );
	if( now >= m_scanAt )
	{
		m_scanAt = now + RANDOM_FLOAT( 1.5f, 3.5f );
		m_scanYaw = RANDOM_FLOAT( -20.0f, 20.0f );
	}
	Vector d = m_campLook - pl->EyePosition();
	const float yaw = atan2f( d.y, d.x ) * kRad2Deg + m_scanYaw;
	const float pitch = atan2f( -d.z, sqrtf( d.x * d.x + d.y * d.y ) + 1.0f ) * kRad2Deg;
	m_viewYaw = TurnToward( m_viewYaw, yaw, RowFor( m_difficulty ).turnRate * 0.5f, dt );
	m_viewPitch = TurnToward( m_viewPitch, pitch * 0.5f, RowFor( m_difficulty ).turnRate * 0.5f, dt );
	Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
}

// ---- P15cf.1 D1.8: the spot a Special Force guard watches a dropped C4 from ----
// A graph node 256 to 1180 u from the bomb with a clear eye-height line to it, scored by tf_bot::GuardSpotScore: cover (the waypoint camp flag, or the nav-mesh cover rule on 8 eye
// traces of 128 u) + a distance near 15 m - a spot a teammate already holds. Nodes are traced in batches of kGuardCandidates (the ones nearest the ideal distance), a next batch only while no free spot with a line of sight is found. No spot with a
// line of sight: the reachable node nearest the bomb (los = false).
int CTfBot::PickGuardSpot( CBasePlayer *pl, const Vector &bomb, bool &los, bool &cover, int &traced )
{
	los = cover = false;
	traced = 0;
	CBaseEntity *be = nullptr;
	tf_bomb_vis::Kind kind;
	CBasePlayer *carrier = nullptr;
	tf_bomb_vis::Current( be, kind, carrier );
	int cand[64];
	const int n = tf_nav_world::Graph().NearestCandidates( tf_nav_world::FromVector( bomb ), tf_bot_nav::kMask, tf_bot::kGuardSearchU, cand, 64 );
	struct Pick { int node; float d, key; };
	Pick list[64];
	int m = 0;
	for( int i = 0; i < n; i++ )
	{
		const float d = ( tf_bot_map::Floor( cand[i] ) - bomb ).Length();
		if( d < tf_bot::kGuardMinU || d > tf_bot::kGuardSearchU )
			continue;
		list[m++] = Pick{ cand[i], d, fabsf( d - tf_bot::kGuardIdealU ) };
	}
	for( int i = 1; i < m; i++ )		// by closeness to the ideal distance (insertion sort, at most 64)
		for( int j = i; j > 0 && list[j].key < list[j - 1].key; j-- )
		{
			const Pick t = list[j];
			list[j] = list[j - 1];
			list[j - 1] = t;
		}
	int best = -1;
	float bestScore = tf_bot::kGuardNotCandidate;
	bool bestCover = false;
	const Vector target = bomb + Vector( 0, 0, 8 );
	// batches of kGuardCandidates nodes (nearest the ideal distance first); a next batch (at most 3 in all) is traced only while no spot with a line of sight that a teammate
	// does not already hold has been found, so a second guard looks beyond the first one's spot
	for( int i = 0; i < m && i < 3 * tf_bot::kGuardCandidates; i++ )
	{
		if( i > 0 && i % tf_bot::kGuardCandidates == 0 && bestScore >= 0.0f )
			break;
		const Vector floor = tf_bot_map::Floor( list[i].node );
		const Vector eye = floor + Vector( 0, 0, 64 );
		TraceResult tr;
		UTIL_TraceLine( eye, target, ignore_monsters, be ? be->edict() : nullptr, &tr );
		traced++;
		tf_bot::GuardSpotIn in = {};
		in.los = tr.flFraction >= 0.999f;
		in.distToBomb = list[i].d;
		in.claimedNear = tf_bot_team::CampNear( floor, m_index, 128.0f );
		if( in.los )
		{
			bool camp, sniper, tT, tCt;
			tf_bot_map::NodeFlags( list[i].node, camp, sniper, tT, tCt );
			in.cover = camp;
			if( !in.cover )
			{
				float len[tf_navmesh_spots::kDirs];
				for( int k = 0; k < tf_navmesh_spots::kDirs; k++ )
				{
					const tf_nav::Vec3 dir = tf_navmesh_spots::Direction( k );
					TraceResult tc;
					UTIL_TraceLine( eye, eye + Vector( dir.x, dir.y, 0 ) * 128.0f, ignore_monsters, pl->edict(), &tc );
					len[k] = tc.flFraction * 128.0f;
				}
				in.cover = ( tf_navmesh_spots::Classify( len ).flags & tf_navmesh::kSpotCover ) != 0;
			}
		}
		const float score = tf_bot::GuardSpotScore( in );
		if( score > bestScore )
		{
			bestScore = score;
			best = list[i].node;
			bestCover = in.cover;
		}
	}
	if( best >= 0 )
	{
		los = true;
		cover = bestCover;
		return best;
	}
	return tf_nav_world::NearestReachableNode( bomb, tf_bot_nav::kMask, m_edict );
}

// a drop guard: walk to the spot, then stand there facing the bomb and sweep a little; the Camp task's low desire lets the fight (FightEnemy) win when a Rebel comes
void CTfBot::DropGuardStep( CBasePlayer *pl, float dt )
{
	const float now = gpGlobals->time;
	const tf_bomb_drop::Drop &drop = tf_bomb_drop::Current();
	if( !drop.active || m_mem.Bomb() != BombKind::Dropped )
	{
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	}
	m_bombPos = drop.pos;		// the team knows it (the latch): the guard keeps up with a bomb that settles
	if( m_guardSeq != drop.seq || ( m_guardNode < 0 && now >= m_guardRepickAt ))
	{
		bool los, cover;
		int traced;
		m_guardNode = PickGuardSpot( pl, m_bombPos, los, cover, traced );
		m_guardSeq = drop.seq;
		m_guardRepickAt = now + 2.0f;
		m_guardArrived = -1;
		m_follower.Clear();
		tf_bot_team::ClaimCamp( m_guardNode, m_index );
		if( m_guardNode >= 0 )
		{
			const Vector f = tf_bot_map::Floor( m_guardNode );
			ALERT( at_console, "TFBOMBDROP guard-spot slot=%d seq=%d node=%d dist=%.0f cover=%d los=%d traced=%d floor=(%.0f %.0f %.0f)\n", m_index, drop.seq, m_guardNode, ( f - m_bombPos ).Length(), cover ? 1 : 0, los ? 1 : 0, traced, f.x, f.y, f.z );
		}
	}
	m_campLook = m_bombPos + Vector( 0, 0, 8 );
	if( m_guardNode >= 0 )
	{
		const Vector node = tf_bot_map::Floor( m_guardNode );
		if(( node - Feet( pl )).Length2D() > 48.0f )
		{
			WalkTo( pl, node, dt, false );
			return;
		}
		if( m_guardArrived != m_guardNode )
		{
			m_guardArrived = m_guardNode;
			ALERT( at_console, "TFBOMBDROP guard-arrived slot=%d seq=%d node=%d origin=(%.0f %.0f %.0f)\n", m_index, drop.seq, m_guardNode, pl->pev->origin.x, pl->pev->origin.y, pl->pev->origin.z );
		}
	}
	if( now >= m_scanAt )
	{
		m_scanAt = now + RANDOM_FLOAT( 1.5f, 3.5f );
		m_scanYaw = RANDOM_FLOAT( -20.0f, 20.0f );
	}
	Vector d = m_campLook - pl->EyePosition();
	const float yaw = atan2f( d.y, d.x ) * kRad2Deg + m_scanYaw;
	const float pitch = atan2f( -d.z, sqrtf( d.x * d.x + d.y * d.y ) + 1.0f ) * kRad2Deg;
	m_viewYaw = TurnToward( m_viewYaw, yaw, RowFor( m_difficulty ).turnRate * 0.5f, dt );
	m_viewPitch = TurnToward( m_viewPitch, pitch, RowFor( m_difficulty ).turnRate * 0.5f, dt );
	Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
}

// ---- plant: select the C4, stand still inside the zone, hold fire until it is planted ----
void CTfBot::PlantStep( CBasePlayer *pl, float dt )
{
	const float now = gpGlobals->time;
	if( !tf_bomb::InZone( pl, nullptr ))
	{
		MoveStep( pl, dt );		// not in the zone yet (pushed out): walk back in
		return;
	}
	if( !SelectC4( pl ))
	{
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );		// the C4 is being drawn
		return;
	}
	if( pl->m_tfPlant.arming && !m_plantLogged )
	{
		m_plantLogged = true;
		m_plantStartAt = now;
		ALERT( at_console, "TFBOT plant start slot=%d site=%s\n", m_index, tf_bot_map::SiteName( m_missionSite ));
		{ tf_bot_chat_server::PlanDetail pd; pd.site = tf_bot_map::SiteName( m_missionSite ); pd.why = "plant-start"; tf_bot_chat_server::Plan( pl, tf_bot_chat::Event::PlanPlanting, pd ); }		// P15co.6
	}
	else if( !pl->m_tfPlant.arming && m_plantLogged && now - m_plantStartAt > 0.5f )
	{
		m_plantLogged = false;
		MissionFacts f = { false, Phase::NoMission, 0, 0.0f, 0, 0.0f };
		if( tf_mode::Active())
			tf_mode::Active()->GetMissionFacts( f );
		ALERT( at_console, "TFBOT plant %s slot=%d site=%s\n", f.bombState == 1 ? "done" : "abort", m_index, tf_bot_map::SiteName( m_missionSite ));
		if( f.bombState == 1 )
		{
			tf_bot_chat_server::PlanDetail pd; pd.site = tf_bot_map::SiteName( m_missionSite ); pd.why = "plant-done"; tf_bot_chat_server::Plan( pl, tf_bot_chat::Event::PlanPlanted, pd );		// P15co.6
		}
	}
	Send( pl, 0.0f, 0.0f, 0.0f, kBtnAttack, dt );
}

// ---- defuse: walk to the bomb, look at it, hold use ----
void CTfBot::DefuseStep( CBasePlayer *pl, float dt )
{
	const float now = gpGlobals->time;
	if( m_mem.Bomb() != BombKind::Planted )
	{
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	}
	const Vector feet = Feet( pl );
	Vector d = m_bombPos - feet;
	const float flat = d.Length2D();
	if( flat > 70.0f )
	{
		WalkTo( pl, m_bombPos, dt, flat < 160.0f );
		return;
	}
	// close: face the bomb, stay on the ground, hold use
	Look( pl, m_bombPos + Vector( 0, 0, 4 ), dt, 2.0f );
	float fwd = 0.0f;
	if( flat > 44.0f )
		fwd = tf_speed::kMinMaxSpeed;		// the last steps, slowly (the walk speed), to be inside the use range
	if( !m_defuseLogged )
	{
		m_defuseLogged = true;
		m_defuseStartAt = now;
		ALERT( at_console, "TFBOT defuse start slot=%d left=%.1f\n", m_index, 0.0f );
		{ tf_bot_chat_server::PlanDetail pd; pd.why = "defuse-start"; tf_bot_chat_server::Plan( pl, tf_bot_chat::Event::PlanDefusing, pd ); }		// P15co.6
	}
	Send( pl, fwd, 0.0f, 0.0f, kBtnUse, dt );
}

// ---- escape the blast: to the nearest node outside the radius ----
void CTfBot::EscapeStep( CBasePlayer *pl, float dt )
{
	if( m_mem.Bomb() != BombKind::Planted )
	{
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	}
	if( m_escapeNode < 0 )
	{
		int cand[64];
		const Vector feet = Feet( pl );
		const int n = tf_nav_world::Graph().NearestCandidates( tf_nav_world::FromVector( feet ), tf_bot_nav::kMask, 2500.0f, cand, 64 );
		float best = 1e9f;
		const float need = tf_bomb::BombRadius() + 150.0f;
		for( int i = 0; i < n; i++ )
		{
			const float db = ( tf_bot_map::Floor( cand[i] ) - m_bombPos ).Length();
			if( db < need )
				continue;
			const float dm = ( tf_bot_map::Floor( cand[i] ) - feet ).Length();
			if( dm < best ) { best = dm; m_escapeNode = cand[i]; }
		}
		if( m_escapeNode < 0 && n > 0 )
			m_escapeNode = cand[n - 1];		// none outside the radius within reach: the farthest of the near ones
		if( m_escapeNode >= 0 )
			ALERT( at_aiconsole, "TFBOT escape slot=%d node=%d\n", m_index, m_escapeNode );
	}
	m_walkKind = tf_bot_reroute::WalkKind::Escape;
	if( m_escapeNode < 0 || WalkTo( pl, tf_bot_map::Floor( m_escapeNode ), dt, false ))
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
}

// ---- a breakable stands in the only way: shoot it (P14g) ----
void CTfBot::HandleObstacle( CBasePlayer *pl, const tf_nav::Steer &s )
{
	CBaseEntity *e = tf_npc_break_server::Resolve( s.obstacle );
	const tf_npc_break::BreakableInfo info = e ? tf_npc_break_server::InfoOf( e ) : tf_npc_break::BreakableInfo{};
	if( e && tf_npc_break::Qualifies( info, 2000.0f ) && info.explodeMagnitude <= 0.0f )
	{
		m_breakBlk = s.obstacle;
		m_breakUntil = gpGlobals->time + 20.0f;
		m_tasks.Push( TaskStack::Make( TaskId::DestroyBreakable ));
		ALERT( at_console, "TFBOT break slot=%d ent=%d start\n", m_index, e->entindex());
		return;
	}
	// not shootable (explosive, glass that cannot break ...): the link is bad for this bot
	if( s.blockedFrom >= 0 && s.blockedTo >= 0 )
		m_blacklist.Add( s.blockedFrom, s.blockedTo, gpGlobals->time + 30.0f );
	if( !Replan( pl ))
	{
		m_follower.Clear();
		m_state = Roam::NeedGoal;
	}
}

void CTfBot::BreakStep( CBasePlayer *pl, float dt )
{
	const float now = gpGlobals->time;
	CBaseEntity *e = tf_npc_break_server::Resolve( m_breakBlk );
	if( !e || tf_npc_break_server::Gone( m_breakBlk ) || now > m_breakUntil )
	{
		ALERT( at_console, "TFBOT break slot=%d result=%s\n", m_index, ( !e || tf_npc_break_server::Gone( m_breakBlk )) ? "broken" : "timeout" );
		m_tasks.Remove( TaskId::DestroyBreakable );
		m_breakBlk = tf_nav::Blocker{ -1, 0 };
		m_follower.Clear();
		if( m_goalNode >= 0 )
			PlanTo( pl, m_goalNode );
		return;
	}
	tf_nav::Vec3 mn, mx;
	tf_npc_break_server::BoxOf( e, mn, mx );
	const Vector centre( ( mn.x + mx.x ) * 0.5f, ( mn.y + mx.y ) * 0.5f, ( mn.z + mx.z ) * 0.5f );
	const float dist = ( centre - pl->EyePosition()).Length();
	if( dist > 300.0f )
	{
		WalkTo( pl, centre, dt, true );
		return;
	}
	Look( pl, centre, dt, 2.0f );
	const float yr = m_viewYaw / kRad2Deg, pr = m_viewPitch / kRad2Deg;
	const Vector view( cosf( pr ) * cosf( yr ), cosf( pr ) * sinf( yr ), -sinf( pr ));
	const Vector to = ( centre - pl->EyePosition()).Normalize();
	const bool aimed = DotProduct( view, to ) > 0.985f;
	const bool press = aimed && !m_triggerDown;		// release between shots (a Semi weapon fires once per press)
	m_triggerDown = press;
	Send( pl, 0.0f, 0.0f, 0.0f, press ? kBtnAttack : 0, dt );
}
