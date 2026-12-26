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
//
// death notice
//
#include "hud.h"
#include "utils.h"
#include "parsemsg.h"
#include "hud_panels.h"
#include "tf_teams.h"
#include "tf_tdm_rules.h"
#include "tf_hostage_rules.h"

struct DeathNoticeItem
{
	char	szKiller[MAX_PLAYER_NAME_LENGTH*2];
	char	szVictim[MAX_PLAYER_NAME_LENGTH*2];
	int	iId; // the index number of the associated sprite
	int	iSuicide;
	int	iTeamKill;
	int	iNonPlayerKill;
	float	flDisplayTime;
	float	*KillerColor;
	float	*VictimColor;
};

#define MAX_DEATHNOTICES		4
#define DEATHNOTICE_TOP		32

static int DEATHNOTICE_DISPLAY_TIME = 6;
DeathNoticeItem rgDeathNoticeList[MAX_DEATHNOTICES+1];


// P12a: the "no team" name colour follows the HUD colour (soft white) instead of the old yellow
float *TF_NoTeamColor( void )
{
	static float s_color[3];
	s_color[0] = gHUD.m_color.r / 255.0f;
	s_color[1] = gHUD.m_color.g / 255.0f;
	s_color[2] = gHUD.m_color.b / 255.0f;
	return s_color;
}

float *GetClientColor( int clientIndex )
{
	// P15ca.4: the team comes from the team NAME (the team slot number is the server's list order, not tf_teams::Team);
	// Rebel red and Special Force blue, the score display colours (tf_tdm_rules::HudColour); no team keeps the HUD colour
	static float s_rebel[3], s_specialForce[3];
	tf_tdm_rules::Rgb c = { 0, 0, 0 };
	if( clientIndex >= 0 && clientIndex < MAX_PLAYERS + 1 && tf_tdm_rules::HudColourForTeamName( g_PlayerExtraInfo[clientIndex].teamname, c ))
	{
		float *out = tf_teams::FromDisplayName( g_PlayerExtraInfo[clientIndex].teamname ) == tf_teams::Team::Rebel ? s_rebel : s_specialForce;
		out[0] = c.r / 255.0f;
		out[1] = c.g / 255.0f;
		out[2] = c.b / 255.0f;
		return out;
	}
	return TF_NoTeamColor();
}

DECLARE_MESSAGE( m_DeathNotice, DeathMsg );

int CHudDeathNotice :: Init( void )
{
	gHUD.AddHudElem( this );

	HOOK_MESSAGE( DeathMsg );

	CVAR_REGISTER( "hud_deathnotice_time", "6", 0 );

	return 1;
}

void CHudDeathNotice :: InitHUDData( void )
{
	memset( rgDeathNoticeList, 0, sizeof(rgDeathNoticeList) );
}

int CHudDeathNotice :: VidInit( void )
{
	m_HUD_d_skull = gHUD.GetSpriteIndex( "d_skull" );

	return 1;
}

int CHudDeathNotice :: Draw( float flTime )
{
	int x, y, r, g, b;
	const int noticeTop = HUD_DeathNoticeTop();	// P15y: DEATHNOTICE_TOP (32), or below the top-centre score frames in team deathmatch and free-for-all

	for( int i = 0; i < MAX_DEATHNOTICES; i++ )
	{
		if( rgDeathNoticeList[i].iId == 0 )
			break; // we've gone through them all

		if( rgDeathNoticeList[i].flDisplayTime < flTime )
		{
			// display time has expired
			// remove the current item from the list
			memmove( &rgDeathNoticeList[i], &rgDeathNoticeList[i+1], sizeof( DeathNoticeItem ) * ( MAX_DEATHNOTICES - i ));
			i--;  // continue on the next item;  stop the counter getting incremented
			continue;
		}

		rgDeathNoticeList[i].flDisplayTime = Q_min( rgDeathNoticeList[i].flDisplayTime, gHUD.m_flTime + DEATHNOTICE_DISPLAY_TIME );

		// Draw the death notice
		y = noticeTop + (20 * i);  //!!!

		int id = (rgDeathNoticeList[i].iId == -1) ? m_HUD_d_skull : rgDeathNoticeList[i].iId;
		x = ScreenWidth - ConsoleStringLen( rgDeathNoticeList[i].szVictim ) - ( gHUD.GetSpriteRect( id ).right - gHUD.GetSpriteRect( id ).left );

		if( !rgDeathNoticeList[i].iSuicide )
		{
			x -= (5 + ConsoleStringLen( rgDeathNoticeList[i].szKiller ));

			// Draw killers name
			if( rgDeathNoticeList[i].KillerColor )
				DrawSetTextColor( rgDeathNoticeList[i].KillerColor[0], rgDeathNoticeList[i].KillerColor[1], rgDeathNoticeList[i].KillerColor[2] );
			x = 5 + DrawConsoleString( x, y, rgDeathNoticeList[i].szKiller );
		}

		r = 255;
		g = 80;
		b = 0;

		if( rgDeathNoticeList[i].iTeamKill )
		{
			// display it in sickly green
			r = 10;
			g = 240;
			b = 10;
		}

		// Draw death weapon
		SPR_Set( gHUD.GetSprite( id ), r, g, b );
		SPR_DrawAdditive( 0, x, y, &gHUD.GetSpriteRect( id ));

		x += (gHUD.GetSpriteRect( id ).right - gHUD.GetSpriteRect( id ).left );

		// Draw victims name
		if( rgDeathNoticeList[i].VictimColor )
			DrawSetTextColor( rgDeathNoticeList[i].VictimColor[0], rgDeathNoticeList[i].VictimColor[1], rgDeathNoticeList[i].VictimColor[2] );
		x = DrawConsoleString( x, y, rgDeathNoticeList[i].szVictim );
	}

	return 1;
}

