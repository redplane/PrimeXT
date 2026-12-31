/*
tf_bot_chat.cpp - Tactical Force P15co.5: see tf_bot_chat.h
Timing and event model after SyPB (CCNHsK-Dev), chatlib.cpp / basecode.cpp / control.cpp @4c364fb; SyPB is GPL-3.0: see licenses/NOTICE.txt.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_chat.h"
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <rapidjson/document.h>
#include <rapidjson/error/en.h>

namespace tf_bot_chat
{
namespace
{
const char *const kNames[(int)Event::Count] = {
	"kill", "lucky-kill", "killed", "round-won", "round-lost", "match-end", "greeting", "waiting", "weather-rain", "weather-snow", "weather-night", "weather-storm", "zombie-taunt",
	"flank", "retreat", "retreat-blind", "spotted", "reload", "backup", "planting", "planted", "defusing", "bomb-pickup", "follow-vip", "high-ground", "route-clear", "route-hot", "zone-alarm" };

std::string Trimmed( const char *v )
{
	std::string s( v ? v : "" );
	size_t a = 0, b = s.size();
	while( a < b && ( s[a] == ' ' || s[a] == '\t' || s[a] == '"' )) a++;
	while( b > a && ( s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '"' || s[b - 1] == '\r' || s[b - 1] == '\n' )) b--;
	s = s.substr( a, b - a );
	for( char &c : s )
		if( c >= 'A' && c <= 'Z' ) c = (char)( c - 'A' + 'a' );
	return s;
}

// the placeholder names a line may hold; a '{' that starts none of them makes the line unusable
enum class Slot { None, Victim, Killer, Me, Place, Site, Count, Them };

bool SlotAt( const std::string &s, size_t at, Slot &which, size_t &len )
{
	static const struct { const char *tok; Slot slot; } t[] = { { "{victim}", Slot::Victim }, { "{killer}", Slot::Killer }, { "{me}", Slot::Me },
		{ "{place}", Slot::Place }, { "{site}", Slot::Site }, { "{count}", Slot::Count }, { "{them}", Slot::Them } };
	for( const auto &x : t )
	{
		const size_t n = strlen( x.tok );
		if( s.compare( at, n, x.tok ) == 0 )
		{
			which = x.slot;
			len = n;
			return true;
		}
	}
	return false;
}

bool LineOk( const std::string &s )
{
	if( s.empty() || (int)s.size() > kMaxLineChars )
		return false;
	for( size_t i = 0; i < s.size(); i++ )
	{
		const unsigned char c = (unsigned char)s[i];
		if( c < 32 || c > 126 || c == '"' )
			return false;
		if( c == '{' )
		{
			Slot w;
			size_t n;
			if( !SlotAt( s, i, w, n ))
				return false;
			i += n - 1;
		}
	}
	return true;
}
}

const char *const kNearMe = "near me";

Setting ParseSetting( const char *v, bool *known )
{
	const std::string s = Trimmed( v );
	bool k = true;
	Setting r = Setting::On;
	if( s == "on" ) r = Setting::On;
	else if( s == "plans" ) r = Setting::PlansOnly;
	else if( s == "off" ) r = Setting::Off;
	else k = false;
	if( known )
		*known = k;
	return r;
}

const char *SettingWord( Setting s )
{
	return s == Setting::PlansOnly ? "plans" : ( s == Setting::Off ? "off" : "on" );
}

bool AllowsReactions( Setting s ) { return s == Setting::On; }
bool AllowsPlans( Setting s ) { return s == Setting::On || s == Setting::PlansOnly; }

const char *EventName( Event e )
{
	return (int)e >= 0 && (int)e < (int)Event::Count ? kNames[(int)e] : "";
}

bool EventFromName( const char *name, Event &out )
{
	for( int i = 0; i < (int)Event::Count && name; i++ )
		if( !strcmp( kNames[i], name ))
		{
			out = (Event)i;
			return true;
		}
	return false;
}

bool IsLowPriority( Event e )
{
	return e == Event::Kill || e == Event::LuckyKill || e == Event::Killed || e == Event::Waiting || e == Event::ZombieTaunt;
}

bool IsPlan( Event e ) { return (int)e >= (int)Event::PlanFlank && (int)e < (int)Event::Count; }

Event ForSide( Event e, bool zombieSide )
{
	if( e == Event::Count )
		return e;
	if( zombieSide )
		return e == Event::Kill || e == Event::LuckyKill || e == Event::Waiting || e == Event::ZombieTaunt ? Event::ZombieTaunt : Event::Count;
	return e == Event::ZombieTaunt ? Event::Count : e;
}

Event KillEvent( int health, bool flashed )
{
	return health <= kLuckyHealth || flashed ? Event::LuckyKill : Event::Kill;
}

bool SettingAllows( Setting s, Event e )
{
	if( e == Event::Count )
		return false;
	return IsPlan( e ) ? AllowsPlans( s ) : AllowsReactions( s );
}

void ReactionGate::Reset()
{
	m_n = 0;
	for( int i = 0; i < kReactPerMinute; i++ )
	{
		m_t[i] = 0.0f;
		m_low[i] = false;
	}
}

int ReactionGate::InWindow( float now ) const
{
	int n = 0;
	for( int i = 0; i < m_n; i++ )
		if( now - m_t[i] < kReactWindow && now >= m_t[i] )
			n++;
	return n;
}

bool ReactionGate::Reserve( float now, bool lowPriority )
{
	for( int i = 0; i < m_n; i++ )
		if( now < m_t[i] )	// the clock went back (a new map): forget the old places
		{
			m_n = 0;
			break;
		}
	// keep only the places still inside the window
	float keep[kReactPerMinute];
	bool keepLow[kReactPerMinute];
	int k = 0, lows = 0;
	for( int i = 0; i < m_n; i++ )
		if( now - m_t[i] < kReactWindow )
		{
			keep[k] = m_t[i];
			keepLow[k] = m_low[i];
			if( m_low[i] ) lows++;
			k++;
		}
	for( int i = 0; i < k; i++ ) { m_t[i] = keep[i]; m_low[i] = keepLow[i]; }
	m_n = k;
	if( k >= kReactPerMinute || ( lowPriority && lows >= kLowPriorityPerMinute ))
		return false;
	m_t[k] = now;
	m_low[k] = lowPriority;
	m_n = k + 1;
	return true;
}

bool SpawnQuietOver( float now, float spawnAt )
{
	return now - spawnAt >= kSpawnQuiet;
}

unsigned Hash( unsigned x )
{
	x ^= x >> 16; x *= 0x7feb352dU;
	x ^= x >> 15; x *= 0x846ca68bU;
	x ^= x >> 16;
	return x;
}

float Unit( unsigned seed )
{
	return (float)( Hash( seed ) >> 8 ) / 16777216.0f;	// 24 bits: [0, 1)
}

bool Roll( float chance, unsigned seed )
{
	return Unit( seed ) < chance;
}

float TypingDelay( unsigned seed )
{
	return kTypingDelayMin + Unit( seed ) * ( kTypingDelayMax - kTypingDelayMin );
}

bool ParseFile( const char *json, size_t len, ChatFile &out, std::string &error )
{
	out = ChatFile();
	error.clear();
	if( !json || !len )
	{
		error = "empty";
		return false;
	}
	rapidjson::Document d;
	d.Parse( json, len );
	if( d.HasParseError())
	{
		error = std::string( rapidjson::GetParseError_En( d.GetParseError())) + " at " + std::to_string( d.GetErrorOffset());
		return false;
	}
	if( !d.IsObject())
	{
		error = "not an object";
		return false;
	}
	if( !d.HasMember( "version" ) || !d["version"].IsInt() || d["version"].GetInt() != kVersion )
	{
		error = "version is not 1";
		return false;
	}
	const char *const sections[2] = { "reactions", "plans" };
	for( int s = 0; s < 2; s++ )
	{
		if( !d.HasMember( sections[s] ) || !d[sections[s]].IsObject())
			continue;
		for( auto it = d[sections[s]].MemberBegin(); it != d[sections[s]].MemberEnd(); ++it )
		{
			Event e;
			if( !it->name.IsString() || !EventFromName( it->name.GetString(), e ) || IsPlan( e ) != ( s == 1 ))
				continue;	// an unknown group, or a group in the wrong section
			if( !it->value.IsArray())
				continue;
			bool allStrings = true;
			for( const auto &l : it->value.GetArray())
				if( !l.IsString()) allStrings = false;
			if( !allStrings )
				continue;	// the whole group is ignored
			for( const auto &l : it->value.GetArray())
			{
				const std::string line( l.GetString(), l.GetStringLength());
				if( LineOk( line ))
				{
					out.group[(int)e].push_back( line );
					out.lines++;
				}
				else
					out.dropped++;
			}
		}
	}
	for( int i = 0; i < (int)Event::Count; i++ )
		if( !out.group[i].empty())
			out.groups++;
	return true;
}

bool Expand( const std::string &line, const Fill &f, std::string &out )
{
	std::string r;
	for( size_t i = 0; i < line.size(); i++ )
	{
		Slot w;
		size_t n;
		if( line[i] == '{' && SlotAt( line, i, w, n ))
		{
			const char *v = nullptr;
			char num[16];
			switch( w )
			{
			case Slot::Victim: v = f.victim; break;
			case Slot::Killer: v = f.killer; break;
			case Slot::Me: v = f.me; break;
			case Slot::Place: v = f.place; break;
			case Slot::Site: v = f.site; break;
			case Slot::Count:
				if( f.count >= 0 ) { snprintf( num, sizeof( num ), "%d", f.count ); v = num; }
				break;
			case Slot::Them:	// the count said for a plan line: "just 1", "3 of them"
				if( f.count == 1 ) snprintf( num, sizeof( num ), "just 1" );
				else if( f.count > 1 ) snprintf( num, sizeof( num ), "%d of them", f.count );
				if( f.count >= 1 ) v = num;
				break;
			default: break;
			}
			if( !v || !v[0] )
				return false;
			r += v;
			i += n - 1;
		}
		else
			r += line[i];
	}
	out = r;
	return true;
}

int PickLine( const std::vector<std::string> &g, int lastIndex, const Fill &f, unsigned seed, std::string &out )
{
	return PickLineAvoiding( g, lastIndex, nullptr, 0, f, seed, out );
}

int PickLineAvoiding( const std::vector<std::string> &g, int lastIndex, const int *avoid, int nAvoid, const Fill &f, unsigned seed, std::string &out )
{
	std::vector<int> usable;
	std::string tmp;
	for( int i = 0; i < (int)g.size(); i++ )
		if( Expand( g[i], f, tmp ))
			usable.push_back( i );
	if( usable.empty())
		return -1;
	std::vector<int> pool;
	for( int i : usable )
	{
		bool recent = false;
		for( int k = 0; k < nAvoid; k++ )
			if( avoid && avoid[k] == i ) recent = true;
		if( i != lastIndex && !recent )
			pool.push_back( i );
	}
	if( pool.empty())	// every usable line is recent: only this bot's own last line stays excluded
		for( int i : usable )
			if( i != lastIndex )
				pool.push_back( i );
	if( pool.empty())
		pool = usable;	// the only usable line may repeat
	const int pick = pool[(size_t)( Unit( seed ) * (float)pool.size()) % pool.size()];
	Expand( g[pick], f, out );
	return pick;
}

PlanRefusal PlanAllowed( const PlanFacts &f )
{
	if( !f.multiplayer || !AllowsPlans( f.setting )) return PlanRefusal::Setting;
	if( !f.modeHasTeams || !f.onTeam ) return PlanRefusal::NoTeam;
	if( f.zombieSide ) return PlanRefusal::Zombie;
	if( !f.alive ) return PlanRefusal::Dead;
	if( !SpawnQuietOver( f.now, f.spawnAt )) return PlanRefusal::SpawnQuiet;
	if( f.now >= f.lastPlanAt && f.now - f.lastPlanAt < kPlanBotGap ) return PlanRefusal::BotGap;
	if( f.teamLinesInWindow >= kPlanTeamPerMinute ) return PlanRefusal::TeamWindow;
	return PlanRefusal::None;
}

const char *PlanRefusalName( PlanRefusal r )
{
	switch( r )
	{
	case PlanRefusal::Setting: return "setting";
	case PlanRefusal::NoTeam: return "no-team";
	case PlanRefusal::Zombie: return "zombie";
	case PlanRefusal::Dead: return "dead";
	case PlanRefusal::SpawnQuiet: return "spawn-quiet";
	case PlanRefusal::BotGap: return "bot-gap";
	case PlanRefusal::TeamWindow: return "team-window";
	default: return "";
	}
}

void TeamPlanWindow::Reset() { m_n = 0; for( int i = 0; i < kPlanTeamPerMinute; i++ ) m_t[i] = 0.0f; }

int TeamPlanWindow::InWindow( float now ) const
{
	int n = 0;
	for( int i = 0; i < m_n; i++ )
		if( now >= m_t[i] && now - m_t[i] < kPlanTeamWindow ) n++;
	return n;
}

bool TeamPlanWindow::Reserve( float now )
{
	for( int i = 0; i < m_n; i++ )
		if( now < m_t[i] ) { m_n = 0; break; }	// the clock went back
	float keep[kPlanTeamPerMinute];
	int k = 0;
	for( int i = 0; i < m_n; i++ )
		if( now - m_t[i] < kPlanTeamWindow ) keep[k++] = m_t[i];
	for( int i = 0; i < k; i++ ) m_t[i] = keep[i];
	m_n = k;
	if( k >= kPlanTeamPerMinute ) return false;
	m_t[m_n++] = now;
	return true;
}

const char *NearestLandmark( const Landmark *l, int n, float x, float y, float z, float radius )
{
	const char *best = kNearMe;
	float bestD = radius;
	for( int i = 0; l && i < n; i++ )
	{
		const float dx = l[i].x - x, dy = l[i].y - y, dz = l[i].z - z;
		const float d = sqrtf( dx * dx + dy * dy + dz * dz );
		if( d <= bestD && ( best == kNearMe || d < bestD ))
		{
			best = l[i].name;
			bestD = d;
		}
	}
	return best;
}

bool NeedsBackup( int seenEnemies, int matesNear, int healthPercent )
{
	return seenEnemies >= kBackupMinEnemies && seenEnemies > matesNear && healthPercent <= kBackupMaxHealthPct;
}

bool SpotEdge( int seenNow, float lastSeenAt, float now )
{
	return seenNow >= 1 && ( now < lastSeenAt || now - lastSeenAt >= kSpotQuiet );
}

bool HasDirectionWord( const char *text )
{
	static const char *const w[] = { "north", "south", "east", "west", "left", "right", "behind", "ahead", "in front", "above", "below", "upstairs", "downstairs" };
	std::string t( text ? text : "" );
	for( char &c : t ) if( c >= 'A' && c <= 'Z' ) c = (char)( c - 'A' + 'a' );
	for( const char *x : w )
	{
		size_t at = 0;
		const size_t n = strlen( x );
		while(( at = t.find( x, at )) != std::string::npos )
		{
			const bool lb = at == 0 || !( t[at - 1] >= 'a' && t[at - 1] <= 'z' );
			const bool rb = at + n >= t.size() || !( t[at + n] >= 'a' && t[at + n] <= 'z' );
			if( lb && rb ) return true;
			at += n;
		}
	}
	return false;
}
}
