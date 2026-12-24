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
#include "tf_weather_sound.h"
#include "render/tf_weather_precip.h"
#include "render/tf_weather_columns.h"
#include "render/r_weather.h"
#include "event_api.h"
#include "pm_defs.h"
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

// P15ck.5: the rain and snow amounts of a plan (pure)
void TestPrecipParams( void )
{
	namespace pr = tf_weather_precip;
	RainParams rp;
	Plan none;
	Check( !pr::ParamsFor( none, rp ) && rp.dripsPerSecond == 0, "precip: an inactive plan has no TF precipitation (the map's env_rain keeps working)" );

	PickInput in;
	in.family = Family::Open;
	in.seed = 11;
	in.time = tf_weather_choice::HostTime::Dusk;
	in.kind = tf_weather_choice::HostKind::Clear;
	Plan clear = Pick( in );
	Check( !pr::ParamsFor( clear, rp ), "precip: an active plan with precipitation none has no TF precipitation" );

	in.kind = tf_weather_choice::HostKind::Rain;
	Plan rain = Pick( in );
	rain.windX = 50;
	rain.windY = -25;
	rain.storm = false;
	Check( pr::ParamsFor( rain, rp ) && rp.mode == 0 && rp.dripsPerSecond == pr::kRainDrips && rp.distFromPlayer == pr::kRainRadius
		&& rp.windX == 50 * pr::kRainWind && rp.windY == -25 * pr::kRainWind && rp.randX == pr::kRainRand && rp.randY == pr::kRainRand, "precip: rain amounts and wind x4" );

	Plan storm = rain;
	storm.storm = true;
	RainParams sp;
	Check( pr::ParamsFor( storm, sp ) && sp.mode == 0 && sp.dripsPerSecond == pr::kStormDrips && sp.dripsPerSecond > rp.dripsPerSecond
		&& fabsf( sp.windX ) > fabsf( rp.windX ) && sp.windX == 50 * pr::kRainWind * pr::kStormWindMore, "precip: a thunderstorm rains harder with stronger wind" );

	Plan snow = rain;
	snow.precip = Precip::Snow;
	RainParams sn;
	Check( pr::ParamsFor( snow, sn ) && sn.mode == 1 && sn.dripsPerSecond == pr::kSnowDrips && sn.dripsPerSecond < rp.dripsPerSecond && sn.distFromPlayer == pr::kSnowRadius
		&& sn.windX == 50 * pr::kSnowWind && sn.randX == pr::kSnowRand && sn.randX > rp.randX, "precip: snow amounts (fewer, slower, more spread, wind x1)" );

	Plan off = rain;
	off.family = Family::Off;
	Check( !pr::ParamsFor( off, rp ), "precip: family Off gives no precipitation" );
	Plan spl = rain;
	spl.family = Family::Sp;
	Check( !pr::ParamsFor( spl, rp ), "precip: single-player (family Sp) gives no precipitation" );
}

