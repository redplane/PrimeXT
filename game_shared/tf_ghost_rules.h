/*
tf_ghost_rules.h - Tactical Force P15cf.2: the pure rules of the Ghost game play
Compiled into the client DLL (the self-test) and the server DLL. No engine calls.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "tf_loadout_choice.h"

namespace tf_ghost_rules
{
// Ghost plays only the missions of de_, cs_ and as_ maps (the same single map rule as Team Deathmatch and Free For All, P15cd.1): the map-name prefix, letter case ignored; nullptr and "" false
bool MapAllowsGhost( const char *map );

// P15cf.6 (decision 17): the ghost equipment. A Rebel of a Ghost match carries only his melee weapon, his flashbangs, the C4 and, where the map allows it, a shield.
constexpr int kGhostBotFlashbangs = 1;	// a Rebel bot: the knife and this many flashbangs, no shield, no gun, no armour
// D6.1: may a Rebel carry a weapon of this class (tf_weapon_registry::WeaponClass as an int)? Melee, a grenade that is not a frag (the flashbang) and the C4 (Equipment) yes; the shield
// only when shieldAllowed; every gun class, the frag and the tools no.
bool GhostMayCarry( int weaponClass, bool isFragGrenade, bool shieldAllowed );
bool ShieldAllowedOn( const char *map );	// the shield is allowed on every map but an as_ map (the VIP ban, P15ba.4): !tf_vip_rules::IsVipMapName( map )
// D6.2: the loadout a Rebel spawns with: keeps the Melee slot, the Flash slot (its count) and a Primary that is the shield when shieldAllowed; clears Secondary, Explosive, any other
// Primary and the Armor slot (the fy_ melee-only rule gives no armour either). Returns how many filled slots it cleared. Nothing is added in the place of a cleared slot.
int FilterLoadout( tf_loadout_choice::Loadout &l, bool shieldAllowed );

// ---- P15cg.4 (D4.1, D4.3, D4.6): in a Ghost match only the Rebels may use a shield; every other player (the Special Force, bots, the VIP) never carries one ----
bool SpecialForceMayCarry( int weaponClass );	// D4.1: false only for WeaponClass::Shield
// D4.3: clears a shield in the Primary slot (slot and count); Secondary, Explosive, Flash, Melee and Armor are kept. Returns the number of slots cleared (0 or 1).
int FilterSpecialForceLoadout( tf_loadout_choice::Loadout &l );
// D4.6: does a row of the VIP kit stay in a Ghost match? !ghostMatch, or the registry class of the row may be carried by the Special Force; nullptr, "" and an unknown class stay.
bool VipKitRowKept( const char *classname, bool ghostMatch );

// ---- P15cf.7: the ghost's visibility (D7.1 - D7.3, decisions 19 - 22). Pure; the server applies it per (viewer, ghost) in AddToFullPack and in the kill cam stream ----
constexpr float kStillSpeed = 5.0f;		// u/s: horizontal speed (relative to the ground he stands on) below this is "still"
constexpr float kStillHold = 0.3f;		// s: below kStillSpeed this long before he counts as still (no flicker); leaving it, he is not still at once
constexpr float kStrikeShowSeconds = 1.0f;	// s: a knife slash or stab shows him at the strike opacity for this long, even when still
constexpr float kEnemyMinOpacity = 0.05f, kEnemyMaxOpacity = 0.10f;	// P15cg.2 (human 2026-12-24): no teammate opacity; every viewer, a Rebel too, gets the Special Force view
constexpr int kRenderAmtStill = 255;		// kill-cam marker: a still ghost, not drawn (not sent) for an enemy watcher
constexpr float kGhostGapSeconds = 0.2f;	// kill cam: two recorded samples of a ghost further apart than this have a cut between them (the puppet is not drawn across it)
enum class View : unsigned char { Enemy = 0, Teammate };
// the viewer's team (tf_teams::Team as an int): Rebel -> Teammate; Special Force, none and any unknown number -> Enemy
View ViewOf( int viewerTeam );
struct StillTrack { float belowSince = -1.0f; bool still = false; };
// D7.1: relSpeed2d = horizontal speed relative to the ground entity. Returns the new still flag (also kept in t). A NaN speed counts as moving.
bool UpdateStill( StillTrack &t, float relSpeed2d, bool onGround, float now, float lastStrike );
struct GhostLook { bool still, ducking, onGround; float speed2d; float sinceStrike; };
// D7.3: the Special Force view's opacity 0.05 - 0.10; < 0 = not sent (still). A NaN speed counts as 0.
// P15cf.11 (D29): 5 % at the walk (68.75) or below, linear to 10 % at the full run kGhostRunSpeed (250 u/s), capped above (half way 159.375 u/s = 7.5 %).
float EnemyOpacity( const GhostLook &g );
// P15cf.11 (D11.4): the sv_maxspeed a Ghost match needs: kGhostRunSpeed when matchOn and current < kGhostRunSpeed (NaN counts as too low), else 0 (leave it)
float MaxSpeedCvarRaise( bool matchOn, float current );
// P15cg.3 (D3.2): the ghost's own view model amount: 0 (not drawn) when EnemyOpacity < 0 (still), else RenderAmt( EnemyOpacity( g )): the Special Force view of him
int ViewModelAmt( const GhostLook &g );
int RenderAmt( float opacity );	// round( 255 x opacity ), clamped 0..255
int RenderAmtFor( View v, const GhostLook &g );	// -1 = not sent; else the renderamt (13 - 26, still -1; P15cg.2: the Teammate view is the same as the Enemy view)
// P15cg.2 (D2.1, D2.2): what a viewer is sent of a living ghost: NotSent (still) or Faded with the renderamt (13 - 26), the same for the Teammate and the Enemy view. The one difference: a Rebel
// spectator whose camera watches a still ghost gets CameraOnly (an entity nobody draws; the stock camera needs it, and the Rebel spectators watch their teammates all the time). Enemy: D7.7 kept.
enum class Send : unsigned char { NotSent = 0, Faded, CameraOnly };
Send SendFor( View v, const GhostLook &g, bool hostWatchesThisGhost, int &renderAmt );

// ---- P15cj.1 (human 2026-12-24): a living ghost is immune to concussion (the flashbang's damage kind): no damage, no blinding ----
// D1: true only for a living ghost and the Concussion kind (damageKind = (int)tf_damage_kind::Kind, as tf_damage_kind::FromBits gives it: a blast that also carries DMG_CONCUSSION stays an Explosion)
bool ConcussionImmune( bool livingGhost, int damageKind );
// D4 (human 2026-12-24: "70% ghost will carry shield"): the share of the Rebel bots of a Ghost round that carry the ballistic shield
constexpr float kGhostShieldShare = 0.70f;
// D4: how many of rebelBots carry it: round( 0.70 x rebelBots ) (1 -> 1, 2 -> 1, 3 -> 2, 4 -> 3, 5 -> 4, 10 -> 7); 0 when the map bans the shield (an as_ map); never negative, never above rebelBots
int GhostShieldCount( int rebelBots, bool shieldAllowed );

// ---- P15cu.5 (human 2026-12-30, Q10 / Q10a: "The damage will be multiplied by 1.5 while attacking from behind"): a ghost's knife from behind. Replaces the P15cg.7 one-hit kill. ----
constexpr float kBackArcHalfDeg = 45.0f;	// the rear 90 degree arc (45 degrees each side of straight behind), inclusive
constexpr float kBackMultiplier = 1.5f;
// D5.2: the flat (x, y only: height, pitch and crouch ignored) angle in degrees, 0..180, between the victim's backward direction (his yaw + 180) and the direction victim -> attacker.
// NaN inputs or an attacker on the victim's spot (flat distance under 1 u) give 180 (never behind).
float RearOffDeg( float victimYawDeg, float victimX, float victimY, float attackerX, float attackerY );
// D5.2: the attacker is in the rear arc: rearOffDeg <= kBackArcHalfDeg (+ 1e-3 for the float noise at exactly 45); NaN is false
bool FromBehind( float rearOffDeg );
// D5.3: kBackMultiplier only for a living ghost's knife (attackerIsLivingGhost) on a player of the Special Force team (victimTeam = tf_teams::Team as an int, 2) in a Ghost match, from behind; else 1.0
float KnifeMultiplier( bool ghostMatch, bool attackerIsLivingGhost, int victimTeam, bool victimIsPlayer, bool behind );
}
