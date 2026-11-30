/*
tf_back_fit.h - Tactical Force P13g: measures how closely a back weapon lies against the player's back, on the posed meshes (see tf_back_weapon_draw.cpp)
Both models are skinned on the CPU with the bone matrices the renderer computed this frame. Everything is expressed in the player frame (+x forward, +y left, +z up,
yaw only), the back is the -x side: the body's back surface is the smallest x of the body vertices in a 1.5-unit (y, z) cell, a weapon vertex has a gap of
( surface - x ) over a cell that holds body vertices (negative = inside the body).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "studio.h"
#include "matrix.h"
#include <map>
#include <utility>

namespace tf_back_fit
{
struct Result
{
	bool valid;
	float gapMin, gapMax;	// units: weapon behind the body surface = positive
	float depth;		// the weapon's extent along the back normal
	float overlap;		// percent of the weapon's vertices over a cell that holds body vertices
	int bodyVerts, weaponVerts;
};

// Skins submodel 0 of every body part of `hdr` with `bones` (world matrices) into the player frame. Returns the count (at most maxOut).
int SkinPlayerFrame( const studiohdr_t *hdr, const matrix3x4 bones[], const Vector &origin, float yawDegrees, float *out3, int maxOut, int onlyBodypart = -1, int *outBone = nullptr );

// The pure part (self-tested): body and weapon vertices already in the player frame.
Result Measure( const float *body3, int nBody, const float *weapon3, int nWeapon );

// P13g: the shape of the weapon on the back (all in the player frame): the angle of its long axis from vertical (degrees), its extents, and the
// body vertices (those whose bone has armMask set: the right arm) that fall inside its axis-aligned box and how deep the worst one goes.
// P13g: the body surface rasterised from the skinned TRIANGLES (a 0.5 unit (y, z) grid keeping the back-most x of each cell): terror.mdl is low-poly, a vertex grid misses the surface.
struct Surface { std::map<std::pair<int, int>, float> cells; };
void BuildSurface( const studiohdr_t *hdr, const float *skinned3, int nSkinned, int bodypart, Surface &out );	// skinned3 = SkinPlayerFrame( hdr, ..., bodypart ) output
struct SurfaceFit { bool valid; float gapMin, gapMed, gapP90, gapMax, contact; };
SurfaceFit MeasureSurface( const Surface &surf, const float *weapon3, int nWeapon, float bandLowZ, float bandHighZ );	// per footprint cell, inner face = the weapon's largest x; band = z limits

struct Shape { float vertDeg, yMin, yMax, zMin, zMax, length, armDepth; int armInside; };
Shape MeasureShape( const float *weapon3, int nWeapon, const float *body3, const int *bodyBone, int nBody, const unsigned char *armMask, int maskCount );
}
