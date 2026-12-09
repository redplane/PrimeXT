/*
tf_view_tilt_selftest.cpp - tf_view_tilt_selftest console command and the tf_view_tilt_debug cvar (Tactical Force P15r)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS or FAIL per case and a summary line.
Exercises tf_view_tilt.h: the camera bone and tilt sequence names, the bone rotation relative to the model root, the tilt applied to
the view angles, the fade-out, and the installed v_ models (SG 552, Glock 17 and HK USP have the camera bone; SKIP when not installed).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "client_weapon_layer_impl.h"
#include "weapons/tf_weapon_assets.h"
#include "weapons/sg552.h"
#include "weapons/m4a1.h"
#include "weapons/scout.h"
#include "weapons/glock17.h"
#include "weapons/hk_usp.h"
#include "tf_view_tilt.h"
#include <math.h>

using namespace tf_view_tilt;

namespace
{
int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

bool NearVec( const Vector &a, const Vector &b, float eps = 1e-3f )
{
	return fabs( a.x - b.x ) <= eps && fabs( a.y - b.y ) <= eps && fabs( a.z - b.z ) <= eps;
}

// the same rotation (q and -q are the same rotation)
bool SameRotation( const Vector4D &a, const Vector4D &b, float eps = 1e-3f )
{
	const float d = fabs( a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w );
	return fabs( d - 1.0f ) <= eps;
}

Vector4D QuatOf( const Vector &angles )
{
	matrix3x4 m( g_vecZero, angles );
	return m.GetQuaternion();
}

void TestNames( void )
{
	Check( IsCameraBoneName( "target_view" ) && IsCameraBoneName( "view_target" ) && IsCameraBoneName( "Target_View" ), "P15r names: target_view and view_target (any case) are the camera bone" );
	Check( !IsCameraBoneName( "Bip01" ) && !IsCameraBoneName( "target_view2" ) && !IsCameraBoneName( NULL ), "P15r names: other bones are not the camera bone" );
	const char *tilt[] = { "draw", "draw_initial", "draw_empty", "reload", "reload_empty", "holster", "holster_empty" };
	bool all = true;
	for( const char *s : tilt ) all = all && IsTiltSequenceLabel( s );
	Check( all, "P15r names: draw, draw_initial, draw_empty, reload, reload_empty, holster, holster_empty tilt the view" );
	Check( IsTiltSequenceLabel( "pullpin" ) && IsTiltSequenceLabel( "throw" ) && IsTiltSequenceLabel( "Pullpin" ), "P15ac names: the grenade set's pullpin and throw tilt the view, with draw and holster" );
	Check( IsTiltSequenceLabel( "stab_start" ) && IsTiltSequenceLabel( "stab_release" ) && IsTiltSequenceLabel( "Stab_Start" ) && !IsTiltSequenceLabel( "slash" ), "P15as.2 names: the knife's stab_start and stab_release tilt the view, its slash does not (O3)" );
	Check( !IsTiltSequenceLabel( "idle" ) && !IsTiltSequenceLabel( "idle_empty" ) && !IsTiltSequenceLabel( "shoot" ) && !IsTiltSequenceLabel( "shoot_empty" ), "P15r names: idle and shoot do not tilt the view" );
}

void TestRelativeRotation( void )
{
	const Vector roots[] = { Vector( 0, 0, 0 ), Vector( 30, 120, 0 ), Vector( -45, -170, 10 ) };
	bool restOk = true, deltaOk = true, scaleOk = true;
	const Vector delta( 4.0f, -3.0f, 6.0f );
	for( const Vector &ra : roots )
	{
		matrix3x4 root( Vector( 10, 20, 30 ), ra );
		restOk = restOk && SameRotation( RelativeRotation( root, root ), Identity() );
		matrix3x4 bone = root.ConcatTransforms( matrix3x4( g_vecZero, delta ));
		deltaOk = deltaOk && SameRotation( RelativeRotation( root, bone ), QuatOf( delta ));
		matrix3x4 scaledRoot( Vector( 10, 20, 30 ), ra, 1.5f );
		matrix3x4 scaledBone = scaledRoot.ConcatTransforms( matrix3x4( g_vecZero, delta ));
		scaleOk = scaleOk && SameRotation( RelativeRotation( scaledRoot, scaledBone ), QuatOf( delta ));
	}
	Check( restOk, "P15r rotation: a bone aligned with the model root gives no tilt" );
	Check( deltaOk, "P15r rotation: a bone turned from the root gives that turn, whatever the root's angles" );
	Check( scaleOk, "P15r rotation: a scaled model root gives the same turn" );
}

void TestApplyTilt( void )
{
	const Vector view( 12.0f, 75.0f, 0.0f );
	Check( NearVec( ApplyTilt( view, Identity() ), view ), "P15r apply: no tilt leaves the view angles" );

	// a pure roll of the camera keeps the look direction and rolls the view
	Vector out = ApplyTilt( view, QuatOf( Vector( 0, 0, 5 )));
	Vector f0, f1;
	AngleVectors( view, f0, NULL, NULL );
	AngleVectors( out, f1, NULL, NULL );
	Check( NearVec( f0, f1 ) && fabs( out[ROLL] - 5.0f ) < 1e-2f, "P15r apply: a roll of the camera bone rolls the view and keeps the look direction" );

	// a level view: a yaw of the camera bone adds to the view yaw, a pitch adds to the view pitch
	Check( NearVec( ApplyTilt( Vector( 0, 40, 0 ), QuatOf( Vector( 0, 6, 0 ))), Vector( 0, 46, 0 ), 1e-2f ), "P15r apply: a yaw of the camera bone turns a level view by that yaw" );
	Check( NearVec( ApplyTilt( Vector( 0, 40, 0 ), QuatOf( Vector( 7, 0, 0 ))), Vector( 7, 40, 0 ), 1e-2f ), "P15r apply: a pitch of the camera bone pitches a level view by that pitch" );
}

void TestFader( void )
{
	Fader f;
	const Vector4D q = QuatOf( Vector( 0, 0, 8 ));
	Check( SameRotation( f.Step( false, q, 0.01f ), Identity()) && f.weight == 0.0f, "P15r fade: no capture yet gives no tilt" );
	Check( SameRotation( f.Step( true, q, 0.01f ), q ) && f.weight == 1.0f, "P15r fade: a fresh tilt-sequence capture is followed at once" );
	const Vector4D half = f.Step( false, q, kFadeOutTime * 0.5f );
	Check( fabs( f.weight - 0.5f ) < 1e-3f && SameRotation( half, QuatOf( Vector( 0, 0, 4 ))), "P15r fade: half the fade time later the tilt is half" );
	Check( SameRotation( f.Step( false, q, kFadeOutTime ), Identity()) && f.weight == 0.0f, "P15r fade: after the fade time the tilt is gone" );
	f.Step( true, q, 0.01f );
	Check( SameRotation( f.Step( true, QuatOf( Vector( 0, 0, -3 )), 0.01f ), QuatOf( Vector( 0, 0, -3 ))), "P15r fade: a new capture replaces the old one (no lag)" );
}

void TestInstalledModels( void )
{
	struct Row { const char *path; const char *name; };
	const Row rows[] = {
		{ TF_WEAPON_MODEL( SG552_CODE, "v" ), "SG 552" },
		{ TF_WEAPON_MODEL( M4A1_CODE, "v" ), "M4A1" },
		{ TF_WEAPON_MODEL( SCOUT_CODE, "v" ), "Scout" },
		{ TF_WEAPON_MODEL( GLOCK17_CODE, "v" ), "Glock 17" },
		{ TF_WEAPON_MODEL( HKUSP_CODE, "v" ), "HK USP" },
	};
	for( const Row &r : rows )
	{
		int idx = 0;
		gEngfuncs.CL_LoadModel( r.path, &idx );
		const studiohdr_t *hdr = idx > 0 ? TF_ClientStudioHeader( idx ) : nullptr;
		if( !hdr )
		{
			gEngfuncs.Con_Printf( "SKIP TestInstalledModels: %s v_ model not installed (%s)\n", r.name, r.path );
			continue;
		}
		char name[160];
		Q_snprintf( name, sizeof( name ), "P15r models: the %s v_ model has the camera bone (target_view)", r.name );
		Check( FindCameraBone( hdr ) >= 0, name );
		int tiltSeqs = 0;
		for( int i = 0; i < hdr->numseq; i++ )
			tiltSeqs += IsTiltSequence( hdr, i ) ? 1 : 0;
		Q_snprintf( name, sizeof( name ), "P15r models: the %s v_ model has its 7 draw, reload and holster sequences", r.name );
		Check( tiltSeqs == 7, name );
	}
}

void ViewTiltSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestNames();
	TestRelativeRotation();
	TestApplyTilt();
	TestFader();
	TestInstalledModels();
	gEngfuncs.Con_Printf( "tf_view_tilt_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_ViewTilt_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_view_tilt_selftest", ViewTiltSelfTest_f );
	CVAR_REGISTER( "tf_view_tilt_debug", "0", FCVAR_CLIENTDLL );	// 1: a TFViewTilt line every 0.1 s while the view is tilted (r_view.cpp)
}

#endif // TF_DEV_TESTS
