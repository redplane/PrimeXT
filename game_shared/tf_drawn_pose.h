/*
tf_drawn_pose.h - Tactical Force P15ct.9: the pose of a player model exactly as the client renderer draws it (CStudioModelRenderer::StudioSetupBones for a player):
the upper sequence at its cycle on the pose parameters, the bone controllers (r_studio_compatible 1), the gait sequence on the gait bones (tf_gait::BuildGaitWeights), the cross-fades of
the last sequence changes, the root from the origin and the yaw (pitch 0: "don't rotate clients, only aim"). Pure: client (the drawn-pose check) and server (the hit boxes).
IK, jiggle, external bones and autoplay sequences are absent on the player models; Supported() says when a model has them.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include <stddef.h>
#include "mathlib.h"
#include "const.h"
#include <studio.h>
#include "matrix.h"

class CStudioBoneSetup;

namespace tf_drawn_pose
{
constexpr int kMaxBlends = 8;
struct SeqBlend { int sequence; float cycle; float weight; bool gaitSeq; };	// weight already splined (the renderer's 3s^2 - 2s^3)

struct Inputs
{
	int sequence; float cycle;			// the upper body
	int gaitSequence; float gaitCycle;		// gaitSequence 0 = no gait layer
	float poseParams[MAXSTUDIOPOSEPARAM];		// [0], [1] from the blending bytes / 255 for a model without pose parameters
	unsigned char controllers[4];
	SeqBlend blends[kMaxBlends]; int blendCount;
	float origin[3], angles[3];			// the root; angles[PITCH] is forced to 0 by Build
};

// seqgroup 0 for the sequences used, no IK chains, no jiggle bones, no autoplay sequence: what Build reproduces
bool Supported( const studiohdr_t *hdr, int sequence, int gaitSequence );

// world[0 .. numbones) (matrix3x4: mat[4][3], column 3 = origin); false when unsupported or maxBones is too small
bool Build( const studiohdr_t *hdr, CStudioBoneSetup &bs, const Inputs &in, matrix3x4 *world, int maxBones );

// the farthest any hit box corner reaches from the model origin (horizontal radius, z min / max), over every sequence at 8 frames and the 9 blend corners, gait sequences included, + 2 u
struct Reach { float horizontal; float zMin, zMax; };
Reach ComputeReach( const studiohdr_t *hdr, CStudioBoneSetup &bs );
}
