/*
tf_bot_shieldcarry.h - Tactical Force P15bb.6: which bots carry the ballistic shield (pure, engine-free, built into both DLLs)
A bot carries a shield in every mode but the VIP assassination (only the VIP, P15ba.4) and on the melee-only maps (fy_, aim_). How many follows the team size (P15bc.1, the human 2026-12-15): 1-3 people -> 1 with a 30 % chance else none; 4-8 -> 0..1; 9-16 -> 0..2; 17-24 -> 0..3; 25 or more -> 0..4 (uniform).
Round modes draw the count and the carriers at every round start; respawn modes draw the count at the first bot kit and redraw it when the group moves into another row; a spawning bot takes the shield while its team is under the count.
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

constexpr int kShieldMaxCount = 4;			// the top row of the table
constexpr int kShieldRowCount = 5;
constexpr float kShieldSmallTeamChance = 0.30f;	// row 0 (1-3 people): 1 shield bot with this chance, else none
constexpr float kShieldPickupRange = 600.0f;	// a shield lying in view within this distance is a pick-up target (the weapon scan's range)

bool ShieldBotsAllowed( ShieldMapRule rule, bool vipRound, bool ghostMatch = false, bool zombieMatch = false );	// D1: false on a melee-only map and in a VIP round; P15cg.4 (D4.5): and in a Ghost match; P15ci.1 (Z25): and in a Zombie match
int ShieldCapRow( int people );				// D1: 0 (<= 3), 1 (4-8), 2 (9-16), 3 (17-24), 4 (>= 25)
int ShieldCapOfRow( int row );				// D1: 1, 1, 2, 3, 4; a row outside 0..4 is clamped
const char *ShieldRowName( int row );			// D1: "1-3", "4-8", "9-16", "17-24", "25+"
int ShieldCountDraw( int people, float roll );		// D2: row 0 -> roll < 0.30 ? 1 : 0; else floor( roll * ( cap + 1 )) clamped to 0..cap; NaN / negative -> 0
bool ShieldCountRedraw( int drawnRow, int people );	// D5: true when nothing was drawn (-1) or the people moved into another row
bool ShieldCountPerRound( bool roundMode );		// D2: true = drawn at every round start, false = once per map

struct CarrierCand { int ent; bool alive, isVip, carriesC4, kicking; };
// D3: a uniform pick without repeat of min( count, eligible ) among the eligible candidates (alive, not kicking, not the VIP, not the C4 carrier).
// rolls[i] in [0,1) decides the i-th pick (needs `count` values); out gets the picked `ent` values; returns how many were written.
int PickCarriers( const CarrierCand *c, int n, int count, const float *rolls, int *out );
bool SpawnTakesShield( int livingCarriers, int count );	// D3: a spawning bot takes the shield while its team's living bot carriers are fewer than the count

struct ShieldPickupIn { bool allowed, itemIsShield, primaryFree, enemySeen, isVip, banned; int livingCarriers, count; };
bool MayPickUpShield( const ShieldPickupIn &in );	// D7
}
