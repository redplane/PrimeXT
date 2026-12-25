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
#include "tf_weather_skies.h"
#include "tf_weather_storm.h"
#include "tf_weather_fog.h"
#include "tf_occlusion.h"
#include "user_messages.h"
#include <string.h>
#include <stdio.h>
#include <ctype.h>
#include <vector>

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

// P15ck.7: the next strike (server time; < 0 = not scheduled yet) and the gap generator
float g_nextStrike = -1.0f;
unsigned g_strikeRng = 0;

// P15ck.3: the sky of the plan
constexpr int kMaxSlots = 32;
bool g_skyListed = false;
bool g_installed[kMaxSlots];		// per catalogue slot: all six faces are in gfx/env (listed once per map load)
bool g_missingLogged[kMaxSlots];	// "sky-missing" is logged once per slot per map
std::string g_skyName;			// what the plan shows: "tf_dusk2" or "map:<name>"
bool g_skyFallback = false;		// the pool had candidates and none is installed
bool g_skyDarkened = false;		// the sky is drawn darker by the time of day (flag kFlagSkyDarkened)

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
	const std::string sky = g_skyName.empty() ? "map:" + g_mapSky : g_skyName;
	ALERT( at_console, "TFWEATHER map=%s family=%s time=%s sky=%s precip=%s fog=%s storm=%d seed=%d why=%s%s%s%s\n",
		g_mapName.c_str(), FamilyName( p.family ), TimeName( p.time ), sky.c_str(), PrecipName( p.precip ), FogName( p.fog ),
		p.storm ? 1 : 0, (int)p.seed, WhyName( p.why ), g_skyFallback ? " fallback=1" : "", fix.empty() ? "" : " fix=", fix.c_str() );
}

// D3.5: which slots are installed: the six tf_<slot><side>.tga faces are listed in gfx/env (letter case ignored). Listed once per map load.
void ListInstalledSkies( void )
{
	for( int i = 0; i < kMaxSlots; i++ )
		g_installed[i] = g_missingLogged[i] = false;
	std::vector<std::string> names;
	int num = 0;
	char **files = GET_FILES_LIST( "gfx/env/tf_*", &num, 0 );
	for( int i = 0; files && i < num; i++ )
	{
		if( !files[i] )
			continue;
		std::string n = files[i];
		const size_t slash = n.find_last_of( "/\\" );
		if( slash != std::string::npos )
			n = n.substr( slash + 1 );
		for( size_t c = 0; c < n.size(); c++ )
			n[c] = (char)tolower( (unsigned char)n[c] );
		names.push_back( n );
	}
	const int count = tf_weather_skies::SlotCount() < kMaxSlots ? tf_weather_skies::SlotCount() : kMaxSlots;
	for( int s = 0; s < count; s++ )
	{
		bool all = true;
		for( int side = 0; side < tf_weather_skies::kSideCount && all; side++ )
		{
			const std::string want = std::string( tf_weather_skies::SlotAt( s ).name ) + tf_weather_skies::SideName( side ) + ".tga";
			bool found = false;
			for( size_t k = 0; k < names.size() && !found; k++ )
				found = names[k] == want;
			all = found;
		}
		g_installed[s] = all;
	}
	g_skyListed = true;
}

// D3.4: sets sv_skyname to the plan's sky (an installed slot of its pool) or the map's own sky; the engine never gets a name whose faces are missing
void ApplySky( void )
{
	g_skyName.clear();
	g_skyFallback = false;
	g_skyDarkened = false;
	if( !tf_weather_rules::Active( g_plan ))
		return;
	if( !g_skyListed )
		ListInstalledSkies();
	const std::vector<int> candidates = tf_weather_skies::PoolFor( g_plan, g_bans.urban );
	std::vector<int> missing;
	const int slot = tf_weather_skies::Pick( candidates, g_installed, g_plan.seed, &missing, &g_skyFallback );
	for( size_t i = 0; i < missing.size(); i++ )
		if( missing[i] < kMaxSlots && !g_missingLogged[missing[i]] )
		{
			g_missingLogged[missing[i]] = true;
			ALERT( at_console, "TFWEATHER sky-missing=%s\n", tf_weather_skies::SlotAt( missing[i] ).name );
		}
	const char *cur = CVAR_GET_STRING( "sv_skyname" );
	if( slot >= 0 )
	{
		const tf_weather_skies::Slot &s = tf_weather_skies::SlotAt( slot );
		g_skyName = s.name;
		g_skyDarkened = s.darkenByTime;
		if( !cur || strcmp( cur, s.name ))
			CVAR_SET_STRING( "sv_skyname", s.name );
		NoteSkyWritten( s.name );
		return;
	}
	// the map's own sky: restored when an earlier plan of this map (a test command) wrote another one; darkened by the time of day when the plan wants darkness
	g_skyDarkened = g_skyFallback && g_plan.time != TimeOfDay::Original;
	if( !g_mapSky.empty() && ( !cur || g_mapSky != cur ))
		CVAR_SET_STRING( "sv_skyname", g_mapSky.c_str() );
	NoteSkyWritten( nullptr );
}