// P15ck.5: the grid maths of the sky columns (pure)
void TestGridMath( void )
{
	namespace c = tf_weather_columns;
	c::Grid g;
	c::InitGrid( g, -672.0f, -672.0f, 1056.0f, 1056.0f );
	Check( g.minX == -704.0f && g.minY == -704.0f && g.nx == 28 && g.ny == 28 && g.cells.size() == 28u * 28u, "columns: the grid corner is aligned to 64 u and covers the world bounds" );
	int idx = -1;
	Check( c::CellOf( g, -704.0f, -704.0f, idx ) && idx == 0, "columns: the lower corner is cell 0" );
	Check( c::CellOf( g, 0.0f, 0.0f, idx ) && idx == 11 * 28 + 11, "columns: 0,0 is in cell 11,11 (boundary on a multiple of 64)" );
	Check( c::CellOf( g, 63.9f, 63.9f, idx ) && idx == 11 * 28 + 11 && c::CellOf( g, 64.0f, 0.0f, idx ) && idx == 11 * 28 + 12, "columns: a cell is 64 u wide" );
	Check( !c::CellOf( g, -705.0f, 0.0f, idx ) && !c::CellOf( g, 0.0f, 2000.0f, idx ) && !c::CellOf( g, 1e9f, 0.0f, idx ), "columns: a point outside the world has no cell" );
	Check( !c::CellOf( g, NAN, 0.0f, idx ), "columns: NaN has no cell" );
	float cx, cy;
	c::CellCenter( g, 11 * 28 + 11, cx, cy );
	Check( cx == 32.0f && cy == 32.0f, "columns: the cell centre is 32 u inside" );

	c::Grid big;
	c::InitGrid( big, -100000.0f, -100000.0f, 100000.0f, 100000.0f );
	Check( big.nx == c::kMaxCells && big.ny == c::kMaxCells && !c::CellOf( big, 99999.0f, 0.0f, idx ), "columns: a very large map is clamped to 512 cells (no weather beyond)" );
	c::Grid empty;
	c::InitGrid( empty, 5.0f, 5.0f, 5.0f, 5.0f );
	Check( empty.nx == 0 && !c::CellOf( empty, 5.0f, 5.0f, idx ), "columns: a world with no area has no cells" );
	c::Grid tiny;
	c::InitGrid( tiny, 0.0f, 0.0f, 10.0f, 10.0f );
	Check( tiny.nx == 1 && tiny.ny == 1 && c::CellOf( tiny, 5.0f, 5.0f, idx ) && idx == 0, "columns: a very small map has one cell" );

	// openness: share of Open among the resolved cells of the 5x5 block
	int done = 0;
	Check( c::OpennessIn( g, 0.0f, 0.0f, 2, &done ) == 0.0f && done == 0, "columns: nothing resolved gives openness 0" );
	for( int dy = -2; dy <= 2; dy++ )
		for( int dx = -2; dx <= 2; dx++ )
			g.cells[(size_t)( 11 + dy ) * 28 + 11 + dx] = (unsigned char)( dx < 0 ? c::Cell::Open : c::Cell::Closed );
	float o = c::OpennessIn( g, 0.0f, 0.0f, 2, &done );
	Check( done == 25 && fabsf( o - 10.0f / 25.0f ) < 1e-5f, "columns: openness is the Open share of the 25 cells (10 of 25)" );
	g.cells[(size_t)11 * 28 + 11] = (unsigned char)c::Cell::Unknown;
	o = c::OpennessIn( g, 0.0f, 0.0f, 2, &done );
	Check( done == 24 && fabsf( o - 10.0f / 24.0f ) < 1e-5f, "columns: an unresolved cell is not counted" );
	Check( c::OpennessIn( g, -700.0f, -700.0f, 2, &done ) >= 0.0f && done <= 9, "columns: a block at the world corner counts only the cells it has" );
	Check( c::BandOf( 0.0f ) == 0 && c::BandOf( 95.0f ) == 0 && c::BandOf( 96.0f ) == 1 && c::BandOf( -1.0f ) == -1, "columns: the viewer height band is 96 u" );
}

// P15ck.5: openness smoothing and the volume curve (pure)
void TestWeatherVolumes( void )
{
	namespace ws = tf_weather_sound;
	Check( fabsf( ws::Smooth( 0.0f, 1.0f, 0.1f ) - 0.1f ) < 1e-6f && fabsf( ws::Smooth( 1.0f, 0.0f, 0.1f ) - 0.9f ) < 1e-6f, "sound: openness moves by at most 0.1 per 0.1 s" );
	Check( ws::Smooth( 0.5f, 0.55f, 0.1f ) == 0.55f && ws::Smooth( 0.5f, 0.5f, 0.1f ) == 0.5f && ws::Smooth( 0.5f, 1.0f, 0.0f ) == 0.5f, "sound: a small step reaches the target, a zero frame time changes nothing" );
	Check( fabsf( ws::RainVolume( 1.0f ) - 0.35f ) < 1e-6f && fabsf( ws::RainVolume( 0.0f ) - 0.0875f ) < 1e-6f, "sound: rain volume is 0.35 in the open and 0.0875 (a quarter) indoors" );
	Check( ws::RainVolume( 2.0f ) == ws::RainVolume( 1.0f ) && ws::RainVolume( -1.0f ) == ws::RainVolume( 0.0f ), "sound: openness is clamped to 0..1" );
	Check( fabsf( ws::WindVolume( 1.0f ) - 0.25f ) < 1e-6f && fabsf( ws::WindVolume( 0.0f ) - 0.0625f ) < 1e-6f, "sound: the wind loop is 0.25 x the same curve" );
	Check( ws::RainVolume( 0.5f ) > ws::RainVolume( 0.2f ) && ws::RainVolume( 0.2f ) > ws::RainVolume( 0.0f ), "sound: the volume rises with openness" );

	PickInput in;
	in.family = Family::Open;
	in.seed = 3;
	in.kind = tf_weather_choice::HostKind::Rain;
	Plan rain = Pick( in );
	rain.storm = false;
	Plan storm = rain;
	storm.storm = true;
	Plan snow = rain;
	snow.precip = Precip::Snow;
	Plan clear = rain;
	clear.precip = Precip::None;
	Plan off = rain;
	off.family = Family::Off;
	Check( ws::LoopsFor( rain ) == ws::kLoopRain && ws::LoopsFor( storm ) == ( ws::kLoopRain | ws::kLoopWind ) && ws::LoopsFor( snow ) == ws::kLoopColdWind
		&& ws::LoopsFor( clear ) == 0 && ws::LoopsFor( off ) == 0, "sound: rain plays the rain loop, a storm adds wind, snow plays the cold wind, clear and Off play nothing" );
}

