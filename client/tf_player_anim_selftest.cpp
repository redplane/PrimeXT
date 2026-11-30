/*
tf_player_anim_selftest.cpp - tf_player_anim_selftest console command (Tactical Force P12z)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS, FAIL or SKIP per case and a summary line.
Exercises tf_player_anim.h (class rows, the resolver, the gait, the torso yaw), the real scoped-weapon contexts (IsAimingScoped,
PlayerAnimExtension) and, when it is installed, the sequence table of models/player/terror/terror.mdl.
Run it IN A MAP: it constructs weapon contexts, whose constructors precache events.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "const.h"
#include "studio.h"
#include "client_weapon_layer_impl.h"
#include "weapon_context.h"
#include "weapon_predicting_context.h"
#include "weapons/tf_player_anim.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/mp7.h"
#include "weapons/p90.h"
#include "tf_back_weapon_draw.h"
#include "tf_back_fit.h"
#include "gl_local.h"
#include "gl_studio.h"
#include "tf_stair_hull.h"
#include "tf_gait_mask.h"
#include "weapons/tf_shotgun_reload.h"
#include "weapons/m3.h"
#include "weapons/colt_python.h"
#include "weapons/hk_usp.h"
#include "weapons/awp.h"
#include "weapons/dragunov.h"
#include "weapons/hk_usp.h"
#include "weapons/colt_python.h"
#include "weapons/awp.h"
#include "weapons/dragunov.h"
#include "weapons/m3.h"
#include "weapons/famas_g2.h"
#include "weapons/aug_a2.h"
#include "weapons/ar10.h"
#include "../server/activity.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <memory>

using namespace tf_player_anim;
using tf_weapon_registry::WeaponClass;

namespace
{
int g_passed, g_failed, g_skipped, g_known;
typedef CWeaponPredictingContext::PlayerState State;

// KNOWN-FAIL (P13h, removed by P13i): the section 3.4 back-fit criteria the human accepted as unmet when P13h was merged; prints the measured values, never counts as failed.
void CheckKnownFail( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_known++; gEngfuncs.Con_Printf( "KNOWN-FAIL P13i %s\n", name ); }
}

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

bool IsSet( const AnimSet *s, const char *hip, const char *scoped, bool reload )
{
	return s && !strcmp( s->hip, hip ) && s->scoped && !strcmp( s->scoped, scoped ) && s->reloadAnim == reload;
}

const AnimSet *SetOfId( int id )
{
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( id );
	return e ? ForClass( e->weaponClass ) : nullptr;
}

void TestClassRows( void )
{
	Check( IsSet( ForClass( WeaponClass::Rifle ), "ak47", "rifle", true ), "ForClass( Rifle ) = { ak47, rifle, reload }" );
	Check( IsSet( ForClass( WeaponClass::MarksmanRifle ), "ak47", "rifle", true ), "ForClass( MarksmanRifle ) = { ak47, rifle, reload }" );
	Check( IsSet( ForClass( WeaponClass::SniperRifle ), "ak47", "rifle", true ), "ForClass( SniperRifle ) = { ak47, rifle, reload }" );
	Check( ForClass( WeaponClass::Pistol ) == nullptr && ForClass( WeaponClass::Shotgun ) == nullptr, "ForClass( Pistol ) and ( Shotgun ) = nullptr (they keep onehanded / shotgun)" );
	Check( ForClass( (WeaponClass)99 ) == nullptr, "ForClass( out of range ) = nullptr" );
	Check( SetOfId( WEAPON_FAMASG2 ) && SetOfId( WEAPON_AUGA2 ) && SetOfId( WEAPON_AWP ) && SetOfId( WEAPON_AR10 ), "registry: FAMAS, AUG, AWP and AR-10 have a set" );
	Check( !SetOfId( WEAPON_HKUSP ) && !SetOfId( WEAPON_COLTPYTHON ) && !SetOfId( WEAPON_M3 ), "registry: USP, Colt and M3 have no set" );
}

// P13b: the submachine gun row keeps the extension the weapon deploys with (mp5) and plays the reload pose
void TestSubmachineGunRow( void )
{
	const AnimSet *smg = ForClass( WeaponClass::SubmachineGun );
	Check( smg && smg->hip == nullptr && smg->scoped == nullptr && smg->reloadAnim, "ForClass( SubmachineGun ) = { hip null, scoped null, reload }" );
	Check( !strcmp( Resolve( smg, false, "mp5" ), "mp5" ) && !strcmp( Resolve( smg, true, "carbine" ), "carbine" ) && !strcmp( Resolve( smg, false, nullptr ), "" ),
		"Resolve: a set with no hip member -> the deploy extension (scoped or not), none -> empty string" );
	Check( SetOfId( WEAPON_MP7 ) == smg && SetOfId( WEAPON_P90 ) == smg, "registry: the MP7 and the P90 (P13c) are submachine guns and have the set" );
	Check( ForClass( WeaponClass::Pistol ) == nullptr && ForClass( WeaponClass::Shotgun ) == nullptr, "SubmachineGun row: Pistol and Shotgun still have no set (regression)" );
}

void TestResolve( void )
{
	const AnimSet *rifle = ForClass( WeaponClass::Rifle );
	Check( !strcmp( Resolve( nullptr, false, "onehanded" ), "onehanded" ) && !strcmp( Resolve( nullptr, true, "shotgun" ), "shotgun" ), "Resolve: no set -> the deploy extension (scoped or not)" );
	Check( !strcmp( Resolve( nullptr, false, nullptr ), "" ), "Resolve: no set and no deploy extension -> empty string" );
	Check( !strcmp( Resolve( rifle, false, "bow" ), "ak47" ), "Resolve: a set, not scoped -> ak47" );
	Check( !strcmp( Resolve( rifle, true, "bow" ), "rifle" ), "Resolve: a set, scoped -> rifle" );
	const AnimSet noScope = { "ak47", nullptr, false };
	Check( !strcmp( Resolve( &noScope, true, "bow" ), "ak47" ), "Resolve: a set with no scoped member, scoped -> the hip set" );
}

void TestPickGait( void )
{
	Check( PickGait( true, 0.0f, 0 ) == Gait::CrouchIdle && PickGait( true, 0.1f, 0 ) == Gait::CrouchMove, "PickGait: ducking, 0 -> CrouchIdle, 0.1 -> CrouchMove" );
	Check( PickGait( false, 0.0f, 0 ) == Gait::Idle && PickGait( false, 0.1f, 0 ) == Gait::Walk, "PickGait: standing, 0 -> Idle, 0.1 -> Walk" );
	Check( PickGait( false, 134.9f, 0 ) == Gait::Walk && PickGait( false, 135.0f, 0 ) == Gait::Walk, "PickGait: 134.9 and 135 -> Walk" );
	Check( PickGait( false, 135.1f, 0 ) == Gait::Run && PickGait( false, 250.0f, 0 ) == Gait::Run, "PickGait: 135.1 and 250 -> Run" );
	Check( PickGait( false, 0.0f, 1 ) == Gait::Jump && PickGait( false, 300.0f, 2 ) == Gait::LongJump, "PickGait: airborne 1 -> Jump, 2 -> LongJump (any speed)" );
	Check( PickGait( true, 0.0f, 1 ) == Gait::Jump && PickGait( true, 50.0f, 2 ) == Gait::LongJump, "PickGait: airborne wins while ducking" );
	Check( GaitActivity( Gait::Idle ) == ACT_IDLE && GaitActivity( Gait::Walk ) == ACT_WALK && GaitActivity( Gait::Run ) == ACT_RUN
		&& GaitActivity( Gait::CrouchIdle ) == ACT_CROUCHIDLE && GaitActivity( Gait::CrouchMove ) == ACT_CROUCH
		&& GaitActivity( Gait::Jump ) == ACT_HOP && GaitActivity( Gait::LongJump ) == ACT_LEAP, "GaitActivity: the documented ACT_* of each gait" );
}

bool Near1( unsigned char v, int want ) { return abs( (int)v - want ) <= 1; }

void TestTorsoYawBlend( void )
{
	Check( TorsoYawBlend( 0.0f ) == 128, "TorsoYawBlend( 0 ) = 128 (centre column)" );
	Check( TorsoYawBlend( 90.0f ) == 0 && TorsoYawBlend( -90.0f ) == 255, "TorsoYawBlend( +90 ) = 0, ( -90 ) = 255" );
	Check( Near1( TorsoYawBlend( 45.0f ), 64 ) && Near1( TorsoYawBlend( -45.0f ), 191 ), "TorsoYawBlend( +45 ) = 64, ( -45 ) = 191 (+-1)" );
	Check( TorsoYawBlend( 120.0f ) == 0 && TorsoYawBlend( -180.0f ) == 255, "TorsoYawBlend( +120 ) = 0 and ( -180 ) = 255 (clamped)" );
	volatile float zero = 0.0f;
	float nan = zero / zero;
	Check( TorsoYawBlend( nan ) == 128, "TorsoYawBlend( NaN ) = 128" );
}

template<class T> void CheckScoped( const char *name, int weaponId, float zoomFov )
{
	State st = State();
	T w( std::make_unique<CClientWeaponLayerImpl>( st ));
	char msg[160];
	snprintf( msg, sizeof( msg ), "%s: FOV 0, no resume -> not aiming scoped, ak47 (deploy ext 'bow' ignored)", name );
	Check( w.m_iId == weaponId && !w.IsAimingScoped() && !strcmp( w.PlayerAnimExtension( "bow" ), "ak47" ), msg );
	st.fov = zoomFov;
	snprintf( msg, sizeof( msg ), "%s: zoomed (FOV %.0f) -> aiming scoped, rifle", name, zoomFov );
	Check( w.IsAimingScoped() && !strcmp( w.PlayerAnimExtension( "bow" ), "rifle" ), msg );
	st.fov = 0.0f;
	w.m_fResumeZoom = 1;
	snprintf( msg, sizeof( msg ), "%s: FOV 0 with the resume pending -> still aiming scoped (rifle)", name );
	Check( w.IsAimingScoped() && !strcmp( w.PlayerAnimExtension( "mp5" ), "rifle" ), msg );
	st.fov = zoomFov;
	w.Holster();
	snprintf( msg, sizeof( msg ), "%s: Holster() -> FOV 0, resume 0, not aiming scoped, ak47", name );
	Check( !w.IsAimingScoped() && st.fov == 0.0f && !strcmp( w.PlayerAnimExtension( "mp5" ), "ak47" ), msg );
}

void TestScopedAim( void )
{
	CheckScoped<CAWPWeaponContext>( "AWP", WEAPON_AWP, 40.0f );
	CheckScoped<CAR10WeaponContext>( "AR-10", WEAPON_AR10, 55.0f );
	CheckScoped<CAugA2WeaponContext>( "AUG", WEAPON_AUGA2, 55.0f );
	{
		State st = State();
		st.fov = 40.0f;
		CFamasG2WeaponContext famas( std::make_unique<CClientWeaponLayerImpl>( st ));
		Check( !famas.IsAimingScoped() && !strcmp( famas.PlayerAnimExtension( "mp5" ), "ak47" ), "FAMAS: never scoped (even at FOV 40), ak47" );
		CHKUSPWeaponContext usp( std::make_unique<CClientWeaponLayerImpl>( st ));
		CM3WeaponContext m3( std::make_unique<CClientWeaponLayerImpl>( st ));
		CColtPythonWeaponContext colt( std::make_unique<CClientWeaponLayerImpl>( st ));
		Check( !strcmp( usp.PlayerAnimExtension( "onehanded" ), "onehanded" ) && !strcmp( colt.PlayerAnimExtension( "onehanded" ), "onehanded" ) && !strcmp( m3.PlayerAnimExtension( "shotgun" ), "shotgun" ),
			"USP, Colt and M3: their deploy extension is kept (onehanded, onehanded, shotgun)" );
		Check( !strcmp( usp.PlayerAnimExtension( nullptr ), "" ), "pistol with no deploy extension -> empty string" );
	}
	{
		State st = State();
		CHKUSPWeaponContext w( std::make_unique<CClientWeaponLayerImpl>( st ));
		w.m_iId = 31;	// an id with no registry row (the cycler / the test weapon)
		Check( !strcmp( w.PlayerAnimExtension( "crowbar" ), "crowbar" ), "an id with no registry row -> the deploy extension" );
	}
}

int FindSeq( const studiohdr_t *hdr, const char *label )
{
	const mstudioseqdesc_t *seq = (const mstudioseqdesc_t *)( (const byte *)hdr + hdr->seqindex );
	for( int i = 0; i < hdr->numseq; i++ )
		if( !_stricmp( seq[i].label, label ))
			return i;
	return -1;
}

// every {ref,crouch}_<act>_<set> exists
bool AllExist( const studiohdr_t *hdr, const char *const *acts, int nActs, const char *const *sets, int nSets )
{
	bool all = true;
	for( int s = 0; s < nSets; s++ )
		for( int a = 0; a < nActs; a++ )
			for( int c = 0; c < 2; c++ )
			{
				char name[64];
				snprintf( name, sizeof( name ), "%s_%s_%s", c ? "crouch" : "ref", acts[a], sets[s] );
				if( FindSeq( hdr, name ) < 0 ) { all = false; gEngfuncs.Con_Printf( "  missing %s\n", name ); }
			}
	return all;
}

// ---- P13g: the third-person reload pose for every class, timed to the reload ----

static bool Near1f( float a, float b ) { return fabsf( a - b ) <= 1e-4f; }

void TestReloadPoseClasses( void )
{
	using namespace tf_weapon_registry;
	Check( HasReloadPose( WeaponClass::Pistol ) && HasReloadPose( WeaponClass::Shotgun ) && HasReloadPose( WeaponClass::Rifle ) && HasReloadPose( WeaponClass::MarksmanRifle )
		&& HasReloadPose( WeaponClass::SniperRifle ) && HasReloadPose( WeaponClass::SubmachineGun ), "P13g HasReloadPose: true for all six classes (pistol and shotgun included)" );
	Check( ForClass( WeaponClass::Pistol ) == nullptr && ForClass( WeaponClass::Shotgun ) == nullptr, "P13g ForClass( Pistol ) and ( Shotgun ) are still nullptr (no AnimSet row)" );
	Check( !strcmp( Resolve( ForClass( WeaponClass::Pistol ), false, "onehanded" ), "onehanded" ) && !strcmp( Resolve( ForClass( WeaponClass::Shotgun ), false, "shotgun" ), "shotgun" ),
		"P13g Resolve: a pistol keeps onehanded and the shotgun shotgun (the reload sequences are ref_/crouch_reload_<ext>)" );
	Check( HasReloadPose( (WeaponClass)99 ), "P13g HasReloadPose: an unknown class has a pose too (no set -> true)" );
}

void TestReloadRate( void )
{
	Check( Near1f( SequenceSeconds( 61, 30.0f ), 2.0f ) && Near1f( SequenceSeconds( 76, 30.0f ), 2.5f ) && SequenceSeconds( 1, 30.0f ) == 0.0f && SequenceSeconds( 0, 30.0f ) == 0.0f
		&& SequenceSeconds( 61, 0.0f ) == 0.0f && SequenceSeconds( 61, -3.0f ) == 0.0f, "P13g SequenceSeconds( 61, 30 ) = 2.0, ( 76, 30 ) = 2.5, 0 for fewer than 2 frames or fps <= 0" );
	struct Row { const char *name; float seq, dur, rate; };
	const Row rows[] = { { "USP", 2.0f, 2.7f, 0.7407f }, { "Colt", 2.0f, 2.7f, 0.7407f }, { "AWP", 3.0f, 2.9f, 1.0345f }, { "FAMAS", 3.0f, 3.3f, 0.9091f }, { "AUG", 3.0f, 3.3f, 0.9091f },
		{ "AR-10", 3.0f, 3.35f, 0.8955f }, { "Dragunov", 3.0f, 3.5f, 0.8571f }, { "MP7", 1.5f, 2.63f, 0.5703f }, { "P90", 2.0f, 3.4f, 0.5882f }, { "M3 n=1", 2.5f, 2.0f, 1.25f }, { "M3 n=8", 2.5f, 5.15f, 0.4854f } };
	bool ok = true;
	for( const Row &r : rows )
	{
		const bool good = fabsf( ReloadFramerate( r.seq, r.dur ) - r.rate ) <= 1e-4f;
		if( !good ) gEngfuncs.Con_Printf( "  ReloadFramerate %s: %.4f, wanted %.4f\n", r.name, ReloadFramerate( r.seq, r.dur ), r.rate );
		ok = ok && good;
	}
	Check( ok, "P13g ReloadFramerate: every weapon row of the design table (+-1e-4)" );
	const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
	Check( ReloadFramerate( 2.0f, 100.0f ) == kMinReloadRate && ReloadFramerate( 2.0f, 0.01f ) == kMaxReloadRate, "P13g ReloadFramerate clamps at 0.1 and 10" );
	Check( ReloadFramerate( 2.0f, 0.0f ) == 1.0f && ReloadFramerate( 2.0f, -1.0f ) == 1.0f && ReloadFramerate( 2.0f, nan ) == 1.0f && ReloadFramerate( 2.0f, inf ) == 1.0f && ReloadFramerate( 0.0f, 2.0f ) == 1.0f && ReloadFramerate( nan, 2.0f ) == 1.0f,
		"P13g ReloadFramerate: 1 for a zero, negative, NaN or infinite input" );
	Check( Near1f( RetimeFramerate( 0.0f, 2.5f, 2.5f ), 1.0f ) && Near1f( RetimeFramerate( 128.0f, 2.5f, 1.25f ), 1.0f ) && Near1f( RetimeFramerate( 128.0f, 2.5f, 2.5f ), 0.5f )
		&& Near1f( RetimeFramerate( 255.0f, 2.5f, 0.0001f ), 10.0f ) && Near1f( RetimeFramerate( 256.0f, 2.5f, 1.0f ), 0.1f ), "P13g RetimeFramerate at frame 0 / 128 / 255 / 256 (the rest of the sequence scaled to the time left, clamped)" );
	Check( RetimeFramerate( 100.0f, 2.5f, 0.0f ) == kMaxReloadRate && RetimeFramerate( 100.0f, 2.5f, -1.0f ) == kMaxReloadRate && RetimeFramerate( nan, 2.5f, 1.0f ) == 1.0f && RetimeFramerate( 100.0f, 0.0f, 1.0f ) == 1.0f,
		"P13g RetimeFramerate: remaining <= 0 -> the maximum rate, NaN or no sequence -> 1" );
}

// a pose started with ReloadFramerate ends within one step of the reload time, at any frame rate of the simulation
void TestReloadPoseSimulation( void )
{
	const float dts[] = { 1.0f / 100.0f, 1.0f / 60.0f, 1.0f / 30.0f };
	const float seqs[] = { 2.0f, 3.0f, 1.5f, 2.5f };
	const float durs[] = { 2.7f, 3.5f, 2.63f, 5.15f, 2.0f };
	bool ok = true;
	for( float dt : dts )
		for( float seq : seqs )
			for( float dur : durs )
			{
				const float rate = ReloadFramerate( seq, dur );
				float frame = 0.0f, t = 0.0f;
				while( frame < 256.0f && t < 30.0f ) { frame += rate * 256.0f / seq * dt; t += dt; }
				ok = ok && fabsf( t - dur ) <= dt + 1e-3f;
			}
	Check( ok, "P13g simulation: the scaled gesture reaches the last frame within one step of the reload time (dt 1/100, 1/60, 1/30; every sequence and duration)" );
	// the M3: the pose is retimed when the pump starts, so it ends with after_reload even when the inserts stopped early
	bool m3 = true;
	for( int clip = 0; clip <= 7; clip++ )
		for( int reserve = 1; reserve <= 10; reserve++ )
			for( int stopAfter = 0; stopAfter <= 8; stopAfter++ )
			{
				const tf_shotgun_reload::Timing t = { 0.55f, 0.45f, 1.0f, 1.5f };
				const int n = ( 8 - clip < reserve ) ? 8 - clip : reserve;
				const float plan = tf_shotgun_reload::PlannedDuration( clip, 8, reserve, t );
				const int inserted = stopAfter < n ? stopAfter : n;	// Fire pressed during insert number stopAfter (0 = during start_reload)
				const float pumpStart = ( stopAfter == 0 ) ? t.start : t.start + inserted * t.insert;
				const float end = pumpStart + t.after;
				float frame = 0.0f, now = 0.0f;
				float rate = ReloadFramerate( 2.5f, plan );
				bool retimed = false;
				const float dt = 1.0f / 100.0f;
				while( frame < 256.0f && now < 30.0f )
				{
					if( !retimed && stopAfter < n && now >= pumpStart ) { rate = RetimeFramerate( frame, 2.5f, t.after ); retimed = true; }
					frame += rate * 256.0f / 2.5f * dt; now += dt;
				}
				const float want = ( stopAfter < n ) ? end : plan;
				m3 = m3 && fabsf( now - want ) <= 0.06f;
			}
	Check( m3, "P13g M3 simulation: clip 0..7, reserve 1..10, Fire at any insert: the pose ends within 0.06 s of the end of after_reload (planned or retimed)" );
}

void TestReloadRateLive( void )
{
	int len = 0;
	byte *file = gEngfuncs.COM_LoadFile( kPlayerModelPath, 5, &len );
	if( !file )
	{
		g_skipped++;
		gEngfuncs.Con_Printf( "SKIP TestReloadRateLive: %s is not installed (run scripts\\import-dev-assets.bat)\n", kPlayerModelPath );
		return;
	}
	const studiohdr_t *hdr = (const studiohdr_t *)file;
	const mstudioseqdesc_t *seq = (const mstudioseqdesc_t *)( (const byte *)hdr + hdr->seqindex );
	struct W { const char *name; const char *ext; float reload; };
	const W ws[] = { { "USP", "onehanded", HKUSP_RELOAD_TIME }, { "Colt", "onehanded", COLTPYTHON_RELOAD_TIME }, { "AWP", "ak47", AWP_RELOAD_TIME }, { "FAMAS", "ak47", FAMASG2_RELOAD_TIME },
		{ "AUG", "ak47", AUGA2_RELOAD_TIME }, { "AR-10", "ak47", AR10_RELOAD_TIME }, { "Dragunov", "ak47", DRAGUNOV_RELOAD_TIME }, { "MP7", "mp5", MP7_RELOAD_TIME }, { "P90", "carbine", P90_RELOAD_TIME },
		{ "M3 (one shell)", "shotgun", M3_START_RELOAD_TIME + M3_INSERT_TIME + M3_AFTER_RELOAD_TIME } };
	bool exist = true, timed = true;
	for( const W &w : ws )
		for( int crouch = 0; crouch < 2; crouch++ )
		{
			char name[64];
			snprintf( name, sizeof( name ), "%s_reload_%s", crouch ? "crouch" : "ref", w.ext );
			const int i = FindSeq( hdr, name );
			if( i < 0 ) { exist = false; gEngfuncs.Con_Printf( "  missing %s\n", name ); continue; }
			const float secs = SequenceSeconds( seq[i].numframes, seq[i].fps );
			const float rate = ReloadFramerate( secs, w.reload );
			const float quant = floorf( rate * 256.0f + 0.5f ) / 256.0f;	// the 1/256 network step
			const bool ok = secs > 0.0f && fabsf( secs / rate - w.reload ) <= 0.001f && fabsf( secs / quant - w.reload ) <= 0.005f * w.reload;
			if( !ok ) gEngfuncs.Con_Printf( "  %s %s: %.3f s sequence, rate %.4f (net %.4f) -> %.3f s, reload %.3f s\n", w.name, name, secs, rate, quant, secs / quant, w.reload );
			timed = timed && ok;
		}
	Check( exist, "P13g terror.mdl: ref_ and crouch_reload_<ext> exist for onehanded, ak47, mp5, carbine and shotgun" );
	Check( timed, "P13g every weapon: the sequence length / rate equals the reload time (+-1 ms), and within 0.5 % with the 1/256 network step" );
	gEngfuncs.COM_FreeFile( file );
}

// P13e: the anchor bone of the back weapon in terror.mdl: "Bomb" (the C4 backpack, child of "Bip01 Spine2"); the fallback chain on a header without it
void TestBackAnchor( void )
{
	int len = 0;
	byte *file = gEngfuncs.COM_LoadFile( kPlayerModelPath, 5, &len );
	if( !file )
	{
		g_skipped++;
		gEngfuncs.Con_Printf( "SKIP TestBackAnchor: %s is not installed (run scripts\\import-dev-assets.bat)\n", kPlayerModelPath );
		return;
	}
	const studiohdr_t *hdr = (const studiohdr_t *)file;
	const mstudiobone_t *bones = (const mstudiobone_t *)( file + hdr->boneindex );
	const char *name = NULL;
	const int idx = TF_BackWeapon_FindAnchorBone( hdr, &name );
	Check( idx >= 0 && name && !strcmp( name, "Bomb" ) && !strcmp( bones[idx].name, "Bomb" ), "terror.mdl (P13e): the anchor bone is Bomb" );
	Check( idx >= 0 && bones[idx].parent >= 0 && !strcmp( bones[bones[idx].parent].name, "Bip01 Spine2" ), "terror.mdl (P13e): Bomb hangs on Bip01 Spine2" );
	Check( FindSeq( hdr, "idle1" ) >= 0 || FindSeq( hdr, "ref_aim_ak47" ) >= 0, "terror.mdl (P13e): sanity, the model has sequences" );
	// a header cut so that the first bones are not found: the lookup returns -1 for a null header and an empty bone list
	Check( TF_BackWeapon_FindAnchorBone( NULL, &name ) == -1 && name == NULL, "FindAnchorBone( NULL ) -> -1 and no name" );
	studiohdr_t copy = *hdr;
	copy.numbones = 0;
	Check( TF_BackWeapon_FindAnchorBone( &copy, &name ) == -1, "FindAnchorBone( a header with no bones ) -> -1" );
	gEngfuncs.COM_FreeFile( file );
}

void TestModelSequences( void )
{
	int len = 0;
	byte *file = gEngfuncs.COM_LoadFile( kPlayerModelPath, 5, &len );
	if( !file )
	{
		g_skipped++;
		gEngfuncs.Con_Printf( "SKIP TestModelSequences: %s is not installed (run scripts\\import-dev-assets.bat)\n", kPlayerModelPath );
		return;
	}
	const studiohdr_t *hdr = (const studiohdr_t *)file;
	const mstudioseqdesc_t *seq = (const mstudioseqdesc_t *)( file + hdr->seqindex );
	const char *const sets[] = { "ak47", "rifle" };
	const char *const others[] = { "onehanded", "shotgun" };
	const char *const all3[] = { "aim", "shoot", "reload" };
	const char *const two[] = { "aim", "shoot" };
	Check( AllExist( hdr, all3, 3, sets, 2 ), "terror.mdl: {ref,crouch} x {aim,shoot,reload} x {ak47,rifle} all exist" );
	Check( AllExist( hdr, two, 2, others, 2 ), "terror.mdl: {ref,crouch} x {aim,shoot} x {onehanded,shotgun} all exist" );
	const char *const mp5set[] = { "mp5" };
	Check( AllExist( hdr, all3, 3, mp5set, 1 ), "terror.mdl (P13b): {ref,crouch} x {aim,shoot,reload} x mp5 all exist" );
	const char *const carbineset[] = { "carbine" };
	Check( AllExist( hdr, all3, 3, carbineset, 1 ), "terror.mdl (P13c): {ref,crouch} x {aim,shoot,reload} x carbine all exist" );
	bool blends = true;
	for( int s = 0; s < 2; s++ )
		for( int a = 0; a < 2; a++ )
			for( int c = 0; c < 2; c++ )
			{
				char name[64];
				snprintf( name, sizeof( name ), "%s_%s_%s", c ? "crouch" : "ref", two[a], sets[s] );
				int i = FindSeq( hdr, name );
				if( i < 0 || seq[i].numblends != 9 ) blends = false;
			}
	Check( blends, "terror.mdl: the ak47 and rifle aim and shoot sequences have 9 blends" );
	const Gait gaits[] = { Gait::Idle, Gait::Walk, Gait::Run, Gait::CrouchIdle, Gait::CrouchMove, Gait::Jump, Gait::LongJump };
	bool gaitsFound = true;
	for( Gait g : gaits )
	{
		bool found = false;
		for( int i = 0; i < hdr->numseq; i++ )
			if( seq[i].activity == GaitActivity( g )) { found = true; break; }
		if( !found ) gaitsFound = false;
	}
	Check( gaitsFound, "terror.mdl: every gait activity (idle, walk, run, crouchidle, crouch, hop, leap) finds a sequence" );
	Check( FindSeq( hdr, "deep_idle" ) < 0, "terror.mdl: there is no deep_idle (why the standing gait is idle1)" );
	gEngfuncs.COM_FreeFile( file );
}


// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------
// P13h
// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------

// tf_stair::ShouldReset: every branch
void TestStairHull( void )
{
	using tf_stair::ShouldReset;
	Check( ShouldReset( 0, 1, false, true, 3 ) && ShouldReset( 1, 0, false, true, 3 ), "P13h ShouldReset: a hull change in both directions resets the stair smoothing" );
	Check( ShouldReset( 0, 0, true, true, 3 ) && ShouldReset( 1, 1, true, true, 4 ), "P13h ShouldReset: EF_NOINTERP resets" );
	Check( ShouldReset( 0, 0, false, false, 3 ) && ShouldReset( 1, 1, false, false, 4 ), "P13h ShouldReset: airborne resets" );
	Check( ShouldReset( 0, 0, false, true, 0 ) && ShouldReset( 0, 0, false, true, 5 ) && ShouldReset( 1, 1, false, true, 8 ), "P13h ShouldReset: a movetype that is not WALK (3) or STEP (4) resets" );
	Check( ShouldReset( -1, 0, false, true, 3 ) && ShouldReset( -1, 1, false, true, 4 ), "P13h ShouldReset: an unknown previous hull (-1) resets" );
	Check( !ShouldReset( 0, 0, false, true, 3 ) && !ShouldReset( 1, 1, false, true, 3 ) && !ShouldReset( 0, 0, false, true, 4 ), "P13h ShouldReset: no change, on the ground, WALK or STEP -> smoothing stays on (real stairs)" );
}

// tf_player_anim::OtherStanceReload
void TestReloadStanceSwap( void )
{
	const char *exts[] = { "onehanded", "shotgun", "ak47", "mp5", "carbine" };
	bool toCrouch = true, toRef = true;
	char out[64];
	for( const char *e : exts )
	{
		char a[64], b[64];
		snprintf( a, sizeof( a ), "ref_reload_%s", e );
		snprintf( b, sizeof( b ), "crouch_reload_%s", e );
		toCrouch = toCrouch && OtherStanceReload( a, out, sizeof( out )) && !strcmp( out, b );
		toRef = toRef && OtherStanceReload( b, out, sizeof( out )) && !strcmp( out, a );
	}
	Check( toCrouch && toRef, "P13h OtherStanceReload: ref_reload_<ext> <-> crouch_reload_<ext> for onehanded, shotgun, ak47, mp5 and carbine" );
	Check( !OtherStanceReload( "ref_aim_onehanded", out, sizeof( out )) && !OtherStanceReload( "crouch_shoot_ak47", out, sizeof( out )) && !OtherStanceReload( "idle1", out, sizeof( out )), "P13h OtherStanceReload: a name that is not a reload sequence -> false" );
	Check( !OtherStanceReload( "ref_reload_", out, sizeof( out )) && !OtherStanceReload( "crouch_reload_", out, sizeof( out )) && !OtherStanceReload( "", out, sizeof( out )), "P13h OtherStanceReload: an empty extension or an empty name -> false" );
	Check( !OtherStanceReload( nullptr, out, sizeof( out )) && !OtherStanceReload( "ref_reload_ak47", nullptr, 8 ) && !OtherStanceReload( "ref_reload_ak47", out, 0 ), "P13h OtherStanceReload: null name, null buffer, size 0 -> false" );
	char small[8];
	Check( !OtherStanceReload( "ref_reload_onehanded", small, sizeof( small )) && !OtherStanceReload( "ref_reload_ak47", small, 18 ), "P13h OtherStanceReload: a buffer that is too small -> false (exact fit is 'crouch_reload_ak47' + NUL = 19)" );
	char exact[19];
	Check( OtherStanceReload( "ref_reload_ak47", exact, sizeof( exact )) && !strcmp( exact, "crouch_reload_ak47" ), "P13h OtherStanceReload: an exactly fitting buffer works" );

	int len = 0;
	byte *file = gEngfuncs.COM_LoadFile( kPlayerModelPath, 5, &len );
	if( !file )
	{
		g_skipped++;
		gEngfuncs.Con_Printf( "SKIP TestReloadStanceSwap live: %s is not installed (run scripts\\import-dev-assets.bat)\n", kPlayerModelPath );
		return;
	}
	const studiohdr_t *hdr = (const studiohdr_t *)file;
	const mstudioseqdesc_t *seq = (const mstudioseqdesc_t *)( (const byte *)hdr + hdr->seqindex );
	bool exist = true, equal = true;
	for( const char *e : exts )
	{
		char a[64], b[64];
		snprintf( a, sizeof( a ), "ref_reload_%s", e );
		snprintf( b, sizeof( b ), "crouch_reload_%s", e );
		const int ia = FindSeq( hdr, a ), ib = FindSeq( hdr, b );
		if( ia < 0 || ib < 0 ) { exist = false; continue; }
		if( seq[ia].numframes != seq[ib].numframes ) { equal = false; gEngfuncs.Con_Printf( "  %s %d frames, %s %d frames\n", a, seq[ia].numframes, b, seq[ib].numframes ); }
	}
	Check( exist, "P13h terror.mdl: every ref_ / crouch_reload_<ext> pair exists" );
	Check( equal, "P13h terror.mdl: each reload pair has equal frame counts (the swap keeps the frame)" );
	gEngfuncs.COM_FreeFile( file );
}

// tf_gait::BuildGaitWeights on synthetic skeletons and on terror.mdl
struct TBone { char name[32]; int parent; };
void SetBone( TBone &b, const char *n, int p ) { memset( &b, 0, sizeof( b )); strncpy( b.name, n, sizeof( b.name ) - 1 ); b.parent = p; }

void TestGaitMask( void )
{
	// root, pelvis, spine, spine1, L thigh, L calf, L foot, L toe, head, Bomb (a child of Spine1 listed after the toes)
	TBone s[10];
	SetBone( s[0], "Bip01", -1 ); SetBone( s[1], "Bip01 Pelvis", 0 ); SetBone( s[2], "Bip01 Spine", 1 ); SetBone( s[3], "Bip01 Spine1", 2 );
	SetBone( s[4], "Bip01 L Thigh", 1 ); SetBone( s[5], "Bip01 L Calf", 4 ); SetBone( s[6], "Bip01 L Foot", 5 ); SetBone( s[7], "Bip01 L Toe0", 6 );
	SetBone( s[8], "Bip01 Head", 3 ); SetBone( s[9], "Bomb", 3 );
	float w[10];
	tf_gait::BuildGaitWeights( s, 10, w );
	Check( w[0] == 1.0f && w[1] == 1.0f, "P13h BuildGaitWeights: the root and Bip01 Pelvis are gait bones" );
	Check( w[4] == 1.0f && w[5] == 1.0f && w[6] == 1.0f && w[7] == 1.0f, "P13h BuildGaitWeights: thigh, calf, foot and toe are gait bones" );
	Check( w[2] == 0.0f && w[3] == 0.0f && w[8] == 0.0f, "P13h BuildGaitWeights: Bip01 Spine, a spine child and the head are upper-body bones" );
	Check( w[9] == 0.0f, "P13h BuildGaitWeights: a bone parented to the spine and listed after the toes (the Bomb case) is an upper-body bone" );
	// the old order-based rule would have given the Bomb bone to the gait
	{
		bool copy = true;
		float old[10];
		for( int i = 0; i < 10; i++ )
		{
			if( !strcmp( s[i].name, "Bip01 Spine" )) copy = false;
			else if( s[i].parent >= 0 && !strcmp( s[s[i].parent].name, "Bip01 Pelvis" )) copy = true;
			old[i] = copy ? 1.0f : 0.0f;
		}
		Check( old[9] == 1.0f, "P13h BuildGaitWeights: (the old order-based loop gave the Bomb bone to the gait: why it is replaced)" );
	}
	// a pelvis child listed before the spine
	TBone t[5];
	SetBone( t[0], "Bip01", -1 ); SetBone( t[1], "Bip01 Pelvis", 0 ); SetBone( t[2], "Extra", 1 ); SetBone( t[3], "Bip01 Spine", 1 ); SetBone( t[4], "Bip01 Spine1", 3 );
	float w2[5];
	tf_gait::BuildGaitWeights( t, 5, w2 );
	Check( w2[2] == 1.0f && w2[3] == 0.0f && w2[4] == 0.0f, "P13h BuildGaitWeights: a pelvis child listed before the spine is a gait bone" );
	// no pelvis
	TBone u[3];
	SetBone( u[0], "Root", -1 ); SetBone( u[1], "A", 0 ); SetBone( u[2], "B", 1 );
	float w3[3] = { 5, 5, 5 };
	tf_gait::BuildGaitWeights( u, 3, w3 );
	Check( w3[0] == 0.0f && w3[1] == 0.0f && w3[2] == 0.0f, "P13h BuildGaitWeights: a skeleton without Bip01 Pelvis has no gait bones" );

	int len = 0;
	byte *file = gEngfuncs.COM_LoadFile( kPlayerModelPath, 5, &len );
	if( !file )
	{
		g_skipped++;
		gEngfuncs.Con_Printf( "SKIP TestGaitMask live: %s is not installed (run scripts\\import-dev-assets.bat)\n", kPlayerModelPath );
		return;
	}
	const studiohdr_t *hdr = (const studiohdr_t *)file;
	const mstudiobone_t *bones = (const mstudiobone_t *)( file + hdr->boneindex );
	float lw[MAXSTUDIOBONES];
	tf_gait::BuildGaitWeights( bones, hdr->numbones, lw );
	int bomb = -1, legs = 0, legGait = 0;
	for( int i = 0; i < hdr->numbones; i++ )
	{
		if( !strcmp( bones[i].name, "Bomb" )) bomb = i;
		if( strstr( bones[i].name, "Thigh" ) || strstr( bones[i].name, "Calf" ) || strstr( bones[i].name, "Foot" ) || strstr( bones[i].name, "Toe" ))
		{
			legs++;
			if( lw[i] == 1.0f ) legGait++;
		}
	}
	Check( bomb >= 0 && lw[bomb] == 0.0f, "P13h terror.mdl: the Bomb bone is an upper-body bone" );
	Check( legs == 8 && legGait == 8, "P13h terror.mdl: the 8 leg bones (thigh, calf, foot, toe x 2) are gait bones" );
	// every bone other than Bomb is decided the same as by the old loop (the change is the Bomb bone only)
	bool same = true;
	{
		bool copy = true;
		for( int i = 0; i < hdr->numbones; i++ )
		{
			if( !strcmp( bones[i].name, "Bip01 Spine" )) copy = false;
			else if( bones[i].parent >= 0 && !strcmp( bones[bones[i].parent].name, "Bip01 Pelvis" )) copy = true;
			if( i != bomb && ( copy ? 1.0f : 0.0f ) != lw[i] ) same = false;
		}
	}
	Check( same, "P13h terror.mdl: every bone except Bomb gets the same weight as the old order-based loop (nothing else moved)" );
	gEngfuncs.COM_FreeFile( file );
}

void TestUpperBlendMask( void )
{
	const float gait[6] = { 1, 1, 0, 0, 1, 0 };
	float out[6];
	Check( tf_gait::BlendWeights( true, true, gait, 6, out ) && !memcmp( out, gait, sizeof( gait )), "P13h BlendWeights: a gait blend uses the gait weights" );
	bool ok = tf_gait::BlendWeights( false, true, gait, 6, out );
	for( int i = 0; i < 6; i++ ) ok = ok && out[i] == 1.0f - gait[i];
	Check( ok, "P13h BlendWeights: an upper-body blend on an entity with a gait uses exactly 1 - the gait weights" );
	float untouched[6] = { 7, 7, 7, 7, 7, 7 };
	Check( !tf_gait::BlendWeights( false, false, gait, 6, untouched ) && untouched[0] == 7.0f, "P13h BlendWeights: an upper-body blend on an entity without a gait keeps the default weights (unchanged)" );
	Check( tf_gait::BlendWeights( true, false, gait, 6, out ) && out[0] == 1.0f && out[2] == 0.0f, "P13h BlendWeights: a gait blend uses the gait weights whether or not the entity has a gait sequence now" );
	float sum[6];
	tf_gait::UpperWeights( gait, 6, sum );
	bool comp = true;
	for( int i = 0; i < 6; i++ ) comp = comp && sum[i] + gait[i] == 1.0f;
	Check( comp, "P13h UpperWeights: gait + upper = 1 for every bone (a fading upper blend never touches a leg bone)" );
}

// the two-point sling on the real model
const char *const kPrimaryCodes[] = { "mp7", "awp", "m3", "famas-g2", "aug-a2", "ar-10", "p90", "dragunov" };

int SeqByActivity( const studiohdr_t *hdr, int act )
{
	const mstudioseqdesc_t *seq = (const mstudioseqdesc_t *)( (const byte *)hdr + hdr->seqindex );
	for( int i = 0; i < hdr->numseq; i++ )
		if( seq[i].activity == act ) return i;
	return -1;
}

void TestSlingLive( void )
{
	int len = 0;
	byte *file = gEngfuncs.COM_LoadFile( kPlayerModelPath, 5, &len );
	if( !file )
	{
		g_skipped++;
		gEngfuncs.Con_Printf( "SKIP TestSlingLive: %s is not installed (run scripts\\import-dev-assets.bat)\n", kPlayerModelPath );
		return;
	}
	gEngfuncs.COM_FreeFile( file );
	// the model the local player is drawn with (a separate model_t from the entity's, with the valid animation data)
	model_t *pm = IEngineStudio.SetupPlayerModel( 0 );
	studiohdr_t *phdr = ( pm && pm->type == mod_studio ) ? (studiohdr_t *)IEngineStudio.Mod_Extradata( pm ) : nullptr;
	if( !phdr )
	{
		g_skipped++;
		gEngfuncs.Con_Printf( "SKIP TestSlingLive: the player model could not be loaded\n" );
		return;
	}
	static matrix3x4 ref[MAXSTUDIOBONES];
	int aimSeq = -1, gaitSeq = -1;
	Check( g_StudioRenderer.StudioPoseReference( pm, ref, &aimSeq, &gaitSeq ), "P13h terror.mdl: the reference pose (ref_aim_onehanded + idle1) poses with the shared CStudioBoneSetup" );
	const char *why = "";
	const tf_back_fit::SlingAnchors a = tf_back_fit::FindSlingAnchors( phdr, ref, Vector( 0, 0, 0 ), 0.0f, &why );
	gEngfuncs.Con_Printf( "  FindSlingAnchors: %s\n", why );
	const mstudiobone_t *bones = (const mstudiobone_t *)( (const byte *)phdr + phdr->boneindex );
	Check( a.valid && !strcmp( bones[a.stock.bone].name, "Bip01 Pelvis" ), "P13h FindSlingAnchors: the stock anchor is on Bip01 Pelvis" );
	Check( a.valid && ( !strcmp( bones[a.blade.bone].name, "Bip01 Spine2" ) || !strcmp( bones[a.blade.bone].name, "Bip01 Spine3" )), "P13h FindSlingAnchors: the blade anchor is on Bip01 Spine2 or Spine3" );
	if( !a.valid )
		return;
	{
		// both anchors inside their windows (torso frame: hip - 7 .. hip, |R| <= 2; shoulder - 8 .. shoulder, R 4 .. 9)
		const tf_back_fit::Frame f = tf_back_fit::TorsoFrame( a, ref );
		const Vector S = ref[a.stock.bone].VectorTransform( a.stock.local ) - f.o, B = ref[a.blade.bone].VectorTransform( a.blade.local ) - f.o;
		float y0 = 0.0f;
		const int sp[3] = { a.b.spine1, a.b.spine2, a.b.spine3 };
		int ny = 0;
		for( int k = 0; k < 3; k++ ) if( sp[k] >= 0 ) { const Vector d = ref[sp[k]].GetOrigin() - f.o; y0 += d.x * f.y.x + d.y * f.y.y + d.z * f.y.z; ny++; }
		y0 /= ny;
		const float sz = S.x * f.z.x + S.y * f.z.y + S.z * f.z.z, sR = -( S.x * f.y.x + S.y * f.y.y + S.z * f.y.z - y0 );
		const float bz = B.x * f.z.x + B.y * f.z.y + B.z * f.z.z, bR = -( B.x * f.y.x + B.y * f.y.y + B.z * f.y.z - y0 );
		float shoulder = -1e9f;
		for( int k = 0; k < 2; k++ ) { const Vector d = ref[a.b.clavicle[k]].GetOrigin() - f.o; shoulder = fmaxf( shoulder, d.x * f.z.x + d.y * f.z.y + d.z * f.z.z ); }
		gEngfuncs.Con_Printf( "  anchors: stock z=%.1f R=%.1f (hip 0), blade z=%.1f R=%.1f (shoulder %.1f)\n", sz, sR, bz, bR, shoulder );
		Check( sz >= -7.01f && sz <= 0.01f && fabsf( sR ) <= 2.01f, "P13h FindSlingAnchors: the stock anchor lies in T hip-7..hip and |R| <= 2" );
		Check( bz >= shoulder - 8.01f && bz <= shoulder + 0.01f && bR >= 3.99f && bR <= 9.01f, "P13h FindSlingAnchors: the blade anchor lies in T shoulder-8..shoulder and R 4..9" );
	}

	// the shown poses: upper-body and gait sequence + cycle
	struct Pose { const char *name; const char *aim; int gaitAct; float cycles[5]; int n; };
	const Pose poses[] = {
		{ "idle", "ref_aim_onehanded", ACT_IDLE, { 0.0f, 0, 0, 0, 0 }, 1 },
		{ "walk", "ref_aim_onehanded", ACT_WALK, { 0.0f, 0.33f, 0.66f, 0, 0 }, 3 },
		{ "run", "ref_aim_onehanded", ACT_RUN, { 0.0f, 0.2f, 0.4f, 0.6f, 0.8f }, 5 },
		{ "crouch", "crouch_aim_onehanded", ACT_CROUCHIDLE, { 0.0f, 0, 0, 0, 0 }, 1 },
		{ "crouchwalk", "crouch_aim_onehanded", ACT_CROUCH, { 0.0f, 0.33f, 0.66f, 0, 0 }, 3 },
		{ "jump", "ref_aim_onehanded", ACT_HOP, { 0.0f, 0.3f, 0.6f, 0, 0 }, 3 },
	};

	// the weapons: own vertices from sequence 0
	bool allRef = true, allShown = true;
	tf_back_weapon::SlingRow rows[8];
	int nRows = 0;
	for( const char *code : kPrimaryCodes )
	{
		const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindByCode( code );
		char path[96];
		snprintf( path, sizeof( path ), "models/weapons/%s/p_%s.mdl", code, code );
		int wi = 0;
		model_t *wm = gEngfuncs.CL_LoadModel( path, &wi );
		studiohdr_t *whdr = wm ? (studiohdr_t *)IEngineStudio.Mod_Extradata( wm ) : nullptr;
		if( !we || !whdr )
		{
			g_skipped++;
			gEngfuncs.Con_Printf( "SKIP TestSlingLive %s: %s is not installed\n", code, path );
			continue;
		}
		static matrix3x4 wb[MAXSTUDIOBONES];
		static float own[40000 * 3];
		g_StudioRenderer.StudioPoseSequence0( wm, wb );
		tf_back_fit::Frame id;
		id.o = Vector( 0, 0, 0 ); id.x = Vector( 1, 0, 0 ); id.y = Vector( 0, 1, 0 ); id.z = Vector( 0, 0, 1 );
		const int n = tf_back_fit::SkinFrame( whdr, wb, id, own, 40000 );
		const tf_back_fit::WeaponAxes ax = tf_back_fit::ComputeWeaponAxes( own, n );
		char msg[200];
		snprintf( msg, sizeof( msg ), "P13h %s: the p_ model has valid principal axes", code );
		Check( ax.valid, msg );
		if( !ax.valid ) continue;

		tf_back_fit::PoseCtx *refCtx = tf_back_fit::CreatePoseCtx( phdr, ref, a );
		tf_back_fit::SolveParams sp;
		sp.origin = Vector( 0, 0, 0 ); sp.yawDeg = 0.0f; sp.gapTarget = tf_back_fit::kGapTarget; sp.headMargin = 4.0f; sp.kneeMargin = 2.0f;
		tf_back_fit::Metrics m;
		const tf_back_weapon::SlingRow row = tf_back_fit::SolveSling( we->weaponId, refCtx, ax, own, n, sp, &m );
		rows[nRows++] = row;
		// the solver is a pure function: a second run (any order) gives the same row
		tf_back_fit::Metrics m2;
		const tf_back_weapon::SlingRow row2 = tf_back_fit::SolveSling( we->weaponId, refCtx, ax, own, n, sp, &m2 );
		const float thin = ax.tMax - ax.tMin;
		gEngfuncs.Con_Printf( "TFBACK fit %s ref: row { %.1f, %.1f, %s, %.1f } gapMin %.2f med %.2f p90 %.2f stock %.2f blade %.2f depth %.2f (thin %.1f) lean %.1f tipR %.1f stockR %.1f top-head %+.1f bottom-knee %+.1f head %+.2f arm %.2f leg %.2f relief %.2f\n",
			code, row.bladeShift, row.slide, row.flipLong ? "true" : "false", row.rollDeg, m.gapMin, m.gapMed, m.gapP90, m.stockGapMin, m.bladeGapMin, m.depth, thin, m.leanDeg, m.tipR, m.stockR, m.topHead, m.bottomKnee, m.headClip, m.armClip, m.legClip, m.relief );
		snprintf( msg, sizeof( msg ), "P13h %s: SolveSling is deterministic (the order check: identical rows)", code );
		Check( row2.slide == row.slide && row2.bladeShift == row.bladeShift && row2.rollDeg == row.rollDeg && row2.flipLong == row.flipLong && m2.gapP90 == m.gapP90, msg );
		const bool refOk = m.valid && m.stockGapMin >= 0.25f && m.stockGapMin <= 0.75f && m.bladeGapMin >= 0.25f && m.bladeGapMin <= 0.75f && m.gapMed <= 2.0f && m.gapP90 <= 4.0f + fmaxf( 0.0f, m.relief - 2.0f )
			&& m.depth <= thin + 0.5f && m.leanDeg >= 8.0f && m.leanDeg <= 25.0f && m.tipR >= 4.0f && m.tipR <= 13.0f && m.stockR >= -2.0f && m.stockR <= 3.0f && m.armClip <= 0.5f && m.headClip >= -0.5f;
		snprintf( msg, sizeof( msg ), "P13h %s: the reference pose meets the section 3.4 criteria", code );
		CheckKnownFail( refOk, msg );
		allRef = allRef && refOk;

		// the shown poses, with the reference row
		bool shown = true;
		for( const Pose &p : poses )
		{
			int aim = -1;
			const mstudioseqdesc_t *seq = (const mstudioseqdesc_t *)( (const byte *)phdr + phdr->seqindex );
			for( int i = 0; i < phdr->numseq; i++ ) if( !Q_stricmp( seq[i].label, p.aim )) { aim = i; break; }
			const int gait = SeqByActivity( phdr, p.gaitAct );
			if( aim < 0 || gait < 0 ) { shown = false; gEngfuncs.Con_Printf( "  pose %s: sequence missing\n", p.name ); continue; }
			for( int k = 0; k < p.n; k++ )
			{
				static matrix3x4 pb[MAXSTUDIOBONES];
				g_StudioRenderer.StudioPoseLayers( pm, pb, aim, 0.0f, gait, p.cycles[k] );
				tf_back_fit::PoseCtx *c = tf_back_fit::CreatePoseCtx( phdr, pb, a );
				const tf_back_fit::Metrics pm2 = tf_back_fit::MeasureSling( c, ax, own, n, row, sp.gapTarget );
				tf_back_fit::DestroyPoseCtx( c );
				const bool crouched = p.gaitAct == ACT_CROUCHIDLE || p.gaitAct == ACT_CROUCH;
				const bool ok = pm2.valid && pm2.gapMin >= -0.5f && pm2.gapMed <= 2.5f && pm2.gapP90 <= 5.0f + fmaxf( 0.0f, pm2.relief - 2.0f ) && pm2.stockGapMin >= 0.0f && pm2.stockGapMin <= 1.25f
					&& pm2.bladeGapMin >= 0.0f && pm2.bladeGapMin <= 1.25f && pm2.headClip >= -0.5f && pm2.armClip <= 0.5f && pm2.legClip <= ( crouched ? 6.5f : 0.5f );
				gEngfuncs.Con_Printf( "TFBACK fit %s %s[%d]: gapMin %.2f med %.2f p90 %.2f stock %.2f blade %.2f head %+.2f arm %.2f leg %.2f %s\n", code, p.name, k, pm2.gapMin, pm2.gapMed, pm2.gapP90, pm2.stockGapMin, pm2.bladeGapMin, pm2.headClip, pm2.armClip, pm2.legClip, ok ? "ok" : "FAIL" );
				shown = shown && ok;
			}
		}
		snprintf( msg, sizeof( msg ), "P13h %s: every shown pose (idle, walk x3, run x5, crouch, crouch-walk x3, jump x3) meets the section 3.4 criteria", code );
		CheckKnownFail( shown, msg );
		allShown = allShown && shown;
		tf_back_fit::DestroyPoseCtx( refCtx );
	}
	CheckKnownFail( allRef && allShown, "P13h TestSlingLive: all eight primaries meet the reference and shown-pose criteria" );
}

void PlayerAnimSelfTest_f( void )
{
	g_passed = g_failed = g_skipped = g_known = 0;
	TestClassRows();
	TestResolve();
	TestPickGait();
	TestTorsoYawBlend();
	TestScopedAim();
	TestSubmachineGunRow();
	TestModelSequences();
	TestBackAnchor();
	TestReloadPoseClasses();
	TestReloadRate();
	TestReloadPoseSimulation();
	TestReloadRateLive();
	TestStairHull();
	TestReloadStanceSwap();
	TestGaitMask();
	TestUpperBlendMask();
	TestSlingLive();
	gEngfuncs.Con_Printf( "tf_player_anim_selftest: %d passed, %d failed, %d skipped, %d known-fail (P13i)\n", g_passed, g_failed, g_skipped, g_known );
}
}

void TF_PlayerAnim_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_player_anim_selftest", PlayerAnimSelfTest_f );
}

#endif // TF_DEV_TESTS
