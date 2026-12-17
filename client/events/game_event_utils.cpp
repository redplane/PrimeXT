/*
game_event_utils.cpp - events-related code that used among several events
Copyright (C) 2024 SNMetamorph

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

#include "game_event_utils.h"
#include "hud.h"
#include "utils.h"
#include "r_efx.h"
#include "event_api.h"
#include "event_args.h"
#include "pm_defs.h"
#include "tracer_math.h"
#include <stdlib.h>
#include <math.h>
#include <stdlib.h>
#include <math.h>
#include "render/gl_studio.h"

void GameEventUtils::EjectBrass(const Vector &origin, const Vector &angles, const Vector &velocity, int modelIndex, int soundType)
{
	gEngfuncs.pEfxAPI->R_TempModel( 
		const_cast<float*>(&origin[0]), 
		const_cast<float*>(&velocity[0]), 
		const_cast<float*>(&angles[0]), 
		2.5, modelIndex, soundType);
}

void TF_RemoteMuzzleFlash( int entIndex, bool isLocal, const Vector &eye, const Vector &forward, const Vector &right, const Vector &up );	// entity.cpp (P13q)

void GameEventUtils::FireBullet(int entIndex, bool isLocal, const matrix3x3 &camera, const Vector &origin, const Vector &direction, int tracerFreq)
{
	// P13q: the muzzle flash of a shooter this client does not draw (hidden or shadow-only); a drawn shooter has his own studio event flash
	TF_RemoteMuzzleFlash( entIndex, isLocal, origin, camera.GetForward(), -camera.GetRight(), camera.GetUp());
	pmtrace_t tr;
	Vector endPos = origin + direction * 8196.f;

	gEngfuncs.pEventAPI->EV_SetUpPlayerPrediction(false, true);
	gEngfuncs.pEventAPI->EV_PushPMStates();
	gEngfuncs.pEventAPI->EV_SetSolidPlayers(entIndex - 1);
	gEngfuncs.pEventAPI->EV_SetTraceHull(2); // 2 is a point hull
	gEngfuncs.pEventAPI->EV_PlayerTrace(const_cast<float*>(&origin.x), endPos, PM_NORMAL, -1, &tr);
	CreateTracer(entIndex, isLocal, camera, origin, tr.endpos, tracerFreq);
	gEngfuncs.pEventAPI->EV_PopPMStates();
}

static cvar_t *g_pTracerOffset, *g_pTracerLength, *g_pTracerSpeed, *g_pTracerDebug;

// a non-numeric cvar string reads as NaN, so SanitizeTracerParams falls back to the default
static float TracerCvarValue( const cvar_t *cv, float fallback )
{
	if( !cv )
		return fallback;
	char *end = NULL;
	const double v = strtod( cv->string, &end );
	if( end == cv->string )
		return (float)nan( "" );
	while( *end == ' ' || *end == '\t' )
		end++;
	return *end ? (float)nan( "" ) : (float)v;
}

void GameEventUtils::RegisterTracerCvars()
{
	// client-only visuals: the server and the prediction are not involved. The defaults are the named constants.
	char def[32];
	Q_snprintf( def, sizeof( def ), "%g", tf_tracer::kTracerStartOffset );
	g_pTracerOffset = gEngfuncs.pfnRegisterVariable( "tf_tracer_offset", def, FCVAR_CLIENTDLL | FCVAR_ARCHIVE );
	Q_snprintf( def, sizeof( def ), "%g", tf_tracer::kTracerLength );
	g_pTracerLength = gEngfuncs.pfnRegisterVariable( "tf_tracer_length", def, FCVAR_CLIENTDLL | FCVAR_ARCHIVE );
	Q_snprintf( def, sizeof( def ), "%g", tf_tracer::kTracerSpeed );
	g_pTracerSpeed = gEngfuncs.pfnRegisterVariable( "tf_tracer_speed", def, FCVAR_CLIENTDLL | FCVAR_ARCHIVE );
#ifdef TF_DEV_TESTS
	g_pTracerDebug = gEngfuncs.pfnRegisterVariable( "tf_tracer_debug", "0", FCVAR_CLIENTDLL );	// P14e: test build only (null pointer reads 0)
#endif
}

void GameEventUtils::CreateTracer(int entIndex, bool isLocal, const matrix3x3 &camera, const Vector &eye, const Vector &end, int frequency)
{
	// the counter is per shooter, so another player's shots never shift yours
	static int32_t count[65];
	const int slot = ( entIndex >= 0 && entIndex <= 64 ) ? entIndex : 0;
	if( frequency < 1 )
		frequency = 1;
	const bool allowed = ( count[slot]++ % frequency ) == 0;
	if( !allowed )
		return;

	const Vector forward = camera.GetForward(), right = camera.GetRight(), up = camera.GetUp();
	const bool thirdPerson = gHUD.m_iCameraMode != 0;

	// where is the muzzle the player sees?
	Vector viewRel = g_vecZero, weaponPos = g_vecZero;
	int vmAge = -1, wmAge = -1;
	if( isLocal )
		R_StudioGetViewModelMuzzleRel( viewRel, vmAge );
	cl_entity_t *shooter = gEngfuncs.GetEntityByIndex( entIndex );
	if( shooter )
		R_StudioGetWeaponMuzzle( shooter, weaponPos, wmAge );

	const tf_tracer::MuzzleSource source = tf_tracer::ChooseMuzzleSource( isLocal, thirdPerson, vmAge, wmAge );
	Vector muzzle;
	const char *sourceName;
	switch( source )
	{
	case tf_tracer::MuzzleSource::ViewModel:
		// rebuilt from the current eye and axes: the barrel stays where it is drawn during view motion
		muzzle = tf_tracer::FromViewRelative( viewRel, eye, forward, right, up );
		sourceName = "viewmodel";
		break;
	case tf_tracer::MuzzleSource::WeaponModel:
		muzzle = weaponPos;
		sourceName = "weaponmodel";
		break;
	default:
	{
		// TF (P11g): the fallback is on the true right of the shooter, for every shooter (the mirrored CS view model is on the right).
		// matrix3x3::GetRight() is the Quake +Y axis, which is the player's LEFT, so it is negated here.
		muzzle = tf_tracer::EyeFallbackMuzzle( eye, forward, -right, up, false );
		sourceName = "eye";
		break;
	}
	}

	const tf_tracer::TracerParams params = tf_tracer::SanitizeTracerParams(
		TracerCvarValue( g_pTracerOffset, tf_tracer::kTracerStartOffset ),
		TracerCvarValue( g_pTracerLength, tf_tracer::kTracerLength ),
		TracerCvarValue( g_pTracerSpeed, tf_tracer::kTracerSpeed ));
	const tf_tracer::TracerSpec spec = tf_tracer::ComputeTracer( muzzle, end, params );

	if( g_pTracerDebug && g_pTracerDebug->value != 0.0f )
	{
		if( spec.draw )
			gEngfuncs.Con_DPrintf( "TFTRACER %s shooter=%d eye=(%.1f %.1f %.1f) muzzle=(%.1f %.1f %.1f) start=(%.1f %.1f %.1f) impact=(%.1f %.1f %.1f) offset=%.1f life=%.4f length=%.1f factor=%.4f vmAge=%d wmAge=%d\n",
				sourceName, entIndex, eye.x, eye.y, eye.z, muzzle.x, muzzle.y, muzzle.z, spec.start.x, spec.start.y, spec.start.z, end.x, end.y, end.z,
				params.startOffset, spec.life, params.length, spec.lengthFactor, vmAge, wmAge );
		else
			gEngfuncs.Con_DPrintf( "TFTRACER %s shooter=%d no tracer (impact closer than offset + %g)\n", sourceName, entIndex, tf_tracer::kMinTravel );
	}

	if( !spec.draw )
		return;

	gEngfuncs.pEfxAPI->R_UserTracerParticle( const_cast<float*>( &spec.start.x ), const_cast<float*>( &spec.vel.x ), spec.life,
		4 /* TRACER_COLORINDEX_DEFAULT: the colour of the tracer cvars */, spec.lengthFactor, 0, NULL );
}

void GameEventUtils::SpawnMuzzleflash()
{
	cl_entity_t *ent = gEngfuncs.GetViewModel();
	if (ent) {
		ent->curstate.effects |= EF_MUZZLEFLASH;
	}
}
