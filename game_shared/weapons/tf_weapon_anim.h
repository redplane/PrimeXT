/*
tf_weapon_anim.h - Tactical Force P15p: the named weapon animation set (pure, no engine calls)
A migrated weapon (registry column namedAnims) finds its 11 view-model animations by name, never by an index list:
idle, idle_empty, draw, draw_initial, draw_empty, shoot, shoot_empty, reload, reload_empty, holster, holster_empty.
A model that lacks one falls back (Fallback): idle_empty -> idle, draw_initial -> draw, draw_empty -> draw, shoot_empty -> shoot,
reload_empty -> reload, holster_empty -> holster. A base role with no animation resolves to -1 (a missing holster = an instant switch).
Both DLLs run these functions on the same view-model header, so the server and the predicting client agree.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "studio.h"
#include <stdint.h>

namespace tf_weapon_anim
{
enum class Role : uint8_t { Idle, IdleEmpty, Draw, DrawInitial, DrawEmpty, Shoot, ShootEmpty, Reload, ReloadEmpty, Holster, HolsterEmpty, Count };
constexpr int kRoleCount = (int)Role::Count;
constexpr int kFromSet = -2;		// DefaultDeploy / DefaultReload animation argument: pick the role from the named set
constexpr int kFromGrenadeSet = -3;	// P15ac: DefaultDeploy animation argument: the draw of the grenade set

const char *RoleLabel( Role r );	// "idle" ... "holster_empty"; "" out of range
Role Fallback( Role r );		// Q1; a base role returns itself (= no fallback)
bool HasFallback( Role r );

struct AnimSet { int16_t seq[kRoleCount]; };	// -1 = the model has no such animation

AnimSet Resolve( const studiohdr_t *hdr );	// by label, case-insensitive, with the base-role aliases (shoot1, the P14i last-shot names); null header: all -1
int Pick( const AnimSet &s, Role r );		// the role, else its fallback, else -1
uint32_t MissingMask( const AnimSet &s );	// bit per role the model does not have itself (no fallback applied); a null set / header = every bit
int MissingLabels( uint32_t mask, char *out, int outSize );	// "idle_empty,draw_initial" or "none"; returns the length

Role DrawRole( bool empty, bool drawnBefore );	// empty -> DrawEmpty (also at the first draw); else not drawn before -> DrawInitial; else Draw
Role ShootRole( bool lastRound );		// the round that empties the magazine -> ShootEmpty
Role ReloadRole( bool startsEmpty );
Role HolsterRole( bool empty );

enum class IdleKind { Play, Hold };
struct IdleAction { IdleKind kind; Role role; };
// Not empty: Play Idle. Empty: Play IdleEmpty when the model has it; else Hold the last-shot pose when the model has a shoot_empty (the P14i
// behaviour); else Play Idle (the fallback).
IdleAction IdleFor( bool empty, const AnimSet &s );

// weapon_data_t.m_iWeaponState bit 6 carries the drawn-before flag (bits 0-5 are tf_trigger::PackNetState, delta.lst: 7 bits)
constexpr int kDrawnBit = 1 << 6;
constexpr int kNetStateBits = 7;
constexpr int PackDrawn( int raw6, bool drawn ) { return ( raw6 & 63 ) | ( drawn ? kDrawnBit : 0 ); }
constexpr bool DrawnOf( int raw ) { return ( raw & kDrawnBit ) != 0; }

// P15ac, P15af: the grenade set (6 names, found by name, no fallbacks): idle, pullpin, throw, draw, holster, holster_pulledpin. Independent of the 11-animation gun set.
// holster is the pin-in holster; holster_pulledpin plays when the player switches away with the pin pulled (the pin goes back in, the grenade is kept).
enum class GrenadeRole : uint8_t { Idle, PullPin, Throw, Draw, Holster, HolsterPulledPin, Count };
constexpr int kGrenadeRoleCount = (int)GrenadeRole::Count;
struct GrenadeAnimSet { int16_t seq[kGrenadeRoleCount]; };	// -1 = the model has no such animation
const char *GrenadeRoleLabel( GrenadeRole r );			// "idle" "pullpin" "throw" "draw" "holster" "holster_pulledpin"; "" out of range
GrenadeAnimSet ResolveGrenade( const studiohdr_t *hdr );	// by label, case-insensitive; null header: all -1
uint32_t GrenadeMissingMask( const GrenadeAnimSet &s );		// bit per role the model does not have; a null header = every bit
int GrenadeMissingLabels( uint32_t mask, char *out, int outSize );	// "pullpin,throw" or "none"

// P15as: the melee set (6 names, found by name, no fallbacks): idle, slash, draw, stab_start, stab_release, holster. Independent of the gun, grenade and shotgun sets.
// No _empty variants, no draw_initial (the first draw is draw), no reload.
enum class MeleeRole : uint8_t { Idle, Slash, Draw, StabStart, StabRelease, Holster, Count };
constexpr int kMeleeRoleCount = (int)MeleeRole::Count;		// 6
constexpr int kFromMeleeSet = -4;				// DefaultDeploy animation argument: the draw of the melee set
struct MeleeAnimSet { int16_t seq[kMeleeRoleCount]; };		// -1 = the model has no such animation
const char *MeleeRoleLabel( MeleeRole r );			// "idle" "slash" "draw" "stab_start" "stab_release" "holster"; "" out of range
MeleeAnimSet ResolveMelee( const studiohdr_t *hdr );		// by label, case-insensitive; null header: all -1
uint32_t MeleeMissingMask( const MeleeAnimSet &s );		// bit per role the model does not have; a null header = every bit
int MeleeMissingLabels( uint32_t mask, char *out, int outSize );	// "slash,holster" or "none"

// P15az.5: the shield set (found by name, no fallbacks): idle, draw, holster, and bash (required only for a bashable shield). Independent of the gun, grenade, shotgun and melee sets.
// No _empty variants, no draw_initial, no shoot, no reload.
enum class ShieldRole : uint8_t { Idle, Draw, Holster, Bash, Count };
constexpr int kShieldRoleCount = (int)ShieldRole::Count;	// 4
constexpr int kFromShieldSet = -5;				// DefaultDeploy animation argument: the draw of the shield set
struct ShieldAnimSet { int16_t seq[kShieldRoleCount]; };	// -1 = the model has no such animation
const char *ShieldRoleLabel( ShieldRole r );			// "idle" "draw" "holster" "bash"; "" out of range
ShieldAnimSet ResolveShield( const studiohdr_t *hdr );		// by label, case-insensitive; null header: all -1
uint32_t ShieldMissingMask( const ShieldAnimSet &s );		// bit per role the model does not have; a null header = every bit
int ShieldMissingLabels( uint32_t mask, char *out, int outSize );	// "bash,holster" or "none"
bool ShieldSetComplete( const ShieldAnimSet &s, bool bashable );	// idle, draw and holster present; bash too when the shield is bashable

// P15ai: the shotgun reload roles (shell-by-shell reload), found by name; the 14-animation shotgun set = the 9 gun roles other than
// reload / reload_empty + these 5. start_reload_empty -> start_reload and end_reload_empty -> end_reload are the fallbacks.
enum class ShotgunRole : uint8_t { StartReload, StartReloadEmpty, Insert, EndReload, EndReloadEmpty, Count };
constexpr int kShotgunRoleCount = (int)ShotgunRole::Count;			// 5
constexpr uint32_t kGunReloadMask = ( 1u << (int)Role::Reload ) | ( 1u << (int)Role::ReloadEmpty );	// the gun roles a shotgun set does not have
constexpr int kShotgunSetSize = kRoleCount - 2 + kShotgunRoleCount;		// 14
struct ShotgunAnimSet { int16_t seq[kShotgunRoleCount]; };			// -1 = the model has no such animation
const char *ShotgunRoleLabel( ShotgunRole r );					// "start_reload" ... "end_reload_empty"; "" out of range
ShotgunRole ShotgunFallback( ShotgunRole r );					// a base role returns itself
ShotgunAnimSet ResolveShotgun( const studiohdr_t *hdr );			// by label, case-insensitive; null header: all -1
int PickShotgun( const ShotgunAnimSet &s, ShotgunRole r );			// the role, else its fallback, else -1
uint32_t ShotgunMissingMask( const ShotgunAnimSet &s );				// bit per role the model does not have itself (no fallback)
int ShotgunMissingLabels( uint32_t mask, char *out, int outSize );		// "insert,end_reload_empty" or "none"
ShotgunRole StartReloadRole( bool fromEmpty );					// fromEmpty -> StartReloadEmpty
ShotgunRole EndReloadRole( bool fromEmpty );					// fromEmpty -> EndReloadEmpty (latched at reload start)
}
