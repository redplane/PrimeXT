/*
tf_bot_quota.h - Tactical Force P15o: how many bots to add or remove now (engine-free)
Portions ported from SyPB (CCNHsK-Dev), Project SyPB/SyPB_BOT/source/control.cpp (MaintainBotQuota, RemoveFromTeam) @4c364fb.
SyPB is GPL-3.0 (repository) with MIT notices (files): see licenses/NOTICE.txt.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_bot_types.h"

namespace tf_bot
{
// multiplayerRules: false under the single-player rules class (also coop 1): bots are multiplayer only (human decision 2026-12-03), nothing is added or removed
struct QuotaInput { int quota; QuotaMode mode; int humans, bots, maxPlayers, keepSlot, botsRebel, botsSf; bool teams; bool multiplayerRules;
						int playersRebel, playersSf;
						bool noAutoKick; };	// P15ca.21: true = a human never pushes a bot out (tf_bot_auto_kick 0). P15ca.16: humans + bots per team; removeTeam uses them when their sum is above 0 (0 / 0: the bot counts decide)
// add / remove: how many bots to add or remove in this step (never both); removeTeam: which team the first removal is taken from (0 any / the last added, 1 Rebel, 2 Special Force)
struct QuotaStep { int add; int remove; int removeTeam; int held; };	// held (P15ca.21): removals the auto-kick-off rule withheld (log only)
QuotaStep Decide( const QuotaInput &in );		// maxPlayers <= 1 or !multiplayerRules -> nothing (a single-slot server has no room for a bot)
int FreeSlots( const QuotaInput &in );			// slots a bot may still take: maxPlayers - keepSlot - humans - bots (never negative; keepSlot clamped 0..4)
int Kept( const QuotaInput &in );				// P15ca.21: the most bots tolerated without counting humans: clamp( quota, 0, maxPlayers - keepSlot ); 0 single-player / maxPlayers <= 1
int Wanted( const QuotaInput &in );				// the bot count the quota asks for, clamped to what the server can hold

// P15ca.21: humans the quota counts: those who spawned plus those still connecting. A connecting human who never spawns (dropped while loading) stops counting after the timeout.
constexpr float kPendingHumanTimeout = 300.0f;
// after a level start the humans of the last level are expected back for this long
constexpr float kReturnWindow = 60.0f;
// spawned + connecting; during the return window at least the humans the last level ended with
int HumansForQuota( int spawned, int connecting, int expectedBack, float sinceLevelStart );
struct PendingHumans
{
	float since[33];						// 0 = no connecting human in this slot (index = entity index 1..32)
	void Clear( void );
	void Connect( int slot, float now );	// ClientConnect of a human (also a reconnect at a map change)
	void Done( int slot );					// ClientPutInServer or ClientDisconnect
	int Count( float now ) const;			// slots with 0 < now - since <= kPendingHumanTimeout
};
}
