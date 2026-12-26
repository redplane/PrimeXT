/*
tf_occlusion.cpp - Tactical Force P13q: anti-wallhack, the server side (see tf_occlusion.h)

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
#include "game.h"
#include "tf_occlusion.h"
#include <vector>
#include <math.h>

using namespace tf_occlusion;

cvar_t tf_anti_wallhack = { "tf_anti_wallhack", "1", FCVAR_SERVER };	// P13q: 0 sends everything in the PVS as before (no effect in single-player or co-op)
cvar_t tf_anti_wallhack_margin = { "tf_anti_wallhack_margin", "8", FCVAR_SERVER };	// u around the target box (0..64)
cvar_t tf_anti_wallhack_lead_max = { "tf_anti_wallhack_lead_max", "0.5", FCVAR_SERVER };	// s, look-ahead cap (0..1)
cvar_t tf_anti_wallhack_peek = { "tf_anti_wallhack_peek", "16", FCVAR_SERVER };	// u, sideways viewer points (0..32, 0 = off)
cvar_t tf_anti_wallhack_linger = { "tf_anti_wallhack_linger", "0.25", FCVAR_SERVER };	// s still sent after the last clear line (0.1..2)
cvar_t tf_anti_wallhack_shadows = { "tf_anti_wallhack_shadows", "1", FCVAR_SERVER };	// 1: a hidden player whose shadow falls in sight is sent shadow-only; 0: not sent
cvar_t tf_anti_wallhack_debug = { "tf_anti_wallhack_debug", "0", FCVAR_SERVER };	// 1: one TFVIS summary per client per second; 2: also every change

namespace
{
const int kMaxHosts = 33;

struct ViewState
{
	int stamp;		// the packet counter of the last SetView
	bool valid;
	Vec3 eye, vel;
	float yaw;
	bool built;		// the viewer points of this packet are built
	Vec3 pts[kMaxViewerPoints];
	int count;
	float lerp;		// seconds (CmdStart)
};

struct HostStats { int sentP, sentI, culledP, culledI, shadow, traces, cacheHits, budgetHits; };

struct ShadowLight { Vector pos; float reach; };

struct ShadowCache { float time; int count; Vec3 pts[kMaxShadowPoints]; };

std::vector<PairState> g_pairs;
std::vector<float> g_shadowUntil;
int g_maxClients = 0, g_maxEnts = 0;
ViewState g_view[kMaxHosts];
HostStats g_stats[kMaxHosts];
ShadowCache g_shadow[kMaxHosts];	// per hidden player (index = the player's client index)
std::vector<ShadowLight> g_lights;
int g_stamp = 0;
int g_tracesThisFrame = 0;
float g_nextSummary = 0.0f;
int g_testHost = 0;
#ifdef TF_DEV_TESTS
constexpr int kLastDecisionEnts = 2048;
unsigned char g_lastDecision[33][kLastDecisionEnts];	// P15cm.3 test: the last decision made for (client, entity): 0 none, else Decision + 1
#endif
float g_testUntil = 0.0f;

Vec3 ToVec3( const Vector &v ) { return MakeVec3( v.x, v.y, v.z ); }
Vector ToVector( const Vec3 &v ) { return Vector( v.x, v.y, v.z ); }

Params CurrentParams( void )
{
	return SanitizeParams( tf_anti_wallhack_margin.value, tf_anti_wallhack_lead_max.value, tf_anti_wallhack_peek.value, tf_anti_wallhack_linger.value );
}

bool Clear( edict_t *host, const Vec3 &a, const Vec3 &b )
{
	TraceResult tr;
	UTIL_TraceLine( ToVector( a ), ToVector( b ), ignore_monsters, ignore_glass, host, &tr );
	return tr.flFraction == 1.0f;
}

int ClassOf( CBaseEntity *e )
{
	return e ? e->TF_OcclusionClass() : (int)CullClass::None;
}

// the viewer points of this packet, built once and clipped by the world
void BuildViewerPoints( edict_t *host, ViewState &v, const Params &prm )
{
	int ping = 0, loss = 0;
	g_engfuncs.pfnGetPlayerStats( host, &ping, &loss );
	const float lead = LeadTime( ping * 0.001f, v.lerp, kRecheckHiddenPlayer, prm.leadMax );
	Vec3 raw[kMaxViewerPoints];
	v.count = ViewerPoints( v.eye, v.vel, v.yaw, lead, prm.sidePeek, raw );
	v.pts[0] = raw[0];
	for( int i = 1; i < v.count; i++ )
	{
		// a lead or peek point never ends on the far side of a wall
		TraceResult tr;
		g_stats[ENTINDEX( host )].traces++;
		g_tracesThisFrame++;
		UTIL_TraceLine( ToVector( v.eye ), ToVector( raw[i] ), ignore_monsters, ignore_glass, host, &tr );
		v.pts[i] = ToVec3( tr.vecEndPos );
	}
	v.built = true;
}

// the shadow points of a hidden player (shared by every host, refreshed every 0.1 s)
const ShadowCache &ShadowPointsOf( CBasePlayer *p )
{
	const int idx = p->entindex();
	ShadowCache &c = g_shadow[idx < kMaxHosts ? idx : 0];
	if( gpGlobals->time < c.time + 0.1f )
		return c;
	c.time = gpGlobals->time;
	c.count = 0;
	const Vector center = p->Center(), head = p->EyePosition(), feet = p->pev->origin;
	const Vector pts[3] = { center, head, feet };
	int lightsUsed = 0;
	for( const ShadowLight &l : g_lights )
	{
		if(( l.pos - center ).Length() > l.reach + kShadowReach || lightsUsed >= kMaxShadowLights )
			continue;
		lightsUsed++;
		for( int k = 0; k < 3 && c.count < kMaxShadowPoints; k++ )
		{
			Vector dir = pts[k] - l.pos;
			const float len = dir.Length();
			if( len < 1.0f ) continue;
			dir = dir * ( 1.0f / len );
			TraceResult tr;
			g_tracesThisFrame++;
			UTIL_TraceLine( pts[k], pts[k] + dir * kShadowReach, ignore_monsters, ignore_glass, p->edict(), &tr );
			if( tr.flFraction < 1.0f )
				c.pts[c.count++] = ShadowSurfacePoint( ToVec3( tr.vecEndPos ), ToVec3( l.pos ), kShadowSurfaceBack );
		}
	}
	return c;
}

void RebuildLights( void )
{
	g_lights.clear();
	CBaseEntity *e = NULL;
	while(( e = UTIL_FindEntityByClassname( e, "env_dynlight" )) != NULL )
	{
		if( e->pev->renderfx != kRenderFxDynamicLight || ( e->pev->effects & ( EF_NOSHADOW | EF_NODRAW )))
			continue;
		ShadowLight l;
		l.pos = e->pev->origin;
		l.reach = e->pev->maxs.x > 1.0f ? e->pev->maxs.x : 256.0f;
		g_lights.push_back( l );
	}
}

#ifdef TF_DEV_TESTS
void TestVisCmd_f( void )
{
	if( CMD_ARGC() < 2 )
	{
		ALERT( at_console, "usage: tf_test_vis <client#>: logs one TFVIS test line per player and item at that client's next packet\n" );
		return;
	}
	g_testHost = atoi( CMD_ARGV( 1 ));
	g_testUntil = gpGlobals->time + 0.15f;
	ALERT( at_console, "tf_test_vis: client %d, the next packet is logged\n", g_testHost );
}

// tf_test_dynlight [radius]: spawns a shadow casting env_dynlight where client 1 looks (no Tactical Force map has one)
void TestDynlightCmd_f( void )
{
	CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( 1 );
	if( !p )
		return;
	UTIL_MakeVectors( p->pev->v_angle );
	TraceResult tr;
	UTIL_TraceLine( p->EyePosition(), p->EyePosition() + gpGlobals->v_forward * 1024, ignore_monsters, p->edict(), &tr );
	const float radius = CMD_ARGC() > 1 ? (float)atof( CMD_ARGV( 1 )) : 512.0f;
	CBaseEntity *l = CBaseEntity::Create( "env_dynlight", tr.vecEndPos + tr.vecPlaneNormal * 48.0f, g_vecZero, NULL );
	if( l )
	{
		l->pev->renderamt = radius;
		l->pev->rendercolor = Vector( 255, 255, 255 );
		DispatchSpawn( l->edict());
		RebuildLights();
		ALERT( at_console, "tf_test_dynlight: radius %.0f at (%.0f %.0f %.0f), %d shadow lights\n", radius, l->pev->origin.x, l->pev->origin.y, l->pev->origin.z, (int)g_lights.size());
	}
}
#endif
}

void TF_Occlusion_RegisterCvars( void )
{
	CVAR_REGISTER( &tf_anti_wallhack );
	CVAR_REGISTER( &tf_anti_wallhack_margin );
	CVAR_REGISTER( &tf_anti_wallhack_lead_max );
	CVAR_REGISTER( &tf_anti_wallhack_peek );
	CVAR_REGISTER( &tf_anti_wallhack_linger );
	CVAR_REGISTER( &tf_anti_wallhack_shadows );
#ifdef TF_DEV_TESTS
	CVAR_REGISTER( &tf_anti_wallhack_debug );	// P14e: test build only (unregistered its value stays 0)
	g_engfuncs.pfnAddServerCommand( "tf_test_vis", TestVisCmd_f );
	g_engfuncs.pfnAddServerCommand( "tf_test_dynlight", TestDynlightCmd_f );
#endif
}

void TF_Occlusion_Reset( int maxClients, int maxEntities )
{
	g_maxClients = maxClients < kMaxHosts - 1 ? maxClients : kMaxHosts - 1;
	g_maxEnts = maxEntities;
	PairState blank = {};
	blank.serial = -1;
	g_pairs.assign( (size_t)g_maxClients * (size_t)g_maxEnts, blank );
	g_shadowUntil.assign( (size_t)g_maxClients * (size_t)g_maxEnts, 0.0f );
	memset( g_view, 0, sizeof( g_view ));
	memset( g_stats, 0, sizeof( g_stats ));
	memset( g_shadow, 0, sizeof( g_shadow ));
	g_stamp = 0;
	g_tracesThisFrame = 0;
	g_nextSummary = 0.0f;
	RebuildLights();
}

void TF_Occlusion_Shutdown( void )
{
	g_pairs.clear();
	g_pairs.shrink_to_fit();
	g_shadowUntil.clear();
	g_shadowUntil.shrink_to_fit();
	g_lights.clear();
	g_maxClients = g_maxEnts = 0;
}

void TF_Occlusion_StoreLerp( edict_t *player, int lerpMsec )
{
	const int i = ENTINDEX( player );
	if( i >= 1 && i < kMaxHosts )
		g_view[i].lerp = ClampLerp( (float)lerpMsec );
}

void TF_Occlusion_StartFrame( void )
{
	g_tracesThisFrame = 0;
	if( tf_anti_wallhack_debug.value < 1.0f || gpGlobals->time < g_nextSummary )
		return;
	g_nextSummary = gpGlobals->time + 1.0f;
	for( int i = 1; i <= g_maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer())
			continue;
		const HostStats &s = g_stats[i];
		ALERT( at_aiconsole, "TFVIS host=%d sent=%d/%d culled=%d/%d shadowonly=%d traces=%d cachehits=%d budgethits=%d lead=%.2f\n", i, s.sentP, s.sentI, s.culledP, s.culledI, s.shadow, s.traces, s.cacheHits, s.budgetHits, g_view[i].lerp );
		memset( &g_stats[i], 0, sizeof( HostStats ));
	}
}

void TF_Occlusion_SetView( edict_t *pClient, edict_t *pViewEntity, const Vector &viewOrigin )
{
	const int i = ENTINDEX( pClient );
	if( i < 1 || i >= kMaxHosts )
		return;
	ViewState &v = g_view[i];
	edict_t *pView = pViewEntity ? pViewEntity : pClient;
	v.stamp = ++g_stamp;
	v.valid = true;
	v.built = false;
	v.eye = ToVec3( viewOrigin );
	v.vel = ToVec3( pView->v.velocity );
	v.yaw = pView->v.v_angle.y;
}

bool TF_Occlusion_ViewOrigin( edict_t *host, Vector &out )
{
	const int i = ENTINDEX( host );
	if( i < 1 || i >= kMaxHosts || !g_view[i].valid )
		return false;
	out = Vector( g_view[i].eye.x, g_view[i].eye.y, g_view[i].eye.z );
	return true;
}

Decision TF_Occlusion_Decide( edict_t *ent, CBaseEntity *pEntity, edict_t *host, int hostflags, const unsigned char *pSet )
{
	const bool multiplayer = g_pGameRules && g_pGameRules->IsMultiplayer();
	const bool coop = g_pGameRules && g_pGameRules->IsCoOp();
	if( !Applies( tf_anti_wallhack.value != 0.0f, gpGlobals->maxClients, multiplayer, coop, pSet == NULL, ( hostflags & TF_HOSTFLAG_MERGE_VISIBILITY ) != 0, ent == host ))
		return Decision::Full;

	const int hostIdx = ENTINDEX( host );
	if( hostIdx < 1 || hostIdx > g_maxClients || g_pairs.empty())
		return Decision::Full;
	ViewState &v = g_view[hostIdx];
	if( !v.valid )
		return Decision::Full;

	// a light is never culled, and never takes the decision of what it follows
	if( IsLightEntity( ent->v.renderfx, ent->v.effects, EF_PROJECTED_LIGHT, EF_DYNAMIC_LIGHT ))
		return Decision::Full;

	// a model that follows another entity takes its decision
	CBaseEntity *target = pEntity;
	edict_t *tEnt = ent;
	if( ent->v.movetype == MOVETYPE_FOLLOW && ent->v.aiment && ent->v.modelindex )
	{
		CBaseEntity *aim = CBaseEntity::Instance( ent->v.aiment );
		if( aim && ClassOf( aim ) != (int)CullClass::None )
		{
			target = aim;
			tEnt = ent->v.aiment;
		}
	}
	const CullClass cls = (CullClass)ClassOf( target );
	if( cls == CullClass::None )
		return Decision::Full;

	const char *clsName = cls == CullClass::Npc ? "npc" : ( cls == CullClass::Player ? "player" : "item" );
	const bool isPlayer = cls == CullClass::Player || cls == CullClass::Npc;	// P15cm.3: an Npc is tested like a player (box, lead, peek, linger) but has no shadow points
	HostStats &st = g_stats[hostIdx];
	const int e = ENTINDEX( tEnt );
	if( e < 1 || e >= g_maxEnts )
		return Decision::Full;

	const Params prm = CurrentParams();
	const Vec3 mins = ToVec3( tEnt->v.absmin ), maxs = ToVec3( tEnt->v.absmax );
	if( IsNear( v.eye, mins, maxs ))
	{
		( isPlayer ? st.sentP : st.sentI )++;
		return Decision::Full;
	}

	const float now = gpGlobals->time;
	const size_t at = (size_t)( hostIdx - 1 ) * (size_t)g_maxEnts + (size_t)e;
	PairState &pair = g_pairs[at];
	const bool due = BeginPair( pair, tEnt->serialnumber, now );
	bool visible = CachedVisible( pair, now );
	Decision result;

	if( !due )
	{
		st.cacheHits++;
		result = visible ? Decision::Full : ( now < g_shadowUntil[at] ? Decision::ShadowOnly : Decision::Culled );
	}
	else
	{
		if( !v.built )
			BuildViewerPoints( host, v, prm );

		int ping = 0, loss = 0;
		g_engfuncs.pfnGetPlayerStats( host, &ping, &loss );
		const float recheck = RecheckHidden( cls );
		const float lead = LeadTime( ping * 0.001f, v.lerp, recheck, prm.leadMax );
		Vec3 tp[kMaxTargetPoints];
		Vec3 head = ToVec3( isPlayer ? target->EyePosition() : target->pev->origin );
		const int nt = TargetPoints( mins, maxs, isPlayer ? ToVec3( tEnt->v.velocity ) : MakeVec3( 0, 0, 0 ), lead, prm.margin, isPlayer, head, tp );

		bool clear = false;
		const int pairs = v.count * nt;
		for( int i = 0; i < pairs; i++ )
		{
			int viewer, point;
			CoherentPair( i, v.count, nt, pair.lastViewer, pair.lastPoint, viewer, point );
			if( !TakeBudget( g_tracesThisFrame, 1, kMaxTracesPerFrame ))
			{
				st.budgetHits++;
				clear = true;	// over the budget: fail open (sent), retried at the next packet
				pair.nextCheck = 0.0f;
				break;
			}
			st.traces++;
			if( Clear( host, v.pts[viewer], tp[point] ))
			{
				clear = true;
				RecordClear( pair, now, prm.linger, viewer, point );
				break;
			}
		}
		if( !clear )
			RecordBlocked( pair, now, recheck );
		visible = clear || CachedVisible( pair, now );

		// a hidden player whose shadow falls where the host can see (P13q 4.8.3)
		result = visible ? Decision::Full : Decision::Culled;
		if( !visible && cls == CullClass::Player && tf_anti_wallhack_shadows.value != 0.0f && !g_lights.empty() )
		{
			const ShadowCache &sc = ShadowPointsOf( (CBasePlayer *)target );
			bool seen = false;
			for( int s = 0; s < sc.count && !seen; s++ )
				for( int vi = 0; vi < v.count && !seen; vi++ )
					if( TakeBudget( g_tracesThisFrame, 1, kMaxTracesPerFrame ))
					{
						st.traces++;
						seen = Clear( host, v.pts[vi], sc.pts[s] );
					}
			if( seen )
				g_shadowUntil[at] = now + prm.linger;
			if( now < g_shadowUntil[at] )
				result = Decision::ShadowOnly;
		}
	}

#ifdef TF_DEV_TESTS
	if( hostIdx < 33 && e < kLastDecisionEnts )
		g_lastDecision[hostIdx][e] = (unsigned char)( (int)result + 1 );
#endif
	if( result == Decision::Full ) ( isPlayer ? st.sentP : st.sentI )++;
	else if( result == Decision::ShadowOnly ) st.shadow++;
	else ( isPlayer ? st.culledP : st.culledI )++;

#ifdef TF_DEV_TESTS
	if( g_testHost == hostIdx && now < g_testUntil )
		ALERT( at_aiconsole, "TFVIS test host=%d ent=%d class=%s pvs=1 near=0 result=%s traces=%d\n", hostIdx, e, clsName,
			result == Decision::Full ? "sent" : ( result == Decision::ShadowOnly ? "shadowonly" : "culled" ), g_tracesThisFrame );
#endif
	if( tf_anti_wallhack_debug.value >= 2.0f && due && ( result == Decision::Full ) != visible )
		ALERT( at_aiconsole, "TFVIS host=%d ent=%d %s -> %s\n", hostIdx, e, clsName, result == Decision::Full ? "visible" : "hidden" );
	return result;
}

// P15ca.14: the P13q line test between a recorded eye and a recorded player box (the same target points, margin and world trace), for the killcam build
#ifdef TF_DEV_TESTS
int TF_Occlusion_LastDecision( int hostIdx, int entIdx )
{
	if( hostIdx < 1 || hostIdx > 32 || entIdx < 0 || entIdx >= kLastDecisionEnts || g_lastDecision[hostIdx][entIdx] == 0 )
		return -1;
	return (int)g_lastDecision[hostIdx][entIdx] - 1;
}
#endif

bool TF_Occlusion_ClearLine( const Vector &eye, const Vector &absmin, const Vector &absmax, const Vector &head, edict_t *ignore, int *traces )
{
	using namespace tf_occlusion;
	const Params prm = CurrentParams();
	Vec3 tp[kMaxTargetPoints];
	const int nt = TargetPoints( ToVec3( absmin ), ToVec3( absmax ), MakeVec3( 0, 0, 0 ), 0.0f, prm.margin, true, ToVec3( head ), tp );
	const Vec3 e = ToVec3( eye );
	for( int i = 0; i < nt; i++ )
	{
		if( traces ) ( *traces )++;
		if( Clear( ignore, e, tp[i] ))
			return true;
	}
	return false;
}