bool OnWeatherMap( void )
{
	const char *n = gEngfuncs.pfnGetLevelName();
	return n && strstr( n, "tf_weather" ) != NULL;
}

// P15ck.5 (test map tf_weather): the open-sky area is exactly the courtyard and no drop ends inside the room
void TestWeatherSkyColumns( void )
{
	namespace c = tf_weather_columns;
	if( !OnWeatherMap() )
	{
		gEngfuncs.Con_Printf( "SKIP weather columns: load the map tf_weather first\n" );
		return;
	}
	c::Reset();
	c::SetUnlimitedBudget( true );
	const c::Grid &g = c::GridRef();
	int mismatches = 0, open = 0, badSky = 0;
	const int n = (int)g.cells.size();
	for( int i = 0; i < n; i++ )
	{
		float x, y, sz = 0.0f;
		c::CellCenter( g, i, x, y );
		const c::Cell got = c::Resolve( x, y, 64.0f, sz );
		const bool want = x > 0.0f && x < 1024.0f && y > 0.0f && y < 1024.0f;	// the courtyard
		if(( got == c::Cell::Open ) != want ) mismatches++;
		if( got == c::Cell::Open )
		{
			open++;
			if( sz < 760.0f || sz > 800.0f ) { if( !badSky ) gEngfuncs.Con_Printf( "first bad skyZ %.2f at %.0f %.0f\n", sz, x, y ); badSky++; }
		}
	}
	gEngfuncs.Con_Printf( "weather columns: %d cells, %d open, %d mismatches\n", n, open, mismatches );
	Check( n > 0 && mismatches == 0 && open == 16 * 16, "weather: the open-sky cells are exactly the courtyard (256 cells of 64 u), nothing under the room roof, in the tunnel or in a solid" );
	Check( badSky == 0, "weather: an open cell starts its drops just under the sky (z 760 to 800, the top of the sky ceiling)" );

	// a viewer in the room: 2000 candidate drops around him; none starts or ends inside the room (no wind), every one ends on the courtyard floor
	int made = 0, inRoom = 0, belowFloor = 0;
	for( int i = 0; i < 2000; i++ )
	{
		const float x = -300.0f + gEngfuncs.pfnRandomFloat( -800.0f, 800.0f ), y = 256.0f + gEngfuncs.pfnRandomFloat( -800.0f, 800.0f );
		Vector start;
		float death = 0.0f;
		bool water = false;
		if( !R_WeatherDropFrom( x, y, 64.0f, true, 0.0f, 0.0f, start, death, water ))
			continue;
		made++;
		if( x < 0.0f && y > 0.0f && y < 512.0f ) inRoom++;
		if( death < -0.5f ) belowFloor++;
	}
	gEngfuncs.Con_Printf( "weather drops from the room: %d of 2000 made, %d in the room, %d under the floor\n", made, inRoom, belowFloor );
	Check( made > 100 && inRoom == 0 && belowFloor == 0, "weather: 2000 candidates around a viewer in the room: none ends inside the room, all end on the courtyard floor or a crate" );

	// a viewer in the room never reads Open
	int roomOpen = 0;
	for( float y = 32.0f; y < 512.0f; y += 64.0f )
		for( float x = -608.0f; x < 0.0f; x += 64.0f )
		{
			float sz;
			if( c::Resolve( x, y, 64.0f, sz ) == c::Cell::Open ) roomOpen++;
		}
	Check( roomOpen == 0, "weather: a trace from inside the room never reports Open" );
	float o = c::Openness( -300.0f, 256.0f, 64.0f ), oc = c::Openness( 512.0f, 512.0f, 64.0f ), ot = c::Openness( 512.0f, -300.0f, 64.0f );
	Check( o == 0.0f && oc == 1.0f && ot == 0.0f, "weather: openness is 0 in the room and in the tunnel, 1 in the middle of the courtyard" );

	c::SetUnlimitedBudget( false );
	c::Reset();
}

