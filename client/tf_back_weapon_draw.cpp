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
#include "gl_studio.h"
#include "tf_back_fit.h"
#include "tf_weapon_data.h"
#include "tf_back_weapon_draw.h"
#include "tf_attach_draw.h"
#include "weapons/tf_back_weapon.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_weapon_assets.h"
#include <string.h>
#include "weapons/tf_weapon_pose.h"
#include "weapons/tf_occlusion.h"
#include <math.h>
#include <stdlib.h>
#include <stdio.h>

namespace
{
struct CorrectionEntry { char key[32]; bool has; tf_weapon_data::PlayerCorrection c; };
CorrectionEntry g_corrections[4];
int g_correctionCount = 0;
#ifdef TF_DEV_TESTS
cvar_t *g_pDevCorrOfs, *g_pDevCorrAng, *g_pDevCorrModel;	// tf_dev_backcorr_ofs / _ang: "x y z" overrides of the loaded correction of the model key tf_dev_backcorr_model (sas by default) while it is being tuned
bool DevCorrModelIs( const char *key ) { return key && !strcmp( key, g_pDevCorrModel && g_pDevCorrModel->string[0] ? g_pDevCorrModel->string : "sas" ); }
#endif
}

namespace
{
constexpr int kMaxSlot = MAX_PLAYERS;	// hud.h: 64
constexpr int kSlots = kMaxSlot + 1;
cl_entity_t g_backEnts[kSlots][tf_back_weapon::kBackSlots][tf_back_weapon::kMaxId + 1];	// P13g: one entity (and so one renderer instance) per player slot AND weapon id: a swap never reuses an instance of another model
int g_backId[kSlots][tf_back_weapon::kBackSlots];			// the weapon id each slot shows (0 = none), for the debug log
tf_back_weapon::OnceFlags<tf_back_weapon::kMaxId + 1> g_warnedId;			// P13m: warn once per weapon id (reset on VidInit)
tf_back_weapon::OnceFlags<tf_back_weapon::kMaxModelIndex + 1> g_warnedModel;	// P13m: warn once per model index (reset on VidInit)
cvar_t *g_pBackWeapon, *g_pBackWeaponDebug, *g_pNetModelDebug;
int g_netWeaponModel[kSlots];	// P13n: the last weaponmodel index logged by TFNET client per player slot (-1 = none yet)
int g_netViewModel = -1;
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

// P13m: the back weapon is drawn with the SERVER's precached model: the server sends the model index (entity_state_t::weaponanim) and this is the engine's model table at that
// index (cl.models[], the client's copy of the server's precache list: the same call the renderer uses for the in-hand weaponmodel). No path is built here.
model_t *ServerModel( int modelIndex )
{
	if( modelIndex < 1 || modelIndex > tf_back_weapon::kMaxModelIndex )
		return NULL;
	return IEngineStudio.GetModelByIndex( modelIndex );
}

#ifdef TF_DEV_TESTS
// the dev tools work on a weapon code, not on a networked player: the registry's p_ model path, looked up in the server's list by the engine (a model the server did not precache is not found)
model_t *DevModelFor( const tf_weapon_registry::WeaponEntry *e )
{
	if( !e || !e->playerModel )
		return NULL;
	int idx = 0;
	model_t *mod = gEngfuncs.CL_LoadModel( e->playerModel, &idx );
	if( !mod || idx <= 0 )
	{
		gEngfuncs.Con_Printf( "TFBACK %s is not in the server's precache list (run the tool in a map where the weapon was precached)\n", e->playerModel );
		return NULL;
	}
	return mod;
}
#endif

void ClearSlot( int i )
{
	for( int slot = 0; slot < tf_back_weapon::kBackSlots; slot++ )
	{
		for( int id = 0; id <= tf_back_weapon::kMaxId; id++ )
		{
			memset( &g_backEnts[i][slot][id], 0, sizeof( g_backEnts[i][slot][id] ));
			g_backEnts[i][slot][id].modelhandle = INVALID_HANDLE;
		}
		g_backId[i][slot] = 0;
	}
}
}

