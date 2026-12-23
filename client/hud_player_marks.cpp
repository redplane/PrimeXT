/*
hud_player_marks.cpp - Tactical Force P15ch.1: the player marks under the top-centre team score display
TFMarks (byte n, then n x ( byte player index, byte flags: team bits 0-1, alive bit 2 ), in place order) is decoded into a list; the marks are drawn exactly when the
score display is the team frames (tf_player_marks::Shown). The Tab scoreboard reads the same list for its DEAD tag.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "hud.h"
#include "utils.h"
#include "parsemsg.h"
#include "tf_score_panel.h"
#include "tf_player_marks.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

DECLARE_MESSAGE( m_PlayerMarks, TFMarks )

#ifdef TF_DEV_TESTS
static cvar_t *s_fake = nullptr, *s_size = nullptr;
#endif

int CHudPlayerMarks::Init( void )
{
	HOOK_MESSAGE( TFMarks );
	m_list.n = 0;
	m_fake.n = 0;
	m_iFlags |= HUD_ACTIVE;
	gHUD.AddHudElem( this );
#ifdef TF_DEV_TESTS
	s_fake = gEngfuncs.pfnRegisterVariable( "tf_dev_playermarks_fake", "", FCVAR_CLIENTDLL );	// "<sfAlive> <sfDead> <rebAlive> <rebDead>": replaces the list for the marks only
	s_size = gEngfuncs.pfnRegisterVariable( "tf_dev_playermarks_size", "", FCVAR_CLIENTDLL );	// "<sideOfFrame> <gapOfSide>"
#endif
	return 1;
}

int CHudPlayerMarks::VidInit( void )
{
	m_list.n = 0;
	return 1;
}

int CHudPlayerMarks::MsgFunc_TFMarks( const char *pszName, int iSize, void *pbuf )
{
	if( !tf_player_marks::Decode( (const unsigned char *)pbuf, iSize, m_list )) m_list.n = 0;
	tf_player_marks::Side sf, reb;
	tf_player_marks::Split( m_list, sf, reb );
	char order[2][160];
	for( int t = 0; t < 2; t++ )
	{
		const tf_player_marks::Side &s = t ? reb : sf;
		order[t][0] = 0;
		for( int i = 0; i < s.n; i++ )
		{
			char one[8];
			Q_snprintf( one, sizeof( one ), "%s%d", i ? "," : "", s.e[i].index );
			Q_strncat( order[t], one, sizeof( order[t] ));
		}
	}
	gEngfuncs.Con_DPrintf( "TFMARKS client n=%d sf=%d/%d reb=%d/%d order=%s|%s\n", m_list.n, sf.alive, sf.n, reb.alive, reb.n, order[0], order[1] );
	return 1;
}

const tf_player_marks::List &CHudPlayerMarks::Effective( void )
{
#ifdef TF_DEV_TESTS
	if( s_fake && s_fake->string && s_fake->string[0] )
	{
		int v[4] = { 0, 0, 0, 0 };
		sscanf( s_fake->string, "%d %d %d %d", &v[0], &v[1], &v[2], &v[3] );
		m_fake.n = 0;
		int idx = 1;
		for( int t = 0; t < 2; t++ )	// SF first, then Rebel
		{
			const int alive = v[t * 2] < 0 ? 0 : v[t * 2], dead = v[t * 2 + 1] < 0 ? 0 : v[t * 2 + 1];
			int total = alive + dead;
			if( total > 16 ) total = 16;
			bool isDead[tf_player_marks::kMaxSubjects] = {};
			int left = dead > total ? total : dead;
			for( int k = 2; k < total && left > 0; k += 3, left-- ) isDead[k] = true;	// dead places spread, every third place
			for( int k = total - 1; k >= 0 && left > 0; k-- ) if( !isDead[k] ) { isDead[k] = true; left--; }
			for( int k = 0; k < total && m_fake.n < tf_player_marks::kMaxSubjects; k++ )
			{
				tf_player_marks::Entry &e = m_fake.e[m_fake.n++];
				e.index = (unsigned char)idx++;
				e.team = (unsigned char)( t ? 1 : 2 );
				e.alive = !isDead[k];
			}
		}
		return m_fake;
	}
#endif
	return m_list;
}

void CHudPlayerMarks::Size( float &sideOfFrame, float &gapOfSide )
{
	sideOfFrame = hud_panels::kMarkSideOfFrame;
	gapOfSide = hud_panels::kMarkGapOfSide;
#ifdef TF_DEV_TESTS
	if( s_size && s_size->string && s_size->string[0] )
	{
		float a = sideOfFrame, b = gapOfSide;
		if( sscanf( s_size->string, "%f %f", &a, &b ) == 2 && a > 0.0f && b >= 0.0f ) { sideOfFrame = a; gapOfSide = b; }
	}
#endif
}

bool CHudPlayerMarks::ShownNow( void )
{
	if( gHUD.m_iHideHUDDisplay & HIDEHUD_ALL ) return false;
	return tf_player_marks::Shown( (int)tf_score_panel::PanelFor( gHUD.m_tfMode, gHUD.m_tfRoundPhase, gEngfuncs.GetMaxClients() > 1, gHUD.m_iIntermission != 0 ));
}

int CHudPlayerMarks::Draw( float flTime )
{
	if( !ShownNow()) return 1;
	const tf_player_marks::List &l = Effective();
	if( l.n > 0 ) HUD_DrawPlayerMarks( l, gHUD.m_tfVipIndex );
	return 1;
}
