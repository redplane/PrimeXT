/*
hud_round_clock.cpp - Tactical Force P15f: the round clock (bottom centre) and the TFRound message of the bomb-defuse rounds
TFRound (byte phase, short seconds left in the phase, byte round number, byte winner, byte Rebel wins, byte Special Force wins) is kept in gHUD for the
scoreboard (the team wins) and for this clock. The clock counts down locally between messages (the server resends on every phase change). It shows the
round time while the round is live, the freeze time during the freeze, and hides while a bomb is planted (CS hides the clock then) and between rounds.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "hud.h"
#include "utils.h"
#include "parsemsg.h"
#include "tf_round_rules.h"
#include <math.h>
#include <string.h>

DECLARE_MESSAGE( m_RoundClock, TFRound )

int CHudRoundClock::Init( void )
{
	HOOK_MESSAGE( TFRound );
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
	END_READ();
	gHUD.m_tfRoundEndAt = gEngfuncs.GetClientTime() + left;
	gEngfuncs.Con_DPrintf( "TFROUND client phase=%d left=%d round=%d winner=%d wins=%d-%d\n", gHUD.m_tfRoundPhase, left, gHUD.m_tfRoundNumber, gHUD.m_tfRoundWinner,
		gHUD.m_tfWins[1], gHUD.m_tfWins[2] );
	return 1;
}

int CHudRoundClock::Draw( float flTime )
{
	if( gHUD.m_tfMode != 1 || gHUD.m_iHideHUDDisplay & HIDEHUD_ALL )
		return 1;
	const int phase = gHUD.m_tfRoundPhase;
	if( phase != (int)tf_round_rules::Phase::Live && phase != (int)tf_round_rules::Phase::Freeze )
		return 1;	// idle or between rounds: no clock
	if( gHUD.m_tfBombState == 1 )
		return 1;	// a planted bomb stops the round clock (CS hides it)

	const float left = (float)( gHUD.m_tfRoundEndAt - gEngfuncs.GetClientTime());
	char text[16];
	if( !tf_round_rules::FormatClock( left, text, sizeof( text )))
		return 1;

	int r = gHUD.m_color.r, g = gHUD.m_color.g, b = gHUD.m_color.b;
	if( phase == (int)tf_round_rules::Phase::Live && left <= 10.0f )
	{
		r = 255; g = 70; b = 50;	// the last ten seconds
	}
	else if( phase == (int)tf_round_rules::Phase::Freeze )
	{
		r = 150; g = 185; b = 235;
	}

	// the digits of the HUD number font; the colon is two squares (no colon sprite)
	const int digitW = gHUD.GetSpriteRect( gHUD.m_HUD_number_0 ).right - gHUD.GetSpriteRect( gHUD.m_HUD_number_0 ).left;
	const int digitH = gHUD.m_iFontHeight;
	const int colonW = digitW / 2;
	const int n = (int)strlen( text );
	const int width = ( n - 1 ) * digitW + colonW;
	const int pad = digitH / 4;
	int x = ( ScreenWidth - width ) / 2;
	const int y = ScreenHeight - digitH - digitH / 2 - pad;
	FillRGBA( x - pad * 2, y - pad, width + pad * 4, digitH + pad * 2, 0, 0, 0, 110 );
	for( int i = 0; i < n; i++ )
	{
		if( text[i] == ':' )
		{
			const int dot = digitH / 8 < 2 ? 2 : digitH / 8;
			FillRGBA( x + ( colonW - dot ) / 2, y + digitH * 3 / 10, dot, dot, r, g, b, 255 );
			FillRGBA( x + ( colonW - dot ) / 2, y + digitH * 6 / 10, dot, dot, r, g, b, 255 );
			x += colonW;
		}
		else
		{
			gHUD.DrawHudNumber( x, y, DHN_DRAWZERO, text[i] - '0', r, g, b );
			x += digitW;
		}
	}
	return 1;
}
