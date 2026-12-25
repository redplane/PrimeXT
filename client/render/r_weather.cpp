/*
r_weather.cpp - rain and snow code based on original code by BUzer
Copyright (C) 2011 Uncle Mike

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

#include "hud.h"
#include "utils.h"
#include "pm_defs.h"
#include "event_api.h"
#include "triangleapi.h"
#include "custom_alloc.h"
#include "parsemsg.h"
#include "enginefeatures.h"
#include "r_weather.h"
#include "gl_local.h"
#include "gl_debug.h"
#include "matrix.h"
#include <mathlib.h>
#include "r_efx.h"
#include "tf_weather_client.h"
#include "tf_weather_columns.h"
#include "tf_weather_sound.h"
#include "tf_weather_storm_client.h"
#ifdef TF_DEV_TESTS
#include <chrono>
#endif

void WaterLandingEffect( cl_drip *drip );
void ParseRainFile( void );

struct RainSettings
{
	int	dripsPerSecond;
	float	distFromPlayer;
	float	windX, windY;
	float	randX, randY;
	int	weatherMode;	// 0 - rain, 1 - snow (MODE_RAIN, MODE_SNOW)
	float	globalHeight;
};

RainSettings Rain;
static RainSettings g_mapRain;	// the map's own env_rain / rain file values, kept while the weather plan's precipitation drives Rain (P15ck.5)
static bool g_tfActive = false;
static float g_tfSizeScale = 1.0f;	// the plan's snowflake size scale while g_tfActive
static float g_tfAlphaScale = 1.0f;	// the plan's drop opacity scale while g_tfActive
static int g_statSpawned = 0, g_statDropped = 0, g_statSpawnedLast = 0, g_statDroppedLast = 0;
static double g_statNext = 0.0;
#ifdef TF_DEV_TESTS
static cvar_t *tf_dev_weather_cells = NULL;
static double g_fpsStart = 0.0, g_fpsLength = 0.0;
static int g_fpsFrames = 0;
static double g_fpsProcessMs = 0.0, g_fpsDrawMs = 0.0;	// CPU time spent in ProcessRain / the draw calls during the measurement
static cvar_t *tf_dev_weather_size = NULL;
static cvar_t *tf_dev_weather_drips = NULL, *tf_dev_weather_radius = NULL, *tf_dev_weather_alpha = NULL;	// tuning overrides (0 = the plan's value / 1)
#endif

MemBlock<cl_drip>	g_dripsArray( MAXDRIPS );
MemBlock<cl_rainfx>	g_fxArray( MAXFX );

cvar_t		*cl_debug_rain = NULL;

double		rain_curtime;	// current time
double		rain_oldtime;	// last time we have updated drips
double		rain_timedelta;	// difference between old time and current time
double		rain_nextspawntime;	// when the next drip should be spawned
int		dripcounter = 0;
int		fxcounter = 0;

static Vector	rain_mins, rain_maxs; // for vis culling
static Vector	m_vertexarray[MAX_RAIN_VERTICES];
static byte	m_colorarray[MAX_RAIN_VERTICES][4];
static Vector2D	m_coordsarray[MAX_RAIN_VERTICES];
static word	m_indexarray[MAX_RAIN_INDICES];
static int	m_iNumVerts, m_iNumIndex;

static void ClearDrips( void )
{
	g_dripsArray.Clear();
	dripcounter = 0;
}

bool R_WeatherTfActive( void ) { return g_tfActive; }

/*
=================================
R_SetWeatherParams

P15ck.5: the weather plan's rain or snow takes over (nullptr gives control back to the map's env_rain)
=================================
*/
void R_SetWeatherParams( const RainParams *p )
{
	if( p )
	{
		if( !g_tfActive )
		{
			g_mapRain = Rain;
			g_tfActive = true;
			ClearDrips();
		}
		else if( p->mode != Rain.weatherMode )
			ClearDrips();	// rain to snow (a forced plan): no flakes falling as rain

		Rain.dripsPerSecond = p->dripsPerSecond;
		Rain.distFromPlayer = p->distFromPlayer;
		Rain.windX = p->windX;
		Rain.windY = p->windY;
		Rain.randX = p->randX;
		Rain.randY = p->randY;
		Rain.weatherMode = p->mode;
		g_tfAlphaScale = p->alphaScale;
		g_tfSizeScale = p->sizeScale;
		Rain.globalHeight = RI->view.origin.z + tf_weather_precip::kDropHeight;
	}
	else if( g_tfActive )
	{
		Rain = g_mapRain;
		g_tfActive = false;
		ClearDrips();
	}
}

