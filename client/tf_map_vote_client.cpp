/*
tf_map_vote_client.cpp - Tactical Force P15ca.17: see tf_map_vote_client.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "hud.h"
#include "utils.h"
#include "tf_map_vote_client.h"
#include "tf_map_vote.h"
#include <string>
#include <vector>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace
{
#ifdef TF_DEV_TESTS
float g_scriptT0 = -1.0f;	// the test build: tf_dev_mapvote_script counts from the first TFVote after it was armed
bool g_scriptArmed = false;
#endif
int g_seq = 0;
bool g_running = false;	// a vote stage is on (the screen can be reopened)

void SetState( tf_map_vote::Stage s, float secondsLeft, int myVote, int winner, const std::vector<int> &counts )
{
	tf_map_vote::State st = { ++g_seq, s, secondsLeft, myVote, winner, counts };
	gEngfuncs.Cvar_Set( "tf_vote_state", tf_map_vote::StateText( st ).c_str());
}

int TF_MsgVote( const char *pszName, int iSize, void *pbuf )
{
	tf_map_vote::Stage s = tf_map_vote::Stage::None;
	float secs = 0.0f;
	int myVote = 0, winner = 0;
	std::vector<int> counts;
	bool strings = false;
	std::string context;
	std::vector<std::string> options;
	if( !tf_map_vote::Decode( (const unsigned char *)pbuf, iSize, s, secs, myVote, winner, counts, strings, context, options ))
	{
		gEngfuncs.Con_DPrintf( "TFVOTE client bad message size=%d\n", iSize );
		return 1;
	}
	if( strings )
	{
		std::string text = context;
		for( const std::string &o : options )
			text += ";" + o;
		gEngfuncs.Cvar_Set( "tf_vote_options", text.c_str());	// before the state: the screen rebuilds its tiles when the sequence changes
	}
#ifdef TF_DEV_TESTS
	if( g_scriptArmed && g_scriptT0 < 0.0f )
		g_scriptT0 = gEngfuncs.GetClientTime();
#endif
	SetState( s, secs, myVote, winner, counts );
	g_running = s == tf_map_vote::Stage::Play || s == tf_map_vote::Stage::Map || s == tf_map_vote::Stage::Weather || s == tf_map_vote::Stage::Show;
	gEngfuncs.Con_DPrintf( "TFVOTE client stage=%s options=%d strings=%d seconds=%.1f myVote=%d winner=%d\n", tf_map_vote::StageName( s ), (int)counts.size(), strings ? 1 : 0, secs, myVote, winner );
	if( strings && g_running )
	{
		gEngfuncs.Con_DPrintf( "TFVOTE client open screen\n" );
		gEngfuncs.pfnClientCmd( "menu_tfchat_close\n" );	// P15co.1: the vote screen replaces an open chat box
		gEngfuncs.pfnClientCmd( "menu_tfvote_ingame\n" );
	}
	return 1;
}

#ifdef TF_DEV_TESTS
// Test build: tf_dev_mapvote_script "<seconds>:<command>;<seconds>:<command>..." runs client commands at times counted from the first TFVote of the vote.
// (A cfg cannot do this: its waits sit in the command buffer ahead of the command that opens the screen, so the screen would open only when the cfg ends.)
struct Step { float at; std::string cmd; bool done; };
std::vector<Step> g_steps;

void Script_f( void )
{
	g_steps.clear();
	g_scriptT0 = -1.0f;
	g_scriptArmed = true;
	std::string all = gEngfuncs.Cmd_Argc() > 1 ? gEngfuncs.Cmd_Argv( 1 ) : "";
	size_t p = 0;
	while( p < all.size())
	{
		size_t e = all.find( ';', p );
		if( e == std::string::npos ) e = all.size();
		const std::string item = all.substr( p, e - p );
		const size_t c = item.find( ':' );
		if( c != std::string::npos )
			g_steps.push_back( { (float)atof( item.substr( 0, c ).c_str()), item.substr( c + 1 ), false } );
		p = e + 1;
	}
	gEngfuncs.Con_DPrintf( "TFVOTE script armed steps=%d\n", (int)g_steps.size());
}
#endif

void Vote_f( void )
{
	if( gEngfuncs.Cmd_Argc() < 2 )
		return;
	char cmd[32];
	snprintf( cmd, sizeof( cmd ), "tf_vote %d", atoi( gEngfuncs.Cmd_Argv( 1 )));
	gEngfuncs.pfnServerCmd( cmd );
}

void Menu_f( void )
{
	if( g_running )
	{
		gEngfuncs.Con_DPrintf( "TFVOTE client open screen\n" );
		gEngfuncs.pfnClientCmd( "menu_tfchat_close\n" );	// P15co.1: the vote screen replaces an open chat box
		gEngfuncs.pfnClientCmd( "menu_tfvote_ingame\n" );
	}
	else
		gEngfuncs.Con_Printf( "There is no vote running\n" );
}
}

void TF_MapVote_Init( void )
{
	gEngfuncs.pfnRegisterVariable( "tf_vote_state", "0 0 0 0 0", 0 );	// not archived
	gEngfuncs.pfnRegisterVariable( "tf_vote_options", "", 0 );
	gEngfuncs.pfnHookUserMsg( "TFVote", TF_MsgVote );
	gEngfuncs.pfnAddCommand( "tf_vote", Vote_f );
	gEngfuncs.pfnAddCommand( "tf_vote_menu", Menu_f );
#ifdef TF_DEV_TESTS
	gEngfuncs.pfnAddCommand( "tf_dev_mapvote_script", Script_f );
#endif
}

void TF_MapVote_VidInit( void )
{
	g_running = false;
	SetState( tf_map_vote::Stage::None, 0.0f, 0, 0, std::vector<int>());
}

void TF_MapVote_Frame( void )
{
#ifdef TF_DEV_TESTS
	if( g_scriptT0 < 0.0f )
		return;
	const float t = gEngfuncs.GetClientTime() - g_scriptT0;
	for( Step &st : g_steps )
		if( !st.done && t >= st.at )
		{
			st.done = true;
			gEngfuncs.Con_DPrintf( "TFVOTE script t=%.1f cmd=%s\n", t, st.cmd.c_str());
			gEngfuncs.pfnClientCmd( ( st.cmd + "\n" ).c_str());
		}
#endif
}
