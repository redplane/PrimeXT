/*
tf_nav_follow.cpp - Tactical Force P14b: the path follower (engine-free)
Portions ported from SyPB (CCNHsK-Dev), GPL-3.0, SyPB_BOT/source/navigate.cpp (Bot::DoWaypointNav, SetWaypointOrigin,
HeadTowardWaypoint, CheckTerrain).
SyPB files carry the MIT notice: Copyright (c) 2003-2023, by HsK-Dev Blog; Copyright (c) 2003-2009, by Yet Another POD-Bot Development Team.
The port is used under GPL-3.0 and keeps that notice (see licenses/NOTICE.txt).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_nav_follow.h"
#include <string.h>

namespace tf_nav
{
float PathFollower::Rand01( void )
{
	m_rng = m_rng * 1664525u + 1013904223u;
	return (float)( m_rng >> 8 ) / 16777216.0f;
}

void PathFollower::Start( const Graph &g, const Path &p, AbilityMask m, const Vec3 &finalGoal, float now, unsigned randomSeed )
{
	m_count = p.count < 0 ? 0 : ( p.count > kMaxNodes ? kMaxNodes : p.count );
	if( m_count > 0 )
		memcpy( m_nodes, p.nodes, sizeof( int ) * m_count );
	m_idx = 0;
	m_mask = m;
	m_finalGoal = finalGoal;
	m_rng = randomSeed ? randomSeed : 1u;
	m_active = m_count > 0 && g.Valid( m_nodes[0] );
	m_progressInit = false;
	m_progressTime = now;
	m_targetSet = false;
}

void PathFollower::Clear( void )
{
	m_active = false;
	m_count = m_idx = 0;
	m_failedReplans = 0;
	m_progressInit = false;
	m_targetSet = false;
}

void PathFollower::NoteReplan( bool succeeded )
{
	if( succeeded )
		m_failedReplans = 0;
	else
		m_failedReplans++;
}

void PathFollower::Resume( float now )
{
	if( m_count <= 0 || m_idx >= m_count )
		return;
	m_active = true;
	m_progressInit = false;
	m_progressTime = now;
}

float PathFollower::RemainingLength( const Graph &g, const Vec3 &feet ) const
{
	if( !m_active || m_idx >= m_count || !g.Valid( m_nodes[m_idx] ))
		return 0.0f;
	const Vec3 head = m_targetSet ? m_target : g.At( m_nodes[m_idx] ).floor;
	float len = Dist3( feet, head );
	Vec3 at = g.At( m_nodes[m_idx] ).floor;
	for( int i = m_idx + 1; i < m_count; i++ )
	{
		if( !g.Valid( m_nodes[i] ))
			break;
		const Vec3 nx = g.At( m_nodes[i] ).floor;
		len += Dist3( at, nx );
		at = nx;
	}
	return len + Dist3( at, m_finalGoal );
}

bool PathFollower::CurrentLink( int &from, int &to ) const
{
	if( !m_active || m_idx <= 0 || m_idx >= m_count )
		return false;
	from = m_nodes[m_idx - 1];
	to = m_nodes[m_idx];
	return true;
}

bool PathFollower::SkipPast( int node, float now )
{
	if( !m_active )
		return false;
	for( int i = m_idx; i < m_count; i++ )
		if( m_nodes[i] == node )
		{
			m_idx = i;		// heading for the node it landed at: the follower walks on from there as after any landing
			m_targetSet = false;
			m_progressInit = false;
			m_progressTime = now;
			return true;
		}
	return false;
}

int PathFollower::RemainingWindow( int *nodes, int maxNodes ) const
{
	if( !m_active || !nodes || maxNodes <= 0 )
		return 0;
	int n = 0;
	for( int i = m_idx; i < m_count && n < maxNodes; i++ )
		nodes[n++] = m_nodes[i];
	return n;
}

// the slot of the link path[idx-1] -> path[idx] in path[idx-1], or -1
int PathFollower::SlotInto( const Graph &g, int idx ) const
{
	if( idx <= 0 || idx >= m_count || !g.Valid( m_nodes[idx - 1] ))
		return -1;
	const Node &a = g.At( m_nodes[idx - 1] );
	for( int s = 0; s < a.linkCount; s++ )
		if( a.links[s].to == m_nodes[idx] )
			return s;
	return -1;
}

// the target of the current node: its floor point, moved by a random wayzone offset for wide waypoints (the probe must accept it)
void PathFollower::SetTarget( const Graph &g, const IReachProbe *probe, const FollowParams &prm )
{
	const Node &n = g.At( m_nodes[m_idx] );
	m_target = n.floor;
	m_targetSet = true;
	if( m_idx + 1 >= m_count || n.radius < prm.wayzoneMinRadius || !probe )
		return;
	const float ang = Rand01() * 6.2831853f;
	const float r = sqrtf( Rand01()) * n.radius * 0.5f;
	Vec3 cand = n.floor;
	cand.x += cosf( ang ) * r;
	cand.y += sinf( ang ) * r;
	if( probe->Direct( n.floor, cand ))
		m_target = cand;
}

Steer PathFollower::Make( Steer::Status st, const Graph &g ) const
{
	Steer s = {};
	s.status = st;
	s.node = -1;
	s.blockedFrom = s.blockedTo = -1;
	s.obstacle.entIndex = -1;
	s.obstacle.serial = 0;
	s.style = ( m_mask & kAbilityRun ) ? MoveStyle::Run : MoveStyle::Walk;
	if( m_count > 0 && m_idx < m_count )
	{
		s.node = m_nodes[m_idx];
		s.target = m_target;
		const int slot = SlotInto( g, m_idx );
		if( slot >= 0 )
		{
			s.style = StyleFor( g, m_nodes[m_idx - 1], slot, m_mask );
			s.jumpVelocity = g.At( m_nodes[m_idx - 1] ).links[slot].jumpVelocity;
		}
	}
	return s;
}

// P14g: the link into the current node is blocked by a destroyable entity: stop in front of it and tell the agent
Steer PathFollower::ObstacleOrMoving( const Graph &g, const FollowParams &prm ) const
{
	Blocker b;
	const int slot = SlotInto( g, m_idx );
	if( prm.blockers && slot >= 0 && prm.blockers->Get( m_nodes[m_idx - 1], slot, b ))
	{
		Steer o = Make( Steer::Status::Obstacle, g );
		o.blockedFrom = m_nodes[m_idx - 1];
		o.blockedTo = m_nodes[m_idx];
		o.obstacle = b;
		return o;
	}
	return Make( Steer::Status::Moving, g );
}

Steer PathFollower::Update( const Graph &g, const AgentState &a, const IReachProbe *probe, const FollowParams &prm )
{
	if( m_failedReplans >= prm.maxReplans )
	{
		m_active = false;
		return Make( Steer::Status::Failed, g );
	}
	if( !m_active || m_idx >= m_count )
		return Make( Steer::Status::Idle, g );
	if( !g.Valid( m_nodes[m_idx] ))
	{
		m_active = false;
		return Make( Steer::Status::Failed, g );
	}
	if( !m_targetSet )
		SetTarget( g, probe, prm );
	if( m_idx > 0 && prm.blockers )
	{
		const Steer ob = ObstacleOrMoving( g, prm );		// still in front of the blocked link (the agent did not act on it yet)
		if( ob.status == Steer::Status::Obstacle )
		{
			const Node &prev = g.At( m_nodes[m_idx - 1] );
			if( Dist2( a.feet, prev.floor ) <= 128.0f )
				return ob;
		}
	}

	if( !m_progressInit )
	{
		m_progressInit = true;
		m_progressPos = a.feet;
		m_progressTime = a.now;
	}

	// reached the current node?
	const Node &cur = g.At( m_nodes[m_idx] );
	float reach = cur.radius * 0.5f;
	if( reach < prm.minReach )
		reach = prm.minReach;
	const float dz = a.feet.z - cur.floor.z;
	bool atNode = Dist2( a.feet, cur.floor ) <= reach && ( ( dz < 0 ? -dz : dz ) <= prm.reachZ || ( prm.reachBelow && dz > prm.reachZ ));
	if( atNode && prm.landJumps && !a.onGround && m_idx > 0 )
	{
		const MoveStyle in = Make( Steer::Status::Moving, g ).style;
		if( in == MoveStyle::Jump || in == MoveStyle::CrouchJump )
			atNode = false;		// italy-balcony-waypoints: a jump is only done when the agent stands on the far side
	}
	if( atNode )
	{
		if( m_idx + 1 >= m_count )
		{
			Steer done = Make( Steer::Status::Arrived, g );
			m_active = false;
			return done;
		}
		const MoveStyle into = Make( Steer::Status::Moving, g ).style;
		m_idx++;
		// corner cutting: skip the next node when it is directly reachable, at most one per update, only on plain walking links
		const bool plainIn = into == MoveStyle::Walk || into == MoveStyle::Run;
		if( plainIn && m_idx + 1 < m_count && probe )
		{
			const int slot = SlotInto( g, m_idx + 1 );
			const MoveStyle out = slot >= 0 ? StyleFor( g, m_nodes[m_idx], slot, m_mask ) : MoveStyle::Walk;
			const bool plainOut = out == MoveStyle::Walk || out == MoveStyle::Run;
			if( plainOut && probe->Direct( a.feet, g.At( m_nodes[m_idx + 1] ).floor ))
				m_idx++;
		}
		SetTarget( g, probe, prm );
		m_progressPos = a.feet;
		m_progressTime = a.now;
		return ObstacleOrMoving( g, prm );
	}

	// stuck detection: less than stuckDistance travelled in stuckWindow while on the ground
	bool flat = false;		// bot-stuck-crouch-jump: progress is measured across the floor only (a hop in place changes the height, not the place)
	if( prm.airborneStuck )
	{
		const MoveStyle st = Make( Steer::Status::Moving, g ).style;
		flat = st != MoveStyle::Ladder && st != MoveStyle::Swim && st != MoveStyle::Drop;
	}
	const float moved = flat ? Dist2( a.feet, m_progressPos ) : Dist3( a.feet, m_progressPos );
	if(( !a.onGround && !flat ) || moved >= prm.stuckDistance )
	{
		m_progressPos = a.feet;
		m_progressTime = a.now;
	}
	else if( a.now - m_progressTime >= prm.stuckWindow )
	{
		Steer stuck = Make( Steer::Status::Stuck, g );
		stuck.blockedFrom = m_idx > 0 ? m_nodes[m_idx - 1] : -1;
		stuck.blockedTo = m_nodes[m_idx];
		m_active = false;
		return stuck;
	}
	return Make( Steer::Status::Moving, g );
}
}
