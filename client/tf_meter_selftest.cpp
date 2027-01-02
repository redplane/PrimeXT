/*
tf_meter_selftest.cpp - tf_meter_selftest console command (Tactical Force P15ad / P15ae)
Compiled only when TF_DEV_TESTS is defined (never in the real game). Exercises the pure rules of the measuring tool (tf_aim_distance.h) and the weapon_meter context.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "const.h"
#include "client_weapon_layer_impl.h"
#include "weapon_context.h"
#include "weapon_predicting_context.h"
#include "weapons/tf_aim_distance.h"
#include "weapons/tf_dev_meter.h"
#include "weapons/tf_scope.h"
#include "weapons/tf_speed.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_player_anim.h"
#include "bot/tf_bot_combat.h"
#include <math.h>
#include <string.h>
#include <memory>
#include <vector>

using namespace tf_aim_distance;
using tf_weapon_registry::WeaponClass;

namespace
{
int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

bool Near( double a, double b, double eps ) { return fabs( a - b ) <= eps; }

bool Text( bool hit, float units, const char *want )
{
	char buf[64];
	const int n = FormatReadout( buf, sizeof( buf ), hit, units );
	return !strcmp( buf, want ) && n == (int)strlen( want );
}

void TestUnits( void )
{
	Check( Near( UnitsToMeters( 39.37f ), 1.0, 0.001 ) && Near( UnitsToMeters( 1968.5f ), 50.0, 0.01 ) && UnitsToMeters( 0.0f ) == 0.0f, "P15ad UnitsToMeters: 39.37 -> 1 m, 1968.5 -> 50 m, 0 -> 0" );
}

void TestFormat( void )
{
	Check( Text( true, 1968.5f, "1969 Unit - 50.00 meter" ), "P15ad FormatReadout: 1968.5 -> \"1969 Unit - 50.00 meter\"" );
	Check( Text( true, 48.0f, "48 Unit - 1.22 meter" ), "P15ad FormatReadout: 48 -> \"48 Unit - 1.22 meter\"" );
	Check( Text( true, 0.4f, "0 Unit - 0.01 meter" ), "P15ad FormatReadout: 0.4 -> \"0 Unit - 0.01 meter\"" );
	Check( Text( true, 0.0f, "0 Unit - 0.00 meter" ), "P15ad FormatReadout: 0 -> \"0 Unit - 0.00 meter\"" );
	Check( Text( true, 16384.0f, "16384 Unit - 416.15 meter" ), "P15ad FormatReadout: the trace length 16384 -> \"16384 Unit - 416.15 meter\"" );
	Check( Text( false, 123.0f, "--- Unit - --- meter" ) && Text( true, -5.0f, "--- Unit - --- meter" ) && Text( true, NAN, "--- Unit - --- meter" ) && Text( true, INFINITY, "--- Unit - --- meter" ),
		"P15ad FormatReadout: no hit, a negative, NaN or infinite distance -> \"--- Unit - --- meter\"" );
	char small[8];
	memset( small, 'x', sizeof( small ));
	const int n = FormatReadout( small, sizeof( small ), true, 1968.5f );
	Check( n == 7 && small[7] == '\0' && !strcmp( small, "1969 Un" ), "P15ad FormatReadout: a small buffer is truncated and terminated, never overrun" );
	char one[1] = { 'x' };
	Check( FormatReadout( one, 1, true, 5.0f ) == 0 && one[0] == '\0' && FormatReadout( nullptr, 10, true, 5.0f ) == 0 && FormatReadout( one, 0, true, 5.0f ) == 0, "P15ad FormatReadout: a 1 byte, null or empty buffer is safe" );
}

void TestSource( void )
{
	Check( SourceFor( WeaponClass::Rifle, true, true, 0 ) == Source::Muzzle && SourceFor( WeaponClass::Pistol, true, true, 2 ) == Source::Muzzle, "P15ad SourceFor: a rifle / pistol with a fresh capture -> Muzzle" );
	Check( SourceFor( WeaponClass::Rifle, true, true, 3 ) == Source::Hand && SourceFor( WeaponClass::Rifle, true, true, -1 ) == Source::Hand, "P15ad SourceFor: a stale or unknown age -> Hand" );
	Check( SourceFor( WeaponClass::Rifle, true, false, 0 ) == Source::Hand, "P15ad SourceFor: no capture -> Hand" );
	Check( SourceFor( WeaponClass::Grenade, true, true, 0 ) == Source::Hand && SourceFor( WeaponClass::Equipment, true, true, 0 ) == Source::Hand, "P15ad SourceFor: a grenade (M61) and the C4 with a capture -> Hand" );
	Check( SourceFor( WeaponClass::Rifle, false, true, 0 ) == Source::Hand, "P15ad SourceFor: no weapon -> Hand" );
	Check( !strcmp( SourceName( Source::Muzzle ), "muzzle" ) && !strcmp( SourceName( Source::Hand ), "hand" ), "P15ad SourceName" );
}

void TestHandAndText( void )
{
	const V3 p = HandPoint( { 10, 20, 30 }, { 1, 0, 0 }, { 0, -1, 0 }, { 0, 0, 1 } );
	Check( Near( p.x, 26, 1e-4 ) && Near( p.y, 14, 1e-4 ) && Near( p.z, 24, 1e-4 ), "P15ad HandPoint: eye + 16 forward + 6 right - 6 up (view frame)" );
	Check( TextTopOffset( 0 ) == 24 && TextTopOffset( 10 ) == 24 && TextTopOffset( 16 ) == 24 && TextTopOffset( 17 ) == 25 && TextTopOffset( 40 ) == 48 && TextTopOffset( -5 ) == 24, "P15ad TextTopOffset: max( 24, extent + 8 ), a negative extent counts as 0" );
}

void TestClicks( void )
{
	MeterPoints p;
	const V3 a = { 1, 2, 3 }, b2 = { 4, 5, 6 }, c = { 7, 8, 9 };
	Check( OnClick( p, true, a ) == MeterClick::PlacedA && p.count == 1 && p.a.x == 1 && p.a.z == 3, "P15ae OnClick: 0 dots + a hit -> A is placed (count 1, a = the aim point)" );
	Check( OnClick( p, true, b2 ) == MeterClick::PlacedB && p.count == 2 && p.b.y == 5 && p.a.x == 1, "P15ae OnClick: 1 dot + a hit -> B is placed (count 2), A is kept" );
	Check( OnClick( p, true, c ) == MeterClick::Cleared && p.count == 0, "P15ae OnClick: 2 dots + a hit -> cleared" );
	OnClick( p, true, a ); OnClick( p, true, b2 );
	Check( OnClick( p, false, c ) == MeterClick::Cleared && p.count == 0, "P15ae OnClick: 2 dots + a miss -> still cleared (clearing needs no hit)" );
	Check( OnClick( p, false, c ) == MeterClick::Ignored && p.count == 0, "P15ae OnClick: 0 dots + a miss -> ignored, nothing placed" );
	OnClick( p, true, a );
	Check( OnClick( p, false, c ) == MeterClick::Ignored && p.count == 1 && p.a.x == 1, "P15ae OnClick: 1 dot + a miss -> ignored, unchanged" );
	MeterPoints q;
	const MeterClick seq[4] = { OnClick( q, true, a ), OnClick( q, true, b2 ), OnClick( q, true, c ), OnClick( q, true, a ) };
	Check( seq[0] == MeterClick::PlacedA && seq[1] == MeterClick::PlacedB && seq[2] == MeterClick::Cleared && seq[3] == MeterClick::PlacedA && q.count == 1, "P15ae OnClick: four clicks -> A, B, clear, A" );
	Check( !strcmp( MeterClickName( MeterClick::PlacedA ), "A" ) && !strcmp( MeterClickName( MeterClick::PlacedB ), "B" ) && !strcmp( MeterClickName( MeterClick::Cleared ), "clear" ) && !strcmp( MeterClickName( MeterClick::Ignored ), "ignored" ), "P15ae MeterClickName" );
}

void TestReadout( void )
{
	MeterPoints p;
	const V3 start = { 0, 0, 0 }, aim = { 100, 0, 0 };
	MeterReadout r = ReadoutFor( p, true, aim, start );
	Check( r.pair == MeterReadout::Pair::StartToAim && r.hit && Near( r.units, 100.0, 1e-3 ), "P15ae ReadoutFor: 0 dots -> start to aim, a hit" );
	r = ReadoutFor( p, false, aim, start );
	Check( r.pair == MeterReadout::Pair::StartToAim && !r.hit, "P15ae ReadoutFor: 0 dots and a live miss -> not a hit" );
	OnClick( p, true, { 0, 50, 0 } );
	r = ReadoutFor( p, true, aim, start );
	Check( r.pair == MeterReadout::Pair::AToAim && r.hit && Near( r.units, sqrtf( 100.0f * 100.0f + 50.0f * 50.0f ), 1e-3 ), "P15ae ReadoutFor: 1 dot -> A to the live aim point" );
	r = ReadoutFor( p, false, aim, start );
	Check( r.pair == MeterReadout::Pair::AToAim && !r.hit, "P15ae ReadoutFor: 1 dot and a live miss -> not a hit" );
	OnClick( p, true, { 0, 50, 1968.5f } );
	r = ReadoutFor( p, false, aim, start );
	Check( r.pair == MeterReadout::Pair::AToB && r.hit && Near( r.units, 1968.5, 1e-3 ), "P15ae ReadoutFor: 2 dots -> A to B, a hit whatever the live trace" );
	Check( Near( Distance( { 0, 0, 0 }, { 39.37f, 0, 0 } ), 39.37, 1e-3 ) && Near( UnitsToMeters( Distance( { 0, 0, 0 }, { 39.37f, 0, 0 } )), 1.0, 1e-3 ), "P15ae Distance: 39.37 u = 1.00 m" );
	const V3 m = Midpoint( { 0, 0, 0 }, { 10, -20, 30 } );
	Check( m.x == 5 && m.y == -10 && m.z == 15, "P15ae Midpoint: exact" );
}

void TestReadoutPlacement( void )
{
	MeterPoints p;
	Check( ReadoutUnderCrosshair( p ) && !LabelOnSegment( p ), "P15ae placement: no dot -> the readout is under the crosshair, no label" );
	OnClick( p, true, { 1, 2, 3 } );
	Check( ReadoutUnderCrosshair( p ) && !LabelOnSegment( p ), "P15ae placement: dot A only -> the readout stays under the crosshair (A to the aim point), no label" );
	OnClick( p, true, { 4, 5, 6 } );
	Check( !ReadoutUnderCrosshair( p ) && LabelOnSegment( p ), "P15ae placement: A and B placed -> the readout under the crosshair is hidden, the length is a label on the A-B line (human, 2026-12-06)" );
	OnClick( p, true, { 7, 8, 9 } );
	Check( ReadoutUnderCrosshair( p ) && !LabelOnSegment( p ), "P15ae placement: the third click (clear) brings the readout under the crosshair back" );

	// the label's place on the segment: 11 samples, a 100 x 12 label on a 1600 x 900 screen
	bool ok[11];
	float sx[11], sy[11];
	for( int i = 0; i < 11; i++ ) { ok[i] = true; sx[i] = 200.0f + i * 100.0f; sy[i] = 450.0f; }
	Check( PickLabelSample( ok, sx, sy, 11, 100, 12, 1600, 900 ) == 5, "P15ae label: the midpoint when it is on screen" );
	ok[5] = false;
	const int off = PickLabelSample( ok, sx, sy, 11, 100, 12, 1600, 900 );
	Check( off == 4 || off == 6, "P15ae label: the midpoint behind the camera -> the nearest sample that is on screen" );
	for( int i = 0; i < 11; i++ ) { ok[i] = true; sx[i] = -300.0f + i * 150.0f; }	// the middle at x = 450 is fine, the first samples are off the left edge
	Check( PickLabelSample( ok, sx, sy, 11, 100, 12, 1600, 900 ) == 5, "P15ae label: samples off the left edge do not matter while the midpoint is on screen" );
	for( int i = 0; i < 11; i++ ) sx[i] = 1700.0f + i * 100.0f;	// the whole segment right of the screen except nothing: none fits
	Check( PickLabelSample( ok, sx, sy, 11, 100, 12, 1600, 900 ) == -1, "P15ae label: a segment entirely off screen -> no sample" );
	for( int i = 0; i < 11; i++ ) { sx[i] = -1500.0f + i * 300.0f; ok[i] = i == 10; }	// only the far end (x = 1500) is in front of the camera and on screen
	Check( PickLabelSample( ok, sx, sy, 11, 100, 12, 1600, 900 ) == 10, "P15ae label: a midpoint off screen and only the far end visible -> that end" );
	sx[10] = 800.0f; sy[10] = 899.0f;	// the label box would leave the bottom edge
	Check( PickLabelSample( ok, sx, sy, 11, 100, 12, 1600, 900 ) != 10, "P15ae label: a point whose label box would leave the screen is not picked" );
	Check( PickLabelSample( nullptr, sx, sy, 11, 100, 12, 1600, 900 ) == -1 && PickLabelSample( ok, sx, sy, 0, 100, 12, 1600, 900 ) == -1, "P15ae label: null arrays or no samples -> -1" );
}

// the weapon_meter context driven frame by frame
struct MeterSim
{
	CWeaponPredictingContext::PlayerState state;
	std::unique_ptr<CMeterWeaponContext> w;
	float dt = 0.01f;
	MeterSim() : state()
	{
		state.runfuncs = true;
		state.time = 0.0;
		state.flags = FL_ONGROUND;
		state.randomSeed = 77;
		w = std::make_unique<CMeterWeaponContext>( std::make_unique<CClientWeaponLayerImpl>( state ));
		w->m_iPrimaryAmmoType = -1;
		TF_Meter_TakeClicksForTest();
	}
	void Frame( int buttons )
	{
		state.buttons = buttons;
		state.randomSeed += 19;
		if( state.nextAttack <= 0.0f )
			w->ItemPostFrame();
		w->m_flNextPrimaryAttack -= dt; if( w->m_flNextPrimaryAttack < -1.0f ) w->m_flNextPrimaryAttack = -1.0f;
		w->m_flNextSecondaryAttack -= dt; if( w->m_flNextSecondaryAttack < -0.001f ) w->m_flNextSecondaryAttack = -0.001f;
		w->m_flTimeWeaponIdle -= dt; if( w->m_flTimeWeaponIdle < -0.001f ) w->m_flTimeWeaponIdle = -0.001f;
		w->AdvanceTimers( dt );
		state.nextAttack -= dt; if( state.nextAttack < -0.001f ) state.nextAttack = -0.001f;
	}
	int Run( int frames, int buttons )	// returns the clicks counted
	{
		int clicks = 0;
		for( int i = 0; i < frames; i++ ) { Frame( buttons ); clicks += TF_Meter_TakeClicksForTest(); }
		return clicks;
	}
};

void TestMeterContext( void )
{
	MeterSim s;
	ItemInfo ii;
	memset( &ii, 0, sizeof( ii ));
	s.w->GetItemInfo( &ii );
	Check( ii.iSlot == 0 && ii.iPosition == 13 && ii.iMaxClip == WEAPON_NOCLIP && !ii.pszAmmo1 && ii.iMaxAmmo1 == -1 && ii.iId == WEAPON_TF_METER && ( ii.iFlags & ITEM_FLAG_SELECTONEMPTY ) && ii.iWeight == 0,
		"P15ae meter: Primary slot (key 1), position 13, no clip, no ammo, select-on-empty" );
	Check( s.w->IsUseable() && s.w->UsesNamedAnims() && s.w->WeightKg() == 0.0f && !s.w->AccuracyProfile() && !s.w->EjectsShells() && !strcmp( s.w->PlayerWeaponModel(), AR10_P_MODEL ) && s.w->m_iMinRateOfFire == 0 && s.w->m_iMaxRateOfFire == 0,
		"P15ae meter: always useable, the named animation set, 0 kg, no accuracy profile, no shells, no rate of fire range, the AR-10 p_ model" );
	s.w->Deploy();
	s.Run( 300, 0 );
	Check( s.Run( 100, IN_ATTACK ) == 1, "P15ae meter: Fire held 1 s -> exactly 1 click (semi)" );
	s.Run( 30, 0 );
	std::vector<int> frames;
	for( int f = 0; f < 100; f++ )
	{
		const int buttons = ( f % 10 ) < 5 ? IN_ATTACK : 0;	// a click every 0.1 s
		s.Frame( buttons );
		if( TF_Meter_TakeClicksForTest() > 0 ) frames.push_back( f );
	}
	bool spaced = frames.size() >= 4;
	for( size_t i = 1; i < frames.size(); i++ ) spaced = spaced && frames[i] - frames[i - 1] >= 19;
	Check( spaced && frames.size() <= 5, "P15ae meter: a click every 0.1 s -> no two clicks closer than 0.2 s (5 in 1 s at most)" );
	int ammoTotal = 0;
	for( const auto &kv : s.state.ammo ) ammoTotal += kv.second;
	Check( s.w->m_iClip == 0 && ammoTotal == 0, "P15ae meter: clicking uses no ammo and no clip" );
	s.state.runfuncs = false;
	s.Run( 30, 0 );
	Check( s.Run( 30, IN_ATTACK ) == 0, "P15ae meter: a re-run (non-first) prediction pass of the command does not count the click" );
	s.state.runfuncs = true;

	// the zoom: the old AR-10 scope (P15df.2: the AR-10 has no scope row any more; the 16x carries its reticle and click, the meter keeps the first level)
	const tf_scope::ScopeDef *row = tf_scope::GetScope( WEAPON_TF_METER ), *ar = tf_scope::ItemScope( tf_weapon_attach::ItemId::Scope16x );
	Check( row && ar && row->zoomFov == METER_ZOOM_FOV && row->hideViewModelZoomed && !row->resumeAfterShot && row->blurTapPx == ar->blurTapPx && row->zoomFov2 == 0
		&& !strcmp( row->reticleSprite, ar->reticleSprite ) && !strcmp( row->zoomSound, ar->zoomSound ) && tf_scope::IsValidRow( *row ), "P15ae / P15df.2 zoom: the meter's scope row is the old AR-10 scope (FOV 40, the 16x's reticle and sound, blur, view model hidden, one level)" );
	Check( row && ar && row->zoomFov == ar->zoomFov, "P15ae zoom: the meter's FOV equals the 16x's first level" );
	MeterSim z;
	z.w->Deploy();
	z.Run( 300, 0 );
	z.Run( 1, IN_ATTACK2 );
	Check( z.state.fov == (float)METER_ZOOM_FOV && z.w->IsZoomed(), "P15ae zoom: Fire2 zooms to the meter's FOV (40)" );
	z.Run( 1, 0 );
	Check( z.Run( 40, IN_ATTACK ) == 1 && z.state.fov == (float)METER_ZOOM_FOV, "P15ae zoom: Fire while zoomed places a click and keeps the zoom" );
	z.Run( 1, 0 ); z.Run( 40, 0 ); z.Run( 1, IN_ATTACK2 );
	Check( z.state.fov == 0.0f && !z.w->IsZoomed(), "P15ae zoom: Fire2 again after 0.3 s zooms out (one level)" );
	z.Run( 1, 0 ); z.Run( 40, 0 ); z.Run( 1, IN_ATTACK2 );
	z.w->Holster();
	Check( z.state.fov == 0.0f, "P15ae zoom: a holster drops the zoom" );
	Check( z.w->ExtraSpeedPenalty() == 0.0f && Near( tf_speed::EffectiveMaxSpeed( true, false, true, tf_speed::PenaltyFromWeight( z.w->WeightKg()) + z.w->ExtraSpeedPenalty()), tf_speed::kBaseMaxSpeed, 1e-4 ),
		"P15ae zoom: no speed penalty, zoomed or not (the player keeps tf_speed::kBaseMaxSpeed)" );
	WeaponNetExtra ex; z.w->WriteNetExtra( ex );
	MeterSim y; y.w->ReadNetExtra( ex );
	Check( y.w->m_fResumeZoom == z.w->m_fResumeZoom, "P15ae zoom: the resume flag round-trips through WeaponNetExtra (no new network field)" );
}

void TestMeterRegistry( void )
{
	using tf_weapon_registry::WeaponClass;
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( "meter" );
	Check( e && !strcmp( e->classname, "weapon_meter" ) && e->weaponId == 60 && !strcmp( e->hudName, "METER" ) && e->weaponClass == WeaponClass::Tool && !strcmp( e->playerModel, AR10_P_MODEL )
		&& e->weightKg == 0.0f && e->namedAnims && !e->grenadeAnims && !strcmp( e->holdExt, AR10_HOLD_EXT ), "P15ae registry: the meter row (class Tool, id 60, the AR-10 p_ model, the named set, 0 kg)" );
	Check( !strcmp( tf_weapon_registry::WeaponClassName( WeaponClass::Tool ), "tool" ) && !tf_weapon_registry::HidesCrosshair( WeaponClass::Tool ), "P15ae registry: class name tool, its crosshair is shown" );
	Check( tf_bot::RateWeapon( (int)WeaponClass::Tool, 200, tf_bot::Difficulty::Normal, tf_bot::Personality::Normal ) == 0.0f, "P15ae registry: a bot rates the tool 0" );
	Check( tf_player_anim::ForClass( WeaponClass::Tool ) == tf_player_anim::ForClass( WeaponClass::Rifle ) && tf_player_anim::ForClass( WeaponClass::Tool ), "P15ae registry: the tool is held with the rifle set" );
}

void AimDistSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestUnits();
	TestFormat();
	TestSource();
	TestHandAndText();
	TestClicks();
	TestReadout();
	TestReadoutPlacement();
	TestMeterContext();
	TestMeterRegistry();
	gEngfuncs.Con_Printf( "tf_meter_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_MeterSelfTest_Register( void )
{
	gEngfuncs.pfnAddCommand( "tf_meter_selftest", AimDistSelfTest_f );
}

#endif // TF_DEV_TESTS
