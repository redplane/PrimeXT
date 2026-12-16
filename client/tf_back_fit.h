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
#include "weapons/tf_back_weapon.h"
#include <map>
#include <utility>

struct mposetobone_t;	// P15bu.1: render/gl_studio_userdata.h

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
void BuildSurface( const studiohdr_t *hdr, const float *skinned3, int nSkinned, int bodypart, Surface &out, const unsigned char *boneMask = nullptr, const int *vertBone = nullptr );	// skinned3 = SkinPlayerFrame( hdr, ..., bodypart ) output
struct SurfaceFit { bool valid; float gapMin, gapMed, gapP90, gapMax, contact; };
SurfaceFit MeasureSurface( const Surface &surf, const float *weapon3, int nWeapon, float bandLowZ, float bandHighZ );	// per footprint cell, inner face = the weapon's largest x; band = z limits

struct Shape { float vertDeg, yMin, yMax, zMin, zMax, length, armDepth; int armInside; };
Shape MeasureShape( const float *weapon3, int nWeapon, const float *body3, const int *bodyBone, int nBody, const unsigned char *armMask, int maskCount );
// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------
// P13j: what stays of the P13h fit code. The skin of a posed model in a frame, the principal axes of a posed mesh (the tuning aid tf_dev_backweapon_start) and the penetration
// measure of the only hard check (TestBackPenetration, TFBACK pen): the gun's deepest point against the back-most skin of a body region.
// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------
struct Frame { Vector o, x, y, z; };		// the origin and the three unit axes
// P15u: a "speck" bone holds only vertices within kSpeckSize of each other (the human's p_ models keep their Bip01 body bones with one 0.001 u
// triangle each, so studiomdl does not drop them). Those vertices are invisible and far from the gun: SkinFrame skips them, so the back fit, the
// automatic rows and the placement tests measure only the gun. speck[b] is true for such a bone of this vertex list.
constexpr float kSpeckSize = 0.05f;
void SpeckBones( const Vector *verts, const byte *vinfo, int numverts, bool speck[MAXSTUDIOBONES] );
// P15bu.1: poseToBone (the model_t's, non-null only for a bone-weighted model) is applied like the renderer does: bone x poseToBone. Without it a bone-weighted model's
// points are misplaced. A model without the STUDIO_HAS_BONEWEIGHTS flag ignores it.
int SkinFrame( const studiohdr_t *hdr, const matrix3x4 bones[], const Frame &f, float *out3, int maxOut, int onlyBodypart = -1, int *outBone = nullptr, const mposetobone_t *poseToBone = nullptr );

// The weapon model's own axes (own frame = the model space of its vertices): l = the long principal axis pointing to the muzzle (the narrower end), w the width axis, t the thin axis, l x w = t.
struct WeaponAxes { Vector l, w, t; float lMin, lMax, wMin, wMax, tMin, tMax; bool valid; };
WeaponAxes ComputeWeaponAxes( const float *own3, int n );

enum class BodyRegion { Torso, Head, RightArm };
bool RegionMask( const studiohdr_t *hdr, BodyRegion region, unsigned char *mask );	// MAXSTUDIOBONES flags; false when the model has none of the region's bones
// The region's skin surface (triangles whose three vertices are bound to the region's bones), from SkinPlayerFrame( ..., 0, vertBone ) output.
bool BuildRegionSurface( const studiohdr_t *hdr, const float *skinned3, int nSkinned, const int *vertBone, BodyRegion region, Surface &out );
// min over the footprint of ( the surface's back-most x - the weapon's deepest x ), player frame; negative = inside the body, 99 = no overlap.
float PenetrationGapMin( const Surface &surf, const float *weapon3, int nWeapon );
// P13j2: standing-idle fit measures. The mean of the gaps over the cells of the weapon's footprint that overlap the surface (information), and the outward normal of the surface over
// the weapon's footprint (a plane x = a + b y + c z fitted on the surface cells under the footprint; false when fewer than 12 cells).
float MeanGapOverlap( const Surface &surf, const float *weapon3, int nWeapon, int *cells = nullptr );
bool FootprintNormal( const Surface &surf, const float *weapon3, int nWeapon, float outward[3] );
}
