/*
tf_player_marks.h - Tactical Force P15cg.1: the player marks under the top-centre team score display and the DEAD tag of the Tab scoreboard
Pure rules (no engine calls), compiled into the client and the server DLL: who is listed (every connected human or bot on a team), the TFMarks wire format,
the stable place of every player in his team's row (join order, the gap closes when a player leaves), the split per team, and the scoreboard tags.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_game_mode.h"

namespace tf_player_marks
{
constexpr int kMaxSubjects = 32;
constexpr int kPerRow = 8;	// marks per row (human 2026-12-23, Q3)
constexpr unsigned char kTeamMask = 0x03, kAliveBit = 0x04;

struct Entry { unsigned char index; unsigned char team; bool alive; };	// team = tf_teams::Team as 1 (Rebel) / 2 (Special Force)
struct List { int n; Entry e[kMaxSubjects]; };	// in place order

bool Applies( tf_game_mode::Mode mode, bool multiplayer );	// multiplayer and a mode with teams (free-for-all, classic and single-player: false)
bool SubjectOf( int team, bool connected );	// connected and on team 1 or 2
bool AliveOf( bool isAlive, bool spectating, int iuser1 );	// alive and not an observer
bool Same( const List &a, const List &b );	// entry by entry, order-sensitive
int Encode( const List &l, unsigned char *out, int outSize );	// byte n, then n x ( index, flags ); 0 when outSize < 1; n is clamped to what fits
bool Decode( const unsigned char *in, int size, List &out );	// false and out.n = 0 on a short or bad body (n > 32, team not 1 / 2, index 0 or > 32, an index twice)

// the stable places, kept by the server (D5)
struct Places
{
	unsigned char team[kMaxSubjects + 1];	// 0 = not on a team / not connected
	unsigned int seq[kMaxSubjects + 1];
	unsigned int next;
};
void ResetPlaces( Places &p );	// map start
void UpdatePlace( Places &p, int index, int team, bool connected );	// a team 1 / 2 other than the stored one: seq = next++ (outermost); not connected or team not 1 / 2: cleared; the same team: unchanged
int PlaceOrder( const Places &p, int team, unsigned char *outIndexes, int max );	// that team's indexes, seq ascending (place 0 first); the count

struct Side { int n, alive; Entry e[kMaxSubjects]; };	// one team in received (place) order
void Split( const List &l, Side &sf, Side &rebel );
int Rows( int count );	// ceil( count / kPerRow ), 0 for 0
bool Shown( int scorePanel );	// the score display is the team frames (tf_score_panel::Panel::Teams)

// the Tab scoreboard tags
enum class Tag : unsigned char { Dead = 0, Vip };
bool ShowsDeadTag( const List &l, int index );	// listed with the alive flag clear
int RowTags( bool vip, bool dead, Tag out[2] );	// nearest the frags first; the count
}
