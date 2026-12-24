/*
tf_weather_columns.h - Tactical Force P15ck.5: which map columns are open to the sky (rain and snow fall only there)
A 64 u grid over the world bounds, one entry per cell: Unknown, Open (the sky is above it) or Closed (a roof, a tunnel, a solid). A cell is resolved on demand with one
world-only trace up from the viewer's height + 64 u (so a roof above the viewer closes the cell even when the sky is higher), the result is kept, and re-done when the viewer
changes height band (standing on the roof of the building that was above him). At most kBudget new cells are resolved per frame: the rest wait, there is no hitch.
The grid maths (CellOf, Openness, Smooth) is pure and self-tested; the trace part needs the engine.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include <vector>

namespace tf_weather_columns
{
enum class Cell : unsigned char { Unknown = 0, Open, Closed };

constexpr float kCellSize = 64.0f;	// u
constexpr int kMaxCells = 512;	// per axis: a larger map has no cells beyond (no weather there)
constexpr int kBudget = 256;		// cells resolved per frame
constexpr float kBandHeight = 96.0f;	// the viewer's height band: a cell is re-resolved when the band changes
constexpr float kProbeAbove = 64.0f;	// the trace starts this far above the viewer's eye
constexpr float kSkyBelow = 4.0f;	// a drop starts this far under the sky surface
constexpr int kOpenRadius = 2;	// openness is the share of Open cells in the (2 * 2 + 1) squared cells around the viewer

struct Grid
{
	float minX = 0.0f, minY = 0.0f;	// the lower corner of cell 0 (a multiple of kCellSize)
	int nx = 0, ny = 0;
	std::vector<unsigned char> cells;	// Cell per cell
	std::vector<short> band;		// the viewer's band the cell was resolved at
	std::vector<float> skyZ;		// the z a drop starts at (the sky surface - kSkyBelow), Open cells only
};

// pure maths
void InitGrid( Grid &g, float minX, float minY, float maxX, float maxY );	// aligns the corner to kCellSize, clamps to kMaxCells; a world with no area gives an empty grid
bool CellOf( const Grid &g, float x, float y, int &index );		// false outside the grid (no cell: no weather there)
void CellCenter( const Grid &g, int index, float &x, float &y );
int BandOf( float viewZ );
// share (0..1) of Open cells among the resolved cells of the (2r+1)^2 block around (x, y); *resolved receives how many were resolved (0: openness 0)
float OpennessIn( const Grid &g, float x, float y, int radius, int *resolved );

// engine part (r_weather.cpp calls these every frame)
void Reset( void );			// map change: the cache is freed
void BeginFrame( void );		// resets the per-frame budget
void SetUnlimitedBudget( bool on );	// the self-test resolves every cell at once
// the state of the cell holding (x, y) for a viewer at viewZ (the eye); resolves it when it is new or from another band and the budget allows
Cell Resolve( float x, float y, float viewZ, float &skyZ );
float Openness( float x, float y, float viewZ );	// resolves the block around the viewer first (it is small: 25 cells), then OpennessIn
const Grid &GridRef( void );		// self-test, overlay
int ResolvedThisFrame( void );
int ResolvedTotal( void );
}
