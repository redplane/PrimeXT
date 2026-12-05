/*
hud_aim_distance.cpp - Tactical Force P15ad: the dev aim-distance tool (test build only)
tf_dev_aimdist 1 (eye -> hit) / 2 (barrel -> hit) draws, every frame, a line from the gun barrel (or the hand, for a grenade or the C4) to the point under the
crosshair and writes "<xxx> Unit - <yyyy> meter" right under the crosshair. tf_dev_aimdist_toggle and tf_dev_aimdist_print are the commands. Client only.
The whole body is compiled only when TF_DEV_TESTS is defined: the real game has no cvar, no command and no code here.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include <memory.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <optional>
#include "hud.h"
#include "utils.h"
#include "const.h"
#include "event_api.h"
#include "pm_defs.h"
#include "pmtrace.h"
#include "gl_local.h"
#include "gl_studio.h"
#include "visualizer/debug_visualizer.h"
#include "weapon_predicting_context.h"
#include "weapons/tf_aim_distance.h"
#include "weapons/tf_weapon_registry.h"

extern void TF_AimDistance_RegisterSelfTest( void );

namespace
{
cvar_t *g_pAimDist = nullptr;
tf_aim_distance::Mode g_lastMode = tf_aim_distance::Mode::Off;
bool g_printRequested = false;

struct AimState
{
	bool show = false;		// the readout is drawn this frame
	bool hit = false;
	float units = 0.0f;		// the shown distance (eye or barrel, by the mode)
};
AimState g_aim;

bool IsSky( const char *texture ) { return texture && !_strnicmp( texture, "sky", 3 ); }

void Cmd_Toggle( void )
{
	const tf_aim_distance::Mode m = tf_aim_distance::ModeFromCvar( g_pAimDist ? g_pAimDist->value : 0.0f );
	gEngfuncs.Cvar_SetValue( "tf_dev_aimdist", m == tf_aim_distance::Mode::Off ? 1.0f : 0.0f );	// 0 <-> 1; from 2 it goes to 0
}

void Cmd_Print( void ) { g_printRequested = true; }	// answered by the next frame
}

// called once per frame from HUD_CreateEntities (before the scene is drawn): the trace, the line, the numbers for the readout
void TF_AimDistance_Frame( void )
{
	using namespace tf_aim_distance;
	g_aim.show = false;
	const Mode mode = ModeFromCvar( g_pAimDist ? g_pAimDist->value : 0.0f );
	if( mode != g_lastMode )
	{
		if( mode == Mode::Off )
			gEngfuncs.Con_DPrintf( "TFAIMDIST off\n" );
		else
			gEngfuncs.Con_DPrintf( "TFAIMDIST on mode=%d\n", (int)mode );
		g_lastMode = mode;
	}
	const bool print = g_printRequested;
	g_printRequested = false;
	if( mode == Mode::Off && !print )
		return;
	if( gHUD.m_iCameraMode != 0 || gHUD.m_iObserverMode != 0 || gHUD.m_Health.m_iHealth <= 0 )
	{
		if( print )
			gEngfuncs.Con_Printf( "TFAIMDIST unavailable (third person, spectator or dead)\n" );
		return;
	}

	const Vector eye = GetVieworg(), fwd = GetVForward(), right = GetVRight(), up = GetVUp();
	const Vector traceEnd = eye + fwd * kTraceLength;

	// the trace the fire events use: ignores the local player, hits the world, brush entities and the hitboxes of players and NPCs
	cl_entity_t *lp = gEngfuncs.GetLocalPlayer();
	pmtrace_t tr;
	memset( &tr, 0, sizeof( tr ));
	gEngfuncs.pEventAPI->EV_SetUpPlayerPrediction( false, true );
	gEngfuncs.pEventAPI->EV_PushPMStates();
	gEngfuncs.pEventAPI->EV_SetSolidPlayers( lp ? lp->index - 1 : -1 );
	gEngfuncs.pEventAPI->EV_SetTraceHull( 2 );	// a point
	gEngfuncs.pEventAPI->EV_PlayerTrace( const_cast<float *>( &eye.x ), const_cast<float *>( &traceEnd.x ), PM_STUDIO_BOX, -1, &tr );
	const bool reached = tr.fraction < 1.0f;
	const char *texture = reached ? gEngfuncs.pEventAPI->EV_TraceTexture( tr.ent, const_cast<float *>( &eye.x ), const_cast<float *>( &traceEnd.x )) : nullptr;
	const char *kind = "none";
	if( reached )
	{
		if( IsSky( texture ))
			kind = "sky";
		else if( tr.ent <= 0 )
			kind = "world";
		else
		{
			physent_t *pe = gEngfuncs.pEventAPI->EV_GetPhysent( tr.ent );
			kind = pe && pe->player ? "player" : "entity";
		}
	}
	gEngfuncs.pEventAPI->EV_PopPMStates();
	const bool hit = reached && strcmp( kind, "sky" ) != 0;
	const Vector end = reached ? Vector( tr.endpos ) : traceEnd;

	// the barrel, or the hand for a grenade / the C4 / no weapon / a stale capture
	LocalAccuracySample s;
	const bool haveWeapon = GetLocalAccuracySample( s ) && s.valid && tf_weapon_registry::FindById( s.weaponId ) != nullptr;
	const tf_weapon_registry::WeaponEntry *we = haveWeapon ? tf_weapon_registry::FindById( s.weaponId ) : nullptr;
	Vector rel;
	int age = -1;
	bool capture = R_StudioGetViewModelTipRel( rel, age ) && age >= 0;	// the drawn barrel tip (P13t), else the attachment 0 muzzle (P11e)
	if( !capture || age > kMaxMuzzleAgeFrames )
		capture = R_StudioGetViewModelMuzzleRel( rel, age ) && age >= 0;
	const Source src = SourceFor( we ? we->weaponClass : tf_weapon_registry::WeaponClass::Pistol, haveWeapon, capture, age );
	Vector start;
	if( src == Source::Muzzle )
		start = eye + fwd * rel.x + right * rel.y + up * rel.z;
	else
	{
		const V3 h = HandPoint( { eye.x, eye.y, eye.z }, { fwd.x, fwd.y, fwd.z }, { right.x, right.y, right.z }, { up.x, up.y, up.z } );
		start = Vector( h.x, h.y, h.z );
	}

	const float eyeUnits = ( end - eye ).Length(), barrelUnits = ( end - start ).Length();
	if( print )
		gEngfuncs.Con_Printf( "TFAIMDIST eye=%.1f u (%.2f m) barrel=%.1f u (%.2f m) src=%s hit=%s w=%s\n", eyeUnits, UnitsToMeters( eyeUnits ), barrelUnits, UnitsToMeters( barrelUnits ),
			SourceName( src ), kind, we ? we->code : "-" );
	if( mode == Mode::Off )
		return;

	const Vector color = hit ? Vector( 0.0f, 1.0f, 0.0f ) : Vector( 0.5f, 0.5f, 0.5f );
	CDebugVisualizer::GetInstance().DrawVector( start, end - start, color, std::nullopt, false, 2.0f );	// one frame, always visible
	if( hit )
		CDebugVisualizer::GetInstance().DrawSphere( end, 1.5f, color, std::nullopt, false, 1.0f );
	g_aim.show = true;
	g_aim.hit = hit;
	g_aim.units = mode == Mode::Barrel ? barrelUnits : eyeUnits;
}

int CHudAimDistance::Init( void )
{
	g_pAimDist = CVAR_REGISTER( "tf_dev_aimdist", "0", FCVAR_CLIENTDLL );	// 0 off (every game starts off), 1 eye distance, 2 barrel distance
	gEngfuncs.pfnAddCommand( "tf_dev_aimdist_toggle", Cmd_Toggle );
	gEngfuncs.pfnAddCommand( "tf_dev_aimdist_print", Cmd_Print );
	TF_AimDistance_RegisterSelfTest();
	m_iFlags |= HUD_ACTIVE;
	gHUD.AddHudElem( this );
	return 1;
}

int CHudAimDistance::VidInit( void )
{
	return 1;
}

int CHudAimDistance::Draw( float flTime )
{
	if( !g_aim.show )
		return 1;
	char text[64];
	tf_aim_distance::FormatReadout( text, sizeof( text ), g_aim.hit, g_aim.units );
	int width = 0;
	for( const byte *c = (const byte *)text; *c; c++ )
		width += gHUD.m_scrinfo.charWidths[*c];
	const int x = ScreenWidth / 2 - width / 2;
	const int y = ScreenHeight / 2 + tf_aim_distance::TextTopOffset( gHUD.m_Crosshair.LastOuterExtentPx());
	gHUD.DrawHudString( x + 1, y + 1, ScreenWidth + 1, text, 0, 0, 0 );	// a dark shadow keeps it readable on any floor
	if( g_aim.hit )
		gHUD.DrawHudString( x, y, ScreenWidth, text, 255, 255, 255 );
	else
		gHUD.DrawHudString( x, y, ScreenWidth, text, 160, 160, 160 );
	return 1;
}

#endif	// TF_DEV_TESTS
