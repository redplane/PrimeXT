/*
tf_player_anim.cpp - Tactical Force P12z: see tf_player_anim.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/tf_player_anim.h"
#include "../../server/activity.h"
#include <string.h>
#include <math.h>

namespace tf_player_anim
{
namespace
{
const AnimSet kRifleSet = { "ak47", "rifle", true };
// P14x phase 2 (human, 2026-12-02, C2): the AUG A3 (the only marksman rifle) is held like the CS AUG: "carbine" at the hip, "rifle" while aiming through the scope
const AnimSet kMarksmanSet = { "carbine", "rifle", true };
// P13b: hip == nullptr = the extension the weapon deploys with ("mp5" for the CS MP5 Navy / the MP7, "carbine" for the P90 of P13c), plus the reload pose
const AnimSet kSubmachineGunSet = { nullptr, nullptr, true };

// P15d: the C4 is carried with the "c4" hold ("ref_aim_c4", "ref_shoot_c4"); it never reloads, so no reload pose (terror.mdl has no crouch_reload_c4)
const AnimSet kEquipmentSet = { nullptr, nullptr, false };

// P15ac: a grenade is held with the "grenade" extension (ref_aim_grenade / ref_shoot_grenade); no reload pose
const AnimSet kGrenadeSet = { nullptr, nullptr, false };

// P15as: the knife is held with the "knife" extension (ref_aim_knife / ref_shoot_knife); it never reloads, so no reload pose
const AnimSet kMeleeSet = { nullptr, nullptr, false };

// P15az.5: a shield is held with the "shielded" extension (ref_aim_shielded / crouch_aim_shielded); it never reloads, so no reload pose
const AnimSet kShieldSet = { nullptr, nullptr, false };

struct ClassRow { tf_weapon_registry::WeaponClass cls; const AnimSet *set; };
const ClassRow kRows[] =
{
	{ tf_weapon_registry::WeaponClass::Rifle, &kRifleSet },
	{ tf_weapon_registry::WeaponClass::MarksmanRifle, &kMarksmanSet },
	{ tf_weapon_registry::WeaponClass::SniperRifle, &kRifleSet },
	{ tf_weapon_registry::WeaponClass::SubmachineGun, &kSubmachineGunSet },	// P13b
	{ tf_weapon_registry::WeaponClass::Equipment, &kEquipmentSet },	// P15d
	{ tf_weapon_registry::WeaponClass::Grenade, &kGrenadeSet },	// P15ac
	{ tf_weapon_registry::WeaponClass::Melee, &kMeleeSet },	// P15as
	{ tf_weapon_registry::WeaponClass::Shield, &kShieldSet },	// P15az.5
	{ tf_weapon_registry::WeaponClass::Tool, &kRifleSet },	// P15ae: weapon_meter is held like the AR-10
	// Pistol and Shotgun: no row, they keep the extension their weapon deploys with (onehanded, shotgun)
};
}

const AnimSet *ForClass( tf_weapon_registry::WeaponClass c )
{
	for( const ClassRow &r : kRows )
		if( r.cls == c )
			return r.set;
	return nullptr;
}

bool HasReloadPose( tf_weapon_registry::WeaponClass c )
{
	const AnimSet *set = ForClass( c );
	return set ? set->reloadAnim : true;	// Pistol and Shotgun have no set but play their reload pose too (P13g)
}

namespace
{
bool Finite( float v ) { return v == v && v - v == 0.0f; }
float ClampRate( float r ) { return r < kMinReloadRate ? kMinReloadRate : ( r > kMaxReloadRate ? kMaxReloadRate : r ); }
}

float SequenceSeconds( int numframes, float fps )
{
	if( numframes < 2 || !Finite( fps ) || fps <= 0.0f )
		return 0.0f;
	return ( numframes - 1 ) / fps;
}

float ReloadFramerate( float sequenceSeconds, float duration )
{
	if( !Finite( sequenceSeconds ) || !Finite( duration ) || sequenceSeconds <= 0.0f || duration <= 0.0f )
		return 1.0f;
	return ClampRate( sequenceSeconds / duration );
}

bool OtherStanceReload( const char *name, char *out, int outSize )
{
	static const char kRef[] = "ref_reload_", kCrouch[] = "crouch_reload_";
	if( !name || !out || outSize < 1 )
		return false;
	const char *fromPrefix, *toPrefix;
	if( strncmp( name, kRef, sizeof( kRef ) - 1 ) == 0 ) { fromPrefix = kRef; toPrefix = kCrouch; }
	else if( strncmp( name, kCrouch, sizeof( kCrouch ) - 1 ) == 0 ) { fromPrefix = kCrouch; toPrefix = kRef; }
	else return false;
	const char *ext = name + strlen( fromPrefix );
	if( !*ext || strlen( toPrefix ) + strlen( ext ) + 1 > (size_t)outSize )
		return false;
	strcpy( out, toPrefix );
	strcat( out, ext );
	return true;
}

float RetimeFramerate( float frame256, float sequenceSeconds, float remaining )
{
	if( !Finite( frame256 ) || !Finite( sequenceSeconds ) || !Finite( remaining ) || sequenceSeconds <= 0.0f )
		return 1.0f;
	if( remaining <= 0.0f )
		return kMaxReloadRate;
	if( frame256 < 0.0f ) frame256 = 0.0f;
	if( frame256 > 256.0f ) frame256 = 256.0f;
	const float rest = ( 1.0f - frame256 / 256.0f ) * sequenceSeconds;
	return ClampRate( rest / remaining );
}

const char *Resolve( const AnimSet *set, bool scopedAim, const char *deployExt )
{
	if( !set || !set->hip )	// P13b: a set with no hip member keeps the deploy extension
		return deployExt ? deployExt : "";
	if( scopedAim && set->scoped )
		return set->scoped;
	return set->hip;
}

Gait PickGait( bool ducking, float speed2d, int airborneJump )
{
	if( airborneJump == 1 ) return Gait::Jump;
	if( airborneJump == 2 ) return Gait::LongJump;
	if( ducking ) return speed2d > 0.0f ? Gait::CrouchMove : Gait::CrouchIdle;
	if( speed2d > kRunGaitSpeed ) return Gait::Run;
	return speed2d > 0.0f ? Gait::Walk : Gait::Idle;
}

float NextGaitFrame( float frame, float numframes, float fps, float linearMovementLength, float moved, float dt )
{
	if( !( numframes > 0.0f ))
		return 0.0f;
	if( linearMovementLength > 0.001f )
		frame += moved / linearMovementLength * numframes;
	else
		frame += fps * dt;
	frame = fmodf( frame, numframes );
	if( frame < 0.0f )
		frame += numframes;
	return frame;
}

Gait PickGaitHysteresis( bool ducking, float speed2d, int airborneJump, Gait previous )
{
	if( airborneJump != 0 || ducking )
		return PickGait( ducking, speed2d, airborneJump );
	if( speed2d > kRunEnter || ( previous == Gait::Run && speed2d > kRunLeave ))
		return Gait::Run;
	if( speed2d > 0.0f )
		return Gait::Walk;
	return Gait::Idle;
}

int GaitActivity( Gait g )
{
	switch( g )
	{
	case Gait::Walk: return ACT_WALK;
	case Gait::Run: return ACT_RUN;
	case Gait::CrouchIdle: return ACT_CROUCHIDLE;
	case Gait::CrouchMove: return ACT_CROUCH;
	case Gait::Jump: return ACT_HOP;
	case Gait::LongJump: return ACT_LEAP;
	default: return ACT_IDLE;
	}
}

unsigned char TorsoYawBlend( float yaw )
{
	if( yaw != yaw )	// NaN
		yaw = 0.0f;
	float v = yaw / kTorsoYawRange * 128.0f + 127.0f;
	if( v < 0.0f ) v = 0.0f;
	if( v > 255.0f ) v = 255.0f;
	return (unsigned char)( 255.0f - v );
}

unsigned char AimPitchBlend( float viewPitch )
{
	if( viewPitch != viewPitch )	// NaN
		viewPitch = 0.0f;
	float v = ( viewPitch + kAimPitchRangeDeg ) / ( 2.0f * kAimPitchRangeDeg ) * 255.0f;
	if( v < 0.0f ) v = 0.0f;
	if( v > 255.0f ) v = 255.0f;
	return (unsigned char)( v + 0.5f );
}

#ifdef TF_DEV_TESTS
namespace
{
DevHold g_devHold;
bool g_devHoldSet = false;
}

void SetDevHold( const DevHold *row )
{
	g_devHoldSet = row != nullptr;
	if( row )
	{
		g_devHold = *row;
		g_devHold.hip[sizeof( g_devHold.hip ) - 1] = 0;
		g_devHold.scoped[sizeof( g_devHold.scoped ) - 1] = 0;
	}
}

const DevHold *GetDevHold( void )
{
	return g_devHoldSet ? &g_devHold : nullptr;
}

const char *ApplyDevHold( const DevHold *row, int weaponId, bool scopedAim, const char *resolved )
{
	if( !row || row->weaponId != weaponId || !row->hip[0] )
		return resolved;
	if( scopedAim && row->scoped[0] )
		return row->scoped;
	return row->hip;
}
#endif
}