/*
=================================
R_WeatherDropFrom

One candidate drop. Every trace is world-only: a player, a bot or a ghost never stops a drop.
=================================
*/
bool R_WeatherDropFrom( float x, float y, float viewZ, bool tf, float xDelta, float yDelta, Vector &start, float &deathHeight, bool &inWater )
{
	const float speed = ( Rain.weatherMode == MODE_RAIN ) ? DRIPSPEED : SNOWSPEED;
	const float falltime = 4096.0f / speed;	// the trace follows the drop's own path down 4096 u

	float startZ = Rain.globalHeight;
	if( tf )
	{
		float skyZ = 0.0f;
		if( tf_weather_columns::Resolve( x, y, viewZ, skyZ ) != tf_weather_columns::Cell::Open )
			return false;	// a roof, a tunnel, a solid, or a column that waits to be resolved: no drop
		startZ = Q_min( skyZ, viewZ + tf_weather_precip::kDropHeight );
	}

	start = Vector( x, y, startZ );
	Vector vecEnd( falltime * xDelta, falltime * yDelta, -4096.0f );

	pmtrace_t pmtrace;

	// FIXME: use VisTraceLine instead to handle func_water
	gEngfuncs.pEventAPI->EV_SetTraceHull( 2 );
	gEngfuncs.pEventAPI->EV_PlayerTrace( start, start + vecEnd, PM_WORLD_ONLY, -1, &pmtrace );

	if( pmtrace.startsolid || pmtrace.allsolid )
		return false; // drip cannot be placed

	// falling to water?
	int contents = POINT_CONTENTS( pmtrace.endpos );
	inWater = false;

	if( contents == CONTENTS_WATER )
	{
		int waterEntity = WATER_ENTITY( pmtrace.endpos );
		if( waterEntity > 0 )
		{
			cl_entity_t *pwater = GET_ENTITY( waterEntity );

			if( pwater && ( pwater->model != NULL ))
			{
				deathHeight = pwater->curstate.maxs.z - 1.0f;
				inWater = true;

				if( !Mod_BoxVisible( pwater->curstate.mins, pwater->curstate.maxs, Mod_GetCurrentVis( )))
					inWater = false; // not error, just water out of PVS
			}
			else
			{
				ALERT( at_error, "rain: can't get water entity\n");
				return false;
			}
		}
		else
		{
			ALERT( at_error, "rain: water is not func_water entity\n");
			return false;
		}
	}
	else
	{
		deathHeight = pmtrace.endpos.z;
	}

	// just in case..
	if( deathHeight > start.z )
	{
		ALERT( at_error, "rain: can't create drip in water\n");
		return false;
	}
	return true;
}

/*
=================================
TF_FrameUpdate

P15ck.5, once per frame: the plan's precipitation and the loops follow the server's plan (single-player and an Off server have no plan: the map's env_rain works as before)
=================================
*/
#ifdef TF_DEV_TESTS
// tf_dev_weather_cells 1: the resolved cells around the viewer as vertical lines, green Open and red Closed (an Unknown cell is not drawn)
static void TF_DrawCells( void )
{
	namespace tc = tf_weather_columns;
	const tc::Grid &g = tc::GridRef();
	int index;
	if( !tc::CellOf( g, RI->view.origin.x, RI->view.origin.y, index ))
		return;
	const int cx = index % g.nx, cy = index / g.nx;
	for( int dy = -8; dy <= 8; dy++ )
	{
		for( int dx = -8; dx <= 8; dx++ )
		{
			const int xx = cx + dx, yy = cy + dy;
			if( xx < 0 || yy < 0 || xx >= g.nx || yy >= g.ny )
				continue;
			const int i = yy * g.nx + xx;
			const tc::Cell st = (tc::Cell)g.cells[i];
			if( st == tc::Cell::Unknown )
				continue;
			float x, y;
			tc::CellCenter( g, i, x, y );
			const float z0 = RI->view.origin.z - 40.0f;
			float a[3] = { x, y, z0 }, b[3] = { x, y, z0 + ( st == tc::Cell::Open ? 48.0f : 24.0f ) };
			gEngfuncs.pEfxAPI->R_ParticleLine( a, b, st == tc::Cell::Open ? 0 : 255, st == tc::Cell::Open ? 255 : 0, 0, 0.05f );
		}
	}
}
#endif

static void TF_FrameUpdate( void )
{
	if( rain_timedelta == 0 )
		return;	// a second scene pass of the same frame

#ifdef TF_DEV_TESTS
	if( g_fpsLength > 0.0 )
	{
		if( g_fpsFrames == 0 ) g_fpsStart = rain_curtime;
		g_fpsFrames++;
		if( rain_curtime - g_fpsStart >= g_fpsLength )
		{
			gEngfuncs.Con_Printf( "TFWEATHERFPS frames=%d seconds=%.2f fps=%.1f tf=%d drops=%d weather_cpu_ms_per_frame=%.3f (spawn+update %.3f, draw %.3f) frame_ms=%.3f\n", g_fpsFrames, rain_curtime - g_fpsStart, (double)g_fpsFrames / ( rain_curtime - g_fpsStart ), g_tfActive ? 1 : 0, dripcounter,
				( g_fpsProcessMs + g_fpsDrawMs ) / g_fpsFrames, g_fpsProcessMs / g_fpsFrames, g_fpsDrawMs / g_fpsFrames, 1000.0 * ( rain_curtime - g_fpsStart ) / g_fpsFrames );
			g_fpsProcessMs = g_fpsDrawMs = 0.0;
			g_fpsLength = 0.0;
			g_fpsFrames = 0;
		}
	}
#endif

	tf_weather_columns::BeginFrame();

	RainParams p;
	const bool tf = tf_weather_client::Active() && tf_weather_precip::ParamsFor( tf_weather_client::Current(), p );
#ifdef TF_DEV_TESTS
	if( tf && tf_dev_weather_drips && tf_dev_weather_drips->value > 0 ) p.dripsPerSecond = (int)tf_dev_weather_drips->value;
	if( tf && tf_dev_weather_radius && tf_dev_weather_radius->value > 0 ) p.distFromPlayer = tf_dev_weather_radius->value;
#endif
	R_SetWeatherParams( tf ? &p : NULL );

	float open = 0.0f;
	if( tf )
		open = tf_weather_columns::Openness( RI->view.origin.x, RI->view.origin.y, RI->view.origin.z );
	const float org[3] = { RI->view.origin.x, RI->view.origin.y, RI->view.origin.z };
	tf_weather_sound::Frame( tf_weather_client::Current(), tf, open, (float)rain_timedelta, org );
	tf_weather_storm_client::Frame( org );	// P15ck.7: the lightning flash and the thunder of the current strike (nothing outside a strike)
#ifdef TF_DEV_TESTS
	if( tf && tf_dev_weather_cells && tf_dev_weather_cells->value )
		TF_DrawCells();
#endif

	if( rain_curtime >= g_statNext )
	{
		g_statNext = rain_curtime + 1.0;
		g_statSpawnedLast = g_statSpawned;
		g_statDroppedLast = g_statDropped;
		g_statSpawned = g_statDropped = 0;
	}
}

