/*
tf_ghost_server.h - Tactical Force P15cf.2: the server side of the Ghost game play
Ghost is an overlay on the Default missions (bomb defuse, VIP, elimination): the Rebels are the ghosts. See TACTICAL_FORCE.md "Ghost game play (P15cf)".
*/
#pragma once

#include "tf_game_mode.h"
#include "tf_loadout_choice.h"

class CBasePlayer;

namespace tf_ghost_server
{
void BeginMap( const tf_game_mode::Resolution &res );	// InstallGameRules, once per map: remembers the resolution and logs TFGHOST
bool MatchOn( void );	// a Ghost match is running (multiplayer, tf_mode ghost, a de_ / cs_ / as_ map): the one question every Ghost rule asks
bool IsGhostTeam( const CBasePlayer *pl );	// MatchOn and the player is a Rebel
bool IsGhost( const CBasePlayer *pl );	// IsGhostTeam, alive and not an observer
const char *GameDescription( void );	// "Tactical Force - Ghost"

// P15cf.6 (D6.2): Equip: a Rebel of a Ghost match gets the filtered loadout (tf_ghost_rules::FilterLoadout: melee, flashbangs, a shield where the map allows it, no armour);
// logs "TFGHOST equip player=<n> kept=<classes> removed=<classes> armour=0". False (loadout untouched, no log) for anybody else.
bool ApplyLoadout( CBasePlayer *pl, tf_loadout_choice::Loadout &l );
// P15cf.6 (D6.3): the gate of every pick-up and give: true = this Rebel may not carry this weapon (a gun, an explosive grenade, a shield on an as_ map). False for a Special Force
// player, outside a Ghost match and inside a DevGrantScope (test build). A pure answer, no log.
bool WeaponBanned( const CBasePlayer *pl, int weaponId );
// the pick-up guard's log: "TFGHOST pickup refused player=<n> weapon=<classname>" at most once a second
void LogPickupRefused( const CBasePlayer *pl, const char *classname );
#ifdef TF_DEV_TESTS
// D6.6 (test build only): the give and tf_test_give commands open this so evidence runs can still give a Rebel anything; the real game has no bypass
struct DevGrantScope { DevGrantScope(); ~DevGrantScope(); };
#endif
}

#ifdef TF_DEV_TESTS
void TF_Ghost_RegisterTest( void );	// server/tf_ghost_server.cpp: tf_test_ghostmatch; server/tf_ghost_test.cpp: tf_test_ghost (P15cf.6)
#endif
