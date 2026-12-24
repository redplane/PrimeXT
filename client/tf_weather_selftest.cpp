/*
tf_weather_selftest.cpp - tf_weather_selftest console command (Tactical Force P15ck.2)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS or FAIL per case and a summary line.
Checks the client side of the weather plan: the TFWeather decode path (tf_weather_client keeps the last plan, a refused message keeps the previous one, Reset clears it)
and that the client's copy of the rules agrees with the server's (same seed, same plan).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "tf_weather_client.h"
#include "tf_weather_rules.h"
#include "tf_weather_skies.h"
#include "tf_weather_light.h"
#include "tf_weather_fog.h"
#include "gl_local.h"
#include <string.h>
#include <math.h>

namespace {

int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

using namespace tf_weather_rules;

void TestDecodePath( void )
{
	tf_weather_client::Reset();
	Check( !tf_weather_client::Active() && tf_weather_client::Flags() == 0, "client: before any message there is no plan (single-player and Off behave as today)" );

	PickInput in;
	in.family = Family::Dark;
	in.seed = 321;
	in.time = tf_weather_choice::HostTime::Night;
	in.kind = tf_weather_choice::HostKind::Storm;
	const Plan p = Pick( in );
	unsigned char b[kWireBytes];
	Encode( p, 0, b );
	Check( tf_weather_client::Feed( b, kWireBytes ), "client: a valid TFWeather message is accepted" );
	const Plan &c = tf_weather_client::Current();
	Check( tf_weather_client::Active() && c.time == TimeOfDay::Night && c.precip == Precip::Rain && c.storm && c.seed == 321 && c.family == Family::Dark
		&& c.windX == p.windX && c.windY == p.windY && c.fog == p.fog, "client: the plan is kept as the server sent it" );
	Check( ( tf_weather_client::Flags() & kFlagStorm ) && ( tf_weather_client::Flags() & kFlagActive ), "client: the flags carry storm and active" );

	b[0] = 0;
	Check( !tf_weather_client::Feed( b, kWireBytes ) && tf_weather_client::Active() && tf_weather_client::Current().seed == 321, "client: a refused message keeps the previous plan" );
	Check( !tf_weather_client::Feed( b, 3 ), "client: a short message is refused" );

	const Plan sp = Pick( PickInput{ Family::Sp, 5 } );
	Encode( sp, 0, b );
	Check( tf_weather_client::Feed( b, kWireBytes ) && !tf_weather_client::Active(), "client: an inactive plan is kept inactive" );

	in.family = Family::Open;
	in.time = tf_weather_choice::HostTime::Dusk;
	in.kind = tf_weather_choice::HostKind::Snow;
	Encode( Pick( in ), kFlagSkyDarkened, b );
	Check( tf_weather_client::Feed( b, kWireBytes ) && tf_weather_client::Active() && ( tf_weather_client::Flags() & kFlagSkyDarkened ) && tf_weather_client::Current().precip == Precip::Snow,
		"client: a second plan replaces the first, the sky-darkened flag is kept" );

	tf_weather_client::Reset();
	Check( !tf_weather_client::Active() && tf_weather_client::Current().seed == 0, "client: a map change (Reset) clears the plan" );
}

void TestSameRules( void )
{
	// the client's copy of the rules gives the plan the server's does for a fixed seed (pins the generator: a change here changes every replayed seed)
	const Plan a = Pick( PickInput{ Family::Open, 1 } ), b = Pick( PickInput{ Family::Open, 1 } );
	Check( a.time == b.time && a.precip == b.precip && a.fog == b.fog && a.storm == b.storm && a.windX == b.windX && a.windY == b.windY, "rules: the same seed gives the same plan" );
	const Chances &o = ChancesFor( Family::Open ), &d = ChancesFor( Family::Dark );
	Check( o.time[0] == 40 && o.time[1] == 20 && o.precip[1] == 18 && o.precip[2] == 12 && o.fog[1] == 15 && o.fog[2] == 5 && o.storm == 30
		&& d.time[2] == 50 && d.time[3] == 50 && d.precip[1] == 45 && d.precip[2] == 0 && d.fog[1] == 30 && d.fog[2] == 10 && d.storm == 35, "rules: the client has the human's chance table" );
}

// P15ck.3: the sky brightness the client computes from the plan's time and the sky-darkened flag (the same factors as the server's catalogue), and the wire flag that carries it
void TestSkyBrightness( void )
{
	namespace sk = tf_weather_skies;
	const TimeOfDay times[4] = { TimeOfDay::Original, TimeOfDay::Dawn, TimeOfDay::Dusk, TimeOfDay::Night };
	const float want[4] = { 1.0f, 0.85f, 0.60f, 0.32f };
	bool ok = true, plain = true;
	for( int i = 0; i < 4; i++ )
	{
		ok = ok && sk::SkyBrightness( times[i], true ) == want[i];
		plain = plain && sk::SkyBrightness( times[i], false ) == 1.0f;
	}
	Check( ok, "sky: a darkened sky is 1.00 at Original, 0.85 at Dawn, 0.60 at Dusk, 0.32 at Night" );
	Check( plain, "sky: a sky that is not darkened is always 1.0" );
	Check( sk::SkyShaderFactor( TimeOfDay::Original, true ) == 1.0f && sk::SkyShaderFactor( TimeOfDay::Night, false ) == 1.0f && fabsf( sk::SkyShaderFactor( TimeOfDay::Night, true ) - 0.0815f ) < 0.001f
		&& fabsf( sk::SkyShaderFactor( TimeOfDay::Dusk, true ) - 0.3250f ) < 0.001f && sk::SkyShaderFactor( TimeOfDay::Dawn, true ) < 0.85f, "sky: the shader factor is the perceived brightness to the power 2.2" );
	Plan p = Pick( PickInput{ Family::Open, 9 } );
	unsigned char b[kWireBytes];
	Encode( p, kFlagSkyDarkened, b );
	tf_weather_client::Reset();
	Check( tf_weather_client::Feed( b, kWireBytes ) && ( tf_weather_client::Flags() & kFlagSkyDarkened ) && sk::SkyBrightness( tf_weather_client::Current().time, true ) == want[(int)tf_weather_client::Current().time],
		"sky: the client reads the darkened flag and the time from the plan" );
	tf_weather_client::Reset();
}

// P15ck.4: the darkness, the player floor, the tint, the minimap rule and the light the renderer reads
void TestWeatherLight( void )
{
	namespace wl = tf_weather_light;
	const TimeOfDay times[4] = { TimeOfDay::Original, TimeOfDay::Dawn, TimeOfDay::Dusk, TimeOfDay::Night };
	const float want[4] = { 1.0f, 0.85f, 0.62f, 0.32f };
	bool ok = true, gamma = true;
	for( int i = 0; i < 4; i++ )
	{
		ok = ok && wl::StyleFactor( times[i] ) == want[i];
		gamma = gamma && fabsf( wl::StyleShaderFactor( times[i] ) - powf( want[i], wl::kStyleGamma )) < 0.0001f;
	}
	Check( ok, "light: the light level is 1.00 at Original, 0.85 at Dawn, 0.62 at Dusk, 0.32 at Night" );
	Check( gamma && wl::StyleShaderFactor( TimeOfDay::Original ) == 1.0f && wl::ShaderFactor( 1.0f ) == 1.0f && wl::ShaderFactor( 2.0f ) == 1.0f, "light: the style factor is the perceived level to the power kStyleGamma, Original is exactly 1" );

	const float night = wl::StyleShaderFactor( TimeOfDay::Night ), dawn = wl::StyleShaderFactor( TimeOfDay::Dawn ), fl = wl::PlayerFloorShader();
	Check( wl::kPlayerFloor == 0.5f && fabsf( fl - powf( 0.5f, wl::kStyleGamma )) < 0.0001f, "light: the player floor is half of the normal light (perceived)" );
	Check( wl::ModelStyleScale( night, true ) == fl && night < fl, "light: a player at night is lifted to the floor" );
	Check( wl::ModelStyleScale( dawn, true ) == dawn && dawn > fl, "light: a player at dawn (above the floor) keeps the plain factor" );
	Check( wl::ModelStyleScale( night, false ) == night, "light: a prop, a floor weapon or an NPC gets the plain factor" );
	Check( wl::ModelStyleScale( 1.0f, true ) == 1.0f && wl::ModelStyleScale( 1.0f, false ) == 1.0f, "light: Original (factor 1) is exactly 1 for a player and for a prop" );
	Check( wl::ModelStyleScale( night, true, 0.5f ) == 0.5f && wl::ModelStyleScale( night, true, 0.0f ) == night, "light: the tuning floor override replaces the default floor (0 = no floor)" );
	Check( wl::MinimapStyleScale() == 1.0f, "light: the minimap is baked at the normal light for every time of day" );

	const wl::Tint o = wl::TintFor( TimeOfDay::Original ), da = wl::TintFor( TimeOfDay::Dawn ), du = wl::TintFor( TimeOfDay::Dusk ), ni = wl::TintFor( TimeOfDay::Night );
	Check( o.r == 1.0f && o.g == 1.0f && o.b == 1.0f && o.saturation == 1.0f, "light: Original has the identity tint" );
	Check( da.r > 1.0f && da.b < 1.0f && du.r > da.r && du.b < da.b && du.g < 1.0f && ni.b > 1.0f && ni.r < 1.0f && ni.saturation < du.saturation && du.saturation < 1.0f && da.saturation == 1.0f,
		"light: dawn is warm pink, dusk orange, night blue and less saturated" );
	Check( wl::TintApplies( true, false ) && wl::TintApplies( true, true ) && !wl::TintApplies( false, true ) && !wl::TintApplies( false, false ),
		"light: the tint follows the weather and not r_postfx_enable" );

	// the light the renderer reads: tr.lightstyle[0] = base x the factor, the other styles are untouched
	const float saveB0 = tr.lightstyleBase[0], saveB40 = tr.lightstyleBase[40], saveS0 = tr.lightstyle[0], saveS40 = tr.lightstyle[40];
	tr.lightstyleBase[0] = 264.0f;
	tr.lightstyleBase[40] = 300.0f;
	PickInput in;
	in.family = Family::Dark;
	in.seed = 77;
	in.time = tf_weather_choice::HostTime::Night;
	unsigned char b[kWireBytes];
	tf_weather_client::Reset();
	Encode( Pick( in ), 0, b );
	tf_weather_client::Feed( b, kWireBytes );
	R_ApplyWeatherLight();
	Check( fabsf( tr.lightstyle[0] - 264.0f * night ) < 264.0f * night * 0.01f && tr.lightstyle[40] == 300.0f, "light: at Night style 0 is the base times the factor (within 1 %), a lamp style keeps full brightness" );
	Check( fabsf( tf_weather_client::ModelLightFactor( true ) - fl ) < 0.0001f && tf_weather_client::ModelLightFactor( false ) == night && tf_weather_client::TintActive(), "light: the client gives a player the floor, a prop the plain factor, and the tint is on" );
	tf_weather_client::SetLightFlash( 2.0f );
	Check( fabsf( tf_weather_client::LightFactor() - 2.0f * night ) < 0.0001f, "light: a lightning flash boost multiplies the style-0 factor (P15ck.7)" );
	tf_weather_client::Reset();
	R_ApplyWeatherLight();
	Check( tr.lightstyle[0] == 264.0f && tf_weather_client::LightFactor() == 1.0f && tf_weather_client::ModelLightFactor( true ) == 1.0f && !tf_weather_client::TintActive(), "light: with no plan (a map change, single-player) everything is the base again" );
	Encode( Pick( PickInput{ Family::Sp, 3 } ), 0, b );
	tf_weather_client::Feed( b, kWireBytes );
	R_ApplyWeatherLight();
	Check( tr.lightstyle[0] == 264.0f && !tf_weather_client::TintActive(), "light: an inactive (single-player) plan changes nothing" );
	in.time = tf_weather_choice::HostTime::Dawn;
	in.family = Family::Open;
	Encode( Pick( in ), 0, b );
	tf_weather_client::Feed( b, kWireBytes );
	tf_weather_client::DevLightOverride( 0.5f, 0.2f );
	Check( tf_weather_client::DevLightOverridden() && fabsf( tf_weather_client::LightFactor() - powf( 0.5f, wl::kStyleGamma )) < 0.0001f && fabsf( tf_weather_client::ModelLightFactor( true ) - powf( 0.5f, wl::kStyleGamma )) < 0.0001f,
		"light: the tuning override replaces the factor while a plan is active" );
	tf_weather_client::DevLightOverride( -1.0f, -1.0f );
	Check( !tf_weather_client::DevLightOverridden() && tf_weather_client::LightFactor() == dawn, "light: clearing the tuning override restores the plan's factor" );

	tf_weather_client::Reset();
	tr.lightstyleBase[0] = saveB0;
	tr.lightstyleBase[40] = saveB40;
	tr.lightstyle[0] = saveS0;
	tr.lightstyle[40] = saveS40;
}

// tf_dev_weather_light <perceived factor> [perceived floor] | off: tune the darkness and the player floor live (test build only)
void DevWeatherLight_f( void )
{
	if( gEngfuncs.Cmd_Argc() < 2 || !strcmp( gEngfuncs.Cmd_Argv( 1 ), "off" ))
	{
		tf_weather_client::DevLightOverride( -1.0f, -1.0f );
		gEngfuncs.Con_Printf( "tf_dev_weather_light: override off\n" );
		return;
	}
	const float factor = (float)atof( gEngfuncs.Cmd_Argv( 1 ));
	const float floorValue = gEngfuncs.Cmd_Argc() > 2 ? (float)atof( gEngfuncs.Cmd_Argv( 2 )) : -1.0f;
	tf_weather_client::DevLightOverride( factor, floorValue );
	gEngfuncs.Con_Printf( "tf_dev_weather_light: perceived factor %.3f (shader %.4f), floor %.3f\n", factor, tf_weather_light::ShaderFactor( factor ), floorValue );
}

// tf_dev_weather_tint <r> <g> <b> <saturation> | off: tune the scene tint live (test build only)
void DevWeatherTint_f( void )
{
	if( gEngfuncs.Cmd_Argc() < 5 )
	{
		tf_weather_client::DevTintOverride( -1.0f, 1.0f, 1.0f, 1.0f );
		gEngfuncs.Con_Printf( "tf_dev_weather_tint <r> <g> <b> <saturation> | off: override off\n" );
		return;
	}
	tf_weather_client::DevTintOverride( (float)atof( gEngfuncs.Cmd_Argv( 1 )), (float)atof( gEngfuncs.Cmd_Argv( 2 )), (float)atof( gEngfuncs.Cmd_Argv( 3 )), (float)atof( gEngfuncs.Cmd_Argv( 4 )));
	gEngfuncs.Con_Printf( "tf_dev_weather_tint: %s %s %s sat %s\n", gEngfuncs.Cmd_Argv( 1 ), gEngfuncs.Cmd_Argv( 2 ), gEngfuncs.Cmd_Argv( 3 ), gEngfuncs.Cmd_Argv( 4 ));
}

// P15ck.6: the fog colour unpack (the colour bug) and the renderer reading it
void TestWeatherFog( void )
{
	namespace wf = tf_weather_fog;
	const int cases[4][4] = { { 255, 0, 0, 36 }, { 0, 255, 0, 1 }, { 0, 0, 255, 255 }, { 128, 128, 132, 16 } };
	bool roundTrip = true;
	for( int i = 0; i < 4; i++ )
	{
		int r, g, b, d;
		wf::Unpack( wf::Pack( cases[i][0], cases[i][1], cases[i][2], cases[i][3] ), r, g, b, d );
		roundTrip = roundTrip && r == cases[i][0] && g == cases[i][1] && b == cases[i][2] && d == cases[i][3];
	}
	Check( roundTrip, "fog: Pack / Unpack round-trip (255,0,0,36) (0,255,0,1) (0,0,255,255) (128,128,132,16)" );
	{
		int r, g, b, d;
		const unsigned p = wf::Pack( 255, 0, 0, 36 );
		wf::Unpack( p, r, g, b, d );
		Check( ( p & 0xFF000000u >> 24 ) == 36u && r == 255 && g == 0 && b == 0 && d == 36, "fog: red 255 with density 36 unpacks to red 255 (the old expression gave 36)" );
	}
	Check( fabsf( wf::VisibleShare( wf::kDenseByte, 555.0f ) - 0.5f ) < 0.01f && fabsf( wf::VisibleShare( wf::kLightByte, 1250.0f ) - 0.5f ) < 0.01f, "fog: Dense is half visible at about 555 u, Light at about 1250 u" );
	Check( fabsf( wf::CullDistance( wf::kDenseByte ) - 3135.0f ) < 32.0f && fabsf( wf::BotSightDistance( wf::kDenseByte ) - 1845.0f ) < 19.0f, "fog: the Dense cull distance is about 3135 u and the bot cap about 1845 u" );
	const wf::Colour day = wf::ColourFor( TimeOfDay::Original ), dusk = wf::ColourFor( TimeOfDay::Dusk ), night = wf::ColourFor( TimeOfDay::Night );
	Check( day.r == 128 && day.b == 132 && dusk.r > dusk.b && night.b > night.r && night.r < day.r, "fog: day grey, dusk grey-orange, night dark blue-grey" );
	// the renderer: the packed fog in the movevars gives the right colour and density
	if( tr.movevars && RI )
	{
		const int saveFog = tr.movevars->fog_settings, saveWater = tr.waterlevel;
		const RefParams saveParams = RI->params;
		tr.waterlevel = 0;
		tr.movevars->fog_settings = (int)wf::Pack( 255, 128, 0, 36 );
		RI->params = static_cast<RefParams>( static_cast<int>( RI->params ) & ~static_cast<int>( RP_SKYPORTALVIEW ));
		R_UpdateFogParameters();
		const bool ok = tr.fogEnabled && fabsf( tr.fogColor[0] - 1.0f ) < 0.001f && fabsf( tr.fogColor[1] - powf( 128.0f / 255.0f, 1.0f / 2.2f )) < 0.001f && tr.fogColor[2] == 0.0f && fabsf( tr.fogDensity - 36 * 0.00005f ) < 0.00001f;
		Check( ok, "fog: the renderer shows the packed fog colour (255,128,0) and density 36 (not the density byte as every channel)" );
		tr.movevars->fog_settings = 0;
		R_UpdateFogParameters();
		Check( !tr.fogEnabled && tr.fogDensity == 0.0f, "fog: no packed fog, no fog" );
		tr.movevars->fog_settings = saveFog;
		tr.waterlevel = saveWater;
		RI->params = saveParams;
		R_UpdateFogParameters();
	}
}

void WeatherSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestDecodePath();
	TestSameRules();
	TestSkyBrightness();
	TestWeatherLight();
	TestWeatherFog();
	gEngfuncs.Con_Printf( "tf_weather_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Weather_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_weather_selftest", WeatherSelfTest_f );
	gEngfuncs.pfnAddCommand( "tf_dev_weather_light", DevWeatherLight_f );	// P15ck.4
	gEngfuncs.pfnAddCommand( "tf_dev_weather_tint", DevWeatherTint_f );
}

#endif // TF_DEV_TESTS
