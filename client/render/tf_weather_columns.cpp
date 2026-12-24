/*
tf_weather_columns.cpp - Tactical Force P15ck.5: which map columns are open to the sky (see tf_weather_columns.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "hud.h"
#include "utils.h"
#include "pm_defs.h"
#include "event_api.h"
#include "enginefeatures.h"
#include "gl_local.h"
#include "tf_weather_columns.h"
#include <math.h>
#include <string.h>

namespace tf_weather_columns
{
namespace
{
Grid g_grid;
bool g_built = false;
int g_frameBudget = kBudget;
int g_resolvedFrame = 0;
int g_resolvedTotal = 0;
bool g_unlimited = false;

void Build( void )
{
	g_built = true;
	if( !worldmodel )
		return;
	InitGrid( g_grid, worldmodel->mins.x, worldmodel->mins.y, worldmodel->maxs.x, worldmodel->maxs.y );
}

// One world-only trace up from (x, y, startZ) to the top of the world. Open: the first thing it hits is sky (the point 2 u beyond the hit is CONTENTS_SKY, or the hit surface is a sky texture).
bool TraceSky( float x, float y, float startZ, float topZ, float &skyZ )
{
	Vector start( x, y, startZ ), end( x, y, topZ + 64.0f );
	pmtrace_t tr;
	gEngfuncs.pEventAPI->EV_SetTraceHull( 2 );	// the point hull
	gEngfuncs.pEventAPI->EV_PlayerTrace( start, end, PM_WORLD_ONLY, -1, &tr );
	if( tr.fraction >= 1.0f && !tr.startsolid && !tr.allsolid )
		return false;	// nothing above: a map with no sky surface (no rain, no error)

	const Vector probe( tr.endpos.x, tr.endpos.y, tr.endpos.z + 2.0f );
	bool sky = POINT_CONTENTS( probe ) == CONTENTS_SKY;
	if( !sky && !tr.startsolid )
	{
		// a sky brush that is not solid for the point hull: the trace is already inside the sky leaf when it stops
		const Vector below( tr.endpos.x, tr.endpos.y, tr.endpos.z - 2.0f );
		sky = POINT_CONTENTS( below ) == CONTENTS_SKY;
	}
	if( !sky && tr.ent >= 0 && !tr.startsolid )
	{
		const char *tex = gEngfuncs.pEventAPI->EV_TraceTexture( tr.ent, start, end );
		sky = tex && !Q_strnicmp( tex, "sky", 3 );
	}
	if( !sky )
		return false;
	skyZ = tr.endpos.z - kSkyBelow;
	return true;
}
}

void InitGrid( Grid &g, float minX, float minY, float maxX, float maxY )
{
	g = Grid();
	if( !( maxX > minX ) || !( maxY > minY ))
		return;
	g.minX = floorf( minX / kCellSize ) * kCellSize;
	g.minY = floorf( minY / kCellSize ) * kCellSize;
	int nx = (int)ceilf(( maxX - g.minX ) / kCellSize ), ny = (int)ceilf(( maxY - g.minY ) / kCellSize );
	if( nx > kMaxCells ) nx = kMaxCells;
	if( ny > kMaxCells ) ny = kMaxCells;
	g.nx = nx;
	g.ny = ny;
	const size_t n = (size_t)nx * (size_t)ny;
	g.cells.assign( n, (unsigned char)Cell::Unknown );
	g.band.assign( n, (short)0 );
	g.skyZ.assign( n, 0.0f );
}

bool CellOf( const Grid &g, float x, float y, int &index )
{
	if( g.nx <= 0 || g.ny <= 0 )
		return false;
	const float fx = floorf(( x - g.minX ) / kCellSize ), fy = floorf(( y - g.minY ) / kCellSize );
	if( !( fx >= 0.0f ) || !( fy >= 0.0f ) || fx >= (float)g.nx || fy >= (float)g.ny )
		return false;	// outside (also a NaN)
	index = (int)fy * g.nx + (int)fx;
	return true;
}

void CellCenter( const Grid &g, int index, float &x, float &y )
{
	const int cx = index % g.nx, cy = index / g.nx;
	x = g.minX + ( (float)cx + 0.5f ) * kCellSize;
	y = g.minY + ( (float)cy + 0.5f ) * kCellSize;
}

int BandOf( float viewZ )
{
	return (int)floorf( viewZ / kBandHeight );
}

float OpennessIn( const Grid &g, float x, float y, int radius, int *resolved )
{
	if( resolved ) *resolved = 0;
	int index;
	if( !CellOf( g, x, y, index ))
		return 0.0f;
	const int cx = index % g.nx, cy = index / g.nx;
	int open = 0, done = 0;
	for( int dy = -radius; dy <= radius; dy++ )
	{
		const int yy = cy + dy;
		if( yy < 0 || yy >= g.ny ) continue;
		for( int dx = -radius; dx <= radius; dx++ )
		{
			const int xx = cx + dx;
			if( xx < 0 || xx >= g.nx ) continue;
			const Cell c = (Cell)g.cells[(size_t)yy * g.nx + xx];
			if( c == Cell::Unknown ) continue;
			done++;
			if( c == Cell::Open ) open++;
		}
	}
	if( resolved ) *resolved = done;
	return done ? (float)open / (float)done : 0.0f;
}

void Reset( void )
{
	g_grid = Grid();
	g_built = false;
	g_resolvedFrame = g_resolvedTotal = 0;
	g_frameBudget = kBudget;
}

void BeginFrame( void )
{
	g_frameBudget = kBudget;
	g_resolvedFrame = 0;
}

void SetUnlimitedBudget( bool on ) { g_unlimited = on; }

const Grid &GridRef( void )
{
	if( !g_built ) Build();
	return g_grid;
}

int ResolvedThisFrame( void ) { return g_resolvedFrame; }
int ResolvedTotal( void ) { return g_resolvedTotal; }

Cell Resolve( float x, float y, float viewZ, float &skyZ )
{
	if( !g_built ) Build();
	int index;
	if( !CellOf( g_grid, x, y, index ))
		return Cell::Closed;	// outside the world: no weather there

	Cell state = (Cell)g_grid.cells[index];
	const short band = (short)BandOf( viewZ );
	if( state != Cell::Unknown && g_grid.band[index] == band )
	{
		skyZ = g_grid.skyZ[index];
		return state;
	}

	if( g_frameBudget <= 0 && !g_unlimited )
	{
		skyZ = g_grid.skyZ[index];
		return state;	// the old answer (or Unknown) until the budget allows
	}
	g_frameBudget--;
	g_resolvedFrame++;
	g_resolvedTotal++;

	float cx, cy;
	CellCenter( g_grid, index, cx, cy );
	const float topZ = worldmodel ? worldmodel->maxs.z : 4096.0f;
	float startZ = viewZ + kProbeAbove;
	if( startZ > topZ - 16.0f ) startZ = topZ - 16.0f;
	float sz = 0.0f;
	const bool open = TraceSky( cx, cy, startZ, topZ, sz );
	g_grid.cells[index] = (unsigned char)( open ? Cell::Open : Cell::Closed );
	g_grid.band[index] = band;
	g_grid.skyZ[index] = open ? sz : 0.0f;
	skyZ = g_grid.skyZ[index];
	return open ? Cell::Open : Cell::Closed;
}

float Openness( float x, float y, float viewZ )
{
	if( !g_built ) Build();
	int index;
	if( !CellOf( g_grid, x, y, index ))
		return 0.0f;
	const int cx = index % g_grid.nx, cy = index / g_grid.nx;
	float sz;
	for( int dy = -kOpenRadius; dy <= kOpenRadius; dy++ )
		for( int dx = -kOpenRadius; dx <= kOpenRadius; dx++ )
			Resolve( g_grid.minX + ( (float)( cx + dx ) + 0.5f ) * kCellSize, g_grid.minY + ( (float)( cy + dy ) + 0.5f ) * kCellSize, viewZ, sz );
	return OpennessIn( g_grid, x, y, kOpenRadius, NULL );
}
}
