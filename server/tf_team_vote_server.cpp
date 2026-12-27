/*
tf_team_vote_server.cpp - Tactical Force P15cn.2: see tf_team_vote_server.h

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
#include "tf_chat_server.h"
#include "tf_team_vote_server.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <string>

namespace tf_team_vote_server
{
std::string IdentityOf( CBasePlayer *pl )
{
	if( !pl || !pl->IsPlayer())
		return "";
	const char *auth = g_engfuncs.pfnGetPlayerAuthId( pl->edict());
	return auth ? auth : "";
}

namespace
{
Plan g_pending;			// committed by the vote, waits for the next map load
bool g_hasPending = false;
Plan g_active;			// the plan of the map that is running
bool g_hasActive = false;
float g_levelStart = 0.0f;
bool g_reserveEnded = false;

std::string NameOf( const std::string &id )	// a short form of the identity for the log lines
{
	return id.substr( 0, 8 );
}

const char *Side( tf_teams::Team t ) { return t == tf_teams::Team::Rebel ? "rebel" : ( t == tf_teams::Team::SpecialForce ? "sf" : "none" ); }

bool IsHuman( CBasePlayer *pl )
{
	return pl && pl->IsPlayer() && !FBitSet( pl->pev->flags, FL_FAKECLIENT );
}

int UserIdOf( CBasePlayer *pl )
{
	return GETPLAYERUSERID( pl->edict());
}

// the entry of this player (slot and identity), or null
Entry *Find( CBasePlayer *pl )
{
	if( !g_hasActive || !pl )
		return nullptr;
	const int slot = pl->entindex();
	const std::string id = IdentityOf( pl );
	for( Entry &e : g_active.entries )
		if( e.slot == slot && e.id == id )
			return &e;
	return nullptr;
}

int Missing( void )
{
	int n = 0;
	for( const Entry &e : g_active.entries )
		if( !e.applied )
			n++;
	return n;
}

float SinceStart( void ) { return gpGlobals->time - g_levelStart; }

// P15cn.3: a human who was moved by the balance step is told why, once: a centre text (5 s) and a chat note, to him only, when he is first alive on the voted map with his HUD ready
void NotifyMoved( void )
{
	for( Entry &e : g_active.entries )
	{
		if( e.why != tf_team_vote::Why::Moved || e.gone || !e.applied )
			continue;
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex( e.slot );
		if( !IsHuman( pl ) || IdentityOf( pl ) != e.id )
			continue;
		const bool alive = pl->IsAlive();
		if( !alive )
			e.aliveSince = -1.0f;	// dead again before the text: the clock restarts at his next spawn
		else if( e.aliveSince < 0.0f )
			e.aliveSince = gpGlobals->time;
		const tf_team_vote::NotifyState st = { true, e.notified, true, pl->m_fGameHUDInitialized != FALSE, alive, e.aliveSince };
		if( !tf_team_vote::ShouldNotify( st, gpGlobals->time ))
			continue;
		const std::string text = tf_team_vote::MovedText( pl->m_tfTeam, g_active.ghost );
		if( text.empty())
			continue;
		e.notified = true;
		e.sent++;
		hudtextparms_t tp = {};
		tp.x = -1.0f; tp.y = 0.30f; tp.effect = 0;
		tp.r1 = tp.r2 = 255; tp.g1 = tp.g2 = 180; tp.b1 = tp.b2 = 60; tp.a1 = tp.a2 = 255;
		tp.fadeinTime = 0.2f; tp.fadeoutTime = 0.5f; tp.holdTime = tf_team_vote::kNotifySeconds; tp.fxTime = 0.0f; tp.channel = tf_team_vote::kMovedTextChannel;
		UTIL_HudMessage( pl, tp, text.c_str());
		// the one call site of the chat line: a server note to him only (P15co.1 path; P15co.4 adds the other notes)
		tf_chat_server::Note( tf_chat::Audience::One( e.slot ), text.c_str());
		ALERT( at_console, "TFTEAMVOTE notify player=%d userid=%d team=%s text=\"%s\"\n", e.slot, UserIdOf( pl ), Side( pl->m_tfTeam ), text.c_str());
	}
}
#ifdef TF_DEV_TESTS
// tf_test_teamvote at <seconds> <command...>: runs a server command <seconds> after the start of a level loaded after the command was typed (it survives the level change of a vote);
// "client <slot> <command>" sends the command to that human's own console (a screenshot of his screen)
struct Step { int level; float at; std::string cmd; bool done; };
std::vector<Step> g_steps;
int g_levelSerial = 0;
#endif
}

void Commit( const Plan &p )
{
	if( p.entries.empty())
		return;
	g_pending = p;
	g_hasPending = true;
	ALERT( at_console, "TFTEAMVOTE commit map=%s entries=%d\n", p.map.c_str(), (int)p.entries.size());
}

void BeginMap( const tf_game_mode::Resolution &res, bool multiplayer )
{
	g_active = Plan();
	g_hasActive = false;
	g_levelStart = gpGlobals->time;
	g_reserveEnded = false;
#ifdef TF_DEV_TESTS
	g_levelSerial++;
#endif
	if( !g_hasPending )
		return;
	const Plan plan = g_pending;
	g_pending = Plan();
	g_hasPending = false;
	const char *map = STRING( gpGlobals->mapname );
	const char *why = nullptr;
	if( !multiplayer )
		why = "singleplayer";
	else if( _stricmp( plan.map.c_str(), map ))
		why = "other-map";
	else if( !tf_team_vote::StageApplies( res ))
		why = "no-teams";
	if( why )
	{
		ALERT( at_console, "TFTEAMVOTE plan dropped why=%s plan=%s map=%s\n", why, plan.map.c_str(), map );
		return;
	}
	g_active = plan;
	g_hasActive = true;
	ALERT( at_console, "TFTEAMVOTE plan active map=%s entries=%d ghost=%d\n", map, (int)plan.entries.size(), plan.ghost ? 1 : 0 );
}

bool Active( void )
{
	return g_hasActive;
}

bool PlannedTeam( CBasePlayer *pl, tf_teams::Team &team, tf_team_vote::Why &why )
{
	if( !IsHuman( pl ))
		return false;
	Entry *e = Find( pl );
	if( !e || e->applied || e->gone )
		return false;
	e->applied = true;
	team = e->team;
	why = e->why;
	ALERT( at_console, "TFTEAMVOTE apply player=%d id=%s team=%s why=%s\n", e->slot, NameOf( e->id ).c_str(), Side( e->team ), tf_team_vote::WhyLogName( e->why ));
	return true;
}

void AddReserved( CBasePlayer *except, int counts[3] )
{
	if( !g_hasActive || !tf_team_vote::Reserving( SinceStart()))
		return;
	for( Entry &e : g_active.entries )
	{
		if( e.applied || e.gone )
			continue;
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( e.slot );
		if( p && p->IsPlayer())
		{
			if( p == except )
				continue;	// being assigned now: his own entry is applied by PlannedTeam
			if( IdentityOf( p ) != e.id )
			{
				e.gone = true;	// another player holds his slot
				ALERT( at_console, "TFTEAMVOTE gone player=%d id=%s why=slot-taken\n", e.slot, NameOf( e.id ).c_str() );
				continue;
			}
		}
		const int t = (int)e.team;
		if( t >= 1 && t <= 2 )
			counts[t]++;
	}
}

void OnDisconnect( CBasePlayer *pl )
{
	Entry *e = Find( pl );
	if( !e || e->gone )
		return;
	e->gone = true;
	ALERT( at_console, "TFTEAMVOTE gone player=%d id=%s why=disconnect applied=%d\n", e->slot, NameOf( e->id ).c_str(), e->applied ? 1 : 0 );
}

void Frame( void )
{
#ifdef TF_DEV_TESTS
	for( Step &st : g_steps )
		if( !st.done && g_levelSerial > st.level && SinceStart() >= st.at )
		{
			st.done = true;
			ALERT( at_console, "TFTEAMVOTETEST step t=%.1f cmd=%s\n", SinceStart(), st.cmd.c_str());
			if( !strncmp( st.cmd.c_str(), "client ", 7 ))
			{
				const int slot = atoi( st.cmd.c_str() + 7 );
				const char *rest = strchr( st.cmd.c_str() + 7, ' ' );
				CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( slot );
				if( rest && p && p->IsPlayer())
					CLIENT_COMMAND( p->edict(), UTIL_VarArgs( "%s\n", rest + 1 ));
			}
			else
				SERVER_COMMAND( UTIL_VarArgs( "%s\n", st.cmd.c_str()));
		}
#endif
	if( g_hasActive )
		NotifyMoved();
	if( !g_hasActive || g_reserveEnded || tf_team_vote::Reserving( SinceStart()))
		return;
	g_reserveEnded = true;
	ALERT( at_console, "TFTEAMVOTE reserve end missing=%d\n", Missing());
}

#ifdef TF_DEV_TESTS
namespace
{
int g_pass, g_fail;

void Report( const char *stage, bool ok, const char *what )
{
	ALERT( at_console, "TFTEAMVOTETEST %s: %s %s\n", stage, ok ? "ok" : "FAIL", what );
	( ok ? g_pass : g_fail )++;
}

void CountNow( int &rebel, int &sf, int &reserved )
{
	rebel = sf = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer())
			continue;
		if( p->m_tfTeam == tf_teams::Team::Rebel ) rebel++;
		else if( p->m_tfTeam == tf_teams::Team::SpecialForce ) sf++;
	}
	int c[3] = { 0, 0, 0 };
	AddReserved( nullptr, c );
	reserved = c[1] + c[2];
}

tf_teams::Team ParseSide( const char *s )
{
	return !_stricmp( s, "rebel" ) ? tf_teams::Team::Rebel : ( !_stricmp( s, "sf" ) ? tf_teams::Team::SpecialForce : tf_teams::Team::Unassigned );
}

void Cmd_Test_f( void )
{
	const char *a = CMD_ARGC() > 1 ? CMD_ARGV( 1 ) : "";
	if( !strcmp( a, "status" ))
	{
		ALERT( at_console, "TFTEAMVOTETEST status: pending=%d(%s) active=%d(%s) entries=%d reserve_left=%.1f\n", g_hasPending ? 1 : 0, g_pending.map.c_str(), g_hasActive ? 1 : 0, g_active.map.c_str(),
			(int)g_active.entries.size(), g_hasActive && tf_team_vote::Reserving( SinceStart()) ? tf_team_vote::kReserveSeconds - SinceStart() : 0.0f );
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( p && p->IsPlayer())
				ALERT( at_console, "TFTEAMVOTETEST player slot=%d id=%s userid=%d name=%s fake=%d team=%s\n", i, IdentityOf( p ).c_str(), UserIdOf( p ), STRING( p->pev->netname ), FBitSet( p->pev->flags, FL_FAKECLIENT ) ? 1 : 0, Side( p->m_tfTeam ));
		}
		for( const Entry &e : g_active.entries )
			ALERT( at_console, "TFTEAMVOTETEST entry slot=%d id=%s team=%s why=%s pick=%s applied=%d gone=%d\n", e.slot, e.id.c_str(), Side( e.team ), tf_team_vote::WhyLogName( e.why ), tf_team_vote::PickLogName( e.pick ), e.applied ? 1 : 0, e.gone ? 1 : 0 );
		for( const Entry &e : g_pending.entries )
			ALERT( at_console, "TFTEAMVOTETEST pending slot=%d id=%s team=%s why=%s\n", e.slot, NameOf( e.id ).c_str(), Side( e.team ), tf_team_vote::WhyLogName( e.why ));
	}
	else if( !strcmp( a, "check" ) && CMD_ARGC() > 4 )
	{
		const int slot = atoi( CMD_ARGV( 2 ));
		const tf_teams::Team want = ParseSide( CMD_ARGV( 3 ));
		const char *why = CMD_ARGV( 4 );
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( slot );
		char what[96];
		if( !p || !p->IsPlayer())
		{
			Report( "check", false, "no player in that slot" );
			return;
		}
		Entry *e = Find( p );
		const bool teamOk = !strcmp( CMD_ARGV( 3 ), "any" ) || p->m_tfTeam == want;
		bool whyOk;
		if( !strcmp( why, "none" ))
			whyOk = e == nullptr;
		else
			whyOk = e && e->applied && !strcmp( tf_team_vote::WhyLogName( e->why ), why );
		snprintf( what, sizeof( what ), "player=%d team=%s want=%s why=%s want=%s", slot, Side( p->m_tfTeam ), CMD_ARGV( 3 ), e ? tf_team_vote::WhyLogName( e->why ) : "none", why );
		Report( "check", teamOk && whyOk, what );
	}
	else if( !strcmp( a, "notified" ) && CMD_ARGC() > 3 )
	{
		const int slot = atoi( CMD_ARGV( 2 ));
		const bool want = atoi( CMD_ARGV( 3 )) != 0;
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( slot );
		Entry *e = p ? Find( p ) : nullptr;
		const bool was = e && e->notified;
		const int times = e ? e->sent : 0;
		char what[96];
		snprintf( what, sizeof( what ), "player=%d notified=%d want=%d times=%d", slot, was ? 1 : 0, want ? 1 : 0, times );
		Report( "notified", was == want && times <= 1, what );
	}
	else if( !strcmp( a, "at" ) && CMD_ARGC() > 3 )
	{
		std::string cmd;
		for( int i = 3; i < CMD_ARGC(); i++ )
		{
			const std::string tok = CMD_ARGV( i );
			const bool quote = tok.find_first_of( " ;" ) != std::string::npos;
			cmd += ( i > 3 ? " " : "" ) + ( quote ? "\"" + tok + "\"" : tok );
		}
		g_steps.push_back( { g_levelSerial, (float)atof( CMD_ARGV( 2 )), cmd, false } );
	}
	else if( !strcmp( a, "counts" ))
	{
		int r, s, res;
		CountNow( r, s, res );
		ALERT( at_console, "TFTEAMVOTETEST counts: rebel=%d sf=%d reserved=%d\n", r, s, res );
	}
	else if( !strcmp( a, "balance" ))
	{
		int r, s, res;
		CountNow( r, s, res );
		char what[64];
		snprintf( what, sizeof( what ), "rebel=%d sf=%d", r, s );
		Report( "balance", tf_team_vote::Balanced( r, s ), what );
	}
	else if( !strcmp( a, "plan_fake" ) && CMD_ARGC() > 3 )
	{
		Plan p;
		p.map = CMD_ARGV( 2 );
		for( int i = 3; i < CMD_ARGC(); i++ )
		{
			char buf[64];
			strncpy( buf, CMD_ARGV( i ), sizeof( buf ) - 1 );
			buf[sizeof( buf ) - 1] = 0;
			char *c1 = strchr( buf, ':' );
			char *c2 = c1 ? strchr( c1 + 1, ':' ) : nullptr;
			if( !c2 )
				continue;
			*c1 = *c2 = 0;
			const int slot = atoi( buf );
			CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex( slot );
			if( !pl || !pl->IsPlayer())
				continue;
			Entry e = { slot, UserIdOf( pl ), IdentityOf( pl ), ParseSide( c1 + 1 ), !strcmp( c2 + 1, "moved" ) ? tf_team_vote::Why::Moved : ( !strcmp( c2 + 1, "random" ) ? tf_team_vote::Why::Random : tf_team_vote::Why::Voted ),
				tf_team_vote::Pick::None, false, false };
			p.entries.push_back( e );
		}
		Commit( p );
	}
	else
		ALERT( at_console, "usage: tf_test_teamvote <at s cmd|status|check slot rebel|sf|any|none voted|random|moved|none|notified slot 0|1|counts|balance|plan_fake map slot:rebel|sf:voted|random|moved ...>\n" );
}
}

void RegisterDevCommands( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_teamvote", Cmd_Test_f );
}
#endif
}
