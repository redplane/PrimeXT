/*
tf_game_mode.cpp - Tactical Force P15b: game mode resolution (see tf_game_mode.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_game_mode.h"

namespace tf_game_mode
{
namespace
{
char Lower( char c ) { return ( c >= 'A' && c <= 'Z' ) ? (char)( c - 'A' + 'a' ) : c; }
bool IsSpace( char c ) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

// the setting without surrounding spaces, equal (ignoring case) to a lower-case word
bool WordIs( const char *begin, const char *end, const char *word )
{
	const char *w = word;
	for( const char *p = begin; p < end; p++, w++ )
		if( !*w || Lower( *p ) != *w )
			return false;
	return *w == 0;
}

bool PrefixIs( const char *map, const char *prefix )
{
	for( ; *prefix; map++, prefix++ )
		if( Lower( *map ) != *prefix )
			return false;
	return true;
}
}

bool FromSetting( const char *value, Mode &out, bool &known )
{
	out = Mode::Classic;
	known = true;
	if( !value )
		return false;

	const char *b = value;
	while( *b && IsSpace( *b ))
		b++;
	const char *e = b;
	while( *e )
		e++;
	while( e > b && IsSpace( e[-1] ))
		e--;

	if( b == e || WordIs( b, e, "auto" ))
		return false;
	if( WordIs( b, e, "classic" ) || WordIs( b, e, "dm" ))
		return true;
	if( WordIs( b, e, "de" ) || WordIs( b, e, "defuse" ) || WordIs( b, e, "bomb" ) || WordIs( b, e, "bombdefuse" ))
	{
		out = Mode::BombDefuse;
		return true;
	}
	if( WordIs( b, e, "elimination" ) || WordIs( b, e, "rounds" ) || WordIs( b, e, "teamrounds" ))
	{
		out = Mode::Elimination;	// P15az.7
		return true;
	}
	if( WordIs( b, e, "hostage" ) || WordIs( b, e, "hr" ) || WordIs( b, e, "rescue" ))
	{
		out = Mode::HostageRescue;	// P15cm.1
		return true;
	}
	if( WordIs( b, e, "vip" ) || WordIs( b, e, "as" ) || WordIs( b, e, "assassination" ))
	{
		out = Mode::VipAssassination;	// P15ba.1
		return true;
	}
	if( WordIs( b, e, "tdm" ) || WordIs( b, e, "teamdeathmatch" ))
	{
		out = Mode::TeamDeathmatch;
		return true;
	}
	if( WordIs( b, e, "ffa" ) || WordIs( b, e, "freeforall" ))
	{
		out = Mode::FreeForAll;	// P15y
		return true;
	}
	known = false;
	return true;
}

Mode FromMapName( const char *map, Missing &missing )
{
	missing = Missing::None;
	if( !map )
		return Mode::Classic;
	if( PrefixIs( map, "de_" ))
		return Mode::BombDefuse;
	if( PrefixIs( map, "fy_" ) || PrefixIs( map, "aim_" ))
		return Mode::Elimination;	// P15az.7 (human 2026-12-11): the default game play is team rounds
	if( PrefixIs( map, "cs_" ))
		return Mode::HostageRescue;	// P15cm.1: hostage rescue team rounds (Missing::Hostage stays in the enum, never produced again, as Missing::Vip)
	if( PrefixIs( map, "as_" ))
		return Mode::VipAssassination;	// P15ba.1: VIP assassination team rounds (Missing::Vip stays in the enum, unused)
	if( PrefixIs( map, "es_" ))
		missing = Missing::Escape;
	return Mode::Classic;
}

bool KeepsBombSites( Mode m ) { return m == Mode::BombDefuse; }

bool KeepsHostages( Mode m ) { return m == Mode::HostageRescue; }

float DefaultRoundMinutes( Mode m )
{
	return m == Mode::HostageRescue ? 5.0f : ( m == Mode::Zombie ? 3.0f : 2.5f );
}

bool HasTeams( Mode m ) { return m == Mode::BombDefuse || m == Mode::TeamDeathmatch || m == Mode::Elimination || m == Mode::HostageRescue || m == Mode::VipAssassination || m == Mode::Zombie; }

bool PlaysTeamRounds( Mode m ) { return m == Mode::BombDefuse || m == Mode::Elimination || m == Mode::HostageRescue || m == Mode::VipAssassination || m == Mode::Zombie; }

bool MapAllowsZombie( const char *map )
{
	return map && ( PrefixIs( map, "de_" ) || PrefixIs( map, "cs_" ) || PrefixIs( map, "as_" ) || PrefixIs( map, "zm_" ));
}

bool IsZombieSetting( const char *value )
{
	if( !value )
		return false;
	const char *b = value;
	while( *b && IsSpace( *b ))
		b++;
	const char *e = b;
	while( *e )
		e++;
	while( e > b && IsSpace( e[-1] ))
		e--;
	return WordIs( b, e, "zombie" );
}

bool IsGhostSetting( const char *value )
{
	if( !value )
		return false;
	const char *b = value;
	while( *b && IsSpace( *b ))
		b++;
	const char *e = b;
	while( *e )
		e++;
	while( e > b && IsSpace( e[-1] ))
		e--;
	return WordIs( b, e, "ghost" );
}

Resolution Resolve( const char *setting, const char *map, bool multiplayer, bool zombieAssetsPresent )
{
	Resolution r = { Mode::Classic, Source::Default, Missing::None, false, Mode::Classic };
	Mode m;
	bool known;
	const bool ghostSetting = IsGhostSetting( setting );
	const bool zombieSetting = IsZombieSetting( setting );
	if( zombieSetting && multiplayer && MapAllowsZombie( map ) && zombieAssetsPresent )
	{
		// P15ci.1: Zombie is a mode of its own (the setting only, never a prefix)
		r.mode = Mode::Zombie;
		r.source = Source::Setting;
	}
	else if( zombieSetting )
	{
		// a map that does not fit (or single-player): the prefix resolution, the setting itself is a known one
		r.mode = FromMapName( map, r.missing );
		r.source = Source::Setting;
		r.zombieAssetsMissing = multiplayer && MapAllowsZombie( map ) && !zombieAssetsPresent;
		r.zombieRefused = multiplayer && !r.zombieAssetsMissing;
		if( !multiplayer )
			r.mode = Mode::Zombie;	// downgraded below: spDowngraded, requested Zombie
	}
	else if( ghostSetting )
	{
		// P15cf.2: Ghost plays the map's Default mission (the prefix rows); the setting itself is a known one
		r.mode = FromMapName( map, r.missing );
		r.source = Source::Setting;
	}
	else if( FromSetting( setting, m, known ))
	{
		r.mode = m;
		r.source = known ? Source::Setting : Source::SettingUnknown;
	}
	else
	{
		bool isPrefix = map && ( PrefixIs( map, "de_" ) || PrefixIs( map, "fy_" ) || PrefixIs( map, "aim_" ) || PrefixIs( map, "cs_" ) || PrefixIs( map, "as_" ) || PrefixIs( map, "es_" ));
		r.mode = FromMapName( map, r.missing );
		r.source = isPrefix ? Source::Prefix : Source::Default;
	}
	r.requested = r.mode;
	if( !multiplayer && ( r.mode == Mode::BombDefuse || r.mode == Mode::TeamDeathmatch || r.mode == Mode::FreeForAll || r.mode == Mode::Elimination || r.mode == Mode::HostageRescue || r.mode == Mode::VipAssassination || r.mode == Mode::Zombie ))
	{
		r.mode = Mode::Classic;
		r.spDowngraded = true;
	}
	if( ghostSetting && multiplayer )
	{
		const bool fits = map && ( PrefixIs( map, "de_" ) || PrefixIs( map, "cs_" ) || PrefixIs( map, "as_" ));
		r.ghost = fits;
		r.ghostRefused = !fits;
	}
	return r;
}

const char *Name( Mode m )
{
	switch( m )
	{
	case Mode::Classic: return "classic";
	case Mode::BombDefuse: return "bomb-defuse";
	case Mode::TeamDeathmatch: return "team-deathmatch";
	case Mode::FreeForAll: return "free-for-all";
	case Mode::Elimination: return "elimination";
	case Mode::VipAssassination: return "vip-assassination";
	case Mode::Zombie: return "zombie";
	case Mode::HostageRescue: return "hostage-rescue";
	}
	return "";
}

const char *SourceName( Source s )
{
	switch( s )
	{
	case Source::Default: return "default";
	case Source::Prefix: return "prefix";
	case Source::Setting: return "setting";
	case Source::SettingUnknown: return "setting-unknown";
	}
	return "";
}

const char *MissingName( Missing m )
{
	switch( m )
	{
	case Missing::None: return "";
	case Missing::Hostage: return "hostage";
	case Missing::Vip: return "vip";
	case Missing::Escape: return "escape";
	}
	return "";
}
}
