/*
tf_chat_selftest.cpp - tf_chat_selftest console command (Tactical Force P15co.1)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS or FAIL per case and a summary line "TFCHATTEST ... passed=<n> failed=<n>".
Exercises the pure chat rules (game_shared/tf_chat.h, tf_chat_bridge.h, tf_chat_history.h): the text rule, the channels, the flood gate, the wire, the floating lines, the colours,
the chat ids, the one-time key change and the state text.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "tf_chat.h"
#include "tf_chat_bridge.h"
#include "tf_chat_history.h"
#include "tf_chat_mute.h"
#include "tf_chat_notes.h"
#include "tf_loadout_choice.h"
#include <string.h>
#include <stdio.h>
#include <initializer_list>
#include <string>
#include <vector>

namespace {

using namespace tf_chat;
using tf_teams::Team;

int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

bool Near( float a, float b ) { return a - b < 1e-3f && b - a < 1e-3f; }
bool Same( Rgb a, Rgb b ) { return a.r == b.r && a.g == b.g && a.b == b.b; }

void TestSanitize()
{
	Check( Sanitize( "hello world" ) == "hello world", "sanitize: plain text kept" );
	Check( Sanitize( "   hi there  " ) == "hi there", "sanitize: both ends trimmed" );
	Check( Sanitize( "      " ).empty() && Sanitize( "" ).empty() && Sanitize( nullptr ).empty(), "sanitize: spaces only, empty and null give empty" );
	const std::string a127( 127, 'a' ), a200( 200, 'a' );
	Check( Sanitize( a127.c_str()) == a127, "sanitize: 127 characters kept whole" );
	Check( Sanitize( a200.c_str()) == a127, "sanitize: 200 characters cut at 127" );
	Check( Sanitize( "a\tb\nc\x7f" "d\x01" "e" ) == "abcde", "sanitize: control bytes and 127 dropped, never replaced" );
	Check( Sanitize( "caf\xC3\xA9 ok" ) == "caf ok", "sanitize: UTF-8 bytes dropped" );
	Check( Sanitize( "say \"gg\"" ) == "say 'gg'", "sanitize: a double quote becomes '" );
	std::string pad( 126, 'x' );
	pad += "  y";
	Check( Sanitize( pad.c_str()) == std::string( 126, 'x' ), "sanitize: a cut that ends on a space is trimmed again" );
	Check( Sanitize( "\xD0\x9F\xD1\x80\xD0\xB8" ).empty(), "sanitize: only non-Latin text gives empty" );
}

void TestAcceptChar()
{
	bool ok = true;
	for( int c = 32; c <= 126; c++ ) ok = ok && AcceptChar( c );
	Check( ok, "acceptchar: 32..126 accepted" );
	Check( !AcceptChar( 31 ) && !AcceptChar( 0 ) && !AcceptChar( 127 ) && !AcceptChar( 128 ) && !AcceptChar( 233 ) && !AcceptChar( -1 ) && !AcceptChar( 0x1EA1 ), "acceptchar: 31, 0, 127, 128, 233, -1 and a wide character refused" );
}

void TestTeamChannelAllowed()
{
	const Team teams[3] = { Team::Unassigned, Team::Rebel, Team::SpecialForce };
	bool ok = true;
	for( int t = 0; t < 3; t++ )
	{
		ok = ok && ( TeamChannelAllowed( true, teams[t] ) == ( t != 0 ));
		ok = ok && !TeamChannelAllowed( false, teams[t] );
	}
	Check( ok, "team channel: only a mode with teams and a player on a team" );
}

void TestReceives()
{
	const Team teams[3] = { Team::Unassigned, Team::Rebel, Team::SpecialForce };
	bool all = true;
	for( int s = 0; s < 3; s++ )
		for( int r = 0; r < 3; r++ )
			all = all && Receives( Channel::Everyone, true, teams[s], teams[r] ) && Receives( Channel::Everyone, false, teams[s], teams[r] );
	Check( all, "receives: Everyone reaches every reader" );
	Check( Receives( Channel::Team, true, Team::Rebel, Team::Rebel ) && Receives( Channel::Team, true, Team::SpecialForce, Team::SpecialForce ), "receives: Team reaches the same team" );
	Check( !Receives( Channel::Team, true, Team::Rebel, Team::SpecialForce ) && !Receives( Channel::Team, true, Team::SpecialForce, Team::Rebel ), "receives: Team never reaches the other team" );
	Check( !Receives( Channel::Team, true, Team::Rebel, Team::Unassigned ), "receives: Team never reaches an Unassigned reader" );
	Check( !Receives( Channel::Team, true, Team::Unassigned, Team::Unassigned ) && !Receives( Channel::Team, true, Team::Unassigned, Team::Rebel ), "receives: Team from an Unassigned sender reaches nobody" );
	Check( !Receives( Channel::Team, false, Team::Rebel, Team::Rebel ), "receives: Team in a mode with no teams reaches nobody" );
	Check( NoteReaches( Audience::All(), 3, Team::Unassigned ) && NoteReaches( Audience::One( 4 ), 4, Team::Rebel ) && !NoteReaches( Audience::One( 4 ), 5, Team::Rebel ), "note audience: all and one" );
	Check( NoteReaches( Audience::OfTeam( Team::Rebel, 2 ), 3, Team::Rebel ) && !NoteReaches( Audience::OfTeam( Team::Rebel, 2 ), 2, Team::Rebel )
		&& !NoteReaches( Audience::OfTeam( Team::Rebel, 2 ), 3, Team::SpecialForce ) && !NoteReaches( Audience::OfTeam( Team::Unassigned, 0 ), 3, Team::Unassigned ), "note audience: a team without the excepted slot, never an enemy" );
}

void TestFloodGate()
{
	FloodGate g;
	bool ok = true;
	for( int i = 0; i < 10; i++ ) ok = ok && g.Allow( 100.0f + i * 0.25f );
	Check( ok, "flood: 10 lines inside 5 s allowed" );
	Check( !g.Allow( 102.5f ), "flood: the 11th inside 5 s refused" );
	Check( !g.Allow( 103.0f ) && !g.Allow( 104.9f ), "flood: still refused, a refused line is not counted" );
	Check( g.Allow( 105.0f ), "flood: allowed once the oldest is exactly 5.0 s old" );
	Check( g.Allow( 105.25f ) && g.Allow( 105.5f ), "flood: the next oldest free their places" );
	FloodGate h;
	for( int i = 0; i < 10; i++ ) h.Allow( 50.0f );
	Check( !h.Allow( 50.5f ) && h.Allow( 10.0f ), "flood: a clock that went back resets the gate" );
	FloodGate n;
	Check( n.NoteDue( 10.0f ) && !n.NoteDue( 10.5f ) && n.NoteDue( 11.0f ), "flood: one refusal note per second" );
	Check( n.NoteDue( 1.0f ), "flood: the note clock that went back resets" );
	FloodGate r;
	for( int i = 0; i < 10; i++ ) r.Allow( 1.0f );
	r.Reset();
	Check( r.Allow( 1.0f ), "flood: Reset empties the gate" );
}

void TestWireRoundTrip()
{
	unsigned char buf[256];
	Line a; a.kind = LineKind::Player; a.team = false; a.bot = false; a.senderSlot = 3; a.chatId = 1234; a.teamId = 1; a.name = "Linh"; a.text = "hello there";
	Line b = a; b.team = true; b.bot = true; b.senderSlot = 17; b.chatId = BotChatId( "Bot Ann" ); b.teamId = 2; b.name = "Bot Ann"; b.text = "go go go";
	Line c; c.kind = LineKind::Note; c.senderSlot = 0; c.chatId = 0; c.teamId = 0; c.text = "You are sending messages too fast.";
	bool ok = true;
	Line out;
	for( const Line *l : { &a, &b, &c } )
	{
		const int n = EncodeLine( *l, buf, sizeof( buf ));
		ok = ok && n > 0 && DecodeLine( buf, n, out ) && out.kind == l->kind && out.team == l->team && out.bot == l->bot && out.senderSlot == l->senderSlot && out.chatId == l->chatId
			&& out.teamId == l->teamId && out.name == l->name && out.text == l->text;
	}
	Check( ok, "wire: a player line, a team bot line and a note round-trip with every field" );
	Line big = a; big.name = std::string( 31, 'n' ); big.text = std::string( 127, 't' );
	const int n = EncodeLine( big, buf, sizeof( buf ));
	Check( n > 0 && n <= kWireMaxBytes && DecodeLine( buf, n, out ) && out.name == big.name && out.text == big.text, "wire: a 31-character name and a 127-character text fit in 170 bytes" );
	Line tooLongName = a; tooLongName.name = std::string( 32, 'n' );
	Line tooLongText = a; tooLongText.text = std::string( 128, 't' );
	Line noteLong = c; noteLong.text = std::string( 151, 't' );
	Check( EncodeLine( tooLongName, buf, sizeof( buf )) == 0 && EncodeLine( tooLongText, buf, sizeof( buf )) == 0 && EncodeLine( noteLong, buf, sizeof( buf )) == 0, "wire: over-long fields are refused by the encoder" );
	Line note150 = c; note150.text = std::string( 150, 't' );
	const int m = EncodeLine( note150, buf, sizeof( buf ));
	Check( m > 0 && DecodeLine( buf, m, out ) && out.text.size() == 150, "wire: a 150-character note fits" );
	Check( EncodeLine( a, buf, 5 ) == 0, "wire: a capacity that is too small gives 0" );
	const int len = EncodeLine( a, buf, sizeof( buf ));
	Check( !DecodeLine( buf, len - 1, out ) && !DecodeLine( buf, 4, out ) && !DecodeLine( nullptr, 20, out ), "wire: a truncated buffer decodes as false" );
	unsigned char bad[64];
	memcpy( bad, buf, len );
	bad[0] = 2;
	Check( !DecodeLine( bad, len, out ), "wire: an unknown kind decodes as false" );
	memcpy( bad, buf, len );
	bad[7] = 3;
	Check( !DecodeLine( bad, len, out ), "wire: a team byte above 2 decodes as false" );
}

void TestFloatingLines()
{
	tf_chat_history::History h;
	Line l; l.name = "x";
	for( int i = 0; i < 8; i++ )
	{
		l.text = "line " + std::to_string( i );
		h.Add( l, "12:00", (float)i );
	}
	const tf_chat_history::Entry *f[8];
	int n = h.Floating( 8.0f, f, 8 );
	Check( n == 6 && f[0]->line.text == "line 2" && f[5]->line.text == "line 7", "floating: at most 6, oldest first, the newest last" );
	n = h.Floating( 17.5f, f, 8 );
	Check( n == 2 && f[0]->line.text == "line 6" && f[1]->line.text == "line 7", "floating: none older than 12 s" );
	Check( h.Floating( 19.5f, f, 8 ) == 0, "floating: nothing once every line is 12 s old" );
	Check( h.Floating( 8.0f, f, 3 ) == 3 && h.Floating( 8.0f, nullptr, 3 ) == 0 && h.Floating( 8.0f, f, 0 ) == 0, "floating: the capacity of the caller and a null output are respected" );
	Check( Near( FloatAlpha( 0.0f ), 1.0f ) && Near( FloatAlpha( 10.99f ), 1.0f ) && Near( FloatAlpha( 11.5f ), 0.5f ) && Near( FloatAlpha( 12.0f ), 0.0f ) && Near( FloatAlpha( 99.0f ), 0.0f ) && Near( FloatAlpha( -1.0f ), 1.0f ), "floating: the fade is 1 until 11 s, 0.5 at 11.5 s, 0 at 12 s" );
	tf_chat_history::History r;
	for( int i = 0; i < 101; i++ )
	{
		l.text = "n" + std::to_string( i );
		r.Add( l, nullptr, 0.0f );
	}
	Check( r.Count() == 100 && r.At( 0 ).line.text == "n1" && r.At( 99 ).line.text == "n100" && r.At( 99 ).seq == 101, "floating: the ring drops the oldest at 101" );
	r.Clear();
	Check( r.Count() == 0, "floating: Clear empties the history" );
}

void TestNameColour()
{
	const Rgb none = { 235, 235, 235 };
	Check( Same( NameColour( 1, none ), Rgb{ 255, 110, 90 } ) && Same( NameColour( 2, none ), Rgb{ 110, 165, 255 } ), "colour: Rebel 255 110 90, Special Force 110 165 255" );
	Check( Same( NameColour( 0, none ), none ) && Same( NameColour( 7, none ), none ), "colour: no team gives the no-team colour" );
	Check( Same( kNoteRgb, Rgb{ 150, 200, 150 } ), "colour: the note colour is 150 200 150" );
}

void TestMigrateKeys()
{
	KeyChange c = MigrateKeys( { "+attack", "messagemode", "messagemode2", false } );
	Check( c.enterToChat && c.unbindY && c.unbindU, "keys: Enter +attack, y messagemode, u messagemode2 are all changed" );
	Check( MigrateKeys( { "", "", "", false } ).enterToChat && MigrateKeys( { nullptr, nullptr, nullptr, false } ).enterToChat, "keys: an unbound Enter becomes the chat" );
	Check( !MigrateKeys( { "+jump", "", "", false } ).enterToChat, "keys: Enter +jump is kept" );
	Check( !MigrateKeys( { "+attack", "", "", true } ).enterToChat, "keys: Enter +attack but another key already holds tf_chat: Enter kept" );
	Check( !MigrateKeys( { "", "+use", "+use", false } ).unbindY && !MigrateKeys( { "", "+use", "+use", false } ).unbindU, "keys: y and u with other bindings are kept" );
	Check( MigrateKeys( { "", "MESSAGEMODE", "", false } ).unbindY && !MigrateKeys( { "", "messagemode2", "", false } ).unbindY, "keys: y is unbound only for messagemode (any case)" );
	Check( MigrateKeys( { "", "", "messagemode2", false } ).unbindU && !MigrateKeys( { "", "", "messagemode", false } ).unbindU, "keys: u is unbound only for messagemode2" );
	Check( MigrateKeys( { "+ATTACK", "", "", false } ).enterToChat, "keys: the +attack test is case-insensitive" );
}

void TestBotChatId()
{
	const unsigned a = BotChatId( "Bot Ann" ), b = BotChatId( "Bot Ben" );
	Check( a == BotChatId( "Bot Ann" ) && a != b, "botid: deterministic, two names differ" );
	Check(( a & 0x80000000u ) && ( b & 0x80000000u ) && BotChatId( "" ) != 0 && BotChatId( nullptr ) != 0, "botid: bit 31 set, never 0" );
}

void TestStateBridge()
{
	using namespace tf_chat_bridge;
	State s = { 5, 1, true, 2, 3, 4000000000u }, o = { 0, 0, false, 0, 0, 0 };
	Check( DecodeState( EncodeState( s ).c_str(), o ) && o.seq == 5 && o.channel == 1 && o.teamAllowed && o.filter == 2 && o.mutedCount == 3 && o.ownChatId == 4000000000u, "state: encode and decode round-trip" );
	Check( !DecodeState( "", o ) && !DecodeState( nullptr, o ) && !DecodeState( "1 2 3", o ) && !DecodeState( "1 0 1 0 0 5 junk", o ) && !DecodeState( "1 5 1 0 0 5", o ) && !DecodeState( "1 0 7 0 0 5", o ), "state: a malformed text decodes as false" );
}

// ---- P15co.2: the history of the open box ----

tf_chat::Line MkLine( const char *name, const char *text, bool team, bool bot, int teamId )
{
	tf_chat::Line l;
	l.name = name; l.text = text; l.team = team; l.bot = bot; l.teamId = teamId; l.senderSlot = 3; l.chatId = bot ? 0x80000007u : 3u;
	return l;
}

void TestHistoryRing()
{
	using namespace tf_chat_history;
	History h;
	Line l = MkLine( "a", "x", false, false, 1 );
	for( int i = 1; i <= 100; i++ )
	{
		l.text = "m" + std::to_string( i );
		h.Add( l, "10:00", (float)i );
	}
	bool inOrder = h.Count() == 100;
	for( int i = 0; i < 100 && inOrder; i++ )
		inOrder = h.At( i ).line.text == "m" + std::to_string( i + 1 ) && h.At( i ).seq == i + 1 && ( i == 0 || h.At( i ).seq > h.At( i - 1 ).seq );
	Check( inOrder, "history ring: 100 lines kept in order, the seq numbers rise" );
	l.text = "m101";
	h.Add( l, "10:01", 101.0f );
	Check( h.Count() == 100 && h.At( 0 ).line.text == "m2" && h.At( 99 ).line.text == "m101" && h.At( 99 ).seq == 101, "history ring: the 101st line drops the oldest" );
	Check( std::string( h.At( 99 ).clock ) == "10:01", "history ring: every entry keeps the time it arrived" );
	h.Clear();
	l.text = "again";
	h.Add( l, "10:02", 0.0f );
	Check( h.Count() == 1 && h.At( 0 ).seq == 1, "history ring: Clear empties it and the numbers start again at 1" );
}

void TestFilter()
{
	using namespace tf_chat_history;
	History h;
	h.Add( MkLine( "p1", "everyone line", false, false, 1 ), "10:00", 0 );
	h.Add( MkLine( "p2", "team line", true, false, 1 ), "10:00", 0 );
	h.Add( MkLine( "bot", "bot team line", true, true, 1 ), "10:00", 0 );
	Line note; note.kind = LineKind::Note; note.text = "a server note";
	h.Add( note, "10:00", 0 );
	h.Add( MkLine( "bot", "bot everyone", false, true, 2 ), "10:00", 0 );
	const Entry *v[10];
	int n = View( h, Filter::All, v, 10 );
	Check( n == 5 && v[0]->line.text == "everyone line" && v[4]->line.text == "bot everyone", "filter All: every line, team line and note, oldest first" );
	n = View( h, Filter::TeamOnly, v, 10 );
	Check( n == 2 && v[0]->line.text == "team line" && v[1]->line.text == "bot team line", "filter Team only: the team lines (a bot's too), not the notes or the Everyone lines" );
	Check( !Shows( h.At( 3 ), Filter::TeamOnly ) && Shows( h.At( 3 ), Filter::All ), "filter: a note shows under All only" );
	History e;
	e.Add( MkLine( "p", "all everyone", false, false, 0 ), "10:00", 0 );
	e.Add( note, "10:00", 0 );
	Check( View( e, Filter::TeamOnly, v, 10 ) == 0 && View( e, Filter::All, v, 10 ) == 2, "filter: a history with no team line is an empty list under Team only (Free For All, spectator)" );
	Check( View( h, Filter::All, v, 2 ) == 2 && View( h, Filter::All, nullptr, 2 ) == 0 && View( h, Filter::All, v, 0 ) == 0, "filter: the capacity of the caller and a null output are respected" );
}

void TestHistoryBridge()
{
	using namespace tf_chat_history;
	History h;
	for( int i = 0; i < 100; i++ )
	{
		Line l = MkLine( ( i % 3 ) ? "Alpha" : "Bot Cobalt", ( "text number " + std::to_string( i )).c_str(), i % 2 == 0, i % 3 == 0, i % 3 );
		if( i % 7 == 0 ) { l.kind = LineKind::Note; l.team = false; l.bot = false; l.name.clear(); l.senderSlot = 0; l.chatId = 0; l.teamId = 0; }
		char clock[8];
		snprintf( clock, sizeof( clock ), "%02d:%02d", i / 60, i % 60 );
		h.Add( l, clock, 0.0f );
	}
	const Entry *view[100];
	const int n = View( h, Filter::All, view, 100 );
	const std::string text = tf_chat_bridge::EncodeHistory( view, n );
	std::vector<tf_chat_bridge::Record> recs;
	const int got = tf_chat_bridge::DecodeHistory( text.c_str(), recs );
	bool same = got == 100 && recs.size() == 100;
	for( int i = 0; i < 100 && same; i++ )
	{
		const Entry &e = *view[i];
		const tf_chat_bridge::Record &r = recs[i];
		same = r.seq == e.seq && !strcmp( r.clock, e.clock ) && r.kind == e.line.kind && r.team == e.line.team && r.bot == e.line.bot && r.teamId == e.line.teamId && r.chatId == e.line.chatId
			&& r.senderSlot == e.line.senderSlot && r.name == e.line.name && r.text == e.line.text;
	}
	Check( same, "history bridge: 100 mixed records round-trip with every field" );
	Check( text.size() < 25000, "history bridge: 100 records stay under 25 KB" );
	History t;
	t.Add( MkLine( "Na\tme\n", "te\txt\r\nmore", false, false, 1 ), "10:00", 0 );
	const Entry *tv[1] = { &t.At( 0 ) };
	std::vector<tf_chat_bridge::Record> one;
	Check( tf_chat_bridge::DecodeHistory( tf_chat_bridge::EncodeHistory( tv, 1 ).c_str(), one ) == 1 && one[0].name == "Na me " && one[0].text == "te xt  more", "history bridge: a tab or newline in a name or text comes back as a space" );
	std::vector<tf_chat_bridge::Record> mixed;
	const char *bad = "1\t10:00\t0\t1\t1\t5\t3\tAlpha\tgood one\n"
		"garbage with no tabs\n"
		"2\t10:00\t9\t0\t0\t0\t0\t\tbad kind\n"
		"3\t10:00\t0\t7\t0\t0\t0\tx\tbad flags\n"
		"x\t10:00\t0\t0\t0\t0\t0\tx\tbad seq\n"
		"4\t10:00\t0\t0\t3\t0\t0\tx\tbad team\n"
		"5\t10:00\t1\t0\t0\t0\t0\t\ta note\n";
	Check( tf_chat_bridge::DecodeHistory( bad, mixed ) == 2 && mixed.size() == 2 && mixed[0].seq == 1 && mixed[0].text == "good one" && mixed[1].seq == 5 && mixed[1].kind == LineKind::Note, "history bridge: malformed records are skipped, the others decode" );
	std::vector<tf_chat_bridge::Record> none;
	Check( tf_chat_bridge::EncodeHistory( view, 0 ).empty() && tf_chat_bridge::EncodeHistory( nullptr, 3 ).empty() && tf_chat_bridge::DecodeHistory( "", none ) == 0 && tf_chat_bridge::DecodeHistory( nullptr, none ) == 0 && none.empty(), "history bridge: an empty view encodes to an empty text and decodes to nothing" );
}

void TestScrollView()
{
	using namespace tf_chat_history;
	ScrollView s;
	s.SetTotals( 30, 10 );
	s.Open();
	Check( s.offset == 0 && s.AtBottom() && s.MaxOffset() == 20, "scroll: opens at the bottom (offset 0)" );
	s.Added( 4 );
	s.SetTotals( 34, 10 );
	Check( s.offset == 0 && s.AtBottom(), "scroll: a line added while at the bottom keeps the view at the bottom" );
	s.SetOffset( 5 );
	s.Added( 3 );
	s.SetTotals( 37, 10 );
	Check( s.offset == 8 && !s.AtBottom(), "scroll: scrolled up 5 rows and 3 rows added -> 8, the same lines stay in place" );
	s.SetOffset( 1000 );
	Check( s.offset == s.MaxOffset() && s.offset == 27, "scroll: clamped at the top" );
	s.Open();
	s.Wheel( 1 );
	Check( s.offset == 3, "scroll: one wheel notch up is 3 rows" );
	s.Wheel( -1 );
	s.Wheel( -1 );
	Check( s.offset == 0, "scroll: the wheel down stops at the bottom" );
	s.Wheel( 100 );
	Check( s.offset == s.MaxOffset(), "scroll: the wheel up stops at the top" );
	s.Open();
	Check( s.offset == 0, "scroll: a filter change (Open) goes back to the bottom" );
	ScrollView small;
	small.SetTotals( 4, 10 );
	small.Wheel( 5 );
	small.SetOffset( 3 );
	small.Added( 2 );
	small.SetTotals( 6, 10 );
	Check( small.offset == 0 && small.MaxOffset() == 0, "scroll: a total smaller than the visible rows is always at 0" );
	ScrollView t;
	t.SetTotals( 100, 10 );
	t.SetOffset( 90 );
	t.SetTotals( 40, 10 );
	Check( t.offset == 30, "scroll: the totals shrinking (lines dropped) clamp the offset" );
	int y = -1, h = -1;
	ScrollView b;
	b.SetTotals( 100, 10 );
	Check( b.Thumb( 200, 24, y, h ) && h == 24 && y == 200 - 24, "scroll bar: at the bottom the thumb is at the bottom of the track (minimum height 24)" );
	b.SetOffset( b.MaxOffset());
	Check( b.Thumb( 200, 24, y, h ) && y == 0, "scroll bar: at the top the thumb is at the top" );
	b.DragTo( 88, 200, 24 );
	Check( b.offset == b.MaxOffset() - 45 || b.offset == b.MaxOffset() / 2, "scroll bar: a drag to the middle of the travel scrolls to the middle" );
	b.DragTo( 5000, 200, 24 );
	Check( b.offset == 0, "scroll bar: a drag past the end is the bottom" );
	ScrollView none;
	none.SetTotals( 5, 10 );
	Check( !none.Thumb( 200, 24, y, h ), "scroll bar: nothing to scroll shows no thumb" );
}

struct Mono { int cw; };
int MonoWidth( const char *s, int n, void *ctx ) { (void)s; return n * ( (Mono *)ctx )->cw; }

void TestWrapRows()
{
	using namespace tf_chat_history;
	Mono m = { 10 };
	int br[40];
	Check( WrapRows( MonoWidth, &m, "short", 200, br, 40 ) == 1 && br[0] == 5, "wrap: a short line is one row" );
	Check( WrapRows( MonoWidth, &m, "", 200, br, 40 ) == 1 && br[0] == 0, "wrap: an empty text is one empty row" );
	// "aaa bbb ccc ddd" at 80 px = 8 characters: "aaa bbb " / "ccc ddd"
	int n = WrapRows( MonoWidth, &m, "aaa bbb ccc ddd", 80, br, 40 );
	Check( n == 2 && br[0] == 8 && br[1] == 15, "wrap: a long line breaks at word boundaries" );
	// exactly fits: 8 characters in 80 px
	Check( WrapRows( MonoWidth, &m, "abcdefgh", 80, br, 40 ) == 1, "wrap: a line that exactly fits stays one row" );
	// a 127-letter word breaks at the edge: 127 / 8 = 15 full rows + 7
	const std::string word( 127, 'w' );
	n = WrapRows( MonoWidth, &m, word.c_str(), 80, br, 40 );
	bool edge = n == 16 && br[14] == 120 && br[15] == 127;
	for( int i = 0; i < n - 1 && edge; i++ )
		edge = br[i] == ( i + 1 ) * 8;
	Check( edge, "wrap: a 127-letter word breaks at the edge of the column" );
	// a word longer than the column after short words: "ab " then the long word starts a new row
	n = WrapRows( MonoWidth, &m, "ab cdefghijklmn", 80, br, 40 );
	Check( n == 3 && br[0] == 3 && br[1] == 11 && br[2] == 15, "wrap: a long word moves to the next row, then breaks at the edge" );
	n = WrapRows( MonoWidth, &m, "ab cdefghijklmnopqrst", 80, br, 40 );
	Check( n == 4 && br[0] == 3 && br[1] == 11 && br[2] == 19 && br[3] == 21, "wrap: a word of 18 letters takes three more rows" );
	Check( WrapRows( MonoWidth, &m, "aa     bb", 50, br, 40 ) == 2 && br[0] == 7, "wrap: the spaces after a word stay with its row" );
	// capacity
	n = WrapRows( MonoWidth, &m, word.c_str(), 80, br, 4 );
	Check( n == 4 && br[3] == 127, "wrap: the capacity of the caller is respected, the last row takes the rest" );
	Check( WrapRows( nullptr, &m, "x", 80, br, 4 ) == 0 && WrapRows( MonoWidth, &m, "x", 80, nullptr, 4 ) == 0 && WrapRows( MonoWidth, &m, "x", 80, br, 0 ) == 0, "wrap: bad arguments give 0 rows" );
	Check( WrapRows( MonoWidth, &m, "abc", 0, br, 4 ) == 3, "wrap: a zero width still makes progress (one character per row)" );
	// the time column is never part of the text width
	const int list = 500, timeCol = 60, bar = 12, pad = 16;
	const int text = TextColumnWidth( list, timeCol, bar, pad );
	Check( text == 412 && text + timeCol + bar + pad == list && TextColumnWidth( 10, 60, 12, 16 ) == 1, "wrap: the text column is the list minus the time column, the bar and the paddings (at least 1)" );
}

// ---- P15co.3: mute ----

void TestMuteSet()
{
	using namespace tf_chat_mute;
	MuteSet s;
	Check( s.Add( 7 ) && s.Has( 7 ) && s.Count() == 1, "mute set: Add mutes an id" );
	Check( !s.Add( 7 ) && s.Count() == 1, "mute set: muting a muted id again is refused (already muted)" );
	Check( !s.Add( 0 ) && !s.Has( 0 ), "mute set: id 0 (nobody) is never muted" );
	Check( s.Remove( 7 ) && !s.Has( 7 ) && s.Count() == 0, "mute set: Remove unmutes" );
	Check( !s.Remove( 7 ), "mute set: unmuting an id that is not muted is refused" );
	s.Add( 1 ); s.Add( 2 ); s.Add( 3 );
	const unsigned connected[] = { 2, 3, 9, 10 };
	Check( s.CountAmong( connected, 4 ) == 2 && s.CountAmong( nullptr, 4 ) == 0 && s.CountAmong( connected, 0 ) == 0, "mute set: CountAmong counts the muted ones among the connected players" );
	s.Clear();
	Check( s.Count() == 0 && !s.Has( 1 ), "mute set: Clear forgets every mute" );
}

void TestParseCommand()
{
	using namespace tf_chat_mute;
	Parsed p = ParseCommand( "/mute Ox" );
	Check( p.cmd == Command::Mute && p.name == "Ox", "parse: /mute Ox" );
	p = ParseCommand( "/MUTE   ox  " );
	Check( p.cmd == Command::Mute && p.name == "ox", "parse: the command word in any letter case, the name trimmed" );
	p = ParseCommand( "/unmute Ox" );
	Check( p.cmd == Command::Unmute && p.name == "Ox", "parse: /unmute Ox" );
	p = ParseCommand( "/UnMute Big Name" );
	Check( p.cmd == Command::Unmute && p.name == "Big Name", "parse: a name with a space is kept whole" );
	Check( ParseCommand( "/mute" ).cmd == Command::Usage && ParseCommand( "/mute    " ).cmd == Command::Usage && ParseCommand( "/unmute" ).cmd == Command::Usage, "parse: /mute and /unmute with no name give the usage" );
	p = ParseCommand( "/kick Ox" );
	Check( p.cmd == Command::Unknown && p.word == "kick", "parse: another /word is unknown and keeps the word" );
	Check( ParseCommand( "/" ).cmd == Command::Unknown && ParseCommand( "/" ).word.empty(), "parse: a lone slash is unknown" );
	Check( ParseCommand( "hello" ).cmd == Command::None && ParseCommand( "" ).cmd == Command::None && ParseCommand( nullptr ).cmd == Command::None && ParseCommand( "a /mute Ox" ).cmd == Command::None, "parse: ordinary chat is not a command" );
	Check( ParseCommand( "/mutex Ox" ).cmd == Command::Unknown, "parse: /mutex is not /mute" );
}

void TestResolve()
{
	using namespace tf_chat_mute;
	const std::vector<Candidate> r = { { 1, 1, "Player" }, { 2, 20, "Ox" }, { 3, 30, "Oxford" }, { 4, 40, "Hawk" }, { 5, 50, "Obi" } };
	int at = -2;
	Check( Resolve( "ox", r, 1, at ) == Match::Found && at == 1, "resolve: an exact name wins over a longer name that contains it (Ox vs Oxford), letter case ignored" );
	Check( Resolve( "oxf", r, 1, at ) == Match::Found && at == 2, "resolve: a unique name containing the query" );
	Check( Resolve( "HAW", r, 1, at ) == Match::Found && at == 3, "resolve: a unique part, any letter case" );
	Check( Resolve( "o", r, 1, at ) == Match::Ambiguous && at == -1, "resolve: several names contain the query -> ambiguous" );
	Check( Resolve( "nobody", r, 1, at ) == Match::NotFound && at == -1, "resolve: no match -> not found" );
	Check( Resolve( "player", r, 1, at ) == Match::Self && at == 0, "resolve: the muter's own name -> self" );
	Check( Resolve( "play", r, 1, at ) == Match::Self, "resolve: a unique part of his own name is self too" );
	Check( Resolve( "", r, 1, at ) == Match::Empty && Resolve( "   ", r, 1, at ) == Match::Empty && Resolve( nullptr, r, 1, at ) == Match::Empty, "resolve: an empty query is empty" );
	const std::vector<Candidate> twins = { { 2, 20, "Ox" }, { 3, 30, "ox" } };
	Check( Resolve( "ox", twins, 1, at ) == Match::Ambiguous, "resolve: two players with the same name -> ambiguous" );
	const std::vector<Candidate> left = { { 1, 1, "Player" }, { 4, 40, "Hawk" } };
	Check( Resolve( "Ox", left, 1, at ) == Match::NotFound, "resolve: a player who left is not in the roster, so not found" );
	Check( MutedText( "Ox" ) == "You muted Ox. Their messages are hidden." && UnmutedText( "Ox" ) == "Ox is no longer muted." && NotFoundText( "Zed" ) == "No player named Zed."
		&& AlreadyMutedText( "Ox" ) == "Ox is already muted." && NotMutedText( "Ox" ) == "Ox is not muted." && UnknownCommandText( "kick" ) == "Unknown command: /kick"
		&& std::string( kUsageText ) == "Usage: /mute <name> or /unmute <name>" && std::string( kSelfText ) == "You cannot mute yourself." && AmbiguousText( "o" ).find( "More than one player matches o" ) == 0, "resolve: the grey-green note texts" );
}

void TestHiddenByMute()
{
	using namespace tf_chat_history;
	History h;
	Line a = MkLine( "Ox", "ox line", false, false, 1 );  a.chatId = 20;
	Line b = MkLine( "Hawk", "hawk line", true, false, 1 ); b.chatId = 40;
	Line note; note.kind = LineKind::Note; note.text = "note about nobody";
	Line subj; subj.kind = LineKind::Note; subj.text = "Ox joined the Rebels."; subj.chatId = 20;
	h.Add( a, "10:00", 1.0f ); h.Add( b, "10:00", 2.0f ); h.Add( note, "10:00", 3.0f ); h.Add( subj, "10:00", 4.0f );
	tf_chat_mute::MuteSet m;
	const Entry *v[8];
	Check( View( h, Filter::All, m, v, 8 ) == 4, "mute view: nothing muted shows every line" );
	m.Add( 20 );
	int n = View( h, Filter::All, m, v, 8 );
	Check( n == 2 && v[0]->line.text == "hawk line" && v[1]->line.text == "note about nobody", "mute view: a muted sender's lines and the notes about him are hidden, a note about nobody is kept" );
	Check( View( h, Filter::TeamOnly, m, v, 8 ) == 1 && !Shows( h.At( 0 ), Filter::All, m ) && Shows( h.At( 1 ), Filter::All, m ), "mute view: the filter and the mute combine" );
	m.Remove( 20 );
	n = View( h, Filter::All, m, v, 8 );
	Check( n == 4 && v[0]->line.text == "ox line" && v[3]->line.text == "Ox joined the Rebels.", "mute view: unmuting brings the kept lines back in order" );
	// a reconnected player has a new chat id: shown, while his old lines (old id) stay hidden
	m.Add( 20 );
	Line c = MkLine( "Ox", "ox again", false, false, 1 ); c.chatId = 21;
	h.Add( c, "10:01", 5.0f );
	n = View( h, Filter::All, m, v, 8 );
	Check( n == 3 && v[2]->line.text == "ox again", "mute view: a reconnected player (new chat id) is shown, his old lines stay hidden" );
	// floating lines: a muted line neither floats nor takes one of the six places
	History f;
	for( int i = 0; i < 8; i++ )
	{
		Line l = MkLine( i % 2 ? "Ox" : "Hawk", ( "f" + std::to_string( i )).c_str(), false, false, 1 );
		l.chatId = i % 2 ? 20 : 40;
		f.Add( l, "10:00", (float)i );
	}
	tf_chat_mute::MuteSet fm;
	fm.Add( 20 );
	n = f.Floating( 8.0f, fm, v, 6 );
	Check( n == 4 && v[0]->line.text == "f0" && v[3]->line.text == "f6", "mute floating: the muted lines are skipped, the others stay in order" );
	Check( f.Floating( 8.0f, v, 6 ) == 6, "mute floating: the unmuted call is unchanged (six lines)" );
	Check( f.Floating( 100.0f, fm, v, 6 ) == 0 && f.Floating( 8.0f, fm, nullptr, 6 ) == 0, "mute floating: old lines and a null output give none" );
}

void TestRosterBridge()
{
	using namespace tf_chat_bridge;
	std::vector<RosterRow> rows;
	rows.push_back( { 1, 1, false, 1, 3, false, "Player" } );
	rows.push_back( { 2, 0x80000007u, true, 1, 1, true, "India" } );
	rows.push_back( { 3, 3, false, 2, 2, false, "Ha\twk\n" } );
	rows.push_back( { 4, 4, false, 0, 0, false, "Neutral" } );
	std::vector<RosterRow> back;
	const std::string text = EncodeRoster( rows );
	Check( DecodeRoster( text.c_str(), back ) == 4 && back.size() == 4, "roster bridge: four rows round-trip" );
	Check( back[0].slot == 1 && back[0].relation == 3 && !back[0].bot && back[1].bot && back[1].muted && back[1].chatId == 0x80000007u && back[1].teamId == 1 && back[2].relation == 2 && back[2].teamId == 2, "roster bridge: every field survives" );
	Check( back[2].name == "Ha wk ", "roster bridge: a tab or newline in a name comes back as a space" );
	std::vector<RosterRow> mixed;
	const char *bad = "1\t1\t0\t1\t3\t0\tOK\n"
		"nonsense\n"
		"2\t2\t5\t1\t0\t0\tbad flags\n"
		"3\t3\t0\t7\t0\t0\tbad team\n"
		"4\t4\t0\t1\t9\t0\tbad relation\n"
		"5\t5\t0\t1\t0\t0\t\n"
		"6\t6\t1\t2\t2\t1\tFine\n";
	Check( DecodeRoster( bad, mixed ) == 2 && mixed[0].name == "OK" && mixed[1].name == "Fine" && mixed[1].muted, "roster bridge: malformed rows are skipped, the others decode" );
	std::vector<RosterRow> none;
	Check( EncodeRoster( none ).empty() && DecodeRoster( "", none ) == 0 && DecodeRoster( nullptr, none ) == 0, "roster bridge: no rows is an empty text" );
}

void TestRosterWire()
{
	RosterMsg m;
	m.op = RosterOp::Full; m.session = 0xDEADBEEFu; m.yourSlot = 3; m.yourChatId = 0x80001234u;
	unsigned char buf[kRosterMaxBytes + 8];
	int n = EncodeRoster( m, buf, (int)sizeof( buf ));
	RosterMsg o;
	Check( n == 11 && DecodeRoster( buf, n, o ) && o.op == RosterOp::Full && o.session == 0xDEADBEEFu && o.yourSlot == 3 && o.yourChatId == 0x80001234u && o.entries.empty(), "roster wire: op 0 (the identity) round-trips" );
	RosterMsg p;
	p.op = RosterOp::Put;
	for( int i = 0; i < kRosterChunk; i++ )
		p.entries.push_back( { i + 1, 100u + i, i % 3 == 0 } );
	n = EncodeRoster( p, buf, (int)sizeof( buf ));
	bool same = n == kRosterMaxBytes && DecodeRoster( buf, n, o ) && o.op == RosterOp::Put && (int)o.entries.size() == kRosterChunk;
	for( int i = 0; i < kRosterChunk && same; i++ )
		same = o.entries[i].slot == i + 1 && o.entries[i].chatId == 100u + i && o.entries[i].bot == ( i % 3 == 0 );
	Check( same, "roster wire: op 1 with a full chunk round-trips and fits a user message" );
	Check( kRosterMaxBytes < 192, "roster wire: the largest message is under the 192-byte user message limit" );
	RosterMsg r;
	r.op = RosterOp::Remove;
	r.entries.push_back( { 5, 77u, false } );
	n = EncodeRoster( r, buf, (int)sizeof( buf ));
	Check( n == 17 && DecodeRoster( buf, n, o ) && o.op == RosterOp::Remove && o.entries.size() == 1 && o.entries[0].slot == 5 && o.entries[0].chatId == 77u, "roster wire: op 2 (remove) round-trips" );
	p.entries.push_back( { 30, 1u, false } );
	Check( EncodeRoster( p, buf, (int)sizeof( buf )) == 0, "roster wire: more than a chunk is refused" );
	Check( EncodeRoster( r, buf, 10 ) == 0 && EncodeRoster( r, nullptr, 100 ) == 0, "roster wire: a small buffer or a null buffer is refused" );
	n = EncodeRoster( r, buf, (int)sizeof( buf ));
	Check( !DecodeRoster( buf, n - 1, o ) && !DecodeRoster( buf, 5, o ) && !DecodeRoster( nullptr, 20, o ), "roster wire: a truncated buffer is refused" );
	buf[0] = 9;
	Check( !DecodeRoster( buf, n, o ), "roster wire: an unknown op is refused" );
}

// ---- P15co.4: server notes ----

void TestJoinLeaveText()
{
	using namespace tf_chat_notes;
	Check( JoinText( "Hawk", TeamPhrase( "Rebel" )) == "Hawk joined the Rebels.", "join text: Rebel" );
	Check( JoinText( "Hawk", TeamPhrase( "Special Force" )) == "Hawk joined Special Force.", "join text: Special Force" );
	Check( JoinText( "Hawk", TeamPhrase( "Zombie" )) == "Hawk joined the Zombies.", "join text: Zombie" );
	Check( JoinText( "Hawk", TeamPhrase( "Human" )) == "Hawk joined the Humans.", "join text: Human" );
	Check( JoinText( "Hawk", "" ) == "Hawk joined." && JoinText( "Hawk", nullptr ) == "Hawk joined." && std::string( TeamPhrase( "" )) == "" && std::string( TeamPhrase( nullptr )) == "" && std::string( TeamPhrase( "Spectator" )) == "", "join text: no team (a mode without teams, an unknown or null team name) is \"joined.\"" );
	Check( std::string( TeamPhrase( "rebel" )) == "the Rebels" && std::string( TeamPhrase( "SPECIAL FORCE" )) == "Special Force", "join text: the team name letter case is ignored" );
	Check( LeaveText( "Hawk" ) == "Hawk left the game." && LeaveText( nullptr ) == " left the game.", "leave text" );
}

void TestAnnounceJoin()
{
	using namespace tf_chat_notes;
	Check( AnnounceJoin( { false, false, 0.0f } ), "announce join: a new human" );
	Check( !AnnounceJoin( { false, true, 50.0f } ), "announce join: a human carried through the level change is not announced again" );
	Check( !AnnounceJoin( { true, false, 4.0f } ) && !AnnounceJoin( { true, false, 10.0f } ), "announce join: a bot the quota adds within 10 s of the level start (the re-population) is not a join" );
	Check( AnnounceJoin( { true, false, 10.5f } ) && AnnounceJoin( { true, false, 60.0f } ), "announce join: a bot added later is a join" );
	Check( AnnounceJoin( { false, false, 2.0f } ), "announce join: a human within 10 s of the level start still joins (only bots are re-populated)" );
}

void TestAnnounceLeave()
{
	using namespace tf_chat_notes;
	Check( AnnounceLeave( { false, false } ) && AnnounceLeave( { false, true } ), "announce leave: a human always" );
	Check( AnnounceLeave( { true, true } ), "announce leave: a bot the manager removed (quota, tf_bot_kick)" );
	Check( !AnnounceLeave( { true, false } ), "announce leave: a bot the engine dropped at a level change is not announced" );
}

void TestJoinTiming()
{
	using namespace tf_chat_notes;
	Check( JoinDue( true, true, 0.0f ), "join timing: a team now is due" );
	Check( JoinDue( false, false, 0.0f ), "join timing: a mode without teams is due at once" );
	Check( !JoinDue( false, true, 0.0f ) && !JoinDue( false, true, 2.9f ), "join timing: no team yet, waiting 2.9 s is not due" );
	Check( JoinDue( false, true, 3.0f ) && JoinDue( false, true, 9.0f ), "join timing: 3.0 s without a team is due (then \"joined.\")" );
}

// P15db.1 (V19, R7): the teammates' note names the variants in brackets; the self note and the enemies' nothing are unchanged
void TestNotesWithVariant()
{
	using namespace tf_chat_notes;
	using namespace tf_loadout_choice;
	Loadout l = {};
	l.slot[(int)Slot::Primary] = FindByClassname( "weapon_m4a1" );
	l.slot[(int)Slot::Secondary] = FindByClassname( "weapon_tmp" );
	l.slot[(int)Slot::Melee] = FindByClassname( "weapon_knife" );
	LoadoutFacts f = { ApplyOutcome::Applied, 1, true, true, "Hawk", &l };
	f.variant[0] = "Long range";
	LoadoutNoteTexts t = LoadoutNotes( f );
	Check( t.mates == "Hawk changed loadout: M4A1 (Long range), TMP" && t.self == "You now use Loadout 1: M4A1, TMP, Knife", "variant notes: the mates see the name in brackets, the self text is unchanged" );
	f.variant[1] = "Fast";
	Check( LoadoutNotes( f ).mates == "Hawk changed loadout: M4A1 (Long range), TMP (Fast)", "variant notes: both guns named" );
	f.variant[0] = ""; f.variant[1] = nullptr;
	Check( LoadoutNotes( f ).mates == "Hawk changed loadout: M4A1, TMP", "variant notes: Default (empty or null) shows the gun name alone" );
	Loadout bare = {};
	bare.slot[(int)Slot::Melee] = FindByClassname( "weapon_knife" );
	f.given = &bare; f.variant[0] = "Long range"; f.variant[1] = "Fast";
	Check( LoadoutNotes( f ).mates == "Hawk changed loadout: melee only", "variant notes: a named slot whose gun the rules removed shows nothing" );
	f.given = &l; f.modeHasTeams = false;
	Check( LoadoutNotes( f ).mates.empty() && !LoadoutNotes( f ).self.empty(), "variant notes: a mode without teams tells no mate" );
	Check( LoadoutList( l, true, nullptr ) == "M4A1, TMP", "variant notes: no names given, the plain list" );
}

void TestLoadoutNotes()
{
	using namespace tf_chat_notes;
	using namespace tf_loadout_choice;
	Loadout l = {};
	l.slot[(int)Slot::Primary] = FindByClassname( "weapon_ak47" );
	l.slot[(int)Slot::Secondary] = FindByClassname( "weapon_glock18" );
	l.slot[(int)Slot::Explosive] = FindByClassname( "weapon_m61" );
	l.count[(int)Slot::Explosive] = 2;
	l.slot[(int)Slot::Melee] = FindByClassname( "weapon_knife" );
	LoadoutFacts f = { ApplyOutcome::Applied, 2, true, true, "Hawk", &l };
	LoadoutNoteTexts t = LoadoutNotes( f );
	Check( t.self == "You now use Loadout 2: AK-47, Glock 18, 2 x M61, Knife" && t.mates == "Hawk changed loadout: AK-47, Glock 18", "loadout notes: applied with teams, both texts" );
	f.modeHasTeams = false;
	t = LoadoutNotes( f );
	Check( !t.self.empty() && t.mates.empty(), "loadout notes: Free For All and classic, the self note only" );
	f.modeHasTeams = true; f.onTeam = false;
	Check( LoadoutNotes( f ).mates.empty(), "loadout notes: a player with no team tells no teammates" );
	f.onTeam = true; f.outcome = ApplyOutcome::Same;
	t = LoadoutNotes( f );
	Check( t.self.empty() && t.mates.empty(), "loadout notes: the loadout already in use makes no note" );
	f.outcome = ApplyOutcome::Ignored;
	t = LoadoutNotes( f );
	Check( t.self.empty() && t.mates.empty(), "loadout notes: a double confirm (ignored by the 0.5 s cooldown) makes no note" );
	f.outcome = ApplyOutcome::Refused;
	t = LoadoutNotes( f );
	Check( t.self == "Loadout 2 will be used at your next spawn" && t.mates.empty(), "loadout notes: refused (far from the spawn, or dead): only him, kept for the next spawn" );
	f.outcome = ApplyOutcome::Applied; f.number = 0;
	t = LoadoutNotes( f );
	Check( t.self.find( "You now use your loadout: AK-47" ) == 0, "loadout notes: an unknown number says \"your loadout\"" );
	f.outcome = ApplyOutcome::Refused;
	Check( LoadoutNotes( f ).self == "Your loadout will be used at your next spawn", "loadout notes: refused with an unknown number" );
	f.number = 4;
	Check( LoadoutNotes( f ).self == "Your loadout will be used at your next spawn", "loadout notes: a number above 3 is unknown too" );
	Loadout melee = {};
	melee.slot[(int)Slot::Melee] = FindByClassname( "weapon_knife" );
	f.outcome = ApplyOutcome::Applied; f.number = 1; f.given = &melee;
	t = LoadoutNotes( f );
	Check( t.self == "You now use Loadout 1: Knife" && t.mates == "Hawk changed loadout: melee only", "loadout notes: no primary and secondary -> \"melee only\" for the mates" );
	Loadout one = {};
	one.slot[(int)Slot::Flash] = FindByClassname( "weapon_flashbang" );
	one.count[(int)Slot::Flash] = 1;
	one.slot[(int)Slot::Melee] = FindByClassname( "weapon_knife" );
	Check( LoadoutList( one, false ) == "Flashbang, Knife", "loadout list: one grenade is written without \"1 x\"" );
	Check( LoadoutList( l, true ) == "AK-47, Glock 18" && LoadoutList( one, true ) == "melee only", "loadout list: primary and secondary only" );
	f.given = nullptr;
	t = LoadoutNotes( f );
	Check( t.self == "You now use Loadout 1: " && t.mates.empty(), "loadout notes: no loadout given -> an empty list, no mates note" );
	// an over-long list is cut at 150
	Loadout big = l;
	big.slot[(int)Slot::Primary] = FindByClassname( "weapon_ak47" );
	std::string text = LoadoutList( big, false );
	Check( (int)text.size() <= kMaxNoteText, "loadout list: never longer than a note" );
}

void TestChatSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestSanitize();
	TestAcceptChar();
	TestTeamChannelAllowed();
	TestReceives();
	TestFloodGate();
	TestWireRoundTrip();
	TestFloatingLines();
	TestNameColour();
	TestMigrateKeys();
	TestBotChatId();
	TestStateBridge();
	TestHistoryRing();
	TestFilter();
	TestHistoryBridge();
	TestScrollView();
	TestWrapRows();
	TestMuteSet();
	TestParseCommand();
	TestResolve();
	TestHiddenByMute();
	TestRosterBridge();
	TestRosterWire();
	TestJoinLeaveText();
	TestAnnounceJoin();
	TestAnnounceLeave();
	TestJoinTiming();
	TestLoadoutNotes();
	TestNotesWithVariant();
	gEngfuncs.Con_Printf( "TFCHATTEST tf_chat_selftest: passed=%d failed=%d\n", g_passed, g_failed );
}
}

void TF_Chat_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_chat_selftest", TestChatSelfTest_f );
}

#endif // TF_DEV_TESTS
