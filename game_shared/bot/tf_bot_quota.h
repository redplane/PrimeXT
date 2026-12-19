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
						int playersRebel, playersSf; };	// P15ca.16: humans + bots per team; removeTeam uses them when their sum is above 0 (0 / 0: the bot counts decide)
// add / remove: how many bots to add or remove in this step (never both); removeTeam: which team the first removal is taken from (0 any / the last added, 1 Rebel, 2 Special Force)
struct QuotaStep { int add; int remove; int removeTeam; };
QuotaStep Decide( const QuotaInput &in );		// maxPlayers <= 1 or !multiplayerRules -> nothing (a single-slot server has no room for a bot)
int FreeSlots( const QuotaInput &in );			// slots a bot may still take: maxPlayers - keepSlot - humans - bots (never negative; keepSlot clamped 0..4)
int Wanted( const QuotaInput &in );				// the bot count the quota asks for, clamped to what the server can hold
}
