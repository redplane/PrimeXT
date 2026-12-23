/*
tf_viewmodel_opacity_selftest.cpp - tf_viewmodel_opacity_selftest console command (Tactical Force P15cg.3)
Compiled only when TF_DEV_TESTS is defined. Prints PASS or FAIL per case and a summary line.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "cl_entity.h"
#include "const.h"
#include "tf_viewmodel_opacity.h"
#include "tf_viewmodel_opacity_client.h"
#include <string.h>
#include <math.h>

namespace {

int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

void TestSelfAmt( void )
{
	using namespace tf_viewmodel_opacity;
	Check( SelfAmt( -1, kRenderNormal, 255.0f ) == 255 && SelfAmt( -1, kRenderNormal, 40.0f ) == 255, "TestSelfAmt: not a ghost, normal render -> opaque" );
	Check( SelfAmt( -1, kRenderTransTexture, 120.0f ) == 120, "TestSelfAmt: translucent player 120 -> 120" );
	Check( SelfAmt( -1, kRenderTransTexture, 300.0f ) == 255 && SelfAmt( -1, kRenderTransTexture, -5.0f ) == 0, "TestSelfAmt: renderamt 300 -> 255, -5 -> 0" );
	Check( SelfAmt( -1, kRenderTransAdd, 80.0f ) == 80, "TestSelfAmt: additive 80 -> 80" );
	Check( SelfAmt( -1, kRenderTransTexture, nanf( "" )) == 255, "TestSelfAmt: NaN renderamt -> opaque" );
	Check( SelfAmt( 0, kRenderNormal, 255.0f ) == 0 && SelfAmt( 26, kRenderNormal, 255.0f ) == 26 && SelfAmt( 26, kRenderTransTexture, 5.0f ) == 26 && SelfAmt( 400, kRenderNormal, 0.0f ) == 255, "TestSelfAmt: a ghost's amount wins whatever the render mode" );
}

void TestCode( void )
{
	using namespace tf_viewmodel_opacity;
	Check( EncodeCode( 255 ) == 0 && EncodeCode( 0 ) == 1 && EncodeCode( 13 ) == 14 && EncodeCode( 254 ) == 255 && EncodeCode( 400 ) == 0 && EncodeCode( -3 ) == 1, "TestCode: EncodeCode 255 0 13 254 400 -3" );
	Check( DecodeCode( 0 ) == 255 && DecodeCode( 1 ) == 0 && DecodeCode( 14 ) == 13 && DecodeCode( 256 ) == 255 && DecodeCode( -7 ) == 255 && DecodeCode( 9999 ) == 255, "TestCode: DecodeCode 0 1 14 256 -7 9999" );
	bool ok = true;
	for( int a = 0; a <= 255; a++ )
		ok = ok && DecodeCode( EncodeCode( a )) == a;
	Check( ok, "TestCode: round trip for every amount 0..255" );
}

void TestForAmt( void )
{
	using namespace tf_viewmodel_opacity;
	ViewDraw o = ForAmt( 255 ), n = ForAmt( 0 ), f = ForAmt( 13 ), h = ForAmt( 254 );
	Check( o.draw && o.renderMode == kRenderNormal && o.renderAmt == 255, "TestForAmt: 255 -> drawn, normal, 255" );
	Check( !n.draw, "TestForAmt: 0 -> not drawn" );
	Check( f.draw && f.renderMode == kRenderTransTexture && f.renderAmt == 13, "TestForAmt: 13 -> drawn, trans texture, 13" );
	Check( h.draw && h.renderMode == kRenderTransTexture && h.renderAmt == 254, "TestForAmt: 254 -> translucent 254" );
}

void TestKillcamSample( void )
{
	using namespace tf_viewmodel_opacity;
	Check( FromKillcamSample( 0 ) == 255 && FromKillcamSample( 255 ) == 0 && FromKillcamSample( 13 ) == 13 && FromKillcamSample( 26 ) == 26, "TestKillcamSample: 0 -> 255, 255 -> 0, 13, 26" );
}

void TestClientStore( void )
{
	cl_entity_t e;
	memset( &e, 0, sizeof( e ));
	e.curstate.rendermode = kRenderNormal;
	tf_viewmodel_opacity_client::NoteServer( 0 );
	tf_viewmodel_opacity_client::Apply( &e );
	Check( tf_viewmodel_opacity_client::CurrentAmt() == 255 && tf_viewmodel_opacity_client::DrawnThisFrame() && e.curstate.rendermode == kRenderNormal && e.curstate.renderamt == 255, "TestClientStore: code 0 -> opaque, normal / 255" );
	e.curstate.renderfx = kRenderFxPulseFast;
	tf_viewmodel_opacity_client::NoteServer( 14 );
	tf_viewmodel_opacity_client::Apply( &e );
	Check( tf_viewmodel_opacity_client::CurrentAmt() == 13 && tf_viewmodel_opacity_client::DrawnThisFrame() && e.curstate.rendermode == kRenderTransTexture && e.curstate.renderamt == 13 && e.curstate.renderfx == kRenderFxNone, "TestClientStore: code 14 -> trans texture / 13, renderfx cleared" );
	tf_viewmodel_opacity_client::NoteServer( 1 );
	tf_viewmodel_opacity_client::Apply( &e );
	Check( tf_viewmodel_opacity_client::CurrentAmt() == 0 && !tf_viewmodel_opacity_client::DrawnThisFrame(), "TestClientStore: code 1 -> not drawn" );
	tf_viewmodel_opacity_client::NoteServer( 0 );
	tf_viewmodel_opacity_client::Apply( &e );
	Check( tf_viewmodel_opacity_client::DrawnThisFrame() && e.curstate.rendermode == kRenderNormal, "TestClientStore: back to code 0 -> drawn, normal" );
	tf_viewmodel_opacity_client::Apply( nullptr );
	Check( true, "TestClientStore: a null view entity is safe" );
}

void ViewModelOpacitySelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestSelfAmt();
	TestCode();
	TestForAmt();
	TestKillcamSample();
	TestClientStore();
	gEngfuncs.Con_Printf( "tf_viewmodel_opacity_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_ViewModelOpacity_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_viewmodel_opacity_selftest", ViewModelOpacitySelfTest_f );
}

#endif // TF_DEV_TESTS
