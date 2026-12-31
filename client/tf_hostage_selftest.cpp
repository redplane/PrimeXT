/*
tf_hostage_selftest.cpp - tf_hostage_selftest console command (Tactical Force P15cm.1)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS / FAIL per case and a summary line.
Exercises game_shared/tf_hostage_rules.h (zones, the map filter, the killer's team, the characteristic and its model), tf_round_rules::DecideHostage (every row), the hostage rescue
mode resolution (tf_game_mode) and the Create Server / handshake / score panel / spectate mappings of mode 7.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "studio.h"
#include "filesystem_utils.h"
#include "tf_hostage_rules.h"
#include "tf_hostage_control.h"
#include "tf_hostage_lost.h"
#include "tf_hostage_follow.h"
#include "weapons/tf_speed.h"
#include "tf_hostage_ban.h"
#include "weapons/tf_weapon_registry.h"
#include "tf_hostage_memory.h"
#include "tf_loadout_choice.h"
#include "tf_round_rules.h"
#include "tf_game_mode.h"
#include "tf_create_server.h"
#include "tf_handshake.h"
#include "tf_score_panel.h"
#include "tf_spectate_rules.h"
#include "tf_name_tags.h"
#include "tf_hostage_hp.h"
#include "tf_hostage_hp_client.h"
#include "minimap_markers.h"
#include "hud_panels.h"
#include <string.h>
#include <math.h>
#include <stdio.h>
#include <vector>

namespace {

int g_passed, g_failed, g_skipped;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

using namespace tf_hostage_rules;

void TestHostageZones( void )
{
	const float mn[3] = { 0, 0, 0 }, mx[3] = { 100, 200, 50 };
	const Zone b = BrushZone( mn, mx );
	const float in[3] = { 50, 100, 25 }, edge[3] = { 100, 200, 50 }, out[3] = { 100.1f, 100, 25 }, below[3] = { 50, 100, -0.1f };
	Check( b.kind == ZoneKind::Brush && Inside( b, in ) && Inside( b, edge ) && !Inside( b, out ) && !Inside( b, below ), "P15cm.1 BrushZone: inside, on the edge (inside), outside, below" );

	const float o[3] = { 1000, -500, 64 };
	const Zone p = PointZone( o );
	const float p1[3] = { 1063.9f, -500, 64 }, p2[3] = { 1064.1f, -500, 64 }, p3[3] = { 1000, -500, 127.9f }, p4[3] = { 1000, -500, 128.1f }, p5[3] = { 936.1f, -563.9f, 0.1f };
	Check( p.kind == ZoneKind::Point && Inside( p, p1 ) && !Inside( p, p2 ) && Inside( p, p3 ) && !Inside( p, p4 ) && Inside( p, p5 ), "P15cm.1 PointZone: a 128 u box (63.9 in, 64.1 out, the height, a corner)" );

	const float s[3] = { 0, 0, 0 };
	const Zone sp = SpawnZone( s );
	const float s1[3] = { 157.4f, 0, 0 }, s2[3] = { 157.6f, 0, 0 }, s3[3] = { 0, 0, 71.9f }, s4[3] = { 0, 0, 72.1f }, s5[3] = { 120, 120, 0 };
	Check( sp.kind == ZoneKind::SpawnFallback && Inside( sp, s1 ) && !Inside( sp, s2 ) && Inside( sp, s3 ) && !Inside( sp, s4 ), "P15cm.1 SpawnZone: 4 m radius (157.4 in, 157.6 out) and the height band" );
	Check( !Inside( sp, s5 ), "P15cm.1 SpawnZone: a round zone: the box corner (120, 120) is 169.7 u away, outside" );

	Zone out6[8];
	const Zone given[2] = { b, p };
	const float spawns[3][3] = { { 0, 0, 0 }, { 500, 0, 0 }, { 0, 500, 0 } };
	int n = BuildZones( given, 2, spawns, 3, out6, 8 );
	Check( n == 2 && out6[0].kind == ZoneKind::Brush && out6[1].kind == ZoneKind::Point, "P15cm.1 BuildZones: brush and point zones given -> exactly those, no fallback" );
	n = BuildZones( nullptr, 0, spawns, 3, out6, 8 );
	Check( n == 3 && out6[0].kind == ZoneKind::SpawnFallback && out6[2].kind == ZoneKind::SpawnFallback, "P15cm.1 BuildZones: none given and 3 spawns -> 3 fallbacks (H29)" );
	Check( BuildZones( nullptr, 0, spawns, 0, out6, 8 ) == 0 && BuildZones( nullptr, 0, nullptr, 3, out6, 8 ) == 0, "P15cm.1 BuildZones: none given and no spawn -> 0" );
	Check( BuildZones( nullptr, 0, spawns, 3, out6, 2 ) == 2 && BuildZones( given, 2, spawns, 3, out6, 1 ) == 1 && BuildZones( given, 2, spawns, 3, nullptr, 8 ) == 0 && BuildZones( given, 2, spawns, 3, out6, 0 ) == 0,
		"P15cm.1 BuildZones: the cap is respected, no output buffer -> 0" );
	n = BuildZones( nullptr, 0, spawns, 3, out6, 8 );
	const float near2[3] = { 500, 100, 10 }, none[3] = { 5000, 5000, 5000 };
	Check( InsideAny( out6, n, near2 ) && !InsideAny( out6, n, none ) && !InsideAny( nullptr, 3, near2 ) && !InsideAny( out6, 0, near2 ), "P15cm.1 InsideAny: any zone, none, null, zero count" );
}

// P15cm.7c (H50): how deep a point is inside a zone, and where a leader stops
void TestZoneDepth( void )
{
	const auto Near = []( float a, float b ) { return fabsf( a - b ) < 0.05f; };
	const float mn[3] = { 0, 0, 0 }, mx[3] = { 400, 200, 50 };
	const Zone b = BrushZone( mn, mx );
	const float mid[3] = { 200, 100, 25 }, nearX[3] = { 30, 100, 25 }, nearY[3] = { 200, 190, 25 }, edge[3] = { 0, 100, 25 }, out[3] = { -1, 100, 25 }, below[3] = { 200, 100, -1 };
	Check( Near( InsideDepth( b, mid ), 100.0f ) && Near( InsideDepth( b, nearX ), 30.0f ) && Near( InsideDepth( b, nearY ), 10.0f ), "P15cm.7c InsideDepth: the horizontal distance to the nearest side (100 in the middle of a 200 wide box, 30, 10)" );
	Check( Near( InsideDepth( b, edge ), 0.0f ) && InsideDepth( b, out ) < 0.0f && InsideDepth( b, below ) < 0.0f, "P15cm.7c InsideDepth: on the edge 0, outside or below the box negative" );
	const float o[3] = { 0, 0, 0 };
	const Zone sp = SpawnZone( o );
	const float s0[3] = { 0, 0, 0 }, s1[3] = { 100, 0, 0 }, s2[3] = { 157.4f, 0, 0 }, s3[3] = { 160, 0, 0 };
	Check( Near( InsideDepth( sp, s0 ), kSpawnRescueRadius ) && Near( InsideDepth( sp, s1 ), kSpawnRescueRadius - 100.0f ) && InsideDepth( sp, s2 ) >= 0.0f && InsideDepth( sp, s2 ) < 1.0f && InsideDepth( sp, s3 ) < 0.0f,
		"P15cm.7c InsideDepth: a spawn zone is a circle (4 m in the middle, less toward the rim, negative outside)" );
	Check( Near( ZoneStopDepthFor( 1000.0f ), kZoneStopDepth ) && Near( ZoneStopDepthFor( 100.0f ), 60.0f ) && Near( ZoneStopDepthFor( 0.0f ), 0.0f ) && Near( ZoneStopDepthFor( -5.0f ), 0.0f ), "P15cm.7c ZoneStopDepthFor: 4 m for a big zone, 0.6 of the half width for a small one, 0 for none" );
	Check( Near( kZoneStopDepth, 157.48f ) && kZoneStopDepth > 3.0f * kInchesPerMeter, "P15cm.7c: a leader stops 4 m deep, more than the 3 m the followers trail behind him" );
	// the stop depth of the 128 u info zone (half width 64): 38.4 u, the middle is 64
	const float ip[3] = { 0, 0, 0 };
	const Zone info = PointZone( ip );
	const float ic[3] = { 0, 0, 0 };
	Check( InsideDepth( info, ic ) >= ZoneStopDepthFor( 64.0f ), "P15cm.7c: the middle of a small zone is always deep enough to stop in" );
}

// P15cm.7d (H51): a zone with no waypoint inside: the approach node and the leader's spot
void TestApproachNode( void )
{
	const auto Near = []( float a, float b ) { return fabsf( a - b ) < 0.05f; };
	Check( ApproachNodeOk( 100.0f, 0.0f, true ) && ApproachNodeOk( 0.0f, 0.0f, true ) && ApproachNodeOk( kApproachReach, 0.0f, true ), "P15cm.7d ApproachNodeOk: near the zone with a clear walk is a candidate (also at the reach itself and right under it)" );
	Check( !ApproachNodeOk( kApproachReach + 1.0f, 0.0f, true ) && !ApproachNodeOk( 5000.0f, 0.0f, true ), "P15cm.7d ApproachNodeOk: farther than 10 m is not" );
	Check( !ApproachNodeOk( 100.0f, 0.0f, false ), "P15cm.7d ApproachNodeOk: a wall in the way (no clear walk) is not, however near" );
	Check( ApproachNodeOk( 100.0f, kApproachRise, true ) && ApproachNodeOk( 100.0f, -kApproachRise, true ) && !ApproachNodeOk( 100.0f, kApproachRise + 1.0f, true ) && !ApproachNodeOk( 100.0f, -kApproachRise - 1.0f, true ),
		"P15cm.7d ApproachNodeOk: at most 64 u of height difference, up or down (another floor is not)" );
	Check( !ApproachNodeOk( -1.0f, 0.0f, true ), "P15cm.7d ApproachNodeOk: a negative distance is no distance" );
	Check( Near( kApproachReach, 393.7f ) && kApproachReach <= 512.0f, "P15cm.7d: the reach is 10 m, inside the 512 u of the nearest-node probe the followers use to find a node near the leader" );
	// ApproachSpot: the middle of a 128 u box, the approach node to the west (toward = -x): the spot is east of the middle (away from the approach), 0.45 of the half width
	const float mid[3] = { 1000.0f, 2000.0f, 64.0f };
	float spot[3];
	const float west[2] = { -300.0f, 0.0f };
	ApproachSpot( mid, west, 64.0f, spot );
	Check( Near( spot[0], 1000.0f + 28.8f ) && Near( spot[1], 2000.0f ) && Near( spot[2], 64.0f ), "P15cm.7d ApproachSpot: 0.45 of the half width from the middle, on the side away from the approach node" );
	const float zero[2] = { 0.0f, 0.0f };
	ApproachSpot( mid, zero, 64.0f, spot );
	Check( Near( spot[0], 1000.0f ) && Near( spot[1], 2000.0f ), "P15cm.7d ApproachSpot: no direction (the node is on the middle): the middle itself" );
	ApproachSpot( mid, west, 1000.0f, spot );
	Check( Near( spot[0], 1000.0f + kApproachSpotMax ), "P15cm.7d ApproachSpot: a big zone: at most 72 u from the middle" );
	ApproachSpot( mid, west, -4.0f, spot );
	Check( Near( spot[0], 1000.0f ), "P15cm.7d ApproachSpot: no half width: the middle" );
	// the followers stand 1.5 m (kFollowNear) behind him toward the approach: inside the 128 u box whatever the direction of the approach
	const float zmn[3] = { 936.0f, 1936.0f, 0.0f }, zmx[3] = { 1064.0f, 2064.0f, 128.0f };
	const Zone box = BrushZone( zmn, zmx );
	bool allInside = true;
	for( int k = 0; k < 16; k++ )
	{
		const float a = (float)k * 6.2831853f / 16.0f;
		const float to[2] = { 300.0f * cosf( a ), 300.0f * sinf( a ) };
		ApproachSpot( mid, to, 64.0f, spot );
		const float fol[3] = { spot[0] + cosf( a ) * kFollowNear, spot[1] + sinf( a ) * kFollowNear, 64.0f };
		allInside = allInside && Inside( box, spot ) && Inside( box, fol );
	}
	Check( allInside, "P15cm.7d ApproachSpot: in a 128 u box the leader's spot and the follower 1.5 m behind him are inside, for 16 directions of the approach" );
}

// P15cm.7d (H51): which links take one hostage at a time
void TestNarrowLink( void )
{
	NarrowFacts f = { 0, 0, false, 0.0f, 128.0f };
	Check( !NarrowLink( f ), "P15cm.7d NarrowLink: a flat, wide, plain walk link is not narrow" );
	f.flags = kLinkFlagJump;
	Check( NarrowLink( f ), "P15cm.7d NarrowLink: a jump link is" );
	f.flags = kLinkFlagDouble;
	Check( NarrowLink( f ), "P15cm.7d NarrowLink: a boost jump link is" );
	f.flags = kLinkFlagCrouchJump;
	Check( NarrowLink( f ), "P15cm.7d NarrowLink: a crouch-jump link is" );
	f.flags = 0;
	f.derived = kLinkDerivedDropBit;
	Check( NarrowLink( f ), "P15cm.7d NarrowLink: a drop link is" );
	f.derived = 0;
	f.crouch = true;
	Check( NarrowLink( f ), "P15cm.7d NarrowLink: a crouch link is" );
	f.crouch = false;
	f.rise = kNarrowRise;
	Check( NarrowLink( f ), "P15cm.7d NarrowLink: a step of 18 u up is (a hop)" );
	f.rise = -kNarrowRise;
	Check( NarrowLink( f ), "P15cm.7d NarrowLink: a step of 18 u down is (a ledge)" );
	f.rise = kNarrowRise - 0.5f;
	Check( !NarrowLink( f ), "P15cm.7d NarrowLink: a smaller step is not" );
	f.rise = 0.0f;
	f.clearWidth = kNarrowWidth - 0.5f;
	Check( NarrowLink( f ), "P15cm.7d NarrowLink: a clear width below 76 u (a door) is" );
	f.clearWidth = kNarrowWidth;
	Check( !NarrowLink( f ), "P15cm.7d NarrowLink: 76 u is wide enough for two" );
	f.clearWidth = -1.0f;
	Check( !NarrowLink( f ), "P15cm.7d NarrowLink: a width that was not measured counts as wide (only the link's own kind decides)" );
}

// P15cm.7d (H51): the ticket table: one hostage at a time, in the order they came, never a permanent wait
void TestBackAwaySpread( void )
{
	using namespace tf_hostage_memory;
	const float apart = kBackAwayApart;
	// P15cm.9 PickBackSpot: the first clear spot that keeps the distance from every other hostage; else the clear one farthest from the nearest hostage; none clear -> -1
	const BackSpot open3[3] = { { 0.0f, 0.0f, true }, { 100.0f, 0.0f, true }, { 200.0f, 0.0f, true } };
	Check( PickBackSpot( open3, 3, nullptr, 0 ) == 0, "P15cm.9 PickBackSpot: no other hostage: the first clear spot (straight away)" );
	const float near0[1][2] = { { 50.0f, 0.0f } };
	Check( PickBackSpot( open3, 3, near0, 1 ) == 2, "P15cm.9 PickBackSpot: a hostage next to the first spots: the first spot 2 m or more from it (index 2, 150 u)" );
	const float far0[1][2] = { { -( apart + 0.5f ), 0.0f } };
	Check( PickBackSpot( open3, 3, far0, 1 ) == 0, "P15cm.9 PickBackSpot: a hostage just over 2 m from the first spot: it counts as apart" );
	const float inside0[1][2] = { { -( apart - 5.0f ), 0.0f } };
	Check( PickBackSpot( open3, 3, inside0, 1 ) == 1, "P15cm.9 PickBackSpot: a hostage just under 2 m from the first spot: the next spot (100 u further) is taken" );
	const BackSpot blocked[3] = { { 0.0f, 0.0f, false }, { 100.0f, 0.0f, true }, { 200.0f, 0.0f, false } };
	Check( PickBackSpot( blocked, 3, nullptr, 0 ) == 1, "P15cm.9 PickBackSpot: a spot the hull cannot walk to is skipped" );
	const BackSpot none[2] = { { 0.0f, 0.0f, false }, { 5.0f, 0.0f, false } };
	Check( PickBackSpot( none, 2, nullptr, 0 ) == -1, "P15cm.9 PickBackSpot: no clear spot: -1" );
	Check( PickBackSpot( nullptr, 0, nullptr, 0 ) == -1, "P15cm.9 PickBackSpot: no candidates: -1" );
	const float crowd[3][2] = { { 0.0f, 0.0f }, { 100.0f, 0.0f }, { 200.0f, 10.0f } };
	Check( PickBackSpot( open3, 3, crowd, 3 ) == 2, "P15cm.9 PickBackSpot: every spot too close: the one farthest from the nearest hostage (index 2 is 10 u away, index 0 and 1 are 0)" );
	const BackSpot tie[2] = { { 0.0f, 0.0f, true }, { 0.0f, 50.0f, true } };
	const float mid[1][2] = { { 0.0f, 25.0f } };
	Check( PickBackSpot( tie, 2, mid, 1 ) == 0, "P15cm.9 PickBackSpot: equal distances: the first (straight away) wins" );
	// BackAwayGivesUp: a bounded number of walks per episode
	Check( !BackAwayGivesUp( 0 ) && !BackAwayGivesUp( kBackAwayMaxTries - 1 ), "P15cm.9 BackAwayGivesUp: below the limit it keeps trying" );
	Check( BackAwayGivesUp( kBackAwayMaxTries ) && BackAwayGivesUp( kBackAwayMaxTries + 5 ), "P15cm.9 BackAwayGivesUp: at the limit and beyond it gives up" );
	Check( kBackAwayMaxTries == 3 && kBackAwayApart > 78.0f && kBackAwayApart < 80.0f && kBackAwayResetS == 8.0f && kBackAwayDirs == 7, "P15cm.9 back-away constants: 3 walks, 2 m apart, 8 s reset, 7 directions" );
	// the H30 to H32 constants are unchanged
	Check( kRefuseChance == 0.50f && kRefuseBackAway == 5.0f * 39.37f && kBackAwayDist == 3.0f * 39.37f && kBackAwayGap == 2.0f, "P15cm.9: the H32 refusal chance, 5 m trigger, 3 m walk and 2 s gap are unchanged" );
}

void TestLinkTurns( void )
{
	LinkTurns t;
	Check( t.Request( 1, 2, 10, 0.0f, 0.0f ) == Turn::Go && t.Holder( 1, 2, 0.0f ) == 10, "P15cm.7d LinkTurns: the first to ask holds the ticket" );
	Check( t.Request( 1, 2, 10, 0.1f, 0.0f ) == Turn::Go, "P15cm.7d LinkTurns: the holder asking again keeps it" );
	Check( t.Request( 1, 2, 11, 0.2f, 0.0f ) == Turn::Wait && t.Request( 1, 2, 12, 0.25f, 0.0f ) == Turn::Wait && t.Queued( 1, 2, 0.25f ) == 2, "P15cm.7d LinkTurns: the next two wait, both queued" );
	Check( t.Request( 3, 4, 11, 0.3f, 0.0f ) == Turn::Go && t.Holder( 3, 4, 0.3f ) == 11, "P15cm.7d LinkTurns: another link has its own ticket (11 holds 3 -> 4 while he waits for 1 -> 2)" );
	t.Release( 3, 4, 11 );
	Check( t.Holder( 3, 4, 0.3f ) == 0, "P15cm.7d LinkTurns: a released ticket is free at once" );
	t.Request( 1, 2, 10, 0.3f, 0.0f );
	t.Release( 1, 2, 10 );
	Check( t.Holder( 1, 2, 0.3f ) == 0, "P15cm.7d LinkTurns: the holder across gives it back" );
	// the order: 12 asked after 11, so 11 goes first even when 12 asks first now
	t.Request( 1, 2, 11, 0.35f, 0.1f );
	Check( t.Request( 1, 2, 12, 0.36f, 0.1f ) == Turn::Wait || t.Holder( 1, 2, 0.36f ) == 11, "P15cm.7d LinkTurns: the queue is first come first served (12 does not jump 11)" );
	t.Clear();
	t.Request( 1, 2, 11, 1.0f, 0.0f );
	t.Request( 1, 2, 12, 1.0f, 0.0f );
	t.Release( 1, 2, 11 );
	Check( t.Request( 1, 2, 12, 1.1f, 0.1f ) == Turn::Go && t.Holder( 1, 2, 1.1f ) == 12, "P15cm.7d LinkTurns: when the holder is across, the one waiting goes" );
	// a holder that stops asking loses the ticket after kTurnGrace
	t.Clear();
	t.Request( 1, 2, 10, 0.0f, 0.0f );
	Check( t.Request( 1, 2, 11, kTurnGrace - 0.05f, 0.0f ) == Turn::Wait, "P15cm.7d LinkTurns: inside the grace the holder still holds it" );
	Check( t.Request( 1, 2, 11, kTurnGrace + 0.2f, 0.0f ) == Turn::Go && t.Holder( 1, 2, kTurnGrace + 0.2f ) == 11, "P15cm.7d LinkTurns: a holder that is not heard from for 0.75 s (dead, stuck, no longer following) loses it" );
	// the holder asks every think and still loses it after kTurnHoldMax
	t.Clear();
	bool lost = false;
	for( float now = 0.0f; now < kTurnHoldMax + 1.0f; now += 0.1f )
	{
		t.Request( 1, 2, 10, now, 0.0f );
		if( t.Request( 1, 2, 11, now + 0.01f, 0.0f ) == Turn::Go )
		{
			lost = now >= kTurnHoldMax - 0.01f;
			break;
		}
	}
	Check( lost, "P15cm.7d LinkTurns: a holder that holds it for 6 s (stuck on the link) loses it" );
	// a hostage that waited 8 s goes anyway
	t.Clear();
	t.Request( 1, 2, 10, 0.0f, 0.0f );
	Check( t.Request( 1, 2, 11, 0.5f, 0.0f ) == Turn::Wait && t.Request( 1, 2, 11, 0.6f, kTurnWaitMax - 0.1f ) == Turn::Wait && t.Request( 1, 2, 11, 0.7f, kTurnWaitMax ) == Turn::Go, "P15cm.7d LinkTurns: waited 8 s: it goes" );
	// a waiter that left the queue is dropped after the grace
	t.Clear();
	t.Request( 1, 2, 10, 0.0f, 0.0f );
	t.Request( 1, 2, 11, 0.1f, 0.0f );
	t.Request( 1, 2, 12, 0.1f, 0.0f );
	t.Request( 1, 2, 10, 0.5f, 0.0f );
	t.Request( 1, 2, 12, 0.5f, 0.0f );		// 11 stopped asking (he left)
	t.Release( 1, 2, 10 );
	Check( t.Request( 1, 2, 12, 1.0f, 0.5f ) == Turn::Go, "P15cm.7d LinkTurns: a waiter that stopped asking does not keep the others back" );
	// bad input and a full table
	LinkTurns u;
	Check( u.Request( 1, 2, 0, 0.0f, 0.0f ) == Turn::Go && u.Request( 1, 2, -3, 0.0f, 0.0f ) == Turn::Go && u.Holder( 1, 2, 0.0f ) == 0, "P15cm.7d LinkTurns: no entity (0 or less): no rule, no ticket" );
	for( int i = 0; i < kTurnLinks; i++ )
		u.Request( 100 + i, 200 + i, 50 + i, 0.0f, 0.0f );
	Check( u.Request( 900, 901, 99, 0.1f, 0.0f ) == Turn::Go, "P15cm.7d LinkTurns: every slot busy: the new link gets no rule (go) rather than a wrong wait" );
	Check( u.Request( 900, 901, 99, 5.0f, 0.0f ) == Turn::Go && u.Holder( 900, 901, 5.0f ) == 99, "P15cm.7d LinkTurns: a lapsed slot is reused for the new link" );
	// more waiters than the queue holds: the one that finds the link free goes
	LinkTurns w;
	w.Request( 1, 2, 10, 0.0f, 0.0f );
	for( int i = 0; i < kTurnQueue; i++ )
		w.Request( 1, 2, 20 + i, 0.1f, 0.0f );
	Check( w.Request( 1, 2, 99, 0.2f, 0.0f ) == Turn::Wait, "P15cm.7d LinkTurns: the queue is full and the link is held: wait" );
	w.Release( 1, 2, 10 );
	Check( w.Request( 1, 2, 99, 0.3f, 0.0f ) == Turn::Go, "P15cm.7d LinkTurns: the queue is full and the link is free: go" );
	w.Release( 7, 8, 1 );		// an unknown link: nothing happens
	Check( w.Queued( 7, 8, 0.0f ) == 0 && w.Holder( 7, 8, 0.0f ) == 0, "P15cm.7d LinkTurns: an unknown link has no holder and no queue" );
	Check( TurnName( Turn::Go )[0] == 'g' && TurnName( Turn::Wait )[0] == 'w' && TurnName( (Turn)9 )[0] == 0, "P15cm.7d TurnName: go, wait, nothing for a bad value" );
}

void TestHostageFilter( void )
{
	Check( IsHostageClass( "hostage_entity" ) && IsHostageClass( "FUNC_HOSTAGE_RESCUE" ) && IsHostageClass( "Info_Hostage_Rescue" ), "P15cm.1 IsHostageClass: the three classes, any case" );
	Check( !IsHostageClass( "hostage_entityx" ) && !IsHostageClass( "hostage" ) && !IsHostageClass( "" ) && !IsHostageClass( nullptr ) && !IsHostageClass( "monster_scientist" ), "P15cm.1 IsHostageClass: a longer name, empty, nullptr, a scientist are not" );
	Check( ShouldRemove( "hostage_entity", "cs_office", false ) && ShouldRemove( "func_hostage_rescue", "de_x", false ) && ShouldRemove( "info_hostage_rescue", nullptr, false ), "P15cm.1 ShouldRemove: a hostage class outside hostage rescue is refused" );
	Check( !ShouldRemove( "hostage_entity", "cs_office", true ) && !ShouldRemove( "func_hostage_rescue", "cs_office", true ) && !ShouldRemove( "weapon_ak47", "cs_office", false ) && !ShouldRemove( nullptr, "x", false ),
		"P15cm.1 ShouldRemove: kept in hostage rescue; other classes are not its business" );
	Check( IsScientistOnCsMap( "monster_scientist", "cs_office" ) && IsScientistOnCsMap( "MONSTER_SCIENTIST", "CS_Italy" ) && !IsScientistOnCsMap( "monster_scientist", "de_dust2" ) && !IsScientistOnCsMap( "monster_scientist", nullptr )
		&& !IsScientistOnCsMap( "monster_barney", "cs_office" ) && !IsScientistOnCsMap( nullptr, "cs_office" ), "P15cm.1 IsScientistOnCsMap: only a scientist on a cs_ map" );
	Check( ReplaceScientist( "monster_scientist", "cs_office", true ) && !ReplaceScientist( "monster_scientist", "cs_office", false ) && !ReplaceScientist( "monster_scientist", "de_x", true ),
		"P15cm.1 ReplaceScientist: only a cs_ scientist in hostage rescue becomes a hostage (H4); elsewhere the HL filter removes it" );
}

void TestHostageKiller( void )
{
	using tf_round_rules::HostageKiller;
	Check( KillerOf( 1 ) == HostageKiller::Rebel && KillerOf( 2 ) == HostageKiller::SpecialForce && KillerOf( 0 ) == HostageKiller::None && KillerOf( 3 ) == HostageKiller::None && KillerOf( -1 ) == HostageKiller::None,
		"P15cm.1 KillerOf: Rebel, Special Force; unassigned, spectator, -1 are the world" );
}

void TestHostageTrait( void )
{
	Trait t = Trait::Neutral;
	Check( TraitFromName( "coward", t ) && t == Trait::Coward && TraitFromName( "BRAVE", t ) && t == Trait::Brave && TraitFromName( "Neutral", t ) && t == Trait::Neutral, "P15cm.1 TraitFromName: the three names, any case" );
	t = Trait::Brave;
	Check( !TraitFromName( "random", t ) && !TraitFromName( "", t ) && !TraitFromName( nullptr, t ) && !TraitFromName( "cowardly", t ) && t == Trait::Brave, "P15cm.1 TraitFromName: random, empty, nullptr, a longer word -> false, out untouched" );
	Check( !strcmp( TraitName( Trait::Coward ), "coward" ) && !strcmp( TraitName( Trait::Neutral ), "neutral" ) && !strcmp( TraitName( Trait::Brave ), "brave" ) && TraitName( Trait::Count )[0] == 0, "P15cm.1 TraitName: exact strings, out of range empty" );
	// P15cq.2 (H66): two variants per characteristic: the coward the EP1 workers, the neutral and the brave the CSO mechanic and salesman
	Check( ModelVariants( Trait::Coward ) == 2 && ModelVariants( Trait::Neutral ) == 2 && ModelVariants( Trait::Brave ) == 2 && ModelVariants( Trait::Count ) == 0, "P15cq.2 ModelVariants: 2 / 2 / 2, none for an invalid trait" );
	Check( !strcmp( ModelFor( Trait::Coward, 0 ), "models/npc/hostage/coward_a.mdl" ) && !strcmp( ModelFor( Trait::Coward, 1 ), "models/npc/hostage/coward_c.mdl" )
		&& !strcmp( ModelFor( Trait::Neutral, 0 ), "models/npc/hostage/calm_a.mdl" ) && !strcmp( ModelFor( Trait::Neutral, 1 ), "models/npc/hostage/calm_b.mdl" )
		&& !strcmp( ModelFor( Trait::Brave, 0 ), "models/npc/hostage/calm_a.mdl" ) && !strcmp( ModelFor( Trait::Brave, 1 ), "models/npc/hostage/calm_b.mdl" ), "P15cq.2 ModelFor: the two coward paths, the two calm paths for neutral and brave" );
	Check( !strcmp( ModelFor( Trait::Coward, -1 ), ModelFor( Trait::Coward, 0 )) && !strcmp( ModelFor( Trait::Coward, 99 ), ModelFor( Trait::Coward, 1 )) && !strcmp( ModelFor( Trait::Brave, -5 ), ModelFor( Trait::Brave, 0 )), "P15cq.2 ModelFor: an out-of-range variant is clamped" );
	bool paths = ModelFor( Trait::Count, 0 ) != nullptr && ModelPathCount() == 4 && ModelPathAt( -1 ) == nullptr && ModelPathAt( 4 ) == nullptr;
	for( int a = 0; a < ModelPathCount(); a++ )
	{
		paths = paths && ModelPathAt( a ) != nullptr && !strstr( ModelPathAt( a ), "brave" ) && !strstr( ModelPathAt( a ), "neutral" );
		for( int b = a + 1; b < ModelPathCount(); b++ )
			paths = paths && strcmp( ModelPathAt( a ), ModelPathAt( b )) != 0;
	}
	for( int t = 0; t < (int)Trait::Count; t++ )
		for( int v = 0; v < ModelVariants( (Trait)t ); v++ )
		{
			bool listed = false;
			for( int a = 0; a < ModelPathCount(); a++ )
				listed = listed || !strcmp( ModelPathAt( a ), ModelFor( (Trait)t, v ));
			paths = paths && listed;
		}
	Check( paths, "P15cq.2 ModelPathAt: four distinct paths, every ModelFor result is one of them, never null, no trait word brave / neutral in a path" );
}

void TestDecideHostage( void )
{
	using namespace tf_round_rules;
	auto is = []( const Decision &d, Winner w, Why y ) { return d.winner == w && d.why == y; };
	const Counts alive = { 3, 3, 0, 3, 3, 0 };	// rebels, rebelsAlive, rebelsDead, sf, sfAlive, sfDead
	const Counts none = {};
	const HostageKiller N = HostageKiller::None, R = HostageKiller::Rebel, S = HostageKiller::SpecialForce;
	const HostageCounts four = { 4, 4, 0, 0, N };	// total, alive, rescued, dead, last killer (lastKilledLed defaults to false)

	Check( is( DecideHostage( none, four, true, true ), Winner::None, Why::None ), "P15cm.1 DecideHostage: nobody on a team -> no decision (also with the clock out)" );
	const Counts onlySf = { 0, 0, 0, 2, 2, 0 };
	Check( is( DecideHostage( onlySf, four, false, false ), Winner::None, Why::None ) && is( DecideHostage( onlySf, four, true, false ), Winner::None, Why::None ), "P15cm.1 DecideHostage: the one-team rule off and a team with no player -> no decision" );
	Check( is( DecideHostage( onlySf, four, true, true ), Winner::Rebel, Why::HostagesNotRescued ), "P15cm.1 DecideHostage: the one-team rule on, the clock out with hostages alive -> Rebel / hostages-not-rescued" );

	// total 0: a map with no hostage is an elimination round (H1)
	const HostageCounts noHostage = { 0, 0, 0, 0, N };
	const Counts rebelsDead = { 3, 0, 3, 3, 3, 0 }, sfDead = { 3, 3, 0, 3, 0, 3 };
	Check( is( DecideHostage( rebelsDead, noHostage, false, true ), Winner::SpecialForce, Why::RebelsEliminated ) && is( DecideHostage( sfDead, noHostage, false, true ), Winner::Rebel, Why::SfEliminated )
		&& is( DecideHostage( alive, noHostage, true, true ), Winner::Draw, Why::TimeUp ) && is( DecideHostage( alive, noHostage, false, true ), Winner::None, Why::None ), "P15cm.1 DecideHostage: no hostage on the map -> the elimination answers (H1)" );

	// (a) every hostage dead: the last killer's team loses
	const HostageCounts deadR = { 4, 0, 0, 4, R }, deadS = { 4, 0, 0, 4, S }, deadW = { 4, 0, 0, 4, N };
	Check( is( DecideHostage( alive, deadR, false, true ), Winner::SpecialForce, Why::LastHostageKilled ), "P15cm.1 DecideHostage (a): the last hostage killed by a Rebel -> Special Force wins (the Rebels lose)" );
	Check( is( DecideHostage( alive, deadS, false, true ), Winner::Rebel, Why::LastHostageKilled ), "P15cm.1 DecideHostage (a): the last hostage killed by Special Force -> Rebels win" );
	Check( is( DecideHostage( alive, deadW, false, true ), Winner::Draw, Why::HostagesDead ), "P15cm.1 DecideHostage (a): the last hostage killed by the world -> draw / hostages-dead" );
	Check( is( DecideHostage( rebelsDead, deadR, false, true ), Winner::SpecialForce, Why::LastHostageKilled ) && is( DecideHostage( sfDead, deadR, false, true ), Winner::SpecialForce, Why::LastHostageKilled ),
		"P15cm.1 DecideHostage: (a) is decided before (c) and (d): the hostage rule wins in the same frame" );
	Check( is( DecideHostage( alive, deadR, true, true ), Winner::SpecialForce, Why::LastHostageKilled ), "P15cm.1 DecideHostage: (a) with the clock out in the same frame is still (a)" );
	const HostageCounts mixed = { 4, 0, 2, 2, R };	// 2 rescued, 2 dead: every hostage is decided, not every one is dead
	Check( is( DecideHostage( alive, mixed, false, true ), Winner::SpecialForce, Why::HostagesRescued ), "P15cm.1 DecideHostage (b): 2 rescued and 2 dead (the last killed by a Rebel) -> Special Force / hostages-rescued, not (a)" );

	// P15cq.4 (H60): the last hostage killed by a Rebel while a Special Force member led it -> the Rebels win
	const HostageCounts deadRLed = { 4, 0, 0, 4, R, true }, deadSLed = { 4, 0, 0, 4, S, true }, deadWLed = { 4, 0, 0, 4, N, true };
	Check( is( DecideHostage( alive, deadRLed, false, true ), Winner::Rebel, Why::LastHostageKilled ), "P15cq.4 DecideHostage (a): the last hostage killed by a Rebel while led by Special Force -> Rebel / last-hostage-killed (H60)" );
	Check( is( DecideHostage( alive, deadRLed, true, true ), Winner::Rebel, Why::LastHostageKilled ), "P15cq.4 DecideHostage (a): the same with the clock out in that frame -> Rebel" );
	Check( is( DecideHostage( sfDead, deadRLed, false, true ), Winner::Rebel, Why::LastHostageKilled ) && is( DecideHostage( rebelsDead, deadRLed, false, true ), Winner::Rebel, Why::LastHostageKilled ),
		"P15cq.4 DecideHostage (a): with every Special Force dead in that frame -> Rebel; with every Rebel dead -> Rebel (row (a) before (c))" );
	Check( is( DecideHostage( alive, deadSLed, false, true ), Winner::Rebel, Why::LastHostageKilled ), "P15cq.4 DecideHostage (a): a Special Force killer while led -> Rebel (as before)" );
	Check( is( DecideHostage( alive, deadWLed, false, true ), Winner::Draw, Why::HostagesDead ), "P15cq.4 DecideHostage (a): the world, led -> draw / hostages-dead" );
	Check( is( DecideHostage( alive, { 4, 0, 2, 2, R, true }, false, true ), Winner::SpecialForce, Why::HostagesRescued ), "P15cq.4 DecideHostage (b): 2 rescued and 2 dead, the last killed by a Rebel while led -> Special Force / hostages-rescued (H26, H61)" );
	Check( is( DecideHostage( alive, { 4, 1, 0, 3, R, true }, false, true ), Winner::None, Why::None ), "P15cq.4 DecideHostage: lastKilledLed with a hostage alive -> the round goes on" );

	// (b) every living hostage rescued, at least one rescued
	const HostageCounts rescuedAll = { 4, 0, 4, 0, N }, rescuedSome = { 4, 0, 1, 3, S };
	Check( is( DecideHostage( alive, rescuedAll, false, true ), Winner::SpecialForce, Why::HostagesRescued ) && is( DecideHostage( alive, rescuedSome, false, true ), Winner::SpecialForce, Why::HostagesRescued ),
		"P15cm.1 DecideHostage (b): every hostage rescued, or one rescued and the others dead -> Special Force / hostages-rescued while the Rebels live" );
	Check( is( DecideHostage( rebelsDead, rescuedAll, false, true ), Winner::SpecialForce, Why::HostagesRescued ) && is( DecideHostage( sfDead, rescuedAll, false, true ), Winner::SpecialForce, Why::HostagesRescued ),
		"P15cm.1 DecideHostage (b): the rescue is decided before (c) and (d), also when Special Force is wiped out in the same frame" );
	const HostageCounts oneAlive = { 4, 1, 3, 0, N };
	Check( is( DecideHostage( alive, oneAlive, false, true ), Winner::None, Why::None ), "P15cm.1 DecideHostage (b): a hostage still alive -> the round goes on" );

	// (c), (d): the elimination rows while hostages live
	Check( is( DecideHostage( rebelsDead, four, false, true ), Winner::SpecialForce, Why::RebelsEliminated ), "P15cm.1 DecideHostage (c): every Rebel dead, hostages alive -> Special Force / rebels-eliminated" );
	Check( is( DecideHostage( sfDead, four, false, true ), Winner::Rebel, Why::SfEliminated ), "P15cm.1 DecideHostage (d): every Special Force dead, hostages alive -> Rebel / sf-eliminated" );
	const Counts allDead = { 3, 0, 3, 3, 0, 3 };
	Check( is( DecideHostage( allDead, four, false, true ), Winner::Draw, Why::AllDead ), "P15cm.1 DecideHostage: both teams dead, hostages alive -> draw / all-dead" );

	// (e) the clock: any living hostage not rescued at time 0 means the Rebels win, whatever share was rescued (human 2026-12-26)
	Check( is( DecideHostage( alive, four, true, true ), Winner::Rebel, Why::HostagesNotRescued ) && is( DecideHostage( alive, four, false, true ), Winner::None, Why::None ), "P15cm.1 DecideHostage (e): the clock out with 4 hostages alive -> Rebel / hostages-not-rescued; before the clock nothing" );
	Check( is( DecideHostage( alive, oneAlive, true, true ), Winner::Rebel, Why::HostagesNotRescued ), "P15cm.1 DecideHostage (e): 3 of 4 rescued and one alive at time 0 -> still Rebel (no majority rule)" );
	// the clock out with no hostage alive and not all decided cannot happen: with nobody alive, every hostage was rescued (b) or killed (a), and those end the round before the clock matters. Never a draw.
	bool neverDraw = true;
	for( int rescued = 0; rescued <= 4; rescued++ )
		for( int k = 0; k < 3; k++ )
			for( int led = 0; led < 2; led++ )
			{
				const HostageCounts h = { 4, 0, rescued, 4 - rescued, k == 0 ? N : ( k == 1 ? R : S ), led != 0 };
				const Decision d = DecideHostage( alive, h, true, true );
				neverDraw = neverDraw && ( ( d.winner == Winner::Draw ) == ( rescued == 0 && k == 0 ));	// only the world killing every hostage (a) is a draw
			}
	Check( neverDraw, "P15cm.1 DecideHostage: the clock out with no hostage alive is decided by (a) or (b), never a time-up draw (only the world killing every hostage draws)" );
	Check( is( DecideHostage( alive, { 4, 0, 2, 2, N }, true, true ), Winner::SpecialForce, Why::HostagesRescued ) && is( DecideHostage( alive, { 4, 0, 0, 4, S }, true, true ), Winner::Rebel, Why::LastHostageKilled ),
		"P15cm.1 DecideHostage: 2 rescued and 2 dead at time 0 -> Special Force (b); all dead by Special Force at time 0 -> Rebel (a)" );

	Check( !strcmp( WhyName( Why::HostagesRescued ), "hostages-rescued" ) && !strcmp( WhyName( Why::HostagesNotRescued ), "hostages-not-rescued" ) && !strcmp( WhyName( Why::LastHostageKilled ), "last-hostage-killed" )
		&& !strcmp( WhyName( Why::HostagesDead ), "hostages-dead" ) && WhyName( (Why)40 )[0] == 0, "P15cm.1 WhyName: the four hostage reasons, past the end is empty" );
	// the older deciders never return a hostage reason
	bool never = true;
	for( int a = 0; a < 4; a++ )
		for( int b = 0; b < 4; b++ )
			for( int k = 0; k < 2; k++ )
			{
				const Counts c = { 2, a % 3, 2 - a % 3, 2, b % 3, 2 - b % 3 };
				const BombState bs = { false, false, false };
				const Decision d[2] = { DecideElimination( c, k != 0, true ), Decide( c, bs, k != 0, true ) };
				for( const Decision &x : d )
					never = never && x.why != Why::HostagesRescued && x.why != Why::HostagesNotRescued && x.why != Why::LastHostageKilled && x.why != Why::HostagesDead;
			}
	Check( never, "P15cm.1 the elimination and bomb deciders never return a hostage reason" );
}

void TestHostageMode( void )
{
	using namespace tf_game_mode;
	Mode m = Mode::Classic;
	bool known = false;
	bool ok = FromSetting( "hostage", m, known ) && known && m == Mode::HostageRescue;
	m = Mode::Classic; known = false;
	ok = ok && FromSetting( " HR ", m, known ) && known && m == Mode::HostageRescue;
	m = Mode::Classic; known = false;
	ok = ok && FromSetting( "Rescue", m, known ) && known && m == Mode::HostageRescue;
	Check( ok, "P15cm.1 FromSetting: hostage, HR, Rescue -> HostageRescue (known, spaces and case ignored)" );
	Missing missing = Missing::Escape;
	Check( FromMapName( "cs_office", missing ) == Mode::HostageRescue && missing == Missing::None && FromMapName( "CS_Italy", missing ) == Mode::HostageRescue, "P15cm.1 FromMapName: cs_ -> HostageRescue, nothing missing" );
	Resolution r = Resolve( "", "cs_x", true );
	Check( r.mode == Mode::HostageRescue && r.source == Source::Prefix && r.missing == Missing::None && !r.spDowngraded && !r.ghost, "P15cm.1 Resolve: undefined on cs_x -> HostageRescue / prefix" );
	r = Resolve( "auto", "cs_x", true );
	Check( r.mode == Mode::HostageRescue && r.source == Source::Prefix, "P15cm.1 Resolve: auto on cs_x -> HostageRescue / prefix" );
	r = Resolve( "hostage", "de_x", true );
	Check( r.mode == Mode::HostageRescue && r.source == Source::Setting, "P15cm.1 Resolve: tf_mode hostage on de_x -> HostageRescue / setting (H1)" );
	r = Resolve( "rescue", "fy_x", true );
	Check( r.mode == Mode::HostageRescue && r.source == Source::Setting, "P15cm.1 Resolve: tf_mode rescue on fy_x -> HostageRescue / setting" );
	r = Resolve( "ghost", "cs_x", true );
	Check( r.mode == Mode::HostageRescue && r.ghost && !r.ghostRefused, "P15cm.1 Resolve: Ghost on cs_x -> HostageRescue with the Rebels as ghosts (H2)" );
	r = Resolve( "", "cs_x", false );
	Check( r.mode == Mode::Classic && r.spDowngraded && r.requested == Mode::HostageRescue, "P15cm.1 Resolve: single-player cs_x -> Classic, downgraded, requested HostageRescue (H3)" );
	r = Resolve( "hostage", "de_x", false );
	Check( r.mode == Mode::Classic && r.spDowngraded && r.requested == Mode::HostageRescue, "P15cm.1 Resolve: single-player tf_mode hostage -> Classic, downgraded" );
	r = Resolve( "tdm", "cs_x", true );
	Check( r.mode == Mode::TeamDeathmatch, "P15cm.1 Resolve: Team Deathmatch on cs_x stays Team Deathmatch (the hostages are removed there)" );
	r = Resolve( "zombie", "cs_x", true, true );
	Check( r.mode == Mode::Zombie, "P15cm.1 Resolve: Zombie on cs_x stays Zombie" );
	Check( !strcmp( Name( Mode::HostageRescue ), "hostage-rescue" ) && (int)Mode::HostageRescue == 7, "P15cm.1 Name: hostage-rescue, wire value 7" );
	Check( HasTeams( Mode::HostageRescue ) && PlaysTeamRounds( Mode::HostageRescue ) && KeepsHostages( Mode::HostageRescue ) && !KeepsBombSites( Mode::HostageRescue ), "P15cm.1 HasTeams, PlaysTeamRounds, KeepsHostages of HostageRescue" );
	bool others = !KeepsHostages( Mode::Classic ) && !KeepsHostages( Mode::BombDefuse ) && !KeepsHostages( Mode::TeamDeathmatch ) && !KeepsHostages( Mode::FreeForAll ) && !KeepsHostages( Mode::Elimination )
		&& !KeepsHostages( Mode::VipAssassination ) && !KeepsHostages( Mode::Zombie ) && !KeepsHostages( (Mode)9 );
	Check( others, "P15cm.1 KeepsHostages: no other mode" );

	Check( tf_create_server::DefaultPlayFor( "cs_office" ) == tf_create_server::DefaultPlay::TeamRounds, "P15cm.1 DefaultPlayFor: cs_ is still listed as team rounds (H2)" );
	Check( tf_handshake::GameplayFor( Mode::HostageRescue ) == tf_handshake::Gameplay::TeamRounds, "P15cm.1 GameplayFor: HostageRescue -> team rounds, no new handshake key" );
	Check( tf_score_panel::PanelFor( 7, 1, true, false ) == tf_score_panel::Panel::Teams && tf_score_panel::PanelFor( 7, 2, true, false ) == tf_score_panel::Panel::Teams && tf_score_panel::PanelFor( 7, 0, true, false ) == tf_score_panel::Panel::None
		&& tf_score_panel::PanelFor( 7, 2, false, false ) == tf_score_panel::Panel::None && tf_score_panel::MiddleNumber( 7, 9 ) == 9, "P15cm.1 PanelFor mode 7: the team frames as the other team rounds, nothing in single-player; the best-of number shows" );
	Check( tf_spectate_rules::Applies( Mode::HostageRescue ), "P15cm.1 spectate Applies: HostageRescue" );
	Check( tf_name_tags::HudAllows( true, false, false, false, false, 0.0f, 7, 8 ) && !tf_name_tags::HudAllows( true, false, false, false, false, 0.0f, 8, 8 ), "P15cm.1 name tags: shown in mode 7 (a team mode), an unknown mode 8 still off" );
}
// ---- P15cm.2: the hostage NPC ----

void TestHostageTraits( void )
{
	Trait t = Trait::Neutral;
	bool random = true;
	Check( TraitFromKey( "coward", t, random ) && !random && t == Trait::Coward && TraitFromKey( "BRAVE", t, random ) && !random && t == Trait::Brave && TraitFromKey( "Neutral", t, random ) && !random && t == Trait::Neutral,
		"P15cm.2 TraitFromKey: the three names, any case, not random" );
	t = Trait::Brave;
	Check( TraitFromKey( "random", t, random ) && random && TraitFromKey( "", t, random ) && random && TraitFromKey( nullptr, t, random ) && random && t == Trait::Brave, "P15cm.2 TraitFromKey: random, empty, nullptr -> random (out untouched)" );
	Check( !TraitFromKey( "hero", t, random ) && !random && t == Trait::Brave, "P15cm.2 TraitFromKey: an unknown word -> false, out untouched" );
	Check( DrawTrait( 0.0f ) == Trait::Coward && DrawTrait( 0.333f ) == Trait::Coward && DrawTrait( 0.334f ) == Trait::Neutral && DrawTrait( 0.666f ) == Trait::Neutral && DrawTrait( 0.667f ) == Trait::Brave
		&& DrawTrait( 0.9999f ) == Trait::Brave && DrawTrait( -1.0f ) == Trait::Coward && DrawTrait( 2.0f ) == Trait::Brave, "P15cm.2 DrawTrait: the thirds at 0, 0.333, 0.334, 0.666, 0.667, 0.9999 and out of range" );
	int n[3] = {};
	for( int i = 0; i < 30000; i++ )
		n[(int)DrawTrait( ( i + 0.5f ) / 30000.0f )]++;
	Check( n[0] == 10000 && n[1] == 10000 && n[2] == 10000, "P15cm.2 DrawTrait: 30 000 evenly spaced rolls give exactly one third each (H14)" );
}

void TestHostageSees( void )
{
	Check( SeesFor( 500.0f, true, true, false, 100.0f, -100.0f ), "P15cm.2 SeesFor: alive, in line of sight, 500 u, never announced -> sees" );
	Check( !SeesFor( 500.0f, true, false, false, 100.0f, -100.0f ), "P15cm.2 SeesFor: a dead player is not seen" );
	Check( !SeesFor( 500.0f, true, true, true, 100.0f, -100.0f ), "P15cm.2 SeesFor: a ghost is never seen (H9)" );
	Check( !SeesFor( 500.0f, false, true, false, 100.0f, -100.0f ), "P15cm.2 SeesFor: no line of sight, not seen" );
	Check( SeesFor( 984.2f, true, true, false, 100.0f, -100.0f ) && !SeesFor( 984.3f, true, true, false, 100.0f, -100.0f ), "P15cm.2 SeesFor: 25 m = 984.25 u (984.2 in, 984.3 out)" );
	Check( !SeesFor( 500.0f, true, true, false, 100.0f, 90.1f ) && SeesFor( 500.0f, true, true, false, 100.0f, 90.0f ) && SeesFor( 500.0f, true, true, false, 100.0f, 80.0f ), "P15cm.2 SeesFor: once per player per 10 s (9.9 s no, 10.0 s yes)" );
}

void TestHostageAim( void )
{
	const HeldKind all[] = { HeldKind::None, HeldKind::Gun, HeldKind::Melee, HeldKind::Grenade, HeldKind::Shield, HeldKind::Other };
	bool onlyGun = true;
	for( HeldKind k : all )
		onlyGun = onlyGun && ( AimCounts( k, true, 300.0f, 2.0f, true ) == ( k == HeldKind::Gun ));
	Check( onlyGun, "P15cm.2 AimCounts: only a gun counts (none, knife, grenade, shield, C4 / tools do not)" );
	Check( AimCounts( HeldKind::Gun, true, 590.5f, 0.0f, true ) && !AimCounts( HeldKind::Gun, true, 590.6f, 0.0f, true ), "P15cm.2 AimCounts: 15 m = 590.55 u (590.5 in, 590.6 out)" );
	Check( AimCounts( HeldKind::Gun, true, 300.0f, 10.0f, true ) && !AimCounts( HeldKind::Gun, true, 300.0f, 10.1f, true ), "P15cm.2 AimCounts: the cone is 10 degrees (10.0 in, 10.1 out)" );
	Check( !AimCounts( HeldKind::Gun, true, 300.0f, 1.0f, false ) && !AimCounts( HeldKind::Gun, false, 300.0f, 1.0f, true ), "P15cm.2 AimCounts: no line of sight, or a dead player, does not count" );

	AimTimer t;
	Check( !StepAim( t, true, 10.0f ) && !StepAim( t, true, 10.29f ), "P15cm.2 StepAim: not scared before 0.3 s of aim" );
	Check( StepAim( t, true, 10.3f ), "P15cm.2 StepAim: scared at 0.3 s" );
	Check( StepAim( t, false, 11.29f ), "P15cm.2 StepAim: still scared 0.99 s after the last aimed tick" );
	Check( !StepAim( t, false, 11.31f ), "P15cm.2 StepAim: calm 1.01 s after the last aimed tick" );
	AimTimer u;
	StepAim( u, true, 20.0f );
	StepAim( u, true, 20.2f );
	StepAim( u, false, 20.25f );	// a break before 0.3 s resets the hold
	Check( u.since < 0.0f && !StepAim( u, true, 20.3f ) && !StepAim( u, true, 20.55f ) && StepAim( u, true, 20.6f ), "P15cm.2 StepAim: a break in the aim resets the 0.3 s hold" );
}

void TestHostageVoice( void )
{
	bool groups = true, files = true;
	for( int v = 0; v < (int)Voice::Count; v++ )
	{
		groups = groups && VoiceGroupCount( (Voice)v ) > 0;
		for( int a = 0; a < VoiceGroupCount( (Voice)v ); a++ )
			groups = groups && VoiceGroup( (Voice)v, a ) != nullptr && VoiceFileCount( VoiceGroup( (Voice)v, a )) > 0;
		groups = groups && VoiceGroup( (Voice)v, VoiceGroupCount( (Voice)v )) == nullptr;
	}
	Check( groups && VoiceGroupCount( Voice::SeenBySf ) == 2 && !strcmp( VoiceGroup( Voice::SeenBySf, 0 ), "hwavect" ) && !strcmp( VoiceGroup( Voice::SeenBySf, 1 ), "hseenbyct" ) && !strcmp( VoiceGroup( Voice::SeenByRebel, 0 ), "hseenbyt" )
		&& !strcmp( VoiceGroup( Voice::Pain, 0 ), "hpain" ) && !strcmp( VoiceGroup( Voice::Death, 0 ), "hdie" ) && !strcmp( VoiceGroup( Voice::Flashed, 0 ), "hflash" ) && VoiceGroupCount( Voice::Count ) == 0,
		"P15cm.2 Voice: every voice has a group with files; SeenBySf draws from hwavect and hseenbyct; the names of the CS RED folders" );
	for( int g = 0; g < VoiceGroupTotal(); g++ )
	{
		const char *group = VoiceGroupAt( g );
		for( int i = 0; i < VoiceFileCount( group ); i++ )
		{
			const char *f = VoiceFile( group, i );
			const size_t len = f ? strlen( f ) : 0;
			files = files && f && !strncmp( f, "hostage/", 8 ) && len > 12 && !strcmp( f + len - 4, ".wav" ) && !strstr( f, "ztmp" ) && !strncmp( f + 8, group, strlen( group ));
		}
		files = files && VoiceFile( group, VoiceFileCount( group )) == nullptr && VoiceFile( group, -1 ) == nullptr;
	}
	Check( files && VoiceGroupTotal() == 12 && VoiceGroupAt( 12 ) == nullptr && VoiceFileCount( "nope" ) == 0 && VoiceFile( nullptr, 0 ) == nullptr && VoiceFileCount( "hwavect" ) == 6 && !strcmp( VoiceFile( "hwavect", 5 ), "hostage/hwavect/overhere2.wav" ),
		"P15cm.2 VoiceFile: paths below sound/ start with hostage/<group>/ and end .wav, no .ztmp, out of range and unknown group give nothing" );
	Check( !VoiceAllowed( 12.9f, 10.0f, false ) && VoiceAllowed( 13.0f, 10.0f, false ) && VoiceAllowed( 10.5f, 10.0f, true ) && VoiceAllowed( 100.0f, -100.0f, false ), "P15cm.2 VoiceAllowed: one line every 3 s (2.9 no, 3.0 yes); a death line is always allowed" );
}

static void CheckInstalledModel( const char *path )
{
	std::vector<uint8_t> mdl;
	if( !fs::LoadFileToBuffer( path, mdl ) || mdl.size() < sizeof( studiohdr_t ))
	{
		g_skipped++;
		gEngfuncs.Con_Printf( "SKIP P15cq.2 TestHostageModelComplete: %s is not installed (model not installed)\n", path );
		return;
	}
	const studiohdr_t *hdr = (const studiohdr_t *)mdl.data();
	const bool readable = hdr->ident == IDSTUDIOHEADER && hdr->seqindex > 0 && (size_t)hdr->seqindex + sizeof( mstudioseqdesc_t ) * hdr->numseq <= mdl.size();
	Check( readable, "P15cq.2 TestHostageModelComplete: the installed hostage model is a readable studio model" );
	if( !readable )
		return;
	const mstudioseqdesc_t *seq = (const mstudioseqdesc_t *)( mdl.data() + hdr->seqindex );
	bool complete = true;
	char missing[256] = "";
	for( int r = 0; r < (int)Seq::Count; r++ )
	{
		bool found = false;
		for( int a = 0; const char *name = SeqName( (Seq)r, a ); a++ )
			for( int i = 0; i < hdr->numseq && !found; i++ )
				found = !strcmp( seq[i].label, name );
		if( !found )
		{
			complete = false;
			strncat( missing, SeqRoleName( (Seq)r ), sizeof( missing ) - strlen( missing ) - 2 );
			strcat( missing, " " );
		}
	}
	char what[200];
	snprintf( what, sizeof( what ), "P15cq.2 TestHostageModelComplete: every Seq role has a name present in %s", path );
	Check( complete, what );
	if( !complete )
		gEngfuncs.Con_Printf( "  missing roles: %s\n", missing );

	// the sequence groups a sequence uses: the engine builds <model dir>/<name>NN.mdl and stops the game when it is missing (D2.5: none expected)
	bool groupsHere = true;
	int needed = 0;
	for( int i = 0; i < hdr->numseq; i++ )
	{
		const int g = seq[i].seqgroup;
		if( g <= 0 || g >= hdr->numseqgroups )
			continue;
		needed |= 1 << g;
	}
	char stem[96];
	strncpy( stem, path, sizeof( stem ) - 1 );
	stem[sizeof( stem ) - 1] = 0;
	*strrchr( stem, '.' ) = 0;
	for( int g = 1; g < hdr->numseqgroups && g < 16; g++ )
	{
		if( !( needed & ( 1 << g )))
			continue;
		char gpath[128];
		snprintf( gpath, sizeof( gpath ), "%s%i%i.mdl", stem, g / 10, g % 10 );
		std::vector<uint8_t> grp;
		const bool here = fs::LoadFileToBuffer( gpath, grp ) && grp.size() > 8 && !memcmp( grp.data(), "IDSQ", 4 );
		groupsHere = groupsHere && here;
		if( !here )
			gEngfuncs.Con_Printf( "  sequence group file %s is missing\n", gpath );
	}
	snprintf( what, sizeof( what ), "P15cq.2 TestHostageModelComplete: every sequence-group file a sequence uses sits next to %s", path );
	Check( groupsHere, what );
}

void TestDeathAndFlinchRoles( void )
{
	Check( DeathRoleFor( 1, false ) == Seq::DieHead && DeathRoleFor( 2, false ) == Seq::DieChest && DeathRoleFor( 3, false ) == Seq::DieGut, "P15cq.2 DeathRoleFor: head, chest, stomach have their own death" );
	bool plain = true;
	for( int g : { 0, 4, 5, 6, 7, 8, 99, -1 } )
		plain = plain && DeathRoleFor( g, false ) == Seq::Die;
	Check( plain, "P15cq.2 DeathRoleFor: generic, arms, legs and an unknown group die the plain death" );
	bool ducked = true;
	for( int g : { 0, 1, 2, 3, 4, 7, 99 } )
		ducked = ducked && DeathRoleFor( g, true ) == Seq::DieCrouch;
	Check( ducked, "P15cq.2 DeathRoleFor: a ducked hostage dies the crouch death whatever the hit group" );
	Check( FlinchRoleFor( 4 ) == Seq::FlinchLeftArm && FlinchRoleFor( 5 ) == Seq::FlinchRightArm && FlinchRoleFor( 6 ) == Seq::FlinchLeftLeg && FlinchRoleFor( 7 ) == Seq::FlinchRightLeg, "P15cq.2 FlinchRoleFor: each limb has its own flinch" );
	bool generic = true;
	for( int g : { 0, 1, 2, 3, 8, 99, -1 } )
		generic = generic && FlinchRoleFor( g ) == Seq::Flinch;
	Check( generic, "P15cq.2 FlinchRoleFor: head, chest, stomach, generic and unknown flinch the plain way" );
}

void TestHostageSequences( void )
{
	bool names = true, unique = true;
	for( int r = 0; r < (int)Seq::Count; r++ )
	{
		names = names && SeqName( (Seq)r, 0 ) != nullptr && SeqRoleName( (Seq)r )[0] != 0;
		int count = 0;
		while( SeqName( (Seq)r, count ))
			count++;
		for( int a = 0; a < count; a++ )
			for( int b = a + 1; b < count; b++ )
				unique = unique && strcmp( SeqName( (Seq)r, a ), SeqName( (Seq)r, b )) != 0;
		names = names && SeqName( (Seq)r, -1 ) == nullptr;
	}
	Check( names && unique && SeqName( Seq::Count, 0 ) == nullptr && SeqRoleName( Seq::Count )[0] == 0, "P15cm.2 SeqName: every role has names, none repeated, out of range gives nothing" );
	Check( !strcmp( SeqName( Seq::Idle, 0 ), "idle_1" ) && !strcmp( SeqName( Seq::Wave, 0 ), "wave" ) && !strcmp( SeqName( Seq::Scared, 0 ), "afraid_idle_scared_1" ) && !strcmp( SeqName( Seq::CowerInto, 0 ), "cower_into_1" )
		&& !strcmp( SeqName( Seq::CrouchWalk, 0 ), "crouch_walk" ) && !strcmp( SeqName( Seq::RunScared, 0 ), "afraid_run_1" ) && !strcmp( SeqName( Seq::DieHead, 0 ), "die_1_head" ) && !strcmp( SeqName( Seq::DieCrouch, 0 ), "crouch_die_1" ), "P15cq.2 SeqName: the design's first names" );
	Check( !strcmp( SeqName( Seq::Idle, 7 ), "idle_8" ) && SeqName( Seq::Idle, 8 ) == nullptr && !strcmp( SeqName( Seq::RunScared, 3 ), "afraid_run_4" ) && !strcmp( SeqName( Seq::CowerExit, 2 ), "cower_exit_3" ) && SeqName( Seq::CowerExit, 3 ) == nullptr
		&& !strcmp( SeqName( Seq::Blinded, 0 ), "afraid_idle_scared_2" ) && !strcmp( SeqName( Seq::WalkBack, 0 ), "walk_back" ) && !strcmp( SeqName( Seq::Yes, 0 ), "yes" ) && !strcmp( SeqName( Seq::No, 0 ), "no" )
		&& !strcmp( SeqName( Seq::SneakIdle, 2 ), "sneak_idle_3" ) && !strcmp( SeqName( Seq::FlinchLeftLeg, 0 ), "flinch_left_leg" ) && !strcmp( SeqName( Seq::DieGut, 1 ), "die_2_gut" ) && !strcmp( SeqName( Seq::DieCrouch, 1 ), "crouch_die_2" ), "P15cq.2 SeqName: numbered variants and the single names" );
	Check( !strcmp( SeqName( Seq::Jump, 0 ), "jump" ) && SeqName( Seq::Jump, 1 ) == nullptr && !strcmp( SeqName( Seq::Fall, 0 ), "fall" ) && SeqName( Seq::Fall, 1 ) == nullptr && !strcmp( SeqRoleName( Seq::Jump ), "jump" ) && !strcmp( SeqRoleName( Seq::Fall ), "fall" ), "P15cm.3b SeqName: the Jump and Fall roles (the new models: jump, fall)" );

	// TestHostageModelComplete (P15cq.2): every installed model has a sequence for every role, and the sequence-group files its sequences use
	for( int m = 0; m < ModelPathCount(); m++ )
		CheckInstalledModel( ModelPathAt( m ));
}

// ---- P15cm.3: the call, the gunfight, the cover spot and following ----
CallFacts Facts( Trait t, float dist, float roll )
{
	CallFacts f;
	f.callerSf = true;
	f.callerIsLeader = false;
	f.dist = dist;
	f.lineOfSight = true;
	f.trait = t;
	f.obeyChance = ObeyChance( t, 0 );
	f.roll = roll;
	return f;
}

// P15cq.5 (D5.1): the plan of each trait
void TestLostPlan( void )
{
	using namespace tf_hostage_lost;
	using tf_hostage_rules::Trait;
	Check( LostPlanFor( Trait::Coward ) == LostPlan::RandomRuns, "P15cq.5 LostPlanFor: a coward runs about" );
	Check( LostPlanFor( Trait::Neutral ) == LostPlan::CoverNearDeath && LostPlanFor( Trait::Brave ) == LostPlan::CoverNearDeath, "P15cq.5 LostPlanFor: a neutral and a brave take cover near the death" );
	Check( LostPlanFor( (Trait)9 ) == LostPlan::CoverNearDeath && LostPlanFor( Trait::Count ) == LostPlan::CoverNearDeath, "P15cq.5 LostPlanFor: an out-of-range trait takes cover" );
	Check( !strcmp( LostPlanName( LostPlan::CoverNearDeath ), "cover" ) && !strcmp( LostPlanName( LostPlan::RandomRuns ), "runs" ) && !strcmp( LostPlanName( (LostPlan)7 ), "" ), "P15cq.5 LostPlanName: names, empty out of range" );
	Check( fabsf( kLostCoverRadius - 15.0f * 39.37f ) < 0.01f && fabsf( kCowardRunMin - 8.0f * 39.37f ) < 0.01f && fabsf( kCowardRunMax - 20.0f * 39.37f ) < 0.01f && kCowardRuns == 3, "P15cq.5 constants: 15 m cover, runs of 8 to 20 m, three runs (H70, H71)" );
	Check( fabsf( kCowardRebelNear - 5.0f * 39.37f ) < 0.01f && fabsf( kCowardRebelSeen - 10.0f * 39.37f ) < 0.01f && fabsf( kNeutralRebelSeen - 10.0f * 39.37f ) < 0.01f, "P15cq.5 constants: coward 5 m near / 10 m seen, neutral 10 m seen" );
	Check( RunLengthOk( kCowardRunMin ) && RunLengthOk( kCowardRunMax ) && RunLengthOk( 12.0f * 39.37f ) && !RunLengthOk( kCowardRunMin - 1.0f ) && !RunLengthOk( kCowardRunMax + 1.0f ) && !RunLengthOk( 0.0f ), "P15cq.5 RunLengthOk: 8 to 20 m, edges inside" );
}

// P15cq.5 (D5.2): when a Rebel sends a Lost hostage home
void TestGoesHome( void )
{
	using namespace tf_hostage_lost;
	using tf_hostage_rules::Trait;
	const float m = 39.37f;
	auto R = [&]( float distM, bool seen, bool aimed, bool used = false ) { return RebelNear{ distM * m, seen, aimed, used }; };
	// the coward: within 5 m (seen or not), or seen within 10 m
	Check( GoesHome( Trait::Coward, R( 4.9f, false, false )) && !strcmp( GoHomeWhy( Trait::Coward, R( 4.9f, false, false )), "near" ), "P15cq.5 GoesHome: a coward at 4.9 m unseen goes home (near)" );
	Check( !GoesHome( Trait::Coward, R( 5.1f, false, false )), "P15cq.5 GoesHome: a coward at 5.1 m unseen stays" );
	Check( GoesHome( Trait::Coward, R( 9.9f, true, false )) && !strcmp( GoHomeWhy( Trait::Coward, R( 9.9f, true, false )), "seen" ), "P15cq.5 GoesHome: a coward seeing a Rebel at 9.9 m goes home (seen)" );
	Check( !GoesHome( Trait::Coward, R( 10.1f, true, false )) && !GoesHome( Trait::Coward, R( 9.9f, false, false )), "P15cq.5 GoesHome: a coward at 10.1 m seen, or at 9.9 m unseen, stays" );
	Check( !GoesHome( Trait::Coward, R( 8.0f, false, true )), "P15cq.5 GoesHome: aiming does nothing to a coward" );
	// the neutral: seen within 10 m
	Check( GoesHome( Trait::Neutral, R( 9.9f, true, false )) && !GoesHome( Trait::Neutral, R( 10.1f, true, false )), "P15cq.5 GoesHome: a neutral seeing a Rebel at 9.9 m goes home, at 10.1 m stays" );
	Check( !GoesHome( Trait::Neutral, R( 2.0f, false, false )) && !GoesHome( Trait::Neutral, R( 2.0f, false, true )), "P15cq.5 GoesHome: a neutral does not go home for a Rebel it does not see, aimed or not" );
	// the brave: only the aim rule
	Check( !GoesHome( Trait::Brave, R( 1.0f, true, false )), "P15cq.5 GoesHome: a brave seeing a Rebel at 1 m, not aimed at, stays" );
	Check( GoesHome( Trait::Brave, R( 1.0f, true, true )) && !strcmp( GoHomeWhy( Trait::Brave, R( 1.0f, true, true )), "aim" ), "P15cq.5 GoesHome: a brave aimed at long enough goes home (aim)" );
	// Use: every trait
	bool used = true;
	for( Trait t : { Trait::Coward, Trait::Neutral, Trait::Brave } )
		used = used && GoesHome( t, R( 15.0f, false, false, true )) && !strcmp( GoHomeWhy( t, R( 15.0f, false, false, true )), "used" );
	Check( used, "P15cq.5 GoesHome: Use sends every trait home (H76)" );
	Check( GoHomeWhy( (Trait)9, R( 1.0f, true, true )) == nullptr && GoHomeWhy( (Trait)9, R( 1.0f, true, true, true )) != nullptr, "P15cq.5 GoesHome: an out-of-range trait only goes home by Use" );
}

// P15ct.8 (H105): the route reach and the quiet window per trait (replaces the P15cq.6 line-of-sight reach, TestSeesZone)
void TestRunReach( void )
{
	using namespace tf_hostage_lost;
	using tf_hostage_rules::Trait;
	const float m = 39.37f;
	Check( fabsf( RunReach( Trait::Brave ) - 80.0f * m ) < 0.01f && fabsf( RunReach( Trait::Neutral ) - 50.0f * m ) < 0.01f && fabsf( RunReach( Trait::Coward ) - 30.0f * m ) < 0.01f, "P15ct.8 RunReach: 80 m brave, 50 m neutral, 30 m coward" );
	Check( fabsf( RunReach( (Trait)9 ) - 50.0f * m ) < 0.01f && fabsf( RunReach( (Trait)-1 ) - 50.0f * m ) < 0.01f, "P15ct.8 RunReach: an out-of-range trait runs like a neutral (50 m)" );
	Check( QuietWindow( Trait::Brave ) == 3.0f && QuietWindow( Trait::Neutral ) == 5.0f && QuietWindow( Trait::Coward ) == 8.0f, "P15ct.8 QuietWindow: 3 s brave, 5 s neutral, 8 s coward" );
	Check( QuietWindow( (Trait)9 ) == 5.0f, "P15ct.8 QuietWindow: an out-of-range trait waits 5 s" );
	Check( fabsf( kQuietRadius - 15.0f * m ) < 0.01f && fabsf( kRebelHeard - 8.0f * m ) < 0.01f && fabsf( kRouteRebelRadius - 10.0f * m ) < 0.01f && fabsf( kZoneRebelRadius - 12.0f * m ) < 0.01f && fabsf( kWaitForSf - 20.0f * m ) < 0.01f
		&& kRoundStartHold == 10.0f && fabsf( kRunRebelSeen - 15.0f * m ) < 0.01f && fabsf( kRouteSampleStep - 2.0f * m ) < 0.01f, "P15ct.8: the distances (15, 8, 10, 12, 20, 15 m, a sample every 2 m) and the 10 s round-start hold" );
}

// P15ct.8 (H107): Safe and UnsafeWhy
void TestSafe( void )
{
	using namespace tf_hostage_lost;
	using tf_hostage_rules::Trait;
	const float m = 39.37f;
	const float never = 1e9f;
	const SafetyIn calm = { never, never, 1e9f, false, false };
	for( Trait t : { Trait::Brave, Trait::Neutral, Trait::Coward } )
		Check( Safe( t, calm ) && UnsafeWhy( t, calm ) == nullptr, "P15ct.8 Safe: nothing seen, heard or fought: safe" );
	for( Trait t : { Trait::Brave, Trait::Neutral, Trait::Coward } )
	{
		const float w = QuietWindow( t );
		SafetyIn a = calm;
		a.sinceFight = w - 0.01f;
		SafetyIn b = calm;
		b.sinceRebelSeen = w - 0.01f;
		SafetyIn c = calm;
		c.nearestRebel = 8.0f * m;
		SafetyIn d = calm;
		d.routeWatched = true;
		SafetyIn e = calm;
		e.zoneHeld = true;
		Check( !Safe( t, a ) && !strcmp( UnsafeWhy( t, a ), "fight" ), "P15ct.8 Safe: a fight inside the quiet window is not safe (fight)" );
		Check( !Safe( t, b ) && !strcmp( UnsafeWhy( t, b ), "rebel-seen" ), "P15ct.8 Safe: a Rebel seen inside the window is not safe (rebel-seen)" );
		Check( !Safe( t, c ) && !strcmp( UnsafeWhy( t, c ), "rebel-near" ), "P15ct.8 Safe: a Rebel at 8 m is not safe (rebel-near)" );
		Check( !Safe( t, d ) && !strcmp( UnsafeWhy( t, d ), "route" ), "P15ct.8 Safe: a watched route is not safe (route)" );
		Check( !Safe( t, e ) && !strcmp( UnsafeWhy( t, e ), "zone" ), "P15ct.8 Safe: a held zone is not safe (zone)" );
		SafetyIn f = calm;
		f.sinceFight = w;
		f.sinceRebelSeen = w;
		f.nearestRebel = 8.01f * m;
		Check( Safe( t, f ), "P15ct.8 Safe: the window exactly met and a Rebel at 8.01 m is safe (the edges)" );
		SafetyIn all = { 0.0f, 0.0f, 0.0f, true, true };
		Check( !strcmp( UnsafeWhy( t, all ), "fight" ), "P15ct.8 UnsafeWhy: everything failing names the fight first" );
		all.sinceFight = never;
		Check( !strcmp( UnsafeWhy( t, all ), "rebel-seen" ), "P15ct.8 UnsafeWhy: then the Rebel seen" );
		all.sinceRebelSeen = never;
		Check( !strcmp( UnsafeWhy( t, all ), "rebel-near" ), "P15ct.8 UnsafeWhy: then the Rebel near" );
		all.nearestRebel = never;
		Check( !strcmp( UnsafeWhy( t, all ), "route" ), "P15ct.8 UnsafeWhy: then the route" );
		all.routeWatched = false;
		Check( !strcmp( UnsafeWhy( t, all ), "zone" ), "P15ct.8 UnsafeWhy: then the zone" );
	}
	// the windows differ by trait: 4 s of quiet is enough for a brave (3 s), not for a coward (8 s)
	SafetyIn four = calm;
	four.sinceFight = 4.0f;
	Check( Safe( Trait::Brave, four ) && !Safe( Trait::Coward, four ) && !Safe( Trait::Neutral, four ) && Safe( Trait::Neutral, { 5.0f, never, 1e9f, false, false } ), "P15ct.8 Safe: the window is per trait (3 / 5 / 8 s)" );
	Check( Safe( (Trait)9, { 5.0f, 5.0f, 1e9f, false, false } ) && !Safe( (Trait)9, four ), "P15ct.8 Safe: an out-of-range trait uses the 5 s window" );
}

// P15ct.8 (H105, H106, H109): who may start a zone run
void TestMayRun( void )
{
	using namespace tf_hostage_lost;
	using tf_hostage_control::Control;
	using tf_hostage_rules::Trait;
	const float m = 39.37f;
	for( Trait t : { Trait::Brave, Trait::Neutral, Trait::Coward } )
	{
		const float reach = RunReach( t );
		const RunIn ok = { t, Control::Held, false, false, false, 60.0f, reach - 1.0f, true };
		Check( MayRun( ok ), "P15ct.8 MayRun: a Held hostage with a safe route inside its reach runs" );
		RunIn lost = ok;
		lost.control = Control::Lost;
		Check( MayRun( lost ), "P15ct.8 MayRun: a Lost hostage runs too" );
		RunIn edge = ok;
		edge.routeLen = reach;
		Check( MayRun( edge ), "P15ct.8 MayRun: a route exactly at the reach runs" );
		edge.routeLen = reach + 0.01f * m;
		Check( !MayRun( edge ), "P15ct.8 MayRun: a route 0.01 m over the reach does not" );
		RunIn zero = ok;
		zero.routeLen = 0.0f;
		Check( MayRun( zero ), "P15ct.8 MayRun: a route of length 0 (it stands in the zone goal) runs" );
		RunIn none = ok;
		none.routeLen = -1.0f;
		Check( !MayRun( none ), "P15ct.8 MayRun: no route (-1) does not" );
		bool refused = true;
		for( Control c : { Control::GoingHome, Control::LedByRebel, Control::LedBySf, Control::EscapingAlone, Control::Rescued, Control::Dead } )
		{
			RunIn x = ok;
			x.control = c;
			refused = refused && !MayRun( x );
			x.following = true;
			refused = refused && !MayRun( x );
		}
		Check( refused, "P15ct.8 MayRun: going home, led by a Rebel, led by Special Force (following or stopped by its rescuer), escaping alone, rescued or dead never run" );
		RunIn f = ok;
		f.following = true;
		Check( !MayRun( f ), "P15ct.8 MayRun: a hostage that follows somebody does not run" );
		RunIn bl = ok;
		bl.blinded = true;
		Check( !MayRun( bl ), "P15ct.8 MayRun: a blinded hostage does not run" );
		RunIn sf = ok;
		sf.sfSeenNear = true;
		Check( !MayRun( sf ), "P15ct.8 MayRun: not while a Special Force member it sees is within 20 m" );
		RunIn early = ok;
		early.liveFor = 9.9f;
		Check( !MayRun( early ), "P15ct.8 MayRun: not in the first 10 s of the Live phase (9.9 s)" );
		early.liveFor = 10.0f;
		Check( MayRun( early ), "P15ct.8 MayRun: at 10.0 s it may" );
		RunIn unsafe = ok;
		unsafe.safe = false;
		Check( !MayRun( unsafe ), "P15ct.8 MayRun: not when it is not safe" );
	}
	Check( MayRun( { (Trait)9, Control::Held, false, false, false, 60.0f, 50.0f * m, true } ) && !MayRun( { (Trait)9, Control::Held, false, false, false, 60.0f, 50.1f * m, true } ), "P15ct.8 MayRun: an out-of-range trait has the neutral reach (50 m)" );
	Check( MayRun( { Trait::Brave, Control::Held, false, false, false, 60.0f, 79.0f * m, true } ) && !MayRun( { Trait::Neutral, Control::Held, false, false, false, 60.0f, 79.0f * m, true } ) && !MayRun( { Trait::Coward, Control::Held, false, false, false, 60.0f, 40.0f * m, true } ),
		"P15ct.8 MayRun: the reach differs by trait (a 79 m route: brave yes, neutral no; a 40 m route: coward no)" );
}

// P15ct.8 (H108): the reaction on the way, every combination of its four inputs
void TestRunReaction( void )
{
	using namespace tf_hostage_lost;
	using tf_hostage_rules::Trait;
	for( Trait t : { Trait::Brave, Trait::Neutral, Trait::Coward, (Trait)9 } )
	{
		bool allOk = true;
		for( int bits = 0; bits < 16; bits++ )
		{
			const bool self = ( bits & 1 ) != 0, zone = ( bits & 2 ) != 0, seen = ( bits & 4 ) != 0, held = ( bits & 8 ) != 0;
			const ZoneRunReaction r = RunReaction( t, self, zone, seen, held );
			const ZoneRunReaction want = bits == 0 ? ZoneRunReaction::Continue : ( t == Trait::Coward ? ZoneRunReaction::CowardScatter : ZoneRunReaction::TakeCover );
			allOk = allOk && r == want;
			if( !seen && !held )
				allOk = allOk && r == ZoneRunReactionFor( t, self, zone );	// the P15cq.6 rule is the special case
		}
		Check( allOk, "P15ct.8 RunReaction: all 16 combinations: nothing = continue; any one = cover (brave, neutral, out of range) or scatter (coward)" );
	}
}

// P15cq.6 (D6.5): what a gunfight near the run does to it
void TestZoneRunReaction( void )
{
	using namespace tf_hostage_lost;
	using tf_hostage_rules::Trait;
	bool quiet = true;
	for( Trait t : { Trait::Coward, Trait::Neutral, Trait::Brave, (Trait)9 } )
		quiet = quiet && ZoneRunReactionFor( t, false, false ) == ZoneRunReaction::Continue;
	Check( quiet, "P15cq.6 ZoneRunReactionFor: no fight near: every trait runs on" );
	bool cover = true;
	for( Trait t : { Trait::Neutral, Trait::Brave } )
		cover = cover && ZoneRunReactionFor( t, true, false ) == ZoneRunReaction::TakeCover && ZoneRunReactionFor( t, false, true ) == ZoneRunReaction::TakeCover && ZoneRunReactionFor( t, true, true ) == ZoneRunReaction::TakeCover;
	Check( cover, "P15cq.6 ZoneRunReactionFor: a brave or neutral takes cover for a fight near itself, near the zone or both" );
	Check( ZoneRunReactionFor( Trait::Coward, true, false ) == ZoneRunReaction::CowardScatter && ZoneRunReactionFor( Trait::Coward, false, true ) == ZoneRunReaction::CowardScatter && ZoneRunReactionFor( Trait::Coward, true, true ) == ZoneRunReaction::CowardScatter,
		"P15cq.6 ZoneRunReactionFor: a coward scatters for a fight near itself, near the zone or both" );
	Check( !strcmp( ZoneRunReactionName( ZoneRunReaction::Continue ), "continue" ) && !strcmp( ZoneRunReactionName( ZoneRunReaction::TakeCover ), "cover" ) && !strcmp( ZoneRunReactionName( ZoneRunReaction::CowardScatter ), "scatter" ) && !strcmp( ZoneRunReactionName( (ZoneRunReaction)9 ), "" ),
		"P15cq.6 ZoneRunReactionName: the three names, and an empty one out of range" );
	Check( CowardPicksTowardShooter( 0.0f ) && CowardPicksTowardShooter( 0.24f ) && !CowardPicksTowardShooter( 0.25f ) && !CowardPicksTowardShooter( 0.99f ), "P15cq.6 CowardPicksTowardShooter: 0.24 leans toward the shooter, 0.25 does not" );
	int toward = 0;
	for( int i = 0; i < 1000; i++ )
		toward += CowardPicksTowardShooter( i / 1000.0f ) ? 1 : 0;
	Check( toward == 250, "P15cq.6 CowardPicksTowardShooter: a quarter of an even spread of rolls leans toward the shooter" );
	Check( fabsf( kScatterMin - 5.0f * 39.37f ) < 0.01f && fabsf( kScatterMax - 10.0f * 39.37f ) < 0.01f, "P15cq.6 scatter: spots 5 to 10 m away" );
}

// P15cq.3 (D3.1 to D3.4): the control state table
void TestHostageControl( void )
{
	using namespace tf_hostage_control;
	const int nc = (int)Control::Count, ne = (int)Event::Count;
	// the full table: expected[from][event]; a pair that is not listed keeps `from`
	Control exp[(int)Control::Count][(int)Event::Count];
	for( int c = 0; c < nc; c++ )
		for( int e = 0; e < ne; e++ )
			exp[c][e] = (Control)c;
	const Control H = Control::Held, G = Control::GoingHome, R = Control::LedByRebel, S = Control::LedBySf, L = Control::Lost, E = Control::EscapingAlone, X = Control::Rescued, D = Control::Dead;
	for( int c = 0; c < nc; c++ )
		exp[c][(int)Event::RoundStart] = H;
	const Control living[6] = { H, G, R, S, L, E };
	for( Control c : living )
	{
		exp[(int)c][(int)Event::SfFollow] = S;
		exp[(int)c][(int)Event::Rescued] = X;
		exp[(int)c][(int)Event::Killed] = D;
	}
	for( Control c : { H, G, L, E } )
		exp[(int)c][(int)Event::RebelFollow] = R;
	exp[(int)S][(int)Event::LeaderDied] = L;
	exp[(int)S][(int)Event::LeaderLeft] = L;
	exp[(int)R][(int)Event::LeaderDied] = G;
	exp[(int)R][(int)Event::LeaderLeft] = G;
	for( Control c : { L, E, H } )
		exp[(int)c][(int)Event::SentHome] = G;
	exp[(int)G][(int)Event::ArrivedHome] = H;
	exp[(int)R][(int)Event::ArrivedHome] = H;
	exp[(int)R][(int)Event::StoppedByRebel] = G;
	exp[(int)H][(int)Event::ZoneRunStart] = E;
	exp[(int)L][(int)Event::ZoneRunStart] = E;
	exp[(int)E][(int)Event::ZoneRunEnd] = H;
	bool all = true;
	int bad = 0;
	for( int c = 0; c < nc; c++ )
		for( int e = 0; e < ne; e++ )
			if( Transition( (Control)c, (Event)e ) != exp[c][e] )
			{
				all = false;
				bad++;
			}
	Check( all, "P15cq.3 Transition: every (state, event) pair of the table" );
	if( !all )
		gEngfuncs.Con_Printf( "  %d pairs differ\n", bad );
	Check( Transition( Control::LedBySf, Event::RebelFollow ) == Control::LedBySf && Transition( Control::LedByRebel, Event::RebelFollow ) == Control::LedByRebel, "P15cq.3 Transition: a Rebel never takes a hostage a Special Force member leads (H76)" );
	Check( Transition( Control::LedBySf, Event::StoppedBySf ) == Control::LedBySf, "P15cq.3 Transition: the Special Force leader's stop leaves it his (H59)" );
	Check( Transition( Control::Rescued, Event::Killed ) == Control::Rescued && Transition( Control::Dead, Event::Rescued ) == Control::Dead && Transition( Control::Dead, Event::SfFollow ) == Control::Dead, "P15cq.3 Transition: Rescued and Dead end a hostage" );
	Check( Transition( (Control)99, Event::SfFollow ) == (Control)99 && Transition( Control::Held, (Event)99 ) == Control::Held, "P15cq.3 Transition: out-of-range values keep the state" );

	ControlState s;
	Check( s.now == Control::Held && s.leader == 0, "P15cq.3 ControlState: starts Held with no leader" );
	Apply( s, Event::RebelFollow, 5, 1.0f );
	Check( s.now == Control::LedByRebel && s.leader == 5 && s.since == 1.0f, "P15cq.3 Apply: a Rebel follow keeps the leader and stamps the time" );
	Apply( s, Event::RebelFollow, 6, 2.0f );
	Check( s.now == Control::LedByRebel && s.leader == 6 && s.since == 1.0f, "P15cq.3 Apply: a new Rebel leader changes the leader, not the stamp" );
	Apply( s, Event::SfFollow, 7, 3.0f );
	Check( s.now == Control::LedBySf && s.leader == 7 && s.since == 3.0f, "P15cq.3 Apply: a Special Force take-over" );
	Apply( s, Event::StoppedBySf, 7, 4.0f );
	Check( s.now == Control::LedBySf && s.leader == 7, "P15cq.3 Apply: the stop keeps the Special Force leader" );
	Apply( s, Event::RebelFollow, 9, 5.0f );
	Check( s.now == Control::LedBySf && s.leader == 7, "P15cq.3 Apply: a refused Rebel follow changes nothing, not even the leader" );
	Apply( s, Event::LeaderDied, 0, 6.0f );
	Check( s.now == Control::Lost && s.leader == 0, "P15cq.3 Apply: a dead Special Force leader makes it Lost with no leader" );
	Apply( s, Event::RebelFollow, 8, 7.0f );
	Apply( s, Event::LeaderLeft, 0, 8.0f );
	Check( s.now == Control::GoingHome && s.leader == 0, "P15cq.3 Apply: a Rebel leader who left sends it home" );
	Apply( s, Event::ArrivedHome, 0, 9.0f );
	Check( s.now == Control::Held, "P15cq.3 Apply: arrived home -> Held" );
	// the zone run remembers what it was before
	ControlState z;
	Apply( z, Event::ZoneRunStart, 0, 1.0f );
	Check( z.now == Control::EscapingAlone && z.beforeRun == Control::Held, "P15cq.3 Apply: a zone run from Held" );
	Apply( z, Event::ZoneRunEnd, 0, 2.0f );
	Check( z.now == Control::Held, "P15cq.3 Apply: the run that ends from Held returns to Held" );
	ControlState lost;
	Apply( lost, Event::SfFollow, 3, 1.0f );
	Apply( lost, Event::LeaderDied, 0, 2.0f );
	Apply( lost, Event::ZoneRunStart, 0, 3.0f );
	Check( lost.now == Control::EscapingAlone && lost.beforeRun == Control::Lost, "P15cq.3 Apply: a zone run from Lost" );
	Apply( lost, Event::ZoneRunEnd, 0, 4.0f );
	Check( lost.now == Control::Lost, "P15cq.3 Apply: the run that ends returns to Lost" );
	Apply( lost, Event::ZoneRunEnd, 0, 5.0f );
	Check( lost.now == Control::Lost, "P15cq.3 Apply: a run end with no run changes nothing" );
	Apply( lost, Event::Killed, 0, 6.0f );
	Check( lost.now == Control::Dead && lost.leader == 0, "P15cq.3 Apply: Killed" );

	// the queries, for every state
	bool queries = true;
	for( int c = 0; c < nc; c++ )
	{
		const Control k = (Control)c;
		queries = queries && BeingRescued( k ) == ( k == S );
		queries = queries && RescuableInZone( k ) == ( k == S || k == E );
		queries = queries && CountsAsHeld( k ) == ( k == H || k == G || k == R );
		const RadarTeam want = ( k == H || k == G || k == R ) ? RadarTeam::Rebels : ( k == S ? RadarTeam::SpecialForce : RadarTeam::Nobody );
		queries = queries && RadarTeamFor( k ) == want;
	}
	Check( queries, "P15cq.3 BeingRescued / RescuableInZone / CountsAsHeld / RadarTeamFor: every state (H57, H75)" );
	Check( !BeingRescued( (Control)99 ) && !RescuableInZone( (Control)99 ) && !CountsAsHeld( (Control)99 ) && RadarTeamFor( (Control)99 ) == RadarTeam::Nobody, "P15cq.3 queries: out of range is false / Nobody" );
	bool names = true;
	for( int c = 0; c < nc; c++ )
		names = names && ControlName( (Control)c )[0] != 0;
	for( int e = 0; e < ne; e++ )
		names = names && EventName( (Event)e )[0] != 0;
	Check( names && !strcmp( ControlName( Control::LedByRebel ), "led-rebel" ) && !strcmp( ControlName( Control::EscapingAlone ), "escaping" ) && !strcmp( EventName( Event::ArrivedHome ), "arrived-home" ), "P15cq.3 ControlName / EventName: every value has a name" );
	Check( ControlName( Control::Count )[0] == 0 && ControlName( (Control)200 )[0] == 0 && EventName( Event::Count )[0] == 0 && EventName( (Event)200 )[0] == 0, "P15cq.3 names: out of range is empty" );
	Check( fabsf( kHomeRadius - 118.11f ) < 0.01f, "P15cq.3 kHomeRadius: 3 m (H77)" );
}

void TestDecideCall( void )
{
	const float m = kInchesPerMeter;
	CallFacts f = Facts( Trait::Brave, 1.0f * m, 0.0f );
	f.callerSf = false;
	Check( DecideCall( f ) == CallResult::RebelLead, "P15cq.3 DecideCall: a Rebel at 1 m with a line of sight -> RebelLead (H76, replaces H19)" );
	for( Trait t : { Trait::Coward, Trait::Neutral, Trait::Brave } )
	{
		f = Facts( t, 1.9f * m, 0.99f );
		f.callerSf = false;
		f.lockedForCaller = true;
		f.refusesCaller = true;
		f.gunfightNear = true;
		Check( DecideCall( f ) == CallResult::RebelLead, "P15cq.3 DecideCall: a Rebel at 1.9 m -> RebelLead for every trait, no roll, no lock, no refusal, a gunfight near (H76)" );
	}
	f = Facts( Trait::Brave, 2.1f * m, 0.0f );
	f.callerSf = false;
	Check( DecideCall( f ) == CallResult::ScaredOnly, "P15cq.3 DecideCall: a Rebel at 2.1 m -> ScaredOnly (H76)" );
	f = Facts( Trait::Brave, 1.0f * m, 0.0f );
	f.callerSf = false;
	f.lineOfSight = false;
	Check( DecideCall( f ) == CallResult::ScaredOnly, "P15cq.3 DecideCall: a Rebel with no line of sight -> ScaredOnly" );
	f = Facts( Trait::Brave, 1.0f * m, 0.0f );
	f.callerSf = false;
	f.controlLedBySf = true;
	Check( DecideCall( f ) == CallResult::ScaredOnly, "P15cq.3 DecideCall: a Rebel on a hostage a Special Force member leads -> ScaredOnly (H76)" );
	f = Facts( Trait::Brave, 1.0f * m, 0.0f );
	f.callerSf = false;
	f.cowering = true;
	Check( DecideCall( f ) == CallResult::RebelLead, "P15cq.3 DecideCall: a Rebel within 2 m leads a cowering hostage (as Special Force, H22)" );
	f = Facts( Trait::Brave, 1.0f * m, 0.0f );
	f.callerSf = false;
	f.callerIsLeader = true;
	Check( DecideCall( f ) == CallResult::StopFollow, "P15cq.3 DecideCall: the Rebel leader's second Use -> StopFollow (H77)" );
	f.dist = 50.0f * m;
	f.controlLedBySf = true;
	Check( DecideCall( f ) == CallResult::StopFollow, "P15cq.3 DecideCall: the Rebel leader's stop comes first" );
	f = Facts( Trait::Brave, 1.0f * m, 0.0f );
	f.controlLedBySf = true;
	Check( DecideCall( f ) == CallResult::Follow, "P15cq.3 DecideCall: a Special Force call takes a hostage whoever controls it (the flag only gates Rebels)" );
	f = Facts( Trait::Brave, 1.0f * m, 0.0f );
	f = Facts( Trait::Brave, 1.0f * m, 0.0f );
	f.callerIsLeader = true;
	Check( DecideCall( f ) == CallResult::StopFollow, "P15cm.3 DecideCall: the leader -> StopFollow (H18)" );
	f.dist = 100.0f * m;
	f.lineOfSight = false;
	Check( DecideCall( f ) == CallResult::StopFollow, "P15cm.3 DecideCall: the leader's Use stops it even out of reach (the leader row comes first)" );
	Check( DecideCall( Facts( Trait::Brave, 590.6f, 0.0f )) == CallResult::OutOfReach, "P15cm.3 DecideCall: 590.6 u -> OutOfReach (15 m)" );
	Check( DecideCall( Facts( Trait::Brave, 590.5f, 0.0f )) == CallResult::Follow, "P15cm.3 DecideCall: 590.5 u in reach: a brave rolls 0.0 -> Follow" );
	f = Facts( Trait::Brave, 590.5f, 0.0f );
	f.lineOfSight = false;
	Check( DecideCall( f ) == CallResult::OutOfReach, "P15cm.3 DecideCall: no line of sight -> OutOfReach" );
	f = Facts( Trait::Brave, 1.0f * m, 0.0f );
	f.refusesCaller = true;
	Check( DecideCall( f ) == CallResult::Refused, "P15cm.3 DecideCall: it refuses the caller at 1 m -> Refused (H32), before the 2 m rule" );
	f = Facts( Trait::Coward, 78.7f, 0.99f );
	Check( DecideCall( f ) == CallResult::Follow, "P15cm.3 DecideCall: a coward at 78.7 u (2 m) -> Follow, no roll (H17)" );
	f = Facts( Trait::Coward, 78.8f, 0.0f );
	Check( DecideCall( f ) == CallResult::Yield, "P15cm.3 DecideCall: a coward at 78.8 u -> Yield" );
	f = Facts( Trait::Coward, 1.0f * m, 0.99f );
	f.cowering = true;
	f.gunfightNear = true;
	Check( DecideCall( f ) == CallResult::Follow, "P15cm.3 DecideCall: a cowering coward at 1 m with a gunfight -> Follow (H22)" );
	f = Facts( Trait::Neutral, 5.0f * m, 0.0f );
	f.cowering = true;
	Check( DecideCall( f ) == CallResult::Yield, "P15cm.3 DecideCall: cowering at 5 m -> Yield" );
	f = Facts( Trait::Brave, 5.0f * m, 0.0f );
	f.lockedForCaller = true;
	Check( DecideCall( f ) == CallResult::Locked, "P15cm.3 DecideCall: a locked brave at 5 m -> Locked (H16)" );
	f = Facts( Trait::Brave, 1.0f * m, 0.99f );
	f.lockedForCaller = true;
	Check( DecideCall( f ) == CallResult::Follow, "P15cm.3 DecideCall: the 2 m rule beats the lock" );
	f = Facts( Trait::Neutral, 5.0f * m, 0.0f );
	f.gunfightNear = true;
	Check( DecideCall( f ) == CallResult::GunfightRefused, "P15cm.3 DecideCall: a neutral with a gunfight near -> GunfightRefused (H21)" );
	f = Facts( Trait::Brave, 5.0f * m, 0.79f );
	f.gunfightNear = true;
	Check( DecideCall( f ) == CallResult::Follow, "P15cm.3 DecideCall: a brave ignores the gunfight and rolls (0.79 -> Follow)" );
	Check( DecideCall( Facts( Trait::Brave, 5.0f * m, 0.80f )) == CallResult::RollFailed, "P15cm.3 DecideCall: brave 0.80 -> RollFailed" );
	Check( DecideCall( Facts( Trait::Neutral, 5.0f * m, 0.49f )) == CallResult::Follow, "P15cm.3 DecideCall: neutral 0.49 -> Follow" );
	Check( DecideCall( Facts( Trait::Neutral, 5.0f * m, 0.50f )) == CallResult::RollFailed, "P15cm.3 DecideCall: neutral 0.50 -> RollFailed" );
	Check( DecideCall( Facts( Trait::Coward, 5.0f * m, 0.0f )) == CallResult::Yield, "P15cm.3 DecideCall: a coward at 5 m never rolls: Yield" );
	f = Facts( Trait::Neutral, 5.0f * m, 0.0f );
	f.refusesCaller = true;
	f.callerSf = false;
	Check( DecideCall( f ) == CallResult::ScaredOnly, "P15cm.3 DecideCall: the order of the rows: a Rebel first" );

	bool names = true;
	for( int r = 0; r < (int)CallResult::Count; r++ )
		names = names && CallResultName( (CallResult)r )[0] != 0;
	Check( !strcmp( CallResultName( CallResult::RebelLead ), "rebel-lead" ), "P15cq.3 CallResultName: rebel-lead" );
	Check( names && !strcmp( CallResultName( CallResult::Follow ), "follow" ) && !strcmp( CallResultName( CallResult::StopFollow ), "stop" ) && !strcmp( CallResultName( CallResult::GunfightRefused ), "gunfight" )
		&& !strcmp( CallResultName( CallResult::RollFailed ), "roll-failed" ) && !strcmp( CallResultName( CallResult::OutOfReach ), "out-of-reach" ), "P15cm.3 CallResultName: every result has a name" );
	Check( CallResultName( CallResult::Count )[0] == 0 && CallResultName( (CallResult)200 )[0] == 0, "P15cm.3 CallResultName: out of range is empty" );
}

void TestObeyChance( void )
{
	Check( ObeyChance( Trait::Coward, 0 ) == 0.0f && ObeyChance( Trait::Neutral, 0 ) == 50.0f && ObeyChance( Trait::Brave, 0 ) == 80.0f, "P15cm.3 ObeyChance: coward 0, neutral 50, brave 80" );
	Check( ObeyChance( Trait::Count, 0 ) == 0.0f, "P15cm.3 ObeyChance: out of range 0" );
}

// ---- P15cm.4: the memory of the hostages ----
void TestHostageKeys( void )
{
	using namespace tf_hostage_memory;
	Check( !IsRealAuthId( nullptr ) && !IsRealAuthId( "" ), "P15cm.4 IsRealAuthId: null and empty are not real" );
	bool fakes = true;
	static const char *const fake[] = { "BOT", "STEAM_ID_LAN", "VALVE_ID_LAN", "UNKNOWN", "HLTV", "STEAM_ID_PENDING", "ID_BOT", "ID_LOOPBACK", "ID_LAN", "ID_" };
	for( const char *f : fake )
		fakes = fakes && !IsRealAuthId( f );
	Check( fakes, "P15cm.4 IsRealAuthId: BOT, STEAM_ID_LAN, VALVE_ID_LAN, UNKNOWN, HLTV, STEAM_ID_PENDING and the engine's ID_BOT / ID_LOOPBACK / ID_LAN / ID_ are not real" );
	Check( !IsRealAuthId( "bot" ) && !IsRealAuthId( "Steam_Id_Lan" ) && !IsRealAuthId( "hltv" ), "P15cm.4 IsRealAuthId: letter case ignored" );
	Check( IsRealAuthId( "STEAM_0:1:123" ) && IsRealAuthId( "ID_5f3a9c" ), "P15cm.4 IsRealAuthId: STEAM_0:1:123 and ID_5f3a9c are real" );
	const PlayerKey lan = MakeKey( "Ann", "STEAM_ID_LAN" ), real = MakeKey( "Ann", "STEAM_0:1:123" );
	Check( !strcmp( lan.name, "Ann" ) && lan.id[0] == 0 && !strcmp( real.id, "STEAM_0:1:123" ), "P15cm.4 MakeKey: a LAN id is blanked, a real id kept" );
	const PlayerKey a = MakeKey( "Ann", "STEAM_0:1:123" ), b = MakeKey( "Bob", "STEAM_0:1:123" ), c = MakeKey( "Ann", "STEAM_0:1:999" ), d = MakeKey( "Ann", "" ), e = MakeKey( "Bob", "BOT" );
	Check( SameKey( a, b ), "P15cm.4 SameKey: both ids present and equal -> the same player (the name may differ)" );
	Check( !SameKey( a, c ), "P15cm.4 SameKey: both ids present and different -> not the same, even with the same name" );
	Check( SameKey( a, d ) && SameKey( d, a ) && !SameKey( b, d ), "P15cm.4 SameKey: one id absent -> by name" );
	Check( SameKey( d, MakeKey( "Ann", nullptr )) && !SameKey( d, e ), "P15cm.4 SameKey: both ids absent -> by name" );
	Check( !SameKey( MakeKey( "", "" ), MakeKey( "", "" )), "P15cm.4 SameKey: an empty name never matches" );
	char longName[64];
	memset( longName, 'x', 40 );
	longName[40] = 0;
	const PlayerKey lk = MakeKey( longName, "" );
	Check( strlen( lk.name ) == 31 && SameKey( lk, MakeKey( longName, "" )), "P15cm.4 MakeKey: a long name is cut to 31 characters and still matches itself" );
	Check( MakeKey( nullptr, nullptr ).name[0] == 0, "P15cm.4 MakeKey: a null name is empty" );
}

void TestHostageMemory( void )
{
	using namespace tf_hostage_memory;
	MapMemory m;
	Clear( m );
	Check( m.nSfKillers == 0 && m.followingDeaths == 0 && m.nPenalised == 0, "P15cm.4 Clear: nothing remembered" );
	const PlayerKey ann = MakeKey( "Ann", "STEAM_0:1:1" ), bob = MakeKey( "Bob", "" ), cat = MakeKey( "Cat", "" );
	NoteHostageDeath( m, &ann, true, false );
	Check( m.nSfKillers == 1 && IsSfKiller( m, ann ) && m.followingDeaths == 0, "P15cm.4 NoteHostageDeath: a Special Force killer is added" );
	NoteHostageDeath( m, &ann, true, false );
	Check( m.nSfKillers == 1, "P15cm.4 NoteHostageDeath: the same killer twice is added once (H32, no stacking)" );
	NoteHostageDeath( m, &bob, false, false );
	Check( m.nSfKillers == 1 && !IsSfKiller( m, bob ), "P15cm.4 NoteHostageDeath: a Rebel killer is not added" );
	NoteHostageDeath( m, nullptr, false, true );
	Check( m.nSfKillers == 1 && m.followingDeaths == 1, "P15cm.4 NoteHostageDeath: the world, following: only the following death counts" );
	NoteHostageDeath( m, nullptr, true, false );
	Check( m.nSfKillers == 1 && m.followingDeaths == 1, "P15cm.4 NoteHostageDeath: no killer key with killerIsSf adds nobody" );
	NoteHostageDeath( m, &cat, true, true );
	Check( m.nSfKillers == 2 && m.followingDeaths == 2 && IsSfKiller( m, cat ), "P15cm.4 NoteHostageDeath: an SF killer of a following hostage: both counted" );
	Check( IsSfKiller( m, MakeKey( "Ann2", "STEAM_0:1:1" )) && !IsSfKiller( m, MakeKey( "Ann", "STEAM_0:1:2" )), "P15cm.4 IsSfKiller: by id when both have one (a renamed player is still remembered)" );
	MapMemory full;
	Clear( full );
	for( int i = 0; i < kMaxKillers + 5; i++ )
	{
		char nm[16];
		snprintf( nm, sizeof( nm ), "P%d", i );
		const PlayerKey k = MakeKey( nm, "" );
		NoteHostageDeath( full, &k, true, false );
	}
	Check( full.nSfKillers == kMaxKillers, "P15cm.4 NoteHostageDeath: the table holds kMaxKillers and ignores the rest" );
	// P15cq.4 (D4.3, H80): the penalty list replaces the single H34 slot
	Check( !IsPenalised( m, bob ) && m.nPenalised == 0, "P15cq.4 IsPenalised: nobody before a Punish" );
	Punish( m, bob, Reason::RebelKilledHeld );
	Check( m.nPenalised == 1 && IsPenalised( m, bob ) && !IsPenalised( m, ann ) && m.why[0] == Reason::RebelKilledHeld, "P15cq.4 Punish: the player is listed with his reason, nobody else" );
	Punish( m, bob, Reason::LostWhileLeading );
	Check( m.nPenalised == 1 && m.why[0] == Reason::RebelKilledHeld, "P15cq.4 Punish: the same player twice is listed once (once per round), the first reason stays" );
	Punish( m, MakeKey( "Bob2", "" ), Reason::SfKilledHostage );
	Check( m.nPenalised == 2 && IsPenalised( m, MakeKey( "Bob2", "" )), "P15cq.4 Punish: another player is added" );
	MapMemory pf;
	Clear( pf );
	for( int i = 0; i < kMaxPenalised + 4; i++ )
	{
		char nm[16];
		snprintf( nm, sizeof( nm ), "Q%d", i );
		Punish( pf, MakeKey( nm, "" ), Reason::SfKilledHostage );
	}
	Check( pf.nPenalised == kMaxPenalised, "P15cq.4 Punish: the table holds kMaxPenalised and ignores the rest" );
	PlayerKey got[4];
	Reason why[4];
	const int taken = TakePenalised( m, got, why, 4 );
	Check( taken == 2 && SameKey( got[0], bob ) && why[0] == Reason::RebelKilledHeld && why[1] == Reason::SfKilledHostage && m.nPenalised == 0 && !IsPenalised( m, bob ), "P15cq.4 TakePenalised: copies the list with the reasons and clears it (next round only)" );
	Check( TakePenalised( m, got, why, 4 ) == 0, "P15cq.4 TakePenalised: an empty list gives 0" );
	const int cut = TakePenalised( pf, got, why, 4 );
	Check( cut == 4 && pf.nPenalised == 0, "P15cq.4 TakePenalised: a small cap copies the first entries and still clears the whole list" );
	Punish( m, bob, Reason::RebelKilledHeld );
	Clear( m );
	Check( m.nSfKillers == 0 && m.followingDeaths == 0 && !IsSfKiller( m, ann ) && m.nPenalised == 0 && !IsPenalised( m, bob ), "P15cm.4 Clear: a map change forgets everything, the penalty list too (H31)" );
}

void TestObeyDrop( void )
{
	using tf_hostage_rules::Trait;
	static const float neutral[7] = { 50, 40, 30, 20, 10, 10, 10 }, brave[7] = { 80, 70, 60, 50, 40, 30, 30 };
	bool n = true, b = true, c = true;
	for( int d = 0; d < 7; d++ )
	{
		n = n && tf_hostage_memory::ObeyChance( Trait::Neutral, d ) == neutral[d] && tf_hostage_rules::ObeyChance( Trait::Neutral, d ) == neutral[d];
		b = b && tf_hostage_memory::ObeyChance( Trait::Brave, d ) == brave[d] && tf_hostage_rules::ObeyChance( Trait::Brave, d ) == brave[d];
		c = c && tf_hostage_memory::ObeyChance( Trait::Coward, d ) == 0.0f;
	}
	Check( n, "P15cm.4 ObeyChance: neutral 50 40 30 20 10 10 10 for 0..6 deaths (floor 10)" );
	Check( b, "P15cm.4 ObeyChance: brave 80 70 60 50 40 30 30 for 0..6 deaths (floor 30)" );
	Check( c, "P15cm.4 ObeyChance: a coward stays 0" );
	Check( tf_hostage_memory::ObeyChance( Trait::Neutral, -1 ) == 50.0f && tf_hostage_memory::ObeyChance( Trait::Brave, -3 ) == 80.0f, "P15cm.4 ObeyChance: a negative count counts as 0" );
	Check( tf_hostage_memory::ObeyChance( Trait::Count, 2 ) == 0.0f && tf_hostage_memory::ObeyChance( Trait::Brave, 1000 ) == 30.0f, "P15cm.4 ObeyChance: an unknown trait 0; a huge count stays at the floor" );
}

void TestRolls( void )
{
	using namespace tf_hostage_memory;
	Check( RollRefuses( 0.0f ) && RollRefuses( 0.49f ) && !RollRefuses( 0.50f ) && !RollRefuses( 0.99f ), "P15cm.4 RollRefuses: 0.49 refuses, 0.50 does not (50 %)" );
}

void TestPunishmentsFor( void )
{
	using namespace tf_hostage_memory;
	using tf_hostage_control::Control;
	const int R = 1, S = 2, kRb = 5, kSf = 6, kLeader = 7;
	int who[2] = {};
	Reason why[2] = {};
	auto run = [&]( int team, bool player, int killer, Control c, int leader ) { const DeathFacts f = { team, player, killer, c, leader }; who[0] = who[1] = 0; why[0] = why[1] = Reason::None; return PunishmentsFor( f, who, why ); };

	bool rebelAll = true;
	const Control notRescued[5] = { Control::Held, Control::GoingHome, Control::LedByRebel, Control::Lost, Control::EscapingAlone };
	for( Control c : notRescued )
		rebelAll = rebelAll && run( R, true, kRb, c, 0 ) == 1 && who[0] == kRb && why[0] == Reason::RebelKilledHeld;
	Check( rebelAll, "P15cq.4 PunishmentsFor: a Rebel who kills a Held / Going home / Led by a Rebel / Lost / Escaping alone hostage is punished (H58)" );
	Check( run( R, true, kRb, Control::LedBySf, kLeader ) == 1 && who[0] == kLeader && why[0] == Reason::LostWhileLeading, "P15cq.4 PunishmentsFor: a Rebel who kills a Special Force-led hostage is free; the leader is punished (H58, H59)" );
	Check( run( S, true, kSf, Control::Held, 0 ) == 1 && who[0] == kSf && why[0] == Reason::SfKilledHostage, "P15cq.4 PunishmentsFor: a Special Force player who kills a Held hostage is punished (H58)" );
	bool sfAll = true;
	for( int c = 0; c < (int)Control::Count; c++ )
		if( (Control)c != Control::LedBySf )
		{
			const int n = run( S, true, kSf, (Control)c, 0 );
			sfAll = sfAll && n == 1 && who[0] == kSf && why[0] == Reason::SfKilledHostage;
		}
	Check( sfAll, "P15cq.4 PunishmentsFor: a Special Force killer is punished whatever the state" );
	Check( run( S, true, kSf, Control::LedBySf, kLeader ) == 2 && who[0] == kSf && why[0] == Reason::SfKilledHostage && who[1] == kLeader && why[1] == Reason::LostWhileLeading, "P15cq.4 PunishmentsFor: a Special Force player kills the hostage another leads: the killer and the leader (H58, H59)" );
	Check( run( S, true, kLeader, Control::LedBySf, kLeader ) == 1 && who[0] == kLeader && why[0] == Reason::SfKilledHostage, "P15cq.4 PunishmentsFor: the leader kills his own hostage: listed once" );
	Check( run( 0, false, 0, Control::LedBySf, kLeader ) == 1 && who[0] == kLeader && why[0] == Reason::LostWhileLeading, "P15cq.4 PunishmentsFor: the world kills a Special Force-led hostage: the leader only (H59)" );
	Check( run( 0, false, 0, Control::Held, 0 ) == 0 && run( 0, false, 0, Control::Lost, 0 ) == 0, "P15cq.4 PunishmentsFor: the world kills a Held or Lost hostage: nobody" );
	Check( run( R, true, 0, Control::Held, 0 ) == 0 && run( 3, true, kRb, Control::Held, 0 ) == 0 && run( -1, true, kRb, Control::Held, 0 ) == 0, "P15cq.4 PunishmentsFor: no player index or a team that is neither Rebel nor Special Force: nobody" );
	Check( run( 0, false, 0, Control::LedBySf, 0 ) == 0, "P15cq.4 PunishmentsFor: a Special Force-led hostage with no leader index: nobody" );
	Check( !strcmp( ReasonName( Reason::RebelKilledHeld ), "rebel-killed-held" ) && !strcmp( ReasonName( Reason::SfKilledHostage ), "sf-killed-hostage" ) && !strcmp( ReasonName( Reason::LostWhileLeading ), "lost-while-leading" )
		&& ReasonName( Reason::None )[0] == 0 && ReasonName( (Reason)40 )[0] == 0, "P15cq.4 ReasonName: the three names, None and out of range are empty" );
}

void TestPenaltyLoadout( void )
{
	using namespace tf_loadout_choice;
	const Choice *ak = FindByClassname( "weapon_ak47" ), *usp = FindByClassname( "weapon_hkusp" ), *knife = FindByClassname( "weapon_knife" ), *m61 = FindByClassname( "weapon_m61" );
	Loadout l = {};
	l.slot[(int)Slot::Primary] = ak;
	l.slot[(int)Slot::Secondary] = usp;
	l.slot[(int)Slot::Melee] = knife;
	l.slot[(int)Slot::Explosive] = m61;
	l.count[(int)Slot::Primary] = l.count[(int)Slot::Secondary] = l.count[(int)Slot::Melee] = 1;
	l.count[(int)Slot::Explosive] = 2;
	tf_hostage_memory::PenaltyLoadout( l );
	Check( !l.slot[(int)Slot::Primary] && !l.slot[(int)Slot::Explosive] && !l.slot[(int)Slot::Flash] && l.count[(int)Slot::Explosive] == 0, "P15cm.4 PenaltyLoadout: the primary and the grenades are cleared" );
	Check( l.slot[(int)Slot::Secondary] == usp && l.slot[(int)Slot::Melee] == knife, "P15cm.4 PenaltyLoadout: the secondary and the melee weapon are kept" );
	Loadout n = {};
	n.slot[(int)Slot::Primary] = ak;
	tf_hostage_memory::PenaltyLoadout( n );
	Check( n.slot[(int)Slot::Secondary] && !strcmp( n.slot[(int)Slot::Secondary]->classname, "weapon_hkusp" ) && n.count[(int)Slot::Secondary] == 1, "P15cm.4 PenaltyLoadout: no secondary -> the HK USP" );
	Check( n.slot[(int)Slot::Melee] == knife && n.count[(int)Slot::Melee] == 1, "P15cm.4 PenaltyLoadout: no melee weapon -> the knife" );
	Parsed p = {};
	p.loadout = n;
	Check( Validate( p ).kind == ValidityKind::Valid && LoadoutCost( n ) <= kBudget, "P15cm.4 PenaltyLoadout: the result is a valid loadout inside the budget" );
	Check( !strcmp( tf_hostage_memory::kPenaltySecondary, "weapon_hkusp" ) && FindByClassname( tf_hostage_memory::kPenaltySecondary ), "P15cm.4 kPenaltySecondary is a catalogue row" );
}

void TestGunfightLog( void )
{
	FightLog log;
	const float at[3] = { 0, 0, 0 };
	Check( GunfightNear( log, at, 10.0f ) == -1, "P15cm.3 GunfightNear: an empty log -> -1" );
	const float in[3] = { 393.6f, 0, 0 }, out[3] = { 393.8f, 0, 0 };
	AddFight( log, in, 10.0f, FightEvent::Shot );
	Check( GunfightNear( log, at, 10.5f ) == 0, "P15cm.3 GunfightNear: a mark at 393.6 u is in (10 m)" );
	FightLog l2;
	AddFight( l2, out, 10.0f, FightEvent::Shot );
	Check( GunfightNear( l2, at, 10.5f ) == -1, "P15cm.3 GunfightNear: a mark at 393.8 u is out" );
	Check( GunfightNear( log, at, 12.99f ) == 0 && GunfightNear( log, at, 13.01f ) == -1, "P15cm.3 GunfightNear: 2.99 s old is in, 3.01 s old is out" );
	Check( GunfightNear( log, at, 9.0f ) == -1, "P15cm.3 GunfightNear: a mark from the future is ignored" );
	const float p1[3] = { 300, 0, 0 }, p2[3] = { 100, 0, 0 };
	FightLog l3;
	AddFight( l3, p1, 10.0f, FightEvent::Impact );
	AddFight( l3, p2, 10.0f, FightEvent::Explosion );
	Check( GunfightNear( l3, at, 10.5f ) == 1, "P15cm.3 GunfightNear: the nearest of two marks (index 1)" );
	FightLog ring;
	for( int i = 0; i < kFightMarks + 5; i++ )
	{
		const float p[3] = { 1000.0f, 0, 0 };
		AddFight( ring, p, 1.0f, FightEvent::Shot );
	}
	const float near0[3] = { 5, 0, 0 };
	AddFight( ring, near0, 1.0f, FightEvent::Shot );
	Check( ring.count == kFightMarks && ring.next == 6 && GunfightNear( ring, at, 1.5f ) == 5, "P15cm.3 FightLog: the ring keeps 64 marks and overwrites the oldest" );
	Check( GunfightNear( log, at, 10.5f, 100.0f, 3.0f ) == -1 && GunfightNear( log, at, 10.5f, 400.0f, 0.4f ) == -1 && GunfightNear( log, at, 10.5f, 400.0f, 0.6f ) == 0, "P15cm.3 GunfightNear: the radius and window arguments" );
	Check( GunfightNear( log, at, 10.0f, 400.0f, 0.0f ) == 0, "P15cm.3 GunfightNear: a window of 0 takes the marks of this very instant" );
}

void TestReactToFight( void )
{
	Check( ReactToFight( Trait::Coward, true ) == FightReaction::FleeToCover && ReactToFight( Trait::Coward, false ) == FightReaction::FleeToCover, "P15cm.3 ReactToFight: a coward flees, following or not (H22)" );
	Check( ReactToFight( Trait::Neutral, true ) == FightReaction::Pause && ReactToFight( Trait::Neutral, false ) == FightReaction::None, "P15cm.3 ReactToFight: a neutral pauses only while following (H21)" );
	Check( ReactToFight( Trait::Brave, true ) == FightReaction::None && ReactToFight( Trait::Brave, false ) == FightReaction::None, "P15cm.3 ReactToFight: a brave ignores it" );
}

void TestPickCover( void )
{
	Check( PickCover( nullptr, 0 ) == -1, "P15cm.3 PickCover: no candidates -> -1" );
	CoverCand a[4] = { { 100, false, true }, { 100, true, false }, { 600, true, true }, { 900, true, true } };
	Check( PickCover( a, 4 ) == -1, "P15cm.3 PickCover: none reachable and hidden within 15 m -> -1 (a hidden one at 600 u > 590.5 u is refused)" );
	a[2].pathLen = 590.5f;
	Check( PickCover( a, 4 ) == 2, "P15cm.3 PickCover: a hidden reachable one at 590.5 u is taken" );
	a[3].pathLen = 200.0f;
	Check( PickCover( a, 4 ) == 3, "P15cm.3 PickCover: the shortest hidden reachable path wins" );
	a[2].pathLen = 200.0f;
	Check( PickCover( a, 4 ) == 2, "P15cm.3 PickCover: ties go to the first" );
	Check( PickCover( a, 2 ) == -1, "P15cm.3 PickCover: n limits the list" );
}

void TestFollowStep( void )
{
	Check( FollowStep( 59.0f, true ) == FollowMove::Stand && FollowStep( 59.0f, true, FollowMove::Walk ) == FollowMove::Stand, "P15cm.3 FollowStep: 59.0 u (1.5 m) stands, even after a walk" );
	Check( FollowStep( 59.2f, true ) == FollowMove::Stand, "P15cm.3 FollowStep: 59.2 u from standing: still standing (the band up to 3 m)" );
	Check( FollowStep( 59.2f, true, FollowMove::Walk ) == FollowMove::Walk && FollowStep( 59.2f, true, FollowMove::Run ) == FollowMove::Walk, "P15cm.3 FollowStep: 59.2 u after moving: keeps walking until 1.5 m" );
	Check( FollowStep( 118.1f, true ) == FollowMove::Stand && FollowStep( 118.2f, true ) == FollowMove::Walk, "P15cm.3 FollowStep: 118.1 u (3 m) stands, 118.2 u walks" );
	Check( FollowStep( 196.8f, true ) == FollowMove::Walk && FollowStep( 197.0f, true ) == FollowMove::Run, "P15cm.3 FollowStep: walks up to 196.9 u (5 m), runs beyond" );
	Check( FollowStep( 984.2f, false ) == FollowMove::Wait && FollowStep( 984.4f, false ) == FollowMove::Wait, "P15cm.3b FollowStep: no path: waits at any distance (it was: runs to 25 m)" );
	Check( FollowStep( 78.7f, false ) == FollowMove::Wait && FollowStep( 1181.1f, false ) == FollowMove::Wait && FollowStep( 78.7f, false, FollowMove::Walk ) == FollowMove::Wait, "P15cm.3b FollowStep: no path at 2 m and at 30 m: Wait, even after a walk" );
	Check( FollowStep( 984.4f, true ) == FollowMove::Run && FollowStep( 3000.0f, true ) == FollowMove::Run, "P15cm.3 FollowStep: Wait only without a path" );
	Check( FollowStep( 10.0f, false ) == FollowMove::Stand && FollowStep( 2000.0f, false ) == FollowMove::Wait, "P15cm.3 FollowStep: near it stands even with no path" );
	Check( !strcmp( FollowMoveName( FollowMove::Stand ), "stand" ) && !strcmp( FollowMoveName( FollowMove::Walk ), "walk" ) && !strcmp( FollowMoveName( FollowMove::Run ), "run" ) && !strcmp( FollowMoveName( FollowMove::Wait ), "wait" )
		&& FollowMoveName( (FollowMove)9 )[0] == 0, "P15cm.3 FollowMoveName" );
	Check( BlocksLeader( 39.3f, 40.1f ) && !BlocksLeader( 39.5f, 40.1f ) && !BlocksLeader( 39.0f, 40.0f ) && !BlocksLeader( 20.0f, -50.0f ), "P15cm.3 BlocksLeader: within 1 m and above 40 u/s toward it" );
}

// P15cm.3b: a walker keeps walking until the leader is 1 m beyond the running range (found by the evidence run: a hostage hovering at 5 m switched every think)
void TestFollowHysteresis( void )
{
	Check( FollowStep( 220.0f, true, FollowMove::Walk ) == FollowMove::Walk && FollowStep( 236.2f, true, FollowMove::Walk ) == FollowMove::Walk, "P15cm.3b FollowStep: a walker keeps walking up to 236.2 u (6 m)" );
	Check( FollowStep( 236.4f, true, FollowMove::Walk ) == FollowMove::Run && FollowStep( 220.0f, true, FollowMove::Run ) == FollowMove::Run && FollowStep( 220.0f, true ) == FollowMove::Run, "P15cm.3b FollowStep: beyond 6 m it runs; a runner and a starter run at 220 u" );
	Check( FollowStep( 196.8f, true, FollowMove::Run ) == FollowMove::Walk && FollowStep( 120.0f, true, FollowMove::Run ) == FollowMove::Walk, "P15cm.3b FollowStep: a runner walks again within 5 m" );
}

// P15cm.3b (H42): the links a hostage takes
void TestHostageLinks( void )
{
	const unsigned short J = kLinkFlagJump, D = kLinkFlagDouble, C = kLinkFlagCrouchJump;
	auto may = []( unsigned short f, unsigned char der, float rise, float gap ) { const LinkFacts l = { f, der, rise, gap }; return HostageMayTake( l ); };
	Check( may( 0, 0, 0.0f, 50.0f ) && may( 0, 0, 14.0f, 300.0f ) && may( 0, 0, -400.0f, 10.0f ), "P15cm.3b HostageMayTake: a plain (walk or crouch) link is the graph's business: true" );
	Check( !may( D, 0, 0.0f, 10.0f ) && !may( D | J, 0, 0.0f, 10.0f ), "P15cm.3b HostageMayTake: a boost (double) jump link: false, even a short one" );
	Check( !may( J | C, 0, 10.0f, 50.0f ) && !may( C, 0, 10.0f, 50.0f ), "P15cm.3b HostageMayTake: a crouch-jump link: false" );
	Check( may( J, 0, 46.0f, 50.0f ) && !may( J, 0, 46.1f, 50.0f ), "P15cm.3b HostageMayTake: a jump up 46.0 u: true, 46.1 u: false" );
	Check( may( J, 0, 20.0f, 96.0f ) && !may( J, 0, 20.0f, 96.1f ), "P15cm.3b HostageMayTake: a jump 96.0 u across: true, 96.1 u: false" );
	Check( !may( J, 0, 46.1f, 96.1f ) && may( J, 0, 0.0f, 0.0f ), "P15cm.3b HostageMayTake: both limits broken: false; a jump in place: true" );
	Check( may( J, 0, -100.0f, 96.0f ) && !may( J, 0, -100.0f, 96.1f ), "P15cm.3b HostageMayTake: a jump down is bounded by the gap, not the rise" );
	Check( may( J, 0, -210.0f, 50.0f ) && !may( J, 0, -210.1f, 50.0f ), "P15cm.3b HostageMayTake: a jump that falls more than 210 u: false" );
	Check( may( 0, kLinkDerivedDropBit, -210.0f, 300.0f ) && !may( 0, kLinkDerivedDropBit, -210.1f, 300.0f ), "P15cm.3b HostageMayTake: a drop of 210.0 u: true, 210.1 u: false" );
	Check( may( 0, kLinkDerivedDropBit, -60.0f, 400.0f ) && may( 0, kLinkDerivedDropBit, 5.0f, 10.0f ), "P15cm.3b HostageMayTake: a drop has no gap limit; a drop link that does not fall: true" );
	Check( !may( J, kLinkDerivedDropBit, 50.0f, 10.0f ) && may( J, kLinkDerivedDropBit, -150.0f, 60.0f ), "P15cm.3b HostageMayTake: a jump that is also a drop answers to both limits" );
	Check(( kAbilityHostage & 1u ) && ( kAbilityHostage & 2u ) && ( kAbilityHostage & 4u ) && ( kAbilityHostage & 8u ) && ( kAbilityHostage & 64u ) && !( kAbilityHostage & 16u ) && !( kAbilityHostage & 32u ),
		"P15cm.3b kAbilityHostage: walk, run, crouch, jump, drop; not swim and not ladder" );
}

// P15cm.3b (H43): a body that blocks the hostage
void TestHostageBlocked( void )
{
	Check( OnBlocked( true, false, 0.0f, false, 0.0f, 0.0f ) == BlockedAction::SideStep && OnBlocked( true, true, 9.0f, true, 1.0f, 100.0f ) == BlockedAction::SideStep, "P15cm.3b OnBlocked: its own leader: SideStep, whatever else holds" );
	Check( OnBlocked( false, true, 9.0f, true, 1.0f, 100.0f ) == BlockedAction::Slide, "P15cm.3b OnBlocked: the slide past moved it: Slide, even after a long block" );
	Check( OnBlocked( false, false, 1.49f, true, 1.0f, 100.0f ) == BlockedAction::Slide && OnBlocked( false, false, 0.0f, false, 0.0f, 0.0f ) == BlockedAction::Slide, "P15cm.3b OnBlocked: blocked 1.49 s: still Slide" );
	Check( OnBlocked( false, false, 1.5f, true, 200.0f, 100.0f ) == BlockedAction::Reroute, "P15cm.3b OnBlocked: blocked 1.5 s, a re-route at exactly 2.0x the remaining route: Reroute" );
	Check( OnBlocked( false, false, 1.5f, true, 200.1f, 100.0f ) == BlockedAction::Wait, "P15cm.3b OnBlocked: a re-route at 2.001x: Wait" );
	Check( OnBlocked( false, false, 5.0f, false, 10.0f, 100.0f ) == BlockedAction::Wait, "P15cm.3b OnBlocked: no other way: Wait for him to move" );
	Check( !strcmp( BlockedActionName( BlockedAction::Slide ), "slide" ) && !strcmp( BlockedActionName( BlockedAction::Reroute ), "reroute" ) && !strcmp( BlockedActionName( BlockedAction::Wait ), "wait" )
		&& !strcmp( BlockedActionName( BlockedAction::SideStep ), "sidestep" ) && BlockedActionName( BlockedAction::Count )[0] == 0 && BlockedActionName( (BlockedAction)99 )[0] == 0, "P15cm.3b BlockedActionName: every action and out of range" );
	Check( kBlockedReplan == 1.5f && kBlockedAvoid == 5.0f && kBlockedDetour == 2.0f, "P15cm.3b the blocked constants: 1.5 s, 5 s, 2 x" );
	Check( !strcmp( SeqName( Seq::Jump, 0 ), "jump" ) && !strcmp( SeqName( Seq::Fall, 0 ), "fall" ) && SeqName( Seq::Fall, 1 ) == nullptr && !strcmp( SeqRoleName( Seq::Jump ), "jump" ) && !strcmp( SeqRoleName( Seq::Fall ), "fall" ), "P15cm.3b SeqName: the Jump and Fall roles (P15cq.2: the new models' jump and fall)" );
}

// P15cm.6b: the tie-break of two bodies that block each other, and the no-route hop
void TestHostageYield( void )
{
	const float M = kInchesPerMeter;
	auto F = []( bool hostage, bool following, float dist, int idx ) { BodyFacts b = { hostage, following, dist, idx }; return b; };
	Check( YieldsTo( F( true, true, 0.0f, 1 ), F( false, false, 0.0f, 2 )) && YieldsTo( F( true, false, 5.0f, 9 ), F( false, true, 0.0f, 1 )), "P15cm.6b YieldsTo: a player, bot or NPC in the way: the hostage always yields" );
	Check( !YieldsTo( F( true, true, 9.0f * M, 5 ), F( true, false, 0.0f, 3 )) && YieldsTo( F( true, false, 0.0f, 3 ), F( true, true, 9.0f * M, 5 )), "P15cm.6b YieldsTo: a hostage that follows beats one that stands, whatever the index and distance" );
	Check( YieldsTo( F( true, true, 6.0f * M, 3 ), F( true, true, 4.0f * M, 7 )) && !YieldsTo( F( true, true, 4.0f * M, 7 ), F( true, true, 6.0f * M, 3 )), "P15cm.6b YieldsTo: two followers: the one farther from its leader yields, whatever the index" );
	Check( !YieldsTo( F( true, true, 5.0f * M, 3 ), F( true, true, 4.0f * M + 0.5f, 7 )) && YieldsTo( F( true, true, 5.0f * M, 7 ), F( true, true, 4.0f * M + 0.5f, 3 )), "P15cm.6b YieldsTo: two followers within 1 m of each other: the higher index yields" );
	Check( YieldsTo( F( true, false, 0.0f, 9 ), F( true, false, 0.0f, 4 )) && !YieldsTo( F( true, false, 0.0f, 4 ), F( true, false, 0.0f, 9 )), "P15cm.6b YieldsTo: two that stand: the higher index yields" );
	for( int a = 1; a <= 6; a++ )
		for( int b = 1; b <= 6; b++ )
			for( int fa = 0; fa < 2; fa++ )
				for( int fb = 0; fb < 2; fb++ )
				{
					if( a == b )
						continue;
					const BodyFacts x = F( true, fa != 0, a * 1.3f * M, a ), y = F( true, fb != 0, b * 1.3f * M, b );
					if( YieldsTo( x, y ) == YieldsTo( y, x ))
						Check( false, "P15cm.6b YieldsTo: exactly one of two hostages yields (never both, never neither)" );
				}
	Check( true, "P15cm.6b YieldsTo: exactly one of two hostages yields, over 120 pairs" );
	Check( kYieldAfter == 2.0f && kYieldDist == 96.0f && kYieldHold == 3.0f && kYieldLeaderMargin == M, "P15cm.6b the yield constants: 2 s, 96 u, 3 s, 1 m" );
	Check( !NoRouteHop( 2.4f, 10.0f * M ) && NoRouteHop( 2.5f, 10.0f * M ) && NoRouteHop( 60.0f, 2.0f * M ), "P15cm.6b NoRouteHop: not before 2.5 s without a route, then yes" );
	Check( !NoRouteHop( 9.0f, kFollowNear ) && NoRouteHop( 9.0f, kFollowNear + 1.0f ) && !NoRouteHop( 0.0f, 100.0f * M ), "P15cm.6b NoRouteHop: never within 1.5 m of the leader, never with a route" );
	Check( kNoRouteGrace == 2.5f && kHopDist == 160.0f && kHopGap == 1.0f && kHopRise == 60.0f && kNoRouteCallBack == 5.0f, "P15cm.6b the hop constants: 2.5 s, 160 u, 1 s, 60 u, 5 s" );
}

// P15cm.5: the TFHostage message
void TestHostageMsg( void )
{
	unsigned char b[4] = { 9, 9, 9, 9 };
	int kind = -1, killer = -1;
	HudCounts c = { -1, -1, -1 };
	HudCounts in = { 4, 0, 0 };
	Check( EncodeCounts( in, b ) == 4 && b[0] == 0 && b[1] == 4 && b[2] == 0 && b[3] == 0, "P15cm.5 EncodeCounts 4/0/0: kind 0, three bytes, size 4" );
	Check( DecodeHostageMsg( b, 4, kind, c, killer ) && kind == 0 && c.alive == 4 && c.rescued == 0 && c.dead == 0, "P15cm.5 DecodeHostageMsg: the round trip 4/0/0" );
	in = { 255, 255, 255 };
	EncodeCounts( in, b );
	Check( DecodeHostageMsg( b, 4, kind, c, killer ) && c.alive == 255 && c.rescued == 255 && c.dead == 255, "P15cm.5 the round trip 255/255/255" );
	in = { 300, 1000, 256 };
	EncodeCounts( in, b );
	Check( b[1] == 255 && b[2] == 255 && b[3] == 255, "P15cm.5 EncodeCounts: 300, 1000 and 256 clamp to 255" );
	in = { -1, -50, 2 };
	EncodeCounts( in, b );
	Check( b[1] == 0 && b[2] == 0 && b[3] == 2, "P15cm.5 EncodeCounts: negative values clamp to 0" );
	in = { 2, 1, 1 };
	EncodeCounts( in, b );
	Check( DecodeHostageMsg( b, 4, kind, c, killer ) && c.alive == 2 && c.rescued == 1 && c.dead == 1, "P15cm.5 the round trip 2/1/1" );
	Check( EncodeKilled( 5, b ) == 2 && b[0] == 1 && b[1] == 5, "P15cm.5 EncodeKilled 5: kind 1, the index, size 2" );
	kind = -1; killer = -1;
	Check( DecodeHostageMsg( b, 2, kind, c, killer ) && kind == 1 && killer == 5, "P15cm.5 DecodeHostageMsg: kind 1 gives the killer" );
	EncodeKilled( 0, b );
	Check( b[1] == 1, "P15cm.5 EncodeKilled 0 clamps to 1" );
	EncodeKilled( 99, b );
	Check( b[1] == 32, "P15cm.5 EncodeKilled 99 clamps to 32" );
	b[0] = 1; b[1] = 7;
	Check( DecodeHostageMsg( b, 4, kind, c, killer ) && kind == 1 && killer == 7, "P15cm.5 a kind 1 message longer than 2 bytes still decodes" );
	b[0] = 0; b[1] = 1; b[2] = 2; b[3] = 3;
	Check( !DecodeHostageMsg( b, 3, kind, c, killer ) && !DecodeHostageMsg( b, 1, kind, c, killer ) && !DecodeHostageMsg( b, 0, kind, c, killer ) && !DecodeHostageMsg( b, -4, kind, c, killer ),
		"P15cm.5 DecodeHostageMsg: a counts message shorter than 4 bytes, 1 byte, 0 bytes and a negative size: false" );
	b[0] = 1;
	Check( !DecodeHostageMsg( b, 1, kind, c, killer ), "P15cm.5 DecodeHostageMsg: a kill message of 1 byte: false" );
	b[0] = 2;
	Check( !DecodeHostageMsg( b, 4, kind, c, killer ) && !DecodeHostageMsg( b, 2, kind, c, killer ), "P15cm.5 DecodeHostageMsg: an unknown kind 2: false" );
	b[0] = 255;
	Check( !DecodeHostageMsg( b, 4, kind, c, killer ), "P15cm.5 DecodeHostageMsg: an unknown kind 255: false" );
	Check( !DecodeHostageMsg( nullptr, 4, kind, c, killer ), "P15cm.5 DecodeHostageMsg: nullptr: false" );
	kind = 77; c = { 8, 8, 8 }; killer = 66;
	b[0] = 5;
	DecodeHostageMsg( b, 4, kind, c, killer );
	Check( kind == 77 && c.alive == 8 && killer == 66, "P15cm.5 DecodeHostageMsg: a failed decode leaves the outputs untouched" );
	Check( kMsgMaxSize == 4 && kMsgCounts == 0 && kMsgKilled == 1, "P15cm.5 the message constants" );
}

// P15cm.5: the round-end texts
void TestHostageEndText( void )
{
	using tf_round_rules::Why;
	Check( !strcmp( RoundEndText( Why::HostagesRescued ), "All hostages have been rescued" ), "P15cm.5 RoundEndText HostagesRescued" );
	Check( !strcmp( RoundEndText( Why::HostagesNotRescued ), "The hostages have not been rescued" ), "P15cm.5 RoundEndText HostagesNotRescued" );
	Check( !strcmp( RoundEndText( Why::LastHostageKilled ), "%s killed the last hostage" ), "P15cm.5 RoundEndText LastHostageKilled" );
	Check( !strcmp( RoundEndText( Why::HostagesDead ), "Every hostage is dead" ), "P15cm.5 RoundEndText HostagesDead" );
	bool others = true;
	for( int w = (int)Why::None; w <= (int)Why::ZombiesEliminated; w++ )
		others = others && RoundEndText( (Why)w ) == nullptr;
	Check( others, "P15cm.5 RoundEndText: nullptr for every reason None .. ZombiesEliminated" );
	Check( RoundEndText( (Why)( (int)Why::HostagesDead + 1 )) == nullptr && RoundEndText( (Why)200 ) == nullptr, "P15cm.5 RoundEndText: nullptr past the end" );
	const char *t = RoundEndText( Why::LastHostageKilled );
	int percents = 0, others2 = 0;
	for( const char *p = t; *p; p++ )
		if( *p == '%' )
		{
			if( p[1] == 's' ) percents++;
			else others2++;
		}
	Check( percents == 1 && others2 == 0, "P15cm.5 the LastHostageKilled text holds exactly one %s" );
	int plain = 0;
	for( Why w : { Why::HostagesRescued, Why::HostagesNotRescued, Why::HostagesDead } )
		plain += strchr( RoundEndText( w ), '%' ) == nullptr ? 1 : 0;
	Check( plain == 3, "P15cm.5 the other three texts hold no format character" );
	Check( !strcmp( kKillFeedVictim, "a hostage" ), "P15cm.5 the kill-feed victim is \"a hostage\"" );
}

// P15cm.5: when the counts are drawn
void TestShowsHostageCounts( void )
{
	using tf_round_rules::Phase;
	Check( ShowsHostageCounts( 7, (int)Phase::Freeze ) && ShowsHostageCounts( 7, (int)Phase::Live ) && ShowsHostageCounts( 7, (int)Phase::Ended ), "P15cm.5 ShowsHostageCounts: mode 7 in Freeze, Live and Ended" );
	Check( !ShowsHostageCounts( 7, (int)Phase::Idle ) && !ShowsHostageCounts( 7, -1 ) && !ShowsHostageCounts( 7, 4 ), "P15cm.5 ShowsHostageCounts: mode 7 Idle, -1 and past the end: false" );
	bool other = false;
	for( int m = 0; m <= 6; m++ )
		for( int p = 0; p <= 3; p++ )
			other = other || ShowsHostageCounts( m, p );
	Check( !other && !ShowsHostageCounts( 8, 2 ) && !ShowsHostageCounts( -1, 2 ), "P15cm.5 ShowsHostageCounts: modes 0..6, 8 and -1 never" );
}

// P15cm.5: the three frames above the bottom clock
// P15cm.7b (H48), P15cq.1 (H54-H56, H80): the weapon rules of a hostage round, loadout and pick-up, for every registry weapon and both teams
void TestHostageBan( void )
{
	namespace hb = tf_hostage_ban;
	using WC = tf_weapon_registry::WeaponClass;
	using T = hb::Team;
	using U = hb::Use;
	// by class: the Rebel loadout allow-list (the frag is the only grenade)
	Check( hb::Allowed( T::Rebel, WC::Pistol, false, U::Loadout ) && hb::Allowed( T::Rebel, WC::Shotgun, false, U::Loadout ) && hb::Allowed( T::Rebel, WC::SubmachineGun, false, U::Loadout ) && hb::Allowed( T::Rebel, WC::Melee, false, U::Loadout ) && hb::Allowed( T::Rebel, WC::Shield, false, U::Loadout ), "hostage ban: a Rebel loadout allows pistols, shotguns, sub machine guns, melee and the shield" );
	Check( hb::Banned( T::Rebel, WC::Rifle, false, U::Loadout ) && hb::Banned( T::Rebel, WC::MarksmanRifle, false, U::Loadout ) && hb::Banned( T::Rebel, WC::SniperRifle, false, U::Loadout ), "hostage ban: a Rebel loadout bans rifles, marksman rifles and sniper rifles" );
	Check( hb::Allowed( T::Rebel, WC::Grenade, true, U::Loadout ) && hb::Banned( T::Rebel, WC::Grenade, false, U::Loadout ), "hostage ban: a Rebel loadout holds the frag, not the flashbang (H54)" );
	Check( hb::Allowed( T::Rebel, WC::Equipment, false, U::Loadout ) && hb::Allowed( T::Rebel, WC::Tool, false, U::Loadout ), "hostage ban: the C4 and the dev tool are not guns (allowed)" );
	Check( hb::Banned( T::SpecialForce, WC::Grenade, true, U::Loadout ) && hb::Banned( T::SpecialForce, WC::Grenade, true, U::Pickup ) && hb::Allowed( T::SpecialForce, WC::Grenade, false, U::Loadout ) && hb::Allowed( T::SpecialForce, WC::Grenade, false, U::Pickup ), "hostage ban: Special Force has no frag (loadout and pick-up), the flashbang stays (H55)" );
	// every registry weapon, both teams, both uses
	int checked = 0, wrong = 0, rebelPickupBanned = 0, otherBanned = 0;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		const bool expl = hb::IsExplosiveGrenade( e.weaponId );
		const bool gunBanned = e.weaponClass == WC::Rifle || e.weaponClass == WC::MarksmanRifle || e.weaponClass == WC::SniperRifle;
		const bool rebelLoadoutBan = gunBanned || ( e.weaponClass == WC::Grenade && !expl );
		const bool sfBan = e.weaponClass == WC::Grenade && expl;
		checked++;
		if( hb::Banned( T::Rebel, e.weaponClass, expl, U::Loadout ) != rebelLoadoutBan )
			wrong++;
		if( hb::Banned( T::SpecialForce, e.weaponClass, expl, U::Loadout ) != sfBan || hb::Banned( T::SpecialForce, e.weaponClass, expl, U::Pickup ) != sfBan )
			wrong++;
		if( hb::Banned( T::Rebel, e.weaponClass, expl, U::Pickup ))
			rebelPickupBanned++;
		if( hb::Banned( T::Other, e.weaponClass, expl, U::Loadout ) || hb::Banned( T::Other, e.weaponClass, expl, U::Pickup ))
			otherBanned++;
		const char *n = e.classname;
		const bool banNamed = !strcmp( n, "weapon_ak47" ) || !strcmp( n, "weapon_m4a1" ) || !strcmp( n, "weapon_awp" ) || !strcmp( n, "weapon_aug" ) || !strcmp( n, "weapon_flashbang" ) || !strcmp( n, "weapon_famasg2" );
		const bool allowNamed = !strcmp( n, "weapon_hkusp" ) || !strcmp( n, "weapon_m3" ) || !strcmp( n, "weapon_xm1014" ) || !strcmp( n, "weapon_mp5navy" ) || !strcmp( n, "weapon_p90" ) || !strcmp( n, "weapon_knife" ) || !strcmp( n, "weapon_ballisticshield" ) || !strcmp( n, "weapon_serbu" ) || !strcmp( n, "weapon_deagle" ) || !strcmp( n, "weapon_m61" );
		const bool b = hb::Banned( T::Rebel, e.weaponClass, expl, U::Loadout );
		if(( banNamed && !b ) || ( allowNamed && b ))
			wrong++;
		if( !strcmp( n, "weapon_m61" ) && !hb::Banned( T::SpecialForce, e.weaponClass, expl, U::Loadout ))
			wrong++;
	}
	Check( checked == tf_weapon_registry::Count() && checked > 30 && wrong == 0, "hostage ban: every registry weapon follows its rule (Rebel loadout: AK-47, M4A1, AWP, AUG, FAMAS and the flashbang banned, USP, Deagle, M3, XM1014, MP5, P90, Serbu, knife, shield and the M61 allowed; Special Force: only the M61 banned)" );
	Check( rebelPickupBanned == 0, "hostage ban: a Rebel may pick up every weapon (H56)" );
	Check( otherBanned == 0, "hostage ban: another team (and every other mode) is never banned" );
	// a weapon of a class nobody listed is banned from the Rebel loadout (the allow-list) but may be picked up: the class count is pinned so a new class has to be decided here
	Check( (int)WC::Shield == 10, "hostage ban: the registry has 11 weapon classes (a new one must be decided in tf_hostage_ban.h)" );
	Check( hb::Banned( T::Rebel, (WC)50, false, U::Loadout ) && hb::Allowed( T::Rebel, (WC)50, false, U::Pickup ), "hostage ban: an unknown class is banned from the Rebel loadout, not from the pick-up" );
}

// P15cq.1 (D1.2): which grenade is the explosive one
void TestExplosiveGrenade( void )
{
	auto IdOf = []( const char *cn ) { const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( cn ); return e ? e->weaponId : -2; };
	namespace hb = tf_hostage_ban;
	Check( hb::IsExplosiveGrenade( IdOf( "weapon_m61" )), "explosive grenade: the M61 is" );
	Check( !hb::IsExplosiveGrenade( IdOf( "weapon_flashbang" )), "explosive grenade: the flashbang is not" );
	Check( !hb::IsExplosiveGrenade( IdOf( "weapon_ak47" )) && !hb::IsExplosiveGrenade( IdOf( "weapon_knife" )), "explosive grenade: a gun and the knife are not" );
	Check( !hb::IsExplosiveGrenade( 0 ) && !hb::IsExplosiveGrenade( -1 ) && !hb::IsExplosiveGrenade( 999 ), "explosive grenade: ids 0, -1 and 999 are not" );
}

// P15cm.7d (H51): the spectator text never overlaps the hostage counts, at any size, whatever the line height
void TestSpectateTextTop( void )
{
	const int sizes[5][2] = { { 1600, 900 }, { 1920, 1080 }, { 1024, 768 }, { 1280, 720 }, { 640, 360 } };
	for( int i = 0; i < 5; i++ )
	{
		const hud_panels::Metrics m = { sizes[i][0], sizes[i][1], 1.0f };
		const hud_panels::HostageLayout H = hud_panels::LayoutHostage( m );
		const int lineH = m.screenH >= 1000 ? 18 : ( m.screenH >= 700 ? 14 : 10 );
		const int bottom = hud_panels::SpectateTextTop( m, lineH, true ) + lineH * 2 + 4;
		char name[128];
		snprintf( name, sizeof( name ), "P15cm.7d SpectateTextTop %dx%d: both lines end above the hostage frames", m.screenW, m.screenH );
		Check( bottom <= H.frame[0].y, name );
		snprintf( name, sizeof( name ), "P15cm.7d SpectateTextTop %dx%d: never lower than the usual place, and the usual place when no counts are shown", m.screenW, m.screenH );
		Check( hud_panels::SpectateTextTop( m, lineH, true ) <= m.screenH - lineH * 5 && hud_panels::SpectateTextTop( m, lineH, false ) == m.screenH - lineH * 5, name );
		snprintf( name, sizeof( name ), "P15cm.7d SpectateTextTop %dx%d: on the screen", m.screenW, m.screenH );
		Check( hud_panels::SpectateTextTop( m, lineH, true ) >= 0, name );
	}
}

void TestHostageLayout( void )
{
	const int sizes[3][2] = { { 1600, 900 }, { 1920, 1080 }, { 1024, 768 } };
	for( int i = 0; i < 3; i++ )
	{
		const hud_panels::Metrics m = { sizes[i][0], sizes[i][1], 1.0f };
		const hud_panels::HostageLayout H = hud_panels::LayoutHostage( m );
		const hud_panels::ClockLayout C = hud_panels::LayoutClock( m );
		char name[96];
		bool inside = true, ordered = true, aboveClock = true, centred = true, same = true;
		for( int k = 0; k < 3; k++ )
		{
			inside = inside && H.frame[k].x >= 0 && H.frame[k].x + H.frame[k].w <= m.screenW && H.frame[k].y >= 0;
			inside = inside && H.label[k].x >= H.frame[k].x && H.label[k].x + H.label[k].w <= H.frame[k].x + H.frame[k].w && H.field[k].x + H.field[k].w <= H.frame[k].x + H.frame[k].w;
			inside = inside && H.field[k].y >= H.frame[k].y && H.field[k].y + H.field[k].h <= H.frame[k].y + H.frame[k].h;
			same = same && H.frame[k].w == H.frame[0].w && H.frame[k].h == H.frame[0].h && H.frame[k].y == H.frame[0].y;
			aboveClock = aboveClock && H.frame[k].y + H.frame[k].h < C.box.y;
			if( k > 0 )
				ordered = ordered && H.frame[k].x >= H.frame[k - 1].x + H.frame[k - 1].w;
		}
		const int left = H.frame[0].x, right = m.screenW - ( H.frame[2].x + H.frame[2].w );
		centred = left - right >= -1 && left - right <= 1;
		snprintf( name, sizeof( name ), "P15cm.5 LayoutHostage %dx%d: inside the screen and the frames", m.screenW, m.screenH );
		Check( inside, name );
		snprintf( name, sizeof( name ), "P15cm.5 LayoutHostage %dx%d: three equal frames, left to right, centred, above the clock", m.screenW, m.screenH );
		Check( same && ordered && centred && aboveClock, name );
	}
}
// ---- P15ct.7 (H96 to H104): the strict follow ----
void TestFollowTrail( void )
{
	using namespace tf_hostage_follow;
	const auto Near = []( float a, float b ) { return fabsf( a - b ) < 0.05f; };
	Trail t;
	const float o[3] = { 0, 0, 0 }, a[3] = { 10, 0, 0 }, b[3] = { 15.9f, 0, 0 }, c[3] = { 16, 0, 0 };
	Check( t.Count() == 0 && t.At( 0 ).time == 0.0f && t.LengthFrom( 0, o ) == 0.0f && t.Nearest( o, 0, 100.0f ) == -1 && t.PointBehindHead( 10.0f ) == -1, "P15ct.7 Trail: an empty trail has no points, no length, no nearest point and no place" );
	Check( t.Sample( o, 0.0f, 0 ) == 1 && t.Count() == 1, "P15ct.7 Trail.Sample: the first sample is added" );
	Check( t.Sample( a, 0.1f, 0 ) == 0 && t.Sample( b, 0.2f, 0 ) == 0 && t.Count() == 1, "P15ct.7 Trail.Sample: 10 u and 15.9 u from the newest point are not added" );
	Check( t.Sample( c, 0.3f, 0 ) == 1 && t.Count() == 2, "P15ct.7 Trail.Sample: 16.0 u from the newest point is added (kTrailSpacing)" );
	Check( t.Sample( c, 0.4f, kTrailDucked ) == 1 && t.Count() == 3 && ( t.At( 2 ).flags & kTrailDucked ), "P15ct.7 Trail.Sample: a change of the state bits adds a point at once, with the bits" );
	Check( t.Sample( c, 0.5f, kTrailDucked ) == 0, "P15ct.7 Trail.Sample: the same place with the same bits is not added again" );
	const float far96[3] = { 16 + 96, 0, 0 }, far97[3] = { 16 + 96.1f, 0, 0 };
	Check( t.Sample( far96, 0.6f, kTrailDucked ) == 1 && t.Count() == 4, "P15ct.7 Trail.Sample: exactly kTrailCut (96 u) away is a walk, not a cut" );
	const float cut[3] = { 16 + 96 + 96.1f, 0, 0 };
	Check( far97[0] > 0 && t.Sample( cut, 0.7f, 0 ) == 2 && t.Count() == 1 && Near( t.At( 0 ).pos[0], cut[0] ), "P15ct.7 Trail.Sample: farther than 96 u from the newest point restarts the trail at the new point (returns 2)" );
	// the ring
	Trail r;
	for( int i = 0; i < 600; i++ )
	{
		const float p[3] = { 16.0f * i, 0, 0 };
		r.Sample( p, 0.1f * i, 0 );
	}
	Check( r.Count() == kTrailPoints && r.Dropped() == 600 - kTrailPoints && Near( r.At( 0 ).pos[0], 16.0f * ( 600 - kTrailPoints )) && Near( r.At( kTrailPoints - 1 ).pos[0], 16.0f * 599 ), "P15ct.7 Trail: the ring keeps the newest 512 points in order (the oldest are dropped and counted)" );
	Check( Near( r.At( -3 ).pos[0], r.At( 0 ).pos[0] ) && Near( r.At( 9999 ).pos[0], r.At( kTrailPoints - 1 ).pos[0] ), "P15ct.7 Trail.At: an index out of range gives the nearest end" );
	// lengths, nearest, place
	Trail s;
	for( int i = 0; i < 4; i++ )
	{
		const float p[3] = { 16.0f * i, 0, 0 };
		s.Sample( p, 0.1f * i, 0 );
	}
	const float behind[3] = { -10, 0, 0 }, at2[3] = { 32, 0, 0 };
	Check( Near( s.LengthFrom( 0, o ), 48.0f ) && Near( s.LengthFrom( 0, behind ), 58.0f ) && Near( s.LengthFrom( 2, at2 ), 16.0f ) && Near( s.LengthFromPoint( 1 ), 32.0f ) && Near( s.LengthFromPoint( 3 ), 0.0f ), "P15ct.7 Trail.LengthFrom: along a straight trail (48 u; 58 u from 10 u behind it; 16 u from point 2)" );
	Check( Near( s.LengthFrom( 99, at2 ), 16.0f ) && Near( s.LengthFrom( -4, o ), 48.0f ), "P15ct.7 Trail.LengthFrom: an index out of range counts the nearest end" );
	Trail bent;
	const float b0[3] = { 0, 0, 0 }, b1[3] = { 16, 0, 0 }, b2[3] = { 16, 16, 0 }, b3[3] = { 16, 16, 20 };
	bent.Sample( b0, 0, 0 );
	bent.Sample( b1, 0, 0 );
	bent.Sample( b2, 0, 0 );
	bent.Sample( b3, 0, 0 );
	Check( Near( bent.LengthFrom( 0, b0 ), 52.0f ), "P15ct.7 Trail.LengthFrom: along a bent trail with a rise (16 + 16 + 20 = 52 u)" );
	const float near2[3] = { 33, 0, 0 }, none[3] = { 100, 0, 0 };
	Check( s.Nearest( near2, 0, 100.0f ) == 2 && s.Nearest( near2, 3, 20.0f ) == 3 && s.Nearest( near2, 3, 5.0f ) == 2 && s.Nearest( none, 0, 0.5f ) == -1, "P15ct.7 Trail.Nearest: the nearest point; from a hint it looks forward first, then at the points before it; none within reach: -1" );
	Check( s.PointBehindHead( 0.0f ) == 3 && s.PointBehindHead( 15.9f ) == 3 && s.PointBehindHead( 16.0f ) == 2 && s.PointBehindHead( 32.0f ) == 1 && s.PointBehindHead( 1000.0f ) == 0, "P15ct.7 Trail.PointBehindHead: 0 u -> the newest point, 15.9 u -> still it, 16.0 u -> the one before (edge inside), 32 u -> two before, farther than the trail -> the oldest" );
	s.DropBefore( 2 );
	Check( s.Count() == 2 && Near( s.At( 0 ).pos[0], 32.0f ) && s.Dropped() == 2, "P15ct.7 Trail.DropBefore: forgets the points before index 2" );
	s.DropBefore( 0 );
	s.DropBefore( 99 );
	Check( s.Count() == 0, "P15ct.7 Trail.DropBefore: 0 forgets nothing, beyond the end forgets all" );
	Trail f;
	const float f0[3] = { 0, 0, 0 }, f1[3] = { 16, 0, 0 }, f2[3] = { 32, 0, 0 }, f3[3] = { 48, 0, 0 };
	f.Sample( f0, 0, 0 );
	f.Sample( f1, 0, 0 );
	f.Sample( f2, 0, kTrailLadder );
	f.Sample( f3, 0, 0 );
	Check( !f.SegmentFlagged( 0, 1, kTrailLadder ) && f.SegmentFlagged( 1, 2, kTrailLadder ) && f.SegmentFlagged( 2, 2, kTrailLadder ) && !f.SegmentFlagged( 3, 3, kTrailLadder ) && !f.SegmentFlagged( 0, 3, kTrailAir ) && f.SegmentFlagged( -5, 99, kTrailLadder ) && !Trail().SegmentFlagged( 0, 3, kTrailLadder ),
		"P15ct.7 Trail.SegmentFlagged: a flagged point inside the range (ends included), outside it, another flag, out-of-range ends clamp, an empty trail" );
}

void TestFollowSlots( void )
{
	using namespace tf_hostage_follow;
	const auto Near = []( float a, float b ) { return fabsf( a - b ) < 0.05f; };
	Check( Near( SlotDistance( 0 ), 1.5f * 39.37f ) && Near( SlotDistance( 1 ), 1.5f * 39.37f + 1.1f * 39.37f ) && Near( SlotDistance( 7 ), 1.5f * 39.37f + 7 * 1.1f * 39.37f ), "P15ct.7 SlotDistance: the first follower 1.5 m behind him, each next one 1.1 m further back (H100)" );
	Check( Near( SlotDistance( 8 ), SlotDistance( 7 ) + kSlotGap ) && Near( SlotDistance( 20 ), kSlotFirst + 20 * kSlotGap ) && Near( SlotDistance( -1 ), SlotDistance( 0 )), "P15ct.7 SlotDistance: more than 8 followers: one more gap per extra (no cap, H20); a negative order counts 0" );
	const float t3[3] = { 5.0f, 3.0f, 9.0f }, tie[3] = { 2.0f, 2.0f, 2.0f }, one[1] = { 4.0f };
	Check( FileOrder( t3, 3, 0 ) == 1 && FileOrder( t3, 3, 1 ) == 0 && FileOrder( t3, 3, 2 ) == 2, "P15ct.7 FileOrder: by the time each started following (the earliest first)" );
	Check( FileOrder( tie, 3, 0 ) == 0 && FileOrder( tie, 3, 1 ) == 1 && FileOrder( tie, 3, 2 ) == 2, "P15ct.7 FileOrder: a tie goes to the lower index" );
	Check( FileOrder( one, 1, 0 ) == 0 && FileOrder( t3, 3, 7 ) == 0 && FileOrder( t3, 3, -1 ) == 0 && FileOrder( nullptr, 3, 1 ) == 0, "P15ct.7 FileOrder: a single follower, a bad index and a null list are the first" );
}

void TestFollowMode( void )
{
	using namespace tf_hostage_follow;
	ModeIn in = { 0.0f, false, false, false, true, false };
	Check( DecideMode( in ) == Mode::Stand, "P15ct.7 DecideMode: at its place and he stands: Stand" );
	in.excess = kSlotTolerance;
	in.directClear = true;
	Check( DecideMode( in ) == Mode::Stand, "P15ct.7 DecideMode: exactly the tolerance (0.3 m) behind and he stands: still Stand (edge inside), whatever the walk is" );
	in.excess = kSlotTolerance + 0.01f;
	Check( DecideMode( in ) == Mode::Direct, "P15ct.7 DecideMode: just over the tolerance and a clear straight walk: Direct" );
	in = { 0.0f, true, true, false, true, false };
	Check( DecideMode( in ) == Mode::Direct, "P15ct.7 DecideMode: at its place but he moves: not Stand (Direct)" );
	in = { 100.0f, true, false, true, true, false };
	Check( DecideMode( in ) == Mode::Trail, "P15ct.7 DecideMode: no straight walk, a trail point near with a clear walk, the stretch walkable: Trail" );
	in.directClear = true;
	Check( DecideMode( in ) == Mode::Direct, "P15ct.7 DecideMode: Direct beats Trail" );
	in = { 100.0f, true, false, true, false, false };
	Check( DecideMode( in ) == Mode::Graph, "P15ct.7 DecideMode: the stretch cannot be walked (a ladder, water): Graph" );
	in = { 100.0f, true, false, true, true, true };
	Check( DecideMode( in ) == Mode::Graph, "P15ct.7 DecideMode: the trail restarted (a teleport): Graph" );
	in = { 100.0f, true, false, false, true, false };
	Check( DecideMode( in ) == Mode::Graph, "P15ct.7 DecideMode: no trail point near with a clear walk: Graph" );
	Check( !strcmp( ModeName( Mode::Stand ), "stand" ) && !strcmp( ModeName( Mode::Direct ), "direct" ) && !strcmp( ModeName( Mode::Trail ), "trail" ) && !strcmp( ModeName( Mode::Graph ), "graph" ) && !strcmp( ModeName( Mode::Count ), "" ), "P15ct.7 ModeName: the four modes and the out of range one" );
}

void TestFollowSpeed( void )
{
	using namespace tf_hostage_follow;
	const auto Near = []( float a, float b ) { return fabsf( a - b ) < 0.05f; };
	const float run = tf_speed::kBaseMaxSpeed, walk = tf_speed::kMinMaxSpeed, crouch = tf_speed::kMinCrouchSpeed;
	Check( Near( FollowSpeed( 0.0f, 0.0f, false ), 0.0f ), "P15ct.7 FollowSpeed: he stands and it is at its place: 0" );
	Check( Near( FollowSpeed( run, 0.0f, false ), run ), "P15ct.7 FollowSpeed: he runs and it is at its place: it runs at his speed" );
	Check( Near( FollowSpeed( run, 39.37f, false ), run * 1.15f ) && Near( run * 1.15f, 169.6f ), "P15ct.7 FollowSpeed: 1 m behind a runner: capped at 1.15 x a man's run = 169.6 u/s (4.31 m/s)" );
	Check( Near( FollowSpeed( walk, 19.685f, false ), walk + 1.5f * 19.685f ), "P15ct.7 FollowSpeed: a walker with 0.5 m excess: his speed + 1.5 x the excess" );
	Check( Near( FollowSpeed( crouch, 100.0f, true ), crouch * 1.15f ) && Near( crouch * 1.15f, 56.5f ), "P15ct.7 FollowSpeed: crouched: capped at 1.15 x the crouch speed = 56.5 u/s" );
	Check( Near( FollowSpeed( 100.0f, -kSlotTolerance - 1.0f, false ), 80.0f ), "P15ct.7 FollowSpeed: ahead of its place (he turned back): 0.8 x his speed, it lets the gap open" );
	Check( Near( FollowSpeed( 100.0f, -kSlotTolerance, false ), 100.0f ), "P15ct.7 FollowSpeed: exactly the tolerance ahead of its place: not slowed (edge inside)" );
	Check( Near( FollowSpeed( 0.0f, 20.0f, false ), walk ) && Near( FollowSpeed( 0.0f, 20.0f, true ), crouch ) && Near( FollowSpeed( 0.0f, kSlotTolerance, false ), 1.5f * kSlotTolerance ), "P15ct.7 FollowSpeed: he stands and it is behind its place: at least the walk (crouched: the crouch speed); within the tolerance: only the gain (DecideMode stands it)" );
	Check( !RunGait( tf_speed::kRunThreshold ) && RunGait( tf_speed::kRunThreshold + 0.1f ) && !RunGait( 0.0f ), "P15ct.7 RunGait: 75.0 u/s walks, 75.1 u/s runs" );
}

void TestFollowRecover( void )
{
	using namespace tf_hostage_follow;
	Check( RecoverStep( 0.99f ) == Recover::None && RecoverStep( 0.0f ) == Recover::None, "P15ct.7 RecoverStep: under 1 s of stall: nothing" );
	Check( RecoverStep( 1.0f ) == Recover::Slide && RecoverStep( 1.99f ) == Recover::Slide, "P15ct.7 RecoverStep: 1.0 s to 1.99 s: the slide" );
	Check( RecoverStep( 2.0f ) == Recover::GraphAhead && RecoverStep( 2.99f ) == Recover::GraphAhead, "P15ct.7 RecoverStep: 2.0 s to 2.99 s: the graph to a point 3 m further on" );
	Check( RecoverStep( 3.0f ) == Recover::Hop && RecoverStep( 30.0f ) == Recover::Hop, "P15ct.7 RecoverStep: 3.0 s and more: the hop" );
	Check( !strcmp( RecoverName( Recover::None ), "none" ) && !strcmp( RecoverName( Recover::Slide ), "slide" ) && !strcmp( RecoverName( Recover::GraphAhead ), "graph-ahead" ) && !strcmp( RecoverName( Recover::Hop ), "hop" ) && !strcmp( RecoverName( Recover::Count ), "" ), "P15ct.7 RecoverName: the four steps and the out of range one" );
	Check( StrictRescue( true, true ) && !StrictRescue( true, false ) && !StrictRescue( false, true ) && !StrictRescue( false, false ), "P15ct.7 StrictRescue: only a following hostage led by Special Force (H97, H98)" );
}

// P15ct.10: the stuck ladder never ends: the rejoin rules
void TestFollowRejoin( void )
{
	using namespace tf_hostage_follow;
	const float drop = 210.0f, rise = 48.0f;
	Check( RejoinEligible( 100.0f, 80.0f, -56.0f, false, false, kRejoinReach, drop, rise ), "P15ct.10 RejoinEligible: a point 80 u away flat, 56 u lower: yes (the 78 u ledge of cs_italy)" );
	Check( !RejoinEligible( 100.0f, 80.0f, -56.0f, true, false, kRejoinReach, drop, rise ), "P15ct.10 RejoinEligible: a point in the air: never" );
	Check( !RejoinEligible( 100.0f, 80.0f, -56.0f, false, true, kRejoinReach, drop, rise ), "P15ct.10 RejoinEligible: a banned point: never" );
	Check( !RejoinEligible( 30.0f, kRejoinMinFlat - 0.1f, 0.0f, false, false, kRejoinReach, drop, rise ) && RejoinEligible( 30.0f, kRejoinMinFlat, 0.0f, false, false, kRejoinReach, drop, rise ), "P15ct.10 RejoinEligible: under 24 u flat is a point it has passed, 24 u is not (edge inside)" );
	Check( RejoinEligible( kRejoinReach, 100.0f, 0.0f, false, false, kRejoinReach, drop, rise ) && !RejoinEligible( kRejoinReach + 0.1f, 100.0f, 0.0f, false, false, kRejoinReach, drop, rise ), "P15ct.10 RejoinEligible: exactly the reach is inside, a hair more is not" );
	Check( RejoinEligible( 200.0f, 100.0f, -drop, false, false, kRejoinReach, drop, rise ) && !RejoinEligible( 200.0f, 100.0f, -drop - 0.1f, false, false, kRejoinReach, drop, rise ), "P15ct.10 RejoinEligible: a drop of exactly 210 u is inside, more is not" );
	Check( RejoinEligible( 200.0f, 100.0f, rise, false, false, kRejoinReach, drop, rise ) && !RejoinEligible( 200.0f, 100.0f, rise + 0.1f, false, false, kRejoinReach, drop, rise ), "P15ct.10 RejoinEligible: a hop up of exactly the limit is inside, more is not" );
	Check( RejoinReach( 0 ) == kRejoinReach && RejoinReach( 1 ) == kRejoinReach && RejoinReach( 2 ) == kRejoinWideReach && RejoinReach( 9 ) == kRejoinWideReach && kRejoinWideReach > kRejoinReach, "P15ct.10 RejoinReach: 6 m in the first two rounds, 12 m from the third" );
	Check( RejoinBanned( 100, 100, 5.0f, 8.0f ) && RejoinBanned( 98, 100, 5.0f, 8.0f ) && RejoinBanned( 102, 100, 5.0f, 8.0f ), "P15ct.10 RejoinBanned: the point it was stuck at and 2 either side" );
	Check( !RejoinBanned( 97, 100, 5.0f, 8.0f ) && !RejoinBanned( 103, 100, 5.0f, 8.0f ), "P15ct.10 RejoinBanned: 3 away is not banned" );
	Check( !RejoinBanned( 100, 100, 8.0f, 8.0f ) && RejoinBanned( 100, 100, 7.99f, 8.0f ) && !RejoinBanned( 100, -1, 0.0f, 8.0f ), "P15ct.10 RejoinBanned: lapses at the ban time (edge outside); nothing banned yet (index -1)" );
	Check( kHopAfter <= 3.0f && kStallTime + kSlideFor + 1.0f <= kHopAfter + 0.001f, "P15ct.10 the ladder: a new attempt at least every 3 s (a round is 3 s: slide at 1, graph / rejoin at 2, hop / rejoin at 3, then the next round)" );
}

void TestHandover( void )
{
	using namespace tf_hostage_follow;
	const HandoverCand good = { 100.0f, true, true, true, false, false };
	HandoverCand c[4] = { good, good, good, good };
	c[0].dist = 200.0f;
	c[1].dist = 100.0f;
	Check( PickHandover( c, 2 ) == 1, "P15ct.7 PickHandover: the nearest qualifying member wins" );
	c[0] = good;
	c[0].dist = kHandoverReach;
	Check( PickHandover( c, 1 ) == 0, "P15ct.7 PickHandover: 10.0 m qualifies (edge inside)" );
	c[0].dist = kHandoverReach + 0.01f;
	Check( PickHandover( c, 1 ) == -1, "P15ct.7 PickHandover: 10.01 m does not" );
	const char *names[5] = { "no line of sight", "dead", "a Rebel", "refused by the hostage", "the old leader" };
	for( int k = 0; k < 5; k++ )
	{
		c[0] = good;
		c[0].dist = 50.0f;
		c[1] = good;
		c[1].dist = 300.0f;
		HandoverCand &bad = c[0];
		if( k == 0 ) bad.lineOfSight = false;
		if( k == 1 ) bad.alive = false;
		if( k == 2 ) bad.specialForce = false;
		if( k == 3 ) bad.refusedByHostage = true;
		if( k == 4 ) bad.isOldLeader = true;
		char msg[128];
		snprintf( msg, sizeof( msg ), "P15ct.7 PickHandover: a member with %s is skipped, the next one gets it", names[k] );
		Check( PickHandover( c, 2 ) == 1 && PickHandover( c, 1 ) == -1, msg );
	}
	Check( PickHandover( c, 0 ) == -1 && PickHandover( nullptr, 3 ) == -1, "P15ct.7 PickHandover: an empty list or a null list: nobody" );
	c[0] = good;
	c[1] = good;
	c[2] = good;
	Check( PickHandover( c, 3 ) == 0, "P15ct.7 PickHandover: a tie goes to the first" );
	Check( kHandoverReach > 393.6f && kHandoverReach < 393.8f && kHandoverWindow == 2.0f, "P15ct.7: the hand-over reach is 10 m and the window 2 s" );
}

void TestLagStats( void )
{
	using namespace tf_hostage_follow;
	const auto Near = []( float a, float b ) { return fabsf( a - b ) < 0.001f; };
	LagStats s;
	Check( s.Count() == 0 && s.Avg() == 0.0f && s.Max() == 0.0f && s.P95() == 0.0f, "P15ct.7 LagStats: empty is all zero" );
	for( int i = 0; i < 95; i++ )
		s.Add( 0.1f );
	for( int i = 0; i < 5; i++ )
		s.Add( 2.0f );
	Check( s.Count() == 100 && Near( s.Max(), 2.0f ) && Near( s.P95(), 0.25f ) && Near( s.Avg(), ( 95 * 0.1f + 5 * 2.0f ) / 100.0f ), "P15ct.7 LagStats: 95 of 100 samples at 0.1 m: the 95th percentile is in the first 0.25 m bucket" );
	LagStats t;
	for( int i = 0; i < 94; i++ )
		t.Add( 0.1f );
	for( int i = 0; i < 6; i++ )
		t.Add( 2.0f );
	Check( Near( t.P95(), 2.0f ), "P15ct.7 LagStats: 94 of 100 under 0.25 m: the 95th percentile is the high bucket, never above the maximum" );
	LagStats u;
	u.Add( -3.0f );
	u.Add( 100.0f );
	Check( u.Count() == 2 && Near( u.Max(), 100.0f ) && Near( u.Avg(), 50.0f ) && Near( u.P95(), 16.0f ), "P15ct.7 LagStats: a negative sample counts 0; a huge one lands in the last bucket" );
	u.Clear();
	Check( u.Count() == 0 && u.Max() == 0.0f, "P15ct.7 LagStats.Clear" );
}

void TestDecideCallTaken( void )
{
	CallFacts f;
	f.callerSf = true;
	f.dist = 59.0f;
	f.lineOfSight = true;
	f.followsOtherSf = true;
	f.controlLedBySf = true;
	f.trait = Trait::Brave;
	f.obeyChance = 80.0f;
	Check( DecideCall( f ) == CallResult::Taken, "P15ct.7 DecideCall: a Special Force caller at 1.5 m on a hostage that follows another member -> Taken (H97)" );
	f.dist = 10.0f * 39.37f;
	Check( DecideCall( f ) == CallResult::Taken, "P15ct.7 DecideCall: the same from 10 m -> Taken" );
	f.dist = kCallRange + 1.0f;
	Check( DecideCall( f ) == CallResult::OutOfReach, "P15ct.7 DecideCall: out of reach comes before Taken" );
	f.dist = 59.0f;
	f.lineOfSight = false;
	Check( DecideCall( f ) == CallResult::OutOfReach, "P15ct.7 DecideCall: no line of sight comes before Taken" );
	f.lineOfSight = true;
	f.callerIsLeader = true;
	Check( DecideCall( f ) == CallResult::StopFollow, "P15ct.7 DecideCall: the rescuer himself -> StopFollow (the leader row is first)" );
	f.callerIsLeader = false;
	f.refusesCaller = true;
	f.lockedForCaller = true;
	f.cowering = true;
	f.gunfightNear = true;
	Check( DecideCall( f ) == CallResult::Taken, "P15ct.7 DecideCall: Taken comes before the refusal, the lock, the cower and the gunfight rows (no lock is set)" );
	f.callerSf = false;
	Check( DecideCall( f ) == CallResult::ScaredOnly, "P15ct.7 DecideCall: a Rebel on a hostage a Special Force member leads -> ScaredOnly (unchanged)" );
	CallFacts g;
	g.callerSf = true;
	g.dist = 39.37f;
	g.lineOfSight = true;
	g.controlLedBySf = true;
	g.trait = Trait::Coward;
	Check( DecideCall( g ) == CallResult::Follow, "P15ct.7 DecideCall: a hostage its rescuer stopped (control Led by Special Force, not following): the old rows, Follow within 2 m" );
	g.dist = 5.0f * 39.37f;
	Check( DecideCall( g ) == CallResult::Yield, "P15ct.7 DecideCall: ... and the coward beyond 2 m still yields" );
	Check( !strcmp( CallResultName( CallResult::Taken ), "taken" ) && (int)CallResult::Count == (int)CallResult::Taken + 1 && !strcmp( CallResultName( CallResult::Count ), "" ), "P15ct.7 CallResultName: taken, appended before Count" );
}

// ---- P15cu.1: the hostage health bar (H115 to H118) ----
void TestHostageHpLed( void )
{
	using namespace tf_hostage_hp;
	using tf_hostage_control::Control;
	Check( LedTeamOf( (int)Control::LedByRebel, true ) == LedTeam::Rebels, "P15cu.1 LedTeamOf: Led by a Rebel and following -> the Rebels" );
	Check( LedTeamOf( (int)Control::LedBySf, true ) == LedTeam::SpecialForce, "P15cu.1 LedTeamOf: Led by Special Force and following -> Special Force" );
	Check( LedTeamOf( (int)Control::LedBySf, false ) == LedTeam::None && LedTeamOf( (int)Control::LedByRebel, false ) == LedTeam::None, "P15cu.1 LedTeamOf: a hostage its leader stopped (control kept, not following, H59) -> nobody (H118)" );
	bool allNone = true;
	const Control others[] = { Control::Held, Control::GoingHome, Control::Lost, Control::EscapingAlone, Control::Rescued, Control::Dead };
	for( Control c : others )
		allNone = allNone && LedTeamOf( (int)c, true ) == LedTeam::None && LedTeamOf( (int)c, false ) == LedTeam::None;
	Check( allNone, "P15cu.1 LedTeamOf: Held, Going home, Lost, Escaping alone, Rescued, Dead -> nobody, following or not (H115)" );
	Check( LedTeamOf( -1, true ) == LedTeam::None && LedTeamOf( (int)Control::Count, true ) == LedTeam::None && LedTeamOf( 99, true ) == LedTeam::None, "P15cu.1 LedTeamOf: an out-of-range control -> nobody" );
}

void TestHostageHpShows( void )
{
	using namespace tf_hostage_hp;
	const int none = 0, mates = 1, everyone = 2, rebel = 1, sf = 2;
	bool noneOk = true;
	for( int t = 0; t <= 2; t++ )
		noneOk = noneOk && !Shows( none, t, LedTeam::Rebels ) && !Shows( none, t, LedTeam::SpecialForce );
	Check( noneOk, "P15cu.1 Shows: viewer None (single-player, a mode without teams) sees nothing" );
	Check( Shows( mates, rebel, LedTeam::Rebels ) && !Shows( mates, rebel, LedTeam::SpecialForce ), "P15cu.1 Shows: a Rebel sees the Rebel-led hostages only (H116)" );
	Check( Shows( mates, sf, LedTeam::SpecialForce ) && !Shows( mates, sf, LedTeam::Rebels ), "P15cu.1 Shows: a Special Force member sees the Special Force-led hostages only" );
	Check( Shows( everyone, 0, LedTeam::Rebels ) && Shows( everyone, 0, LedTeam::SpecialForce ), "P15cu.1 Shows: a team-less spectator sees every led hostage" );
	bool ledNone = true;
	for( int v = 0; v <= 2; v++ )
		for( int t = 0; t <= 2; t++ )
			ledNone = ledNone && !Shows( v, t, LedTeam::None );
	Check( ledNone, "P15cu.1 Shows: a hostage nobody leads is shown to nobody" );
	Check( !Shows( mates, 0, LedTeam::Rebels ) && !Shows( mates, 0, LedTeam::SpecialForce ), "P15cu.1 Shows: a Teammates viewer on no team sees nothing" );
}

void TestHostageHpWire( void )
{
	using namespace tf_hostage_hp;
	unsigned char buf[1 + 3 * kMaxHostages + 8];
	List l, r;
	l.n = 0;
	Check( Encode( l, buf, sizeof( buf )) == 1 && buf[0] == 0 && Decode( buf, 1, r ) && r.n == 0, "P15cu.1 wire: an empty list is 1 byte and round-trips" );
	l.n = 1; l.e[0].ent = 33; l.e[0].health = 1;
	int len = Encode( l, buf, sizeof( buf ));
	Check( len == 4 && Decode( buf, len, r ) && r.n == 1 && r.e[0].ent == 33 && r.e[0].health == 1, "P15cu.1 wire: one entry (entity 33, health 1) round-trips" );
	l.n = kMaxHostages;
	for( int i = 0; i < kMaxHostages; i++ ) { l.e[i].ent = (unsigned short)( i == 0 ? 2047 : 100 + i * 7 ); l.e[i].health = (unsigned char)( i == 1 ? 100 : 1 + i ); }
	len = Encode( l, buf, sizeof( buf ));
	bool same = len == 1 + 3 * kMaxHostages && Decode( buf, len, r ) && r.n == kMaxHostages;
	for( int i = 0; same && i < kMaxHostages; i++ ) same = r.e[i].ent == l.e[i].ent && r.e[i].health == l.e[i].health;
	Check( same, "P15cu.1 wire: 32 entries (entity 2047, health 100) round-trip, little-endian u16" );
	Check( Encode( l, buf, 0 ) == 0 && Encode( l, nullptr, 8 ) == 0 && Encode( l, buf, 1 ) == 1 && buf[0] == 0 && Encode( l, buf, 8 ) == 7 && buf[0] == 2, "P15cu.1 wire: no buffer -> 0, a buffer of 1 -> n 0, of 8 -> n clamped to 2" );
	unsigned char bad[1 + 3 * 33] = {};
	bad[0] = 1; bad[1] = 40; bad[2] = 0; bad[3] = 50;
	Check( Decode( bad, 4, r ) && r.n == 1, "P15cu.1 wire: a good hand-made message decodes" );
	Check( !Decode( bad, 0, r ) && r.n == 0 && !Decode( nullptr, 4, r ), "P15cu.1 wire: no bytes or no buffer -> false, n 0" );
	bad[0] = 33;
	Check( !Decode( bad, 1 + 3 * 33, r ) && r.n == 0, "P15cu.1 wire: n 33 -> false, n 0" );
	bad[0] = 1;
	Check( !Decode( bad, 3, r ) && !Decode( bad, 5, r ) && r.n == 0, "P15cu.1 wire: a size that is not 1 + 3n (short or long) -> false" );
	bad[3] = 0;
	Check( !Decode( bad, 4, r ) && r.n == 0, "P15cu.1 wire: health 0 -> false" );
	bad[3] = 101;
	Check( !Decode( bad, 4, r ) && r.n == 0, "P15cu.1 wire: health 101 -> false" );
	bad[3] = 50; bad[1] = 0; bad[2] = 0;
	Check( !Decode( bad, 4, r ) && r.n == 0, "P15cu.1 wire: entity 0 -> false" );
	List a, b;
	a.n = b.n = 2;
	a.e[0] = { 40, 100 }; a.e[1] = { 50, 80 };
	b.e[0] = { 50, 80 }; b.e[1] = { 40, 100 };
	Check( Compare( a, b ) == 0, "P15cu.1 Compare: the same list in another order -> None" );
	b.e[0].health = 70;
	Check( Compare( a, b ) == 1, "P15cu.1 Compare: one health differs -> Values" );
	b.e[0].ent = 51;
	Check( Compare( a, b ) == 2, "P15cu.1 Compare: another entity -> Set" );
	b.n = 1;
	Check( Compare( a, b ) == 2 && Compare( b, a ) == 2, "P15cu.1 Compare: another count -> Set" );
	Check( (int)tf_name_tags::Change::Set == 2 && (int)tf_name_tags::Change::Values == 1 && (int)tf_name_tags::Change::None == 0, "P15cu.1 Compare: the numbers are tf_name_tags::Change" );
	Check( kMaxHostages == 32, "P15cu.1: kMaxHostages is tf_hostage_server::kMaxRecords (32)" );
	const float *m = MinimapMath::kHostageRgb;
	Check( kBarRgb[0] == (int)floorf( 255.0f * m[0] + 0.5f ) && kBarRgb[1] == (int)floorf( 255.0f * m[1] + 0.5f ) && kBarRgb[2] == (int)floorf( 255.0f * m[2] + 0.5f ), "P15cu.1 look: the bar is the pale yellow of the hostage minimap marker (H117)" );
}

void TestHostageHpHeights( void )
{
	using namespace tf_hostage_hp;
	const float nan = NAN;
	Check( AnchorHeight( 62.0f, false ) == 68.0f && AnchorHeight( 36.0f, true ) == 42.0f, "P15cu.1 AnchorHeight: the entity top + 6 (68 standing, 42 ducked)" );
	Check( AnchorHeight( 0.0f, false ) == 68.0f && AnchorHeight( -3.0f, true ) == 42.0f && AnchorHeight( nan, true ) == 42.0f, "P15cu.1 AnchorHeight: no top (0, negative, NaN) -> the stand / duck default" );
	Check( HeadHeight( 62.0f, false ) == 56.0f && HeadHeight( 36.0f, true ) == 30.0f && HeadHeight( 0.0f, true ) == 30.0f, "P15cu.1 HeadHeight: the entity top - 6 (56 standing, 30 ducked)" );
	BarBox b = PlaceBar( 800.0f, 450.0f, 1600, 900 );
	Check( b.onScreen && b.w == 64 && b.h == 5 && b.x == 768 && b.y == 441, "P15cu.1 PlaceBar: 64 x 5 px centred on the anchor, its bottom 4 px above it" );
	Check( !PlaceBar( 20.0f, 450.0f, 1600, 900 ).onScreen && !PlaceBar( 1590.0f, 450.0f, 1600, 900 ).onScreen && !PlaceBar( 800.0f, 5.0f, 1600, 900 ).onScreen && !PlaceBar( 800.0f, 905.0f, 1600, 900 ).onScreen, "P15cu.1 PlaceBar: a bar not fully on screen (left, right, top, bottom) -> not on screen" );
	Check( !PlaceBar( nan, 450.0f, 1600, 900 ).onScreen && !PlaceBar( 800.0f, 1.0e9f, 1600, 900 ).onScreen, "P15cu.1 PlaceBar: NaN or huge -> not on screen" );
}

void TestHostageHpClientStore( void )
{
	unsigned char msg[7] = { 2, 40, 0, 100, 0x01, 0x05, 7 };	// entity 40 at 100 %, entity 1281 at 7 %
	int h = 0;
	tf_hostage_hp_client::Reset();
	tf_hostage_hp_client::MsgTFHostHP( "TFHostHP", 7, msg );
	Check( tf_hostage_hp_client::Count() == 2 && tf_hostage_hp_client::Has( 40, h ) && h == 100 && tf_hostage_hp_client::Has( 1281, h ) && h == 7 && !tf_hostage_hp_client::Has( 41, h ), "P15cu.1 client store: a 2-entry message -> both stored with their health" );
	unsigned char one[4] = { 1, 41, 0, 55 };
	tf_hostage_hp_client::MsgTFHostHP( "TFHostHP", 4, one );
	Check( tf_hostage_hp_client::Count() == 1 && !tf_hostage_hp_client::Has( 40, h ) && tf_hostage_hp_client::Has( 41, h ) && h == 55, "P15cu.1 client store: a message is the whole list (the old entries are gone)" );
	unsigned char empty[1] = { 0 };
	tf_hostage_hp_client::MsgTFHostHP( "TFHostHP", 1, empty );
	Check( tf_hostage_hp_client::Count() == 0 && !tf_hostage_hp_client::Has( 41, h ), "P15cu.1 client store: an empty message -> nothing stored" );
	tf_hostage_hp_client::MsgTFHostHP( "TFHostHP", 4, one );
	unsigned char bad[4] = { 1, 41, 0, 0 };
	tf_hostage_hp_client::MsgTFHostHP( "TFHostHP", 4, bad );
	Check( tf_hostage_hp_client::Count() == 0 && !tf_hostage_hp_client::Has( 41, h ), "P15cu.1 client store: a bad message clears the store, never left stale" );
	tf_hostage_hp_client::MsgTFHostHP( "TFHostHP", 4, one );
	tf_hostage_hp_client::Reset();
	Check( tf_hostage_hp_client::Count() == 0 && !tf_hostage_hp_client::Has( 41, h ) && !tf_hostage_hp_client::Has( 0, h ) && !tf_hostage_hp_client::Has( 5000, h ), "P15cu.1 client store: Reset clears it; out-of-range entities are never present" );
}
}

static void HostageSelfTest_f( void )
{
	g_passed = g_failed = g_skipped = 0;
	TestHostageZones();
	TestZoneDepth();
	TestApproachNode();
	TestNarrowLink();
	TestBackAwaySpread();
	TestLinkTurns();
	TestHostageFilter();
	TestHostageKiller();
	TestHostageTrait();
	TestDecideHostage();
	TestPunishmentsFor();
	TestHostageMode();
	TestHostageTraits();
	TestHostageSees();
	TestHostageAim();
	TestHostageVoice();
	TestHostageSequences();
	TestDeathAndFlinchRoles();
	TestHostageControl();
	TestLostPlan();
	TestGoesHome();
	TestRunReach();
	TestSafe();
	TestMayRun();
	TestRunReaction();
	TestZoneRunReaction();
	TestDecideCall();
	TestObeyChance();
	TestHostageKeys();
	TestHostageMemory();
	TestObeyDrop();
	TestRolls();
	TestPenaltyLoadout();
	TestGunfightLog();
	TestReactToFight();
	TestPickCover();
	TestFollowStep();
	TestFollowHysteresis();
	TestHostageLinks();
	TestHostageBlocked();
	TestHostageYield();
	TestHostageMsg();
	TestHostageEndText();
	TestShowsHostageCounts();
	TestHostageLayout();
	TestSpectateTextTop();
	TestHostageBan();
	TestExplosiveGrenade();
	TestFollowTrail();
	TestFollowSlots();
	TestFollowMode();
	TestFollowSpeed();
	TestFollowRecover();
	TestFollowRejoin();
	TestHandover();
	TestLagStats();
	TestDecideCallTaken();
	TestHostageHpLed();
	TestHostageHpShows();
	TestHostageHpWire();
	TestHostageHpHeights();
	TestHostageHpClientStore();
	gEngfuncs.Con_Printf( "tf_hostage_selftest: %d passed, %d failed, %d skipped\n", g_passed, g_failed, g_skipped );
}

void TF_Hostage_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_hostage_selftest", HostageSelfTest_f );
}

#endif // TF_DEV_TESTS
