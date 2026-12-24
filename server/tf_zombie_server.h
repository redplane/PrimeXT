/*
tf_zombie_server.h - Tactical Force P15ci.1: the server side of the Zombie game play
Zombie is a mode of its own (tf_game_mode::Mode::Zombie, CZombieMode, `tf_mode zombie`): two sides on the two player team numbers (Human = 2, the Special Force slot; Zombie = 1, the Rebel
slot) and the look a human chose (Rebel or Special Force) kept apart in CBasePlayer::m_tfLookTeam. See TACTICAL_FORCE.md "Zombie game play (P15ci)".

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "tf_game_mode.h"
#include "tf_loadout_choice.h"
#include "tf_teams.h"
#include "tf_zombie_class.h"
#include "weapons/tf_melee.h"

class CBasePlayer;

namespace tf_zombie_server
{
void BeginMap( const tf_game_mode::Resolution &res );	// InstallGameRules, once per map: remembers the resolution and logs "TFZOMBIE match=on|off map=<map>"
bool MatchOn( void );	// a Zombie match is running (multiplayer, tf_mode zombie, a de_ / cs_ / as_ / zm_ map): the one question every Zombie rule asks
bool IsHuman( const CBasePlayer *pl );	// MatchOn and the player is on the Human side
bool IsZombie( const CBasePlayer *pl );	// MatchOn and the player is on the Zombie side (no zombie exists before P15ci.2)
tf_teams::Team LookTeam( const CBasePlayer *pl );	// the look a player chose (Rebel or Special Force); Unassigned outside a Zombie match or before he chose
const char *GameDescription( void );	// "Tactical Force - Zombie"
// Z25: Equip: a human of a Zombie match gets his loadout without a shield (tf_zombie_rules::FilterHumanLoadout); logs "TFZOMBIE equip player=<n> removed=<classes>". False (loadout untouched, no log) outside a match
// or when nothing was removed.
bool ApplyLoadout( CBasePlayer *pl, tf_loadout_choice::Loadout &l );

// ---- P15ci.2: the Classic zombie (D2.3 - D2.10) ----
const tf_zombie_class::Def *ClassOf( const CBasePlayer *pl );	// the class row of a zombie (a player on the Zombie side of a Zombie match); nullptr for anybody else
// Precache: ClientPrecache calls it in a Zombie match: the zombie player model, the hand model and the class sounds, each only when the file is installed (one TFZOMBIE warning per missing
// asset per map; the knife's own v_ model and the look model are used then)
void Precache( void );
bool PlayerModelInstalled( void );
const char *PlayerModelPath( void );	// models/player/zombie/zombie.mdl
// D2.3: turns a living human into the zombie `c` in place (no respawn, no teleport: origin, angles, velocity and duck state are kept): moves him to the Zombie side, removes every weapon, ammo and
// his armour, gives and selects the knife (drawn with the class hand model, no third-person model), puts on the zombie player model, sets his health and max health to ClampHealth( startHealth ),
// the speed key and clears his zoom. Logs "TFZOMBIE zombify player=<n> class=<code> health=<h> why=<test|first|infect>". False (nothing changed) outside a Zombie match, for a dead or team-less
// player or an unknown class.
bool Zombify( CBasePlayer *pl, tf_zombie_class::ClassId c, int startHealth, const char *why );
// D2.9: a zombie is a human again on the Human side with his look model, no class, key 0 (the round start's respawn gives the loadout, the health and the armour). Logs "TFZOMBIE humanize".
void Humanize( CBasePlayer *pl, const char *why );
// D2.5: sets the physics info key tfzm for a living zombie ("1" Classic), "0" otherwise, only when the value changes (PostThink and Killed)
void SyncPhysKey( CBasePlayer *pl );
// D2.5: the run factor on the weapon's speed: runSpeed / kBaseMaxSpeed for a living zombie, 1 for anybody else
float SpeedFactor( const CBasePlayer *pl );
// D2.6 / D2.7: StartFrame: the still tracking and the healing of every living zombie, the sv_maxspeed raise, the TFZombie message
void Frame( void );
void SendState( CBasePlayer *pl, bool force );	// TFZombie to one client
// D2.4: the knife's sounds of a zombie's hand (the class row), the weapon's own when the zombie sounds are not installed or the player is no zombie
tf_melee::Def HandDef( const CBasePlayer *pl, const tf_melee::Def &d );
// D2.9: the class's pain and death sound; false (the stock sound plays) for a non-zombie or when the sound files are not installed
bool PainSound( CBasePlayer *pl );
bool DeathSound( CBasePlayer *pl );
// D2.8: a zombie takes nothing from the world (an armoury, a weapon box, ammo, armour, a dropped C4); logs "TFZOMBIE pickup refused" at most once a second. A pure answer for the VIP guard.
bool RefusesPickup( const CBasePlayer *pl, const char *what );
// D2.8: a zombie may carry only melee
bool WeaponBanned( const CBasePlayer *pl, int weaponId );
#ifdef TF_DEV_TESTS
// test build: the healing events of a zombie since he was zombified (count, and the time of the first one, -1 none), for tf_test_zombie heal
int DevHealCount( const CBasePlayer *pl );
float DevFirstHealAt( const CBasePlayer *pl );
void DevResetHeal( CBasePlayer *pl );	// the clock and the counters start again (the next Frame counts the still stretch from now)
#endif
}

#ifdef TF_DEV_TESTS
void TF_Zombie_RegisterTest( void );	// server/tf_zombie_test.cpp: tf_test_zombie
#endif
