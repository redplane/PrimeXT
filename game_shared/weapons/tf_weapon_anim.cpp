/*
tf_weapon_anim.cpp - Tactical Force P15p: the named weapon animation set (see tf_weapon_anim.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/tf_weapon_anim.h"
#include "weapons/tf_shoot_anim.h"
#include <string.h>

namespace tf_weapon_anim
{
namespace
{
struct RoleRow
{
	const char *label;
	Role fallback;		// itself = none
};

// One row per role, in enum order. A later role is one enum value and one row.
const RoleRow kRows[kRoleCount] = {
	{ "idle",		Role::Idle },
	{ "idle_empty",		Role::Idle },
	{ "draw",		Role::Draw },
	{ "draw_initial",	Role::Draw },
	{ "draw_empty",		Role::Draw },
	{ "shoot",		Role::Shoot },
	{ "shoot_empty",	Role::Shoot },
	{ "reload",		Role::Reload },
	{ "reload_empty",	Role::Reload },
	{ "holster",		Role::Holster },
	{ "holster_empty",	Role::Holster },
};
}

const char *RoleLabel( Role r )
{
	const int i = (int)r;
	return ( i >= 0 && i < kRoleCount ) ? kRows[i].label : "";
}

Role Fallback( Role r )
{
	const int i = (int)r;
	return ( i >= 0 && i < kRoleCount ) ? kRows[i].fallback : r;
}

bool HasFallback( Role r )
{
	return Fallback( r ) != r;
}

AnimSet Resolve( const studiohdr_t *hdr )
{
	AnimSet s;
	for( int i = 0; i < kRoleCount; i++ )
		s.seq[i] = -1;
	if( !hdr )
		return s;
	for( int i = 0; i < kRoleCount; i++ )
		s.seq[i] = (int16_t)tf_shoot_anim::FindSequenceByLabel( hdr, kRows[i].label );

	// aliases of the base roles, so an older model still resolves (the installed pre-P15p USP model has shoot1-3 and shoot_empty)
	if( s.seq[(int)Role::Shoot] < 0 )
		s.seq[(int)Role::Shoot] = (int16_t)tf_shoot_anim::FindSequenceByLabel( hdr, "shoot1" );
	if( s.seq[(int)Role::ShootEmpty] < 0 )
		s.seq[(int)Role::ShootEmpty] = (int16_t)tf_shoot_anim::FindLastShotSequence( hdr );
	return s;
}

int Pick( const AnimSet &s, Role r )
{
	const int i = (int)r;
	if( i < 0 || i >= kRoleCount )
		return -1;
	if( s.seq[i] >= 0 )
		return s.seq[i];
	if( HasFallback( r ))
		return s.seq[(int)Fallback( r )];
	return -1;
}

uint32_t MissingMask( const AnimSet &s )
{
	uint32_t mask = 0;
	for( int i = 0; i < kRoleCount; i++ )
		if( s.seq[i] < 0 )
			mask |= 1u << i;
	return mask;
}

int MissingLabels( uint32_t mask, char *out, int outSize )
{
	if( !out || outSize <= 0 )
		return 0;
	out[0] = 0;
	int n = 0;
	for( int i = 0; i < kRoleCount; i++ )
	{
		if( !( mask & ( 1u << i )))
			continue;
		const char *label = kRows[i].label;
		const int need = (int)strlen( label ) + ( n ? 1 : 0 );
		if( n + need >= outSize )
			break;
		if( n )
			out[n++] = ',';
		memcpy( out + n, label, strlen( label ) + 1 );
		n += (int)strlen( label );
	}
	if( n == 0 )
	{
		strncpy( out, "none", outSize - 1 );
		out[outSize - 1] = 0;
		n = (int)strlen( out );
	}
	return n;
}

Role DrawRole( bool empty, bool drawnBefore )
{
	if( empty )
		return Role::DrawEmpty;
	return drawnBefore ? Role::Draw : Role::DrawInitial;
}

Role ShootRole( bool lastRound ) { return lastRound ? Role::ShootEmpty : Role::Shoot; }
Role ReloadRole( bool startsEmpty ) { return startsEmpty ? Role::ReloadEmpty : Role::Reload; }
Role HolsterRole( bool empty ) { return empty ? Role::HolsterEmpty : Role::Holster; }

IdleAction IdleFor( bool empty, const AnimSet &s )
{
	if( !empty )
		return { IdleKind::Play, Role::Idle };
	if( s.seq[(int)Role::IdleEmpty] >= 0 )
		return { IdleKind::Play, Role::IdleEmpty };
	if( s.seq[(int)Role::ShootEmpty] >= 0 )
		return { IdleKind::Hold, Role::ShootEmpty };
	return { IdleKind::Play, Role::Idle };
}

// P15ac: the grenade set
namespace
{
const char *const kGrenadeLabels[kGrenadeRoleCount] = { "idle", "pullpin", "throw", "draw", "holster", "holster_pulledpin" };
}

const char *GrenadeRoleLabel( GrenadeRole r )
{
	const int i = (int)r;
	return ( i >= 0 && i < kGrenadeRoleCount ) ? kGrenadeLabels[i] : "";
}

GrenadeAnimSet ResolveGrenade( const studiohdr_t *hdr )
{
	GrenadeAnimSet s;
	for( int i = 0; i < kGrenadeRoleCount; i++ )
		s.seq[i] = hdr ? (int16_t)tf_shoot_anim::FindSequenceByLabel( hdr, kGrenadeLabels[i] ) : (int16_t)-1;
	return s;
}

uint32_t GrenadeMissingMask( const GrenadeAnimSet &s )
{
	uint32_t mask = 0;
	for( int i = 0; i < kGrenadeRoleCount; i++ )
		if( s.seq[i] < 0 )
			mask |= 1u << i;
	return mask;
}

int GrenadeMissingLabels( uint32_t mask, char *out, int outSize )
{
	if( !out || outSize <= 0 )
		return 0;
	out[0] = 0;
	int n = 0;
	for( int i = 0; i < kGrenadeRoleCount; i++ )
	{
		if( !( mask & ( 1u << i )))
			continue;
		const char *label = kGrenadeLabels[i];
		const int need = (int)strlen( label ) + ( n ? 1 : 0 );
		if( n + need >= outSize )
			break;
		if( n )
			out[n++] = ',';
		memcpy( out + n, label, strlen( label ) + 1 );
		n += (int)strlen( label );
	}
	if( n == 0 )
	{
		strncpy( out, "none", outSize - 1 );
		out[outSize - 1] = 0;
		n = (int)strlen( out );
	}
	return n;
}

// P15as: the melee set (6 names, found by name, no fallbacks)
namespace
{
const char *const kMeleeLabels[kMeleeRoleCount] = { "idle", "slash", "draw", "stab_start", "stab_release", "holster" };
}

const char *MeleeRoleLabel( MeleeRole r )
{
	const int i = (int)r;
	return ( i >= 0 && i < kMeleeRoleCount ) ? kMeleeLabels[i] : "";
}

MeleeAnimSet ResolveMelee( const studiohdr_t *hdr )
{
	MeleeAnimSet s;
	for( int i = 0; i < kMeleeRoleCount; i++ )
		s.seq[i] = hdr ? (int16_t)tf_shoot_anim::FindSequenceByLabel( hdr, kMeleeLabels[i] ) : (int16_t)-1;
	return s;
}

uint32_t MeleeMissingMask( const MeleeAnimSet &s )
{
	uint32_t mask = 0;
	for( int i = 0; i < kMeleeRoleCount; i++ )
		if( s.seq[i] < 0 )
			mask |= 1u << i;
	return mask;
}

int MeleeMissingLabels( uint32_t mask, char *out, int outSize )
{
	if( !out || outSize <= 0 )
		return 0;
	out[0] = 0;
	int n = 0;
	for( int i = 0; i < kMeleeRoleCount; i++ )
	{
		if( !( mask & ( 1u << i )))
			continue;
		const char *label = kMeleeLabels[i];
		const int need = (int)strlen( label ) + ( n ? 1 : 0 );
		if( n + need >= outSize )
			break;
		if( n )
			out[n++] = ',';
		memcpy( out + n, label, strlen( label ) + 1 );
		n += (int)strlen( label );
	}
	if( n == 0 )
	{
		strncpy( out, "none", outSize - 1 );
		out[outSize - 1] = 0;
		n = (int)strlen( out );
	}
	return n;
}

// P15az.5: the shield set (idle, draw, holster, bash; found by name, no fallbacks)
namespace
{
const char *const kShieldLabels[kShieldRoleCount] = { "idle", "draw", "holster", "bash" };
}

const char *ShieldRoleLabel( ShieldRole r )
{
	const int i = (int)r;
	return ( i >= 0 && i < kShieldRoleCount ) ? kShieldLabels[i] : "";
}

ShieldAnimSet ResolveShield( const studiohdr_t *hdr )
{
	ShieldAnimSet s;
	for( int i = 0; i < kShieldRoleCount; i++ )
		s.seq[i] = hdr ? (int16_t)tf_shoot_anim::FindSequenceByLabel( hdr, kShieldLabels[i] ) : (int16_t)-1;
	return s;
}

uint32_t ShieldMissingMask( const ShieldAnimSet &s )
{
	uint32_t mask = 0;
	for( int i = 0; i < kShieldRoleCount; i++ )
		if( s.seq[i] < 0 )
			mask |= 1u << i;
	return mask;
}

int ShieldMissingLabels( uint32_t mask, char *out, int outSize )
{
	if( !out || outSize <= 0 )
		return 0;
	out[0] = 0;
	int n = 0;
	for( int i = 0; i < kShieldRoleCount; i++ )
	{
		if( !( mask & ( 1u << i )))
			continue;
		const char *label = kShieldLabels[i];
		const int need = (int)strlen( label ) + ( n ? 1 : 0 );
		if( n + need >= outSize )
			break;
		if( n )
			out[n++] = ',';
		memcpy( out + n, label, strlen( label ) + 1 );
		n += (int)strlen( label );
	}
	if( n == 0 )
	{
		strncpy( out, "none", outSize - 1 );
		out[outSize - 1] = 0;
		n = (int)strlen( out );
	}
	return n;
}

bool ShieldSetComplete( const ShieldAnimSet &s, bool bashable )
{
	if( s.seq[(int)ShieldRole::Idle] < 0 || s.seq[(int)ShieldRole::Draw] < 0 || s.seq[(int)ShieldRole::Holster] < 0 )
		return false;
	return !bashable || s.seq[(int)ShieldRole::Bash] >= 0;
}

// P15ai: the shotgun reload roles
namespace
{
struct ShotgunRow { const char *label; ShotgunRole fallback; };
const ShotgunRow kShotgunRows[kShotgunRoleCount] = {
	{ "start_reload",	ShotgunRole::StartReload },
	{ "start_reload_empty",	ShotgunRole::StartReload },
	{ "insert",		ShotgunRole::Insert },
	{ "end_reload",		ShotgunRole::EndReload },
	{ "end_reload_empty",	ShotgunRole::EndReload },
};
}

const char *ShotgunRoleLabel( ShotgunRole r )
{
	const int i = (int)r;
	return ( i >= 0 && i < kShotgunRoleCount ) ? kShotgunRows[i].label : "";
}

ShotgunRole ShotgunFallback( ShotgunRole r )
{
	const int i = (int)r;
	return ( i >= 0 && i < kShotgunRoleCount ) ? kShotgunRows[i].fallback : r;
}

ShotgunAnimSet ResolveShotgun( const studiohdr_t *hdr )
{
	ShotgunAnimSet s;
	for( int i = 0; i < kShotgunRoleCount; i++ )
		s.seq[i] = hdr ? (int16_t)tf_shoot_anim::FindSequenceByLabel( hdr, kShotgunRows[i].label ) : (int16_t)-1;
	return s;
}

int PickShotgun( const ShotgunAnimSet &s, ShotgunRole r )
{
	const int i = (int)r;
	if( i < 0 || i >= kShotgunRoleCount )
		return -1;
	if( s.seq[i] >= 0 )
		return s.seq[i];
	return s.seq[(int)ShotgunFallback( r )];
}

uint32_t ShotgunMissingMask( const ShotgunAnimSet &s )
{
	uint32_t mask = 0;
	for( int i = 0; i < kShotgunRoleCount; i++ )
		if( s.seq[i] < 0 )
			mask |= 1u << i;
	return mask;
}

int ShotgunMissingLabels( uint32_t mask, char *out, int outSize )
{
	if( !out || outSize <= 0 )
		return 0;
	out[0] = 0;
	int n = 0;
	for( int i = 0; i < kShotgunRoleCount; i++ )
	{
		if( !( mask & ( 1u << i )))
			continue;
		const char *label = kShotgunRows[i].label;
		const int need = (int)strlen( label ) + ( n ? 1 : 0 );
		if( n + need >= outSize )
			break;
		if( n )
			out[n++] = ',';
		memcpy( out + n, label, strlen( label ) + 1 );
		n += (int)strlen( label );
	}
	if( n == 0 )
	{
		strncpy( out, "none", outSize - 1 );
		out[outSize - 1] = 0;
		n = (int)strlen( out );
	}
	return n;
}

ShotgunRole StartReloadRole( bool fromEmpty ) { return fromEmpty ? ShotgunRole::StartReloadEmpty : ShotgunRole::StartReload; }
ShotgunRole EndReloadRole( bool fromEmpty ) { return fromEmpty ? ShotgunRole::EndReloadEmpty : ShotgunRole::EndReload; }
}
