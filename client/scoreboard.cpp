/***
*
*	Copyright (c) 1999, Valve LLC. All rights reserved.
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
// Scoreboard.cpp
//
// implementation of CHudScoreboard class
//

#include "hud.h"
#include "utils.h"
#include "parsemsg.h"
#include "tf_teams.h"
#include "tf_tdm_rules.h"
#include "tf_game_mode.h"
#include "tf_vip_rules.h"
#include "hud_panels.h"
#include "tf_zombie_hud.h"
#include "tf_survivor_rules.h"

// P15s: both team modes (bomb defuse, team deathmatch) use the two fixed team rows and the team colours
static bool TeamMode( void ) { return tf_game_mode::HasTeams( (tf_game_mode::Mode)gHUD.m_tfMode ); }
// P15ci.1: the two team rows in the order they are listed (the Special Force slot first); a Zombie match names its sides Human (the Special Force slot) and Zombie (the Rebel slot)
static const char *const *TeamRowNames( void )
{
	static const char *const normal[] = { "Special Force", "Rebel" };
	static const char *const zombie[] = { "Human", "Zombie" };
	return gHUD.m_tfMode == (int)tf_game_mode::Mode::Zombie ? zombie : normal;
}

// P15cr.4 (A7): the Human row of a Survivor round reads "Survivor"; the team name on the wire stays "Human"
static const char *RowLabel( const char *wireName )
{
	if( gHUD.m_tfMode == (int)tf_game_mode::Mode::Zombie && tf_zombie_hud::RoundKind() == 1 && !Q_stricmp( wireName, "Human" ))
		return tf_survivor_rules::SideLabel( tf_zombie_rules::kHumanTeam, tf_zombie_type::RoundKind::Survivor );
	if( gHUD.m_tfMode == (int)tf_game_mode::Mode::Zombie && tf_zombie_hud::RoundKind() == 2 && !Q_stricmp( wireName, "Zombie" ))	// P15cs.1: the Zombie row of a Nemesis round reads "Nemesis"
		return tf_survivor_rules::SideLabel( tf_zombie_rules::kZombieTeam, tf_zombie_type::RoundKind::Nemesis );
	return wireName;
}

hud_player_info_t		g_PlayerInfoList[MAX_PLAYERS+1];	// player info from the engine
extra_player_info_t		g_PlayerExtraInfo[MAX_PLAYERS+1];	// additional player info sent directly to the client dll
team_info_t		g_TeamInfo[MAX_TEAMS+1];

DECLARE_COMMAND( m_Scoreboard, ShowScores );
DECLARE_COMMAND( m_Scoreboard, HideScores );

DECLARE_MESSAGE( m_Scoreboard, ScoreInfo );
DECLARE_MESSAGE( m_Scoreboard, TeamInfo );
DECLARE_MESSAGE( m_Scoreboard, TeamScore );

int CHudScoreboard :: Init( void )
{
	gHUD.AddHudElem( this );

	// Hook messages & commands here
	// +showscores / -showscores are handled in input.cpp, so IN_SCORE reaches the server

	HOOK_MESSAGE( ScoreInfo );
	HOOK_MESSAGE( TeamScore );
	HOOK_MESSAGE( TeamInfo );

	InitHUDData();

	return 1;
}

int CHudScoreboard :: VidInit( void )
{
	return 1;
}

void CHudScoreboard :: InitHUDData( void )
{
	m_iLastKilledBy = 0;
	m_fLastKillTime = 0;
	m_iPlayerNum = 0;
	m_iNumTeams = 0;

	m_iFlags &= ~HUD_ACTIVE;  // starts out inactive
	m_iFlags |= HUD_INTERMISSION; // is always drawn during an intermission

	memset( g_PlayerExtraInfo, 0, sizeof g_PlayerExtraInfo );
	memset( g_TeamInfo, 0, sizeof g_TeamInfo );
}

/* 
The scoreboard
We have a minimum width of 1-320 - we could have the field widths scale with it?
*/

