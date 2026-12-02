/*
tf_map_filter.h - Tactical Force P11a: the list of removed Half-Life classnames
Compiled into both the client and the server DLL (game_shared/weapons/*.cpp). Pure data and functions, no
engine calls, so the client self-test can check it. The server uses it in DispatchSpawn to refuse these
entities at map load and at run time, and exports every name from one tombstone class
(server/entities/tf_removed_item.cpp) so the engine finds a spawn function for each of them.

To remove another entity class: add one X( classname, Kind ) row to TF_REMOVED_HL_CLASSNAMES below.
The exports and the filter are both generated from that list, so they cannot drift apart.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_map_filter {

// HEVItem rows are added by P11b. P11l adds the four restorable groups (npcs, items, grenades, voice).
enum class RemovedKind { HLWeapon = 0, HLAmmo = 1, HEVItem = 2, HLNpc = 3, HLItem = 4, HLGrenade = 5, HLVoice = 6 };

struct RemovedClass
{
	const char *classname;
	RemovedKind kind;
};

#define TF_REMOVED_HL_CLASSNAMES( X ) \
	X( weapon_crowbar, HLWeapon )     X( weapon_9mmhandgun, HLWeapon ) X( weapon_glock, HLWeapon ) \
	X( weapon_357, HLWeapon )         X( weapon_python, HLWeapon )     X( weapon_9mmAR, HLWeapon ) \
	X( weapon_mp5, HLWeapon )         X( weapon_shotgun, HLWeapon )    X( weapon_crossbow, HLWeapon ) \
	X( weapon_rpg, HLWeapon )         X( weapon_gauss, HLWeapon )      X( weapon_egon, HLWeapon ) \
	X( weapon_hornetgun, HLWeapon )   X( weapon_handgrenade, HLWeapon ) X( weapon_satchel, HLWeapon ) \
	X( weapon_tripmine, HLWeapon )    X( weapon_snark, HLWeapon ) \
	X( ammo_9mmclip, HLAmmo )   X( ammo_glockclip, HLAmmo )  X( ammo_9mmAR, HLAmmo )    X( ammo_mp5clip, HLAmmo ) \
	X( ammo_9mmbox, HLAmmo )    X( ammo_ARgrenades, HLAmmo ) X( ammo_mp5grenades, HLAmmo ) X( ammo_357, HLAmmo ) \
	X( ammo_buckshot, HLAmmo )  X( ammo_crossbow, HLAmmo )   X( ammo_rpgclip, HLAmmo )  X( ammo_gaussclip, HLAmmo ) \
	X( ammo_egonclip, HLAmmo ) \
	X( item_suit, HEVItem )     X( item_battery, HEVItem )

// P11l: classnames that are refused at spawn but whose classes keep their own LINK_ENTITY_TO_CLASS (the monster, item and
// grenade sources stay compiled, so bringing a group back is a setting and not a code change). This list is NEVER exported
// by the tombstone class: it only feeds the filter. 68 rows: 56 NPCs, 8 items, 3 grenades, 1 voice.
#define TF_FILTERED_HL_CLASSNAMES( X ) \
	X( monster_alien_controller, HLNpc ) X( monster_alien_grunt, HLNpc ) X( monster_alien_slave, HLNpc ) X( monster_apache, HLNpc ) \
	X( monster_babycrab, HLNpc ) X( monster_barnacle, HLNpc ) X( monster_barney, HLNpc ) X( monster_barney_dead, HLNpc ) \
	X( monster_bigmomma, HLNpc ) X( monster_bloater, HLNpc ) X( monster_bullchicken, HLNpc ) X( monster_bullsquid, HLNpc ) \
	X( monster_cockroach, HLNpc ) X( monster_flyer, HLNpc ) X( monster_flyer_flock, HLNpc ) X( monster_gargantua, HLNpc ) \
	X( monster_gman, HLNpc ) X( monster_grunt_repel, HLNpc ) X( monster_headcrab, HLNpc ) X( monster_hgrunt_dead, HLNpc ) \
	X( monster_houndeye, HLNpc ) X( monster_human_assassin, HLNpc ) X( monster_human_grunt, HLNpc ) X( monster_ichthyosaur, HLNpc ) \
	X( monster_leech, HLNpc ) X( monster_miniturret, HLNpc ) X( monster_nihilanth, HLNpc ) X( monster_osprey, HLNpc ) \
	X( monster_rat, HLNpc ) X( monster_scientist, HLNpc ) X( monster_scientist_dead, HLNpc ) X( monster_sentry, HLNpc ) \
	X( monster_sitting_scientist, HLNpc ) X( monster_tentacle, HLNpc ) X( monster_turret, HLNpc ) X( monster_vortigaunt, HLNpc ) \
	X( monster_zombie, HLNpc ) X( my_monster, HLNpc ) \
	X( xen_hair, HLNpc ) X( xen_hull, HLNpc ) X( xen_plantlight, HLNpc ) X( xen_spore_large, HLNpc ) \
	X( xen_spore_medium, HLNpc ) X( xen_spore_small, HLNpc ) X( xen_tree, HLNpc ) X( xen_ttrigger, HLNpc ) \
	X( hornet, HLNpc ) X( controller_energy_ball, HLNpc ) X( controller_head_ball, HLNpc ) X( nihilanth_energy_ball, HLNpc ) \
	X( bmortar, HLNpc ) X( squidspit, HLNpc ) X( garg_stomp, HLNpc ) X( hvr_rocket, HLNpc ) \
	X( streak_spiral, HLNpc ) X( info_bigmomma, HLNpc ) \
	X( item_healthkit, HLItem ) X( item_antidote, HLItem ) X( item_security, HLItem ) X( item_longjump, HLItem ) \
	X( item_airtank, HLItem ) X( item_sodacan, HLItem ) X( env_beverage, HLItem ) X( world_items, HLItem ) \
	X( monster_snark, HLGrenade ) X( monster_tripmine, HLGrenade ) X( grenade, HLGrenade ) \
	X( speaker, HLVoice )

// nullptr = keep the entity. The match is case-insensitive, as the engine matches classnames. Find searches the tombstone
// list ONLY (its P11a/P11b callers and tests rely on that); FindAny searches both lists. Neither honours tf_hl_allow: use Blocks().
const RemovedClass *Find( const char *classname );
const RemovedClass *FindAny( const char *classname );	// P11l: tombstone list, then the filter-only list
int Count( void );				// rows in the tombstone list (32; unchanged by P11l)
const RemovedClass *At( int index );		// tombstone row by index (nullptr when out of range), for the self-test
int FilteredCount( void );			// P11l: rows in the filter-only list (68)
const RemovedClass *FilteredAt( int index );	// nullptr when out of range

// P11l: restorable groups. Only the filter-only kinds (npcs, items, grenades, voice) can be brought back.
bool IsRestorable( RemovedKind kind );
const char *GroupName( RemovedKind kind );	// "weapons", "ammo", "hev", "npcs", "items", "grenades", "voice"; "" if out of range
// "npcs items" / "npcs,grenades" / "all": case-insensitive, separators are space , ;. Unknown and non-restorable names are
// ignored and counted in *unknown. The result is a bit mask: bit (1 << kind) per allowed group.
unsigned ParseAllowList( const char *list, int *unknown = nullptr );
// The row that must be refused for this classname, or nullptr. Tombstone kinds are always refused; the filter-only kinds are
// refused unless their bit is set in allowMask.
const RemovedClass *Blocks( const char *classname, unsigned allowMask );

// per-map counters (reset in ServerActivate and at world spawn)
void NoteRemoved( RemovedKind kind );		// an out-of-range kind is ignored
void ResetCounters( void );
int RemovedCount( RemovedKind kind );		// 0 for an out-of-range kind
int RemovedTotal( void );


// P15b (design 3.5): bomb sites outside bomb defuse. func_bomb_target and info_bomb_target are bomb-site classes at any time; the
// map-placed weapon_c4 only while the map entities load (a run-time "give c4" is not a map entity). Separate from the P11a lists:
// these classes keep their own LINK_ENTITY_TO_CLASS. Case-insensitive; func_buyzone, the hostage / VIP / escape classes,
// info_map_parameters and info_tf_objective are NOT bomb sites.
bool IsBombSiteClass( const char *classname, bool mapLoading );
// true = refuse the entity: it is a bomb-site class and the mode does not keep bomb sites
bool ShouldRemove( const char *classname, bool keepsBombSites, bool mapLoading );
// true from world spawn until ServerActivate (map entities are loading)
bool LoadingMapEntities( void );
void SetLoadingMapEntities( bool loading );
enum class BombSiteKind { FuncBombTarget = 0, InfoBombTarget = 1, WeaponC4 = 2 };
void NoteBombSiteRemoved( const char *classname );	// counts by class; other names are ignored
int BombSiteRemoved( BombSiteKind kind );		// per-map counter, reset with ResetCounters()

}
