/*
tf_eye_model.h - Tactical Force P15z: the eye heights of a player model, evaluated from its own bones (studio pose per state).
Eye = the "Bip01 Head" bone x one shared eye offset in that bone's frame; the pose per state mirrors what the renderer draws (upper sequence at the middle
aim blend, gait sequence on the gait bones, tf_gait::BuildGaitWeights). Computed once per model on the server when the model is precached.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include <stddef.h>
#include "vector.h"
#include "const.h"
#include <studio.h>
#include "tf_eye_height.h"

namespace tf_eye_model
{
extern const Vector kEyeOffset;			// ( 3.0, 3.0, 0.0 ) in the Bip01 Head frame (x is up the head)
constexpr const char *kHeadBone = "Bip01 Head";
extern const char *const kAimExtensions[];	// "ak47", "carbine", "mp5", "onehanded"
extern const int kAimExtensionCount;
extern const char *const kStandGaitNames[];	// "idle1", "idle", "look_idle"
extern const char *const kDuckGaitNames[];	// "crouch_idle"
extern const char *const kJumpGaitNames[];	// "jump"
extern const char *const kSwimNames[];		// "treadwater", "swim"

struct StateResult
{
	bool computed;			// the pose was evaluated
	float rawZ;			// eye z before quantising (NaN when not computed)
	float height;			// after ApplyHullRule
	tf_eye::Verdict verdict;
	char reason[48];		// "", "no-head", "no-seq:jump", "blends:3", "seqgroup", "bad-header", "bad-anim"
	char upper[32], gait[32];	// the sequence labels used ("" when none)
};
struct ModelResult
{
	bool headerOk;
	char aimExt[16];
	StateResult state[tf_eye::kStateCount];
	tf_eye::Heights heights;
	char key[tf_eye::kKeyMaxLen];	// tf_eye::Format( heights )
};

// Validates the header (IDST, version 10, length <= size, bone / sequence counts and offsets inside the buffer); never reads outside it.
// A failed header -> headerOk false, every state Missing ("bad-header"), heights = Stock().
bool Evaluate( const studiohdr_t *hdr, size_t size, const Vector &eyeOffset, ModelResult &out );
int FindBone( const studiohdr_t *hdr, const char *name );	// -1 when missing
int FindSequence( const studiohdr_t *hdr, const char *label );	// -1 when missing
}