// X positions
// relative to the side of the scoreboard
#define NAME_RANGE_MIN  	20
#define NAME_RANGE_MAX  	145
#define KILLS_RANGE_MIN 	130
#define KILLS_RANGE_MAX 	170
#define DIVIDER_POS		180
#define DEATHS_RANGE_MIN  	185
#define DEATHS_RANGE_MAX  	210
#define PING_RANGE_MIN	245
#define PING_RANGE_MAX	295
#define SCOREBOARD_WIDTH 	320

// Y positions
#define ROW_GAP		13
#define ROW_RANGE_MIN	HUD_ScoreboardTop()	// P15y: 15, or below the top-centre score display in team deathmatch and free-for-all
#define ROW_RANGE_MAX	( ScreenHeight - 50 )

int CHudScoreboard :: Draw( float fTime )
{
	int i, j;
	if( !IsVisible() || gEngfuncs.pfnGetCvarFloat( "tf_loadout_screen_open" ) != 0.0f )	// P15da.3: not under the in-game loadout screen
		return 1;

	GetAllPlayersInfo();

	// just sort the list on the fly
	// list is sorted first by frags, then by deaths
	float list_slot = 0;
	int xpos_rel = (ScreenWidth - SCOREBOARD_WIDTH) / 2;

	// print the heading line
	int ypos = ROW_RANGE_MIN + (list_slot * ROW_GAP);
	int xpos = NAME_RANGE_MIN + xpos_rel;

	if( !gHUD.m_Teamplay ) 
		gHUD.DrawHudString( xpos, ypos, NAME_RANGE_MAX + xpos_rel, gHUD.m_tfMode == (int)tf_game_mode::Mode::FreeForAll ? "Free for all" : "Player", gHUD.m_color.r, gHUD.m_color.g, gHUD.m_color.b );
	else
		gHUD.DrawHudString( xpos, ypos, NAME_RANGE_MAX + xpos_rel, "Teams", gHUD.m_color.r, gHUD.m_color.g, gHUD.m_color.b );

	gHUD.DrawHudStringReverse( KILLS_RANGE_MAX + xpos_rel, ypos, 0, "frags", gHUD.m_color.r, gHUD.m_color.g, gHUD.m_color.b );
	gHUD.DrawHudString( DIVIDER_POS + xpos_rel, ypos, ScreenWidth, "/", gHUD.m_color.r, gHUD.m_color.g, gHUD.m_color.b );
	gHUD.DrawHudString( DEATHS_RANGE_MIN + xpos_rel + 5, ypos, ScreenWidth, "deaths", gHUD.m_color.r, gHUD.m_color.g, gHUD.m_color.b );
	gHUD.DrawHudString( PING_RANGE_MAX + xpos_rel - 35, ypos, ScreenWidth, "ping", gHUD.m_color.r, gHUD.m_color.g, gHUD.m_color.b );

	list_slot += 1.2f;
	ypos = ROW_RANGE_MIN + (list_slot * ROW_GAP);
	xpos = NAME_RANGE_MIN + xpos_rel;
	FillRGBA( xpos - 5, ypos, PING_RANGE_MAX - 5, 1, gHUD.m_color.r, gHUD.m_color.g, gHUD.m_color.b, 255 );  // draw the seperator line
	
	list_slot += 0.8f;

	if( !gHUD.m_Teamplay )
	{
		// it's not teamplay,  so just draw a simple player list
		DrawPlayers( xpos_rel, list_slot );
		return 1;
	}

	// P15h: bomb defuse always lists both teams (an empty team still shows its wins), where HL hides a team with no player: make sure both rows exist
	if( TeamMode() )
	{
		const char *const *names = TeamRowNames();
		for( int n = 0; n < 2; n++ )
		{
			int slot = 0, freeSlot = 0;
			for( i = 1; i <= m_iNumTeams; i++ )
			{
				if( !Q_stricmp( g_TeamInfo[i].name, names[n] ))
				{
					slot = i;
					break;
				}
				if( !freeSlot && g_TeamInfo[i].name[0] == '\0' )
					freeSlot = i;
			}
			if( slot )
				continue;
			slot = freeSlot ? freeSlot : ( m_iNumTeams < MAX_TEAMS ? ++m_iNumTeams : 0 );
			if( !slot )
				continue;
			memset( &g_TeamInfo[slot], 0, sizeof( team_info_t ));
			Q_strncpy( g_TeamInfo[slot].name, names[n], MAX_TEAM_NAME );
		}
	}

	// clear out team scores
	for( i = 1; i <= m_iNumTeams; i++ )
	{
		if( !g_TeamInfo[i].scores_overriden )
			g_TeamInfo[i].frags = g_TeamInfo[i].deaths = 0;
		g_TeamInfo[i].ping = g_TeamInfo[i].packetloss = 0;
		g_TeamInfo[i].ownteam = FALSE;	// P15c: set below by the local player's own team only (it used to be overwritten by every player)
	}

	// recalc the team scores, then draw them
	for( i = 1; i < MAX_PLAYERS; i++ )
	{
		if( g_PlayerInfoList[i].name == NULL )
			continue; // empty player slot, skip

		if( g_PlayerExtraInfo[i].teamname[0] == 0 )
			continue; // skip over players who are not in a team

		// find what team this player is in
		for( j = 1; j <= m_iNumTeams; j++ )
		{
			if( !Q_stricmp( g_PlayerExtraInfo[i].teamname, g_TeamInfo[j].name ))
				break;
		}

		if( j > m_iNumTeams )  // player is not in a team, skip to the next guy
			continue;

		if( !g_TeamInfo[j].scores_overriden )
		{
			g_TeamInfo[j].frags += g_PlayerExtraInfo[i].frags;
			g_TeamInfo[j].deaths += g_PlayerExtraInfo[i].deaths;
		}

		g_TeamInfo[j].ping += g_PlayerInfoList[i].ping;
		g_TeamInfo[j].packetloss += g_PlayerInfoList[i].packetloss;

		if( g_PlayerInfoList[i].thisplayer )
			g_TeamInfo[j].ownteam = TRUE;
	}

	// find team ping/packetloss averages
	for( i = 1; i <= m_iNumTeams; i++ )
	{
		g_TeamInfo[i].already_drawn = FALSE;

		if( g_TeamInfo[i].players > 0 )
		{
			g_TeamInfo[i].ping /= g_TeamInfo[i].players;  // use the average ping of all the players in the team as the teams ping
			g_TeamInfo[i].packetloss /= g_TeamInfo[i].players;  // use the average ping of all the players in the team as the teams ping
		}
	}

	// Draw the teams
	while( 1 )
	{
		int highest_frags = -99999; int lowest_deaths = 99999;
		int best_team = 0;

		for( i = 1; i <= m_iNumTeams; i++ )
		{
			if( g_TeamInfo[i].players < 0 )
				continue;

			if( !g_TeamInfo[i].already_drawn && g_TeamInfo[i].frags >= highest_frags )
			{
				if( g_TeamInfo[i].frags > highest_frags || g_TeamInfo[i].deaths < lowest_deaths )
				{
					best_team = i;
					lowest_deaths = g_TeamInfo[i].deaths;
					highest_frags = g_TeamInfo[i].frags;
				}
			}
		}

		// P15c: bomb defuse lists Special Force first, then Rebel (by name, whatever their frags)
		if( TeamMode() )
		{
			const char *const *order = TeamRowNames();
			best_team = 0;
			for( int o = 0; o < 2 && !best_team; o++ )
				for( i = 1; i <= m_iNumTeams; i++ )
					if( tf_teams::ShowTeamRow( true, g_TeamInfo[i].name, g_TeamInfo[i].players ) && !g_TeamInfo[i].already_drawn && !Q_stricmp( g_TeamInfo[i].name, order[o] ))
					{
						best_team = i;
						break;
					}
		}

		// draw the best team on the scoreboard
		if( !best_team ) break;

		// draw out the best team
		team_info_t *team_info = &g_TeamInfo[best_team];

		ypos = ROW_RANGE_MIN + (list_slot * ROW_GAP);

		// check we haven't drawn too far down
		if( ypos > ROW_RANGE_MAX )  // don't draw to close to the lower border
			break;

		xpos = NAME_RANGE_MIN + xpos_rel;
		int r = 255, g = 225, b = 55; // draw the stuff kinda yellowish
		if( TeamMode() )
		{
			// P15ca.4: the score display colours (Rebel red, Special Force blue), the same as the kill feed
			tf_tdm_rules::Rgb tc;
			if( tf_tdm_rules::HudColourForTeamName( team_info->name, tc )) { r = tc.r; g = tc.g; b = tc.b; }
		}
		
		if( team_info->ownteam ) // if it is their team, draw the background different color
		{
			// overlay the background in blue,  then draw the score text over it
			// P15c: in bomb defuse a light grey, so the team colours stay readable on it
			if( TeamMode() )
				FillRGBA( NAME_RANGE_MIN + xpos_rel - 5, ypos, PING_RANGE_MAX - 5, ROW_GAP, 255, 255, 255, 35 );
			else
				FillRGBA( NAME_RANGE_MIN + xpos_rel - 5, ypos, PING_RANGE_MAX - 5, ROW_GAP, 0, 0, 255, 70 );
		}

		// draw their name (left to right)
		gHUD.DrawHudString( xpos, ypos, NAME_RANGE_MAX + xpos_rel, (char *)RowLabel( team_info->name ), r, g, b );

		// draw kills (right to left)
		xpos = KILLS_RANGE_MAX + xpos_rel;
		// P15s: a team deathmatch row shows the team score (the team kills, from TFRound) where HL shows the frag sum
		int shownKills = team_info->frags;
		if( gHUD.m_tfMode == (int)tf_game_mode::Mode::TeamDeathmatch )
		{
			if( !Q_stricmp( team_info->name, "Rebel" )) shownKills = gHUD.m_tfWins[1];
			else if( !Q_stricmp( team_info->name, "Special Force" )) shownKills = gHUD.m_tfWins[2];
		}
		gHUD.DrawHudNumberString( xpos, ypos, KILLS_RANGE_MIN + xpos_rel, shownKills, r, g, b );

		// draw divider
		xpos = DIVIDER_POS + xpos_rel;
		gHUD.DrawHudString( xpos, ypos, xpos + 20, "/", r, g, b );

		// draw deaths
		xpos = DEATHS_RANGE_MAX + xpos_rel;
		gHUD.DrawHudNumberString( xpos, ypos, DEATHS_RANGE_MIN + xpos_rel, team_info->deaths, r, g, b );

		// draw ping
		// draw ping & packetloss
		static char buf[64];
		Q_snprintf( buf, sizeof( buf ), "%d", team_info->ping );
		xpos = ((PING_RANGE_MAX - PING_RANGE_MIN) / 2) + PING_RANGE_MIN + xpos_rel + 25;
		r = gHUD.m_color.r;
		g = gHUD.m_color.g;
		b = gHUD.m_color.b;
		// P15f: a team row of bomb defuse shows the round wins of the team in the ping column (the team's average ping is of no use there)
		if( tf_game_mode::PlaysTeamRounds( (tf_game_mode::Mode)gHUD.m_tfMode ))	// P15az.7: bomb defuse and team rounds
		{
			const int t = (int)tf_teams::FromDisplayName( team_info->name );	// P15ci.1: Zombie is the Rebel slot, Human the Special Force slot
			if( t )
			{
				Q_snprintf( buf, sizeof( buf ), "%d %s", gHUD.m_tfWins[t], gHUD.m_tfWins[t] == 1 ? "win" : "wins" );
				xpos = PING_RANGE_MAX + xpos_rel - 5;
				tf_tdm_rules::Rgb tc;
				if( tf_tdm_rules::HudColourForTeamName( team_info->name, tc )) { r = tc.r; g = tc.g; b = tc.b; }
			}
		}
		gHUD.DrawHudStringReverse( xpos, ypos, xpos - 70, buf, r, g, b );
#if 0
		// Packetloss removed on Kelly 'shipping nazi' Bailey's orders
		Q_snprintf( buf, sizeof( buf ), " %d", team_info->packetloss );
		gHUD.DrawHudString( xpos, ypos, xpos+50, buf, r, g, b );
#endif
		team_info->already_drawn = TRUE;  // set the already_drawn to be TRUE, so this team won't get drawn again
		list_slot++;

		// draw all the players that belong to this team, indented slightly
		list_slot = DrawPlayers( xpos_rel, list_slot, 10, team_info->name );
	}

	// draw all the players who are not in a team
	list_slot += 0.5;
	DrawPlayers( xpos_rel, list_slot, 0, "" );

	return 1;
}

