/*
tf_weather_server.cpp - Tactical Force P15ck.2: the server side of the dynamic sky and weather (see tf_weather_server.h)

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
#include "tf_weather_server.h"
#include "tf_weather_maps.h"
#include "user_messages.h"
#include <string.h>
#include <stdio.h>

namespace tf_weather_server
{
namespace
{
using namespace tf_weather_rules;
namespace wc = tf_weather_choice;

constexpr const char *kMapsFile = "data/weather/maps.json";

cvar_t tf_weather_cvar = { "tf_weather", "random", FCVAR_SERVER };	// random | off | clear | rain | snow | fog | storm (tf_weather_choice)
cvar_t tf_weather_time_cvar = { "tf_weather_time", "random", FCVAR_SERVER };	// random | original | dawn | dusk | night
cvar_t tf_weather_vote_cvar = { "tf_weather_vote", "", FCVAR_UNLOGGED };	// internal: the vote's "<time> <kind>" for the next map only (cleared at once)

Plan g_plan;
std::string g_mapSky;
int g_mapFog = 0;
Bans g_bans;
tf_weather_maps::File g_file;
bool g_fileLoaded = false;
std::string g_fileError;	// "" = loaded
std::string g_lastWrittenSky, g_savedSky;	// D2.9
Family g_modeFamily = Family::Sp;
bool g_multiplayer = false;
unsigned short g_devSeed = 0;
std::string g_mapName;

bool LoadMapsFile( void )
{
	g_file = tf_weather_maps::File();
	int length = 0;
	char *data = (char *)LOAD_FILE( (char *)kMapsFile, &length );
	std::string error;
	bool ok = false;
	if( !data || length <= 0 )
		error = "missing";
	else
	{
		ok = tf_weather_maps::Parse( data, (size_t)length, g_file, error );
		if( !ok )
			error = "parse:" + error;
	}
	if( data )
		FREE_FILE( data );
	if( !ok )
		g_file = tf_weather_maps::File();	// no bans
	g_fileLoaded = ok;
	g_fileError = ok ? "" : error;
	return ok;
}

void LogPlan( const Plan &p )
{
	const std::string fix = CorrectionsText( p.corrections );
	ALERT( at_console, "TFWEATHER map=%s family=%s time=%s sky=map:%s precip=%s fog=%s storm=%d seed=%d why=%s%s%s\n",
		g_mapName.c_str(), FamilyName( p.family ), TimeName( p.time ), g_mapSky.c_str(), PrecipName( p.precip ), FogName( p.fog ),
		p.storm ? 1 : 0, (int)p.seed, WhyName( p.why ), fix.empty() ? "" : " fix=", fix.c_str() );
}

// D2.9: the map's own sky: sv_skyname, unless it still holds what this module wrote for the previous map (a map without a skyname key)
void RememberMapSky( void )
{
	const char *cur = CVAR_GET_STRING( "sv_skyname" );
	std::string now = cur ? cur : "";
	if( !g_lastWrittenSky.empty() && now == g_lastWrittenSky )
		now = g_savedSky;
	g_mapSky = now;
	g_lastWrittenSky.clear();
	g_savedSky = now;
}
}

void RegisterCvars( void )
{
	CVAR_REGISTER( &tf_weather_cvar );
	CVAR_REGISTER( &tf_weather_time_cvar );
	CVAR_REGISTER( &tf_weather_vote_cvar );
}

void BeginMap( const tf_game_mode::Resolution &res, bool multiplayer )
{
	g_multiplayer = multiplayer;
	g_mapName = STRING( gpGlobals->mapname );
	g_mapFog = 0;
	g_bans = Bans();
	RememberMapSky();

	// the vote's one-shot answer is read and cleared on every map load, single-player included
	const char *voteText = tf_weather_vote_cvar.string ? tf_weather_vote_cvar.string : "";
	wc::HostTime voteTime = wc::HostTime::Random;
	wc::HostKind voteKind = wc::HostKind::Random;
	wc::ParseVote( voteText, voteTime, voteKind );
	if( *voteText )
		CVAR_SET_STRING( "tf_weather_vote", "" );

	g_modeFamily = !multiplayer ? Family::Sp : ( res.ghost || res.mode == tf_game_mode::Mode::Zombie ) ? Family::Dark : Family::Open;

	wc::HostKind setKind = wc::HostKind::Random;
	wc::HostTime setTime = wc::HostTime::Random;
	if( multiplayer )
	{
		const char *kindWord = tf_weather_cvar.string ? tf_weather_cvar.string : "";
		const char *timeWord = tf_weather_time_cvar.string ? tf_weather_time_cvar.string : "";
		if( !wc::FromSetting( kindWord, setKind ))
			ALERT( at_console, "TFWEATHER refuse setting=tf_weather value=%s why=unknown\n", kindWord );
		if( !wc::FromSetting( timeWord, setTime ))
			ALERT( at_console, "TFWEATHER refuse setting=tf_weather_time value=%s why=unknown\n", timeWord );
	}

	PickInput in;
	in.seed = g_devSeed ? g_devSeed : (unsigned short)RANDOM_LONG( 1, 0xFFFF );
	g_devSeed = 0;
	if( g_modeFamily == Family::Sp )
		in.family = Family::Sp;
	else if( setKind == wc::HostKind::Off )
		in.family = Family::Off;
	else
		in.family = g_modeFamily;

	if( in.family == Family::Open || in.family == Family::Dark )
	{
		LoadMapsFile();
		if( !g_fileLoaded )
		{
			static bool s_logged = false;	// once per process: the file is the same on every map
			if( !s_logged )
			{
				s_logged = true;
				ALERT( at_console, "TFWEATHER maps-file why=%s\n", g_fileError.c_str() );
			}
		}
		g_bans = tf_weather_maps::Lookup( g_file, g_mapName.c_str() );

		// the vote's rows win over the host's for this map only (D2.8)
		in.time = setTime;
		in.kind = setKind;
		if( voteTime != wc::HostTime::Random ) { in.time = voteTime; in.timeVoted = true; }
		if( voteKind != wc::HostKind::Random ) { in.kind = voteKind; in.kindVoted = true; }
		if( in.kind == wc::HostKind::Off )
			in.kind = wc::HostKind::Random;	// a vote can never switch the weather off (the stage is skipped on an Off server)
		in.bans = g_bans;
	}

	g_plan = Pick( in );

	if( g_plan.corrections & kRefusedFamily )
	{
		if( !wc::OfferedInDark( in.time ))
			ALERT( at_console, "TFWEATHER refuse setting=tf_weather_time value=%s why=family\n", wc::SettingWord( in.time ));
		if( !wc::OfferedInDark( in.kind ))
			ALERT( at_console, "TFWEATHER refuse setting=tf_weather value=%s why=family\n", wc::SettingWord( in.kind ));
	}
	if( g_plan.corrections & kBanned )
		ALERT( at_console, "TFWEATHER ban map=%s kind=%s\n", g_mapName.c_str(), wc::SettingWord( in.kind ));

	LogPlan( g_plan );
}

void NoteMapFog( int packedFog )
{
	g_mapFog = packedFog;
}

const Plan &CurrentPlan( void ) { return g_plan; }
bool Active( void ) { return tf_weather_rules::Active( g_plan ); }
const std::string &MapSky( void ) { return g_mapSky; }
int MapFog( void ) { return g_mapFog; }
const Bans &MapBans( void ) { return g_bans; }

void NoteSkyWritten( const char *written )
{
	g_lastWrittenSky = written ? written : "";
}

static void WritePlan( const Plan &p, CBasePlayer *pl )
{
	unsigned char b[kWireBytes];
	Encode( p, 0, b );
	if( pl )
		MESSAGE_BEGIN( MSG_ONE, gmsgTFWeather, NULL, pl->edict() );
	else
		MESSAGE_BEGIN( MSG_ALL, gmsgTFWeather );
	for( int i = 0; i < kWireBytes; i++ )
		WRITE_BYTE( b[i] );
	MESSAGE_END();
}

void SendTo( CBasePlayer *pl )
{
	if( !pl || !g_multiplayer || !Active() || FBitSet( pl->pev->flags, FL_FAKECLIENT ))
		return;
	WritePlan( g_plan, pl );
}

void Broadcast( void )
{
	if( !g_multiplayer || !Active() )
		return;
	WritePlan( g_plan, nullptr );
}

#ifdef TF_DEV_TESTS
void DevApply( const Plan &p )
{
	g_plan = p;
	LogPlan( g_plan );
	Broadcast();
}

Family ModeFamily( void ) { return g_modeFamily; }
bool Multiplayer( void ) { return g_multiplayer; }
unsigned short DevSeed( void ) { return g_devSeed; }
void SetDevSeed( unsigned short seed ) { g_devSeed = seed; }

void ReloadMapsFile( void )
{
	LoadMapsFile();
	g_bans = tf_weather_maps::Lookup( g_file, g_mapName.c_str() );
}
#endif
}
