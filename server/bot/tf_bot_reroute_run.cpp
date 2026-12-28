/*
tf_bot_reroute_run.cpp - Tactical Force P15cg.1: the bot side of the no-progress rule (see game_shared/bot/tf_bot_reroute.h)
StepWalk feeds the watch on every path walk. On "no progress" the bot avoids the failed links for the round, reports them to the map's shared learning (two
different bots close a link for the map), and plans the same goal again; when no route avoids them it takes another target of the same mission, else retries the
original route once past the map-wide blocks, else waits 5 s and starts over. Never a teleport, never a suicide, never a give-up.
Original Tactical Force code.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "gamerules/tf_mode.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_map.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_nav.h"
#include "bot/tf_bot_roam_run.h"
#include "nav/tf_nav_world.h"
#include "nav/tf_nav_climb_server.h"
#include <math.h>

#ifdef TF_DEV_TESTS
int TF_Bot_HoldMoveTarget( void );		// tf_bot_reroute_test.cpp
#endif

using namespace tf_bot_reroute;

namespace
{
constexpr float kRoundAvoid = 1.0e9f;		// "until the round ends": the avoids are cleared by the round, the spawn and a new graph, not by time

}

void CTfBot::ClearRerouteRound( void )
{
	m_blacklist.Clear();
	m_siteVeto = m_vipZoneVeto = 0;
	m_rrWatch = Watch();
	m_rrLadder = Ladder();
	m_rrPending = m_rrWaitActive = false;
	m_rrNFail = 0;
	m_walkKind = WalkKind::Count;
	m_walkSite = -1;
	m_stuckAt = -100.0f;
}

WalkKind CTfBot::CurrentWalkKind( void ) const
{
	if( m_walkKind != WalkKind::Count )
		return m_walkKind;
	switch( m_tasks.Current().id )
	{
	case tf_bot::TaskId::Normal:
	case tf_bot::TaskId::Pause: return WalkKind::Roam;
	case tf_bot::TaskId::HuntEnemy: return WalkKind::Hunt;
	case tf_bot::TaskId::SeekCover: return WalkKind::Cover;
	case tf_bot::TaskId::PickupItem: return WalkKind::Pickup;
	case tf_bot::TaskId::Retreat: return WalkKind::Retreat;
	case tf_bot::TaskId::FollowShield: return WalkKind::FollowShield;
	case tf_bot::TaskId::EscapeFromBomb: return WalkKind::Escape;
	default: break;
	}
	return WalkKind::Guard;
}

// ---- D1.6: another target of the same mission, one handler per walk kind ----
bool CTfBot::OtherSite( bool apply )
{
	const int cur = m_walkSite >= 0 ? m_walkSite : m_missionSite;
	bool other = false;
	for( int s = 0; s < tf_bot_map::SiteCount() && s < 32; s++ )
		if( s != cur && !( m_siteVeto & ( 1u << s )))
			other = true;
	if( !other )
		return false;
	if( apply )
	{
		if( cur >= 0 && cur < 32 )
			m_siteVeto |= 1u << cur;
		m_follower.Clear();
		m_goalNode = -1;
		m_directUntil = 0.0f;
		m_walkSite = -1;
	}
	return true;
}

bool CTfBot::OtherVipZone( bool apply )
{
	const int cur = tf_bot_map::VipZoneIndexOfNode( m_follower.GoalNode());
	int nodes[16];
	const int n = tf_bot_map::VipZoneNodes( nodes, 16 );
	bool other = false;
	for( int k = 0; k < n && k < 16; k++ )
		if( k != cur && !( m_vipZoneVeto & ( 1u << k )))
			other = true;
	if( !other )
		return false;
	if( apply )
	{
		if( cur >= 0 )
			m_vipZoneVeto |= 1u << cur;
		m_follower.Clear();
		m_goalNode = -1;
		m_directUntil = 0.0f;
	}
	return true;
}

bool CTfBot::OtherRoam( bool apply )
{
	if( m_tasks.Current().id != tf_bot::TaskId::Normal || m_state != Roam::Walking )
		return false;
	if( apply )
		AbandonRoamGoal( "no-progress" );
	return true;
}

bool CTfBot::OtherEscape( bool apply )
{
	if( m_escapeNode < 0 )
		return false;
	if( apply )
	{
		m_escapeNode = -1;			// re-picked by the escape step, away from the failed links
		m_follower.Clear();
		m_goalNode = -1;
	}
	return true;
}

bool CTfBot::OtherFlee( bool apply )
{
	GhostRebel &g = m_gr;
	if( !g.on || g.flee != 1 || g.nRejected >= 8 )
		return false;
	if( apply )
	{
		g.rejected[g.nRejected++] = g.fleeNode;
		g.flee = 0;
		g.fleeNode = -1;
		g.noSpotUntil = 0.0f;
		g.repickUntil = gpGlobals->time + 8.0f;
		m_follower.Clear();
		m_goalNode = -1;
	}
	return true;
}

bool CTfBot::OtherTarget( WalkKind k, bool apply )
{
	struct Row { WalkKind kind; bool ( CTfBot::*fn )( bool ); };
	static const Row kRows[] = {
		{ WalkKind::Site, &CTfBot::OtherSite },
		{ WalkKind::VipZone, &CTfBot::OtherVipZone },
		{ WalkKind::Roam, &CTfBot::OtherRoam },
		{ WalkKind::Escape, &CTfBot::OtherEscape },
		{ WalkKind::Flee, &CTfBot::OtherFlee },
	};
	for( const Row &r : kRows )
		if( r.kind == k )
			return ( this->*r.fn )( apply );
	return false;		// Bomb, VipFollow, Guard, Hunt, Cover, Pickup, Retreat, FollowShield: the goal is a person or an item, or the task chooses it again every few seconds
}

// ---- D1.1: fed by StepWalk on every path walk ----
void CTfBot::NoteWalkProgress( CBasePlayer *pl, const tf_nav::Steer &s, float fwd, float side )
{
	const float now = gpGlobals->time;
	float dt = now - m_rrLastAt;
	m_rrLastAt = now;
	if( dt < 0.0f || dt > 0.25f )
		dt = 0.0f;			// the last frame was no walk frame: the gap does not count
	if( !m_follower.Active())
		return;
	if( m_rrPending )
	{
		OnNoProgress( pl, true );
		return;
	}
	const tf_nav::Graph &g = tf_nav_world::Graph();
	int from = -1, to = -1;
	LinkRef link;
	if( m_follower.CurrentLink( from, to ))
		link = LinkRef{ from, to };
	const float feetZ = pl->pev->mins.z;
	const tf_nav::Vec3 feet = tf_nav_world::FromVector( pl->pev->origin + Vector( 0, 0, feetZ ));
	const float remaining = m_follower.RemainingLength( g, feet );
	const tf_bot::TaskId id = m_tasks.Current().id;
	const bool fighting = m_pc.seenCount > 0 || id == tf_bot::TaskId::FightEnemy || id == tf_bot::TaskId::AnswerHit || id == tf_bot::TaskId::ThrowGrenade;
	const bool spacing = now - m_spaceHoldAt < 2.5f;
	bool lift = false;
	const int cur = m_follower.CurrentNode();
	if( cur >= 0 && g.Valid( cur ) && ( g.At( cur ).flags & tf_nav::kNodeLift ))
		lift = true;
	if( from >= 0 && g.Valid( from ) && ( g.At( from ).flags & tf_nav::kNodeLift ))
		lift = true;
	const bool moves = fwd != 0.0f || side != 0.0f;
	const bool counts = s.status == tf_nav::Steer::Status::Moving && moves && !fighting && !spacing && !lift;
#ifdef TF_DEV_TESTS
	if( counts && ( TF_Bot_HoldMoveTarget() == pl->entindex() || TF_Bot_HoldMoveTarget() == -1 ))
		m_rrHeld = true;		// Send drops this frame's walk command: a deterministic no-progress on any map
#endif
	if( Note( m_rrWatch, m_follower.GoalNode(), remaining, link, counts, dt ))
	{
		OnNoProgress( pl, false );
	}
}

// ---- D1.2 - D1.5 ----
void CTfBot::OnNoProgress( CBasePlayer *pl, bool again )
{
	const float now = gpGlobals->time;
	const int goal = m_rrWatch.goal;
	const Vector feet = pl->pev->origin + Vector( 0, 0, pl->pev->mins.z );
	if( !again )
	{
		m_rrNFail = FailedStretch( m_rrWatch, m_rrFail );
		char links[64] = "-";
		int len = 0;
		for( int i = 0; i < m_rrNFail; i++ )
			len += snprintf( links + len, sizeof( links ) - len, "%s%d->%d", i ? "," : "", m_rrFail[i].from, m_rrFail[i].to );
		ALERT( at_console, "TFBOT no-progress slot=%d kind=%s goal=%d remaining=%.0f best=%.0f counted=%.1f links=%s pos=(%.0f %.0f %.0f)\n", m_index, WalkKindName( m_rrKind ), goal,
			m_follower.RemainingLength( tf_nav_world::Graph(), tf_nav_world::FromVector( feet )), m_rrWatch.best, kNoProgressSeconds, links, feet.x, feet.y, feet.z );
#ifdef TF_DEV_TESTS
		m_rrCount[0]++;
#endif
		for( int i = 0; i < m_rrNFail; i++ )
		{
			const float zAvoid = ZombieAvoidS( m_rrFail[i].from, m_rrFail[i].to, kRoundAvoid );		// P15cp.3: a zombie bot's jump link is shut for 3 s, not for the round
			m_blacklist.Add( m_rrFail[i].from, m_rrFail[i].to, zAvoid < 1.0e8f ? now + zAvoid : kRoundAvoid );
			if( ZombieJumpLink( m_rrFail[i].from, m_rrFail[i].to ))
				continue;		// P15cp.3: no map-wide report of a zombie's jump link
			if( ClimbCareful() && tf_nav_climb::State( m_rrFail[i].from, m_rrFail[i].to ) == tf_nav_climb::PlanState::Valid )
				continue;		// P15ci.5d (A4): a planned climb link's failures are learned (TFCLIMB try), not ledgered for the map
			tf_nav_world::ReportNoProgress( tf_bot_nav::kMask, m_rrFail[i].from, m_rrFail[i].to, pl->entindex(), tf_bot_manager::RoundEpoch());
		}
		AddLinks( m_rrLadder, m_rrFail, m_rrNFail );
	}
	Facts f = {};
	if( m_rrNFail > 0 )
	{
		const tf_nav::SearchResult r = PlanToResult( pl, goal, false );
		f.searchBusy = r == tf_nav::SearchResult::Busy;
		f.routeAvoiding = r == tf_nav::SearchResult::Found;
	}
	if( f.searchBusy )
	{
		m_rrPending = true;			// the per-frame search budget is spent: decide next frame, never read as "no route"
		return;
	}
	m_rrPending = false;
	f.otherTarget = OtherTarget( m_rrKind, false );
	const Step st = Next( m_rrLadder, goal, f, now );
	int target = -1;
	switch( st )
	{
	case Step::Reroute:
		target = m_goalNode;
		break;
	case Step::OtherTarget:
		OtherTarget( m_rrKind, true );
		break;
	case Step::Retry:
		for( int i = 0; i < m_rrLadder.nLinks; i++ )
			m_blacklist.Remove( m_rrLadder.links[i].from, m_rrLadder.links[i].to );
		if( PlanToResult( pl, goal, true ) == tf_nav::SearchResult::Busy )
		{
			m_rrLadder.retried = false;		// no search slot: try again next frame
			m_rrPending = true;
		}
		else
			target = m_goalNode;
		break;
	case Step::Wait:
		m_rrWaitActive = true;
		break;
	default:
		break;
	}
#ifdef TF_DEV_TESTS
	if( st != Step::None )
		m_rrCount[(int)st]++;
#endif
	if( st != Step::None )
		ALERT( at_console, "TFBOT reroute slot=%d step=%s goal=%d target=%d kind=%s nodes=%d\n", m_index, StepName( st ), goal, target, WalkKindName( m_rrKind ), m_follower.Active() ? 1 : 0 );
}

#ifdef TF_DEV_TESTS
int CTfBot::RerouteCount( int what ) const { return what >= 0 && what < 5 ? m_rrCount[what] : 0; }
#endif