/*
=================================
ProcessRain

Must think every frame.
=================================
*/
void ProcessRain( void )
{
	rain_oldtime = rain_curtime; // save old time
	rain_curtime = tr.time;
	rain_timedelta = rain_curtime - rain_oldtime;

	// first frame
	if( rain_oldtime == 0 )
	{
		// fix first frame bug with nextspawntime
		rain_nextspawntime = rain_curtime;
		ParseRainFile();
		return;
	}

	TF_FrameUpdate();

	if(( !Rain.dripsPerSecond && g_dripsArray.IsClear( )) || rain_timedelta > 0.1f )
	{
		rain_timedelta = Q_min( rain_timedelta, 0.1f );

		// keep nextspawntime correct
		rain_nextspawntime = rain_curtime;
		return;
	}

	if( rain_timedelta == 0 ) return; // not in pause

	double timeBetweenDrips = 1.0 / (double)Rain.dripsPerSecond;

	if( !g_dripsArray.StartPass( ))
	{
		Rain.dripsPerSecond = 0; // disable rain
		ALERT( at_error, "rain: failed to allocate memory block!\n" );
		return;
	}

	cl_drip *curDrip = g_dripsArray.GetCurrent();

	// save debug info
	float debug_lifetime = 0;
	int debug_howmany = 0;
	int debug_attempted = 0;
	int debug_dropped = 0;

	ClearBounds( rain_mins, rain_maxs );

	while( curDrip != NULL ) // go through list
	{
		if( Rain.weatherMode == MODE_RAIN )
			curDrip->origin.z -= rain_timedelta * DRIPSPEED;
		else if( Rain.weatherMode == MODE_SNOW )
			curDrip->origin.z -= rain_timedelta * SNOWSPEED;
		else return;

		curDrip->origin.x += rain_timedelta * curDrip->xDelta;
		curDrip->origin.y += rain_timedelta * curDrip->yDelta;
#if 1
		// unrolled version of AddPointToBounds (perf)
		if( curDrip->origin[0] < rain_mins[0] ) rain_mins[0] = curDrip->origin[0];
		if( curDrip->origin[0] > rain_maxs[0] ) rain_maxs[0] = curDrip->origin[0];
		if( curDrip->origin[1] < rain_mins[1] ) rain_mins[1] = curDrip->origin[1];
		if( curDrip->origin[1] > rain_maxs[1] ) rain_maxs[1] = curDrip->origin[1];
		if( curDrip->origin[2] < rain_mins[2] ) rain_mins[2] = curDrip->origin[2];
		if( curDrip->origin[2] > rain_maxs[2] ) rain_maxs[2] = curDrip->origin[2];
#else
		AddPointToBounds( curDrip->origin, rain_mins, rain_maxs );
#endif		
		// remove drip if its origin lower than minHeight
		if( curDrip->origin.z < curDrip->minHeight ) 
		{
			if( curDrip->landInWater )
				WaterLandingEffect( curDrip ); // create water rings

			if( cl_debug_rain->value )
			{
				debug_lifetime += (rain_curtime - curDrip->birthTime);
				debug_howmany++;
			}
			
			g_dripsArray.DeleteCurrent();
			dripcounter--;
		}
		else
			g_dripsArray.MoveNext();

		curDrip = g_dripsArray.GetCurrent();
	}

	int maxDelta; // maximum height randomize distance

	if( Rain.weatherMode == MODE_RAIN )
		maxDelta = DRIPSPEED * rain_timedelta; // for rain
	else
		maxDelta = SNOWSPEED * rain_timedelta; // for snow

	while( rain_nextspawntime < rain_curtime )
	{
		rain_nextspawntime += timeBetweenDrips;		

		if( cl_debug_rain->value )
			debug_attempted++;

		// check for overflow
		if( dripcounter < MAXDRIPS )
		{
			Vector vecStart;
			float deathHeight = 0.0f;
			bool inWater = false;

			const float x = RANDOM_FLOAT( RI->view.origin.x - Rain.distFromPlayer, RI->view.origin.x + Rain.distFromPlayer );
			const float y = RANDOM_FLOAT( RI->view.origin.y - Rain.distFromPlayer, RI->view.origin.y + Rain.distFromPlayer );
			const float xDelta = Rain.windX + RANDOM_FLOAT( Rain.randX * -1, Rain.randX );
			const float yDelta = Rain.windY + RANDOM_FLOAT( Rain.randY * -1, Rain.randY );

			if( !R_WeatherDropFrom( x, y, RI->view.origin.z, g_tfActive, xDelta, yDelta, vecStart, deathHeight, inWater ))
			{
				g_statDropped++;
				if( cl_debug_rain->value )
					debug_dropped++;
				continue;
			}
			g_statSpawned++;

			cl_drip *newClDrip = g_dripsArray.Allocate();

			if( !newClDrip )
			{
				Rain.dripsPerSecond = 0; // disable rain
				ALERT( at_error, "rain: failed to allocate object!\n" );
				return;
			}

			newClDrip->startZ = vecStart.z;
			vecStart.z -= RANDOM_FLOAT( 0, maxDelta ); // randomize a bit

			newClDrip->alpha = RANDOM_FLOAT( 0.12f, 0.2f );
			if( g_tfActive ) newClDrip->alpha = Q_min( 1.0f, newClDrip->alpha * g_tfAlphaScale );
#ifdef TF_DEV_TESTS
			if( tf_dev_weather_alpha && tf_dev_weather_alpha->value > 0.0f && g_tfActive ) newClDrip->alpha = Q_min( 1.0f, newClDrip->alpha * tf_dev_weather_alpha->value );
#endif
			newClDrip->origin = vecStart;

			newClDrip->xDelta = xDelta;
			newClDrip->yDelta = yDelta;

			newClDrip->birthTime = rain_curtime; // store time when it was spawned
			newClDrip->minHeight = deathHeight;
			newClDrip->landInWater = inWater ? 1 : 0;

			// add to first place in chain
			dripcounter++;
		}
		else
		{
			ALERT( at_error, "rain: Drip limit overflow!\n" );
			return;
		}
	}

	if( cl_debug_rain->value )
	{
		// print debug info
		gEngfuncs.Con_NPrintf( 1, "rain info: Drips exist: %i\n", dripcounter );
		gEngfuncs.Con_NPrintf( 2, "rain info: FX's exist: %i\n", fxcounter );
		gEngfuncs.Con_NPrintf( 3, "rain info: Attempted/Dropped: %i, %i\n", debug_attempted, debug_dropped );

		if( debug_howmany )
		{
			float ave = debug_lifetime / (float)debug_howmany;
			gEngfuncs.Con_NPrintf( 4, "rain info: Average drip life time: %f\n", ave );
		}
		else
			gEngfuncs.Con_NPrintf( 4, "rain info: Average drip life time: --\n" );
	}
}

