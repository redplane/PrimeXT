/*
tf_loadout_server.h - Tactical Force P15aq.1: the server equips a human player with the loadout his client sent
Wire: the userinfo key _tfl (game_shared/tf_loadout_choice.h). Both rules classes call PlayerSpawn (one function: single-player and multiplayer behave
the same): a human is stripped (never dropped), the map's game_player_equip is touched, then the loadout is given with a full carry. Bots keep the
old spawn (game_player_equip, the HK USP default).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_loadout_choice.h"

class CBasePlayer;
class CBasePlayerItem;

namespace tf_loadout_server
{
constexpr int kLogBurst = 4;		// "TFLOADOUT recv" lines per player per kLogWindow
constexpr float kLogWindow = 10.0f;

// per player (member of CBasePlayer, not saved: re-read from the userinfo at every spawn)
struct PlayerState
{
	char raw[64] = {};			// the last raw value (cut to 63 characters)
	int rawLen = -1;			// its full length; -1 = nothing parsed yet
	tf_loadout_choice::Parsed parsed = {};
	bool noticePending = false;
	int logCount = 0;
	float logWindowStart = -1000.0f;
	int suppressed = 0;
};

void OnUserInfo( CBasePlayer *pl, const char *wire, const char *source );	// re-parses only when the raw value changed
void PlayerSpawn( CBasePlayer *pl, bool keepCarried );				// both rules classes; bots take today's path
void Equip( CBasePlayer *pl, const char *why );					// Strip, game_player_equip (humans), Give, select, log, notices
int Strip( CBasePlayer *pl, const char *why );					// everything but the C4; never a weapon box
void Give( CBasePlayer *pl, const tf_loadout_choice::Loadout &l, const char *why );
CBasePlayerItem *TF_GiveLoadoutItem( CBasePlayer *pl, const char *classname );	// the given item, or nullptr (the entity is removed)
void OnRestore( CBasePlayer *pl );						// level change / save load: no spawn point until the next spawn

// the reason the next spawns are logged with ("spawn" by default): the bomb-defuse round start sets "round" and the round number
void SetSpawnReason( const char *why, int round );

#ifdef TF_DEV_TESTS
int TestRecvLines( void );	// the number of "TFLOADOUT recv" lines printed so far (spam test)
int TestEquipLines( void );	// the number of "TFLOADOUT equip" lines printed so far
const tf_loadout_choice::Parsed &TestParsed( CBasePlayer *pl );
void TestResetLogLimit( CBasePlayer *pl );	// start a fresh log window (the tests change the value many times in a second)
#endif
}
