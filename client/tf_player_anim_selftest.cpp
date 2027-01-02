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
#include "weapons/mp5.h"
#include "weapons/tmp.h"
#include "weapons/deagle.h"
#include "weapons/fiveseven.h"
#include "weapons/beretta_m9.h"
#include "weapons/p228.h"
#include "weapons/galil.h"
#include "weapons/ump45.h"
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
#include "weapons/aug_a3.h"
#include "weapons/ar10.h"
#include "weapons/ak47.h"
#include "weapons/mac10.h"
#include "weapons/sg552.h"
#include "weapons/m4a1.h"
#include "weapons/scout.h"
#include "weapons/c4.h"
#include "weapons/m61.h"
#include "weapons/flashbang.h"
#include "weapons/knife.h"
#include "weapons/ballistic_shield.h"
#include "weapons/tf_dev_melee.h"
#include "weapons/tf_dev_grenade.h"
#include "weapons/tf_dev_meter.h"
#include "weapons/xm1014.h"
#include "weapons/serbu.h"
#include "weapons/glock18.h"
#include "npc/tf_npc_player.h"
#include "../server/activity.h"
#include <math.h>
#include <stdarg.h>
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
	Check( IsSet( ForClass( WeaponClass::MarksmanRifle ), "carbine", "rifle", true ), "ForClass( MarksmanRifle ) = { carbine, rifle, reload } (P14x phase 2)" );
	Check( IsSet( ForClass( WeaponClass::SniperRifle ), "ak47", "rifle", true ), "ForClass( SniperRifle ) = { ak47, rifle, reload }" );
	Check( ForClass( WeaponClass::Pistol ) == nullptr && ForClass( WeaponClass::Shotgun ) == nullptr, "ForClass( Pistol ) and ( Shotgun ) = nullptr (they keep onehanded / shotgun)" );
	Check( ForClass( (WeaponClass)99 ) == nullptr, "ForClass( out of range ) = nullptr" );
	Check( SetOfId( WEAPON_FAMASG2 ) && SetOfId( WEAPON_AUGA3 ) && SetOfId( WEAPON_AWP ) && SetOfId( WEAPON_AR10 ), "registry: FAMAS, AUG, AWP and AR-10 have a set" );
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
	Check( PickGait( false, 59.9f, 0 ) == Gait::Walk && PickGait( false, 60.0f, 0 ) == Gait::Walk, "PickGait: 59.9 and 60 -> Walk (real speeds)" );
	Check( PickGait( false, 75.1f, 0 ) == Gait::Run && PickGait( false, 147.5f, 0 ) == Gait::Run, "PickGait: 75.1 and 147.5 -> Run" );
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

template<class T> void CheckScoped( const char *name, int weaponId, float zoomFov, const char *hip = "ak47", tf_weapon_attach::ItemId optic = tf_weapon_attach::ItemId::None )
{
	State st = State();
	T w( std::make_unique<CClientWeaponLayerImpl>( st ));
	if( optic != tf_weapon_attach::ItemId::None )
	{
		tf_weapon_attach::Mounted m;	// P15de.1: the Scout and the AUG A3 zoom through a mounted optic
		m.item[0] = optic;
		w.SetAttachments( m );
	}
	char msg[160];
	snprintf( msg, sizeof( msg ), "%s: FOV 0, no resume -> not aiming scoped, %s (deploy ext 'bow' ignored)", name, hip );
	Check( w.m_iId == weaponId && !w.IsAimingScoped() && !strcmp( w.PlayerAnimExtension( "bow" ), hip ), msg );
	st.fov = zoomFov;
	snprintf( msg, sizeof( msg ), "%s: zoomed (FOV %.0f) -> aiming scoped, rifle", name, zoomFov );
	Check( w.IsAimingScoped() && !strcmp( w.PlayerAnimExtension( "bow" ), "rifle" ), msg );
	st.fov = 0.0f;
	w.m_fResumeZoom = 1;
	snprintf( msg, sizeof( msg ), "%s: FOV 0 with the resume pending -> still aiming scoped (rifle)", name );
	Check( w.IsAimingScoped() && !strcmp( w.PlayerAnimExtension( "mp5" ), "rifle" ), msg );
	st.fov = zoomFov;
	w.Holster();
	snprintf( msg, sizeof( msg ), "%s: Holster() -> FOV 0, resume 0, not aiming scoped, %s", name, hip );
	Check( !w.IsAimingScoped() && st.fov == 0.0f && !strcmp( w.PlayerAnimExtension( "mp5" ), hip ), msg );
}

void TestScopedAim( void )
{
	CheckScoped<CScoutWeaponContext>( "Scout + 8x", WEAPON_SCOUT, 40.0f, "ak47", tf_weapon_attach::ItemId::Scope8x );	// P15dd.3: the AWP has no scope of its own (its ACOG zoom is in the scope self-test)
	CheckScoped<CAR10WeaponContext>( "AR-10 + ACOG", WEAPON_AR10, 55.0f, "ak47", tf_weapon_attach::ItemId::Acog );	// P15df.2: the AR-10 zooms through an optic
	CheckScoped<CAugA3WeaponContext>( "AUG + ACOG", WEAPON_AUGA3, 55.0f, "carbine", tf_weapon_attach::ItemId::Acog );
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
		{ "AUG", "carbine", AUGA3_RELOAD_TIME }, { "AR-10", "ak47", AR10_RELOAD_TIME }, { "Dragunov", "ak47", DRAGUNOV_RELOAD_TIME }, { "AK-47", "ak47", AK47_RELOAD_TIME }, { "MAC-10", "onehanded", MAC10_RELOAD_TIME }, { "TMP", "onehanded", TMP_RELOAD_TIME }, { "UMP-45", "mp5", UMP45_RELOAD_TIME }, { "FIVE SEVEN", "onehanded", FIVESEVEN_RELOAD_TIME }, { "BERETTA M9", "onehanded", BERETTAM9_RELOAD_TIME }, { "P228", "onehanded", P228_RELOAD_TIME }, { "Desert Eagle", "onehanded", DEAGLE_RELOAD_TIME }, { "Galil", "ak47", GALIL_RELOAD_TIME }, { "M4A1", "ak47", M4A1_RELOAD_TIME }, { "Scout", "ak47", SCOUT_RELOAD_TIME }, { "MP7", "mp5", MP7_RELOAD_TIME }, { "P90", "carbine", P90_RELOAD_TIME },
		{ "M3 (one shell)", "shotgun", M3_START_RELOAD_ANIM_TIME + M3_INSERT_ANIM_TIME + M3_END_RELOAD_ANIM_TIME } };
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

