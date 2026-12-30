/***
*
*	Copyright (c) 1996-2002, Valve LLC. All rights reserved.
*	
*	This product contains software technology licensed from Id 
*	Software, Inc. ("Id Technology").  Id Technology (c) 1996 Id Software, Inc. 
*	All Rights Reserved.
*
*   Use, distribution, and modification of this source code and/or resulting
*   object code is restricted to non-commercial enhancements to products from
*   Valve LLC.  All other use, distribution, or modification is prohibited
*   without written permission from Valve LLC.
*
****/

#include "hud.h"
#include "tf_killcam_client.h"
#include "tf_flash_effect.h"
#include "tf_name_tags_client.h"	// P15ca.20
#include "tf_hostage_hp_client.h"	// P15cu.1
#include "tf_zombie_hud.h"	// P15ci.3
#include "tf_sprint_fx_client.h"	// P15cr.1
#include "tf_map_vote_client.h"
#include "utils.h"

#define MAX_LOGO_FRAMES 56

int grgLogoFrame[MAX_LOGO_FRAMES] = 
{
	1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 13, 13, 13, 13, 13, 12, 11, 10, 9, 8, 14, 15,
	16, 17, 18, 19, 20, 20, 20, 20, 20, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 
	29, 29, 29, 29, 29, 28, 27, 26, 25, 24, 30, 31 
};

void CHud::Think( void )
{
	HUDLIST *pList = m_pHudList;

	while( pList )
	{
		if( pList->p->m_iFlags & HUD_ACTIVE )
			pList->p->Think();
		pList = pList->pNext;
	}

	if (m_iFOV == 0 || !m_zoomMode)
	{
		// let players only adjust up in fov, and only if they are not overriden by zoom
		m_iFOV = Q_max(default_fov->value, 90);
	}

	m_color.r = static_cast<uint8_t>(m_pCvarColorRed->value);
	m_color.g = static_cast<uint8_t>(m_pCvarColorGreen->value);
	m_color.b = static_cast<uint8_t>(m_pCvarColorBlue->value);
}

extern void TF_MigrateBinds( void );	// hud.cpp (P12o)

