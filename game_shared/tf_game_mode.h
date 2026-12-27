/*
tf_game_mode.h - Tactical Force P15b: the game mode (classic, bomb defuse, team deathmatch or free-for-all) and how it is picked
Compiled into both the client and the server DLL. Pure functions, no engine calls, so the client self-test
(tf_mode_selftest) can check every branch.

Resolution (server cvar tf_mode, else the map-name prefix; see TACTICAL_FORCE.md "Game modes (P15b)"):
  setting "" / auto        -> by map prefix: de_ = bomb defuse; fy_ / aim_ / cs_ = team rounds (hostage rescue on cs_, P15cm.1; elimination on fy_ / aim_, P15az.7); as_ = VIP assassination team rounds (P15ba.1); es_ = not implemented, classic; anything else classic
  classic / dm             -> classic
  de / defuse / bomb / bombdefuse -> bomb defuse
  anything else            -> classic (source setting-unknown)
  elimination / rounds / teamrounds -> team rounds on any map (P15az.7)
  hostage / hr / rescue    -> hostage rescue team rounds on any map (P15cm.1; multiplayer only)
  vip / as / assassination -> VIP assassination team rounds on any map (P15ba.1)
  tdm / teamdeathmatch    -> team deathmatch (P15s; only by this setting, no map prefix)
  ffa / freeforall         -> free-for-all (P15y; only by this setting, no map prefix; before P15y `ffa` meant classic)
  zombie                   -> the Zombie game play (P15ci.1; only by this setting, multiplayer, a de_ / cs_ / as_ / zm_ map; another map plays its own Default mode and zombieRefused is set)
Bomb defuse, team rounds, team deathmatch and free-for-all run in multiplayer only (human decisions 2026-12-03, 2026-12-04): in single-player they become classic.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_game_mode
{
enum class Mode : unsigned char { Classic = 0, BombDefuse = 1, TeamDeathmatch = 2, FreeForAll = 3, Elimination = 4, VipAssassination = 5, Zombie = 6, HostageRescue = 7 };	// wire value of the TFMode message (P15s: 2 = team deathmatch, P15y: 3 = free-for-all, P15az.7: 4 = team rounds without a bomb, P15ba.1: 5 = VIP assassination team rounds, P15ci.1: 6 = Zombie team rounds, P15cm.1: 7 = hostage rescue team rounds)
enum class Source : unsigned char { Default = 0, Prefix, Setting, SettingUnknown };
enum class Missing : unsigned char { None = 0, Hostage, Vip, Escape };	// a prefix row whose mode does not exist yet

// false = undefined ("" / auto / null); known false = unrecognised word (out = Classic)
bool FromSetting( const char *value, Mode &out, bool &known );
// the prefix table, case-insensitive; a path is not stripped (the engine gives the bare map name)
Mode FromMapName( const char *map, Missing &missing );
// P15cm.7 (H45, human 2026-12-27): the round time of a mode when the host set none: hostage rescue 5:00, Zombie 3:00, every other mode 2:30
float DefaultRoundMinutes( Mode m );
bool KeepsHostages( Mode m );	// P15cm.1: HostageRescue only (the map filter and the rescue zones ask it)
bool KeepsBombSites( Mode m );	// BombDefuse only (Zombie never: its mission is off)
bool HasTeams( Mode m );	// P15s: BombDefuse, TeamDeathmatch, Elimination, HostageRescue, VipAssassination and Zombie (Special Force / Rebel; in a Zombie match Human / Zombie on the same two team numbers); FreeForAll has none
bool PlaysTeamRounds( Mode m );	// P15az.7: BombDefuse, Elimination, HostageRescue, VipAssassination and Zombie (the round clock, the top-centre team score, the Create server Rounds rows ask this)

struct Resolution
{
	Mode mode;
	Source source;
	Missing missing;
	bool spDowngraded;	// BombDefuse, TeamDeathmatch, FreeForAll, Elimination, VipAssassination or Zombie turned into Classic because the server is single-player
	Mode requested;		// P15s: the mode before the single-player downgrade (== mode when not downgraded)
	bool ghost = false;		// P15cf.2: multiplayer, setting ghost and a de_ / cs_ / as_ map: the Rebels are the ghosts (the mission is the prefix one, as Default)
	bool ghostRefused = false;	// P15cf.2: multiplayer, setting ghost but the map does not allow it: plays that map's Default mode
	bool zombieRefused = false;	// P15ci.1: multiplayer, setting zombie but the map does not allow it: plays that map's Default mode
	bool zombieAssetsMissing = false;	// multiplayer, setting zombie, the map allows it but a file the match needs is not installed (tf_zombie_assets): the match never starts and the server is stopped (tf_zombie_server::RefuseFrame); mode is only the map's Default placeholder until then
};
// zombieAssetsPresent: the zombie player model and hand model are installed (tf_zombie_assets); false turns a Zombie game play that would start into the map's Default mode with zombieAssetsMissing set
Resolution Resolve( const char *setting, const char *map, bool multiplayer, bool zombieAssetsPresent = true );
bool IsGhostSetting( const char *value );	// P15cf.2: the word "ghost", spaces around and letter case ignored
bool IsZombieSetting( const char *value );	// P15ci.1: the word "zombie", spaces around and letter case ignored
bool MapAllowsZombie( const char *map );	// P15ci.1 (Z2): the map prefix is de_, cs_, as_ or zm_ (letter case ignored); nullptr and "" false (tf_zombie_rules::MapAllowsZombie forwards here)

const char *Name( Mode m );		// "classic", "bomb-defuse", "team-deathmatch", "free-for-all", "elimination", "vip-assassination", "zombie", "hostage-rescue"; "" out of range
const char *SourceName( Source s );	// "default", "prefix", "setting", "setting-unknown"
const char *MissingName( Missing m );	// "", "hostage", "vip", "escape"
}
