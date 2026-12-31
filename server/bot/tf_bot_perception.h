/*
tf_bot_perception.h - Tactical Force P15o phase B: the only code that looks at other entities for a bot (design 5, the knowledge contract)
Every source is the one a human in the bot's seat has: his own view (cone + clear trace), the radar (a teammate spots an enemy), sounds in hearing
range (CSoundEnt), the damage direction (the Damage message), items he can see. It never loops over players to find an unseen enemy: a candidate
only gets into the memory through the cone and trace gate (or, for Radar, TFRadar_IsSpottedBy of a living teammate).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "extdll.h"
#include "util.h"

class CBasePlayer;
class CBaseEntity;
class CTfBot;
#include "bot/tf_bot.h"
typedef CTfBot::ShieldView CTfBotShieldView;

namespace tf_bot_perception
{
void RegisterCvars( void );							// tf_bot_fov, tf_bot_trace_budget, tf_bot_pickup_weapons
void UpdateTimed( CTfBot &bot, float now );			// Update, and with tf_dev_bot_perception_time 1 (test build) its time is added to the frame's total
void Update( CTfBot &bot, float now );				// the 10 Hz tick of one bot: Seen, Radar, Heard, items
// P15y: the one friend/foe gate for a player target: another living player the game rules do not call a teammate (every other player in classic, free-for-all and for a bot with no team)
bool IsHostile( CBasePlayer *bot, CBaseEntity *e );
enum class SightResult : unsigned char { NotSeen = 0, Seen, Unknown };	// P15ct.1: Unknown = the shared trace budget refused a trace (never a failed sight)
SightResult SeeCheck( CBasePlayer *viewer, CBaseEntity *target, bool priority );	// priority: the bot's current target (its trace is always granted)
void StartFrame( void );							// P15ct.1: once per server frame: the trace budget window, the TFBOT trace-budget line
bool Sees( CBasePlayer *viewer, CBaseEntity *target );	// view cone (tf_bot_fov) + a clear trace to the head, chest or feet
bool HostageInMeleeLine( CBasePlayer *bot, const Vector &aimDir, float reachU );	// P15cu.6b: a hostage this bot must not hurt (the knife, H58 / H63) within reachU of its eye along aimDir: the swing is held
bool HostageInLine( CBasePlayer *shooter, const Vector &aimDir, float dist, float timeOnTarget = 2.0f );	// timeOnTarget: the seconds on the target the shot's aim cone is read at (P15cv.6: a ghost check shot has 0.3)	// P15cm.6: a hostage body in the line of fire (a hostage round only); FriendInLine includes it, so every shot of every bot is held
int HostageHoldFor( CBasePlayer *shooter, float now );
// P15ct.4 (R5): the aim cone (half angle, degrees) a bot's shot has at that distance after timeOnTarget seconds on the target (its difficulty and weapon); a shooter that is no bot: 1.15
float AimConeFor( CBasePlayer *shooter, float dist, float timeOnTarget, bool targetCrouched );
// the first of n aim points (the bot's preferred order) whose shot clears every protected hostage: its index; -1 every point blocked (the hostage is latched for HostageHoldFor); -2 no hostage rule applies here
int HostageClearAimPoint( CBasePlayer *shooter, const Vector *points, int n, float coneDeg );
bool TeammateInLine( CBasePlayer *shooter, const Vector &aimDir, float dist );	// the teammate part of FriendInLine (a hostage is not counted)
#ifdef TF_DEV_TESTS
int HostageRebelPasses( void );	// P15cm.6b: shots a Rebel bot took with a hostage in the line (test build)
#endif
#ifdef TF_DEV_TESTS
int HostageHolds( void );							// P15cm.6: how many shots the line-of-fire rule held (the self-test stages)
#endif			// the hostage (entity index) the last held shot of this shooter was held for (0 none): the log line
bool FriendInLine( CBasePlayer *shooter, const Vector &aimDir, float dist, float timeOnTarget = 2.0f );	// a teammate within the 16 u capsule along the aim
// phase D: the weapons lying within radius (straight line) that fit HUD slot `slot` and are not of class skipClass: boxes (dropped weapons with rounds) and armouries, nearest first
struct WeaponSpot { int ent; Vector pos; char classname[32]; };
int FindWeaponsInReach( CBasePlayer *pl, int slot, const char *skipClass, float radius, WeaponSpot *out, int max );
// 6.9.2 / Q-B14: a shot from `from` to `to` passes when the line meets nothing but breakables with health left (or the target entity itself)
bool ShotPasses( CBasePlayer *shooter, const Vector &from, const Vector &to, int targetEnt );
// P15ba.8 (D3): the damageable, visible body parts of a Seen enemy that carries a shield (tf_shield_server::BodySamples traced from the bot's eye, a part counts when the path to it
// misses the shield box). false when he has no box (or, with ignoreBox, no pose). ignoreBox: the control for the self-test (the boxes are ignored, every visible part counts).
// takeBudget: the shared per-second trace budget applies.
bool ComputeShieldView( CBasePlayer *bot, CBasePlayer *holder, CTfBotShieldView &out, float now, bool ignoreBox, bool takeBudget );
float Fov( void );
bool PickupEnabled( void );
bool HostageRebelPickup( CBasePlayer *pl );	// P15cq.1 (D1.8): a Rebel of a hostage round, not a Ghost Rebel: his bot goes for a stronger weapon in reach, whatever tf_bot_pickup_weapons says
int TracesUsedThisSecond( void );
}
