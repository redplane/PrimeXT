/*
tf_chat_server.cpp - Tactical Force P15co.1: see tf_chat_server.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "user_messages.h"
#include "gamerules/gamerules.h"
#include "gamerules/tf_mode.h"
#include "tf_chat_server.h"
#include "tf_game_mode.h"
#include "tf_build.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>

using tf_chat::Channel;

namespace tf_chat_server
{
namespace
{
CBasePlayer *PlayerAt( int i )
{
	CBaseEntity *e = UTIL_PlayerByIndex( i );
	if( !e || !e->IsPlayer() || !FBitSet( e->pev->flags, FL_CLIENT )) return nullptr;
	return (CBasePlayer *)e;
}

bool IsBot( const CBasePlayer *pl ) { return pl && FBitSet( pl->pev->flags, FL_FAKECLIENT ); }

bool ModeHasTeams( void )
{
	return g_pGameRules && g_pGameRules->IsMultiplayer() && tf_game_mode::HasTeams( g_pGameRules->Mode()->Kind());
}

tf_teams::Team TeamOf( const CBasePlayer *pl ) { return pl ? pl->m_tfTeam : tf_teams::Team::Unassigned; }

const char *TeamWord( tf_teams::Team t )
{
	return t == tf_teams::Team::Rebel ? "rebel" : ( t == tf_teams::Team::SpecialForce ? "sf" : "none" );
}

void SendTo( CBasePlayer *reader, const tf_chat::Line &l )
{
	unsigned char buf[tf_chat::kWireMaxBytes + 8];
	const int n = tf_chat::EncodeLine( l, buf, (int)sizeof( buf ));
	if( n <= 0 )
	{
		ALERT( at_console, "TFCHAT error send why=encode\n" );
		return;
	}
	MESSAGE_BEGIN( MSG_ONE, gmsgTFChat, NULL, reader->pev );
		for( int i = 0; i < n; i++ )
			WRITE_BYTE( buf[i] );
	MESSAGE_END();
}

// the clean sender name of a line (at most 31 characters)
std::string NameOf( const CBasePlayer *pl )
{
	std::string n = pl ? STRING( pl->pev->netname ) : "";
	if( (int)n.size() > tf_chat::kMaxName )
		n.resize( tf_chat::kMaxName );
	return n;
}

// the receivers of a line from `sender` now: every connected human, the sender included, for which tf_chat::Receives holds
int Receivers( const CBasePlayer *sender, Channel c, int *slots, int cap )
{
	int n = 0;
	const bool teams = ModeHasTeams();
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *r = PlayerAt( i );
		if( !r || IsBot( r ) || !r->IsNetClient()) continue;
		if( !tf_chat::Receives( c, teams, TeamOf( sender ), TeamOf( r ))) continue;
		if( n < cap )
			slots[n] = i;
		n++;
	}
	return n < cap ? n : cap;
}

void SlotsText( const int *slots, int n, char *out, int cap )
{
	out[0] = 0;
	for( int i = 0; i < n; i++ )
	{
		char one[8];
		snprintf( one, sizeof( one ), "%s%d", i ? "," : "", slots[i] );
		if( (int)strlen( out ) + (int)strlen( one ) < cap )
			strcat( out, one );
	}
}

int Deliver( CBasePlayer *pl, Channel c, const std::string &text, bool bot, const char *why )
{
	tf_chat::Line l;
	l.kind = tf_chat::LineKind::Player;
	l.team = c == Channel::Team;
	l.bot = bot;
	l.senderSlot = pl->entindex();
	l.chatId = ChatIdOf( pl );
	l.teamId = ModeHasTeams() ? (int)TeamOf( pl ) : 0;
	l.name = NameOf( pl );
	l.text = text;
	int slots[33];
	const int n = Receivers( pl, c, slots, 33 );
	for( int i = 0; i < n; i++ )
		SendTo( PlayerAt( slots[i] ), l );
	char list[160];
	SlotsText( slots, n, list, sizeof( list ));
	ALERT( at_console, "TFCHAT say from=%d chatid=%u bot=%d channel=%s team=%s to=%d slots=%s len=%d why=%s text=\"%s\"\n", l.senderSlot, l.chatId, bot ? 1 : 0,
		c == Channel::Team ? "team" : "all", TeamWord( TeamOf( pl )), n, list, (int)text.size(), why, text.c_str());
	// the server console shows the line as before (a dedicated host reads the chat there)
	char echo[256];
	snprintf( echo, sizeof( echo ), "%s%s%s: %s\n", c == Channel::Team ? "(TEAM) " : "", bot ? "[BOT] " : "", l.name.c_str(), text.c_str());
	g_engfuncs.pfnServerPrint( echo );
	if( !bot )
		UTIL_LogPrintf( "\"%s<%i><%s><%i>\" %s \"%s\"\n", STRING( pl->pev->netname ), GETPLAYERUSERID( pl->edict()), GETPLAYERAUTHID( pl->edict()), GETPLAYERUSERID( pl->edict()),
			c == Channel::Team ? "say_team" : "say", text.c_str());
	return n;
}
}

unsigned ChatIdOf( CBasePlayer *pl )
{
	if( !pl )
		return 0;
	if( IsBot( pl ))
		return tf_chat::BotChatId( STRING( pl->pev->netname ));
	// P15co.2: the engine gives a listen host a new user id at every map change (he reconnects to his own server), which would restart his per-connection chat state (the filter, and from P15co.3 his mutes)
	// at every level; the host is always slot 1 and holds user id 1 first, so id 1 is his for good (no other player ever has it: it was taken when the server started)
	if( !IS_DEDICATED_SERVER() && pl->entindex() == 1 )
		return 1u;
	return (unsigned)GETPLAYERUSERID( pl->edict());
}

void Note( const tf_chat::Audience &a, const char *text, int subjectSlot )
{
	std::string t = text ? text : "";
	if( (int)t.size() > tf_chat::kMaxNoteText )
		t.resize( tf_chat::kMaxNoteText );
	tf_chat::Line l;
	l.kind = tf_chat::LineKind::Note;
	l.senderSlot = subjectSlot;
	l.text = t;
	int n = 0;
	char list[160] = "";
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *r = PlayerAt( i );
		if( !r || IsBot( r ) || !r->IsNetClient()) continue;
		if( !tf_chat::NoteReaches( a, i, TeamOf( r ))) continue;
		SendTo( r, l );
		char one[8];
		snprintf( one, sizeof( one ), "%s%d", n ? "," : "", i );
		if( (int)strlen( list ) + (int)strlen( one ) < (int)sizeof( list ))
			strcat( list, one );
		n++;
	}
	ALERT( at_console, "TFCHAT note audience=%s to=%d slots=%s text=\"%s\"\n", a.kind == tf_chat::Audience::Kind::All ? "all" : ( a.kind == tf_chat::Audience::Kind::One ? "one" : "team" ), n, list, t.c_str());
}

void Say( CBasePlayer *pl, Channel c, const char *rawText, const char *why )
{
	if( !pl || !g_pGameRules || !g_pGameRules->IsMultiplayer())
		return;
	const int slot = pl->entindex();
	std::string raw = rawText ? rawText : "";
	if( raw.size() >= 2 && raw.front() == '"' && raw.back() == '"' )	// the outer quotes of the raw command line
		raw = raw.substr( 1, raw.size() - 2 );
	const std::string text = tf_chat::Sanitize( raw.c_str());
	if( text.empty())
	{
		ALERT( at_console, "TFCHAT refuse from=%d why=empty\n", slot );
		return;
	}
	if( c == Channel::Team && !tf_chat::TeamChannelAllowed( ModeHasTeams(), TeamOf( pl )))
	{
		ALERT( at_console, "TFCHAT refuse from=%d why=no-team\n", slot );
		Note( tf_chat::Audience::One( slot ), tf_chat::kNoTeamNote );
		return;
	}
	if( !pl->m_tfChatFlood.Allow( gpGlobals->time ))
	{
		ALERT( at_console, "TFCHAT refuse from=%d why=flood\n", slot );
		if( pl->m_tfChatFlood.NoteDue( gpGlobals->time ))
			Note( tf_chat::Audience::One( slot ), tf_chat::kFloodNote );
		return;
	}
	Deliver( pl, c, text, false, why );
}

void BotSay( CBasePlayer *bot, Channel c, const char *text )
{
	if( !bot || !g_pGameRules || !g_pGameRules->IsMultiplayer())
		return;
	const std::string t = tf_chat::Sanitize( text );
	if( t.empty())
		return;
	if( c == Channel::Team && !tf_chat::TeamChannelAllowed( ModeHasTeams(), TeamOf( bot )))
	{
		ALERT( at_console, "TFCHAT refuse from=%d why=no-team bot=1\n", bot->entindex());
		return;
	}
	Deliver( bot, c, t, true, "bot" );
}

namespace
{
unsigned Session( void )
{
	static unsigned s_session = 0;
	if( !s_session )
		s_session = ( (unsigned)RANDOM_LONG( 1, 0x7FFF ) << 16 ) ^ (unsigned)RANDOM_LONG( 1, 0x7FFF ) ^ (unsigned)( gpGlobals->time * 1000.0f ) ^ 1u;
	return s_session;
}

void SendRoster( CBasePlayer *reader, const tf_chat::RosterMsg &m )
{
	unsigned char buf[tf_chat::kRosterMaxBytes + 8];
	const int n = tf_chat::EncodeRoster( m, buf, (int)sizeof( buf ));
	if( n <= 0 )
	{
		ALERT( at_console, "TFCHAT error roster why=encode\n" );
		return;
	}
	MESSAGE_BEGIN( MSG_ONE, gmsgTFChatRoster, NULL, reader->pev );
		for( int i = 0; i < n; i++ )
			WRITE_BYTE( buf[i] );
	MESSAGE_END();
}

const char *RosterOpName( tf_chat::RosterOp op )
{
	return op == tf_chat::RosterOp::Full ? "full" : ( op == tf_chat::RosterOp::Put ? "put" : "remove" );
}

// op 1 / 2 to every human but `except`; the entry carries the player's slot and chat id
void BroadcastRoster( tf_chat::RosterOp op, CBasePlayer *subject )
{
	tf_chat::RosterMsg m;
	m.op = op;
	tf_chat::RosterEntry e;
	e.slot = subject->entindex();
	e.chatId = ChatIdOf( subject );
	e.bot = IsBot( subject );
	m.entries.push_back( e );
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *r = PlayerAt( i );
		if( !r || r == subject || IsBot( r ) || !r->IsNetClient()) continue;
		m.session = Session();
		m.yourSlot = i;
		m.yourChatId = ChatIdOf( r );
		SendRoster( r, m );
		n++;
	}
	ALERT( at_console, "TFCHAT roster op=%s slot=%d chatid=%u bot=%d to=%d\n", RosterOpName( op ), e.slot, e.chatId, e.bot ? 1 : 0, n );
}
}

void SendIdentity( CBasePlayer *pl )
{
	if( !pl || IsBot( pl ) || !g_pGameRules || !g_pGameRules->IsMultiplayer())
		return;
	tf_chat::RosterMsg m;
	m.op = tf_chat::RosterOp::Full;
	m.session = Session();
	m.yourSlot = pl->entindex();
	m.yourChatId = ChatIdOf( pl );
	SendRoster( pl, m );	// op 0: the identity (the client clears its roster) ...
	m.op = tf_chat::RosterOp::Put;	// ... then every connected player (himself included), in chunks that fit a user message
	int total = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		if( !p ) continue;
		tf_chat::RosterEntry e;
		e.slot = i;
		e.chatId = ChatIdOf( p );
		e.bot = IsBot( p );
		m.entries.push_back( e );
		total++;
		if( (int)m.entries.size() == tf_chat::kRosterChunk )
		{
			SendRoster( pl, m );
			m.entries.clear();
		}
	}
	if( !m.entries.empty())
		SendRoster( pl, m );
	ALERT( at_console, "TFCHAT roster op=full to=%d chatid=%u players=%d\n", pl->entindex(), m.yourChatId, total );
}

void OnPutInServer( CBasePlayer *pl )
{
	if( !pl || !g_pGameRules || !g_pGameRules->IsMultiplayer())
		return;
	BroadcastRoster( tf_chat::RosterOp::Put, pl );
}

void OnDisconnect( CBasePlayer *pl )
{
	if( !pl || !g_pGameRules || !g_pGameRules->IsMultiplayer())
		return;
	BroadcastRoster( tf_chat::RosterOp::Remove, pl );
}

namespace
{
// tf_say <text>: the host's line for everyone, as a grey-green note ("<hostname>: <text>")
void TfSay_f( void )
{
	if( !g_pGameRules || !g_pGameRules->IsMultiplayer())
	{
		g_engfuncs.pfnServerPrint( "tf_say: the chat exists in multiplayer only\n" );
		return;
	}
	std::string text = tf_chat::Sanitize( CMD_ARGS());
	if( text.empty())
	{
		g_engfuncs.pfnServerPrint( "usage: tf_say <text>\n" );
		return;
	}
	std::string host = tf_chat::Sanitize( CVAR_GET_STRING( "hostname" ));
	if( host.empty())
		host = "Server";
	if( host.size() > 24 )
		host.resize( 24 );
	std::string line = host + ": " + text;
	if( (int)line.size() > tf_chat::kMaxNoteText )
		line.resize( tf_chat::kMaxNoteText );
	ALERT( at_console, "TFCHAT tfsay text=\"%s\"\n", text.c_str());
	Note( tf_chat::Audience::All(), line.c_str());
}

#ifdef TF_DEV_TESTS
Channel ChannelArg( int i ) { return !strcmp( CMD_ARGV( i ), "team" ) ? Channel::Team : Channel::Everyone; }

std::string RestFrom( int first )
{
	std::string s;
	for( int i = first; i < CMD_ARGC(); i++ )
		s += ( i > first ? " " : "" ) + std::string( CMD_ARGV( i ));
	return s;
}

// tf_test_chat say <slot> <all|team> <text> | flood <slot> <n> | receivers <slot> <all|team> | note <all|slot> <text>
void TestChat_f( void )
{
	const char *what = CMD_ARGC() > 1 ? CMD_ARGV( 1 ) : "";
	if( !strcmp( what, "say" ) && CMD_ARGC() > 4 )
	{
		CBasePlayer *pl = PlayerAt( atoi( CMD_ARGV( 2 )));
		if( !pl ) { ALERT( at_console, "TFCHATTEST say: FAIL no such player\n" ); return; }
		if( IsBot( pl ))
			BotSay( pl, ChannelArg( 3 ), RestFrom( 4 ).c_str());
		else
			Say( pl, ChannelArg( 3 ), RestFrom( 4 ).c_str(), "test" );
		ALERT( at_console, "TFCHATTEST say: ok\n" );
	}
	else if( !strcmp( what, "flood" ) && CMD_ARGC() > 3 )
	{
		CBasePlayer *pl = PlayerAt( atoi( CMD_ARGV( 2 )));
		const int n = atoi( CMD_ARGV( 3 ));
		if( !pl ) { ALERT( at_console, "TFCHATTEST flood: FAIL no such player\n" ); return; }
		int sent = 0, refused = 0, notes = 0;
		for( int i = 0; i < n; i++ )
		{
			if( pl->m_tfChatFlood.Allow( gpGlobals->time ))
			{
				char t[32];
				snprintf( t, sizeof( t ), "flood %d", i + 1 );
				Deliver( pl, Channel::Everyone, t, false, "flood-test" );
				sent++;
			}
			else
			{
				refused++;
				if( pl->m_tfChatFlood.NoteDue( gpGlobals->time ))
				{
					Note( tf_chat::Audience::One( pl->entindex()), tf_chat::kFloodNote );
					notes++;
				}
			}
		}
		ALERT( at_console, "TFCHATTEST flood: %s sent=%d refused=%d notes=%d\n", ( sent == tf_chat::kFloodCount || sent == n ) && sent + refused == n ? "ok" : "FAIL", sent, refused, notes );
	}
	else if( !strcmp( what, "receivers" ) && CMD_ARGC() > 3 )
	{
		CBasePlayer *pl = PlayerAt( atoi( CMD_ARGV( 2 )));
		if( !pl ) { ALERT( at_console, "TFCHATTEST receivers: FAIL no such player\n" ); return; }
		int slots[33];
		const int n = Receivers( pl, ChannelArg( 3 ), slots, 33 );
		char list[160];
		SlotsText( slots, n, list, sizeof( list ));
		bool enemy = false;
		for( int i = 0; i < n; i++ )
			if( ChannelArg( 3 ) == Channel::Team && ( TeamOf( PlayerAt( slots[i] )) != TeamOf( pl ) || TeamOf( pl ) == tf_teams::Team::Unassigned )) enemy = true;
		ALERT( at_console, "TFCHATTEST receivers: %s from=%d team=%s channel=%s to=%d slots=%s\n", enemy ? "FAIL enemy-in-list" : "ok", pl->entindex(), TeamWord( TeamOf( pl )), ChannelArg( 3 ) == Channel::Team ? "team" : "all", n, list );
	}
	else if( !strcmp( what, "note" ) && CMD_ARGC() > 3 )
	{
		const bool all = !strcmp( CMD_ARGV( 2 ), "all" );
		Note( all ? tf_chat::Audience::All() : tf_chat::Audience::One( atoi( CMD_ARGV( 2 ))), RestFrom( 3 ).c_str());
		ALERT( at_console, "TFCHATTEST note: ok\n" );
	}
	else
		ALERT( at_console, "tf_test_chat say <slot> <all|team> <text> | flood <slot> <n> | receivers <slot> <all|team> | note <all|slot> <text>\n" );
}
#endif
}

void RegisterCommands( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_say", TfSay_f );
#ifdef TF_DEV_TESTS
	g_engfuncs.pfnAddServerCommand( "tf_test_chat", TestChat_f );
#endif
}
}
