/*
tf_player_melee.h - Tactical Force P15as: the server swing of a melee weapon (called from CPlayerBaseMelee)
The trace (a line, then a hull so a near-miss still connects), the sounds, the blood or the wall decal and the damage. The knife's numbers are the tf_melee::Def row.
The first target along the aim is the only one hit. Every slash does the row's damage wherever it lands (no hit-group multiplier; only a ghost's knife from behind does x 1.5, P15cu.5): TakeDamage( DMG_SLASH )
goes through the same armour and friendly-fire rules as a bullet. Single-player and multiplayer run this one code.
Shared by the stab (P15as.2) and the bot bonus (P15as.4).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "weapons/tf_melee.h"

class CBasePlayer;

namespace tf_player_melee
{
struct Hit
{
	CBaseEntity *target;		// the entity the swing touched: the world is an entity too (worldspawn); nullptr = empty air
	TraceResult *tr;		// valid while the Hit lives (points into the caller's TraceResult)
	float dist;			// u from the eye to the contact point
	bool hull;			// the hit came from the hull check (a near-miss), not the line
	tf_melee::SlashResult kind;	// Miss, Wall or Flesh
};

// Traces from the eye along the view (v_angle + punch) for `reach` u: a line, and when it touches nothing a head hull to the same end (the hull contact is then refined by a
// ported FindHullIntersection). Fills tr and out; returns true when something was touched.
bool TraceMelee( CBasePlayer *pl, float reach, TraceResult &tr, Hit &out );

// The sounds, the effects and the damage of a touched swing: returns the damage dealt to the target (0 when it cannot take any).
// fleshSound: the sound of a hit on flesh (the stab sound); nullptr = one of the Def's hit sounds (the slash).
int ApplyMeleeDamage( CBasePlayer *pl, const tf_melee::Def &d, const Hit &h, int damage, const char *fleshSound = nullptr );

// One slash: trace, effects, damage, log. Returns the result (the caller sets the cycle from it).
tf_melee::SlashResult Slash( CBasePlayer *pl, const tf_melee::Def &d, const char *weaponCode );

// P15as.2, the stab: one probe of the thrust (one per command while the blade is out): the blade reaches tf_melee::StabReachAt( elapsed ) along the aim. Returns true when the stab is
// resolved (it hit a player, an NPC, a breakable or the world); false = nothing in reach yet, try the next command. Damage = StabDamage( the distance, the progress of the thrust when the blade
// first reached that distance ); the stab sound on flesh, the wall sound and a decal on a wall; logs one TFMELEE stab line.
bool Stab( CBasePlayer *pl, const tf_melee::Def &d, float elapsed, float prevElapsed, float fps, const char *weaponCode );
// P15ce.4: the swing of every stab, hit or miss: the slash whoosh (CHAN_WEAPON, the Def's slash sounds, pitch 94 to 109) when the thrust starts, and the kill cam shot record as a slash has;
// logs TFMELEE stab swing (aiconsole). The impact sounds of a stab that hits are the stab / wall sounds on CHAN_ITEM (ApplyMeleeDamage), so they never cut the swing.
void StabSwing( CBasePlayer *pl, const tf_melee::Def &d, const char *weaponCode );
// the hit window passed with nothing touched: logs the miss (no hit sound)
void StabMiss( CBasePlayer *pl, const tf_melee::Def &d, const char *weaponCode, float elapsed );

#ifdef TF_DEV_TESTS
// P15cu.5: what the last ApplyMeleeDamage played on the attacker's side: "shield" (a shield stopped it all), "shield+flesh", "flesh", "wall", or "none"
const char *DevLastSound();
// test build: the record of the stabs (tf_test_melee reads it); result Miss = the window passed with nothing in reach
struct StabRecord { int player; tf_melee::SlashResult result; int target; int dealt; float dist, reach, elapsed, progress, time, hpBefore, hpAfter; };
int StabSwingTotal();			// swings since the last ResetStabRecords
float StabSwingTime( int n );		// server time of the n-th swing (0 = the first), 0 when out of range
int StabRecordTotal();
const StabRecord *StabRecordAt( int n );
void ResetStabRecords();
// test build: the record of the slashes (tf_test_melee reads it): the last kMaxRecords, oldest first when more were made
struct Record { int player; tf_melee::SlashResult result; int target; int dealt; float dist; bool hull; float cycle; float time; float hpBefore, hpAfter; };
constexpr int kMaxRecords = 64;
int RecordTotal();				// slashes made since the map started (or ResetRecords)
const Record *RecordAt( int n );		// n-th slash (0 = the first), nullptr when out of range or no longer kept
void ResetRecords();
#endif
}
