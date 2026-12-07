/*
tf_flash_trace.h - Tactical Force P15ag: how much non-glass wall lies between a flashbang blast and a point (the engine side; the curves are tf_flashbang)
Glass (a translucent brush entity, a glass breakable, a world surface whose PrimeXT material is "glass") counts as no wall at all.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "extdll.h"
#include "util.h"
#include "cbase.h"

struct FlashPath
{
	float wallU;	// summed thickness of the non-glass solid segments on the path, u (capped at tf_flashbang::kMaxWallU)
	float glassU;	// summed thickness of the glass segments, u
	int segments;	// solid segments found
	bool capped;	// the path stopped because the wall reached kMaxWallU or the segment limit
	bool blocked;	// at least one non-glass segment, however thin: the screen effect is then 0
};

// Walks from `from` to `to` ignoring monsters and players (bodies never shield). `ignore` is not hit; a hit on `target` ends the walk (the target's own body).
FlashPath TF_FlashPath( const Vector &from, const Vector &to, edict_t *ignore, edict_t *target );
// The three glass rules of the design: a render mode other than normal on a brush entity, a glass breakable, a surface material named "glass".
bool TF_IsGlassHit( const TraceResult &tr, const Vector &start, const Vector &end );
