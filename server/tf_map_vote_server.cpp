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
#include "tf_weather_server.h"
#include "tf_weather_choice.h"
#include <algorithm>
#include <string>
#include <vector>
#include <math.h>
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
	Timeline tl = { 0, 0, 0, 0, 0 };
	Stage stage = Stage::None;	// the last stage entered (compare with Order(), never < or >)
	std::vector<std::string> installed;
	std::vector<GamePlay> plays;
	GamePlay current = GamePlay::Default;
	GamePlay winnerPlay = GamePlay::Default;
	std::string winnerMap;
	std::vector<std::string> options;	// of the stage being voted
	std::string context;
	int winner = -1;	// the winning option of the stage that just closed (1-based on the wire)
	int votes[kMaxVoters + 1];	// by entity index: the option index, -1 = none (the Weather stage: the pick in the Time of day row)
	int kindVotes[kMaxVoters + 1];	// the Weather stage: the pick in the Weather row (index in the kinds), -1 = none
	bool gone[kMaxVoters + 1];	// disconnected during the vote
	float lastSend = 0.0f;
	bool dirty = false;
	bool early[3] = { false, false, false };	// the stage (play, map, weather) closed because every human had voted
	std::string result[2];	// the winners by stage (play, map) for tf_test_mapvote check
	std::string resultWhy[2];
	// P15ck.9: the Weather stage (after the map; not run when the host's weather is Off)
	bool weatherStage = false;
	bool weatherOptions = false;	// the options being voted are the Weather rows (Time of day, then Weather)
	WeatherChoices wc;		// the offered rows for the winning game play and map
	std::string weatherVote;	// the handoff for the next map: "<time word> <kind word>" ("" = no weather stage ran)
	std::string weatherWhy[2];	// the why of the time row and the kind row, for tf_test_mapvote check weather
};
State g;
#ifdef TF_DEV_TESTS
bool g_devFreeze = false;	// tf_test_mapvote freeze / release
float g_devLastNow = 0.0f;
#endif

void ClearVotes( void )
{
	for( int i = 0; i <= kMaxVoters; i++ )
		g.votes[i] = g.kindVotes[i] = -1;
}

bool VoteStage( Stage s ) { return s == Stage::Play || s == Stage::Map || s == Stage::Weather || s == Stage::Show; }	// the stages the players see
float StageEnd( Stage s )
{
	switch( s )
	{
	case Stage::Play: return g.tl.playEnd;
	case Stage::Map: return g.tl.mapEnd;
	case Stage::Weather: return g.tl.weatherEnd;
	default: return g.tl.showEnd;
	}
}
Stage NextStage( Stage s )	// chronological (Weather = 6 sits between Map and Show)
{
	switch( s )
	{
	case Stage::None: return Stage::Result;
	case Stage::Result: return Stage::Play;
	case Stage::Play: return Stage::Map;
	case Stage::Map: return Stage::Weather;
	case Stage::Weather: return Stage::Show;
	default: return Stage::Finished;
	}
}

bool InWeather( void ) { return g.weatherOptions; }	// the options on screen are the two Weather rows (set while the stage is open, not at the moment the map stage is closed)
int TimeCount( void ) { return InWeather() ? (int)g.wc.times.size() : 0; }	// the first options of the Weather stage are the Time of day row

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
			if( InWeather())
			{
				if( g.votes[i] >= 0 && g.votes[i] < (int)g.wc.times.size() && g.kindVotes[i] >= 0 && g.kindVotes[i] < (int)g.wc.kinds.size())
					v++;	// he has picked both rows
			}
			else if( g.votes[i] >= 0 && g.votes[i] < (int)g.options.size())
				v++;
		}
	if( voted )
		*voted = v;
	return humans;
}

