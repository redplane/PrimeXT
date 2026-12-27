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
	gEngfuncs.Con_Printf( "TFCHATTEST tf_chat_selftest: passed=%d failed=%d\n", g_passed, g_failed );
}
}

void TF_Chat_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_chat_selftest", TestChatSelfTest_f );
}

#endif // TF_DEV_TESTS
