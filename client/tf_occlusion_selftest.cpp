/*
tf_occlusion_selftest.cpp - tf_occlusion_selftest console command (Tactical Force P13q) and tf_dev_vis_dump
Compiled only when TF_DEV_TESTS is defined (never in release builds). Exercises the pure rules in game_shared/weapons/tf_occlusion.cpp.
tf_dev_vis_dump lists the entities of the client's current packet: the evidence that a hidden player or item is absent from it.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "const.h"
#include "com_model.h"
#include "weapons/tf_occlusion.h"
#include <math.h>
#include <string.h>

extern int r_currentMessageNum;

using namespace tf_occlusion;

namespace
{
int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

bool Near( float a, float b, float eps = 0.01f ) { return fabsf( a - b ) <= eps; }

void TestApplies( void )
{
	Check( Applies( true, 4, true, false, false, false, false ), "P13q Applies: on for a multiplayer game with the switch on" );
	Check( !Applies( false, 4, true, false, false, false, false ), "P13q Applies: off when the cvar is 0" );
	Check( !Applies( true, 1, true, false, false, false, false ), "P13q Applies: off with maxClients 1" );
	Check( !Applies( true, 4, false, false, false, false, false ), "P13q Applies: off when it is not multiplayer" );
	Check( !Applies( true, 4, true, true, false, false, false ), "P13q Applies: off in co-op" );
	Check( !Applies( true, 4, true, false, true, false, false ), "P13q Applies: off for the proxy (no PVS set)" );
	Check( !Applies( true, 4, true, false, false, true, false ), "P13q Applies: off in the portal pass" );
	Check( !Applies( true, 4, true, false, false, false, true ), "P13q Applies: off for the host itself" );
}

void TestSanitize( void )
{
	const float nan = nanf( "" ), inf = INFINITY;
	Params p = SanitizeParams( 12.0f, 0.3f, 20.0f, 0.5f );
	Check( Near( p.margin, 12.0f ) && Near( p.leadMax, 0.3f ) && Near( p.sidePeek, 20.0f ) && Near( p.linger, 0.5f ), "P13q SanitizeParams: in-range values are kept" );
	p = SanitizeParams( -3.0f, -1.0f, -4.0f, 0.0f );
	Check( p.margin == 0.0f && p.leadMax == 0.0f && p.sidePeek == 0.0f && Near( p.linger, kLingerMin ), "P13q SanitizeParams: the low ends clamp (linger never below 0.1)" );
	p = SanitizeParams( 500.0f, 9.0f, 99.0f, 50.0f );
	Check( p.margin == kMarginMax && p.leadMax == kLeadMaxMax && p.sidePeek == kSidePeekMax && p.linger == kLingerMax, "P13q SanitizeParams: the high ends clamp" );
	p = SanitizeParams( nan, nan, nan, nan );
	const Params d = DefaultParams();
	Check( p.margin == d.margin && p.leadMax == d.leadMax && p.sidePeek == d.sidePeek && p.linger == d.linger, "P13q SanitizeParams: NaN gives the defaults" );
	p = SanitizeParams( inf, -inf, inf, -inf );
	Check( p.margin == d.margin && p.leadMax == d.leadMax && p.sidePeek == d.sidePeek && p.linger == d.linger, "P13q SanitizeParams: inf gives the defaults" );
}

void TestLeadTime( void )
{
	Check( Near( LeadTime( 0.0f, 0.1f, 0.05f, 0.5f ), 0.2f ), "P13q LeadTime: ping 0, lerp 0.1, recheck 0.05 -> 0.2" );
	Check( Near( LeadTime( 0.3f, 0.1f, 0.05f, 0.5f ), 0.5f ), "P13q LeadTime: capped by leadMax" );
	Check( LeadTime( 0.3f, 0.1f, 0.05f, 0.0f ) == 0.0f, "P13q LeadTime: leadMax 0 -> 0" );
	Check( Near( LeadTime( -1.0f, -1.0f, -1.0f, 0.5f ), kLeadExtra ), "P13q LeadTime: negatives count as 0" );
	Check( ClampLerp( -5.0f ) == 0.0f && Near( ClampLerp( 100.0f ), 0.1f ) && ClampLerp( 1000.0f ) == kMaxLerp, "P13q ClampLerp: -5 -> 0, 100 -> 0.1, 1000 -> 0.25" );
	Check( RecheckHidden( CullClass::Player ) == kRecheckHiddenPlayer && RecheckHidden( CullClass::Item ) == kRecheckHiddenItem && RecheckHidden( CullClass::None ) == 0.0f, "P13q RecheckHidden: per class" );
}

void TestNpcClass( void )
{
	// P15cm.3 (H24): a following hostage is its own class: the numbers 0 / 1 / 2 are unchanged, Npc is 3 and rechecks as fast as a player
	Check( (int)CullClass::None == 0 && (int)CullClass::Player == 1 && (int)CullClass::Item == 2 && (int)CullClass::Npc == 3, "P15cm.3 CullClass values: None 0, Player 1, Item 2, Npc 3" );
	Check( RecheckHidden( CullClass::Npc ) == kRecheckHiddenPlayer, "P15cm.3 RecheckHidden: an Npc (a following hostage) rechecks like a player" );
}

void TestIsNear( void )
{
	const Vec3 mn = MakeVec3( -16, -16, 0 ), mx = MakeVec3( 16, 16, 16 );
	Check( IsNear( MakeVec3( 47, 0, 8 ), mn, mx ) && !IsNear( MakeVec3( 49, 0, 8 ), mn, mx ), "P13q IsNear: 47 u from the box centre is near, 49 is not" );
}

void TestViewerPoints( void )
{
	Vec3 out[kMaxViewerPoints];
	const Vec3 eye = MakeVec3( 100, 0, 50 ), still = MakeVec3( 0, 0, 0 );
	int n = ViewerPoints( eye, still, 0.0f, 0.2f, 0.0f, out );
	Check( n == 1 && out[0].x == 100.0f, "P13q ViewerPoints: still viewer, no peek -> the eye only" );
	n = ViewerPoints( eye, MakeVec3( 250, 0, 0 ), 0.0f, 0.2f, 0.0f, out );
	Check( n == 2 && Near( out[1].x, 150.0f ), "P13q ViewerPoints: moving 250 u/s with lead 0.2 -> a lead point 50 u ahead" );
	n = ViewerPoints( eye, MakeVec3( 10, 0, 0 ), 0.0f, 0.2f, 0.0f, out );
	Check( n == 1, "P13q ViewerPoints: a lead move under 4 u gives no lead point" );
	n = ViewerPoints( eye, still, 0.0f, 0.2f, 16.0f, out );
	Check( n == 3 && Near( out[1].y, -16.0f ) && Near( out[2].y, 16.0f ) && Near( out[1].x, 100.0f ), "P13q ViewerPoints: peek 16 at yaw 0 -> points at -16 and +16 along Y (right is -Y)" );
	n = ViewerPoints( eye, still, 90.0f, 0.2f, 16.0f, out );
	Check( n == 3 && Near( out[1].x, 116.0f ) && Near( out[1].y, 0.0f ) && Near( out[2].x, 84.0f ), "P13q ViewerPoints: yaw 90 turns the peek points" );
	n = ViewerPoints( eye, MakeVec3( 250, 0, 0 ), 0.0f, 0.2f, 16.0f, out );
	Check( n == 4, "P13q ViewerPoints: lead and peek together make 4 points (the maximum)" );
}

void TestTargetPoints( void )
{
	Vec3 out[kMaxTargetPoints];
	const Vec3 mn = MakeVec3( -16, -16, -36 ), mx = MakeVec3( 16, 16, 36 ), head = MakeVec3( 0, 0, 28 ), still = MakeVec3( 0, 0, 0 );
	int n = TargetPoints( mn, mx, still, 0.2f, 8.0f, true, head, out );
	Check( n == 10 && out[0].x == 0.0f && out[0].z == 0.0f && out[1].z == 28.0f, "P13q TargetPoints: a still player -> 10 points, [0] the centre, [1] the head" );
	bool corners = true;
	for( int i = 2; i < 10; i++ )
		corners = corners && ( fabsf( out[i].x ) == 24.0f && fabsf( out[i].y ) == 24.0f && fabsf( out[i].z ) == 44.0f );
	Check( corners, "P13q TargetPoints: the corners are the box expanded by the margin 8" );
	n = TargetPoints( mn, mx, still, 0.2f, 8.0f, false, head, out );
	Check( n == 9, "P13q TargetPoints: without a head -> 9 points" );
	n = TargetPoints( mn, mx, MakeVec3( 250, 0, 0 ), 0.2f, 8.0f, true, head, out );
	float maxX = -1e9f, minX = 1e9f;
	for( int i = 2; i < n; i++ ) { maxX = fmaxf( maxX, out[i].x ); minX = fminf( minX, out[i].x ); }
	Check( Near( maxX, 16.0f + 50.0f + 8.0f ) && Near( minX, -24.0f ), "P13q TargetPoints: moving +X 250 u/s, lead 0.2 -> the swept box reaches 50 u further, the other side is unchanged" );
	n = TargetPoints( MakeVec3( -16, -16, 0 ), MakeVec3( 16, 16, 16 ), still, 0.2f, 8.0f, false, head, out );
	Check( n == 9 && Near( out[0].z, 8.0f ) && Near( out[2].z, -8.0f ), "P13q TargetPoints: an item box -16..16 x 0..16" );
}

void TestPairCache( void )
{
	PairState s = {};
	s.serial = -1;
	Check( BeginPair( s, 5, 10.0f ) && s.serial == 5, "P13q pair: a new serial resets and a recheck is due" );
	RecordClear( s, 10.0f, 0.25f, 2, 3 );
	Check( CachedVisible( s, 10.2f ) && !CachedVisible( s, 10.26f ), "P13q pair: a clear line keeps the pair visible for the linger" );
	Check( !BeginPair( s, 5, 10.05f ) && BeginPair( s, 5, 10.11f ), "P13q pair: not due before kRecheckVisible (0.1 s), due after" );
	RecordBlocked( s, 10.11f, 0.05f );
	Check( CachedVisible( s, 10.2f ), "P13q pair: a blocked recheck within the linger is still visible" );
	Check( !CachedVisible( s, 10.3f ) && !BeginPair( s, 5, 10.15f ) && BeginPair( s, 5, 10.17f ), "P13q pair: after the linger it is hidden, due again after the hidden recheck" );
	RecordClear( s, 20.0f, 0.25f, 1, 1 );
	Check( BeginPair( s, 6, 20.05f ) && !CachedVisible( s, 20.05f ) && s.lastViewer == 0, "P13q pair: a serial change mid-linger resets to hidden and due" );
}

void TestCoherentOrder( void )
{
	bool ok = true;
	const int shapes[3][2] = { { 1, 1 }, { 2, 9 }, { 4, 10 } };
	for( const auto &sh : shapes )
	{
		const int total = sh[0] * sh[1];
		for( int last = -1; last < total; last++ )
		{
			bool seen[64] = {};
			const int lv = last < 0 ? 0 : last / sh[1], lp = last < 0 ? 99 : last % sh[1];
			int count = 0;
			for( int i = 0; i < total; i++ )
			{
				int v, p;
				CoherentPair( i, sh[0], sh[1], lv, lp, v, p );
				const int idx = v * sh[1] + p;
				if( v < 0 || v >= sh[0] || p < 0 || p >= sh[1] || seen[idx] ) ok = false;
				else { seen[idx] = true; count++; }
			}
			if( count != total ) ok = false;
		}
	}
	Check( ok, "P13q CoherentPair: every (viewer, point) is visited exactly once for 1x1, 2x9 and 4x10, with and without a last pair" );
	int v, p;
	CoherentPair( 0, 4, 10, 2, 7, v, p );
	Check( v == 2 && p == 7, "P13q CoherentPair: index 0 is the last clear pair" );
	CoherentPair( 0, 4, 10, 2, 99, v, p );
	Check( v == 0 && p == 0, "P13q CoherentPair: a last point out of range gives plain row order" );
}

void TestBudget( void )
{
	int used = 0;
	bool ok = true;
	for( int i = 0; i < 5; i++ ) ok = ok && TakeBudget( used, 1, 5 );
	Check( ok && used == 5, "P13q TakeBudget: true up to the limit" );
	Check( !TakeBudget( used, 1, 5 ) && used == 5, "P13q TakeBudget: false at limit + 1 and the counter is unchanged" );
	used = 3;
	Check( !TakeBudget( used, 4, 5 ) && used == 3 && TakeBudget( used, 2, 5 ) && used == 5, "P13q TakeBudget: a cost is all or nothing" );
}

void TestLightTags( void )
{
	static_assert( kRenderFxTfShadowOnly > kFxCinemaLight && kRenderFxTfShadowOnly < 256, "P13q: the shadow-only tag is above the cinema light and fits 8 bits" );
	static const int engine[] = { kRenderFxNone, kRenderFxPulseSlow, kRenderFxPulseFast, kRenderFxPulseSlowWide, kRenderFxPulseFastWide, kRenderFxFadeSlow, kRenderFxFadeFast,
		kRenderFxSolidSlow, kRenderFxSolidFast, kRenderFxStrobeSlow, kRenderFxStrobeFast, kRenderFxStrobeFaster, kRenderFxFlickerSlow, kRenderFxFlickerFast,
		kRenderFxNoDissipation, kRenderFxDistort, kRenderFxHologram, kRenderFxDeadPlayer, kRenderFxExplode, kRenderFxGlowShell, kRenderFxClampMinScale, kRenderFxAurora,
		kRenderFxDynamicLight, kRenderFxCinemaLight };
	bool distinct = true;
	for( int v : engine ) distinct = distinct && v != kRenderFxTfShadowOnly;
	Check( distinct, "P13q tag: renderfx 73 differs from every kRenderFx value of const.h" );
	Check( (int)kRenderFxDynamicLight == kFxDynamicLight && (int)kRenderFxCinemaLight == kFxCinemaLight, "P13q tag: the light renderfx values match const.h" );
	Check( IsLightEntity( 71, 0, EF_PROJECTED_LIGHT, EF_DYNAMIC_LIGHT ) && IsLightEntity( 72, 0, EF_PROJECTED_LIGHT, EF_DYNAMIC_LIGHT )
		&& IsLightEntity( 0, EF_PROJECTED_LIGHT, EF_PROJECTED_LIGHT, EF_DYNAMIC_LIGHT ) && IsLightEntity( 0, EF_DYNAMIC_LIGHT, EF_PROJECTED_LIGHT, EF_DYNAMIC_LIGHT ),
		"P13q IsLightEntity: renderfx 71, 72 and the two light effect bits" );
	Check( !IsLightEntity( 0, 0, EF_PROJECTED_LIGHT, EF_DYNAMIC_LIGHT ) && !IsLightEntity( 73, 0, EF_PROJECTED_LIGHT, EF_DYNAMIC_LIGHT ) && !IsLightEntity( 0, EF_NODRAW, EF_PROJECTED_LIGHT, EF_DYNAMIC_LIGHT ),
		"P13q IsLightEntity: 0, 73 and an unrelated effect are not lights" );
}

void TestShadowSurfacePoint( void )
{
	const Vec3 p = ShadowSurfacePoint( MakeVec3( 0, 0, 0 ), MakeVec3( 10, 0, 0 ), 2.0f );
	Check( Near( p.x, 2.0f ) && Near( p.y, 0.0f ), "P13q ShadowSurfacePoint: moved 2 u toward the light" );
	const Vec3 q = ShadowSurfacePoint( MakeVec3( 5, 5, 5 ), MakeVec3( 5, 5, 5 ), 2.0f );
	Check( q.x == 5.0f && q.y == 5.0f && q.z == 5.0f, "P13q ShadowSurfacePoint: a light on the point gives the point" );
}

void TestHiddenMuzzle( void )
{
	Vec3 m = HiddenMuzzle( MakeVec3( 0, 0, 0 ), MakeVec3( 0, 0, 0 ), 28.0f );
	Check( Near( m.x, 24.0f ) && Near( m.y, -6.0f ) && Near( m.z, 28.0f - 4.0f ), "P13q HiddenMuzzle: yaw 0, pitch 0 -> the eye + (24, -6, -4) (right is -Y)" );
	m = HiddenMuzzle( MakeVec3( 0, 0, 0 ), MakeVec3( 0, 90, 0 ), 28.0f );
	Check( Near( m.x, 6.0f ) && Near( m.y, 24.0f ), "P13q HiddenMuzzle: yaw 90 turns the offsets" );
	m = HiddenMuzzleFromAxes( MakeVec3( 0, 0, 28 ), MakeVec3( 1, 0, 0 ), MakeVec3( 0, -1, 0 ), MakeVec3( 0, 0, 1 ));
	Check( Near( m.x, 24.0f ) && Near( m.y, -6.0f ) && Near( m.z, 24.0f ), "P13q HiddenMuzzleFromAxes: the same estimate from the shooter axes" );
	m = HiddenMuzzle( MakeVec3( 0, 0, 0 ), MakeVec3( 0, 0, 0 ), 12.0f );
	Check( Near( m.z, 12.0f - 4.0f ), "P13q HiddenMuzzle: a ducking view offset" );
}

void TestMuzzleFlashType( void )
{
	Check( MuzzleFlashType( 16 ) == 10 && MuzzleFlashType( 26 ) == 10 && MuzzleFlashType( 22 ) == 30 && MuzzleFlashType( 23 ) == 30 && MuzzleFlashType( 20 ) == 40
		&& MuzzleFlashType( 18 ) == 40 && MuzzleFlashType( 21 ) == 50 && MuzzleFlashType( 99 ) == 10 && MuzzleFlashType( 0 ) == 10, "P13q MuzzleFlashType: pistols 10, SMGs 30, rifles 40, the M3 50, unknown 10" );
}

void OcclusionSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestApplies();
	TestSanitize();
	TestLeadTime();
	TestNpcClass();
	TestIsNear();
	TestViewerPoints();
	TestTargetPoints();
	TestPairCache();
	TestCoherentOrder();
	TestBudget();
	TestLightTags();
	TestShadowSurfacePoint();
	TestHiddenMuzzle();
	TestMuzzleFlashType();
	gEngfuncs.Con_Printf( "tf_occlusion_selftest: %d passed, %d failed\n", g_passed, g_failed );
}

// tf_dev_vis_dump: the entities of the current packet (the ones the server sent this frame)
void VisDump_f( void )
{
	int n = 0;
	for( int i = 1; i < 2048; i++ )
	{
		cl_entity_t *e = gEngfuncs.GetEntityByIndex( i );
		if( !e || !e->model || e->curstate.messagenum != r_currentMessageNum )
			continue;
		gEngfuncs.Con_Printf( "TFVISCL packet=%d ent=%d model=%s player=%d renderfx=%d\n", r_currentMessageNum, i, e->model->name, e->player ? 1 : 0, e->curstate.renderfx );
		n++;
	}
	gEngfuncs.Con_Printf( "TFVISCL packet=%d: %d entities\n", r_currentMessageNum, n );
}
}

void TF_Occlusion_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_occlusion_selftest", OcclusionSelfTest_f );
	gEngfuncs.pfnAddCommand( "tf_dev_vis_dump", VisDump_f );
}

#endif // TF_DEV_TESTS
