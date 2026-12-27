/*
tf_bot_chat_server.cpp - Tactical Force P15co.5: see tf_bot_chat_server.h
Timing and event model after SyPB (CCNHsK-Dev), chatlib.cpp / basecode.cpp / control.cpp @4c364fb; SyPB is GPL-3.0: see licenses/NOTICE.txt.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "gamerules/gamerules.h"
#include "gamerules/tf_mode.h"
#include "bot/tf_bot_chat_server.h"
#include "bot/tf_bot_manager.h"
#include "tf_chat_server.h"
#include "tf_zombie_server.h"
#include "tf_weather_server.h"
#include "tf_build.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <vector>

using namespace tf_bot_chat;

namespace tf_bot_chat_server
{
namespace
{
const char *const kFile = "data/bots/chat.json";
constexpr int kSlots = 33, kMaxSched = 96, kMaxQueue = 24;

cvar_t tf_bot_chat_cvar = { "tf_bot_chat", "on", FCVAR_SERVER };
#ifdef TF_DEV_TESTS
cvar_t tf_dev_bot_chat_chance_cvar = { "tf_dev_bot_chat_chance", "-1", 0 };	// -1 = the real kReactChance; 0..1 overrides (evidence runs)
cvar_t tf_dev_bot_chat_shot_cvar = { "tf_dev_bot_chat_shot", "0", 0 };	// N > 0: the listen host takes a screenshot 0.8 s after each of the next N bot lines (evidence runs; counts down)
float g_shotAt = 0.0f;
#endif

struct BotState
{
	bool known = false, wasAlive = false, wasZombie = false, wasWaiting = false, greeted = false, weatherDone = false;
	float spawnAt = -1000.0f, nextWait = 0.0f;
	int last[(int)Event::Count];
	BotState() { for( int i = 0; i < (int)Event::Count; i++ ) last[i] = -1; }
};
struct Sched { bool used = false; int slot = 0; Event e = Event::Greeting; float at = 0.0f; };
struct Queued { bool used = false; int slot = 0; Event e = Event::Kill; int idx = -1; float at = 0.0f; std::string text; };

ChatFile g_file;
bool g_fileOk = false;
std::string g_fileWhy = "not loaded";
BotState g_bot[kSlots];
Sched g_sched[kMaxSched];
Queued g_queue[kMaxQueue];
ReactionGate g_gate;
int g_recent[(int)Event::Count][kRecentLines];	// the lines any bot picked last in each group (-1 = none): another bot does not repeat them at once
std::string g_unknownLogged;
float g_nextFrame = 0.0f;
float g_roundAt = 0.0f;	// a round result waiting to be offered (0 = none): the round that ends the match is followed by the intermission in the same frame, and "gg" then replaces the result
int g_roundWinner = 0;
constexpr float kRoundResultDelay = 0.5f;
// counters (tf_dev_bot_chat state)
int g_sent[(int)Event::Count];
int g_skipped[8];
const char *const kWhy[8] = { "setting", "spawn-quiet", "chance", "server-window", "no-lines", "disconnected", "side", "dropped" };
enum Why { WhySetting = 0, WhySpawnQuiet, WhyChance, WhyWindow, WhyNoLines, WhyGone, WhySide, WhyDropped };

CBasePlayer *PlayerAt( int i )
{
	CBaseEntity *e = i >= 1 && i <= gpGlobals->maxClients ? UTIL_PlayerByIndex( i ) : nullptr;
	return e && e->IsPlayer() && FBitSet( e->pev->flags, FL_CLIENT ) ? (CBasePlayer *)e : nullptr;
}

CBasePlayer *BotAt( int i )
{
	CBasePlayer *p = PlayerAt( i );
	return p && FBitSet( p->pev->flags, FL_FAKECLIENT ) && tf_bot_manager::IsBot( p ) ? p : nullptr;
}

unsigned Seed( void ) { return (unsigned)RANDOM_LONG( 0, 0x7fffffff ) ^ ( (unsigned)RANDOM_LONG( 0, 0x7fffffff ) << 1 ); }

float Chance( void )
{
#ifdef TF_DEV_TESTS
	if( tf_dev_bot_chat_chance_cvar.value >= 0.0f )
		return tf_dev_bot_chat_chance_cvar.value > 1.0f ? 1.0f : tf_dev_bot_chat_chance_cvar.value;
#endif
	return kReactChance;
}

void Skip( int slot, Event e, Why w )
{
	g_skipped[w]++;
	ALERT( at_aiconsole, "TFBOTCHAT skip bot=%d event=%s why=%s\n", slot, EventName( e ), kWhy[w] );
}

bool IsZombieSide( CBasePlayer *p ) { return p && tf_zombie_server::IsZombie( p ); }

// weather event of this map's plan, Event::Count = none
Event WeatherEvent( void )
{
	if( !tf_weather_server::Active())
		return Event::Count;
	const tf_weather_rules::Plan &p = tf_weather_server::CurrentPlan();
	if( p.storm ) return Event::WeatherStorm;
	if( p.precip == tf_weather_rules::Precip::Snow ) return Event::WeatherSnow;
	if( p.precip == tf_weather_rules::Precip::Rain ) return Event::WeatherRain;
	if( p.time == tf_weather_rules::TimeOfDay::Night ) return Event::WeatherNight;
	return Event::Count;
}

void ScheduleAt( int slot, Event e, float at )
{
	for( Sched &s : g_sched )
		if( !s.used )
		{
			s.used = true; s.slot = slot; s.e = e; s.at = at;
			return;
		}
}

bool QueueFull( void )
{
	for( const Queued &q : g_queue )
		if( !q.used ) return false;
	return true;
}

void Enqueue( int slot, Event e, int idx, const std::string &text, float now )
{
	for( Queued &q : g_queue )
		if( !q.used )
		{
			q.used = true; q.slot = slot; q.e = e; q.idx = idx; q.text = text;
			q.at = now + TypingDelay( Seed());
			return;
		}
}

// one event for one bot through every gate; `force` (test build) skips the chance, the spawn quiet and the server window. true = a line was queued
bool Offer( int slot, Event raw, const Fill &fillIn, bool force = false )
{
	const float now = gpGlobals->time;
	CBasePlayer *bot = BotAt( slot );
	if( !bot ) { Skip( slot, raw, WhyGone ); return false; }
	if( !AllowsReactions( CurrentSetting()) || IsPlan( raw ))
	{
		Skip( slot, raw, WhySetting );
		return false;
	}
	const Event e = ForSide( raw, IsZombieSide( bot ));
	if( e == Event::Count ) { Skip( slot, raw, WhySide ); return false; }
	BotState &st = g_bot[slot];
	if( !force && !SpawnQuietOver( now, st.spawnAt )) { Skip( slot, e, WhySpawnQuiet ); return false; }
	if( !g_fileOk || g_file.group[(int)e].empty()) { Skip( slot, e, WhyNoLines ); return false; }
	if( !force && !Roll( Chance(), Seed())) { Skip( slot, e, WhyChance ); return false; }
	Fill f = fillIn;
	const std::string me = STRING( bot->pev->netname );
	f.me = me.c_str();
	std::string text;
	const int idx = PickLineAvoiding( g_file.group[(int)e], st.last[(int)e], g_recent[(int)e], kRecentLines, f, Seed(), text );
	if( idx < 0 ) { Skip( slot, e, WhyNoLines ); return false; }
	if( QueueFull()) { Skip( slot, e, WhyWindow ); return false; }
	if( !force && !g_gate.Reserve( now, IsLowPriority( e ))) { Skip( slot, e, WhyWindow ); return false; }
	for( int i = kRecentLines - 1; i > 0; i-- )
		g_recent[(int)e][i] = g_recent[(int)e][i - 1];
	g_recent[(int)e][0] = idx;
	Enqueue( slot, e, idx, text, now );
	return true;
}

void OfferAll( Event e )
{
	int order[kSlots], n = 0;
	for( int i = 1; i <= gpGlobals->maxClients && i < kSlots; i++ )
		if( BotAt( i ))
			order[n++] = i;
	for( int i = n - 1; i > 0; i-- )	// a random order: the 2 places are not always the lowest slots
	{
		const int j = RANDOM_LONG( 0, i );
		const int t = order[i]; order[i] = order[j]; order[j] = t;
	}
	for( int i = 0; i < n; i++ )
	{
		Event ev = e;
		if( e == Event::RoundWon || e == Event::RoundLost ) ev = e;	// the caller already chose per team
		Offer( order[i], ev, Fill());
	}
}

void LoadFile( void )
{
	g_file = ChatFile();
	g_fileOk = false;
	int length = 0;
	char *data = (char *)LOAD_FILE( (char *)kFile, &length );
	std::string error;
	if( !data || length <= 0 )
		error = "missing";
	else if( !ParseFile( data, (size_t)length, g_file, error ))
		error = "broken";
	else
	{
		g_fileOk = true;
		ALERT( at_console, "TFBOTCHAT file ok groups=%d lines=%d dropped=%d\n", g_file.groups, g_file.lines, g_file.dropped );
	}
	if( data )
		FREE_FILE( data );
	if( !g_fileOk )
	{
		g_fileWhy = error;
		const bool missing = error == "missing";
		ALERT( at_console, "TFBOTCHAT file %s why=\"%s\" (the bots stay silent)\n", missing ? "missing" : "broken", error.c_str());
		g_file = ChatFile();
	}
}

void Send( Queued &q )
{
	CBasePlayer *bot = BotAt( q.slot );
	q.used = false;
	if( !bot ) return;
	if( !SettingAllows( CurrentSetting(), q.e ))	// the setting changed while the line was being typed: dropped, the place is not given back
	{
		g_skipped[WhyDropped]++;
		ALERT( at_aiconsole, "TFBOTCHAT skip bot=%d event=%s why=dropped\n", q.slot, EventName( q.e ));
		return;
	}
	g_bot[q.slot].last[(int)q.e] = q.idx;
	g_sent[(int)q.e]++;
	ALERT( at_console, "TFBOTCHAT line bot=%d kind=%s event=%s channel=all text=\"%s\" t=%.1f\n", q.slot, IsPlan( q.e ) ? "plan" : "reaction", EventName( q.e ), q.text.c_str(), gpGlobals->time );
	tf_chat_server::BotSay( bot, tf_chat::Channel::Everyone, q.text.c_str());
#ifdef TF_DEV_TESTS
	if( tf_dev_bot_chat_shot_cvar.value > 0.5f && g_shotAt <= 0.0f )
		g_shotAt = gpGlobals->time + 0.8f;
#endif
}

#ifdef TF_DEV_TESTS
void State( void )
{
	const float now = gpGlobals->time;
	char s[320];
	snprintf( s, sizeof( s ), "TFBOTCHAT state setting=%s file=%s%s%s window=%d/%d chance=%.2f queued=", SettingWord( CurrentSetting()), g_fileOk ? "ok" : "none", g_fileOk ? "" : " why=", g_fileOk ? "" : g_fileWhy.c_str(),
		g_gate.InWindow( now ), kReactPerMinute, Chance());
	int q = 0;
	for( const Queued &x : g_queue ) if( x.used ) q++;
	ALERT( at_console, "%s%d sent=", s, q );
	for( int i = 0; i < (int)Event::Count; i++ )
		if( g_sent[i] )
			ALERT( at_console, "%s:%d ", EventName( (Event)i ), g_sent[i] );
	ALERT( at_console, "skipped=" );
	for( int i = 0; i < 8; i++ )
		ALERT( at_console, "%s:%d ", kWhy[i], g_skipped[i] );
	ALERT( at_console, "\n" );
}

void Dev_f( void )
{
	const char *w = CMD_ARGC() > 1 ? CMD_ARGV( 1 ) : "state";
	if( !strcmp( w, "state" ))
		State();
	else if( !strcmp( w, "reset" ))
	{
		g_gate.Reset();
		memset( g_sent, 0, sizeof( g_sent ));
		memset( g_skipped, 0, sizeof( g_skipped ));
		ALERT( at_console, "TFBOTCHAT dev reset\n" );
	}
	else if( !strcmp( w, "reload" ))
		LoadFile();
	else if( !strcmp( w, "say" ) && CMD_ARGC() > 3 )
	{
		const int slot = atoi( CMD_ARGV( 2 ));
		Event e;
		if( !EventFromName( CMD_ARGV( 3 ), e ))
		{
			ALERT( at_console, "TFBOTCHAT dev say: unknown event \"%s\"\n", CMD_ARGV( 3 ));
			return;
		}
		const bool force = CMD_ARGC() > 4 && !strcmp( CMD_ARGV( 4 ), "force" );
		std::string who = "Player";
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
			if( CBasePlayer *p = PlayerAt( i ))
				if( i != slot && !BotAt( i )) { who = STRING( p->pev->netname ); break; }
		Fill f;
		f.victim = who.c_str();
		f.killer = who.c_str();
		const bool ok = Offer( slot, e, f, force );
		ALERT( at_console, "TFBOTCHAT dev say slot=%d event=%s force=%d queued=%d\n", slot, EventName( e ), force ? 1 : 0, ok ? 1 : 0 );
	}
	else
		ALERT( at_console, "tf_dev_bot_chat state | reset | reload | say <slot> <event> [force]\n" );
}
#endif
}

Setting CurrentSetting( void )
{
	const char *v = CVAR_GET_STRING( "tf_bot_chat" );
	bool known = true;
	const Setting s = ParseSetting( v, &known );
	if( !known && g_unknownLogged != ( v ? v : "" ))
	{
		g_unknownLogged = v ? v : "";
		ALERT( at_console, "TFBOTCHAT setting unknown=\"%s\" -> on\n", g_unknownLogged.c_str());
	}
	return s;
}

bool CanSay( Event e )
{
	return g_fileOk && SettingAllows( CurrentSetting(), e ) && e != Event::Count && !g_file.group[(int)e].empty();
}

void RegisterCvars( void )
{
	CVAR_REGISTER( &tf_bot_chat_cvar );
#ifdef TF_DEV_TESTS
	CVAR_REGISTER( &tf_dev_bot_chat_chance_cvar );
	CVAR_REGISTER( &tf_dev_bot_chat_shot_cvar );
	g_engfuncs.pfnAddServerCommand( "tf_dev_bot_chat", Dev_f );
#endif
}

void LevelStart( void )
{
	for( BotState &b : g_bot ) b = BotState();
	for( Sched &s : g_sched ) s = Sched();
	for( Queued &q : g_queue ) q = Queued();
	g_gate.Reset();
	for( auto &r : g_recent ) for( int &x : r ) x = -1;
	g_nextFrame = 0.0f;
	g_roundAt = 0.0f;
	LoadFile();
	const Setting s = CurrentSetting();
	ALERT( at_console, "TFBOTCHAT setting=%s\n", SettingWord( s ));
}

void OnBotGone( int slot )
{
	if( slot < 1 || slot >= kSlots ) return;
	g_bot[slot] = BotState();
	for( Sched &s : g_sched ) if( s.used && s.slot == slot ) s = Sched();
	for( Queued &q : g_queue ) if( q.used && q.slot == slot ) q = Queued();
}

void OnKilled( CBasePlayer *victim, CBasePlayer *killer )
{
	if( !victim || !g_pGameRules || !g_pGameRules->IsMultiplayer()) return;
	const std::string vname = STRING( victim->pev->netname );
	const std::string kname = killer ? STRING( killer->pev->netname ) : "";
	if( killer && killer != victim )
	{
		if( BotAt( victim->entindex()))
		{
			Fill f;
			f.killer = kname.c_str();
			Offer( victim->entindex(), Event::Killed, f );
		}
		const bool mate = victim->m_tfTeam != tf_teams::Team::Unassigned && victim->m_tfTeam == killer->m_tfTeam && !IsZombieSide( killer );
		if( BotAt( killer->entindex()) && !mate )
		{
			Fill f;
			f.victim = vname.c_str();
			const bool flashed = tf_bot_manager::IsFlashedBot( killer->entindex(), gpGlobals->time );
			Offer( killer->entindex(), KillEvent( (int)killer->pev->health, flashed ), f );
		}
	}
}

void OnInfected( CBasePlayer *attacker, CBasePlayer *victim )
{
	if( !attacker || !victim || !BotAt( attacker->entindex())) return;
	const std::string vname = STRING( victim->pev->netname );
	Fill f;
	f.victim = vname.c_str();
	Offer( attacker->entindex(), Event::ZombieTaunt, f );
}

namespace
{
void OfferRoundResult( int winnerTeam )
{
	int order[kSlots], n = 0;
	for( int i = 1; i <= gpGlobals->maxClients && i < kSlots; i++ )
		if( BotAt( i ))
			order[n++] = i;
	for( int i = n - 1; i > 0; i-- )
	{
		const int j = RANDOM_LONG( 0, i );
		const int t = order[i]; order[i] = order[j]; order[j] = t;
	}
	for( int i = 0; i < n; i++ )
	{
		CBasePlayer *b = BotAt( order[i] );
		if( !b || b->m_tfTeam == tf_teams::Team::Unassigned ) continue;
		Offer( order[i], (int)b->m_tfTeam == winnerTeam ? Event::RoundWon : Event::RoundLost, Fill());
	}
}
}

void OnRoundResult( int winnerTeam )
{
	if( !g_pGameRules || !g_pGameRules->IsMultiplayer() || winnerTeam < 1 || winnerTeam > 2 ) return;
	g_roundAt = gpGlobals->time + kRoundResultDelay;	// offered from Frame, unless the match ends first
	g_roundWinner = winnerTeam;
}

void OnMatchEnd( void )
{
	if( !g_pGameRules || !g_pGameRules->IsMultiplayer()) return;
	g_roundAt = 0.0f;	// the last round's result is not said: "gg" takes its place
	OfferAll( Event::MatchEnd );
}

void Frame( void )
{
	const float now = gpGlobals->time;
	if( !g_pGameRules || !g_pGameRules->IsMultiplayer()) return;
	if( now < g_nextFrame && now >= g_nextFrame - 1.0f ) return;	// a clock that went back is not throttled
	g_nextFrame = now + 0.1f;
	const bool frozen = tf_mode::RoundFrozen();
	for( int i = 1; i <= gpGlobals->maxClients && i < kSlots; i++ )
	{
		CBasePlayer *bot = BotAt( i );
		BotState &st = g_bot[i];
		if( !bot )
		{
			if( st.known ) OnBotGone( i );
			continue;
		}
		if( !st.known ) st.known = true;
		const bool alive = bot->IsAlive() && bot->m_tfTeam != tf_teams::Team::Unassigned;
		const bool zombie = alive && IsZombieSide( bot );
		if( alive && !st.wasAlive )
		{
			st.spawnAt = now;
			if( !st.greeted )
			{
				st.greeted = true;
				ScheduleAt( i, Event::Greeting, now + kGreetingDelayMin + Unit( Seed()) * ( kGreetingDelayMax - kGreetingDelayMin ));
			}
			if( !st.weatherDone )
			{
				st.weatherDone = true;
				const Event w = WeatherEvent();
				if( w != Event::Count )
					ScheduleAt( i, w, now + kWeatherDelayMin + Unit( Seed()) * ( kWeatherDelayMax - kWeatherDelayMin ));
			}
		}
		if( zombie && !st.wasZombie )	// a first zombie spawn (or the round's first zombies): one taunt a little later
			ScheduleAt( i, Event::ZombieTaunt, now + kTauntDelayMin + Unit( Seed()) * ( kTauntDelayMax - kTauntDelayMin ));
		st.wasAlive = alive;
		st.wasZombie = zombie;
		const bool waiting = !alive || frozen;
		if( waiting && !st.wasWaiting )
			st.nextWait = now + kWaitingCheck;
		st.wasWaiting = waiting;
		if( waiting && now >= st.nextWait )
		{
			st.nextWait = now + kWaitingCheck;
			Offer( i, Event::Waiting, Fill());
		}
	}
	if( g_roundAt > 0.0f && now >= g_roundAt )
	{
		g_roundAt = 0.0f;
		OfferRoundResult( g_roundWinner );
	}
	for( Sched &s : g_sched )
		if( s.used && now >= s.at )
		{
			const int slot = s.slot;
			const Event e = s.e;
			s = Sched();
			Offer( slot, e, Fill());
		}
	for( Queued &q : g_queue )
		if( q.used && now >= q.at )
			Send( q );
#ifdef TF_DEV_TESTS
	if( g_shotAt > 0.0f && now >= g_shotAt )
	{
		g_shotAt = 0.0f;
		const int left = (int)( tf_dev_bot_chat_shot_cvar.value + 0.5f );
		if( left > 0 )
		{
			CVAR_SET_FLOAT( "tf_dev_bot_chat_shot", (float)( left - 1 ));
			CBasePlayer *host = PlayerAt( 1 );
			if( host && !BotAt( 1 ))
				CLIENT_COMMAND( host->edict(), "screenshot\n" );
		}
	}
#endif
}
}