#ifdef TF_DEV_TESTS
namespace
{
// the effective row of ( weapon id, slot ): the table row, with the id-scoped dev override (tf_dev_backweapon_ofs / ang / id) applied
void EffectiveRow( int id, int slot, float origin[3], float angles[3] )
{
	const tf_back_weapon::Placement &p = tf_back_weapon::PlacementFor( id, slot );
	for( int k = 0; k < 3; k++ ) { origin[k] = p.origin[k]; angles[k] = p.angles[k]; }
	float v[3];
	if( !( g_pDevId && (int)g_pDevId->value == id ))
		return;
	if( g_pDevOfs && g_pDevOfs->string[0] && sscanf( g_pDevOfs->string, "%f %f %f", &v[0], &v[1], &v[2] ) == 3 )
		for( int k = 0; k < 3; k++ ) origin[k] = v[k];
	if( g_pDevAng && g_pDevAng->string[0] && sscanf( g_pDevAng->string, "%f %f %f", &v[0], &v[1], &v[2] ) == 3 )
		for( int k = 0; k < 3; k++ ) angles[k] = v[k];
}

void PrintRow( int id, const float o[3], const float a[3] )
{
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( id );
	gEngfuncs.Con_Printf( "\t{ %d, { %.1ff, %.1ff, %.1ff }, { %.1ff, %.1ff, %.1ff } },\t// %s (id %d, slot 0): paste into tf_back_weapon.cpp kRows\n", id, o[0], o[1], o[2], a[0], a[1], a[2], e ? e->code : "?", id );
}

// P13l: write the weapon's slot 0 row to data/weapons/<class>.json (other keys preserved) and reload the table
void SaveRow( int id, const float o[3], const float a[3] )
{
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( id );
	if( !e )
		return;
	tf_back_weapon::Placement p;
	memset( &p, 0, sizeof( p ));
	p.weaponId = id;
	for( int k = 0; k < 3; k++ ) { p.origin[k] = o[k]; p.angles[k] = a[k]; }
	char path[260];
	if( !tf_weapon_data::SaveBackRow( e->classname, p, path, sizeof( path )))
	{
		gEngfuncs.Con_Printf( "TFDATA could not write data/weapons/%s.json\n", e->classname );
		return;
	}
	tf_weapon_data::LoadAll( true, nullptr, 0 );
	gEngfuncs.Con_Printf( "TFDATA saved %s (copy it to content/tactical-force/data/weapons/ to commit)\n", path );
}

bool HasArg( const char *name )
{
	for( int i = 1; i < gEngfuncs.Cmd_Argc(); i++ )
		if( !strcmp( gEngfuncs.Cmd_Argv( i ), name )) return true;
	return false;
}

// tf_dev_backweapon_print: the effective row of the weapon in tf_dev_backweapon_id as a C++ line
void PrintCmd_f( void )
{
	const int id = g_pDevId ? (int)g_pDevId->value : 0;
	if( id < 1 || id > tf_back_weapon::kMaxId )
	{
		gEngfuncs.Con_Printf( "tf_dev_backweapon_print: set tf_dev_backweapon_id to a weapon id first\n" );
		return;
	}
	float o[3], a[3];
	EffectiveRow( id, 0, o, a );
	PrintRow( id, o, a );
	if( HasArg( "save" )) SaveRow( id, o, a );	// tf_dev_backweapon_print save
}

// PrimeXT's matrix3x4( origin, angles ): rows forward ( cp*cy, cp*sy, -sp ), left ( sr*sp*cy - cr*sy, sr*sp*sy + cr*cy, sr*cp ), up ( cr*sp*cy + sr*sy, cr*sp*sy - sr*cy, cr*cp )
void MatrixAngles( const matrix3x4 &m, float out[3] )
{
	const Vector f = m.GetForward(), l = m.GetRight(), u = m.GetUp();
	( void )l;
	const float sp = -f.z;
	out[0] = asinf( fmaxf( -1.0f, fminf( 1.0f, sp ))) * 180.0f / 3.14159265f;
	out[1] = atan2f( f.y, f.x ) * 180.0f / 3.14159265f;
	out[2] = atan2f( l.z, u.z ) * 180.0f / 3.14159265f;
}

// P15o-D: IEngineStudio.SetupPlayerModel( 0 ) reads RI.currententity->model when the local player has no model key yet (no map up): it crashes outside rendering.
// The dev commands below call it from the console, so they check first (the draw path only runs while a frame is drawn, with the entity set).
static bool LocalPlayerModelReady( void )
{
	cl_entity_t *lp = gEngfuncs.GetLocalPlayer();
	player_info_s *pi = ( lp && lp->index > 0 ) ? IEngineStudio.PlayerInfo( lp->index - 1 ) : nullptr;
	return pi && pi->model[0];
}

// tf_dev_backweapon_start <code>: a STARTING row computed once from the p_ mesh's 3D principal axes (never the final row; the pasted rows are hand-tuned on screenshots): the thin axis on the
// back, the long axis 15 degrees off the spine line (muzzle up, leaning to the right), the mesh centre 6 u right of the spine at the Bomb bone, in the reference pose of terror.mdl.
void StartCmd_f( void )
{
	const char *code = gEngfuncs.Cmd_Argc() > 1 ? gEngfuncs.Cmd_Argv( 1 ) : "";
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( code );
	if( !e || e->weaponId < 1 || e->weaponId > tf_back_weapon::kMaxId )
	{
		gEngfuncs.Con_Printf( "tf_dev_backweapon_start <code>: unknown weapon '%s'\n", code );
		return;
	}
	model_t *gun = DevModelFor( e );
	if( !LocalPlayerModelReady())
	{
		gEngfuncs.Con_Printf( "needs a running map with the local player (no player model yet)\n" );
		return;
	}
	model_t *pm = IEngineStudio.SetupPlayerModel( 0 );
	studiohdr_t *ghdr = gun ? (studiohdr_t *)IEngineStudio.Mod_Extradata( gun ) : NULL;
	studiohdr_t *phdr = ( pm && pm->type == mod_studio ) ? (studiohdr_t *)IEngineStudio.Mod_Extradata( pm ) : NULL;
	static matrix3x4 ref[MAXSTUDIOBONES], wb[MAXSTUDIOBONES];
	static float own[40000 * 3];
	int aim = -1, gait = -1;
	const int bomb = phdr ? TF_BackWeapon_FindAnchorBone( phdr, NULL ) : -1;
	if( !ghdr || !phdr || bomb < 0 || !g_StudioRenderer.StudioPoseReference( pm, ref, &aim, &gait ) || !g_StudioRenderer.StudioPoseSequence0( gun, wb ))
	{
		gEngfuncs.Con_Printf( "tf_dev_backweapon_start: the models are not loaded (run it in a map)\n" );
		return;
	}
	tf_back_fit::Frame id;
	id.o = Vector( 0, 0, 0 ); id.x = Vector( 1, 0, 0 ); id.y = Vector( 0, 1, 0 ); id.z = Vector( 0, 0, 1 );
	const int n = tf_back_fit::SkinFrame( ghdr, wb, id, own, 40000, -1, nullptr, gun->poseToBone );
	const tf_back_fit::WeaponAxes ax = tf_back_fit::ComputeWeaponAxes( own, n );
	if( !ax.valid )
	{
		gEngfuncs.Con_Printf( "tf_dev_backweapon_start: the mesh has no principal axes\n" );
		return;
	}
	// the wanted frame in the player frame at yaw 0 (forward +x, left +y, up +z, the back is -x): muzzle direction, back normal, width
	const float leanDeg = gEngfuncs.Cmd_Argc() > 3 ? (float)atof( gEngfuncs.Cmd_Argv( 3 )) : 15.0f;	// tf_dev_backweapon_start <code> [outward] [lean degrees, default 15] [apply]: the long axis turned in the back plane (0 = up, positive = towards the right)
	const float lean = leanDeg * 3.14159265f / 180.0f;
	const Vector D( 0.0f, -sinf( lean ), cosf( lean )), N( -1.0f, 0.0f, 0.0f );
	const Vector W( N.y * D.z - N.z * D.y, N.z * D.x - N.x * D.z, N.x * D.y - N.y * D.x );
	const float flipSign = HasArg( "flip" ) ? -1.0f : 1.0f;	// "flip": the gun turned 180 degrees about its long axis (the other flat face outward, the grip on the other side)
	auto img = [&]( const Vector &v ) { return D * ( v.x * ax.l.x + v.y * ax.l.y + v.z * ax.l.z ) + W * flipSign * ( v.x * ax.w.x + v.y * ax.w.y + v.z * ax.w.z ) + N * flipSign * ( v.x * ax.t.x + v.y * ax.t.y + v.z * ax.t.z ); };
	const Vector rx = img( Vector( 1, 0, 0 )), ry = img( Vector( 0, 1, 0 )), rz = img( Vector( 0, 0, 1 ));
	const Vector cOwn = ax.l * ( 0.5f * ( ax.lMin + ax.lMax )) + ax.w * ( 0.5f * ( ax.wMin + ax.wMax )) + ax.t * ( 0.5f * ( ax.tMin + ax.tMax ));
	const Vector bo = ref[bomb].GetOrigin();
	const float outward = gEngfuncs.Cmd_Argc() > 2 ? (float)atof( gEngfuncs.Cmd_Argv( 2 )) : 0.0f;	// tf_dev_backweapon_start <code> [units further out from the back]
	const Vector target( bo.x - 0.5f * ( ax.tMax - ax.tMin ) - 1.0f - outward, -6.0f, bo.z );
	const Vector cw = img( cOwn );
	const Vector origin = target - cw;
	const matrix3x4 world( rx.x, rx.y, rx.z, ry.x, ry.y, ry.z, rz.x, rz.y, rz.z, origin.x, origin.y, origin.z );
	const matrix3x4 place = ref[bomb].Invert().ConcatTransforms( world );
	const Vector po = place.GetOrigin();
	float ang[3], o[3] = { po.x, po.y, po.z };
	MatrixAngles( place, ang );
	gEngfuncs.Con_Printf( "tf_dev_backweapon_start: a STARTING row (tune it by eye with tf_dev_backweapon_id / ofs / ang):\n" );
	PrintRow( e->weaponId, o, ang );
	if( HasArg( "apply" ))	// the row becomes the live override (tf_dev_backweapon_id / _ofs / _ang), to look at it at once
	{
		char buf[96];
		snprintf( buf, sizeof( buf ), "%d", e->weaponId ); gEngfuncs.Cvar_SetValue( "tf_dev_backweapon_id", (float)e->weaponId );
		snprintf( buf, sizeof( buf ), "%.1f %.1f %.1f", o[0], o[1], o[2] ); gEngfuncs.Cvar_Set( "tf_dev_backweapon_ofs", buf );
		snprintf( buf, sizeof( buf ), "%.1f %.1f %.1f", ang[0], ang[1], ang[2] ); gEngfuncs.Cvar_Set( "tf_dev_backweapon_ang", buf );
	}
}

// tf_dev_backweapon_fit <code>: refines the weapon's CURRENT row (the table row with the dev override) in the standing idle reference pose of terror.mdl: the gun's flat side (thin axis) is turned
// parallel to the back's normal under the gun, keeping its long axis direction projected on the back, then it is moved in along the normal until its nearest point is 0.5 u from the skin. Prints the
// row and the standing-idle numbers. The result is judged on screenshots like every row.
void FitCmd_f( void )
{
	const char *code = gEngfuncs.Cmd_Argc() > 1 ? gEngfuncs.Cmd_Argv( 1 ) : "";
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( code );
	if( !e || e->weaponId < 1 || e->weaponId > tf_back_weapon::kMaxId )
	{
		gEngfuncs.Con_Printf( "tf_dev_backweapon_fit <code>: unknown weapon '%s'\n", code );
		return;
	}
	model_t *gun = DevModelFor( e );
	if( !LocalPlayerModelReady())
	{
		gEngfuncs.Con_Printf( "needs a running map with the local player (no player model yet)\n" );
		return;
	}
	model_t *pm = IEngineStudio.SetupPlayerModel( 0 );
	studiohdr_t *ghdr = gun ? (studiohdr_t *)IEngineStudio.Mod_Extradata( gun ) : NULL;
	studiohdr_t *phdr = ( pm && pm->type == mod_studio ) ? (studiohdr_t *)IEngineStudio.Mod_Extradata( pm ) : NULL;
	static matrix3x4 ref[MAXSTUDIOBONES], wb[MAXSTUDIOBONES], gb[MAXSTUDIOBONES];
	static float own[40000 * 3], body[40000 * 3], gw[40000 * 3];
	static int bodyBone[40000];
	int aim = -1, gait = -1;
	const int bomb = phdr ? TF_BackWeapon_FindAnchorBone( phdr, NULL ) : -1;
	if( !ghdr || !phdr || bomb < 0 || !g_StudioRenderer.StudioPoseReference( pm, ref, &aim, &gait ) || !g_StudioRenderer.StudioPoseSequence0( gun, wb ))
	{
		gEngfuncs.Con_Printf( "tf_dev_backweapon_fit: the models are not loaded (run it in a map)\n" );
		return;
	}
	tf_back_fit::Frame id;
	id.o = Vector( 0, 0, 0 ); id.x = Vector( 1, 0, 0 ); id.y = Vector( 0, 1, 0 ); id.z = Vector( 0, 0, 1 );
	const int nOwn = tf_back_fit::SkinFrame( ghdr, wb, id, own, 40000, -1, nullptr, gun->poseToBone );
	const tf_back_fit::WeaponAxes ax = tf_back_fit::ComputeWeaponAxes( own, nOwn );
	const int nb = tf_back_fit::SkinPlayerFrame( phdr, ref, Vector( 0, 0, 0 ), 0.0f, body, 40000, 0, bodyBone );
	tf_back_fit::Surface torso;
	if( !ax.valid || !tf_back_fit::BuildRegionSurface( phdr, body, nb, bodyBone, tf_back_fit::BodyRegion::Torso, torso ))
	{
		gEngfuncs.Con_Printf( "tf_dev_backweapon_fit: no axes or no torso surface\n" );
		return;
	}
	float o[3], a[3];
	EffectiveRow( e->weaponId, 0, o, a );
	matrix3x4 root = ref[bomb].ConcatTransforms( matrix3x4( Vector( o[0], o[1], o[2] ), Vector( a[0], a[1], a[2] ), Vector( 1.0f, 1.0f, 1.0f )));
	const Vector cOwn = ax.l * ( 0.5f * ( ax.lMin + ax.lMax )) + ax.w * ( 0.5f * ( ax.wMin + ax.wMax )) + ax.t * ( 0.5f * ( ax.tMin + ax.tMax ));
	float gap = 0.0f, flat = 0.0f, mean = 0.0f;
	int cells = 0;
	const float targetGap = ( gEngfuncs.Cmd_Argc() > 2 && strcmp( gEngfuncs.Cmd_Argv( 2 ), "save" )) ? (float)atof( gEngfuncs.Cmd_Argv( 2 )) : 0.5f;	// tf_dev_backweapon_fit <code> [nearest gap, default 0.5]
	for( int it = 0; it < 8; it++ )
	{
		for( int i = 0; i < ghdr->numbones; i++ ) gb[i] = root.ConcatTransforms( wb[i] );
		const int nw = tf_back_fit::SkinPlayerFrame( ghdr, gb, Vector( 0, 0, 0 ), 0.0f, gw, 40000 );
		float n[3];
		if( !tf_back_fit::FootprintNormal( torso, gw, nw, n ))
		{
			gEngfuncs.Con_Printf( "tf_dev_backweapon_fit: the gun does not overlap the torso (fix the row by hand first)\n" );
			return;
		}
		const Vector nOut( n[0], n[1], n[2] );
		const Vector D = root.VectorRotate( ax.l );
		Vector Dp = D - nOut * ( D.x * nOut.x + D.y * nOut.y + D.z * nOut.z );
		Dp = Dp * ( 1.0f / sqrtf( Dp.x * Dp.x + Dp.y * Dp.y + Dp.z * Dp.z ));
		const Vector W( nOut.y * Dp.z - nOut.z * Dp.y, nOut.z * Dp.x - nOut.x * Dp.z, nOut.x * Dp.y - nOut.y * Dp.x );
		auto img = [&]( const Vector &v ) { return Dp * ( v.x * ax.l.x + v.y * ax.l.y + v.z * ax.l.z ) + W * ( v.x * ax.w.x + v.y * ax.w.y + v.z * ax.w.z ) + nOut * ( v.x * ax.t.x + v.y * ax.t.y + v.z * ax.t.z ); };
		const Vector c0 = root.VectorTransform( cOwn );
		const Vector rx = img( Vector( 1, 0, 0 )), ry = img( Vector( 0, 1, 0 )), rz = img( Vector( 0, 0, 1 ));
		Vector origin = c0 - img( cOwn );
		root = matrix3x4( rx.x, rx.y, rx.z, ry.x, ry.y, ry.z, rz.x, rz.y, rz.z, origin.x, origin.y, origin.z );
		// move along the normal until the nearest point is 0.5 u from the skin (the gap is measured along x)
		for( int k = 0; k < 3; k++ )
		{
			for( int i = 0; i < ghdr->numbones; i++ ) gb[i] = root.ConcatTransforms( wb[i] );
			const int nw2 = tf_back_fit::SkinPlayerFrame( ghdr, gb, Vector( 0, 0, 0 ), 0.0f, gw, 40000 );
			gap = tf_back_fit::PenetrationGapMin( torso, gw, nw2 );
			if( gap > 50.0f ) break;
			const float s = ( gap - targetGap ) / ( -nOut.x > 0.3f ? -nOut.x : 0.3f );
			origin = origin - nOut * s;
			root = matrix3x4( rx.x, rx.y, rx.z, ry.x, ry.y, ry.z, rz.x, rz.y, rz.z, origin.x, origin.y, origin.z );
		}
	}
	for( int i = 0; i < ghdr->numbones; i++ ) gb[i] = root.ConcatTransforms( wb[i] );
	const int nwf = tf_back_fit::SkinPlayerFrame( ghdr, gb, Vector( 0, 0, 0 ), 0.0f, gw, 40000 );
	gap = tf_back_fit::PenetrationGapMin( torso, gw, nwf );
	mean = tf_back_fit::MeanGapOverlap( torso, gw, nwf, &cells );
	float nf[3];
	if( tf_back_fit::FootprintNormal( torso, gw, nwf, nf ))
	{
		const Vector t = root.VectorRotate( ax.t );
		const float d = fabsf( t.x * nf[0] + t.y * nf[1] + t.z * nf[2] );
		flat = acosf( fminf( 1.0f, d )) * 180.0f / 3.14159265f;
	}
	const matrix3x4 place = ref[bomb].Invert().ConcatTransforms( root );
	const Vector po = place.GetOrigin();
	float ang[3], out[3] = { po.x, po.y, po.z };
	MatrixAngles( place, ang );
	gEngfuncs.Con_Printf( "tf_dev_backweapon_fit %s: standing idle nearest gap %.2f, mean gap over %d overlapping cells %.2f, flat side %.1f degrees off the back\n", code, gap, cells, mean, flat );
	PrintRow( e->weaponId, out, ang );
	if( HasArg( "save" )) SaveRow( e->weaponId, out, ang );	// tf_dev_backweapon_fit <code> [gap] [save]
}
}
#endif

