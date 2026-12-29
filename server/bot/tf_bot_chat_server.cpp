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
#include "bot/tf_bot.h"
#include "weapons.h"
#include "tf_chat_server.h"
#include "tf_zombie_server.h"
#include "tf_weather_server.h"
#include "tf_build.h"
#include "tf_game_mode.h"
#include "tf_hostage_server.h"
#include "bot/tf_bot_map.h"
#include <math.h>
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
	float lastPlanAt = -1000.0f, c4DroppedSeenAt = -1000.0f;	// P15co.6
	bool hadC4 = false;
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
TeamPlanWindow g_teamWin[3];	// P15co.6: one per team number (1 Rebel, 2 Special Force)
int g_planSent[(int)Event::Count], g_planSkipped[9];	// [PlanRefusal 1..7], [8] = no-lines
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

bool ModeHasTeams( void )
{
	return g_pGameRules && g_pGameRules->IsMultiplayer() && tf_game_mode::HasTeams( g_pGameRules->Mode()->Kind());
}

Vector CentreOfClass( const char *cls )
{
	Vector sum = g_vecZero;
	int n = 0;
	CBaseEntity *e = nullptr;
	while( cls && ( e = UTIL_FindEntityByClassname( e, cls )) != nullptr )
	{
		if( e->GetAbsOrigin() == g_vecZero ) continue;
		sum = sum + e->GetAbsOrigin();
		n++;
	}
	return n ? sum * ( 1.0f / (float)n ) : g_vecZero;
}

// the landmarks of this moment for a bot: the bomb sites, the hostages (living), its own and the other team's spawn, the VIP (living); names are in `names` (kept alive by the caller)
int Landmarks( CBasePlayer *bot, std::string *names, Landmark *out, int cap )
{
	int n = 0;
	auto add = [&]( const std::string &nm, const Vector &p )
	{
		if( n < cap && !( p == g_vecZero ))
		{
			names[n] = nm;
			out[n] = { nullptr, p.x, p.y, p.z };
			n++;
		}
	};
	for( int i = 0; i < tf_bot_map::SiteCount(); i++ )
		add( std::string( "at bombsite " ) + tf_bot_map::SiteName( i ), tf_bot_map::Centre( i ));
	CBaseEntity *hs[16];
	const int nh = tf_hostage_server::HostageEntities( hs, 16 );
	if( nh > 0 )
	{
		Vector sum = g_vecZero;
		for( int i = 0; i < nh; i++ ) sum = sum + hs[i]->GetAbsOrigin();
		add( "at the hostages", sum * ( 1.0f / (float)nh ));
	}
	const tf_teams::Team mine = bot->m_tfTeam;
	const tf_teams::Team theirs = mine == tf_teams::Team::Rebel ? tf_teams::Team::SpecialForce : tf_teams::Team::Rebel;
	add( "at our spawn", CentreOfClass( g_pGameRules && g_pGameRules->Mode() ? g_pGameRules->Mode()->SpawnClassFor( mine ) : tf_teams::SpawnClass( mine )));
	add( "at their spawn", CentreOfClass( g_pGameRules && g_pGameRules->Mode() ? g_pGameRules->Mode()->SpawnClassFor( theirs ) : tf_teams::SpawnClass( theirs )));
	const int vip = tf_mode::Active() ? tf_mode::Active()->VipIndex() : 0;
	if( vip > 0 )
		if( CBasePlayer *v = PlayerAt( vip ))
			if( v->IsAlive() && v != bot ) add( "near the VIP", v->pev->origin );
	for( int i = 0; i < n; i++ ) out[i].name = names[i].c_str();
	return n;
}

