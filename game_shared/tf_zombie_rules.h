/*
tf_zombie_rules.h - Tactical Force P15ci.1: the pure rules of the Zombie game play
Compiled into the client DLL (the self-test) and the server DLL. No engine calls. See TACTICAL_FORCE.md "Zombie game play (P15ci)".

A Zombie match has two sides, Human and Zombie, carried on the two player team numbers: Zombie = team 1 (the Rebel slot), Human = team 2 (the Special Force slot). Every team-aware
system (relationship, damage, radar, name tags, scoreboard, spectating, bots) keeps working unchanged. The look a human chose (Rebel or Special Force: his model and spawn points)
is kept apart (CBasePlayer::m_tfLookTeam).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "tf_round_rules.h"
#include "tf_loadout_choice.h"
#include "tf_zombie_class.h"
#include "tf_zombie_type.h"
#include "tf_damage_kind.h"

namespace tf_zombie_rules
{
constexpr int kZombieTeam = 1, kHumanTeam = 2;	// tf_teams::Team numbers

// Z2: de_, cs_, as_ and zm_ maps, the map-name prefix with letter case ignored; nullptr and "" false (the one rule is tf_game_mode::MapAllowsZombie)
bool MapAllowsZombie( const char *map );

// P15cw.4 (human 2027-01-01: "instead of stripping user weapon when he is infected, drop the weapons like default game play"; replaces Z15): why a living human becomes a zombie.
// A Classic round's conversions (the first zombies at the end of the countdown, an infection by a zombie's hit) drop his primary and secondary like a death; the Survivor and
// Nemesis rounds' conversions and the test build's keep the removal.
enum class ZombifyCause : unsigned char { First = 0, Infect, SurvivorRound, Nemesis, Test };
bool DropsWeaponsOnZombify( tf_zombie_type::RoundKind kind, ZombifyCause cause );	// Classic + First / Infect -> true; everything else false
ZombifyCause CauseFromWhy( const char *why );	// "first", "infect", "survivor-round", "nemesis"; anything else (nullptr too) Test

const char *SideName( int team );	// 1 "Zombie", 2 "Human", anything else ""

// the players of the match by side; `selected` = the first zombies were picked (false in P15ci.1: nobody is a zombie yet, so only the clock decides)
struct ZombieCounts { int humans, humansAlive, zombies, zombiesAlive; bool selected; };
// D1.9: no player on the Human side and nobody selected -> none; selected and no human alive -> Zombie / HumansInfected; selected and no zombie alive -> Human / ZombiesEliminated;
// the clock expired with a human alive -> Human / TimeUp (a Human win, unlike the team-round draw); the clock expired with nobody picked and no human alive -> Draw / TimeUp (a round never hangs); else none. Winner::Rebel is the Zombie side, Winner::SpecialForce the Human side.
tf_round_rules::Decision DecideZombie( const ZombieCounts &c, bool clockExpired );

// Z25: no shield in a Zombie match. Clears a shield in the Primary slot (slot and count); every other slot is kept. Returns the number of slots cleared (0 or 1).
int FilterHumanLoadout( tf_loadout_choice::Loadout &l );

// ---- P15ci.2 ----
// Z13 / D2.2 (P15cs.1: 15 bits): the wire carries a player's health in 15 signed bits (game_dir/delta.lst `health`, max 8191): every zombie health is clamped to 1 .. kMaxWireHealth (NaN counts as 1).
constexpr int kMaxWireHealth = 16383;	// P15cs.1: 15 signed bits (a nemesis has 10000 HP); was 14 bits, 8191
int ClampHealth( int h );
// the stock `Health` HUD message keeps its one byte: min( health, 255 ), never negative
int StockHealthByte( int h );

// Z23: the healing clock of one zombie. quietSince = when his still-and-unhurt stretch began (-1 none), lastTick = the last heal (-1 none)
struct HealClock { float quietSince = -1.0f; float lastTick = -1.0f; };
// the HP to add at `now`: 0 unless he has been still (the P15cf.7 still rule, `still`) and unhurt (`lastHurt` = the time of his last damage, -1 never) for row.delay seconds; then row.amount at the first
// tick and again every row.period seconds, never above maxHealth (his start health) and never when he is dead (health < 1) or already at maxHealth. A NaN time gives 0 and leaves the clock alone.
int HealStep( HealClock &c, float now, float lastHurt, bool still, int health, int maxHealth, const tf_zombie_class::HealRow &row );
// P15cr.1 (human 2026-12-29): a zombie heals only up to half of his start health. HealStep never lifts him above HealCap( maxHealth ) (so "never above maxHealth" now reads "never above the cap"),
// adds only what is left to the cap and nothing at or above it; a zombie above the cap keeps his health (never lowered).
constexpr int kHealCapPercent = 50;
int HealCap( int startHealth );	// startHealth * kHealCapPercent / 100 (integer); 0 for startHealth <= 0
int HealCap( int startHealth, int percent );	// P15cs.1: startHealth * percent / 100 (integer), percent clamped to 100; 0 for startHealth <= 0 or percent <= 0 (a Nemesis: 10000, 75 -> 7500)
// P15ci.8 (human 2026-12-25): a zombie heals only while he is still (`still`), has not attacked (lastAttack = the time of his last slash or stab, -1 never) and has not been hurt (lastHurt) for row.delay seconds:
// the quiet stretch starts at the latest of becoming still, lastHurt and lastAttack. Same rules as the overload above otherwise (lastAttack -1 is exactly that overload).
struct HealInputs { bool still; float lastHurt; float lastAttack; };
int HealStep( HealClock &c, float now, const HealInputs &in, int health, int maxHealth, const tf_zombie_class::HealRow &row );
// the low-health blink: a living zombie below kLowHealthPercent % of his start health (maxHealth = pev->max_health)
constexpr int kLowHealthPercent = 20;
bool IsLowHealth( int health, int maxHealth );	// health >= 1, maxHealth > 0 and health * 100 < maxHealth * kLowHealthPercent (strictly below)
// may this viewer see the target blink? Only in a Zombie match, for a living zombie below 20 %, never the zombie himself and never a viewer on the Zombie side (a Human or a viewer with no side sees it)
bool LowHealthBlinkShown( bool matchOn, bool targetLivingZombie, int health, int maxHealth, int viewerTeam, bool viewerIsTarget );
// the blink strength 0..1 at client time t: period 0.5 s (2 Hz); 0 -> 1 in 0.05 s, 1 for 0.15 s, 1 -> 0 in 0.05 s, 0 for 0.25 s; NaN gives 0; negative times are periodic
constexpr float kBlinkPeriod = 0.5f, kBlinkEdge = 0.05f, kBlinkOn = 0.25f;
float BlinkStrength( float t );
// the tint of the blink (the renderer's uniform; tuned on screenshots): the body pixel becomes mix( pixel, kRed * ( floor + luma * gain ), maxMix * strength )
struct BodyTint { float r, g, b, gain, floor, maxMix; };
BodyTint LowHealthTint( void );
// the same formula as the shader, for the self-test: one colour channel set after the blink at strength s
void ApplyBodyTint( const BodyTint &t, float s, float &r, float &g, float &b );

// the sv_maxspeed a Zombie match needs: the fastest class speed (the skill's 275) when matchOn and current is below it (NaN counts as too low), else 0 (leave it)
float MaxSpeedCvarRaise( bool matchOn, float current );

// ---- P15ci.3: the countdown, the first zombies, the infection ----
// D3.1: the sub-phase of a Live Zombie round. Countdown (the first kCountdownSeconds of the round clock), Waiting (the countdown ended with fewer than kMinPlayersToStart living players), Live (the first zombies are picked).
enum class ZPhase : unsigned char { Countdown = 0, Waiting, Live };
constexpr int kCountdownSeconds = 20, kCountdownSoundFrom = 10, kMinPlayersToStart = 2;
constexpr int kMaxFirstZombies = 4;
// Z16 / Z34: the sounds of the round (paths under sound/, the files are imported dev assets): the infected cry (heard by the victim), the appear sound (everybody), the win sound of a side
constexpr int kInfectedSoundCount = 4, kAppearSoundCount = 5;
const char *InfectedSound( int i );	// 0..3, nullptr out of range
const char *AppearSound( int i );	// 0..4, nullptr out of range
const char *WinSound( bool zombiesWin );	// "zombie/win_zombie.wav" / "zombie/win_human.wav"
// the TFZombie phase byte: 0 no live round, 1 countdown, 2 waiting for players, 3 selected
int WirePhase( bool roundLive, ZPhase p );
// Z10: the countdown sound of the whole second `secondsLeft` (a path under sound/): 10..1 -> "zombie/countdown/<n>.wav", else nullptr
const char *CountdownSoundFor( int secondsLeft );
// the centre text of the HUD: wire phase 1 with left >= 1 -> "Zombies appear in <left>", wire phase 2 -> "Waiting for players", else "" (returns the length; buf is always terminated)
int CentreText( int wirePhase, int left, char *buf, int bufSize );
// Z12: the number of first zombies for `living` players: 0 below kMinPlayersToStart, 1 up to 8, 2 for 9-15, 3 for 16-29, 4 from 30
int FirstZombieCount( int living );
// Z12: picks `count` (at most kMaxFirstZombies, at most n) of the n candidates (player indices) without repeats; a candidate named in previous[] (the last round's first zombies) is skipped while enough others remain.
// rolls[k] in [0, 1) picks the k-th one from what is left (out of range clamps). Writes the picks to out and returns how many.
int PickFirstZombies( const int *candidates, int n, int count, const int *previous, int nPrevious, const float *rolls, int *out );
// Z13: min( classHealth + bonusPerPlayer x ( livingPlayers - 1 - pickedSoFar ), healthMax ), never below classHealth
int FirstZombieHealth( int classHealth, int bonusPerPlayer, int healthMax, int livingPlayers, int pickedSoFar );
// Z14 (human 2026-12-24): every hit of a zombie's hand on a living human infects, whatever the armour, the helmet or the hit group; true only when all three hold
bool InfectsOnHit( bool phaseLive, bool attackerZombie, bool targetLivingHuman );
// Z17 (human 2026-12-24): may this damage of a human hurt a zombie? bullet, melee, explosion (the frag grenade) and concussion (the flashbang) hurt; any other known kind keeps the Half-Life default (also true); a value outside the enum false
bool HumanDamageHurtsZombie( tf_damage_kind::Kind k );
// D3.6: may this attacker's damage hurt this victim? sides are the player team numbers. Self damage: yes; the same side: never (whatever mp_friendlyfire); a human on a zombie: yes (Z17);
// a zombie on a human: no here (an infection is not damage: OnMeleeHit handles the hand); a player with no side: yes (the Half-Life default)
bool SidesMayHurt( int attackerTeam, int victimTeam, bool self );
}