void TF_BackWeapon_Init( void )
{
	// client-only: the server and the prediction are not involved
	g_pBackWeapon = gEngfuncs.pfnRegisterVariable( "tf_backweapon", "1", FCVAR_CLIENTDLL | FCVAR_ARCHIVE );
#ifdef TF_DEV_TESTS
	// P14e: the debug cvars exist in the test build only (null pointer or unregistered name reads 0)
	g_pBackWeaponDebug = gEngfuncs.pfnRegisterVariable( "tf_backweapon_debug", "0", FCVAR_CLIENTDLL );
	g_pNetModelDebug = gEngfuncs.pfnRegisterVariable( "tf_netmodel_debug", "0", FCVAR_CLIENTDLL );	// P13n: 1 = one TFNET client line per change of the in-hand p_ / v_ model index
	gEngfuncs.pfnRegisterVariable( "tf_anim_debug", "0", FCVAR_CLIENTDLL );	// P13h: 1 = one TFANIMDBG line per drawn player frame
	g_pDevOfs = gEngfuncs.pfnRegisterVariable( "tf_dev_backweapon_ofs", "", FCVAR_CLIENTDLL );
	g_pDevAng = gEngfuncs.pfnRegisterVariable( "tf_dev_backweapon_ang", "", FCVAR_CLIENTDLL );
	g_pDevId = gEngfuncs.pfnRegisterVariable( "tf_dev_backweapon_id", "0", FCVAR_CLIENTDLL );
	g_pDevCorrOfs = gEngfuncs.pfnRegisterVariable( "tf_dev_backcorr_ofs", "", FCVAR_CLIENTDLL );	// P15c: sas correction while tuning ("x y z"; empty = the data file)
	g_pDevCorrAng = gEngfuncs.pfnRegisterVariable( "tf_dev_backcorr_ang", "", FCVAR_CLIENTDLL );
	g_pDevCorrModel = gEngfuncs.pfnRegisterVariable( "tf_dev_backcorr_model", "sas", FCVAR_CLIENTDLL );	// P15ba.3: the model key the two overrides above apply to (sas, vip)
	gEngfuncs.pfnAddCommand( "tf_dev_backweapon_print", PrintCmd_f );
	gEngfuncs.pfnAddCommand( "tf_dev_backweapon_start", StartCmd_f );
	gEngfuncs.pfnAddCommand( "tf_dev_backweapon_fit", FitCmd_f );
#endif
	for( int i = 0; i <= kMaxSlot; i++ )
		ClearSlot( i );
}

