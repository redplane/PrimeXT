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
#include "tf_zombie_rules.h"
#include "tf_damage_kind.h"
#include "weapons/tf_melee.h"
#include "tf_zombie_type.h"

class CBasePlayer;
class CBaseEntity;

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
bool CheckAssets( const char *map, bool wanted );	// InstallGameRules, before Resolve: wanted (multiplayer, tf_mode zombie, a map that allows it) checks the required files (tf_zombie_assets); true = every file is there (or not wanted). A missing one logs "TFZOMBIE error: ..." and starts the refusal (RefuseFrame)
bool AssetsPresent( void );	// the last CheckAssets found nothing missing
const char *AssetsError( void );	// the full error text of the last CheckAssets ("" when nothing is missing)
bool RefusePending( void );	// a refusal has begun and the server is not stopped yet
// Frame calls it: a refused Zombie match stops the server. Listen server: when the host is in the game (or after tf_zombie_assets::kHostWait s) the text goes to the menu cvar tf_menu_error and the
// engine's `disconnect` returns the host to the main menu, where menu_amd64.dll shows it in a message box. Dedicated server: the error is printed and `shutdownserver` stops the map (the process keeps running).
void RefuseFrame( void );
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
// ---- P15ci.3: the countdown, the first zombies, the infection (D3.1 - D3.10) ----
// the round mode (CZombieMode) publishes the state of the round each frame: live = a Live round (not frozen, ended or idle), the sub-phase and the whole seconds of countdown left (0 once it ended)
void SetRound( bool live, tf_zombie_rules::ZPhase phase, int countdownLeft );
bool RoundLive( void );
tf_zombie_rules::ZPhase Phase( void );
int CountdownLeft( void );
// D3.2: the sound of the whole second `secondsLeft` of the countdown, to every client (only 10..1 have one); logs "TFZOMBIE countdown n=<n> sound=<path|none>". Returns whether a sound was played.
bool PlayCountdown( int secondsLeft );
// D3.3: an appear sound to every client; "TFZOMBIE appear sound=<path|none>"
void PlayAppear( void );
// D3.7: the win sound of a side, to every client
void PlayWin( bool zombiesWin );
// D3.3: the selection of the first zombies, called by the mode at the end of the countdown with the living candidates (player indices) and the previous round's first zombies; picks, zombifies, logs
// "TFZOMBIE select living=<n> count=<k> picked=<ids>". Returns the number made zombies (0 = nobody: fewer than kMinPlayersToStart candidates). `forced` (test build, tf_dev_zombie_pick) is the player index that must be first, 0 none.
int SelectFirstZombies( const int *candidates, int n, const int *previous, int nPrevious, int *picked, int maxPicked, int forced );
// D3.4: MeleeHit::Handled = the zombie's hand infected the human: the hit does no damage (the caller still plays its sound and blood). `stab` only names the kind in the log.
enum class MeleeHit : unsigned char { NotHandled = 0, Handled };
MeleeHit OnMeleeHit( CBasePlayer *attacker, CBaseEntity *target, bool stab );
// P15cz.8 (D8.8): the predicate of OnMeleeHit without the infection (a bot judging a stab: an infecting hit keeps the slash)
bool WouldInfect( const CBasePlayer *attacker, const CBaseEntity *target );
// D3.5: the infection: the victim becomes a Classic zombie in place (Zombify, "infect"), hears the infected cry, everybody an appear sound; the kill feed shows attacker -> victim with the hand icon
// ("zombie_infect"), the attacker +1 frag, the victim no death; logs "TFZOMBIE infect attacker=<a> victim=<v> armour=<before> kind=<slash|stab>"; the round is decided at once. False when nothing happened.
bool Infect( CBasePlayer *attacker, CBasePlayer *victim, bool stab );
// D3.6a: a human's grenade (explosion or concussion) on a living zombie: logs "TFZOMBIE grenade victim=<v> kind=<frag|flash> dmg=<d>" (called from CBasePlayer::TakeDamage); false for a damage that is not one
bool NoteGrenadeDamage( const CBasePlayer *victim, const CBaseEntity *attacker, tf_damage_kind::Kind k, float damage );
// ---- P15ci.4: the skill (Classic: the sprint, D4.1 - D4.6) ----
// The press (the fire-mode key T, IN_ALT1, an edge: a held key does not repeat) of a living zombie in a Live round starts the skill when it is Ready and his health is above the cost (500 HP, paid at once, never
// below 1), else it does nothing but a "not ready" / "not enough health" cue on his screen. P15ci.6 calls it for the bots. Logs "TFZOMBIE skill player=<n> class=<code> result=<started|not-ready|no-health|no-skill> health=<h>".
// NoSkill for anybody who is no living zombie. A human's IN_ALT1 is never seen here (the fire-mode switch is unchanged).
tf_zombie_class::SkillResult TryUseSkill( CBasePlayer *pl );
// ---- P15cs.2 ----
// Ends the running sprint of every living zombie whose class changes the gravity (the nemesis), restores his normal gravity at once and logs "TFZOMBIE gravity ... why=<why>" (the round end calls it)
void EndNemesisSprints( const char *why );
bool SkillActive( const CBasePlayer *pl );	// a living zombie whose skill is running now (the sprint: 275 u/s)
bool SkillReady( const CBasePlayer *pl );	// a living zombie whose skill could start now as far as the clock goes (health and the round are not asked)
void OnButtons( CBasePlayer *pl );	// PostThink: the IN_ALT1 edge of a living zombie calls TryUseSkill
// ---- P15ci.8: a human's hit shoves a zombie back, a nearly dead zombie blinks, a zombie heals only when unhurt, not attacking and still (D8.1 - D8.15) ----
// D8.1 - D8.4: a living human's bullet, knife or explosion on a living zombie of a Live round shoves him gently (tf_knockback::ZombieShove): true = the push was handled here (the caller skips the P15cd.3 push);
// false = the P15cd.3 push applies (not a zombie, not a human attacker, inside the 0.75 s interval, concussion, ...). Logs "TFZOMBIE shove ..." and starts the 0.25 s stagger (physics key tfzk).
bool Shove( CBasePlayer *victim, entvars_t *inflictor, entvars_t *attacker, tf_damage_kind::Kind k, float damage );
bool Staggered( const CBasePlayer *pl );	// a living zombie inside the 0.15 s after a shove (his run is a fifth)
// D8.11: damage the server accepted (final amount above 0) on a living zombie: the 3 s of healing start again. D8.12: a zombie's slash or stab started: the same
void NoteDamage( CBasePlayer *victim, float damage );
bool OnClimbLedge( CBasePlayer *pl );	// P15cp.3: on the ground with the floor falling away 32 u or more within 16 u of his centre (front, back or a side): the narrow climb ledge
void SinceHurtShove( const CBasePlayer *pl, float &sinceHurt, float &sinceShove );	// P15cp.3: seconds since he was hurt / shoved (1e9 = never), for the climb try rule
void OnStrike( CBasePlayer *pl );
// D8.6: does this viewer see this target blink (AddToFullPack: renderfx kRenderFxTfLowHealth)? A viewer may be null (no side)
bool LowHealthFor( const CBasePlayer *target, const CBasePlayer *viewer );
// ---- P15cr.4: the Survivor round (D4.1 - D4.11) ----
// CZombieMode::OnRoundReset: the kind of the new round, nobody picked; the state goes to every client (force)
void BeginRound( tf_zombie_type::RoundKind k );
tf_zombie_type::RoundKind RoundKind( void );
// a living player of the Human side in a Live Survivor round whose pick happened (every living human after the pick is a survivor: the other candidates became zombies, a late joiner waits)
bool IsSurvivor( const CBasePlayer *pl );
// D4.3: the pick of a Survivor round: tf_survivor_rules::SurvivorCount( n ) survivors (the previous round's skipped while enough others remain) stay humans, every other candidate becomes a
// zombie in place with the class health (no first-zombie bonus); logs "TFZOMBIE survivor-select living=<n> count=<k> survivors=<ids> zombies=<m>". Returns the number of survivors (0: fewer than 2
// candidates). `forced` (test build, tf_dev_survivor_pick) is the player index that must be a survivor, 0 none.
int SelectSurvivors( const int *candidates, int n, const int *previous, int nPrevious, int *picked, int maxPicked, int forced );
// D4.5: the kill-feed icon of a kill by this player: "zombie_infect" (the hand) when he is a living zombie of a Zombie match, else nullptr (the weapon's own name)
const char *KillIconFor( const CBasePlayer *killer );
// ---- P15cs.1: the Nemesis round (D1.5) ----
// a living nemesis (the Nemesis class row, a living zombie of the Zombie side)
bool IsNemesis( const CBasePlayer *pl );
// the pick of a Nemesis round: tf_nemesis_rules::NemesisCount( n ) nemeses (the previous round's skipped while enough others remain) are zombified in place with 10000 HP (class Nemesis, why "nemesis");
// everybody else stays human with his loadout; logs "TFZOMBIE nemesis-select living=<n> count=<k> nemeses=<ids> humans=<n-k>". Returns the number of nemeses (0: fewer than 2 candidates).
// `forced` (test build, tf_dev_nemesis_pick) is the player index that must be a nemesis, 0 none.
int SelectNemeses( const int *candidates, int n, const int *previous, int nPrevious, int *picked, int maxPicked, int forced );
// D4.7: end of Frame: the physics key tfsv ("1" for a living survivor, "0" otherwise, only on a change) and every survivor's gun raised to at least one full load of reserve
void SurvivorFrame( void );
#ifdef TF_DEV_TESTS
int DevLastNemesisPick( int &made );	// P15cs.4: the living count the last Nemesis pick saw and how many nemeses it made (the pick stage checks the rule against these, not the count 0.2 s later)
float DevSkillTimeLeft( const CBasePlayer *pl );	// test build: seconds left of the Active or Cooldown state (0 Ready), for tf_test_zombie skill
#endif
#ifdef TF_DEV_TESTS
// test build: the healing events of a zombie since he was zombified (count, and the time of the first one, -1 none), for tf_test_zombie heal
int DevHealCount( const CBasePlayer *pl );
float DevFirstHealAt( const CBasePlayer *pl );
void DevClocks( const CBasePlayer *pl, float &lastHurt, float &lastAttack, float &lastShove );	// P15ci.8: the three clocks (-1 never), for tf_test_zombie regen
void DevFakeTakeoff( CBasePlayer *pl, float riseU, float agoS );	// P15cp.3: his last take-off was agoS seconds ago and his feet are riseU above it (tf_test_zombie knock climb)
void DevResetHeal( CBasePlayer *pl );	// the clock and the counters start again (the next Frame counts the still stretch from now)
#endif
}

#ifdef TF_DEV_TESTS
void TF_Nemesis_TestFrame( void );	// server/tf_nemesis_test.cpp: the per-frame state of tf_test_nemesis gravity (P15cs.2)
void TF_Zombie_TestFrame( void );	// server/tf_zombie_test.cpp: the per-frame trace of tf_test_zombie knocktrace (called by tf_zombie_server::Frame)
void TF_Survivor_RegisterTest( void );	// server/tf_survivor_test.cpp: tf_test_survivor
void TF_Nemesis_RegisterTest( void );	// server/tf_nemesis_test.cpp: tf_test_nemesis (P15cs.1)
void TF_Zombie_RegisterTest( void );	// server/tf_zombie_test.cpp: tf_test_zombie
class CBasePlayer;
bool TF_Zombie_ChaseDrive( CBasePlayer *pl, float &yaw, float &forward, float &side );	// server/tf_zombie_test.cpp: tf_test_zombie chase drives the zombie bot straight at the human (CTfBot::Send)
#endif