// P15cc.6: AimPitchBlend (the pitch column of the CS player models: 255 = down) and a guard on the installed rigs
void TestAimPitchBlend( void )
{
	Check( AimPitchBlend( -89.0f ) == 0 && AimPitchBlend( -45.0f ) == 0, "AimPitchBlend( -89 ) and ( -45 ) = 0 (looking up, full)" );
	Check( AimPitchBlend( 89.0f ) == 255 && AimPitchBlend( 45.0f ) == 255, "AimPitchBlend( 89 ) and ( 45 ) = 255 (looking down, full)" );
	Check( Near1( AimPitchBlend( 0.0f ), 127 ), "AimPitchBlend( 0 ) = 127 or 128 (level)" );
	Check( Near1( AimPitchBlend( 22.5f ), 191 ) && Near1( AimPitchBlend( -22.5f ), 64 ), "AimPitchBlend( 22.5 ) = 191 and ( -22.5 ) = 64 (+-1)" );
	bool mono = true;
	for( int d = -90; d < 90; d++ )
		if( AimPitchBlend( (float)d + 1.0f ) < AimPitchBlend( (float)d )) mono = false;
	Check( mono, "AimPitchBlend never decreases from -90 to 90 (looking further down never draws further up)" );
	volatile float zero = 0.0f;
	float nan = zero / zero;
	volatile float one = 1.0f;
	Check( AimPitchBlend( nan ) == AimPitchBlend( 0.0f ), "AimPitchBlend( NaN ) = the level value" );
	Check( AimPitchBlend( one / zero ) == 255 && AimPitchBlend( -one / zero ) == 0, "AimPitchBlend( +inf ) = 255, ( -inf ) = 0" );

	const char *const paths[] = { "models/player/terror/terror.mdl", "models/player/sas/sas.mdl", "models/player/vip/vip.mdl", "models/npc/zombie/zombie.mdl" };
	for( const char *path : paths )
	{
		int len = 0;
		byte *file = gEngfuncs.COM_LoadFile( path, 5, &len );
		if( !file )
		{
			g_skipped++;
			gEngfuncs.Con_Printf( "SKIP TestAimPitchBlend: %s is not installed\n", path );
			continue;
		}
		const studiohdr_t *hdr = (const studiohdr_t *)file;
		const mstudioseqdesc_t *seq = (const mstudioseqdesc_t *)( file + hdr->seqindex );
		const int i = FindSeq( hdr, "ref_aim_carbine" );
		char msg[128];
		snprintf( msg, sizeof( msg ), "%s: ref_aim_carbine blend axis 0 is XR -90..90 (the rig AimPitchBlend is made for)", path );
		Check( i >= 0 && ( seq[i].blendtype[0] & STUDIO_TYPES ) == STUDIO_XR && seq[i].blendstart[0] == -90.0f && seq[i].blendend[0] == 90.0f, msg );
		gEngfuncs.COM_FreeFile( file );
	}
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
	const char *const c4set[] = { "c4" };
	Check( AllExist( hdr, two, 2, c4set, 1 ), "terror.mdl (P15d): {ref,crouch} x {aim,shoot} x c4 all exist (the C4 hold; it never reloads)" );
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
const char *const kPrimaryCodes[] = { "mp-7", "awp", "m-3", "famas-g2", "aug-a3", "ar-10", "p-90", "dragunov", "ak-47", "mac-10", "xm-1014", "m4a1", "scout" };	// P15ap: the Scout joins the penetration check	// P15ao: the M4A1 joins the penetration check ("sg-552" was tried (Q-M9) and fails its P15q back placement: reported, not re-tuned here)	// P15an: the MAC-10 code is mac-10	// P15u: the AK-47 code is ak-47

int SeqByActivity( const studiohdr_t *hdr, int act )
{
	const mstudioseqdesc_t *seq = (const mstudioseqdesc_t *)( (const byte *)hdr + hdr->seqindex );
	for( int i = 0; i < hdr->numseq; i++ )
		if( seq[i].activity == act ) return i;
	return -1;
}

// P13i: ALERT prints its text verbatim (it used to pass the formatted text to Con_Printf as a format again)
static char g_alertCapture[512];
static void CaptureCon( const char *fmt, ... )
{
	va_list args;
	va_start( args, fmt );
	vsnprintf( g_alertCapture, sizeof( g_alertCapture ), fmt, args );
	va_end( args );
}

void TestAlertVerbatim( void )
{
	void ( *saved )( const char *, ... ) = gEngfuncs.Con_Printf;
	gEngfuncs.Con_Printf = CaptureCon;
	g_alertCapture[0] = 0;
	ALERT( at_console, "lit %%d %%s 100%% done contact=%.0f%%", 43.0f );
	const bool plain = !strcmp( g_alertCapture, "lit %d %s 100% done contact=43%" );
	g_alertCapture[0] = 0;
	ALERT( at_warning, "w %%d" );
	const bool warn = !strcmp( g_alertCapture, "^3Warning:^7 w %d" );
	g_alertCapture[0] = 0;
	ALERT( at_error, "e %%s" );
	const bool err = !strcmp( g_alertCapture, "^1Error:^7 e %s" );
	gEngfuncs.Con_Printf = saved;
	Check( plain, "P13i ALERT: a message with %d, %s and % in its text prints verbatim (console level)" );
	Check( warn && err, "P13i ALERT: the warning and error levels print their text verbatim too" );
}

// P13j: the only hard check of the back weapon: no visible penetration. Each primary's p_ model on the Bomb bone with its Placement row, against the skinned triangles of the torso, the head and
// the right arm, in idle, run, crouch, crouch-walk and jump (USP in hand): gapMin >= -1.0 u.
static bool ModelFileExists( const char *path )
{
	int len = 0;
	byte *f = gEngfuncs.COM_LoadFile( path, 5, &len );
	if( !f )
		return false;
	gEngfuncs.COM_FreeFile( f );
	return true;
}

static float g_worstGap = 99.0f;	// the smallest gap of the last BackPenetrationFor run (tf_dev_backcorr_eval prints it)

// `strictIdle`: the standing-idle gap and flat-side checks (P13j2) apply. They measure how closely a row lies on the back of terror.mdl, the model the rows were tuned on; another model (sas.mdl)
// has a different back, so there they are information only and the hard check (no visible penetration, gapMin >= -1.0 u) is the one that counts.
static void BackPenetrationFor( model_t *pm, const char *label, bool strictIdle )
{
	studiohdr_t *phdr = ( pm && pm->type == mod_studio ) ? (studiohdr_t *)IEngineStudio.Mod_Extradata( pm ) : nullptr;
	const int bomb = phdr ? TF_BackWeapon_FindAnchorBone( phdr, nullptr ) : -1;
	if( !phdr || bomb < 0 )
	{
		g_skipped++;
		gEngfuncs.Con_Printf( "SKIP TestBackPenetration %s: the player model or its anchor bone could not be loaded\n", label );
		return;
	}
	gEngfuncs.Con_Printf( "TFBACK pen model %s: %s\n", label, pm->name );
	struct Pose { const char *name; const char *aim; Gait gait; float cycle; };
	const Pose poses[] = {
		{ "idle", "ref_aim_onehanded", Gait::Idle, 0.0f },
		{ "run", "ref_aim_onehanded", Gait::Run, 0.4f },
		{ "crouch", "crouch_aim_onehanded", Gait::CrouchIdle, 0.0f },
		{ "crouch-walk", "crouch_aim_onehanded", Gait::CrouchMove, 0.33f },
		{ "jump", "ref_aim_onehanded", Gait::Jump, 0.3f },
	};
	const mstudioseqdesc_t *seqs = (const mstudioseqdesc_t *)( (const byte *)phdr + phdr->seqindex );
	static matrix3x4 pb[MAXSTUDIOBONES], wb[MAXSTUDIOBONES], gb[MAXSTUDIOBONES];
	static float body[40000 * 3], gun[40000 * 3];
	static int bodyBone[40000];
	bool all = true;
	for( const char *code : kPrimaryCodes )
	{
		const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindByCode( code );
		char path[96];
		snprintf( path, sizeof( path ), "models/weapons/%s/p_%s.mdl", code, code );
		int wi = 0;
		model_t *wm = gEngfuncs.CL_LoadModel( path, &wi );
		studiohdr_t *whdr = wm ? (studiohdr_t *)IEngineStudio.Mod_Extradata( wm ) : nullptr;
		if( !we || !whdr || !g_StudioRenderer.StudioPoseSequence0( wm, wb ))
		{
			g_skipped++;
			gEngfuncs.Con_Printf( "SKIP TestBackPenetration %s: %s is not installed\n", code, path );
			continue;
		}
		const tf_back_weapon::Placement &row = tf_back_weapon::PlacementFor( we->weaponId, 0 );
		bool ok = true;
		for( const Pose &p : poses )
		{
			int aim = -1, gait = -1;
			for( int i = 0; i < phdr->numseq; i++ )
			{
				if( aim < 0 && !Q_stricmp( seqs[i].label, p.aim )) aim = i;
				if( gait < 0 && seqs[i].activity == GaitActivity( p.gait )) gait = i;
			}
			if( aim < 0 || gait < 0 || !g_StudioRenderer.StudioPoseLayers( pm, pb, aim, 0.0f, gait, p.cycle ))
			{
				ok = false;
				gEngfuncs.Con_Printf( "  pose %s could not be posed\n", p.name );
				continue;
			}
			const matrix3x4 placement( Vector( row.origin[0], row.origin[1], row.origin[2] ), Vector( row.angles[0], row.angles[1], row.angles[2] ), Vector( 1.0f, 1.0f, 1.0f ));
			matrix3x4 anchor = pb[bomb];
			TF_BackWeapon_ResolveAnchor( phdr, pb, pm->name, anchor, nullptr );	// P15c: the virtual Bomb on a model without one (sas.mdl)
			const matrix3x4 root = anchor.ConcatTransforms( placement );
			for( int i = 0; i < whdr->numbones; i++ ) gb[i] = root.ConcatTransforms( wb[i] );
			const int nb = tf_back_fit::SkinPlayerFrame( phdr, pb, Vector( 0, 0, 0 ), 0.0f, body, 40000, 0, bodyBone );
			const int nw = tf_back_fit::SkinPlayerFrame( whdr, gb, Vector( 0, 0, 0 ), 0.0f, gun, 40000 );
			float gap[3] = { 99.0f, 99.0f, 99.0f };
			const tf_back_fit::BodyRegion regions[3] = { tf_back_fit::BodyRegion::Torso, tf_back_fit::BodyRegion::Head, tf_back_fit::BodyRegion::RightArm };
			for( int r = 0; r < 3; r++ )
			{
				tf_back_fit::Surface surf;
				if( tf_back_fit::BuildRegionSurface( phdr, body, nb, bodyBone, regions[r], surf ))
					gap[r] = tf_back_fit::PenetrationGapMin( surf, gun, nw );
			}
			g_worstGap = fminf( g_worstGap, fminf( gap[0], fminf( gap[1], gap[2] )));
			const bool good = gap[0] >= -1.0f && gap[1] >= -1.0f && gap[2] >= -1.0f;
			gEngfuncs.Con_Printf( "TFBACK pen %s %s %s: torso %.2f head %.2f rightArm %.2f %s\n", label, code, p.name, gap[0], gap[1], gap[2], good ? "ok" : "PENETRATES" );
			ok = ok && good;
			if( !strcmp( p.name, "idle" ))
			{
				// P13j2: standing idle is the view that matters: the gun lies against the back. Nearest gap 0 to 1.0 u, the gun's flat side (thin axis) within 10 degrees of the back's normal under it;
				// the mean gap over the gun's torso-overlapping part is information only
				tf_back_fit::Surface torso;
				float nrm[3];
				int cells = 0;
				float flat = 99.0f, mean = 99.0f;
				if( tf_back_fit::BuildRegionSurface( phdr, body, nb, bodyBone, tf_back_fit::BodyRegion::Torso, torso ))
				{
					mean = tf_back_fit::MeanGapOverlap( torso, gun, nw, &cells );
					if( tf_back_fit::FootprintNormal( torso, gun, nw, nrm ))
					{
						static float ownv[40000 * 3];
						tf_back_fit::Frame idf;
						idf.o = Vector( 0, 0, 0 ); idf.x = Vector( 1, 0, 0 ); idf.y = Vector( 0, 1, 0 ); idf.z = Vector( 0, 0, 1 );
						const int no = tf_back_fit::SkinFrame( whdr, wb, idf, ownv, 40000 );
						const tf_back_fit::WeaponAxes ax = tf_back_fit::ComputeWeaponAxes( ownv, no );
						if( ax.valid )
						{
							const Vector t = root.VectorRotate( ax.t );
							flat = acosf( fminf( 1.0f, fabsf( t.x * nrm[0] + t.y * nrm[1] + t.z * nrm[2] ))) * 180.0f / 3.14159265f;
						}
					}
				}
				gEngfuncs.Con_Printf( "TFBACK idle %s %s: nearest gap %.2f, mean gap over %d overlapping cells %.2f (info), flat side %.1f degrees off the back\n", label, code, gap[0], cells, mean, flat );
				char m2[200];
				snprintf( m2, sizeof( m2 ), "P13j2 %s %s: standing idle, the nearest gap to the torso is 0 to 1.0 u", label, code );
				if( strictIdle ) Check( gap[0] >= 0.0f && gap[0] <= 1.0f, m2 );
				snprintf( m2, sizeof( m2 ), "P13j2 %s %s: standing idle, the gun's flat side is within 10 degrees of the back", label, code );
				if( strictIdle ) Check( flat <= 10.0f, m2 );
			}
		}
		char msg[160];
		snprintf( msg, sizeof( msg ), "P13j %s %s: gapMin >= -1.0 against the torso, head and right arm in idle, run, crouch, crouch-walk and jump", label, code );
		Check( ok, msg );
		all = all && ok;
	}
	char msg2[160];
	snprintf( msg2, sizeof( msg2 ), "P13j TestBackPenetration %s: all primaries, five poses, no visible penetration", label );
	Check( all, msg2 );
}

// P13j + P15c: the local player's model, and the other of the two player models (sas.mdl or terror.mdl) loaded by name
// P15u: SpeckBones marks a bone whose vertices all lie within kSpeckSize (a bone-anchor triangle), never a real part, never an unused bone
void TestSpeckBones( void )
{
	const Vector verts[] = { Vector( 0, 0, 0 ), Vector( 0.001f, 0, 0 ), Vector( 0, 0.001f, 0 ),	// bone 1: a 0.001 u anchor triangle
		Vector( -50, 0, 55 ), Vector( -20, 2, 57 ), Vector( -30, -3, 54 ),	// bone 2: the gun
		Vector( -40, 0, 55 ), Vector( -40, 0, 55.04f ) };	// bone 3: two vertices 0.04 u apart, still a speck
	const byte vinfo[] = { 1, 1, 1, 2, 2, 2, 3, 3 };
	bool speck[MAXSTUDIOBONES];
	tf_back_fit::SpeckBones( verts, vinfo, 8, speck );
	Check( speck[1] && !speck[2] && speck[3] && !speck[0] && !speck[4], "P15u SpeckBones: an anchor triangle bone and a 0.04 u bone are specks; the gun bone and unused bones are not" );
	const Vector big[] = { Vector( 0, 0, 0 ), Vector( 0.06f, 0, 0 ) };
	const byte one[] = { 5, 5 };
	tf_back_fit::SpeckBones( big, one, 2, speck );
	Check( !speck[5], "P15u SpeckBones: a bone spanning 0.06 u (above kSpeckSize 0.05) is a real part" );
	tf_back_fit::SpeckBones( nullptr, nullptr, 0, speck );
	Check( !speck[1] && !speck[5], "P15u SpeckBones: no vertices -> no specks" );
}

void TestBackPenetration( void )
{
	int len = 0;
	byte *file = gEngfuncs.COM_LoadFile( kPlayerModelPath, 5, &len );
	if( !file )
	{
		g_skipped++;
		gEngfuncs.Con_Printf( "SKIP TestBackPenetration: %s is not installed (run scripts\\import-dev-assets.bat)\n", kPlayerModelPath );
		return;
	}
	gEngfuncs.COM_FreeFile( file );
	// the model the local player is drawn with, loaded by name from the player's model key. IEngineStudio.SetupPlayerModel( 0 ) is not called from a console
	// command: with no local player model yet (no map up) the engine reads RI.currententity->model, which is null outside rendering, and crashes (P13h bug,
	// found in a P15o phase D self-test run started before the level loaded)
	char key[64] = "";
	cl_entity_t *lp = gEngfuncs.GetLocalPlayer();
	player_info_s *pinfo = ( lp && lp->index > 0 ) ? IEngineStudio.PlayerInfo( lp->index - 1 ) : nullptr;
	if( pinfo )
	{
		Q_strncpy( key, pinfo->model, sizeof( key ));
		key[sizeof( key ) - 1] = 0;
	}
	if( !key[0] || strchr( key, '/' ) || strchr( key, '\\' ) || strstr( key, ".." ))
	{
		g_skipped++;
		gEngfuncs.Con_Printf( "SKIP TestBackPenetration: needs a running map with the local player\n" );
		return;
	}
	char localPath[128];
	snprintf( localPath, sizeof( localPath ), "models/player/%s/%s.mdl", key, key );
	if( !ModelFileExists( localPath ))
	{
		g_skipped++;
		gEngfuncs.Con_Printf( "SKIP TestBackPenetration: %s is not installed (run scripts\\import-dev-assets.bat)\n", localPath );
		return;
	}
	int localIdx = 0;
	model_t *pm = gEngfuncs.CL_LoadModel( localPath, &localIdx );
	const bool localIsSas = strstr( localPath, "/sas/" ) != nullptr;
	BackPenetrationFor( pm, "player", !localIsSas );
	const char *otherPath = localIsSas ? kPlayerModelPath : "models/player/sas/sas.mdl";
	if( ModelFileExists( otherPath ) )
	{
		int idx = 0;
		model_t *om = gEngfuncs.CL_LoadModel( otherPath, &idx );
		BackPenetrationFor( om, localIsSas ? "terror" : "sas", localIsSas );
	}
	else
	{
		g_skipped++;
		gEngfuncs.Con_Printf( "SKIP TestBackPenetration: %s is not installed (run scripts\\import-dev-assets.bat)\n", otherPath );
	}
}

// P15c: poses a player model in standing idle (the pose TestBackPenetration uses first)
static bool PoseIdle( model_t *m, matrix3x4 *out )
{
	studiohdr_t *h = ( m && m->type == mod_studio ) ? (studiohdr_t *)IEngineStudio.Mod_Extradata( m ) : nullptr;
	if( !h )
		return false;
	const mstudioseqdesc_t *seqs = (const mstudioseqdesc_t *)( (const byte *)h + h->seqindex );
	int aim = -1, gait = -1;
	for( int i = 0; i < h->numseq; i++ )
	{
		if( aim < 0 && !Q_stricmp( seqs[i].label, "ref_aim_onehanded" )) aim = i;
		if( gait < 0 && seqs[i].activity == GaitActivity( Gait::Idle )) gait = i;
	}
	return aim >= 0 && gait >= 0 && g_StudioRenderer.StudioPoseLayers( m, out, aim, 0.0f, gait, 0.0f );
}

// P15c D6: the virtual Bomb. Pure compose (fixed cases, 1e-4, and against matrix3x4::ConcatTransforms), then live on the two models.
void TestVirtualBombAnchor( void )
{
	using tf_back_weapon::VirtualBombFromSpine2;
	auto same = []( const float a[4][3], const float b[4][3] ) { for( int i = 0; i < 4; i++ ) for( int k = 0; k < 3; k++ ) if( fabsf( a[i][k] - b[i][k] ) > 1e-4f ) return false; return true; };
	const float ident[4][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 0, 0, 0 } };
	const float local1[4][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 2, 3 } };
	const float rotZ90[4][3] = { { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 }, { 10, 0, 0 } };	// x -> y, y -> -x, then +10 on x
	const float local2[4][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 0 } };
	const float local3[4][3] = { { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 }, { 0, 2, 0 } };
	float out[4][3];
	VirtualBombFromSpine2( ident, local1, out );
	Check( same( out, local1 ), "P15c VirtualBombFromSpine2: an identity Spine2 gives the local transform itself" );
	const float want2[4][3] = { { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 }, { 10, 1, 0 } };
	VirtualBombFromSpine2( rotZ90, local2, out );
	Check( same( out, want2 ), "P15c VirtualBombFromSpine2: a rotated and translated Spine2, an unrotated local origin" );
	const float want3[4][3] = { { -1, 0, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 8, 0, 0 } };
	VirtualBombFromSpine2( rotZ90, local3, out );
	Check( same( out, want3 ), "P15c VirtualBombFromSpine2: both rotated: axes composed, origin = 2 * the rotated y + the Spine2 origin" );
	// the same as the engine's concatenation, on two arbitrary transforms
	const matrix3x4 a( Vector( 3, -4, 5 ), Vector( 20, 70, -30 ), 1.0f ), b( Vector( -2, 6, 1 ), Vector( -10, 33, 80 ), 1.0f );
	const matrix3x4 c = a.ConcatTransforms( b );
	float vout[4][3];
	VirtualBombFromSpine2( (const float (*)[3])&a.mat[0][0], (const float (*)[3])&b.mat[0][0], vout );
	Check( same( vout, (const float (*)[3])&c.mat[0][0] ), "P15c VirtualBombFromSpine2: equals matrix3x4::ConcatTransforms( spine2, local )" );
	// the same input in and out
	float io[4][3];
	memcpy( io, local1, sizeof( io ));
	VirtualBombFromSpine2( rotZ90, io, io );
	float ref[4][3];
	VirtualBombFromSpine2( rotZ90, local1, ref );
	Check( same( io, ref ), "P15c VirtualBombFromSpine2: the output may alias the local transform" );

	// live: sas at idle frame 0: virtual Bomb within 1 u and 1 degree of terror's real Bomb (the two skeletons share the Biped spine)
	const char *sasPath = "models/player/sas/sas.mdl";
	if( !ModelFileExists( sasPath ) || !ModelFileExists( kPlayerModelPath ))
	{
		g_skipped++;
		gEngfuncs.Con_Printf( "SKIP TestVirtualBombAnchor live: sas.mdl or terror.mdl is not installed (run scripts\\import-dev-assets.bat)\n" );
		return;
	}
	int i1 = 0, i2 = 0;
	model_t *tm = gEngfuncs.CL_LoadModel( kPlayerModelPath, &i1 );
	model_t *sm = gEngfuncs.CL_LoadModel( sasPath, &i2 );
	static matrix3x4 tb[MAXSTUDIOBONES], sb[MAXSTUDIOBONES];
	studiohdr_t *th = ( tm && tm->type == mod_studio ) ? (studiohdr_t *)IEngineStudio.Mod_Extradata( tm ) : nullptr;
	studiohdr_t *sh = ( sm && sm->type == mod_studio ) ? (studiohdr_t *)IEngineStudio.Mod_Extradata( sm ) : nullptr;
	if( !th || !sh || !PoseIdle( tm, tb ) || !PoseIdle( sm, sb ))
	{
		g_skipped++;
		gEngfuncs.Con_Printf( "SKIP TestVirtualBombAnchor live: a model could not be posed\n" );
		return;
	}
	const int bomb = TF_BackWeapon_FindAnchorBone( th, nullptr );
	matrix3x4 virt;
	const char *how = nullptr;
	const bool resolved = TF_BackWeapon_ResolveAnchor( sh, sb, "", virt, &how );
	Check( bomb >= 0 && resolved && how && !strcmp( how, "virtual-bomb" ), "P15c ResolveAnchor: sas.mdl (no Bomb bone) resolves to the virtual Bomb" );
	const char *how2 = nullptr;
	matrix3x4 real;
	Check( TF_BackWeapon_ResolveAnchor( th, tb, "", real, &how2 ) && how2 && !strcmp( how2, "bone" ), "P15c ResolveAnchor: terror.mdl keeps its real Bomb bone" );
	if( bomb >= 0 && resolved )
	{
		const float dist = ( virt.GetOrigin() - tb[bomb].GetOrigin() ).Length();
		float minDot = 1.0f;
		const Vector va[3] = { virt.GetForward(), virt.GetRight(), virt.GetUp() }, ta[3] = { tb[bomb].GetForward(), tb[bomb].GetRight(), tb[bomb].GetUp() };
		for( int k = 0; k < 3; k++ ) minDot = fminf( minDot, DotProduct( va[k], ta[k] ));
		gEngfuncs.Con_Printf( "TFBACK virtual bomb vs terror Bomb at idle: %.3f u, min axis dot %.5f\n", dist, minDot );
		Check( dist <= 1.0f && minDot >= cosf( 1.0f * 3.14159265f / 180.0f ), "P15c TestVirtualBombAnchor: the virtual Bomb on sas at idle is within 1 u / 1 degree of terror's real Bomb" );
	}
}