static int g_terrorBombState = 0;	// 0 = not read yet, 1 = read, -1 = terror.mdl missing or without the bones
static matrix3x4 g_terrorBombLocal;

void TF_BackWeapon_InvalidateModelHandles( void )
{
	for( int i = 0; i <= kMaxSlot; i++ )
		for( int slot = 0; slot < tf_back_weapon::kBackSlots; slot++ )
			for( int id = 0; id <= tf_back_weapon::kMaxId; id++ )
				g_backEnts[i][slot][id].modelhandle = INVALID_HANDLE;
}

void TF_BackWeapon_VidInit( void )
{
	g_terrorBombState = 0;	// P15c: read terror.mdl's Bomb transform and the player-model corrections again
	g_correctionCount = 0;
	for( int i = 0; i <= kMaxSlot; i++ )
		ClearSlot( i );
	g_warnedId.Reset();
	g_warnedModel.Reset();
	for( int i = 0; i <= kMaxSlot; i++ )
		g_netWeaponModel[i] = -1;
	g_netViewModel = -1;
}

// P13n: the server logs the same indices (TFNET server), so the two logs can be compared line by line
void TF_NetModel_LogPlayer( const cl_entity_t *e )
{
	if( !e || !BoolCvar( g_pNetModelDebug, false ) || e->index < 1 || e->index > kMaxSlot || !e->player )
		return;
	const int idx = e->curstate.weaponmodel;
	if( g_netWeaponModel[e->index] == idx )
		return;
	g_netWeaponModel[e->index] = idx;
	const model_t *m = idx > 0 ? IEngineStudio.GetModelByIndex( idx ) : NULL;
	ALERT( at_console, "TFNET client ent=%d weaponmodel=%d %s\n", e->index, idx, m ? m->name : "-" );
}

