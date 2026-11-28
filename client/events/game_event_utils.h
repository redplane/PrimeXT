/*
game_event_utils.h - events-related code that used among several events
Copyright (C) 2024 SNMetamorph

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

#pragma once
#include "vector.h"
#include "matrix.h"

namespace GameEventUtils
{
	void EjectBrass(const Vector &origin, const Vector &angles, const Vector &velocity, int modelIndex, int soundType);
	// P11e: isLocal = the shooter is the local player. The tracer starts at the muzzle the player sees (view model, or the weapon
	// in the shooter's hand), a start offset in front of it, and ends at the impact point. origin is the eye.
	void FireBullet(int entIndex, bool isLocal, const matrix3x3 &camera, const Vector &origin, const Vector &direction, int tracerFreq);
	void CreateTracer(int entIndex, bool isLocal, const matrix3x3 &camera, const Vector &eye, const Vector &end, int frequency);
	void RegisterTracerCvars();	// tf_tracer_offset, tf_tracer_length, tf_tracer_speed, tf_tracer_debug
	void SpawnMuzzleflash();
}
