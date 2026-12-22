/*
tf_map_vote_server.cpp - Tactical Force P15ca.17: see tf_map_vote_server.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "gamerules.h"
#include "user_messages.h"
#include "gamerules/tf_mode.h"
#include "tf_map_vote_server.h"
#include "tf_map_vote.h"
#include "tf_next_map.h"
#include "tf_create_server.h"
#include <algorithm>
#include <string>
#include <vector>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

extern DLL_GLOBAL BOOL g_fGameOver;

namespace tf_map_vote_server
{
namespace
{
using namespace tf_map_vote;
using tf_create_server::GamePlay;

cvar_t tf_map_vote_cvar = { "tf_map_vote", "1", FCVAR_SERVER };

constexpr float kSendGap = 0.25f, kRefreshGap = 1.0f;

struct State
{
	bool running = false;
	Timeline tl = { 0, 0, 0, 0 };
	Stage stage = Stage::None;	// the last stage entered
	std::vector<std::string> installed;
	std::vector<GamePlay> plays;
	GamePlay current = GamePlay::Default;
	GamePlay winnerPlay = GamePlay::Default;
	std::string winnerMap;
	std::vector<std::string> options;	// of the stage being voted
	std::string context;
	int winner = -1;	// the winning option of the stage that just closed (1-based on the wire)
	int votes[kMaxVoters + 1];	// by entity index: the option index, -1 = none
	bool gone[kMaxVoters + 1];	// disconnected during the vote
	float lastSend = 0.0f;
	bool dirty = false;
	bool early[2] = { false, false };	// the stage (play, map) closed because every human had voted
	std::string result[2];	// the winners by stage (play, map) for tf_test_mapvote check
	std::string resultWhy[2];
};
State g;
#ifdef TF_DEV_TESTS
bool g_devFreeze = false;	// tf_test_mapvote freeze / release
float g_devLastNow = 0.0f;
#endif

void ClearVotes( void )
{
	for( int i = 0; i <= kMaxVoters; i++ )
		g.votes[i] = -1;
}

bool IsBot( const CBasePlayer *pl ) { return pl && FBitSet( pl->pev->flags, FL_FAKECLIENT ); }

bool IsHuman( int i )
{
	if( i < 1 || i > kMaxVoters || i > gpGlobals->maxClients || g.gone[i] )
		return false;
	CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
	return p && p->IsPlayer() && !IsBot( p ) && FBitSet( p->pev->flags, FL_CLIENT ) && p->m_fGameHUDInitialized;	// his HUD runs: a client still loading gets the screen from InitHUD (SendState)
}

int CountHumans( int *voted )
{
	int humans = 0, v = 0;
	for( int i = 1; i <= gpGlobals->maxClients && i <= kMaxVoters; i++ )
		if( IsHuman( i ))
		{
			humans++;
			if( g.votes[i] >= 0 && g.votes[i] < (int)g.options.size())
				v++;
		}
	if( voted )
		*voted = v;
	return humans;
}

void Counts( int *counts )
{
	for( size_t k = 0; k < g.options.size() && k < (size_t)kMaxOptions; k++ )
		counts[k] = 0;
	for( int i = 1; i <= gpGlobals->maxClients && i <= kMaxVoters; i++ )
		if( IsHuman( i ) && g.votes[i] >= 0 && g.votes[i] < (int)g.options.size())
			counts[g.votes[i]]++;
}

std::string Names( const std::vector<std::string> &v )
{
	std::string s;
	for( size_t i = 0; i < v.size(); i++ )
		s += ( i ? "," : "" ) + v[i];
	return s;
}

std::vector<std::string> PlayNames( void )
{
	std::vector<std::string> n;
	for( GamePlay p : g.plays )
		n.push_back( tf_create_server::GamePlayName( p ));
	return n;
}

void SendTo( CBasePlayer *pl, Stage s, float now, bool strings )
{
	if( !pl || IsBot( pl ))
		return;
	int counts[kMaxOptions] = {};
	Counts( counts );
	float end = g.tl.showEnd;
	if( s == Stage::Play ) end = g.tl.playEnd;
	else if( s == Stage::Map ) end = g.tl.mapEnd;
	const int idx = ENTINDEX( pl->edict());
	const int mine = ( idx >= 1 && idx <= kMaxVoters && g.votes[idx] >= 0 ) ? g.votes[idx] + 1 : 0;
	unsigned char buf[192];
	const int n = (int)g.options.size();
	const int len = Encode( s, end - now, mine, g.winner >= 0 ? g.winner + 1 : 0, counts, n, strings ? &g.context : nullptr, strings ? &g.options : nullptr, buf, (int)sizeof( buf ));
	if( len < 0 )
	{
		ALERT( at_console, "TFVOTE error send stage=%s why=encode\n", StageName( s ));
		return;
	}
	MESSAGE_BEGIN( MSG_ONE, gmsgTFVote, NULL, pl->pev );
		for( int i = 0; i < len; i++ )
			WRITE_BYTE( buf[i] );
	MESSAGE_END();
}

void Broadcast( Stage s, float now, bool strings )
{
	for( int i = 1; i <= gpGlobals->maxClients && i <= kMaxVoters; i++ )
		if( IsHuman( i ))
			SendTo( (CBasePlayer *)UTIL_PlayerByIndex( i ), s, now, strings );
	g.lastSend = now;
	g.dirty = false;
}

bool MapValid( const char *map ) { return IS_MAP_VALID( (char *)map ) != 0; }

std::vector<std::string> InstalledMaps( void )
{
	std::vector<std::string> out;
	int num = 0;
	char **files = GET_FILES_LIST( "maps/*.bsp", &num, 0 );
	for( int i = 0; files && i < num; i++ )
	{
		if( !files[i] )
			continue;
		const std::string base = tf_next_map::BaseName( files[i] );
		if( base.empty() || (int)base.size() > kMaxNameChars || !MapValid( base.c_str()))
			continue;
		out.push_back( base );
	}
	return out;
}

float Roll( void ) { return RANDOM_FLOAT( 0.0f, 0.999f ); }

void EnterPlay( float now )
{
	g.options = PlayNames();
	g.context = tf_create_server::GamePlayName( g.current );
	g.winner = -1;
	ClearVotes();
	ALERT( at_console, "TFVOTE stage=play options=%s seconds=%.0f\n", Names( g.options ).c_str(), g.tl.playEnd - now );
	Broadcast( Stage::Play, now, true );
}

void Close( int slot, Stage s, const char *why )
{
	const int cur = ( s == Stage::Play ) ? (int)( std::find( g.plays.begin(), g.plays.end(), g.current ) - g.plays.begin()) : -1;
	const int currentOption = ( cur >= 0 && cur < (int)g.plays.size()) ? cur : -1;
	int votes[kMaxVoters];
	for( int i = 0; i < kMaxVoters; i++ )
		votes[i] = IsHuman( i + 1 ) ? g.votes[i + 1] : -1;
	int counts[kMaxOptions] = {};
	Counts( counts );
	const TallyResult r = Tally( votes, kMaxVoters, (int)g.options.size(), currentOption, Roll());
	std::string cs;
	for( size_t i = 0; i < g.options.size(); i++ )
		cs += ( i ? "," : "" ) + std::to_string( counts[i] );
	g.winner = r.winner;
	const std::string name = r.winner >= 0 ? g.options[r.winner] : "";
	g.result[slot] = name;
	g.resultWhy[slot] = TallyWhyName( r.why );
	ALERT( at_console, "TFVOTE close stage=%s why=%s\n", StageName( s ), why );
	ALERT( at_console, "TFVOTE result stage=%s winner=%s counts=%s why=%s\n", StageName( s ), name.c_str(), cs.c_str(), TallyWhyName( r.why ));
}

void EnterMap( float now )
{
	Close( 0, Stage::Play, g.early[0] ? "all-voted" : "time" );
	g.winnerPlay = g.winner >= 0 && g.winner < (int)g.plays.size() ? g.plays[g.winner] : g.current;
	std::vector<std::string> maps = PickMaps( g.winnerPlay, g.installed, STRING( gpGlobals->mapname ), (unsigned)RANDOM_LONG( 0, 0x7fffffff ));
	g.options = maps;
	g.context = tf_create_server::GamePlayName( g.winnerPlay );
	g.winner = -1;
	ClearVotes();
	// P15cd.1: current=shown when the map just played (it fits the winning game play) is the first option, absent when it does not suit the game play
	std::string curLower = STRING( gpGlobals->mapname ), firstLower = maps.empty() ? "" : maps[0];
	for( char &c : curLower ) c = (char)tolower( (unsigned char)c );
	for( char &c : firstLower ) c = (char)tolower( (unsigned char)c );
	ALERT( at_console, "TFVOTE stage=map options=%s seconds=%.0f current=%s\n", Names( g.options ).c_str(), g.tl.mapEnd - now, !firstLower.empty() && firstLower == curLower ? "shown" : "absent" );
	Broadcast( Stage::Map, now, true );
}

void EnterShow( float now )
{
	Close( 1, Stage::Map, g.early[1] ? "all-voted" : "time" );
	g.winnerMap = g.winner >= 0 && g.winner < (int)g.options.size() ? g.options[g.winner] : "";
	ALERT( at_console, "TFVOTE stage=show options=%s seconds=%.0f\n", g.winnerMap.c_str(), g.tl.showEnd - now );
	Broadcast( Stage::Show, now, true );
}

}

void RegisterCvars( void )
{
	CVAR_REGISTER( &tf_map_vote_cvar );
}

void Reset( void )
{
	g = State();
	ClearVotes();
	for( int i = 0; i <= kMaxVoters; i++ )
		g.gone[i] = false;
}

bool Running( void )
{
	return g.running;
}

bool Begin( float now, float holdUntil )
{
	Reset();
	if( CVAR_GET_FLOAT( "tf_map_vote" ) == 0.0f )
	{
		ALERT( at_console, "TFVOTE skip why=off\n" );
		return false;
	}
	int humans = 0;
	for( int i = 1; i <= gpGlobals->maxClients && i <= kMaxVoters; i++ )
		if( IsHuman( i ))
			humans++;
	if( humans == 0 )
	{
		ALERT( at_console, "TFVOTE skip why=no-human\n" );
		return false;
	}
	g.installed = InstalledMaps();
	g.plays = PlayOptions( g.installed );
	if( g.plays.empty())
	{
		ALERT( at_console, "TFVOTE skip why=no-option\n" );
		return false;
	}
	g.current = CurrentPlay( tf_mode::Setting());
	g.tl = MakeTimeline( now, holdUntil );
	g.running = true;
	g.stage = Stage::None;
	ALERT( at_console, "TFVOTE begin humans=%d plays=%s maps=%d current=%s resultEnd=%.1f\n", humans, Names( PlayNames()).c_str(), (int)g.installed.size(),
		tf_create_server::GamePlayName( g.current ), ResultEnd( g.tl ));
	return true;
}

FrameResult Frame( float now, Outcome &out )
{
	if( !g.running )
		return FrameResult::Finished;
#ifdef TF_DEV_TESTS
	// tf_test_mapvote freeze: the play stage does not run down (a late joiner needs time to load); release lets it go on
	if( g_devFreeze && g.stage == Stage::Play )
	{
		const float d = now - g_devLastNow;
		g.tl.playEnd += d;
		g.tl.mapEnd += d;
		g.tl.showEnd += d;
	}
	g_devLastNow = now;
#endif
	// an early close: every human has voted
	if(( g.stage == Stage::Play || g.stage == Stage::Map ) && now < ( g.stage == Stage::Play ? g.tl.playEnd : g.tl.mapEnd ))
	{
		int voted = 0;
		const int humans = CountHumans( &voted );
		const float end = g.stage == Stage::Play ? g.tl.playEnd : g.tl.mapEnd;
		const float e = EarlyClose( end, now, humans, voted );
		if( e < end )
		{
			CloseStage( g.tl, g.stage, e );
			g.early[g.stage == Stage::Play ? 0 : 1] = true;
			Broadcast( g.stage, now, false );	// the new end
		}
	}
	const Stage cur = StageAt( g.tl, now );
	while( g.stage < cur )
	{
		g.stage = (Stage)( (int)g.stage + 1 );
		switch( g.stage )
		{
		case Stage::Play: EnterPlay( now ); break;
		case Stage::Map: EnterMap( now ); break;
		case Stage::Show: EnterShow( now ); break;
		default: break;
		}
	}
	if(( g.stage == Stage::Play || g.stage == Stage::Map || g.stage == Stage::Show ) && ( ( g.dirty && now >= g.lastSend + kSendGap ) || now >= g.lastSend + kRefreshGap ))
		Broadcast( g.stage, now, false );
	if( cur != Stage::Finished )
		return FrameResult::Running;
	out.map = g.winnerMap;
	out.setMode = g.winnerPlay != g.current;
	out.tfMode = tf_create_server::ModeSetting( tf_create_server::ModeFor( g.winnerPlay ));
	ALERT( at_console, "TFVOTE finished map=%s play=%s\n", out.map.c_str(), tf_create_server::GamePlayName( g.winnerPlay ));
	g.running = false;
	return FrameResult::Finished;
}

// one vote (the command and the test build share it); true = counted
bool TryVote( CBasePlayer *pl, int option )
{
	const int idx = pl ? ENTINDEX( pl->edict()) : 0;
	const bool open = g.running && ( g.stage == Stage::Play || g.stage == Stage::Map ) && gpGlobals->time < ( g.stage == Stage::Play ? g.tl.playEnd : g.tl.mapEnd );
	const char *why = nullptr;
	if( !pl || IsBot( pl ))
		why = "bot";
	else if( !open )
		why = "closed";
	else if( option < 1 || option > (int)g.options.size() || idx < 1 || idx > kMaxVoters )
		why = "range";
	if( why )
	{
		ALERT( at_console, "TFVOTE refuse player=%d why=%s\n", idx, why );
		return false;
	}
	g.votes[idx] = option - 1;
	g.dirty = true;
	ALERT( at_console, "TFVOTE vote player=%d stage=%s option=%d\n", idx, StageName( g.stage ), option );
	return true;
}

bool ClientCommand( CBasePlayer *pl, const char *cmd )
{
	if( !cmd || strcmp( cmd, "tf_vote" ))
		return false;
	TryVote( pl, CMD_ARGC() > 1 ? atoi( CMD_ARGV( 1 )) : 0 );
	return true;
}

void SendState( CBasePlayer *pl )
{
	if( !pl )
		return;
	const int idx = ENTINDEX( pl->edict());
	if( idx >= 1 && idx <= kMaxVoters )
		g.gone[idx] = false;	// a new client in a slot that was left during the vote
	if( !g.running || ( g.stage != Stage::Play && g.stage != Stage::Map && g.stage != Stage::Show ))
		return;
	ALERT( at_console, "TFVOTE state player=%d stage=%s\n", idx, StageName( g.stage ));
	SendTo( pl, g.stage, gpGlobals->time, true );
}

void OnDisconnect( CBasePlayer *pl )
{
	if( !pl )
		return;
	const int idx = ENTINDEX( pl->edict());
	if( idx < 1 || idx > kMaxVoters )
		return;
	g.gone[idx] = true;
	if( g.votes[idx] >= 0 )
	{
		g.votes[idx] = -1;
		g.dirty = true;
	}
}

#ifdef TF_DEV_TESTS
namespace
{
int g_pass, g_fail;
float g_endAfter = -1.0f, g_connectAt = -1.0f;	// tf_test_mapvote on_connect

void Report( const char *stage, bool ok, const char *what )
{
	ALERT( at_console, "TFMAPVOTETEST %s: %s %s\n", stage, ok ? "ok" : "FAIL", what );
	( ok ? g_pass : g_fail )++;
}

void Cmd_Test_f( void )
{
	const char *a = CMD_ARGC() > 1 ? CMD_ARGV( 1 ) : "";
	if( !strcmp( a, "start" ))
	{
		if( g_pGameRules && g_pGameRules->IsMultiplayer() && !g_fGameOver )
			g_pGameRules->EndMultiplayerGame();
		else
			Report( "start", false, "needs a running multiplayer match" );
	}
	else if( !strcmp( a, "on_connect" ))
	{
		g_endAfter = CMD_ARGC() > 2 ? (float)atof( CMD_ARGV( 2 )) : 5.0f;
		g_connectAt = -1.0f;
		ALERT( at_console, "TFMAPVOTETEST on_connect armed after=%.1f\n", g_endAfter );
	}
	else if( !strcmp( a, "freeze" ) || !strcmp( a, "release" ))
	{
		g_devFreeze = !strcmp( a, "freeze" );
		ALERT( at_console, "TFMAPVOTETEST %s\n", a );
	}
	else if( !strcmp( a, "vote" ))
	{
		const bool ok = TryVote( (CBasePlayer *)UTIL_PlayerByIndex( 1 ), CMD_ARGC() > 2 ? atoi( CMD_ARGV( 2 )) : 0 );
		Report( "vote", ok, "the host votes" );
	}
	else if( !strcmp( a, "check" ))
	{
		const int slot = ( CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 2 ), "map" )) ? 1 : 0;
		const char *want = CMD_ARGC() > 3 ? CMD_ARGV( 3 ) : "";
		Report( slot ? "map" : "play", !stricmp( g.result[slot].c_str(), want ), UTIL_VarArgs( "expected=%s got=%s why=%s", want, g.result[slot].c_str(), g.resultWhy[slot].c_str()));
	}
	else if( !strcmp( a, "ties" ))
	{
		int v1[4] = { 0, 1, -1, -1 };
		TallyResult r = Tally( v1, 4, 3, 1, 0.0f );
		Report( "ties", r.winner == 1 && r.why == TallyWhy::TieCurrent, "tie with the current option keeps it" );
		r = Tally( v1, 4, 3, -1, 0.99f );
		Report( "ties", r.winner == 1 && r.why == TallyWhy::TieRandom, "tie without the current option, roll 0.99" );
		r = Tally( v1, 0, 3, -1, 0.0f );
		Report( "ties", r.why == TallyWhy::NoneRandom && r.winner == 0, "no votes, stage 2" );
		r = Tally( v1, 0, 3, 2, 0.5f );
		Report( "ties", r.why == TallyWhy::NoneCurrent && r.winner == 2, "no votes, stage 1 keeps the current play" );
	}
	else if( !strcmp( a, "status" ))
	{
		ALERT( at_console, "TFMAPVOTETEST status running=%d stage=%s options=%s play=%s map=%s\n", g.running ? 1 : 0, StageName( g.stage ), Names( g.options ).c_str(), g.result[0].c_str(), g.result[1].c_str());
	}
	else
		ALERT( at_console, "tf_test_mapvote <start|vote n|check play|map winner|ties|status>\n" );
	ALERT( at_console, "TFMAPVOTETEST summary passed=%d failed=%d\n", g_pass, g_fail );
}

void Cmd_BotsVote_f( void )
{
	const int option = CMD_ARGC() > 1 ? atoi( CMD_ARGV( 1 )) : 1;
	int tried = 0, accepted = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || !IsBot( p ))
			continue;
		tried++;
		if( TryVote( p, option ))
			accepted++;
	}
	Report( "bots", accepted == 0, UTIL_VarArgs( "bots tried=%d option=%d accepted=%d", tried, option, accepted ));
}
}

void DevOnConnect( edict_s *ent )
{
	if( g_endAfter < 0.0f || g_connectAt >= 0.0f || !ent || FBitSet( ent->v.flags, FL_FAKECLIENT ) || ENTINDEX( ent ) <= 1 )
		return;
	g_connectAt = gpGlobals->time;
	ALERT( at_console, "TFMAPVOTETEST on_connect player=%d at=%.1f\n", ENTINDEX( ent ), g_connectAt );
}

void DevFrame( void )
{
	if( g_endAfter < 0.0f || g_connectAt < 0.0f || gpGlobals->time < g_connectAt + g_endAfter )
		return;
	g_endAfter = g_connectAt = -1.0f;
	if( g_pGameRules && g_pGameRules->IsMultiplayer() && !g_fGameOver )
		g_pGameRules->EndMultiplayerGame();
}

void RegisterDevCommands( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_mapvote", Cmd_Test_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_mapvote_bots_vote", Cmd_BotsVote_f );
}
#endif
}