void TF_NetModel_LogView( int viewModelIndex )
{
	if( !BoolCvar( g_pNetModelDebug, false ) || g_netViewModel == viewModelIndex )
		return;
	g_netViewModel = viewModelIndex;
	const model_t *m = viewModelIndex > 0 ? IEngineStudio.GetModelByIndex( viewModelIndex ) : NULL;
	ALERT( at_console, "TFNET client viewmodel=%d %s\n", viewModelIndex, m ? m->name : "-" );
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
		// the player is in this frame's packet, is a player and shows a weapon (the id is entity_state_t::playerclass, its p_ model's server index is entity_state_t::weaponanim, see tf_back_weapon.h)
		int networked = 0, networkedModel = 0, poseBits = 0;
		if( pl && pl->player && pl->model && pl->curstate.messagenum == local->curstate.messagenum
			&& !FBitSet( pl->curstate.effects, EF_NODRAW ) && !pl->curstate.spectator && pl->curstate.renderfx != tf_occlusion::kRenderFxTfCameraOnly )
		{
			networked = tf_weapon_pose::BackIdOf( pl->curstate.playerclass );	// P15p B / P15q: bits 0-5 the back weapon id, bits 6-7 the pose bits
			poseBits = tf_weapon_pose::PoseBitsOf( pl->curstate.playerclass );
			networkedModel = pl->curstate.weaponanim;
		}

		for( int slot = 0; slot < tf_back_weapon::kBackSlots; slot++ )
		{
			int id = tf_back_weapon::BackSlotId( networked, slot );	// slot 1 is unused today: 0
			if( id < 0 || id > tf_back_weapon::kMaxId )
				id = 0;
			model_t *mod = NULL;
			if( id )
			{
				const int modelIndex = tf_back_weapon::BackSlotId( networkedModel, slot );
				mod = ServerModel( modelIndex );
				tf_back_weapon::DrawInput in;
				in.weaponId = id;
				in.modelIndex = modelIndex;
				in.hasPlacement = tf_back_weapon::HasOwnPlacement( id, slot );	// P13l: no valid data/weapons file for this weapon (a warning was printed at load): it is not drawn
				in.modelLoaded = mod != NULL;
				in.modelIsStudio = mod && mod->type == mod_studio;
				const tf_back_weapon::DrawSkip skip = tf_back_weapon::DecideDraw( in );
				if( skip != tf_back_weapon::DrawSkip::None )
				{
					if( skip == tf_back_weapon::DrawSkip::NoModelIndex && g_warnedId.First( id ))
						ALERT( at_console, "TFBACK the server sent no precached p_ model for weapon id %d: not drawn\n", id );
					else if(( skip == tf_back_weapon::DrawSkip::ModelNotLoaded || skip == tf_back_weapon::DrawSkip::NotStudio ) && g_warnedModel.First( modelIndex ))
						ALERT( at_console, "TFBACK model index %d (%s) is not a loaded studio model: not drawn\n", modelIndex, mod ? mod->name : "not loaded" );
					id = 0;
					mod = NULL;
				}
			}

			if( g_backId[i][slot] != ( mod ? id : 0 ) && g_pBackWeaponDebug && BoolCvar( g_pBackWeaponDebug, false ))
				ALERT( at_console, "TFBACK draw player=%d slot=%d id=%d->%d model=%d %s\n", i, slot, g_backId[i][slot], mod ? id : 0, mod ? networkedModel : 0, mod ? mod->name : "-" );
			g_backId[i][slot] = mod ? id : 0;
			if( !mod )
				continue;

			cl_entity_t *e = &g_backEnts[i][slot][id];
			const int handle = e->modelhandle;	// the renderer instance survives from frame to frame
			model_t *oldModel = e->model;
			e->index = 0;
			e->player = false;
			e->model = mod;
			e->modelhandle = ( oldModel == mod ) ? handle : (int)INVALID_HANDLE;
			e->curstate.modelindex = 0;
			e->curstate.sequence = tf_weapon_pose::BackSequence( ( mod && mod->type == mod_studio ) ? (const studiohdr_t *)IEngineStudio.Mod_Extradata( mod ) : NULL, poseBits );	// P15p B: idle / idle_empty (a model without idle_empty: 0)
			e->curstate.frame = 0.0f;
			e->curstate.framerate = 1.0f;
			e->curstate.body = 0;
			e->curstate.skin = 0;
			e->curstate.animtime = 0.0f;
			e->curstate.scale = 0.0f;
			e->curstate.movetype = MOVETYPE_FOLLOW;
			e->curstate.aiment = i;
			e->curstate.iuser4 = tf_back_weapon::MakeTag( id, slot );
			e->curstate.effects = pl->curstate.effects & EF_NOSHADOW;	// P15cf.7 (D7.5): a ghost's gear casts no shadow either
			e->curstate.rendermode = pl->curstate.rendermode;
			e->curstate.renderamt = pl->curstate.renderamt;
			e->curstate.renderfx = pl->curstate.renderfx;
			e->curstate.rendercolor = pl->curstate.rendercolor;
#ifdef TF_DEV_TESTS
			if( g_pBackWeaponDebug && BoolCvar( g_pBackWeaponDebug, false ) && i != local->index )
			{
				static double s_lastLog = 0.0;
				if( gEngfuncs.GetClientTime() - s_lastLog > 0.5 )
				{
					s_lastLog = gEngfuncs.GetClientTime();
					ALERT( at_console, "TFBACK ent player=%d slot=%d id=%d rendermode=%d renderamt=%d renderfx=%d effects=0x%x\n", i, slot, id, e->curstate.rendermode, e->curstate.renderamt, e->curstate.renderfx, e->curstate.effects );
				}
			}
#endif
			e->origin = pl->origin;		// only for culling and lighting: the renderer places the model on the parent's bone
			e->angles = g_vecZero;
			e->curstate.origin = pl->origin;
			e->curstate.angles = g_vecZero;
			e->prevstate = e->curstate;
			gEngfuncs.CL_CreateVisibleEntity( ET_NORMAL, e );
			TF_Attach_NoteBack( pl, e, id );	// P15db.4: an ACOG on this back gun follows this entity
		}
	}
}

