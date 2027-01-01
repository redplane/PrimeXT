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
#include "tf_variant_names.h"
#include "weapons/tf_map_loadout.h"

class CBasePlayer;
class CBasePlayerItem;

namespace tf_loadout_server
{
constexpr int kLogBurst = 4;		// "TFLOADOUT recv" lines per player per kLogWindow
constexpr float kLogWindow = 10.0f;

// per player (member of CBasePlayer, not saved: re-read from the userinfo at every spawn)
struct PlayerState
{
	char raw[80] = {};			// the last raw value (cut to 79 characters; P15bv.4: was 64)
	int rawLen = -1;			// its full length; -1 = nothing parsed yet
	tf_loadout_choice::Parsed parsed = {};
	bool noticePending = false;
	int logCount = 0;
	float logWindowStart = -1000.0f;
	int suppressed = 0;
	char equipped[80] = {};		// P15aq.3: the wire the player was last equipped with (Apply of the same wire does nothing)
	bool hasEquipped = false;
	bool spawned = false;			// P15bv.5: he has been in the game (a later invalid loadout kicks him; at connect the connect check refuses him)
	bool kicked = false;			// P15bv.5: the kick for an invalid loadout was issued
	tf_loadout_choice::Loadout given = {};	// P15co.4: the loadout really given at the last Equip (after the map, Ghost, Zombie and VIP rules), for the chat notes
	bool hasGiven = false;
	tf_variant_names::Table names;		// P15db.1 (V19): the variant names the client sent beside its wires, by wire (server memory, never saved, cleared at connect, disconnect and map load)
	char givenNames[2][tf_loadout_choice::kVariantNameMax + 1] = {};	// P15db.1: the names of the Primary / Secondary really given at the last Equip ("" = Default or no attachment given)
	float namesWindowStart = -1000.0f;	// P15db.1: the tf_loadout_names rate window
	int namesInWindow = 0;
	bool namesLimitLogged = false;
};

// P15bv.5: the server refuses an invalid loadout (tf_loadout_choice::Validate: malformed, a reject, over the 10-point budget): at connect (the engine shows the reason and
// disconnects), and later (a changed userinfo or an apply: he is told the reason and kicked). Bots are never checked.
bool CheckConnect( edict_t *e, char reason[128] );
void OnUserInfo( CBasePlayer *pl, const char *wire, const char *source );	// re-parses only when the raw value changed; P15da.1: a connected player with a registered profile ignores a value that is not one of its three loadouts
void SetFromProfile( CBasePlayer *pl, const char *wire );	// P15da.1: the loadout of an accepted profile (a registration or a change): stored as his value, bypassing the lock
void PlayerSpawn( CBasePlayer *pl, bool keepCarried );				// both rules classes; bots take today's path
void Equip( CBasePlayer *pl, const char *why );					// Strip, game_player_equip (humans), Give, select, log, notices
int Strip( CBasePlayer *pl, const char *why );					// everything but the C4; never a weapon box
void Give( CBasePlayer *pl, const tf_loadout_choice::Loadout &l, const char *why );
CBasePlayerItem *TF_GiveLoadoutItem( CBasePlayer *pl, const char *classname );	// the given item, or nullptr (the entity is removed)
void ApplyArmour( CBasePlayer *pl, tf_loadout_choice::ArmorKind k );			// P15bv.2: armour 100 (capped) and its kind, or 0 and None; also used for the bots (tf_bot_manager)
void TopUpReserve( CBasePlayer *pl, const char *classname );				// P15ba.3: the reserve of the weapon's ammo type up to its max carry (P15cr.2: a human gets the spare magazines of the gun and the same carry limit, a bot the full carry)
// P15as.5: the rule of the map being played (fy_ / aim_ -> melee only; the test build cvar tf_dev_melee_only overrides it); logs "TFLOADOUT map-rule" once per map
tf_map_loadout::MapRule CurrentMapRule( void );
void ReceiveNames( CBasePlayer *pl, int argc, const char *const *argv );	// P15db.1 (V19): the tf_loadout_names command (argv[0] = the command name); the test stages call it too
void OnDisconnect( edict_t *e );						// P15db.1: the variant names of the slot go
void LevelStart( void );							// P15db.1: ServerActivate: the variant names of every player go (the client re-sends them at its InitHUD registration)
void OnRestore( CBasePlayer *pl );						// level change / save load: no spawn point until the next spawn

// P15aq.3: the B change. The server is the judge: the client only asks (tf_loadout_apply <wire>) and shows the verdict it is sent (user message TFLoadout, 2 bytes: verdict, event).
void NoteWeaponAction( CBasePlayer *pl, int pressedButtons );			// first thing in CBasePlayer::ItemPostFrame: a newly pressed weapon action sets the weapon-used latch (humans)
tf_loadout_choice::Verdict CurrentVerdict( CBasePlayer *pl, float *distance = nullptr );	// the rule applied to the facts of this player now
void ThinkStatus( CBasePlayer *pl );						// PostThink (humans): pushes the verdict when it changed, at most every kStatusInterval
void SendStatus( CBasePlayer *pl, tf_loadout_choice::Event e );			// a TFLoadout message to this player
void ApplyCommand( CBasePlayer *pl, const char *wire, int loadoutNumber );	// P15da.1: tf_loadout_apply: the lock first, then Apply (the test stages call it)
bool ClientCommand( CBasePlayer *pl, const char *cmd );				// tf_loadout_apply <wire> / tf_loadout_status; true = handled
// the core of tf_loadout_apply (the command reads its argument and calls this; the self-tests call it directly):
// Ignored = a bot, no player, or inside the kApplyCooldown of the last apply; Applied = the player was re-equipped (or already had this loadout: nothing done);
// Refused = a condition failed (the value is kept for the next spawn).
enum class ApplyResult : unsigned char { Ignored, Applied, Refused };
ApplyResult Apply( CBasePlayer *pl, const char *wire, tf_loadout_choice::Verdict *verdict = nullptr, int loadoutNumber = 0 );	// P15co.4: the loadout tab 1..3 the client sent (0 = unknown) for the chat notes

// the reason the next spawns are logged with ("spawn" by default): the bomb-defuse round start sets "round" and the round number
void SetSpawnReason( const char *why, int round );

#ifdef TF_DEV_TESTS
int TestKickLines( void );	// P15bv.5: the number of "TFLOADOUT kick" lines printed so far
void RegisterDevCvar( void );	// P15as.5: tf_dev_melee_only (-1 auto from the map name, 0 full loadout, 1 melee only)
void TestForbidMode( bool forbid );	// P15aq.3: the mode refuses the B change (the real modes all allow it)
int TestRecvLines( void );	// the number of "TFLOADOUT recv" lines printed so far (spam test)
int TestEquipLines( void );	// the number of "TFLOADOUT equip" lines printed so far
const tf_loadout_choice::Parsed &TestParsed( CBasePlayer *pl );
void TestResetLogLimit( CBasePlayer *pl );	// start a fresh log window (the tests change the value many times in a second)
#endif
}
