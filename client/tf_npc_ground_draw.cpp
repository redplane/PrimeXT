/*
tf_npc_ground_draw.cpp - Tactical Force P14n: draw-only NPC grounding and contact shadow (see tf_npc_ground_draw.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "hud.h"
#include "utils.h"
#include "entity_types.h"
#include "com_model.h"
#include "const.h"
#include "entity_state.h"
#include "cl_entity.h"
#include "pm_defs.h"
#include "event_api.h"
#include "triangleapi.h"
#include "tf_build.h"
#include "npc/tf_npc_ground_draw.h"
#include "tf_npc_ground_draw.h"
#include "gl_local.h"
#include "gl_studio.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>

namespace
{
constexpr int kMaxNpc = 128;
constexpr float kShadowRadius = 17.0f;
constexpr float kShadowAlpha = 0.5f;
constexpr int kShadowSegments = 20;

struct Slot
{
	bool used;
	int index;
	float lastTime;		// client time of the last Apply
	float lastZ;		// the z the engine gave us (before our offset)
	float written;		// the z we wrote
	float offset;		// the applied offset (<= 0)
	float zSpeed;
	// the floor under the centre, for the shadow
	bool onFloor;
	float floorPoint[3];
	float floorNormal[3];
};
Slot g_slots[kMaxNpc];

cvar_t *g_pSnap = nullptr;		// test build only: tf_npc_ground_snap
cvar_t *g_pShadow = nullptr;		// test build only: tf_npc_contact_shadow
cvar_t *g_pDebug = nullptr;		// test build only: tf_npc_ground_debug
cvar_t *g_pGaitRoot = nullptr;		// test build only: tf_npc_gait_root

bool SnapOn( void ) { return !g_pSnap || g_pSnap->value != 0.0f; }
bool ShadowOn( void ) { return !g_pShadow || g_pShadow->value != 0.0f; }

Slot *FindSlot( int index, float now )
{
	Slot *freeSlot = nullptr;
	for( int i = 0; i < kMaxNpc; i++ )
	{
		Slot &s = g_slots[i];
		if( s.used && s.index == index ) return &s;
		if(( !s.used || now - s.lastTime > 2.0f || s.lastTime > now + 1.0f ) && !freeSlot ) freeSlot = &s;
	}
	if( !freeSlot ) return nullptr;
	memset( freeSlot, 0, sizeof( Slot ));
	freeSlot->used = true;
	freeSlot->index = index;
	freeSlot->lastTime = -1000.0f;
	return freeSlot;
}
}

void TF_NpcGround_Init( void )
{
#ifdef TF_DEV_TESTS
	g_pSnap = gEngfuncs.pfnRegisterVariable( "tf_npc_ground_snap", "1", FCVAR_CLIENTDLL );		// 0 = draw at the server origin (before / after screenshots)
	g_pShadow = gEngfuncs.pfnRegisterVariable( "tf_npc_contact_shadow", "1", FCVAR_CLIENTDLL );
	g_pDebug = gEngfuncs.pfnRegisterVariable( "tf_npc_ground_debug", "0", FCVAR_CLIENTDLL );	// 1 = TFNPCDRAW lines
	g_pGaitRoot = gEngfuncs.pfnRegisterVariable( "tf_npc_gait_root", "", FCVAR_CLIENTDLL );	// empty = the constant; 0..1 = the root weight of the legs layer
#endif
}

float TF_NpcGaitRootWeight( void )
{
	if( tf_build::kTestBuild && g_pGaitRoot && g_pGaitRoot->string && *g_pGaitRoot->string )
	{
		const float v = (float)atof( g_pGaitRoot->string );
		return v < 0.0f ? 0.0f : ( v > 1.0f ? 1.0f : v );
	}
	return tf_npc_ground::kGaitRootWeight;
}

void TF_NpcGroundDraw_Apply( int type, struct cl_entity_s *ent, const char *modelname )
{
	if( !ent || type != ET_NORMAL || !tf_npc_ground::IsNpcModel( modelname ) || !ent->model || ent->index <= 0 )
		return;

	const float now = gEngfuncs.GetClientTime();
	Slot *s = FindSlot( ent->index, now );
	if( !s ) return;

	// the engine rewrites origin every frame; if it did not (our own value is still there), take our offset back out
	float z = ent->origin[2];
	if( fabsf( z - s->written ) < 0.001f && s->offset != 0.0f ) z -= s->offset;

	float dt = now - s->lastTime;
	if( dt <= 0.0f || dt > 0.5f )
		dt = 0.0f;
	if( dt > 0.0f )
		s->zSpeed = ( z - s->lastZ ) / dt;
	else
		s->zSpeed = 0.0f;
	s->lastZ = z;
	s->lastTime = now;

	// the floor straight below the feet (world only; hull 2 = a point). P14r: the feet are origin.z + mins.z (0 for the Black Ops, whose origin is its feet;
	// -36 standing / -18 crouched for a player-model NPC, whose origin is the hull centre)
	const float feetOff = ent->curstate.mins[2] < 0.0f ? ent->curstate.mins[2] : 0.0f;
	pmtrace_t tr;
	float start[3] = { ent->origin[0], ent->origin[1], z + feetOff + 2.0f };
	float end[3] = { ent->origin[0], ent->origin[1], z + feetOff - 20.0f };
	gEngfuncs.pEventAPI->EV_SetTraceHull( 2 );
	gEngfuncs.pEventAPI->EV_PlayerTrace( start, end, PM_WORLD_ONLY, -1, &tr );
	float gap = 0.0f;
	s->onFloor = false;
	if( tr.fraction < 1.0f && !tr.startsolid && !tr.allsolid )
	{
		gap = start[2] - tr.endpos[2] - 2.0f;
		s->onFloor = true;
		VectorCopy( tr.endpos, s->floorPoint );
		VectorCopy( tr.plane.normal, s->floorNormal );
	}

	const float target = ( SnapOn() && s->onFloor ) ? tf_npc_ground::TargetOffset( gap, s->zSpeed ) : 0.0f;
	s->offset = tf_npc_ground::StepOffset( s->offset, target, dt > 0.0f ? dt : 0.016f );
	ent->origin[2] = z + s->offset;
	s->written = ent->origin[2];

	if( tf_build::DebugLevel( g_pDebug ) >= 1 )
	{
		static float nextLog = 0.0f;
		if( now >= nextLog )
		{
			nextLog = now + 0.25f;
			gEngfuncs.Con_Printf( "TFNPCDRAW idx=%d gap=%.1f offset=%.1f target=%.1f zspeed=%.0f gait=%d\n", ent->index, gap, s->offset, target, s->zSpeed, ent->curstate.gaitsequence );
		}
	}
	if( tf_build::DebugLevel( g_pDebug ) >= 2 )
	{
		// P14o: the drawn body against the floor under it: the renderer's world bounds of this model instance (previous frame) after the snap, and a
		// client trace-down under the body centre and under each corner of the bounds. clear = bounds min z - floor z (0 = touching).
		static float nextLog2 = 0.0f;
		if( now >= nextLog2 )
		{
			nextLog2 = now + 0.5f;
			Vector b[2];
			if( R_StudioGetBounds( ent, b ))
			{
				auto floorAt = []( float x, float y, float z ) -> float
				{
					pmtrace_t t;
					float a[3] = { x, y, z + 24.0f }, e[3] = { x, y, z - 200.0f };
					gEngfuncs.pEventAPI->EV_SetTraceHull( 2 );
					gEngfuncs.pEventAPI->EV_PlayerTrace( a, e, PM_WORLD_ONLY, -1, &t );
					return ( t.fraction < 1.0f && !t.startsolid ) ? t.endpos[2] : -99999.0f;
				};
				const float cx = ( b[0].x + b[1].x ) * 0.5f, cy = ( b[0].y + b[1].y ) * 0.5f;
				const float fc = floorAt( cx, cy, b[0].z );
				float worst = 99999.0f;
				const float xs[2] = { b[0].x, b[1].x }, ys[2] = { b[0].y, b[1].y };
				for( int i = 0; i < 2; i++ )
					for( int j = 0; j < 2; j++ )
					{
						const float f = floorAt( xs[i], ys[j], b[0].z );
						if( f > -99000.0f && b[0].z - f < worst ) worst = b[0].z - f;
					}
				gEngfuncs.Con_Printf( "TFNPCDRAW state idx=%d seq=%d frame=%.1f framerate=%.2f animtime=%.2f gait=%d fuser1=%.1f effects=%d renderfx=%d\n", ent->index, ent->curstate.sequence, ent->curstate.frame, ent->curstate.framerate, ent->curstate.animtime, ent->curstate.gaitsequence, ent->curstate.fuser1, ent->curstate.effects, ent->curstate.renderfx );
				gEngfuncs.Con_Printf( "TFNPCDRAW corpse idx=%d seq=%d originz=%.1f snap=%.1f boundsminz=%.1f boundsmaxz=%.1f size=%.0fx%.0f floorC=%.1f clearC=%.1f clearMinCorner=%.1f\n", ent->index, ent->curstate.sequence,
					ent->origin[2], s->offset, b[0].z, b[1].z, b[1].x - b[0].x, b[1].y - b[0].y, fc, b[0].z - fc, worst );
			}
		}
	}
}

void TF_NpcContactShadow_Draw( void )
{
	if( !ShadowOn()) return;
	const float now = gEngfuncs.GetClientTime();

	gEngfuncs.pTriAPI->RenderMode( kRenderTransColor );
	gEngfuncs.pTriAPI->CullFace( TRI_NONE );

	for( int i = 0; i < kMaxNpc; i++ )
	{
		const Slot &s = g_slots[i];
		if( !s.used || !s.onFloor || fabsf( now - s.lastTime ) > 0.05f ) continue;
		if( !tf_npc_ground::ShadowFloorOk( s.floorNormal[2] )) continue;

		// an orthonormal basis in the floor plane
		const float *n = s.floorNormal;
		float ax = 1.0f, ay = 0.0f, az = 0.0f;
		if( fabsf( n[0] ) > 0.9f ) { ax = 0.0f; ay = 1.0f; }
		float u[3] = { ay * n[2] - az * n[1], az * n[0] - ax * n[2], ax * n[1] - ay * n[0] };
		const float ul = sqrtf( u[0] * u[0] + u[1] * u[1] + u[2] * u[2] );
		if( ul < 0.001f ) continue;
		for( int k = 0; k < 3; k++ ) u[k] /= ul;
		const float v[3] = { n[1] * u[2] - n[2] * u[1], n[2] * u[0] - n[0] * u[2], n[0] * u[1] - n[1] * u[0] };
		const float cx = s.floorPoint[0] + n[0] * 0.6f, cy = s.floorPoint[1] + n[1] * 0.6f, cz = s.floorPoint[2] + n[2] * 0.6f;

		gEngfuncs.pTriAPI->Begin( TRI_TRIANGLE_FAN );
		gEngfuncs.pTriAPI->Color4f( 0.0f, 0.0f, 0.0f, kShadowAlpha );
		gEngfuncs.pTriAPI->Vertex3f( cx, cy, cz );
		for( int k = 0; k <= kShadowSegments; k++ )
		{
			const float a = 2.0f * 3.14159265f * k / kShadowSegments;
			const float ca = cosf( a ) * kShadowRadius, sa = sinf( a ) * kShadowRadius;
			gEngfuncs.pTriAPI->Color4f( 0.0f, 0.0f, 0.0f, 0.0f );
			gEngfuncs.pTriAPI->Vertex3f( cx + u[0] * ca + v[0] * sa, cy + u[1] * ca + v[1] * sa, cz + u[2] * ca + v[2] * sa );
		}
		gEngfuncs.pTriAPI->End();
	}
	gEngfuncs.pTriAPI->CullFace( TRI_FRONT );
	gEngfuncs.pTriAPI->RenderMode( kRenderNormal );
}
