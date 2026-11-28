# Tactical Force fork notes

This is the `redplane` fork of [SNMetamorph/PrimeXT](https://github.com/SNMetamorph/PrimeXT) used as the
game code of the Tactical Force mod (repository `redplane/tactical-force`, submodule `game/primext`).

- Upstream base: `64fe05d5bd7408fa018eb1bfa5ea0795882421c0` (master, 2026-10-16). Remote `upstream`.
- Engine: stock, unmodified Xash3D FWGS (pinned in the Tactical Force repository).
- Changes on top of upstream are limited to build fixes and, later, backported bug fixes. Each commit
  is small so it can be offered upstream.

## Build fixes

| Change | Why |
|---|---|
| `vcpkg-overlay/ports/physx` + `vcpkg-configuration.json` | The vcpkg `physx` 4.1.2#6 port downloads three PhysX patches from GitHub whose bytes changed (hash mismatch). The port is vendored with the patches stored locally (the files in the port directory have `-text` so line endings stay intact). |
| `/dynamicdeopt` only on 64-bit | MSVC rejects it for x86 (`LNK1246`). |
| optional `.pdb` install | Release builds produce no `.pdb`; install used to fail. |

## Backported bug fixes (tf-base-2)

33 fixes from `FWGS/hlsdk-portable` (and one original fix) are applied on top of `tf-base-1`, one commit
each. Every commit carries `Backport-of: FWGS/hlsdk-portable@<sha>` (or `Original-fix:`) and a
`Priority:` trailer. List them with `git log --grep Backport-of tf-base-1..tf-base-2`.

Not ported by decision: the corpse-angle change and the HL25 movement code (gameplay changes).
Skipped as not applicable: `c2bd17f9` (death notice order; PrimeXT has no vehicle killer resolution).

`tf_test_usermsg <motd|textmsg|weaponlist|hudmsg|saytext> <client#>` is a server console command that
sends oversized or out-of-range user messages to a client. It exists only when `TF_DEV_TESTS` is
defined (e.g. `CXXFLAGS=-DTF_DEV_TESTS` at first configure) and is never in a normal build.

## Minimap (P9, tf-base-3)

A circular, rotating HUD minimap in the top-left corner, generated automatically from the loaded BSP
(no overview TGA, no spectator capture).

- **Bake** (`client/render/gl_minimap.{h,cpp}`): the world is rendered top-down through the existing
  `RP_DRAW_OVERVIEW` path with its own ortho parameters (new pass flag `RP_MINIMAPVIEW`) into an RGBA8 +
  depth target, once per map after the lightstyles are animated. Sky, water, translucent surfaces and models
  are skipped. Height bands (`tf_minimap_slice_*`) are baked per player height, stylised by
  `game_dir/glsl/common/minimap_compose_{vp,fp}.glsl` and kept in an LRU cache (`tf_minimap_cache`).
- **HUD** (`client/hud_minimap.cpp`): a TriAPI textured fan (the rim vertices carry the UV rotation), rim,
  N/E/S/W, player arrow, view cone, teammate dots, spotted enemy diamonds, A/B objective badges, markers
  pinned to the rim when out of range. There is no text label under the disc.
- **Markers** (`client/minimap_markers.{h,cpp}`): objectives (`func_bomb_target`, `info_bomb_target`,
  `info_tf_objective`, key `label`) are read from the BSP entity lump on the client.
- **Radar** (`server/tf_radar.{h,cpp}`): user message `TFRadar` (unreliable, `tf_radar_hz` per second):
  `BYTE count (0..64)`, then per entry `SHORT entindex, BYTE flags (1 teammate, 2 spotted enemy, 4 monster),
  SHORT x, y, z`. Each message is the complete list. Spotted = inside the view cone of the client or a
  teammate (`tf_radar_fov`) with a clear line of sight. `func_bomb_target`, `info_bomb_target`,
  `info_tf_objective` are inert server classes (no game logic).
- **Cvars** (client, archived): `tf_minimap`, `tf_minimap_size`, `tf_minimap_zoom`, `tf_minimap_rotate`,
  `tf_minimap_alpha`, `tf_minimap_texel`, `tf_minimap_slice_step/above/below`, `tf_minimap_cache`,
  `tf_minimap_debug` (1 logs, 2 shows the unsliced pass). Server: `tf_radar`, `tf_radar_hz`, `tf_radar_fov`.
  Commands: `tf_minimap_rebake`, `tf_minimap_dump` (writes `minimap_dump/<map>_full.tga` and the current slice).
- `gl_renderer 0` hands rendering to the engine: the minimap is hidden (one `Minimap: disabled` log line).
- With `TF_DEV_TESTS`: `tf_minimap_selftest` (client) and `tf_test_radar <client#> <teammate_far|enemy|oversize|truncated|clear>`.

## Half-Life weapons removed (P11a)

The 14 Half-Life player weapons (crowbar, 9mm handgun, .357, MP5, shotgun, crossbow, RPG, gauss, egon, hornet
gun, hand grenade, satchel, tripmine, snark), their ammo pickups, their client fire events and their
prediction contexts are gone. Weapon IDs 1-4 and 6-15 and the HL ammo IDs 1-12 are **not reused**.

- **Map filter** (`game_shared/weapons/tf_map_filter.{h,cpp}`, `server/entities/tf_removed_item.cpp`): the list
  `TF_REMOVED_HL_CLASSNAMES` (17 weapon and 13 ammo classnames, matched case-insensitively) drives both the
  exports (every name maps to the tombstone class `CTFRemovedItem`) and the filter at the top of
  `DispatchSpawn`, which counts the entity, removes it (`FL_KILLME`) and returns -1. The filter works for map
  entities and for run-time creation (`give`, `game_player_equip`, `CBaseEntity::Create`). To remove another
  class, add one `X( classname, Kind )` row: nothing else changes.
- **Log:** `ServerActivate` prints one line per map at `developer 1`: `TF map filter: removed N Half-Life
  entities (W weapons, A ammo, H HEV items)`. `developer 2` also prints `removed <classname> at (x y z)` per
  entity. The counters restart at each world spawn.
- **Kept (not on the list):** `monster_tripmine`, `monster_snark`, `func_tankrocket`, `rpg_rocket` (it now flies
  straight: there is no launcher and no laser guidance), `weaponbox`, `cycler_weapon`, `weapon_question`, every
  NPC. NPCs (Barney, human grunt, alien grunt) drop nothing.
- **Accuracy:** `tf_accuracy::GetProfile` has an empty registry (one `{0, nullptr}` sentinel row) until P11c. The
  CS profiles of the old weapons live only in `client/tf_accuracy_selftest.cpp` as test fixtures.
- With `TF_DEV_TESTS`: `tf_weapons_selftest` (client) checks the filter list.

## HEV suit removed (P11b)

There is no suit: `WEAPON_SUIT` is gone (weapon bit 63 is reserved, do not reuse it). Every player spawns with 100
health and 0 armour, and the HUD, weapon selection and flashlight work from the first frame.

- `item_suit` and `item_battery` are two `HEVItem` rows of the P11a map-filter list: refused at map load and at run
  time, counted under "HEV items" in the developer log. Their classes were deleted.
- All HEV voice is gone (`SetSuitUpdate`, the playlist, the `EMIT_*_SUIT` helpers, the death flatline).
- The `Battery` user message is no longer registered or sent, and the client armour HUD (`CHudBattery`) is removed.
- `func_recharge` stays in maps but only plays its deny sound. `func_healthcharger` and `item_healthkit` heal
  anyone. `item_longjump`, `item_antidote`, `item_security` and `item_generic` work with no suit
  (`SF_ONLY_IF_IN_SUIT` is ignored).
- The "start with suit" flag on spawn points and "remove suit" on `player_weaponstrip` are ignored.
  `RemoveAllItems( BOOL removeCycler )` has no suit parameter.
- The geiger counter still clicks near radiation (an environmental cue, not HEV voice). Impulse 101 gives nothing yet
  (P11c adds the loadout).

## Licence

PrimeXT has no top-level LICENSE file; files carry their own headers (Valve HLSDK licence and GPLv3+).
See upstream. The licence texts shipped with Tactical Force are added by the Tactical Force repository.
