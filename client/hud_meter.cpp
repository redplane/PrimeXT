/*
hud_meter.cpp - Tactical Force P15ae: the client side of weapon_meter (test build only; replaces the P15ad tf_dev_aimdist tool)
While weapon_meter is in hand: a green line from the AR-10 barrel tip to the point under the crosshair and the readout "<xxx> Unit - <yyyy> meter" right under
the crosshair. Fire places dot A, then dot B (and the A-B line), then clears them (tf_aim_distance.h OnClick). Everything is client side and personal.
The whole body is compiled only when TF_DEV_TESTS is defined: the real game has no weapon, no command and no code here.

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
#include "triangleapi.h"
#include "pm_defs.h"
#include "pmtrace.h"
#include "gl_local.h"
#include "gl_studio.h"
#include "visualizer/debug_visualizer.h"
#include "weapon_predicting_context.h"
#include "weapons/tf_aim_distance.h"
#include "weapons/tf_dev_meter.h"
#include "weapons/tf_weapon_registry.h"

extern void TF_MeterSelfTest_Register( void );

namespace
{
using namespace tf_aim_distance;

MeterPoints g_pts;
int g_pendingClicks = 0;		// counted by TF_Meter_Click (once per predicted click), consumed by the next frame's trace
bool g_printRequested = false;
bool g_trackOn = false;
bool g_haveRel = false;			// the last fresh barrel tip (view-relative), kept while zoomed (the view model is hidden then)
Vector g_lastRel;

struct LiveState
{
	bool show = false;		// the readout is drawn this frame
	bool hit = false;
	float units = 0.0f;
	bool zoomed = false;
};
LiveState g_live;

bool IsSky( const char *texture ) { return texture && !_strnicmp( texture, "sky", 3 ); }

V3 ToV3( const Vector &v ) { return { v.x, v.y, v.z }; }
Vector ToVec( const V3 &v ) { return Vector( v.x, v.y, v.z ); }

void Cmd_Print( void ) { g_printRequested = true; }	// answered by the next frame

void Cmd_Clear( void )
{
	g_pts = MeterPoints();
	gEngfuncs.Con_Printf( "TFMETER clear\n" );
}
}

void TF_Meter_Click( void ) { g_pendingClicks++; }

int TF_Meter_TakeClicksForTest( void )
{
	const int n = g_pendingClicks;
	g_pendingClicks = 0;
	return n;
}

// called once per frame from HUD_CreateEntities (before the scene is drawn): the trace, the lines, the dots, the numbers for the readout
void TF_Meter_Frame( void )
{
	g_live.show = false;
	const bool wantPrint = g_printRequested;
	g_printRequested = false;

	// the meter in hand, alive, first person, not observing
	LocalAccuracySample s;
	const bool inHand = GetLocalAccuracySample( s ) && s.valid && s.weaponId == WEAPON_TF_METER && gHUD.m_iCameraMode == 0 && gHUD.m_iObserverMode == 0 && gHUD.m_Health.m_iHealth > 0;
	if( inHand != g_trackOn )
	{
		R_StudioTrackViewModelTipTool( inHand );	// the barrel tip every frame while the meter is in hand
		g_trackOn = inHand;
		if( !inHand )
			g_haveRel = false;
	}
	if( !inHand )
	{
		g_pendingClicks = 0;
		if( wantPrint )
			gEngfuncs.Con_Printf( "TFMETER not in hand dots=%d\n", g_pts.count );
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

	// the barrel tip (P13t), else the attachment 0 muzzle (P11e); while zoomed (the view model is hidden) the last fresh tip; else the hand point
	Vector rel;
	int age = -1;
	bool capture = R_StudioGetViewModelTipRel( rel, age ) && age >= 0 && age <= kMaxMuzzleAgeFrames;
	if( !capture )
		capture = R_StudioGetViewModelMuzzleRel( rel, age ) && age >= 0 && age <= kMaxMuzzleAgeFrames;
	if( capture )
	{
		g_lastRel = rel;
		g_haveRel = true;
	}
	else if( s.zoomed && g_haveRel )
	{
		rel = g_lastRel;	// the tip stays where it was drawn
		capture = true;
		age = 0;
	}
	const Source src = SourceFor( tf_weapon_registry::WeaponClass::Tool, true, capture, age );
	Vector start;
	if( src == Source::Muzzle )
		start = eye + fwd * rel.x + right * rel.y + up * rel.z;
	else
		start = ToVec( HandPoint( ToV3( eye ), ToV3( fwd ), ToV3( right ), ToV3( up )));

	// the clicks of the frames since the last one: one action per click, on the point under the crosshair of this frame
	const int clicks = g_pendingClicks > 2 ? 2 : g_pendingClicks;
	g_pendingClicks = 0;
	for( int i = 0; i < clicks; i++ )
	{
		const MeterClick c = OnClick( g_pts, hit, ToV3( end ));
		if( c == MeterClick::PlacedA )
		{
			const float d = ( end - start ).Length();
			gEngfuncs.Con_Printf( "TFMETER dot=A pos=(%.1f %.1f %.1f) barrel=%.1f u (%.2f m)\n", end.x, end.y, end.z, d, UnitsToMeters( d ));
		}
		else if( c == MeterClick::PlacedB )
		{
			const float d = Distance( g_pts.a, g_pts.b );
			gEngfuncs.Con_Printf( "TFMETER dot=B pos=(%.1f %.1f %.1f) ab=%.1f u (%.2f m)\n", end.x, end.y, end.z, d, UnitsToMeters( d ));
		}
		else if( c == MeterClick::Cleared )
			gEngfuncs.Con_Printf( "TFMETER clear\n" );
		else
			gEngfuncs.Con_Printf( "TFMETER click ignored reason=no-hit\n" );
	}

	const MeterReadout ro = ReadoutFor( g_pts, hit, ToV3( end ), ToV3( start ));
	if( wantPrint )
	{
		const float live = ( end - start ).Length();
		char ab[64] = "";
		if( g_pts.count == 2 )
			snprintf( ab, sizeof( ab ), " ab=%.1f u (%.2f m)", ro.units, UnitsToMeters( ro.units ));
		gEngfuncs.Con_Printf( "TFMETER live=%.1f u (%.2f m) src=%s hit=%s dots=%d zoom=%d%s\n", live, UnitsToMeters( live ), SourceName( src ), kind, g_pts.count, s.zoomed ? 1 : 0, ab );
	}

	// the lines, the dots: green (grey for a live line that hits nothing), always visible, one frame
	CDebugVisualizer &dv = CDebugVisualizer::GetInstance();
	const Vector green( 0.0f, 1.0f, 0.0f ), grey( 0.5f, 0.5f, 0.5f );
	dv.DrawVector( start, end - start, hit ? green : grey, std::nullopt, false, 2.0f );	// the live line from the barrel
	if( g_pts.count >= 1 )
	{
		const Vector a = ToVec( g_pts.a );
		dv.DrawSphere( a, 2.0f, green, std::nullopt, false, 1.0f );
		if( g_pts.count == 1 )
			dv.DrawVector( a, end - a, green, std::nullopt, false, 1.0f );	// the preview A -> aim
	}
	if( g_pts.count >= 2 )
	{
		const Vector a = ToVec( g_pts.a ), b = ToVec( g_pts.b );
		dv.DrawSphere( b, 2.0f, green, std::nullopt, false, 1.0f );
		dv.DrawVector( a, b - a, green, std::nullopt, false, 2.0f );
	}

	g_live.show = true;
	g_live.hit = ro.hit;
	g_live.units = ro.units;
	g_live.zoomed = s.zoomed;
}

int CHudMeter::Init( void )
{
	gEngfuncs.pfnAddCommand( "tf_dev_meter_print", Cmd_Print );
	gEngfuncs.pfnAddCommand( "tf_dev_meter_clear", Cmd_Clear );
	TF_MeterSelfTest_Register();
	m_iFlags |= HUD_ACTIVE;
	gHUD.AddHudElem( this );
	return 1;
}

int CHudMeter::VidInit( void )
{
	g_pts = MeterPoints();	// a map change clears the dots
	g_pendingClicks = 0;
	g_haveRel = false;
	return 1;
}

static void DrawReadout( int cx, int y, const char *text, bool hit )
{
	int width = 0;
	for( const byte *c = (const byte *)text; *c; c++ )
		width += gHUD.m_scrinfo.charWidths[*c];
	const int x = cx - width / 2;
	gHUD.DrawHudString( x + 1, y + 1, ScreenWidth + 1, const_cast<char *>( text ), 0, 0, 0 );	// a dark shadow keeps it readable on any floor
	if( hit )
		gHUD.DrawHudString( x, y, ScreenWidth, const_cast<char *>( text ), 255, 255, 255 );
	else
		gHUD.DrawHudString( x, y, ScreenWidth, const_cast<char *>( text ), 160, 160, 160 );
}

// registered after the sniper scope overlay, so the text lands on top of it
int CHudMeter::Draw( float flTime )
{
	if( !g_live.show )
		return 1;
	char text[64];
	FormatReadout( text, sizeof( text ), g_live.hit, g_live.units );
	if( ReadoutUnderCrosshair( g_pts ))
	{
		const int extent = g_live.zoomed ? 0 : gHUD.m_Crosshair.LastOuterExtentPx();	// zoomed: the crosshair is the scope's, inside its clear circle
		DrawReadout( ScreenWidth / 2, ScreenHeight / 2 + TextTopOffset( extent ), text, g_live.hit );
		return 1;
	}
	// A and B placed: no text under the crosshair; the A-B length is a label on the line itself, at its midpoint, or at the nearest point of the segment that is on screen
	int width = 0;
	for( const byte *c = (const byte *)text; *c; c++ )
		width += gHUD.m_scrinfo.charWidths[*c];
	const int height = gHUD.m_scrinfo.iCharHeight > 0 ? gHUD.m_scrinfo.iCharHeight : 12;
	constexpr int kSamples = 65;
	bool ok[kSamples];
	float sx[kSamples], sy[kSamples];
	for( int i = 0; i < kSamples; i++ )
	{
		const float t = (float)i / ( kSamples - 1 );
		const Vector world( g_pts.a.x + ( g_pts.b.x - g_pts.a.x ) * t, g_pts.a.y + ( g_pts.b.y - g_pts.a.y ) * t, g_pts.a.z + ( g_pts.b.z - g_pts.a.z ) * t );
		Vector scr;
		ok[i] = WorldToScreen( world, scr ) == 0;	// utils.cpp: pixels of the current view (the zoomed projection too); nonzero = behind the camera
		sx[i] = scr[0];
		sy[i] = scr[1];
	}
	const int pick = PickLabelSample( ok, sx, sy, kSamples, width + 2, height + 2, ScreenWidth, ScreenHeight );
	if( pick >= 0 )
		DrawReadout( (int)sx[pick], (int)sy[pick] - height / 2, text, true );
	return 1;
}

#endif	// TF_DEV_TESTS
