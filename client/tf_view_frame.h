/*
tf_view_frame.h - the view model drawn at a frame the weapon code chooses (Tactical Force P15as.2)

The knife stab's cancel plays stab_start backwards: nothing is sent (the model has no such sequence, and the engine plays a sequence forward only). While the predicted weapon says
CBaseWeaponContext::ViewFrameOverride (the Reverse stage), the view model is held (frame rate 0) at the frame it gives, set every frame after the view is calculated; the camera bone
of the model (P15r) follows the drawn pose. When the override ends the engine animates the view model again (the idle sent at the end of the reverse restarts it).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

struct cl_entity_s;

// the predicted weapon after the latest command (CWeaponPredictingContext::PostThink): active = it wants the view model held at `frame` of a sequence of `numFrames` frames
void TF_NoteViewFrameOverride( bool active, float frame, int numFrames );

// V_CalcRefdef, first person, after the view model was set up: holds the view model at the noted frame (a note older than kMaxNoteAge, or none, leaves the engine's animation alone)
void TF_ApplyViewFrameOverride( struct cl_entity_s *view );

namespace tf_view_frame
{
constexpr double kMaxNoteAge = 0.15;	// s of client time: a note older than this is stale (prediction is off, the weapon changed, the game paused)

// the curstate.frame (0..255 of the sequence, StudioEstimateFrame multiplies it by the sequence's last frame / 256) that shows model frame `frame` of `numFrames`
float CurstateFrame( float frame, int numFrames );
}