void TF_BackWeapon_GetPlacement( const cl_entity_t *e, float origin[3], float angles[3] )
{
	const int id = e ? tf_back_weapon::TagWeaponId( e->curstate.iuser4 ) : 0, slot = e ? tf_back_weapon::TagSlot( e->curstate.iuser4 ) : 0;
#ifdef TF_DEV_TESTS
	EffectiveRow( id, slot, origin, angles );
#else
	const tf_back_weapon::Placement &p = tf_back_weapon::PlacementFor( id, slot );
	for( int k = 0; k < 3; k++ )
	{
		origin[k] = p.origin[k];
		angles[k] = p.angles[k];
	}
#endif
}

// P15c: terror.mdl's Bomb bone relative to its parent (Bip01 Spine2), the studio default pose of the bone (position and radian euler angles)

bool TF_BackWeapon_TerrorBombLocal( matrix3x4 &out )
{
	if( g_terrorBombState == 0 )
	{
		g_terrorBombState = -1;
		int len = 0;
		byte *file = gEngfuncs.COM_LoadFile( "models/player/terror/terror.mdl", 5, &len );
		if( file )
		{
			const studiohdr_t *hdr = (const studiohdr_t *)file;
			if( hdr->numbones > 0 && hdr->boneindex > 0 )
			{
				const mstudiobone_t *bones = (const mstudiobone_t *)( file + hdr->boneindex );
				for( int i = 0; i < hdr->numbones; i++ )
				{
					if( strcmp( bones[i].name, "Bomb" ) || bones[i].parent < 0 || strcmp( bones[bones[i].parent].name, "Bip01 Spine2" ))
						continue;
					Vector4D q;
					AngleQuaternion( Radian( bones[i].value[3], bones[i].value[4], bones[i].value[5] ), q );
					g_terrorBombLocal = matrix3x4( Vector( bones[i].value[0], bones[i].value[1], bones[i].value[2] ), q );
					g_terrorBombState = 1;
					ALERT( at_aiconsole, "TFBACK terror Bomb local origin=(%.2f %.2f %.2f)\n", bones[i].value[0], bones[i].value[1], bones[i].value[2] );
					break;
				}
			}
			gEngfuncs.COM_FreeFile( file );
		}
	}
	if( g_terrorBombState != 1 )
		return false;
	out = g_terrorBombLocal;
	return true;
}

