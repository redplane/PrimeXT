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
#include "tf_variant_names.h"
#include "weapons/tf_weapon_attach.h"
#include <string>
#include <vector>

namespace tf_loadout_profile
{
constexpr int kFormat = 1, kMaxProfiles = 10, kLoadouts = 3, kNameMax = 24;
constexpr int kMaxVariantsPerWeapon = 10;	// P15db.2 (V8)
constexpr const char *kFileName = "loadouts.json";
constexpr const char *kDirEnv = "TF_LOADOUT_DIR";

struct Loadout { std::string slot[tf_loadout_choice::kSlotCount]; int count[tf_loadout_choice::kSlotCount] = {}; int packs[tf_loadout_choice::kPackTypes] = {};
	std::string variant[tf_loadout_choice::kAttachSlots]; tf_weapon_attach::Mounted attach[tf_loadout_choice::kAttachSlots]; };	// P15db.2: variant[0] / [1] = the name of the variant the Primary / Secondary uses ("" = Default, in the display case of the variant list); attach = its attachments, resolved from Store::variants by ResolveVariants (never edited by hand). Stored class names, "" empty; unknown names are kept. count (P15bv.4): the grenade count of a grenade slot (1 when the file has none; a hand-edited out-of-range value is kept, 1..99), 0 for the other slots
struct Profile { std::string name; int selectedLoadout = 0; Loadout loadouts[kLoadouts]; };	// 0-based in memory, 1-based in the file
// P15db.2 (V3): the variants of each weapon class, one list for every profile and loadout; file order kept (a vector of pairs, not a map); a list is in creation order
struct Variant { std::string name; tf_weapon_attach::Mounted attach; };
struct Store { std::vector<Profile> profiles; int selectedProfile = -1; std::vector<std::pair<std::string, std::vector<Variant>>> variants; };

enum class LoadResult { Ok, Missing, Unreadable, NewerFormat };
struct LoadReport { LoadResult result = LoadResult::Ok; std::string detail; int droppedProfiles = 0; int filledMelee = 0; int movedSlots = 0; int renamedSlots = 0; int convertedMags = 0; int rejectedPacks = 0; int droppedVariants = 0; int variantFallbacks = 0; };	// filledMelee: Melee slots filled with the knife on reading (P15as.3); convertedMags (P15cu.7): old primaryMags / secondaryMags keys converted to ammo packs on reading (the caller saves the file at once, so it is written in the new form); rejectedPacks: ammoPacks entries dropped on reading (unknown type, not an integer 0..10); renamedSlots: retired weapons rewritten to their replacement on reading (P15bw.1); droppedVariants / variantFallbacks (P15db.2): variants dropped on reading (unknown attachment, an attachment the gun no longer takes, bad or duplicate name, over the cap of 10) and slots naming a variant that does not exist (read as Default); the caller saves the file at once when either is > 0; movedSlots: stored weapons moved to their catalogue slot on reading (P15bn.1)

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

// ---- P15db.2: variants (V3, V7, V8, V12) ----
enum class VariantCheck { Ok, Empty, TooLong, BadChar, Spaces, Reserved, Duplicate, TooMany, NoAttachment, NotSupported, NoProfile, NotFound, IsDefault };
const char *VariantCheckText( VariantCheck c );	// the status line of the pages (task 95)
const std::vector<Variant> *VariantsOf( const Store &s, const char *classname );	// nullptr = none
const Variant *FindVariant( const Store &s, const char *classname, const char *name );	// any letter case; "" and "Default" -> nullptr (the Default is no list entry)
// Create: NoProfile (no profile in the file), NotSupported (the class takes nothing), NoAttachment (m empty), an item the class does not take -> NotSupported, the name rule, Duplicate, TooMany
VariantCheck CreateVariant( Store &s, const char *classname, const char *name, const tf_weapon_attach::Mounted &m );	// appended
VariantCheck RenameVariant( Store &s, const char *classname, const char *oldName, const char *newName );	// the same name rule; its own name in another letter case is allowed; every loadout using it follows
VariantCheck DeleteVariant( Store &s, const char *classname, const char *name, int *fellBack );	// every loadout using it falls back to Default; fellBack = how many slots
// TryPlace, then the slot's variant ("" / "Default" = the plain gun); attachments cost 0. PlaceResult::NotChoosable also for a variant that does not exist.
PlaceResult EquipVariant( Store &s, int loadout, const char *classname, const char *variantName, tf_loadout_choice::Slot *placed, int *costAfter );
int ResolveVariants( Store &s );	// every loadout's variant name and attach from Store::variants; a name that no longer exists -> Default; returns the fallbacks
tf_variant_names::Names NamesForLoadout( const Profile &p, int loadout );	// the display case stored in the variant list
bool NamesForWire( const Store &s, const char *wire, int preferTab, tf_variant_names::Names &out );	// the selected profile's loadout at preferTab (0-2) when its wire equals, else the first that equals; false when none or no name
struct NameSend { std::string wire; tf_variant_names::Names names; };
std::vector<NameSend> NameSendsForSelected( const Store &s );	// the tf_loadout_names the client sends before the selected loadout's wire (0 or 1)
std::vector<NameSend> NameSendsForProfile( const Profile &p );	// one per loadout with a name, the selected loadout last (before tf_loadout_profile)
std::string SlotLabelWithVariant( const Loadout &l, tf_loadout_choice::Slot slot );	// "M4A1 (Long range)"; the display name alone for Default; "" for an empty slot
// ---- P15db.3: the Variants and Create pages (pure texts and states; the pages only draw them) ----
std::string CardMarkText( const Profile &p, const char *classname );	// the catalogue card's mark line (AC2): "Loadout 1 (Long range), 3"; "" when in no loadout of the profile; each loadout number is followed by its own variant name when it is not Default
std::string VariantsPageTitle( const char *displayName );	// "M4A1 variants"
enum class CreateState : unsigned char { Enabled = 0, NoProfile, NoSlot, AtCap };
CreateState CreateStateFor( const Store &s, const char *classname );	// the order NoProfile, NoSlot, AtCap (AC6)
const char *CreateStateText( CreateState c );	// "", "Create a profile first", "This weapon takes no attachments yet", "10 variants at most"
std::string SlotRowText( tf_weapon_attach::SlotKind slot, tf_weapon_attach::ItemId chosen );	// "Scope: ACOG" / "Scope: None": the Create page's own slot column (the only place that names an attachment)
unsigned VariantUsedIn( const Profile &p, const char *classname, const char *variantName );	// bit i set = loadout i + 1 of this profile holds the gun with this variant ("" / "Default" = the plain gun)
bool VariantNameCharOk( int c );	// the field filter of the pages: printable ASCII except the double quote and the backslash (= tf_loadout_choice::VariantCharAllowed)
}
