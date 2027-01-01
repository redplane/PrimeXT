/*
tf_gungame_rules.h - Tactical Force P15cz.1: the pure rules of the Gun game (the pool, the draw, which kills count, the knife stage)
No engine calls: compiled into the server and the client so the client self-test (tf_gungame_selftest) can check every branch.
Gun game (Team Deathmatch or Free For All with tf_deathmatch_type gungame): every player holds the knife and one random gun of the pool, every counting kill swaps the gun, and a
player (FFA) or team (TDM) at limit - 1 keeps only the knife until a knife kill wins the match.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "weapons/tf_weapon_registry.h"
#include "tf_loadout_choice.h"

namespace tf_gungame_rules
{
constexpr int kMaxPool = 48, kMaxPendingRolls = 8;

bool PoolClass( tf_weapon_registry::WeaponClass c );	// Pistol, Shotgun, Rifle, MarksmanRifle, SniperRifle, SubmachineGun
bool PoolSlot( tf_loadout_choice::Slot s );		// Primary, Secondary
// the weapon ids of every Primary / Secondary gun of the loadout catalogue, in catalogue order (a row with no registry entry is skipped); returns the count (<= max)
int BuildPool( int *outWeaponIds, int max );
// D1.3: uniform over the pool without lastId; lastId not in the pool: uniform over all n; n == 1 and it is lastId: that gun, repeatForced; n <= 0: -1. roll in [0, 1), NaN and out of range clamped
int Draw( const int *poolIds, int n, int lastId, float roll, bool &repeatForced );

// P15dc.1 (O5-O8): the Sequential list: one shuffled pass of the whole pool per pass, the passes one after the other; one list per map for every player
constexpr int kMaxSequence = 256;
struct Sequence { int ids[kMaxSequence]; int n = 0; int passes = 0; int passLen = 0; bool full = false; };
void ClearSequence( Sequence &s );
// appends one pass: every pool id once, shuffled by seed (a xorshift32 Fisher-Yates; seed 0 is replaced by a fixed value); its first id differs from the last id of the list so far when poolN > 1;
// returns the entries appended (0 for an empty pool, or a list that would pass kMaxSequence: s.full = true); repeatForced when a one-gun pool repeats the last id
int AppendPass( Sequence &s, const int *poolIds, int poolN, unsigned seed, bool &repeatForced );
bool NeedsPass( const Sequence &s, int step );	// step >= s.n and the list is not full
int IdAt( const Sequence &s, int step );		// the entry at step (0-based); past a full list it wraps inside the last pass (D1.3); -1 for an empty list, step < 0, or a step past a list that is not full
int PassOf( const Sequence &s, int step );		// 1-based pass number of a step (0 for an empty list or step < 0)

int KnifeStageScore( int limit );		// max( 2, limit ) - 1
bool InKnifeStage( int score, int limit );	// score >= KnifeStageScore( limit )

enum class KillWhy : unsigned char { Counted = 0, NotLive, SelfOrWorld, TeamKill, Unassigned, NotKnifeAtStage };
const char *KillWhyName( KillWhy w );		// "counted", "not-live", "self-or-world", "team-kill", "unassigned", "not-knife-at-stage"
struct KillIn { bool live, killerIsOtherPlayer, teamKill, scorerAssigned; int scoreBefore, limit; bool knifeKill; };
struct KillVerdict { bool counts, reroll, entersKnifeStage, wins; KillWhy why; };
KillVerdict Judge( const KillIn &in );		// D1.6

// P15cz.2 (D2.2): what a Gun game player never takes from the world: "weaponbox", "armoury_entity", every "weapon_*", the armour items "item_kevlar", "item_assaultsuit", "item_battery".
// False for nullptr and anything else (item_healthkit, the ammo entities).
bool PickupRefused( const char *what );

// P15cz.5 (G19): the texts of the Gun game notes (centre line and chat note); the server sends them through the engine centre print and tf_chat_server::Note
// "New weapon: <display name>"; "" for nullptr / empty; a small buffer cuts the text and ends it; returns the length written
int RollText( const char *displayName, char *out, int size );
int RollTextWithVariant( const char *displayName, const char *variantName, char *out, int size );	// P15db.5 (R6): "New weapon: M4A1 (ACOG)" for a pool variant, "New weapon: M4A1" for Default (an empty / null variant name)
const char *KnifeText( void );		// "Knife only: one kill to win"
// "<subject> is on the knife" (a player name in Free For All, the team display name in Team Deathmatch); "" for nullptr / empty
int KnifeNote( const char *subject, char *out, int size );
}
