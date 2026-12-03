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
constexpr int kMaxId = 63;		// P15q: 6 bits (playerclass bits 0-5, tf_weapon_pose::kIdBits); was 31 until the SG 552 (id 33), the first primary above the 5-bit range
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

// P13j: back slots. Today one primary is shown (slot 0, the right side). The structure is ready for a second back weapon (slot 1, e.g. the mirrored left side): rows are keyed by
// ( weapon id, slot ), the client keeps kBackSlots entities per player, and AssignBackSlots picks which primary goes in which slot. Slot 1 is unused: no row, no network field.
constexpr int kBackSlots = 2;

// Where the weapon sits, in the anchor bone's space: origin in game units, angles in degrees (pitch yaw roll, the engine order). Hand-tuned on screenshots (tf_dev_backweapon_ofs / ang / print).
struct Placement
{
	int weaponId;		// 0 = the default row
	float origin[3];
	float angles[3];
	int slot;		// back slot (0 = the right side, today's only one); rows without it are slot 0
};

const Placement &PlacementFor( int weaponId, int slot = 0 );	// the row of ( weapon, slot ); a slot without a row uses the weapon's slot 0 row, then the default row (weaponId 0)
bool HasOwnPlacement( int weaponId, int slot = 0 );		// true when the weapon has its own row for that slot (the future-weapon guard of the self-test)
// P13l: the rows come from data/weapons/<class>.json (client/tf_weapon_data.h). SetLoadedPlacements replaces the loaded table (the default row stays compiled-in); invalid rows are skipped.
void SetLoadedPlacements( const Placement *rows, int count );
int LoadedPlacementCount( void );
int PlacementCount( void );
const Placement &PlacementAt( int index );

// Which primary goes in which back slot: `carried` = the ids of the carried Primary-slot weapons in priority order (today the server passes the one carried primary), `activeId` is
// the weapon in the hand (never shown). out[slot] = the id, 0 = empty. Today only out[0] can be set.
void AssignBackSlots( const int *carried, int nCarried, int activeId, int out[kBackSlots] );
// The id the client draws in a slot from the networked id (playerclass): slot 0 is the networked one, slot 1 is unused until a second field exists
// (it would be another 5-bit delta field of entity_state_player_t in delta.lst, e.g. a second `playerclass`-like field).
inline int BackSlotId( int networkedId, int slot ) { return slot == 0 ? networkedId : 0; }

// The bone the model hangs on: the first of these found in the player model. terror.mdl has "Bomb" (the C4 backpack, child of "Bip01 Spine2"); models/player.mdl has "Bip01 Spine".
constexpr int kAnchorBoneCount = 3;
extern const char *const kAnchorBones[kAnchorBoneCount];

// P15c: a player model without a "Bomb" bone (sas.mdl, Special Force) hangs the weapon on a virtual Bomb: its Bip01 Spine2 times the rest-pose transform of terror.mdl's Bomb relative to
// its own Bip01 Spine2 (both models share the Biped spine), so the one row per weapon, tuned in the Bomb frame, fits both models.
// Matrices are in the PrimeXT matrix3x4 layout m[4][3]: rows 0 to 2 are the axes, row 3 the origin; world = spine2 x bombLocal (bombLocal applied first).
void VirtualBombFromSpine2( const float spine2[4][3], const float bombLocal[4][3], float out[4][3] );

// The tag stored in the back entity's iuser4 and its decode (the id in the low bits)
inline int MakeTag( int weaponId, int slot = 0 ) { return kRenderTag | (( slot & 1 ) << 8 ) | ( weaponId & kMaxId ); }
inline int TagSlot( int iuser4 ) { return ( iuser4 >> 8 ) & 1; }
inline bool IsTag( int iuser4 ) { return ( iuser4 & kRenderTag ) != 0; }
inline int TagWeaponId( int iuser4 ) { return iuser4 & kMaxId; }

// P13m: the back weapon is drawn with the server's own precached p_ model. The server sends the model INDEX (entity_state_t::weaponanim, 12 bits in delta.lst = FWGS
// MAX_MODEL_BITS) next to the weapon id (playerclass); the client draws the model at that index of the engine's model table and never builds a path.
constexpr int kModelIndexBits = 12;
constexpr int kMaxModelIndex = ( 1 << kModelIndexBits ) - 1;

enum class DrawSkip : unsigned char { None = 0, NoWeapon, NoPlacement, NoModelIndex, ModelNotLoaded, NotStudio };
struct DrawInput { int weaponId; int modelIndex; bool hasPlacement; bool modelLoaded; bool modelIsStudio; };
DrawSkip DecideDraw( const DrawInput &in );	// order: NoWeapon, NoModelIndex, NoPlacement, ModelNotLoaded, NotStudio
const char *DrawSkipName( DrawSkip s );		// "" out of range

// warn-once flags; keys 0..N-1
template<int N>
struct OnceFlags
{
	bool seen[N];
	OnceFlags() { Reset(); }
	bool First( int key )	// true the first time per key; false for a repeat or an out-of-range key
	{
		if( key < 0 || key >= N || seen[key] )
			return false;
		seen[key] = true;
		return true;
	}
	void Reset() { for( int i = 0; i < N; i++ ) seen[i] = false; }
};

// The server's cache of ( weapon id -> p_ model index ): the engine's model lookup scans the whole precache list and prints an error on every miss, so it is asked at most once per id and path.
typedef int ( *ModelIndexFn )( const char *path );
class ModelIndexCache
{
public:
	ModelIndexCache() { Reset(); }
	void Reset();	// W_Precache, every map
	// 0: bad id / path, or not precached (a miss is cached; newlyMissing is true only the first time it is found)
	int Resolve( int weaponId, const char *path, ModelIndexFn fn, bool *newlyMissing = nullptr );
private:
	struct Slot { char path[64]; int index; bool resolved; };
	Slot m_slots[kMaxId + 1];
};
}
