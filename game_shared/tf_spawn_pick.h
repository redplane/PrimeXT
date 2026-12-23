/*
tf_spawn_pick.h - Tactical Force P15cg.5: the pure spawn-spot choice of the team game plays (Default, Team Deathmatch, Ghost, VIP) and of the classic deathmatch fallback.
No engine calls: compiled into the server and the client self-test.
Rule (human 2026-12-24, "a player must never be killed by another player's spawn"): a spot is taken only while a LIVING other player stands within kTakenRadius
(dead players, bodies and spectators never block a spot); when every spot is taken the least crowded one (the nearest living player the farthest away) is used
and nobody is damaged: the engine's player-stuck push separates the two.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_spawn_pick
{
constexpr float kTakenRadius = 64.0f;	// wider than the 32 u player hull; de_dust2_cz spots are 96 u apart, so every spot is usable
constexpr float kNoPlayer = 1.0e9f;	// the distance of a spot with no living other player near

// true when a living other player at `nearestLiving` units blocks the spot
bool Taken( float nearestLiving );

// Round robin: the first spot from `start` (wrapping) that is not taken, `fallback` false. Every spot taken: the spot with the largest distance (ties: the first from
// `start`), `fallback` true. A NaN distance ranks as 0. n <= 0: -1. `start` is reduced modulo n (negative -> 0). Never asks for a kill: there is no damage in this rule.
int Pick( const float *nearestLiving, int n, int start, bool &fallback );
}
