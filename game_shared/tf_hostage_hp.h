/*
tf_hostage_hp.h - Tactical Force P15cu.1 (H115 to H118): the pure rules of the hostage health bar above the head of a hostage a player leads
Compiled into both the client and the server DLL. No engine calls, so the client self-test (tf_hostage_selftest) checks every branch.
The server decides WHO gets a bar (LedTeamOf, Shows) and sends the list (TFHostHP: entity index, health percent; nothing else, never the characteristic);
the client draws a bar only on a hostage entity it already has in the packet (the name-tag draw rules).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_hostage_hp
{
enum class LedTeam : unsigned char { None = 0, Rebels = 1, SpecialForce = 2 };	// the values of tf_teams::Team for the two teams
constexpr int kMaxHostages = 32;	// = tf_hostage_server::kMaxRecords
constexpr unsigned char kBarRgb[3] = { 255, 235, 115 };	// the pale yellow of the hostage minimap marker
constexpr float kAnchorAboveU = 6.0f, kHeadBelowTopU = 6.0f;	// anchor = feet + top + 6; visibility point = feet + top - 6
constexpr float kStandTopU = 62.0f, kDuckTopU = 36.0f;	// the hull tops, used when the entity state carries no maxs

// H115 / D1.1: control (tf_hostage_control::Control as int) + following -> the team that leads it; None for every not-led state, an out-of-range control or !following
LedTeam LedTeamOf( int control, bool following );
// H116 / D1.2: does this receiver get a hostage led by `led`? viewer = tf_name_tags::Viewer as int (None 0, Teammates 1, Everyone 2), viewerTeam = tf_teams::Team as int
bool Shows( int viewer, int viewerTeam, LedTeam led );

struct Entry { unsigned short ent; unsigned char health; };	// entity index (1..2047), health % 1..100
struct List { int n; Entry e[kMaxHostages]; };
// tf_name_tags::Change as int: Set (2) when the set of entity indexes differs (order-insensitive), else Values (1) when a health differs, else None (0)
int Compare( const List &sent, const List &now );
int Encode( const List &l, unsigned char *out, int outSize );	// byte n, n x ( u16 little-endian ent, u8 health ); the bytes written; 0 when outSize < 1; n clamped to what fits
bool Decode( const unsigned char *in, int size, List &out );	// false and out.n = 0 on: size < 1, n > kMaxHostages, size != 1 + 3n, health 0 or > 100, ent 0
// D1.5: the anchor / head heights above the feet for an entity top (maxs.z); top <= 0 or NaN -> ducked ? kDuckTopU : kStandTopU
float AnchorHeight( float top, bool ducked );
float HeadHeight( float top, bool ducked );
// the bar: 64 x 5 px (tf_name_tags::kBarWidthPx, kHealthBarPx) with a 1 px outline, its bottom 4 px above the projected anchor, centred on it; onScreen = the whole bar with its outline is inside the screen
struct BarBox { int x, y, w, h; bool onScreen; };
BarBox PlaceBar( float anchorX, float anchorY, int screenW, int screenH );
}