// P14x: the test-build hold override (tf_dev_hold)
void TestDevHold( void )
{
	DevHold row = {};
	row.weaponId = WEAPON_AUGA3;
	strcpy( row.hip, "carbine" );
	Check( !strcmp( ApplyDevHold( nullptr, WEAPON_AUGA3, false, "ak47" ), "ak47" ), "ApplyDevHold: no row -> the resolved extension" );
	Check( !strcmp( ApplyDevHold( &row, WEAPON_AWP, false, "ak47" ), "ak47" ), "ApplyDevHold: another weapon id -> the resolved extension" );
	Check( !strcmp( ApplyDevHold( &row, WEAPON_AUGA3, false, "ak47" ), "carbine" ), "ApplyDevHold: hip override, not scoped -> carbine" );
	Check( !strcmp( ApplyDevHold( &row, WEAPON_AUGA3, true, "rifle" ), "carbine" ), "ApplyDevHold: scoped, no scoped member -> the hip override" );
	strcpy( row.scoped, "rifle" );
	Check( !strcmp( ApplyDevHold( &row, WEAPON_AUGA3, true, "x" ), "rifle" ) && !strcmp( ApplyDevHold( &row, WEAPON_AUGA3, false, "x" ), "carbine" ), "ApplyDevHold: scoped member used only when scoped" );
	row.hip[0] = 0;
	Check( !strcmp( ApplyDevHold( &row, WEAPON_AUGA3, false, "ak47" ), "ak47" ), "ApplyDevHold: empty hip -> the resolved extension" );

	SetDevHold( nullptr );
	Check( GetDevHold() == nullptr, "SetDevHold( nullptr ): no row" );
	State st = State();
	CAugA3WeaponContext aug( std::make_unique<CClientWeaponLayerImpl>( st ));
	{
		tf_weapon_attach::Mounted m;	// P15de.1: the AUG A3 zooms through its ACOG
		m.item[0] = tf_weapon_attach::ItemId::Acog;
		aug.SetAttachments( m );
	}
	Check( !strcmp( aug.PlayerAnimExtension( "bow" ), "carbine" ), "TestDevHold: AUG with no override -> carbine (P14x phase 2)" );
	DevHold hybrid = {};
	hybrid.weaponId = WEAPON_AUGA3;
	strcpy( hybrid.hip, "ak47" );
	strcpy( hybrid.scoped, "rifle" );
	SetDevHold( &hybrid );
	Check( GetDevHold() && GetDevHold() != &hybrid && !strcmp( GetDevHold()->hip, "ak47" ), "SetDevHold: copies the row" );
	Check( !strcmp( aug.PlayerAnimExtension( "bow" ), "ak47" ), "TestDevHold: AUG with the override, hip -> ak47 (the old hold, to tell it from the default)" );
	st.fov = 55.0f;
	Check( aug.IsAimingScoped() && !strcmp( aug.PlayerAnimExtension( "bow" ), "rifle" ), "TestDevHold: AUG with the override, scoped -> rifle" );
	CAWPWeaponContext awp( std::make_unique<CClientWeaponLayerImpl>( st ));
	Check( !strcmp( awp.PlayerAnimExtension( "bow" ), AWP_HOLD_EXT ), "TestDevHold: the AWP is not affected by the AUG override (P15dd.3: a Default AWP cannot zoom, so even at FOV 55 it keeps its hip hold)" );
	SetDevHold( nullptr );
	st.fov = 0.0f;
	Check( !strcmp( aug.PlayerAnimExtension( "bow" ), "carbine" ), "TestDevHold: cleared -> carbine again" );
}

