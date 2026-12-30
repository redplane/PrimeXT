/*
tf_ghost_rules.cpp - Tactical Force P15cf.2: see tf_ghost_rules.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_ghost_rules.h"
#include "tf_vip_rules.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_speed.h"
#include "tf_teams.h"
#include "tf_damage_kind.h"
#include <math.h>

namespace tf_ghost_rules
{
namespace
{
char Lower( char c ) { return ( c >= 'A' && c <= 'Z' ) ? (char)( c - 'A' + 'a' ) : c; }

bool PrefixIs( const char *map, const char *prefix )
{
	for( ; *prefix; map++, prefix++ )
		if( Lower( *map ) != *prefix )
			return false;
	return true;
}
}

bool MapAllowsGhost( const char *map )
{
	if( !map || !map[0] )
		return false;
	return PrefixIs( map, "de_" ) || PrefixIs( map, "cs_" ) || PrefixIs( map, "as_" );
}

bool GhostMayCarry( int weaponClass, bool isFragGrenade, bool shieldAllowed )
{
	using WC = tf_weapon_registry::WeaponClass;
	switch( (WC)weaponClass )
	{
	case WC::Melee:
	case WC::Equipment:
		return true;
	case WC::Grenade:
		return !isFragGrenade;
	case WC::Shield:
		return shieldAllowed;
	default:
		return false;	// every gun class and the tools
	}
}

bool ShieldAllowedOn( const char *map )
{
	return !tf_vip_rules::IsVipMapName( map );
}

int FilterLoadout( tf_loadout_choice::Loadout &l, bool shieldAllowed )
{
	using tf_loadout_choice::Slot;
	int cleared = 0;
	for( int s = 0; s < tf_loadout_choice::kSlotCount; s++ )
	{
		const tf_loadout_choice::Choice *c = l.slot[s];
		if( !c )
			continue;
		bool keep = false;
		if( s == (int)Slot::Melee || s == (int)Slot::Flash )
			keep = true;
		else if( s == (int)Slot::Primary )
		{
			const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindByClassname( c->classname );
			keep = we && we->weaponClass == tf_weapon_registry::WeaponClass::Shield && shieldAllowed;
		}
		if( keep )
			continue;
		l.slot[s] = nullptr;
		l.count[s] = 0;
		cleared++;
	}
	return cleared;
}

bool SpecialForceMayCarry( int weaponClass )
{
	return (tf_weapon_registry::WeaponClass)weaponClass != tf_weapon_registry::WeaponClass::Shield;
}

int FilterSpecialForceLoadout( tf_loadout_choice::Loadout &l )
{
	const int p = (int)tf_loadout_choice::Slot::Primary;
	const tf_loadout_choice::Choice *c = l.slot[p];
	if( !c )
		return 0;
	const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindByClassname( c->classname );
	if( !we || SpecialForceMayCarry( (int)we->weaponClass ))
		return 0;
	l.slot[p] = nullptr;
	l.count[p] = 0;
	return 1;
}

bool VipKitRowKept( const char *classname, bool ghostMatch )
{
	if( !ghostMatch || !classname || !classname[0] )
		return true;
	const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindByClassname( classname );
	return !we || SpecialForceMayCarry( (int)we->weaponClass );
}

View ViewOf( int viewerTeam )
{
	return viewerTeam == (int)tf_teams::Team::Rebel ? View::Teammate : View::Enemy;
}

bool UpdateStill( StillTrack &t, float relSpeed2d, bool onGround, float now, float lastStrike )
{
	const bool slow = relSpeed2d == relSpeed2d && relSpeed2d < kStillSpeed;	// NaN: not slow
	const bool striking = lastStrike >= 0.0f && now - lastStrike < kStrikeShowSeconds;
	if( !slow || !onGround || striking )
	{
		t.belowSince = -1.0f;
		t.still = false;
		return false;
	}
	if( t.belowSince < 0.0f )
		t.belowSince = now;
	if( now - t.belowSince >= kStillHold )
		t.still = true;
	return t.still;
}

float EnemyOpacity( const GhostLook &g )
{
	if( g.sinceStrike >= 0.0f && g.sinceStrike < kStrikeShowSeconds )
		return kEnemyMaxOpacity;
	if( g.still )
		return -1.0f;
	if( g.ducking )
		return kEnemyMinOpacity;
	const float lo = tf_speed::kMinMaxSpeed, hi = tf_speed::kGhostRunSpeed;
	float v = g.speed2d;
	if( !( v == v ) || v <= lo )
		return kEnemyMinOpacity;
	if( v >= hi )
		return kEnemyMaxOpacity;
	return kEnemyMinOpacity + ( kEnemyMaxOpacity - kEnemyMinOpacity ) * ( v - lo ) / ( hi - lo );
}

float MaxSpeedCvarRaise( bool matchOn, float current )
{
	if( !matchOn )
		return 0.0f;
	return current >= tf_speed::kGhostRunSpeed ? 0.0f : tf_speed::kGhostRunSpeed;	// NaN compares false: too low
}

int RenderAmt( float opacity )
{
	int a = (int)( opacity * 255.0f + 0.5f );
	return a < 0 ? 0 : ( a > 255 ? 255 : a );
}

float RearOffDeg( float victimYawDeg, float victimX, float victimY, float attackerX, float attackerY )
{
	const float dx = attackerX - victimX, dy = attackerY - victimY;
	const float flat2 = dx * dx + dy * dy;
	if( !( flat2 >= 1.0f ) || !( victimYawDeg == victimYawDeg ))	// NaN compares false; too close to say
		return 180.0f;
	const float toAttacker = atan2f( dy, dx ) * ( 180.0f / 3.14159265358979f );
	float off = fabsf( toAttacker - ( victimYawDeg + 180.0f ));
	off = fmodf( off, 360.0f );
	if( off > 180.0f )
		off = 360.0f - off;
	return off;
}

bool FromBehind( float rearOffDeg )
{
	return rearOffDeg <= kBackArcHalfDeg + 1e-3f;	// NaN compares false
}

float KnifeMultiplier( bool ghostMatch, bool attackerIsLivingGhost, int victimTeam, bool victimIsPlayer, bool behind )
{
	return ghostMatch && attackerIsLivingGhost && victimIsPlayer && victimTeam == (int)tf_teams::Team::SpecialForce && behind ? kBackMultiplier : 1.0f;
}

bool ConcussionImmune( bool livingGhost, int damageKind )
{
	return livingGhost && damageKind == (int)tf_damage_kind::Kind::Concussion;
}

int GhostShieldCount( int rebelBots, bool shieldAllowed )
{
	if( !shieldAllowed || rebelBots <= 0 )
		return 0;
	int n = (int)floorf( kGhostShieldShare * (float)rebelBots + 0.5f );
	if( n > rebelBots )
		n = rebelBots;
	return n < 0 ? 0 : n;
}

int ViewModelAmt( const GhostLook &g )
{
	const float o = EnemyOpacity( g );
	return o < 0.0f ? 0 : RenderAmt( o );
}

int RenderAmtFor( View v, const GhostLook &g )
{
	(void)v;	// P15cg.2 (human 2026-12-24): a Rebel teammate sees a ghost exactly as the Special Force do (the P15cf.7 40 % teammate view is gone)
	const float o = EnemyOpacity( g );
	return o < 0.0f ? -1 : RenderAmt( o );
}

Send SendFor( View v, const GhostLook &g, bool hostWatchesThisGhost, int &renderAmt )
{
	const int a = RenderAmtFor( v, g );
	if( a < 0 )
		return ( v == View::Teammate && hostWatchesThisGhost ) ? Send::CameraOnly : Send::NotSent;	// only a Rebel spectator's camera needs the (undrawn) entity of a still ghost; the Special Force rule (D7.7) is kept
	renderAmt = a;
	return Send::Faded;
}
}
