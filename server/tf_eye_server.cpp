/*
tf_eye_server.cpp - Tactical Force P15z: the per-model eye heights on the server (see tf_eye_server.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "studio.h"
#include "com_model.h"
#include "physcallback.h"
#include "tf_eye_server.h"
#include <string.h>
#include <stdio.h>

namespace
{
constexpr int kMaxEntries = 8;
struct Entry
{
	char path[64];
	int index;
	int computes;
	tf_eye_model::ModelResult result;
};
Entry g_entries[kMaxEntries];
int g_numEntries = 0;

#ifdef TF_DEV_TESTS
cvar_t tf_dev_eye_ofs = { "tf_dev_eye_ofs", "", FCVAR_SERVER };
cvar_t tf_dev_eye_marker = { "tf_dev_eye_marker", "0", FCVAR_SERVER };
cvar_t tf_dev_eye_log = { "tf_dev_eye_log", "0", FCVAR_SERVER };
#endif

Vector EyeOffset( void )
{
#ifdef TF_DEV_TESTS
	const char *s = CVAR_GET_STRING( "tf_dev_eye_ofs" );
	float x, y, z;
	if( s && s[0] && sscanf( s, "%f %f %f", &x, &y, &z ) == 3 ) return Vector( x, y, z );
#endif
	return tf_eye_model::kEyeOffset;
}

Entry *Find( const char *path )
{
	for( int i = 0; i < g_numEntries; i++ )
		if( !strcmp( g_entries[i].path, path )) return &g_entries[i];
	return nullptr;
}

// reads the model data of an entry (the engine's copy of the precached model, else the file) and evaluates it
void EvaluateEntry( Entry &e, const Vector &ofs )
{
	const char *path = e.path;
	int index = e.index;
	bool done = false;
	model_t *mod = (model_t *)MODEL_HANDLE( index );
	if( mod && mod->type == mod_studio && mod->cache.data )
	{
		const studiohdr_t *hdr = (const studiohdr_t *)mod->cache.data;
		done = tf_eye_model::Evaluate( hdr, hdr->length > 0 ? (size_t)hdr->length : 0, ofs, e.result );
	}
	if( !done )
	{
		int len = 0;
		byte *file = LOAD_FILE( (char *)path, &len );
		if( file )
		{
			done = tf_eye_model::Evaluate( (const studiohdr_t *)file, (size_t)len, ofs, e.result );
			FREE_FILE( file );
		}
		else
		{
			// nothing readable: every state keeps the stock height
			tf_eye_model::Evaluate( nullptr, 0, ofs, e.result );
			for( int s = 0; s < tf_eye::kStateCount; s++ ) snprintf( e.result.state[s].reason, sizeof( e.result.state[s].reason ), "no-data" );
		}
	}
}

void LogResult( const Entry &e, const Vector &ofs )
{
	const tf_eye_model::ModelResult &r = e.result;
	char states[512] = "";
	for( int s = 0; s < tf_eye::kStateCount; s++ )
	{
		const tf_eye_model::StateResult &st = r.state[s];
		char one[96];
		snprintf( one, sizeof( one ), " %s=%g(%s %.2f)", tf_eye::StateName( s ), st.height, tf_eye::VerdictName( st.verdict ), st.rawZ );
		strncat( states, one, sizeof( states ) - strlen( states ) - 1 );
	}
	ALERT( at_console, "TFEYE model=%s idx=%d ofs=(%g %g %g) aim=%s%s key=%s\n", e.path, e.index, ofs.x, ofs.y, ofs.z, r.aimExt[0] ? r.aimExt : "-", states, r.key );
	for( int s = 0; s < tf_eye::kStateCount; s++ )
	{
		const tf_eye_model::StateResult &st = r.state[s];
		if( st.verdict == tf_eye::Verdict::Eye ) continue;
		const char *reason = st.verdict == tf_eye::Verdict::Hull ? "hull" : st.verdict == tf_eye::Verdict::Below ? "below" : ( st.reason[0] ? st.reason : "no-data" );
		ALERT( at_console, "TFEYE fallback model=%s state=%s reason=%s stock=%g\n", e.path, tf_eye::StateName( s ), reason, tf_eye::StockFor( s ));
	}
}
}

namespace tf_eye_server
{
void ResetForMap( void )
{
	g_numEntries = 0;
}

int PrecachePlayerModel( const char *path )
{
	int index = PRECACHE_MODEL( (char *)path );
	if( Entry *have = Find( path ))
	{
		have->index = index;
		ALERT( at_aiconsole, "TFEYE cached model=%s idx=%d\n", path, index );
		return index;
	}
	if( g_numEntries >= kMaxEntries )
	{
		ALERT( at_console, "TFEYE store full model=%s idx=%d (stock heights)\n", path, index );
		return index;
	}
	Entry &e = g_entries[g_numEntries];
	memset( &e, 0, sizeof( e ));
	snprintf( e.path, sizeof( e.path ), "%s", path );
	e.index = index;
	e.computes = 1;
	Vector ofs = EyeOffset();
	EvaluateEntry( e, ofs );
	g_numEntries++;
	LogResult( e, ofs );
	return index;
}

const tf_eye_model::ModelResult *Lookup( int modelIndex )
{
	for( int i = 0; i < g_numEntries; i++ )
		if( g_entries[i].index == modelIndex ) return &g_entries[i].result;
	return nullptr;
}

void ApplyForModelIndex( CBasePlayer *pl, int modelIndex, const char *why, bool setViewOfs )
{
	if( !pl || !pl->pev ) return;
	const tf_eye_model::ModelResult *r = Lookup( modelIndex );
#ifdef TF_DEV_TESTS
	if( !strcmp( CVAR_GET_STRING( "tf_dev_eye_ofs" ), "stock" )) r = nullptr;	// the "before" screenshots: the stock heights 28 / 12
#endif
	tf_eye::Heights h = r ? r->heights : tf_eye::Stock();
	char key[tf_eye::kKeyMaxLen];
	if( r ) snprintf( key, sizeof( key ), "%s", r->key );
	else tf_eye::Format( h, key, sizeof( key ));
	g_engfuncs.pfnSetPhysicsKeyValue( pl->edict(), tf_eye::kPhysKey, key );
	if( setViewOfs )
		pl->pev->view_ofs.z = FBitSet( pl->pev->flags, FL_DUCKING ) ? h.h[tf_eye::kDuck] : h.h[tf_eye::kStand];
	if( r )
		ALERT( at_aiconsole, "TFEYE set p=%d model=%s idx=%d why=%s key=%s\n", ENTINDEX( pl->edict()), STRING( pl->pev->model ), modelIndex, why, key );
	else
		ALERT( at_console, "TFEYE stock p=%d idx=%d why=%s reason=not-precached key=%s\n", ENTINDEX( pl->edict()), modelIndex, why, key );
}

void ApplyToPlayer( CBasePlayer *pl, const char *why, bool setViewOfs )
{
	if( !pl || !pl->pev ) return;
	ApplyForModelIndex( pl, pl->pev->modelindex, why, setViewOfs );
}

#ifdef TF_DEV_TESTS
int ComputeCount( const char *path ) { Entry *e = Find( path ); return e ? e->computes : 0; }
int EntryCount( void ) { return g_numEntries; }
const char *EntryPath( int i ) { return ( i >= 0 && i < g_numEntries ) ? g_entries[i].path : ""; }
int EntryIndex( int i ) { return ( i >= 0 && i < g_numEntries ) ? g_entries[i].index : -1; }
const tf_eye_model::ModelResult *EntryResult( int i ) { return ( i >= 0 && i < g_numEntries ) ? &g_entries[i].result : nullptr; }
float DevLogLevel( void ) { return tf_dev_eye_log.value; }

// tf_dev_eye_recompute: re-evaluates every stored model with the current tf_dev_eye_ofs and hands the new key to every player (tuning the eye offset without a map load)
static void Recompute_f( void )
{
	const Vector ofs = EyeOffset();
	for( int i = 0; i < g_numEntries; i++ )
	{
		EvaluateEntry( g_entries[i], ofs );
		LogResult( g_entries[i], ofs );
	}
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->pev ) ApplyToPlayer( p, "recompute", false );
	}
}

// tf_dev_eye_goto <x> <y> <z> [yaw]: puts client 1 (the host) at a place of the test map (evidence runs)
static void Goto_f( void )
{
	if( CMD_ARGC() < 4 ) { ALERT( at_console, "usage: tf_dev_eye_goto <x> <y> <z> [yaw]\n" ); return; }
	edict_t *pe = INDEXENT( 1 );
	if( FNullEnt( pe ) || !( pe->v.flags & FL_CLIENT )) return;
	CBaseEntity *pl = CBaseEntity::Instance( pe );
	pl->SetAbsOrigin( Vector( (float)atof( CMD_ARGV( 1 )), (float)atof( CMD_ARGV( 2 )), (float)atof( CMD_ARGV( 3 ))));
	pl->SetAbsVelocity( g_vecZero );
	if( CMD_ARGC() > 4 )
	{
		pe->v.angles = Vector( 0, (float)atof( CMD_ARGV( 4 )), 0 );
		pe->v.v_angle = pe->v.angles;
		pe->v.fixangle = 1;
	}
}

void RegisterDev( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_dev_eye_goto", Goto_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_eye_recompute", Recompute_f );
	CVAR_REGISTER( &tf_dev_eye_ofs );
	CVAR_REGISTER( &tf_dev_eye_marker );
	CVAR_REGISTER( &tf_dev_eye_log );
}

static void Cross( const Vector &c, float half, int r, int g, int b )
{
	const Vector d[3] = { Vector( half, 0, 0 ), Vector( 0, half, 0 ), Vector( 0, 0, half ) };
	for( int i = 0; i < 3; i++ )
	{
		Vector a = c - d[i], z = c + d[i];
		MESSAGE_BEGIN( MSG_BROADCAST, SVC_TEMPENTITY );
			WRITE_BYTE( TE_LINE );
			WRITE_COORD( a.x ); WRITE_COORD( a.y ); WRITE_COORD( a.z );
			WRITE_COORD( z.x ); WRITE_COORD( z.y ); WRITE_COORD( z.z );
			WRITE_SHORT( 2 );	// 0.2 s
			WRITE_BYTE( r ); WRITE_BYTE( g ); WRITE_BYTE( b );
		MESSAGE_END();
	}
}

void DevFrame( CBasePlayer *pl )
{
	if( !pl || !pl->pev || !pl->IsAlive()) return;
	static float nextMarker[33];
	static float lastZ[33];
	int n = ENTINDEX( pl->edict());
	if( n < 1 || n > 32 ) return;
	if( tf_dev_eye_marker.value != 0.0f && gpGlobals->time >= nextMarker[n] )
	{
		nextMarker[n] = gpGlobals->time + 0.1f;
		Cross( pl->EyePosition(), 12.0f, 0, 255, 0 );
		float stock = FBitSet( pl->pev->flags, FL_DUCKING ) ? tf_eye::kStockDuck : tf_eye::kStockStand;
		Cross( pl->pev->origin + Vector( 0, 0, stock ), 12.0f, 255, 0, 0 );
	}
	if( tf_dev_eye_log.value >= 1.0f && pl->pev->view_ofs.z != lastZ[n] )
	{
		lastZ[n] = pl->pev->view_ofs.z;
		const char *state = FBitSet( pl->pev->flags, FL_DUCKING ) ? "duck" : pl->pev->waterlevel > 1 ? "swim" : FBitSet( pl->pev->flags, FL_ONGROUND ) ? "stand" : "air";
		ALERT( at_console, "TFEYE view side=server p=%d state=%s z=%g\n", n, state, pl->pev->view_ofs.z );
	}
}
#endif
}
