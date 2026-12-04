/*
tf_ffa_rules.h - Tactical Force P15y: the pure rules of the free-for-all (settings, scoring, win decision, spawn pick, model pick, glow colour)
No engine calls: compiled into both DLLs and the server so the client self-test (tf_mode_selftest) can check every branch.
The respawn / protection timing is the team deathmatch's (tf_tdm_rules: 7 s respawn, 3 s protection, 5 s end screen, 15 s weapon stay) and is not repeated here.
Values: the human's answers 2026-12-04 (30 kills and 10 minutes by default, set in the configuration; ranges 10..30 min and 10..100 kills) and his TFM plugin
GamePlay_FreeForAll.sma (white glow shell 255 255 255, amount 16; a suicide never subtracts).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_round_rules.h"

namespace tf_ffa_rules
{
constexpr float kDefaultTimeLimitMin = 10.0f, kMinTimeLimitMin = 10.0f, kMaxTimeLimitMin = 30.0f;
constexpr int kDefaultFragLimit = 30, kMinFragLimit = 10, kMaxFragLimit = 100;
constexpr float kNoEnemy = 1.0e9f;	// SpawnCand::nearestEnemy when no other player is alive
constexpr float kSpawnClearRadius = 128.0f;	// a spawn spot with a player this close is "occupied" (the TDM PickSpot sphere)

struct Rgb { unsigned char r, g, b; };
constexpr Rgb kGlowWhite = { 255, 255, 255 };	// TFM GamePlay_FreeForAll fm_set_rendering (amount: tf_tdm_rules::kGlowAmount, 16)

float ClampTimeLimit( float minutes );	// 10..30 (fractions kept); NaN -> 10
int ClampFragLimit( float value );	// 10..100, fractions cut; NaN -> 30

// what a death adds to the killer's frags: +1 while the match is live and the killer is another player; 0 for a suicide, a world death and any death outside the live match
int FragDelta( bool live, bool killerIsOtherPlayer );

// reach: the kill sequence number of the player's last scored kill (0 = never scored); the lower reach got its score first
struct PlayerScore { int slot; int frags; unsigned reach; };
enum class Why : unsigned char { None = 0, FragLimit, TimeScore, TimeFirstReach, TimeDraw };
struct Decision { tf_round_rules::Winner winner; int slot; Why why; };	// winner Player + slot, Draw (slot 0), or None
// The order: a player at or over the frag limit wins (several: the highest frags, equal: the lowest non-zero reach; frag-limit); else, with the clock expired, the highest frags
// above 0 wins when alone on top (time-score), the lowest reach among those tied otherwise (time-first-reach); top 0 or nobody: draw (time-draw); else no decision yet.
// A reach of 0 never beats a scored reach (frags added by a map's game_score have no reach); equal everything: the earlier entry of `s`.
Decision Decide( const PlayerScore *s, int n, int fragLimit, bool clockExpired );
int Leader( const PlayerScore *s, int n );	// the slot on top by the same ordering without limits; 0 when nobody has scored (top frags <= 0)
const char *WhyName( Why w );	// "frag-limit", "time-score", "time-first-reach", "time-draw"; "" otherwise

// one spawn point: free = nobody within kSpawnClearRadius; nearestEnemy = the distance to the nearest living other player (kNoEnemy when none)
struct SpawnCand { bool free; float nearestEnemy; };
// Among the free spots: k = ceil( free / 3 ); the eligible ones are those whose distance is at least the k-th largest (ties included); roll in [0,1) picks one of them.
// No free spot: the one with the largest distance and telefrag = true (the classic rule kills the occupant). n == 0: -1.
int PickSpawn( const SpawnCand *c, int n, float roll, bool &telefrag );

enum class Model : unsigned char { Terror = 0, Sas };
// the model of a player's first spawn of the map: Sas when installed and fewer players wear it than Terror, else Terror (variety only, no meaning)
Model PickModel( int terrorCount, int sasCount, bool sasInstalled );
}
