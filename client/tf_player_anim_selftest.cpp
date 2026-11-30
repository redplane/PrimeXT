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
int g_passed, g_failed, g_skipped;
typedef CWeaponPredictingContext::PlayerState State;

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

void PlayerAnimSelfTest_f( void )
{
	g_passed = g_failed = g_skipped = 0;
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
	gEngfuncs.Con_Printf( "tf_player_anim_selftest: %d passed, %d failed, %d skipped\n", g_passed, g_failed, g_skipped );
}
}

void TF_PlayerAnim_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_player_anim_selftest", PlayerAnimSelfTest_f );
}

#endif // TF_DEV_TESTS
