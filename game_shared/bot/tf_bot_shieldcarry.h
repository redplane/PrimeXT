/*
tf_bot_shieldcarry.h - Tactical Force P15bb.6: which bots carry the ballistic shield (pure, engine-free, built into both DLLs)
A bot carries a shield in every mode but the VIP assassination (only the VIP, P15ba.4) and on the melee-only maps (fy_, aim_): 1 or 2 per team at random (the human, 2026-12-14).
Round modes draw the count and the carriers at every round start; respawn modes draw the count once per map and a spawning bot takes the shield while its team is under the count.
Classic and free-for-all have no teams: all bots form one group with one server-wide count.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_bot
{
enum class ShieldMapRule : unsigned char { Normal = 0, MeleeOnly };	// the two values of tf_map_loadout::MapRule the rule reads

constexpr int kShieldMaxCount = 2;
constexpr float kShieldPickupRange = 600.0f;	// a shield lying in view within this distance is a pick-up target (the weapon scan's range)

bool ShieldBotsAllowed( ShieldMapRule rule, bool vipRound );	// D1: false on a melee-only map and in a VIP round
int ShieldCountRoll( float roll );			// D2: 1 (roll < 0.5) or 2; NaN -> 1
bool ShieldCountPerRound( bool roundMode );		// D2: true = drawn at every round start, false = once per map

struct CarrierCand { int ent; bool alive, isVip, carriesC4, kicking; };
// D3: a uniform pick without repeat of min( count, eligible ) among the eligible candidates (alive, not kicking, not the VIP, not the C4 carrier).
// rolls[i] in [0,1) decides the i-th pick (needs `count` values); out gets the picked `ent` values; returns how many were written.
int PickCarriers( const CarrierCand *c, int n, int count, const float *rolls, int *out );
bool SpawnTakesShield( int livingCarriers, int count );	// D3: a spawning bot takes the shield while its team's living bot carriers are fewer than the count

struct ShieldPickupIn { bool allowed, itemIsShield, primaryFree, enemySeen, isVip, banned; int livingCarriers, count; };
bool MayPickUpShield( const ShieldPickupIn &in );	// D7
}
