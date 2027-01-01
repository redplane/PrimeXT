/*
tf_create_server.cpp - Tactical Force P15ax.4: see tf_create_server.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_create_server.h"
#include "tf_game_mode.h"
#include "weapons/tf_map_loadout.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

namespace tf_create_server
{
const char *ModeName( Mode m )
{
	switch( m )
	{
	case Mode::Default: return "Default";
	case Mode::TeamDeathmatch: return "Team Deathmatch";
	case Mode::FreeForAll: return "Free for all";
	case Mode::Ghost: return "Ghost";
	case Mode::Zombie: return "Zombie";
	}
	return "";
}

const char *ModeSetting( Mode m )
{
	switch( m )
	{
	case Mode::TeamDeathmatch: return "tdm";
	case Mode::FreeForAll: return "ffa";
	case Mode::Ghost: return "ghost";
	case Mode::Zombie: return "zombie";
	default: return "";
	}
}

bool ModeFromSaved( const char *saved, Mode &out )
{
	out = Mode::Default;
	if( !saved )
		return false;
	for( Mode m : { Mode::Default, Mode::TeamDeathmatch, Mode::FreeForAll, Mode::Ghost, Mode::Zombie } )
		if( !strcmp( saved, ModeName( m )))
		{
			out = m;
			return true;
		}
	return false;
}

DefaultPlay DefaultPlayFor( const char *map )
{
	if( !map || !map[0] )
		return DefaultPlay::Deathmatch;
	tf_game_mode::Missing missing = tf_game_mode::Missing::None;
	const tf_game_mode::Mode m = tf_game_mode::FromMapName( map, missing );
	if( m == tf_game_mode::Mode::BombDefuse )
		return DefaultPlay::BombDefuse;
	if( m == tf_game_mode::Mode::Elimination || m == tf_game_mode::Mode::HostageRescue )	// P15cm.1: cs_ plays hostage rescue, still listed as team rounds (H2)
		return tf_map_loadout::RuleForMap( map ) == tf_map_loadout::MapRule::MeleeOnly ? DefaultPlay::MeleeTeamRounds : DefaultPlay::TeamRounds;
	if( m == tf_game_mode::Mode::VipAssassination )
		return DefaultPlay::VipRounds;	// P15ba.1
	return DefaultPlay::Deathmatch;
}

const char *DefaultPlayLabel( DefaultPlay p )
{
	switch( p )
	{
	case DefaultPlay::BombDefuse: return "bomb defuse";
	case DefaultPlay::Deathmatch: return "deathmatch";
	case DefaultPlay::MeleeTeamRounds: return "team rounds, melee only";
	case DefaultPlay::TeamRounds: return "team rounds";
	case DefaultPlay::VipRounds: return "VIP assassination";
	}
	return "";
}

int MapEntry( const char *map, char *out, int size )
{
	if( !out || size <= 0 )
		return 0;
	const std::string s = std::string( map ? map : "" ) + ": " + DefaultPlayLabel( DefaultPlayFor( map ));
	if( (int)s.size() >= size )
	{
		out[0] = '\0';
		return 0;
	}
	memcpy( out, s.c_str(), s.size() + 1 );
	return (int)s.size();
}

bool RoundsActive( Mode m, const char *map )
{
	if( m == Mode::Ghost )
		return MapFits( GamePlay::Ghost, map );	// P15cf.2: de_, cs_, as_ only
	if( m == Mode::Zombie )
		return MapFits( GamePlay::Zombie, map );	// P15ci.1: de_, cs_, as_, zm_
	return m == Mode::Default && DefaultPlayFor( map ) != DefaultPlay::Deathmatch;
}

namespace
{
bool WholeNumber( const char *text, int &out )
{
	if( !text || !text[0] )
		return false;
	char *end = nullptr;
	const long v = strtol( text, &end, 10 );
	if( end == text || *end != '\0' )
		return false;
	out = (int)v;
	return true;
}
}

int TargetFromSaved( const char *saved )
{
	int v;
	if( WholeNumber( saved, v ))
		for( int t : kTargets )
			if( t == v )
				return v;
	return kDefaultTarget;
}

int PlayersFromSaved( const char *saved )
{
	int v;
	if( WholeNumber( saved, v ))
		for( int p : kPlayers )
			if( p == v )
				return v;
	return kDefaultPlayers;
}

namespace
{
std::string Trim( const std::string &s )
{
	size_t a = 0, b = s.size();
	while( a < b && s[a] == ' ' ) a++;
	while( b > a && s[b - 1] == ' ' ) b--;
	return s.substr( a, b - a );
}
}

std::string RoomName( const char *typed )
{
	std::string s;
	for( const char *p = typed ? typed : ""; *p; p++ )
	{
		const unsigned char c = (unsigned char)*p;
		if( c < 0x20 || c == 0x7f )
			continue;
		s += ( c == '\\' || c == '"' ) ? ' ' : (char)c;
	}
	s = Trim( s );
	if( (int)s.size() > kNameMaxBytes )
	{
		size_t cut = kNameMaxBytes;
		while( cut > 0 && ( (unsigned char)s[cut] & 0xC0 ) == 0x80 )
			cut--;	// do not cut a UTF-8 character in two
		s = Trim( s.substr( 0, cut ));
	}
	return s.empty() ? std::string( kDefaultRoomName ) : s;
}

PasswordCheck CheckPassword( const char *typed )
{
	if( !typed )
		return PasswordCheck::Ok;
	int n = 0;
	for( const char *p = typed; *p; p++, n++ )
	{
		const unsigned char c = (unsigned char)*p;
		if( c < '!' || c > '~' || c == '\\' || c == '"' || c == ';' )
			return PasswordCheck::BadChar;
	}
	return n > kPasswordMaxChars ? PasswordCheck::TooLong : PasswordCheck::Ok;
}

int PlayersWanted( const char *saved )
{
	int v;
	if( WholeNumber( saved, v ) && v >= kMinPlayers && v <= kMaxPlayers )
		return v;
	return kDefaultPlayers;
}

int PlayersFor( int wanted, int capacity )
{
	return wanted <= capacity ? wanted : capacity;
}

StartCheck Plan( const Form &f, bool mapInstalled, StartPlan &out )
{
	if( f.map.empty() || !mapInstalled )
		return StartCheck::NoMap;
	if( CheckPassword( f.password.c_str()) != PasswordCheck::Ok )
		return StartCheck::BadPassword;
	out.hostname = RoomName( f.room.c_str());
	out.password = f.password;
	out.modeSetting = ModeSetting( f.mode );
	out.map = f.map;
	out.target = TargetFromSaved( std::to_string( f.target ).c_str());
	int players = f.players;
	const bool capKnown = f.capacity >= kMinPlayers && f.capacity <= kMaxPlayers;
	if( capKnown )
		players = PlayersFor( players, f.capacity );	// never more than the map holds
	// a count of the list, or (P15ce.9) the map's own maximum when it is odd (the list offers it as an extra item); anything else falls back to the default
	out.players = ( capKnown && players == f.capacity ) ? players : PlayersFromSaved( std::to_string( players ).c_str());
	return StartCheck::Ok;
}
// ---- P15bs.1: game play first; P15cf.2: four game plays ----
const char *GamePlayName( GamePlay g )
{
	switch( g )
	{
	case GamePlay::Default: return "Default";
	case GamePlay::TeamDeathmatch: return "Team Deathmatch";
	case GamePlay::FreeForAll: return "Free For All";
	case GamePlay::Ghost: return "Ghost";
	case GamePlay::Zombie: return "Zombie";
	default: break;
	}
	return "";
}

static bool SameLabel( const char *a, const char *b )
{
#ifdef _WIN32
	return !_stricmp( a, b );
#else
	return !strcasecmp( a, b );
#endif
}

bool GamePlayFromSaved( const char *saved, GamePlay &out )
{
	out = kDefaultGamePlay;
	if( !saved )
		return false;
	for( int i = 0; i < (int)GamePlay::Count; i++ )
	{
		const GamePlay g = (GamePlay)i;
		if( SameLabel( saved, GamePlayName( g )))
		{
			out = g;
			return true;
		}
	}
	// the P15bs.1 round labels migrate to Default
	if( SameLabel( saved, "Bomb Defuse" ) || SameLabel( saved, "Team Rounds" ) || SameLabel( saved, "VIP Assassination" ))
		return true;
	return false;
}

GamePlay GamePlayFromOld( const char *savedMode )
{
	Mode m = Mode::Default;
	ModeFromSaved( savedMode, m );
	if( m == Mode::TeamDeathmatch )
		return GamePlay::TeamDeathmatch;
	if( m == Mode::FreeForAll )
		return GamePlay::FreeForAll;
	return GamePlay::Default;
}

bool IsRoundBased( GamePlay g )
{
	return g == GamePlay::Default || g == GamePlay::Ghost || g == GamePlay::Zombie;	// P15cf.2, P15ci.1
}

Mode ModeFor( GamePlay g )
{
	if( g == GamePlay::TeamDeathmatch )
		return Mode::TeamDeathmatch;
	if( g == GamePlay::FreeForAll )
		return Mode::FreeForAll;
	if( g == GamePlay::Ghost )
		return Mode::Ghost;
	if( g == GamePlay::Zombie )
		return Mode::Zombie;
	return Mode::Default;
}

bool MapFits( GamePlay g, const char *map )
{
	if( !map || !map[0] )
		return false;
	switch( g )
	{
	case GamePlay::Default: return DefaultPlayFor( map ) != DefaultPlay::Deathmatch;
	case GamePlay::TeamDeathmatch:
	case GamePlay::FreeForAll:
	case GamePlay::Ghost:	// P15cf.2: the same map rule
	{
		// P15cd.1 (human 2026-12-22): TDM and FFA play only de_, cs_ and as_ maps (letter case of the prefix ignored)
		const DefaultPlay p = DefaultPlayFor( map );
		return p == DefaultPlay::BombDefuse || p == DefaultPlay::TeamRounds || p == DefaultPlay::VipRounds;
	}
	case GamePlay::Zombie:
		return tf_game_mode::MapAllowsZombie( map );	// P15ci.1 (Z2): de_, cs_, as_, zm_ (a zm_ map has no Default play)
	default: break;
	}
	return false;
}

int DefaultRoundSeconds( GamePlay g )
{
	return g == GamePlay::Zombie ? kDefaultZombieRoundSeconds : kDefaultRoundSeconds;
}

int DefaultRoundSecondsFor( GamePlay g, const char *map )
{
	if( g == GamePlay::Default || g == GamePlay::Ghost )
	{
		tf_game_mode::Missing missing = tf_game_mode::Missing::None;
		if( map && tf_game_mode::FromMapName( map, missing ) == tf_game_mode::Mode::HostageRescue )
			return kDefaultHostageRoundSeconds;
	}
	return DefaultRoundSeconds( g );
}

namespace
{
template<int N> int FromList( const char *saved, const int ( &list )[N], int def )
{
	int v;
	if( WholeNumber( saved, v ))
		for( int x : list )
			if( x == v )
				return v;
	return def;
}
}

int TdmKillsFromSaved( const char *saved ) { return FromList( saved, kTdmKills, kDefaultTdmKills ); }
int FfaKillsFromSaved( const char *saved ) { return FromList( saved, kFfaKills, kDefaultFfaKills ); }
int MatchMinutesFromSaved( const char *saved ) { return FromList( saved, kMatchMinutes, kDefaultMatchMinutes ); }

RoundTimeCheck ParseRoundTime( const char *typed, int &seconds )
{
	const std::string t = Trim( typed ? typed : "" );
	if( t.empty())
	{
		seconds = kDefaultRoundSeconds;
		return RoundTimeCheck::Ok;
	}
	size_t i = 0;
	int minutes = 0, digits = 0;
	while( i < t.size() && t[i] >= '0' && t[i] <= '9' )
	{
		minutes = minutes * 10 + ( t[i] - '0' );
		i++;
		if( ++digits > 2 )
			return RoundTimeCheck::BadFormat;
	}
	if( digits == 0 )
		return RoundTimeCheck::BadFormat;
	int secs = 0;
	if( i < t.size())
	{
		// ":ss", exactly two digits and nothing after
		if( t[i] != ':' || t.size() != i + 3 || t[i + 1] < '0' || t[i + 1] > '9' || t[i + 2] < '0' || t[i + 2] > '9' )
			return RoundTimeCheck::BadFormat;
		secs = ( t[i + 1] - '0' ) * 10 + ( t[i + 2] - '0' );
		if( secs > 59 )
			return RoundTimeCheck::BadFormat;
	}
	const int total = minutes * 60 + secs;
	if( total < kMinRoundSeconds || total > kMaxRoundSeconds )
		return RoundTimeCheck::OutOfRange;
	seconds = total;
	return RoundTimeCheck::Ok;
}

std::string FormatRoundTime( int seconds )
{
	char buf[32];
	snprintf( buf, sizeof( buf ), "%d:%02d", seconds / 60, seconds % 60 );
	return buf;
}

std::string RoundTimeSetting( int seconds )
{
	char buf[48];
	snprintf( buf, sizeof( buf ), "%.6f", seconds / 60.0 );
	std::string s = buf;
	while( !s.empty() && s.back() == '0' )
		s.pop_back();
	if( !s.empty() && s.back() == '.' )
		s.pop_back();
	return s;
}

const char *BotDifficultyName( int d )
{
	static const char *const names[kBotDifficultyCount] = { "Easy", "Normal", "Hard", "Expert" };
	return d >= 0 && d < kBotDifficultyCount ? names[d] : "";
}

int BotDifficultyFromSaved( const char *saved )
{
	int v;
	if( WholeNumber( saved, v ) && v >= 0 && v < kBotDifficultyCount )
		return v;
	return kDefaultBotDifficulty;
}

const char *BotChatLabel( BotChat b )
{
	static const char *const names[(int)BotChat::Count] = { "On", "Team plans only", "Off" };
	return (int)b >= 0 && b < BotChat::Count ? names[(int)b] : "";
}

const char *BotChatWord( BotChat b )
{
	static const char *const words[(int)BotChat::Count] = { "on", "plans", "off" };
	return (int)b >= 0 && b < BotChat::Count ? words[(int)b] : "";
}

BotChat BotChatFromSaved( const char *saved )
{
	if( !saved )
		return kDefaultBotChat;
	const std::string s = Trim( saved );
	for( int i = 0; i < (int)BotChat::Count; i++ )
	{
		const std::string w = BotChatWord( (BotChat)i ), l = BotChatLabel( (BotChat)i );
		if( s.size() == w.size() && SameLabel( s.c_str(), w.c_str()) ) return (BotChat)i;
		if( s.size() == l.size() && SameLabel( s.c_str(), l.c_str()) ) return (BotChat)i;
	}
	return kDefaultBotChat;
}

const char *SpectateName( Spectate s )
{
	static const char *const names[(int)Spectate::Count] = { "Team locked", "Inter-team locked", "Free look" };
	return (int)s >= 0 && s < Spectate::Count ? names[(int)s] : "";
}

const char *SpectateSetting( Spectate s )
{
	static const char *const values[(int)Spectate::Count] = { "team", "all", "free" };
	return (int)s >= 0 && s < Spectate::Count ? values[(int)s] : "team";
}

Spectate SpectateFromSaved( const char *saved )
{
	if( !saved )
		return kDefaultSpectate;
	for( int i = 0; i < (int)Spectate::Count; i++ )
	{
		const Spectate s = (Spectate)i;
		if( SameLabel( saved, SpectateName( s )) || SameLabel( saved, SpectateSetting( s )))
			return s;
	}
	return kDefaultSpectate;
}

StartCheck PlanGame( const GameForm &f, bool mapInstalled, GamePlan &out )
{
	if( f.map.empty() || !mapInstalled )
		return StartCheck::NoMap;
	if( !MapFits( f.play, f.map.c_str()))
		return StartCheck::MapNotForPlay;
	if( CheckPassword( f.password.c_str()) != PasswordCheck::Ok )
		return StartCheck::BadPassword;
	const bool rounds = IsRoundBased( f.play );
	int seconds = kDefaultRoundSeconds;
	if( rounds && ParseRoundTime( f.roundTime.c_str(), seconds ) != RoundTimeCheck::Ok )
		return StartCheck::BadRoundTime;
	const int defaultSeconds = DefaultRoundSecondsFor( f.play, f.map.c_str());
	if( rounds && Trim( f.roundTime ).empty())
		seconds = defaultSeconds;	// P15cm.7 (H45): an empty field is the default of this play on this map (hostage rescue 5:00)

	Form base = { f.room, ModeFor( f.play ), f.map, f.target, f.players, f.password, f.capacity };
	StartPlan sp;
	Plan( base, true, sp );
	out.base = sp;
	out.play = f.play;
	out.roundSeconds = rounds ? seconds : 0;
	out.matchMinutes = rounds ? 0 : MatchMinutesFromSaved( std::to_string( f.matchMinutes ).c_str());
	out.kills = 0;
	if( f.play == GamePlay::TeamDeathmatch ) out.kills = TdmKillsFromSaved( std::to_string( f.kills ).c_str());
	if( f.play == GamePlay::FreeForAll ) out.kills = FfaKillsFromSaved( std::to_string( f.kills ).c_str());
	out.fillBots = f.fillBots;
	out.autoKickBots = f.fillBots ? f.autoKickBots : true;	// P15ca.21: a hidden box has no effect
	out.botDifficulty = BotDifficultyFromSaved( std::to_string( f.botDifficulty ).c_str());
	out.spectate = (int)f.spectate >= 0 && f.spectate < Spectate::Count ? f.spectate : kDefaultSpectate;

	out.settings.clear();
	out.settings.push_back( { "tf_mode", sp.modeSetting } );
	if( rounds )
	{
		out.settings.push_back( { "tf_rounds_target", std::to_string( sp.target ) } );
		// P15cm.7 (H45): the default time is sent as 0 = "the mode's own default" so a later map of another mode (a vote, a rotation) keeps its own default; a time the host typed is explicit and wins
		out.settings.push_back( { "mp_roundtime", seconds == defaultSeconds ? std::string( "0" ) : RoundTimeSetting( seconds ) } );
	}
	else if( f.play == GamePlay::TeamDeathmatch )
	{
		out.settings.push_back( { "mp_tdm_killlimit", std::to_string( out.kills ) } );
		out.settings.push_back( { "mp_tdm_timelimit", std::to_string( out.matchMinutes ) } );
	}
	else
	{
		out.settings.push_back( { "mp_ffa_fraglimit", std::to_string( out.kills ) } );
		out.settings.push_back( { "mp_ffa_timelimit", std::to_string( out.matchMinutes ) } );
	}
	out.settings.push_back( { "tf_bot_quota_mode", f.fillBots ? "fill" : "normal" } );
	out.settings.push_back( { "tf_bot_quota", f.fillBots ? std::to_string( sp.players ) : std::string( "0" ) } );
	out.settings.push_back( { "tf_bot_auto_kick", out.autoKickBots ? "1" : "0" } );	// P15ca.21
	out.settings.push_back( { "tf_bot_difficulty", std::to_string( out.botDifficulty ) } );
	out.settings.push_back( { "tf_spectate_mode", SpectateSetting( out.spectate ) } );	// P15ca.15: always the last one

	// P15ck.8: the host's weather. A choice the game play does not offer is Random; Off still sends both words
	tf_weather_choice::HostKind wk = f.weather;
	tf_weather_choice::HostTime wt = f.weatherTime;
	FitWeatherToPlay( f.play, wk, wt );
	out.weather.clear();
	out.weather.push_back( { "tf_weather", tf_weather_choice::SettingWord( wk ) } );
	out.weather.push_back( { "tf_weather_time", tf_weather_choice::SettingWord( wt ) } );
	// P15co.5: the host's Bot chat, apart from `settings` like the weather
	out.botChat = { "tf_bot_chat", BotChatWord( (int)f.botChat >= 0 && f.botChat < BotChat::Count ? f.botChat : kDefaultBotChat ) };
	// P15cr.5: the host's Zombie type; a non-Zombie form sends classic (every map reached without a vote uses it)
	{
		const tf_zombie_type::ZombieType zt = f.play == GamePlay::Zombie && (int)f.zombieType >= 0 && f.zombieType < tf_zombie_type::ZombieType::Count ? f.zombieType : tf_zombie_type::kDefaultType;
		out.zombieType = { "tf_zombie_type", tf_zombie_type::Word( zt ) };
	}
	// P15cz.3: the host's Sub game play; a game play without the row sends default
	{
		const tf_deathmatch_type::DeathmatchType dt = DeathmatchTypeRowShown( f.play ) && (int)f.deathmatchType >= 0 && f.deathmatchType < tf_deathmatch_type::DeathmatchType::Count ? f.deathmatchType : tf_deathmatch_type::kDefaultType;
		out.deathmatchType = { "tf_deathmatch_type", tf_deathmatch_type::Word( dt ) };
		// P15dc.2 (D2.1): the host's Weapon order; random while the row is hidden
		const tf_gungame_order::Order go = GunGameOrderRowShown( f.play, dt ) && (int)f.gungameOrder >= 0 && f.gungameOrder < tf_gungame_order::Order::Count ? f.gungameOrder : tf_gungame_order::kDefaultOrder;
		out.gungameOrder = { "tf_gungame_order", tf_gungame_order::Word( go ) };
	}
	return StartCheck::Ok;
}

bool ZombieTypeRowShown( GamePlay g )
{
	return g == GamePlay::Zombie;
}

bool DeathmatchTypeRowShown( GamePlay g )
{
	return g == GamePlay::TeamDeathmatch || g == GamePlay::FreeForAll;
}

bool GunGameOrderRowShown( GamePlay g, tf_deathmatch_type::DeathmatchType t )
{
	return DeathmatchTypeRowShown( g ) && ( t == tf_deathmatch_type::DeathmatchType::GunGame || t == tf_deathmatch_type::DeathmatchType::Random );
}

std::vector<tf_weather_choice::HostKind> WeatherKindsFor( GamePlay g )
{
	std::vector<tf_weather_choice::HostKind> v;
	for( int i = 0; i < (int)tf_weather_choice::HostKind::Count; i++ )
		if( WeatherOffered( g, (tf_weather_choice::HostKind)i ))
			v.push_back( (tf_weather_choice::HostKind)i );
	return v;
}

std::vector<tf_weather_choice::HostTime> WeatherTimesFor( GamePlay g )
{
	std::vector<tf_weather_choice::HostTime> v;
	for( int i = 0; i < (int)tf_weather_choice::HostTime::Count; i++ )
		if( WeatherOffered( g, (tf_weather_choice::HostTime)i ))
			v.push_back( (tf_weather_choice::HostTime)i );
	return v;
}

bool WeatherOffered( GamePlay g, tf_weather_choice::HostKind k )
{
	return ( g != GamePlay::Ghost && g != GamePlay::Zombie ) || tf_weather_choice::OfferedInDark( k );
}

bool WeatherOffered( GamePlay g, tf_weather_choice::HostTime t )
{
	return ( g != GamePlay::Ghost && g != GamePlay::Zombie ) || tf_weather_choice::OfferedInDark( t );
}

tf_weather_choice::HostKind WeatherKindFromSaved( const char *saved )
{
	tf_weather_choice::HostKind k;
	tf_weather_choice::FromSetting( saved, k );	// unknown: false and Random
	return k;
}

tf_weather_choice::HostTime WeatherTimeFromSaved( const char *saved )
{
	tf_weather_choice::HostTime t;
	tf_weather_choice::FromSetting( saved, t );
	return t;
}

bool FitWeatherToPlay( GamePlay g, tf_weather_choice::HostKind &k, tf_weather_choice::HostTime &t )
{
	bool changed = false;
	if( !WeatherOffered( g, k ))
	{
		k = tf_weather_choice::HostKind::Random;
		changed = true;
	}
	if( !WeatherOffered( g, t ))
	{
		t = tf_weather_choice::HostTime::Random;
		changed = true;
	}
	return changed;
}

bool WeatherTimeActive( tf_weather_choice::HostKind k )
{
	return k != tf_weather_choice::HostKind::Off;
}
}
