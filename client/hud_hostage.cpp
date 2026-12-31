/*
hud_hostage.cpp - Tactical Force P15cm.5: the hostage counts of a hostage rescue round and the TFHostage message
TFHostage (variable size, at most 5 bytes; tf_hostage_rules::DecodeHostageMsg): kind 0 = the counts (alive, rescued, dead, target), kind 1 = a hostage killed by a player (the kill-feed row).
P15cv.3 (H129): the server sends either kind to Special Force and team-less spectators only; a Rebel (a ghost too) is sent none and the counters are not drawn for him.
The counts are three small frames above the bottom clock (hud_panels::LayoutHostage), shown in a hostage rescue round (mode 7) while it is in freeze, live or ended; never in single-player.
The hostage characteristic is never on the wire or on the screen (H14); there are no hostage markers on the minimap.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "hud.h"
#include "utils.h"
#include "parsemsg.h"
#include "hud_panels.h"
#include "tf_hostage_rules.h"

DECLARE_MESSAGE( m_Hostage, TFHostage )

int CHudHostage::Init( void )
{
	HOOK_MESSAGE( TFHostage );
	m_iFlags |= HUD_ACTIVE;
	gHUD.AddHudElem( this );
	return 1;
}

int CHudHostage::VidInit( void )
{
	m_alive = m_rescued = m_dead = m_target = 0;
	m_lastTeam = -2;
	return 1;
}

int CHudHostage::LocalTeam( void )
{
	cl_entity_t *lp = gEngfuncs.GetLocalPlayer();
	const int idx = lp ? lp->index : 0;
	if( idx <= 0 || idx > MAX_PLAYERS )
		return 0;
	return g_PlayerExtraInfo[idx].teamnumber;
}

int CHudHostage::MsgFunc_TFHostage( const char *pszName, int iSize, void *pbuf )
{
	unsigned char raw[tf_hostage_rules::kMsgMaxSize] = {};
	BEGIN_READ( pszName, pbuf, iSize );
	const int n = iSize < tf_hostage_rules::kMsgMaxSize ? iSize : tf_hostage_rules::kMsgMaxSize;
	for( int i = 0; i < n; i++ )
		raw[i] = (unsigned char)READ_BYTE();
	END_READ();
	int kind = -1, killer = 0;
	tf_hostage_rules::HudCounts c = { 0, 0, 0, 0 };
	if( !tf_hostage_rules::DecodeHostageMsg( raw, n, kind, c, killer ))
		return 1;	// a short or unknown message: ignored
	if( kind == tf_hostage_rules::kMsgCounts )
	{
		m_alive = c.alive;
		m_rescued = c.rescued;
		m_dead = c.dead;
		m_target = c.target;
		gEngfuncs.Con_DPrintf( "TFHOSTAGE client counts alive=%d rescued=%d dead=%d target=%d\n", m_alive, m_rescued, m_dead, m_target );
	}
	else
	{
		gEngfuncs.Con_DPrintf( "TFHOSTAGE client killed killer=%d\n", killer );
		gHUD.m_DeathNotice.AddHostageKill( killer );
	}
	return 1;
}

int CHudHostage::Draw( float flTime )
{
	if( gHUD.m_iHideHUDDisplay & HIDEHUD_ALL )
		return 1;
	if( gEngfuncs.GetMaxClients() <= 1 || gHUD.m_iIntermission != 0 )
		return 1;	// multiplayer only (H3)
	const int team = LocalTeam();
	if( team != m_lastTeam )
	{
		if( team == 1 )
			m_alive = m_rescued = m_dead = m_target = 0;	// P15cv.3: a switch to Rebel hides the counters at once (the server sends a Rebel none)
		m_lastTeam = team;
	}
	if( !tf_hostage_rules::ShowsHostageCounts( gHUD.m_tfMode, gHUD.m_tfRoundPhase, team ))
		return 1;
	HUD_DrawHostageCounts( m_alive, m_rescued, m_dead, m_target );
	return 1;
}
