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
#include "weapons/hk_usp.h"
#include "weapons/colt_python.h"
#include "weapons/awp.h"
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
	gEngfuncs.Con_Printf( "tf_player_anim_selftest: %d passed, %d failed, %d skipped\n", g_passed, g_failed, g_skipped );
}
}

void TF_PlayerAnim_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_player_anim_selftest", PlayerAnimSelfTest_f );
}

#endif // TF_DEV_TESTS