// D2.9: the map's own sky: sv_skyname, unless it still holds what this module wrote for the previous map (a map without a skyname key)
void RememberMapSky( void )
{
	const char *cur = CVAR_GET_STRING( "sv_skyname" );
	std::string now = cur ? cur : "";
	if( !g_lastWrittenSky.empty() && now == g_lastWrittenSky )
	{
		now = g_savedSky;	// the stale sky of the previous map: put the map's own back (single-player, Off and the map without a skyname key)
		if( !now.empty() )
			CVAR_SET_STRING( "sv_skyname", now.c_str() );
	}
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
	g_skyListed = false;
	g_nextStrike = -1.0f;
	g_strikeRng = (unsigned)RANDOM_LONG( 1, 0x7FFFFFFF );
	RememberMapSky();

	// the vote's one-shot answer is read and cleared on every map load, single-player included
	const char *voteText = tf_weather_vote_cvar.string ? tf_weather_vote_cvar.string : "";
	wc::HostTime voteTime = wc::HostTime::Random;
	wc::HostKind voteKind = wc::HostKind::Random;
	wc::ParseVote( voteText, voteTime, voteKind );
	const bool hadVote = *voteText != 0;
	if( hadVote )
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
		if( hadVote )
		{
			// P15ck.9: a vote ran, so both rows are the vote's: a row nobody voted for, or that the Random tile won, is random by the chance table
			// (not the host's setting); the host's settings apply again from the map after this one
			in.time = voteTime;
			in.kind = voteKind;
			in.timeVoted = voteTime != wc::HostTime::Random;
			in.kindVoted = voteKind != wc::HostKind::Random;
		}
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

	if( hadVote )
		ALERT( at_console, "TFWEATHER vote time=%s kind=%s\n", wc::SettingWord( voteTime ), wc::SettingWord( voteKind ));	// P15ck.9: a row that is random shows random here

	ApplySky();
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

int WeatherFogByte( void )
{
	if( !tf_weather_rules::Active( g_plan ))
		return 0;
	return tf_weather_fog::DensityByteFor( g_plan.fog );
}

int PackedFog( int mapPackedFog )
{
	if( WeatherFogByte() == 0 )
		return mapPackedFog;
	return (int)tf_weather_fog::WeatherFog( g_plan.fog, g_plan.time );
}

bool FogCullsAt( edict_t *host, const Vector &viewOrigin, edict_t *ent, int player, int hostflags, bool havePvs, float &dist, float &cullDist )
{
	dist = cullDist = 0.0f;
	const int byte = WeatherFogByte();
	if( byte == 0 || !host || !ent || host == ent || !havePvs || ( hostflags & TF_HOSTFLAG_MERGE_VISIBILITY ))
		return false;
	if( host->v.flags & FL_FAKECLIENT )
		return false;	// a bot is exempt from the cull (its sight is capped in tf_bot_perception::Sees)
	if( !player && !( ent->v.flags & FL_MONSTER ))
		return false;	// items keep P13q only
	dist = ( ent->v.origin - viewOrigin ).Length();
	cullDist = tf_weather_fog::CullDistance( byte );
	return tf_weather_fog::CullsAt( byte, dist );
}

bool FogCulls( edict_t *host, edict_t *ent, int player, int hostflags, bool havePvs )
{
	if( WeatherFogByte() == 0 || !host || !ent )
		return false;
	Vector view;
	if( !TF_Occlusion_ViewOrigin( host, view ))
		return false;
	float dist, cullDist;
	const bool culls = FogCullsAt( host, view, ent, player, hostflags, havePvs, dist, cullDist );
#ifdef TF_DEV_TESTS
	if( FogCullLogOn() && cullDist > 0.0f )
	{
		static float s_at[33][1025];
		const int h = ENTINDEX( host ), e = ENTINDEX( ent );
		if( h >= 1 && h < 33 && e >= 0 && e < 1025 && gpGlobals->time - s_at[h][e] >= 1.0f )
		{
			s_at[h][e] = gpGlobals->time;
			ALERT( at_console, "TFFOGCULL host=%d ent=%d dist=%.0f cull=%d cap=%.0f\n", h, e, dist, culls ? 1 : 0, cullDist );
		}
	}
#endif
	return culls;
}
const Bans &MapBans( void ) { return g_bans; }

Bans BansFor( const char *mapBaseName )
{
	if( !g_fileLoaded )
		LoadMapsFile();	// a server whose map family was Off or Sp when it loaded has not read the file yet
	return tf_weather_maps::Lookup( g_file, mapBaseName );
}

bool HostWeatherOff( void )
{
	wc::HostKind k = wc::HostKind::Random;
	wc::FromSetting( tf_weather_cvar.string ? tf_weather_cvar.string : "", k );
	return k == wc::HostKind::Off;
}

void NoteSkyWritten( const char *written )
{
	g_lastWrittenSky = written ? written : "";
}

const std::string &SkyName( void ) { return g_skyName; }
bool SkyDarkened( void ) { return g_skyDarkened; }
bool SkyFallback( void ) { return g_skyFallback; }

static void WritePlan( const Plan &p, CBasePlayer *pl )
{
	unsigned char b[kWireBytes];
	Encode( p, g_skyDarkened ? kFlagSkyDarkened : 0, b );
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

void SendStrike( unsigned short seed )
{
	unsigned char b[tf_weather_storm::kWireBytes];
	tf_weather_storm::EncodeStrike( seed, b );
	MESSAGE_BEGIN( MSG_ALL, gmsgTFThunder );
	for( int i = 0; i < tf_weather_storm::kWireBytes; i++ )
		WRITE_BYTE( b[i] );
	MESSAGE_END();
}

void Frame( float now )
{
	if( !g_multiplayer || !Active() || !g_plan.storm )
	{
		g_nextStrike = -1.0f;	// not a storm (or a storm just ended by a test command): the next one is scheduled when a storm starts
		return;
	}
	if( g_nextStrike < 0.0f || now + tf_weather_storm::kMaxGap < g_nextStrike )	// first frame of a storm, or the clock went back
	{
		g_nextStrike = now + tf_weather_storm::NextGap( g_strikeRng );
		return;
	}
	if( now < g_nextStrike )
		return;
	const unsigned short seed = (unsigned short)RANDOM_LONG( 1, 0xFFFF );
	SendStrike( seed );
	g_nextStrike = now + tf_weather_storm::NextGap( g_strikeRng );
#ifdef TF_DEV_TESTS
	ALERT( at_console, "TFTHUNDER seed=%d next=%.1f\n", (int)seed, g_nextStrike - now );
#endif
}

#ifdef TF_DEV_TESTS
bool DevThunder( unsigned short seed )
{
	if( !g_multiplayer || !Active() || !g_plan.storm )
		return false;
	if( !seed )
		seed = (unsigned short)RANDOM_LONG( 1, 0xFFFF );
	SendStrike( seed );
	ALERT( at_console, "TFTHUNDER seed=%d next=dev\n", (int)seed );
	return true;
}

bool SkyInstalled( int slot )
{
	if( !g_skyListed )
		ListInstalledSkies();
	return slot >= 0 && slot < kMaxSlots && slot < tf_weather_skies::SlotCount() && g_installed[slot];
}

// tf_dev_weather_sky: shows one slot (or the map's own sky for -1) whatever the plan says; the plan itself is kept. Returns false for a slot that is not installed.
bool DevForceSky( int slot )
{
	if( slot >= 0 )
	{
		if( !SkyInstalled( slot ))
			return false;
		const tf_weather_skies::Slot &s = tf_weather_skies::SlotAt( slot );
		g_skyName = s.name;
		g_skyDarkened = s.darkenByTime;
		CVAR_SET_STRING( "sv_skyname", s.name );
		NoteSkyWritten( s.name );
	}
	else
	{
		g_skyName.clear();
		g_skyDarkened = false;
		if( !g_mapSky.empty() )
			CVAR_SET_STRING( "sv_skyname", g_mapSky.c_str() );
		NoteSkyWritten( nullptr );
	}
	g_skyFallback = false;
	LogPlan( g_plan );
	Broadcast();
	return true;
}

void DevApply( const Plan &p )
{
	g_plan = p;
	ApplySky();
	LogPlan( g_plan );
	// P15ck.6: the fog follows the plan at once (the map's own packed fog when the plan has none)
	UPDATE_PACKED_FOG( PackedFog( g_mapFog ));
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
