/*
hud_spread_debug.cpp - Tactical Force P10a: tester readout of the current bullet spread
Off by default (tf_spread_debug 1). Draws text at the top right; it is not a crosshair change.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "hud.h"
#include "utils.h"
#include "parsemsg.h"
#include "weapon_predicting_context.h"
#include "weapons/tf_scope.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

DECLARE_MESSAGE( m_SpreadDebug, TFAccuracy )

#ifdef TF_DEV_TESTS
extern void TF_Accuracy_RegisterSelfTest( void );
extern void TF_Weapons_RegisterSelfTest( void );
extern void TF_Trigger_RegisterSelfTest( void );
extern void TF_PlayerAnim_RegisterSelfTest( void );
extern void TF_Mode_RegisterSelfTest( void );
extern void TF_Ghost_RegisterSelfTest( void );
extern void TF_Zombie_RegisterSelfTest( void );	// P15ci.1
extern void TF_GunGame_RegisterSelfTest( void );	// P15cz.1
extern void TF_Survivor_RegisterSelfTest( void );	// P15cr.4
extern void TF_Nemesis_RegisterSelfTest( void );	// P15cs.1
extern void TF_Weather_RegisterSelfTest( void );	// P15ck.2
extern void TF_ViewModelOpacity_RegisterSelfTest( void );	// P15cg.3
extern void TF_Intermission_RegisterSelfTest( void );
extern void TF_Vip_RegisterSelfTest( void );
extern void TF_Hostage_RegisterSelfTest( void );	// P15cm.1
extern void TF_Version_RegisterSelfTest( void );
extern void TF_PlayerBody_RegisterSelfTest( void );
extern void TF_Locked_RegisterSelfTest( void );
extern void TF_CreateServer_RegisterSelfTest( void );
extern void TF_MapCapacity_RegisterSelfTest( void );	// P15ce.9
extern void TF_Dropdown_RegisterSelfTest( void );
extern void TF_TeamChoice_RegisterSelfTest( void );
extern void TF_Handshake_RegisterSelfTest( void );
extern void TF_ServerList_RegisterSelfTest( void );
extern void TF_Bomb_RegisterSelfTest( void );
extern void TF_KillMark_RegisterSelfTest( void );
extern void TF_NameTags_RegisterSelfTest( void );	// P15ca.20
extern void TF_PlayerMarks_RegisterSelfTest( void );	// P15ch.1
extern void TF_Spectate_RegisterSelfTest( void );	// P15ca.15
extern void TF_MapVote_RegisterSelfTest( void );
extern void TF_Chat_RegisterSelfTest( void );	// P15co.1
extern void TF_BotChat_RegisterSelfTest( void );	// P15co.5
extern void TF_TeamVote_RegisterSelfTest( void );	// P15cn.1
extern void TF_WeaponAnim_RegisterSelfTest( void );
extern void TF_ViewTilt_RegisterSelfTest( void );
extern void TF_ViewModelStyle_RegisterSelfTest( void );
extern void TF_Material_RegisterSelfTest( void );
extern void TF_EyeHeight_RegisterSelfTest( void );
#endif

static cvar_t *tf_spread_debug = NULL;

int CHudSpreadDebug::Init( void )
{
	HOOK_MESSAGE( TFAccuracy );
#ifdef TF_DEV_TESTS
	tf_spread_debug = CVAR_REGISTER( "tf_spread_debug", "0", FCVAR_CLIENTDLL );	// P14e: test build only (null pointer: nothing drawn)
	TF_Accuracy_RegisterSelfTest();
	TF_Weapons_RegisterSelfTest();
	TF_Trigger_RegisterSelfTest();
	TF_PlayerAnim_RegisterSelfTest();
	TF_Mode_RegisterSelfTest();	// P15b
	TF_Ghost_RegisterSelfTest();	// P15cf.2
	TF_Zombie_RegisterSelfTest();	// P15ci.1
	TF_GunGame_RegisterSelfTest();	// P15cz.1
	TF_Survivor_RegisterSelfTest();	// P15cr.4
	TF_Nemesis_RegisterSelfTest();	// P15cs.1
	TF_Weather_RegisterSelfTest();	// P15ck.2
	TF_ViewModelOpacity_RegisterSelfTest();	// P15cg.3
	TF_Intermission_RegisterSelfTest();	// P15be.1
	TF_Vip_RegisterSelfTest();	// P15ba.1
	TF_Hostage_RegisterSelfTest();	// P15cm.1
	TF_Version_RegisterSelfTest();	// P15ax.1
	TF_PlayerBody_RegisterSelfTest();	// P15ci.7
	TF_Locked_RegisterSelfTest();	// P15ax.3
	TF_CreateServer_RegisterSelfTest();	// P15ax.4
	TF_MapCapacity_RegisterSelfTest();	// P15ce.9
	TF_Dropdown_RegisterSelfTest();	// P15bt.1
	TF_TeamChoice_RegisterSelfTest();	// P15ca.16
	TF_Handshake_RegisterSelfTest();	// P15ax.5
	TF_ServerList_RegisterSelfTest();	// P15ax.6
	TF_Bomb_RegisterSelfTest();	// P15e
	TF_KillMark_RegisterSelfTest();	// P15ca.6
	TF_NameTags_RegisterSelfTest();	// P15ca.20
	TF_PlayerMarks_RegisterSelfTest();	// P15ch.1
	TF_Spectate_RegisterSelfTest();	// P15ca.15
	TF_MapVote_RegisterSelfTest();	// P15ca.17
	TF_Chat_RegisterSelfTest();	// P15co.1
	TF_BotChat_RegisterSelfTest();	// P15co.5
	TF_TeamVote_RegisterSelfTest();	// P15cn.1
	TF_WeaponAnim_RegisterSelfTest();	// P15p
	TF_ViewTilt_RegisterSelfTest();	// P15r
	TF_ViewModelStyle_RegisterSelfTest();	// P15bu.1
	TF_Material_RegisterSelfTest();	// P15ca.5
	TF_EyeHeight_RegisterSelfTest();	// P15z
#endif
	m_iFlags |= HUD_ACTIVE;
	gHUD.AddHudElem( this );
	return 1;
}

int CHudSpreadDebug::VidInit( void )
{
	return 1;
}

int CHudSpreadDebug::MsgFunc_TFAccuracy( const char *pszName, int iSize, void *pbuf )
{
	return TF_MsgFunc_TFAccuracy( pszName, iSize, pbuf );
}

int CHudSpreadDebug::Draw( float flTime )
{
	if( !tf_spread_debug || tf_spread_debug->value == 0.0f )
		return 1;

	LocalAccuracySample s;
	if( !GetLocalAccuracySample( s ) || !s.valid )
		return 1;

	const double now = gEngfuncs.GetClientTime();
	const float spread = LocalNextSpread( s, now );
	const float deg = (float)( atan( spread ) * 180.0 / M_PI );
	const double age = fmin( (double)s.accState.age + ( now - s.sampleTime ), (double)tf_accuracy::kAgeCap );

	// P15dg.2: the one-percentage model: the state aged to now (ready the whole time, as LocalNextSpread does), then the readout
	tf_accuracy::AccuracyState aged = s.accState;
	const double dt = now - s.sampleTime;
	if( s.acc && dt > 0.0 )
		tf_accuracy::AdvanceAccuracy( *s.acc, s.optic, s.accZoomed, aged, (float)dt, s.movement, (float)dt );
	const float shotPct = s.acc ? tf_accuracy::ShotAccuracy( *s.acc, s.optic, s.accZoomed, aged, s.movement ) : 0.0f;
	const float curPct = s.acc ? tf_accuracy::Current( *s.acc, s.optic, s.accZoomed, aged, s.movement ) : 0.0f;
	const float capPct = s.acc ? tf_accuracy::Cap( *s.acc, s.optic, s.accZoomed ) : 0.0f;
	const float reachPct = s.acc ? tf_accuracy::Cap( *s.acc, s.optic, s.accZoomed ) - tf_accuracy::DeficitFloor( s.movement ) : 0.0f;
	const char *opticName = s.optic.maxBonus > 0.0f ? "on" : "none";

	char line[4][200];
	sprintf_s( line[0], sizeof( line[0] ), "TF spread  [%s]   weapon: %d   acc=%.1f cur=%.1f cap=%.1f reach=%.1f",
		s.predicted ? "predicted" : "server", s.weaponId, shotPct, curPct, capPct, reachPct );
	sprintf_s( line[1], sizeof( line[1] ), "move=%s   speed: %.0f   onground: %d   duck: %d   pen=%.0f",
		tf_accuracy::MoveClassName( tf_accuracy::ClassOf( s.movement )), s.movement.speed2D, s.movement.onGround ? 1 : 0, s.movement.ducking ? 1 : 0, tf_accuracy::MovementPenalty( s.movement ));
	sprintf_s( line[2], sizeof( line[2] ), "def=%.2f   idle=%.2f s   optic=%s   zoom=%d   shots: %d   age: %.2f s",
		aged.deficit, aged.crouchIdle, opticName, s.accZoomed ? 1 : 0, s.accState.shots, age );
	sprintf_s( line[3], sizeof( line[3] ), "next shot: %.4f (%.2f deg)   last shot: %.4f", spread, deg, s.lastShotSpread );

	int y = 24;	// P14e: below the TEST BUILD tag (this readout exists in the test build only)
	for( int i = 0; i < 4; i++ )
	{
		gHUD.DrawHudStringReverse( ScreenWidth - 8, y, 0, line[i], 255, 220, 120 );
		y += 14;
	}
	return 1;
}
