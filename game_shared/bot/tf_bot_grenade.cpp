/*
tf_bot_grenade.cpp - Tactical Force P15ba.10: bots carry and throw explosive grenades and flashbangs (see tf_bot_grenade.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_grenade.h"
#include "weapons/tf_grenade.h"
#include <math.h>

namespace tf_bot
{
namespace
{
constexpr float kDeg2Rad = 3.14159265358979f / 180.0f;
constexpr float kStepSeconds = 0.05f;
constexpr int kMaxArcPoints = 41;		// 2 s
constexpr int kMaxLongArcPoints = 61;	// 3 s (P15ba.11: a lob stays up about 2.5 s)

// the speed the real throw leaves the hand with (standing still): the cap of the landing range from the release height
float SpeedAt( const tf_grenade::Def &d, float releaseHeight )
{
	tf_grenade::ThrowIn in = {};
	in.dir = { 1.0f, 0.0f, 0.0f };
	in.power = d.throwPower;
	in.playerVel = { 0.0f, 0.0f, 0.0f };
	in.runSpeed = 1.0f;
	in.releaseHeight = releaseHeight;
	const tf_grenade::ThrowOut o = tf_grenade::ThrowVelocity( d, in );
	return sqrtf( o.velocity.x * o.velocity.x + o.velocity.y * o.velocity.y + o.velocity.z * o.velocity.z );
}
}

bool GrenadeOverGun( const GunVsGrenadeIn &in )
{
	if( in.opp == Opportunity::None )
		return false;
	if( in.opp == Opportunity::Zombie )
		return true;		// P15ci.5b: a zombie in plain view is a gun target, and still worth a grenade: it runs at the bot and a frag is the one weapon that hurts several
	if( in.opp == Opportunity::Group )
		return !in.shootingGroupMember;		// P15bb.1a (human 2026-12-15): bunched enemies, but one is a gun target it is already shooting: it keeps shooting
	return !in.gunTargetInView;
}

bool ZombieFragWorks( float speedU )
{
	return speedU >= 0.0f && speedU <= kZombieSlowU;
}

float ZombieAimDistU( float d )
{
	if( !( d >= kZombieThrowMinU ) || d > kZombieThrowMaxU )
		return -1.0f;		// NaN, too near, too far
	return d <= kZombieReachU ? d : kZombieLandU;
}

float ThrowWill( Difficulty d )
{
	switch( d )
	{
	case Difficulty::Easy: return 0.4f;
	case Difficulty::Normal: return 0.75f;
	case Difficulty::Hard: return 0.9f;
	default: return 1.0f;
	}
}

float ThrowMultiplier( Difficulty d )
{
	switch( d )
	{
	case Difficulty::Hard: return 1.5f;
	case Difficulty::Expert: return 2.0f;
	default: return 1.0f;
	}
}

float ThrowChance( Difficulty d )
{
	if( d != Difficulty::Hard && d != Difficulty::Expert )
		return ThrowWill( d );
	const float c = ThrowWill( Difficulty::Normal ) * ThrowMultiplier( d );
	return c > 1.0f ? 1.0f : c;
}

float ThrowCooldownFor( Difficulty d )
{
	return kThrowCooldown / ThrowMultiplier( d );
}

float EntryRollGapFor( Difficulty d )
{
	return kEntryRollGap / ThrowMultiplier( d );
}

const char *OpportunityName( Opportunity o )
{
	switch( o )
	{
	case Opportunity::Hunt: return "hunt";
	case Opportunity::Route: return "route";
	case Opportunity::Duel: return "duel";
	case Opportunity::Group: return "group";
	case Opportunity::Shield: return "shield";
	case Opportunity::Entry: return "entry";
	case Opportunity::GhostCharge: return "ghost-charge";
	case Opportunity::Zombie: return "zombie";
	default: return "none";
	}
}

const char *GrenadeKindName( GrenadeKind k )
{
	switch( k )
	{
	case GrenadeKind::Frag: return "frag";
	case GrenadeKind::Flash: return "flash";
	default: return "none";
	}
}

bool EntryRole( Role r )
{
	return r == Role::Rush || r == Role::Hunt || r == Role::Search || r == Role::Escort || r == Role::Fetch;
}

GrenadeKind DecideGrenade( const GrenadeIn &in )
{
	if( !in.live || in.frozen || in.blind || in.busyTask || in.opp == Opportunity::None || !in.willRoll )
		return GrenadeKind::None;
	const bool frag = in.hasFrag && in.fragLanding && !in.fragCooldown;
	const bool flash = in.hasFlash && in.flashLanding && !in.flashCooldown;
	if( in.opp == Opportunity::Group )
		return frag ? GrenadeKind::Frag : GrenadeKind::None;
	if( in.opp == Opportunity::Zombie )
		return frag ? GrenadeKind::Frag : flash ? GrenadeKind::Flash : GrenadeKind::None;		// P15ci.5b: no push after it (a human never walks into the zombies): the frag, else the flashbang
	if( in.willPush && flash )
		return GrenadeKind::Flash;
	return frag ? GrenadeKind::Frag : GrenadeKind::None;
}

bool FragSafe( float botToLanding, float blastRadius, const float *teammateToLanding, int nTeam )
{
	const float safe = blastRadius + kFragSafetyMargin;
	if( !( botToLanding >= safe ))
		return false;
	for( int i = 0; i < nTeam; i++ )
		if( !( teammateToLanding[i] >= safe ))
			return false;
	return true;
}

bool FlashUseful( bool targetImmune )
{
	return !targetImmune;
}

int PickFlashLanding( const FlashCand *c, int n, float flashRadius, bool throwerImmune )
{
	int best = -1;
	for( int i = 0; i < n; i++ )
	{
		const FlashCand &k = c[i];
		if( !k.reachable || !k.enemyEyeClear || !( k.toEnemy == k.toEnemy ))
			continue;
		if( !throwerImmune && ( k.teammateClearWithin || !( k.botEyeBlocked || k.botEyeDist > flashRadius )))
			continue;
		if( best < 0 || k.toEnemy < c[best].toEnemy )
			best = i;
	}
	return best;
}

bool GrenadeViewPitch( int grenadeWeaponId, float eyeHeight, float horiz, float dz, float &pitchOut, bool lob )
{
	const tf_grenade::Def *d = tf_grenade::DefFor( grenadeWeaponId );
	if( !d || !( horiz > 1.0f ) || !( dz == dz ) || !( eyeHeight == eyeHeight ))
		return false;
	const float g = tf_grenade::kRealGravity;
	float theta = lob ? 1.0f : 0.0f;		// the elevation of the launch, radians; the release point depends on it (16 u ahead), so refine a few times
	for( int it = 0; it < 4; it++ )
	{
		const float sx = tf_grenade::kSpawnForward * cosf( theta ), sz = tf_grenade::kSpawnForward * sinf( theta );
		const float v = SpeedAt( *d, eyeHeight + sz );
		const float x = horiz - sx, z = dz - sz;
		if( !( x > 1.0f ) || !( v > 1.0f ))
			return false;
		const float disc = v * v * v * v - g * ( g * x * x + 2.0f * z * v * v );
		if( !( disc >= 0.0f ))
			return false;
		theta = atanf(( v * v + ( lob ? 1.0f : -1.0f ) * sqrtf( disc )) / ( g * x ));
	}
	const float launch = -theta / kDeg2Rad;		// the launch pitch, engine sign (down positive)
	if( fabsf( launch ) > tf_grenade::kMaxPitchDeg - 1.0f )
		return false;
	pitchOut = launch + tf_grenade::kThrowLoftDeg;		// LaunchPitch( view ) = view - loft
	return true;
}

static int ArcPoints( int grenadeWeaponId, float eyeHeight, const Vec3 &eye, float viewPitch, float viewYaw, Vec3 *out, int max, int cap )
{
	const tf_grenade::Def *d = tf_grenade::DefFor( grenadeWeaponId );
	if( !d || !out || max <= 0 )
		return 0;
	const float lp = tf_grenade::LaunchPitch( viewPitch ) * kDeg2Rad, yw = viewYaw * kDeg2Rad;
	const tf_grenade::V3 dir = { cosf( lp ) * cosf( yw ), cosf( lp ) * sinf( yw ), -sinf( lp ) };
	const Vec3 start = { eye.x + dir.x * tf_grenade::kSpawnForward, eye.y + dir.y * tf_grenade::kSpawnForward, eye.z + dir.z * tf_grenade::kSpawnForward };
	tf_grenade::ThrowIn in = {};
	in.dir = dir;
	in.power = d->throwPower;
	in.playerVel = { 0.0f, 0.0f, 0.0f };
	in.runSpeed = 1.0f;
	in.releaseHeight = eyeHeight + dir.z * tf_grenade::kSpawnForward;
	const tf_grenade::ThrowOut o = tf_grenade::ThrowVelocity( *d, in );
	const int n = max < cap ? max : cap;
	for( int i = 0; i < n; i++ )
	{
		const float t = kStepSeconds * (float)i;
		out[i].x = start.x + o.velocity.x * t;
		out[i].y = start.y + o.velocity.y * t;
		out[i].z = start.z + o.velocity.z * t - 0.5f * tf_grenade::kRealGravity * t * t;
	}
	return n;
}

int GrenadeArc( int grenadeWeaponId, float eyeHeight, const Vec3 &eye, float viewPitch, float viewYaw, Vec3 *out, int max )
{
	return ArcPoints( grenadeWeaponId, eyeHeight, eye, viewPitch, viewYaw, out, max, kMaxArcPoints );
}

int GrenadeArcLong( int grenadeWeaponId, float eyeHeight, const Vec3 &eye, float viewPitch, float viewYaw, Vec3 *out, int max )
{
	return ArcPoints( grenadeWeaponId, eyeHeight, eye, viewPitch, viewYaw, out, max, kMaxLongArcPoints );
}

Vec3 AimPointFor( const Vec3 &from, const Vec3 &landing )
{
	Vec3 r = landing;
	r.x += ( from.x - landing.x ) * kThrowShortFraction;
	r.y += ( from.y - landing.y ) * kThrowShortFraction;
	return r;
}

bool SpotTaken( const TeamSpot *spots, int n, const Vec3 &p, float now )
{
	for( int i = 0; i < n; i++ )
	{
		if( !( spots[i].until > now ))
			continue;
		const float dx = spots[i].pos.x - p.x, dy = spots[i].pos.y - p.y, dz = spots[i].pos.z - p.z;
		if( sqrtf( dx * dx + dy * dy + dz * dz ) <= kTeamSpotRadius )
			return true;
	}
	return false;
}

GrenadeCounts BotGrenadeCounts( bool bannedFrag, bool meleeOnly, bool isVip, const int held[2], const int maxCarry[2], bool ghostRebel, bool bannedFlash )
{
	GrenadeCounts c = { held[0], held[1] };
	if( isVip || meleeOnly )
		return c;		// the VIP keeps his fixed kit; a melee-only map gives nothing
	if( ghostRebel )
	{
		c.frag = 0;		// P15cf.6 (D6.4): no explosive grenade; exactly 1 flashbang (a lower target gives nothing: GiveRoundGrenades only tops up)
		c.flash = 1;
		return c;
	}
	if( !bannedFrag )
		c.frag = maxCarry[0] > held[0] ? maxCarry[0] : held[0];
	if( !bannedFlash )
		c.flash = maxCarry[1] > held[1] ? maxCarry[1] : held[1];
	return c;
}
}
