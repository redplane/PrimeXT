/*
tf_pellets.h - Tactical Force P12d: the random seeds of one pellet of a multi-pellet shot (pure, shared by both weapon layers)
A pellet draws four random numbers (x1, x2, y1, y2 of the circular gaussian spread). Before P12d pellet i used seeds
seed+i .. seed+3+i, so pellet i+2's x offset equalled pellet i's y offset (a fixed, correlated pattern). Pellet 1 keeps
exactly those seeds (seed+1 .. seed+4), so every one-bullet weapon draws the same numbers as before; pellet i >= 2 uses its own
block of four.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include <stdint.h>

namespace tf_pellets
{
// pellet is 1-based; part 1..4 = x1, x2, y1, y2
inline uint32_t Seed( uint32_t seed, int pellet, int part )
{
	return seed + 4u * (uint32_t)( pellet - 1 ) + (uint32_t)part;
}

// P15dg.1: the aim error of a whole shotgun pull (one random direction turns the pattern; part 1..4 = x1, x2, y1, y2). Clear of the pellet seeds
// (at most 12 pellets x 4 = seed + 48) and of tf_recoil::KickSeed ( seed + 5 ).
inline uint32_t AimSeed( uint32_t seed, int part )
{
	return seed + 1000u + (uint32_t)part;
}
}