void PlanSkip( int slot, Event e, PlanRefusal r )
{
	g_planSkipped[(int)r]++;
	ALERT( at_aiconsole, "TFBOTCHAT skip bot=%d event=%s why=%s\n", slot, EventName( e ), PlanRefusalName( r ));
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
	else if( !strcmp( w, "plan" ) && CMD_ARGC() > 3 )
	{
		// tf_dev_bot_chat plan <slot> <event> [count [place...]]: raises a plan event through the plan gates (the bot-gap, the team window, the spawn quiet)
		const int slot = atoi( CMD_ARGV( 2 ));
		Event e;
		if( !EventFromName( CMD_ARGV( 3 ), e ) || !IsPlan( e ))
		{
			ALERT( at_console, "TFBOTCHAT dev plan: unknown plan event \"%s\"\n", CMD_ARGV( 3 ));
			return;
		}
		PlanDetail d;
		std::string place;
		const bool force = CMD_ARGC() > 4 && !strcmp( CMD_ARGV( CMD_ARGC() - 1 ), "force" );
		const int last = force ? CMD_ARGC() - 1 : CMD_ARGC();
		if( last > 4 ) d.count = atoi( CMD_ARGV( 4 ));
		for( int i = 5; i < last; i++ ) place += ( i > 5 ? " " : "" ) + std::string( CMD_ARGV( i ));
		d.place = place.empty() ? kNearMe : place.c_str();
		d.site = "B";
		d.why = "dev";
		const int before = g_planSent[(int)e];
		if( CBasePlayer *fb = BotAt( slot ))
			if( force )	// the evidence runs: skip the bot gap, the team window and the spawn quiet to show every group's text
			{
				g_bot[slot].lastPlanAt = -1000.0f;
				g_bot[slot].spawnAt = -1000.0f;
				if( (int)fb->m_tfTeam >= 1 && (int)fb->m_tfTeam <= 2 ) g_teamWin[(int)fb->m_tfTeam].Reset();
			}
		Plan( BotAt( slot ), e, d );
		ALERT( at_console, "TFBOTCHAT dev plan slot=%d event=%s sent=%d\n", slot, EventName( e ), g_planSent[(int)e] > before ? 1 : 0 );
	}
	else if( !strcmp( w, "landmarks" ))
	{
		std::string names[10];
		Landmark lm[10];
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *b = BotAt( i );
			if( !b ) continue;
			const int n = Landmarks( b, names, lm, 10 );
			char line[400];
			snprintf( line, sizeof( line ), "TFBOTCHAT landmarks bot=%d team=%d at=(%.0f %.0f %.0f) nearest=\"%s\" list=", i, (int)b->m_tfTeam, b->pev->origin.x, b->pev->origin.y, b->pev->origin.z, PlaceFor( b, b->pev->origin ));
			ALERT( at_console, "%s", line );
			for( int k = 0; k < n; k++ ) ALERT( at_console, "%s(%.0f %.0f %.0f) ", lm[k].name, lm[k].x, lm[k].y, lm[k].z );
			ALERT( at_console, "\n" );
		}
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

const char *PlaceFor( CBasePlayer *bot, const Vector &where )
{
	std::string names[10];
	Landmark lm[10];
	const int n = bot ? Landmarks( bot, names, lm, 10 ) : 0;
	static char s_place[48];
	const char *r = NearestLandmark( lm, n, where.x, where.y, where.z, kLandmarkRadius );
	snprintf( s_place, sizeof( s_place ), "%s", r );	// the names live in this call's strings
	return s_place;
}

void Plan( CBasePlayer *bot, Event e, const PlanDetail &d )
{
	if( !bot || !IsPlan( e ) || !g_pGameRules || !g_pGameRules->IsMultiplayer()) return;
	const int slot = bot->entindex();
	if( slot < 1 || slot >= kSlots ) return;
	BotState &st = g_bot[slot];
	const float now = gpGlobals->time;
	const int team = (int)bot->m_tfTeam;
	PlanFacts f;
	f.setting = CurrentSetting();
	f.multiplayer = true;
	f.modeHasTeams = ModeHasTeams();
	f.onTeam = team == 1 || team == 2;
	f.zombieSide = IsZombieSide( bot );
	f.alive = bot->IsAlive();
	f.now = now;
	f.spawnAt = st.spawnAt;
	f.lastPlanAt = st.lastPlanAt;
	f.teamLinesInWindow = f.onTeam ? g_teamWin[team].InWindow( now ) : 0;
	const PlanRefusal r = PlanAllowed( f );
	if( r != PlanRefusal::None ) { PlanSkip( slot, e, r ); return; }
	if( !g_fileOk || g_file.group[(int)e].empty()) { g_planSkipped[8]++; ALERT( at_aiconsole, "TFBOTCHAT skip bot=%d event=%s why=no-lines\n", slot, EventName( e )); return; }
	Fill fl;
	const std::string me = STRING( bot->pev->netname );
	fl.me = me.c_str();
	fl.count = d.count;
	fl.place = d.place;
	fl.site = d.site;
	std::string text;
	const int idx = PickLineAvoiding( g_file.group[(int)e], st.last[(int)e], g_recent[(int)e], kRecentLines, fl, Seed(), text );
	if( idx < 0 ) { g_planSkipped[8]++; ALERT( at_aiconsole, "TFBOTCHAT skip bot=%d event=%s why=no-lines\n", slot, EventName( e )); return; }
	if( !g_teamWin[team].Reserve( now )) { PlanSkip( slot, e, PlanRefusal::TeamWindow ); return; }
	for( int i = kRecentLines - 1; i > 0; i-- ) g_recent[(int)e][i] = g_recent[(int)e][i - 1];
	g_recent[(int)e][0] = idx;
	st.lastPlanAt = now;
	st.last[(int)e] = idx;
	g_planSent[(int)e]++;
	char detail[96] = "";
	if( d.count >= 0 ) snprintf( detail + strlen( detail ), sizeof( detail ) - strlen( detail ), "count=%d ", d.count );
	if( d.place ) snprintf( detail + strlen( detail ), sizeof( detail ) - strlen( detail ), "place=%s ", d.place );
	if( d.site ) snprintf( detail + strlen( detail ), sizeof( detail ) - strlen( detail ), "site=%s ", d.site );
	if( d.why ) snprintf( detail + strlen( detail ), sizeof( detail ) - strlen( detail ), "why=%s", d.why );
	ALERT( at_console, "TFBOTCHAT line bot=%d kind=plan event=%s channel=team team=%s detail=\"%s\" text=\"%s\" t=%.1f\n", slot, EventName( e ), team == 1 ? "rebel" : "sf", detail, text.c_str(), now );
	tf_chat_server::BotSay( bot, tf_chat::Channel::Team, text.c_str());
#ifdef TF_DEV_TESTS
	if( tf_dev_bot_chat_shot_cvar.value > 0.5f && g_shotAt <= 0.0f && team == (int)PlayerAt( 1 )->m_tfTeam )
		g_shotAt = gpGlobals->time + 0.8f;		// only a line the host receives (his own team)
#endif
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
	for( TeamPlanWindow &w : g_teamWin ) w.Reset();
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
		// P15co.6: the bot picked up the dropped C4 (it knew the bomb was dropped within the last 10 s and now holds it)
		bool hasC4 = false;
		if( alive )
			for( int sl = 0; sl < MAX_ITEM_TYPES && !hasC4; sl++ )
				for( CBasePlayerItem *it = bot->m_rgpPlayerItems[sl]; it; it = it->m_pNext )
					if( it->TF_IsBomb()) { hasC4 = true; break; }
		if( CTfBot *tb = tf_bot_manager::Find( i ))
			if( tb->KnowsBombDropped()) st.c4DroppedSeenAt = now;
		if( hasC4 && !st.hadC4 && now - st.c4DroppedSeenAt < 10.0f )
			Plan( bot, Event::PlanBombPickup, PlanDetail() );
		st.hadC4 = hasC4;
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
