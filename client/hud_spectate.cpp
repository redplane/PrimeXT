/*
hud_spectate.cpp - Tactical Force P15ca.15: the spectator bar at the bottom of the screen and the TFSpec message
"Spectating <name>" in the team colour, his health, the view name and the keys.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "hud.h"
#include "utils.h"
#include "parsemsg.h"
#include "tf_spectate_client.h"
#include "tf_spectate_rules.h"
#include "hud_panels.h"
#include "tf_hostage_rules.h"
#include <stdio.h>
#include <string.h>

DECLARE_MESSAGE( m_Spectate, TFSpec )

int CHudSpectate::Init( void )
{
	HOOK_MESSAGE( TFSpec );
	m_iFlags |= HUD_ACTIVE;
	gHUD.AddHudElem( this );
	return 1;
}

int CHudSpectate::VidInit( void )
{
	tf_spectate_client::Reset();
	return 1;
}

int CHudSpectate::MsgFunc_TFSpec( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pszName, pbuf, iSize );
	const int view = READ_BYTE();
	const int target = READ_BYTE();
	const int setting = READ_BYTE();
	const int health = READ_BYTE();
	END_READ();
	tf_spectate_client::Set( view, target, setting, health );
	return 1;
}

static int StringWidth( const char *s )
{
	int w = 0;
	for( const byte *p = (const byte *)s; *p; p++ )
		w += gHUD.m_scrinfo.charWidths[*p];
	return w;
}

static void DrawCentered( int y, const char *text, int r, int g, int b )
{
	const int x = ( ScreenWidth - StringWidth( text )) / 2;
	char buf[160];
	Q_strncpy( buf, text, sizeof( buf ));
	gHUD.DrawHudString( x + 1, y + 1, ScreenWidth + 1, buf, 0, 0, 0 );
	gHUD.DrawHudString( x, y, ScreenWidth, buf, r, g, b );
}

int CHudSpectate::Draw( float flTime )
{
	if( gHUD.m_iObserverMode == 0 )
		return 1;
	using tf_spectate_rules::View;
	const View view = tf_spectate_rules::FromObsMode( gHUD.m_iObserverMode );
	const int target = tf_spectate_client::Target();
	const int lineH = gHUD.m_scrinfo.iCharHeight > 0 ? gHUD.m_scrinfo.iCharHeight : 12;
	// P15cm.7d (H51): above the hostage counts (ALIVE / RESCUED / DEAD) when they are shown, never over them
	const bool counts = gEngfuncs.GetMaxClients() > 1 && gHUD.m_iIntermission == 0 && tf_hostage_rules::ShowsHostageCounts( gHUD.m_tfMode, gHUD.m_tfRoundPhase, CHudHostage::LocalTeam());
	const int y = hud_panels::SpectateTextTop( HUD_PanelMetrics(), lineH, counts );

	char line[160];
	if( target > 0 && target <= MAX_PLAYERS && view != View::Roam )
	{
		GetPlayerInfo( target, &g_PlayerInfoList[target] );	// the name of a player the scoreboard has not asked for yet
		const char *name = g_PlayerInfoList[target].name ? g_PlayerInfoList[target].name : "";
		int r = 220, g = 220, b = 220;
		const int team = g_PlayerExtraInfo[target].teamnumber;
		if( team == 1 ) { r = 230; g = 70; b = 60; }	// Rebel
		else if( team == 2 ) { r = 90; g = 150; b = 255; }	// Special Force
		const char *viewName = view == View::Chase ? "chase view" : "first person";
		const int hp = tf_spectate_client::Health();
		if( hp > 0 )
			Q_snprintf( line, sizeof( line ), "Spectating %s   HP %d   %s", name, hp, viewName );
		else
			Q_snprintf( line, sizeof( line ), "Spectating %s   (dead)   %s", name, viewName );
		DrawCentered( y, line, r, g, b );
	}
	else if( view == View::Roam )
		DrawCentered( y, "Free camera", 230, 230, 230 );
	else
		DrawCentered( y, "Waiting for the next round", 230, 230, 230 );

	if( tf_spectate_client::Setting() == (int)tf_spectate_rules::Setting::FreeLook )
		DrawCentered( y + lineH + 4, "FIRE next   ALT-FIRE previous   SPACE view (first person, chase, free camera)", 200, 200, 200 );
	else
		DrawCentered( y + lineH + 4, "FIRE next   ALT-FIRE previous   SPACE view", 200, 200, 200 );
	return 1;
}
