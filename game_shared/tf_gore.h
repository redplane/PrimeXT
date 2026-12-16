/*
tf_gore.h - Tactical Force P15bp.1: no blood and no gibs anywhere in the game (pure rule, no engine calls)
The human, 2026-12-16: "I don't want blood any gibs effect in the game, remove it". Hard-off, no setting: the violence_* engine cvars are
not read. A death that the stock Half-Life rule would gib is a normal death (the body lies on the floor). Every choke point of the server
(util.cpp, combat.cpp, weapons.cpp, player.cpp, the gib / blood entities) and of the client decal code asks this module.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_gore
{
constexpr bool kBlood = false;	// P15bp.1 (human 2026-12-16): no blood effect anywhere, no setting
constexpr bool kGibs = false;	// P15bp.1: no gibs; a death that would gib is a normal death and leaves a corpse
constexpr int kGibNormal = 0, kGibNever = 1, kGibAlways = 2;	// = GIB_NORMAL / GIB_NEVER / GIB_ALWAYS (cbase.h; static_assert in combat.cpp)

bool ShowBlood( bool bleeds );	// kBlood && bleeds (always false)
bool AllowGib( void );	// kGibs (always false)
// The Half-Life rule: ( iGib == kGibNormal && health < gibHealth ) || iGib == kGibAlways. NaN health -> false. For logs and tests only.
bool StockWouldGib( int iGib, float health, float gibHealth );
// redblood, yellowblood, bodyhurt_red, bodyhurt_yellow (also "group@entry") and the engine names {blood1-{blood6, {yblood1-{yblood6
// (with or without the "{"); case-insensitive; NULL / "" -> false.
bool IsBloodDecal( const char *name );
// Gore models and sprites (case-insensitive, '\\' == '/'; NULL / "" -> false).
bool IsGoreModel( const char *path );
int GoreModelCount( void );
const char *GoreModelAt( int i );	// NULL out of range

enum class Kind : unsigned char { BloodSprite, BloodStream, BloodDecal, BloodStudioDecal, BodyDecal, GibDeath, GibSpawn, GibShooter, ClientDecal, Count };
const char *KindName( Kind k );	// "?" out of range

// Counters: compiled only in the test build (no-op / 0 in the real game).
void NoteRefused( Kind k );
int Refused( Kind k );
void ResetCounters( void );
}