int CHud :: Redraw( float flTime, int intermission )
{
	TF_MapVote_Frame();	// P15ca.17 (the test build runs its dev script here)
#ifdef TF_DEV_TESTS
	{
		// P15ca.2 (test build): one line whenever the view model's sequence or animation start changes, so a log shows when a draw started
		static int s_vmSeq = -1;
		static float s_vmAnimTime = -1.0f;
		cl_entity_t *vm = gEngfuncs.GetViewModel();
		if( vm && vm->model && ( vm->curstate.sequence != s_vmSeq || vm->curstate.animtime != s_vmAnimTime ))
		{
			s_vmSeq = vm->curstate.sequence;
			s_vmAnimTime = vm->curstate.animtime;
			gEngfuncs.Con_DPrintf( "TFVMANIM seq=%d model=%s t=%.3f\n", vm->curstate.sequence, vm->model->name, gEngfuncs.GetClientTime());
		}
	}
#endif
	TF_FlashEffect_Frame( gEngfuncs.GetClientTime());	// P15ag: the ringing fades with the effect
	TF_MigrateBinds();	// P12o: once per start, in game (config.cfg has run)

	// P11d (OQ-P9): bind G to drop once per game start, only if no key is bound to drop yet. Done on the first redraw, i.e.
	// in game and after config.cfg ran, so a player who already bound drop to another key keeps that binding.
	// (The command is queued; the engine runs it a little later, so the result is logged ~2 s afterwards.)
	static bool s_dropBindChecked = false;
	static int s_dropBindFrames = 0;
	if( !s_dropBindChecked )
	{
		s_dropBindChecked = true;
		const char *dropKey = gEngfuncs.Key_LookupBinding( "drop" );
		const char *tfDropKey = gEngfuncs.Key_LookupBinding( "+tfdrop" );	// P15t: the held drop key (tap / hold) replaces the plain drop bind
		if(( !dropKey || !*dropKey ) && ( !tfDropKey || !*tfDropKey ))
		{
			gEngfuncs.pfnClientCmd( "bind g +tfdrop" );
			gEngfuncs.Con_DPrintf( "TF: nothing was bound to drop, binding G to +tfdrop\n" );
		}
		else
			gEngfuncs.Con_DPrintf( "TF: drop is already bound to %s, G left alone\n", ( dropKey && *dropKey ) ? dropKey : tfDropKey );
		s_dropBindFrames = 1;
	}
	else if( s_dropBindFrames > 0 && ++s_dropBindFrames == 120 )
	{
		const char *dropKey = gEngfuncs.Key_LookupBinding( "+tfdrop" );
		if( !dropKey || !*dropKey )
			dropKey = gEngfuncs.Key_LookupBinding( "drop" );
		gEngfuncs.Con_DPrintf( "TF: drop is bound to %s\n", ( dropKey && *dropKey ) ? dropKey : "(nothing)" );
		s_dropBindFrames = 0;
	}

	// P12a (H6): the HUD default colour changed from yellow to soft white. Reset the saved colour once, on the first redraw
	// (after config.cfg ran). tf_hud_color_rev is archived, so the reset never repeats and a colour chosen later is kept.
	static bool s_colorChecked = false;
	if( !s_colorChecked )
	{
		s_colorChecked = true;
		const float oldRev = m_pCvarColorRev ? m_pCvarColorRev->value : 0.0f;
		if( hud_style::NeedsColorReset( oldRev ))
		{
			gEngfuncs.Cvar_Set( "hud_color_red", TF_HUD_DEFAULT_COLOR_STR );
			gEngfuncs.Cvar_Set( "hud_color_green", TF_HUD_DEFAULT_COLOR_STR );
			gEngfuncs.Cvar_Set( "hud_color_blue", TF_HUD_DEFAULT_COLOR_STR );
			gEngfuncs.Cvar_Set( "tf_hud_color_rev", "1" );
			m_color.r = hud_style::kDefaultColor.r;
			m_color.g = hud_style::kDefaultColor.g;
			m_color.b = hud_style::kDefaultColor.b;
			gEngfuncs.Con_DPrintf( "TFHUD colour reset once to 235 235 235 (rev %g -> 1)\n", oldRev );
		}
		else
			gEngfuncs.Con_DPrintf( "TFHUD colour kept %d %d %d (rev %g)\n", m_color.r, m_color.g, m_color.b, oldRev );
	}

	m_fOldTime = m_flTime;	// save time of previous redraw
	m_flTime = flTime;
	m_flTimeDelta = (double)m_flTime - m_fOldTime;

	// Clock was reset, reset delta
	if( m_flTimeDelta < 0 ) m_flTimeDelta = 0;

	m_iIntermission = intermission;
	if( tf_killcam_client::HidesHud())	// P15ca.14: the killcam banner replaces the whole HUD
	{
		m_SniperScope.DrawOverlay( flTime );	// P15cc.4: the killer's scope, the banner on top of it
		tf_killcam_client::DrawNpcBars();	// P15cu.2: the hostage HP bar of the replay
		tf_killcam_client::DrawBanner();
		return 1;
	}
	tf_sprint_fx_client::Draw();	// P15cr.1: the zombie sprint's speed streaks, under every HUD element
	tf_zombie_hud::DrawCentreText();	// P15ci.3: "Zombies appear in N" / "Waiting for players"
	tf_name_tags_client::Draw( flTime );	// P15ca.20: teammates' names above their heads, under every other HUD element (it checks hud_draw, the scope, the flash itself)
	tf_hostage_hp_client::Draw( flTime );	// P15cu.1: the health bar of a hostage a teammate leads, after the name tags
	m_SniperScope.DrawOverlay( flTime );	// P11o: always drawn, before the hud_draw check (OQ-W17); the rest of the HUD still obeys hud_draw
	m_Crosshair.UpdateStock();	// P10b: the one owner of the stock crosshair, before the element loop

	if( m_pCvarDraw->value )
	{
		HUDLIST *pList = m_pHudList;

		while( pList )
		{
			if( !intermission )
			{
				if(( pList->p->m_iFlags & HUD_ACTIVE ) && !( m_iHideHUDDisplay & HIDEHUD_ALL ))
					pList->p->Draw( flTime );
			}
			else
			{
				// it's an intermission, so only draw hud elements that are set
				// to draw during intermissions
				if( pList->p->m_iFlags & HUD_INTERMISSION )
					pList->p->Draw( flTime );
			}
			pList = pList->pNext;
		}
	}

	// are we in demo mode? do we need to draw the logo in the top corner?
	if( m_iLogo )
	{
		int x, y, i;

		if( m_hsprLogo == 0 )
			m_hsprLogo = LoadSprite( "sprites/%d_logo.spr" );

		SPR_Set( m_hsprLogo, 250, 250, 250 );
		
		x = SPR_Width( m_hsprLogo, 0 );
		x = ScreenWidth - x;
		y = SPR_Height(m_hsprLogo, 0) / 2;

		// Draw the logo at 20 fps
		int iFrame = (int)(flTime * 20) % MAX_LOGO_FRAMES;
		i = grgLogoFrame[iFrame] - 1;

		SPR_DrawAdditive( i, x, y, NULL );
	}

 	return 1;
}