// the model key of "models/player/<key>/<key>.mdl"; false for any other path
static bool PlayerModelKey( const char *modelName, char *key, int keySize )
{
	static const char prefix[] = "models/player/";
	if( !modelName || strncmp( modelName, prefix, sizeof( prefix ) - 1 ))
		return false;
	const char *k = modelName + sizeof( prefix ) - 1;
	const char *slash = strchr( k, '/' );
	if( !slash || slash == k || slash - k >= keySize )
		return false;
	memcpy( key, k, slash - k );
	key[slash - k] = 0;
	return true;
}


bool TF_BackWeapon_PlayerCorrection( const char *modelName, float origin[3], float angles[3] )
{
	char key[32];
	if( !PlayerModelKey( modelName, key, sizeof( key )))
		return false;
	int idx = -1;
	for( int i = 0; i < g_correctionCount; i++ )
		if( !strcmp( g_corrections[i].key, key )) { idx = i; break; }
	if( idx < 0 && g_correctionCount < 4 )
	{
		idx = g_correctionCount++;
		memset( &g_corrections[idx], 0, sizeof( g_corrections[idx] ));
		strncpy( g_corrections[idx].key, key, sizeof( g_corrections[idx].key ) - 1 );
		g_corrections[idx].has = tf_weapon_data::LoadPlayerCorrection( key, g_corrections[idx].c );
		if( g_corrections[idx].has )
			ALERT( at_aiconsole, "TFBACK correction model=%s origin=(%.2f %.2f %.2f) angles=(%.2f %.2f %.2f)\n", key, g_corrections[idx].c.origin[0], g_corrections[idx].c.origin[1],
				g_corrections[idx].c.origin[2], g_corrections[idx].c.angles[0], g_corrections[idx].c.angles[1], g_corrections[idx].c.angles[2] );
	}
	bool has = idx >= 0 && g_corrections[idx].has;
	for( int k = 0; k < 3; k++ )
	{
		origin[k] = has ? g_corrections[idx].c.origin[k] : 0.0f;
		angles[k] = has ? g_corrections[idx].c.angles[k] : 0.0f;
	}
#ifdef TF_DEV_TESTS
	float v[3];
	if( DevCorrModelIs( key ) && g_pDevCorrOfs && g_pDevCorrOfs->string[0] && sscanf( g_pDevCorrOfs->string, "%f %f %f", &v[0], &v[1], &v[2] ) == 3 )
	{
		for( int k = 0; k < 3; k++ ) origin[k] = v[k];
		has = true;
	}
	if( DevCorrModelIs( key ) && g_pDevCorrAng && g_pDevCorrAng->string[0] && sscanf( g_pDevCorrAng->string, "%f %f %f", &v[0], &v[1], &v[2] ) == 3 )
	{
		for( int k = 0; k < 3; k++ ) angles[k] = v[k];
		has = true;
	}
#endif
	return has;
}

