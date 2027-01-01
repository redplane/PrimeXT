/*
tf_gungame_server.h - Tactical Force P15cz.1: the Gun game on the server (Team Deathmatch / Free For All with the host setting tf_deathmatch_type gungame)
Rules: game_shared/tf_gungame_rules.h. Every spawn gives the knife and one random gun of the pool (the loadout is never given); a counting kill queues a roll that Frame() applies
(the gun is swapped, never inside PlayerKilled); a player (FFA) or team (TDM) at limit - 1 keeps only the knife. See TACTICAL_FORCE.md "Gun game (P15cz.1)".

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_game_mode.h"
#include "tf_deathmatch_type.h"
#include "tf_gungame_rules.h"
#include "tf_gungame_order.h"

class CBasePlayer;

namespace tf_gungame_server
{
constexpr const char *kOrderCvar = "tf_gungame_order", *kOrderVoteCvar = "tf_gungame_order_vote";	// P15dc.1: the host's weapon order (random | sequential) and the vote's one-shot order for the next map only (task 100)
constexpr const char *kHostCvar = "tf_deathmatch_type", *kVoteCvar = "tf_deathmatch_type_vote";	// P15cz.3: the host's setting (default | gungame | random) and the vote's one-shot kind for the next map only
void RegisterCvars( void );				// server/game.cpp GameDLLInit; the test build adds tf_dev_gungame_force, tf_dev_gungame_roll, tf_test_gungame
// InstallGameRules, once per map load: reads the vote's one-shot tf_deathmatch_type_vote (valid word: why=voted, cleared at once), else the host setting; a Random is drawn here (50 / 50, once per map load);
// logs "TFGUNGAME type=<resolved> requested=<word> why=<host|voted|bad-host> roll=<r|-> match=<on|off> mode=<name>" and "TFGUNGAME pool n= list="
void BeginMap( const tf_game_mode::Resolution &res );
tf_gungame_order::Order MatchOrder( void );		// P15dc.1: the order of this map's Gun game match (Random outside a Gun game match)
tf_gungame_order::Order RequestedOrder( void );		// P15dc.1: the order asked for this map (vote or host), whether or not the map plays Gun game
int Step( int slot );					// P15dc.1: Sequential: his 0-based step in the list, -1 = none yet
const tf_gungame_rules::Sequence &List( void );		// P15dc.1: the map's Sequential list (tests, evidence)
bool MatchOn( void );					// a Gun game match is running on this map
tf_deathmatch_type::DeathmatchType MatchType( void );	// the resolved kind (Default or GunGame; never Random); Default outside Team Deathmatch / Free For All
tf_deathmatch_type::DeathmatchType RequestedType( void );	// P15cz.3: the word asked for this map (Random stays Random)
void AnnounceToLateJoiner( CBasePlayer *pl );		// P15cz.3 (D3.3): a human who joins a Random match after its start gets the chat note once at his first spawn
void EquipSpawn( CBasePlayer *pl, const char *why );	// humans and bots: the knife and a gun (P15dc.1: a new gun at the first spawn of the match, or the kept gun; a kill made at or after his death is applied first; knife only in the knife stage and on a fy_ / aim_ map)
bool KnifeStage( const CBasePlayer *pl );		// his standing (player in FFA, team in TDM) is at limit - 1
void OnKill( CBasePlayer *killer, const tf_gungame_rules::KillVerdict &v );	// a counted kill queues a roll (at most kMaxPendingRolls)
void OnDeath( CBasePlayer *victim );			// P15dc.1: nothing cleared: the gun is kept and a kill made at or after his death still counts (O1, O2)
void OnMatchStart( void );				// the modes' StartMatch: every player starts over (the Sequential list is kept, O4)
void OnDisconnect( CBasePlayer *pl );			// the slot's memory cleared
void Frame( void );					// CHalfLifeMultiplay::Think after Mode()->Think(): knife-stage strips and pending rolls
int LastGun( int slot );				// the weapon id of his last draw, 0 = none
// P15cz.2: no loadout extras, no pick-up, no drop, no death drop
bool RefusesPickup( CBasePlayer *pl, const char *what );	// D2.2: a Gun game match and tf_gungame_rules::PickupRefused( what ); logs "TFGUNGAME refuse ... via=pickup why=gungame" at most once a second
bool RefusesDrop( CBasePlayer *pl, const char *what );		// D2.4: every drop (the gun, the knife) is refused in a Gun game match; logged via=drop
bool RefusesGive( CBasePlayer *pl );				// D2.6: the real game refuses the cheat give in a Gun game match (logged via=give); the test build never refuses
bool BansFloorGuns( void );					// D2.3: the bots' pick-up searches ignore guns (a Gun game match, outside the server's own give and the test build's give)
bool DeathDropsNothing( void );					// D2.5: MatchOn(): no weaponbox, no loose ammo (CHalfLifeMultiplay::DeadPlayerWeapons / DeadPlayerAmmo)
void NoteLoadoutUnused( CBasePlayer *pl );			// D2.1: a human whose loadout holds an unused extra gets the chat note once per map
#ifdef TF_DEV_TESTS
void RegisterDevCommands( void );			// tf_dev_gungame_roll <player index> [n], tf_test_gungame <stage>
struct DevGiveScope { DevGiveScope(); ~DevGiveScope(); };	// D2.6: the test build's give / tf_test_give pass the pick-up and drop refusals
bool DevGiveActive( void );
void DevNoteHit( CBasePlayer *attacker, float damage );	// P15cz.4: CBasePlayer::TakeDamage through tf_bot_manager::OnDamageDealt: a hit of the tf_test_gungame botguns check
#endif
}
