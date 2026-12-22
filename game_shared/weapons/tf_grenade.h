/*
tf_grenade.h - Tactical Force P15ac: player grenades, the pure rules (no engine calls)
One row per grenade type (Def), the throw / bounce / blast physics in real units (1 u = 1 inch), the carry / give / pick-up rules and the throw state machine.
Compiled into both DLLs: the server weapon, the predicting client weapon and the self-tests call the same functions.
A new grenade type adds a header (<W>_GRENADE_SLOT, <W>_MAX_CARRY (at most 5: P15bv.4, human 2026-12-16; a human spawns with the count of his loadout, a bot carries at most tf_bot::kBotGrenadeCarry 2), <W>_FUSE_TIME, <W>_BLAST_RADIUS_M, <W>_MAX_DAMAGE, <W>_THROW_RANGE_M, <W>_RUN_THROW_RANGE_M,
<W>_PIN_SEAT_FRAME) and one row in tf_grenade.cpp.
P15af: the throw reaches at most Def::throwRange on the floor (Def::runThrowRange at a full forward run); a switch with the pin pulled puts the pin back (PinReturning).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_damage_kind.h"

namespace tf_grenade
{
struct V3 { float x, y, z; };	// plain floats: the pure module needs no engine Vector

constexpr float kInchesPerMeter = 39.37f;
constexpr float kRealGravity = 9.80665f * kInchesPerMeter;		// 386.09 u/s^2
constexpr float kMaxReleaseHeight = 128.0f;				// u: the release height above the feet the throw cap is solved for is clamped to 0..this
constexpr int kGrenadeSlots = 3, kMaxPerSlot = 5, kHudSlot = 3;		// grenade slots 1..3 under HUD key 4 (iSlot 3)
constexpr float kThrowLoftDeg = 10.0f, kMaxPitchDeg = 80.0f, kSpawnForward = 16.0f;
constexpr float kWallRestitution = 0.45f, kFloorRestitution = 0.30f, kWallTangentKeep = 0.70f, kFloorTangentKeep = 0.80f;
constexpr float kFloorNormalZ = 0.7f;
constexpr float kSpinDegPerSec = 720.0f, kWobbleDeg = 90.0f, kSpinKeepOnBounce = 0.5f, kRollRadius = 1.3f, kMaxRollDegPerSec = 1080.0f;
constexpr float kBounceSoundMinSpeed = 40.0f, kBounceSoundGap = 0.1f;

enum class BlastKind : unsigned char { Frag = 0, Flash, Count };	// P15ag: what the explosion does (a handler per kind in server/tf_player_grenade.cpp)
const char *BlastKindName( BlastKind k );	// "frag" / "flash"
tf_damage_kind::Kind DamageKindFor( BlastKind k );	// P15cd.2: Frag -> Explosion, Flash -> Concussion (the blast kind decides, so a new grenade type cannot get it wrong); Count -> Other

struct Def
{
	int weaponId;
	const char *code;		// "m-61"
	const char *ammoName;		// "m61"
	int grenadeSlot;		// 1..3
	int maxCarry;			// 1..kMaxPerSlot
	float fuseSeconds;		// from the release
	float blastRadius;		// u
	float maxDamage;		// at the centre, linear to 0 at blastRadius
	float throwPower;		// (0, 1]: 1.0 = Fire only, one throw
	float shakeRadius;		// u: the screen shake reaches this far (walls do not block it); 0 = no shake
	float shakeAmplitude;		// at the centre, linear to 0 at shakeRadius (the ScreenShake message holds at most kMaxShakeAmplitude)
	float shakeFrequency;		// Hz
	float shakeDuration;		// s
	float throwRange;		// u: the farthest a throw lands on the floor the thrower stands on, from the release point (P15af; M61 12 m)
	float runThrowRange;		// u: the same at a full forward run (M61 15 m); throwRange <= runThrowRange
	BlastKind blastKind;		// P15ag: Frag (damage, fireball, scorch, shake) or Flash (white flash, afterimage, tinnitus)
	const char *explodeSound;	// P15ag: played at the blast
	float explodeVolume;
	float explodeAttn;
	const char *bounceSound;	// P15ag: played when the grenade bounces
	float effectTime;		// P15ag: s, the longest effect on a player (strength 1); Flash > 0, Frag == 0
};
int Count();
const Def &At( int i );
const Def *DefFor( int weaponId );	// nullptr = not a grenade (the dev rows exist only in the test build)
constexpr float kMaxShakeAmplitude = 16.0f;	// 4.12 fixed in 16 bits
bool IsValid( const Def &d );		// (P15ag: a Flash row needs effectTime > 0, a Frag row 0, and both need sounds) slot 1..3, maxCarry 1..2, fuse > 0, radius > 0, damage > 0, throwPower in (0, 1], shake fields >= 0 (amplitude <= kMaxShakeAmplitude), 0 < throwRange <= runThrowRange
int HudPosition( const Def &d, int orderInSlot );	// ( grenadeSlot - 1 ) * 4 + orderInSlot

// throw physics
float LaunchPitch( float viewPitch );		// view pitch (engine: negative = up) with the loft added upward, clamped to +-kMaxPitchDeg
float LandingSpeedFor( float range, float releaseHeight, float g );	// the slowest speed whose best-angle landing from the release height is `range`: sqrt( g ( sqrt( h^2 + R^2 ) - h )); h clamped to 0..kMaxReleaseHeight (NaN -> 0)
float LandingRange( float speed, float elevationDeg, float releaseHeight, float g );	// distance to the floor releaseHeight below the release (a negative height counts as 0)
float RunFraction( const V3 &playerVel, const V3 &dir, float runSpeed );	// clamp( dot( vel_xy, unit dir_xy ) / runSpeed, 0, 1 ); a vertical dir or runSpeed <= 0 -> 0
float RangeFor( const Def &d, float runFraction );	// throwRange + ( runThrowRange - throwRange ) * f
struct ThrowIn { V3 dir; float power; V3 playerVel; float runSpeed; float releaseHeight; };	// dir: unit launch direction; runSpeed: the player's top run speed with the grenade in hand
struct ThrowOut { V3 velocity; float runFraction; float range; float speedCap; };
ThrowOut ThrowVelocity( const Def &d, const ThrowIn &in );	// |velocity| <= speedCap, so the landing is never beyond range (<= runThrowRange)
float FlatRange( float speed, float elevationDeg, float g );	// v^2 sin( 2a ) / g
float GravityScale( float svGravity );		// kRealGravity / svGravity; svGravity <= 0 -> 1
V3 BounceVelocity( const V3 &vIn, const V3 &normal );	// tangential * keep, normal reflected * e (floor when normal.z > kFloorNormalZ)
V3 PreClipVelocity( const V3 &vIn, const V3 &normal );	// what the touch sets: tangential * keep + the normal part untouched (the engine clip then reflects it times e)
float BounceFriction( const V3 &normal );	// pev->friction the touch sets so the engine clip reflects the normal part times e
float RollAvelocity( float groundSpeed );	// deg/s, capped
float ShakeAmplitudeAt( float distance, const Def &d );	// linear from shakeAmplitude at the centre to 0 at shakeRadius; 0 beyond or when the type has no shake; negative / NaN distance = the centre
unsigned short ShakeFixed( float value, float scale );	// the ScreenShake wire encoding: value * scale clamped to 0..65535 (NaN and negative -> 0); amplitude and duration use 1 << 12, frequency 1 << 8
float BlastDamageAt( float distance, const Def &d );	// linear, 0 at or beyond blastRadius; negative / NaN distance = the centre

// carry / give / pick-up
enum class PickupKind { Take, AmmoOnly, Refuse };
struct Pickup { PickupKind kind; int count; };
Pickup DecidePickup( bool sameTypeHeld, int heldCount, int maxCarry, bool otherTypeInGrenadeSlot, int offered );
enum class GiveKind { GiveNew, AddOne, IgnoreFull, DropOtherThenGive };
GiveKind DecideGive( bool sameTypeHeld, int heldCount, int maxCarry, bool otherTypeInGrenadeSlot );
const char *PickupKindName( PickupKind k );
const char *GiveKindName( GiveKind k );

// state machine: Fire (IN_ATTACK) is the only input; IN_ATTACK2 is reserved for the future cooking
enum class State : unsigned char { Idle = 0, PinPulling, Armed, Throwing, Drawing, Cooking /* reserved, never entered now */, PinReturning /* P15af: holster_pulledpin is playing */ };
enum class Action : unsigned char { None = 0, StartPullPin, Release, StartDraw, StartHolster, SwitchNow, Retire };
struct StepIn { State state; float phaseLeft; bool attack; bool prevAttack; int count; bool switchDeferred; };
struct StepOut { State state; Action action; };
StepOut Step( const StepIn &in );
float BusyLeft( State s, float phaseLeft );	// Idle, Armed, PinReturning -> 0 (a switch holsters at once); PinPulling, Throwing, Drawing -> the phase time left
bool PinOut( State s, float phaseLeft );	// Armed; PinReturning until the pin seats (phaseLeft > 0)
const char *StateName( State s );
const char *ActionName( Action a );
int PackNet( State s );
State NetState( int raw );			// Idle..Drawing and PinReturning; an invalid value (the reserved Cooking too) -> Idle
}