// returns the ypos where it finishes drawing
int CHudScoreboard :: DrawPlayers( int xpos_rel, float list_slot, int nameoffset, char *team )
{
	// draw the players, in order,  and restricted to team if set
	while( 1 )
	{
		// Find the top ranking player
		int highest_frags = -99999;	int lowest_deaths = 99999;
		int best_player = 0;

		for( int i = 1; i < MAX_PLAYERS; i++ )
		{
			if( g_PlayerInfoList[i].name && g_PlayerExtraInfo[i].frags >= highest_frags )
			{
				if(!( team && Q_stricmp( g_PlayerExtraInfo[i].teamname, team )))  // make sure it is the specified team
				{
					extra_player_info_t *pl_info = &g_PlayerExtraInfo[i];

					if( pl_info->frags > highest_frags || pl_info->deaths < lowest_deaths )
					{
						best_player = i;
						lowest_deaths = pl_info->deaths;
						highest_frags = pl_info->frags;
					}
				}
			}
		}

		if( !best_player )
			break;

		// draw out the best player
		hud_player_info_t *pl_info = &g_PlayerInfoList[best_player];

		int ypos = ROW_RANGE_MIN + (list_slot * ROW_GAP);

		// check we haven't drawn too far down
		if( ypos > ROW_RANGE_MAX )  // don't draw to close to the lower border
			break;

		int xpos = NAME_RANGE_MIN + xpos_rel;
		int r = 255, g = 255, b = 255;

		if( best_player == m_iLastKilledBy && m_fLastKillTime && m_fLastKillTime > gHUD.m_flTime )
		{
			if( pl_info->thisplayer )
			{
				// green is the suicide color? i wish this could do grey...
				FillRGBA( NAME_RANGE_MIN + xpos_rel - 5, ypos, PING_RANGE_MAX - 5, ROW_GAP, 80, 155, 0, 70 );
			}
			else
			{
				// Highlight the killers name - overlay the background in red,  then draw the score text over it
				FillRGBA( NAME_RANGE_MIN + xpos_rel - 5, ypos, PING_RANGE_MAX - 5, ROW_GAP, 255, 0, 0, (15.0f * (float)(m_fLastKillTime - gHUD.m_flTime )));
			}
		}
		else if( pl_info->thisplayer ) // if it is their name, draw it a different color
		{
			// overlay the background in blue,  then draw the score text over it
			FillRGBA( NAME_RANGE_MIN + xpos_rel - 5, ypos, PING_RANGE_MAX - 5, ROW_GAP, 0, 0, 255, 70 );
		}

		// draw their name (left to right)
		gHUD.DrawHudString( xpos + nameoffset, ypos, NAME_RANGE_MAX + xpos_rel, pl_info->name, r, g, b );

		// P15ba.5: the VIP marker, right-aligned just left of the kills column; P15ch.1: and DEAD for a dead player (nearest the frags; VIP left of it)
		{
			tf_player_marks::Tag tags[2];
			const int nTags = tf_player_marks::RowTags( tf_vip_rules::ShowsVipMarker( gHUD.m_tfMode, gHUD.m_tfVipIndex, best_player ),
				tf_player_marks::ShowsDeadTag( gHUD.m_PlayerMarks.Marks(), best_player ), tags );
			int tagRight = KILLS_RANGE_MIN + xpos_rel - 8;
			for( int t = 0; t < nTags; t++ )
			{
				const bool dead = tags[t] == tf_player_marks::Tag::Dead;
				char *text = dead ? (char *)"DEAD" : (char *)"VIP";
				int width = 0;
				for( const unsigned char *c = (const unsigned char *)text; *c; c++ ) width += gHUD.m_scrinfo.charWidths[*c];
				if( dead ) gHUD.DrawHudStringReverse( tagRight, ypos, tagRight - 60, text, 200, 60, 60 );	// dim red
				else gHUD.DrawHudStringReverse( tagRight, ypos, tagRight - 40, text, 255, 160, 0 );	// amber (the stock RGB_YELLOWISH, 255 160 0)
				tagRight -= width + 4;
			}
		}

		// draw kills (right to left)
		xpos = KILLS_RANGE_MAX + xpos_rel;
		gHUD.DrawHudNumberString( xpos, ypos, KILLS_RANGE_MIN + xpos_rel, g_PlayerExtraInfo[best_player].frags, r, g, b );

		// draw divider
		xpos = DIVIDER_POS + xpos_rel;
		gHUD.DrawHudString( xpos, ypos, xpos + 20, "/", r, g, b );

		// draw deaths
		xpos = DEATHS_RANGE_MAX + xpos_rel;
		gHUD.DrawHudNumberString( xpos, ypos, DEATHS_RANGE_MIN + xpos_rel, g_PlayerExtraInfo[best_player].deaths, r, g, b );

		// draw ping & packetloss
		static char buf[64];
		Q_snprintf( buf, sizeof( buf ), "%d", g_PlayerInfoList[best_player].ping );
		xpos = ((PING_RANGE_MAX - PING_RANGE_MIN) / 2) + PING_RANGE_MIN + xpos_rel + 25;
		gHUD.DrawHudStringReverse( xpos, ypos, xpos - 50, buf, r, g, b );
#if 0		
		// Packetloss removed on Kelly 'shipping nazi' Bailey's orders
		if( g_PlayerInfoList[best_player].packetloss >= 63 )
		{
			UnpackRGB( r, g, b, RGB_REDISH );
			Q_snprintf( buf, sizeof( buf ), " !!!!" );
		}
		else
		{
			Q_snprintf( buf, sizeof( buf ), " %d", g_PlayerInfoList[best_player].packetloss );
		}
		gHUD.DrawHudString( xpos, ypos, xpos+50, buf, r, g, b );
#endif
		pl_info->name = NULL;  // set the name to be NULL, so this client won't get drawn again
		list_slot++;
	}
	return list_slot;
}