// P15cm.5 (H28): the kill-feed row of a hostage killed by a player: "<killer> -> a hostage", the skull icon, the colours and the lifetime of every kill row. The scoreboard is not touched (the frag comes by ScoreInfo).
void CHudDeathNotice :: AddHostageKill( int killer )
{
	m_iFlags |= HUD_ACTIVE;
	if( killer < 1 || killer > MAX_PLAYERS )
		return;
	int i;
	for( i = 0; i < MAX_DEATHNOTICES; i++ )
	{
		if( rgDeathNoticeList[i].iId == 0 )
			break;
	}
	if( i == MAX_DEATHNOTICES )
	{
		memmove( rgDeathNoticeList, rgDeathNoticeList + 1, sizeof( DeathNoticeItem ) * MAX_DEATHNOTICES );
		i = MAX_DEATHNOTICES - 1;
	}
	gHUD.m_Scoreboard.GetAllPlayersInfo();
	memset( &rgDeathNoticeList[i], 0, sizeof( DeathNoticeItem ));
	const char *name = g_PlayerInfoList[killer].name;
	if( !name || !name[0] )
		return;	// the player left the list: no row
	rgDeathNoticeList[i].KillerColor = GetClientColor( killer );
	Q_strncpy( rgDeathNoticeList[i].szKiller, name, MAX_PLAYER_NAME_LENGTH );
	rgDeathNoticeList[i].szKiller[MAX_PLAYER_NAME_LENGTH-1] = 0;
	rgDeathNoticeList[i].VictimColor = TF_NoTeamColor();
	rgDeathNoticeList[i].iNonPlayerKill = TRUE;
	Q_strncpy( rgDeathNoticeList[i].szVictim, tf_hostage_rules::kKillFeedVictim, sizeof( rgDeathNoticeList[i].szVictim ));
	rgDeathNoticeList[i].iId = -1;	// the skull (Draw maps -1 to d_skull)
	DEATHNOTICE_DISPLAY_TIME = CVAR_GET_FLOAT( "hud_deathnotice_time" );
	rgDeathNoticeList[i].flDisplayTime = gHUD.m_flTime + DEATHNOTICE_DISPLAY_TIME;
	if( developer_level > DEV_NONE )
	{
		ConsolePrint( rgDeathNoticeList[i].szKiller );
		ConsolePrint( " killed " );
		ConsolePrint( rgDeathNoticeList[i].szVictim );
		ConsolePrint( "\n" );
	}
}

