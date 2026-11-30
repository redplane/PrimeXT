/*
tf_back_weapon.h - Tactical Force P13e: the primary weapon shown on the player's back (CS:S style)
Pure rule and data, compiled into both DLLs (no engine calls). The server decides which weapon id a player shows (Decide) and sends it in the
player's entity_state_t; the client draws that weapon's p_ model on the "Bomb" bone of terror.mdl with a per-weapon Placement.

Network contract (deviation from the design text, which named iuser4): the id travels in entity_state_t::playerclass of PLAYER entities
(5 bits in delta.lst), because HUD_TxferLocalOverrides overwrites the local player's iuser1..iuser4 with clientdata, so iuser4 would never
reach the local player's own (third person) back weapon. playerclass is otherwise unused for players.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once

namespace tf_back_weapon
{
constexpr int kMaxId = 31;		// 5 bits in delta.lst
constexpr int kRenderTag = 0x40000000;	// client-only mark in curstate.iuser4 of the back entity (never networked); the weapon id is in the low bits

struct Input
{
	bool alive;
	bool observer;		// observing or spectating
	bool noDraw;		// EF_NODRAW
	int primaryId;		// the id of the carried weapon in the Primary slot (HUD slot 1, ItemInfo::iSlot 0); 0 = none
	int activeId;		// the id of the active weapon; 0 = none
};

// The weapon id to show on the back; 0 = nothing. Ids above kMaxId or below 1 are refused (0).
int Decide( const Input &in );

// Where the weapon sits, in the anchor bone's space: origin in game units, angles in degrees (pitch yaw roll, the engine order).
struct Placement
{
	int weaponId;		// 0 = the default row
	float origin[3];
	float angles[3];
};

const Placement &PlacementFor( int weaponId );	// the weapon's row, or the default row (weaponId 0)
bool HasOwnPlacement( int weaponId );		// true when the weapon has its own row (the future-weapon guard of the self-test)
int PlacementCount( void );
const Placement &PlacementAt( int index );

// P13h: the two-point sling. Per weapon the small corrections on top of the body anchors (client/tf_back_fit.h FindSlingAnchors): the gun's inner face lies along the line from
// the stock anchor (a skin point of the pelvis, the butt) to the blade anchor (a skin point of the upper back), recomputed every frame from the live bones.
struct SlingRow
{
	int weaponId;		// 0 = the default row
	float bladeShift;	// units along the body's right direction moved off the blade anchor (<= 0 = toward the spine): the arm clearance
	float slide;		// units along the S->B line: the stock end sits this far from the stock anchor (the head and knee rules)
	bool flipLong;		// true: the other end of the model's long axis is the stock end (the narrower end is the muzzle by default)
	float rollDeg;		// roll about the S->B line (0, or about 180 to turn the other face to the back)
};
const SlingRow *SlingFor( int weaponId );	// nullptr when the weapon has no row
int SlingCount( void );
const SlingRow &SlingAt( int index );

// The bone the model hangs on: the first of these found in the player model. terror.mdl has "Bomb" (the C4 backpack, child of "Bip01 Spine2"); models/player.mdl has "Bip01 Spine".
constexpr int kAnchorBoneCount = 3;
extern const char *const kAnchorBones[kAnchorBoneCount];

// The tag stored in the back entity's iuser4 and its decode (the id in the low bits)
inline int MakeTag( int weaponId ) { return kRenderTag | ( weaponId & kMaxId ); }
inline bool IsTag( int iuser4 ) { return ( iuser4 & kRenderTag ) != 0; }
inline int TagWeaponId( int iuser4 ) { return iuser4 & kMaxId; }
}
