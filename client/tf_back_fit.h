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
// P13h: the two-point sling. The back weapon is anchored to TWO skin points on two bones (S: the butt, on Bip01 Pelvis; B: the shoulder blade, on Bip01 Spine2/Spine3), recomputed every
// frame from the live bones, so it follows the bending spine. terror.mdl is studio v10 with one bone per vertex: a skin vertex moves exactly with its bone. The same pure code is the
// in-client solver (tf_dev_backweapon_solve) and the measurement, in the TORSO frame: z = T (Bip01 Spine1 -> Bip01 Neck), x = -N (into the body; N = the back normal fitted on the back
// surface, carried by the blade bone), y = T x x (left); R = -y = to the right.
// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------
struct Frame { Vector o, x, y, z; };		// the origin and the three unit axes (x into the body, y left, z up the torso)

// Skins submodel 0 of every body part (or only onlyBodypart) into `f`.
int SkinFrame( const studiohdr_t *hdr, const matrix3x4 bones[], const Frame &f, float *out3, int maxOut, int onlyBodypart = -1, int *outBone = nullptr );

struct BodyBones
{
	int pelvis, spine1, spine2, spine3, neck, head;
	int clavicle[2], calf[2];
	unsigned char arm[MAXSTUDIOBONES], leg[MAXSTUDIOBONES], headMask[MAXSTUDIOBONES], spineMask[MAXSTUDIOBONES];	// right arm bones, thigh/calf/foot/toe bones, the head bone, the spine bones
};

struct SkinAnchor { int bone; Vector local; bool valid; };	// a skin vertex: its bone and its position in the bone's frame (the model-space vertex)
struct SlingAnchors
{
	SkinAnchor stock, blade;
	Vector normalInBlade;	// the back normal in the blade bone's frame
	Vector rightInBlade;	// the body's right direction in the blade bone's frame (the arm shift moves the blade anchor along it)
	BodyBones b;
	bool valid;
};

// The reference pose: standing, idle1, ref_aim_onehanded, view pitch 0. `origin` and `yawDeg` are the player's. valid == false when a bone or an anchor is missing (the Placement rows are the fallback).
SlingAnchors FindSlingAnchors( const studiohdr_t *body, const matrix3x4 refBones[], const Vector &origin, float yawDeg, const char **why = nullptr );

// The torso frame of a pose: T from the live Spine1 / Neck, N from the blade bone, origin = Bip01 Pelvis.
Frame TorsoFrame( const SlingAnchors &a, const matrix3x4 bones[] );

// The weapon model's own axes (own frame = the model space of its vertices): l = the long principal axis pointing to the muzzle (the narrower end), w the width axis, t the thin axis, l x w = t.
struct WeaponAxes { Vector l, w, t; float lMin, lMax, wMin, wMax, tMin, tMax; bool valid; };
WeaponAxes ComputeWeaponAxes( const float *own3, int n );

// P90 of the inner-face height variation of the gun alone (own frame, 0.5 unit cells in (l, w)); faceMin: the inner face is the t minimum side.
float Relief( const WeaponAxes &w, const float *own3, int n, bool faceMin );

// ---- P13i: the probe rest ----
// The gun pivots at the stock anchor and tilts about its width axis to rest on the outermost of the cached skin probes (torso and clavicle skin under its footprint), every frame.
struct Probe { int bone; Vector local; };
constexpr int kMaxProbes = 256;
constexpr float kGapTarget = 0.5f;
struct Rest
{
	bool valid;
	float theta;		// radians, the tilt about the width axis
	float standoff;		// units along the gun's normal from the stock anchor line
	float gapA, gapB;	// the gaps of the highest probe in the stock half and in the muzzle half
	Vector contactA, contactB;
	int nUnder;
};
// The torso-frame pose of the gun for a row: where the stock end is and which way the long axis leans. false for invalid anchors, axes or row.
bool SlingGeometry( const SlingAnchors &a, const matrix3x4 bones[], const WeaponAxes &w, const tf_back_weapon::SlingRow2 &row, Vector &pivot, Vector &dir0, Vector &normal0, Vector &widthAxis, float &lean );
int BuildProbes( const studiohdr_t *body, const matrix3x4 refBones[], const SlingAnchors &a, const WeaponAxes &w, const tf_back_weapon::SlingRow2 &row, Probe *out, int maxOut );
Rest RestOnProbes( const SlingAnchors &a, const matrix3x4 bones[], const WeaponAxes &w, const tf_back_weapon::SlingRow2 &row, const Probe *p, int n, float gapTarget );
// The root matrix of the weapon model (model space -> world): tilt theta about the width axis, `standoff` along the gun's normal.
bool SlingRoot2( const SlingAnchors &a, const matrix3x4 bones[], const WeaponAxes &w, const tf_back_weapon::SlingRow2 &row, float theta, float standoff, matrix3x4 &root );

struct PoseCtx;		// the posed body: skinned in the torso frame, its surfaces, the limits
struct Metrics
{
	bool valid;
	float gapMin, gapMed, gapP90, gapMax;		// over the footprint on the torso and clavicle skin
	float contactA, contactB;			// the nearest gap in the stock half and in the muzzle half of the footprint
	float depth, leanDeg, tipR, stockR, stockT, theta, topHead, bottomKnee;
	float headClip, armClip, legClip;		// headClip: minus the deepest head vertex inside the gun's box; armClip, legClip: the deepest arm / leg vertex inside it
	float relief, thin, length;
};

struct SolveParams
{
	float gapTarget;	// kGapTarget
};

PoseCtx *CreatePoseCtx( const studiohdr_t *body, const matrix3x4 bones[], const SlingAnchors &a );	// nullptr on failure
void DestroyPoseCtx( PoseCtx *ctx );
// The gun placed by the row with the probe rest on this pose, measured. m.valid false when the footprint does not touch the body surface.
Metrics MeasurePlaced( const PoseCtx *ctx, const WeaponAxes &w, const float *own3, int n, const tf_back_weapon::SlingRow2 &row, const Probe *probes, int nProbes, float gapTarget );

// The section 3.4 criteria (P13i I5). `hard` = penetration, flat, arms, head, stock, muzzle, legs; `snug` = contacts, median, P90, max. Messages name the first failing criterion.
bool MeetsHard( const Metrics &m, bool crouched, const char **why );
bool MeetsSnug( const Metrics &m, const char **why );

struct SolveReport
{
	bool feasible;
	float worstP90, worstMed, worstMax, worstGapMin;
	int poseCount, failedPose;
	const char *why;
};
// The in-client solver: searches tipR, slide, flipLong and rollTrim, every candidate evaluated with the probe rest in every pose. ref = the reference pose bones (probe source).
tf_back_weapon::SlingRow2 SolveSling2( int weaponId, const studiohdr_t *body, const matrix3x4 refBones[], const SlingAnchors &a, PoseCtx *const *poses, const bool *crouched, int nPoses,
	const WeaponAxes &w, const float *own3, int n, const SolveParams &params, SolveReport &report );
}
