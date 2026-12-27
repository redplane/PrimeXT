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
	gEngfuncs.Con_Printf( "TFCHATTEST tf_chat_selftest: passed=%d failed=%d\n", g_passed, g_failed );
}
}

void TF_Chat_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_chat_selftest", TestChatSelfTest_f );
}

#endif // TF_DEV_TESTS