// This message handler may be better off elsewhere
int CHudDeathNotice :: MsgFunc_DeathMsg( const char *pszName, int iSize, void *pbuf )
{
	int i;
	m_iFlags |= HUD_ACTIVE;

	BEGIN_READ( pszName, pbuf, iSize );

	int killer = READ_BYTE();
	int victim = READ_BYTE();

	char killedwith[32];

	Q_strcpy( killedwith, "d_" );
	Q_strncat( killedwith, READ_STRING(), 32 );

	gHUD.m_Scoreboard.DeathMsg( killer, victim );

	for( i = 0; i < MAX_DEATHNOTICES; i++ )
	{
		if( rgDeathNoticeList[i].iId == 0 )
			break;
	}

	if( i == MAX_DEATHNOTICES )
	{
		// move the rest of the list forward to make room for this item
		memmove( rgDeathNoticeList, rgDeathNoticeList + 1, sizeof( DeathNoticeItem ) * MAX_DEATHNOTICES );
		i = MAX_DEATHNOTICES - 1;
	}

	gHUD.m_Scoreboard.GetAllPlayersInfo();

	// Get the Killer's name
	char *killer_name = g_PlayerInfoList[killer].name;

	if( !killer_name )
	{
		killer_name = "";
		rgDeathNoticeList[i].szKiller[0] = 0;
	}
	else
	{
		rgDeathNoticeList[i].KillerColor = GetClientColor( killer );
		Q_strncpy( rgDeathNoticeList[i].szKiller, killer_name, MAX_PLAYER_NAME_LENGTH );
		rgDeathNoticeList[i].szKiller[MAX_PLAYER_NAME_LENGTH-1] = 0;
	}

	// Get the Victim's name
	char *victim_name = NULL;

	// If victim is -1, the killer killed a specific, non-player object (like a sentrygun)
	if((( char )victim) != -1 )
		victim_name = g_PlayerInfoList[victim].name;

	if( !victim_name )
	{
		victim_name = "";
		rgDeathNoticeList[i].szVictim[0] = 0;
	}
	else
	{
		rgDeathNoticeList[i].VictimColor = GetClientColor( victim );
		Q_strncpy( rgDeathNoticeList[i].szVictim, victim_name, MAX_PLAYER_NAME_LENGTH );
		rgDeathNoticeList[i].szVictim[MAX_PLAYER_NAME_LENGTH-1] = 0;
	}

	// Is it a non-player object kill?
	if( ((char)victim) == -1 )
	{
		rgDeathNoticeList[i].iNonPlayerKill = TRUE;

		// Store the object's name in the Victim slot (skip the d_ bit)
		Q_strcpy( rgDeathNoticeList[i].szVictim, killedwith+2 );
	}
	else
	{
		if( killer == victim || killer == 0 )
			rgDeathNoticeList[i].iSuicide = TRUE;

		if( !Q_strcmp( killedwith, "d_teammate" ))
			rgDeathNoticeList[i].iTeamKill = TRUE;
	}

	// Find the sprite in the list
	int spr = gHUD.GetSpriteIndex( killedwith );
	if( spr == -1 && !Q_strcmp( killedwith, "d_zombie_infect" ))
		spr = gHUD.GetSpriteIndex( "d_crowbar" );	// P15ci.3: the infection's hand icon is not in hud.txt: the melee icon stands in for it

	rgDeathNoticeList[i].iId = spr;

	DEATHNOTICE_DISPLAY_TIME = CVAR_GET_FLOAT( "hud_deathnotice_time" );
	rgDeathNoticeList[i].flDisplayTime = gHUD.m_flTime + DEATHNOTICE_DISPLAY_TIME;

	// P15bz.1: the console copy of the death notice (the HUD notice above is the player's) is developer-only, so the quiet real game prints nothing
	if( developer_level > DEV_NONE )
	{
		if( rgDeathNoticeList[i].iNonPlayerKill )
		{
			ConsolePrint( rgDeathNoticeList[i].szKiller );
			ConsolePrint( " killed a " );
			ConsolePrint( rgDeathNoticeList[i].szVictim );
			ConsolePrint( "\n" );
		}
		else
		{
			// record the death notice in the console
			if( rgDeathNoticeList[i].iSuicide )
			{
				ConsolePrint( rgDeathNoticeList[i].szVictim );

				if( !Q_strcmp( killedwith, "d_world" ))
				{
					ConsolePrint( " died" );
				}
				else
				{
					ConsolePrint( " killed self" );
				}
			}
			else if( rgDeathNoticeList[i].iTeamKill )
			{
				ConsolePrint( rgDeathNoticeList[i].szKiller );
				ConsolePrint( " killed his teammate " );
				ConsolePrint( rgDeathNoticeList[i].szVictim );
			}
			else
			{
				ConsolePrint( rgDeathNoticeList[i].szKiller );
				ConsolePrint( " killed " );
				ConsolePrint( rgDeathNoticeList[i].szVictim );
			}

			if( killedwith && *killedwith && (*killedwith > 13 ) && Q_strcmp( killedwith, "d_world" ) && !rgDeathNoticeList[i].iTeamKill )
			{
				ConsolePrint( " with " );

				// replace the code names with the 'real' names
				if( !Q_strcmp( killedwith+2, "egon" ))
					Q_strcpy( killedwith, "d_gluon gun" );
				if( !Q_strcmp( killedwith+2, "gauss" ))
					Q_strcpy( killedwith, "d_tau cannon" );

				ConsolePrint( killedwith+2 ); // skip over the "d_" part
			}
			ConsolePrint( "\n" );
		}
	}

	END_READ();

	return 1;
}
