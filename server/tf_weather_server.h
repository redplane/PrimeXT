/*
tf_weather_server.h - Tactical Force P15ck.2: the server side of the dynamic sky and weather
One weather plan per multiplayer map load (game_shared/tf_weather_rules.h), picked in InstallGameRules before the world is precached, kept for the whole map (every round),
sent to every human (TFWeather) and logged (TFWEATHER). Single-player and Off make no plan. Nothing is drawn here: P15ck.3 to P15ck.7 read CurrentPlan().
See TACTICAL_FORCE.md "Dynamic sky and weather (P15ck)".

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "tf_game_mode.h"
#include "tf_weather_rules.h"
#include <string>

class CBasePlayer;
class Vector;

namespace tf_weather_server
{
void RegisterCvars( void );	// tf_weather, tf_weather_time (the host's settings), tf_weather_vote (internal, one map)
// InstallGameRules, once per map load: picks (or refuses to pick) the plan and logs "TFWEATHER map=... "
void BeginMap( const tf_game_mode::Resolution &res, bool multiplayer );
// CWorld::Precache, before UPDATE_PACKED_FOG: the map's own packed fog (P15ck.6 reads it)
void NoteMapFog( int packedFog );
const tf_weather_rules::Plan &CurrentPlan( void );
bool Active( void );	// the plan is Open or Dark (never in single-player or Off)
const std::string &MapSky( void );	// the map's own sky name (never our override, D2.9); "" until BeginMap
int MapFog( void );	// the map's own packed fog
// P15ck.6: what CWorld::Precache sends to UPDATE_PACKED_FOG: the weather fog (time-of-day colour) when the active plan has fog, else the map's own packed fog (single-player and Off always pass it through)
int PackedFog( int mapPackedFog );
int WeatherFogByte( void );	// the density byte of the active plan's fog (tf_weather_fog::kLightByte / kDenseByte), 0 = no weather fog (the fog cull and the bot sight cap read it)
// P15ck.6 (D6.4): AddToFullPack, after the P13q decision: a player or NPC farther from the human viewer's view origin than the fog cull distance is not sent (true = do not send).
// Never for a bot (a fake client), the host himself, a non-player non-monster, a plan without fog, the portal pass or a packet without a PVS set; zoom does not matter.
bool FogCulls( struct edict_s *host, struct edict_s *ent, int player, int hostflags, bool havePvs );
bool FogCullsAt( struct edict_s *host, const Vector &viewOrigin, struct edict_s *ent, int player, int hostflags, bool havePvs, float &dist, float &cullDist );	// the pure part (the test build probes it)
const tf_weather_rules::Bans &MapBans( void );	// the per-map data file result for this map (urban for P15ck.3)
// P15ck.9: the bans of ANY map (the end-of-match vote offers the winning map's rows): the same data file, loaded when it is not yet; no bans for an unknown map or a missing file
tf_weather_choice::Bans BansFor( const char *mapBaseName );
bool HostWeatherOff( void );	// the host's tf_weather is Off (the vote has no Weather stage then)
// D2.9 for P15ck.3: tell the module which sky it wrote into sv_skyname, so the next map without a skyname key does not take it for its own
void NoteSkyWritten( const char *written );
// P15ck.3: the sky the plan shows (tf_weather_skies): the installed slot name, or "" for the map's own sky
const std::string &SkyName( void );
bool SkyDarkened( void );	// drawn darker by the time of day (TFWeather flag kFlagSkyDarkened)
bool SkyFallback( void );	// the plan's pool had candidates and none is installed: the map's own sky is kept
void SendTo( CBasePlayer *pl );	// InitHUD: a human gets the plan (late joiners and reconnecting players included); nothing for a bot or when no plan is active
void Broadcast( void );	// every human (a test-build command changed the plan)
// P15ck.7: the thunderstorm. Called every server frame (StartFrame) with gpGlobals->time: in a storm plan it sends one TFThunder message (a short seed) to every player every 6 to 25 s;
// single-player, Off and every other plan send nothing. The clients derive the same flash and thunder from the seed (tf_weather_storm). No gameplay effect, bots ignore it.
void Frame( float now );
void SendStrike( unsigned short seed );	// one TFThunder message to every player (also the test commands)

#ifdef TF_DEV_TESTS
// test build only (server/tf_weather_test.cpp)
void RegisterDevCommands( void );	// tf_dev_weather, tf_dev_weather_seed, tf_dev_weather_info, tf_test_weather, tf_dev_fogcull
bool FogCullLogOn( void );	// tf_dev_fogcull 1: one TFFOGCULL line per (host, entity) pair per second
// applies a plan now (the test commands): replaces the plan, logs it and broadcasts it
void DevApply( const tf_weather_rules::Plan &p );
tf_weather_rules::Family ModeFamily( void );	// Open or Dark by the game play of this map (also when the host setting is Off); Sp in single-player
bool Multiplayer( void );
unsigned short DevSeed( void );	// the seed the next map load uses (0 = a random one)
void SetDevSeed( unsigned short seed );
bool SkyInstalled( int slot );	// all six faces of the catalogue slot are installed (listed once per map load)
bool DevForceSky( int slot );	// shows one slot (-1: the map's own sky) whatever the plan says; false when the slot is not installed
bool DevThunder( unsigned short seed );	// tf_dev_thunder: sends a strike now (0 = a random seed); false when there is no active storm plan (single-player, Off, not a storm)
void ReloadMapsFile( void );	// re-reads data/weather/maps.json and the current map's row
#endif
}
