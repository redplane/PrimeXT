/*
tf_drawn_view.h - Tactical Force P15ct.9: what a client DREW of a remote player at its time, rebuilt from the entity states it received (a pure mirror of the renderer code in client/render/gl_studio_draw.cpp:
StudioEstimateFrame, StudioEstimateInterpolant, StudioEstimateGaitFrame, StudioInterpolatePoseParams, StudioInterpolateControllers, AddBlendSequence / BlendSequence, and the engine's CL_ComputePlayerOrigin
for the root angles). No model data: the per-sequence facts come in a ModelInfo. The server uses it to put a target's hit boxes where the shooter's client drew him when he fired (lag compensation of the whole pose).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_drawn_pose.h"

namespace tf_drawn_view
{
constexpr int kMaxCtrl = 8;

// one entity state a client received (the full state the server packed for it)
struct Received
{
	double time;				// the server time of the packet
	float animtime, frame, framerate;	// frame: 0..255 of the sequence (curstate.frame)
	int sequence, gaitSequence;
	float gaitFrame;			// fuser1: the gait frame in frames
	unsigned char blending[2], controller[4];
	float poseParams[12];
	float origin[3], angles[3];
	bool noInterp;				// EF_NOINTERP
	bool ducked;
};

struct SeqInfo { int maxFrame; float fps; bool looping; bool snap; float fadeIn, fadeOut; };	// maxFrame = CStudioBoneSetup::LocalMaxFrame, fps = LocalFPS; fade times in 1/100 s as in the sequence
struct CtrlInfo { int index; int j; bool rloop; };	// one entry of the model's bone controller table: the controller number, its position in the table (the renderer reads the wrapped value with it), STUDIO_RLOOP
struct ModelInfo
{
	const SeqInfo *seqs; int numSeq;
	bool hasPoseParams;
	CtrlInfo ctrls[kMaxCtrl]; int numCtrls;
};

float EstimateFrame( const Received &cur, const SeqInfo &s, double clientTime );			// StudioEstimateFrame: the frame (0 .. maxFrame) of the upper sequence
float Interpolant( const Received &cur, const Received *prev, double clientTime );		// StudioEstimateInterpolant: dadt
float EstimateGaitFrame( const Received &cur, float prevDistinctGaitFrame, const SeqInfo &g, float dadt );	// StudioEstimateGaitFrame
float SplineWeight( double now, double blendTime, float fade );				// the cross-fade weight (3s^2 - 2s^3), 0 when over

// r: the states this client received, oldest first, none newer than clientTime; fills `out` except the root origin (the engine's, passed by the caller).
// rootTime: where the root angles are read (the engine's rewind time). false when the model cannot be handled (no states, a sequence out of range).
bool Reconstruct( const Received *r, int n, double clientTime, double rootTime, const ModelInfo &m, tf_drawn_pose::Inputs &out );
// the Now context: the target's current state, dadt 1, no cross-fade
bool FromCurrent( const Received &now, const ModelInfo &m, tf_drawn_pose::Inputs &out );
}
