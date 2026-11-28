/*
tf_scope.h - Tactical Force P11o: scope data (pure, compiled into both DLLs)
A scoped weapon is one row in kScopes. Nothing else keys on a weapon id: the client overlay, the view model gate, the
crosshair and the accuracy mode all read the row through GetScope().

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "weapons/tf_accuracy.h"

namespace tf_scope
{
struct ScopeDef
{
	int weaponId;
	int zoomFov;			// the single zoom level, degrees (AWP 40, OQ-W1)
	bool hideHipCrosshair;		// no dynamic crosshair while not zoomed (CS 1.6 snipers, OQ-W4)
	bool hideViewModelZoomed;	// the v_ model is not drawn while zoomed (human requirement)
	bool resumeAfterShot;		// fire unzooms; re-zoom when the next shot is allowed (CS m_bResumeZoom, OQ-W2)
	float blurTapPx;		// moving blur: pixels per gaussian tap at 1080 lines (OQ-W7)
};

constexpr float kSteadySpeed = 10.0f;	// u/s; [RGD] wpn_awp.cpp:105 (the "> 10" moving tier). OQ-W6
constexpr float kBlurFadeTime = 0.15f;	// s, the blur fades in and out over this time
constexpr float kToggleDelay = 0.3f;	// [RGD] wpn_awp.cpp:92

const ScopeDef *GetScope( int weaponId );		// nullptr = the weapon has no scope
bool IsZoomedFov( float fov );				// true when 0 < fov < 90 (0 = default FOV); NaN -> false
float ToggleFov( float currentFov, int zoomFov );	// zoomed -> 0; otherwise -> zoomFov (one level, no second step)
tf_accuracy::FireMode AccuracyMode( int weaponId, bool secondaryHeld, bool zoomed );
	// scoped weapon: zoomed -> Primary (scoped tiers), else Secondary (unscoped tiers);
	// any other weapon: secondaryHeld ? Secondary : Primary (today's rule, unchanged)
bool IsSteady( const tf_accuracy::Movement &mv );	// onGround && ( ducking || speed2D <= kSteadySpeed )
}