void CHudScoreboard :: GetAllPlayersInfo( void )
{
	for( int i = 1; i < MAX_PLAYERS; i++ )
	{
		GetPlayerInfo( i, &g_PlayerInfoList[i] );

		if( g_PlayerInfoList[i].thisplayer )
			m_iPlayerNum = i;  // !!!HACK: this should be initialized elsewhere... maybe gotten from the engine
	}
}

int CHudScoreboard :: MsgFunc_ScoreInfo( const char *pszName, int iSize, void *pbuf )
{
	m_iFlags |= HUD_ACTIVE;

	BEGIN_READ( pszName, pbuf, iSize );

	short cl = READ_BYTE();
	short frags = READ_SHORT();
	short deaths = READ_SHORT();
	short playerclass = READ_SHORT();
	short teamnumber = READ_SHORT();

	if( cl > 0 && cl <= MAX_PLAYERS )
	{
		g_PlayerExtraInfo[cl].frags = frags;
		g_PlayerExtraInfo[cl].deaths = deaths;
		g_PlayerExtraInfo[cl].playerclass = playerclass;
		g_PlayerExtraInfo[cl].teamnumber = teamnumber;

		// don't go bellow 0!
		if( g_PlayerExtraInfo[cl].teamnumber < 0 )
			g_PlayerExtraInfo[cl].teamnumber = 0;
	}

	END_READ();

	return 1;
}

