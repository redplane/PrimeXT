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
}