// counts[0..options): the Weather stage lists the Time of day row first, then the Weather row
void Counts( int *counts )
{
	for( size_t k = 0; k < g.options.size() && k < (size_t)kMaxWeatherOptions; k++ )
		counts[k] = 0;
	const int t = TimeCount();
	for( int i = 1; i <= gpGlobals->maxClients && i <= kMaxVoters; i++ )
	{
		if( !IsHuman( i ))
			continue;
		if( InWeather())
		{
			if( g.votes[i] >= 0 && g.votes[i] < t )
				counts[g.votes[i]]++;
			if( g.kindVotes[i] >= 0 && t + g.kindVotes[i] < (int)g.options.size())
				counts[t + g.kindVotes[i]]++;
		}
		else if( g.votes[i] >= 0 && g.votes[i] < (int)g.options.size())
			counts[g.votes[i]]++;
	}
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
	int counts[kMaxWeatherOptions] = {};
	Counts( counts );
	float end = g.tl.showEnd;
	if( s == Stage::Play ) end = g.tl.playEnd;
	else if( s == Stage::Map ) end = g.tl.mapEnd;
	else if( s == Stage::Weather ) end = g.tl.weatherEnd;
	const int idx = ENTINDEX( pl->edict());
	int mine = ( idx >= 1 && idx <= kMaxVoters && g.votes[idx] >= 0 ) ? g.votes[idx] + 1 : 0;
	if( s == Stage::Weather )	// the two picks in one byte (tf_map_vote::PackWeatherVote)
		mine = ( idx >= 1 && idx <= kMaxVoters ) ? PackWeatherVote( g.votes[idx] >= 0 ? g.votes[idx] + 1 : 0, g.kindVotes[idx] >= 0 ? g.kindVotes[idx] + 1 : 0 ) : 0;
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

// the map stage is over (the Weather stage or the Show stage follows): the winning map
void FinishMap( void )
{
	Close( 1, Stage::Map, g.early[1] ? "all-voted" : "time" );
	g.winnerMap = g.winner >= 0 && g.winner < (int)g.options.size() ? g.options[g.winner] : "";
}

std::vector<std::string> WeatherLabels( void )
{
	std::vector<std::string> o;
	for( tf_weather_choice::HostTime t : g.wc.times )
		o.push_back( tf_weather_choice::Label( t ));
	for( tf_weather_choice::HostKind k : g.wc.kinds )
		o.push_back( tf_weather_choice::Label( k ));
	return o;
}

// P15ck.9: the third stage: Time of day and Weather, each with Random, for the winning game play and the winning map
void EnterWeather( float now )
{
	FinishMap();
	const tf_weather_choice::Bans bans = tf_weather_server::BansFor( g.winnerMap.c_str());
	g.wc = WeatherOptions( g.winnerPlay, bans );
	g.options = WeatherLabels();
	g.context = WeatherContext( g.winnerMap, (int)g.wc.times.size());
	g.winner = -1;
	ClearVotes();
	g.weatherOptions = true;
	std::string times, kinds;
	for( size_t i = 0; i < g.wc.times.size(); i++ )
		times += ( i ? "," : "" ) + std::string( tf_weather_choice::SettingWord( g.wc.times[i] ));
	for( size_t i = 0; i < g.wc.kinds.size(); i++ )
		kinds += ( i ? "," : "" ) + std::string( tf_weather_choice::SettingWord( g.wc.kinds[i] ));
	ALERT( at_console, "TFVOTE stage=weather map=%s play=%s times=%s kinds=%s seconds=%.0f\n", g.winnerMap.c_str(), tf_create_server::GamePlayName( g.winnerPlay ), times.c_str(), kinds.c_str(), g.tl.weatherEnd - now );
	Broadcast( Stage::Weather, now, true );
}

// the Weather stage is over: the two rows are tallied separately; the result is the one-shot value the next map load reads (tf_weather_vote)
void FinishWeather( void )
{
	int tv[kMaxVoters], kv[kMaxVoters];
	for( int i = 0; i < kMaxVoters; i++ )
	{
		const bool human = IsHuman( i + 1 );
		tv[i] = human ? g.votes[i + 1] : -1;
		kv[i] = human ? g.kindVotes[i + 1] : -1;
	}
	int counts[kMaxWeatherOptions] = {};
	Counts( counts );
	const WeatherTally r = TallyWeather( g.wc, tv, kv, kMaxVoters, Roll(), Roll());
	const int t = (int)g.wc.times.size();
	std::string tc, kc;
	for( int i = 0; i < t; i++ )
		tc += ( i ? "," : "" ) + std::to_string( counts[i] );
	for( int i = 0; i < (int)g.wc.kinds.size(); i++ )
		kc += ( i ? "," : "" ) + std::to_string( counts[t + i] );
	char vote[48];
	tf_weather_choice::FormatVote( r.time, r.kind, vote, sizeof( vote ));
	g.weatherVote = vote;
	g.weatherWhy[0] = WeatherWhyName( r.whyTime );
	g.weatherWhy[1] = WeatherWhyName( r.whyKind );
	ALERT( at_console, "TFVOTE close stage=weather why=%s\n", g.early[2] ? "all-voted" : "time" );
	ALERT( at_console, "TFVOTE weather row=time time=%s kind=%s why=%s counts=%s\n", tf_weather_choice::SettingWord( r.time ), tf_weather_choice::SettingWord( r.kind ), WeatherWhyName( r.whyTime ), tc.c_str());
	ALERT( at_console, "TFVOTE weather row=kind time=%s kind=%s why=%s counts=%s\n", tf_weather_choice::SettingWord( r.time ), tf_weather_choice::SettingWord( r.kind ), WeatherWhyName( r.whyKind ), kc.c_str());
	// the Show stage shows the map and the weather together
	g.options = { g.winnerMap };
	g.context = WeatherShowContext( g.winnerMap, tf_weather_choice::Label( r.time ), tf_weather_choice::Label( r.kind ));
	g.winner = 0;
	g.weatherOptions = false;
	ClearVotes();
}

void EnterShow( float now )
{
	if( g.weatherStage )
		FinishWeather();
	else
		FinishMap();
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
	// P15ck.9: the host's weather Off means no Weather stage (a vote can never switch the weather on again); a server with a bot only never gets here
	g.weatherStage = !tf_weather_server::HostWeatherOff();
	if( !g.weatherStage )
		ALERT( at_console, "TFVOTE stage=weather skipped why=off\n" );
	g.tl = MakeTimeline( now, holdUntil, g.weatherStage );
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
	// tf_test_mapvote freeze: the play and weather stages do not run down (a late joiner needs time to load); release lets it go on
	if( g_devFreeze && ( g.stage == Stage::Play || g.stage == Stage::Weather ))
	{
		const float d = now - g_devLastNow;
		g.tl.playEnd += d;
		g.tl.mapEnd += d;
		g.tl.weatherEnd += d;
		g.tl.showEnd += d;
	}
	g_devLastNow = now;
#endif
	// an early close: every human has voted
	if( VoteStage( g.stage ) && g.stage != Stage::Show && now < StageEnd( g.stage ))
	{
		int voted = 0;
		const int humans = CountHumans( &voted );
		const float end = StageEnd( g.stage );
		const float e = EarlyClose( end, now, humans, voted );
		if( e < end )
		{
			CloseStage( g.tl, g.stage, e );
			g.early[g.stage == Stage::Play ? 0 : ( g.stage == Stage::Map ? 1 : 2 )] = true;
			Broadcast( g.stage, now, false );	// the new end
		}
	}
	const Stage cur = StageAt( g.tl, now );
	while( Order( g.stage ) < Order( cur ))
	{
		g.stage = NextStage( g.stage );
		if( g.stage == Stage::Weather && !g.weatherStage )
			continue;	// no weather stage on this timeline
		switch( g.stage )
		{
		case Stage::Play: EnterPlay( now ); break;
		case Stage::Map: EnterMap( now ); break;
		case Stage::Weather: EnterWeather( now ); break;
		case Stage::Show: EnterShow( now ); break;
		default: break;
		}
	}
	if( VoteStage( g.stage ) && ( ( g.dirty && now >= g.lastSend + kSendGap ) || now >= g.lastSend + kRefreshGap ))
		Broadcast( g.stage, now, false );
	if( cur != Stage::Finished )
		return FrameResult::Running;
	out.map = g.winnerMap;
	out.setMode = g.winnerPlay != g.current;
	out.tfMode = tf_create_server::ModeSetting( tf_create_server::ModeFor( g.winnerPlay ));
	out.weatherVote = g.weatherStage ? g.weatherVote : "";
	ALERT( at_console, "TFVOTE finished map=%s play=%s weather=\"%s\"\n", out.map.c_str(), tf_create_server::GamePlayName( g.winnerPlay ), out.weatherVote.c_str());
	g.running = false;
	return FrameResult::Finished;
}

// one vote (the command and the test build share it); true = counted
bool TryVote( CBasePlayer *pl, int option )
{
	const int idx = pl ? ENTINDEX( pl->edict()) : 0;
	const bool open = g.running && ( g.stage == Stage::Play || g.stage == Stage::Map || g.stage == Stage::Weather ) && gpGlobals->time < StageEnd( g.stage );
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
	if( g.stage == Stage::Weather )
	{
		// one pick per row; a new pick replaces the old one in that row only
		const int t = (int)g.wc.times.size();
		if( option <= t )
			g.votes[idx] = option - 1;
		else
			g.kindVotes[idx] = option - t - 1;
	}
	else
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
	if( !g.running || !VoteStage( g.stage ))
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
	if( g.votes[idx] >= 0 || g.kindVotes[idx] >= 0 )
	{
		g.votes[idx] = g.kindVotes[idx] = -1;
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
	else if( !strcmp( a, "check" ) && CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 2 ), "weather" ))
	{
		// tf_test_mapvote check weather <time word> <kind word>: the one-shot value the last vote handed to the next map ("" = no weather stage ran: pass "none none")
		const std::string want = CMD_ARGC() > 4 ? std::string( CMD_ARGV( 3 )) + " " + CMD_ARGV( 4 ) : "";
		const bool none = want == "none none";
		Report( "weather", none ? g.weatherVote.empty() : g.weatherVote == want, UTIL_VarArgs( "expected=%s got=\"%s\" whyTime=%s whyKind=%s", want.c_str(), g.weatherVote.c_str(), g.weatherWhy[0].c_str(), g.weatherWhy[1].c_str()));
	}
	else if( !strcmp( a, "options" ))
	{
		// tf_test_mapvote options <default|tdm|ffa|ghost|zombie> <map>: the Weather rows offered for that game play and map (the map's bans from the data file)
		const GamePlay p = CurrentPlay( CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "" );
		const std::string map = CMD_ARGC() > 3 ? CMD_ARGV( 3 ) : STRING( gpGlobals->mapname );
		const tf_weather_choice::Bans b = tf_weather_server::BansFor( map.c_str());
		const WeatherChoices c = WeatherOptions( p, b );
		std::string t, k;
		for( size_t i = 0; i < c.times.size(); i++ ) t += ( i ? "," : "" ) + std::string( tf_weather_choice::SettingWord( c.times[i] ));
		for( size_t i = 0; i < c.kinds.size(); i++ ) k += ( i ? "," : "" ) + std::string( tf_weather_choice::SettingWord( c.kinds[i] ));
		ALERT( at_console, "TFMAPVOTETEST options play=%s map=%s bans=%d%d%d%d times=%s kinds=%s\n", tf_create_server::GamePlayName( p ), map.c_str(), b.rain, b.snow, b.fog, b.storm, t.c_str(), k.c_str());
	}
	else if( !strcmp( a, "timeline" ))
	{
		// the stage order with and without the weather stage, walked the way Frame walks it
		for( int w = 0; w < 2; w++ )
		{
			const Timeline t = MakeTimeline( 100.0f, 0.0f, w != 0 );
			std::string seq;
			Stage s = Stage::None;
			for( float now = 99.0f; now < 160.0f; now += 0.5f )
			{
				const Stage cur = StageAt( t, now );
				while( Order( s ) < Order( cur ))
				{
					s = NextStage( s );
					if( s == Stage::Weather && !w )
						continue;
					seq += std::string( seq.empty() ? "" : ">" ) + StageName( s );
				}
			}
			const char *want = w ? "result>play>map>weather>show>finished" : "result>play>map>show>finished";
			Report( "timeline", seq == want && fabsf( t.showEnd - ( w ? 139.0f : 129.0f )) < 0.01f, UTIL_VarArgs( "weather=%d order=%s showEnd=%.1f", w, seq.c_str(), t.showEnd ));
		}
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
		ALERT( at_console, "TFMAPVOTETEST status running=%d stage=%s options=%s play=%s map=%s weather=\"%s\"\n", g.running ? 1 : 0, StageName( g.stage ), Names( g.options ).c_str(), g.result[0].c_str(), g.result[1].c_str(), g.weatherVote.c_str());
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