/*
=================================
WaterLandingEffect
=================================
*/
void WaterLandingEffect( cl_drip *drip )
{
	if( fxcounter >= MAXFX )
	{
		ALERT( at_error, "rain: FX limit overflow!\n" );
		return;
	}	
	
	cl_rainfx *newFX = g_fxArray.Allocate();
	if( !newFX )
	{
		ALERT( at_error, "rain: failed to allocate FX object!\n" );
		return;
	}
			
	newFX->alpha = RANDOM_FLOAT( 0.6f, 0.9f );
	newFX->origin = drip->origin; 
	newFX->origin.z = drip->minHeight - 1; // correct position
			
	newFX->birthTime = tr.time;
	newFX->life = RANDOM_FLOAT( 0.7f, 1.0f );

	// add to first place in chain
	fxcounter++;
}

/*
=================================
ProcessFXObjects

Remove all fx objects with out time to live
Call every frame before ProcessRain
=================================
*/
void ProcessFXObjects( void )
{
	if( !g_fxArray.StartPass( ))
	{
		Rain.dripsPerSecond = 0; // disable rain
		ALERT( at_error, "rain: failed to allocate FX object!\n" );
		return;
	}

	cl_rainfx* curFX = g_fxArray.GetCurrent();

	while( curFX != NULL ) // go through FX objects list
	{
		// delete current?
		if(( curFX->birthTime + curFX->life ) < rain_curtime )
		{
			g_fxArray.DeleteCurrent();					
			fxcounter--;
		}
		else
			g_fxArray.MoveNext();

		curFX = g_fxArray.GetCurrent();
	}
}

/*
=================================
ResetRain
clear memory, delete all objects
=================================
*/
void R_ResetWeather( void )
{
	// delete all drips
	g_dripsArray.Clear();
	g_fxArray.Clear();
	
	dripcounter = 0;
	fxcounter = 0;

	// P15ck.5: a new map: the column cache is freed and the loops stop
	tf_weather_columns::Reset();
	tf_weather_sound::Stop();

	R_InitWeather();
}

/*
=================================
InitRain
initialze system
=================================
*/
void R_InitWeather( void )
{
	cl_debug_rain = CVAR_REGISTER( "cl_debug_rain", "0", 0 ); 
#ifdef TF_DEV_TESTS
	tf_dev_weather_cells = CVAR_REGISTER( "tf_dev_weather_cells", "0", 0 );
	tf_dev_weather_size = CVAR_REGISTER( "tf_dev_weather_size", "0", 0 );
	tf_dev_weather_drips = CVAR_REGISTER( "tf_dev_weather_drips", "0", 0 );
	tf_dev_weather_radius = CVAR_REGISTER( "tf_dev_weather_radius", "0", 0 );
	tf_dev_weather_alpha = CVAR_REGISTER( "tf_dev_weather_alpha", "1", 0 );	// multiplies the plan's own scale
#endif
	memset( &Rain, 0, sizeof( Rain ));
	memset( &g_mapRain, 0, sizeof( g_mapRain ));
	g_tfActive = false;

	rain_nextspawntime = 0;
	rain_oldtime = 0;
	rain_curtime = 0;
}