// P15ck.5: a bot standing in the courtyard does not stop a drop (world-only traces)
void TestWeatherTraceIgnoresEntities( void )
{
	cl_entity_t *me = gEngfuncs.GetLocalPlayer();
	cl_entity_t *other = NULL;
	for( int i = 1; i <= 32; i++ )
	{
		cl_entity_t *e = gEngfuncs.GetEntityByIndex( i );
		if( e && e != me && e->player && e->model && e->curstate.solid != SOLID_NOT )
		{
			other = e;
			break;
		}
	}
	if( !other )
	{
		gEngfuncs.Con_Printf( "SKIP weather trace vs entities: no other player (add a bot: addbot / tf_bot_add)\n" );
		return;
	}
	const Vector o = other->origin;
	Vector start( o.x, o.y, o.z + 120.0f ), end( o.x, o.y, o.z - 300.0f );
	pmtrace_t plain, world;
	gEngfuncs.pEventAPI->EV_SetUpPlayerPrediction( false, true );
	gEngfuncs.pEventAPI->EV_PushPMStates();
	gEngfuncs.pEventAPI->EV_SetSolidPlayers( -1 );
	gEngfuncs.pEventAPI->EV_SetTraceHull( 2 );
	gEngfuncs.pEventAPI->EV_PlayerTrace( start, end, PM_NORMAL, -1, &plain );
	gEngfuncs.pEventAPI->EV_PlayerTrace( start, end, PM_WORLD_ONLY, -1, &world );
	gEngfuncs.pEventAPI->EV_PopPMStates();
	gEngfuncs.Con_Printf( "weather trace through a player at z=%.0f: normal trace ends z=%.1f (ent %d), world-only ends z=%.1f (ent %d)\n", o.z, plain.endpos.z, plain.ent, world.endpos.z, world.ent );
	Check( world.endpos.z < o.z - 20.0f && world.ent <= 0, "weather: a world-only down trace through a player ends on the floor, not on him" );
	if( !( plain.ent > 0 ))
		gEngfuncs.Con_Printf( "NOTE: the normal trace did not hit the player either in this run (the control is informational)\n" );
}

void WeatherColumnsTest_f( void )
{
	g_passed = g_failed = 0;
	TestWeatherSkyColumns();
	TestWeatherTraceIgnoresEntities();
	gEngfuncs.Con_Printf( "tf_weather_columns_test: %d passed, %d failed\n", g_passed, g_failed );
}

void WeatherFps_f( void )
{
	const float s = gEngfuncs.Cmd_Argc() > 1 ? (float)atof( gEngfuncs.Cmd_Argv( 1 )) : 5.0f;
	R_WeatherFpsBegin( s );
	gEngfuncs.Con_Printf( "tf_dev_weather_fps: measuring %.1f s of client time\n", s );
}

void WeatherStats_f( void )
{
	WeatherStats st;
	R_WeatherGetStats( st );
	namespace c = tf_weather_columns;
	gEngfuncs.Con_Printf( "TFWEATHERSTATS tf=%d mode=%d dps=%d drops=%d fx=%d spawned=%d dropped=%d cells_resolved=%d openness=%.2f smoothed=%.2f rainvol=%.3f windvol=%.3f\n",
		st.tfActive ? 1 : 0, st.mode, st.dripsPerSecond, st.dripsAlive, st.fxAlive, st.spawnedLastSecond, st.droppedLastSecond, c::ResolvedTotal(),
		c::OpennessIn( c::GridRef(), gEngfuncs.GetLocalPlayer()->origin.x, gEngfuncs.GetLocalPlayer()->origin.y, c::kOpenRadius, NULL ),
		tf_weather_sound::CurrentOpenness(), tf_weather_sound::CurrentRainVolume(), tf_weather_sound::CurrentWindVolume() );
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
	TestPrecipParams();
	TestGridMath();
	TestWeatherVolumes();
	TestWeatherLight();
	TestWeatherFog();
	gEngfuncs.Con_Printf( "tf_weather_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Weather_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_weather_selftest", WeatherSelfTest_f );
	gEngfuncs.pfnAddCommand( "tf_weather_columns_test", WeatherColumnsTest_f );	// P15ck.5 (on the map tf_weather)
	gEngfuncs.pfnAddCommand( "tf_dev_weather_stats", WeatherStats_f );
	gEngfuncs.pfnAddCommand( "tf_dev_weather_fps", WeatherFps_f );
	gEngfuncs.pfnAddCommand( "tf_dev_weather_light", DevWeatherLight_f );	// P15ck.4
	gEngfuncs.pfnAddCommand( "tf_dev_weather_tint", DevWeatherTint_f );
}

#endif // TF_DEV_TESTS
