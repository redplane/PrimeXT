/*
tf_bot_attack_run.cpp - Tactical Force P15cx.2: the Special Force attacker and the rescuer's route walk of a hostage round (CTfBot members; design H135 to H138, H154)
An attacker sweeps one escort route of the plan from the end nearer to it (AttackerPhase: Sweep, SweepBack, HoldZone, Hunt), fights every Rebel it sees through the normal task stack (a chase is limited to 15 m off
its route, ChaseAllowed), holds the zone entrances at the route's end until a rescuer with followers is near the zone, then hunts freely. A long-rifle attacker (a sniper or marksman rifle) holds the near end of each
long hall, scoped, up to 8 s while the others move down it, then moves on (LongRifleHallMove). A rescuer leads along the route the plan chose for him and holds in cover while no route is clear (RescueRouteStep).
The plan (roles, route board, rescuer choice) is tf_bot_flank_run.cpp; the pure rules are game_shared/bot/tf_bot_escort.{h,cpp}. Bots are multiplayer only.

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
#include "tf_hostage_server.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_steer.h"
#include "bot/tf_bot_nav.h"
#include "nav/tf_nav_world.h"
#include "bot/tf_bot_flank_run.h"
#include "bot/tf_bot_escort.h"
#include "bot/tf_bot_escort_routes.h"
#include "weapons/tf_weapon_registry.h"
#include <math.h>
#include <stdio.h>

using namespace tf_bot;

namespace
{
Vector FeetOf( CBasePlayer *pl ) { return pl->pev->origin + Vector( 0, 0, pl->pev->mins.z ); }
void ToArr( const Vector &v, float out[3] ) { out[0] = v.x; out[1] = v.y; out[2] = v.z; }
constexpr float kZoneKeepOutU = 3.0f * 39.37f;		// an attacker never stands inside a rescue zone or within this of its box (the hostages need the room)
constexpr float kWalkAheadU = 12.0f * 39.37f;		// the point an attacker walks to is this far ahead of it on its route
constexpr float kNearEndU = 3.0f * 39.37f;			// a long-rifle attacker is at a hall's near end within this

bool PointOutside( const float ( *pts )[3], int n, float d, float out[3] )
{
	if( !tf_bot_escort::PointAlongPolyline( pts, n, d, out ))
		return false;
	for( int guard = 0; guard < 64 && d > 0.0f; guard++ )
	{
		if( tf_hostage_server::ZoneDistance( Vector( out[0], out[1], out[2] )) >= kZoneKeepOutU )
			break;
		d -= 40.0f;
		if( d < 0.0f )
			d = 0.0f;
		tf_bot_escort::PointAlongPolyline( pts, n, d, out );
	}
	return true;
}

int RoutePtsOf( int group, int route, float ( *out )[3] )
{
	return tf_bot_escort_routes::RoutePoints( group, route, out, tf_bot_escort_routes::kMaxRoutePoints );
}
}

// ---- the 10 Hz decision of an attacker ----
void CTfBot::AttackDecide( CBasePlayer *pl, float now )
{
	namespace fs = tf_bot_flank_server;
	using namespace tf_bot_escort;
	const int group = fs::AttackGroupOf( m_index ), route = fs::AttackRouteOf( m_index );
	if( fs::PlanId() != m_attackPlan || group != m_attackGroup || route != m_attackRoute )
	{
		m_attackPlan = fs::PlanId();
		m_attackGroup = group;
		m_attackRoute = route;
		m_attackPhase = route < 0 ? (unsigned char)AttackPhase::Hunt : (unsigned char)AttackPhase::Sweep;
		m_attackHeadZone = fs::SweepToZone( m_index );
		m_hallDone = 0;
		m_hallHeldSince = -1.0f;
		m_attackLastPhaseLogged = -1;
		m_attackBest = -1.0f;
	}
	const AttackPhase prev = (AttackPhase)m_attackPhase;
	AttackPhase next = prev;
	static float pts[tf_bot_escort_routes::kMaxRoutePoints][3];
	const Vector feet = FeetOf( pl );
	float along = 0.0f;
	if( route >= 0 )
	{
		const int n = RoutePtsOf( group, route, pts );
		if( n >= 2 )
		{
			float f3[3];
			ToArr( feet, f3 );
			along = AlongPolyline( pts, n, f3 );
			const float *end = m_attackHeadZone ? pts[n - 1] : pts[0];
			AttackIn in;
			in.hostagesNeedRescue = fs::HostagesNeedRescue();
			in.routeEndIsZone = m_attackHeadZone;
			in.reachedEnd = ( feet - Vector( end[0], end[1], end[2] )).Length() <= kClearEndU;
			in.rescuerToZoneU = fs::RescuerToZone( group );
			float ra = 0.0f;
			in.aheadOfRescuerU = fs::RescuerAlong( group, route, ra ) ? along - ra : -1.0f;
			next = AttackerPhase( in, prev );
			if( prev == AttackPhase::Sweep && next == AttackPhase::SweepBack )
			{
				m_attackHeadZone = true;
				m_attackBest = -1.0f;
			}
		}
	}
	else
		next = fs::HostagesNeedRescue() ? AttackPhase::Hunt : AttackPhase::Hunt;
	if( next != prev || m_attackLastPhaseLogged < 0 )
	{
		m_attackLastPhaseLogged = (int)next;
		ALERT( at_console, "TFBOTH attack slot=%d route=%d group=%d phase=%s along=%.1f\n", m_index, route, group, AttackPhaseName( next ), along / tf_bot_escort::kUnitsPerMeter );
	}
	m_attackPhase = (unsigned char)next;
	const Role want = next == AttackPhase::Hunt ? Role::None : Role::Attack;
	SetPlanMode( want == Role::Attack );		// the routes of the plan are made of the hostage's links (drops, jumps, crouches): an attacker walks them with the same abilities, so the point 12 m ahead on the route is reachable
	m_hostageTask = HostageTask::None;
	m_followers = 0;
	m_hostageEnt = 0;
	RemoveMissionTasks();
	if( want != m_role )
		m_follower.Clear();
	m_role = want;
	m_hostageGroup = -1;
	m_moveCap = 0.0f;
	if( want != Role::None )
		m_tasks.Push( TaskStack::Make( TaskId::MoveToPosition ));
	(void)now;
}

// the chase limit of an attacker (H137): a target farther than 15 m off the route is not chased (CloseIn, the hunt after a lost sight)
bool CTfBot::AttackChaseBlocked( const Vector &target ) const
{
	namespace fs = tf_bot_flank_server;
	if( !m_hostageActive || m_role != Role::Attack )
		return false;
	const int group = fs::AttackGroupOf( m_index ), route = fs::AttackRouteOf( m_index );
	if( group < 0 || route < 0 )
		return false;
	static float pts[tf_bot_escort_routes::kMaxRoutePoints][3];
	const int n = RoutePtsOf( group, route, pts );
	if( n < 2 )
		return false;
	float t[3];
	ToArr( target, t );
	return !tf_bot_escort::ChaseAllowed( tf_bot_escort::DistToPolyline( pts, n, t ), (tf_bot_escort::AttackPhase)m_attackPhase );
}

// ---- the walk of the Attack role ----
void CTfBot::AttackStep( CBasePlayer *pl, float dt )
{
	namespace fs = tf_bot_flank_server;
	using namespace tf_bot_escort;
	const float now = gpGlobals->time;
	const int group = fs::AttackGroupOf( m_index ), route = fs::AttackRouteOf( m_index );
	static float pts[tf_bot_escort_routes::kMaxRoutePoints][3];
	const int n = group >= 0 && route >= 0 ? RoutePtsOf( group, route, pts ) : 0;
	if( n < 2 )
	{
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	}
	const Vector feet = FeetOf( pl );
	float f3[3];
	ToArr( feet, f3 );
	const float len = PolylineLength( pts, n ), myAlong = AlongPolyline( pts, n, f3 );
	const AttackPhase ph = (AttackPhase)m_attackPhase;
	// P15cx.8 (H182, C2): a clearer for a leading rescuer holds when he is more than 30 m ahead of the rescuer and goes on within 20 m
	if( fs::ClearForOf( m_index ) > 0 && ph != AttackPhase::HoldZone && m_attackHeadZone )
	{
		float ra = 0.0f;
		if( fs::RescuerAlong( group, route, ra ))
		{
			const bool was = m_clearHolding;
			m_clearHolding = ClearerHolds( myAlong - ra, m_clearHolding );
			if( m_clearHolding != was && now >= m_clearLogAt - 1.0f )
			{
				m_clearLogAt = now + 1.0f;
				ALERT( at_console, "TFBOTH clearer slot=%d for=%d ahead=%.1f move=%s\n", m_index, fs::ClearForOf( m_index ), ( myAlong - ra ) / tf_bot_escort::kUnitsPerMeter, m_clearHolding ? "hold" : "go" );
			}
			if( m_clearHolding )
			{
				float ahead[3];
				PointAlongPolyline( pts, n, myAlong + 10.0f * tf_bot_escort::kUnitsPerMeter, ahead );
				Look( pl, Vector( ahead[0], ahead[1], ahead[2] + 40.0f ), dt, 1.0f );
				Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
				return;
			}
		}
		else
			m_clearHolding = false;
	}
	Vector zone( 0, 0, 0 );
	const int zn = tf_bot_escort_routes::ZoneOf( group );
	const bool haveZone = zn >= 0 && tf_hostage_server::ZonePoint( zn, zone );
	if( ph == AttackPhase::HoldZone )
	{
		// a post at the route's end outside the zone box, each attacker a few metres apart along the route; the view on the zone
		const float d = len - 4.0f * tf_bot_escort::kUnitsPerMeter * (float)( m_index % 3 );
		float post[3];
		PointOutside( pts, n, d > 0.0f ? d : 0.0f, post );
		const Vector pv( post[0], post[1], post[2] );
		if( now >= m_attackLogAt )
		{
			m_attackLogAt = now + 4.0f;
			ALERT( at_console, "TFBOTH attack slot=%d route=%d phase=hold-zone along=%.1f post-dist=%.1f\n", m_index, route, myAlong / tf_bot_escort::kUnitsPerMeter, ( pv - feet ).Length2D() / tf_bot_escort::kUnitsPerMeter );
		}
		if(( pv - feet ).Length2D() > 80.0f || fabsf( pv.z - feet.z ) > 80.0f )
		{
			WalkTo( pl, pv, dt, false, true );
			return;
		}
		if( haveZone )
			Look( pl, zone + Vector( 0, 0, 40.0f ), dt, 1.0f );
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	}
	// the direction of the walk: toward the zone end or toward the hostage end
	const bool toZone = m_attackHeadZone;
	// the long hall holds of a long-rifle attacker (H154): at the near end of a hall, scoped, up to 8 s while the others move down it, then on
	if( fs::LongRifle( m_index ))
	{
		tf_bot_escort_routes::Hall halls[8];
		const int nh = tf_bot_escort_routes::Halls( group, route, halls, 8 );
		for( int i = 0; i < nh; i++ )
		{
			if( m_hallDone & ( 1u << i ))
				continue;
			const Vector nearEnd = toZone ? halls[i].nearEnd : halls[i].farEnd, farEnd = toZone ? halls[i].farEnd : halls[i].nearEnd;
			const bool atNear = ( feet - nearEnd ).Length2D() <= kNearEndU && fabsf( feet.z - nearEnd.z ) < 80.0f;
			if( !atNear )
			{
				if( m_hallHeldSince >= 0.0f && ( feet - nearEnd ).Length2D() > 2.0f * kNearEndU )
					m_hallHeldSince = -1.0f;
				continue;
			}
			if( m_hallHeldSince < 0.0f )
				m_hallHeldSince = now;
			bool otherAtFar = false;
			for( int b = 1; b <= gpGlobals->maxClients && !otherAtFar; b++ )
			{
				if( b == m_index || fs::AttackRouteOf( b ) != route || fs::AttackGroupOf( b ) != group )
					continue;
				CBasePlayer *op = (CBasePlayer *)UTIL_PlayerByIndex( b );
				if( op && op->IsAlive() && ( FeetOf( op ) - farEnd ).Length() <= 5.0f * tf_bot_escort::kUnitsPerMeter )
					otherAtFar = true;
			}
			const float held = now - m_hallHeldSince;
			const HallMove mv = LongRifleHallMove( true, held, otherAtFar );
			if( mv == HallMove::Hold )
			{
				if( now >= m_attackLogAt )
				{
					m_attackLogAt = now + 2.0f;
					ALERT( at_console, "TFBOTH hall slot=%d action=hold held=%.1f hall=%d\n", m_index, held, i );
				}
				Look( pl, farEnd + Vector( 0, 0, 48.0f ), dt, 1.0f );
				unsigned short b = 0;
				if( pl->m_iFOV == 0 && now - m_hallZoomAt >= 1.0f && pl->m_pActiveItem )
				{
					const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindById( pl->m_pActiveItem->iWeaponID());
					if( we && ( we->weaponClass == tf_weapon_registry::WeaponClass::SniperRifle || we->weaponClass == tf_weapon_registry::WeaponClass::MarksmanRifle ))
					{
						b = kBtnAttack2;		// scoped
						m_hallZoomAt = now;
					}
				}
				Send( pl, 0.0f, 0.0f, 0.0f, b, dt );
				return;
			}
			m_hallDone |= 1u << i;
			m_hallHeldSince = -1.0f;
			ALERT( at_console, "TFBOTH hall slot=%d action=leave held=%.1f other-at-far=%d hall=%d\n", m_index, held, otherAtFar ? 1 : 0, i );
			if( pl->m_iFOV != 0 )
			{
				Send( pl, 0.0f, 0.0f, 0.0f, kBtnAttack2, dt );		// out of the scope before the walk
				return;
			}
		}
	}
	// no progress in the direction of the sweep for 8 s (a fight does not count: this step did not run): the walk aims further ahead, 16 s: further still
	if( now - m_attackLastAt > 1.0f )
		m_attackBestAt = now;
	m_attackLastAt = now;
	const float prog = toZone ? myAlong : len - myAlong;
	if( prog > m_attackBest + 3.0f * tf_bot_escort::kUnitsPerMeter || m_attackBest < 0.0f )
	{
		m_attackBest = prog;
		m_attackBestAt = now;
	}
	const float stalled = now - m_attackBestAt;
	const float ahead = stalled > 16.0f ? 3.0f * kWalkAheadU : ( stalled > 8.0f ? 2.0f * kWalkAheadU : kWalkAheadU );
	// the point to walk to: about 12 m ahead on the route in the direction of the sweep (the zone end outside the box)
	float target[3];
	if( toZone )
	{
		const float want = myAlong + ahead;
		if( want >= len - 1.0f )
			PointOutside( pts, n, len, target );
		else
			PointOutside( pts, n, want, target );
	}
	else
	{
		const float want = myAlong - ahead;
		PointAlongPolyline( pts, n, want > 0.0f ? want : 0.0f, target );
	}
	if( ph == AttackPhase::SweepBack && fs::HostagesNeedRescue())
	{
		float ra = 0.0f;
		if( fs::RescuerAlong( group, route, ra ) && SweepBackHolds( myAlong - ra ))
		{
			if( haveZone )
				Look( pl, zone + Vector( 0, 0, 40.0f ), dt, 1.0f );
			Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );		// far enough ahead of the rescuer: wait for him
			return;
		}
	}
	if( now >= m_attackLogAt )
	{
		m_attackLogAt = now + 5.0f;
		ALERT( at_console, "TFBOTH attack slot=%d route=%d phase=%s along=%.1f len=%.1f dir=%s pos=(%.0f %.0f %.0f)\n", m_index, route, AttackPhaseName( ph ), myAlong / tf_bot_escort::kUnitsPerMeter, len / tf_bot_escort::kUnitsPerMeter, toZone ? "to-zone" : "to-hostages", feet.x, feet.y, feet.z );
	}
	WalkTo( pl, Vector( target[0], target[1], target[2] ), dt, false, true );
}

// ---- P15cx.6 (H175): the guard of a rescuer: close to him and his hostages, covers them, walks 5 m ahead of him on the lead; never hunts ----
void CTfBot::GuardDecide( CBasePlayer *pl, float now )
{
	namespace fs = tf_bot_flank_server;
	(void)now;
	SetPlanMode( true );
	m_hostageTask = HostageTask::None;
	m_followers = 0;
	m_hostageEnt = 0;
	RemoveMissionTasks();
	if( m_role != Role::GuardRescue )
	{
		m_follower.Clear();
		m_guardSpotValid = false;
	}
	m_role = Role::GuardRescue;
	m_hostageGroup = -1;
	m_moveCap = 0.0f;
	Vector anchor;
	bool leading = false;
	int r = 0;
	if( fs::GuardAnchor( m_index, anchor, leading, r ))
	{
		m_hostageCentre = anchor;
		m_campNode = -1;
	}
	m_tasks.Push( TaskStack::Make( TaskId::MoveToPosition ));
	(void)pl;
}

namespace
{
// the point `ahead` u in front of a rescuer: along the route the plan gave him, else straight toward the nearest rescue zone
bool AheadOf( int rescuerSlot, const Vector &from, float ahead, Vector &out )
{
	namespace fs = tf_bot_flank_server;
	static float pts[tf_bot_escort_routes::kMaxRoutePoints][3];
	const int group = fs::GroupOfSlot( rescuerSlot ), choice = fs::RescuerRoute( rescuerSlot );
	if( group >= 0 && choice >= 0 )
	{
		const int n = RoutePtsOf( group, choice, pts );
		if( n >= 2 )
		{
			float f3[3], o[3];
			ToArr( from, f3 );
			const float along = tf_bot_escort::AlongPolyline( pts, n, f3 );
			if( tf_bot_escort::PointAlongPolyline( pts, n, along + ahead, o ))
			{
				out = Vector( o[0], o[1], o[2] );
				return true;
			}
		}
	}
	Vector zp;
	if( tf_hostage_server::NearestZone( from, zp ) < 0 )
		return false;
	Vector d = zp - from;
	d.z = 0.0f;
	const float len = d.Length();
	out = len <= ahead || len < 1.0f ? zp : Vector( from.x + d.x / len * ahead, from.y + d.y / len * ahead, from.z );
	return true;
}
}

void CTfBot::GuardStep( CBasePlayer *pl, float dt )
{
	namespace fs = tf_bot_flank_server;
	using namespace tf_bot_escort;
	const float now = gpGlobals->time;
	Vector anchor;
	bool leading = false;
	int rescuer = 0;
	if( !fs::GuardAnchor( m_index, anchor, leading, rescuer ))
	{
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	}
	m_hostageCentre = anchor;
	const Vector feet = FeetOf( pl );
	const float dist = ( feet - anchor ).Length2D();
	const GuardMove mv = GuardAction( leading, dist );
	if( (int)mv != m_guardMove || now >= m_guardLogAt )
	{
		m_guardMove = (int)mv;
		m_guardLogAt = now + 5.0f;
		ALERT( at_console, "TFBOTH guard slot=%d for=%d move=%s dist-group=%.1f leading=%d\n", m_index, rescuer, GuardMoveName( mv ), dist / tf_bot_escort::kUnitsPerMeter, leading ? 1 : 0 );
	}
	if( mv == GuardMove::Return )
	{
		m_guardSpotValid = false;
		WalkTo( pl, anchor, dt, false, true );
		return;
	}
	CBasePlayer *rp = (CBasePlayer *)UTIL_PlayerByIndex( rescuer );
	if( mv == GuardMove::Ahead && rp )
	{
		Vector target;
		const float aheadU = fs::ClearForOf( m_index ) == rescuer ? kGuardClearAheadU : kGuardAheadU;		// P15cx.8 (C4): a guard that clears walks 15 m ahead
		if( AheadOf( rescuer, FeetOf( rp ), aheadU, target ) && ( target - feet ).Length2D() > 90.0f )
		{
			WalkTo( pl, target, dt, false, true );
			return;
		}
		Look( pl, target + Vector( 0, 0, 40.0f ), dt, 1.0f );
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	}
	// cover: a spot 6 m from the group toward the threat (the last Rebel he saw, else the way ahead), kept while the group stays where it is
	Vector threat;
	bool haveThreat = false;
	if( now - m_lastSeenAt < 10.0f )
	{
		threat = m_lastSeenPos;
		haveThreat = true;
	}
	else if( AheadOf( rescuer, anchor, 12.0f * tf_bot_escort::kUnitsPerMeter, threat ))
		haveThreat = true;
	if( !m_guardSpotValid || ( anchor - m_guardSpotAnchor ).Length2D() > 4.0f * tf_bot_escort::kUnitsPerMeter )
	{
		Vector d = haveThreat ? threat - anchor : Vector( 1, 0, 0 );
		d.z = 0.0f;
		const float len = d.Length();
		Vector spot = len > 1.0f ? anchor + d * ( 6.0f * tf_bot_escort::kUnitsPerMeter / len ) : anchor;
		const int node = tf_bot_nav::NodeNearPoint( spot, 200.0f, m_edict );
		if( node >= 0 )
			spot = tf_nav_world::ToVector( tf_nav_world::Graph().At( node ).floor );
		m_guardSpot = spot;
		m_guardSpotAnchor = anchor;
		m_guardSpotValid = true;
	}
	if(( m_guardSpot - feet ).Length2D() > 70.0f || fabsf( m_guardSpot.z - feet.z ) > 80.0f )
	{
		WalkTo( pl, m_guardSpot, dt, false, true );
		return;
	}
	if( haveThreat )
		Look( pl, threat + Vector( 0, 0, 40.0f ), dt, 1.0f );
	Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
}

// H173 / H175: may this leashed rescuer or guard engage an enemy at that place (false: he is watched, not engaged)
bool CTfBot::RoleAllowsTarget( const Vector &enemyPos, float distToMe )
{
	if( !m_rescueLeash && m_role != Role::GuardRescue )
		return true;
	const float now = gpGlobals->time;
	const float toGroup = ( enemyPos - m_hostageCentre ).Length();
	const float sinceHit = now - m_hitAt;
	const bool guard = m_role == Role::GuardRescue;
	const bool ok = guard ? tf_bot_escort::GuardMayFight( toGroup, sinceHit >= 0.0f && sinceHit <= tf_bot_escort::kGuardHitS ) : tf_bot_escort::RescuerMayFight( distToMe, toGroup, sinceHit, false );
	if( now >= m_guardFightLogAt )
	{
		m_guardFightLogAt = now + 2.0f;
		if( guard )
			ALERT( at_console, "TFBOTH guard-fight slot=%d dist-group=%.1f dist-me=%.1f action=%s\n", m_index, toGroup / tf_bot_escort::kUnitsPerMeter, distToMe / tf_bot_escort::kUnitsPerMeter, ok ? "fight" : "ignore" );
		else
			ALERT( at_console, "TFBOTH rescuer-leash slot=%d dist=%.1f group=%.1f action=%s\n", m_index, distToMe / tf_bot_escort::kUnitsPerMeter, toGroup / tf_bot_escort::kUnitsPerMeter, ok ? "fight" : "ignore" );
	}
	return ok;
}

bool CTfBot::RoleMayThrowAt( const Vector &at )
{
	if( m_rescueLeash )
		return tf_bot_escort::RescuerMayThrow( false );
	if( m_role == Role::GuardRescue )
		return ( at - m_hostageCentre ).Length() <= tf_bot_escort::kGuardFightU;
	return true;
}

// ---- the rescuer's lead along the route the plan chose (H138, H158) ----
// true: this tick's movement was decided here (a hold in cover or a step along the route); false: no route walk (the zone logic of the lead goes on)
bool CTfBot::RescueRouteStep( CBasePlayer *pl, float dt )
{
	namespace fs = tf_bot_flank_server;
	using namespace tf_bot_escort;
	if( !fs::IsRescuer( m_index ))
		return false;
	const float now = gpGlobals->time;
	const int choice = fs::RescuerRoute( m_index );
	const int group = fs::GroupOfSlot( m_index );
	const bool leaveAtOnce = NewRescueRules();		// P15cx.6 (H174): no wait in cover, no hold at the route's middle
	if( choice == -1 && !leaveAtOnce )
	{
		// no route is clear yet: he stands in cover near his followers (the plan counts the wait: at most 20 s)
		m_leadStoppedAt = now;
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return true;
	}
	if( choice < 0 || group < 0 )
		return false;
	static float pts[tf_bot_escort_routes::kMaxRoutePoints][3];
	const int n = RoutePtsOf( group, choice, pts );
	if( n < 2 )
		return false;
	const Vector feet = FeetOf( pl );
	float f3[3];
	ToArr( feet, f3 );
	const float len = PolylineLength( pts, n ), myAlong = AlongPolyline( pts, n, f3 );
	if( myAlong >= len - 12.0f * tf_bot_escort::kUnitsPerMeter )
		return false;		// the last stretch into the zone: the lead's own zone logic
	// P15cx.8 (H182): the attackers clear the route, he follows behind them and never walks a stretch no teammate went through first
	float followCap = -1.0f;
	if( leaveAtOnce && fs::FollowOn() && m_followers > 0 )
	{
		const float front = fs::FrontOf( m_index );
		int otherBots = 0, humans = 0;
		fs::SfCounts( m_index, otherBots, humans );
		const bool onlyHumans = fs::ClearerCount( m_index ) == 0 && ( otherBots > 0 || humans > 0 );		// nobody is left who can clear (no attacker, guard or human): after 20 s of waiting the rescuers must go (logged no-clearer-left)
		if( onlyHumans )
		{
			if( m_followHoldSince < 0.0f )
				m_followHoldSince = now;
		}
		else
			m_followHoldSince = -1.0f;
		FollowIn fin = { myAlong, front, otherBots == 0 && humans == 0, onlyHumans, m_followHoldSince >= 0.0f ? now - m_followHoldSince : 0.0f };
		GoAloneWhy why = GoAloneWhy::None;
		const FollowMove mv = RescuerFollow( fin, &why );
		fs::NoteHeld( m_index, mv == FollowMove::Hold, now );
		if( (int)mv != m_followMove || now >= m_followLogAt )
		{
			if( mv == FollowMove::GoAlone && (int)mv != m_followMove )
				ALERT( at_console, "TFBOTH follow slot=%d route=%d my=%.1f front=%.1f gap=%.1f move=alone why=%s\n", m_index, choice, myAlong / tf_bot_escort::kUnitsPerMeter, front / tf_bot_escort::kUnitsPerMeter, ( front - myAlong ) / tf_bot_escort::kUnitsPerMeter, why == GoAloneWhy::NoBotTeammate && humans == 0 ? "no-clearer-left" : GoAloneWhyName( why ));
			else if( now >= m_followLogAt )
				ALERT( at_console, "TFBOTH follow slot=%d route=%d my=%.1f front=%.1f gap=%.1f move=%s why=%s\n", m_index, choice, myAlong / tf_bot_escort::kUnitsPerMeter, front / tf_bot_escort::kUnitsPerMeter, ( front - myAlong ) / tf_bot_escort::kUnitsPerMeter, mv == FollowMove::Walk ? "walk" : ( mv == FollowMove::Hold ? "hold" : "alone" ), mv == FollowMove::Hold ? ( front < 0.0f ? "no-clearer" : "behind-front" ) : GoAloneWhyName( why ));
			m_followMove = (int)mv;
			m_followLogAt = now + 2.0f;
		}
		if( mv == FollowMove::Hold )
		{
			// he waits behind the cleared front with his followers and looks along the route
			m_leadStoppedAt = now;
			float ahead[3];
			PointAlongPolyline( pts, n, myAlong + 10.0f * tf_bot_escort::kUnitsPerMeter, ahead );
			Look( pl, Vector( ahead[0], ahead[1], ahead[2] + 40.0f ), dt, 1.0f );
			Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
			return true;
		}
		if( mv == FollowMove::Walk )
			followCap = FollowTargetAlong( front );
	}
	else if( m_followers <= 0 )
		fs::NoteHeld( m_index, false, now );
	// on a route that is not clear he does not pass its middle (until it is, or the wait of 20 s is spent)
	const RouteState st = fs::RouteStateOf( group, choice );
	float mid[3];
	tf_bot_escort_routes::RouteMiddle( group, choice, mid );
	const float midAlong = AlongPolyline( pts, n, mid );
	if( !leaveAtOnce && myAlong >= midAlong - 3.0f * tf_bot_escort::kUnitsPerMeter && !RescuerMayPassMiddle( st, fs::RescuerWaited( m_index ) + ( m_rescueWaitStart >= 0.0f ? now - m_rescueWaitStart : 0.0f )))
	{
		if( m_rescueWaitStart < 0.0f )
			m_rescueWaitStart = now;
		m_leadStoppedAt = now;
		if( now >= m_rescueLogAt )
		{
			m_rescueLogAt = now + 4.0f;
			ALERT( at_console, "TFBOTH rescuer-wait slot=%d at=middle route=%d state=%s waited=%.1f\n", m_index, choice, RouteStateName( st ), now - m_rescueWaitStart );
		}
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return true;
	}
	m_rescueWaitStart = -1.0f;
	float target[3];
	float aheadU = 10.0f * tf_bot_escort::kUnitsPerMeter;
	if( leaveAtOnce )
	{
		// P15cx.6: no progress along the route for 8 s (a fight does not count: this step did not run) aims the walk further ahead (20 m), 16 s: 30 m, as an attacker's sweep does
		if( now - m_rescueLastAt > 1.0f )
			m_rescueBestAt = now;
		m_rescueLastAt = now;
		if( m_rescueBest < 0.0f || myAlong > m_rescueBest + 3.0f * tf_bot_escort::kUnitsPerMeter )
		{
			m_rescueBest = myAlong;
			m_rescueBestAt = now;
		}
		const float stalled = now - m_rescueBestAt;
		if( stalled > 16.0f )
			aheadU = 30.0f * tf_bot_escort::kUnitsPerMeter;
		else if( stalled > 8.0f )
			aheadU = 20.0f * tf_bot_escort::kUnitsPerMeter;
	}
	if( followCap >= 0.0f && followCap - myAlong < aheadU )
		aheadU = followCap - myAlong > 2.0f * tf_bot_escort::kUnitsPerMeter ? followCap - myAlong : 2.0f * tf_bot_escort::kUnitsPerMeter;
	PointAlongPolyline( pts, n, myAlong + aheadU, target );
	if( tf_hostage_server::ZoneDistance( Vector( target[0], target[1], target[2] )) < kZoneKeepOutU )
		PointOutside( pts, n, len, target );
	if( now >= m_rescueLogAt )
	{
		m_rescueLogAt = now + 5.0f;
		ALERT( at_console, "TFBOTH rescuer-walk slot=%d route=%d along=%.1f len=%.1f state=%s followers=%d pos=(%.0f %.0f %.0f) ahead=%.0f\n", m_index, choice, myAlong / tf_bot_escort::kUnitsPerMeter, len / tf_bot_escort::kUnitsPerMeter, RouteStateName( st ), m_followers, feet.x, feet.y, feet.z, aheadU / tf_bot_escort::kUnitsPerMeter );
	}
	WalkTo( pl, Vector( target[0], target[1], target[2] ), dt, false, true );
	return true;
}
