/*
npc_base_nav.cpp - Tactical Force P14q: the navigation adapter and the obstacle pipeline of every NPC type (moved from CNpcHuman, see npc_base.h)
The only place an NPC meets tf_nav (P14b) and tf_npc_break (P14g). Every query takes FeetPos(): the origin height of the bottom of the box.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "npc/npc_base.h"
#include "npc/tf_npc_spawner.h"
#include "npc/tf_npc_team.h"
#include <math.h>

using namespace tf_nav;

//=========================================================
// The navigation adapter: the only place the NPC meets tf_nav (P14b)
//=========================================================
BOOL CNpcBase::FillRouteFromFollower( int flags )
{
	int nodes[ROUTE_SIZE];
	const int n = m_navFollower.RemainingWindow( nodes, ROUTE_SIZE - 1 );
	const tf_nav::Graph &g = tf_nav_world::Graph();

	RouteNew();
	m_movementGoal = RouteClassify( flags );
	const Vector lift( 0.0f, 0.0f, -pev->mins.z );		// P14r: route points are at origin height (a feet origin: no lift; a player-model NPC: 36 u standing, 18 crouched)
	int out = 0;
	for( int i = 0; i < n && out < ROUTE_SIZE - 1; i++ )
	{
		m_Route[out].vecLocation = tf_nav_world::ToVector( g.At( nodes[i] ).floor ) + lift;
		m_Route[out].iType = flags;
		out++;
	}
	const bool reachesEnd = n == 0 || nodes[n - 1] == m_navFollower.GoalNode();
	if( reachesEnd )
	{
		m_Route[out].vecLocation = tf_nav_world::ToVector( m_navFollower.FinalGoal() ) + lift;
		m_Route[out].iType = flags | bits_MF_IS_GOAL;
		out++;
	}
	if( out < ROUTE_SIZE )
		m_Route[out].iType = 0;
	return out > 0;
}

BOOL CNpcBase::BuildRoute( const Vector &vecGoal, int iMoveFlag, CBaseEntity *pTarget )
{
	if( !tf_nav_world::Loaded())
		return BaseClass::BuildRoute( vecGoal, iMoveFlag, pTarget );

	m_bRouteBusy = false;
	const int from = tf_nav_world::NearestReachableNode( FeetPos(), m_ability, edict() );
	const int to = tf_nav_world::NearestReachableNode( vecGoal, m_ability, edict() );
	if( from < 0 || to < 0 )
		return BaseClass::BuildRoute( vecGoal, iMoveFlag, pTarget );

	float flDist;
	if( CheckLocalMove( GetAbsOrigin(), vecGoal, pTarget, &flDist ) == LOCALMOVE_VALID )
	{
		m_navFollower.Clear();
		return BaseClass::BuildRoute( vecGoal, iMoveFlag, pTarget );	// a straight walk: the single-segment route
	}

	Path *path = new Path();
	const SearchResult r = PlanPath( from, to, *path );		// P14g: the clear route, or through a breakable
	BOOL ok = FALSE;
	if( r == SearchResult::Found && path->count > 0 )
	{
		m_navFollower.Start( tf_nav_world::Graph(), *path, m_ability, tf_nav_world::FromVector( vecGoal ), gpGlobals->time, (unsigned)RANDOM_LONG( 1, 0x7fffffff ));
		m_vecMoveGoal = vecGoal;
		ok = FillRouteFromFollower( iMoveFlag );
		if( tf_npc_spawner::DebugLevel() >= 2 )
			ALERT( at_console, "TFNPC path idx=%d from=%d to=%d nodes=%d cost=%.0f\n", entindex(), from, to, path->count, path->cost );
	}
	else if( tf_npc_spawner::DebugLevel() >= 1 )
		ALERT( at_console, "TFNPC path idx=%d from=%d to=%d result=%s\n", entindex(), from, to, SearchResultName( r ));
	m_bRouteBusy = r == SearchResult::Busy;
	delete path;
	return ok;	// Busy (budget) or no path: false, the schedule fails and re-asks
}

BOOL CNpcBase::FRefreshRoute( void )
{
	if( m_navFollower.Active() && m_movementGoal == MOVEGOAL_LOCATION )
		return FillRouteFromFollower( bits_MF_TO_LOCATION );
	return BaseClass::FRefreshRoute();
}

// P14r fix (2026-12-02, human report): several zombies on one target bumped into the zombie that was striking, and the links into the spot were learned as
// blocked for every NPC of that ability set (two failures); when the striker died the others had NoPath and only stood facing the target. A body in the way is
// crowding, not a wall: nothing is learned or avoided, the walk is simply tried again.
CBaseEntity *CNpcBase::BodyInTheWay( const Vector &toward )
{
	const Vector centre = GetAbsOrigin() + ( pev->mins + pev->maxs ) * 0.5f;		// a feet-origin NPC (the Black Ops) and a centred one alike
	Vector dir = toward - centre;
	dir.z = 0.0f;
	const float d = dir.Length();
	if( d < 1.0f )
		return nullptr;
	dir = dir * ( 1.0f / d );
	TraceResult tr;
	UTIL_TraceHull( centre + Vector( 0, 0, 2 ), centre + Vector( 0, 0, 2 ) + dir * fminf( d, 48.0f ), dont_ignore_monsters, ( pev->maxs.z - pev->mins.z ) <= 36.5f ? head_hull : human_hull, edict(), &tr );
	if( !tr.pHit || ( tr.flFraction >= 1.0f && !tr.fStartSolid ))
		return nullptr;
	CBaseEntity *e = CBaseEntity::Instance( tr.pHit );
	if( !e || e == this || !( e->pev->flags & ( FL_MONSTER | FL_CLIENT )))	// alive, dying or dead: a body is crowding (it moves, falls flat or goes), never a wall
		return WideBodyScan() ? BodyAhead( centre, dir ) : nullptr;		// P15cm.3b: the trace met a door frame first: a body beside it still blocks the way
	return e;
}

// P15cm.3b: the nearest living monster or player within 56 u ahead of the NPC (more than 60 degrees off the way on does not count)
CBaseEntity *CNpcBase::BodyAhead( const Vector &centre, const Vector &dir )
{
	CBaseEntity *best = nullptr, *e = nullptr;
	float bestDist = 1e9f;
	while(( e = UTIL_FindEntityInSphere( e, centre, 56.0f )) != nullptr )
	{
		if( e == this || !( e->pev->flags & ( FL_MONSTER | FL_CLIENT )) || !e->IsAlive())
			continue;
		Vector to = e->pev->origin - centre;
		to.z = 0.0f;
		const float d = to.Length();
		if( d < 1.0f || ( to.x * dir.x + to.y * dir.y ) / d < 0.5f )
			continue;
		if( d < bestDist )
		{
			bestDist = d;
			best = e;
		}
	}
	return best;
}

void CNpcBase::HandleStuck( const Steer &steer )
{
	CBaseEntity *body = ( steer.blockedTo >= 0 && tf_nav_world::Graph().Valid( steer.blockedTo )) ? BodyInTheWay( tf_nav_world::ToVector( tf_nav_world::Graph().At( steer.blockedTo ).floor )) : nullptr;
	if( body )
	{
		if( tf_npc_spawner::DebugLevel() >= 1 )
			ALERT( at_console, "TFNPC crowd idx=%d link %d -> %d: %s %d in the way, not learned\n", entindex(), steer.blockedFrom, steer.blockedTo, STRING( body->pev->classname ), body->entindex());
		OnBodyInTheWay( body, steer );		// P15cm.3b: the type's own answer (the hostage: slide, re-route or wait); the re-plan below follows as before
	}
	else if( steer.blockedFrom >= 0 && steer.blockedTo >= 0 )
	{
		if( tf_nav_world::ReportStuck( m_ability, steer.blockedFrom, steer.blockedTo ))
		{
			// P14g: a breakable stands in the way (the nav layer recorded it; it is not a walkability failure)
			Blocker b;
			if( tf_nav_world::LinkBreakable( steer.blockedFrom, steer.blockedTo, b ))
			{
				tf_npc_break_server::Context ctx;
				MakeBreakContext( ctx );
				CBaseEntity *e = tf_npc_break_server::Resolve( b );
				if( e && tf_npc_break_server::MayBreak( ctx, e ) && StartBreak( e, steer.blockedFrom, steer.blockedTo ))
					return;
			}
		}
		m_navBlacklist.Add( steer.blockedFrom, steer.blockedTo, gpGlobals->time + 30.0f );
	}
	if( tf_npc_spawner::DebugLevel() >= 1 )
		ALERT( at_console, "TFNPC stuck idx=%d link %d -> %d, re-planning\n", entindex(), steer.blockedFrom, steer.blockedTo );

	if( Replan())
		m_navFollower.NoteReplan( true );
	else
	{
		m_navFollower.NoteReplan( false );
		m_navFollower.Clear();
		Stop();
		TaskFail();
	}
}

bool CNpcBase::Replan( void )
{
	const int goalNode = m_navFollower.GoalNode();
	const Vector goal = tf_nav_world::ToVector( m_navFollower.FinalGoal() );
	const int from = tf_nav_world::NearestReachableNode( FeetPos(), m_ability, edict() );
	Path *path = new Path();
	bool ok = false;
	if( from >= 0 && goalNode >= 0 && PlanPath( from, goalNode, *path ) == SearchResult::Found && path->count > 0 )
	{
		m_navFollower.Start( tf_nav_world::Graph(), *path, m_ability, tf_nav_world::FromVector( goal ), gpGlobals->time, (unsigned)RANDOM_LONG( 1, 0x7fffffff ));
		ok = FillRouteFromFollower( bits_MF_TO_LOCATION ) != FALSE;
	}
	delete path;
	return ok;
}

void CNpcBase::Move( float flInterval )
{
	if( m_navFollower.Active() && tf_nav_world::Loaded() && m_movementGoal == MOVEGOAL_LOCATION )
	{
		const AgentState as = { tf_nav_world::FromVector( FeetPos() ), tf_nav_world::FromVector( GetAbsVelocity() ), FBitSet( pev->flags, FL_ONGROUND ) != 0, gpGlobals->time };
		FollowParams prm;
		if( tf_npc_spawner::BreakEnabled())
			prm.blockers = &tf_nav_world::Blockers();
		const Steer s = m_navFollower.Update( tf_nav_world::Graph(), as, &tf_nav_world::HullProbe( edict() ), prm );
		if( s.status == Steer::Status::Obstacle )
		{
			HandleObstacle( s );
			return;
		}
		if( s.status == Steer::Status::Stuck )
		{
			HandleStuck( s );
			return;
		}
		if( s.status == Steer::Status::Failed )
		{
			if( tf_npc_spawner::DebugLevel() >= 1 )
				ALERT( at_console, "TFNPC path failed idx=%d\n", entindex() );
			m_navFollower.Clear();
			Stop();
			TaskFail();
			return;
		}
		if( prm.blockers && prm.blockers->Count() > 0 )
		{
			CheckBreakAhead();
			if( !m_navFollower.Active())
				return;
		}
		if( ExecuteStyle( s, flInterval ))		// P14r: a jump, a drop, a swim: the type moves itself
			return;
		// refill early (two slots left) so the walk does not stop at the end of the 8 slot window
		if( m_iRouteIndex >= ROUTE_SIZE - 3 && !( m_Route[m_iRouteIndex].iType & bits_MF_IS_GOAL ))
			FillRouteFromFollower( bits_MF_TO_LOCATION );
	}
	BaseClass::Move( flInterval );
}

//=========================================================
// Obstacles (P14g): the rules are pure (tf_npc_break); this is the engine side
//=========================================================
void CNpcBase::MakeBreakContext( tf_npc_break_server::Context &c ) const
{
	c.pos = FeetPos();
	c.defends = Defends();
	c.anchor = tf_nav_world::FromVector( m_vecTfAnchor );
	c.leash = tf_npc_mission::LeashRadius( m_iTfMission, DefendRadius());
	c.dps = BreakDps();
	c.runSpeed = WantedSpeed( true );
	c.maxHealth = tf_npc_spawner::BreakMaxHealth();
	c.allowBreak = tf_npc_spawner::BreakEnabled() && BreakDps() > 0.0f && CanFight();
	c.allyCount = 0;
	if( !c.allowBreak )
		return;
	for( int i = 1; i < gpGlobals->maxEntities && c.allyCount < tf_npc_break_server::kMaxAllies; i++ )
	{
		edict_t *ed = INDEXENT( i );
		if( FNullEnt( ed ) || ed->free || !( ed->v.flags & FL_MONSTER ) || ed == const_cast<CNpcBase *>( this )->edict())
			continue;
		CBaseEntity *e = CBaseEntity::Instance( ed );
		CNpcBase *npc = e ? dynamic_cast<CNpcBase *>( e ) : nullptr;
		if( !npc || !npc->IsAlive() || !tf_npc_team::SameTeam( m_iTfTeam, npc->Team()))
			continue;
		c.allies[c.allyCount++] = tf_nav_world::FromVector( Vector( npc->GetAbsOrigin().x, npc->GetAbsOrigin().y, npc->GetAbsOrigin().z + npc->pev->mins.z ));
	}
}

// The clear search (the breakable links closed), and when a breakable is known the break search (its links open, the time to break them added as
// walking distance); tf_npc_break::Decide chooses (Q2, Q3, Q9). The roll is kept per (breakable, goal) for 30 s.
SearchResult CNpcBase::PlanPath( int from, int to, Path &out )
{
	SearchResult rc = tf_nav_world::FindPath( from, to, m_ability, &m_navBlacklist, gpGlobals->time, out, PathLinkCost(), tf_nav_danger::kNoDanger );		// P15cb.9: NPCs ignore the learned danger
	if( rc == SearchResult::Busy || !tf_npc_spawner::BreakEnabled() || tf_nav_world::Blockers().Count() == 0 )
		return rc;
	tf_npc_break_server::Context ctx;
	MakeBreakContext( ctx );
	if( !ctx.allowBreak )
		return rc;
	const tf_npc_break_server::NpcLinkCost cost( ctx );
	Path *bp = new Path();
	const SearchResult rb = tf_nav_world::FindPath( from, to, m_ability, &m_navBlacklist, gpGlobals->time, *bp, &cost, tf_nav_danger::kNoDanger );
	Blocker bl = { -1, 0 };
	int bf = -1, bt = -1;
	tf_npc_break::SearchOutcome co = { rc == SearchResult::Found, out.cost, false };
	tf_npc_break::SearchOutcome bo = { rb == SearchResult::Found, bp->cost, false };
	bo.usesBreakable = bo.found && tf_npc_break_server::FirstBreakable( *bp, bl, bf, bt );
	bool memo = false, memoBroke = false;
	float roll = 0.0f;
	const bool needRoll = tf_npc_break::NeedsRoll( co, bo );
	const int key = bl.entIndex + bl.serial * 4096;
	if( needRoll )
	{
		if( m_tfRollMemo.Lookup( key, to, gpGlobals->time, memoBroke ))
		{
			memo = true;
			roll = memoBroke ? -1.0f : 101.0f;
		}
		else
			roll = RANDOM_FLOAT( 0.0f, 99.999f );
	}
	const tf_npc_break::Choice ch = tf_npc_break::Decide( co, bo, GoalKindNow(), roll, tf_npc_spawner::BreakChance());
	if( needRoll && !memo )
	{
		m_tfRollMemo.Store( key, to, gpGlobals->time, ch == tf_npc_break::Choice::Break );
		tf_npc_break_server::NoteDecision( ch == tf_npc_break::Choice::Break );
		if( tf_npc_spawner::DebugLevel() >= 1 )
			ALERT( at_console, "TFNPC break idx=%d roll obstacle=%d clearcost=%.0f breakcost=%.0f chance=%.0f roll=%.1f result=%s\n", entindex(), bl.entIndex, co.cost, bo.cost,
				tf_npc_spawner::BreakChance(), roll, ch == tf_npc_break::Choice::Break ? "break" : "detour" );
	}
	if( ch == tf_npc_break::Choice::Break )
	{
		out = *bp;
		rc = SearchResult::Found;
		m_iTfBreakShortcut = co.found ? 1 : 0;
	}
	else if( ch == tf_npc_break::Choice::NoPath )
	{
		out.count = 0;
		rc = SearchResult::NoPath;
	}
	delete bp;
	return rc;
}

void CNpcBase::HandleObstacle( const Steer &steer )
{
	const Blocker b = steer.obstacle;
	CBaseEntity *e = tf_npc_break_server::Resolve( b );
	if( !e || tf_npc_break_server::Gone( b ))
	{
		tf_nav_world::OpenBreakable( b );		// broken already: the link is open for everyone, the walk goes on
		return;
	}
	tf_npc_break_server::Context ctx;
	MakeBreakContext( ctx );
	if( tf_npc_break_server::MayBreak( ctx, e ) && StartBreak( e, steer.blockedFrom, steer.blockedTo ))
		return;
	m_navBlacklist.Add( steer.blockedFrom, steer.blockedTo, gpGlobals->time + tf_npc_break::kAvoidSeconds );		// not for this NPC now (explosive, area, no ammunition)
	if( tf_npc_spawner::DebugLevel() >= 1 )
		ALERT( at_console, "TFNPC break idx=%d obstacle=%d result=avoided link=%d->%d\n", entindex(), b.entIndex, steer.blockedFrom, steer.blockedTo );
	if( !Replan())
	{
		m_navFollower.Clear();
		Stop();
		TaskFail();
	}
}

void CNpcBase::CheckBreakAhead( void )
{
	int nodes[6];
	const int n = m_navFollower.RemainingWindow( nodes, 6 );
	const tf_nav::Graph &g = tf_nav_world::Graph();
	Blocker b = { -1, 0 };
	int from = -1, to = -1;
	for( int i = 0; i + 1 < n && from < 0; i++ )
	{
		if( !g.Valid( nodes[i] ))
			continue;
		const Node &nd = g.At( nodes[i] );
		for( int s = 0; s < nd.linkCount; s++ )
			if( nd.links[s].to == nodes[i + 1] && tf_nav_world::Blockers().Get( nodes[i], s, b ))
			{
				from = nodes[i];
				to = nodes[i + 1];
				break;
			}
	}
	if( from < 0 )
		return;
	CBaseEntity *e = tf_npc_break_server::Resolve( b );
	if( !e || tf_npc_break_server::Gone( b ))
		return;
	tf_npc_break_server::Context ctx;
	MakeBreakContext( ctx );
	if( !tf_npc_break_server::MayBreak( ctx, e ))
		return;
	const Vector centre = ( e->pev->absmin + e->pev->absmax ) * 0.5f;
	const Vector half = ( e->pev->absmax - e->pev->absmin ) * 0.5f;
	const Vector d = centre - FeetPos();
	const Vector out( fmaxf( fabsf( d.x ) - half.x, 0.0f ), fmaxf( fabsf( d.y ) - half.y, 0.0f ), fmaxf( fabsf( d.z ) - half.z, 0.0f ));
	if( out.Length() > BreakReach())
		return;
	Vector aim;
	if( !PickAimPoint( e, aim ))
		return;
	StartBreak( e, from, to );
}

bool CNpcBase::StartBreak( CBaseEntity *e, int from, int to )
{
	if( !e )
		return false;
	const Blocker b = tf_npc_break_server::BlockerOf( e );
	if( b.entIndex != m_tfBreakBlocker.entIndex || b.serial != m_tfBreakBlocker.serial )
		m_flTfBreakStarted = 0.0f;
	m_hTfBreakTarget = e;
	m_tfBreakBlocker = b;
	m_iTfBreakFrom = from;
	m_iTfBreakTo = to;
	m_flTfBreakWant = gpGlobals->time + 10.0f;
	if( tf_npc_spawner::DebugLevel() >= 1 )
		ALERT( at_console, "TFNPC break idx=%d obstacle=%d class=%s health=%.0f reason=%s result=start dist=%.0f\n", entindex(), b.entIndex, STRING( e->pev->classname ), e->pev->health,
			m_iTfBreakShortcut ? "shortcut" : "onlyway", ( e->Center() - GetAbsOrigin()).Length());
	m_navFollower.Clear();
	Stop();
	ChangeSchedule( GetScheduleOfType( SCHED_TF_BREAK ));
	return true;
}

void CNpcBase::EndBreak( const char *result, bool avoid )
{
	if( tf_npc_spawner::DebugLevel() >= 1 )
	{
		CBaseEntity *t = m_hTfBreakTarget;
		ALERT( at_console, "TFNPC break idx=%d obstacle=%d reason=%s health=%.0f shots=%d result=%s\n", entindex(), m_tfBreakBlocker.entIndex, m_iTfBreakShortcut ? "shortcut" : "onlyway",
			t ? t->pev->health : 0.0f, m_iTfBreakShots, result );
	}
	if( avoid && m_iTfBreakFrom >= 0 )
		m_navBlacklist.Add( m_iTfBreakFrom, m_iTfBreakTo, gpGlobals->time + tf_npc_break::kAvoidSeconds );
	m_hTfBreakTarget = nullptr;
	m_flTfBreakStarted = 0.0f;
	m_flTfBreakWant = 0.0f;
	m_bTfBreakReloading = false;
}

bool CNpcBase::BreakWanted( void )
{
	if( m_flTfBreakWant <= 0.0f )
		return false;					// nothing was started (or it ended)
	CBaseEntity *t = m_hTfBreakTarget;		// null as well when the broken entity was removed at once
	if( !t || tf_npc_break_server::Gone( m_tfBreakBlocker ))
	{
		EndBreak( "broken", false );
		return false;
	}
	if( gpGlobals->time > m_flTfBreakWant )
	{
		m_hTfBreakTarget = nullptr;
		m_flTfBreakStarted = 0.0f;
		m_flTfBreakWant = 0.0f;
		return false;
	}
	return true;
}

bool CNpcBase::PickAimPoint( CBaseEntity *e, Vector &out ) const
{
	tf_nav::Vec3 pts[9];
	tf_npc_break::AimPoints( tf_nav::MakeVec3( e->pev->absmin.x, e->pev->absmin.y, e->pev->absmin.z ), tf_nav::MakeVec3( e->pev->absmax.x, e->pev->absmax.y, e->pev->absmax.z ), pts );
	const Vector src = FeetPos() + Vector( 0, 0, 26 );
	for( int i = 0; i < 9; i++ )
	{
		const Vector p( pts[i].x, pts[i].y, pts[i].z );
		TraceResult tr;
		UTIL_TraceLine( src, p, dont_ignore_monsters, const_cast<CNpcBase *>( this )->edict(), &tr );
		if( tr.flFraction >= 1.0f || tr.pHit == e->edict())
		{
			out = p;
			return true;
		}
	}
	return false;
}