// P14w: every registry row carries the hold extension its weapon's Deploy passes (<W>_HOLD_EXT), and the NPC rule reads it
void TestHoldExtRegistry( void )
{
	State st = State();
	auto L = [&st]() { return std::make_unique<CClientWeaponLayerImpl>( st ); };
	CHKUSPWeaponContext usp( L() );
	CColtPythonWeaponContext colt( L() );
	CGlock18WeaponContext glock( L() );
	CAWPWeaponContext awp( L() );
	CM3WeaponContext m3( L() );
	CXM1014WeaponContext xm( L() );
	CSerbuWeaponContext serbu( L() );	// P15ca.9
	CFamasG2WeaponContext famas( L() );
	CAugA3WeaponContext aug( L() );
	CAR10WeaponContext ar( L() );
	CMP7WeaponContext mp7( L() );
	CMP5WeaponContext mp5n( L() );	// P15au.2
	CTMPWeaponContext tmpw( L() );	// P15aw
	CDeagleWeaponContext deag( L() );	// P15ay.1
	CFiveSevenWeaponContext fs7( L() );	// P15bl.1
	CBerettaM9WeaponContext bm9( L() );	// P15ca.8
	CP228WeaponContext p228w( L() );	// P15ca.13
	CGalilWeaponContext gal( L() );	// P15ay.2
	CUMP45WeaponContext ump( L() );	// P15bf.1
	CP90WeaponContext p90( L() );
	CDragunovWeaponContext dr( L() );
	CAK47WeaponContext ak( L() );
	CMac10WeaponContext mac( L() );
	CC4WeaponContext c4( L() );	// P15d
	CSG552WeaponContext sg( L() );	// P15q
	CM4A1WeaponContext m4( L() );	// P15ao
	CScoutWeaponContext sc( L() );	// P15ap
	CM61WeaponContext m61( L() );	// P15ac
	CFlashbangWeaponContext fb( L() );	// P15ag
	CDevGrenade1WeaponContext dg1( L() );
	CDevGrenade2WeaponContext dg2( L() );
	CDevGrenade3WeaponContext dg3( L() );
	CMeterWeaponContext mtr( L() );	// P15ae
	CPlayerMeleeKnife kn( L() );	// P15as
	CDevMeleeWeaponContext dm( L() );	// P15as
	CBallisticShieldWeaponContext bsh( L() );	// P15az.5
	struct Row { CBaseWeaponContext *w; const char *constant; };
	const Row rows[] = { { &usp, HKUSP_HOLD_EXT }, { &colt, COLTPYTHON_HOLD_EXT }, { &glock, GLOCK18_HOLD_EXT }, { &awp, AWP_HOLD_EXT }, { &m3, M3_HOLD_EXT }, { &xm, XM1014_HOLD_EXT }, { &serbu, SERBU_HOLD_EXT }, { &famas, FAMASG2_HOLD_EXT },
		{ &aug, AUGA3_HOLD_EXT }, { &ar, AR10_HOLD_EXT }, { &mp7, MP7_HOLD_EXT }, { &mp5n, MP5_HOLD_EXT }, { &tmpw, TMP_HOLD_EXT }, { &deag, DEAGLE_HOLD_EXT }, { &fs7, FIVESEVEN_HOLD_EXT }, { &bm9, BERETTAM9_HOLD_EXT }, { &p228w, P228_HOLD_EXT }, { &gal, GALIL_HOLD_EXT }, { &ump, UMP45_HOLD_EXT }, { &p90, P90_HOLD_EXT }, { &dr, DRAGUNOV_HOLD_EXT }, { &ak, AK47_HOLD_EXT }, { &mac, MAC10_HOLD_EXT }, { &c4, C4_HOLD_EXT }, { &sg, SG552_HOLD_EXT }, { &m4, M4A1_HOLD_EXT }, { &sc, SCOUT_HOLD_EXT }, { &m61, M61_HOLD_EXT }, { &fb, FLASHBANG_HOLD_EXT }, { &dg1, M61_HOLD_EXT }, { &dg2, M61_HOLD_EXT }, { &dg3, M61_HOLD_EXT }, { &mtr, METER_HOLD_EXT }, { &kn, KNIFE_HOLD_EXT }, { &dm, KNIFE_HOLD_EXT }, { &bsh, BALLISTICSHIELD_HOLD_EXT } };
	Check( (int)( sizeof( rows ) / sizeof( rows[0] )) == tf_weapon_registry::Count(), "P14w TestHoldExtRegistry: one context per registry weapon (a new weapon must be added here)" );
	bool nonEmpty = true, same = true, npc = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		nonEmpty = nonEmpty && e.holdExt && *e.holdExt;
		bool found = false;
		for( const Row &r : rows )
			if( r.w->m_iId == e.weaponId )
			{
				found = true;
				const bool ok = e.holdExt && !strcmp( e.holdExt, r.constant );
				if( !ok ) gEngfuncs.Con_Printf( "  holdExt mismatch %s: %s (the weapon's constant %s)\n", e.code, e.holdExt ? e.holdExt : "(null)", r.constant );
				same = same && ok;
				// the player's resolved extension (what its Deploy ext resolves to) equals the NPC's: one source for both
				const char *player = r.w->PlayerAnimExtension( r.constant ), *npcExt = tf_npc_player::ExtensionFor( &e );
				const bool eq = player && npcExt && !strcmp( player, npcExt );
				if( !eq ) gEngfuncs.Con_Printf( "  player/NPC hold differ %s: %s / %s\n", e.code, player ? player : "(null)", npcExt ? npcExt : "(null)" );
				npc = npc && eq;
				const char *want = tf_player_anim::Resolve( tf_player_anim::ForClass( e.weaponClass ), false, e.holdExt );
				npc = npc && npcExt && !strcmp( npcExt, want );
			}
		same = same && found;
	}
	Check( nonEmpty, "P14w TestHoldExtRegistry: every registry row has a non-empty holdExt" );
	Check( same, "P14w TestHoldExtRegistry: every row's holdExt equals the <W>_HOLD_EXT constant its weapon's Deploy passes" );
	Check( npc, "P14w TestHoldExtRegistry: ExtensionFor( row ) = Resolve( ForClass( class ), false, holdExt ) = the player's resolved extension, for every row" );
	const tf_weapon_registry::WeaponEntry *m = tf_weapon_registry::FindByCode( "mac-10" );
	Check( m && !strcmp( m->holdExt, "onehanded" ) && !strcmp( tf_npc_player::ExtensionFor( m ), "onehanded" ) && !strcmp( mac.PlayerAnimExtension( MAC10_HOLD_EXT ), "onehanded" ), "P14w the MAC-10 holds onehanded (player and NPC)" );
	const tf_weapon_registry::WeaponEntry *mp = tf_weapon_registry::FindByCode( "mp-7" );
	Check( mp && !strcmp( mp->holdExt, "mp5" ) && !strcmp( tf_npc_player::ExtensionFor( mp ), "mp5" ), "P14w the MP7 keeps the MP5 hold" );
}

