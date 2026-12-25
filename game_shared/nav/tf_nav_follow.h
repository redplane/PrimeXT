/*
tf_nav_follow.h - Tactical Force P14b: the path follower, shared by NPCs and bots (engine-free)
It does not move anything: it tells the agent where to go next, at what move style, when it has arrived and when it is stuck.
Portions ported from SyPB (CCNHsK-Dev), GPL-3.0, SyPB_BOT/source/navigate.cpp (Bot::DoWaypointNav, SetWaypointOrigin,
HeadTowardWaypoint, CheckTerrain).
SyPB files carry the MIT notice: Copyright (c) 2003-2023, by HsK-Dev Blog; Copyright (c) 2003-2009, by Yet Another POD-Bot Development Team.
The port is used under GPL-3.0 and keeps that notice (see licenses/NOTICE.txt).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_nav_search.h"

namespace tf_nav
{
// "can this hull go straight from A to B" (the server answers with a hull trace)
class IReachProbe { public: virtual ~IReachProbe() {} virtual bool Direct( const Vec3 &from, const Vec3 &to ) const = 0; };

struct AgentState { Vec3 feet; Vec3 velocity; bool onGround; float now; };

struct FollowParams
{
	float minReach = 24.0f, reachZ = 40.0f, stuckWindow = 1.0f, stuckDistance = 8.0f;
	int maxReplans = 3;
	float wayzoneMinRadius = 32.0f;
	bool reachBelow = false;			// P15cg.1: a node more than reachZ below the feet counts as reached once the agent stands over it (bots: a mid-air waypoint over a ledge lip is only reached by falling past it)
	bool airborneStuck = false;			// bot-stuck-crouch-jump: a jump, walk or crouch link on which the agent hops in place (airborne, less than stuckDistance across the floor in stuckWindow) is stuck too; a ladder, a swim and a drop never are
	bool landJumps = false;			// italy-balcony-waypoints: the node at the end of a jump or crouch-jump link is reached only with the feet on the ground (passing it in the air, still below the ledge, advanced the path while the agent fell back; zombie bots)
	const LinkBlockers *blockers = nullptr;		// P14g: the links blocked by a destroyable entity; the follower stops in front of one (Status::Obstacle)
};

struct Steer
{
	enum class Status { Idle, Moving, Arrived, Stuck, Failed, Obstacle } status;	// Obstacle (P14g) last: the numbers of the others are unchanged
	Vec3 target;
	MoveStyle style;
	Vec3 jumpVelocity;
	int node;						// the node being approached (-1 when none)
	int blockedFrom, blockedTo;		// valid when Stuck (blockedFrom is -1 when the agent was still heading for the first node) and when Obstacle
	Blocker obstacle;			// valid when Obstacle: the entity in the way of the link blockedFrom -> blockedTo
};

class PathFollower
{
public:
	// The failed re-plan counter survives Start (the agent reports NoteReplan); Clear resets everything.
	void Start( const Graph &g, const Path &p, AbilityMask m, const Vec3 &finalGoal, float now, unsigned randomSeed );
	void Clear( void );
	bool Active( void ) const { return m_active; }
	Steer Update( const Graph &g, const AgentState &a, const IReachProbe *probe, const FollowParams &prm = FollowParams() );
	int RemainingWindow( int *nodes, int maxNodes ) const;
	int GoalNode( void ) const { return m_count > 0 ? m_nodes[m_count - 1] : -1; }
	int CurrentNode( void ) const { return m_active && m_idx < m_count ? m_nodes[m_idx] : -1; }	// P14r: the node it is heading for
	int PrevNode( void ) const { return m_idx > 0 && m_idx <= m_count ? m_nodes[m_idx - 1] : -1; }	// P14r: the node it came from (the start of the link it is on)
	const Vec3 &FinalGoal( void ) const { return m_finalGoal; }
	void NoteReplan( bool succeeded );
	// P15cg.1: active again on the same path and node, the progress clock restarted (a stuck report switched the follower off; the bot nudges and goes on). No-op for an empty path.
	void Resume( float now );
	// P15cg.1: the length of the route left: feet to the node being approached (its target point), the links to the end, the last node to the final goal (3D). 0 when inactive.
	float RemainingLength( const Graph &g, const Vec3 &feet ) const;
	// P15cg.1: the link being walked (PrevNode -> CurrentNode); false while heading for the first node
	bool CurrentLink( int &from, int &to ) const;
	// P15ci.5d: the agent climbed the link into `node` on its own (the climb executor): the follower heads for that node (it landed beside it: the next link starts from there as after any landing); false when the node is not in the rest of the path
	bool SkipPast( int node, float now );

private:
	float Rand01( void );
	void SetTarget( const Graph &g, const IReachProbe *probe, const FollowParams &prm );
	int SlotInto( const Graph &g, int idx ) const;
	Steer Make( Steer::Status st, const Graph &g ) const;
	Steer ObstacleOrMoving( const Graph &g, const FollowParams &prm ) const;

	int m_nodes[kMaxNodes];
	int m_count = 0, m_idx = 0;
	bool m_active = false;
	AbilityMask m_mask = 0;
	Vec3 m_finalGoal = {};
	Vec3 m_target = {};
	unsigned m_rng = 1;
	int m_failedReplans = 0;
	bool m_progressInit = false;
	Vec3 m_progressPos = {};
	float m_progressTime = 0.0f;
	bool m_targetSet = false;
};
}