// Message handler for TeamInfo message
// accepts two values:
// byte: client number
// string: client team name
int CHudScoreboard :: MsgFunc_TeamInfo( const char *pszName, int iSize, void *pbuf )
{
	int i, j;
	BEGIN_READ( pszName, pbuf, iSize );
	short cl = READ_BYTE();
	
	if( cl > 0 && cl <= MAX_PLAYERS )
	{
		// set the players team
		Q_strncpy( g_PlayerExtraInfo[cl].teamname, READ_STRING(), MAX_TEAM_NAME );
	}

	// rebuild the list of teams

	// clear out player counts from teams
	for( i = 1; i <= m_iNumTeams; i++ )
	{
		g_TeamInfo[i].players = 0;
	}

	// rebuild the team list
	GetAllPlayersInfo();

	m_iNumTeams = 0;

	for( i = 1; i < MAX_PLAYERS; i++ )
	{
		if( g_PlayerInfoList[i].name == NULL )
			continue;

		if( g_PlayerExtraInfo[i].teamname[0] == 0 )
			continue; // skip over players who are not in a team

		// is this player in an existing team?
		for( j = 1; j <= m_iNumTeams; j++ )
		{
			if( g_TeamInfo[j].name[0] == '\0' )
				break;

			if( !Q_stricmp( g_PlayerExtraInfo[i].teamname, g_TeamInfo[j].name ) )
				break;
		}

		if( j > m_iNumTeams )
		{
			// they aren't in a listed team, so make a new one
			// search through for an empty team slot
			for( int j = 1; j <= m_iNumTeams; j++ )
			{
				if( g_TeamInfo[j].name[0] == '\0' )
					break;
			}

			m_iNumTeams = Q_max( j, m_iNumTeams );
			Q_strncpy( g_TeamInfo[j].name, g_PlayerExtraInfo[i].teamname, MAX_TEAM_NAME );
			g_TeamInfo[j].players = 0;
		}

		g_TeamInfo[j].players++;
	}

	// clear out any empty teams
	for( i = 1; i <= m_iNumTeams; i++ )
	{
		if( g_TeamInfo[i].players < 1 )
			memset( &g_TeamInfo[i], 0, sizeof( team_info_t ));
	}

	END_READ();

	return 1;
}