// P15c: the model's own correction in the anchor frame, applied once to the anchor; every weapon row stays in the Bomb frame
static void ApplyCorrection( const char *modelName, matrix3x4 &anchor )
{
	float o[3], a[3];
	if( TF_BackWeapon_PlayerCorrection( modelName, o, a ))
		anchor = anchor.ConcatTransforms( matrix3x4( Vector( o[0], o[1], o[2] ), Vector( a[0], a[1], a[2] ), Vector( 1.0f, 1.0f, 1.0f )));
}

bool TF_BackWeapon_ResolveAnchor( const studiohdr_t *hdr, const matrix3x4 *bones, const char *modelName, matrix3x4 &out, const char **how )
{
	const char *name = NULL;
	const int idx = TF_BackWeapon_FindAnchorBone( hdr, &name );
	if( idx < 0 || !bones )
		return false;
	matrix3x4 bomb;
	if( name && !strcmp( name, "Bip01 Spine2" ) && TF_BackWeapon_TerrorBombLocal( bomb ))
	{
		float res[4][3];
		tf_back_weapon::VirtualBombFromSpine2( (const float (*)[3])&bones[idx].mat[0][0], (const float (*)[3])&bomb.mat[0][0], res );
		memcpy( &out.mat[0][0], res, sizeof( res ));
		if( how ) *how = "virtual-bomb";
		ApplyCorrection( modelName, out );
		return true;
	}
	out = bones[idx];
	if( how ) *how = "bone";
	ApplyCorrection( modelName, out );
	return true;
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
