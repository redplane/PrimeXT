/*
tf_bot_shield.h - Tactical Force P15ba.8: bots and the ballistic shield (pure, engine-free, compiled into both DLLs)
Which body part of a shield holder a bot aims at, which of its weapons hurt him through the shield (from the bullet table the damage code uses), what it does
against him (aim at an open part, shoot through, throw a grenade, close in, fall back or, against the VIP, press on), when a bot carrying a shield raises it and when
it lowers it, and where it flanks. The traces, the posed boxes and the tasks are the server's (server/bot/tf_bot_shield_run.cpp).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_bot_types.h"

namespace tf_bot
{
constexpr float kShieldThreatRange = 2500.0f;	// the nearest remembered enemy within this is the threat a raised shield faces
constexpr float kShieldPostureHold = 2.0f;	// s between two switches (draw + holster take about 1.8 s)
constexpr float kShieldLowerNowDist = 400.0f;	// an enemy Seen this near breaks the hold when the shield must come down
constexpr float kLandBehind = 60.0f;		// u: where the M61 lands from the holder's feet, on the side away from his shield box (the design said 40: the grenade lands short of its aim and rolls on, at 40 the blast went off beside him and the shield cut 80; 60 is the compromise the dust2 runs settled on)
constexpr float kFlankRadius = 600.0f;		// u: the flank node is within this of the holder
constexpr float kFallBackForget = 6.0f;		// s without a sighting: the fallback ends
constexpr float kFallBackMax = 15.0f;		// s: the longest fallback
constexpr int kFallBackStartTicks = 2;		// consecutive brain ticks with nothing better before a fallback starts

enum class BodyPart : unsigned char { Head = 0, Chest, Stomach, LeftArm, RightArm, LeftLeg, RightLeg, Count };
bool PartOfHitgroup( int hitgroup, BodyPart &out );	// 1..7 -> the part; 0, 8 (the CS shield group) and every other value -> false
const char *PartName( BodyPart p );			// "head" "chest" "stomach" "left-arm" "right-arm" "left-leg" "right-leg"; "-" out of range
int PickExposedPart( unsigned mask, bool headRoll );	// D6: bit i = BodyPart i is exposed; the head when exposed and headRoll, else chest, stomach, arms, legs, head; -1 when the mask is empty
int ThroughShieldDamage( int weaponId, float dist, int reduction );	// D4: the damage of one bullet or pellet after the shield's reduction; 0 for no bullet row, a NaN distance, a distance beyond the bullet's range

enum class ShieldCarry : unsigned char { None = 0, InHand, OnBack };	// mirrors tf_shield::Carry (static_assert in the server)
enum class ShieldTactic : unsigned char { None = 0, AimExposed, ShootThrough, ThrowFrag, ThrowFlash, CloseIn, FallBack, Press, Count };
const char *TacticName( ShieldTactic t );	// "none" "aim-exposed" "shoot-through" "throw-frag" "throw-flash" "close-in" "fallback" "press"; "?" out of range
struct ShieldFightIn
{
	ShieldCarry carry;
	bool holderIsVip;		// D11: the holder is the VIP of a VIP round: Press instead of FallBack, CloseIn whatever his carry
	unsigned exposedMask;
	bool meleeOpen, meleeInHand, headRoll;
	float dist;
	int throughWeaponId;		// the carried gun with ammo and the highest ThroughShieldDamage > 0 at dist; 0 = none
	bool fragReady, fragTooClose;	// the P15ba.10 frag rule for the D7 landing; tooClose = only the bot's own distance fails
	bool flashReady;		// the P15ba.10 flash landing found, cooldowns over
	bool grenadeTooFar;		// a carried grenade fails only on reach
	bool flankWindow;		// our flash blinded him and the window runs
	int ticksNothing;		// consecutive earlier ticks with nothing better (kept by the caller)
	bool gunTargetElsewhere = false;	// P15bb.1 D3: another Seen enemy is a gun target: no throw and no flank window (rules 3 and 4), and CloseIn never (grenadeTooFar counts as false)
};
struct ShieldFightOut { ShieldTactic tactic; int part; int switchToWeaponId; bool flank; bool nothing; };	// nothing: no rule 1 to 5 and no Press: the caller counts it
// D5 / D11, first match wins: 1 AimExposed, 2 ShootThrough, 3 ThrowFrag, 4 ThrowFlash (a running flank window first), 5 CloseIn, then Press (the VIP) or FallBack (after kFallBackStartTicks ticks of nothing)
ShieldFightOut DecideVsShield( const ShieldFightIn &in );

enum class Posture : unsigned char { Keep = 0, Raise, Lower };
struct PostureIn { bool carriesShield, shieldActive; TaskId task; bool gunUsable; float sinceSwitch; float seenEnemyDist; bool inReload; };	// seenEnemyDist < 0: no enemy Seen
Posture DecideShieldPosture( const PostureIn &in );	// D1

struct FlankCand { float dist; float offFacingDeg; bool ladderOnPath; bool reachable; };
// the flank node: reachable, no ladder, within kFlankRadius, nearest to 90 degrees off his facing (allowBehind: any angle past 90 counts as 90, so behind him is as good as his side; ties: the nearer); -1 none
int PickFlankNode( const FlankCand *c, int n, bool allowBehind = false );
Vec3 GrenadeLandingPoint( const Vec3 &holderFeet, const Vec3 &holderOrigin, const Vec3 &boxCentre );	// D7
}
