/*
tf_bot_escort_run.cpp - Tactical Force P15ct.5: the walk of the Special Force escort of a hostage round (CTfBot members; design H89, H110 to H112)
An escort walks 6-12 m ahead of its leader on his path (EscortAction), a flanker walks its escort route and pushes into the zone when the leader is near it (FlankerPace), a covering bot stays by a
hostage that runs alone to a zone (H112), and a leader keeps walking his route while he fights (H111). The plan itself (roles, groups, fetchers) is tf_bot_flank_run.cpp; the pure rules are
game_shared/bot/tf_bot_escort.{h,cpp}. Bots are multiplayer only.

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
#include "npc/npc_hostage.h"
#include "tf_hostage_server.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_nav.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_flank_run.h"
#include "bot/tf_bot_escort.h"
#include "bot/tf_bot_escort_routes.h"
#include "bot/tf_bot_perception.h"
#include "nav/tf_nav_world.h"
#include <math.h>
#include <stdio.h>

using namespace tf_bot;

namespace
{
constexpr float kRad2Deg = 180.0f / 3.14159265f;
Vector FeetOf( CBasePlayer *pl ) { return pl->pev->origin + Vector( 0, 0, pl->pev->mins.z ); }
void ToArr( const Vector &v, float out[3] ) { out[0] = v.x; out[1] = v.y; out[2] = v.z; }

// the distance from p to the polyline (nearest point of any segment)
float DistToPolyline( const float ( *pts )[3], int n, const float p[3] )
{
	if( n <= 0 )
		return 1e9f;
	float best = 1e30f;
	for( int i = 0; i < n; i++ )
	{
		const float *a = pts[i], *b = pts[i + 1 < n ? i + 1 : i];
		const float dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2];
		const float l2 = dx * dx + dy * dy + dz * dz;
		float t = l2 > 0.0001f ? ( ( p[0] - a[0] ) * dx + ( p[1] - a[1] ) * dy + ( p[2] - a[2] ) * dz ) / l2 : 0.0f;
		t = t < 0.0f ? 0.0f : ( t > 1.0f ? 1.0f : t );
		const float qx = a[0] + dx * t - p[0], qy = a[1] + dy * t - p[1], qz = a[2] + dz * t - p[2];
		const float d2 = qx * qx + qy * qy + qz * qz;
		if( d2 < best )
			best = d2;
	}
	return sqrtf( best );
}

constexpr float kZoneKeepOutU = 3.0f * 39.37f;		// an escort or a flanker never stands inside a rescue zone or within this of its box: the hostages need the room (cs_italy has a 128 u box)

// the point of the polyline at path distance d from its start, moved back along it until it is at least kZoneKeepOutU from every rescue zone (not before `minD`)
bool PointOutsideZone( const float ( *pts )[3], int n, float d, float minD, float out[3] )
{
	if( !tf_bot_escort::PointAlongPolyline( pts, n, d, out ))
		return false;
	for( int guard = 0; guard < 64 && d > minD; guard++ )
	{
		if( tf_hostage_server::ZoneDistance( Vector( out[0], out[1], out[2] )) >= kZoneKeepOutU )
			break;
		d -= 40.0f;
		if( d < minD )
			d = minD;
		tf_bot_escort::PointAlongPolyline( pts, n, d, out );
	}
	return true;
}

CNpcHostage *LivingHostage( int ent )
{
	if( ent <= 0 )
		return nullptr;
	edict_t *e = INDEXENT( ent );
	if( FNullEnt( e ) || e->free )
		return nullptr;
	CBaseEntity *b = CBaseEntity::Instance( e );
	CNpcHostage *h = b ? dynamic_cast<CNpcHostage *>( b ) : nullptr;
	if( !h || h->pev->deadflag != DEAD_NO || h->Rescued() || h->Dying() || ( h->pev->flags & FL_KILLME ))
		return nullptr;
	return h;
}
}

int CTfBot::LeadPathPoints( float ( *out )[3], int cap ) const
{
	CBasePlayer *pl = Player();
	if( !pl || !out || cap < 2 || !m_follower.Active())
		return 0;
	int nodes[48];
	const int n = m_follower.RemainingWindow( nodes, 48 );
	if( n <= 0 )
		return 0;
	ToArr( FeetOf( pl ), out[0] );
	int k = 1;
	for( int i = 0; i < n && k < cap; i++ )
	{
		const tf_nav::Node &nd = tf_nav_world::Graph().At( nodes[i] );
		out[k][0] = nd.floor.x;
		out[k][1] = nd.floor.y;
		out[k][2] = nd.floor.z;
		k++;
	}
	return k;
}

bool CTfBot::FightWhileLeading( void ) const
{
#ifdef TF_DEV_TESTS
	if( tf_bot_flank_server::SfOld())
		return false;
#endif
	if( m_role == Role::Rescue && m_rescueLeash && tf_bot_flank_server::FollowOn())
		return true;		// P15cx.8 (C7): a rescuer on his way to the hostages shoots while he keeps walking
	return m_role == Role::LeadOut && m_followers > 0;
}

// H111: a leader keeps walking his route while he fights. He shoots an enemy in sight while moving (the normal shot rules decided `fire`), stops for at most 2 s to aim at an enemy within 15 m,
// never chases and never turns back; the walk is the lead step (his path, the lag rule for a straggler)
void CTfBot::LeadFightMove( CBasePlayer *pl, const tf_bot::Entry &te, unsigned short buttons, bool fire, float dist, float dt )
{
	const float now = gpGlobals->time;
	const Vector target( te.pos.x, te.pos.y, te.pos.z );
	if( now - m_leadFightSeenAt > 1.0f )
	{
		m_leadFightSince = now;
		m_leadFightFrom = FeetOf( pl );
		m_leadFightPathN = LeadPathPoints( m_leadFightPath, 24 );
		ALERT( at_console, "TFBOTH lead-fight slot=%d start dist=%.1f followers=%d\n", m_index, dist / tf_bot_escort::kUnitsPerMeter, m_followers );
	}
	m_leadFightSeenAt = now;
	const bool stop = tf_bot_escort::LeaderStopsForFight( tf_hostage_server::Rescue76(), dist, now - m_leadFightSince );		// P15cx.7 (H178): never, except with tf_dev_rescue_76 1
	if( now >= m_leadLogAt )
	{
		m_leadLogAt = now + 0.5f;
		float feet[3];
		ToArr( FeetOf( pl ), feet );
		const float off = m_leadFightPathN > 0 ? DistToPolyline( m_leadFightPath, m_leadFightPathN, feet ) : 0.0f;
		ALERT( at_console, "TFBOTH lead-fight slot=%d dist=%.1f stop=%d fire=%d off-route=%.1f pos=(%.0f %.0f %.0f) moved=%.1f\n", m_index, dist / tf_bot_escort::kUnitsPerMeter, stop ? 1 : 0, fire ? 1 : 0, off / tf_bot_escort::kUnitsPerMeter, feet[0], feet[1], feet[2], ( Vector( feet[0], feet[1], feet[2] ) - m_leadFightFrom ).Length() / tf_bot_escort::kUnitsPerMeter );
	}
#ifdef TF_DEV_TESTS
	{
		float f3[3];
		ToArr( FeetOf( pl ), f3 );
		const float off = m_leadFightPathN > 0 ? DistToPolyline( m_leadFightPath, m_leadFightPathN, f3 ) : 0.0f;
		if( off > m_leadOffMax )
			m_leadOffMax = off;
		m_leadFightTicks++;
		m_leadStopRun = stop ? m_leadStopRun + dt : 0.0f;
		if( m_leadStopRun > m_leadStopMax )
			m_leadStopMax = m_leadStopRun;
	}
#endif
	m_triggerDown = fire;
	if( stop )
	{
		Send( pl, 0.0f, 0.0f, 0.0f, buttons, dt );		// the view is already on him (FightStep looked); the shot leaves from the stand
		return;
	}
	const Face saved = m_face;
	m_face.on = true;
	m_face.ent = m_targetEnt;
	m_face.pos = target;
	if( fire )
		m_extraButtons |= buttons;
	if( m_role == Role::LeadOut )
		HostageLeadStep( pl, dt );
	else
		HostageMoveStep( pl, dt );		// P15cx.8 (C7): the approach
	m_face = saved;
}

// ---- the flanker: its escort route, in step with the leader, into the zone when he is near ----
void CTfBot::EscortFlankerStep( CBasePlayer *pl, float dt, int group, int route )
{
	using namespace tf_bot_escort;
	const float now = gpGlobals->time;
	const Vector feet = FeetOf( pl );
	if( group < 0 || route < 0 || route >= tf_bot_escort_routes::RouteCount( group ))
	{
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	}
	static float pts[tf_bot_escort_routes::kMaxRoutePoints][3];
	const int n = tf_bot_escort_routes::RoutePoints( group, route, pts, tf_bot_escort_routes::kMaxRoutePoints );
	if( n < 2 )
	{
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	}
	float f3[3];
	ToArr( feet, f3 );
	const float len = PolylineLength( pts, n ), myAlong = AlongPolyline( pts, n, f3 );
	const float mine = len > 1.0f ? myAlong / len : 1.0f;
	// the leader's progress along route 1 and his distance to the zone
	float leaderProgress = 0.0f, leaderToZone = -1.0f;
	const int L = tf_bot_flank_server::LeaderOf( group );
	CBasePlayer *lp = L ? (CBasePlayer *)UTIL_PlayerByIndex( L ) : nullptr;
	if( lp && lp->IsAlive())
	{
		static float p0[tf_bot_escort_routes::kMaxRoutePoints][3];
		const int n0 = tf_bot_escort_routes::RoutePoints( group, 0, p0, tf_bot_escort_routes::kMaxRoutePoints );
		float l3[3];
		ToArr( FeetOf( lp ), l3 );
		const float len0 = PolylineLength( p0, n0 );
		leaderProgress = len0 > 1.0f ? AlongPolyline( p0, n0, l3 ) / len0 : 0.0f;
		leaderToZone = tf_hostage_server::ZoneDistance( FeetOf( lp ));
	}
	const float waited = m_flankWaited + ( m_flankWaitSince >= 0.0f ? now - m_flankWaitSince : 0.0f );
	PushWhy why = PushWhy::None;
	const FlankMove mv = FlankerPace( mine, leaderProgress, leaderToZone, tf_bot_escort_routes::RouteCount( group ), waited, &why );
	if( mv != FlankMove::Wait && m_flankWaitSince >= 0.0f )
	{
		m_flankWaited += now - m_flankWaitSince;
		m_flankWaitSince = -1.0f;
	}
	if( (int)mv != m_flankPaceState || now >= m_flankPaceLogAt )
	{
		if( mv == FlankMove::Push && m_flankPaceState != (int)FlankMove::Push )
			ALERT( at_console, "TFBOTFLANK push slot=%d route=%d why=%s leader-to-zone=%.1f\n", m_index, route + 1, PushWhyName( why ), leaderToZone / tf_bot_escort::kUnitsPerMeter );
		else if( mv != FlankMove::Push )
			ALERT( at_console, "TFBOTFLANK pace slot=%d route=%d mine=%.2f leader=%.2f move=%s\n", m_index, route + 1, mine, leaderProgress, FlankMoveName( mv ));
		m_flankPaceState = (int)mv;
		m_flankPaceLogAt = now + 4.0f;
	}
	m_flankerPush = mv == FlankMove::Push;
	Vector zone;
	const int zn = tf_bot_escort_routes::ZoneOf( group );
	const bool haveZone = zn >= 0 && tf_hostage_server::ZonePoint( zn, zone );
	if( m_flankerPush && haveZone )
	{
		m_hostageCentre = zone;
		m_campNode = -1;
	}		// the leash of a pushing flanker: the zone (GuardRole, GuardLeashStep)
	if( mv == FlankMove::Wait )
	{
		if( m_flankWaitSince < 0.0f )
			m_flankWaitSince = now;
		if( haveZone )
			Look( pl, zone + Vector( 0, 0, 40.0f ), dt, 1.0f );
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	}
	// the point to walk to: Push = the end of the route (at the zone); Advance = a node of the route about 10 m ahead of me
	float target[3] = { pts[n - 1][0], pts[n - 1][1], pts[n - 1][2] };
	PointOutsideZone( pts, n, len, 0.0f, target );		// the end of its route outside the zone box
	if( mv == FlankMove::Advance )
	{
		float run = 0.0f;
		for( int i = 0; i + 1 < n; i++ )
		{
			const float dx = pts[i + 1][0] - pts[i][0], dy = pts[i + 1][1] - pts[i][1], dz = pts[i + 1][2] - pts[i][2];
			run += sqrtf( dx * dx + dy * dy + dz * dz );
			if( run >= myAlong + 10.0f * tf_bot_escort::kUnitsPerMeter )
			{
				target[0] = pts[i + 1][0];
				target[1] = pts[i + 1][1];
				target[2] = pts[i + 1][2];
				if( tf_hostage_server::ZoneDistance( Vector( target[0], target[1], target[2] )) < kZoneKeepOutU )
					PointOutsideZone( pts, n, len, 0.0f, target );
				break;
			}
		}
	}
	const Vector tv( target[0], target[1], target[2] );
	if(( tv - feet ).Length2D() < 80.0f && fabsf( tv.z - feet.z ) < 80.0f && ( myAlong > len - 3.0f * tf_bot_escort::kUnitsPerMeter || mv == FlankMove::Push ))
	{
		if( haveZone )
			Look( pl, zone + Vector( 0, 0, 40.0f ), dt, 1.0f );
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );		// at the end of the route: the zone's holders come to it
		return;
	}
	WalkTo( pl, tv, dt, false, true );
}

// ---- a bot that covers a hostage that runs alone to a zone: within 5 m of it, between it and the nearest Rebel it knows ----
void CTfBot::EscortCoverStep( CBasePlayer *pl, float dt, int ent )
{
	const float now = gpGlobals->time;
	CNpcHostage *h = LivingHostage( ent );
	if( !h )
	{
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	}
	const Vector feet = FeetOf( pl );
	const Vector hf = h->pev->origin + Vector( 0, 0, h->pev->mins.z );
	Vector toward = Vector( 0, 0, 0 );
	float nd = 1e30f;
	for( int i = 0; i < m_pc.seenCount; i++ )
		if( m_pc.seen[i].dist < nd )
		{
			if( const Entry *e = m_mem.LastKnown( m_pc.seen[i].ent ))
			{
				nd = m_pc.seen[i].dist;
				toward = Vector( e->pos.x, e->pos.y, e->pos.z ) - hf;
			}
		}
	if( nd >= 1e29f )
	{
		toward = h->pev->velocity;		// no Rebel known: the way it runs
		toward.z = 0.0f;
	}
	toward.z = 0.0f;
	const float tl = toward.Length();
	const Vector spot = tl > 8.0f ? hf + toward * ( 2.0f * tf_bot_escort::kUnitsPerMeter / tl ) : hf;
	const float d = ( hf - feet ).Length2D();
	if( now >= m_escortLogAt )
	{
		m_escortLogAt = now + 4.0f;
		ALERT( at_console, "TFBOTH cover-run slot=%d ent=%d dist=%.1f rebel=%d\n", m_index, ent, d / tf_bot_escort::kUnitsPerMeter, nd < 1e29f ? 1 : 0 );
	}
	if( d > tf_bot_escort::kCoverRunWithin * 0.6f || ( spot - feet ).Length2D() > 90.0f )
	{
		WalkTo( pl, spot, dt, false, true );
		return;
	}
	Look( pl, spot + toward.Normalize() * 400.0f + Vector( 0, 0, 40.0f ), dt, 1.0f );
	Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
}

// ---- the Rescue role of a bot that has no hostage to call: escort, flanker, a caller whose group is not callable now, a cover bot ----
void CTfBot::HostageEscortStep( CBasePlayer *pl, float dt )
{
	namespace fs = tf_bot_flank_server;
	using namespace tf_bot_escort;
	if( !fs::Escorting() || fs::Rescuing())		// P15cx.2: a rescuer with nothing to call stands by the leader (HostageCoverStep)
	{
		HostageCoverStep( pl, dt );
		return;
	}
	const float now = gpGlobals->time;
	if( const int cover = fs::CoverFor( m_index ))
	{
		EscortCoverStep( pl, dt, cover );
		return;
	}
	const int group = fs::GroupOfSlot( m_index );
	m_flankerPush = false;
	if( fs::RoleOf( m_index ) == fs::Role::Flanker )
	{
		EscortFlankerStep( pl, dt, group, fs::FlankRouteOf( m_index ));
		return;
	}
	const Vector feet = FeetOf( pl );
	Vector centre = feet;
	float c3[3];
	const bool haveCentre = group >= 0 && tf_bot_escort_routes::GroupCentre( group, c3 );
	if( haveCentre )
		centre = Vector( c3[0], c3[1], c3[2] );
	const int L = group >= 0 ? fs::LeaderOf( group ) : 0;
	CTfBot *lead = L && L != m_index ? tf_bot_manager::Find( L ) : nullptr;
	CBasePlayer *lp = lead ? lead->Player() : nullptr;
	if( !lp || !lp->IsAlive() || lead->HostageFollowers() <= 0 )
	{
		// nobody leads yet (a caller is calling the group): stand on route 1 about 9 m from the group (so the escort is already ahead of the leader when he sets off), the view along the route (it covers the call)
		if( !haveCentre )
		{
			Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
			return;
		}
		static float rp[tf_bot_escort_routes::kMaxRoutePoints][3];
		const int rn = tf_bot_escort_routes::RoutePoints( group, 0, rp, tf_bot_escort_routes::kMaxRoutePoints );
		float st3[3], look[3];
		Vector stand = centre;
		if( rn > 1 && PointAlongPolyline( rp, rn, kAheadAimU, st3 ))
			stand = Vector( st3[0], st3[1], st3[2] );
		if(( stand - feet ).Length2D() > 3.0f * tf_bot_escort::kUnitsPerMeter || fabsf( stand.z - feet.z ) > 100.0f )
		{
			WalkTo( pl, stand, dt, false, true );
			return;
		}
		if( rn > 1 && PointAlongPolyline( rp, rn, kAheadAimU + 8.0f * tf_bot_escort::kUnitsPerMeter, look ))
			Look( pl, Vector( look[0], look[1], look[2] + 40.0f ), dt, 1.0f );
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	}
	// the leader's path (his feet, then the nodes he walks to); before he has one, the escort route of the group
	static float poly[tf_bot_escort_routes::kMaxRoutePoints][3];
	int pn = lead->LeadPathPoints( poly, 48 );
	float leaderAlong = 0.0f, f3[3], l3[3];
	ToArr( feet, f3 );
	ToArr( FeetOf( lp ), l3 );
	if( pn < 2 )
	{
		pn = tf_bot_escort_routes::RoutePoints( group, 0, poly, tf_bot_escort_routes::kMaxRoutePoints );
		if( pn < 2 )
		{
			Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
			return;
		}
		leaderAlong = AlongPolyline( poly, pn, l3 );
	}
	const float along = AlongPolyline( poly, pn, f3 ) - leaderAlong;
	m_escortAhead = along;
	const EscortMove mv = EscortAction( along, lead->LeadStopped());
	if( now >= m_escortLogAt )
	{
		m_escortLogAt = now + 4.0f;
		ALERT( at_console, "TFBOTH escort slot=%d leader=%d ahead=%.1f move=%s\n", m_index, L, along / tf_bot_escort::kUnitsPerMeter, EscortMoveName( mv ));
	}
	float aim[3];
	PointOutsideZone( poly, pn, leaderAlong + kAheadAimU, leaderAlong, aim );		// never inside the zone: the hostages come in there
	const Vector av( aim[0], aim[1], aim[2] );
	if( mv == EscortMove::Hold || ( av - feet ).Length2D() < 60.0f )
	{
		float far3[3];
		if( PointAlongPolyline( poly, pn, leaderAlong + kAheadAimU + 10.0f * tf_bot_escort::kUnitsPerMeter, far3 ))
			Look( pl, Vector( far3[0], far3[1], far3[2] + 40.0f ), dt, 1.0f );
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	}
	WalkTo( pl, av, dt, false, true );
}
