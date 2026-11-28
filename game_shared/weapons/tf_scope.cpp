/*
tf_scope.cpp - Tactical Force P11o: scope data (see tf_scope.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/tf_scope.h"
#include "weapons/awp.h"

namespace tf_scope
{
namespace
{
// weaponId, zoomFov, hideHipCrosshair, hideViewModelZoomed, resumeAfterShot, blurTapPx
const ScopeDef kScopes[] = {
	{ WEAPON_AWP, 40, true, true, true, 1.5f },
};
}

const ScopeDef *GetScope( int weaponId )
{
	for( const ScopeDef &s : kScopes )
		if( s.weaponId == weaponId )
			return &s;
	return nullptr;
}

bool IsZoomedFov( float fov )
{
	return fov > 0.0f && fov < 90.0f;	// NaN fails both comparisons
}

float ToggleFov( float currentFov, int zoomFov )
{
	return IsZoomedFov( currentFov ) ? 0.0f : (float)zoomFov;
}

tf_accuracy::FireMode AccuracyMode( int weaponId, bool secondaryHeld, bool zoomed )
{
	if( GetScope( weaponId ))
		return zoomed ? tf_accuracy::FireMode::Primary : tf_accuracy::FireMode::Secondary;
	return secondaryHeld ? tf_accuracy::FireMode::Secondary : tf_accuracy::FireMode::Primary;
}

bool IsSteady( const tf_accuracy::Movement &mv )
{
	return mv.onGround && ( mv.ducking || mv.speed2D <= kSteadySpeed );
}
}
