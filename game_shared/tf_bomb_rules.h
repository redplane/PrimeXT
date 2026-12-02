/*
tf_bomb_rules.h - Tactical Force P15e: the pure rules of the bomb (plant, timer, beeps, defuse, blast, who may know where it is)
No engine calls: compiled into both DLLs and the server so the client self-test (tf_bomb_selftest) can check every branch.
Values: [RGD] ReGameDLL_CS 1f16a7f2 (wpn_c4.cpp, ggrenade.cpp, basemonster.cpp, multiplay_gamerules.cpp); [human] 2026-12-03 where noted
(no defuse kit: defusing always takes the no-kit time; bomb defuse is multiplayer only).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_bomb_rules
{
constexpr float kArmingTime = 3.0f, kDropAnimLead = 0.75f, kZoneRadius = 256.0f;
constexpr float kDefuseTime = 10.0f, kDefuseGrace = 0.5f;	// no kit (human 2026-12-03)
constexpr float kBeepEvery = 1.4f, kFirstBeep = 0.5f, kBlinkEvery = 2.0f, kRadiusPerDamage = 3.5f, kWaveShrink = 0.9f;
constexpr int kDefaultTimer = 45, kMinTimer = 10, kMaxTimer = 90, kDefaultBombRadius = 500, kMaxBombRadius = 2048, kFrags = 3;
constexpr int kWaveCount = 5;

enum class PlantAction { None, RefuseZone, RefuseGround, RefuseTeam, Start, DropAnim, Plant, CancelLeftZone, CancelAirborne, CancelReleased };
struct PlantState { bool arming = false; bool dropAnimDone = false; float armedAt = 0.0f; };
// one step of the arming ([RGD] wpn_c4.cpp:106-320). Not arming: the start rules in the order team, zone, ground; arming: cancel rules, then plant, then the drop animation.
PlantAction PlantDecide( PlantState &s, bool inZone, bool onGround, bool fireHeld, bool isRebel, float now );
const char *PlantActionName( PlantAction a );

int ClampTimer( float cvarValue );	// 10..90; NaN, negative or zero -> 45 (the default)
int ClampBombRadius( int key );		// 0 / negative -> 500; above 2048 -> 2048

struct BeepWave { int wave; const char *sound; float attenuation; };	// wave 1..5
BeepWave BeepWaveAt( float elapsed, int timer );	// the wave in force `elapsed` seconds after the plant (the interval starts at timer / 4, integer division, x 0.9 per wave)
float WaveStart( int wave, int timer );		// when wave 1..5 starts (wave 1 = 0)
float FirstBeepAt( void );			// kFirstBeep
float DefuseDuration( void );			// kDefuseTime (no kit)

// defusing ([RGD] ggrenade.cpp:1023-1263)
enum class DefuseAction { None, Start, Extend, IgnoreOther, RefuseTeam, RefuseGround, RefuseNotArmed,
	CancelReleased, CancelAirborne, CancelDied, CancelTime, Success };
struct DefuseState { bool active = false; int defuser = 0; float startedAt = 0.0f; float lastUse = 0.0f; };
// a Use by `user` (an entity index): only Special Force, only on the ground, one defuser at a time; `armed` false = the bomb is already defused / exploded
DefuseAction DefuseOnUse( DefuseState &s, int user, bool isSpecialForce, bool onGround, bool armed, float now );
// the periodic check: died, airborne, Use released for more than kDefuseGrace, then the finish: the defuse that completes first wins over the blow time
DefuseAction DefuseTick( DefuseState &s, bool defuserAlive, bool defuserOnGround, float now, float blowAt );
const char *DefuseActionName( DefuseAction a );

// 3.9: who may know where the bomb is. team 1 Rebel: always; 2 Special Force: only while a living Special Force player sees it or defuses it; anything else: never
bool KnowsBomb( int team, bool anySpecialForceSees, bool specialForceDefusing );

// P15i: the bomb on the radar. The TFRadar entry flags (server/tf_radar.h has the same values) and the 2-bit kind in the flags byte
enum class BombKind : unsigned char { None = 0, Carried = 1, Dropped = 2, Planted = 3 };
constexpr int kRadarFlagTeammate = 1 << 0, kRadarFlagSpotted = 1 << 1, kRadarFlagBomb = 1 << 3, kRadarBombKindShift = 4;
// the flags to OR into (or write as) this client's radar entry for the bomb; 0 = the client must not get the bomb at all (3.1 of the P15i design).
// Rebel: always; carried -> TEAMMATE | BOMB | kind (the carrier's own entry for a carrier), dropped / planted -> BOMB | kind. knowsBomb is ignored.
// Special Force: carried -> SPOTTED | BOMB | kind only while the carrier is spotted (never for the client itself); dropped / planted -> BOMB | kind only when knowsBomb.
// Dead, Unassigned (team not 1 or 2) or kind None: 0.
int RadarBombFlags( int clientTeam, bool clientAlive, bool knowsBomb, BombKind kind, bool clientIsCarrier, bool carrierSpotted );
BombKind RadarBombKindOf( int flags );	// None unless the BOMB bit is set and the kind is 1..3 (unknown higher bits are ignored)

float BlastDamageAt( float distance, float damage );	// linear, 0 at damage * kRadiusPerDamage; negative or NaN distance -> full damage, bad damage -> 0
bool InInfoTargetZone( float distance );		// distance <= kZoneRadius (3D)
}
