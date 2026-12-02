/*
tf_game_mode.h - Tactical Force P15b: the game mode (classic or bomb defuse) and how it is picked
Compiled into both the client and the server DLL. Pure functions, no engine calls, so the client self-test
(tf_mode_selftest) can check every branch.

Resolution (server cvar tf_mode, else the map-name prefix; see TACTICAL_FORCE.md "Game modes (P15b)"):
  setting "" / auto        -> by map prefix: de_ = bomb defuse; cs_ / as_ / es_ = not implemented, classic; anything else classic
  classic / dm / ffa       -> classic
  de / defuse / bomb / bombdefuse -> bomb defuse
  anything else            -> classic (source setting-unknown)
Bomb defuse runs in multiplayer only (human decision 2026-12-03): in single-player it becomes classic.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_game_mode
{
enum class Mode : unsigned char { Classic = 0, BombDefuse = 1 };	// wire value of the TFMode message
enum class Source : unsigned char { Default = 0, Prefix, Setting, SettingUnknown };
enum class Missing : unsigned char { None = 0, Hostage, Vip, Escape };	// a prefix row whose mode does not exist yet

// false = undefined ("" / auto / null); known false = unrecognised word (out = Classic)
bool FromSetting( const char *value, Mode &out, bool &known );
// the prefix table, case-insensitive; a path is not stripped (the engine gives the bare map name)
Mode FromMapName( const char *map, Missing &missing );
bool KeepsBombSites( Mode m );	// BombDefuse only

struct Resolution
{
	Mode mode;
	Source source;
	Missing missing;
	bool spDowngraded;	// BombDefuse turned into Classic because the server is single-player
};
Resolution Resolve( const char *setting, const char *map, bool multiplayer );

const char *Name( Mode m );		// "classic", "bomb-defuse"; "" out of range
const char *SourceName( Source s );	// "default", "prefix", "setting", "setting-unknown"
const char *MissingName( Missing m );	// "", "hostage", "vip", "escape"
}