// P14w: terror.mdl (when installed) has the six sequences of every hold extension the registry names; the MAC-10's onehanded reload pair is equal in frames (the P13h stance swap)
void TestHoldSetsInstalled( void )
{
	int len = 0;
	byte *file = gEngfuncs.COM_LoadFile( kPlayerModelPath, 5, &len );
	if( !file )
	{
		g_skipped++;
		gEngfuncs.Con_Printf( "SKIP TestHoldSetsInstalled: %s is not installed (run scripts\\import-dev-assets.bat)\n", kPlayerModelPath );
		return;
	}
	const studiohdr_t *hdr = (const studiohdr_t *)file;
	const mstudioseqdesc_t *seq = (const mstudioseqdesc_t *)( (const byte *)hdr + hdr->seqindex );
	bool all = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const char *ext = tf_weapon_registry::At( i ).holdExt;
		for( const char *stance : { "ref", "crouch" } )
			for( const char *kind : { "aim", "shoot", "reload" } )
			{
				if( tf_weapon_registry::At( i ).weaponClass == tf_weapon_registry::WeaponClass::Shield && strcmp( kind, "aim" ))
					continue;	// P15az.5: terror.mdl / sas.mdl have only ref_aim_shielded and crouch_aim_shielded (a shield never shoots or reloads)
				if( !strcmp( kind, "reload" ) && ( tf_weapon_registry::At( i ).weaponClass == tf_weapon_registry::WeaponClass::Equipment || tf_weapon_registry::At( i ).weaponClass == tf_weapon_registry::WeaponClass::Grenade || tf_weapon_registry::At( i ).weaponClass == tf_weapon_registry::WeaponClass::Melee ))
					continue;	// P15d: the C4 has no reload (terror.mdl has ref_reload_c4 only); P15ac (flagged): nor has a grenade; P15as: nor has a melee weapon
				char name[64];
				snprintf( name, sizeof( name ), "%s_%s_%s", stance, kind, ext );
				if( FindSeq( hdr, name ) < 0 ) { all = false; gEngfuncs.Con_Printf( "  missing %s (weapon %s)\n", name, tf_weapon_registry::At( i ).code ); }
			}
	}
	Check( all, "P14w terror.mdl: for every holdExt of the registry, {ref,crouch}_{aim,shoot,reload}_<ext> all exist" );
	const int a = FindSeq( hdr, "ref_reload_onehanded" ), b = FindSeq( hdr, "crouch_reload_onehanded" );
	Check( a >= 0 && b >= 0 && seq[a].numframes == seq[b].numframes, "P14w terror.mdl: the onehanded reload pair has equal frame counts" );
	gEngfuncs.COM_FreeFile( file );
}

