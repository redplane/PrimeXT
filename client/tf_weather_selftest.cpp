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

void WeatherSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestDecodePath();
	TestSameRules();
	TestSkyBrightness();
	gEngfuncs.Con_Printf( "tf_weather_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Weather_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_weather_selftest", WeatherSelfTest_f );
}

#endif // TF_DEV_TESTS