int CHud :: DrawHudString( int xpos, int ypos, int iMaxX, char *szString, int r, int g, int b )
{
	// draw the string until we hit the null character or a newline character
	for( byte *szIt = (byte *)szString; *szIt != 0 && *szIt != '\n'; szIt++ )
	{
		int next = xpos + gHUD.m_scrinfo.charWidths[*szIt]; // variable-width fonts look cool
		if( next > iMaxX )
			return xpos;

		TextMessageDrawChar( xpos, ypos, *szIt, r, g, b );
		xpos = next;		
	}
	return xpos;
}

int CHud :: DrawHudNumberString( int xpos, int ypos, int iMinX, int iNumber, int r, int g, int b )
{
	char szString[32];

	Q_snprintf( szString, sizeof( szString ), "%d", iNumber );
	return DrawHudStringReverse( xpos, ypos, iMinX, szString, r, g, b );

}

int CHud :: DrawHudStringReverse( int xpos, int ypos, int iMinX, char *szString, int r, int g, int b )
{
	byte *szIt;
	// find the end of the string
	for( szIt = (byte *)szString; *szIt != 0; szIt++ )
	{
		// we should count the length?		
	}

	// iterate throug the string in reverse
	for( szIt--; szIt != (byte *)(szString - 1); szIt-- )	
	{
		int next = xpos - gHUD.m_scrinfo.charWidths[*szIt]; // variable-width fonts look cool
		if( next < iMinX )
			return xpos;
		xpos = next;

		TextMessageDrawChar( xpos, ypos, *szIt, r, g, b );
	}
	return xpos;
}

int CHud :: DrawHudNumber( int x, int y, int iFlags, int iNumber, int r, int g, int b )
{
	int iWidth = GetSpriteRect( m_HUD_number_0 ).right - GetSpriteRect( m_HUD_number_0 ).left;
	int k;
	
	if( iNumber > 0 )
	{
		// SPR_Draw 100's
		if( iNumber >= 100 )
		{
			k = iNumber/100;
			SPR_Set( GetSprite( m_HUD_number_0 + k ), r, g, b );
			SPR_DrawAdditive( 0, x, y, &GetSpriteRect( m_HUD_number_0 + k ));
			x += iWidth;
		}
		else if( iFlags & ( DHN_3DIGITS ))
		{
			x += iWidth;
		}

		// SPR_Draw 10's
		if( iNumber >= 10 )
		{
			k = (iNumber % 100) / 10;
			SPR_Set( GetSprite( m_HUD_number_0 + k ), r, g, b );
			SPR_DrawAdditive( 0, x, y, &GetSpriteRect( m_HUD_number_0 + k ));
			x += iWidth;
		}
		else if( iFlags & ( DHN_3DIGITS | DHN_2DIGITS ))
		{
			x += iWidth;
		}

		// SPR_Draw ones
		k = iNumber % 10;
		SPR_Set( GetSprite( m_HUD_number_0 + k ), r, g, b );
		SPR_DrawAdditive( 0,  x, y, &GetSpriteRect( m_HUD_number_0 + k ));
		x += iWidth;
	} 
	else if( iFlags & DHN_DRAWZERO ) 
	{
		SPR_Set( GetSprite( m_HUD_number_0 ), r, g, b );

		// SPR_Draw 100's
		if( iFlags & ( DHN_3DIGITS ))
		{
			x += iWidth;
		}

		if( iFlags & ( DHN_3DIGITS|DHN_2DIGITS ))
			x += iWidth;

		SPR_DrawAdditive( 0,  x, y, &GetSpriteRect( m_HUD_number_0 ));
		x += iWidth;
	}
	return x;
}

int CHud :: GetNumWidth( int iNumber, int iFlags )
{
	if( iFlags & ( DHN_3DIGITS ))
		return 3;

	if( iFlags & ( DHN_2DIGITS ))
		return 2;

	if( iNumber <= 0 )
	{
		if( iFlags & ( DHN_DRAWZERO ))
			return 1;
		return 0;
	}

	if( iNumber < 10 )
		return 1;

	if( iNumber < 100 )
		return 2;

	return 3;
}