/*
===========================
ParseRainFile

List of settings:
	drips 	- max raindrips\snowflakes
	distance 	- radius of rain\snow
	windx 	- wind shift X
	windy 	- wind shift Y
	randx 	- random shift X
	randy 	- random shift Y
	mode 	- rain = 0 \ snow =1
	height	- max height to create raindrips\snowflakes
===========================
*/
void ParseRainFile( void )
{
	if( Rain.distFromPlayer || Rain.dripsPerSecond || Rain.globalHeight )
		return;	// already specified?

	char mapname[64];
	char token[64];
	char *afile, *pfile;

	Q_strcpy( mapname, gEngfuncs.pfnGetLevelName( ));
	if( !Q_strlen( mapname ))
	{
		ALERT( at_error, "rain: unable to read map name\n");
		return;
	}

	COM_StripExtension( mapname );
	COM_DefaultExtension( mapname, ".pcs" );

	afile = (char *)gEngfuncs.COM_LoadFile( mapname, 5, NULL);
	pfile = afile;

	// no rain specified for this map
	if( !pfile ) return;

	while( 1 )
	{
		pfile = COM_ParseFile( pfile, token );
		if( !pfile ) break;

		if( !Q_stricmp( token, "drips" )) // dripsPerSecond
		{
			pfile = COM_ParseFile( pfile, token );
			Rain.dripsPerSecond = Q_atoi( token );
		}
		else if( !Q_stricmp( token, "distance" )) // distFromPlayer
		{
			pfile = COM_ParseFile( pfile, token );
			Rain.distFromPlayer = Q_atof( token );
		}
		else if( !Q_stricmp( token, "windx" )) // windX
		{
			pfile = COM_ParseFile( pfile, token );
			Rain.windX = Q_atof( token );
		}
		else if( !Q_stricmp( token, "windy" )) // windY
		{
			pfile = COM_ParseFile( pfile, token );
			Rain.windY = Q_atof( token );		
		}
		else if( !Q_stricmp( token, "randx" )) // randX
		{
			pfile = COM_ParseFile( pfile, token );
			Rain.randX = Q_atof( token );
		}
		else if( !Q_stricmp( token, "randy" )) // randY
		{
			pfile = COM_ParseFile(pfile, token);
			Rain.randY = Q_atof(token);
		}
		else if( !Q_stricmp( token, "mode" )) // weatherMode
		{
			pfile = COM_ParseFile( pfile, token );
			Rain.weatherMode = Q_atoi( token );
		}
		else if( !Q_stricmp( token, "height" )) // globalHeight
		{
			pfile = COM_ParseFile( pfile, token );
			Rain.globalHeight = Q_atof( token );
		}
		else
		{
			ALERT( at_error, "rain: unknown token %s in file %s\n", token, mapname );
		}
	}
	
	gEngfuncs.COM_FreeFile( afile );
}

/*
=================================
R_ParseRainMessage
=================================
*/
void R_ParseRainMessage( void )
{
	// P15ck.5: while the weather plan's rain or snow is on, the map's message is stored and applied when the plan has no precipitation again
	RainSettings &dst = g_tfActive ? g_mapRain : Rain;

	dst.dripsPerSecond = READ_SHORT();
	dst.distFromPlayer = READ_COORD();
	dst.windX = READ_COORD();
	dst.windY = READ_COORD();
	dst.randX = READ_COORD();
	dst.randY = READ_COORD();
	dst.weatherMode = READ_SHORT();
	dst.globalHeight= READ_COORD();
}