void PlayerAnimSelfTest_f( void )
{
	g_passed = g_failed = g_skipped = 0;
	TestClassRows();
	TestResolve();
	TestPickGait();
	TestTorsoYawBlend();
	TestAimPitchBlend();	// P15cc.6
	TestScopedAim();
	TestSubmachineGunRow();
	TestDevHold();
	TestHoldExtRegistry();	// P14w
	TestHoldSetsInstalled();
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
	TestAlertVerbatim();
	TestSpeckBones();
	TestBackPenetration();
	TestVirtualBombAnchor();	// P15c
	gEngfuncs.Con_Printf( "tf_player_anim_selftest: %d passed, %d failed, %d skipped\n", g_passed, g_failed, g_skipped );
}
}

// P15c: tf_dev_backcorr_eval: runs the sas back-weapon penetration checks with the current tf_dev_backcorr_ofs / _ang and prints the number of failing checks (the counters are restored);
// used to tune data/players/sas.json on numbers, the final row is judged on screenshots
static void BackCorrEval_f( void )
{
	const int p = g_passed, f = g_failed, s = g_skipped;
	int idx = 0;
	model_t *om = gEngfuncs.CL_LoadModel( "models/player/sas/sas.mdl", &idx );
	g_worstGap = 99.0f;
	BackPenetrationFor( om, "sas", false );
	gEngfuncs.Con_Printf( "TFBACK corr-eval ofs=[%s] ang=[%s] fails=%d worst=%.2f\n", gEngfuncs.pfnGetCvarString( "tf_dev_backcorr_ofs" ), gEngfuncs.pfnGetCvarString( "tf_dev_backcorr_ang" ), g_failed - f, g_worstGap );
	g_passed = p; g_failed = f; g_skipped = s;
}

void TF_PlayerAnim_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_dev_backcorr_eval", BackCorrEval_f );
	gEngfuncs.pfnAddCommand( "tf_player_anim_selftest", PlayerAnimSelfTest_f );
}

#endif // TF_DEV_TESTS