// Message handler for TeamScore message
// accepts three values:
// string: team name
// short: teams kills
// short: teams deaths 
// if this message is never received, then scores will simply be the combined totals of the players.
int CHudScoreboard :: MsgFunc_TeamScore( const char *pszName, int iSize, void *pbuf )
{
	int i;
	BEGIN_READ( pszName, pbuf, iSize );

	char *TeamName = READ_STRING();

	// find the team matching the name
	for( i = 1; i <= m_iNumTeams; i++ )
	{
		if( !Q_stricmp( TeamName, g_TeamInfo[i].name ))
			break;
	}

	if( i > m_iNumTeams )
		return 1;

	// use this new score data instead of combined player scores
	g_TeamInfo[i].scores_overriden = TRUE;
	g_TeamInfo[i].frags = READ_SHORT();
	g_TeamInfo[i].deaths = READ_SHORT();

	END_READ();
	
	return 1;
}

void CHudScoreboard :: DeathMsg( int killer, int victim )
{
	// if we were the one killed,  or the world killed us, set the scoreboard to indicate suicide
	if( victim == m_iPlayerNum || killer == 0 )
	{
		m_iLastKilledBy = killer ? killer : m_iPlayerNum;
		m_fLastKillTime = gHUD.m_flTime + 10;	// display who we were killed by for 10 seconds

		if( killer == m_iPlayerNum )
			m_iLastKilledBy = m_iPlayerNum;
	}
}

void CHudScoreboard :: UserCmd_ShowScores( void )
{
	m_iShowscoresHeld = TRUE;
}

void CHudScoreboard :: UserCmd_HideScores( void )
{
	m_iShowscoresHeld = FALSE;
}

bool CHudScoreboard::IsVisible() const
{
	if (m_iShowscoresHeld || ( gHUD.m_Health.m_iHealth <= 0 && gHUD.m_iObserverMode == 0 ) || gHUD.m_iIntermission)
		return true;
	else
		return false;
}