//-----------------------------------------------------
/*
=================================
DrawRain

draw raindrips and snowflakes
=================================
*/
void DrawRain( void )
{
	if( g_dripsArray.IsClear( ))
		return; // no drips to draw

	if( !Mod_BoxVisible( rain_mins, rain_maxs, Mod_GetCurrentVis( )))
		return; // rain volume is invisible

	SpriteHandle hsprTexture;

	if( Rain.weatherMode == MODE_RAIN )
		hsprTexture = LoadSprite( "sprites/raindrop.spr" ); // load rain sprite
	else if( Rain.weatherMode == MODE_SNOW )
		hsprTexture = LoadSprite( "sprites/snowflake.spr" ); // load snow sprite
	else hsprTexture = 0;

	if( !hsprTexture ) return;

	// usual triapi stuff
	const model_s *pTexture = gEngfuncs.GetSpritePointer( hsprTexture );
	if( !gEngfuncs.pTriAPI->SpriteTexture(( struct model_s *)pTexture, 0 ))
		return;

	gEngfuncs.pTriAPI->RenderMode( kRenderTransAdd );
	
	m_iNumVerts = m_iNumIndex = 0;

	// go through drips list
	g_dripsArray.StartPass();
	cl_drip *Drip = g_dripsArray.GetCurrent();

	pglEnableClientState( GL_VERTEX_ARRAY );
	pglVertexPointer( 3, GL_FLOAT, 0, m_vertexarray );

	pglEnableClientState( GL_TEXTURE_COORD_ARRAY );
	pglTexCoordPointer( 2, GL_FLOAT, 0, m_coordsarray );

	pglEnableClientState( GL_COLOR_ARRAY );
	pglColorPointer( 4, GL_UNSIGNED_BYTE, 0, m_colorarray );

	if( Rain.weatherMode == MODE_RAIN )
	{
		while( Drip != NULL )
		{
			// cull invisible drips
			if( R_CullSphere( Drip->origin, SNOW_SPRITE_HALFSIZE + 1 ))
			{
				g_dripsArray.MoveNext();
				Drip = g_dripsArray.GetCurrent();
				continue;
			}

			if(( m_iNumVerts + 4 ) >= MAX_RAIN_VERTICES )
			{
				// it's time to flush
				if( GL_Support( R_DRAW_RANGEELEMENTS_EXT ))
					pglDrawRangeElements( GL_TRIANGLES, 0, m_iNumVerts, m_iNumIndex, GL_UNSIGNED_SHORT, m_indexarray );
				else pglDrawElements( GL_TRIANGLES, m_iNumIndex, GL_UNSIGNED_SHORT, m_indexarray );
				r_stats.c_total_tris += (m_iNumVerts - 2);
				m_iNumVerts = m_iNumIndex = 0;
				r_stats.num_flushes_total++;
			}

			Vector2D toPlayer; 
			toPlayer.x = RI->view.origin[0] - Drip->origin[0];
			toPlayer.y = RI->view.origin[1] - Drip->origin[1];
			toPlayer = toPlayer.Normalize();
	
			toPlayer.x *= DRIP_SPRITE_HALFWIDTH;
			toPlayer.y *= DRIP_SPRITE_HALFWIDTH;

			float shiftX = (Drip->xDelta / DRIPSPEED) * DRIP_SPRITE_HALFHEIGHT;
			float shiftY = (Drip->yDelta / DRIPSPEED) * DRIP_SPRITE_HALFHEIGHT;

			byte alpha = Drip->alpha * 255;
			
			m_coordsarray[m_iNumVerts].x = 0.0f;
			m_coordsarray[m_iNumVerts].y = 0.0f;
			m_colorarray[m_iNumVerts][0] = 255;
			m_colorarray[m_iNumVerts][1] = 255;
			m_colorarray[m_iNumVerts][2] = 255;
			m_colorarray[m_iNumVerts][3] = alpha;
			m_vertexarray[m_iNumVerts] = Vector( Drip->origin.x - toPlayer.y - shiftX, Drip->origin.y + toPlayer.x - shiftY, Drip->origin.z + DRIP_SPRITE_HALFHEIGHT );
			m_indexarray[m_iNumIndex++] = m_iNumVerts++;

			m_coordsarray[m_iNumVerts].x = 0.5f;
			m_coordsarray[m_iNumVerts].y = 1.0f;
			m_colorarray[m_iNumVerts][0] = 255;
			m_colorarray[m_iNumVerts][1] = 255;
			m_colorarray[m_iNumVerts][2] = 255;
			m_colorarray[m_iNumVerts][3] = alpha;
			m_vertexarray[m_iNumVerts] = Vector( Drip->origin.x + shiftX, Drip->origin.y + shiftY, Drip->origin.z - DRIP_SPRITE_HALFHEIGHT );
			m_indexarray[m_iNumIndex++] = m_iNumVerts++;

			// set right top corner
			m_coordsarray[m_iNumVerts].x = 1.0f;
			m_coordsarray[m_iNumVerts].y = 0.0f;
			m_colorarray[m_iNumVerts][0] = 255;
			m_colorarray[m_iNumVerts][1] = 255;
			m_colorarray[m_iNumVerts][2] = 255;
			m_colorarray[m_iNumVerts][3] = alpha;
			m_vertexarray[m_iNumVerts] = Vector( Drip->origin.x + toPlayer.y - shiftX, Drip->origin.y - toPlayer.x - shiftY, Drip->origin.z + DRIP_SPRITE_HALFHEIGHT );
			m_indexarray[m_iNumIndex++] = m_iNumVerts++;

			g_dripsArray.MoveNext();
			Drip = g_dripsArray.GetCurrent();
		}

		if( m_iNumVerts && m_iNumIndex )
		{
			if( GL_Support( R_DRAW_RANGEELEMENTS_EXT ))
				pglDrawRangeElements( GL_TRIANGLES, 0, m_iNumVerts, m_iNumIndex, GL_UNSIGNED_SHORT, m_indexarray );
			else pglDrawElements( GL_TRIANGLES, m_iNumIndex, GL_UNSIGNED_SHORT, m_indexarray );
			r_stats.c_total_tris += (m_iNumVerts - 2);
			r_stats.num_flushes_total++;
		}
	}
	else if( Rain.weatherMode == MODE_SNOW )
	{ 
		float flakeHalf = SNOW_SPRITE_HALFSIZE * ( g_tfActive ? g_tfSizeScale : 1.0f );
#ifdef TF_DEV_TESTS
		if( g_tfActive && tf_dev_weather_size && tf_dev_weather_size->value > 0.0f ) flakeHalf = SNOW_SPRITE_HALFSIZE * tf_dev_weather_size->value;
#endif
		const Vector up = RI->view.matrix.GetUp();
		const Vector right = RI->view.matrix.GetRight();
		while( Drip != NULL )
		{
			// cull invisible flakes
			if( R_CullSphere( Drip->origin, flakeHalf + 1 ))
			{
				g_dripsArray.MoveNext();
				Drip = g_dripsArray.GetCurrent();
				continue;
			}

			if(( m_iNumVerts + 4 ) >= MAX_RAIN_VERTICES )
			{
				// it's time to flush
				if( GL_Support( R_DRAW_RANGEELEMENTS_EXT ))
					pglDrawRangeElements( GL_QUADS, 0, m_iNumVerts, m_iNumIndex, GL_UNSIGNED_SHORT, m_indexarray );
				else pglDrawElements( GL_QUADS, m_iNumIndex, GL_UNSIGNED_SHORT, m_indexarray );
				r_stats.c_total_tris += (m_iNumVerts / 2);
				m_iNumVerts = m_iNumIndex = 0;
				r_stats.num_flushes_total++;
			}

			// apply start fading effect
			byte alpha;

			if( Drip->origin.z <= Drip->startZ - SNOWFADEDIST )
				alpha = Drip->alpha * 255;
			else alpha = ((( Drip->startZ - Drip->origin.z ) / (float)SNOWFADEDIST ) * Drip->alpha) * 255;

			// set left bottom corner
			m_coordsarray[m_iNumVerts].x = 0.0f;
			m_coordsarray[m_iNumVerts].y = 1.0f;
			m_colorarray[m_iNumVerts][0] = 255;
			m_colorarray[m_iNumVerts][1] = 255;
			m_colorarray[m_iNumVerts][2] = 255;
			m_colorarray[m_iNumVerts][3] = alpha;
			m_vertexarray[m_iNumVerts] = Drip->origin + right * flakeHalf + up * -flakeHalf;
			m_indexarray[m_iNumIndex++] = m_iNumVerts++;

			// set left top corner
			m_coordsarray[m_iNumVerts].x = 0.0f;
			m_coordsarray[m_iNumVerts].y = 0.0f;
			m_colorarray[m_iNumVerts][0] = 255;
			m_colorarray[m_iNumVerts][1] = 255;
			m_colorarray[m_iNumVerts][2] = 255;
			m_colorarray[m_iNumVerts][3] = alpha;
			m_vertexarray[m_iNumVerts] = Drip->origin + right * flakeHalf + up * flakeHalf;
			m_indexarray[m_iNumIndex++] = m_iNumVerts++;

			// set right top corner
			m_coordsarray[m_iNumVerts].x = 1.0f;
			m_coordsarray[m_iNumVerts].y = 0.0f;
			m_colorarray[m_iNumVerts][0] = 255;
			m_colorarray[m_iNumVerts][1] = 255;
			m_colorarray[m_iNumVerts][2] = 255;
			m_colorarray[m_iNumVerts][3] = alpha;
			m_vertexarray[m_iNumVerts] = Drip->origin + right * -flakeHalf + up * flakeHalf;
			m_indexarray[m_iNumIndex++] = m_iNumVerts++;

			// set right bottom corner
			m_coordsarray[m_iNumVerts].x = 1.0f;
			m_coordsarray[m_iNumVerts].y = 1.0f;
			m_colorarray[m_iNumVerts][0] = 255;
			m_colorarray[m_iNumVerts][1] = 255;
			m_colorarray[m_iNumVerts][2] = 255;
			m_colorarray[m_iNumVerts][3] = alpha;
			m_vertexarray[m_iNumVerts] = Drip->origin + right * -flakeHalf + up * -flakeHalf;
			m_indexarray[m_iNumIndex++] = m_iNumVerts++;

			g_dripsArray.MoveNext();
			Drip = g_dripsArray.GetCurrent();
		}

		if( m_iNumVerts && m_iNumIndex )
		{
			// flush any remaining verts
			if( GL_Support( R_DRAW_RANGEELEMENTS_EXT ))
				pglDrawRangeElements( GL_QUADS, 0, m_iNumVerts, m_iNumIndex, GL_UNSIGNED_SHORT, m_indexarray );
			else pglDrawElements( GL_QUADS, m_iNumIndex, GL_UNSIGNED_SHORT, m_indexarray );
			r_stats.c_total_tris += (m_iNumVerts / 2);
			r_stats.num_flushes_total++;
		}
	}

	pglDisableClientState( GL_TEXTURE_COORD_ARRAY );
	pglDisableClientState( GL_VERTEX_ARRAY );
	pglDisableClientState( GL_COLOR_ARRAY );
}

