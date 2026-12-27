/*
tf_nav_selftest.cpp - tf_nav_selftest console command (Tactical Force P14b)
Compiled only when TF_DEV_TESTS is defined (never in real builds). Exercises the pure navigation module in game_shared/nav
(parser, ability rules, A*, coverage, nearest search, path follower, blacklist) on synthetic data, and on maps/de_dust2_cz.pwf when present.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "filesystem_utils.h"
#include "nav/tf_nav_pwf.h"
#include "nav/tf_nav_search.h"
#include "nav/tf_nav_follow.h"
#include "nav/tf_nav_blockers.h"
#include "nav/tf_nav_noprogress.h"
#include "nav/tf_nav_takeoff.h"
#include <string.h>
#include <math.h>
#include <vector>

using namespace tf_nav;

extern void TF_Climb_SelfTest( int &passed, int &failed );

namespace
{
int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

bool Near( float a, float b, float eps = 0.01f ) { return fabsf( a - b ) <= eps; }

// ---- synthetic graph helpers ----
int AddN( Graph &g, float x, float y, float z, uint32_t flags = 0, float radius = 0.0f )
{
	Node n = {};
	n.origin = MakeVec3( x, y, z );
	n.floor = n.origin;
	n.flags = flags;
	n.radius = radius;
	return g.AddNode( n );
}

void Lnk( Graph &g, int a, int b, uint16_t flags = 0, float dist = 0.0f )
{
	Link l = {};
	l.to = (int16_t)b;
	l.flags = flags;
	l.distance = dist;
	g.AddLink( a, l );
}

void Bi( Graph &g, int a, int b, uint16_t flags = 0, float dist = 0.0f )
{
	Lnk( g, a, b, flags, dist );
	Lnk( g, b, a, flags, dist );
}

// ---- .pwf buffer builder ----
void PutU32( std::vector<uint8_t> &b, size_t off, uint32_t v ) { for( int i = 0; i < 4; i++ ) b[off + i] = (uint8_t)( v >> ( 8 * i )); }
void PutF( std::vector<uint8_t> &b, size_t off, float f ) { uint32_t u; memcpy( &u, &f, 4 ); PutU32( b, off, u ); }
void PutI16( std::vector<uint8_t> &b, size_t off, int v ) { b[off] = (uint8_t)( v & 255 ); b[off + 1] = (uint8_t)(( v >> 8 ) & 255 ); }

std::vector<uint8_t> MakePwf( int count, const char *map = "testmap", int version = 7 )
{
	std::vector<uint8_t> b( (size_t)tf_nav_pwf::kHeaderSize + (size_t)count * tf_nav_pwf::kRecordSize, 0 );
	memcpy( &b[0], "PODWAY!", 7 );
	PutU32( b, 8, (uint32_t)version );
	PutU32( b, 12, (uint32_t)count );
	strncpy( (char *)&b[16], map, 31 );
	strncpy( (char *)&b[48], "selftest author", 31 );
	for( int i = 0; i < count; i++ )
	{
		const size_t r = (size_t)tf_nav_pwf::kHeaderSize + (size_t)i * tf_nav_pwf::kRecordSize;
		PutU32( b, r + 0, (uint32_t)i );
		PutF( b, r + 8, (float)( i * 100 ));
		for( int s = 0; s < 8; s++ )
			PutI16( b, r + 40 + s * 2, -1 );
	}
	return b;
}

void PwfLink( std::vector<uint8_t> &b, int node, int slot, int to, int flags = 0, int dist = 0, float vx = 0, float vy = 0, float vz = 0 )
{
	const size_t r = (size_t)tf_nav_pwf::kHeaderSize + (size_t)node * tf_nav_pwf::kRecordSize;
	PutI16( b, r + 40 + slot * 2, to );
	PutI16( b, r + 56 + slot * 2, flags );
	PutF( b, r + 72 + slot * 12, vx ); PutF( b, r + 76 + slot * 12, vy ); PutF( b, r + 80 + slot * 12, vz );
	PutU32( b, r + 168 + slot * 4, (uint32_t)dist );
}

tf_nav_pwf::LoadError Parse( const std::vector<uint8_t> &b, const char *map, Graph &g, tf_nav_pwf::Header *h = nullptr )
{
	return tf_nav_pwf::Parse( b.data(), b.size(), map, g, h );
}

void TestPwfParse( void )
{
	std::vector<uint8_t> b = MakePwf( 3 );
	const size_t r1 = (size_t)tf_nav_pwf::kHeaderSize + tf_nav_pwf::kRecordSize;
	PutU32( b, r1 + 4, kNodeCrouch | kNodeCamp );
	PutF( b, r1 + 20, 48.0f );
	PwfLink( b, 0, 0, 1, 0, 100 );
	PwfLink( b, 1, 0, 0, 0, 100 );
	PwfLink( b, 1, 1, 2, kLinkJump, 77, 10.0f, 20.0f, 30.0f );
	Graph g;
	tf_nav_pwf::Header h = {};
	Check( Parse( b, "testmap", g, &h ) == tf_nav_pwf::LoadError::None, "P14b Parse: a valid 3-node file loads" );
	Check( g.Count() == 3 && h.count == 3 && h.version == 7, "P14b Parse: counts and version come from the header" );
	Check( !strcmp( h.mapName, "testmap" ) && !strcmp( h.author, "selftest author" ), "P14b Parse: map name and author are read" );
	Check( g.At( 1 ).flags == ( kNodeCrouch | kNodeCamp ) && Near( g.At( 1 ).radius, 48.0f ) && Near( g.At( 1 ).origin.x, 100.0f ), "P14b Parse: flags, radius and origin round-trip" );
	Check( g.At( 1 ).linkCount == 2 && g.At( 1 ).links[1].to == 2 && ( g.At( 1 ).links[1].flags & kLinkJump ), "P14b Parse: links and link flags round-trip (-1 slots are skipped)" );
	Check( Near( g.At( 1 ).links[1].jumpVelocity.x, 10.0f ) && Near( g.At( 1 ).links[1].jumpVelocity.y, 20.0f ) && Near( g.At( 1 ).links[1].jumpVelocity.z, 30.0f ), "P14b Parse: the jump velocity round-trips" );
	Check( Near( g.At( 1 ).links[1].distance, 77.0f ) && Near( g.At( 0 ).links[0].distance, 100.0f ), "P14b Parse: link distances round-trip" );
	Check( Near( g.At( 0 ).floor.z, -kStandOffset ) && Near( g.At( 1 ).floor.z, -kCrouchOffset ), "P14b Parse: default floor is origin - 36 standing, - 18 crouched" );

	Check( tf_nav_pwf::Parse( b.data(), 79, "testmap", g ) == tf_nav_pwf::LoadError::TooShort && g.Count() == 0, "P14b Parse: size < 80 is TooShort and leaves the graph empty" );
	Check( tf_nav_pwf::Parse( nullptr, 500, "testmap", g ) == tf_nav_pwf::LoadError::TooShort, "P14b Parse: a null buffer is TooShort" );
	std::vector<uint8_t> bad = b;
	bad[0] = 'X';
	Check( Parse( bad, "testmap", g ) == tf_nav_pwf::LoadError::BadMagic, "P14b Parse: a wrong magic is BadMagic" );
	Check( Parse( MakePwf( 3, "testmap", 6 ), "testmap", g ) == tf_nav_pwf::LoadError::BadVersion, "P14b Parse: version 6 is BadVersion" );
	Check( Parse( MakePwf( 3, "testmap", 8 ), "testmap", g ) == tf_nav_pwf::LoadError::BadVersion, "P14b Parse: version 8 is BadVersion" );
	bad = b;
	PutU32( bad, 12, 0 );
	Check( Parse( bad, "testmap", g ) == tf_nav_pwf::LoadError::BadCount, "P14b Parse: count 0 is BadCount" );
	PutU32( bad, 12, 1025 );
	Check( Parse( bad, "testmap", g ) == tf_nav_pwf::LoadError::BadCount, "P14b Parse: count 1025 is BadCount" );
	bad = b;
	bad.push_back( 0 );
	Check( Parse( bad, "testmap", g ) == tf_nav_pwf::LoadError::SizeMismatch, "P14b Parse: a size that is not 80 + n x 204 is SizeMismatch" );
	Check( Parse( b, "othermap", g ) == tf_nav_pwf::LoadError::MapNameMismatch && g.Count() == 0, "P14b Parse: a different map name is MapNameMismatch" );
	Check( Parse( b, "TESTMAP", g ) == tf_nav_pwf::LoadError::None, "P14b Parse: the map name is compared ignoring case" );
	Check( Parse( b, nullptr, g ) == tf_nav_pwf::LoadError::None, "P14b Parse: a null expected map skips the name check" );

	b = MakePwf( 3 );
	PwfLink( b, 0, 0, 0 );		// self link
	PwfLink( b, 0, 1, 7 );		// out of range
	PwfLink( b, 0, 2, 1 );
	PwfLink( b, 0, 3, 1 );		// duplicate
	PutU32( b, (size_t)tf_nav_pwf::kHeaderSize + 2 * tf_nav_pwf::kRecordSize, 9 );	// pathNumber of node 2
	Parse( b, "testmap", g );
	const LoadReport rep = g.Report();
	Check( g.At( 0 ).linkCount == 1 && rep.ignoredLinks == 3, "P14b Parse: self, out-of-range and duplicate links are ignored and counted" );
	Check( rep.badPathNumber == 1 && rep.nodes == 3 && rep.links == 1, "P14b Parse: a pathNumber mismatch is counted" );
	Check( !strcmp( tf_nav_pwf::LoadErrorName( tf_nav_pwf::LoadError::None ), "None" ) && !strcmp( tf_nav_pwf::LoadErrorName( tf_nav_pwf::LoadError::TooShort ), "TooShort" )
		&& !strcmp( tf_nav_pwf::LoadErrorName( tf_nav_pwf::LoadError::BadMagic ), "BadMagic" ) && !strcmp( tf_nav_pwf::LoadErrorName( tf_nav_pwf::LoadError::BadVersion ), "BadVersion" )
		&& !strcmp( tf_nav_pwf::LoadErrorName( tf_nav_pwf::LoadError::BadCount ), "BadCount" ) && !strcmp( tf_nav_pwf::LoadErrorName( tf_nav_pwf::LoadError::SizeMismatch ), "SizeMismatch" )
		&& !strcmp( tf_nav_pwf::LoadErrorName( tf_nav_pwf::LoadError::MapNameMismatch ), "MapNameMismatch" ), "P14b LoadErrorName: every value has its name" );
}

void TestAbilityRules( void )
{
	Graph g;
	const int plain = AddN( g, 0, 0, 0 );
	const int crouch = AddN( g, 50, 0, 0, kNodeCrouch );
	const int ladder = AddN( g, 100, 0, 0, kNodeLadder );
	const int lift = AddN( g, 150, 0, 0, kNodeLift );
	const int water = AddN( g, 200, 0, 0 );
	g.Mutable( water ).derived |= kDerivedInWater;
	Lnk( g, plain, crouch );
	Lnk( g, plain, ladder, kLinkJump );
	Lnk( g, plain, lift, kLinkDouble );
	Lnk( g, plain, water, 0 );
	g.Mutable( plain ).links[3].derived |= kLinkDerivedDrop;
	const AbilityMask foot = kAbilityFootOnly;
	Check( g.NodeAllowed( plain, foot ) && g.NodeAllowed( plain, kAbilityWalk ) && g.NodeAllowed( plain, kAbilityRun ), "P14b NodeAllowed: a plain node needs walk or run" );
	Check( !g.NodeAllowed( plain, 0 ) && !g.NodeAllowed( plain, kAbilityJump | kAbilitySwim ), "P14b NodeAllowed: an agent that cannot move gets nothing" );
	Check( !g.NodeAllowed( -1, foot ) && !g.NodeAllowed( 99, foot ), "P14b NodeAllowed: an invalid index is refused" );
	Check( !g.NodeAllowed( crouch, foot ) && g.NodeAllowed( crouch, foot | kAbilityCrouchMove ), "P14b NodeAllowed: a crouch node needs crouch-move" );
	Check( !g.NodeAllowed( ladder, foot ) && g.NodeAllowed( ladder, foot | kAbilityLadder ), "P14b NodeAllowed: a ladder node needs ladder" );
	Check( !g.NodeAllowed( lift, kAbilityPlayerLike ), "P14b NodeAllowed: a lift node is never allowed" );
	Check( !g.NodeAllowed( water, foot ) && g.NodeAllowed( water, foot | kAbilitySwim ), "P14b NodeAllowed: a node in water needs swim" );
	Check( g.LinkAllowed( plain, 0, foot | kAbilityCrouchMove ) && !g.LinkAllowed( plain, 0, foot ), "P14b LinkAllowed: a link into a crouch node follows the node rule" );
	Check( !g.LinkAllowed( plain, 1, foot | kAbilityLadder ) && g.LinkAllowed( plain, 1, foot | kAbilityLadder | kAbilityJump ), "P14b LinkAllowed: a jump link needs jump" );
	Check( !g.LinkAllowed( plain, 2, kAbilityPlayerLike ), "P14b LinkAllowed: a link into a lift is never allowed (even with every ability)" );
	Check( !g.LinkAllowed( plain, 3, foot | kAbilitySwim ) && g.LinkAllowed( plain, 3, foot | kAbilitySwim | kAbilityDrop ), "P14b LinkAllowed: a drop link needs drop" );
	Check( !g.LinkAllowed( plain, 9, foot ) && !g.LinkAllowed( plain, -1, foot ) && !g.LinkAllowed( lift, 0, foot ), "P14b LinkAllowed: a bad slot or a disallowed source is refused" );
	Link dbl = {};
	dbl.to = (int16_t)plain;
	dbl.flags = kLinkDouble;
	g.AddLink( crouch, dbl );
	Check( !g.LinkAllowed( crouch, 0, foot | kAbilityCrouchMove ) && g.LinkAllowed( crouch, 0, foot | kAbilityCrouchMove | kAbilityJump ), "P14b LinkAllowed: a double-jump link needs jump" );

	char buf[64];
	Check( !strcmp( AbilityName( kAbilityWalk ), "walk" ) && !strcmp( AbilityName( kAbilityRun ), "run" ) && !strcmp( AbilityName( kAbilityCrouchMove ), "crouch" )
		&& !strcmp( AbilityName( kAbilityJump ), "jump" ) && !strcmp( AbilityName( kAbilitySwim ), "swim" ) && !strcmp( AbilityName( kAbilityLadder ), "ladder" )
		&& !strcmp( AbilityName( kAbilityDrop ), "drop" ) && !strcmp( AbilityName( (Ability)( 1u << 20 )), "" ), "P14b AbilityName: every ability has its name, others are empty" );
	FormatAbilities( foot, buf, sizeof( buf ));
	Check( !strcmp( buf, "walk|run" ), "P14b FormatAbilities: walk|run" );
	FormatAbilities( kAbilityPlayerLike, buf, sizeof( buf ));
	Check( !strcmp( buf, "walk|run|crouch|jump|swim|ladder|drop" ), "P14b FormatAbilities: every ability in order" );
	FormatAbilities( 0, buf, sizeof( buf ));
	Check( !strcmp( buf, "none" ), "P14b FormatAbilities: an empty mask prints none" );
	char small[6];
	const int len = FormatAbilities( foot, small, sizeof( small ));
	Check( len < (int)sizeof( small ) && small[len] == 0 && FormatAbilities( foot, nullptr, 0 ) == 0, "P14b FormatAbilities: a small buffer is terminated, a null one is safe" );
	Check( StyleFor( g, plain, 0, foot | kAbilityCrouchMove ) == MoveStyle::Crouch && StyleFor( g, plain, 1, kAbilityPlayerLike ) == MoveStyle::Jump && StyleFor( g, plain, 3, kAbilityPlayerLike ) == MoveStyle::Drop,
		"P14b StyleFor: crouch, jump and drop links" );
	Check( StyleFor( g, plain, 3, foot ) == MoveStyle::Drop && StyleFor( g, plain, 9, foot ) == MoveStyle::Run && StyleFor( g, -1, 0, kAbilityWalk ) == MoveStyle::Walk, "P14b StyleFor: bad slot or node falls back to Run, or Walk without run" );
}

void TestCrouchJumpStyle( void )
{
	// bot-stuck-crouch-jump: a waypoint jump link whose ledge is above a standing jump is crouch-jumped
	Check( !LinkNeedsCrouchJump( 0.0f ) && !LinkNeedsCrouchJump( 32.0f ) && !LinkNeedsCrouchJump( 41.0f ) && !LinkNeedsCrouchJump( -80.0f ), "crouchjump rule: up to 41 u (and any drop) is a plain jump" );
	Check( LinkNeedsCrouchJump( 41.5f ) && LinkNeedsCrouchJump( 44.0f ) && LinkNeedsCrouchJump( 51.0f ) && LinkNeedsCrouchJump( 62.0f ), "crouchjump rule: above 41 u needs the duck in the air" );
	Graph g;
	const int a = AddN( g, 0, 0, 0 ), lo = AddN( g, 60, 0, 32 ), hi = AddN( g, 120, 0, 49 ), top = AddN( g, 180, 0, 44 ), down = AddN( g, 240, 0, -60 );
	Lnk( g, a, lo, kLinkJump );
	Lnk( g, a, hi, kLinkJump );
	Lnk( g, a, top, kLinkJump );
	Lnk( g, a, down, kLinkJump );
	Check( StyleFor( g, a, 0, kAbilityPlayerLike ) == MoveStyle::Jump, "crouchjump style: a 32 u jump link stays a jump" );
	Check( StyleFor( g, a, 1, kAbilityPlayerLike ) == MoveStyle::CrouchJump, "crouchjump style: a 49 u waypoint jump link is a crouch-jump (de_dust2_cz 367 -> 368)" );
	Check( StyleFor( g, a, 2, kAbilityPlayerLike ) == MoveStyle::CrouchJump, "crouchjump style: a 44 u waypoint jump link is a crouch-jump (de_dust2_cz 368 -> 360)" );
	Check( StyleFor( g, a, 3, kAbilityPlayerLike ) == MoveStyle::Jump, "crouchjump style: a jump down is a jump" );
	Check( g.LinkAllowed( a, 1, kAbilityFootOnly | kAbilityJump ) && !g.LinkAllowed( a, 1, kAbilityFootOnly ), "crouchjump style: the link needs only jump (a waypoint graph keeps its connectivity)" );
	Check( g.LinkAllowed( a, 1, kAbilityFootOnly | kAbilityJump | kAbilityCrouchMove ), "crouchjump style: a player-like agent can take it" );
}

Graph *Line( int n )
{
	Graph *g = new Graph();
	for( int i = 0; i < n; i++ )
		AddN( *g, (float)( i * 100 ), 0, 0 );
	for( int i = 0; i + 1 < n; i++ )
		Bi( *g, i, i + 1 );
	return g;
}

class BlockLink : public IEdgeFilter
{
public:
	int from, to;
	const Graph *g;
	bool Allowed( int f, int s ) const override { return !( f == from && g->At( f ).links[s].to == to ); }
};

void TestSearch( void )
{
	SearchScratch *sc = CreateScratch();
	Path *p = new Path();
	const AbilityMask foot = kAbilityFootOnly;
	Graph *line = Line( 5 );
	Check( FindPath( *line, 0, 4, foot, nullptr, *sc, *p ) == SearchResult::Found && p->count == 5 && p->nodes[0] == 0 && p->nodes[4] == 4 && Near( p->cost, 400.0f ), "P14b FindPath: a straight line is found with its length as cost" );
	Check( FindPath( *line, 2, 2, foot, nullptr, *sc, *p ) == SearchResult::Found && p->count == 1 && p->nodes[0] == 2 && p->cost == 0.0f, "P14b FindPath: start == goal gives a 1-node path" );
	Check( FindPath( *line, 4, 0, foot, nullptr, *sc, *p ) == SearchResult::Found && p->count == 5 && p->nodes[0] == 4, "P14b FindPath: the reverse direction works" );
	Check( FindPath( *line, 0, 4, 0, nullptr, *sc, *p ) == SearchResult::Disabled && p->count == 0, "P14b FindPath: an empty mask is Disabled" );
	Check( FindPath( *line, -1, 4, foot, nullptr, *sc, *p ) == SearchResult::BadStart && FindPath( *line, 9, 4, foot, nullptr, *sc, *p ) == SearchResult::BadStart, "P14b FindPath: an invalid start is BadStart" );
	Check( FindPath( *line, 0, -1, foot, nullptr, *sc, *p ) == SearchResult::BadGoal && FindPath( *line, 0, 9, foot, nullptr, *sc, *p ) == SearchResult::BadGoal, "P14b FindPath: an invalid goal is BadGoal" );
	BlockLink bl;
	bl.from = 2; bl.to = 3; bl.g = line;
	Check( FindPath( *line, 0, 4, foot, &bl, *sc, *p ) == SearchResult::NoPath, "P14b FindPath: the edge filter can cut the only route" );
	delete line;

	// two routes: short through a crouch node (10 + 10 = 20 x 3 = 60) against a long walk (45 + 45 = 90)
	Graph g;
	const int a = AddN( g, 0, 0, 0 ), mid = AddN( g, 10, 0, 0, kNodeCrouch ), b = AddN( g, 20, 0, 0 ), farN = AddN( g, 10, 40, 0 );
	Bi( g, a, mid, 0, 10 ); Bi( g, mid, b, 0, 10 );
	Bi( g, a, farN, 0, 45 ); Bi( g, farN, b, 0, 45 );
	Check( FindPath( g, a, b, foot | kAbilityCrouchMove, nullptr, *sc, *p ) == SearchResult::Found && p->count == 3 && p->nodes[1] == mid && Near( p->cost, 60.0f ), "P14b FindPath: the crouch route wins when still shorter after the x3 scale" );
	Check( FindPath( g, a, b, foot, nullptr, *sc, *p ) == SearchResult::Found && p->count == 3 && p->nodes[1] == farN && Near( p->cost, 90.0f ), "P14b FindPath: without crouch-move the crouch node is avoided" );
	Graph g2;
	const int a2 = AddN( g2, 0, 0, 0 ), m2 = AddN( g2, 30, 0, 0, kNodeCrouch ), b2 = AddN( g2, 60, 0, 0 ), f2 = AddN( g2, 30, 40, 0 );
	Bi( g2, a2, m2, 0, 30 ); Bi( g2, m2, b2, 0, 30 );
	Bi( g2, a2, f2, 0, 50 ); Bi( g2, f2, b2, 0, 50 );
	Check( FindPath( g2, a2, b2, foot | kAbilityCrouchMove, nullptr, *sc, *p ) == SearchResult::Found && p->nodes[1] == f2, "P14b FindPath: the x3 crouch cost makes a longer standing route win" );

	// jump gap, one-way link, shortest of two routes, distance 0 falls back to 3D distance
	Graph j;
	const int j0 = AddN( j, 0, 0, 0 ), j1 = AddN( j, 100, 0, 0 ), j2 = AddN( j, 200, 0, 0 );
	Bi( j, j0, j1 );
	Bi( j, j1, j2, kLinkJump );
	Check( FindPath( j, j0, j2, foot, nullptr, *sc, *p ) == SearchResult::NoPath, "P14b FindPath: an only-jump gap is NoPath for the foot-only set" );
	Check( FindPath( j, j0, j2, foot | kAbilityJump, nullptr, *sc, *p ) == SearchResult::Found && p->count == 3 && Near( p->cost, 200.0f ), "P14b FindPath: a jump link is used with jump (distance 0 falls back to the 3D distance)" );
	Graph o;
	const int o0 = AddN( o, 0, 0, 0 ), o1 = AddN( o, 100, 0, 0 );
	Lnk( o, o0, o1 );
	Check( FindPath( o, o0, o1, foot, nullptr, *sc, *p ) == SearchResult::Found && FindPath( o, o1, o0, foot, nullptr, *sc, *p ) == SearchResult::NoPath, "P14b FindPath: a one-way link is honoured" );
	const int o2 = AddN( o, 500, 0, 0 );
	Check( FindPath( o, o0, o2, foot, nullptr, *sc, *p ) == SearchResult::NoPath, "P14b FindPath: an unlinked node is NoPath" );
	Graph s;
	const int s0 = AddN( s, 0, 0, 0 ), s1 = AddN( s, 100, 0, 0, kNodeLift );
	Bi( s, s0, s1 );
	Check( FindPath( s, s0, s1, kAbilityPlayerLike, nullptr, *sc, *p ) == SearchResult::BadGoal, "P14b FindPath: a lift goal is BadGoal for every ability set" );

	// 32 x 32 grid: corner to corner = 62 steps of 10 u (manhattan, no diagonals)
	Graph grid;
	for( int y = 0; y < 32; y++ )
		for( int x = 0; x < 32; x++ )
			AddN( grid, (float)( x * 10 ), (float)( y * 10 ), 0 );
	for( int y = 0; y < 32; y++ )
		for( int x = 0; x < 32; x++ )
		{
			if( x + 1 < 32 ) Bi( grid, y * 32 + x, y * 32 + x + 1, 0, 10 );
			if( y + 1 < 32 ) Bi( grid, y * 32 + x, ( y + 1 ) * 32 + x, 0, 10 );
		}
	Check( grid.Count() == 1024, "P14b Graph: the 32 x 32 grid has 1 024 nodes" );		// P15cb.7: the graph limit is 4 096 now, the fullness check is TestNavLimits
	Check( FindPath( grid, 0, 1023, foot, nullptr, *sc, *p ) == SearchResult::Found && p->count == 63 && Near( p->cost, 620.0f ), "P14b FindPath: the 1 024-node grid corner to corner is 63 nodes, cost 620" );
	const float firstCost = p->cost;
	FindPath( j, j0, j1, foot, nullptr, *sc, *p );		// reuse the scratch for something else, then repeat
	FindPath( grid, 0, 1023, foot, nullptr, *sc, *p );
	Check( Near( p->cost, firstCost ) && p->count == 63, "P14b FindPath: a reused scratch gives the same result" );
	Check( !strcmp( SearchResultName( SearchResult::Found ), "Found" ) && !strcmp( SearchResultName( SearchResult::NoPath ), "NoPath" ) && !strcmp( SearchResultName( SearchResult::BadStart ), "BadStart" )
		&& !strcmp( SearchResultName( SearchResult::BadGoal ), "BadGoal" ) && !strcmp( SearchResultName( SearchResult::Disabled ), "Disabled" ) && !strcmp( SearchResultName( SearchResult::Busy ), "Busy" ), "P14b SearchResultName: every value has its name" );
	DestroyScratch( sc );
	delete p;
}

void TestCoverage( void )
{
	const AbilityMask foot = kAbilityFootOnly;
	Graph g;
	for( int i = 0; i < 5; i++ )
		AddN( g, (float)( i * 100 ), 0, 0 );
	Bi( g, 0, 1 );			// component A: 0 1
	Bi( g, 2, 3 );			// component B: 2 3
	Lnk( g, 1, 2 );			// one-way bridge A -> B (node 4 is isolated)
	Graph::Coverage c = g.Analyse( foot );
	Check( c.allowedNodes == 5 && c.components == 3 && c.largest == 2, "P14b Analyse: two components, a one-way bridge and an isolated node" );
	Bi( g, 1, 2 );
	c = g.Analyse( foot );
	Check( c.components == 2 && c.largest == 4, "P14b Analyse: a two-way bridge merges the components" );
	c = g.Analyse( 0 );
	Check( c.allowedNodes == 0 && c.components == 0 && c.largest == 0, "P14b Analyse: a mask that cannot move allows nothing" );
	Graph empty;
	c = empty.Analyse( foot );
	Check( c.allowedNodes == 0 && c.components == 0, "P14b Analyse: an empty graph is empty" );
	Graph cyc;						// a 3-cycle and a tail, to exercise the iterative stack
	for( int i = 0; i < 4; i++ )
		AddN( cyc, (float)( i * 100 ), 0, 0 );
	Lnk( cyc, 0, 1 ); Lnk( cyc, 1, 2 ); Lnk( cyc, 2, 0 ); Lnk( cyc, 2, 3 );
	c = cyc.Analyse( foot );
	Check( c.components == 2 && c.largest == 3, "P14b Analyse: a one-way cycle is one component, its tail another" );

	// PickRandomNode: nodes 0..3 form one component (a ring) at x = 0, 100, 200, 300; node 4 is outside
	Graph r;
	for( int i = 0; i < 5; i++ )
		AddN( r, (float)( i * 100 ), 0, 0 );
	Bi( r, 0, 1 ); Bi( r, 1, 2 ); Bi( r, 2, 3 );
	Check( PickRandomNode( r, 0, foot, 0.0f, 0.0f ) == 1 && PickRandomNode( r, 0, foot, 0.0f, 0.99999f ) == 3, "P14b PickRandomNode: roll 0 is the first candidate, just below 1 the last" );
	Check( PickRandomNode( r, 0, foot, 150.0f, 0.0f ) == 2 && PickRandomNode( r, 0, foot, 150.0f, 0.99999f ) == 3, "P14b PickRandomNode: nodes closer than minDist are not candidates" );
	Check( PickRandomNode( r, 0, foot, 150.0f, 0.5f ) == 3, "P14b PickRandomNode: the roll picks among the candidates in index order" );
	Check( PickRandomNode( r, 0, foot, 1000.0f, 0.5f ) == -1, "P14b PickRandomNode: no candidate gives -1" );
	bool outside = false;
	for( int k = 0; k < 20; k++ )
		if( PickRandomNode( r, 0, foot, 0.0f, k / 20.0f ) == 4 )
			outside = true;
	Check( !outside && PickRandomNode( r, 4, foot, 0.0f, 0.5f ) == -1, "P14b PickRandomNode: stays in the start's component (an isolated start has none)" );
	Check( PickRandomNode( r, 0, 0, 0.0f, 0.5f ) == -1 && PickRandomNode( r, 9, foot, 0.0f, 0.5f ) == -1, "P14b PickRandomNode: a disallowed or invalid start gives -1" );
	Check( PickRandomNode( r, 0, foot, 0.0f, -1.0f ) == 1 && PickRandomNode( r, 0, foot, 0.0f, 5.0f ) == 3, "P14b PickRandomNode: an out-of-range roll is clamped" );
}

void TestNearest( void )
{
	Graph g;
	AddN( g, 0, 0, 0 );							// 0
	AddN( g, 300, 0, 0 );						// 1
	AddN( g, 100, 0, 0 );						// 2
	AddN( g, 50, 0, 0, kNodeCrouch );			// 3: closest but crouch
	AddN( g, 900, 0, 0 );						// 4: too farN
	int out[8];
	const Vec3 p = MakeVec3( 40, 0, 0 );
	int n = g.NearestCandidates( p, kAbilityFootOnly, 512.0f, out, 8 );
	Check( n == 3 && out[0] == 0 && out[1] == 2 && out[2] == 1, "P14b NearestCandidates: sorted by distance, disallowed and farN nodes skipped" );
	n = g.NearestCandidates( p, kAbilityFootOnly | kAbilityCrouchMove, 512.0f, out, 8 );
	Check( n == 4 && out[0] == 3, "P14b NearestCandidates: a crouch node counts with crouch-move" );
	n = g.NearestCandidates( p, kAbilityFootOnly, 512.0f, out, 2 );
	Check( n == 2 && out[0] == 0 && out[1] == 2, "P14b NearestCandidates: maxOut keeps the nearest" );
	n = g.NearestCandidates( p, kAbilityFootOnly, 50.0f, out, 8 );
	Check( n == 1 && out[0] == 0, "P14b NearestCandidates: maxDist cuts the list" );
	Check( g.NearestCandidates( p, kAbilityFootOnly, 512.0f, nullptr, 8 ) == 0 && g.NearestCandidates( p, kAbilityFootOnly, 512.0f, out, 0 ) == 0, "P14b NearestCandidates: a null or empty output gives 0" );
	Graph empty;
	Check( empty.NearestCandidates( p, kAbilityFootOnly, 512.0f, out, 8 ) == 0, "P14b NearestCandidates: an empty graph gives 0" );
}

class FakeProbe : public IReachProbe
{
public:
	// the follower asks about a wayzone offset from a node floor (z 0 in these tests unless noted) and about a corner cut from the
	// agent's feet; tests that need to tell them apart put the agent's feet at z = 1
	bool offset = true, corner = true;
	mutable int calls = 0;
	void Set( bool v ) { offset = corner = v; }
	bool Direct( const Vec3 &from, const Vec3 & ) const override { calls++; return from.z > 0.5f ? corner : offset; }
};

AgentState At( float x, float y, float z, float t, bool ground = true ) { AgentState a = {}; a.feet = MakeVec3( x, y, z ); a.onGround = ground; a.now = t; return a; }

void TestAirborneStuck( void )
{
	// bot-stuck-crouch-jump: a bot that hops in place under a ledge never touched the progress clock; with airborneStuck it is stuck after the window
	const AbilityMask pl = kAbilityPlayerLike;
	SearchScratch *sc = CreateScratch();
	Path *p = new Path();
	Graph g;
	const int a = AddN( g, 0, 0, 0 ), b = AddN( g, 80, 0, 53 ), lad = AddN( g, 160, 0, 0, kNodeLadder ), sw = AddN( g, 240, 0, 0 ), dn = AddN( g, 320, 0, -90 );
	Lnk( g, a, b, kLinkJump );
	Lnk( g, b, lad );
	Lnk( g, a, sw );
	g.Mutable( sw ).derived |= kDerivedInWater;
	Lnk( g, a, dn );
	g.Mutable( a ).links[2].derived |= kLinkDerivedDrop;
	FakeProbe probe;
	probe.Set( false );
	FollowParams prm;
	prm.airborneStuck = true;
	FindPath( g, a, b, pl, nullptr, *sc, *p );
	PathFollower f;
	f.Start( g, *p, pl, MakeVec3( 80, 0, 53 ), 0.0f, 1 );
	f.Update( g, At( 0, 0, 0, 0 ), &probe, prm );		// the first node (the start) is reached
	Steer s = f.Update( g, At( 2, 0, 0, 0.1f ), &probe, prm );
	Check( s.status == Steer::Status::Moving && s.style == MoveStyle::CrouchJump, "airborne stuck: a 53 u waypoint jump link is walked as a crouch-jump" );
	s = f.Update( g, At( 2, 0, 30, 0.6f, false ), &probe, prm );
	Check( s.status == Steer::Status::Moving, "airborne stuck: hopping in place for 0.5 s is not yet stuck" );
	s = f.Update( g, At( 3, 0, 45, 1.2f, false ), &probe, prm );
	Check( s.status == Steer::Status::Stuck && s.blockedFrom == a && s.blockedTo == b, "airborne stuck: hopping in place for a whole window is stuck on the link" );
	// the same hop with the feet alternating between the floor (z 0) and the air: the height change must not reset the clock
	f.Start( g, *p, pl, MakeVec3( 80, 0, 53 ), 0.0f, 1 );
	f.Update( g, At( 0, 0, 0, 0 ), &probe, prm );
	f.Update( g, At( 2, 0, 0, 0.1f ), &probe, prm );
	f.Update( g, At( 2, 0, 22, 0.4f, false ), &probe, prm );
	f.Update( g, At( 2, 0, 0, 0.7f ), &probe, prm );
	s = f.Update( g, At( 2, 0, 22, 1.2f, false ), &probe, prm );
	Check( s.status == Steer::Status::Stuck, "airborne stuck: hops that land on the same floor again are stuck too (the height is not progress)" );
	// the old behaviour: airborne frames reset the clock, a hopper is never stuck
	FollowParams old;
	f.Start( g, *p, pl, MakeVec3( 80, 0, 53 ), 0.0f, 1 );
	f.Update( g, At( 0, 0, 0, 0 ), &probe, old );
	f.Update( g, At( 2, 0, 0, 0.1f ), &probe, old );
	f.Update( g, At( 2, 0, 30, 0.6f, false ), &probe, old );
	s = f.Update( g, At( 3, 0, 45, 1.2f, false ), &probe, old );
	Check( s.status == Steer::Status::Moving, "airborne stuck: off by default (NPCs and the old rule keep resetting the clock in the air)" );
	// a real jump moves across the floor: not stuck
	f.Start( g, *p, pl, MakeVec3( 80, 0, 53 ), 0.0f, 1 );
	f.Update( g, At( 0, 0, 0, 0 ), &probe, prm );
	f.Update( g, At( 2, 0, 0, 0.1f ), &probe, prm );
	f.Update( g, At( 20, 0, 30, 0.6f, false ), &probe, prm );
	s = f.Update( g, At( 45, 0, 45, 1.2f, false ), &probe, prm );
	Check( s.status == Steer::Status::Moving, "airborne stuck: a jump that covers 8 u or more across the floor is progress" );
	// a ladder, a swim and a drop are never airborne-stuck
	const int tos[3] = { lad, sw, dn };
	const int froms[3] = { b, a, a };
	for( int k = 0; k < 3; k++ )
	{
		FindPath( g, froms[k], tos[k], pl, nullptr, *sc, *p );
		f.Start( g, *p, pl, g.At( tos[k] ).floor, 0.0f, 1 );
		f.Update( g, At( g.At( froms[k] ).floor.x, 0, g.At( froms[k] ).floor.z, 0 ), &probe, prm );
		f.Update( g, At( g.At( froms[k] ).floor.x + 1, 0, g.At( froms[k] ).floor.z, 0.1f ), &probe, prm );
		f.Update( g, At( g.At( froms[k] ).floor.x + 1, 0, g.At( froms[k] ).floor.z + 20, 0.6f, false ), &probe, prm );
		s = f.Update( g, At( g.At( froms[k] ).floor.x + 1, 0, g.At( froms[k] ).floor.z + 40, 1.5f, false ), &probe, prm );
		Check( s.status == Steer::Status::Moving, "airborne stuck: a ladder, a swim and a drop link are never stuck in the air" );
	}
	delete p;
	DestroyScratch( sc );
}

void TestFollower( void )
{
	const AbilityMask foot = kAbilityFootOnly;
	SearchScratch *sc = CreateScratch();
	Path *p = new Path();
	Graph *g = Line( 4 );		// nodes at x = 0, 100, 200, 300
	FindPath( *g, 0, 3, foot, nullptr, *sc, *p );
	FakeProbe probe;
	probe.Set( false );
	PathFollower f;
	Check( !f.Active() && f.Update( *g, At( 0, 0, 0, 0 ), &probe ).status == Steer::Status::Idle, "P14b Follower: Idle before Start" );
	f.Start( *g, *p, foot, MakeVec3( 300, 0, 0 ), 0.0f, 1 );
	Steer s = f.Update( *g, At( 500, 500, 0, 0 ), &probe );
	Check( f.Active() && s.status == Steer::Status::Moving && s.node == 0 && Near( s.target.x, 0.0f ) && s.style == MoveStyle::Run, "P14b Follower: heads for the first node at Run" );
	Check( f.GoalNode() == 3, "P14b Follower: GoalNode is the last node" );

	// reach rule: 2D distance <= max(radius*0.5, 24) and height difference <= 40
	f.Start( *g, *p, foot, MakeVec3( 300, 0, 0 ), 0.0f, 1 );
	s = f.Update( *g, At( 25, 0, 0, 0 ), &probe );
	Check( s.node == 0, "P14b Follower: 25 u away is not reached (reach 24)" );
	s = f.Update( *g, At( 24, 0, 0, 0.1f ), &probe );
	Check( s.node == 1 && s.status == Steer::Status::Moving, "P14b Follower: 24 u away is reached, the follower advances" );
	f.Start( *g, *p, foot, MakeVec3( 300, 0, 0 ), 0.0f, 1 );
	s = f.Update( *g, At( 0, 0, 41, 0 ), &probe );
	Check( s.node == 0, "P14b Follower: 41 u above is not reached (height limit 40)" );
	s = f.Update( *g, At( 0, 0, 40, 0.1f ), &probe );
	Check( s.node == 1, "P14b Follower: 40 u above is reached" );

	// the radius widens the reach: radius 100 -> 50
	Graph wide;
	AddN( wide, 0, 0, 0, 0, 100.0f ); AddN( wide, 500, 0, 0 ); Bi( wide, 0, 1 );
	FindPath( wide, 0, 1, foot, nullptr, *sc, *p );
	f.Start( wide, *p, foot, MakeVec3( 500, 0, 0 ), 0.0f, 1 );
	probe.Set( false );
	s = f.Update( wide, At( 45, 0, 0, 0 ), &probe );
	Check( s.node == 1, "P14b Follower: a radius-100 node is reached from 45 u" );

	// arrival at the last node
	FindPath( *g, 0, 3, foot, nullptr, *sc, *p );
	f.Start( *g, *p, foot, MakeVec3( 300, 0, 0 ), 0.0f, 1 );
	float t = 0.0f;
	for( int i = 0; i < 4; i++ )
		s = f.Update( *g, At( (float)( i * 100 ), 0, 0, t += 0.1f ), &probe );
	Check( s.status == Steer::Status::Arrived && s.node == 3 && !f.Active(), "P14b Follower: Arrived at the last node, then inactive" );
	Check( f.Update( *g, At( 300, 0, 0, t ), &probe ).status == Steer::Status::Idle, "P14b Follower: Idle after the arrival" );

	// corner cutting
	probe.Set( true );
	f.Start( *g, *p, foot, MakeVec3( 300, 0, 0 ), 0.0f, 1 );
	s = f.Update( *g, At( 0, 0, 0, 0 ), &probe );
	Check( s.node == 2, "P14b Follower: the next node is skipped when the probe allows a direct line (one per update)" );
	probe.Set( false );
	f.Start( *g, *p, foot, MakeVec3( 300, 0, 0 ), 0.0f, 1 );
	s = f.Update( *g, At( 0, 0, 0, 0 ), &probe );
	Check( s.node == 1, "P14b Follower: no skip when the probe refuses" );
	probe.Set( true );
	f.Start( *g, *p, foot, MakeVec3( 300, 0, 0 ), 0.0f, 1 );
	s = f.Update( *g, At( 0, 0, 0, 0 ), nullptr );
	Check( s.node == 1, "P14b Follower: no skip without a probe" );

	// remaining window
	int win[8];
	f.Start( *g, *p, foot, MakeVec3( 300, 0, 0 ), 0.0f, 1 );
	f.Update( *g, At( 0, 0, 0, 0 ), nullptr );
	Check( f.RemainingWindow( win, 8 ) == 3 && win[0] == 1 && win[2] == 3 && f.RemainingWindow( win, 2 ) == 2 && f.RemainingWindow( win, 0 ) == 0 && f.RemainingWindow( nullptr, 5 ) == 0, "P14b Follower: RemainingWindow lists the nodes still to go, clamped to the buffer" );
	f.Clear();
	Check( f.RemainingWindow( win, 8 ) == 0 && !f.Active() && f.GoalNode() == -1, "P14b Follower: Clear empties the path" );

	// stuck: less than 8 u in 1 s on the ground, reported once with the link
	f.Start( *g, *p, foot, MakeVec3( 300, 0, 0 ), 0.0f, 1 );
	probe.Set( false );
	f.Update( *g, At( 0, 0, 0, 0 ), &probe );		// reaches node 0, now heading for node 1
	s = f.Update( *g, At( 5, 0, 0, 0.5f ), &probe );
	Check( s.status == Steer::Status::Moving, "P14b Follower: not stuck before the window ends" );
	s = f.Update( *g, At( 6, 0, 0, 1.05f ), &probe );
	Check( s.status == Steer::Status::Stuck && s.blockedFrom == 0 && s.blockedTo == 1 && !f.Active(), "P14b Follower: stuck after 1 s under 8 u, with the link" );
	Check( f.Update( *g, At( 6, 0, 0, 2.0f ), &probe ).status == Steer::Status::Idle, "P14b Follower: Stuck is reported once" );
	f.Start( *g, *p, foot, MakeVec3( 300, 0, 0 ), 0.0f, 1 );
	f.Update( *g, At( 0, 0, 0, 0 ), &probe );
	f.Update( *g, At( 0, 0, 0, 0.5f ), &probe );
	s = f.Update( *g, At( 20, 0, 0, 0.9f ), &probe );
	s = f.Update( *g, At( 20, 0, 0, 1.6f ), &probe );
	Check( s.status == Steer::Status::Moving, "P14b Follower: travelling 8 u or more restarts the stuck window" );
	s = f.Update( *g, At( 20, 0, 0, 1.95f ), &probe );
	Check( s.status == Steer::Status::Stuck, "P14b Follower: then stuck again after a full window" );
	f.Start( *g, *p, foot, MakeVec3( 300, 0, 0 ), 0.0f, 1 );
	f.Update( *g, At( 50, 0, 0, 0 ), &probe );
	s = f.Update( *g, At( 50, 0, 0, 5.0f, false ), &probe );
	Check( s.status == Steer::Status::Moving, "P14b Follower: no stuck report while in the air" );
	f.Start( *g, *p, foot, MakeVec3( 300, 0, 0 ), 0.0f, 1 );
	f.Update( *g, At( 400, 0, 0, 0 ), &probe );
	s = f.Update( *g, At( 400, 0, 0, 1.5f ), &probe );
	Check( s.status == Steer::Status::Stuck && s.blockedFrom == -1 && s.blockedTo == 0, "P14b Follower: stuck before the first node has no from-link" );

	// failed re-plans
	f.Clear();
	f.Start( *g, *p, foot, MakeVec3( 300, 0, 0 ), 0.0f, 1 );
	f.NoteReplan( false ); f.NoteReplan( false );
	Check( f.Update( *g, At( 0, 0, 0, 0 ), &probe ).status != Steer::Status::Failed, "P14b Follower: two failed re-plans are not yet Failed" );
	f.NoteReplan( false );
	Check( f.Update( *g, At( 0, 0, 0, 0 ), &probe ).status == Steer::Status::Failed, "P14b Follower: three failed re-plans give Failed" );
	f.NoteReplan( true );
	f.Start( *g, *p, foot, MakeVec3( 300, 0, 0 ), 0.0f, 1 );
	Check( f.Update( *g, At( 0, 0, 0, 0 ), &probe ).status == Steer::Status::Moving, "P14b Follower: a successful re-plan resets the count" );
	f.Clear();
	f.NoteReplan( false ); f.NoteReplan( false ); f.NoteReplan( false );
	f.Clear();
	f.Start( *g, *p, foot, MakeVec3( 300, 0, 0 ), 0.0f, 1 );
	Check( f.Update( *g, At( 0, 0, 0, 0 ), &probe ).status == Steer::Status::Moving, "P14b Follower: Clear resets the failed count" );
	Path bad = {};
	bad.count = 1; bad.nodes[0] = 99;
	f.Start( *g, bad, foot, MakeVec3( 0, 0, 0 ), 0.0f, 1 );
	Check( !f.Active() && f.Update( *g, At( 0, 0, 0, 0 ), &probe ).status == Steer::Status::Idle, "P14b Follower: a path with an invalid node does not start" );

	// wayzone: radius >= 32 offsets the target by at most 0.5 x radius, only when the probe accepts it (agent feet at z = 1: corner queries)
	Graph wz;
	AddN( wz, 0, 0, 0 ); AddN( wz, 200, 0, 0, 0, 96.0f ); AddN( wz, 400, 0, 0, 0, 16.0f ); AddN( wz, 600, 0, 0 );
	Bi( wz, 0, 1 ); Bi( wz, 1, 2 ); Bi( wz, 2, 3 );
	FindPath( wz, 0, 3, foot, nullptr, *sc, *p );
	bool offsetSeen = false, withinRadius = true;
	probe.offset = true;
	probe.corner = false;
	for( unsigned seed = 1; seed < 20; seed++ )
	{
		f.Clear();
		f.Start( wz, *p, foot, MakeVec3( 600, 0, 0 ), 0.0f, seed );
		s = f.Update( wz, At( 0, 0, 1, 0 ), &probe );				// reaches node 0, the target is node 1 (radius 96)
		const float d = sqrtf(( s.target.x - 200.0f ) * ( s.target.x - 200.0f ) + s.target.y * s.target.y );
		if( s.node == 1 && d > 0.001f ) offsetSeen = true;
		if( s.node != 1 || d > 48.0f + 0.01f ) withinRadius = false;
	}
	Check( offsetSeen && withinRadius, "P14b Follower: a wide waypoint gets an offset target within 0.5 x radius" );
	probe.offset = false;
	f.Clear();
	f.Start( wz, *p, foot, MakeVec3( 600, 0, 0 ), 0.0f, 3 );
	s = f.Update( wz, At( 0, 0, 1, 0 ), &probe );
	Check( s.node == 1 && Near( s.target.x, 200.0f ) && Near( s.target.y, 0.0f ), "P14b Follower: a rejected offset falls back to the floor point" );
	f.Clear();
	f.Start( wz, *p, foot, MakeVec3( 600, 0, 0 ), 0.0f, 3 );
	s = f.Update( wz, At( 0, 0, 1, 0 ), nullptr );
	Check( s.node == 1 && Near( s.target.x, 200.0f ) && Near( s.target.y, 0.0f ), "P14b Follower: no probe means no offset" );
	probe.offset = true;
	f.Clear();
	f.Start( wz, *p, foot, MakeVec3( 600, 0, 0 ), 0.0f, 3 );
	f.Update( wz, At( 0, 0, 1, 0 ), &probe );
	s = f.Update( wz, At( 200, 0, 1, 0.1f ), &probe );			// node 1 reached, the target is node 2 (radius 16)
	Check( s.node == 2 && Near( s.target.x, 400.0f ) && Near( s.target.y, 0.0f ), "P14b Follower: a radius-16 node gets no offset" );
	s = f.Update( wz, At( 400, 0, 1, 0.2f ), &probe );			// node 2 reached, the target is the last node
	Check( s.node == 3 && Near( s.target.x, 600.0f ) && Near( s.target.y, 0.0f ), "P14b Follower: the last node gets no offset" );
	probe.calls = 0;
	f.Clear();
	f.Start( wz, *p, foot, MakeVec3( 600, 0, 0 ), 0.0f, 3 );
	f.Update( wz, At( 0, 0, 1, 0 ), &probe );
	Check( probe.calls > 0, "P14b Follower: the probe is asked for the offset" );

	// styles: crouch, jump (with velocity) per link
	Graph st;
	AddN( st, 0, 0, 0 ); AddN( st, 100, 0, 0, kNodeCrouch ); AddN( st, 200, 0, 0 ); AddN( st, 300, 0, 0 );
	Bi( st, 0, 1 ); Bi( st, 1, 2 );
	Link jl = {};
	jl.to = 3; jl.flags = kLinkJump; jl.jumpVelocity = MakeVec3( 1, 2, 3 );
	st.AddLink( 2, jl );
	const AbilityMask all = kAbilityPlayerLike;
	FindPath( st, 0, 3, all, nullptr, *sc, *p );
	f.Clear();
	f.Start( st, *p, all, MakeVec3( 300, 0, 0 ), 0.0f, 1 );
	probe.Set( false );
	f.Update( st, At( 0, 0, 0, 0 ), &probe );
	s = f.Update( st, At( 0, 0, 0, 0.1f ), &probe );
	Check( s.node == 1 && s.style == MoveStyle::Crouch, "P14b Follower: the link into a crouch node is Crouch" );
	f.Update( st, At( 100, 0, 0, 0.2f ), &probe );
	s = f.Update( st, At( 200, 0, 0, 0.3f ), &probe );
	Check( s.node == 3 && s.style == MoveStyle::Jump && Near( s.jumpVelocity.x, 1.0f ) && Near( s.jumpVelocity.z, 3.0f ), "P14b Follower: a jump link is Jump with its velocity" );
	Check( f.Active(), "P14b Follower: still active on the jump link" );
	Graph walk;
	AddN( walk, 0, 0, 0 ); AddN( walk, 100, 0, 0 ); Bi( walk, 0, 1 );
	FindPath( walk, 0, 1, kAbilityWalk, nullptr, *sc, *p );
	f.Clear();
	f.Start( walk, *p, kAbilityWalk, MakeVec3( 100, 0, 0 ), 0.0f, 1 );
	f.Update( walk, At( 0, 0, 0, 0 ), &probe );
	s = f.Update( walk, At( 0, 0, 0, 0.1f ), &probe );
	Check( s.style == MoveStyle::Walk, "P14b Follower: without run the plain style is Walk" );
	delete g;
	delete p;
	DestroyScratch( sc );
}

void TestBlacklist( void )
{
	EdgeBlacklist b;
	Check( !b.Blocked( 1, 2, 0.0f ), "P14b Blacklist: starts empty" );
	b.Add( 1, 2, 10.0f );
	Check( b.Blocked( 1, 2, 9.9f ) && !b.Blocked( 1, 2, 10.0f ) && !b.Blocked( 2, 1, 0.0f ), "P14b Blacklist: blocks until its time, one direction only" );
	b.Add( 1, 2, 20.0f );
	Check( b.Blocked( 1, 2, 15.0f ), "P14b Blacklist: adding the same link again refreshes it" );
	b.Add( 3, 4, 100.0f ); b.Add( 5, 6, 100.0f ); b.Add( 7, 8, 100.0f );
	Check( b.Blocked( 1, 2, 1.0f ) && b.Blocked( 7, 8, 1.0f ), "P14b Blacklist: holds four entries" );
	b.Add( 9, 10, 100.0f );
	Check( !b.Blocked( 1, 2, 1.0f ) && b.Blocked( 9, 10, 1.0f ) && b.Blocked( 3, 4, 1.0f ), "P14b Blacklist: a fifth entry replaces the oldest" );
	b.Clear();
	Check( !b.Blocked( 9, 10, 1.0f ) && !b.Blocked( 3, 4, 1.0f ), "P14b Blacklist: Clear empties it" );
	b.Add( 1, 2, 100.0f ); b.Add( 3, 4, 100.0f ); b.Add( 5, 1, 100.0f );
	const int dead[] = { 1 };
	Check( b.ForgetTouching( dead, 1 ) == 2 && !b.Blocked( 1, 2, 1.0f ) && !b.Blocked( 5, 1, 1.0f ) && b.Blocked( 3, 4, 1.0f ), "P14r Blacklist: ForgetTouching drops the links from or to the freed nodes, keeps the rest" );
	Check( b.ForgetTouching( nullptr, 3 ) == 0 && b.ForgetTouching( dead, 0 ) == 0 && b.Blocked( 3, 4, 1.0f ), "P14r Blacklist: ForgetTouching with no nodes changes nothing" );
}


// ---- P14g: links blocked only by a breakable ----
void TestLinkBlockers( void )
{
	LinkBlockers lb;
	Blocker out = { -1, 0 };
	Check( lb.Count() == 0 && !lb.Get( 0, 0, out ), "P14g LinkBlockers: starts empty" );
	Check( lb.Set( 3, 1, { 20, 5 } ) && lb.Count() == 1 && lb.Get( 3, 1, out ) && out.entIndex == 20 && out.serial == 5, "P14g LinkBlockers: Set then Get" );
	Check( !lb.Get( 3, 2, out ) && !lb.Get( 4, 1, out ) && !lb.Get( 3, kMaxLinks + 4, out ) && !lb.Get( -1, 0, out ), "P14g LinkBlockers: an unset link or slot is not blocked" );
	Check( lb.Set( 3, 1, { 20, 5 } ) && lb.Count() == 1, "P14g LinkBlockers: the same blocker twice is idempotent" );
	Check( !lb.Set( 3, 1, { 21, 5 } ) && lb.Count() == 1 && lb.Get( 3, 1, out ) && out.entIndex == 20, "P14g LinkBlockers: a second, different blocker on a link is refused (plain blocked)" );
	Check( !lb.Set( 3, 1, { 20, 6 } ), "P14g LinkBlockers: the same slot with another serial is refused" );
	lb.Set( 4, 0, { 20, 5 } );
	lb.Set( 5, 0, { 30, 1 } );
	Check( lb.Count() == 3 && lb.ClearEntity( 20, 4 ) == 0 && lb.Count() == 3, "P14g LinkBlockers: a stale serial clears nothing" );
	Check( lb.ClearEntity( 20, 5 ) == 2 && lb.Count() == 1 && !lb.Get( 3, 1, out ) && lb.Get( 5, 0, out ), "P14g LinkBlockers: ClearEntity opens every link of the entity" );
	int f, sl;
	Check( lb.At( 0, f, sl, out ) && f == 5 && sl == 0 && out.entIndex == 30 && !lb.At( 1, f, sl, out ) && !lb.At( -1, f, sl, out ), "P14g LinkBlockers: At lists the entries, out of range is false" );
	lb.Clear();
	Check( lb.Count() == 0, "P14g LinkBlockers: Clear" );
}

class TestCost : public ILinkCost
{
public:
	bool allow = true;
	float extra = 0.0f;
	int fromBlocked = 0, slotBlocked = 0;
	bool Allowed( int from, int slot ) const override { return !( from == fromBlocked && slot == slotBlocked ) || allow; }
	float ExtraCost( int from, int slot ) const override { return ( from == fromBlocked && slot == slotBlocked ) ? extra : 0.0f; }
};

void TestFindPathLinkCost( void )
{
	// 0 - 1 - 2 is the short route (200), 0 - 3 - 4 - 2 the detour (300)
	Graph *gp = new Graph();
	Graph &g = *gp;
	const int a = AddN( g, 0, 0, 0 ), b = AddN( g, 100, 0, 0 ), c = AddN( g, 200, 0, 0 ), d = AddN( g, 0, 100, 0 ), e = AddN( g, 100, 150, 0 );
	Bi( g, a, b );
	Bi( g, b, c );
	Bi( g, a, d );
	Bi( g, d, e );
	Bi( g, e, c );
	SearchScratch *sc = CreateScratch();
	Path *p = new Path();
	const AbilityMask foot = kAbilityFootOnly;
	TestCost cost;
	cost.fromBlocked = b;
	cost.slotBlocked = 1;		// the link b -> c is the second link of b (b -> a first)
	Check( FindPath( g, a, c, foot, nullptr, nullptr, *sc, *p ) == SearchResult::Found && p->count == 3 && p->nodes[1] == b, "P14g FindPath: a nullptr link cost changes nothing" );
	cost.allow = false;
	Check( FindPath( g, a, c, foot, nullptr, &cost, *sc, *p ) == SearchResult::Found && p->count == 4 && p->nodes[1] == d, "P14g FindPath: a link the cost does not allow is avoided (the detour)" );
	cost.allow = true;
	cost.extra = 0.0f;
	Check( FindPath( g, a, c, foot, nullptr, &cost, *sc, *p ) == SearchResult::Found && p->count == 3 && Near( p->cost, 200.0f ), "P14g FindPath: an allowed link with no extra cost is the short route" );
	cost.extra = 50.0f;
	Check( FindPath( g, a, c, foot, nullptr, &cost, *sc, *p ) == SearchResult::Found && p->count == 3 && Near( p->cost, 250.0f ), "P14g FindPath: an extra cost is added to the path cost" );
	cost.extra = 500.0f;
	Check( FindPath( g, a, c, foot, nullptr, &cost, *sc, *p ) == SearchResult::Found && p->count == 4 && p->nodes[1] == d, "P14g FindPath: an extra cost above the detour makes the detour win" );
	// the only way is the link: not allowed -> NoPath
	Graph *hp = new Graph();
	Graph &h = *hp;
	const int h0 = AddN( h, 0, 0, 0 ), h1 = AddN( h, 100, 0, 0 );
	Bi( h, h0, h1 );
	TestCost only;
	only.fromBlocked = h0;
	only.slotBlocked = 0;
	only.allow = false;
	Check( FindPath( h, h0, h1, foot, nullptr, &only, *sc, *p ) == SearchResult::NoPath, "P14g FindPath: the only link not allowed is NoPath" );
	Check( FindPath( h, h0, h0, foot, nullptr, &only, *sc, *p ) == SearchResult::Found && p->count == 1, "P14g FindPath: start == goal is found with a cost too" );
	only.allow = true;
	Check( FindPath( h, h0, h1, foot, nullptr, &only, *sc, *p ) == SearchResult::Found, "P14g FindPath: the same link allowed is found" );
	delete p;
	delete gp;
	delete hp;
	DestroyScratch( sc );
}

// P15cm.7c (H50): the nearest goal by route length, and the components of an agent with a link view
void TestFindPathToAny( void )
{
	// a - b - c - d on a line (100 apart), a - e - f a detour to a second goal f: a to d = 300, a to f = 200 (nearer by route, farther by straight line from d's side)
	Graph *gp = new Graph();
	Graph &g = *gp;
	const int a = AddN( g, 0, 0, 0 ), b = AddN( g, 100, 0, 0 ), c = AddN( g, 200, 0, 0 ), d = AddN( g, 300, 0, 0 ), e = AddN( g, 0, 100, 0 ), f = AddN( g, 0, 200, 0 );
	Bi( g, a, b );
	Bi( g, b, c );
	Bi( g, c, d );
	Bi( g, a, e );
	Bi( g, e, f );
	SearchScratch *sc = CreateScratch();
	Path *p = new Path();
	const AbilityMask foot = kAbilityFootOnly;
	unsigned char goal[kMaxNodes] = {};
	goal[d] = 1;
	goal[f] = 1;
	Check( FindPathToAny( g, a, goal, foot, nullptr, nullptr, *sc, *p ) == SearchResult::Found && p->nodes[p->count - 1] == f && p->count == 3 && Near( p->cost, 200.0f ), "P15cm.7c FindPathToAny: the goal nearer by route length wins" );
	goal[f] = 0;
	Check( FindPathToAny( g, a, goal, foot, nullptr, nullptr, *sc, *p ) == SearchResult::Found && p->nodes[p->count - 1] == d && p->count == 4 && Near( p->cost, 300.0f ), "P15cm.7c FindPathToAny: a single flagged goal is reached" );
	goal[a] = 1;
	Check( FindPathToAny( g, a, goal, foot, nullptr, nullptr, *sc, *p ) == SearchResult::Found && p->count == 1 && p->nodes[0] == a && Near( p->cost, 0.0f ), "P15cm.7c FindPathToAny: the start flagged is a 1-node path" );
	goal[a] = 0;
	goal[d] = 0;
	Check( FindPathToAny( g, a, goal, foot, nullptr, nullptr, *sc, *p ) == SearchResult::BadGoal, "P15cm.7c FindPathToAny: no flagged node is BadGoal" );
	Check( FindPathToAny( g, a, nullptr, foot, nullptr, nullptr, *sc, *p ) == SearchResult::BadGoal, "P15cm.7c FindPathToAny: a null flag list is BadGoal" );
	goal[d] = 1;
	Check( FindPathToAny( g, a, goal, 0, nullptr, nullptr, *sc, *p ) == SearchResult::Disabled, "P15cm.7c FindPathToAny: no ability is Disabled" );
	Check( FindPathToAny( g, -1, goal, foot, nullptr, nullptr, *sc, *p ) == SearchResult::BadStart, "P15cm.7c FindPathToAny: an invalid start is BadStart" );
	TestCost cost;
	cost.fromBlocked = c;
	cost.slotBlocked = 1;		// c -> d (c's links: b first, d second)
	cost.allow = false;
	Check( FindPathToAny( g, a, goal, foot, nullptr, &cost, *sc, *p ) == SearchResult::NoPath, "P15cm.7c FindPathToAny: the only way not allowed is NoPath" );
	cost.allow = true;
	cost.extra = 40.0f;
	Check( FindPathToAny( g, a, goal, foot, nullptr, &cost, *sc, *p ) == SearchResult::Found && Near( p->cost, 340.0f ), "P15cm.7c FindPathToAny: the extra cost of a link is added" );
	// the components of an agent with a link view: a one-way link a -> b is not an edge when the view refuses it
	Graph *hp = new Graph();
	Graph &h = *hp;
	const int h0 = AddN( h, 0, 0, 0 ), h1 = AddN( h, 100, 0, 0 );
	Bi( h, h0, h1 );
	std::vector<int> comp;
	Check( h.Components( foot, nullptr, comp ) == 1 && comp[h0] == comp[h1], "P15cm.7c Components: a two-way pair is one component" );
	TestCost refuse;
	refuse.fromBlocked = h1;
	refuse.slotBlocked = 0;		// h1 -> h0
	refuse.allow = false;
	Check( h.Components( foot, &refuse, comp ) == 2 && comp[h0] != comp[h1], "P15cm.7c Components: a link the view refuses makes the other side a dead end (two components)" );
	Check( h.Components( foot, comp ) == 1, "P15cm.7c Components: the plain overload is unchanged" );
	delete p;
	delete gp;
	delete hp;
	DestroyScratch( sc );
}

// P15cb.7: the graph limit is 4 096, the .pwf format limit stays 1 024
void TestNavLimits( void )
{
	Check( kMaxNodes == 4096 && kMaxPwfNodes == 1024 && kMaxNodes <= 32767, "P15cb.7 limits: graph 4 096, waypoint file 1 024, link targets fit an int16" );
	Graph full;
	for( int i = 0; i < kMaxNodes; i++ ) AddN( full, (float)( i % 64 ), (float)( i / 64 ), 0 );
	Check( full.Count() == kMaxNodes && AddN( full, 0, 0, 0 ) == -1, "P15cb.7 Graph: a 4 096-node graph is full" );
	Lnk( full, 0, kMaxNodes - 1, 0, 5.0f );
	Check( full.At( 0 ).linkCount == 1 && full.At( 0 ).links[0].to == kMaxNodes - 1, "P15cb.7 Graph: a link to node 4 095 round-trips" );

	Graph grid;
	for( int y = 0; y < 64; y++ )
		for( int x = 0; x < 64; x++ )
			AddN( grid, (float)( x * 10 ), (float)( y * 10 ), 0 );
	for( int y = 0; y < 64; y++ )
		for( int x = 0; x < 64; x++ )
		{
			if( x + 1 < 64 ) Bi( grid, y * 64 + x, y * 64 + x + 1, 0, 10 );
			if( y + 1 < 64 ) Bi( grid, y * 64 + x, ( y + 1 ) * 64 + x, 0, 10 );
		}
	SearchScratch *sc = CreateScratch();
	Path *p = new Path();
	Check( grid.Count() == kMaxNodes && FindPath( grid, 0, 4095, kAbilityFootOnly, nullptr, *sc, *p ) == SearchResult::Found && p->count == 127 && Near( p->cost, 1260.0f ),
		"P15cb.7 FindPath: the 4 096-node grid corner to corner is 127 nodes, cost 1 260" );
	const float first = p->cost;
	FindPath( grid, 0, 1, kAbilityFootOnly, nullptr, *sc, *p );
	FindPath( grid, 4095, 0, kAbilityFootOnly, nullptr, *sc, *p );
	Check( p->count == 127 && Near( p->cost, first ), "P15cb.7 FindPath: the scratch is reusable on the big graph" );
	const Graph::Coverage cov = grid.Analyse( kAbilityFootOnly );
	Check( cov.components == 1 && cov.largest == kMaxNodes, "P15cb.7 Analyse: the big grid is one part" );
	delete p;
	DestroyScratch( sc );
}

void TestPwfLimit( void )
{
	Graph g;
	Check( Parse( MakePwf( 1024 ), "testmap", g ) == tf_nav_pwf::LoadError::None && g.Count() == 1024, "P15cb.7 Parse: a 1 024-node waypoint file still loads" );
	Check( Parse( MakePwf( 1025 ), "testmap", g ) == tf_nav_pwf::LoadError::BadCount && g.Count() == 0, "P15cb.7 Parse: a 1 025-node waypoint file is still BadCount (the format limit)" );
}

void TestRealFile( void )
{
	std::vector<uint8_t> buf;
	if( !fs::LoadFileToBuffer( "maps/de_dust2_cz.pwf", buf ) || buf.empty())
	{
		gEngfuncs.Con_Printf( "SKIP P14b TestRealFile: maps/de_dust2_cz.pwf not found\n" );
		return;
	}
	Graph g;
	const tf_nav_pwf::LoadError e = tf_nav_pwf::Parse( buf.data(), buf.size(), "de_dust2_cz", g );
	Check( e == tf_nav_pwf::LoadError::None, "P14b RealFile: de_dust2_cz.pwf loads" );
	const LoadReport r = g.Report();
	// dust2cz-waypoint-climbs (2026-12-24): the file is the SyPB original (477 nodes, 2708 links, 22 jump, foot-only 442 / 419) edited by scripts/assets/dust2cz_climbs.py:
	// +4 nodes (a run-up to the ramp ledge, a west lane and a south run-up to the 36 x 36 crate), 431 -> 429 and 172 -> 461 replaced by three jump links, 12 walk links added
	Check( r.nodes == 481 && r.links == 2721 && r.ignoredLinks == 1 && r.jump == 23 && r.crouch == 35 && r.ladder == 0 && r.lift == 0, "P14b RealFile: 481 nodes, 2721 links (+1 ignored self-link), 23 jump, 35 crouch, no ladder, no lift (the edited file)" );
	const Graph::Coverage c = g.Analyse( kAbilityFootOnly );
	gEngfuncs.Con_Printf( "P14b RealFile: foot-only allowed=%d components=%d largest=%d ignored=%d badPath=%d\n", c.allowedNodes, c.components, c.largest, r.ignoredLinks, r.badPathNumber );
	Check( c.allowedNodes == 446 && c.largest == 423, "P14b RealFile: foot-only usable 446 nodes, largest component 423" );
}

// ---- P15cg.1: the follower's remaining length, Resume, the 16-entry blacklist, the no-progress ledger, the ledge takeoff ----
void TestFollowerRemaining( void )
{
	SearchScratch *sc = CreateScratch();
	Path *p = new Path();
	Graph *g = Line( 4 );		// x = 0, 100, 200, 300
	FindPath( *g, 0, 3, kAbilityFootOnly, nullptr, *sc, *p );
	FakeProbe probe;
	probe.Set( false );
	PathFollower f;
	Check( Near( f.RemainingLength( *g, MakeVec3( 0, 0, 0 )), 0.0f ), "P15cg.1 Remaining: an inactive follower has 0 left" );
	f.Start( *g, *p, kAbilityFootOnly, MakeVec3( 320, 0, 0 ), 0.0f, 1 );
	f.Update( *g, At( 0, 50, 0, 0 ), &probe );
	// feet (0,50): to node 0 = 50, then 100 + 100 + 100, then 20 to the final goal
	Check( Near( f.RemainingLength( *g, MakeVec3( 0, 50, 0 )), 50.0f + 300.0f + 20.0f, 0.5f ), "P15cg.1 Remaining: feet to the target plus the links plus the final goal offset" );
	f.Update( *g, At( 0, 0, 0, 0.1f ), &probe );		// node 0 reached: heads for node 1
	Check( Near( f.RemainingLength( *g, MakeVec3( 0, 0, 0 )), 100.0f + 200.0f + 20.0f, 0.5f ), "P15cg.1 Remaining: after node 0 the first link has dropped out" );
	int a = -1, b = -1;
	Check( f.CurrentLink( a, b ) && a == 0 && b == 1, "P15cg.1 CurrentLink: the link being walked" );
	f.Start( *g, *p, kAbilityFootOnly, MakeVec3( 320, 0, 0 ), 0.0f, 1 );
	Check( !f.CurrentLink( a, b ), "P15cg.1 CurrentLink: none while heading for the first node" );
	delete g;
	delete p;
	DestroyScratch( sc );
}

void TestFollowerResume( void )
{
	SearchScratch *sc = CreateScratch();
	Path *p = new Path();
	Graph *g = Line( 3 );
	FindPath( *g, 0, 2, kAbilityFootOnly, nullptr, *sc, *p );
	FakeProbe probe;
	probe.Set( false );
	PathFollower f;
	f.Resume( 0.0f );
	Check( !f.Active(), "P15cg.1 Resume: an empty follower stays inactive" );
	f.Start( *g, *p, kAbilityFootOnly, MakeVec3( 200, 0, 0 ), 0.0f, 1 );
	f.Update( *g, At( 500, 0, 0, 0.0f ), &probe );
	Steer s = f.Update( *g, At( 500, 0, 0, 1.0f ), &probe );
	Check( s.status == Steer::Status::Stuck && !f.Active(), "P15cg.1 Resume: a stuck follower is switched off" );
	const int blockedTo = s.blockedTo;
	f.Resume( 1.0f );
	Check( f.Active() && f.CurrentNode() == blockedTo, "P15cg.1 Resume: active again on the same node" );
	f.Update( *g, At( 500, 0, 0, 1.0f ), &probe );
	s = f.Update( *g, At( 500, 0, 0, 2.0f ), &probe );
	Check( s.status == Steer::Status::Stuck && s.blockedTo == blockedTo, "P15cg.1 Resume: a second stuck on the link reaches the report again" );
	delete g;
	delete p;
	DestroyScratch( sc );
}

void TestFollowerReachBelow( void )
{
	SearchScratch *sc = CreateScratch();
	Path *p = new Path();
	Graph *g = Line( 3 );
	FindPath( *g, 0, 2, kAbilityFootOnly, nullptr, *sc, *p );
	FakeProbe probe;
	probe.Set( false );
	PathFollower f;
	f.Start( *g, *p, kAbilityFootOnly, MakeVec3( 200, 0, 0 ), 0.0f, 1 );
	Steer s = f.Update( *g, At( 0, 0, 64, 0.0f ), &probe );
	Check( s.node == 0, "P15cg.1 ReachBelow: standing 64 u above a node is not reaching it (default)" );
	FollowParams prm;
	prm.reachBelow = true;
	s = f.Update( *g, At( 0, 0, 64, 0.1f ), &probe, prm );
	Check( s.node == 1, "P15cg.1 ReachBelow: over a node far below, a bot passes it" );
	f.Start( *g, *p, kAbilityFootOnly, MakeVec3( 200, 0, 0 ), 0.0f, 1 );
	s = f.Update( *g, At( 0, 0, -64, 0.0f ), &probe, prm );
	Check( s.node == 0, "P15cg.1 ReachBelow: a node far above the feet is still not reached" );
	f.Start( *g, *p, kAbilityFootOnly, MakeVec3( 200, 0, 0 ), 0.0f, 1 );
	s = f.Update( *g, At( 60, 0, 64, 0.0f ), &probe, prm );
	Check( s.node == 0, "P15cg.1 ReachBelow: not over the node (60 u away): not reached" );
	delete g;
	delete p;
	DestroyScratch( sc );
}

void TestFollowerCrouchJumpLanding( void )
{
	// italy-balcony-waypoints: the node at the end of a crouch-jump link (a 50 u ledge) is reached only on the ground (landJumps), never in the air under the ledge
	SearchScratch *sc = CreateScratch();
	Path *p = new Path();
	Graph g;
	const int a = AddN( g, 0, 0, 0 ), b = AddN( g, 30, 0, 50 ), c = AddN( g, 200, 0, 50 ), d = AddN( g, 30, 0, 20 );
	Lnk( g, a, b, kLinkJump );
	Bi( g, b, c );
	Lnk( g, a, d, kLinkJump );
	FakeProbe probe;
	probe.Set( false );
	FollowParams prm;
	PathFollower f;
	FindPath( g, a, c, kAbilityPlayerLike, nullptr, *sc, *p );
	f.Start( g, *p, kAbilityPlayerLike, MakeVec3( 200, 0, 50 ), 0.0f, 1 );
	Steer s = f.Update( g, At( 0, 0, 0, 0.0f ), &probe, prm );		// the start node is reached, the target is b
	Check( s.node == 1 && s.style == MoveStyle::CrouchJump, "italy-balcony-waypoints: a 50 u link is a crouch-jump" );
	s = f.Update( g, At( 30, 0, 20, 0.2f, false ), &probe, prm );
	Check( s.node == 2, "italy-balcony-waypoints: default parameters: the node is reached in the air (as before)" );
	f.Start( g, *p, kAbilityPlayerLike, MakeVec3( 200, 0, 50 ), 0.0f, 1 );
	prm.landJumps = true;
	f.Update( g, At( 0, 0, 0, 0.0f ), &probe, prm );
	s = f.Update( g, At( 30, 0, 20, 0.1f, false ), &probe, prm );
	Check( s.node == 1 && s.style == MoveStyle::CrouchJump, "italy-balcony-waypoints: in the air under the ledge the crouch-jump node is not reached" );
	s = f.Update( g, At( 30, 0, 50, 0.2f, false ), &probe, prm );
	Check( s.node == 1, "italy-balcony-waypoints: still in the air (even at its height): not reached" );
	s = f.Update( g, At( 60, 0, 20, 0.3f, true ), &probe, prm );
	Check( s.node == 1, "italy-balcony-waypoints: on the ground 30 u away and 30 u below: not reached" );
	s = f.Update( g, At( 30, 0, 50, 0.4f, true ), &probe, prm );
	Check( s.node == 2, "italy-balcony-waypoints: landed on the ledge: reached, the path goes on" );
	// a plain jump link (a 20 u ledge): reached in the air by default, on the ground only with landJumps
	Path *p2 = new Path();
	Graph g2;
	const int a2 = AddN( g2, 0, 0, 0 ), b2 = AddN( g2, 30, 0, 20 ), c2 = AddN( g2, 200, 0, 20 );
	Lnk( g2, a2, b2, kLinkJump );
	Bi( g2, b2, c2 );
	FindPath( g2, a2, c2, kAbilityPlayerLike, nullptr, *sc, *p2 );
	FollowParams def;
	f.Start( g2, *p2, kAbilityPlayerLike, MakeVec3( 200, 0, 20 ), 0.0f, 1 );
	f.Update( g2, At( 0, 0, 0, 0.0f ), &probe, def );
	s = f.Update( g2, At( 30, 0, 20, 0.1f, false ), &probe, def );
	Check( s.node == 2, "italy-balcony-waypoints: a plain jump node is reached in the air by default" );
	f.Start( g2, *p2, kAbilityPlayerLike, MakeVec3( 200, 0, 20 ), 0.0f, 1 );
	f.Update( g2, At( 0, 0, 0, 0.0f ), &probe, prm );
	s = f.Update( g2, At( 30, 0, 20, 0.1f, false ), &probe, prm );
	Check( s.node == 1 && s.style == MoveStyle::Jump, "italy-balcony-waypoints: with landJumps a plain jump node is not reached in the air" );
	s = f.Update( g2, At( 30, 0, 20, 0.2f, true ), &probe, prm );
	Check( s.node == 2, "italy-balcony-waypoints: with landJumps a plain jump node is reached on the ground" );
	// a walk link and the start node: never affected
	Graph *w = Line( 3 );
	Path *p3 = new Path();
	FindPath( *w, 0, 2, kAbilityFootOnly, nullptr, *sc, *p3 );
	f.Start( *w, *p3, kAbilityFootOnly, MakeVec3( 200, 0, 0 ), 0.0f, 1 );
	s = f.Update( *w, At( 0, 0, 0, 0.0f, false ), &probe, prm );
	Check( s.node == 1, "italy-balcony-waypoints: the first node (no link into it) is reached in the air as before" );
	delete w;
	delete p3;
	delete p2;
	delete p;
	(void)c;
	(void)d;
	DestroyScratch( sc );
}

void TestBlacklistCapacity( void )
{
	EdgeBlacklist b( 16 );
	for( int i = 0; i < 16; i++ )
		b.Add( i, i + 100, 1000.0f );
	bool all = true;
	for( int i = 0; i < 16; i++ )
		all = all && b.Blocked( i, i + 100, 1.0f );
	Check( all && b.Capacity() == 16, "P15cg.1 Blacklist: a 16-entry list holds 16" );
	b.Add( 50, 51, 1000.0f );
	Check( !b.Blocked( 0, 100, 1.0f ) && b.Blocked( 50, 51, 1.0f ) && b.Blocked( 1, 101, 1.0f ), "P15cg.1 Blacklist: the 17th replaces the oldest" );
	b.Remove( 2, 102 );
	Check( !b.Blocked( 2, 102, 1.0f ) && b.Blocked( 3, 103, 1.0f ), "P15cg.1 Blacklist: Remove drops one entry and leaves the rest" );
	EdgeBlacklist lo( 0 ), hi( 40 );
	Check( lo.Capacity() == 1 && hi.Capacity() == kMaxBlacklist, "P15cg.1 Blacklist: the capacity is clamped to 1..16" );
	EdgeBlacklist def;
	Check( def.Capacity() == 4, "P15cg.1 Blacklist: the default capacity stays 4" );
}

void TestNoProgressLedger( void )
{
	NoProgressLedger l;
	Check( l.Report( 1, 2, 5 ) == 1 && l.Report( 1, 2, 5 ) == 1, "P15cg.1 Ledger: one reporter twice counts once" );
	Check( l.Report( 1, 2, 7 ) == 2, "P15cg.1 Ledger: a second reporter makes two" );
	Check( l.Report( 2, 1, 5 ) == 1, "P15cg.1 Ledger: the other direction is another link" );
	int who[4] = {};
	Check( l.Reporters( 1, 2, who, 4 ) == 2 && who[0] == 5 && who[1] == 7 && l.Reporters( 9, 9, who, 4 ) == 0, "P15cg.1 Ledger: Reporters lists the distinct players" );
	Check( l.Report( -1, 2, 5 ) == 0 && l.Report( 1, 2, 0 ) == 0 && l.Report( 1, 2, 65 ) == 0, "P15cg.1 Ledger: bad arguments report 0" );
	l.Clear();
	Check( l.Report( 1, 2, 5 ) == 1 && l.Count() == 1, "P15cg.1 Ledger: Clear forgets everything" );
	// P15cm.6b: a failure is one per (bot, round)
	l.Clear();
	Check( l.Report( 3, 4, 10, 7 ) == 1 && l.Report( 3, 4, 10, 7 ) == 1, "P15cm.6b Ledger: one bot twice in one round counts once" );
	Check( l.Report( 3, 4, 10, 8 ) == 2, "P15cm.6b Ledger: the same bot in the next round counts again (a pit one bot walks into every round closes)" );
	Check( l.Report( 3, 4, 10, 8 ) == 2 && l.Report( 3, 4, 10, 7 ) == 2, "P15cm.6b Ledger: a repeat of a counted (bot, round) adds nothing" );
	Check( l.Report( 3, 4, 6, 8 ) == 3 && l.Report( 3, 4, 10, 9 ) == 4, "P15cm.6b Ledger: another bot, another round: each adds one" );
	Check( l.Reporters( 3, 4, who, 4 ) == 2 && who[0] == 6 && who[1] == 10, "P15cm.6b Ledger: Reporters still lists the distinct players, not the rounds" );
	Check( l.Report( 5, 6, 2 ) == 1 && l.Report( 5, 6, 2, 0 ) == 1 && l.Report( 5, 6, 2, -4 ) == 1, "P15cm.6b Ledger: no epoch (or a negative one) is epoch 0, the earlier behaviour" );
	// P15cm.6b: the links one bot failed leaving a node in one round (the pit rule of tf_nav_world)
	l.Clear();
	int tos[8] = {};
	l.Report( 334, 336, 10, 3 );
	Check( l.LinksFailedFrom( 334, 10, 3, tos, 8 ) == 1 && tos[0] == 336, "P15cm.6b LinksFailedFrom: one failed link out of the node" );
	l.Report( 334, 335, 10, 3 );
	l.Report( 334, 332, 10, 3 );
	l.Report( 334, 332, 10, 3 );
	Check( l.LinksFailedFrom( 334, 10, 3, tos, 8 ) == 3 && tos[1] == 335 && tos[2] == 332, "P15cm.6b LinksFailedFrom: three different links, a repeat adds nothing" );
	Check( l.LinksFailedFrom( 334, 10, 4, nullptr, 0 ) == 0 && l.LinksFailedFrom( 334, 11, 3, nullptr, 0 ) == 0, "P15cm.6b LinksFailedFrom: another round or another bot: none" );
	l.Report( 335, 334, 10, 3 );
	Check( l.LinksFailedFrom( 334, 10, 3, tos, 2 ) == 3 && l.LinksFailedFrom( 335, 10, 3, nullptr, 0 ) == 1 && l.LinksFailedFrom( 7, 10, 3, nullptr, 0 ) == 0, "P15cm.6b LinksFailedFrom: maxOut limits the list, not the count; other nodes count apart" );
	Check( l.LinksFailedFrom( 334, 0, 3, nullptr, 0 ) == 0 && l.LinksFailedFrom( 334, 65, 3, nullptr, 0 ) == 0, "P15cm.6b LinksFailedFrom: a bad reporter: 0" );
}

void TestTakeoffLedge( void )
{
	const float g = 800.0f;
	Check( TakeoffAtLedge( 38.0f, 32.0f, false, g, 147.5f ) && !TakeoffAtLedge( 40.0f, 32.0f, false, g, 147.5f ), "P15cg.1 Ledge: a 32 u lip at 147.5 u/s jumps from 38 u, not from 40 u" );
	Check( Near( TakeoffProbeDistance( 14.0f, false, g, 147.5f ), 24.4f, 0.3f ) && TakeoffAtLedge( 20.0f, 14.0f, false, g, 147.5f ) && !TakeoffAtLedge( 26.0f, 14.0f, false, g, 147.5f ), "P15cg.1 Ledge: the rise of the node (14 u) gives the old, short distance" );
	Check( !TakeoffAtLedge( 0.0f, 50.0f, false, g, 147.5f ), "P15cg.1 Ledge: 50 u standing is above the 44 u reach: never" );
	Check( TakeoffAtLedge( 10.0f, 50.0f, true, g, 147.5f ) && !TakeoffAtLedge( 80.0f, 50.0f, true, g, 147.5f ), "P15cg.1 Ledge: 50 u crouch-jumped is within the 62 u reach and its distance" );
	Check( TakeoffProbeDistance( 32.0f, false, g, 68.75f ) < TakeoffProbeDistance( 32.0f, false, g, 147.5f ), "P15cg.1 Ledge: a slower bot jumps closer to the lip" );
	float h[16];
	const int n = LedgeHeights( 14.0f, false, h, 16 );
	Check( n == 8 && Near( h[0], 16.0f ) && Near( h[1], 20.0f ) && Near( h[7], 44.0f ), "P15cg.1 Ledge: the clear-probe heights are 16, 20 ... 44" );
	Check( LedgeHeights( 50.0f, false, h, 16 ) == 0 && LedgeHeights( 50.0f, true, h, 16 ) == 3, "P15cg.1 Ledge: no heights above the reach, a crouch-jump goes up to 62 (52, 56, 60)" );
}

void NavSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestPwfParse();
	TestAbilityRules();
	TestCrouchJumpStyle();	// bot-stuck-crouch-jump
	TestAirborneStuck();
	TestSearch();
	TestCoverage();
	TestNearest();
	TestFollower();
	TestBlacklist();
	TestFollowerRemaining();		// P15cg.1
	TestFollowerResume();
	TestFollowerReachBelow();
	TestFollowerCrouchJumpLanding();		// italy-balcony-waypoints
	TestBlacklistCapacity();
	TestNoProgressLedger();
	TestTakeoffLedge();
	TestLinkBlockers();
	TestFindPathLinkCost();
	TestFindPathToAny();
	TestNavLimits();	// P15cb.7
	TestPwfLimit();
	TestRealFile();
	{
		int cp = 0, cf = 0;
		TF_Climb_SelfTest( cp, cf );		// P15ci.5d: the climb plan, the learning store and the decisions (client/tf_climb_selftest.cpp)
		g_passed += cp;
		g_failed += cf;
	}
	gEngfuncs.Con_Printf( "tf_nav_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Nav_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_nav_selftest", NavSelfTest_f );
}

#endif // TF_DEV_TESTS
