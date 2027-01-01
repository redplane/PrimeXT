/*
hud_round_clock.cpp - Tactical Force P15f: the round clock (bottom centre) and the TFRound message of the bomb-defuse rounds
TFRound (byte phase, short seconds left in the phase, byte round number, byte winner, byte Rebel wins, byte Special Force wins) is kept in gHUD for the
scoreboard (the team wins) and for this clock. The clock counts down locally between messages (the server resends on every phase change). P15j: it is a gradient frame like HP / AMMO (mm:ss); it shows the round time while the round is live, the freeze time during the freeze,
the bomb's remaining time while a bomb is planted (human 2026-12-03), and hides between rounds.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "hud.h"
#include "utils.h"
#include "parsemsg.h"
#include "tf_round_rules.h"
#include "tf_game_mode.h"
#include "tf_score_panel.h"
#include "hud_panels.h"
#include "r_efx.h"
#include <math.h>
#include <string.h>

DECLARE_MESSAGE( m_RoundClock, TFRound )
DECLARE_MESSAGE( m_RoundClock, TFMapReset )

bool g_tfKillTempEnts = false;	// P15j: HUD_TempEntUpdate (entity.cpp) ends every temporary entity on its next frame

int CHudRoundClock::Init( void )
{
	HOOK_MESSAGE( TFRound );
	HOOK_MESSAGE( TFMapReset );
	m_iFlags |= HUD_ACTIVE;
	gHUD.AddHudElem( this );
	return 1;
}

int CHudRoundClock::VidInit( void )
{
	gHUD.m_tfRoundPhase = 0;
	gHUD.m_tfRoundNumber = 0;
	gHUD.m_tfRoundWinner = 0;
	gHUD.m_tfWins[0] = gHUD.m_tfWins[1] = gHUD.m_tfWins[2] = 0;
	gHUD.m_tfKillLimit = 0;
	gHUD.m_tfTopScore = gHUD.m_tfTopSlot = 0;
	gHUD.m_tfRoundEndAt = 0.0;
	return 1;
}

int CHudRoundClock::MsgFunc_TFRound( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pszName, pbuf, iSize );
	gHUD.m_tfRoundPhase = READ_BYTE();
	const int left = READ_SHORT();
	gHUD.m_tfRoundNumber = READ_BYTE();
	gHUD.m_tfRoundWinner = READ_BYTE();
	gHUD.m_tfWins[1] = READ_BYTE();	// Rebel
	gHUD.m_tfWins[2] = READ_BYTE();	// Special Force
	gHUD.m_tfKillLimit = READ_BYTE();	// P15s
	END_READ();
	if( gHUD.m_tfMode == (int)tf_game_mode::Mode::FreeForAll )	// P15y: bytes 5 and 6 are the leader's frags and slot, not the team scores
	{
		gHUD.m_tfTopScore = gHUD.m_tfWins[1];
		gHUD.m_tfTopSlot = gHUD.m_tfWins[2];
	}
	gHUD.m_tfRoundEndAt = gEngfuncs.GetClientTime() + left;
	gEngfuncs.Con_DPrintf( "TFROUND client phase=%d left=%d round=%d winner=%d wins=%d-%d limit=%d\n", gHUD.m_tfRoundPhase, left, gHUD.m_tfRoundNumber, gHUD.m_tfRoundWinner,
		gHUD.m_tfWins[1], gHUD.m_tfWins[2], gHUD.m_tfKillLimit );
	return 1;
}

#ifdef TF_DEV_TESTS
bool HUD_BombNotifyDev( float &elapsed, float &timer );	// hud_bomb_notify.cpp: the tf_dev_bomb_notify override (screenshots)
#endif

// P15j: the round restart cleaned the map: every decal that is not a map decal goes (R_DecalRemoveAll( 0 ) removes all non-permanent decals), temporary entities end
int CHudRoundClock::MsgFunc_TFMapReset( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pszName, pbuf, iSize );
	END_READ();
	gEngfuncs.pEfxAPI->R_DecalRemoveAll( 0 );
	g_tfKillTempEnts = true;
	gEngfuncs.Con_DPrintf( "TFMAPRESET client decals and temporary entities cleared\n" );
	return 1;
}

// P15az.2: draws the top-centre display chosen by tf_score_panel::PanelFor
static void DrawScorePanel( tf_score_panel::Panel panel )
{
	cl_entity_t *lp = gEngfuncs.GetLocalPlayer();
	const int localIndex = lp ? lp->index : 0;
	const bool inRange = localIndex > 0 && localIndex <= MAX_PLAYERS;
	if( panel == tf_score_panel::Panel::Teams )
	{
		HUD_DrawTdmScorePanel( gHUD.m_tfWins[2], gHUD.m_tfWins[1], tf_score_panel::MiddleNumber( gHUD.m_tfMode, gHUD.m_tfKillLimit ));
		return;
	}
	if( panel == tf_score_panel::Panel::FreeForAll )
	{
		int own = inRange ? (int)g_PlayerExtraInfo[localIndex].frags : 0;
		own = own < 0 ? 0 : ( own > 999 ? 999 : own );
		const int top = gHUD.m_tfTopScore > 999 ? 999 : gHUD.m_tfTopScore;
		HUD_DrawFfaScorePanel( own, top, gHUD.m_tfKillLimit, gHUD.m_tfTopSlot != 0 && gHUD.m_tfTopSlot == localIndex );
		return;
	}
}

int CHudRoundClock::Draw( float flTime )
{
	if( gHUD.m_iHideHUDDisplay & HIDEHUD_ALL || gEngfuncs.pfnGetCvarFloat( "tf_loadout_screen_open" ) != 0.0f )	// P15da.3: not under the in-game loadout screen
		return 1;
	const int phase = gHUD.m_tfRoundPhase;
	const double now = gEngfuncs.GetClientTime();

	// P15az.2: the top-centre score display is chosen by one pure rule (tf_score_panel::PanelFor): the team frames in bomb defuse and team
	// deathmatch, YOU | TOP in free-for-all (multiplayer only). The clock stays at the bottom centre.
	const tf_score_panel::Panel panel = tf_score_panel::PanelFor( gHUD.m_tfMode, phase, gEngfuncs.GetMaxClients() > 1, gHUD.m_iIntermission != 0 );
	if( panel != tf_score_panel::Panel::None )
		DrawScorePanel( panel );
	if( gHUD.m_tfMode == (int)tf_game_mode::Mode::TeamDeathmatch || gHUD.m_tfMode == (int)tf_game_mode::Mode::FreeForAll )
	{
		// P15s: team deathmatch: the match time left in the clock frame (red in the last 10 s), shown while the match is live; the clock frame hides while the result is on screen.
		// P15y (human 2026-12-04): the round clock stays at the bottom centre in every mode ("do not change the round time position").
		if( phase == (int)tf_round_rules::Phase::Live )
		{
			const float left = (float)( gHUD.m_tfRoundEndAt - now );
			char text[16];
			if( tf_round_rules::FormatClockPadded( left, text, sizeof( text )))
			{
				int r = gHUD.m_color.r, g = gHUD.m_color.g, b = gHUD.m_color.b;
				if( left <= 10.0f )
				{
					r = 255; g = 70; b = 50;	// the last ten seconds
				}
				HUD_DrawClockPanel( text, r, g, b );
			}
		}
		return 1;
	}
	if( !tf_game_mode::PlaysTeamRounds( (tf_game_mode::Mode)gHUD.m_tfMode ))	// P15az.7: bomb defuse and the team rounds of fy_ / aim_ / cs_ (the bomb parts read m_tfBombState, which stays 0 there)
		return 1;

	// P15j (human 2026-12-03): a planted bomb shows its own remaining time in the frame, for both teams (display only: the bomb timer decides the round)
	bool planted = gHUD.m_tfBombState == 1;
	float bombLeft = 0.0f;
	if( planted )
		bombLeft = tf_round_rules::BombRemaining( (float)gHUD.m_tfBombTimer, gHUD.m_tfBombElapsed + (float)( now - gHUD.m_tfBombStamp ));
#ifdef TF_DEV_TESTS
	{
		float el = 0.0f, tm = 0.0f;
		if( HUD_BombNotifyDev( el, tm ))
		{
			planted = true;
			bombLeft = tf_round_rules::BombRemaining( tm, el );
		}
	}
#endif
	if( !planted && tf_round_rules::ClockFor( phase, gHUD.m_tfBombState ) == tf_round_rules::ClockKind::Hidden )
		return 1;	// idle or between rounds: no clock

	const float phaseLeft = (float)( gHUD.m_tfRoundEndAt - now );
	const float left = tf_round_rules::ClockSeconds( phaseLeft, planted, bombLeft );
	char text[16];
	if( !tf_round_rules::FormatClockPadded( left, text, sizeof( text )))
		return 1;

	int r = gHUD.m_color.r, g = gHUD.m_color.g, b = gHUD.m_color.b;
	if( ( planted || phase == (int)tf_round_rules::Phase::Live ) && left <= 10.0f )
	{
		r = 255; g = 70; b = 50;	// the last ten seconds
	}
	else if( !planted && phase == (int)tf_round_rules::Phase::Freeze )
	{
		r = 150; g = 185; b = 235;
	}
	HUD_DrawClockPanel( text, r, g, b );
	// P15ce.2: no "BEST OF N" text above or under the clock; N still rides in the limit byte (not drawn in the round modes)
	return 1;
}