/*
=================================
DrawFXObjects
=================================
*/
void DrawFXObjects( void )
{
	if( g_fxArray.IsClear( ))
		return; // no objects to draw

	SpriteHandle hsprTexture;

	hsprTexture = LoadSprite( "sprites/waterring.spr" ); // load water ring sprite
	if( !hsprTexture ) return;

	const model_s *pTexture = gEngfuncs.GetSpritePointer( hsprTexture );
	if( !gEngfuncs.pTriAPI->SpriteTexture(( struct model_s *)pTexture, 0 ))
		return;

	gEngfuncs.pTriAPI->RenderMode( kRenderTransAdd );
	gEngfuncs.pTriAPI->CullFace( TRI_NONE ); // because we also want to view water rings underwater
	
	// go through objects list
	g_fxArray.StartPass();
	cl_rainfx *curFX = g_fxArray.GetCurrent();

	m_iNumVerts = m_iNumIndex = 0;

	pglEnableClientState( GL_VERTEX_ARRAY );
	pglVertexPointer( 3, GL_FLOAT, 0, m_vertexarray );

	pglEnableClientState( GL_TEXTURE_COORD_ARRAY );
	pglTexCoordPointer( 2, GL_FLOAT, 0, m_coordsarray );

	pglEnableClientState( GL_COLOR_ARRAY );
	pglColorPointer( 4, GL_UNSIGNED_BYTE, 0, m_colorarray );

	while( curFX != NULL )
	{
		if(( m_iNumVerts + 4 ) >= MAX_RAIN_VERTICES )
		{
			// it's time to flush
			if( GL_Support( R_DRAW_RANGEELEMENTS_EXT ))
				pglDrawRangeElements( GL_QUADS, 0, m_iNumVerts, m_iNumIndex, GL_UNSIGNED_SHORT, m_indexarray );
			else pglDrawElements( GL_QUADS, m_iNumIndex, GL_UNSIGNED_SHORT, m_indexarray );
			r_stats.c_total_tris += (m_iNumVerts / 2);
			m_iNumVerts = m_iNumIndex = 0;
			r_stats.num_flushes_total++;
		}

		// cull invisible rings
		if( R_CullSphere( curFX->origin, MAX_RING_HALFSIZE + 1 ))
		{
			g_fxArray.MoveNext();
			curFX = g_fxArray.GetCurrent();
			continue;
		}
					
		// fadeout
		byte alpha = (((curFX->birthTime + curFX->life - rain_curtime) / curFX->life) * curFX->alpha) * 255;
		float size = (rain_curtime - curFX->birthTime) * MAX_RING_HALFSIZE;

		m_coordsarray[m_iNumVerts].x = 0.0f;
		m_coordsarray[m_iNumVerts].y = 0.0f;
		m_colorarray[m_iNumVerts][0] = 255;
		m_colorarray[m_iNumVerts][1] = 255;
		m_colorarray[m_iNumVerts][2] = 255;
		m_colorarray[m_iNumVerts][3] = alpha;
		m_vertexarray[m_iNumVerts] = Vector( curFX->origin.x - size, curFX->origin.y - size, curFX->origin.z );
		m_indexarray[m_iNumIndex++] = m_iNumVerts++;

		m_coordsarray[m_iNumVerts].x = 0.0f;
		m_coordsarray[m_iNumVerts].y = 1.0f;
		m_colorarray[m_iNumVerts][0] = 255;
		m_colorarray[m_iNumVerts][1] = 255;
		m_colorarray[m_iNumVerts][2] = 255;
		m_colorarray[m_iNumVerts][3] = alpha;
		m_vertexarray[m_iNumVerts] = Vector( curFX->origin.x - size, curFX->origin.y + size, curFX->origin.z );
		m_indexarray[m_iNumIndex++] = m_iNumVerts++;

		m_coordsarray[m_iNumVerts].x = 1.0f;
		m_coordsarray[m_iNumVerts].y = 1.0f;
		m_colorarray[m_iNumVerts][0] = 255;
		m_colorarray[m_iNumVerts][1] = 255;
		m_colorarray[m_iNumVerts][2] = 255;
		m_colorarray[m_iNumVerts][3] = alpha;
		m_vertexarray[m_iNumVerts] = Vector( curFX->origin.x + size, curFX->origin.y + size, curFX->origin.z );
		m_indexarray[m_iNumIndex++] = m_iNumVerts++;

		m_coordsarray[m_iNumVerts].x = 1.0f;
		m_coordsarray[m_iNumVerts].y = 0.0f;
		m_colorarray[m_iNumVerts][0] = 255;
		m_colorarray[m_iNumVerts][1] = 255;
		m_colorarray[m_iNumVerts][2] = 255;
		m_colorarray[m_iNumVerts][3] = alpha;
		m_vertexarray[m_iNumVerts] = Vector( curFX->origin.x + size, curFX->origin.y - size, curFX->origin.z );
		m_indexarray[m_iNumIndex++] = m_iNumVerts++;

		g_fxArray.MoveNext();
		curFX = g_fxArray.GetCurrent();
	}

	if( m_iNumVerts && m_iNumIndex )
	{
		// flush any remaining verts
		if( GL_Support( R_DRAW_RANGEELEMENTS_EXT ))
			pglDrawRangeElements( GL_QUADS, 0, m_iNumVerts, m_iNumIndex, GL_UNSIGNED_SHORT, m_indexarray );
		else pglDrawElements( GL_QUADS, m_iNumIndex, GL_UNSIGNED_SHORT, m_indexarray );
		r_stats.c_total_tris += (m_iNumVerts / 2);
		r_stats.num_flushes_total++;
	}

	pglDisableClientState( GL_TEXTURE_COORD_ARRAY );
	pglDisableClientState( GL_VERTEX_ARRAY );
	pglDisableClientState( GL_COLOR_ARRAY );

	gEngfuncs.pTriAPI->CullFace( TRI_FRONT );
}

