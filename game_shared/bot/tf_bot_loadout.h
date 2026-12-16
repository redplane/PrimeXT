/*
tf_bot_loadout.h - Tactical Force P15o phase D: bot classes, the random primary, the preference, balanced class assignment (engine-free)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_bot_types.h"
#include "tf_loadout_choice.h"

namespace tf_bot
{
constexpr int kClassCount = 4;
constexpr int kPoolMax = 32;	// P15ay.2: 16 until the Galil, the 17th primary, which the pool would have silently dropped (Primary positions are below MAX_WEAPON_POSITIONS 32)
constexpr float kPrefDefaultMin = 40.0f, kPrefDefaultMax = 70.0f;

// the registry weapon ids that are installed primaries (the server builds it from tf_weapon_registry)
struct PrimaryPool { int ids[kPoolMax]; int count; };

const char *ClassName( BotClass c );					// "shotgunner" "rifleman" "sniper" "smg"; "?" out of range
bool ParseBotClass( const char *s, BotClass &out );			// shotgunner rifleman sniper smg submachinegunner (any case); out untouched on false
// the class of a primary by the codes of the table (a weapon id of the registry). found = false for an id in no class (a pistol, the C4, a new primary)
BotClass ClassForPrimary( int weaponId, bool &found );
// the ids of the class that are present in the pool
void CategoryOf( BotClass c, const PrimaryPool &pool, PrimaryPool &out );
// P15bn.1 (human 2026-12-16): the bot secondary pool is { HK USP, TMP }; the other pistols are never bot secondaries
constexpr float kTmpSecondaryChance = 0.25f;
// roll in [0, 1): < kTmpSecondaryChance -> WEAPON_TMP, else WEAPON_HKUSP; out of range clamped, NaN -> HK USP
int RollSecondary( float roll );
// P15bv.2 (human 2026-12-16): hard and expert bots always wear armour; easy and normal bots wear it with chance kBotEasyArmorChance (0.70) per spawn.
// When a bot wears armour the kind is a coin flip: kindRoll in [0, 1): < kBotHelmetChance -> Kevlar, else Kevlar + Helmet.
// chanceRoll in [0, 1): < kBotEasyArmorChance -> armour (easy / normal only). Out of range rolls are clamped, NaN: chance fails, kind Kevlar.
// The server rolls both at every bot spawn / round start.
constexpr float kBotHelmetChance = 0.5f;
constexpr float kBotEasyArmorChance = 0.70f;
tf_loadout_choice::ArmorKind RollBotArmor( Difficulty d, float chanceRoll, float kindRoll );
// p in [min, max] percent: both clamped to 0..100, swapped when min > max; roll in [0, 1]
float DrawPreference( float minPct, float maxPct, float roll );
// roll < p -> a uniform pick in the class's category (an empty category: any primary); else a uniform pick outside it (nothing outside: the category).
// -1 for an empty pool. preferred tells which branch was taken (true for the first)
int RollPrimary( BotClass c, float pPct, const PrimaryPool &pool, float rollPref, float rollPick, bool &preferred );
// the class with the fewest bots; ties by the larger weight, then by roll in [0,1); a 0 weight is skipped (all 0: the roll over the counts)
BotClass AssignBalanced( const int countsByClass[4], const float weights[4], float roll );
bool ParseClassWeights( const char *s, float out[4] );		// "1 1 1 1"; false (out = 1 1 1 1) on fewer than 4 numbers, a negative or NaN one
}
