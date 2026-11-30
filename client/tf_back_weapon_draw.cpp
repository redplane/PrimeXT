/*
tf_back_weapon_draw.cpp - Tactical Force P13e: the client side of the back weapon (see tf_back_weapon_draw.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "hud.h"
#include "utils.h"
#include "const.h"
#include "entity_types.h"
#include "com_model.h"
#include "studio.h"
#include "gl_local.h"
#include "tf_back_weapon_draw.h"
#include "weapons/tf_back_weapon.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_weapon_assets.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

namespace
{
constexpr int kMaxSlot = MAX_PLAYERS;	// hud.h: 64
constexpr int kSlots = kMaxSlot + 1;
cl_entity_t g_backEnts[kSlots][tf_back_weapon::kMaxId + 1];	// P13g: one entity (and so one renderer instance) per player slot AND weapon id: a swap never reuses an instance of another model
int g_backId[kSlots];			// the weapon id each slot shows (0 = none), for the debug log
model_t *g_modelCache[tf_back_weapon::kMaxId + 1];	// per weapon id
bool g_modelMissing[tf_back_weapon::kMaxId + 1];	// logged once
cvar_t *g_pBackWeapon, *g_pBackWeaponDebug;
#ifdef TF_DEV_TESTS
cvar_t *g_pDevOfs, *g_pDevAng, *g_pDevId;
#endif

bool BoolCvar( const cvar_t *cv, bool fallback )
{
	if( !cv )
		return fallback;
	char *end = NULL;
	const double v = strtod( cv->string, &end );
	if( end == cv->string )
		return fallback;	// a non-numeric value counts as the default
	return v != 0.0;
}

model_t *ModelFor( int id )
{
	if( id < 1 || id > tf_back_weapon::kMaxId )
		return NULL;
	if( g_modelCache[id] )
		return g_modelCache[id];
	if( g_modelMissing[id] )
		return NULL;	// logged once; not retried until the next map (VidInit)
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( id );
	if( !e )
		return NULL;
	char path[96];
	snprintf( path, sizeof( path ), "models/weapons/%s/p_%s.mdl", e->code, e->code );	// TF_WEAPON_MODEL( code, "p" ) for a runtime code
	int idx = 0;
	model_t *mod = gEngfuncs.CL_LoadModel( path, &idx );
	if( !mod || idx <= 0 )
	{
		if( !g_modelMissing[id] )
		{
			g_modelMissing[id] = true;
			ALERT( at_console, "TFBACK missing model %s\n", path );
		}
		return NULL;
	}
	g_modelCache[id] = mod;
	return mod;
}

void ClearSlot( int i )
{
	for( int id = 0; id <= tf_back_weapon::kMaxId; id++ )
	{
		memset( &g_backEnts[i][id], 0, sizeof( g_backEnts[i][id] ));
		g_backEnts[i][id].modelhandle = INVALID_HANDLE;
	}
	g_backId[i] = 0;
}
}

namespace
{
#ifdef TF_DEV_TESTS
bool g_solveAll = false;			// tf_dev_backweapon_solve all: every weapon id the renderer draws on a back
bool g_solvePending[tf_back_weapon::kMaxId + 1];
bool g_hasOverride[tf_back_weapon::kMaxId + 1];
tf_back_weapon::SlingRow g_override[tf_back_weapon::kMaxId + 1];
bool g_solvedThisRun[tf_back_weapon::kMaxId + 1];

void SolveCmd_f( void )
{
	const char *arg = gEngfuncs.Cmd_Argc() > 1 ? gEngfuncs.Cmd_Argv( 1 ) : "all";
	if( !strcmp( arg, "all" ))
	{
		g_solveAll = true;
		memset( g_solvedThisRun, 0, sizeof( g_solvedThisRun ));
		gEngfuncs.Con_Printf( "tf_dev_backweapon_solve: every back weapon drawn will be solved once (stand still, USP in hand, view pitch 0)\n" );
		return;
	}
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( arg );
	if( !e || e->weaponId < 1 || e->weaponId > tf_back_weapon::kMaxId )
	{
		gEngfuncs.Con_Printf( "tf_dev_backweapon_solve [all|<code>]: unknown weapon '%s'\n", arg );
		return;
	}
	g_solvePending[e->weaponId] = true;
	gEngfuncs.Con_Printf( "tf_dev_backweapon_solve: %s pending (it must be on the back, the player standing still in the reference pose)\n", e->code );
}
#endif
}

void TF_BackWeapon_ApplyRowOverride( int weaponId, tf_back_weapon::SlingRow &row )
{
#ifdef TF_DEV_TESTS
	if( weaponId >= 1 && weaponId <= tf_back_weapon::kMaxId && g_hasOverride[weaponId] )
		row = g_override[weaponId];
#else
	( void )weaponId; ( void )row;
#endif
}

#ifdef TF_DEV_TESTS
bool TF_BackWeapon_SolveRequested( int weaponId )
{
	if( weaponId < 1 || weaponId > tf_back_weapon::kMaxId )
		return false;
	return g_solvePending[weaponId] || ( g_solveAll && !g_solvedThisRun[weaponId] );
}

void TF_BackWeapon_SolveDone( int weaponId, const tf_back_weapon::SlingRow &row, const tf_back_fit::Metrics &m )
{
	g_solvePending[weaponId] = false;
	g_solvedThisRun[weaponId] = true;
	g_hasOverride[weaponId] = true;
	g_override[weaponId] = row;
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( weaponId );
	char line[512];
	snprintf( line, sizeof( line ), "\t{ %s, %.1ff, %.1ff, %s, %.1ff },\t// %s: gapMin %.2f med %.2f p90 %.2f stock %.2f blade %.2f lean %.1f tipR %.1f stockR %.1f top-head %+.1f bottom-knee %+.1f head %+.2f arm %.2f leg %.2f relief %.2f",
		e ? e->code : "?", row.bladeShift, row.slide, row.flipLong ? "true" : "false", row.rollDeg, e ? e->code : "?", m.gapMin, m.gapMed, m.gapP90, m.stockGapMin, m.bladeGapMin, m.leanDeg, m.tipR, m.stockR, m.topHead, m.bottomKnee, m.headClip, m.armClip, m.legClip, m.relief );
	ALERT( at_console, "TFBACK solved id=%d %s\n", weaponId, line );
	char path[260];
	snprintf( path, sizeof( path ), "%s/backweapon_rows.txt", gEngfuncs.pfnGetGameDirectory() );
	if( FILE *f = fopen( path, "ab" ))
	{
		fprintf( f, "%s\r\n", line );
		fclose( f );
	}
}
#endif

void TF_BackWeapon_Init( void )
{
	// client-only: the server and the prediction are not involved
	g_pBackWeapon = gEngfuncs.pfnRegisterVariable( "tf_backweapon", "1", FCVAR_CLIENTDLL | FCVAR_ARCHIVE );
	g_pBackWeaponDebug = gEngfuncs.pfnRegisterVariable( "tf_backweapon_debug", "0", FCVAR_CLIENTDLL );
	gEngfuncs.pfnRegisterVariable( "tf_anim_debug", "0", FCVAR_CLIENTDLL );	// P13h: 1 = one TFANIMDBG line per drawn player frame
#ifdef TF_DEV_TESTS
	g_pDevOfs = gEngfuncs.pfnRegisterVariable( "tf_dev_backweapon_ofs", "", FCVAR_CLIENTDLL );
	g_pDevAng = gEngfuncs.pfnRegisterVariable( "tf_dev_backweapon_ang", "", FCVAR_CLIENTDLL );
	g_pDevId = gEngfuncs.pfnRegisterVariable( "tf_dev_backweapon_id", "0", FCVAR_CLIENTDLL );
	gEngfuncs.pfnAddCommand( "tf_dev_backweapon_solve", SolveCmd_f );	// P13h: the in-client solver	// P13g: the weapon id the override applies to (0 = none)
#endif
	for( int i = 0; i <= kMaxSlot; i++ )
		ClearSlot( i );
}

void TF_BackWeapon_VidInit( void )
{
	for( int i = 0; i <= kMaxSlot; i++ )
		ClearSlot( i );
	memset( g_modelCache, 0, sizeof( g_modelCache ));
	memset( g_modelMissing, 0, sizeof( g_modelMissing ));
}

bool TF_BackWeapon_IsBackEntity( const cl_entity_t *e )
{
	return e && tf_back_weapon::IsTag( e->curstate.iuser4 );
}

void TF_BackWeapon_CreateEntities( void )
{
	if( !BoolCvar( g_pBackWeapon, true ))
		return;

	cl_entity_t *local = gEngfuncs.GetLocalPlayer();
	if( !local )
		return;

	const int maxClients = gEngfuncs.GetMaxClients();
	for( int i = 1; i <= maxClients && i <= kMaxSlot; i++ )
	{
		cl_entity_t *pl = gEngfuncs.GetEntityByIndex( i );
		int id = 0;
		if( i == local->index && g_pBackWeaponDebug && BoolCvar( g_pBackWeaponDebug, false ))
		{
			static double lastDbg = 0.0;
			if( gEngfuncs.GetClientTime() - lastDbg > 1.0 )
			{
				lastDbg = gEngfuncs.GetClientTime();
				ALERT( at_console, "TFBACK dbg local=%d pl=%p player=%d model=%p msg=%d/%d nodraw=%d spec=%d playerclass=%d\n", i, (void *)pl, pl ? (int)pl->player : -1, pl ? (void *)pl->model : NULL, pl ? pl->curstate.messagenum : -1, local->curstate.messagenum, pl ? (int)FBitSet( pl->curstate.effects, EF_NODRAW ) : -1, pl ? (int)pl->curstate.spectator : -1, pl ? pl->curstate.playerclass : -1 );
			}
		}
		// the player is in this frame's packet, is a player and shows a weapon (the id is entity_state_t::playerclass, see tf_back_weapon.h)
		if( pl && pl->player && pl->model && pl->curstate.messagenum == local->curstate.messagenum
			&& !FBitSet( pl->curstate.effects, EF_NODRAW ) && !pl->curstate.spectator )
			id = pl->curstate.playerclass;

		if( id < 1 || id > tf_back_weapon::kMaxId )
			id = 0;

		model_t *mod = id ? ModelFor( id ) : NULL;
		if( g_backId[i] != ( mod ? id : 0 ) && g_pBackWeaponDebug && BoolCvar( g_pBackWeaponDebug, false ))
			ALERT( at_console, "TFBACK draw player=%d id=%d->%d\n", i, g_backId[i], mod ? id : 0 );
		g_backId[i] = mod ? id : 0;
		if( !mod )
			continue;

		cl_entity_t *e = &g_backEnts[i][id];
		const int handle = e->modelhandle;	// the renderer instance survives from frame to frame
		model_t *oldModel = e->model;
		e->index = 0;
		e->player = false;
		e->model = mod;
		e->modelhandle = ( oldModel == mod ) ? handle : (int)INVALID_HANDLE;
		e->curstate.modelindex = 0;
		e->curstate.sequence = 0;
		e->curstate.frame = 0.0f;
		e->curstate.framerate = 1.0f;
		e->curstate.body = 0;
		e->curstate.skin = 0;
		e->curstate.animtime = 0.0f;
		e->curstate.scale = 0.0f;
		e->curstate.movetype = MOVETYPE_FOLLOW;
		e->curstate.aiment = i;
		e->curstate.iuser4 = tf_back_weapon::MakeTag( id );
		e->curstate.effects = 0;
		e->curstate.rendermode = pl->curstate.rendermode;
		e->curstate.renderamt = pl->curstate.renderamt;
		e->curstate.renderfx = pl->curstate.renderfx;
		e->curstate.rendercolor = pl->curstate.rendercolor;
		e->origin = pl->origin;		// only for culling and lighting: the renderer places the model on the parent's bone
		e->angles = g_vecZero;
		e->curstate.origin = pl->origin;
		e->curstate.angles = g_vecZero;
		e->prevstate = e->curstate;
		gEngfuncs.CL_CreateVisibleEntity( ET_NORMAL, e );
	}
}

void TF_BackWeapon_GetPlacement( const cl_entity_t *e, float origin[3], float angles[3] )
{
	const tf_back_weapon::Placement &p = tf_back_weapon::PlacementFor( e ? tf_back_weapon::TagWeaponId( e->curstate.iuser4 ) : 0 );
	for( int k = 0; k < 3; k++ )
	{
		origin[k] = p.origin[k];
		angles[k] = p.angles[k];
	}
#ifdef TF_DEV_TESTS
	// dev tuning: tf_dev_backweapon_ofs "x y z" and tf_dev_backweapon_ang "p y r" override every back weapon while set
	float v[3];
	const bool scoped = g_pDevId && e && (int)g_pDevId->value == tf_back_weapon::TagWeaponId( e->curstate.iuser4 );	// P13g: only for the weapon id of tf_dev_backweapon_id
	if( !scoped )
		return;
	if( g_pDevOfs && g_pDevOfs->string[0] && sscanf( g_pDevOfs->string, "%f %f %f", &v[0], &v[1], &v[2] ) == 3 )
		for( int k = 0; k < 3; k++ ) origin[k] = v[k];
	if( g_pDevAng && g_pDevAng->string[0] && sscanf( g_pDevAng->string, "%f %f %f", &v[0], &v[1], &v[2] ) == 3 )
		for( int k = 0; k < 3; k++ ) angles[k] = v[k];
#endif
}

int TF_BackWeapon_FindAnchorBone( const studiohdr_t *hdr, const char **foundName )
{
	if( foundName )
		*foundName = NULL;
	if( !hdr || hdr->numbones <= 0 || hdr->boneindex <= 0 )
		return -1;
	const mstudiobone_t *bones = (const mstudiobone_t *)( (const byte *)hdr + hdr->boneindex );
	for( int a = 0; a < tf_back_weapon::kAnchorBoneCount; a++ )
	{
		for( int i = 0; i < hdr->numbones; i++ )
		{
			if( !strcmp( bones[i].name, tf_back_weapon::kAnchorBones[a] ))
			{
				if( foundName )
					*foundName = tf_back_weapon::kAnchorBones[a];
				return i;
			}
		}
	}
	return -1;
}