/*
=================================
R_DrawWeather
=================================
*/
void R_DrawWeather( void )
{
	ZoneScoped;

	// it was RP_SKYPORTALVIEW, is it correct?
	if( FBitSet( RI->params, RP_SKYVIEW))
		return;

	GL_DEBUG_SCOPE();
#ifdef TF_DEV_TESTS
	if( g_fpsLength > 0.0 )
	{
		using clk = std::chrono::steady_clock;
		const clk::time_point t0 = clk::now();
		ProcessRain();
		ProcessFXObjects();
		const clk::time_point t1 = clk::now();
		DrawRain();
		DrawFXObjects();
		const clk::time_point t2 = clk::now();
		g_fpsProcessMs += std::chrono::duration<double, std::milli>( t1 - t0 ).count();
		g_fpsDrawMs += std::chrono::duration<double, std::milli>( t2 - t1 ).count();
		return;
	}
#endif
	ProcessRain();
	ProcessFXObjects();
	DrawRain();
	DrawFXObjects();
}

#ifdef TF_DEV_TESTS
void R_WeatherFpsBegin( float seconds )
{
	g_fpsLength = seconds;
	g_fpsFrames = 0;
}

void R_WeatherGetStats( WeatherStats &out )
{
	out.dripsAlive = dripcounter;
	out.fxAlive = fxcounter;
	out.spawnedLastSecond = g_statSpawnedLast;
	out.droppedLastSecond = g_statDroppedLast;
	out.mode = Rain.weatherMode;
	out.dripsPerSecond = Rain.dripsPerSecond;
	out.tfActive = g_tfActive;
}
#endif
