/*
tf_loadout_profile.h - Tactical Force P15aq.1: the player's loadout profile file (client DLL and, in P15aq.2, the menu)
%TF_LOADOUT_DIR%\loadouts.json, else %APPDATA%\TacticalForce\loadouts.json. Pure data and file helpers (rapidjson, std::string); the engine is not touched.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_loadout_choice.h"
#include <string>
#include <vector>

namespace tf_loadout_profile
{
constexpr int kFormat = 1, kMaxProfiles = 10, kLoadouts = 3, kNameMax = 24;
constexpr const char *kFileName = "loadouts.json";
constexpr const char *kDirEnv = "TF_LOADOUT_DIR";

struct Loadout { std::string slot[tf_loadout_choice::kSlotCount]; int count[tf_loadout_choice::kSlotCount] = {}; int packs[tf_loadout_choice::kPackTypes] = {}; };	// stored class names, "" empty; unknown names are kept. count (P15bv.4): the grenade count of a grenade slot (1 when the file has none; a hand-edited out-of-range value is kept, 1..99), 0 for the other slots
struct Profile { std::string name; int selectedLoadout = 0; Loadout loadouts[kLoadouts]; };	// 0-based in memory, 1-based in the file
struct Store { std::vector<Profile> profiles; int selectedProfile = -1; };

enum class LoadResult { Ok, Missing, Unreadable, NewerFormat };
struct LoadReport { LoadResult result = LoadResult::Ok; std::string detail; int droppedProfiles = 0; int filledMelee = 0; int movedSlots = 0; int renamedSlots = 0; int convertedMags = 0; int rejectedPacks = 0; };	// filledMelee: Melee slots filled with the knife on reading (P15as.3); convertedMags (P15cu.7): old primaryMags / secondaryMags keys converted to ammo packs on reading (the caller saves the file at once, so it is written in the new form); rejectedPacks: ammoPacks entries dropped on reading (unknown type, not an integer 0..10); renamedSlots: retired weapons rewritten to their replacement on reading (P15bw.1); movedSlots: stored weapons moved to their catalogue slot on reading (P15bn.1)

// P15bw.1: a stored retired weapon (tf_loadout_choice::Retired) is rewritten to its replacement; runs before RelocateMisplacedAll
int RenameRetiredAll( Store &s );		// how many slots it rewrote

// P15bn.1: a stored weapon whose catalogue slot is not the slot it is stored in moves to its catalogue slot, replacing what is there; the slot it left becomes empty
// (the TMP moved from Primary to Secondary). Unknown names stay where they are.
int RelocateMisplacedAll( Store &s );		// how many weapons it moved

// P15as.3: every loadout always holds a melee weapon
bool EnsureMelee( Loadout &l );		// slot[Melee] empty -> the knife; an unknown stored name is kept; true when it changed
int EnsureMeleeAll( Store &s );		// every loadout of every profile; how many slots it filled

LoadReport ParseJson( const char *text, Store &out );	// pure
std::string ToJson( const Store &store );		// pure
bool Directory( std::string &out );			// %TF_LOADOUT_DIR%, else %APPDATA%\TacticalForce; false if neither resolves
LoadReport LoadFile( const std::string &dir, Store &out );

enum class SaveResult { Ok, CannotCreateDir, CannotWrite };
SaveResult SaveFile( const std::string &dir, const Store &store, bool keepUnreadableCopy, std::string *keptAs );	// tmp then replace

enum class NameCheck { Ok, Empty, TooLong, Duplicate, BadChar, TooMany };
NameCheck CreateProfile( Store &s, const char *name );		// selects the new profile
NameCheck RenameProfile( Store &s, int index, const char *name );
bool DeleteProfile( Store &s, int index );			// the selected one -> the next, else the previous, else none
bool SelectProfile( Store &s, int index );
bool SelectLoadout( Store &s, int loadout );			// 0-2
enum class PlaceResult { Placed, NotChoosable, NoProfile, OverBudget };	// OverBudget: P15bv.5, TryPlace only
// P15bv.4: the count of a grenade slot (1..tf_loadout_choice::kMaxGrenadeCount). Remove (ClearSlot) empties the slot and zeroes the count.
enum class CountResult { Set, NoProfile, NotGrenadeSlot, Empty, OutOfRange, OverBudget, NotPackType };	// OverBudget: P15bv.5, StepGrenadeCount "+" only (P15cu.7: and StepPacks "+")
CountResult SetGrenadeCount( Store &s, int loadout, tf_loadout_choice::Slot slot, int count );
CountResult StepGrenadeCount( Store &s, int loadout, tf_loadout_choice::Slot slot, int delta );	// count + delta, refused below 1 or above the cap
// P15cu.7: the ammunition packs (packs[type], tf_ammo_packs order; 1 point each). NotPackType: a type outside 0..kTypes - 1; OutOfRange: below 0 or above kMaxPacksPerType;
// OverBudget: "+" only. A pack belongs to no slot: placing, replacing or clearing a gun never changes a count.
CountResult StepPacks( Store &s, int loadout, int type, int delta );
PlaceResult PlaceWeapon( Store &s, int loadout, const char *classname, tf_loadout_choice::Slot *placed );	// into its own slot, replacing
bool ClearSlot( Store &s, int loadout, tf_loadout_choice::Slot slot );	// false (nothing changed) for the Melee slot: it is never emptied
unsigned LoadoutMarks( const Profile &p, const char *classname );	// bit i set = in loadout i + 1
// P15bv.5: the point budget. TryPlace is PlaceWeapon that refuses a placement taking the loadout over kBudget (costAfter = the loadout's points with the item placed); PlaceWeapon stays the raw op.
PlaceResult TryPlace( Store &s, int loadout, const char *classname, tf_loadout_choice::Slot *placed, int *costAfter );
int LoadoutCost( const Loadout &l );				// the points of a stored loadout (unknown names cost nothing)
int SlotCostOf( const Loadout &l, tf_loadout_choice::Slot slot );	// one slot's points (a grenade slot: cost x count)
struct ProfileCheck { int loadout; tf_loadout_choice::Validity validity; };	// loadout -1 = every loadout valid; else the first invalid one (0-based) and why
ProfileCheck ProfileValidity( const Profile &p );		// the server's rule applied to the wire of each of the 3 loadouts (Q-PROFILE: any invalid one invalidates the profile)
std::string WireForLoadout( const Profile &p, int loadout );	// the wire of loadout 0-2
std::string WireForSelected( const Store &s );			// "" when no profile; unknown names left out
}
