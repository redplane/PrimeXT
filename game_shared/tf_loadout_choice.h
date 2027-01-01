/*
tf_loadout_choice.h - Tactical Force P15aq.1: the loadout catalogue and the wire format (pure, no engine calls)
Compiled into the client DLL (profile file, console commands), the server DLL (validation, equip) and later the menu. One table, the only list
of weapons a player may choose. A new weapon adds a row here (TestLoadoutCatalogueCoversRegistry fails without it).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "weapons/tf_weapon_attach.h"

namespace tf_loadout_choice
{

enum class Slot : unsigned char { Primary = 0, Secondary, Melee, Explosive, Flash, Armor };	// P15bv.2: Armor is the sixth slot (Kevlar or Kevlar + Helmet; not a weapon)
constexpr int kSlotCount = 6;
constexpr int kWireVersion = 6;	// the newest version; ParseWire reads 1 (no armour field), 2 (no grenade counts), 3, 4 (P15cr.3: the two extra-magazine counts, converted to packs on reading), 5 (P15cu.7: the ammo packs) and 6 (P15db.1: the attachments)
constexpr int kPacksWireVersion = 5;	// P15cu.7: written only when a pack is bought and no attachment is set
constexpr int kBaseWireVersion = 3;	// BuildWire writes 3 exactly as before, 5 only when a pack is bought and 6 only when an attachment is set (a wire with neither stays byte-identical)
constexpr int kMinWireVersion = 1;
int WireFieldCount( int version );	// P15bv.2, P15bv.4, P15cr.3, P15cu.7, P15db.1: 1 -> 6, 2 -> 7, 3 -> 9, 4 -> 11, 5 -> 10, 6 -> 11, any other version 0
constexpr int kMaxWireLength = 79;	// P15bv.4: was 63 (the longest v3 wire is 64: 60 + the two counts)
constexpr int kMaxTokenLength = 16;
constexpr const char *kUserInfoKey = "_tfl";	// a "_" key is never sent to the other clients by the engine

const char *SlotName( Slot s );		// "primary", "secondary", "melee", "explosive", "flash", "armor"; "" out of range
const char *SlotLabel( Slot s );	// "Primary", "Secondary", "Melee", "Explosive grenade", "Flashbang", "Armor"

struct Choice
{
	const char *classname;		// "weapon_ak47"
	const char *token;		// "ak47": the class name without "weapon_"
	Slot slot;
	const char *displayName;	// "AK-47"
	int cost;			// P15bv.5: the points it costs (per grenade for a grenade row); the human named them 2026-12-16
};

int Count( void );
const Choice &At( int index );
const Choice *FindByClassname( const char *classname );	// exact match; nullptr if not choosable
const Choice *FindByToken( const char *token );		// exact match

// P15bw.1: a weapon that was renamed or replaced; its old names still resolve to the new catalogue row on reading
struct Retired { const char *classname; const char *token; const char *replacedBy; };	// replacedBy: a catalogue classname
int RetiredCount( void );
const Retired &RetiredAt( int index );
const char *ReplacementFor( const char *classname );	// "weapon_glock17" -> "weapon_glock18"; nullptr when not retired (or null)

// P15bv.4 (human 2026-12-16): a grenade slot holds a count, 1 to 5 (the carry cap of a grenade type, tf_grenade::kMaxPerSlot; a self-test checks they agree)
constexpr int kMaxGrenadeCount = 5, kDefaultGrenadeCount = 1;
bool IsGrenadeSlot( Slot s );				// Explosive, Flash
// nullptr = empty; count is 0 for an empty slot, 1 for a filled weapon or armour slot, 1..kMaxGrenadeCount for a filled grenade slot (ParseWire sets it; a hand-built Loadout sets it for a grenade slot)
// P15cu.7: packs[type] = the ammunition packs bought of each ammo type (tf_ammo_packs::kTypes, in table order); each costs 1 point; they belong to no slot
constexpr int kPackTypes = 12;		// = tf_ammo_packs::kTypes (a static_assert in the .cpp)
constexpr int kMaxExtraMags = 10;	// the sanity cap of the v4 (P15cr.3) extra-magazine counts, read only to be converted to packs
constexpr int kAttachSlots = 2;	// P15db.1: Primary, Secondary (the only loadout slots that hold guns); attach[0] is the Primary's, attach[1] the Secondary's
struct Loadout { const Choice *slot[kSlotCount]; int count[kSlotCount]; int packs[kPackTypes]; tf_weapon_attach::Mounted attach[kAttachSlots]; };	// attach: empty for v1-v5 and for a loadout with no attachment

// P15bv.2: the armour of a loadout (the Armor slot: item_kevlar or item_assaultsuit; they are not weapons, never in the weapon registry)
enum class ArmorKind : unsigned char { None = 0, Kevlar, KevlarHelmet };
constexpr int kSpawnArmour = 100;	// the armour value a player spawns with when his loadout holds an armour item
ArmorKind ArmorOf( const Loadout &l );			// from slot[Armor]; nothing or an unknown row -> None
ArmorKind ArmorKindOfClassname( const char *classname );	// "item_kevlar" -> Kevlar, "item_assaultsuit" -> KevlarHelmet, else None
const char *ArmorKindName( ArmorKind k );		// "none", "kevlar", "kevlar-helmet"; "" out of range
bool IsArmorChoice( const char *classname );		// a catalogue row in Slot::Armor

// P15as.3: every loadout always holds a melee weapon (the knife by default)
constexpr const char *kDefaultMeleeClassname = "weapon_knife";
const Choice *DefaultMelee( void );		// the catalogue row of kDefaultMeleeClassname
bool FillDefaultMelee( Loadout &l );		// slot[Melee] empty -> DefaultMelee(); true when it filled
bool IsMeleeChoice( const char *classname );	// a catalogue row in Slot::Melee
bool IsShieldChoice( const char *classname );	// P15db.3: a shield class of the catalogue (the ballistic shield)
bool OpensVariantsPage( const Choice &c );	// P15db.3 (V1, V2): a Primary or Secondary gun card opens the gun's Variants page; the shield, knife, grenades, armour and packs keep the click-to-place
// index of the slot to put in hand at spawn: the highest weight, ties -> the lower slot index; -1 = none; weights[s] < 0 = nothing given in slot s
int PickInHand( const int weights[kSlotCount] );

enum class Reject : unsigned char { None = 0, Unknown, WrongSlot, NotChoosable, BadCount, BadAttachment };	// BadCount (P15bv.4): a grenade count that is missing, not 1..5, or without a grenade; BadAttachment (P15db.1): an attachment on an empty Primary / Secondary or on a gun that does not take it (SlotReject.token = the gun token, "-" for an empty slot)
enum class Malformed : unsigned char { None = 0, TooLong, Fields, Version, Packs, Attachments };	// Packs (P15cu.7): the pack field of a v5 / v6 wire is not 12 characters of 0-9 / a; Attachments (P15db.1): the v6 attachment field is not exactly 2 characters, each 0 or a known item code

struct SlotReject { Slot slot; Reject why; char token[kMaxTokenLength + 1]; };	// token sanitised (printable, cut to 16)
struct Parsed
{
	Loadout loadout;
	Malformed malformed;
	int rejectCount;
	SlotReject rejects[kSlotCount];
};

// isKnownWeapon: true for any class name this build knows (the server passes a registry lookup); nullptr = every non-choosable token is Unknown
Parsed ParseWire( const char *wire, bool ( *isKnownWeapon )( const char *classname ));
// P15bv.5 (human 2026-12-16): every loadout has 10 points; each item costs points (Choice::cost; a grenade slot costs cost x count); the knife is free.
constexpr int kBudget = 10;
constexpr int kLowPointsLeft = 2;	// the points bar turns red at or below this many points left (human 2026-12-16)
int LoadoutCost( const Loadout &l );	// the sum over the filled slots of cost x count (count 1 outside the grenade slots; a grenade slot with count 0 counts 1), plus 1 point per ammunition pack (P15cu.7)
int SlotCost( const Loadout &l, Slot s );	// one slot's points (0 for an empty slot; the packs are not a slot)
int PacksCost( const Loadout &l );	// P15cu.7: the points of the ammunition packs
// the one validity rule (the server at connect and at a userinfo change, the menu, the client): the first problem in this order: Malformed, a reject, over budget.
// An empty wire (no profile), a missing melee entry and an item the as_ VIP rule bans are valid.
enum class ValidityKind : unsigned char { Valid = 0, Malformed, Rejected, OverBudget };
struct Validity { ValidityKind kind; int cost; Slot slot; Reject reject; char token[kMaxTokenLength + 1]; Malformed malformed; };
Validity Validate( const Parsed &p );
int ValidityText( const Validity &v, char *out, int size );	// the one-line reason ("Loadout over 10 points (12)"); "" for Valid; the length written
const char *ValidityKindName( ValidityKind k );		// "valid", "malformed", "rejected", "over-budget"
// the points bar (pure): the fill in pixels of a track `width` wide for `left` points left (clamped 0..kBudget); red at or below kLowPointsLeft (and over budget)
int BarFill( int left, int width );
bool BarIsLow( int left );
// P15aq.2: the catalogue filter of the menu screen and the text fitting (pure; the menu also measures pixels, FitText is the character fallback)
enum class Filter : unsigned char { All = 0, Primary, Secondary, Melee, Grenade, Equipment };	// P15bv.2: Equipment = the Armor rows
constexpr int kFilterCount = 6;
bool MatchesFilter( const Choice &c, Filter f );	// Grenade = Explosive or Flash; an out-of-range filter matches everything
const char *FilterLabel( Filter f );			// "All", "Primary", "Secondary", "Melee", "Grenade", "Equipment"; "" out of range
int FitText( const char *text, int maxChars, char *out, int size );	// the length written; a text longer than maxChars is cut to maxChars - 3 plus "..."

// P15bv.1: the scrolling card window of the loadout screen (whole rows; pure). cols and visibleRows must be > 0 and items >= 0; any other input counts as "nothing to scroll"
int ScrollMaxRow( int items, int cols, int visibleRows );	// max( 0, ceil( items / cols ) - visibleRows )
int ClampScrollRow( int row, int items, int cols, int visibleRows );	// row clamped to [0, ScrollMaxRow]
int ScrollRowAfterWheel( int row, int notches, int items, int cols, int visibleRows );	// notches > 0 scroll down; one row per notch, clamped
struct ScrollThumb { bool shown; int y; int h; };
ScrollThumb ThumbFor( int row, int items, int cols, int visibleRows, int trackY, int trackH, int minThumbH );	// shown = false when nothing scrolls
int RowForTrackClick( int row, int clickY, const ScrollThumb &thumb, int items, int cols, int visibleRows );	// above the thumb: one page up; below: one page down; on it: the same row
int RowForThumbDrag( int thumbTopY, int trackY, int trackH, int thumbH, int items, int cols, int visibleRows );	// the row whose thumb top is nearest thumbTopY, clamped

int BuildWire( const Loadout &loadout, char *out, int size );	// the length written, -1 if size is too small

// P15db.1 (V7, V19): the variant name rule, the one rule of the client, the menu and the server (task 94 adds the per-weapon uniqueness on top).
// The profile-name rule restricted to printable ASCII (the chat is Latin-only, P15co), no leading or trailing space, not "Default" in any letter case.
constexpr int kVariantNameMax = 24;
enum class VariantName : unsigned char { Ok = 0, Empty, TooLong, BadChar, Spaces, Reserved };
VariantName CheckVariantName( const char *name );	// 1..24 bytes, each 0x20..0x7E except the double quote and the backslash, no leading / trailing space, not "default" in any letter case
const char *VariantNameWhy( VariantName v );		// "ok", "empty", "too-long", "bad-char", "spaces", "reserved"
bool VariantCharAllowed( int c );			// the menu field filter uses the same test
const char *RejectName( Reject r );		// "", "unknown", "wrong-slot", "not-choosable", "bad-count", "bad-attachment"
const char *MalformedName( Malformed m );	// "none", "too-long", "fields", "version", "packs", "attachments"

// P15aq.3: the in-game change (B). The rule is pure; the server judges, the client and the menu only show the verdict it sends.
constexpr float kChangeRadius = 10.0f * 39.37f;	// 393.7 u: 10 m from the spawn point (inclusive)
constexpr float kApplyCooldown = 0.5f;		// seconds between two accepted "tf_loadout_apply" commands
constexpr float kStatusInterval = 0.25f;	// seconds between two verdict checks for the status push

enum class Verdict : unsigned char { Allowed = 0, NotPlaying, ModeForbids, WeaponUsed, NoSpawnPoint, TooFar };	// wire value of TFLoadout byte 0
enum class Event : unsigned char { Status = 0, Applied, Refused };	// TFLoadout byte 1
constexpr int kVerdictCount = 6;

struct ChangeFacts
{
	bool playing;		// alive, not a spectator / observer, on a team in a team mode, no intermission
	bool modeAllows;	// ITfGameMode::AllowsLoadoutChange
	bool weaponUsed;	// the weapon-used latch of the last spawn
	bool hasSpawnPoint;	// false after a level change or a loaded save
	float distance;		// straight-line 3D distance to the spawn point (u)
};

Verdict DecideChange( const ChangeFacts &f );	// the first failing condition, in the order of the enum; a distance that is NaN or < 0 is TooFar
bool ApplyCooldownOver( float now, float lastApply );	// now - lastApply >= kApplyCooldown (a clock that went back counts as over)
const char *VerdictName( Verdict v );		// "allowed", "not-playing", "mode", "weapon-used", "no-spawn-point", "too-far"; "" out of range
const char *VerdictText( Verdict v );		// the status line of the screen; "" out of range

// the weapon actions that set the weapon-used latch (human, 2026-12-09): the buttons newly pressed this frame
enum class WeaponAction : unsigned char { None = 0, Attack, Attack2, Reload, FireMode };
WeaponAction WeaponActionFromButtons( int pressed );	// IN_ATTACK > IN_ATTACK2 > IN_RELOAD > IN_ALT1; any other button or none -> None
const char *WeaponActionName( WeaponAction a );		// "none", "attack", "attack2", "reload", "firemode"

// the loadout in use is told to the screen as a tag of its wire (the server knows the wire, not the tab number): the screen tags the wire of each of the three tabs and marks the match
unsigned WireTag( const char *wire );		// 1..65535 for any text (FNV-1a folded to 16 bits, never 0); 0 for a null pointer. 0 on the wire = nothing equipped yet

// the client cvar tf_loadout_state = "<verdict> <event> <sequence> <tag>" (verdict -1: nothing heard yet); the menu reads it
struct UiState { int verdict = -1; int event = 0; int sequence = 0; int tag = 0; };
UiState ParseState( const char *text );		// a missing or damaged text gives the "waiting" state (-1 0 0)
const char *UiStatusLine( const UiState &s );	// the line the screen shows: "Change allowed", the verdict text, "Loadout changed", "Waiting for the server"
bool UiCanApply( const UiState &s );
// P15az.3: the loadout tab a menu key selects: '1'..'3' and the keypad End / Down / PgDn -> 0..2; any other key -> -1.
// The keypad codes are passed in by the caller (the menu's key numbers) so the function stays free of engine headers.
int TabForKey( int key, int kpEnd, int kpDown, int kpPgDn );
// P15az.3: what a tab key does: Nothing (in game, no profile), SelectOnly (before a game), Apply (in game: ask the server), Close (in game: the tab is already in use)
enum class KeyAction : unsigned char { Nothing = 0, SelectOnly, Apply, Close };
KeyAction ActionForTabKey( bool inGame, bool hasProfile, int tab, int inUseTab );
const char *KeyActionName( KeyAction a );	// "nothing", "select", "apply", "close"
bool BOpensScreen( bool inGame );	// P15da.2 (L7, REPLACES P15aq.3c: human 2026-12-09 "locked = B does nothing"): in a game B always opens the screen, whatever the server's verdict; before a game it does nothing

}
