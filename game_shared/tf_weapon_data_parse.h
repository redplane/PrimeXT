/*
tf_weapon_data_parse.h - Tactical Force P13l / P15az.6: the pure parsers of the per-weapon and per-player-model data files (no engine calls, compiled into both DLLs)
The client loads the files through the engine filesystem (client/tf_weapon_data.h); the server (tf_shield_server) reads the shield's back row and the player-model correction with the same parsers.

Schema version 1: { "version": 1, "class": "weapon_mp7", "backWeapon": { "slots": [ { "slot": 0, "origin": [x, y, z], "angles": [p, y, r] } ] } }
Unknown keys are ignored everywhere; a newer version is read for the known keys with a warning.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include <stddef.h>

namespace tf_weapon_data
{
constexpr int kVersion = 1;

struct BackSlot { int slot; float origin[3]; float angles[3]; };
struct WeaponData { int version; char className[64]; int slotCount; BackSlot slots[2]; };
struct ParseResult { bool ok; bool newerVersion; char error[160]; };

// Pure: parses `length` bytes of JSON for the weapon class `expectedClass` (case-insensitive). On failure `error` says why and `out` is not meant to be used.
ParseResult Parse( const char *json, size_t length, const char *expectedClass, WeaponData &out );

// P13p: the optional top-level "ground" row: { "origin": [x, y, z], "angles": [p, y, r] } = where the p_ model lies when the weapon is on the floor (the item frame).
// A file may hold only version, class and ground (the pistols have no backWeapon).
struct GroundData { int version; char className[64]; bool hasGround; float origin[3]; float angles[3]; };
// Pure: ok = a JSON object with a version >= 1 and the expected class; a "ground" that is present but malformed makes ok false with the reason; hasGround is false when it is absent.
ParseResult ParseGround( const char *json, size_t length, const char *expectedClass, GroundData &out );

// P15c: the per-player-model back-weapon correction, data/players/<model key>.json (only sas.mdl, the Special Force model, has one): { "version": 1, "model": "sas",
// "backCorrection": { "origin": [x, y, z], "angles": [p, y, r] } } in the anchor (Bomb) frame, applied before every weapon's own row (one pair per model, never per weapon).
struct PlayerCorrection { int version; char model[32]; float origin[3]; float angles[3]; };
// Pure: ok = a JSON object with a version >= 1, the expected model key (case-insensitive) and a well-formed backCorrection.
ParseResult ParsePlayerCorrection( const char *json, size_t length, const char *expectedModel, PlayerCorrection &out );

// P15db.4: the optional top-level "mounts" row of a gun that takes an attachment: where the ACOG sits on the gun's scope_mount bone, in that bone's frame (units and degrees), once for
// the first person view model ("view") and once for every third person model ("player": in hand, on the back, on the floor):
// "mounts": { "scope": { "view": { "origin": [x, y, z], "angles": [p, y, r] }, "player": { ... } } }. A missing row = zero (exactly on the bone).
// P15de.1: one pair per optic, keyed by the item token, with an optional uniform "scale" (default 1, 0.05..4):
// "mounts": { "scope": { "acog": { "view": { "origin": [..], "angles": [..], "scale": 1.0 }, "player": { .. } }, "8x": { .. } } }.
// The P15db form ("scope": { "view": .., "player": .. }) is still read, as the ACOG's rows.
struct MountRow { float origin[3]; float angles[3]; float scale; };
struct MountItemRows { bool has; bool hasView, hasPlayer; MountRow view, player; };
constexpr int kMountItems = 4;		// indexed by tf_weapon_attach::ItemId (2 bits)
struct MountsData { int version; char className[64]; bool hasScope; MountItemRows item[kMountItems]; };
// Pure: ok = a JSON object with a version >= 1 and the expected class; a "mounts.scope" that is present but malformed (or names an unknown optic) makes ok false with
// the reason; hasScope is false when it is absent. A row without "scale" has scale 1.
ParseResult ParseMounts( const char *json, size_t length, const char *expectedClass, MountsData &out );
}
