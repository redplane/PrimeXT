/*
tf_ground_weapon_draw.cpp - Tactical Force P13p: the client side of the weapon lying in the world (see tf_ground_weapon_draw.h)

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
#include "tf_ground_fit.h"
#include "tf_weapon_data.h"
#include "tf_ground_weapon_draw.h"
#include "weapons/tf_ground_weapon.h"
#include "weapons/tf_back_weapon.h"
#include "weapons/tf_weapon_registry.h"
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include <stdio.h>

namespace
{
using tf_ground_weapon::Row;
using tf_ground_weapon::Source;

struct AutoEntry { model_t *model; bool valid; Row row; };
AutoEntry g_auto[tf_ground_weapon::kMaxId + 1];
tf_back_weapon::OnceFlags<tf_ground_weapon::kMaxId + 1> g_warnedId;	// one warning per weapon id without a ground row
cvar_t *g_pDebug;
int g_lastSource[8192];			// the last source logged per entity index (tf_groundweapon_debug)
#ifdef TF_DEV_TESTS
cvar_t *g_pDevOfs, *g_pDevAng, *g_pDevId;
#endif

bool DevOverride( int id, float ofs[3], float ang[3], bool &hasOfs, bool &hasAng )
{
	hasOfs = hasAng = false;
#ifdef TF_DEV_TESTS
	float v[3];
	if( !( g_pDevId && (int)g_pDevId->value == id ))
		return false;
	if( g_pDevOfs && g_pDevOfs->string[0] && sscanf( g_pDevOfs->string, "%f %f %f", &v[0], &v[1], &v[2] ) == 3 )
	{
		for( int k = 0; k < 3; k++ ) ofs[k] = v[k];
		hasOfs = true;
	}
	if( g_pDevAng && g_pDevAng->string[0] && sscanf( g_pDevAng->string, "%f %f %f", &v[0], &v[1], &v[2] ) == 3 )
	{
		for( int k = 0; k < 3; k++ ) ang[k] = v[k];
		hasAng = true;
	}
	return hasOfs || hasAng;
#else
	( void )id; ( void )ofs; ( void )ang;
	return false;
#endif
}

// the automatic row of a model: sequence 0 frame 0 posed, skinned with an identity root, principal axes, laid on its side (tf_ground_fit)
bool ComputeAuto( model_t *model, int id, Row &out )
{
	static matrix3x4 wb[MAXSTUDIOBONES];
	static float own[40000 * 3];
	studiohdr_t *hdr = ( model && model->type == mod_studio ) ? (studiohdr_t *)IEngineStudio.Mod_Extradata( model ) : NULL;
	if( !hdr || !g_StudioRenderer.StudioPoseSequence0( model, wb ))
		return false;
	tf_back_fit::Frame f;
	f.o = Vector( 0, 0, 0 ); f.x = Vector( 1, 0, 0 ); f.y = Vector( 0, 1, 0 ); f.z = Vector( 0, 0, 1 );
	const int n = tf_back_fit::SkinFrame( hdr, wb, f, own, 40000, -1, nullptr, model->poseToBone );
	const tf_back_fit::WeaponAxes ax = tf_back_fit::ComputeWeaponAxes( own, n );
	if( !ax.valid )
		return false;
	out = tf_ground_fit::RowFromAxes( id, ax, 0.0f );
	return true;
}

// the effective placement of a tagged item; None when it is not one
Source Effective( cl_entity_t *e, float ofs[3], float ang[3] )
{
	const int tag = e->curstate.iuser2;
	const bool studio = e->model && e->model->type == mod_studio;
	if( e->player || !tf_ground_weapon::IsTag( tag ) || !studio )
		return Source::None;
	const int id = tf_ground_weapon::TagWeaponId( tag );
	const Row *own = tf_ground_weapon::RowFor( id );
	float dofs[3] = { 0, 0, 0 }, dang[3] = { 0, 0, 0 };
	bool hasOfs, hasAng;
	const bool dev = DevOverride( id, dofs, dang, hasOfs, hasAng );
	const Source src = tf_ground_weapon::Decide( tag, studio, own != NULL, dev );
	const AutoEntry &a = g_auto[id];
	const Row *base = own;
	if( !base && a.valid && a.model == e->model ) base = &a.row;
	if( src == Source::Auto && !base )
		return Source::None;	// not prepared yet (the first frame): drawn as the server sent it for one frame
	for( int k = 0; k < 3; k++ )
	{
		ofs[k] = base ? base->origin[k] : 0.0f;
		ang[k] = base ? base->angles[k] : 0.0f;
	}
	if( dev && hasOfs ) for( int k = 0; k < 3; k++ ) ofs[k] = dofs[k];
	if( dev && hasAng ) for( int k = 0; k < 3; k++ ) ang[k] = dang[k];
	return src;
}

#ifdef TF_DEV_TESTS
bool HasArg( const char *name )
{
	for( int i = 1; i < gEngfuncs.Cmd_Argc(); i++ )
		if( !strcmp( gEngfuncs.Cmd_Argv( i ), name )) return true;
	return false;
}

void PrintRow( int id, const float o[3], const float a[3], const char *what )
{
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( id );
	gEngfuncs.Con_Printf( "%s %s (id %d): \"ground\": { \"origin\": [%.1f, %.1f, %.1f], \"angles\": [%.1f, %.1f, %.1f] }\n", what, e ? e->code : "?", id, o[0], o[1], o[2], a[0], a[1], a[2] );
}

void SaveRow( int id, const float o[3], const float a[3] )
{
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( id );
	if( !e ) return;
	Row r;
	memset( &r, 0, sizeof( r ));
	r.weaponId = id;
	for( int k = 0; k < 3; k++ ) { r.origin[k] = o[k]; r.angles[k] = a[k]; }
	char path[260];
	if( !tf_weapon_data::SaveGroundRow( e->classname, r, path, sizeof( path )))
	{
		gEngfuncs.Con_Printf( "TFDATA could not write data/weapons/%s.json\n", e->classname );
		return;
	}
	tf_weapon_data::LoadAllGround( true, nullptr, 0 );
	gEngfuncs.Con_Printf( "TFDATA saved %s (copy it to content/tactical-force/data/weapons/ to commit)\n", path );
}

float g_auditNearest = 0.0f;	// the largest distance from attachment 0 to the nearest mesh vertex over the audited frames (a floating attachment is far from the gun)
bool TF_MuzzleAuditImpl( const char *code, float &worst, int &worstSeq, int &worstFrame, float &idle, float &ahead )
{
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( code );
	if( !e ) return false;
	char path[96];
	snprintf( path, sizeof( path ), "models/weapons/%s/v_%s.mdl", e->code, e->code );
	int idx = 0;
	model_t *mod = gEngfuncs.CL_LoadModel( path, &idx );
	studiohdr_t *hdr = ( mod && idx > 0 ) ? (studiohdr_t *)IEngineStudio.Mod_Extradata( mod ) : NULL;
	if( !hdr || hdr->numattachments <= 0 ) return false;
	static matrix3x4 wb[MAXSTUDIOBONES];
	static float own[60000 * 3];
	const mstudioattachment_t *att = (const mstudioattachment_t *)( (const byte *)hdr + hdr->attachmentindex );
	const mstudioseqdesc_t *sd = (const mstudioseqdesc_t *)( (const byte *)hdr + hdr->seqindex );
	tf_back_fit::Frame f;
	f.o = Vector( 0, 0, 0 ); f.x = Vector( 1, 0, 0 ); f.y = Vector( 0, 1, 0 ); f.z = Vector( 0, 0, 1 );
	worst = -1.0f; worstSeq = -1; worstFrame = -1; idle = -1.0f; ahead = 0.0f; g_auditNearest = 0.0f;
	for( int pass = 0; pass < 1 + hdr->numseq; pass++ )
	{
		const int seq = pass == 0 ? 0 : pass - 1;
		const bool isShoot = pass > 0 && strstr( sd[seq].label, "shoot" ) != NULL;
		if( pass > 0 && !isShoot ) continue;
		const int nf = pass == 0 ? 1 : ( sd[seq].numframes > 1 ? sd[seq].numframes : 1 );
		for( int fr = 0; fr < nf; fr++ )
		{
			const float cycle = nf > 1 ? (float)fr / (float)( nf - 1 ) : 0.0f;
			if( !g_StudioRenderer.StudioPoseSequence( mod, wb, seq, cycle )) continue;
			const int n = tf_back_fit::SkinFrame( hdr, wb, f, own, 60000, -1, nullptr, mod->poseToBone );
			if( n <= 0 ) continue;
			int best = 0;
			for( int i = 1; i < n; i++ ) if( own[i * 3] > own[best * 3] ) best = i;
			const Vector tip( own[best * 3], own[best * 3 + 1], own[best * 3 + 2] );
			const Vector a = wb[att[0].bone].VectorTransform( Vector( att[0].org[0], att[0].org[1], att[0].org[2] ));
			const float d = ( a - tip ).Length();
			float nearest = 1e9f;
			for( int i = 0; i < n; i++ ) { const Vector v( own[i * 3], own[i * 3 + 1], own[i * 3 + 2] ); const float dd = ( v - a ).Length(); if( dd < nearest ) nearest = dd; }
			if( nearest > g_auditNearest ) g_auditNearest = nearest;
			if( pass == 0 ) idle = d;
			else if( d > worst ) { worst = d; worstSeq = seq; worstFrame = fr; ahead = a.x - tip.x; }
		}
	}
	return worst >= 0.0f;
}

// tf_dev_muzzle_bones <code>: the vertex nearest to attachment 0 in the idle pose is followed through every frame of the shoot sequences; for each bone, the point fixed to that bone
// (placed on attachment 0 at idle) is compared with it: the worst distance says which bone carries the muzzle (P15ca.11: to attach attachment 0 to the right bone)
void MuzzleBonesCmd_f( void )
{
	const char *code = gEngfuncs.Cmd_Argc() > 1 ? gEngfuncs.Cmd_Argv( 1 ) : "";
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( code );
	if( !e ) return;
	char path[96];
	snprintf( path, sizeof( path ), "models/weapons/%s/v_%s.mdl", e->code, e->code );
	int idx = 0;
	model_t *mod = gEngfuncs.CL_LoadModel( path, &idx );
	studiohdr_t *hdr = ( mod && idx > 0 ) ? (studiohdr_t *)IEngineStudio.Mod_Extradata( mod ) : NULL;
	if( !hdr || hdr->numattachments <= 0 ) return;
	static matrix3x4 wb0[MAXSTUDIOBONES], wb[MAXSTUDIOBONES];
	static float own[60000 * 3];
	const mstudioattachment_t *att = (const mstudioattachment_t *)( (const byte *)hdr + hdr->attachmentindex );
	const mstudioseqdesc_t *sd = (const mstudioseqdesc_t *)( (const byte *)hdr + hdr->seqindex );
	const mstudiobone_t *bones = (const mstudiobone_t *)( (const byte *)hdr + hdr->boneindex );
	tf_back_fit::Frame f;
	f.o = Vector( 0, 0, 0 ); f.x = Vector( 1, 0, 0 ); f.y = Vector( 0, 1, 0 ); f.z = Vector( 0, 0, 1 );
	if( !g_StudioRenderer.StudioPoseSequence( mod, wb0, 0, 0.0f )) return;
	const Vector a0 = wb0[att[0].bone].VectorTransform( Vector( att[0].org[0], att[0].org[1], att[0].org[2] ));
	int n = tf_back_fit::SkinFrame( hdr, wb0, f, own, 60000, -1, nullptr, mod->poseToBone );
	int vi = 0; float bd = 1e9f;
	for( int i = 0; i < n; i++ ) { const float d = ( Vector( own[i * 3], own[i * 3 + 1], own[i * 3 + 2] ) - a0 ).Length(); if( d < bd ) { bd = d; vi = i; } }
	Vector local[MAXSTUDIOBONES]; float worst[MAXSTUDIOBONES];
	for( int b = 0; b < hdr->numbones; b++ ) { local[b] = wb0[b].Invert().VectorTransform( a0 ); worst[b] = 0.0f; }
	for( int seq = 0; seq < hdr->numseq; seq++ )
	{
		if( !strstr( sd[seq].label, "shoot" )) continue;
		const int nf = sd[seq].numframes > 1 ? sd[seq].numframes : 1;
		for( int fr = 0; fr < nf; fr++ )
		{
			if( !g_StudioRenderer.StudioPoseSequence( mod, wb, seq, nf > 1 ? (float)fr / (float)( nf - 1 ) : 0.0f )) continue;
			n = tf_back_fit::SkinFrame( hdr, wb, f, own, 60000, -1, nullptr, mod->poseToBone );
			if( vi >= n ) continue;
			const Vector m( own[vi * 3], own[vi * 3 + 1], own[vi * 3 + 2] );
			for( int b = 0; b < hdr->numbones; b++ ) { const float d = ( wb[b].VectorTransform( local[b] ) - m ).Length(); if( d > worst[b] ) worst[b] = d; }
		}
	}
	gEngfuncs.Con_Printf( "TFMUZZLEBONES %s tracked vertex %d (%.2f from attachment 0 at idle), attachment 0 bone %d local (%.2f %.2f %.2f)\n", e->code, vi, bd, att[0].bone, local[att[0].bone].x, local[att[0].bone].y, local[att[0].bone].z );
	for( int b = 0; b < hdr->numbones; b++ )
		if( worst[b] < 3.0f )
			gEngfuncs.Con_Printf( "TFMUZZLEBONES %s bone %d %s worst=%.2f local=(%.3f %.3f %.3f)\n", e->code, b, bones[b].name, worst[b], local[b].x, local[b].y, local[b].z );
}

// tf_dev_muzzle_audit <code>: the audit of one weapon, one line
void MuzzleAuditCmd_f( void )
{
	const char *code = gEngfuncs.Cmd_Argc() > 1 ? gEngfuncs.Cmd_Argv( 1 ) : "";
	float worst, idle, ahead; int ws, wf;
	if( TF_MuzzleAuditImpl( code, worst, ws, wf, idle, ahead ))
		gEngfuncs.Con_Printf( "TFMUZZLEAUDIT %s idle=%.1f worst=%.1f seq=%d frame=%d ahead=%.1f nearestvertex=%.1f\n", code, idle, worst, ws, wf, ahead, g_auditNearest );
	else
		gEngfuncs.Con_Printf( "TFMUZZLEAUDIT %s not installed or no shoot sequence\n", code );
}

// tf_dev_muzzle_dump <code>: the attachments of the weapon v_ model posed in sequence 0 frame 0 (name, bone, model space position) and the farthest mesh vertices along +x, to compare
// attachment 0 with the barrel tip (P13t)
void MuzzleDumpCmd_f( void )
{
	const char *code = gEngfuncs.Cmd_Argc() > 1 ? gEngfuncs.Cmd_Argv( 1 ) : "";
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( code );
	if( !e ) { gEngfuncs.Con_Printf( "tf_dev_muzzle_dump <code>: unknown weapon\n" ); return; }
	char path[96];
	snprintf( path, sizeof( path ), "models/weapons/%s/v_%s.mdl", e->code, e->code );
	int idx = 0;
	model_t *mod = gEngfuncs.CL_LoadModel( path, &idx );
	studiohdr_t *hdr = ( mod && idx > 0 ) ? (studiohdr_t *)IEngineStudio.Mod_Extradata( mod ) : NULL;
	static matrix3x4 wb[MAXSTUDIOBONES];
	static float own[60000 * 3];
	if( !hdr || !g_StudioRenderer.StudioPoseSequence0( mod, wb )) { gEngfuncs.Con_Printf( "tf_dev_muzzle_dump: %s not loaded\n", path ); return; }
	const mstudioattachment_t *att = (const mstudioattachment_t *)( (const byte *)hdr + hdr->attachmentindex );
	for( int i = 0; i < hdr->numattachments; i++ )
	{
		const Vector p = wb[att[i].bone].VectorTransform( Vector( att[i].org[0], att[i].org[1], att[i].org[2] ));
		gEngfuncs.Con_Printf( "TFMUZZLEDUMP %s attachment %d name=%s bone=%d pos=(%.1f %.1f %.1f)\n", e->code, i, att[i].name, att[i].bone, p.x, p.y, p.z );
	}
	tf_back_fit::Frame f;
	f.o = Vector( 0, 0, 0 ); f.x = Vector( 1, 0, 0 ); f.y = Vector( 0, 1, 0 ); f.z = Vector( 0, 0, 1 );
	const int n = tf_back_fit::SkinFrame( hdr, wb, f, own, 60000, -1, nullptr, mod->poseToBone );
	float maxX = -1e9f, minX = 1e9f, maxY = -1e9f, minY = 1e9f, maxZ = -1e9f, minZ = 1e9f;
	for( int i = 0; i < n; i++ )
	{
		maxX = fmaxf( maxX, own[i * 3] ); minX = fminf( minX, own[i * 3] );
		maxY = fmaxf( maxY, own[i * 3 + 1] ); minY = fminf( minY, own[i * 3 + 1] );
		maxZ = fmaxf( maxZ, own[i * 3 + 2] ); minZ = fminf( minZ, own[i * 3 + 2] );
	}
	gEngfuncs.Con_Printf( "TFMUZZLEDUMP %s mesh (%d verts) x %.1f..%.1f y %.1f..%.1f z %.1f..%.1f\n", e->code, n, minX, maxX, minY, maxY, minZ, maxZ );
}

// tf_dev_groundweapon_start <code> [save]: the automatic row of the weapon (a starting point for the hand tuning)
void StartCmd_f( void )
{
	const char *code = gEngfuncs.Cmd_Argc() > 1 ? gEngfuncs.Cmd_Argv( 1 ) : "";
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( code );
	if( !e || e->weaponId < 1 || e->weaponId > tf_ground_weapon::kMaxId )
	{
		gEngfuncs.Con_Printf( "tf_dev_groundweapon_start <code> [save]: unknown weapon '%s'\n", code );
		return;
	}
	int idx = 0;
	model_t *mod = e->playerModel ? gEngfuncs.CL_LoadModel( e->playerModel, &idx ) : NULL;
	Row r;
	if( !mod || idx <= 0 || !ComputeAuto( mod, e->weaponId, r ))
	{
		gEngfuncs.Con_Printf( "tf_dev_groundweapon_start: %s is not in the server's precache list (run it in a map where the weapon was precached)\n", e->playerModel ? e->playerModel : "?" );
		return;
	}
	PrintRow( e->weaponId, r.origin, r.angles, "tf_dev_groundweapon_start: STARTING row" );
	if( HasArg( "save" )) SaveRow( e->weaponId, r.origin, r.angles );
}

// tf_dev_groundweapon_print [save]: the effective row of the weapon in tf_dev_groundweapon_id (table row with the dev override)
void PrintCmd_f( void )
{
	const int id = g_pDevId ? (int)g_pDevId->value : 0;
	if( id < 1 || id > tf_ground_weapon::kMaxId )
	{
		gEngfuncs.Con_Printf( "tf_dev_groundweapon_print: set tf_dev_groundweapon_id to a weapon id first\n" );
		return;
	}
	float o[3] = { 0, 0, 0 }, a[3] = { 0, 0, 0 };
	const Row *own = tf_ground_weapon::RowFor( id );
	if( own ) for( int k = 0; k < 3; k++ ) { o[k] = own->origin[k]; a[k] = own->angles[k]; }
	float dofs[3], dang[3];
	bool hasOfs, hasAng;
	if( DevOverride( id, dofs, dang, hasOfs, hasAng ))
	{
		if( hasOfs ) for( int k = 0; k < 3; k++ ) o[k] = dofs[k];
		if( hasAng ) for( int k = 0; k < 3; k++ ) a[k] = dang[k];
	}
	PrintRow( id, o, a, "tf_dev_groundweapon_print:" );
	if( HasArg( "save" )) SaveRow( id, o, a );
}
#endif
}

#ifdef TF_DEV_TESTS
bool TF_MuzzleAudit( const char *code, float &worst, int &worstSeq, int &worstFrame, float &idle, float &ahead )
{
	return TF_MuzzleAuditImpl( code, worst, worstSeq, worstFrame, idle, ahead );
}
#endif

void TF_GroundWeapon_Init( void )
{
#ifdef TF_DEV_TESTS
	g_pDebug = gEngfuncs.pfnRegisterVariable( "tf_groundweapon_debug", "0", FCVAR_CLIENTDLL );	// 1 = one TFGROUND draw line per change of a floor item's source
	g_pDevId = gEngfuncs.pfnRegisterVariable( "tf_dev_groundweapon_id", "0", FCVAR_CLIENTDLL );
	g_pDevOfs = gEngfuncs.pfnRegisterVariable( "tf_dev_groundweapon_ofs", "", FCVAR_CLIENTDLL );
	g_pDevAng = gEngfuncs.pfnRegisterVariable( "tf_dev_groundweapon_ang", "", FCVAR_CLIENTDLL );
	gEngfuncs.pfnAddCommand( "tf_dev_groundweapon_start", StartCmd_f );
	gEngfuncs.pfnAddCommand( "tf_dev_muzzle_dump", MuzzleDumpCmd_f );
	gEngfuncs.pfnAddCommand( "tf_dev_muzzle_audit", MuzzleAuditCmd_f );
	gEngfuncs.pfnAddCommand( "tf_dev_muzzle_bones", MuzzleBonesCmd_f );
	gEngfuncs.pfnAddCommand( "tf_dev_groundweapon_print", PrintCmd_f );
#endif
}

void TF_GroundWeapon_VidInit( void )
{
	memset( g_auto, 0, sizeof( g_auto ));
	g_warnedId.Reset();
	for( int i = 0; i < 8192; i++ ) g_lastSource[i] = -1;
}

void TF_GroundWeapon_Prepare( cl_entity_t *e )
{
	if( !e || e->player || !tf_ground_weapon::IsTag( e->curstate.iuser2 ))
		return;
	if( !e->model || e->model->type != mod_studio )
		return;
	const int id = tf_ground_weapon::TagWeaponId( e->curstate.iuser2 );
	if( tf_ground_weapon::HasOwnRow( id ))
		return;
	AutoEntry &a = g_auto[id];
	if( a.valid && a.model == e->model )
		return;
	a.model = e->model;
	a.valid = ComputeAuto( e->model, id, a.row );
	const tf_weapon_registry::WeaponEntry *w = tf_weapon_registry::FindById( id );
	if( g_warnedId.First( id ))
		gEngfuncs.Con_DPrintf( "Warning: TFGROUND %s has no ground row (data/weapons/%s.json); it lies on the ground with the automatic row\n", w ? w->code : "?", w ? w->classname : "?" );
	if( a.valid )
		gEngfuncs.Con_DPrintf( "TFGROUND auto id=%d model=%s row=(%.1f %.1f %.1f) (%.1f %.1f %.1f)\n", id, e->model->name, a.row.origin[0], a.row.origin[1], a.row.origin[2], a.row.angles[0], a.row.angles[1], a.row.angles[2] );
}

bool TF_GroundWeapon_GetPlacement( cl_entity_t *e, float origin[3], float angles[3] )
{
	if( !e ) return false;
	const Source src = Effective( e, origin, angles );
	if( g_pDebug && g_pDebug->value != 0.0f && e->index > 0 && e->index < 8192 && g_lastSource[e->index] != (int)src )
	{
		g_lastSource[e->index] = (int)src;
		gEngfuncs.Con_DPrintf( "TFGROUND draw ent=%d id=%d source=%s model=%s\n", e->index, tf_ground_weapon::TagWeaponId( e->curstate.iuser2 ), tf_ground_weapon::SourceName( src ), e->model ? e->model->name : "?" );
	}
	return src != Source::None;
}
