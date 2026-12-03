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
defined (the test build, see "Test build and real game (P14e)") and is never in the real game.

## Minimap (P9, tf-base-3)

A circular, rotating HUD minimap in the top-left corner, generated automatically from the loaded BSP
(no overview TGA, no spectator capture).

- **Bake** (`client/render/gl_minimap.{h,cpp}`): the world is rendered top-down through the existing
  `RP_DRAW_OVERVIEW` path with its own ortho parameters (new pass flag `RP_MINIMAPVIEW`) into an RGBA8 +
  depth target, once per map after the lightstyles are animated. Sky, water, translucent surfaces and models
  are skipped. Height bands (`tf_minimap_slice_*`) are baked per player height, stylised by
  `game_dir/glsl/common/minimap_compose_{vp,fp}.glsl` and kept in an LRU cache (`tf_minimap_cache`).
- **HUD** (`client/hud_minimap.cpp`): a TriAPI textured fan (the rim vertices carry the UV rotation), rim,
  player arrow, view cone, teammate dots, spotted enemy diamonds, A/B objective badges, markers
  pinned to the rim when out of range. There is no text label under the disc. (P12b, 2026-11-29: no compass letters on the rim.)
- **Radar look (P14s, 2026-12-02).** The disc has an opaque background (`MinimapMath::kRadarBgR/G/B` = 10/15/23, alpha 255) under the map picture, so nothing behind the HUD shows through; `tf_minimap_alpha` only fades the map image over it. The rim is one ring, `BorderWidth( screenH )` px wide, drawn from the disc edge outwards (the radar grows outward by the border width and keeps its 16 px margin), with a soft outer edge. **P14u (2026-12-02) changed the ring look:** a plain vertical grey gradient 200 at the top to 128 at the bottom (`MinimapMath::kRingRamp`, through the shared `hud_style::GradientGrey( t, ramp )`; the HP/Ammo panels keep their 96 -> 32 ramp at 60 %), 45 % opaque (`kRingOpacity`; the background disc stays opaque), 4.8 px at 1080 lines (`kBorderAt1080`; 4 px at 1600x900, 3 at 720, 5 at 1080, 6 at 1440; the human asked for about 3 px on 2026-12-02, then chose 4 px after trying it live; P14s was 10 px at 1080), never under 2 px; the outer feather is 1.2 px but at most 40 % of the ring width (`kRingFeatherFrac`). The ring starts exactly at the disc edge (`kBorderOverlapPx` 0) and shares the disc's rim vertices, so there is no seam and nothing dark lies under the translucent ring. The 45 % is in the ring texture alpha (`*minimap_ring`, outer-edge feather only), not in the vertex colour, because the TriAPI never passes vertex alpha to GL. No rim ticks, outline or bevel. Layout and style are the pure functions `MinimapMath::Diameter/BorderWidth/Layout/BorderGreyAt/RingProfileAlpha`. Both builds log `TFMINIMAP style diameter=... border=... ringInner=... ringOuter=... centre=... bg=r,g,b grey=200..128 alpha=45 screen=WxH` when the layout or the ring style changes.
- **Badge letter centring (P14t, 2026-12-02).** The letter of every objective badge (bomb sites A/B, `info_tf_objective` letters) is centred on its visible pixels, not on the font character cell. `client/hud_font_metrics.{h,cpp}` reads the same font file the engine draws the HUD with (`creditsfont_<con_charset>.fnt`, else `gfx/creditsfont.fnt`; accepted only when its 256 advances and row height equal the engine's `charWidths` / `iCharHeight` at `hud_fontscale`), finds the ink bounding box of the glyph (texels with brightness >= 64, palette index 255 transparent) and draws the letter at the rounded position that puts the ink centre closest to the badge centre; the badge circles (and the height chevron, which keeps its offset from the circle) are then moved by at most half a pixel onto the exact ink centre, so the letter is centred exactly at every resolution and `hud_fontscale`. If the font cannot be read or matched the letter is centred on its character cell (rounded) and `TFMINIMAP badge font unreadable or unmatched` is logged. Both builds log `TFMINIMAP badge font <file> matched <0|1> scale <s> A ink ... B ink ...` once per video mode. The height arrow is unchanged for every marker.
- **Markers** (`client/minimap_markers.{h,cpp}`): objectives (`func_bomb_target`, `info_bomb_target`,
  `info_tf_objective`, key `label`) are read from the BSP entity lump on the client.
- **Radar** (`server/tf_radar.{h,cpp}`): user message `TFRadar` (unreliable, `tf_radar_hz` per second):
  `BYTE count (0..64)`, then per entry `SHORT entindex, BYTE flags (1 teammate, 2 spotted enemy, 4 monster),
  SHORT x, y, z`. Each message is the complete list. Spotted = inside the view cone of the client or a
  teammate (`tf_radar_fov`) with a clear line of sight. `func_bomb_target`, `info_bomb_target`,
  `info_tf_objective` are inert server classes (no game logic). **P15b:** the bomb-site badges (`func_bomb_target`, `info_bomb_target`) are drawn only in bomb defuse
  (see "Game modes (P15b)"); `info_tf_objective` badges always.
- **Cvars** (client, archived): `tf_minimap`, `tf_minimap_size`, `tf_minimap_zoom`, `tf_minimap_rotate`,
  `tf_minimap_alpha`, `tf_minimap_texel`, `tf_minimap_slice_step/above/below`, `tf_minimap_cache`,
  `tf_minimap_debug` (1 logs, 2 shows the unsliced pass). Server: `tf_radar`, `tf_radar_hz`, `tf_radar_fov`.
  Commands: `tf_minimap_rebake`, `tf_minimap_dump` (writes `minimap_dump/<map>_full.tga` and the current slice).
- `gl_renderer 0` hands rendering to the engine: the minimap is hidden (one `Minimap: disabled` log line).
- With `TF_DEV_TESTS`: `tf_dev_radar_border <px>` (0 = the constant rule), `tf_dev_radar_bg "<r> <g> <b>"` (empty = the constant) and `tf_dev_radar_grey "<top> <bottom> [alpha%]"` (empty = the constants; greys clamped 0..255, alpha 0..100, bad input ignored; P14u) tune the radar border width, background colour and ring greys/opacity live (P14s, P14u), `tf_minimap_selftest` (client) and `tf_test_radar <client#> <teammate_far|enemy|oversize|truncated|clear>`.

## Half-Life weapons removed (P11a)

The 14 Half-Life player weapons (crowbar, 9mm handgun, .357, MP5, shotgun, crossbow, RPG, gauss, egon, hornet
gun, hand grenade, satchel, tripmine, snark), their ammo pickups, their client fire events and their
prediction contexts are gone. Weapon IDs 1-4 and 6-15 and the HL ammo IDs 1-12 are **not reused**.

- **Map filter** (`game_shared/weapons/tf_map_filter.{h,cpp}`, `server/entities/tf_removed_item.cpp`): the list
  `TF_REMOVED_HL_CLASSNAMES` (17 weapon and 13 ammo classnames, matched case-insensitively) drives both the
  exports (every name maps to the tombstone class `CTFRemovedItem`) and the filter at the top of
  `DispatchSpawn`, which counts the entity, removes it (`FL_KILLME`) and returns -1. The filter works for map
  entities and for run-time creation (`give`, `game_player_equip`, `CBaseEntity::Create`). To remove another
  class, add one `X( classname, Kind )` row: nothing else changes. P15b adds a second, mode-dependent check to the same place
  (the bomb-site classes outside bomb defuse, "Game modes (P15b)").
- **Log:** `ServerActivate` prints one line per map at `developer 1`: `TF map filter: removed N Half-Life
  entities (W weapons, A ammo, H HEV items)`. `developer 2` also prints `removed <classname> at (x y z)` per
  entity. The counters restart at each world spawn.
- **Kept (not on the list):** `monster_tripmine`, `monster_snark`, `func_tankrocket`, `rpg_rocket` (it now flies
  straight: there is no launcher and no laser guidance), `weaponbox`, `cycler_weapon`, `weapon_question` (P13f: no longer a registered entity name, so it is not in the `give` list; a map entity cannot use it), every
  NPC. NPCs (Barney, human grunt, alien grunt) drop nothing.
- **Accuracy:** `tf_accuracy::GetProfile` has an empty registry (one `{0, nullptr}` sentinel row) until P11c. The
  CS profiles of the old weapons live only in `client/tf_accuracy_selftest.cpp` as test fixtures.
- With `TF_DEV_TESTS`: `tf_weapons_selftest` (client) checks the filter list.

## HEV suit removed (P11b)

There is no suit: `WEAPON_SUIT` is gone (weapon bit 63 is reserved, do not reuse it). Every player spawns with 100
health and 0 armour, and the HUD and weapon selection work from the first frame.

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

## HK USP and the .45 ACP ammo type (P11c)

`weapon_hkusp` (id 16, Secondary slot, key 2) follows the CS 1.6 unsilenced USP: semi-automatic (one shot per press,
`m_fTriggerLatched` networked in `weapon_data_t.iuser2`; P12i: Semi firing mode, a reload waits for the shoot animation), at most one shot per 0.15 s, 12 round magazine, reload 2.7 s,
deploy 0.75 s, no holster animation, no silencer and no secondary fire. Damage 34 with the CS range modifier 0.79 per
500 units (`tf_ballistics`, truncated like CS), max range 4096, no wall penetration; hits on players use the CS hitgroup
multipliers (head x4, stomach x1.25, legs x0.75). Each shot kicks the view up 2 degrees. Spread and recovery come from the
P10a Pistol profile `kUSP`. Every number is cited `[RGD] file:line` (ReGameDLL_CS `1f16a7f2`) in `hk_usp.cpp`,
`tf_accuracy.cpp`, `tf_ballistics.cpp` and `tf_ammo.cpp`.

- **Spawn loadout** (`tf_loadout`): every spawn gives the USP, 12 loaded and 100 in reserve (P12m: HKUSP_DEFAULT_CARRY 100), in SP and MP (impulse 101 too).
- **Ammo as data** (`game_shared/weapons/tf_ammo.{h,cpp}`): one row per type with a fixed ID (16 for `45acp`; the old HL ids
  are never reused), carry limit (100), pickup class (`ammo_45acp`, 12 rounds, stays on the ground when full), model,
  sound and HUD icon. `AmmoInfoArray` is filled from the table (`RegisterTFAmmoTypes`), `AddAmmoNameToAmmoRegistry` only
  checks, and `MaxAmmoCarry` reads the table. A weapon that shares an ammo type needs no new ammo code.
- **Asset convention** (`tf_weapon_assets.h`, see `CLAUDE.md`): `models/weapons/<code>/{v,p,w}_<code>.mdl`,
  `sound/weapons/<code>/<code>.wav`, `sprites/weapons/<code>/<role>_<code>.spr`, `models/ammo/<ammo>/w_<ammo>.mdl`.
  The USP's models, sounds and HUD sprites are third-party or Valve-derived and are **not committed**:
  `scripts\import-dev-assets.bat` in the `hl` repository copies and renames them into a dev install after checking SHA-256.
- **Dev logs** (`developer 2`): `TFSHOT fire clip=N`, `TFSHOT dry click`, `TFSHOT hit <class> hitgroup distance damage`,
  `TFSHOT punch`, `TF ammo pickup: ...`, `TF ammo registry: <name> at index <n>`.
- With `TF_DEV_TESTS`: `tf_accuracy_selftest` (USP cases) and `tf_weapons_selftest` (ammo table, ballistics, loadout,
  path macros, semi-auto latch).

## Drop, pick-up and one weapon per slot (P11d)

- **G = `drop`.** `kb_def.lst` / `kb_act.lst` carry `g` = `drop`. On the first redraw of a game start the client binds G to
  `drop` only if `Key_LookupBinding( "drop" )` is empty, so a player who bound `drop` elsewhere keeps that key. `drop` drops the
  active weapon (`drop <classname>` drops a named one) in SP and MP, forward at 400 u/s, with its loaded rounds only (P12m: the reserve stays with the player; a player may hold reserve ammo and no weapon). It does nothing when dead, spectating, observing, at intermission, or with no weapon. When no weapon
  is left the server sends `CurWeapon 0 0 0` so the HUD ammo counter, ammo icon and crosshair hide (before P11d the console
  `drop` in MP left them on screen).
- **Slot rules are data** (`tf_loadout`): Primary 1, Secondary 1, Melee 1 (not droppable), Grenade 4 (not droppable), Equipment 1.
  The slot is `ItemInfo::iSlot` (HUD key minus one), not the server item-list index. `CGameRules::CanHavePlayerItem` refuses a
  weapon whose slot is full (map items, `give`, loadout); `CWeaponBox::Touch` leaves a box intact, ammo included, when the player
  can take none of its weapons, takes what fits, gives only the ammo that fits (measured by before/after counts) and keeps the rest.
- **Boxes** show the weapon's own world model (`CBasePlayerItem::m_iszWorldModel`, saved at `FallInit`). `weaponbox` is always
  precached. SP boxes stay and are saved in save games.
- **MP death:** every weapon whose slot rule has `dropOnDeath` (primary, then secondary) goes into its own box, side by side; the
  box holds the weapon with its loaded rounds only (P12m); the dead player's reserve is lost, the respawn gives the loadout. SP is unchanged.
- **`tf_weapon_staytime`** (server, default 300): seconds a dropped weapon stays in MP. Clamped by `ClampStayTime`: negative and
  0 mean never expire (no think is set), above 3600 becomes 3600.
- **Re-pick delay (P14z2):** the player who dropped a box cannot take it back for `tf_loadout::kDropRepickDelay` (1.0 s); every other
  player can take it at once, and the dropper can once the second is over. `TF_PackWeaponInBox` stamps `CWeaponBox::m_flDropperNoTakeUntil`
  (saved) on every box it makes, so the G drop, the give-replace swap drop and the multiplayer death drop all get it; `CWeaponBox::Touch`
  compares the toucher with `pev->owner` through `tf_loadout::MayTakeDroppedBox`. The same code runs in single-player and multiplayer.
  Why: a box thrown against a wall, or dropped on the spot, lands inside the dropper's hull and the touch gave the weapon straight back.
- **Dev only (`TF_DEV_TESTS`)**: `weapon_tf_devprimary` (id 30, Primary slot, same models as the USP), server commands
  `tf_test_tp`, `tf_test_give`, `tf_test_ammo`, `tf_test_kill`, `tf_test_drop`, `tf_test_nextweapon` and `tf_test_droprepick <client#> [setup|tobox|strip|report|touch]` (P14z2). None is in a release build.
- Developer 2 logs: `TFDROP ...` lines (drops, box taken, slot refused, box expired).

## Bullet tracer from the muzzle (P11e)

The HK USP tracer used to start from a fixed point 6 units to the **left** of the eye (`GameEventUtils::CreateTracer`: `right * -6`,
world `-4`, `forward * 10`) and was about 480 units long, because `R_TracerEffect` uses the engine tracer cvars (speed 6000 x length
0.8 x 0.1 s). Now `FireBullet` builds the tracer itself with `R_UserTracerParticle` (no engine cvars, no random offset):

- **Start:** the muzzle the player sees, plus `tf_tracer_offset` units along the line to the impact point. First person: the
  view model's attachment 0, stored relative to the rendered view in `StudioCalcAttachments` and rebuilt from the current eye and
  axes by the event (so it does not lag during a fast turn; it follows the mirrored view model and `cl_viewmodel_fov`). Other players and
  third person: the weapon (`p_`) model's attachment 0, computed after the bone merge (`R_StudioGetWeaponMuzzle`). If that was not
  drawn in the last 2 frames: a fixed point near the shooter's right hand (eye + 4 to the true right, -4 up, +16 forward), for every shooter, the local player included (before P11g it was on the left for other players: `GetRight()` is the left).
- **End:** the impact point (the decal point). The streak front never passes it (`lengthFactor <= 1`). No tracer when the impact is
  closer than the offset + 16 units.
- **Asset convention (OQ-E4):** in `v_` / `p_` models attachment 0 is the muzzle and attachment 1 the shell ejection.
- **Asset convention (P11g):** `v_` models must use Counter-Strike handedness (they are always mirrored, see below).
- **Cvars** (client; the first three are saved): `tf_tracer_offset` (default 32, 0..256), `tf_tracer_length` (default 64, 8..600
  and at most speed * 0.1), `tf_tracer_speed` (default 6000, 1000..20000), `tf_tracer_debug` (1 prints one `TFTRACER` line per
  tracer: source `viewmodel` / `weaponmodel` / `eye`, eye, muzzle, start, impact, offset, life, length, factor, and the muzzle
  ages). Out-of-range values are clamped; a non-numeric value uses the default.
- The tracer counter is per shooter. Pure math is in `client/tracer_math.h` (self-tested in `tf_weapons_selftest`).

## Round in the chamber (P11f)

`CBaseWeaponContext` has a read-only per-weapon flag: `protected: const bool m_fCanChamberRound`, set once by the constructor
(default `tf_reload::kDefaultCanChamberRound` = false), with a public `CanChamberRound()` and a forwarding
`CBasePlayerWeapon::CanChamberRound()`. The flag lives in the shared context so the server and client prediction use the same value.
The HK USP sets `HKUSP_CHAMBER` = true, a **deliberate deviation from CS 1.6** (CS has no chambered round).

- Reload arithmetic is `game_shared/weapons/tf_reload.h` (pure): with a chamber and at least 1 round loaded the target is
  magazine + 1 (USP: 13), from empty it is the magazine size (12); a reload adds `clamp( target - clip, 0, reserve )` and starts
  only if that is at least 1. `DefaultReload` (start) and the `ItemPostFrame` completion use the same function.
- Examples (USP): 5 + 30 gives 13 + 22; 12 + 30 gives 13 + 29; 0 + 30 gives 12 + 18; 5 + 3 gives 8 + 0; 13 loaded does not reload.
- A fresh weapon (loadout, `give`, map) still has the magazine size (12). Reload animation and time (2.7 s) are the same for every reload.
- **The clip may be `iMaxClip() + 1` for a chamber weapon**; `iMaxClip()` stays the magazine size.
- Developer 2 logs: `TFRELOAD start clip= reserve= target= load=` and `TFRELOAD done clip= reserve=` (server side).

## View model always mirrored (P11g)

- The first-person view model is always drawn mirrored (the former `cl_righthand 1` path, `tf_viewmodel::kMirrored` in
  `client/render/tf_viewmodel_hand.h`). The Counter-Strike `v_` models are made for the other hand; the mirror puts them on the right.
- **`cl_righthand` is removed.** The game does not register it, it is not saved to `config.cfg` and is in no menu. Typing
  `cl_righthand 0` changes nothing ("Unknown command"); `set cl_righthand 0` only creates an unused user cvar.
- An old `config.cfg` that still has `cl_righthand "0"` is harmless: one `Unknown command "cl_righthand"` warning at the first start,
  and the line is gone after the next config save.
- The muzzle flash and the tracer start (attachment 0) follow the mirrored bones. Shells come from a fixed origin 4 units to the true right of the shooter (`matrix3x3::GetRight()` is the Quake +Y axis, the shooter's left, so the event negates it).
  Other players' `p_` models and the local player in third person are not mirrored.
- **Asset rule:** `v_` models must use Counter-Strike handedness (they are always mirrored). A model made for the Half-Life hand shows on the left.
- Known limit: with `gl_renderer 0` (the engine's own renderer, a debug fallback) the view model is not mirrored.

## Licence

PrimeXT has no top-level LICENSE file; files carry their own headers (Valve HLSDK licence and GPLv3+).
See upstream. The licence texts shipped with Tactical Force are added by the Tactical Force repository.

## Weapons that eject shells (P11h)

`CBaseWeaponContext` has a read-only per-weapon flag: `protected: const bool m_fEjectsShells`, set once by the constructor
(third parameter, default `tf_shells::kDefaultEjectsShells` = true), with a public `EjectsShells()` and a forwarding
`CBasePlayerWeapon::EjectsShells()`. The flag lives in the shared context so the server and client prediction agree.
The HK USP sets `HKUSP_EJECTS_SHELLS` = true. A weapon that ejects no shell (a revolver) passes false.

- **`bparam2` is reserved.** Every fire event is played with `CBaseWeaponContext::PlaybackFireEvent()`, which writes the
  flag into `event_args_t.bparam2` (1 bit, already in the network delta). A weapon must not set `bparam2` itself.
  So a client spawns another player's shell from the shooter's weapon value, not from its own weapon.
- **One shell path.** A fire event spawns shells only through `CBaseGameEvent::EjectShell()`. It skips everything (no model
  lookup, no tempent) when the flag is false, and logs `TFSHELL eject|skip ent=N` at `developer 2`.
  `GameEventUtils::EjectBrass` stays the low-level utility and only `EjectShell` calls it.
- The model events 5006/5009/5010 in `client/entity.cpp` are dead code. If a task enables them, it must check the
  weapon's `EjectsShells()` first.

## Colt Python and the .357 Magnum ammo (P11i)

`weapon_coltpython` (code `colt-python`, id `WEAPON_COLTPYTHON` 26, files `game_shared/weapons/colt_python.{h,cpp}`,
`server/weapons/weapon_coltpython.*`, client event `coltpython_fire_event.*`) is the second TF weapon. It copies the HK USP's
structure and the CS 1.6 Desert Eagle's values (damage 54, range modifier 0.81, distance 4096), **except** recoil, spread and
fire interval, which are Half-Life weapon_357 values (human requirement 2026-11-28; source: `git show a56747f^:game_shared/weapons/python.cpp`,
lines 135-172 and 29-30, and `item_info.h:28`): recoil `punchangle.x -= 10` (COLTPYTHON_PUNCH_X, shared by the server and the
client prediction; the client half `V_PunchAxis( 0, -10 )` of HL's EV_FirePython is the same punch), a REST cone of 1 degree
`VECTOR_CONE_1DEGREES` = 0.00873 (COLTPYTHON_CONE) and 0.75 s between shots. **P11m (human, 2026-11-29): a real per-shot penalty.** The P10a
`Pistol` profile (accMax 0.875, accMin 0.625, rate 0.5, window 1.0; base = cone / 0.125 so the rested shot is exactly 0.00873): a shot at the fastest
rate (0.75 s) is 2x the rest cone, the next 3x, and 3x is the cap (0.02619); full recovery takes 1.0 s after one shot and at most 1.5 s after rapid
fire. No movement, ducking or jump term. The P10b crosshair reads the same `NextSpread`, so it opens after a shot and closes during recovery. The
HK USP and every other profile are unchanged.
It is semi-automatic, Secondary slot (key 2, position 1), and sets `COLTPYTHON_CHAMBER` false (P11f) and
`COLTPYTHON_EJECTS_SHELLS` false (P11h).

- **Deliberate deviations from the CS Desert Eagle:** 6 rounds (CS 7), reload 2.7 s (CS 2.2 s; the model's animation is 2.74 s),
  no wall penetration (CS 2), MaxCarry 60 (P12m) and box 6 (CS 35 and 7), and the HL weapon_357 recoil, cone and 0.75 s cycle above.
- **Ammo:** `357mag` (id 17, `.357 Magnum`, pickup `ammo_357mag`). The old `ammo_357` stays on the removed Half-Life list.
  `BULLET_PLAYER_357MAG` is appended to the `Bullet` enum.
- **Fire sounds:** each client picks `colt-python.wav` or `fire2_colt-python.wav` at random for every shot
  (`coltpython::FireSoundForRoll`), as the CS client does. `developer 2` logs `TFSOUND <file> ent=N`.
  `weapons/bull_draw.wav` and `weapons/bull_reload.wav` keep their names because the v_ model plays them (event 5004).
- **Model:** attachment 0 is the muzzle; attachment 1 is parked 170 units away on purpose (no shells).
- The spawn loadout is unchanged (HK USP). Impulse 101 is unchanged.

## `give <weapon-code>` (P11j)

`give` extends the existing server handler in `server/client.cpp` (the engine forwards the console command; no engine change).
- A TF weapon **code** (`hk-usp`, `colt-python`, case-insensitive) or **classname** (`weapon_hkusp`, `weapon_coltpython`) takes the
  TF path `CBasePlayer::TF_GiveWeapon`: the weapon in the same HUD slot is dropped exactly like the G key (`TF_DropItem`: only the clip goes in the box, the reserve stays with the player, a box that can be picked up again), or removed when the slot is not droppable (`tf_loadout::DecideGive` ->
  `RemoveThenGive`), then the new weapon is given and selected. Giving the weapon you hold drops it and gives a fresh one.
- Any other argument keeps the old behaviour (`GiveNamedItem`; removed Half-Life classnames are still refused by the P11a filter).
  `give` with no argument prints the usage and the TF weapon codes.
- **Cheats:** `give` needs `sv_cheats 1`, read live (`TF_CheatsAllowed`, no map reload), for any player in single-player and multiplayer.
  Without it: `give: requires sv_cheats 1`. Impulse 101 and `fov` still read it at map load. Dead, spectating, observing or intermission:
  `give: not now`. Logs at `developer 2`: `TFGIVE player=N code=... slot=N action=...`.
- The code table is `game_shared/weapons/tf_weapon_registry.{h,cpp}`: a new weapon adds one row. Console autocompletion lists classnames.
- P11d's smoke case "give weapon_hkusp while holding one is refused" no longer holds for `give` (it replaces); map pick-ups and boxes
  still use the slot rule.

## Minimal Half-Life base (P11l)

The mod filters Half-Life NPCs, items, grenades and the campaign announcer at spawn, so their model and sound files can be removed from
`valve` (the `scripts\clean-hl-dev-install.bat` tool in the `hl` repo). The classes stay compiled; nothing is deleted from the source.
- `tf_map_filter.h` has a second list, `TF_FILTERED_HL_CLASSNAMES` (68 rows: 56 `npcs`, 8 `items`, 3 `grenades`, 1 `voice`), which is **never
  exported** (the classes keep their own `LINK_ENTITY_TO_CLASS`). `Find` still searches the tombstone list only (P11a/P11b); `FindAny` searches
  both lists; `Blocks( classname, allowMask )` is what the server uses.
- **`tf_hl_allow`** (server cvar, default empty, not archived): `npcs items grenades voice` or `all`. Listed groups spawn again. It is read live
  but the precaches run at world spawn, so set it **before** the map loads (`+tf_hl_allow npcs +map <map>`), and restore the group's files
  first (`clean-hl-dev-install.bat --restore-group npcs`). Unknown or non-restorable names are ignored and reported once.
- The filter acts in `DispatchSpawn`, in `UTIL_PrecacheOther` (`TF map filter: not precaching <class>`) and in `CMonsterMaker::MakeMonster`
  (a maker of a filtered type creates nothing). The map summary line counts all seven kinds.
- **The weapon box has no model of its own** (`w_weaponbox` is no longer used): `SetModelOfContents` shows the first packed weapon's world model (since P13p its p_ model)
  and returns FALSE (box removed, ammo discarded) if there is none; a box placed by a map (no owner, ammo only) is removed at spawn; a box that is
  left with only ammo after a partial take is removed; the legacy death-box path creates no box without a weapon. The decision is
  `tf_loadout::DecideBoxFate`.
- Kept on purpose (not filtered): the TF classes, every `func_*`, `trigger_*`, `env_*` (except `env_beverage`), `info_*` (except `info_bigmomma`),
  `monster_generic/furniture/player/sprite`, `monster_mortar`, `cycler*`, `item_generic`, the scripted entities and `monstermaker`.

## Counter-Strike movement speed (P11p, weight rule P14c)

A living player's top speed is `tf_speed::EffectiveMaxSpeed`: the base speed **225** (`kBaseMaxSpeed`; 250 until P14c, Half-Life's 320 before P11p) minus the
held weapon's `GetSpeedPenalty()`, held between the walking floor **120** (`kMinMaxSpeed`, = `cl_forwardspeed` 400 x `cl_movespeedkey` 0.3) and the base.
- **The penalty comes from the weapon's weight (P14c, human 2026-12-01).** A weapon never sets a speed or a penalty: it sets `WeightKg()` (the loaded weight of the
  real firearm, header constant `<W>_WEIGHT_KG`, also a column of the weapon registry) and, for a scoped sniper rifle, `ExtraSpeedPenalty()` (+60 while zoomed).
  `GetSpeedPenalty()` = `tf_speed::PenaltyFromWeight( kg )` + the extra. `PenaltyFromWeight` = kg x `kPenaltyPerKg` (5.714 u/s per kg), calibrated on the AWP
  (`kAwpCalibrationWeightKg` 7.0 kg at `kAwpCalibrationPenalty` 40). A new weapon sets its weight (and the registry row's); a weight of 0 or less gives no penalty.
  A negative, NaN or missing penalty counts as 0; a huge or infinite one gives 120, never 0 (0 would mean "no limit" to `pev->maxspeed`).
- No weapon: 225. Dead or observing: 0 (no clamp; spectators use `sv_spectatormaxspeed`).
- The same function runs on the server (`CBasePlayer::PostThink`, after `ItemPostFrame`, `pfnSetClientMaxspeed`, only when the value changes) and
  in client prediction (`CWeaponPredictingContext::PostThink`, using the weapon after any switch in that command), so they agree.
  `developer 2` logs `TFSPEED max=<v> penalty=<p> weapon=<id>` on each change.
- Only the top speed changes: `sv_maxspeed` stays 320 (a lower server value still wins), acceleration, stopping speed and the walk key are
  Half-Life's. Crouch-running is 225 x 1/3 (75); the walk key gives 120. Things that follow the base speed: the accuracy speed blend reaches "fully moving" at
  `tf_accuracy::kRunRef` = `kBaseMaxSpeed` (225); the footstep run/walk switch (`playermove.cpp`, `velrun`) is 180, between the walk key and the slowest unscoped run speed (185).

| Weapon | Weight kg | Penalty | Top speed | Zoomed penalty / speed |
|---|---|---|---|---|
| no weapon | | 0 | 225 | |
| HK USP | 0.9 | 5.1 | 219.9 | |
| Colt Python | 1.2 | 6.9 | 218.1 | |
| MP7 | 2.1 | 12.0 | 213.0 | |
| P90 | 3.0 | 17.1 | 207.9 | |
| M3 | 3.6 | 20.6 | 204.4 | |
| FAMAS G2 | 3.8 | 21.7 | 203.3 | |
| AUG A2 | 4.0 | 22.9 | 202.1 | none (no zoom penalty) |
| AR-10 | 4.5 | 25.7 | 199.3 | 85.7 / 139.3 |
| Dragunov | 4.7 | 26.9 | 198.1 | 86.9 / 138.1 |
| AWP (calibration) | 7.0 | 40.0 | 185.0 | 100 / 125.0 |
| any penalty of 105 or more | | | 120 (floor) | |

## AWP, the .338 Lapua Magnum ammo and the scope (P11o)

`weapon_awp` (code `awp`, weapon ID 18) is a bolt-action sniper rifle in the Primary slot (key 1, `iSlot` 0, position 1; the dev primary is position 0). CS 1.6 values, each cited
`[RGD] file:line` in `game_shared/weapons/awp.{h,cpp}` (ReGameDLL_CS `1f16a7f2`): 115 damage with 0.99x range falloff per 500 units (`BULLET_PLAYER_338MAG`, range 8192), a 1.45 s
cycle, one shot per press, 10 rounds. The view kick and the spread are P12g's (see the Kick and Spread bullets below), not CS's. Deviations: a 2.9 s reload (the animation is 2.96 s, CS 2.5 s) that always fills to 10 (`AWP_CHAMBER` false, P11f), and no
wall penetration (CS: 3; TF bullets stop at the first surface). One big rifle shell (`models/ammo/338mag/shell_338mag.mdl`) is ejected 0.55 s after the shot
(`client/tf_delayed_shells.{h,cpp}`, the shell flag of P11h). The ammo is `338mag` (ID 18, MaxCarry 60, `ammo_338mag` gives 10).
- **Scope data** is one row in `game_shared/weapons/tf_scope.cpp` (`{ WEAPON_AWP, 40, hideHipCrosshair, hideViewModelZoomed, resumeAfterShot, blurTapPx }`); nothing else keys on the weapon ID.
- **Zoom.** Secondary attack toggles ONE level (FOV 40), +0.3 s, click `weapons/awp/zoom_awp.wav`. A scoped shot drops the zoom and `m_fResumeZoom` (networked in `weapon_data_t.iuser3`)
  brings it back when the next shot is allowed (`CBaseWeaponContext::ItemPostFrameBegin`), unless a reload is queued or pending (queued, or an empty magazine with reserve for a bot; P15k: a player's empty weapon is not reloaded by itself, so the zoom does come back): then the zoom stays down (P12i, no flash before the reload drops it). Reload, holster, drop and death end it. A dry fire keeps it.
- **Spread (P12g, human 2026-11-29).** The AWP is the one `Settle` profile of `tf_accuracy` (`kAWP`). Accuracy = 1 - spread / 0.25 (`kAccuracyRefSpread`, `AccuracyFromSpread`), so spread = 0.25 x (1 - accuracy).
  Scoped, on the ground, best (settled) / worst (the shot fired the moment the bolt allows): crouched still 98 % / 95 % = 0.0050 / 0.0125, standing still 98 % / 92 % = 0.0050 / 0.0200, moving at 150 u/s
  or faster 85 % / 70 % = 0.0375 / 0.0750, blended linearly by speed between 10 and 150 u/s (`MoveBlend`; no separate walk tier). Settle = clamp(( age - 1.45 s ) / 1.0 s, 0, 1) with `age` the time since the last
  shot (`State::age`, networked in `weapon_data_t.fuser4`): worst until the bolt ends, fully settled 2.45 s after the shot. The clock runs while the rifle is holstered or reloading (`ResetState` keeps
  `age` for this kind), so a quick switch does not settle it; a newly obtained AWP (spawn, give, armoury, pick-up through `MarkRested`) is settled. Unscoped = the scoped value + 0.08 at every stance,
  speed and settle (`tf_scope::AccuracyMode` picks the tier; the readout and the crosshair use it too). In the air 0.85 scoped and 0.93 unscoped, with no settle. `tf_spread_log` / `tf_spread_debug` print
  `TFSPREAD ... tier= acc= (A1) ... settle=` for it; the readout shows `settle` and the accuracy of the next shot.
- **Kick (P12g).** Every real shot (scoped or not, never a dry fire) kicks the view 8 degrees up plus up to 1.5 degrees left or right (the yaw comes from the shot's seed + 5, quantised to 1/128 degree, so
  the client and the server agree). `game_shared/weapons/tf_recoil.{h,cpp}` is the pure curve: an ease-out rise to the peak in 0.03 s, then (1 - u)^2 down to exactly 0 at 1.40 s, before the 1.45 s bolt
  ends (the next shot is never offset). `CAWPWeaponContext::UpdateKick` SETS `punchangle` (pitch and yaw; the roll is kept) from that curve each frame, so a prediction re-run cannot stack the kick; the kick
  amplitudes travel in `weapon_data_t.fuser3` (pitch) and `fuser2` (yaw). Holster, deploy and reload clear the kick (the engine's `PM_DropPunchAngle` takes the rest down). The scoped shot still unzooms at the shot.
  `tf_spread_log 1` / `tf_spread_debug 1` print `TFKICK <side> start|t=|end` lines.
- **Speed (P11p rule).** the penalty is the weight penalty (4.5 kg: 25.7, 199.3 u/s) and 85.7 zoomed (139.3 u/s), derived from the (predicted) FOV (P14c).
- **Overlay.** While the zoomed FOV is shown (`TF_ScopeOverlayActive`: alive, not observing, the weapon has a scope row) `CHudSniperScope::DrawOverlay` (called by `CHud::Redraw` BEFORE the `hud_draw`
  check, so it ignores `hud_draw` and every other display setting; the rest of the HUD obeys `hud_draw` and is drawn after it) draws a round view (black outside a circle of radius = screen height / 2, over the
  centred square), black bars left and right, and the reticle sprite `sprites/weapons/awp/scope_awp.spr` (the third-party 556x556 `scope_awp`, a square the size of the scope square, black). No code-drawn cross
  lines (human change 2026-11-29). The `v_` model is not drawn while zoomed (`CStudioModelRenderer::DrawViewModel`). The stock Half-Life crosshair and the dynamic crosshair are never drawn while the scope
  is shown (`VisState::scopeActive`), and not zoomed the AWP has no crosshair (`hipHidden`).
- **Movement blur (mandatory; the scope only, human change 2026-11-29).** While zoomed and moving (in the air, on a ladder, or upright above 10 u/s; crouched on the ground is sharp) `scope_math::StepBlurAmount` fades an
  amount over 0.15 s. Only the OVERLAY blurs: `kBlurLevels` (6) pre-blurred copies of the circle mask are baked once (P12v, human 2026-11-30: the reticle sprite is NOT blurred; only its sharp copy is baked and `scope_math::ReticleLevel` always selects it) (a gaussian of about 5 px at 1080 lines, `scope_math::BlurAlpha`) and the copy for the
  current amount is drawn. The 3D world seen through the scope and the rest of the HUD are never blurred. It needs no shader and no setting, so no `gl_posteffects`, `hud_draw` or other cvar can turn it off,
  and it works on any renderer (the earlier full-screen `RenderScopeBlur` pass and its veil fallback were removed).
- **Opacity floor (human change 2026-11-29).** While blurring, a pixel of the reticle that is drawn when sharp never goes below 0.25 opacity (`scope_math::kMinOpacity`, `BlendBlurredAlpha`); the black surround beyond
  the circle stays fully opaque at every level (`BlurredMaskAlpha` widens the circle edge only inward). The bake logs the measured minimum (`TFSCOPE baked ... min_alpha_surround=1.000 min_alpha_reticle=0.251 floor=0.25`).
- **Logs (`developer 2`):** `TFSCOPE zoom=... fov=...`, `TFSCOPE resume`, `TFSCOPE blur steady=...`, `TFSCOPE viewmodel hidden=...`, `TFSCOPE overlay level=<n> amount=<a> floor=0.25` (on a level change),
  `TFSPEED ... zoomed=<0|1>`, `TFSHELL queue/eject ... t=`. Dev builds (`TF_DEV_TESTS`): `tf_scope_selftest` and the cvar `tf_dev_scope_blur` (px per tap, clamped to [0.25, 6]).
- **Assets** (never committed) come from `scripts\import-dev-assets.bat` (54 files): the CSO2 AWP model set (`TF_AWP_ADDON_DIR`), the Counter-Strike install, and the high resolution scopes pack (`TF_SCOPE_ADDON_DIR`).

## Soft-white HUD and backing boxes (P12a)

- **Colour.** The HUD colour defaults (`hud_color_red/green/blue`) are 235/235/235 (soft white, `client/hud_style.h`). Everything that was drawn in the HUD colour follows it. The scoreboard header, separator and ping column, the MOTD text, the concussion icon and the "no team" player-name colour (kill notices, status bar) were hard-coded yellow and now read `gHUD.m_color`. Low health (25 or less) and an empty weapon stay red. The minimap, crosshairs, scope overlay, `tf_spread_debug`, server menu markup and engine text keep their own colours.
- **One-time reset.** The archived cvar `tf_hud_color_rev` (default 0) records which colour revision the saved `hud_color_*` values belong to. On the first `CHud::Redraw` (after `config.cfg` ran) a value below `hud_style::kColorRevision` (1) resets the three colour cvars to 235 and sets the revision to 1 (`TFHUD colour reset once ...`); afterwards a colour the player picks is kept (`TFHUD colour kept ...`, `developer 2`). Bump `kColorRevision` to force another reset in a future task.
- **Backing boxes.** The health read-out and the ammo read-out each get one box: vertical grey gradient (96 at the top, 32 at the bottom), 60 % opaque (153), corner radius 8 px at 1080 lines scaled with the screen height (5 at 720, 11 at 1440), pad 6 px at 1080. Drawn with `pfnFillRGBABlend` (normal alpha blending; the additive `FillRGBA` cannot darken a bright wall), one row at a time, before the digits. Since P12f the box is drawn around each corner panel (`HUD_DrawPanelBox`, see "HUD corner panels (P12f)"); `HealthContent` and `AmmoContent` are gone. No weapon or no ammo type means no ammo panel. `developer 2` logs `TFHUD box <health|ammo> x= y= w= h= radius= screen=`.
- **Dead.** The health read-out (and its box) is hidden while dead (it showed 0 before); damage and pain overlays still draw.
- **Dev build.** `tf_hud_selftest` (`TF_DEV_TESTS`) checks the default colour, the reset rule and the box geometry.

## MaxCarry and DefaultCarry: what a player can carry and what a new weapon brings (P12m, replaces P12c DefaultMagazines)

- **MaxCarry** (per ammo type, `tf_ammo::AmmoType::maxCarry`, also `iMaxAmmo1` and the HUD): the most reserve rounds of that type; the clip is not counted. .45 ACP 100, 12-gauge 64, .338 60, .357 60. Box sizes (12 / 8 / 10 / 6) are unchanged.
- **DefaultCarry** (per weapon, `game_shared/weapons/tf_carry.{h,cpp}`, `CBaseWeaponContext::DefaultCarry()`, one table row per weapon): the reserve a new weapon adds, capped by MaxCarry: USP 100, Colt Python 30, AWP 30, M3 32 (`*_DEFAULT_CARRY`). A new weapon still arrives with a full magazine (USP 12 | 100, Colt 6 | 30, AWP 10 | 30, M3 8 | 32). Fixed in code, no cvar.
- **New vs dropped.** A new weapon is one whose `m_iDefaultAmmo` is above 0 (map pick-up, `give`, impulse 101, the spawn loadout). Once it reaches a player it is 0 forever, so a weapon dropped by G, death or the `give` swap brings nothing extra: it keeps only its clip, picking it up again can never mint reserve (P12m). `CBasePlayerWeapon::ExtractAmmo` does the grant; `ForNewWeapon` / `ForDuplicate` compute it.
- **Duplicate.** A new weapon of a class the player already holds is not refused any more (`tf_carry::DecidePickup`, used by `CGameRules::CanHavePlayerItem`): the item is consumed, the reserve grows by the same amount (capped), the held clip is not touched. At the carry limit nothing is added and the item stays where it is (R1). A dropped duplicate (`m_iDefaultAmmo == 0`) and a different weapon in the slot stay refused. This replaces P11d's "a second USP is refused with its ammo" for new weapons.
- **Spawn loadout.** `tf_loadout` USP reserve is 100 (P12m; 24 in P11, 60 in P12c). `TF_GiveDefaultLoadout` only tops up what is missing after the weapon's own grant.
- **Two weapons of one ammo type** each add their own reserve under the one carry limit.
- **Logs (`developer 2`):** `TFCARRY new|duplicate <classname> clip=<n> reserve=<before>-><after> carry=<n> cap=<n>` (was `TFMAG ... mags=` before P12m); `TFDROP <classname> clip=<n> reserve-kept=<n>`; `TFPICKUP <new> added, still holding <held> (no auto-switch)`; `TFDROP slot <n>: <classname> refused (refuse)`. Dev build: `tf_weapons_selftest` covers the pure rules.

## M3 pump shotgun and the 12-gauge ammo (P12d)

- **Weapon** (`game_shared/weapons/m3.{h,cpp}`, `server/weapons/weapon_m3.*`): `weapon_m3` (code `m3`, ID 21, `give m3` or `give weapon_m3`) is the Counter-Strike M3 in the Primary slot (key 1, position 2). 8 shells, no chambered round, 0.875 s between shots (Semi, P12i: one shot per click, holding Fire does not repeat; CS repeats it), a view punch of 4..6 degrees on the ground and 8..11 in the air, the P10a shotgun cone 0.0675 (stand; the Fixed archetype: the cone itself stays fixed, P10a OQ-A4). P12n: its dynamic crosshair uses the range model: it shows the pellet spread at 10 m at rest and opens to the spread at 60 m (6x) on each shot, then recovers to the 10 m size on the P10b curve, following the pellet movement tiers (duck x0.5, run x1.5, air x2), never stacking across shots, and the speed penalty 20.6 from its 3.6 kg weight (top speed 204.4, P14c). It spawns as 8 loaded + 32 reserve (P12m: `m_iDefaultAmmo` is the magazine size, M3_DEFAULT_CARRY 32 reserve). Every value cites [RGD] ReGameDLL_CS `1f16a7f2` `wpn_m3.cpp` / `weapons.h` / `weapontype.h` / `weapons.cpp` in the source.
- **Pellets and damage.** Each shot fires 6 pellets (CS fires 9), distance 3000 units, nothing beyond. Per pellet, body hit: 15 HP up to 590 units (15 m x 39.37), linear to 1 HP at 1969 units (50 m), 1 HP to 3000 (`tf_ballistics` `Falloff::Linear`, `BULLET_PLAYER_12GAUGE`; the USP, Colt and AWP rows keep the CS power rule). Head x4, stomach x1.25, legs x0.75 apply on top; six body pellets are at most 90 HP. Logged `TFSHOT hit <class> hitgroup=<n> distance=<u> damage=<hp>` once per pellet. Body damage at 5 / 15 / 32.5 / 50 / 60 m is 15 / 15 / 8 / 1 / 1.
- **Pellet seeds.** `game_shared/weapons/tf_pellets.h` gives each pellet its own block of four random seeds in both weapon layers. Before, pellet i used seed+i..seed+3+i, so pellets were correlated. Pellet 1 uses exactly the old seeds, so one-bullet weapons are unchanged.
- **Reload** (`game_shared/weapons/tf_shotgun_reload.h`, a pure state machine in both DLLs; the phase is `m_fInSpecialReload`, the interrupt flag is `weapon_data_t.iuser3`). Reload starts only from Idle with fewer than 8 loaded, a reserve, and the shoot animation over (an early R is queued, P12i): start_reload 0.55 s, one shell per 0.45 s insert, then the after_reload pump (1.0 s). A full magazine or no reserve does nothing. Unlike CS: Fire pressed or held during an insert lets that insert finish (the shell counts), then after_reload plays and no shot is fired; Fire during start_reload goes straight to after_reload with no shell; clicks during after_reload are ignored; after it ends a fresh press fires and holding Fire through it does not (the trigger latch is held while Fire is down). The reserve running out part-way ends in after_reload. Switching, dropping, dying or `give` stops the reload, shells already inserted stay. Log: `TFRELOAD m3 <from>-><to> clip=<n> reserve=<n> interrupt=<0|1> side=<server|client>`.
- **Shell.** One shotgun shell is ejected at the pump 0.45 s after each shot (`tf_delayed_shells`, the fixed offset; the models have no shell attachment). None on a dry click or a reload. No tracer (CS draws none; `p_m3` has no muzzle attachment).
- **Ammo** `12gauge` (ID 19, MaxCarry 64, box 8, `ammo_12gauge`, HUD icon `ammo/12gauge/hud_12gauge`). Half-Life's `ammo_buckshot` stays blocked by the map filter. No third-person reload animation exists in `PLAYER_ANIM`, as for every TF weapon.
- **Existing self-test guards widened (human, 2026-11-29, via the main session; the P11i and P11o precedent):** `GetProfile` ids except 21, `tf_ammo::ById( 19 )` became `ById( 20 )` in two checks, `tf_ammo::Count()` 3 to 4, and the `TestBoxFate` registry guard gets an M3 branch.
- **Dev build.** `tf_weapons_selftest` (`TestM3Data`, `TestM3Damage` with the logged `TFM3DAMAGE` distance table, `TestPelletSeeds`, `TestShotgunReload` with frame-loop simulations) and `tf_accuracy_selftest` (`TestM3Profile`).
- **Assets** (never committed) come from `scripts\import-dev-assets.bat` (66 files; the 12 M3 files are all-or-nothing): the third-party Benelli Super 90 download (`TF_M3_ADDON_DIR`) and the Counter-Strike install. The sound paths baked into the model (`weapons/m3_pump.wav`, `weapons/m3_insertshell.wav`) are kept.

## armoury_entity on Counter-Strike maps (P12e)

- **What it does.** `armoury_entity` (`server/entities/armoury_entity.{h,cpp}`) is the Counter-Strike weapon display. Its `item` key picks the weapon (ReGameDLL numbering): **10 AWP** (`weapon_awp`), **11 M3** (`weapon_m3`), **25 USP** (`weapon_hkusp`), **29 Desert Eagle** (`weapon_coltpython`). Stock CS 1.6 has no pistol items; 25 and 29 are the ReGameDLL numbers. The armoury shows the weapon's p_ model (P13p; the client lays it on the floor with the weapon's ground row), falls to the floor, and is a trigger the player walks over (no "use" key).
- **Other items are removed at map load.** Every other item number (other CS weapons, grenades 14/15/18, armour 16/17, the shield 19, unknown numbers, a missing `item` key = item 0) is removed. One console line per map lists them (it appears after "TF map filter"), for example on `fy_dust_c11`: `TF armoury: kept 8 of 64 armoury_entity; removed 56: item 0 x4, 1 x2, 2 x2, 3 x4, 4 x12, 5 x4, 6 x13, 7 x4, 12 x1, 13 x4, 15 x6`. Numbers outside 0 to 31 count as `other xN`. With `developer 2` each entity also logs `TFARMOURY kept ...` or `TFARMOURY removed item=N at (x y z)`.
- **Quantity 1 (P12m).** One armoury is one item: the `count` key is read for the spawn log only and ignored (`tf_armoury::kQuantity`). A successful take hides the model and the armoury is no longer touchable. A pick-up that takes nothing does not use it up.
- **The weapon is a new weapon** (P12c): a full magazine plus DefaultCarry reserve, capped by MaxCarry. Rules (P11d, P12c): a free slot takes the weapon; a **different weapon in the same slot refuses the pick-up and the armoury stays** (the USP and the Colt share the Secondary slot); the **same weapon already held** takes ammo only (DefaultCarry, capped) and uses the armoury up; at the carry limit it is refused (`refuse-at-cap`) and nothing is used up. Refusals log `TFARMOURY refused ...` at most once a second per armoury; a take logs `TFARMOURY take item= weapon= player= result= left=` (`developer 2`).
- **No respawn.** Multiplayer: an emptied armoury comes back only when the map restarts (`map`, `changelevel`, `restart`) because the entities are re-created from the BSP. Single-player: never. A single-player save keeps each armoury's remaining count and hidden state.
- **Multiplayer.** Touches run one after another on the server and the quantity is checked and used up in the same touch, so two players reaching the armoury together never both take it. The hidden state (`EF_NODRAW`, `SOLID_NOT`) reaches every client through the entity state.
- **Code.** The item table, the touch rule (`Decide`), `count` clean-up and the per-map summary are pure functions in `game_shared/weapons/tf_armoury.{h,cpp}` (both DLLs, checked by `tf_weapons_selftest` `TestArmoury`). `CBasePlayer::TF_GiveNewItem` (`server/player.cpp`) is `GiveNamedItem` that reports whether anything was taken and removes the created weapon if the pick-up was refused. A mapped weapon whose model file is missing is still given (the engine logs the missing file).
- **Dev build** (`TF_DEV_TESTS`, needs `sv_cheats 1`): `tf_dev_armoury <item> [count] [distance]` spawns an armoury in front of the player (default 64 units, 0 = at the feet; the same removal rule applies) to try items 25 and 29, counts other than 1 and unmapped numbers, because no test map has them; `tf_test_health <client#>` prints a client's health. Release builds have neither.
- The P11o and P11n note that the armoury AWPs on `fy_dust_c11` do not spawn is obsolete: the 4 AWP and 4 M3 armouries on that map now work.

## HUD corner panels (P12f)

The health and ammo read-outs are two compact panels in the bottom corners, each one P12a gradient box. Client DLL only (`client/hud_panels.{h,cpp}` pure layout and font, `hud_panels_draw.cpp` drawing).

- **Health panel, bottom-left.** (Since P12j: icons instead of "AC" / "HP" text, see below.) Two rows: `AC 0` on top and `HP <health>` below. AC is a fixed placeholder (`kArmorPlaceholder`, always 0, not wired to armour). HP turns red at 25 or less, as before. **No divider bar** (the old "|" after the HP number) and no cross icon are drawn: the labels replace them. Shown values are clamped to 0..999 (P12k: 0..1000).
- **Ammo panel, bottom-right.** The weapon's short name (right aligned, `WeaponEntry::hudName` in `tf_weapon_registry`), its weapon-selection silhouette (`WEAPON::hInactive`), and below them one row `AMMO <clip> / <reserve>`. The separator is a drawn slash; the old "|" bar and the ammo-type icon are gone. A weapon without a clip shows only the reserve. The reserve field is as wide as the carry limit, so the box does not change width while firing. Numbers are red only when the weapon is fully empty (`AmmoIsEmpty`); "N / 0" with a loaded clip stays soft white. No weapon or no ammo type: no ammo panel. If the silhouette sprite is missing, the panel shows the name only. `kDrawWeaponStrip = false` removes the name and silhouette (one line).
- **Placement.** Left and bottom edges (health) and right and bottom edges (ammo) sit `Margin` from the screen edges: `round(16 * H / 1080)`, so 11, 16, 21 px at 720, 1080, 1440 lines. Row pad 4 px at 1080 (`RowPad`). Each label and number is centred in its row strip (within 1 px).
- **Small digits.** The number sprites of the `320` entries of `sprites/hud.txt` (12x16 px, 66.7 % of the 24 px digits P12a used at 640 and above), loaded by `HUD_PanelsVidInit` through `CHud::FindListSprite`. No new art. If they are missing the m_iRes digits are used and `TFHUD small digits ... missing` is logged. `kSmallDigitInkDy` (0) is the one-line vertical correction of the digit ink.
- **Labels and weapon name.** A 5x7 bitmap font defined as a table in `hud_panels.cpp`, drawn with `pfnFillRGBABlend`, one horizontal run at a time (caps A-Z, digits, space, `-`, `.`). Soft white at alpha `kLabelAlpha` (160).
- **Neighbours moved.** The pick-up history base moved up by `PickupHistoryBase` so item 0 ends above the tallest possible ammo panel, and the secondary-ammo read-outs (`CHudAmmo::Draw`, `CHudAmmoSecondary`) moved above it (`ReservedAmmoTop`).
- **Logs (`developer 2`).** `TFHUD small digits <w>x<h> (P12a digits <w>x<h>)`, `TFHUD box <health|ammo> ...`, `TFHUD ammo panel <classname> name=<hudName|-> silhouette=<w>x<h|none>`.
- **Dev only (`TF_DEV_TESTS`).** `tf_hud_selftest` has the panel checks (scale, digit ratio, font, health and ammo layout, no divider, neighbours, weapon names); server command `tf_test_hurt <client#> <amount>` deals `DMG_GENERIC` damage from the world, for the low-health screenshot.

### P12h: ammo icon, compact panel, smooth slash

- **Icon instead of the "AMMO" text.** The row is `<icon> <clip> / <reserve>`. The icon is the weapon's own `ammo` HUD entry (`WEAPON::hAmmo` / `rcAmmo`, from `sprites/weapon_<x>.txt`), drawn 1:1 with `SPR_DrawAdditive` at `box.x + Pad`, in the number colour (soft white scaled by the fade, red when clip and reserve are 0). No icon (no entry, file missing, empty rect) means nothing is drawn and the box is `P + numbers + P`; `developer 2` logs `... icon=<w>x<h>|none`.
- **Ink centring.** The `ammo` rect in `content/tactical-force/sprites/weapon_*.txt` is trimmed to the rows that contain ink in the `.spr` (USP `96 80 24 15`, Colt `24 73 24 21`, AWP `24 97 24 23`, M3 `0 73 24 22`), so the layout centres the visible icon, not a 24x24 cell. The panel height follows the icon (`rowH = max(digitH, iconH) + 2 RowPad`), so it differs by a few px per weapon. A new icon needs its rect re-measured.
- **Compact.** `kDrawWeaponStrip` is `false`: no weapon name or silhouette strip, the panel is the one row. Set it to `true` to bring the strip back (the code is kept). `ReservedAmmoTop( m, maxSilH, maxIconH )` takes the tallest icon (`HistoryResource::iAmmoIconMaxH`), so the pick-up history and the secondary rows sit just above the smaller panel.
- **Smooth slash.** `SlashCoverage` draws the slash as an anti-aliased diagonal (4x4 supersampling, about 1.8 px thick), one pixel at a time, instead of the 2 px stair steps of `kSlashRows`.
- **Dev only.** `tf_hud_selftest` has the icon, ink, slash and neighbour checks and prints `TFHUD live ammo icon ...` lines.

### P12j: icons, screen-scaled panels, smooth and steady (tf-base-33)

- **Icons instead of "HP" / "AC".** The HP row starts with HL's health cross (`cross`, 640 sheet, else 320). The AC row starts with an armour **vest** silhouette drawn in code (original art: `hud_bake::VestCoverage` / `BakeVest`, anti-aliased with 6x6 supersampling, no sprite file, nothing imported). The first design used Valve's `suit_full`, which is the HEV-suit human, and the Counter-Strike sheet has no armour icon (its `suit_full` rect is blank), so the human chose a simple drawn vest (2026-11-29). Both icons share one column, are ink-centred in their row, and the numbers start at the same x (left-aligned in a 3-cell field). No text label is drawn anywhere.
- **One shared row height R = round(screen height x hud scale / 22.5)** (32 / 48 / 64 / 64 / 96 at 720 / 1080 / 1440 / 3440x1440 / 2160). Health panel 2R tall, ammo panel R tall for every weapon; digits 2/3 R; margin R/3, pad R/8, icon gap R/6. Neither panel is wider than floor(W/4) or taller than floor(H/4): `PanelScale` lowers R until the worst-case panels (3 + 3 digits, 24 px icon cell) fit, so both shrink together and R never depends on the value shown. `hud_scale` is read as the effective factor real height / HUD height. `ReservedAmmoTop` returns HUD-space values, so the pick-up history and secondary-ammo rows follow the bigger panel.
- **Sharp at every size.** `hud_glyph_bake` decodes the HUD `.spr` files (`DecodeSpriteRgb`), crops to the visible pixels, area-resamples (box filter) on the CPU to the exact pixel size, uploads nearest-filtered textures (`*tfhud_*`) and `hud_panels_draw.cpp` draws them 1:1 as TriAPI quads at integer real pixels. Integer ratios (digits at 1080 = 2x and 4K = 4x, ammo icons at 720 / 1440 / 4K) are exact pixel replication; other ratios have one partial pixel per edge and even strokes. The box is drawn with TriAPI quads too: the engine's `TriColor4ub` / `TriColor4f` ignore the vertex alpha, so the 60 % box alpha comes from a 256x1 alpha-ramp texture (`*tfhud_alpharamp`, texel i has alpha i) and the per-row grey from `Color4ub` (first attempt used a white texture and lost the alpha: opaque grey).
- **Guard: smooth, no jitter (human requirement, permanent).** (1) No aliasing: no stair steps, uneven strokes or doubled / dropped columns; edges carry at most one partial pixel from resampling. (2) No positional jitter: every element's rect is a pure function of screen size, R and its slot (weapon, digit cells, icon size); it never depends on the value shown, never moves between frames, and is whole real pixels. `tf_hud_selftest` enforces it (`TestGuardSmooth`, `TestGuardPosition`, the live-art guard in `TestLiveBake`, and the dev draw guard `JitterGuard`, which logs `TFHUD JITTER ...` and counts in `HUD_PanelJitterCount`). **Every future HUD task must keep these checks passing; do not weaken them.**
- **Logs (`developer 2`).** `TFHUD scale R=.. hud=.. digits .. slash .. cross .. vest .. caps .. screen ..` (printed when the baked scale changes), `TFHUD box ...`, `TFHUD ammo panel <class> ... icon=<w>x<h>|none`, `TFHUD live glyph ...` (self-test), `TFHUD JITTER ...` (dev guard, must never appear).
- **Fallbacks.** A missing cross sprite drops that icon only (the vest needs no file); a missing ammo icon drops only the icon; no digits at all logs `TFHUD panels: no digits` and draws box and icons.
### P12k: 10 % boxes, bold code-drawn digits, 0..1000 (tf-base-34; supersedes the P12j sizing)

- **Boxes.** The health box is round(0.10 W) x round(0.10 H) real pixels at the bottom-left corner margin (`Margin`), two equal rows (AC with the vest on top, HP with the cross below). Human correction: the **ammo box is exactly one HP row high** (`H - H/2` of the health box) and round(0.10 W) wide at the bottom-right, bottoms aligned. Examples: 1920x1080 192x108 / 192x54, 1920x1200 192x120 / 192x60, 2560x1440 256x144 / 256x72, 3440x1440 344x144 / 344x72, 3840x2160 384x216 / 384x108, 1280x720 128x72 / 128x36.
- **One glyph size.** `CommonDigit` picks one digit height for both panels (0.66 x a health row), shrunk until HP / AC `1000` and the worst-case ammo row (icon slot + `999 / 1000`) fit the box width. HP, AC and ammo digits, the cross, the vest and the slash are therefore the same pixel size at every resolution. Digit width 0.60 x height.
- **Digits, cross, slash and vest are drawn in code** (`hud_bake::BakeDigit`, `BakeCross`, `BakeSlash`, `BakeVest`): stroke 0.17 x digit height (`kDigitStroke`), round caps, analytic anti-aliasing at exactly the baked size, ink filling the cell height. This replaced P12j's area resampling of HL's 12x16 1-px-stroke digits, whose beat against the pixel grid at non-integer ratios (R = 53 at 1200 lines gave 2.17x) made strokes uneven. Ammo icons (HL sprites) use `ResampleSmooth` (Catmull-Rom when growing, area when shrinking).
- **Fields (fixed, nothing shifts).** HP and AC: 4 cells, right aligned (0..1000, larger values clamp to 1000, `DisplayValue`). Clip: 3 cells, right aligned (0..999, `DisplayClip`). Reserve: 4 cells, left aligned, after the slash. The icon is centred in a fixed slot. The row (icon slot + clip + slash + reserve) is centred in the box, the health content (icon column + number field) likewise.
- **Neighbours.** `ReservedAmmoTop` is the top of the ammo box; the pick-up history and the secondary-ammo rows sit above it.
- **Dev.** `tf_hud_test "hp ac clip reserve"` (dev builds only, -1 keeps a value) overrides the shown numbers for screenshots; `TFHUD JITTER` guard (per-frame rect check) and `tf_hud_selftest` as before. `HUD_PanelExitModes` records the TriAPI render mode each panel draw leaves behind (must be `kRenderNormal`).
- **Crosshair note.** `CHudCrosshair::VidInit` prints `TFCROSS: tf_crosshair_alpha is N` when the saved alpha is below 90 (a saved 60 makes the crosshair faint on bright maps).

## Firing modes and the reload rule (P12i, tf-base-32)

- **Firing modes** (`game_shared/weapons/tf_trigger_mode.h`, pure). Two single-bit flags: Semi (1, one shot per fresh click) and Full-Auto (2, a held Fire repeats at the cycle time). A weapon type states its supported mask and its default once
  (`<X>_TRIGGER_MODES`, checked by a `static_assert`, and the `triggerModes` member of its `tf_weapon_registry` row); a weapon instance holds exactly one current mode, private in `CBaseWeaponContext`, changed only by `SetTriggerMode` (a refused value
  leaves the mode and logs `TFTRIGGER refused`) and `ApplyTriggerModeState` (a save or network value that is not a supported single flag becomes the default). The name is "trigger mode" in code, not "fire mode" (`tf_accuracy::FireMode` means primary / secondary).
  All four TF weapons support Semi only and default to Semi; the AWP is Semi (a bolt action is a Semi weapon with a long shoot animation). The base class latches the trigger after every Semi attack, so the M3 no longer repeats on a held Fire. There is no switch key (P12i A14).
  Networked in `weapon_data_t.m_iWeaponState` (2 bits in `delta.lst`: a third mode flag must widen that field); saved as the custom field `m_iTriggerMode`; an old save loads in the default mode.
- **Semi + Full-Auto weapons (P15j):** the MP7, P90, AK-47 and MAC-10 support Semi and Full-Auto, born in Full-Auto (the AUG A2 too); the FAMAS also Burst. Tests: `TestAK47SemiMode`, `TestMac10SemiMode`, `TestMac10ChamberReload` (`tf_trigger_selftest.cpp`), `TestMac10ChamberP15j` (`tf_weapons_selftest.cpp`), `TestAK47Mac10ModeCone` (`tf_accuracy_selftest.cpp`).
- **No reload during the shoot animation, queued** (`tf_reload_gate.h`, `tf_shoot_anim.h`). `SendShootAnim` (real shots only; a dry click blocks nothing) starts `m_flShootAnimEnd`, a countdown of the model's `( numframes - 1 ) / fps` for the played sequence
  (read from the view model on both sides, `IWeaponLayer::GetViewModelSequenceLength`; the fallback constants `<X>_SHOOT*_ANIM_TIME` are used only when the model cannot be read): USP 0.3667 s, Colt 0.7429 s (last round 0.6500 s), AWP 1.9143 s, M3 1.0556 s.
  R pressed while it runs sets `m_fReloadQueued` (one queue however many presses); the reload starts by itself in the frame the animation ends, with the normal reload rules (full magazine or no reserve: nothing happens and the queue is cleared). A new shot moves the queue to the end of its own
  animation. `Holster` and `DefaultDeploy` clear the queue and the block, so any weapon change (switching away and back too), drop, death and give cancel it. The automatic reload of an empty weapon (a bot only since P15k, a player reloads by hand) waits for the last-round animation as well.
  Networked in `weapon_data_t.m_flNextReload` (the timer) and `m_fInZoom` (the queue); not saved (a load starts with nothing queued). The M3's `Reload` checks `m_flNextSecondaryAttack` (deploy delay and pump) so R right after a dry click reloads at once.
- **AWP zoom.** `awp::DecideZoomResume`: the zoom does not come back at the end of the 1.45 s bolt while a reload is queued or pending (queued, or, for a bot only since P15k, an empty magazine with reserve), which would flash it 0.46 s before the reload drops it. For a player, nothing follows the last round, so the zoom comes back after the bolt and R drops it again.
- **Logs** (developer 2): `TFANIM shoot w= seq= len= src=<model|fallback> t= side=`, `TFRELOADQ queued|moved|start|nothing|cancel|auto`, `TFTRIGGER refused|replaced|state`, and `TFANIMSYNC from= to= side=client` when the client's animation desync corrector fires.
- **Drop and armoury (P12p, tf-base-40).** A weapon keeps its current mode in a weapon box (G drop, MP death drop, give-replace): the box holds the same weapon entity, and whoever picks it up fires in that mode (logs `TFTRIGGER drop` and `TFTRIGGER pickup ... source=box`, developer 2). A weapon taken NEW from an `armoury_entity` starts in Full-Auto if it supports it, else Semi, else its own default (`tf_trigger::ArmouryMode`, set in `TF_GiveNewItem( classname, true )` before the touch; log `TFTRIGGER armoury-default`). A take that only gives ammo changes nothing. `give`, the spawn loadout and map weapons keep the registry default.
- **Dev only.** `tf_trigger_selftest` (run in a map) and the `tf_dev_trigger` server command that prints each owned weapon's mode.

### P12l: the dynamic crosshair stays readable while firing (tf-base-35)
Reported: the crosshair is visible at rest and "disappears" when the weapon is fired. Measured with a per-frame trace (`tf_spread_debug 4`)
and screenshots on every frame after a shot (SP, listen server, USP / Colt / M3, standing, running, jumping, ducking): the crosshair is
drawn and its geometry is valid on every frame (never NaN, inf, off screen or hidden). What went wrong was visual: each shot (a) dipped the
alpha from 130 to about 90 (floor 78) and (b) the muzzle flash lights the world for one frame, so a 30 % thinner green line on a white
frame has almost no contrast. Fix: no alpha dip any more; for 0.15 s after a shot the black outline is forced (readable on the flash
frame). All frame maths moved into the pure `crosshair_math::StepFrame` (finite and clamped inputs, gap and radius capped at the CS maximum,
a damaged state is repaired), and `FrameIsValid` guards the draw. `tf_spread_debug 4` logs every drawn frame. AWP: hidden at the hip and under
the scope overlay by design (P11o), unchanged. Tests: `tf_crosshair_selftest` 112 (31 new: firing on every weapon / style / resolution,
running + firing, hostile values, recovery after stopping).

## Empty weapon: no automatic switch, no automatic reload for players (P15k, F15.11)

- **Rule:** a player's empty weapon stays in hand (no switch to another weapon, with or without reserve ammo, whatever else is carried) and is not reloaded until the player presses Reload (or
  switches with a slot key, Q, drop or `give`). Single-player and multiplayer alike: the rule is in shared weapon code (`CBaseWeaponContext::ItemPostFrame`, the "no fire button down" branch), neither
  `CHalfLifeRules` nor `CHalfLifeMultiplay` has code for it. Before P14z single-player never switched (its `GetNextBestWeapon` was a stub), multiplayer did; both now keep the weapon.
- **Pure decision:** `game_shared/weapons/tf_empty_weapon.h`: `Decide( In )` returns `Idle`, `Switch`, `Reload` or `HoldEmpty` from the old branch's inputs (server side, useable, cycle over, last-round animation over, clip, the
  `ITEM_FLAG_NOAUTOSWITCHEMPTY` / `NOAUTORELOAD` flags) and a `Policy { autoReload, autoSwitch }`. `kPlayerPolicy = { false, false }`, `kBotPolicy = { true, true }` (today's behaviour). `tf_reload_gate::AutoReloadDue` is reused unchanged.
- **Owner hook for bots:** `CBasePlayer::EmptyWeaponPolicy()` (virtual): a player (also a listen-server host) gets `kPlayerPolicy`; a fake client (`FL_FAKECLIENT`) gets `kBotPolicy`; a future bot class that derives from
  `CBasePlayer` overrides it. (`CBasePlayer::Spawn` clears the flags it does not keep; a bot implementation must set `FL_FAKECLIENT` after the spawn or override the function.) The weapon context reaches it through
  `IWeaponLayer::GetOwnerEmptyWeaponPolicy()`; the client prediction always uses the player policy (a bot is never predicted). NPCs are untouched: `CNpcHuman` keeps its own magazine and reloads by itself.
- **Unchanged on purpose:** a manual reload (R on an empty weapon reloads at once, or is queued until the last-round animation ends, P12i); R with no reserve does nothing; dropping the weapon in hand selects the next carried
  weapon (P14z: the hand is empty, this is not an empty-weapon switch); give-replace; pick-up never switches (P12m); an empty weapon can be selected (P14p); the P15e C4 removal after a plant. `CBasePlayerWeapon::RetireWeapon`
  (dead HL code) has no caller and is left alone.
- **Scoped weapons:** `CScopedWeaponContext::ReloadPending()` counts an empty magazine with reserve only when the owner reloads by itself, so the AWP zoom returns after the bolt of the last round.
- **Logs (`developer 2`, server, both builds):** `TFEMPTY hold w=<code> clip=0 reserve=<n> owner=player reason=<no-auto-switch|no-auto-reload>` once per empty spell (cleared when the clip is above 0, on deploy and on holster);
  the bot path logs `TFEMPTY auto-switch w=<code> owner=bot` and the existing `TFRELOADQ auto`.
- **Test build:** `tf_test_emptyweapon <client#> <setup a|b|c|d|f|g|m | owner auto|player|bot | press reload|attack|attack2 [s] | mode semi|full-auto | report hold|switch|reload>` (server command, both rules classes; `press` holds a button on the server side for a client that has no keyboard, such as the second client of a listen server; `mode` sets the trigger mode of the weapon in hand, `setup m` is the MAC-10 empty in hand); `CBasePlayer::m_iTfDevEmptyOwner` is the override. The AK-47 and the MAC-10 are covered in Semi and in Full-Auto (self-test and live). Self-tests:
  `tf_trigger_selftest` `TestEmptyWeaponPolicy`, `TestEmptyNoAutoReloadSim`, `TestEmptyRealWeapons`; `tf_scope_selftest` `TestScopedZoomAfterLastRound`. The two P12i blocks that expect an automatic reload run with the bot policy.

## No auto-switch on pick-up (P12m)

- **Rule** (`tf_loadout::ShouldDeployOnPickup`, used by `CHalfLifeRules::FShouldSwitchWeapon` and `CHalfLifeMultiplay::FShouldSwitchWeapon`, which `CBasePlayer::AddPlayerItem` asks): a weapon the player picks up is never deployed over the weapon in hand (before, the multiplayer rule switched to a heavier weapon, so touching a primary while holding a secondary changed it). Only an empty-handed player gets the weapon in hand (spawn loadout, the first weapon after dropping the last).
- Every pick-up path follows it (map weapon, weaponbox, armoury, `GiveNamedItem`, `game_player_equip`). Not affected: the `give` command (it selects the given weapon itself), slot keys, `lastinv`, and the choice of the next weapon after a drop (`GetNextBestWeapon`). Impulse 101 while holding a weapon no longer switches to the USP.
- The weapon still appears in the HUD list and the pick-up sound plays. Log (`developer 2`): `TFPICKUP <new> added, still holding <held> (no auto-switch)`.

## M3 crosshair range model (P12n, tf-base-37)
Reported: the crosshair does not expand when the M3 is fired. Root cause, two independent reasons: (A) the M3 is a Fixed profile, so the spread
the P10b crosshair draws from never changes on a shot (the USP and Colt widen because every shot lowers their accuracy term); (B) the M3's rest gap
(0.0675 cone = 21.6 units at the default FOV) was already above the 15-unit cap, so even a widening would have been invisible (logged
`gapPx=38..38` in every phase).

- **Requirement (human):** by default the crosshair shows the size of the pellet spread within 10 m; when the shotgun fires, it enlarges to the pellet spread at 60 m.
- **Model** (profile data `tf_accuracy::CrosshairParams`, `CrosshairGap::Range`, only for Fixed profiles; every other weapon is `Spread` = P10b, unchanged): the gap is proportional to cone x distance,
  `gap480 = anchorGap x coneRatio x range / restRange`, with `coneRatio` = cone( movement ) / cone( standing ) (duck 0.5, run 1.5 blended by speed, air 2).
  Rest = 10 m (`M3_XHAIR_REST_RANGE`), fired = 60 m (`M3_XHAIR_SHOT_RANGE`), so fired / rest = 6 in every movement state. A shot sets `shownGap = max( shownGap, fired )` (no stacking); afterwards the gap decays to the rest size on the existing P10b curve (`DecayExcess`).
- **Calibration:** `M3_XHAIR_ANCHOR_GAP` 4 units (the standing rest gap, = `kBaseGap`); the fired standing gap is 24 units, close to the true 21.6-unit cone. `M3_XHAIR_MAX_GAP` 48 (= airborne fired). If the rest crosshair feels too tight or loose, change only these two numbers (max = 12 x anchor).
- **Sizes** (units rest -> fired; px at 1920x1200 where one unit = 2.5 px): standing 4 -> 24 (10 -> 60 px), ducking 2 -> 12 (5 -> 30), running 6 -> 36 (15 -> 90), airborne 8 -> 48 (20 -> 120), `tf_crosshair_dynamic 0` static 4. Recovery after a shot: about 0.34 s half-way, about 0.98 s back to rest standing.
- **Code:** `crosshair_math::SanitizeGapModel` (invalid parameters fall back to Spread), `RangeGaps`, the Range branch of `StepFrame`; `tf_spread_debug 4` prints `gm=range|spread ratio=`.
- **Tests:** `tf_crosshair_selftest` (new: gap model sanitising, RangeGaps, StepFrame range rows at two resolutions, spread model unchanged, M3 grid, hostile values) and `tf_accuracy_selftest` (`TestCrosshairParams`).

## Burst, switch_fire_mode and the fire-mode indicator (P12o-A, tf-base-38)
- **Burst** (`tf_trigger_mode.h`): `kBurst = 4`, `BurstDef { rounds, firstGap, laterGap, cycle }` in `ModeDef`, `IsValidBurst`, `LatchAfterAttack( kBurst ) = 1`. `CBaseWeaponContext::StartBurst()` (after round 1), `FireBurstRound()` (virtual, one later round), `BurstRoundSpread()`, `EndBurst()`; `ItemPostFrame` step 1b runs the rounds (one per command at most); `Holster` and `DefaultDeploy` end a burst; the reload gate input is `ShootAnimOver() && !BurstRunning()`. Logs `TFBURST start|round|done|end`.
- **switch_fire_mode** (client command, `in_alt1.state |= IMPULSE_DOWN`: `IN_ALT1` in exactly one usercmd, so it is predicted). `TriggerSwitchFrame()` runs once per command before the next-attack gate on both sides (`CBasePlayer::ItemPostFrame`, `CWeaponPredictingContext::PostThink`). Idle rule (`IdleBlock`): no reload or special reload, no burst, the player next attack elapsed (countdown <= 0), neither Fire held, both attack timers elapsed, the shoot animation over. A refusal is silent (`TFTRIGGER switch-refused reason=...` at developer 2). Cycle order `NextSupported`: Semi -> Full-Auto -> Burst. A switch plays `events/firemode.sc` (NotHost, predicted locally): `sound/weapons/select-fire-mode.wav` on `CHAN_ITEM`, `ATTN_IDLE`.
- **Network:** `weapon_data_t.m_iWeaponState` is 6 bits in `delta.lst` (mode bits 0-2, switch latch bit 3, burst rounds left bits 4-5; `PackNetState`); `m_flPumpTime` = burst timer, `m_fNextAimBonus` = burst spread. User message `TFTrigger` (weapon id, mode, supported mask) drives the HUD for `cl_lw 0` and after a refusal.
- **Binds:** `kb_def.lst` T = switch_fire_mode, J = spray; `tf_binds_version` (archived) triggers a one-time migration on the first redraw. Dev builds: cvar `tf_dev_firemode` forces the indicator mode.
- **HUD:** `hud_firemode.{h,cpp}`, `hud_panels::LayoutFireMode` / `ReservedAboveAmmo`, `hud_bake::BakeBullet`. Horizontal bullets (tip left), length 0.5 x the ammo panel height, one right-aligned row above the ammo box; 1 / 2 / 3 bullets = Semi / Full-Auto / Burst; `ReservedAmmoTop` is unchanged, the pick-up history and the secondary-ammo row use `ReservedAboveAmmo`.
- **Tests:** `tf_trigger_selftest` (`TestBurstDef`, `TestCycleOrder`, `TestPackState`, `TestIdleRule`, `TestDecideSwitch`, `TestNextBurstStep`, `TestBurstSimulation`, `TestSwitchOnContexts`; rows 1-3 of the existing mode-flag checks changed with the human approval) and `tf_hud_selftest` `TestFireModeLayout`.

## FAMAS G2 and the 5.56 NATO ammo (P12o-B, tf-base-39)

`weapon_famasg2` (code `famas-g2`, id 17, HUD name FAMAS G2, Primary slot position 3) follows the CS 1.6 FAMAS ([RGD] ReGameDLL `1f16a7f2` `wpn_famas.cpp`, cited per value in `game_shared/weapons/famas_g2.h`).

- **Magazine** (human 2026-11-29): 30 rounds and the P11f chambered round (`FAMASG2_CHAMBER true`): a reload with rounds left fills to 31, an empty one to 30. The model has one reload sequence (`reload_empty`, 3.23 s) which plays for both. A new weapon comes with 30 loaded (the chamber is not added to a new weapon, as the USP) plus DefaultCarry 90; MaxCarry of 5.56 NATO is 180 (6 magazines, DefaultCarry = 3): kept under the P12m rules (DefaultCarry <= MaxCarry). A Burst on a clip that holds the chambered round fires all 31 rounds and ends silently on the empty clip.
- **Modes** (cycle Semi -> Full-Auto -> Burst, born in Full-Auto): Semi 0.0825 s per click, tight cone (no +0.01); Full-Auto 0.0825 s, cone +0.01; Burst 3 rounds at 0 / 0.05 / 0.15 s then 0.55 s, rounds 2-3 reuse round 1's cone, accuracy and kick update only for round 1. Each round has its own shoot animation (chosen from the clip count, equal on both sides) and fire sound.
- **Damage** (CS 30, range modifier 0.96): Semi and Full-Auto 30; every Burst round 34 (human OQ-2; CS fires rounds 2-3 with 30). `Bullet` enum values 13 (`BULLET_PLAYER_556NATO`) and 14 (`..._BURST`) are appended.
- **Accuracy** (new `ProfileKind::Rifle`, `Profile::rifle` appended after P12n's `crosshair`): spread = offset + scale x acc, acc = shots^3 / 215 + 0.3 (max 1.0), 0.2 at rest; Full-Auto picks the Secondary offsets (+0.01). The crosshair keeps the Spread gap model; `LocalAccuracySample::triggerMode` makes the HUD use the mode's cone.
- **Kick:** the CS KickBack (`tf_recoil::CsKickBack`), direction networked in `weapon_data_t.iuser3`.
- **Ammo:** `556nato` (id 20, `ammo_556nato` gives 30).
- **Armoury:** item 20 (ReGameDLL numbering) -> `weapon_famasg2`, quantity 1; no `weapon_famas` alias.
- **Assets:** `scripts\import-dev-assets.bat` (14 FAMAS files, `TF_FAMAS_ADDON_DIR`); the three reload sounds stay under `sound/weapons/famas_*.wav` (baked into the model).

## Scoped weapons (P12q, tf-base-41)

Every scoped weapon is one row in `tf_scope` (`game_shared/weapons/tf_scope.cpp`) plus a context derived from `CScopedWeaponContext` (`tf_scoped_weapon.{h,cpp}`). The AWP is the first and behaves exactly as before.

- **Shared behaviour, the same for every row** (it is the AWP's): the CS scope overlay, the row's reticle sprite, the overlay-only movement blur (`blurTapPx`, steady up to 10 u/s), the view model hidden (`IsValidRow` requires `hideViewModelZoomed`), the stock and dynamic crosshairs hidden while zoomed, the zoom click (`events/scopezoom.sc`, `iparam1` = weapon id, sound = `zoomSound`), one zoom level (`ToggleFov`), the zoom dropped by a reload start, a holster and death, 0.3 s between toggles.
- **Per weapon (row or weapon code):** `zoomFov`, `resumeAfterShot` (drop and resume after a shot), `zoomSelectsTier` (the accuracy tier follows the zoom; false = the weapon picks its tier, as the AUG will by firing mode), the move-speed penalty, the shot cycle while zoomed.
- **Row fields:** `reticleSprite` = `sprites/weapons/<code>/scope_<code>.spr`, `zoomSound` = `weapons/<code>/zoom_<code>.wav`. The overlay keeps up to 4 baked reticles (least recently used evicted).
- **Weapon classes** (`tf_weapon_registry::WeaponClass`: pistol, shotgun, rifle, marksman rifle, sniper rifle). **Rule: among guns only sniper rifles have no dynamic crosshair while not zoomed** (`HidesHipCrosshair`); the weapons self-test checks it for every registry row and that every sniper rifle has a scope row.
- **Networking:** a weapon's own `weapon_data_t` values (`iuser3`, `fuser2`, `fuser3`) go through `CBaseWeaponContext::WriteNetExtra` / `ReadNetExtra`; the server and the predicting client no longer switch on the weapon id. A new weapon only overrides the two functions.

## AUG A2 (P12r, tf-base-42)

`weapon_auga2` (code `aug-a2`, id 19, HUD name AUG A2, Primary slot position 4, class marksman rifle) follows the CS 1.6 AUG ([RGD] ReGameDLL `1f16a7f2` `wpn_aug.cpp`, cited per value in `game_shared/weapons/aug_a2.h`) and is a `CScopedWeaponContext` (P12q).

- **Magazine:** 30 rounds, chambered round (30 + 1 after a tactical reload), 5.56 NATO, new weapon 30 + DefaultCarry 90 (MaxCarry 180). Reload 3.3 s (the model's is 4.23 s).
- **Modes:** Semi and Full-Auto, born in Full-Auto; a display pick-up starts in Full-Auto (P12p). Cycle 0.0825 s (Semi too), 0.135 s while zoomed. The spread ignores the mode and the zoom (CS has no full-auto penalty for the AUG): `tf_accuracy` `kAugA2` (Rifle kind, both offsets 0.035; rest standing 0.004, air 0.115). Damage 32 (`BULLET_PLAYER_556NATO_AUG` = 15), CS KickBack with the FAMAS numbers kept as the AUG's own (`auga2::kKick*`; direction networked in `weapon_data_t.fuser2`, the scope resume stays in `iuser3`).
- **Scope row:** FOV 55, crosshair shown unscoped, view model hidden zoomed, no drop-and-resume after a shot (CS keeps the zoom through full-auto fire), blur tap 1.5, `zoomSelectsTier` false; reticle `sprites/weapons/aug-a2/scope_aug-a2.spr`, click `weapons/aug-a2/zoom_aug-a2.wav`. Move speed 240 zoomed or not.
- **Armoury:** item 7 (`ARMOURY_AUG`, a retail CS item) -> `weapon_auga2`, appended as the last row; no `weapon_aug` alias. On `fy_dust_c11` the four item-7 displays are now kept.
- **Animation:** shoot1-3 chosen from the clip count (equal on both sides, as the FAMAS). **Assets:** `scripts\import-dev-assets.bat` (14 AUG files); five reload sounds stay under `sound/weapons/aug_*.wav` and `mac10_boltpull.wav` (baked into the model).
- **Tests:** `tf_weapons_selftest` `TestAugA2`, `tf_accuracy_selftest` `TestAugA2Profile`, `tf_trigger_selftest` `TestAugContext` / `TestAugModelLength`, `scope_selftest` `TestAugA2Scope`, `tf_crosshair_selftest` `TestAugCrosshair`.

## AR-10 (P12s, tf-base-43)

`weapon_ar10` (code `ar-10`, id 20, HUD name AR-10, Primary slot position 5, class sniper rifle) is a semi-automatic sniper rifle that handles like the CS 1.6 SG550 ([RGD] ReGameDLL `1f16a7f2` `wpn_sg550.cpp`, cited per value in `game_shared/weapons/ar10.h`) and is a `CScopedWeaponContext` (P12q).

- **Magazine:** 30 rounds, chambered round (30 + 1 after a tactical reload, 30 from empty), 5.56 NATO, new weapon 30 + DefaultCarry 90 (MaxCarry 180). Reload 3.35 s (the model's is 3.81 s). Semi only (`tf_trigger::kSemiOnly`; T is refused as single-mode); cycle 0.25 s. Damage 70 (`BULLET_PLAYER_556NATO_AR10` = 16, range modifier 0.98). Move speed 210, 150 zoomed.
- **Scope row:** FOV 40 (one level, like the AWP), no crosshair while not zoomed (sniper rifle class), view model hidden zoomed, no drop-and-resume after a shot (the CS SG550 keeps the zoom), blur tap 1.5, `zoomSelectsTier` true (zoomed = Primary tiers, unzoomed = Secondary = + 0.025); reticle `sprites/weapons/ar-10/scope_ar-10.spr`, click `weapons/ar-10/zoom_ar-10.wav`.
- **Accuracy:** `tf_accuracy` `kAR10`, Settle kind: the CS SG550 spread is linear in `1 - acc` and acc is linear in the time since the previous shot (0.65 -> 0.98 over 0.943 s), so the AWP's Settle blend reproduces it. Scoped standing 0.0175 right after a shot -> 0.001 settled, ducking 0.014 -> 0.0008, moving 0.15, air 0.1575 always (TF deviation: CS's air value would be best when rested).
- **Kick:** `tf_recoil::CsSniperPunch` (CS retail branch: `punch.x -= up + punch.x * 0.25; punch.y += side`, up 0.75..1.25, side -0.75..0.75 from the shot's seed).
- **Armoury:** item 21 (`ARMOURY_SG550`, a ReGameDLL addition: retail maps never contain it) -> `weapon_ar10`, appended as the last row; no `weapon_sg550` alias. Tested with `tf_dev_armoury 21`.
- **Animation / assets:** shoot1-2 at random (command seed). `scripts\import-dev-assets.bat` installs 12 files; the draw sound `weapons/sbr_forearm.wav` is not in the pack (the draw is silent, one missing-sound warning per map).
- **Tests:** `tf_weapons_selftest` `TestAR10`, `tf_accuracy_selftest` `TestAR10Profile` / `TestCsSniperPunch`, `tf_trigger_selftest` `TestAR10Context` / `TestAR10ModelLength`, `scope_selftest` `TestAR10Scope`, `crosshair_selftest` `TestAR10Crosshair`.

## Sustained-fire accuracy (P12u, human 2026-11-30)

A weapon never keeps its accuracy under sustained fire. Three properties on `CBaseWeaponContext` (the shared, predicted weapon base that the server `CBasePlayerWeapon` wraps), set with `SetSustainedAccuracy( min, drop, stable )` (clamped):

| Property | Default (every weapon) | AR-10 | Meaning |
|---|---|---|---|
| `m_flMinAccuracy` | 70 | 70 | percent, 0 to 100: the floor |
| `m_flAccuracyDrop` | 1 | 5 (FAMAS 2; 4 per Burst round) | percentage points lost per shot (an M3 volley counts once; each round a FAMAS burst fires counts, P12w; the FAMAS drops 2 per shot (Semi, Full-Auto) and 4 per Burst round (`m_flAccuracyBurstDrop`, P12y), and each burst round is fired with the accuracy left by the previous one, 100 -> 96 -> 92 -> 88, so the burst spreads out, P12x) |
| `m_flAccuracyStableTime` | 1.5 | 1.5 | seconds standing still to recover min -> 100; crouching x0.8 (1.2 s) |

The Dragunov (P13d) sets all three explicitly: min **65**, drop 5, stable 1.5 s (a `SustainedFor` row, like the AR-10 and the FAMAS).

The XM1014 (P14l), the Glock 17 (P14m) and the MAC-10 (P14w) keep the defaults (no `SustainedFor` row).

Semi mode (P15j) is no exemption: on the AK-47 and the MAC-10 every Semi click is one shot and one drop (AK-47 2 points, MAC-10 1 point), the floor stays 70 % and the recovery runs only 0.3 s after the last shot, so Semi clicks closer than 0.3 s lose accuracy exactly like Full-Auto and slower clicks recover in between.

The AK-47 (P14v) sets the human's named override: drop **2** per shot (every round counts), min 70, stable 1.5 s (1.2 s crouched): a `SustainedFor` row `{ 70, 2, 1.5, 0.10, 2 }` and `SetSustainedAccuracy( AK47_MIN_ACCURACY, AK47_ACCURACY_DROP, AK47_ACCURACY_STABLE_TIME )` in its constructor. 15 held rounds (1.4 s) take it from 100 to 70.

`tf_accuracy::State::sustained` starts at 100. A shot is fired with the value before its own drop, then `sustained = max( min, sustained - drop )`. Spread added = `kSustainedMaxSpread` (0.10) x ( 1 - sustained / 100 ), on top of every other term (movement, jump, crouch, Settle, Rifle), so 100 % adds exactly zero. Recovery is linear and runs only while the player is on the ground below `kStillSpeed` (10 u/s) and `kRecoveryHold` (0.3 s) after the last shot (so a weapon fired at its cycle rate keeps losing accuracy); moving or being in the air pauses it, it does not reset it. It survives holster, deploy and reload. Networked in `weapon_data_t::m_fReloadTime` (x100) and the `TFAccuracy` message; `tf_spread_log` prints `sust=`. The AR-10 row of `tf_accuracy::SustainedFor` (used by the HUD when `cl_lw 0`) must match the AR-10 constructor (a self-test checks it). A new sniper or marksman weapon sets these three properties.

## Dragunov (P13d, tf-base-54)

`weapon_dragunov` (code `dragunov`, id 24, HUD name DRAGUNOV, Primary slot position 8, class **sniper rifle**) is a semi-automatic scoped sniper rifle in the CS G3SG1's role: the G3SG1's damage and spread formula ([RGD] ReGameDLL `1f16a7f2` `wpn_g3sg1.cpp`, `weapons.h`, `weapontype.h`; every value is cited in `game_shared/weapons/dragunov.h`) and the AR-10's scope and sustained-fire handling. Its model is a third-party download (dev asset, never committed).

- **Magazine:** **10** rounds ([human] 2026-11-30; CS has 20) with a chambered round (10 + 1 after a tactical reload, 10 from empty), new ammo type `762nato` ("7.62 NATO", id 23, MaxCarry 90 = the CS limit kept, box 10, `ammo_762nato`), a new weapon brings 10 loaded + DefaultCarry 30. Reload 3.5 s (the model's is 2.684 s). Semi only, cycle 0.25 s. Speed 210, 150 zoomed.
- **Damage:** the CS G3SG1's 80, range modifier 0.98 per 500 units (`BULLET_PLAYER_762NATO_DRAGUNOV` = 19), distance 8192, no wall penetration (80 / 78 / 76 / 73 / 70 / 67 at 0 / 500 / 1000 / 2000 / 3000 / 4096 units).
- **Sustained-fire accuracy (sniper rule, human):** `SetSustainedAccuracy( 65, 5, 1.5 )` in the constructor and a `SustainedFor` row: drop 5 % per shot (the AR-10's), **min 65 %** (the AR-10 has 70), stable time 1.5 s (1.2 s crouched). Ten shots from 100 % go 95, 90 ... 65 and stay at 65; standing still recovers the whole range in 1.5 s (paused while moving).
- **Spread:** `tf_accuracy` `kDragunov`, Settle kind built like the AR-10: the CS G3SG1 accuracy is a pure function of the time since the previous shot, linear from 0.55 to 0.98 at 0.3 per second (settle time 1.433 s). Standing 0.055 x ( 1 - acc ) (0.0011 settled, 0.02475 right after a shot), ducking 0.035 x ( 1 - acc ), moving 0.15, in the air 0.2025 (the right-after-a-shot value, as the AR-10), unscoped + 0.025 (the zoom picks the tier). **Deviation from the design table D4:** D4 scaled the moving and the unscoped terms by ( 1 - acc ) too; CS and the AR-10 pattern do not (moving is a flat 0.15, unscoped a flat + 0.025).
- **Scope:** one level, FOV 40 (OQ-D3), no crosshair while not zoomed (sniper class), view model hidden zoomed, a shot keeps the zoom, a reload / holster / death drops it, the high resolution pack's 556 px `scope_g3sg1.spr` as the reticle, the CS `zoom.wav` click.
- **Kick:** `tf_recoil::CsSniperPunch` with up 0.75..1.75 and side +-0.75 from the shot's seed (the CS G3SG1 retail branch; the AR-10 uses up 0.75..1.25).
- **Armoury:** CS item 9 (`ARMOURY_G3SG1`, a retail CS item) -> `weapon_dragunov`, appended after the P90's row (`At( 9 )`); `fy_dust_c11` has none, test with `tf_dev_armoury 9`. No `weapon_g3sg1` / `weapon_svd` alias.
- **Assets:** `scripts\import-dev-assets.bat` installs 15 files (all or none): the Model-1 models, the pack's 8-bit fire sound, the CS reload sounds (`g3sg1_slide.wav` as the baked `g3sg1_boltpull.wav`), the dry-fire and zoom clicks, the select icons, the reticle, the 7.62 HUD icon, the shell and the pick-up pair.
- **Tests:** `tf_weapons_selftest` `TestDragunov`, `tf_accuracy_selftest` `TestDragunovProfile` / `TestDragunovSustained` / `TestDragunovPunch`, `scope_selftest` `TestDragunovScope`, `tf_trigger_selftest` `TestDragunovContext` / `TestDragunovModelLength`, `crosshair_selftest` `TestDragunovCrosshair`.

## Free-for-all only (P13a, tf-base-50)

Multiplayer is always free-for-all deathmatch (P13a); there is no team play. `mp_teamplay`, `mp_friendlyfire`, `mp_teamlist`, `mp_teamoverride` and `mp_defaultteam` and `CHalfLifeTeamplay` are removed; `InstallGameRules` returns `CHalfLifeRules` or `CHalfLifeMultiplay` and logs `TFGAMERULES rules=... deathmatch=...`. The `CGameRules` team virtuals, the `game_team_*` entities and the `TeamInfo`/`TeamNames`/`TeamScore` messages stay (inert).

## HK MP7 and the 4.6x30mm ammo (P13b, tf-base-52)

`weapon_mp7` (code `mp7`, id 22, HUD name MP7, Primary slot position 6, class **submachine gun**) is a suppressed full-auto submachine gun that handles like the CS 1.6 MP5 Navy ([RGD] ReGameDLL `1f16a7f2` `wpn_mp5navy.cpp`, `weapons.h`, `weapontype.h`; every value is cited in `game_shared/weapons/mp7.h`). Its model is a third-party "HK MP-7 PDW" (a TMP-based pack made to replace the Condition Zero MP5); it is a dev asset, never committed.

- **Magazine:** 30 rounds, chambered round (30 + 1 after a tactical reload, 30 from empty), new ammo type `46x30` ("4.6x30mm", id 21, MaxCarry 120, box 30, `ammo_46x30`), new weapon 30 + DefaultCarry 90. Reload 2.63 s (the model's is 2.314 s). Cycle 0.075 s. Modes: Semi and Full-Auto, born in Full-Auto (an armoury take gives Full-Auto, P12p); no Burst. Speed penalty 12.0 from its 2.1 kg weight (213 u/s, P14c).
- **Damage:** the CS MP5 Navy's 26, range modifier 0.84 per 500 units (`BULLET_PLAYER_46X30_MP7` = 17), distance 8192, no wall penetration (26 / 21 / 18 / 12 / 9 / 6 at 0 / 500 / 1000 / 2000 / 3000 / 4096 units; head x4, stomach x1.25, legs x0.75).
- **Accuracy:** `tf_accuracy` `kMP7`, Shots kind, the CS formula: standing 0.04 x acc, in the air 0.2 x acc, acc = min( 0.45 + shots^2 / 220.1, 0.75 ); moving x1.5 and ducking x0.5 are the TF extensions; decay 0.4 s then one shot per 0.0225 s, cap 15. Sustained fire: the defaults (drop 1 %, min 70 %, 1.5 s), no `SustainedFor` row.
- **Kick:** `tf_recoil::CsKickBack` with the four CS tiers (air, moving, ducking, standing), direction networked in `weapon_data_t.iuser3` (the FAMAS pattern).
- **Suppressed:** the fire sound is `MP7-1.wav` from Counter Strike RED (`cstrike\sound\weapons\TFM_WPN`, P13f; PCM mono 22050 Hz 16-bit, 0.96 s), **no tracer and no `EF_MUZZLEFLASH` light** (`MP7_TRACER false`, the model parks its muzzle attachments 200 units away), a dim flash and a quiet report for the AI. The shell is ejected (P11h).
- **Class and third-person pose:** the new `WeaponClass::SubmachineGun` keeps the dynamic crosshair; `tf_player_anim` has a row with no hip member, so the weapon's deploy extension (`mp5`, the CS MP5 set in `terror.mdl`) is used and the reload pose plays (`ref/crouch_reload_mp5`). Pistol and Shotgun still have no row.
- **Armoury:** CS item 0 (`ARMOURY_MP5NAVY`, also an `armoury_entity` with no `item` key) -> `weapon_mp7`, appended as the last row (`At( 7 )`). **This supersedes the P12e rule that item 0 is removed**: on `fy_dust_c11` the four item-0 displays are now kept. No `weapon_mp5navy` alias.
- **Animation / assets:** shoot1-3 at random, seeded by the clip count (as the FAMAS). `scripts\import-dev-assets.bat` installs 13 files (all or none): the two models, the pack's `tmp_clipout/clipin/slideback.wav` under the baked `mp5_*` names, the CS `tmp-1.wav` fire sound and dry-fire click, the select icons, the 4.6x30 HUD icon, the pistol shell and the pick-up pair.
- **Tests:** `tf_weapons_selftest` `TestMP7`, `tf_accuracy_selftest` `TestMP7Profile`, `tf_trigger_selftest` `TestMP7Context` / `TestMP7ModelLength`, `tf_player_anim_selftest` `TestSubmachineGunRow` (+ the `mp5` sequences of `terror.mdl`), `crosshair_selftest` `TestMP7Crosshair`.

## FN P90 and the 5.7x28mm ammo (P13c, tf-base-53)

`weapon_p90` (code `p90`, id 23, HUD name P90, Primary slot position 7, class **submachine gun**) is a full-auto submachine gun that handles like the CS 1.6 P90 ([RGD] ReGameDLL `1f16a7f2` `wpn_p90.cpp`, `weapons.h`, `weapontype.h`; every value is cited in `game_shared/weapons/p90.h`). Its model is a third-party download (dev asset, never committed).

- **Magazine:** 50 rounds, chambered round (50 + 1 after a tactical reload, 50 from empty), new ammo type `57mm` ("5.7x28mm", id 22, MaxCarry 100, box 50, `ammo_57mm`), new weapon 50 + DefaultCarry 100. Reload 3.4 s (the model's is 3.444 s). Cycle 0.066 s. Modes: Semi and Full-Auto, born in Full-Auto; no Burst. Speed penalty 17.1 from its 3.0 kg weight (207.9 u/s, P14c).
- **Damage:** the CS P90's 21, range modifier 0.885 per 500 units (`BULLET_PLAYER_57MM` = 18), distance 8192, no wall penetration (21 / 18 / 16 / 12 / 10 / 7 at 0 / 500 / 1000 / 2000 / 3000 / 4096 units).
- **Accuracy:** `tf_accuracy` `kP90`, **Rifle kind with no offsets** (it has the 0.2 rest accuracy that the Shots kind lacks): spread = tier x acc, standing and ducking 0.045, moving 0.115, in the air 0.3; acc = 0.2 at rest, else min( 0.45 + shots^2 / 175, 1.0 ); decay 0.4 s then one shot per 0.0225 s, cap 15. **Deviation:** CS has a hard step above 170 u/s; TF keeps the linear speed blend (1 to `kRunRef`, 225 u/s since P14c) of every profile, as the FAMAS (R-B3). Sustained fire: the defaults, no `SustainedFor` row.
- **Kick:** `tf_recoil::CsKickBack` with the four CS tiers (air, moving, ducking, standing).
- **Not suppressed:** tracer from the muzzle and the muzzle light, fire sound the pack's own 4.7 s `p90-1.wav` (a long echo tail: each shot cuts the previous one on `CHAN_WEAPON`).
- **Class and pose:** `SubmachineGun`: the deploy extension is `carbine` (`{ref,crouch}_{aim,shoot,reload}_carbine` in `terror.mdl`).
- **Armoury:** CS item 2 (`ARMOURY_P90`) -> `weapon_p90`, appended after the MP7's row (`At( 8 )`): on `fy_dust_c11` the two item-2 displays are now kept. **Supersedes** the P12e rule that item 2 is removed.
- **Assets:** `scripts\import-dev-assets.bat` installs 14 files (all or none); the four reload and draw sounds keep their baked `weapons\p90_*.wav` names.
- **Tests:** `tf_weapons_selftest` `TestP90`, `tf_accuracy_selftest` `TestP90Profile`, `tf_trigger_selftest` `TestP90Context` / `TestP90ModelLength`, `tf_player_anim_selftest` (the `carbine` sequences), `crosshair_selftest` `TestP90Crosshair`.

## Primary weapon on the player's back (P13e, tf-base-55)

A living player who carries a Primary-slot weapon (HUD slot 1, `ItemInfo::iSlot` 0) while another weapon (or none) is in hand shows that weapon's `p_` model on the back, hung on the `Bomb` bone of `terror.mdl` so it follows crouch, run and jump. It goes when the primary is selected, dropped (G, a `give` swap) or the player dies, observes or spectates. Pistols are never shown. Single-player and multiplayer; no engine change.

- **Rule (pure, both DLLs):** `tf_back_weapon::Decide( Input )` (`game_shared/weapons/tf_back_weapon.{h,cpp}`): 0 when dead, observing, `EF_NODRAW`, no primary carried, or the primary is the active item; otherwise the primary's id (1..31). `CBasePlayer::TF_BackWeaponId()` fills the input.
- **Network:** the id travels in `entity_state_t::playerclass` of **player** entities (5 bits in `game_dir/delta.lst`, `entity_state_player_t`). **Deviation from the design, which named `iuser4`:** `HUD_TxferLocalOverrides` overwrites the local player's `iuser1..iuser4` with clientdata, so `iuser4` would never reach your own third-person view; `playerclass` is unused for players. `AddToFullPack` sets it; `developer 2` logs `TFBACK player=<n> id=<old>-><new>` once per change.
- **The server's own model (P13m, tf-base-63; the human: "I want client to precache the exact model on the server"):** the client cannot precache anything in GoldSrc/FWGS (only the server does, and the client receives the list: `cl.models[]`; `CL_LoadModel` is only a name search of that list), so the back weapon is drawn with the model **the server precached**, named by its index. `entity_state_t::playerclass` (5 bits) is still the weapon id (it picks the placement row); **`entity_state_t::weaponanim` (12 bits in `delta.lst`, `entity_state_player_t`, = FWGS `MAX_MODEL_BITS`) is the p_ model's index in the server precache list, 0 = none.** The server sends id 0 when the model cannot be resolved, so an id never comes without a model. The client draws `IEngineStudio.GetModelByIndex( weaponanim )` (the call the renderer uses for the in-hand `weaponmodel`) and builds no path; the pure rule `tf_back_weapon::DecideDraw` skips (and warns once per weapon id or per model index, reset on `VidInit`) a missing index, a missing placement, a model the client has not loaded, or one that is not a studio model. **One source for the p_ path:** each weapon header defines `<W>_P_MODEL` (`TF_WEAPON_MODEL( <W>_CODE, "p" )`); the weapon's `Precache`, its `Deploy`, `PlayerWeaponModel()` (a virtual of `CBaseWeaponContext`, `nullptr` by default; `CBasePlayerWeapon` forwards it) and the registry row's `playerModel` all use it. A new weapon defines `<W>_P_MODEL` and uses it in all four places (`TestBackModelSingleSource` fails otherwise). The server resolves the index from the carried weapon instance (`CBasePlayer::TF_BackWeaponModelIndex`) through `tf_back_weapon::ModelIndexCache` (`g_tfBackModelIndex`, reset by `W_Precache`): `pfnModelIndex` scans the whole list and logs on every miss, so it is asked once per weapon id and path; a miss prints `TFBACK server: <path> (weapon id N) is not precached: not drawn on the back` once per map. `data/weapons/<class>.json` stays placement-only (no model path: a second source the server cannot see). `tf_backweapon_debug 1` prints `TFBACK draw ... model=<index> <name>` on the client and `developer 2` prints `TFBACK player=<n> id=<old>-><new> model=<index> <path>` on the server: the two indices are equal. A server without this change leaves `weaponanim` 0 and nothing is drawn (both DLLs ship together). Tests: `TestBackDrawDecision`, `TestBackOnceFlags`, `TestBackModelIndexCache`, `TestBackModelSingleSource`, `TestBackModelDelta`.
- **Client** (`client/tf_back_weapon_draw.{h,cpp}`): one persistent `cl_entity_t` per player slot is added every frame from `HUD_CreateEntities` (`MOVETYPE_FOLLOW`, `aiment` = the player, the weapon's `p_` model loaded once per id; a missing model logs `TFBACK missing model <path>` once). The entity is tagged in its own `curstate.iuser4` (`tf_back_weapon::kRenderTag`, never networked).
- **Renderer hook** (`client/render/gl_studio_draw.cpp`, the follow branch of `AddStudioModelToDrawList`, about 40 lines): for a tagged entity the root matrix is the parent's anchor-bone matrix times the weapon's placement, then the model's own `StudioSetupBones` (a plain bone merge would find no bone of the same name). Skipped silently when the parent has no bones this frame, and in the normal pass of the local player's first-person view (never floats in view; shadows and mirrors still draw it). Anchor bone chain: `Bomb`, `Bip01 Spine2`, `Bip01 Spine` (cached per player model, logged once `TFBACK anchor`).
- **Simple rigid rows (P13j, tf-base-60; replaces the P13g fit, the P13h two-point sling and the P13i attempt):** the weapon's **p_** model (`models/weapons/<code>/p_<code>.mdl`, the in-hand size; the P13p ground row lays the same p_ model on the floor, there is no `w_` model any more), drawn as a free model in its sequence 0 rest pose, rigid on the `Bomb` bone (a child of `Bip01 Spine2`, animated with the upper body since the ancestry gait mask of tf-base-59) times one hand-tuned `Placement` row per weapon in `tf_back_weapon.cpp` (origin and angles in the `Bomb` frame, PrimeXT `matrix3x4( origin, angles )`). Target (human): right side of the back, muzzle up behind the right shoulder, stock leaning about 15 degrees toward the buttocks, flat, close but not inside. The rows were judged on screenshots (behind-right and right side, standing and crouched), no measured gap criteria. The only hard check is `TestBackPenetration` (`tf_player_anim_selftest.cpp`): the gun's deepest point against the back-most skin of the torso, the head and the right arm, `gapMin >= -1.0` u, in idle, run, crouch, crouch-walk and jump, all eight primaries (it also requires a torso footprint within 10 u, so a gun far from the body cannot pass vacuously). The back entity is not frustum-culled by its sequence box (a p_ mesh sits 50 to 70 u from its model origin, so the box around the player origin missed it: the P90 vanished). **Dev aids** (`TF_DEV_TESTS`): `tf_dev_backweapon_id <id>` + `tf_dev_backweapon_ofs "x y z"` / `tf_dev_backweapon_ang "p y r"` nudge one weapon's row live; `tf_dev_backweapon_print` prints the effective row as a C++ line; `tf_dev_backweapon_start <code> [outward]` prints a STARTING row computed once from the p_ mesh's 3D principal axes (thin axis on the back, long axis 15 degrees off the spine, mesh centre 6 u right of the spine at the Bomb bone); `tf_dev_cam_yaw` / `tf_dev_cam_pitch` orbit the third person camera for the screenshots (`cl_chasedist` sets the distance); `tf_backweapon_debug 4` prints one `TFBACK pen` line per second (torso, head, right arm gaps). **A new Primary-slot weapon adds a `Placement` row** (`TestBackWeapon` and `TestBackPenetration` fail without it).
- **Lie flat against the back (P13j2, tf-base-61; the human: "the space between player back and weapon real model is big, the back weapon does not lean toward players back"):** the P13j rows had been moved outward until no pose penetrated, so the guns stood off the back. `tf_dev_backweapon_fit <code> [nearest gap, default 0.5]` refines a row in the standing idle reference pose: the gun's flat side (thin axis) is turned parallel to the back's normal under it (`tf_back_fit::FootprintNormal`, a plane fitted on the torso skin under the gun), its long axis direction is kept projected on the back, and it is moved in along the normal until the nearest point is at the gap. **Standing idle decides**, as self-tests in `TestBackPenetration`: the nearest gap to the torso 0 to 1.0 u and the flat side within 10 degrees of the back; the mean gap over the gun's torso-overlapping part (`MeanGapOverlap`, 2.7 to 5.6 u: a straight gun on a curved back) is printed as information (`TFBACK idle`). The other poses (run, crouch, crouch-walk, jump) keep only `gapMin >= -1.0`: a little sink there is accepted rather than moving rows outward for everyone (the P90 row has a 0.85 gap in idle for this reason). The earlier ceiling of 10 u is gone.
- **The rows are data files (P13l, tf-base-62):** the `Placement` rows are no longer constants in `tf_back_weapon.cpp`. Each weapon has `data/weapons/<weapon class>.json` (the file name is the weapon class: `weapon_mp7.json`; committed in the hl repo under `content/tactical-force/data/weapons/`, copied to the game dir by `scriptsbuild-game.bat`; dev builds also have `weapon_tf_devprimary.json`). Schema version 1: `{ "version": 1, "class": "weapon_mp7", "backWeapon": { "slots": [ { "slot": 0, "origin": [x, y, z], "angles": [p, y, r] } ] } }` (origin and angles in the `Bomb` frame, origin within +-200, angles within +-360; slot 1 is accepted and reserved; unknown keys are ignored everywhere so other per-weapon data can be added later; a newer version is read for the known keys with a warning). The client loads them once at `HUD_Init` (`client/tf_weapon_data.{h,cpp}`, RapidJSON from vcpkg, through the engine filesystem, mod folder first) and fills `tf_back_weapon`'s table (`SetLoadedPlacements`); the server does not load them (it only sends the weapon id). **A missing or invalid file prints `Warning: TFDATA data/weapons/<class>.json: <reason>; <class> is not drawn on the back`, and that weapon is not drawn; it never crashes, and a bad reload keeps the previous rows.** `tf_weapondata_reload` (test build only, P14e) re-reads all files (`TFDATA reloaded N files, M problems`), so editing a file and reloading moves the gun with no rebuild. Dev: `tf_dev_backweapon_fit <code> [gap] [save]` and `tf_dev_backweapon_print [save]` write the effective slot 0 row to the file in the game dir (other keys preserved) and reload; copy it to `content/tactical-force/data/weapons/` to commit. The compiled-in default row (id 0) stays as the `PlacementFor` fallback for an unknown weapon but is never used to draw. **A new Primary-slot weapon adds `data/weapons/<its class>.json`** (`TestBackWeapon`, `TestBackPenetration` and `TestWeaponDataFiles` fail without it).
- **Two back slots (structure only, P13j):** the human wants two primaries on the back in future. Today one primary is shown. `Placement` is keyed by (weapon id, slot) (`PlacementFor( id, slot )`, slot 0 = the right side; slot 1 could be the mirrored left side and falls back to the slot 0 row until it has its own row), `tf_back_weapon::kBackSlots` = 2, the client keeps `kBackSlots` back entities per player (the render tag carries the slot, `MakeTag( id, slot )`), and the pure `AssignBackSlots( carried, n, activeId, out )` picks which primary goes in which slot (the server uses it with the one carried primary: slot 0). **Where the second slot goes:** a second 5-bit field of `entity_state_player_t` in `game_dir/delta.lst` (next to `playerclass`), set by `CBasePlayer::TF_BackWeaponId` from `AssignBackSlots`, read by `tf_back_weapon::BackSlotId( networkedId, 1 )` (returns 0 today) in `TF_BackWeapon_CreateEntities`; then lift the `slot < 1` limit in `AssignBackSlots` and add slot 1 rows. No network field was added. `TestBackSlots` pins that slot 1 is unused and harmless.
- **Cvars:** `tf_backweapon` (client, archived, default 1; 0 hides every back weapon on this client only), `tf_backweapon_debug` (1 logs `TFBACK draw` changes and a one-per-second local state line; 2 also prints the anchor bone axes). `TF_DEV_TESTS`: `tf_dev_backweapon_ofs "x y z"` and `tf_dev_backweapon_ang "p y r"` override every row while set (for tuning; clear them with an empty string).
- **Limits:** `gl_renderer 0` (the engine renderer) does not run the hook, so nothing is drawn there. The back entity skips the frustum cull of its sequence box (P13j).
- **Tests:** `tf_weapons_selftest` `TestBackWeapon` (the rule, the placement table and the every-weapon guard, the tag), `tf_player_anim_selftest` `TestBackAnchor` (`terror.mdl` has `Bomb` under `Bip01 Spine2`).

## Model indices on the network (P13n, tf-base-64; the human: "I need it to be fixed")

Every model index that crosses the network carries the whole FWGS range, 0..4095 (`MAX_MODEL_BITS` 12, `engine/common/protocol.h`).
- **The bug:** `weaponmodel` (the in-hand p_ model, in `entity_state_t` and `entity_state_player_t`) and `viewmodel` (the first-person v_ model, in `clientdata_t`) were 10 bits in `game_dir/delta.lst`. The engine does not cut the high bits, it CLAMPS (`net_encode.c` `Delta_ClampIntegerField`): index 1500 was sent as 1023, so the player saw whatever model sits at 1023 (a wrong weapon, or a sprite or brush that has no studio header and crashes the renderer). A map with about 1000 brush entities, or many precached models, puts every weapon above 1023 (index 1 is the world, then the brush submodels, then every `PRECACHE_MODEL`).
- **The fix:** those three lines are now `DT_INTEGER, 12`. Widths: `weaponmodel` 12 (both structs), `viewmodel` 12, `weaponanim` (the P13m back weapon model) 12, `modelindex` 18 (Valve's, left as it is; wider is harmless). The delta table is sent to every client at connect (`svc_deltatable`), so server and client always agree, with no protocol change. Cost: 2 bits per weapon switch per receiver, 0 in steady state. `game_shared/weapons/tf_net_models.{h,cpp}` holds the constants (`kModelIndexBits` 12, equal to `tf_back_weapon::kModelIndexBits` by `static_assert`) and a pure `delta.lst` reader (`FindField`, `ForEachField`: exact struct and field tokens, comments skipped).
- **Renderer guard:** `client/tf_model_guard.h` `TF_IsStudioModel`; `gl_studio_draw.cpp` treats a `weaponmodel` index that does not name a loaded studio model as "no weapon model" (a third-party server with Valve's 10-bit table, a missing file) instead of reading a NULL studio header. No change for valid models.
- **Logs:** `developer 2` prints `TFNET server player=<n> weaponmodel=<index> <path> viewmodel=<index> <path>` on every change; the client cvar `tf_netmodel_debug 1` prints `TFNET client ent=<n> weaponmodel=<index> <name>` and `TFNET client viewmodel=<index> <name>`. The two sides show the same indices.
- **Padded smoke (`TF_DEV_TESTS` builds):** `scripts\dev-model-pad.bat <N>` copies one small studio model to `dist\x64\tactical-force\models\tfpad\0000.mdl` .. `<N-1>.mdl` (`0` removes the folder; run it again for a second client install). The server cvar `tf_dev_model_pad <N>` (set before the map loads, 0..3300) precaches them first (`TFPAD padded N models: indices a..b`), so every weapon model lands above N. With 3100 every weapon sits at about 3110..3160 (bits 10 and 11 set). Run `scripts\run.bat x64 +developer 2 +tf_netmodel_debug 1 +tf_backweapon_debug 1 +tf_dev_model_pad 3100 +map fy_dust_c11` (add `+maxplayers 4` and a second client for the listen server) and compare the `TFNET` and `TFBACK` lines: all indices are equal and above 3072. Negative control: a 10-bit `delta.lst` in dist shows the client at 1023 with the server at the real index, and `TestModelIndexDeltaWidths` fails. Then `scripts\dev-model-pad.bat 0`.
- **Tests (`tf_weapons_selftest`):** `TestDeltaLstReader` (every branch of the reader), `TestModelIndexDeltaWidths` (the delta.lst the engine loads: every model-index field unsigned, at least 12 bits, pinned widths, and none missing from `kModelIndexFields`: a model field added later fails until it is listed), `TestModelPadHelpers`, `TestWeaponModelGuard`.

## A shot pushes a weapon lying on the ground (P13o, tf-base-65)

A hitscan shot that crosses a dropped weapon (`weaponbox`) or a visible `armoury_entity` pushes it along the horizontal direction of the shot, and it slides on the floor with friction. The bullet is not stopped by the item (it is not cover). Ammo boxes, `item_*` and `func_pushable` are not pushed. The engine never clips a trace against a `SOLID_TRIGGER` entity, so `CServerWeaponLayerImpl::FireBullets` tests each pellet segment against a fixed shot box itself (`tf_item_push_server::ShotScan`: `Begin` once per call, `TestPellet` per pellet, `Apply` after `ApplyMultiDamage`). Pellets of one pull that hit the same item add up to ONE push (damage summed, directions summed and normalised, mean lateral offset for the spin).

- **Speed:** `min( damage * tf_item_push_scale, tf_item_push_maxspeed )` along the horizontal part of the shot direction (a shot straight down pushes nothing); the item's horizontal speed never exceeds `tf_item_push_maxspeed`, however long you keep hitting it. Damage is the pellet damage at the item's distance (`tf_ballistics`).
- **Slide:** `SV_Physics_TFItemSlide` (`server/physic.cpp`), entered from `SV_Physics_Toss` only for a grounded item that answers `TF_ShotPushState()` (`CWeaponBox`, `CArmoury`) with a horizontal velocity. Friction as the player's: `control = max( speed, 60 ); speed -= control * 4 * dt` (frame rate independent), distance `SlideDistance( v ) = ( v - 30 ) / 4` above 60 u/s. Walls damp the velocity by 0.4 (bump sound `items/weapondrop1.wav`, at most every 0.2 s per item), a 4 u ground probe follows a gentle downhill, a ledge makes the item fall (the normal toss path), and a box thrown by the P11d drop still stops when it lands. Items stay `MOVETYPE_TOSS`; pickup, the box expiry and the armoury rules are unchanged. An off-centre hit spins the item in yaw (`SpinFor`, at most 180 deg/s).
- **Defaults:** scale 2.5, max speed 200 u/s: one shot slides an item at most 42.5 u after the last hit (HK USP 13.8 u, Colt Python 26.3 u, P90 5.7 u, Dragunov, AWP and a close M3 pull 42.5 u).
- **Cvars (server):** `tf_item_push` (1; 0 disables), `tf_item_push_scale` (2.5, clamp 0..10), `tf_item_push_maxspeed` (200, clamp 0..400). Constants (friction, stop speed, wall damping, shot box 24 x 24 x 9 u, spin) are in `game_shared/weapons/tf_item_push.h`.
- **Sounds and sparks:** `TE_SPARKS` at the hit point and `debris/metal6.wav` (0.5); both sounds come from the dev install, nothing is committed.
- **Logs (`developer 2`):** `TFPUSH hit item=... pellets= damage= speed=a->b yaw=`, `TFPUSH stop item=... slid= time=`, `TFPUSH bump` (a wall hit above the stop speed), `TFPUSH fall` (the slide left the floor), `TFPUSH skipped` (more than 64 pushable items).
- **Dev command (`TF_DEV_TESTS`, `sv_cheats 1`):** `tf_dev_itempush <speed> [yawDeg]` pushes the nearest weapon within 256 u in front of you without aiming (logs `TFPUSH dev ... predicted=`); `tf_dev_itemaim` turns you to look at the nearest such weapon (`TFPUSH dev aim`), so a test shot hits it (`fixangle`).
- **Not ported from the AMX Mod X plugin:** the 200 u throw of a dropped weapon, the lie-flat tilt, explosion pushes, `func_pushable`.
- Pure module `game_shared/weapons/tf_item_push.{h,cpp}` (plain `Vec3`, no engine types; the server cvar variable is `tf_item_push_on` because `tf_item_push` is the namespace); self-test `TestItemPush` in `tf_weapons_selftest`.

## The p_ model is the world model (P13p, tf-base-66)

A weapon ships a v_ and a p_ model only. Everything that lies in the world (a dropped weapon `weaponbox`, an `armoury_entity`, a map placed `weapon_<class>`) uses the weapon header's `<W>_P_MODEL`, the same single source as Precache, Deploy, `PlayerWeaponModel()` and the registry row; no code sets or precaches a weapon `w_` model (10 fewer model indices per map). `CBasePlayerItem::GetWorldModel()` returns `PlayerWeaponModel()`; `tf_armoury::ModelFor( item )` is the registry row's `playerModel` (`ItemMap::worldModel` is gone).

- **Why the client places it:** a p_ model is posed for the hand (its mesh sits 44 to 61 u above its origin and up to 68 u aside). The item keeps its physics origin and angles; the renderer multiplies the root matrix by the weapon's **ground row** (`ground` key of `data/weapons/<class>.json`: `origin` and `angles` in the item frame, the `matrix3x4( origin, angles )` convention of the back rows), so the gun lies on its side on the floor, centred on the item's origin (lowest point on the floor, barrel along the item's +Y, muzzle at +Y), where the P13o shot box and the pick-up touch expect it. Hooks: `StudioSetUpTransform` (the draw, shadows, decals) and `StudioComputeBBox` (the cull box moves with it), in `gl_studio_draw.cpp`; the origin is unchanged so the lighting stays on the floor. The in-hand gun, the back gun, the view model and `gl_renderer 0` are untouched (there the floor gun shows its raw hand pose).
- **How the client knows the weapon:** `entity_state_t::iuser2` of the item carries `tf_ground_weapon::MakeTag( weaponId )` (`0x2000 | id`; 16 bits in `delta.lst`, no delta or message change). Set by `CBasePlayerItem::FallInit`, `CWeaponBox::SetModelOfContents` (every drop and partial take) and `CArmoury::Spawn`; cleared by `AttachToPlayer` and `PackWeapon`. It rides on an entity the server already sends: nothing new is networked about anything a client cannot see.
- **Rows:** `data/weapons/<class>.json` of every registry weapon (pistols included: `weapon_hkusp.json`, `weapon_coltpython.json` hold only version, class and ground) and the dev primary. `backWeapon` stays required for Primary weapons only; `tf_weapon_data::ParseGround` / `LoadAllGround` / `SaveGroundRow` are separate from the back-row functions. The shipped rows were started with `tf_dev_groundweapon_start <code> save` and judged on screenshots.
- **A weapon without a valid row** (a new weapon, a missing file) lies on the floor with the **automatic row** (`tf_ground_fit::RowFromAxes` on the principal axes of the p_ mesh posed in sequence 0, computed in `HUD_AddEntity` by `TF_GroundWeapon_Prepare`) and prints one warning; it never floats at hand height, vanishes or crashes.
- **Dev aids (`TF_DEV_TESTS`):** `tf_dev_groundweapon_id <id>` with `tf_dev_groundweapon_ofs "x y z"` / `_ang "p y r"` override one row live, `tf_dev_groundweapon_print [save]`, `tf_dev_groundweapon_start <code> [save]` (the automatic row); server `tf_dev_itemview <weaponId> [distance] [elevationDeg] [yawDeg]` (noclip, looks at that weapon lying in the world) and `tf_dev_armoury <item> [count] [distance] [right]` (a level row of armouries). Client cvar `tf_groundweapon_debug 1` logs `TFGROUND draw`. Logs: `TFGROUND box`, `TFGROUND armoury` (server), `TFGROUND auto`, `TFDATA ground:`.
- **The `w_` files** were removed in P14k (tf-base-83): the import script no longer copies a weapon `w_` model, the nine `"w"` asset-path self-test operands are gone, and the ammo pick-up `w_<ammo>.mdl` models and the Half-Life item models stay.

## Anti-wallhack (P13q, tf-base-67)

The server does not send a player or an item to a client that cannot see it, so a cheating client (a custom or transparent model, a modified renderer) has nothing to draw through a wall. `AddToFullPack` (after the PVS check) asks `TF_Occlusion_Decide` ( `server/tf_occlusion.{h,cpp}`, pure rules in `game_shared/weapons/tf_occlusion.{h,cpp}`) for every (client, entity) pair of a culled class: **Culled** (not sent), **ShadowOnly** (sent with `renderfx 73`) or **Full**.

- **What is culled:** players (their in-hand p_ and back weapon travel in the player's entity, so they go with him) and items lying in the world (`CBasePlayerItem`, `CBasePlayerAmmo`, `CWeaponBox`, `CArmoury`, `CItem`, `CItemSoda`, `CCorpse`), by `CBaseEntity::TF_OcclusionClass()` (a new world item overrides it). Not culled: NPCs, brush entities, beams, sprites, effects, lights (`renderfx 71/72`, `EF_DYNAMIC_LIGHT`, `EF_PROJECTED_LIGHT` are always sent). A `MOVETYPE_FOLLOW` model takes its `aiment`'s decision.
- **Off:** `tf_anti_wallhack 0`, single-player, co-op, the proxy (`pSet == NULL`), the portal pass, the client's own entity. Always sent within 48 u.
- **Rule:** a world trace (`ignore_monsters`, `ignore_glass`) from a viewer point (the eye, where the eye will be after the look-ahead, 16 u to each side) to a target point (the box centre, the head, the corners of the box swept by the look-ahead and expanded by the margin) is clear. The look-ahead is ping + interpolation + the recheck interval + 0.05 s, at most 0.5 s. A pair is cached: a clear line keeps it visible for 0.25 s, a hidden pair is rechecked every 0.05 s (players) or 0.2 s (items), the pair that saw it last time is tried first, and a per-frame budget of 1024 traces fails open (the target is sent, never a late pop-in).
- **Cvars (server):** `tf_anti_wallhack` (1), `tf_anti_wallhack_margin` (8 u, 0..64), `tf_anti_wallhack_lead_max` (0.5 s, 0..1), `tf_anti_wallhack_peek` (16 u, 0..32), `tf_anti_wallhack_linger` (0.25 s, 0.1..2), `tf_anti_wallhack_shadows` (1), `tf_anti_wallhack_debug` (1: a `TFVIS host= sent=players/items culled= shadowonly= traces= cachehits= budgethits=` line per client per second; 2: also each `TFVIS host= ent= hidden -> visible` change). `SanitizeParams` clamps a bad value back to its default.
- **Lighting (the shadow of a hidden player and his muzzle flash):** a hidden player whose shadow falls where the client can see (a shadow casting `env_dynlight` within reach, up to 4 lights, shadow points found by tracing from his centre, head and feet away from the light) is sent **shadow-only** (`renderfx 73`): `gl_rmain.cpp` (`R_SetupViewCache`, both loops of the one function) skips such an entity in every pass except `RP_SHADOWVIEW`, so he casts his shadow but is not drawn. While his shadow is in sight a cheating client could ignore the mark and see him (accepted trade-off; `tf_anti_wallhack_shadows 0` is the strict rule). A shooter the client does not draw (absent from the packet or shadow-only) still makes his muzzle flash: `GameEventUtils::FireBullet` calls `TF_RemoteMuzzleFlash` (flash sprite, a shadowed 0.06 s light, gun smoke) at `tf_occlusion::HiddenMuzzleFromAxes` (eye + 24 forward + 6 right - 4 up); a drawn shooter keeps his studio event flash, so it is never doubled. The flash sprite model `models/m_flash1.mdl` is missing on the dev installs (Q16): light and smoke show. Sun shadows (`r_sun_allowed`) are not covered.
- **Accepted leaks (not culled):** sounds (footsteps, reload, gunfire reach the fat PAS; the bomb's beeps are not part of this leak since P15e: they go only to the clients allowed to know the bomb's position), gunfire events (muzzle flash origin and angles to the fat PHS), the portal pass (no Tactical Force map has a portal camera), the radar (it is its own rule, P9).
- **Dev (`TF_DEV_TESTS`):** server `tf_test_vis <client#>` (one `TFVIS test host= ent= class= pvs= near= result=sent|shadowonly|culled traces=` line per player and item at the client's next packet), `tf_test_dynlight [radius]` (a shadow casting `env_dynlight` where client 1 looks); client `tf_dev_vis_dump` (`TFVISCL`: the entities of the current packet) and `tf_occlusion_selftest`. Client log `TFFLASH remote`.

## No flashlight (P13r, tf-base-68)

A player can never turn on a flashlight, in single-player or multiplayer. Removed from the game code: the `impulse 100` toggle, `FlashlightIsOn/TurnOn/TurnOff`, the battery (`m_iFlashBattery`, `m_flFlashLightTime`, the `FlashBat` and `Flashlight` user messages), the `mp_flashlight` cvar and `CGameRules::FAllowFlashlight`, the flashlight HUD (`hud_flashlight.cpp`), the client's projected flashlight (`R_SetupPlayerFlashlight`, `FLASHLIGHT_KEY`, `flashlightTexture`, `gfx/flashlight.dds`), the two flashlight sounds, and the F bind and the Controls row (`kb_def.lst`, `kb_act.lst`). `impulse 100` now falls to the cheat impulses, which ignore it: no light, no sound, no message. An old `config.cfg` with `bind f impulse 100` is left as it is (the key does nothing). `AddToFullPack` masks `EF_DIMLIGHT` out of every player state and `CBasePlayer::Restore` clears it (an older save may hold it), so neither the PrimeXT renderer nor the engine own flashlight code ever draws a player flashlight; the engine is untouched. Map lights, `env_dynlight`, projected lights and muzzle lights are unchanged. `HIDEHUD_FLASHLIGHT` stays as an unused bit of the `HideWeapon` mask.

## Muzzle flash (P13t, tf-base-69)

PrimeXT drew the flash of studio event 5001 as a model, `models/m_flash1.mdl`, which no install has, so no flash sprite was ever drawn (only the light and the smoke). `HUD_MuzzleFlash` (`client/entity.cpp`) now draws a **sprite**: the Counter-Strike `sprites/weapons/muzzleflash1..3.spr` (imported by `scripts\import-dev-assets.bat`, never committed), picked by the model option as the engine `R_MuzzleFlash` does, `( option % 10 ) % 3`, drawn additive, fullbright, random frame and roll, for one frame. The **size** comes from the weapon class (`game_shared/weapons/tf_muzzle_flash.{h,cpp}`): pistol 0.20, SMG 0.30, shotgun and rifle 0.40, marksman 0.45, sniper 0.50, with an empty per-weapon override table for screenshot tuning; a flash whose weapon is unknown uses 0.30. The weapon of a flash is the local player's current weapon for the view model, and the shooter's `weaponmodel` for a player model (P13q's hidden shooters use the same call). The server precaches the three sprites instead of `m_flash1.mdl`.

- **Where the first-person flash sits:** at the **drawn barrel tip**, not at attachment 0. Several third-party v_ models put attachment 0 elsewhere (the Colt Python at the cylinder, the MP7 and P90 by the grip, the AUG by the scope), so `CStudioModelRenderer::StudioViewModelTip` takes the farthest vertex of the view model, skinned with this frame's bones, along the view forward (the arms are behind it), formatted for the world projection like the attachments (`StudioFormatAttachment`; the mirror of P11g and the view-model FOV are covered by it). Attachment 0 stays the fallback. The AWP and AR-10 barrels end outside the screen in first person, as in Counter-Strike.
- **Real-speed visibility (P13u, tf-base-70):** the flash used to live 0.015 s as one temp entity; at 60 fps or less (frame time above 15 ms) the engine freed it before its first render, so only the light and the smoke showed. The first-person flash now lasts `kLifeSeconds` 0.045 s (about 3 frames at 60 fps, 6 at 144, 1 at 30) and is **rebuilt every frame** from `HUD_CreateEntities` (`TF_VmFlash_Frame`) at the view model tip tracked by the renderer (`m_trackTip`), so it follows the gun and the view and is drawn over the view model (`EF_NODEPTHTEST`). A flash of another shooter keeps the temp entity path with the same life. `tf_muzzle_debug 1` also prints `TFMUZZLE vm flash drawn N frames in S s` when a flash ends.
- **Zoomed (P13u):** while the local player is zoomed (any scoped weapon, any zoom level: `TF_ScopeOverlayActive`) the view model fires no flash sprite, **no muzzle light and no muzzle smoke** (events 5001, 5011, 5021, 5031, 5007, 5008): a flash would leak into the scope view, and the light and smoke are part of the same flash. A flash that is alive when the zoom starts ends at once. `tf_muzzle_debug 1` prints `TFMUZZLE skipped zoomed (event N)`. Other players still see the zoomed shooter's third-person flash (`tf_occlusion` / the shooter's own model events are not affected).
- **Debug:** `tf_muzzle_debug 1` prints a `TFMUZZLE ent= vm= weapon= option= sprite= scale= pos=` line per flash; `2` also draws two markers every frame (red: attachment 0, green: the tip). Dev: `tf_dev_muzzle_life <s>` keeps a flash visible, `tf_dev_muzzle_shot`, `tf_dev_muzzle_dump <code>` (attachments and mesh extent of a v_ model).
- **Missing sprites:** one `TFMUZZLE missing <path>` line per sprite and no flash (the light and the smoke stay).

## Test build and real game (P14e, tf-base-72)

One build switch decides which game you get. The CMake option `TF_TEST_BUILD` (OFF by default) defines the macro `TF_DEV_TESTS`
(the one the code already used) and `TF_TEST_BUILD`; `game_shared/tf_build.h` gives `tf_build::kTestBuild`, `tf_build::KindName()` and
`tf_build::DebugLevel( cvar )` (0 in a real build or for a null cvar). Both DLLs log `TFBUILD kind=game|test side=client|server` at start;
the test game also draws "TEST BUILD" at the top right (`hud_test_build_tag.cpp`). In the hl repository `scripts\build-game.bat x64 test`
builds the test game (`.tools\build\primext-x64-test`), the default builds the real game.

- **Test build only:** every self-test (`*_selftest.cpp`), `tf_test_*`, `tf_dev_*`, `tf_hud_test`, `weapon_tf_devprimary`, and the debug cvars
  and commands `tf_anim_debug`, `tf_anti_wallhack_debug`, `tf_backweapon_debug`, `tf_groundweapon_debug`, `tf_minimap_debug`,
  `tf_minimap_dump`, `tf_muzzle_debug`, `tf_netmodel_debug`, `tf_spread_debug` (and its readout), `tf_spread_log`, `tf_tracer_debug`,
  `tf_weapondata_reload`. The code that reads a debug cvar by name (`pfnGetCvarFloat`, `CVAR_GET_FLOAT`) or through a null pointer
  sees 0 when it is not registered.
- **Both builds:** real settings (crosshair, minimap, radar, anti-wallhack, item push, tracer, weapon stay time, `tf_hl_allow`, ...), the
  game logic the tests exercise, `give <code>` and the `TF...` log lines.
- PrimeXT's upstream debug cvars (`r_*_debug`, `phys_debug`, `dump_*`, ...) are unchanged.
- Rule for new code: register a test-only command, cvar, entity, HUD element or self-test under `#ifdef TF_DEV_TESTS`; real-game code never
  depends on a test-only symbol.

## Waypoint navigation (P14b, tf-base-73)

A common, engine-free navigation core (`game_shared/nav/`, compiled into both DLLs) plus a thin server adapter (`server/nav/`). It reads SyPB waypoint files and answers "a path this agent can walk" for the NPC of P14c and, later, a bot. Portions are ported from SyPB (CCNHsK-Dev, GPL-3.0, `4c364fb`): the file layout and load checks, the A* search and its heap, the nearest-waypoint search, the reach / advance / wayzone / stuck logic; credited in `content/tactical-force/licenses/NOTICE.txt`. Not ported: the experience / danger tables, combat, chat, CS rules, the Floyd-Warshall matrices, the waypoint editor.

**File:** `maps/<map>.pwf` next to the map (game folder, then the base), SyPB `PODWAY!` version 7: 80-byte header (magic, version, count 1..1024, map name, author) then 204 bytes per waypoint (flags, origin, radius, 8 links with flags, jump velocity and length). A wrong magic, version, count, size or map name is refused with one `TFNAV load map=<map> result=<error>` line; no file gives `result=missing` and the game runs without navigation. Self-links, links to a missing waypoint and duplicate links are ignored and counted (`ignored=`). Waypoint origins are player hull centres; at load the server traces down to the floor point (`noFloor=` counts failures), marks waypoints in water, and marks a link as a **drop** when the floor along it falls by more than a step between two samples 16 u apart (a ledge; slopes and stairs are not drops).

**Abilities** (`tf_nav::Ability`, a bit mask): walk, run, crouch-move, jump, swim, ladder, drop. `kAbilityFootOnly` = walk | run (the Black Ops NPC), `kAbilityPlayerLike` = all seven (a bot). A crouch waypoint needs crouch-move, a ladder waypoint ladder, a waypoint in water swim, a jump or double-jump link jump, a drop link drop; lift waypoints are never used. `Graph::NodeAllowed` / `LinkAllowed` are the one rule table.

**Search:** A* over at most 1 024 waypoints, cost = link length (x 3 when either end is a crouch waypoint), heap-based, no allocation per call (`SearchScratch`). Results `Found`, `NoPath`, `BadStart`, `BadGoal`, `Disabled`, `Busy` (the server allows 8 searches per frame). `PickRandomNode` picks a waypoint in the same strongly connected component (a path exists both ways).

**Follower** (`tf_nav::PathFollower`, pure): `Update` gives the target point (the floor point, offset inside half the radius for waypoints of radius 32 or more when the probe accepts it), the move style (Walk, Run, Crouch, Jump with its velocity, Ladder, Swim, Drop), and the status Moving / Arrived / Stuck / Failed. A waypoint is reached within max(radius / 2, 24) u in 2D and 40 u in height; the next one is skipped when directly reachable (plain links only, one per update). Stuck = under 8 u travelled in 1 s on the ground; it is reported once with the link, the adapter calls `tf_nav_world::ReportStuck`, and the agent re-plans (three failed re-plans give Failed). The follower never moves anything.

**Learned walkability:** one stuck report makes the agent avoid the link for 10 s (`EdgeBlacklist`, 4 links); two reports block the link for that ability set, map-wide, until the map changes.

**Test build only** (P14e rule): cvars `tf_nav` (on/off), `tf_nav_show` (1 nodes and links near the host, 2 colours: crouch yellow, jump red, camp blue, blocked white), `tf_nav_show_radius`, `tf_nav_debug` (1 path results, 2 follower steps); commands `tf_nav_info` (counts, coverage per ability set, blocked links), `tf_nav_nearest [mask]`, `tf_nav_path <from|here> <to> [mask]` (logs and draws the path for 10 s), `tf_nav_reload`, `tf_nav_stuck <from> <to> [mask]`; client `tf_nav_selftest`. A real build always navigates and has none of them; the `TFNAV load` line and the core API are in both.

**Log lines:** `TFNAV load map=<map> nodes= links= jump= crouch= ladder= lift= water= noFloor= ignored= drop= author="..."`, `TFNAV path from= to= abilities= result= nodes= cost=` (test build, `tf_nav_debug 1`), `TFNAV stuck from= to= abilities= failures= [blocked]`.

**Bot readiness:** a later bot adds a fake client whose think runs the same `PathFollower` with `kAbilityPlayerLike` and turns `Steer` into a user command; nothing here depends on the monster code.

## Player model and animation sets (P12z, tf-base-51)

Every player is drawn with the Counter-Strike `terror.mdl` (a third-party dev asset, never committed: `scripts\import-dev-assets.bat` installs it as `models/player/terror/terror.mdl`; the layout is CS's because the stock engine draws `models/player/<model key>/<model key>.mdl` in multiplayer, and in single-player when `developer` is set). If the file is missing, `ClientPrecache` logs `TFPLAYERMODEL missing ... fallback=models/player.mdl` and the game keeps the HL model (no `Host_Error`). `CBasePlayer::Spawn` uses `g_pszTfPlayerModel` and body 0 (`terror.mdl` body 1 is the C4 backpack; the renderer's "force helmet" body 1 now applies only to `models/player.mdl`); `TF_ForcePlayerModelKey` keeps the `model` userinfo key at `terror` (single-player and multiplayer, no team play since P13a).

The third-person sequence set comes from the weapon class (`tf_player_anim::ForClass`, data in `game_shared/weapons/tf_player_anim.{h,cpp}`):

| Class | Hip (aim, shoot, reload) | While aiming through the scope | Reload pose |
|---|---|---|---|
| Rifle, SniperRifle | `ak47` | `rifle` | yes (`PLAYER_RELOAD`, `{ref,crouch}_reload_ak47`) |
| MarksmanRifle (the AUG A2; P14x phase 2, human pick C2 of 2026-12-02) | `carbine` (the CS AUG hold) | `rifle` | yes (`{ref,crouch}_reload_carbine`, reload pose scaled to 3.3 s as before) |
| SubmachineGun (P13b) | what the weapon deploys with (`mp5` for the MP7) | same | yes (`{ref,crouch}_reload_mp5`) |
| Pistol, Shotgun | what the weapon deploys with (`onehanded`, `shotgun`) | same | no |

"Aiming through the scope" is `CScopedWeaponContext::IsAimingScoped()` = zoomed (FOV 0 < f < 90) or the zoom resume is pending (the shouldered pose stays through the bolt cycle after a scoped shot; a reload, a holster or an unzoom returns to the hip hold: `ak47`, the AUG A2's `carbine`). `CBasePlayer::CurrentAnimExtension()` recomputes it on every `SetAnimation` (called every frame from `PostThink`), so nothing is saved or networked; it logs `TFPANIM ext=<old>-><new> zoomed=<0|1>`. A missing sequence name is logged once (`TFPANIM missing seq=<name>`) and keeps the current sequence.

**Reload pose (P13g):** every weapon class plays its third-person reload pose, pistols and the M3 included (`ref_` / `crouch_reload_onehanded`, `_shotgun`; `HasReloadPose`). The sequence is played at `sequence seconds / reload time` so it ends when the reload ends (USP and Colt 2.0 s in 2.7 s = rate 0.7407, MP7 0.5703, P90 0.5882, AWP 1.0345 ...); the M3's pose covers start + inserts + the pump and is retimed when the pump starts early (Fire pressed, reserve gone). The pose is held until its end time (a jump no longer cuts it) and ends at once on a switch, drop, death or give. Logs: `TFPANIM reload start / retime / end why=done|cancel t=`. The player `framerate` delta uses a 1/256 step (was 1/64).

**Crouch to stand, shots and stair smoothing (P13h, tf-base-59):** (1) PrimeXT's stair smoothing (`StudioSetUpTransform`) took the 18-unit origin step of a duck or unduck for a stair and drew the standing skeleton up to 18 units too low for 0.18 s ("lying down then stand"). It now resets on a hull change (`tf_stair::ShouldReset`: the predicted hull for the local player, `usehull` for others), the server sets `EF_NOINTERP` for one frame on a hull change (`TFDUCK snap`), and the leg blend is not faded on that snap frame. (2) A stance change during the reload pose swaps to the other stance's reload sequence keeping frame and rate (`OtherStanceReload`, `TFPANIM reload stance swap`). (3) Leg jitter on shots: every upper-body sequence change fades the old sequence over 0.2 s, and PrimeXT applied that fade to every bone after the gait layer, pulling the legs toward standing legs on each shot. The gait mask is now decided by ancestry (`tf_gait::BuildGaitWeights`, also fixes the `Bomb` bone, which the old bone-order loop gave to the gait) and an upper-body fade on a player uses 1 - the gait weights (`tf_gait::BlendWeights`). The shot and the reload start no longer set `EF_NOINTERP` (it snapped moving remote players). `tf_anim_debug 1|2` (client cvar) logs one `TFANIMDBG` line per drawn player frame (z, stair, hull, sequence, gait, foot height; level 2 adds the gait frame, the upper sequence, the fading blends and the leg bones with their per-frame change `dlegs`). **Walk / run hysteresis (P13j, from the P13i branch):** `tf_player_anim::PickGaitHysteresis( ducking, speed, airborne, previous )` runs above 150 u/s, or above 120 when the previous gait was Run (`CBasePlayer::m_tfLastGait`); `+speed` walking (about 137) no longer flips walk/run frame by frame. `PickGait` and `kRunGaitSpeed` stay for the existing tests. **Client `ALERT`** (`client/utils.cpp`) passes the formatted text to `Con_Printf( "%s", ... )`: the text used to be re-read as a format, so a `%` in a message printed garbage (an upstream PrimeXT bug, offered upstream with an `Original-fix:` trailer).

Gait: `idle1`, `walk`, `run` (2D speed above 135), `crouchrun`, `crouch_idle`, `jump`/`longjump` (the legs play the jump while the arms keep the weapon); `terror.mdl` has no `deep_idle` and no bone controllers. CS's 9-way aim/shoot blends: `blending[0]` is the pitch (`angles.x * 3`), `blending[1]` the torso yaw column (`tf_player_anim::TorsoYawBlend( view yaw - gait yaw )`, centre 128), written in `StudioGaitFrameAdvance`.

Dev self-test: `tf_player_anim_selftest` (class rows, resolver, gait, torso yaw, the scoped contexts, and the `terror.mdl` sequence table; SKIP when the model is not installed).

## Human NPCs and the Black Ops soldier (P14c)

- **Classes (server):** `CNpcBase : CBaseMonster` (`server/npc/npc_base.*`: the team, -1 = no team, keyvalue `team`; the max health, keyvalue `max_health`, default 100;
  `TF_MonsterAllowed()` answers by the `tf_npc` setting, not `mp_allowmonsters`; no `TF_OcclusionClass` override: NPCs are never culled by the anti-wallhack, P13q/P14c Q12),
  `CNpcHuman : CNpcBase` (`npc_human.*`: the **ability** bit mask of `tf_nav::Ability` (walk, run, crouch, jump, swim, ladder, drop; `HasAbility` / `SetAbility`, keyvalue
  `ability`), one weapon, the navigation adapter, patrol, death drop), concrete `CNpcBlackOps` (`npc_blackops`). `BuildRoute` / `FRefreshRoute` are `virtual` in `CBaseMonster`
  (and `TF_MonsterAllowed`); `CNpcHuman` feeds the standard monster movement from a P14b path planned with its ability mask only. It never uses the Half-Life node graph.
- **Pure modules (`game_shared/npc/`):** `tf_npc_types` (the type rows, the animation names per weapon pose, `RunSpeed` / `WalkSpeed`: a player's speeds with the same weapon; walk = `min( 120, run )`),
  `tf_npc_loadout` (an SMG with the NPC's SMG chance, default 50 %, else a sniper rifle, then a uniform pick inside the class from the registry; the AUG A2, a marksman rifle, is excluded)
  (`tf_npc_spawn_rule`, the "spawn class the rules do not use" rule, was removed by P15a).
- **Black Ops:** model `models/npc/blackops/blackops.mdl` (the Opposing Force Male Assassin, imported by `scripts\import-dev-assets.bat` from `TF_BLACKOPS_MODEL_DIR`, never committed),
  body group 5 (`weapons`) set to `blank` (bare hands), a random head of 3 (group 4), abilities walk | run, health 100, team 12 (`tf_team::kBlackOps`). The weapon is drawn by the client from `pev->weaponmodel`
  (the weapon's p_ model on the bone `Bip01 R Hand`). Patrol: wait 2 to 5 s, a random waypoint of its component at least 512 u away, walk there, repeat; a stuck link is reported to the shared
  learning (`tf_nav_world::ReportStuck`), blacklisted for 30 s, and the path is re-planned. Damage uses the player hit-group multipliers; a small flinch at most once a second.
  Death: `TF_DropNpcWeapon` packs the weapon in a weaponbox (`TF_PackWeaponInBox`, shared with the player drop) with its loaded rounds only, then the model's death animations play.
- **Spawner (`tf_npc_spawner`, P15a):** nothing spawns by itself and no NPC is ever placed on an `info_player_start` / `info_player_deathmatch`, in either build, single-player or
  multiplayer (before P15a four Black Ops appeared on the player spawn class the rules do not use; `tf_npc_test_count`, `tf_npc_test_respawn`, `tf_npc_test_zombies`, `INpcSpawnSource`,
  `tf_npc_spawn_rule` and the `TFNPC spawn pass` lines are gone). NPCs come from a map entity (`npc_blackops`, `npc_zombie`) or, in the test build only, from `tf_dev_npc_spawn`
  (the old name `tf_npc_spawn` was removed in P15n: it is now an unknown command). The real game has no command that creates an NPC.
  `tf_dev_npc_spawn [count] [weapon-code] [side] [team=<n>] [min=] [max=] [reserve=] [dist=] [mission=] [type=blackops|zombie|devplayer]` puts the NPCs in front of the anchor player: the host
  (client 1) when alive, else the lowest-index connected living player; with none: `TFNPC spawn refused: no player to spawn in front of`. `tf_npc 0` refuses every spawn. `tf_npc_break_trial <n> [x y z]`
  spawns its NPC at the given feet point, else at the point the anchor player looks at (4096 u trace, 40 u back, down to the floor), found once when the command runs; nothing free there (or the
  view hits the sky): `TFNPC breaktrial: no free spot near <xyz>` and the trial does not start. An old single-player save that holds a `tf_npc_manager` still loads: the stub entity removes itself.
  Settings in both builds: `tf_npc`, `tf_npc_test_mission` (the default mission of command-spawned NPCs) and the behaviour settings. Test build only: `tf_npc_debug` (1: path results and stuck, 2: patrol goals and path lines),
  `tf_dev_npc_spawn`, `tf_npc_killall`, `tf_npc_info`, and the client `tf_npc_selftest`. Log lines (`TFNPC spawn`, `TFNPC death`) are in both builds.
- **Not in P14c:** attacking (done in P14d, below), voice lines, an FGD entry (the later NPC spawn entity adds it).

## NPC combat (P14d, tf-base-75)

The Black Ops NPC fights with its one gun. No melee and no grenade: `CheckRangeAttack2` returns FALSE and `NpcType::grenadeStrategy` is a reserved null slot (the grenade task fills them).

- **Teams (`game_shared/npc/tf_npc_team`, `CNpcBase::IRelationship`).** A team is an integer, -1 = no team. NPCs of the same team (>= 0) never attack each other and their bullets do not damage each other; every other
  NPC pairing is hostile (a no-team NPC is hostile to every NPC, other no-team NPCs included); every living player is an enemy of every NPC (P14d Q15: `CNpcBase::TeamOf( player )` is -1, the one function a later co-op or
  player-team task changes). Dead monsters, dead players and spectators are never targets; non-TF monsters keep the Half-Life class table. The map keyvalue `team` and the spawner choose the team (a chosen -1 stays -1).
  **Team numbers (`game_shared/tf_team.h`, 2026-12-02):** one enum `tf_team::Team` for players (a later team-play task), player-model NPCs and human NPCs: `kNone` -1,
  `kBlackOps` 12 (the Black Ops default), `kZombie` 13 (the zombie default). So by default the Black Ops spare each other, the zombies spare each other, and the two
  sides fight; any other number >= 0 from the map or `tf_dev_npc_spawn team=<n>` still works.
- **Weapon rows (`tf_npc_weapon`).** One `Spec` per NPC-usable weapon (MP7, P90, AWP, AR-10, Dragunov), built from the weapon header constants (clip, cycle time, reload time, distance, tracer; the fire sound is
  `weapons/<code>/<code>.wav`; the bullet type is the `BULLET_PLAYER_*` row the weapon's own `.cpp` passes to `FireBullets`). A weapon without a row is never given to an NPC (`NpcCanUse`). Two `CombatStyle` rows
  hold the tactics: **SMG** sight 2 048, fires within 1 200, reaction 0.4 to 0.7 s, bursts of 3 to 6 rounds with 0.25 to 0.5 s pauses, aim-in 2 s; **sniper** sight and range 4 096, reaction 0.8 to 1.2 s, single shots at the
  weapon's cycle time, crouched, the scoped spread, aim-in 3 s. `tf_npc_reaction` (both builds, 1.0, 0.25 to 4) scales the reaction times.
- **Behaviour.** `CNpcHuman` schedules: patrol (P14c), chase (run along P14b waypoints to the last known position; the attack interrupts it), engage (stop, face, settle, fire one burst), reload, search (run to the last known
  position, look around 5 s, forget the enemy, back to patrol) and investigate (a heard combat sound or a player's gunfire, or a hit from an unseen attacker: face it, walk there, look around 3 s). It sees in a 120 degree cone
  and, like every Half-Life monster, thinks every 0.1 s (a fast weapon fires the rounds it owes in one think). The line check of the attack starts where the gun is in the aiming pose (chest height), not at the animated
  attachment (the gun hangs low while it runs). The shot starts at attachment 0 of the model.
- **One shot.** `tf_accuracy::ConsumeShot` with the weapon's own profile and `SustainedFor( weaponId )` row (drop per shot, floor, recovery while still; the NPC's real movement and crouch feed `Movement`), then the NPC's aim
  error, then `TF_FireBullets` (`server/tf_bullets.*`, the bullet loop extracted from `CServerWeaponLayerImpl::FireBullets`, so players and NPCs share seeds, range falloff, texture sounds, decals and the P13o item push) with a
  team filter. The weapon's sustained-fire rule is never cancelled by the NPC accuracy (a 100 % NPC still loses accuracy under a long burst). Sound `EMIT_SOUND` on `CHAN_WEAPON`, `EF_MUZZLEFLASH`, a `TE_TRACER` for weapons with a
  tracer (P90), `CSoundEnt::InsertSound( bits_SOUND_COMBAT, ..., 384 )` so other NPCs hear it.
- **NPC accuracy (`tf_npc_aim`).** Properties `min_accuracy` / `max_accuracy` (percent; type row 60 and 97; keyvalues of the same names). 100 % aims at the target `BodyTarget`; 0 % deviates up to 45 degrees in any
  direction (`45 x ( 1 - accuracy / 100 )` degrees, a direction uniform over the disc of the cone, drawn per shot). The current accuracy rises from min to max with `aimTime / aimInTime` (the time the enemy has been in view
  while the NPC stood still; it pauses while the enemy is hidden for under 1 s, outside the view cone or while the NPC moves, and resets after 1 s without sight or on a new enemy).
- **Ammunition (`reserve_ammo`, -1 = unlimited, the default).** A reload takes `min( clip size - loaded, reserve )`, lasts the weapon's reload time, plays the model's reload sequence and resets the accuracy state like a
  player's reload; the P11f chambered round is ignored for NPCs. It reloads when the magazine is empty, or when it has seen no enemy for 3 s and the magazine is below half. With a limited reserve that runs dry it makes no
  more enemies (`IRelationship` returns R_NO), searches and goes back to patrol; it can still be shot. The weapon it drops holds the magazine only, never the reserve.
- **Animation while it fights.** The aiming pose is the first frame of the model's shooting sequence (`standing_mp5` / `standing_m40a1`, crouched for the sniper), held frozen while it settles; during a burst the (looping)
  shooting sequence plays. Walk / run / idle / turn / reload / death use the model activities, which resolve to the same sequences as the by-name table (`Walk_Fixed` 0, `Run_New` 1, `idle1` 7: `TFNPC seqmap`, debug 3);
  the playback rate is the wanted speed over the sequence ground speed (walk 2.85, run 0.41). Test aids: `tf_npc_attack 0` (no enemies: they only patrol), `tf_npc_patrol_run 1` (patrol and investigate at the run speed),
  `tf_npc_info` (one line per NPC: index, state, schedule, weapon, clip, reserve, position), `tf_npc_goto [index|nearest]` (puts the host on a free spot next to that NPC, behind or beside it, in its line of sight, looking at it;
  the spots come from `game_shared/npc/tf_npc_goto`, tested by hull and line of sight in the command),
  `tf_npc_debug 3` logs `TFNPC anim` (activity, sequence, frame, framerate, ground speed) every 0.2 s.
- **Build split (P14e).** Both builds: all of the above and `tf_npc_reaction`. Test build only: `tf_npc_attack` (0 = the NPCs patrol and never fire; always on in the real game), `tf_npc_patrol_run`, `tf_npc_debug 1` adds the `TFNPC enemy`,
  `TFNPC sched`, `TFNPC shot` and `TFNPC reload` lines (`tf_npc_debug 2` adds `TFNPC line blocked` and `TFNPC no attack`), `tf_dev_npc_spawn` takes `team=<n> min=<percent> max=<percent> reserve=<n> dist=<u>`, and the
  client `tf_npc_selftest` groups for the weapon rows, combat styles, teams, aim, reserve, sustained fire and the type row.

## NPC missions (P14f, tf-base-78)

A **mission** is a 32 bit mask on `CNpcBase` (`Mission()` / `SetMission()`, saved in single-player) that decides what an NPC does with no enemy and how far combat may take it. The rules are pure
(`game_shared/npc/tf_npc_mission.{h,cpp}`: `ChooseIdleGoal`, `ClampGoal`, `PickWanderNode`, `BlurNode`, `ChooseHuntTarget`); `CNpcBase` fills `Inputs` and maps the answer to a schedule (P14q: it was `CNpcHuman`), a future bot adapter
fills the same `Inputs`.

- **Bits.** `Hunt` 1 (find and kill an enemy), `Patrol` 2 (walk the map), `Defend` 4 (stay inside a radius of an anchor, the spawn point by default). `Idle` 32 (P14q, see below). Bits 3 and 4 and 6 to 15 are reserved for later shared missions (Escort 8, HoldArea 16),
  16 to 31 for type-specific ones. Unknown bits are kept in the property and ignored by the rules. Defend is a constraint, Hunt, Patrol and Idle are activities.
- **What the NPC does with no enemy (table).**

  | Mission | Idle goal | Combat movement (chase, search, investigate) |
  |---|---|---|
  | 0 (none) | Guard: stands at the anchor, looks around, turns to sounds and enemies, fires at what it can hit, walks back if moved | none |
  | Patrol | random reachable waypoint >= 512 u away, walk, wait 2-5 s | free |
  | Hunt | Hunt at once and always (run), Patrol while there is nothing to hunt | free |
  | Patrol \| Hunt | Patrol; after `hunt_after` s without contact Hunt; a contact (enemy seen, damage taken or dealt) restarts the timer | free |
  | Defend | Wander: a random node inside the area 64 to 256 u away, walk, wait 3-8 s | kept inside the area |
  | Defend \| Patrol | Patrol inside the area (>= radius / 2 away) | inside the area |
  | Defend \| Hunt | Hunt only enemies inside the area plus the leash, else Wander | inside the area |
  | all three | Patrol inside the area; after `hunt_after` Hunt enemies inside the area | inside the area |
  | Idle (P14q) | Idle: stands at the anchor, turns to a new random direction every 3 to 6 s (45 to 180 degrees, either side), a 1-in-3 chance of the type's idle sound per turn; farther than 96 u from the anchor it walks back first | free (chases, searches, investigates like Patrol) |
  | Idle \| Defend (P14q) | Idle at the Defend anchor | inside the area |
  | Idle with Hunt and / or Patrol (P14q) | the row without Idle: **activities win**, the Idle bit is ignored | as that row |

- **Hunt.** `TASK_TF_PICK_HUNT_GOAL`: of the 4 living enemies (players and NPCs of another team) nearest in a straight line, the one with the lowest `tf_nav` path cost (ties: lower entity index; unreachable ones skipped);
  it is kept for 15 s. The goal is the node of that enemy blurred to a random node within 384 u (it does not point at the player), the NPC runs the P14b path and re-plans every 5 s (`TASK_TF_HUNT_MOVE`); a seen enemy,
  a heard combat sound or damage interrupts it and normal combat takes over. A pick that finds nothing reachable makes the NPC patrol for 5 s. The path searches share the 8-per-frame budget of `tf_nav_world`; a busy frame
  retries on the next think.
- **Defend area and leash.** The area is a cylinder (2D radius, 128 u above and below the anchor floor point). Leash = radius + 128 u. A chase, search or investigate goal outside the area is replaced by the area node
  nearest to it (`ClampGoal`, in `TASK_GET_PATH_TO_ENEMY_LKP`); an NPC beyond the leash walks back (`SCHED_TF_RETURN`) unless it sees an enemy it can hit from where it stands.
- **Settings.** Map keyvalues on every NPC: `mission` (a number or names such as `hunt|patrol`, case-insensitive), `defend_radius` (128 to 4096, default `tf_npc_defend_radius`), `hunt_after` (0 to 600 s, default
  `tf_npc_hunt_after`). Defaults when no keyvalue sets them: the type row mission (Black Ops: Patrol) for a placed NPC, `tf_npc_test_mission` for NPCs the test spawner creates. Both builds: `tf_npc_test_mission` (3, Hunt \| Patrol; a number or names since P14q, e.g. `idle`),
  `tf_npc_defend_radius` (512), `tf_npc_hunt_after` (20), `tf_npc_sniper_sight` (4096, 500 to 8192: the sight range of the sniper weapons only).
- **Test build only (P14e).** `tf_npc_mission <index|all|nearest> <mask|names> [radius=<u>] [after=<s>]` (re-anchors the NPC where it stands and restarts the contact timer), `tf_dev_npc_spawn ... mission=<mask|names>`,
  `tf_npc_show_mission 1` (rings for the area and the leash, a line from a hunter to its target, to the host), `tf_npc_info` fields `mission= idlegoal= target= anchor= r= since=`, `tf_npc_debug 1` lines
  `TFNPC mission`, `TFNPC hunt`, `TFNPC return`, `TFNPC hitplayer t=` and `TFNPC ground` (every 0.5 s: the NPC origin above the floor below it, and the lowest foot bone above that floor), `tf_npc_anim <sequence> loop [rate]`, and the client
  `tf_npc_selftest` groups `TestMissionParse`, `TestIdleGoal`, `TestArea`, `TestHuntTarget`, `TestMissionTypeRow`, `TestIdleMission` (P14q).
- **Failure schedule (P14f).** The Half-Life failure schedule (`SCHED_FAIL`) ends in `TASK_WAIT_PVS`: an NPC whose task failed (a blocked path, a busy search) stood still until a player came into its PVS, so a patrol or hunt
  that failed far from every player never resumed (in a P14f run with the player standing at the default start, all four hunters sat in `Fail` for 170 s). `CNpcHuman` answers `SCHED_FAIL` with its own schedule (stop, idle, wait 1 s).

## NPCs break obstacles (P14g, tf-base-79)

An NPC whose way is blocked by a destroyable obstacle shoots it. When the obstacle is the only way to the goal it always does; when there is a detour and the way through the obstacle is shorter it does about one time in three (30 %).

- **Link states** (`game_shared/nav/tf_nav_blockers`): a waypoint link is Open, Breakable (one entity stands on it: `LinkBlockers`, `(from, slot) -> { entIndex, serial }`) or, as before, learned-blocked. A Breakable link is not a walkability failure. The table is agent-agnostic (an NPC or a bot decides with its own `ILinkCost`).
- **Where the table comes from** (`tf_nav_world`): `ScanBreakables` at level start and on `tf_nav_reload` (one human-hull trace per link; the entity hit must qualify, and a second trace ignoring it must reach the end, so a wall that also blocks the link is not a breakable link), and at run time `ReportStuck` traces the stuck link and records a qualifying entity instead of counting a failure (a pushable moved into the way). `StartFrame` (every 0.5 s) clears the links of an entity that is gone, for every agent. One line `TFNAV breakables links=N entities=M` at level start (both builds). Links are not saved: they are rebuilt from the entities at load.
- **Which entities qualify** (`tf_npc_break::Qualifies`): `func_breakable`, or a `func_pushable` with its breakable flag; not trigger-only (`spawnflags & 1`), takes damage, `0 < health <= tf_npc_break_max_health` (300), material not unbreakable glass. The de_dust2_cz crates are trigger-only bomb targets: none qualifies there.
- **Planning** (`CNpcHuman::PlanPath`, called by `BuildRoute`, the stuck re-plan and the hunt pick): the clear search (breakable links closed; the default of `tf_nav_world::FindPath`), and, when a breakable is known on the map, the break search (`ILinkCost`: the link is allowed when this NPC may shoot the entity, and costs `BreakCost` = seconds to break x run speed, from the weapon's damage per second). `tf_npc_break::Decide`: no clear route and a break route -> Break (patrol and wander goals never need it: NoPath); both routes and the break route cheaper -> a roll (`roll < tf_npc_break_chance`, percent); otherwise Detour. The roll is kept per (NPC, breakable, goal) for 30 s (`RollMemo`, 4 entries) so a re-plan does not roll again.
- **Breaking** (`SCHED_TF_BREAK`: stop, `TASK_TF_FACE_OBSTACLE`, `TASK_TF_SHOOT_OBSTACLE`): it starts when the follower stops in front of a breakable link (`Steer::Status::Obstacle`) or when the breakable is within 384 u with a clear line (`CheckBreakAhead`). The aim point is the first of 9 box points (centre, then 8 at a quarter of the half extents) with a clear line. It fires through `TF_FireAt` (the shot path of combat: weapon spread, the sustained-fire rule, magazine, reserve, reload in between; a still target takes the NPC's best accuracy). Done when the entity is gone; the schedule then ends and the normal goal schedule re-plans through the open link.
- **Giving up** (`ShouldGiveUp`): `tf_npc_break_giveup` seconds (15) of shooting, or 2 magazines that did not lower the health, no visible aim point for 1.5 s, or no ammunition. The NPC then avoids that link for 60 s (its `EdgeBlacklist`) and fails the goal. An enemy it can fire at always comes first (`GetSchedule`): breaking resumes afterwards if the goal still needs it, and the give-up clock does not run while it fights.
- **Explosive breakables** (`explodemagnitude > 0`): shot only from outside 2.5 x magnitude of the box with no NPC of its team inside the radius (`ExplosiveSafe`); otherwise the link is not allowed for that NPC at that moment (it detours, or fails). A defending NPC breaks only obstacles whose box centre is inside its area plus leash.
- **Settings** (both builds): `tf_npc_break` (1), `tf_npc_break_chance` (30), `tf_npc_break_max_health` (300), `tf_npc_break_giveup` (15 s). **Test build only:** `tf_nav_breakables` (lists the blocked links), orange breakable links in `tf_nav_show 2`, `TFNPC break ...` and `TFNAV breakable ...` lines at `tf_npc_debug 1` / `tf_nav_debug 1`, `tf_npc_break_trial <n>|stop` (n shortcut decisions on `tf_breaktest`, one summary line `TFNPC breaktrial done ... share=`), and the self-test groups `TestLinkBlockers`, `TestFindPathLinkCost` (nav), `TestBreakQualify`, `TestBreakDecide`, `TestRollMemo`, `TestGiveUp`, `TestAimPoints`, `TestBreakCost` (npc).
- **Test map:** `tf_breaktest` is generated by `scripts/maps/gen_breaktest_map.py` in the hl repo (map and SyPB waypoint file), built by `scripts\build-maps.bat`.
- **A bot** uses the same `LinkBlockers`, `ILinkCost`, `Qualifies`, `BreakCost`, `Decide` and `RollMemo`; only the shooting is the NPC's.

## NPC corpse removal (P14h, tf-base-80)

An NPC's corpse is removed `tf_npc_corpse_time` seconds (server setting, both builds, default 15, clamped 0 .. 3600, 0 keeps corpses) after its death animation ends, at once (no fade), on the server only (clients see an entity removal).

- **Where:** `CNpcBase` (every NPC type). `Killed` marks the NPC dead and sets a failsafe time (5 s after death); `RunTask` arms the removal think when `TASK_DIE` has set `DEAD_DEAD` (that task clears the think, so the timer cannot be set earlier); `MonsterThink` arms it from the failsafe when the animation never ends. The setting is read once, when the count starts. `CorpseThink` logs `TFNPC corpse removed idx= after=` (both builds) and removes the entity. `TFNPC corpse armed` is a debug-level-1 line (test build).
- **Rules:** `game_shared/npc/tf_npc_corpse.h` (`ClampCorpseTime`, `CorpseRemoveAt`, `CorpseFailsafeDue`; self-test group `TestNpcCorpse`).
- **Kept:** the weapon the NPC dropped (its own weaponbox rules); a gibbed NPC is removed by the Half-Life code as before.
- **Save / load:** the state is a plain integer plus `FIELD_TIME` values and `CorpseThink` is a saved function, so a corpse saved 5 s into the count vanishes 10 s after the load.

## Last-shot animation (P14i, tf-base-81)

The round that empties the magazine plays the view model's last-shot sequence, one rule for every weapon (human 2026-12-01: "very important, especially for pistols").

- **Declared once per weapon:** `<W>_LAST_SHOT_ANIM` in the weapon header (the sequence index, `-1` = none) is copied into the registry row (`WeaponEntry::lastShotAnim`). USP 4 and Colt Python 3 (`shoot_empty`); AR-10, AUG A2, AWP, Dragunov, FAMAS G2, M3, MP7 and P90 have no such sequence (`-1`).
- **The rule** (`CBaseWeaponContext`): `LastShotAnim()` is the row's value (`-1` without a row); `PlaysLastShotAnim()` is `m_iClip == 0 && LastShotAnim() >= 0`, asked after the round was taken; every weapon picks its animation with `tf_shoot_anim::ChooseShootAnim( PlaysLastShotAnim(), LastShotAnim(), <normal pick> )`, so a weapon without one plays its normal (random) shoot animation. The fire event carries the animation, so the predicting client and the server play the same.
- **Held pose:** `HoldsLastShotPose()` (same condition) makes `WeaponIdle` return: no idle while the magazine is empty. Held until the reload, a switch or a drop. An empty weapon that is redeployed plays its normal draw. A player's empty weapon stays in hand with the pose held until the player reloads (P15k); a bot's empty weapon with reserve ammo reloads by itself when the animation ends (`tf_reload_gate::AutoReloadDue`, unchanged); with no ammo at all the pose stays.
- **Adding a weapon:** declare `<W>_LAST_SHOT_ANIM` (the v_ model's last-shot sequence or `-1`). The test build self-test `TestLastShotInstalledModels` compares every registry row with the installed v_ model (`tf_shoot_anim::FindLastShotSequence`: shoot_empty, shootempty, shoot_last, shootlast, fire_empty, fire_last, lastshot, shoot_lastround; first match wins) and fails a weapon that ignores a last-shot sequence its model has.
- **Log:** the existing `TFANIM shoot w= seq=` line (both builds, client and server) shows the sequence of every round.

## Studio additive textures (P14j, tf-base-82)

- **Problem:** an embedded 8-bit studio texture has no alpha channel, so the PrimeXT studio renderer (`gl_renderer 1`) drew a texture flagged additive (`STUDIO_NF_ADDITIVE`) as solid: the Black Ops laser beam, the head 02 glass and the head 03 night-vision lens looked like plastic. The engine renderer (`gl_renderer 0`) already drew them additively and is unchanged.
- **Rule** (`client/render/tf_studio_blend.h`, pure): `Classify( flags, textureHasAlpha, alphaToCoverage )` returns `Opaque`, `AlphaTest` (embedded masked texture: the existing alpha-test path, no change), `AlphaBlend` (additive or masked with a real alpha channel, an external HQ texture: the existing path, no change) or `Additive` (additive without an alpha channel). `CastsShadow` is false and `InTransList` true for `Additive`.
- **Additive mesh:** `LoadStudioMaterials` sets the renderer-local flag `STUDIO_NF_TF_ADDITIVE_BLEND` (bit 22 of the material flags, never written to a model file) on an embedded additive material. `AddMeshToDrawList` sends it to the translucent list (never to a shadow or a dynamic-light pass), `ShaderSceneForward` compiles the `ADDITIVE_BLENDING` directive (`scene_studio_fp.glsl`: `rgb * renderamt`, alpha 1), and the draw uses `glBlendFunc( GL_ONE, GL_ONE )` with the depth write off and the depth test on (the beam is hidden behind walls). The old `a = 0.65` additive factor is not used for it. Every other material compiles the shader it had before.
- **Embedded masked textures:** already alpha-tested by the existing path (`GL_AlphaTest`), so they are not changed; no installed model has one.
- **Test build:** `tf_studio_blend_selftest` (the rule, and the texture flags of `models/npc/blackops/blackops.mdl`); `tf_dev_npc_head` (-1 random, 0 to 2 forces the Black Ops head, for reproducible screenshots).

## XM1014 (P14l, tf-base-84)

`weapon_xm1014` (code `xm1014`, id `WEAPON_XM1014` 25, files `game_shared/weapons/xm1014.{h,cpp}`, `server/weapons/weapon_xm1014.{h,cpp}`, `client/events/xm1014_fire_event.{h,cpp}`) is the CS XM1014 on the M3's machinery:

- **Slot:** Primary, HUD position 9 (the last free primary position), `iItemSlot()` 1, class `WeaponClass::Shotgun` (shotgun muzzle flash 50, the P12n crosshair range rule with cone 0.0725). Armoury item 12. Not carried by NPCs.
- **Values ([RGD] ReGameDLL `wpn_xm1014.cpp`):** 7 rounds and 7 given, no chambered round, 32 reserve shells (12-gauge, carry limit 64), 6 pellets, cone 0.0725, 0.25 s cycle, Semi only, idle 0.75 s after a shot, punch 3 to 5 (7 to 10 in the air), top speed from the 4.1 kg loaded weight.
- **Damage:** bullet type `BULLET_PLAYER_12GAUGE_XM1014` (appended to `Bullet`), `XM1014_PELLET_DAMAGE` = `M3_PELLET_DAMAGE * 4 / 5` = 12 (human: floor of 0.8 x the M3's 15, `static_assert`), on the M3 curve: 12 to 590 u, linear to 1 at 1969 u, 1 to 3000 u, nothing beyond.
- **Reload:** the `tf_shotgun_reload` state machine with start 0.55 s, insert 0.3 s, after_reload 37 frames at 30 fps (1.2 s), idle 1.5 s; a shot interrupts it. The shell is ejected at once (no pump delay).
- **Sustained fire:** the defaults (drop 1, min 70, stable 1.5 s, crouching 1.2 s); a 6-pellet pull is one shot. No `SustainedFor` row.
- **Last shot:** `XM1014_LAST_SHOT_ANIM -1` (P14i): the model has no last-shot sequence.
- **Data file:** `content/tactical-force/data/weapons/weapon_xm1014.json` (`backWeapon` slot 0 and `ground`).
- **Assets** (never committed): `scripts\import-dev-assets.bat` (9 XM1014 files, `TF_XM1014_ADDON_DIR`, all-or-nothing): v_ and p_ models, the pack's `xm1014-1.wav` as `sound/weapons/xm1014/xm1014.wav`, the three sounds the model plays from baked paths (`weapons/xm1014_insertshell.wav`, `weapons/xm_cock.wav`, `weapons/de_deploy.wav`), the CS dry-fire click and the CS select icons. The 12-gauge icon and shell come from the M3 block. The import total is 172 files.
- **Tests (test build):** `TestXM1014` (`tf_weapons_selftest.cpp`), `TestXM1014Profile` (`tf_accuracy_selftest.cpp`), `TestXM1014Context` and `TestXM1014ModelLength` (`tf_trigger_selftest.cpp`), `TestXM1014Crosshair` (`crosshair_selftest.cpp`).

## Glock 17 (P14m, tf-base-85)

`weapon_glock17` (code `glock17`, id `WEAPON_GLOCK17` 27, files `game_shared/weapons/glock17.{h,cpp}`, `server/weapons/weapon_glock17.{h,cpp}`, `client/events/glock17_fire_event.{h,cpp}`, `server/entities/ammo_9mm.{h,cpp}`) is the CS 1.6 Glock 18 in semi-automatic mode only (no burst), on the new 9mm ammo.

- **Slot:** Secondary, HUD slot 1 (key 2), position 2 (USP 0, Colt Python 1), `iItemSlot()` 2, class `WeaponClass::Pistol`, HUD name `GLOCK 17`, armoury item 24 (`ARMOURY_GLOCK18`, appended to the table: `At( 0..10 )` keep their indices).
- **Values:** 17 rounds, 17 given, chambered round (17 + 1), 51 reserve for a new weapon; cycle 0.15 s ([RGD] `wpn_glock18.cpp`: 0.2 - 0.05), reload 2.2 s, deploy delay 0.75 s, weight class 5, 0.9 kg for `tf_speed`, no view punch (CS only makes a dummy KickBack call). The shell is ejected from the muzzle point (the model's attachments 0 and 1 are the same point; accepted).
- **Damage:** bullet type `BULLET_PLAYER_9MM_GLOCK17` (appended to `Bullet`; the legacy `BULLET_PLAYER_9MM` is not reused), base damage 28 (human: the CS 25 + 10 % = 27.5 set to the whole number 28), range modifier 0.75, distance 8192: 28 / 24 / 21 / 15 / 11 at 0 / 250 / 500 / 1000 / 1500 u (truncated, then the hitgroup multiplier).
- **Accuracy:** `ProfileKind::Pistol` (`kGlock17`): air 1.0, moving 0.165, ducking 0.075, standing 0.1, each x (1 - accuracy); accuracy 0.6 to 0.9. Sustained fire: the defaults (drop 1, min 70, stable 1.5 s, crouching 1.2 s), no `SustainedFor` row.
- **9mm ammo (`tf_ammo` id 24):** name `9mm`, `9x19mm`, max carry 120, box 30, entity `ammo_9mm` (a pick-up of the ammo table values, as `ammo_46x30`), CS ammo name `9mm`, assets under `models/ammo/9mm/` and `sprites/ammo/9mm/`. The legacy Half-Life ammo name `9mm` (`server/stats.cpp AmmoDamage`) is untouched; TF damage comes from `tf_ballistics`.
- **Animation:** `Fire1` (seq 5) for every round but the last, `Fire_Empty` (seq 6) on the last round (`GLOCK17_LAST_SHOT_ANIM`, P14i: the slide stays back until reload or switch), `Reload` 7, `Draw` 8, `Idle` 0. `Fire_Burst*`, `Idle2-5`, `Draw2` and `Reload2` are never played.
- **Data file:** `content/tactical-force/data/weapons/weapon_glock17.json` (`ground` row only; a Secondary-slot weapon has no `backWeapon` row).
- **Assets** (never committed): `scripts\import-dev-assets.bat` (14 files, `TF_GLOCK17_ADDON_DIR`, all-or-nothing): the pack's default v_ and p_ models, `glock18-1.wav` as `sound/weapons/glock17/glock17.wav`, the four sounds the model plays from `weapons/Glock17/` (Magout, Magin, Slidepull, Sliderelease), the CS dry-fire, select icons, 9mm HUD icon and shell, the Half-Life `w_9mmclip` pair as the 9mm pick-up. Credits (the pack's Credits.txt): models, skins and UV maps Kimono; animations Gooseman (ported by Valve), Strykerwolf (ported by Edisleado / Miesteron), Hav0c (ported by Fisher); sounds Vunsunta; compile Anti-Death. No licence: personal use, dev install only.
- **Tests (test build):** `TestGlock17` (`tf_weapons_selftest.cpp`), `TestGlock17Profile` (`tf_accuracy_selftest.cpp`), `TestGlock17Context` and `TestGlock17ModelLength` (`tf_trigger_selftest.cpp`), `TestGlock17Crosshair` (`crosshair_selftest.cpp`).

## AK-47 (P14v, tf-base-107)

`weapon_ak47` (code `ak47`, id `WEAPON_AK47` 28, files `game_shared/weapons/ak47.{h,cpp}`, `server/weapons/weapon_ak47.{h,cpp}`, `client/events/ak47_fire_event.{h,cpp}`, `server/entities/ammo_762x39.{h,cpp}`) is the CS 1.6 AK-47 assault rifle, Semi and Full-Auto (P15j), on the new 7.62x39mm ammo type. Values: [RGD] ReGameDLL_CS `1f16a7f2` `wpn_ak47.cpp`, `weapons.h:701-719`, `weapontype.h`.

- **Slot:** Primary, HUD slot 0 (key 1), position 10 (XM1014 9), `iItemSlot()` 1, class `WeaponClass::Rifle`, HUD name `AK-47`, armoury item 4 (`ARMOURY_AK47`, appended to the table: `At( 0..11 )` keep their indices). `client/ammohistory.h` `MAX_WEAPON_POSITIONS` is 16 now (10 before; the MAC-10 of P14w takes position 11). Weapon id 28 and 29 (the MAC-10) are the last free ids of the 5-bit `m_iId` (31 is HL's `WEAPON_SUIT`); the next weapon needs the `delta.lst` widening.
- **Values:** 30 rounds, 30 given, chambered round (30 + 1), 90 reserve for a new weapon; cycle 0.0955 s, reload 2.45 s, deploy delay 0.75 s, weight class 25, 4.3 kg for `tf_speed` (top speed 200.4 u/s). Damage 36, range modifier 0.98, distance 8192 (penetration not modelled): 36 / 35 / 35 / 34 / 33 / 30 at 0 / 250 / 500 / 1000 / 2000 / 4096 u. Bullet `BULLET_PLAYER_762X39_AK47`. Not suppressed: bright flash, tracer, the rifle shell offsets.
- **Mode (P15j):** Semi and Full-Auto, born in Full-Auto (`tf_trigger::ModeDef{ kSemi | kFullAuto, kFullAuto }`, the MP7 literal); `switch_fire_mode` (T) cycles Full-Auto -> Semi -> Full-Auto, no Burst; a new weapon from an armoury starts in Full-Auto, a dropped one keeps its mode (P12p). Semi is one round per fresh click with the same cycle time as the minimum gap; the cone is the same in both modes (`PrimaryAttack` reads `ModeForTrigger`, both tiers of `kAK47` are equal). Before P15j the AK-47 was Full-Auto only (`kFullAutoOnly`, which stays defined for its own test).
- **Accuracy:** `ProfileKind::Rifle` (`kAK47`), the CS formula: air 0.04 + 0.4 x acc, moving 0.04 + 0.07 x acc, else 0.0275 x acc; acc 0.2 at rest, 0.35 + k^3 / 200 up to 1.25 (above 1, as CS). Sustained fire: 2 % per shot (see the P12u section). Kick: `ak47::KickFor` with the CS order (moving first, then air, ducking, standing) through `tf_recoil::CsKickBack`.
- **7.62x39mm ammo (`tf_ammo` id 25):** name `762x39`, `7.62x39mm`, max carry 180, box 30, entity `ammo_762x39`, no CS ammo name (the CS AK shares `762Nato` with the G3SG1; TF's `762nato` row is the Dragunov's), assets under `models/ammo/762x39/` and `sprites/ammo/762x39/`.
- **Animation:** `shoot1-3` (seq 3-5) at random for every round, the model has no last-shot sequence (`AK47_LAST_SHOT_ANIM` -1, P14i), `reload` 1, `draw` 2, `idle1` 0. Third person: the CS `ak47` hold with the Rifle set (reload pose scaled to 2.45 s).
- **No NPC use:** no `tf_npc_weapon` row. Muzzle flash type 30 (assault rifle, by weapon id in `tf_occlusion`).
- **Data file:** `content/tactical-force/data/weapons/weapon_ak47.json` (`backWeapon` slot 0 row: started with `tf_dev_backweapon_start ak47`, flattened with `tf_dev_backweapon_fit ak47 save`, muzzle up behind the right shoulder as the FAMAS, judged from screenshots; `ground` row from `tf_dev_groundweapon_start ak47 save`).
- **Assets** (never committed): `scripts\import-dev-assets.bat` (13 files, `TF_AK47_ADDON_DIR`, all-or-nothing): the pack's v_ and p_ models (a reskin of the CS v_ak47, credit in its readme: skin wannabe, redistributed by Zhadow!), and from the Counter-Strike install `ak47-1.wav` as `sound/weapons/ak47/ak47.wav`, the three sounds the model plays from baked paths (`weapons/ak47_clipout`, `ak47_clipin`, `ak47_boltpull`), the dry-fire click, the select icons, the 7.62 HUD icon, the `rshell` shell and the pick-up pair.
- **Tests (test build):** `TestAK47` (`tf_weapons_selftest.cpp`), `TestAK47Profile` and `TestAK47Sustained` (`tf_accuracy_selftest.cpp`), `TestAK47Context`, `TestAK47ModelLength` and `TestTriggerFullAutoOnly` (`tf_trigger_selftest.cpp`), `TestAK47Crosshair` (`crosshair_selftest.cpp`), `TestWeaponSlotTableAK47` (`hud_panels_selftest.cpp`).

## MAC-10 (P14w, tf-base-108)

`weapon_mac10` (code `mac10`, id `WEAPON_MAC10` 29, files `game_shared/weapons/mac10.{h,cpp}`, `server/weapons/weapon_mac10.{h,cpp}`, `client/events/mac10_fire_event.{h,cpp}`) is the CS 1.6 MAC-10 sub-machine gun, Semi and Full-Auto (P15j), on the existing .45 ACP ammo it shares with the HK USP. Values: [RGD] ReGameDLL_CS `1f16a7f2` `wpn_mac10.cpp`, `weapons.h:1446-1464`, `weapontype.h`.

- **Slot:** Primary, HUD slot 0 (key 1), position 11 (AK-47 10), `iItemSlot()` 1, class `WeaponClass::SubmachineGun`, HUD name `MAC-10`, armoury item 3 (`ARMOURY_MAC10`, appended: `At( 0..12 )` keep their indices). Weapon id 29 is the last free id of the 5-bit `m_iId` (31 is HL's `WEAPON_SUIT`): the next weapon needs the `delta.lst` widening.
- **Values:** 30 rounds, 30 given (a new weapon has 30, P15j Q-J2), **a chambered round** (P15j, replaces the P14w open bolt: a reload with a round left gives 30 + 1, from empty 30, the P11f `MAC10_CHAMBER` flag), 90 reserve for a new weapon (the .45 ACP max carry is 100 and is shared with the USP, so a new MAC-10 usually adds only its 30 loaded rounds); cycle 0.07 s, reload 3.15 s, deploy delay 0.75 s, weight class 25, 3.5 kg for `tf_speed` (top speed 205 u/s). Damage 29, range modifier 0.82, distance 8192 (penetration not modelled): 29 / 26 / 23 / 19 / 15 at 0 / 250 / 500 / 1000 / 1500 u. Bullet `BULLET_PLAYER_45ACP_MAC10` (the USP's `BULLET_PLAYER_45ACP` is its own row). Not suppressed: normal report, dim flash, tracer; the shell is the CS `pshell` at `models/ammo/45acp/shell_45acp.mdl` (the USP keeps the HL shell).
- **Mode (P15j):** Semi and Full-Auto, born in Full-Auto (the MP7 literal); `switch_fire_mode` (T) cycles Full-Auto -> Semi -> Full-Auto, no Burst; a new weapon from an armoury starts in Full-Auto. Semi is one round per fresh click (cycle 0.07 s is the minimum gap); the cone is the same in both modes (`kMac10` tiers are equal). Before P15j it was Full-Auto only.
- **Accuracy:** `ProfileKind::Rifle` (`kMac10`, zero offsets like the P90), the CS formula: air 0.375 x acc, otherwise 0.03 x acc (CS has no moving or ducking term: walking and running fire is as accurate as standing); acc 0.15 at rest, 0.6 + k^3 / 200 up to 1.65. Sustained fire: the defaults (drop 1, min 70, stable 1.5 s / 1.2 s crouched), no `SustainedFor` row, no `SetSustainedAccuracy` call. Kick: `mac10::KickFor` in the CS order (air first, then moving, ducking, standing) through `tf_recoil::CsKickBack`.
- **Animation:** the v_ model has 12 sequences: `idle` 0, `reload` 1, `draw` 2, `shoot` x3 (3-5, one at random per round), then the suppressor-stock set 6-11 that is never played. No last-shot sequence (`MAC10_LAST_SHOT_ANIM` -1, P14i). Attachment 0 is the muzzle, 1 the shell ejection.
- **Third-person hold (the human, 2026-12-02: "mac10 is similar [to the TMP]"):** the CS one-handed pistol set `onehanded` (`{ref,crouch}_{aim,shoot,reload}_onehanded` in `terror.mdl`, the set the USP, the Colt and the Glock use). The reload pose (2.0 s) is scaled to 3.15 s (rate 0.635). **The hold extension now has one source per weapon (Q-W2):** each weapon header has `<W>_HOLD_EXT` (the literal its `Deploy` used to pass), `Deploy` passes it, and the new trailing `tf_weapon_registry::WeaponEntry::holdExt` is filled from it for every row; `tf_npc_player::ExtensionFor` reads `holdExt` (the class switch is gone), so a player-model NPC holding a weapon shows the same hold as a player. No existing hold changed (`TestNpcPlayerAnim` keeps the literal list). **The MP7 keeps the MP5 hold; moving it to the TMP-like one-handed hold later is one constant** (`MP7_HOLD_EXT "mp5"` to `"onehanded"`), plus the two test rows that name it (`TestNpcPlayerAnim` `{ "mp7", "mp5" }` and `TestReloadRateLive` `{ "MP7", "mp5", ... }`); the `SubmachineGun` row has no hip member, so no `tf_player_anim` change is needed.
- **No NPC use:** no `tf_npc_weapon` row. Muzzle flash type 30 (SMG, by weapon id in `tf_occlusion`).
- **Data file:** `content/tactical-force/data/weapons/weapon_mac10.json`: `backWeapon` slot 0 row (started with `tf_dev_backweapon_start mac10 -8`, flattened with `tf_dev_backweapon_fit mac10`, then lowered 3 u along the spine so the crouch and crouch-walk poses stay within -1 u while the standing idle gap is 0.66 u; judged from screenshots next to the MP7 and the P90) and a `ground` row (`tf_dev_groundweapon_start mac10 save`: it lies flat like the MP7).
- **Assets** (never committed): `scripts\import-dev-assets.bat` (11 files, `TF_MAC10_ADDON_DIR`, all-or-nothing): the "m10new2" pack's 1_CSCZ v_ and p_ models (credits in its INFO.txt: Ritual Ent., Valve Soft., Ja_To_On_098 / Ja_Exe / Gaben_WT), `mac10-1.wav` as `sound/weapons/mac10/mac10.wav`, the four sounds the v_ model plays from baked paths (`weapons/mac10_clipout`, `mac10_clipin`, `holster-1`, `dryfire_pistol`), the CS `dryfire_rifle` as the trigger click, the select icons (`640hud14` / `640hud15`) and the CS `pshell` as the .45 ACP shell. The model also plays `weapons/mac10_boltpull.wav`, which the **AUG A2 block installs** (the same file name, the Counter Strike RED file; the MAC-10 block has no row for it, so install the AUG A2 block too).
- **Tests (test build):** `TestMac10` (`tf_weapons_selftest.cpp`), `TestHoldExtRegistry` and `TestHoldSetsInstalled` (`tf_player_anim_selftest.cpp`), `TestMac10Profile` (`tf_accuracy_selftest.cpp`), `TestMac10Context` and `TestMac10ModelLength` (`tf_trigger_selftest.cpp`), `TestMac10Crosshair` (`crosshair_selftest.cpp`), `TestWeaponSlotTableMac10` (`hud_panels_selftest.cpp`).

## NPC grounding, straight legs and aim pitch (P14n, tf-base-86)

The Black Ops NPC looks planted and stands on straight legs while it aims, fires and reloads (human 2026-12-01: "floats on the ground", "legs not straight when it shoots", "pushed down while reloading", "looks at the ground when it shoots").

- **Run cadence:** `tf_npc::LocomotionRate` (`game_shared/npc/tf_npc_anim_rate.h`): `Run_New` is authored for 519 u/s, so at 213 u/s it played at 0.41x (slow-motion sprint). The type row (`runRateMin` 0.7, `walkRateMax` 3.0) floors the run rate at 0.7 (chosen by eye from 0.41 / 0.55 / 0.7 / 0.85; some foot slide accepted) and caps the walk. Test build: `tf_npc_run_rate_min` overrides the row.
- **Stairs and ramps (draw only):** `client/tf_npc_ground_draw.cpp`, called from `HUD_AddEntity`: for a `models/npc/` entity it traces straight down (world only) and lowers the drawn origin by the gap to the floor under the centre when the gap is 0.5 .. 18 u and the vertical speed is below 200 u/s (`tf_npc_ground::TargetOffset`); a lower target is eased at 160 u/s, a higher one taken at once. The server origin, hitbox and shots do not change. Reason: the NPC is a 32 u box, so on a stair edge it hangs up to 16 u above the lower step until its back edge clears.
- **No contact shadow:** the P14n dark disc under each NPC was removed (human, 2026-12-02): NPC shadows come from PrimeXT's dynamic lights, like every other model.
- **Legs layer:** `delta.lst` sends `gaitsequence` for `entity_state_t`; `AddToFullPack` copies it for non-players; `CNpcHuman::ApplyFireLegs` sets `pev->gaitsequence` to the type row's `fireLegs` (`idle1`, chosen over `combatidle` by eye) with `pev->fuser1 = 0` during a standing aim, shot or reload, and clears it for every other action and for the sniper's crouch (the sniper keeps kneeling). Nothing else uses `fuser1` on an NPC. The existing renderer gait layer plays it; its root bone weight is 1 for an NPC too (`tf_npc_ground::kGaitRootWeight`), because the root carries the height (idle1 30, `standing_mp5` 26.8, the reload kneel down to 4): a half weight made the reload sink. The upper body keeps the firing sequence (the drawn gun is about 3.5 u higher and the aim pose is 11 degrees more upright than in the sequence; the server muzzle and shots are unchanged).
- **Aim pitch:** the firing sequences have a pitch blend (-45 .. 45) and the head a controller (-30 .. 30); nobody set them for an NPC, so they stayed at the minimum (looking at the ground). `CNpcHuman::UpdateAimPitch` (each think) sets both from the gun to the enemy's box centre while aiming, firing or reloading (`tf_npc_aim::PitchToward`, positive = down, model value inverted: a positive blend aims up), centred otherwise. The shots always went toward the target (`TF_FireAt`), this was visual only.
- **Test build only:** `tf_npc_run_rate_min`, `tf_npc_fire_legs` (a sequence name or `none`), `tf_npc_force_pitch`, client `tf_npc_ground_snap`, `tf_npc_gait_root`, `tf_npc_ground_debug` (`TFNPCDRAW`), `tf_npc_debug 2` (`TFNPC pose`, `TFNPC pitch`). Self-tests: `TestNpcLocomotionRate`, `TestNpcGroundDraw`, `TestNpcTypeAnimColumns`, `TestNpcDeltaGait`, `TestNpcGaitNoRoot`, `TestNpcAimPitch`.
- **Files outside the NPC code:** `client/render/tf_gait_mask.h` (`rootWeight` parameter, default 1 = unchanged for players) and two call sites in `client/render/gl_studio_draw.cpp` (a player passes 1, an NPC `TF_NpcGaitRootWeight()`).

## NPC corpse lies on the floor (P14o, tf-base-87)

Human decision 2026-12-01: when a human NPC dies its body ends on the floor under it, never hanging, never sunk, standing or crouched alike, for every human NPC type.

- **Found (tf-base-86, test build, de_dust2_cz):** the 32 u box rests on a stair edge, a step corner or a ramp, so a body killed there hung 16 u (stairs, top edge) or 2.4 u (ramp) above the floor under its centre (`TFNPC corpse settled gap=16.0`), and TASK_DIE shrinks the hull but nothing made the body fall (`FL_ONGROUND` stays set). A body with `FL_ONGROUND` stuck in the air stayed 132 u up, one sunk by 10 u stayed sunk. Flat ground, running, the kneeling sniper and a fall the engine already handles were fine (gap 0).
- **Rule (shared base, `CNpcBase::SettleCorpse`, so every human NPC type inherits it; no type can switch it off):** while `DEAD_DYING` a body that rests on its box falls with gravity onto the floor straight below its centre (`tf_npc::CorpseFallStep`, 800 u/s^2, never past the floor, a sunk body is raised at once); when the death animation ends (`TASK_DIE`) one final settle puts the box on the floor, whatever the previous steps did. The floor is a world-only trace from 24 (then 72) u above the origin down 2048 u. Logged once per death: `TFNPC corpse settled idx= gap= after= lowfoot= lowbone= floorz= moved= seq= onground_before=` (both builds).
- **P14h unchanged:** the 15 s count still starts when the death animation ends (`CNpcBase::RunTask` settles, then arms the timer); the failsafe still works.
- **P14n client snap:** a corpse is at gap 0 after the settle, so the draw-only snap changes nothing for it; while it is still dying the snap and the fall agree (both end on the floor).
- **Test build only:** `tf_npc_corpse_ground 0` restores the old behaviour (before / after evidence), `tf_npc_setpos x y z [air]` moves every living NPC (without `air` the box keeps `FL_ONGROUND`, so it hangs like a real one on an edge). Self-test `TestNpcCorpseGrounded` (pure rule, and every type row is a registered `npc_` class using the one base path).

### Corpse rest on stairs (P14o, tf-base-89)

The model is fine (`diesimple` last frame: lowest vertex -1.4 u, lowest bone 3.7 u, measured offline); the float was the box: a body lying across 2-3 steps rests on the box centre only. At the end of the death animation `CNpcBase::SettleCorpse` now also traces down under every bone (`BodyRestClearance`, radius `kCorpseBoneRadius` 3.5, a bone more than `kCorpseIgnoreSink` 24 below its trace is ignored as inside a wall) and moves the body by `tf_npc::CorpseRestMove` (clamped +-48 u) so that its lowest-clearance point touches the step under it: a hanging body is lowered, one inside a higher step is raised. A body across several steps cannot satisfy every step: with the touching point on one step, a part of it can stay up to about 16 u inside a higher one or hang over a lower one (log `restafter`). Test build: `tf_npc_place x y zhint yaw`, `tf_npc_force_death <act>`, `tf_npc_camcorpse lookYaw dist`, `tf_npc_camside`, client `tf_npc_ground_debug 2` (`TFNPCDRAW corpse`). Log: `TFNPC corpse settled ... restbefore= restmove= restafter=`.

## No weapon selection menu (P14p, F14.16)

There is no weapon selection HUD (the Half-Life bucket menu) and the old fast-switch cvar is gone.

- **Slot keys** (`slot1`..`slot10`) put that slot's weapon in hand in one press: `WeaponsResource::SelectSlot` (client/ammo.cpp) asks `tf_weapon_select::DecideSlotPress`
  (game_shared/weapons/tf_weapon_select.cpp). A slot with several weapons cycles among them in position order and wraps; wrapping back to the weapon in hand
  does nothing. Nothing happens when the slot is empty or beyond the last slot, the weapon in hand is the only one of the slot, the player is dead or observing,
  the weapon HUD is hidden, or nothing is carried. No sound, no menu, and the fire button is never swallowed. A HUD text menu that is open still takes the number keys.
  Each press logs `TFSLOT slot=<n> action=<select|none> reason=<reason> weapon=<classname|->` (`Con_DPrintf`, both builds).
- **Q (lastinv)** is unchanged. **invnext / invprev** (the mouse wheel by default) stay hooked as silent no-ops so an old bind never reaches the server as an
  unknown command. "Previous weapon" and "Next weapon" are gone from the Controls menu (`kb_act.lst`) and from the default binds (`kb_def.lst`: wheel, `[`, `]`);
  a player's own `config.cfg` is not rewritten. `cancelselect` always opens the game menu.
- **The server enforces the same rule** (`tf_weapon_select::AllowSwitch`): `CBasePlayer::SelectItem` and client prediction (`HandleWeaponSwitch`) refuse a switch
  when the weapon in hand cannot be put away (`CanHolster()`), so prediction and server agree.
- **Empty weapons are selectable (CS behaviour):** every TF weapon's `GetItemInfo` sets `p->iFlags = ITEM_FLAG_SELECTONEMPTY`, and `CBaseWeaponContext::CanDeploy`
  returns true for it. **A new weapon must set `ITEM_FLAG_SELECTONEMPTY`** (`tf_weapons_selftest` fails otherwise). Side effect (not an empty-weapon switch, P15k leaves it): the auto-switch after a drop or a `give` swap
  may pick an empty weapon.
- The weapon pick-up history still draws. A line for the old fast-switch cvar in an old `config.cfg` prints the engine's one-time unknown-command line.
- Self-tests (test build): `TestSlotPressDecision`, `TestAllowSwitch`, `TestSelectOnEmptyFlag`, `TestRemovedMenuCvar`, `TestDefaultKeyLayout` in `tf_weapons_selftest`.

## Shared NPC base and the Idle mission (P14q, tf-base-91)

Everything a non-gun NPC shares with the Black Ops moved from `CNpcHuman` down into `CNpcBase`, in one copy, so a new type (the P14r zombie) gets it without a copy: the ability mask (`Ability()`, keyvalue `ability`),
the waypoint path following and its grounding while moving (`BuildRoute`, `FRefreshRoute`, `Move`, stuck handling; `npc_base_nav.cpp`, every nav query takes `FeetPos()`, the bottom of the box), the obstacle break plan (search, roll
memo, give-up, `SCHED_TF_BREAK`), the missions (idle goal, hunt, leash), hearing (`IgnoreConditions`), the investigate memory, the player hit-group damage multipliers (`TraceAttack`), the shared schedules and tasks
(`npc_base_ai.cpp`: patrol, chase, search, investigate, hunt, wander, guard, guard turn, return, break, fail, idle) and `GetSchedule`. The dead body on the floor (P14o) was already there and no type overrides it.
`CNpcHuman` keeps the weapon, accuracy, magazine, reload, `TF_FireAt`, engage, the aim pose and legs and the shots at an obstacle.

- **Hooks of a type** (`protected virtual` in `CNpcBase`): `DefaultAbilities`, `CanFight` and `CanHitFromHere` (pure), `CombatSchedule` (pure: the schedule while in combat), `FlinchSchedule`, `IdleTopUpSchedule`, `WantedSpeed`,
  `BreakDps` (0 = it never breaks an obstacle), `BreakFacePose`, `BreakAttackStart`, `BreakAttackStep` (the per-think attack on the obstacle), `TypeThinkEarly` / `TypeThink` (the type's per-think work inside
  `PrescheduleThink`), `InfoGun` (the gun fields of `tf_npc_info`), `FacesUnreachable`. A new type implements what it needs and inherits the rest.
- **Save / restore.** The moved fields keep their names and now live in the `CNpcBase` block; a save made before P14q keeps them in the `CNpcHuman` block, so they load as 0: `CNpcBase::Restore` puts the type's
  default ability mask back, the hunt and investigate state restarts. Missions were already in `CNpcBase` and load unchanged.
- **Idle mission (bit 32).** Idle decides the idle goal only when it is the only activity (Idle, or Idle | Defend: the idle spot is the Defend anchor). On seeing a player (new enemy, `SEE_ENEMY`) or hearing gunfire
  (a combat or danger sound, or a player sound of volume >= 400) the NPC leaves `SCHED_TF_IDLE`, fights, loses the target, searches the last seen spot (`SCHED_TF_SEARCH`, 5 s), then walks back
  (`SCHED_TF_IDLE_RETURN`: like `TfReturn`, but a new enemy or a heard shot interrupts it) and idles again. Off the waypoints it idles where it stands and still fights. When the walk back fails twice in a row (no path)
  it logs `TFNPC idle idx= return failed: idling here dist=` once and idles where it is until the next new enemy. An enemy it has no path to is faced, not chased, for 3 s (`ChaseBlocked`, Idle bit or a type
  whose `FacesUnreachable()` is true); the Black Ops still shoots it from there. The pure rules are in `tf_npc_mission` (`IdleLookDelay`, `IdleLookYaw`, `IdleWantsReturn`, `SettingMask`, `ChooseIdleGoal`).
- **Settings.** `mission=idle` (map keyvalue), `tf_npc_test_mission idle` (both builds), test build `tf_npc_mission <index|all|nearest> idle`, `tf_dev_npc_spawn mission=idle`; `tf_npc_info` shows `mission=idle idlegoal=idle`.
  The test commands work on every `CNpcBase` (living or dead), not only `npc_blackops`. Debug 2 logs each look direction: `TFNPC idlelook idx= yaw= next=`.
- **Self-test** (test build): `TestIdleMission` in `tf_npc_selftest`.


## Player-model NPCs and the zombie (P14r, tf-base-92)

`CBaseNpcPlayer` (derives `CNpcBase`, not `CNpcHuman`; `server/npc/npc_player.{h,cpp}`) is the base of the NPCs that use a player model: drawn and animated like a player, moving along the P14b waypoints at player speeds, but
**not a bot and not a client** (no player slot, no scoreboard entry, no player count, no join / leave message, no frag; `TF_OcclusionClass` is not overridden, so it is never culled, nor its weapon). The first type is the
zombie, `CBaseNpcPlayerZombie` (classname `npc_zombie`, `server/npc/npc_zombie.{h,cpp}`); the test build adds `npc_dev_player` (`npc_dev_player.cpp`: a player-model NPC that holds a weapon, for the screenshots).

```
CBaseMonster
  CNpcBase                         (team, mission, abilities, paths, missions, hearing, breaking pipeline, corpse)
    CNpcHuman -> CNpcBlackOps      (npc_blackops, unchanged)
    CBaseNpcPlayer                 (new, abstract)
      CBaseNpcPlayerZombie         (npc_zombie)
      CDevNpcPlayer                (npc_dev_player, test build only)
```

- **Centred origin.** A player-model NPC's origin is the CENTRE of the player hull (`-16 -16 -36 .. 16 16 36`, crouched `-18 .. 18`), like a player, because a CS player model is drawn with its origin at the hull centre.
  The mapper's box in the FGD is the same box. `FeetPos()` (origin + mins.z) is what every nav and mission query takes; the route points are filled at origin height (floor + `-mins.z`). `tf_npc_spawner::SpawnPlayerNpcAt`
  takes the feet and adds 36.
- **Corpse.** `CNpcBase::Killed` records `m_flTfFeetDepth` (`-mins.z` of the living hull: 0 for the Black Ops, 36 standing / 18 crouched for a player-model NPC) and `SettleCorpse` puts the dead origin at `floor + feetDepth`
  (the Half-Life dead box would otherwise put a centred origin on the floor). The bone scans cover `min( 27, the model's bone count )` bones (`zombie.mdl` has 24). Both are identical for the Black Ops. The client draw-only
  grounding (P14n) measures the gap from the feet (`origin.z + curstate.mins[2]`), not from the origin. A crouched zombie dies with the sequence `crouch_die`.
- **Animation, like a player (D4).** The server drives it: `pev->sequence` is the upper body (`ref_aim_<ext>` / `crouch_aim_<ext>`, the `*_shoot_*` / `*_reload_*` sequence while an action plays; `ext` is `knife` with no weapon, else
  the weapon class's extension, `tf_npc_player::ExtensionFor`), `pev->gaitsequence` is the legs (`tf_player_anim::PickGaitHysteresis` from the measured 2D speed: idle, walk, run, crouch idle, crouch move, jump), `fuser1` is the gait
  frame advanced by the distance moved (`CalcGaitFrame`), `blending[0]` the aim pitch toward the enemy it sees, `blending[1]` the centred torso column. In water the whole body plays `swim` / `treadwater`. The client draws the legs layer
  for any entity with a gait sequence (P14n). `CBaseNpcPlayer::SetActivity` only records the activity (the animation step picks the sequences; a death activity plays whole-body), and the animation step runs after the Half-Life
  think, which may reset the sequence for a fidget. `m_flGroundSpeed` is set from the stance every `Move` (run 250, walk 120, crouch `CrouchSpeed` = 0.333 x run, swim 0.8 x run) divided by the playback rate (`MoveExecute` multiplies it).
- **Movement styles.** Walk, run and crouch-walk go through the monster route; a jump and a drop are flown by velocity (`ExecuteStyle`, a `CNpcBase::Move` hook: the link's `jumpVelocity` when it can reach the target, else a ballistic
  velocity; air steering toward the target; the route window is filled again on landing; the fourth launch toward the same node reports the link stuck); swimming sets `FL_SWIM` and the 3D velocity; a ladder link is never taken (no ladder
  ability bit). A crouch link is walked ducked: `SetDucked` switches to the duck hull (origin -18, the feet stay), and `tf_nav_world`'s `HullProbe` uses the duck hull for an agent whose box is 36 u high. The NPC stands up
  again once the standing hull fits.
  Off a crouch link (the walk to the final goal: a target in a nook only a crouched player fits in) `UpdateAutoDuck` ducks like a player when a standing-hull trace 32 u
  toward the route point is blocked and a duck-hull trace is clear (`tf_npc_player::AutoDuckStep`), and stands again once the standing hull is clear; a crouch-link duck
  is never undone there. Before (2026-12-02, human report) the zombie stopped at the nook mouth, failed the standing walk every second and never struck.
  **Crowding is not a wall** (`CNpcBase::BodyInTheWay`, 2026-12-02, human report): a stuck walk or a failed walk to a waypoint is learned (`ReportStuck`, two failures
  block the link for the ability set) and avoided only when no living monster or player stands in the way (a hull trace 48 u toward the next point; a dying or dead body counts too). Before, zombies
  queued behind the one striking learned the links into the spot as blocked, and once it died they had NoPath and only stood facing the target. `TFNPC crowd` logs a skip.
  **Closing in** (`CBaseNpcPlayerZombie::Move`, 2026-12-02, human report): the chase route ends at the target's origin, inside its body, and the stock monster walk checks
  the whole remaining segment, so a target a few units out of reach (each strike pushes a player back) was never approached and the zombie stood still. Near a seen
  target (160 u, height within 40 u, a clear crouched-hull line) it walks straight at it (`WalkToward`, ducking by `UpdateAutoDuckToward`). When another body blocks
  that line it goes to the nearest free spot of 12 around the target (36 u out; `FreeSlotAround`, `TFNPC slot`), or waits facing the target when none is free.
  **A dead NPC frees its waypoints** (`CNpcBase::FreeNavAroundBody`, 2026-12-02, human report): a dying or dead body counts as crowding in `BodyInTheWay` (it was a
  wall, so bumping into a dying body learned the link blocked for the whole map). When an NPC dies, and once more when its body lies flat (`DEAD_DEAD`), the
  failures on every link from or to a node within 128 u of it are forgotten map-wide (`tf_nav_world::ForgetNear`, every ability set) and in every NPC's own
  blacklist (`EdgeBlacklist::ForgetTouching`). `TFNAV freed idx=<n> (died | lies flat) nodes= learned= blacklist=` logs it.
  **A dead body never blocks** (2026-12-02, human: "right after the NPC dies, don't make it block the way"): `CNpcBase::Killed` sets the box 1 u high (same
  footprint and bottom) at once, as Half-Life does only when the death animation ends, so players and NPCs step over it from the moment its health reaches 0.
  The zombie's free spots (`LivingBodyAt`) and its wait for room count living bodies only.
  **No waypoint route** (2026-12-02, human report): `NearestReachableNode` also tries the crouched hull for a crouch-capable agent (a target in a crouch-only
  spot had no reachable node, so no path and the zombies stood far away facing it); and a zombie with no route walks straight at a target it sees in a clear,
  level line within 600 u (`CBaseNpcPlayerZombie::BuildRoute`, `TFNPC direct`; it gives up after 2 s without progress).
- **Hand weapon.** `GiveHandWeapon` (the registry `playerModel`, the server's model index) supports one weapon; the zombie never holds one (its row has `holdsWeapon` false). No back weapon.
- **Zombie.** 100 HP (`health` keyvalue), run 250 / walk 120 u/s, team 13 (`tf_team::kZombie`), faction 1 (zombies are allies of every zombie, whatever the team: `tf_npc_team::Party`; it attacks every living player and every non-zombie NPC that is
  not on its team; the Black Ops shoot it). Sight and reaction as the Black Ops (SMG style). Hit-group multipliers on the damage it takes; pain / death / idle (`brains`) / alert (`madness`) sounds.
  **Melee** (`tf_npc_melee`): primary 15 HP at 48 u reach every 0.4 s; secondary 65 HP at 32 u reach every 1.1 s; flat damage (`TakeDamage` directly, no hit-group multiplier); the decision comes when the primary is ready: the secondary when
  it is ready and in reach with a 1-in-3 chance, else the primary; the target must be alive, in sight, in front (`dot >= 0.7`) with no wall between; within the primary reach but not in front, it turns to the target (a blocked walk kept it facing the wall). The strike is applied at once (the swing plays on the upper body, the legs keep
  running). `SCHED_TF_MELEE` stops it within 28 u of the target's box; farther it chases (strikes happen on the way) and the route is refreshed toward a moving enemy every 0.5 s. A breakable in its path is hit with the primary attack
  until it breaks (`BreakReach` 40 u, then the P14g give-up). No flinch (the model's flinch sequences have no activity).
- **Missions.** `idle` (P14q), `hunt` (P14f, the default) and `patrol` (the P14f Defend mission around its spawn, radius 512 by default, keyvalue `patrol_radius`); the zombie's name table says `patrol` for the Defend bit (`tf_npc_mission::ZombieNames()`).
- **Map entity** `npc_zombie`: keyvalues `team`, `mission`, `health`, `patrol_radius`, `model` (default `models/npc/zombie/zombie.mdl`; a missing file logs `TFNPC model missing` once and the default is used); in `content/tactical-force/tactical-force-cs.fgd`.
  `team`, `health`, `max_health` and `model` are entvars keys: the engine side applies them before `KeyValue` runs, so `CBaseNpcPlayer::Spawn` reads `pev->team`, `pev->health` / `max_health` and `pev->model`
  (team 0 is the entvars default, so a map cannot choose team 0: use -1 or 1 and up).
- **Walking like a bot.** A waypoint walk of a player-model NPC is its own step (`WalkToward`): the desired direction first, then 25, 50 and 80 degrees to either side, so a wall corner is slid along (the stock monster walk stops at
  it); a node 18 to 46 u above the feet and close is jumped onto (the waypoint file counts it as walkable); a walk the engine still refuses is learned as a blocked link (`TFNPC blocked`) and avoided for 30 s.
  The route window always starts at the follower's current node. The Black Ops keeps the stock monster walk.
- **Corpse rest.** `CNpcBase::SettleCorpse` repeats the rest move (at most 4 passes) until no bone is below the surface under it; a Black Ops never needs a second pass (restafter 0).
- **Muzzle flash of a player-model NPC.** The shoot sequences of the player model carry the 5001 event on frame 0, which the renderer's frame window never contains for a sequence first drawn after its start: for a non-player
  entity with a centred hull `StudioClientEvents` fires the frame-0 event once per (re)start of a sequence. The flash is placed at the muzzle of the weapon's p_ model (`HUD_StudioEvent` uses
  `R_StudioGetWeaponMuzzle` for a drawn shooter that holds a weapon; attachment 0 of `zombie.mdl` is the right hand) (tf-base-93).
- **Bone cache and blends (tf-base-93).** `CheckBoneCache` never keeps a pose that includes a fading sequence blend: a body first drawn inside the 0.2 s blend and then frozen on its last frame (a corpse first seen after its
  death) kept the blended pose in the cache and was drawn standing. Debug: `tf_npc_ground_debug 2` logs `TFNPCDRAW state` (sequence, frame, gait) next to the corpse line.
- **Assets** (dev install only, never committed): `scripts\import-dev-assets.bat` brings `models/npc/zombie/zombie.mdl` and `sound/npc/zombie/*.wav` (13 ZP sounds, 8 knife sounds; env `TF_ZOMBIE_DIR`).
- **Test build only:** `tf_dev_npc_spawn type=<blackops|zombie|devplayer> [weapon-code] [mission=...]`, `tf_dev_npcplayer <fire|reload|crouch|stand> [index|all]`,
  `tf_dev_npc_crouch <0|1>`, `tf_dev_hold <weapon-code> <hip-ext> [<scoped-ext>] | off` (P14x: overrides one weapon's third-person extension for players and player-model NPCs, to photograph a hold the game does not use; the client group `TestDevHold`), `tf_npc_camside <dist> [eye height]`, `tf_npc_server_selftest` (the class tree); the client groups `TestNpcPlayerTypes`, `TestNpcPlayerAnim`, `TestNpcMelee`, `TestNpcFaction`, `TestMissionNames`.
  Debug 1 logs `TFNPC melee`, `jump`, `drop`, `landed`, `crouch`; debug 2 `TFNPC panim`.

## Game modes (P15b, F15.2)

Every map load picks one game mode and installs it as a strategy (`server/gamerules/tf_mode.{h,cpp}`, `ITfGameMode`) behind the rules classes. Both `CHalfLifeRules` (single-player) and `CHalfLifeMultiplay`
delegate the same hooks to it (`Think`, `InitHUD`, `PlayerSpawn`, `PlayerKilled`, `ClientDisconnected`, `ClientCommand`, `FPlayerCanRespawn`, `FPlayerCanTakeDamage`, `PlayerRelationship`,
`GetPlayerSpawnSpot`, `CanHavePlayerItem`, `IsTeamplay`, `GetGameDescription`, `OnLevelStart`), so a mode needs no rules class of its own. `CClassicMode` returns "not handled" from every hook (today's
behaviour). `CBombDefuseMode` is a skeleton (P15c to P15f fill it): with P15b alone a `de_` map in multiplayer plays as today plus the log lines and the `TFMode` message.

- **Setting:** the server cvar `tf_mode` (`FCVAR_SERVER`, default `""` = undefined, not archived), set in the console, `game.cfg` / `server.cfg` or on the command line
  (`scripts\run.bat x64 +tf_mode de +map de_dust2_cz`). It is read once per map load, in `InstallGameRules` (called from `CWorld::Precache`, so before any other map entity spawns); a change applies at the next
  `map`, `changelevel` or `restart`.
- **Resolution** (`game_shared/tf_game_mode.{h,cpp}`, pure, both DLLs; the value is trimmed and case-insensitive):

  | `tf_mode` | Result | Source |
  |---|---|---|
  | `""` or `auto` | by map prefix: `de_` bomb defuse; `cs_` (hostage), `as_` (VIP), `es_` (escape) are not implemented and play classic (log line); every other name classic | `prefix` (`default` when no prefix row matched) |
  | `classic`, `dm`, `ffa` | classic | `setting` |
  | `de`, `defuse`, `bomb`, `bombdefuse` | bomb defuse | `setting` |
  | anything else | classic | `setting-unknown` |

  A forced mode is used even when the map does not fit it. **Single-player (human decision 2026-12-03, a recorded exception to the SP/MP parity rule):** bomb-defuse rounds run in multiplayer only, so a
  resolution of bomb defuse in single-player (`deathmatch 0`) becomes classic, with one log line. Everything else is the same in SP and MP.
- **Logs (both builds):** `TFGAMERULES rules=singleplay|multiplay deathmatch=<n> mode=<classic|bomb-defuse> source=<setting|setting-unknown|prefix|default> map=<name> setting="<tf_mode>"`;
  `TFMODE prefix=<cs_|as_|es_> mode=<hostage|vip|escape> not implemented, using classic`; `TFMODE singleplayer: bomb-defuse is multiplayer only, using classic map=<name> source=<prefix|setting>`.
- **Client:** the user message `TFMode` (1 byte, `tf_game_mode::Mode`; sent in `InitHUD`, so on every connect, level change and SP load) sets `gHUD.m_tfMode` (0 until received, reset in `VidInit`).
  Developer 1 logs `TFMODE client mode=<n>`.
- **Bomb sites outside bomb defuse (design 3.5).** When the mode is not bomb defuse, no bomb site survives map start and the radar never shows one:
  - Removed at map start (the map filter at the top of `DispatchSpawn`, `tf_map_filter::ShouldRemove`): `func_bomb_target` and `info_bomb_target` at any time; a map-placed `weapon_c4` only while the map
    entities load (`tf_map_filter::LoadingMapEntities()`, set when the rules are installed, cleared in `ServerActivate`), so a run-time `give c4` still works. Kept and untouched: `func_buyzone`,
    `func_hostage_rescue`, `info_hostage_rescue`, `hostage_entity`, `func_vip_safetyzone`, `info_vip_start`, `func_escapezone`, `info_map_parameters`, `info_tf_objective`.
  - An old single-player save can hold the inert markers: `CTFMapMarker::Activate` removes a bomb-site marker outside bomb defuse.
  - Log (both builds, developer 1, `ServerActivate`): `TF map filter: removed bomb sites mode=<name> func_bomb_target=<n> info_bomb_target=<n> weapon_c4=<n>`; developer 2 adds one line per entity with its origin.
  - Radar: the bomb-site badges come from the client's own BSP entity lump (`CMinimapMarkers::ParseWorldEntities`), not from the server. Each parsed objective records `isBombSite`; `Objectives()` and the draw list
    (`Collect`) return bomb sites only after `SetBombSiteMode( 1 )` (bomb defuse), which `MsgFunc_TFMode` calls; `VidInit` sets 0. The filter is applied at read time (no re-parse, the letters do not change).
    `info_tf_objective` badges stay. Client log (developer 1): `TFMINIMAP bomb sites hidden|shown mode=<n> count=<n>`. The server sends no bomb-site data outside bomb defuse (`TFRadar` carries none).
- **Test build only:** `tf_mode_selftest` (client: the resolution, the SP downgrade and the bomb-site filter list), `tf_minimap_selftest` (adds `TestObjectivesByMode`), server command `tf_test_bombsites` (prints
  `TFBOMBSITES mode=<name> func_bomb_target=<n> info_bomb_target=<n> weapon_c4=<n>`, the entities that exist now).

## Bomb defuse: teams and player models (P15c, F15.3)

In bomb defuse (multiplayer only, see "Game modes (P15b)") every player is on one of two teams, the CS team numbers: **Rebel** (1, the Counter-Strike Terrorists, `terror.mdl`, spawns on `info_player_deathmatch`)
and **Special Force** (2, the Counter-Strike Counter-Terrorists, `sas.mdl`, spawns on `info_player_start`). Single-player always runs the classic mode, so it has no teams; the classic mode in multiplayer has none
either (every player stays unassigned, terror model, plain "Player" scoreboard, today's spawns).

- **Pure rules** (`game_shared/tf_teams.{h,cpp}`, both DLLs; this is the PLAYER team list, `tf_team.h` is the NPC one): `Team`, `DisplayName`, `ModelKey`, `ModelPath`, `SpawnClass`, `AutoAssign` (the smaller team, a tie goes
  to Rebel), `FromJoinArg`, `SameTeam`, `CanDamage` (Q-C3).
- **Server state:** `CBasePlayer::m_tfTeam` (saved), mirrored into `m_szTeamName` (the display name) and `pev->team`, so `GetTeamIndex` (Rebel 0, Special Force 1: `ScoreInfo` sends index + 1 = the CS number), `ScoreInfo`
  and the team radar work. `CBombDefuseMode` keeps no player list: it counts the players by scanning the clients.
- **Joining:** auto-assign on the first `Spawn` of an unassigned player (`ITfGameMode::AssignTeam`, called first in `CBasePlayer::Spawn`). Console command **`jointeam <0|1|2>`** (0 auto, 1 Rebel, 2 Special Force): the same
  team prints `jointeam: already on <team>`, a bad argument prints the usage; changing team while alive kills the player with no frag or death change (he respawns on his new team); dead players change silently.
  No team-size limit, no auto-balance. In the classic mode (single-player included) `jointeam` prints `jointeam: only in team modes`. Logs (both builds): `TFTEAM join player=<n> team=<rebel|sf> reason=auto|command`,
  `TFTEAM change player=<n> from=<..> to=<..> reason=command killed=<0|1>`; developer 2: `TFTEAM spawn player=<n> team=<..> class=<..> origin=(x y z)`.
- **Messages:** `GameMode` carries `HasTeams()` (1 in bomb defuse, 0 otherwise); `TeamInfo( index, name )` is sent to everybody on every join and change, to a new client for every assigned player (`InitHUD`), and again
  every 3 s (a client that did not know a player's name yet when the first one arrived). No `TeamScore` yet: the team rows sum the players' frags and deaths; P15f adds the round wins.
- **Models:** the `model` userinfo key and `SET_MODEL` come from the team (`PlayerModelKey` / `PlayerModelPath`): Rebel and unassigned `terror`, Special Force `sas` when `models/player/sas/sas.mdl` exists.
  `ClientPrecache` precaches it only when the file is there; without it Special Force uses terror and one `TFPLAYERMODEL missing path=models/player/sas/sas.mdl fallback=terror` line is logged per map. The per-player
  model index (`m_iTfModelIndex`) replaces the shared `g_ulModelIndexPlayer` where a living or dying player's `modelindex` is reset. The renderer's HL body hacks skip both `terror.mdl` and `sas.mdl` (body 0; body 1, the
  backpack, is for the C4 of P15d). `sas.mdl` is a third-party dev asset (`scripts\import-dev-assets.bat`, env `TF_PLAYER_MODEL_SAS_DIR`, never committed); `sasT.mdl` is not needed (the engine loads a T file only for a
  model with no textures; `sas.mdl` holds 4).
- **Spawns** (`GetPlayerSpawnSpot`): a free spot of the team's class (the classic validity check: nobody within 128 u), round-robin per team; when the class has none, the other class (`TFTEAM spawn fallback team=<..>
  class=<..>`, once per team per map); all occupied: the next spot and the occupant is killed (the classic rule); none at all: the classic code. The mode's spot goes through the same placement code as any other.
- **Damage and relations:** `PlayerRelationship` is `GR_TEAMMATE` for the same team, `GR_NOTTEAMMATE` otherwise (players only; NPCs keep their own team numbers). `FPlayerCanTakeDamage` is false between teammates unless
  the server cvar **`mp_friendlyfire`** (default 0, both builds, only read in team modes). Falls, `trigger_hurt`, world and own damage always apply.
- **Scoreboard** (Tab, `client/scoreboard.cpp`, the HL team layout): in bomb defuse the header is "Teams" and the rows are "Special Force" (blue-grey) first, then "Rebel" (sand), each with its frags / deaths / ping and its
  players below; the local player's team row has a light grey background. The classic mode keeps "Player".
- **Back weapon on `sas.mdl`:** `sas.mdl` has no `Bomb` bone (its extra bones are `-- L Elbow`, `-- R Elbow` and `Object04`, the backpack). The anchor is a **virtual Bomb**: the model's `Bip01 Spine2` times terror's
  `Bomb` rest-pose transform relative to its own `Bip01 Spine2` (`tf_back_weapon::VirtualBombFromSpine2`, read once from `terror.mdl`'s bone table on the client; both skeletons share the Biped spine, the live test
  measures 0.002 u / 0.00 degrees at idle). Every weapon row stays in the `Bomb` frame, one row per weapon. Because sas's torso and gear are thicker, one **per-model correction** moves the anchor:
  `data/players/sas.json` (`{ "version": 1, "model": "sas", "backCorrection": { "origin": [x, y, z], "angles": [p, y, r] } }`, in the anchor frame, applied before every weapon's own row; schema in
  `tf_weapon_data.h`, committed under `content/tactical-force/data/players/`). A model without a file has no correction (terror). Log `TFBACK anchor model=<..> bone=<..>` and `TFBACK correction model=sas ...`.
- **Tests (test build):** `tf_mode_selftest` (`TestTeamTables`, `TestAutoAssign`, `TestJoinArg`, `TestRelationship`, `TestFriendlyFirePolicy`, `TestPlayerCorrectionParse`), `tf_player_anim_selftest`
  (`TestVirtualBombAnchor`; `TestBackPenetration` runs the local player's model and the other of terror / sas: the hard no-penetration check on both, the P13j2 idle gap / flat-side checks on terror only, they are
  information for sas). Dev: `tf_dev_backcorr_ofs` / `tf_dev_backcorr_ang` (override the sas correction live), `tf_dev_backcorr_eval` (the sas penetration checks with the current override, prints `TFBACK corr-eval`).


## C4 (P15d, F15.4)

`weapon_c4` is the Counter-Strike C4 as a carried item: HUD slot 5 (`ItemInfo::iSlot` 4, key 5, position 0), no ammo, no clip, never fires. It is carried, deployed, dropped and picked up here; planting, the planted bomb, the timer and defusing are P15e.

- **Identity:** code `c4`, class `weapon_c4`, HUD name `C4`, id **32**, `WeaponClass::Equipment` ("equipment": no crosshair via `tf_weapon_registry::HidesCrosshair`, no muzzle flash, no accuracy profile, no NPC use), `kSemiOnly`, weight 0 kg (no speed penalty, CS 250 u/s), hold extension `c4` (`ref_aim_c4`, `ref_shoot_c4` on terror / sas; no reload pose: `tf_player_anim` has an `Equipment` set with `reloadAnim` false). Item flags: select on empty, no auto reload, no auto switch, limit in world, exhaustible (as CS). `give c4` / `give weapon_c4` works (`impulse 101` does not give it). Files: `game_shared/weapons/c4.{h,cpp}`, `server/weapons/weapon_c4.{h,cpp}`.
- **6-bit weapon id:** `game_dir/delta.lst` `m_iId` (clientdata_t and weapon_data_t) is 6 bits now (was 5: ids 16-30 used, 31 is the old HL suit id); `MAX_WEAPONS` is 64 and the player's weapon list is a byte array, so nothing else changed. The floor tag (`tf_ground_weapon`, `entity_state_t::iuser2`) holds ids 1..63 (`kMaxId` 63, the tag bit 0x2000 stays); the back-weapon id (`playerclass`, 5 bits, `tf_back_weapon::kMaxId` 31) is not widened because the C4 is never a back weapon. Client and server of different builds cannot play together (a delta change); both ship together.
- **Sequences of the pack's v_ model (by index, confirmed by eye):** 0 idle (a still pose, replayed every 10 to 15 s as in CS), 1 draw, 2 drop (place), 3 arm (keypad; `weapons/c4_click.wav` plays four times). `C4_ARMING_TIME` 3.0 s (CS) is for P15e. Dev (test build): `tf_dev_viewanim <n>` plays a sequence of the current v_ model.
- **Primary attack (P15d stub):** the server centre-prints "C4 must be planted at a bomb site", next attack +1.0 s (CS `wpn_c4.cpp:126`), log `TFC4 plant refused`. The client context does nothing on attack (planting is server-decided, so a ping-long delay before the arm animation in P15e; logged risk R2 of the design).
- **Who carries it:** in bomb defuse only a Rebel (`CBombDefuseMode::CanHavePlayerItem`, `tf_teams::CanCarryC4`); a Special Force touch on a dropped C4 does nothing (log `TFC4 pickup refused`, once a second). In classic mode anyone can carry it. Dropping (G), the death drop (the Equipment slot is in `tf_loadout`'s death-drop order, so it always drops in the multiplayer rules) and pick-up use the shared weaponbox code, identical in single-player and multiplayer; dropping the primary with the C4 carried selects the secondary (P14z), the C4 has the lowest auto-switch weight (3).
- **Carrier look (CS):** `CBasePlayer::TF_UpdateCarrierBody` (each `PostThink`) sets `pev->body` 1 (terror / sas body part `backpack`, the pack) while a C4 is carried and is not in hand, else 0 (log `TFC4 carrier body=`). It sits beside a back-weapon primary (screenshots: AK-47 slung over the pack).
- **World model, ground row, no back row:** the C4 on the floor (a weaponbox, or an unnamed map `weapon_c4`) draws `models/weapons/c4/p_c4.mdl` with the `ground` row of `content/tactical-force/data/weapons/weapon_c4.json` (started with `tf_dev_groundweapon_start c4`, judged on screenshots). The planted bomb (P15e) uses the same model and row (`C4_PLANTED_MODEL`); there is no `w_c4`. No `backWeapon` row (slot 5): `tf_weapon_data` skips `Equipment` for the back rows.
- **Map `weapon_c4`:** unnamed = a pick-up; named (a pre-planted bomb) = removed at spawn, log `TFC4 map weapon_c4 named=<name> ignored (pre-planted bombs are not supported)`. Outside bomb defuse P15b's map filter removes every map-placed `weapon_c4` (it matches the classname; a run-time `give c4` is never filtered).
- **Sustained-fire accuracy:** exempt by construction: the C4 fires no shot, so the per-shot drop never applies; it has the defaults (no `SetSustainedAccuracy`, no `tf_accuracy::SustainedFor` row) and no accuracy profile (`GetProfile( 32 )` is null). `TestC4Sustained` asserts it.
- **Anti-wallhack (P13q):** a C4 lying in the world is a `CBasePlayerItem` or a `CWeaponBox` (occlusion class item, culled by line of sight); the carried one has no model of its own. `CBasePlayerItem::TF_IsBomb()` and `CWeaponBox::TF_IsBomb()` (true when it holds the C4) are the hook of the team visibility rule of P15e / P15i (a Special Force client never gets a bomb it cannot see).
- **Assets (dev install only, `scripts\import-dev-assets.bat`, block "C4 (P15d)", `TF_C4_ADDON_DIR`):** v_ / p_ models and the keypad click from the "this_cannot_be_god_until_you_relea" pack ("original drop"), the plant / beep / disarm / explode sounds, the two select sprites and the glow sprite from the Counter-Strike install, all SHA-256 pinned, never committed.
- **Tests (test build):** `tf_weapons_selftest` (`TestC4`, `TestWeaponIdWidth`; the registry-wide tests skip the C4 where it has no ammo, back row or flash), `tf_accuracy_selftest` (`TestC4Sustained`), `tf_player_anim_selftest` (`ref_/crouch_aim_c4`, `ref_/crouch_shoot_c4`), `tf_mode_selftest` (`TestC4Carry`); server `tf_test_c4`.

## Bomb defuse: sites, plant, defuse, explosion (P15e, F15.5)

Counter-Strike's bomb on the TF teams. Multiplayer only (human 2026-12-03, P15f Q-F1): in single-player the mode is classic, the bomb sites are inert, and the C4's Fire prints "Bomb planting is only in bomb defuse" (log `TFBOMB plant refused why=not-bomb-defuse`). **No defuse kit** (defusing always takes 10 s), **no voices and no radio lines**. Values are ReGameDLL_CS `1f16a7f2` ([RGD]); the pure rules are `game_shared/tf_bomb_rules.h` (self-test `tf_bomb_selftest`).

- **Bomb sites (`server/entities/tf_bomb_target.cpp`):** `func_bomb_target` is a solid trigger brush; a touching player gets `m_tfBombZoneUntil = now + 0.25 s` and `m_hTfBombSite` (the design says 0.1 s; usercmds arrive in batches and a stalled frame was enough to lose the zone, so the window is 0.25 s). `info_bomb_target` is a point: a player within 256 u (3D) is in the site; a brush wins when a map has both. `info_map_parameters` reads `bombradius` (default 500, 0 or negative -> 500, above 2048 -> 2048) and ignores `buying` (logged once). Outside bomb defuse the classes never exist (P15b) and remove themselves on a restore. Log at level start: `TFBOMB sites=<n> kind=brush|point radius=<r> timer=<t>` or `TFBOMB map has no bomb target` (planting is then impossible).
- **Planting (`tf_bomb::PlantStep`, `tf_bomb_rules::PlantDecide`):** a Rebel holding the C4, in a site, on the ground, holds Fire for 3.0 s. The C4 is semi-only, so Fire starts the arming (`CC4WeaponContext::PrimaryAttack`) and `ItemPostFrameBegin` carries it every frame. The v_ model plays `C4_ARM` (keypad, clicks), `C4_DROP` 0.75 s before the end, the player is frozen (top speed 1 u/s: `tf_speed::kFrozenSpeed`; the client prediction reads the freeze back from the server's `maxspeed`), `TFBarTime` shows a 3 s bar. Refusals centre-print "C4 must be planted at a bomb site" / "...on the ground" and delay the next attack 1.0 s. Cancel (release Fire, leave the site, jump, switch weapon, die): "Arming cancelled", next attack +1.5 s, bar hidden. Logs `TFBOMB plant start|cancel why=released|left-zone|airborne|holstered|died|disconnected`, `TFBOMB planted player= site= timer= at=`.
- **The planted bomb (`CPlantedC4`, class `tf_planted_c4`):** created at the planter's origin, tossed to the floor, box (-3,-6,0)-(3,6,8), yaw = planter yaw - 90, model `p_c4` laid down with the C4 ground row (`iuser2` ground tag, P13p; no `w_` model). Blow time = plant + `mp_c4timer` (server cvar, default 45, clamped 10..90 at read). **Beeps** by wave: the interval starts at `timer / 4` in integer division (11 s for 45), x 0.9 per wave, waves 1-5 use `beep1_c4` .. `beep5_c4` at attenuation 1.5, 1.0, 0.8, 0.5, 0.2, a beep every 1.4 s from 0.5 s. **Blink:** `TE_GLOWSPRITE` (`glow_c4.spr`) every 2 s. **Explosion** at the blow time (unless a defuse finishes first; a defuse still running at the blow time is cut): damage = `bombradius` (500), radius = damage x 3.5 (1750 u), linear falloff, `DMG_BLAST`, everyone, friendly fire ignored (`tf_bomb::BlastInProgress`), screen shake, fireball and smoke to every client, `explode_c4` at `ATTN_NONE` through `EMIT_AMBIENT_SOUND` (heard everywhere), the site's `target` fires, planter +3 frags. Logs `TFBOMB exploded damage= radius= hurt= killed=` and one `TFBOMB blast victim= team= dist= health=a->b` per player.
- **Defusing:** a Special Force player on the ground holds Use on the bomb (it is `FCAP_CONTINUOUS_USE`; the stock use search wants the bomb within 64 u and within 45 degrees of the view, so look at it) for 10 s; one defuser at a time; frozen; bar `TFBarTime` 10. Cancel: Use released for more than 0.5 s, airborne, died, or the blow time reached first. Success: +3 frags, the bomb stays as a dead model, `TFMODE bomb defused`. Logs `TFBOMB defuse start|cancel why=|`, `TFBOMB defused player= left=`.
- **Mode hooks:** `ITfGameMode::OnBombPlanted / OnBombDefused / OnBombExploded` log (`TFMODE bomb ...`), send the `TFBomb` message and centre-print "The bomb has been planted!" / "...defused!"; P15f turns them into round ends.
- **Who may know where the bomb is (design 3.9, `server/tf_bomb_vis.cpp`):** Rebels (alive or dead) always; Special Force only while a **living Special Force player sees the bomb** (the radar's own spotting test `TFRadar_IsSpottedBy`: the `tf_radar_fov` view cone and a clear line) **or is defusing it**; unassigned players never. Recomputed every 0.1 s by `CBombDefuseMode::Think`, no linger. It covers every path that carries the position: the planted bomb and a dropped C4 as entities (`CBaseEntity::TF_BombKind()`, checked in `AddToFullPack` before the P13q decision and independent of `tf_anti_wallhack`), the `TFBombSnd` sounds (beeps, plant, disarm, disarmed: sent as a message with the position to the allowed clients only, played by the client with the event API; `EMIT_SOUND`, which reaches the whole PAS, is not used for them), and the blink (only to allowed clients that were sent the entity this frame). Not position data: `TFBomb` (state, tenths of a second since the plant, timer) and the centre texts. The explosion is the one stated exception: every client sees and hears it. This replaces the earlier P13q note that the beeps were an accepted sound leak. The carrier is a player (culled as any player); the radar part is P15i. Logs `TFBOMBVIS sf=<0|1> why=<seen|defusing|hidden> kind=<carried|dropped|planted>` and `TFBOMBVIS entity client= team= kind= sent|withheld` on every change.
- **The bomb on the radar (P15i, F15.9; bomb defuse only):** the radar of a living Rebel always shows the bomb (carried, dropped or planted); the radar of a living Special Force player shows it only while the same rule as the bomb entity holds (`tf_bomb_vis`, design 3.9: a living Special Force player sees it, or defuses it). A Special Force client is never sent the bomb's position otherwise, so an entry never reaches it while hidden, with `tf_anti_wallhack` on or off. Dead and Unassigned clients get no bomb entry; classic mode has no bomb entries at all (the server asks `tf_bomb_vis::Current`, which is empty outside bomb defuse; the client drops the bomb bits until `TFMode` says bomb defuse). Wire: the existing entry (9 bytes) gets `TFRADAR_FLAG_BOMB` (1 << 3) and a 2-bit kind at `TFRADAR_BOMB_KIND_SHIFT` 4 (1 carried, 2 dropped, 3 planted); higher bits are ignored. Carried: the flags are OR-ed into the carrier's entry (a Rebel's teammate dot; a Special Force client only when the carrier is spotted, on the orange diamond; the carrier himself has one entry of his own, `TEAMMATE | BOMB | carried`); dropped and planted: one extra entry at the weaponbox or the bomb with `BOMB | kind`. The bomb entry is sorted first and never cut by the 64-entry limit (`game_shared/tf_radar_order`). Pure rule `tf_bomb_rules::RadarBombFlags( team, alive, knowsBomb, kind, clientIsCarrier, carrierSpotted )`. Client: `CMinimapMarkers::Collect` adds a `MinimapMarkerType::Bomb` marker (`bombKind`, `onEnemy`, `isLocal`) after the normal ones; drawn as a red-orange square with a dark outline (`Tri_BombSquare`): carried a small square at the upper right of the carrier's dot or diamond (a larger one at the disc centre, under the arrow, for the local carrier), dropped steady, planted blinking at 2 Hz (full, then dim); dropped and planted are pinned to the rim when out of range. Logs (both builds): server `TFRADARBOMB client= team= alive= bomb=<none|carried|dropped|planted> entry=<sent|none>` on every change per client; client (developer 1) `TFRADARRX bomb=<none|carried|dropped|planted> entries=<n>` on every change. Test build: `tf_test_radar <client#> bomb_carried|bomb_carried_enemy|bomb_dropped|bomb_planted`, self-tests `tf_bomb_selftest` (`TestRadarBombFlagsRebel`, `TestRadarBombFlagsSpecialForce`, `TestRadarOrder`) and `tf_minimap_selftest` (`TestParseRadarBomb`).
- **Messages:** `TFBarTime` (short seconds, 0 hides), `TFBomb` (byte state 0 none / 1 planted / 2 defused / 3 exploded, short tenths since the plant, byte timer; no position; also sent to a late joiner), `TFBombSnd` (byte sound, three longs x y z, byte volume, byte attenuation x 64). Client: `CHudProgressBar` (`client/hud_progress_bar.cpp`, bar at the bottom centre) draws the bar and keeps the `TFBomb` state in `gHUD.m_tfBombState` for P15g.
- **Test build only:** `tf_bomb_selftest` (client console), server `tf_test_bomb`, client commands `tf_dev_bomb_plant [a|b|here]` (an owner-less bomb at a site's centre or at your feet; refused outside bomb defuse), `tf_dev_mark <text>` (logs the server time and the caller), `tf_dev_los x y z`, `tf_dev_sethealth n`, and an optional pitch argument of `tf_dev_setpos`. A one-player practice: `scripts\run.bat x64 +maxplayers 2 +map de_dust2_cz`, `jointeam 1`, `give c4`, plant; `jointeam 2` and defuse.

## Bomb defuse: rounds (P15f, F15.6)

Bomb defuse runs in rounds, in multiplayer only (human 2026-12-03: a single-player `de_` map is classic: no rounds, no clock, no team wins; log `TFMODE singleplayer: bomb-defuse is multiplayer only, using classic`). The rules are Counter-Strike's ([RGD] `CheckWinConditions`, `CheckRoundTimeExpired`), the numbers the human's TFM config: **round 2.5 min, freeze 0 s, 9 rounds**. No money, no buy menu, no defuse kit, no voices.

- **Phases (`CBombDefuseMode`, `server/gamerules/tf_mode.cpp`):** `Idle` (nobody on a team) -> `Freeze` (`mp_freezetime` s, skipped at 0: players move at 1 u/s and cannot fire or plant) -> `Live` (the round clock) -> `Ended` (`mp_round_restart_delay` s) -> the restart. The first player on a team starts round 1. `Think` evaluates the decision every frame in `Live`.
- **Win decision (`game_shared/tf_round_rules.{h,cpp}`, `Decide`), the CS order:** 1 exploded -> Rebel win (`target-bombed`); 2 defused -> Special Force win (`bomb-defused`); 3 all Special Force dead and a Rebel alive -> Rebel win (`sf-eliminated`), also with the bomb planted; 4 all Rebels dead, a Special Force alive, **no bomb planted** -> Special Force win (`rebels-eliminated`); 5 everybody dead, no bomb planted -> draw (`all-dead`); 6 the clock ran out, no bomb planted -> Special Force win (`target-saved`). **A planted bomb stops the round clock** and leaves rows 4 and 5 to the bomb. Rows 3 to 5 need a player in both teams; a team with nobody still lets a lone Rebel plant and the explosion end the round (Q-F1b, the architect's default: `roundsWithOneTeam` true; `Decide( ..., false )` is the CS free-play alternative). The explosion flag is set after the blast, in the same frame, so an explosion always beats an extermination it caused. A player who joined late and waits is not counted.
- **Round end:** a win adds one round win to the team (`TFRound` carries both totals); a win or a loss shows the mission-result image (P15h, below) and a draw shows the centre text "Round draw" (the human's text, no image); the winner is also in `TFRound`. A planted bomb that is still ticking sends `TFBomb` 0 (the icon of P15g hides); bomb events after the end change nothing.
- **Restart (Q-F5):** after the delay `StartRound`: removes the planted bomb, every weaponbox and a loose `weapon_c4`, hides the corpses (`bodyque`), brings every armoury back (`CArmoury::ResetForRound`, also back at its place after a shot push); breakables and doors are **not** reset. Everybody on a team respawns at a team spot (P15c): a **survivor keeps his weapons, magazines and reserve ammo** (`SkipSpawnLoadout`, the ammo copied back), the dead get the USP loadout. The C4 is taken from whoever still carries it and given to **one random Rebel** (`PickC4Carrier`), none -> logged. Dead players wait for the next round (`FPlayerCanRespawn` false outside `Idle`; the stock death camera shows after 6 s: there is no spectator mode yet). A player who joins in the first 20 s of a round (`kLateSpawnWindow`, CS `ROUND_RESPAWN_TIME`) takes part; a later joiner is put to wait (dead, no frag or death change) and spawns at the next restart.
- **Match end:** after `mp_maxrounds` rounds (0 = no limit) the intermission and next-map path of the stock rules runs (`EndMultiplayerGame`).
- **Settings (server, both builds):** `mp_roundtime` (minutes, 2.5, clamped 1..9), `mp_freezetime` (seconds, 0, 0..60), `mp_maxrounds` (9, 0 = no limit, max 250), `mp_round_restart_delay` (seconds, 5, 1..15), `mp_c4timer` (P15e). The clamps are `tf_round_rules::Clamp*` (NaN -> the default).
- **Messages:** `TFRound` (byte phase 0 idle / 1 freeze / 2 live / 3 ended, short seconds left in the phase, byte round number, byte winner 0 none / 1 Rebel / 2 Special Force / 3 draw, byte Rebel wins, byte Special Force wins), `MSG_ALL` on every phase change and to a new client in `InitHUD`. The scoreboard shows the round wins in the ping column of each team row ("2 wins"): `TeamScore` is not used, because the HL scoreboard would show its numbers as frags and deaths. Client: `CHudRoundClock` (`client/hud_round_clock.cpp`): the clock bottom centre ("2:30", the HUD number font, red in the last 10 s, blue-grey during a freeze), counted down locally, hidden between rounds. **P15j replaces the look and the planted rule: a gradient frame like HP / AMMO showing `mm:ss`, and the bomb time while a bomb is planted (section P15j).**
- **Logs (both builds):** `TFROUND start round=<n> players=<p> rebels=<r> t=`, `TFROUND live round=<n> clock=<s>`, `TFROUND end winner=<rebel|sf|draw> why=<..> round=<n> score=<r>-<s> t=<s>`, `TFROUND give-c4 player=<n>|none`, `TFROUND restart removed bombs= boxes= armouries= bodies=`, `TFROUND late-join player= into= spawn=0|1`, `TFROUND match end rounds= score=`, `TFROUND idle`.
- **Test build only:** `tf_bomb_selftest` gains the round cases (`TestRoundDecide`, `TestRoundSettings`, `TestLateJoin`, `TestPickC4Carrier`); server commands `tf_dev_round_restart` (end the round as a draw now), `tf_dev_round_time <s>` (the clock shows <s> seconds left) and `tf_dev_kill <player index>` (kill a player now, no frag or death change).

## Bomb defuse: the bomb-planted notification (P15g, F15.7)

While a bomb is planted, every human client (both teams, alive or dead) draws `gfx/icons/bomb_notification.tga` (P15j: just left of the round clock frame, not the top centre). Multiplayer bomb defuse only (`gHUD.m_tfMode == 1`; single-player never plants a bomb). The image carries no bomb position: it uses the `TFBomb` message of P15e (state, tenths of a second since the plant, timer), whose client copy is `gHUD.m_tfBombState / m_tfBombElapsed / m_tfBombTimer / m_tfBombStamp`; the plant time on the client clock is `stamp - elapsed`, so a late joiner lines up with the server. The behaviour is a translation of the human's AMX plugin `TFM_BombNotification.sma`:

| Plugin | Here |
|---|---|
| `bomb_planted`: a task per human, 1.0 s later (`TASK_REACTIVE_TIME`) | the first pulse starts 1.0 s after the plant (`tf_bomb_notify::kFirstDelay`) |
| the task re-arms every 1.0 s | one pulse per second: pulse k starts at plant + k s |
| `MMCL_DrawTGA(... fadeIn 0.5, fadeOut 0.5, hold 0 ...)` | alpha rises 0 -> 1 over 0.5 s, falls 1 -> 0 over 0.5 s |
| `percent = 100 - floatround( elapsed / timer * 100 )` | `PercentLeft( k, timer )`, `roundf` (half away from zero), taken at the pulse start |
| colour by band: 0..20 red (255, 0, 0); 21..40 orange (255, 127, 0); 41..60 yellow (255, 255, 0); 61..80 yellow-green (144, 248, 8); above 80 green (0, 255, 0) | `BandColour`, the tint of the image (vertex colour) |
| `percent < 0`: nothing is drawn (the task keeps running) | `BandColour` is false: nothing shows |
| `bomb_defused`, `bomb_explode`, round end: the tasks are removed (the pulse already drawn fades out by itself) | state 0 / 2 / 3 (`TFBomb` is sent with state 0 on the round restart): no new pulse starts, the running one finishes its fade-out (`PulseAfterHide`) |
| `client_disconnect`, map change | `CHudBombNotify::VidInit` clears everything at once |
| per-player `TFM_HUD/BOMB_X`, `BOMB_Y` | not ported: one position for everybody |

- **Files:** `client/tf_bomb_notify.{h,cpp}` (pure rules: timing, bands, `Place`, and `TgaToRgba`), `client/hud_bomb_notify.cpp` (`CHudBombNotify`).
- **Placement:** the whole 256 x 128 canvas is centred horizontally with its top edge at the top of the screen, drawn at `ScreenHeight / 1080 * kScale` (`kScale` 1.5, tuned on screenshots: 320 x 160 at 1600 x 900), integer pixels. The canvas has its own transparent top margin, which gives the gap.
- **Fade:** the engine TriAPI cannot fade a textured quad by vertex alpha (`kRenderTransTexture` multiplies the colour by alpha and sends alpha 1), so the fade uses 31 copies of the image with scaled texture alpha, made on first use from the decoded TGA (`TgaToRgba`: uncompressed 24 / 32-bit); the vertex colour is the band colour. A missing or unreadable file draws nothing and logs `TFBOMBHUD missing gfx/icons/bomb_notification.tga` once per level.
- **Asset:** `NOTIFY_BOMB.tga` of the Counter Strike RED `TFM_TGA` folder, renamed, imported only by `scripts\import-dev-assets.bat` (`TF_TFM_TGA_DIR`, SHA-256 pinned), never committed.
- **Logs (client, both builds, `developer 2`):** `TFBOMBHUD show timer=<s>`, `TFBOMBHUD pulse k=<n> pct=<p> rgb=<r>,<g>,<b>`, `TFBOMBHUD hide why=defused|exploded|round|level`.
- **Test build only:** `tf_bomb_selftest` gains `TestNotifyPulseTiming`, `TestNotifyBands`, `TestNotifyHide`, `TestNotifyPlacement`, `TestNotifyTga`; `tf_dev_bomb_notify <elapsed> [timer] [freeze]` shows the notification as if a bomb had been planted `elapsed` seconds ago (`freeze` pins the time, so the colour and the pulse phase stay fixed for screenshots; works in any mode), `tf_dev_bomb_notify off`; the cvars `tf_dev_bomb_notify_scale` (multiplies the size) and `tf_dev_bomb_notify_y` (pixels down) are for the tuning session.

## Bomb defuse: the mission-result image (P15h, F15.8)

At the end of a bomb-defuse round with a winner, the winning team sees `mission_success` and the losing team `mission_failed`, centred, for 5 s, as the human's TFM plugin did; no voice. Multiplayer only (bomb defuse; classic and single-player never send it). Read from `cstrike\addons\amxmodx\scripting\examples\TFM_MissionMessage.sma`:

| Plugin | Behaviour | Here |
|---|---|---|
| `RoundEvent_TerWin` / `RoundEvent_CtWin` (the CS round-end audio forwards) | every connected human: the winning team -> `MISSION_SUCCESS`, the losing team -> `MISSION_FAILED`; spectators / unassigned nothing; bots skipped; **dead players included** (the team decides, not the life) | `CBombDefuseMode::OnRoundEnded` sends `TFMission` to each human on a team: `tf_mission_result::ResultFor( team, winner )` |
| `RoundEvent_Draw` | `ROUND_DRAW` for everybody: the file does not exist, so nothing is drawn | no image on a draw; the centre text "Round draw" stays (the human's text) |
| `RoundEvent_Begin` / `RoundEvent_Restart` | the image is removed for everybody | `TFMission` 0 to all when the next round goes `Live` (`GoLive`), at `GoIdle` and at the match end; a level change clears it client side (`VidInit`) |
| `draw_message_hud` -> `MMCL_DrawTGA( id, path, 255, 255, 255, 255, x, y, center 1, fullscreen 0, fade in 0, fade out 0, hold 5.0 )` | white (untinted), fully opaque, centred, no fade, 5 s; the `HUD_*_TIME` constants are unused; x / y per-player commands | `CHudMissionResult` (`client/hud_mission_result.cpp`): `Visible( s )` = `0 <= s < 5`; no x / y commands |
| other game modes (TDM, FFA, Gun Game, zombie) | game-over images | not ported |

- **Wire:** `TFMission` (1 byte: 0 clear, 1 success, 2 failed), `MSG_ONE` to each player on a result, `MSG_ALL` for the clear. A newer result replaces the old one at once.
- **Placement (`tf_mission_result::Place`):** the 512 x 256 canvas of the TGA (the text sits in its upper half), 2:1, scaled by `ScreenHeight / 1080`, centred horizontally to the pixel, its centre at `kCentreY` of the screen height, set from screenshots at 1600 x 900 and one other size. It keeps clear of the top band (P15g's notification) and the bottom band (the round clock).
- **Assets (never committed):** `gfx/icons/missions/mission_success.tga` and `mission_failed.tga`, imported by `scripts\import-dev-assets.bat` from `TFM_TGA\MISSION_MESSAGE` (`TF_TFM_TGA_DIR`, SHA-256 pinned, both or none). A missing file draws nothing and logs `TFMISSION missing <path>` once (the plugin's `file_exists`).
- **Scoreboard (bomb defuse):** the Tab scoreboard always lists both teams, Special Force then Rebel, each with "N wins" in the ping column, also when a team has no player (stock HL hides an empty team row); `tf_teams::ShowTeamRow` is the rule, classic is unchanged.
- **Log (both builds):** `TFMISSION round=<n> winner=<rebel|sf> success=<count> failed=<count>` on the server; the client logs `TFMISSION client result=<n>` (developer 2).
- **Test build only:** `tf_bomb_selftest` gains `TestMissionResultFor`, `TestMissionVisible`, `TestMissionPlacement`, `TestScoreboardTeamRows`; client commands `tf_dev_mission <success|failed|off>` (show or clear an image) and `tf_dev_mission_shot <seconds>` (a screenshot that many seconds after an image appears, 0 = off; two clients on one machine share the screenshot folder, so give them different delays).

## Bomb defuse: round HUD and the map reset (P15j, F15.10)

- **Round-end text (human):** no round-end text when the mission-result image shows (the P15e "The bomb has been defused!" centre print is gone). Kept: "Round draw" (no image) and "The bomb has been planted!" (a mid-round notice, not a round-end text).
- **The clock is a frame (`hud_panels::LayoutClock`, `HUD_DrawClockPanel`):** the gradient box of the HP / AMMO panels (`HUD_DrawPanelBox`), one ammo row high, centred at the bottom with the same margin and radius, the ammo digits and a baked colon; text `tf_round_rules::FormatClockPadded` = `mm:ss` (`02:30`, `00:05`, `10:00`). Red in the last 10 s (round time and bomb time), blue-grey in a freeze.
- **Bomb time (human decision 2026-12-03):** while a bomb is planted (`TFBomb` state 1) the frame shows the **bomb's remaining time** (`timer - ( now - stamp + elapsed )`, `tf_round_rules::BombRemaining`) for both teams; defuse, explosion and round end return it to the round-time rules (`ClockFor`: Live -> round, Freeze -> freeze, Idle / Ended -> hidden). Display only: the bomb timer still decides the round. No bomb position is sent.
- **The bomb icon (`tf_bomb_notify::PlaceInCircle`, P15k):** the glyph sits in a circle left of the frame. H = the frame height; the circle is H across, vertically centred on the frame, `kCircleGapOfH` (0.12 H) left of it (`hud_panels::LayoutClock().circle`). The glyph is `kIconInkOfFrame` (0.6, P15j: 0.8) of H high and its **ink bounding box** (alpha > 0 box of the TGA: 94 x 84 px at x 80, y 22 of the 256 x 128 canvas, centre 127, 64; a self-test reads the file) is centred on the circle centre. The circle is the HP / AMMO box drawn with a corner radius of half its size (`HUD_DrawBombCircle` -> `HUD_DrawPanelBox`): the same gradient grey, alpha ramp and rounded-row drawing, no copied values; it is solid for as long as the bomb is planted (from the plant, also before the first pulse) and only the glyph pulses; after a defuse, an explosion or a round end it hides with the pulse that was running (at once when none is). P15g's timing, colour bands and fades are unchanged.
- **The clock icon (`hud_bake::BakeClockIcon`, P15k):** an outline clock drawn in code (ring, minute hand up, hour hand right, centre dot, stroke 0.12 of the size, 4 x 4 supersampled), `kClockIconOfH` (0.5) of H, vertically centred on the frame, `kClockPadAtRef` (10) px from its left edge and `kClockIconGapAtRef` (7) px before the digits at H = 46 (1600 x 900; scaled with H), the same right padding; the frame widens to fit and stays centred. It is tinted with the digits' colour (white, red in the last 10 s, blue-grey in the freeze) for round time and bomb time alike. The frame and the circle are the HP / AMMO box: measured on HUD-on / HUD-off screenshot pairs their alpha is the same as HP and AMMO (0.57 to 0.60 against the 0.60 of `kBoxAlpha`); the frame only looked darker in P15j where it sat over the dark weapon model.
- **Map reset at the restart (`server/tf_map_reset.{h,cpp}`, rules `game_shared/tf_map_reset_rules.h`):** Counter-Strike `CleanUpMap`. Half-Life deletes a broken breakable, so the map data is replayed: `ED_ParseEdict` records the key/values of every entity of a restored class, `CBombDefuseMode::CleanUpMap` removes the live entity and creates and spawns a new one from the record. Restored classes: `func_breakable`, `func_pushable`, `func_door`, `func_door_rotating`, `func_plat`, `func_platrot`, `func_train`, `func_tracktrain`, `func_button`, `func_rot_button`, `func_wall_toggle`, `func_water`. Entities in a parent / child relation are skipped (logged). Also cleared: `gib` and `grenade` entities, weaponboxes, floor C4, the planted bomb, corpses (P15f) and the armouries (P15f); on every client the `TFMapReset` message removes the non-permanent decals (`R_DecalRemoveAll( 0 )`) and ends every temporary entity. Not restored: triggers and logic (`trigger_*`, `multi_manager`, `trigger_auto`; replaying them would fire them again), lights, `env_*`, ambient sounds, cyclers, chargers, `func_rotating`, `func_conveyor`, NPCs, map-placed pickups. Multiplayer bomb defuse only.
- **Logs (both builds):** `TFMAPRESET sealed records=<n> refused=<n> parents=<n>` at map start, `TFMAPRESET records=<n> restored=<n> skipped=<n> debris=<n> breakables=<intact>/<total>` at each restart. Test build: `tf_dev_breakables` logs the intact `func_breakable` count; `tf_dev_bomb_notify` also drives the frame; `tf_bomb_selftest` gains `TestClockPadded`, `TestClockBombTime`, `TestClockLayoutAndIcon` (P15k: the circle, the glyph ink centre, the clock icon, the frame width at 1600 x 900, 1920 x 1080 and 1024 x 768), `TestMapResetRules`.


## Bots (P15o, F15.15): phase A, bot players

A bot is a real player: a client slot made by the engine call `pfnCreateFakeClient`, the game's own `ClientConnect` / `ClientPutInServer`, a team, a scoreboard row, the real weapons and the round flow. A controller object per bot (`server/bot/tf_bot.{h,cpp}`, not a `CBasePlayer` subclass) decides each frame what the bot's user command says and runs it with `pfnRunPlayerMove`, so every rule that applies to a player applies to the bot (freeze, teams, friendly fire, plant / defuse, weapons, sustained-fire accuracy, empty-weapon policy, round counts). No engine change. The brain is ported from SyPB (`CCNHsK-Dev/SyPB@4c364fb`, GPL-3.0 with MIT file notices; see `content/tactical-force/licenses/NOTICE.txt`). Design: `plans/2026-11-30_2026-12-04/p15o-sypb-bots/architecture-design.md`; this is **phase A**. Phase B (perception, combat, the knowledge contract) and phase C (the bomb-defuse mission) follow: in phase A a bot **does not shoot**, has no task stack and knows nothing but the waypoint graph and itself.

- **Where bots can exist (human decision 2026-12-03):** bots are multiplayer only. Under the multiplayer rules (`maxplayers` above 1; bomb defuse and classic) `tf_bot_add` and `tf_bot_quota` work; single-player, `coop 1` included, refuses them (`TFBOT add refused why=singleplayer`, the console says `tf_bot_add: bots are multiplayer only (single-player uses NPCs)`) and ignores `tf_bot_quota` (`TFBOT quota ignored why=singleplayer quota=<n>`, once per map; the cvar keeps its value); single-player uses NPCs. A plain single-player game has `maxplayers 1` anyway (no free client slot). One slot is always kept free for a human (`tf_bot_keep_slot 1`). The engine drops fake clients on every map change: the game re-adds the quota 2 s after the level started.
- **Settings (server, both builds):** `tf_bot_quota` (default 0: no bot unless asked; clamped to `maxplayers - humans - tf_bot_keep_slot`), `tf_bot_quota_mode` (`normal`: the number is bots; `fill`: humans + bots), `tf_bot_keep_slot` (1, 0..4), `tf_bot_difficulty` (1; 0 easy, 1 normal, 2 hard, 3 expert; the rows are `tf_bot::RowFor`), `tf_bot_join_team` (`any`, `t` / `rebel`, `ct` / `sf`: the team new bots ask for; bomb defuse only).
- **Commands (server console, both builds):** `tf_bot_add [t|ct|rebel|sf|auto] [easy|normal|hard|expert|0-3] [name]` (raises `tf_bot_quota` to the bot count so the quota does not undo it), `tf_bot_kick <name|#userid|all|t|ct|rebel|sf>`, `tf_bot_kill [all|t|ct]` (no frag or death change, like `jointeam`), `tf_bot_list`. The kick goes through the engine `kick #<userid>` server command, which the engine runs after the commands already in its buffer.
- **Teams:** the body of `jointeam` moved into `ITfGameMode::RequestTeam( pl, arg, why )` (0 auto, 1 Rebel, 2 Special Force); the command and the bots use that one path. A bot asks for its team before its first spawn, so it spawns on the right side. Classic mode has no teams: the call does nothing.
- **Names:** `content/tactical-force/data/bots/names.txt` (32 neutral call signs, `#` comments); a name in use gets ` (2)`; a missing file gives `Bot 1`, `Bot 2` ... The scoreboard shows the name only.
- **Phase A behaviour:** dead: wait 1 to 3 s, then press fire when the rules allow a respawn (bomb defuse: the next round). Alive: pick a goal node (SyPB `FindGoal`, base mode: a random node of its own connected part of the waypoint graph at least 512 u away, goal and camp nodes weigh more, the personality shifts the weights and the pause), walk it with `tf_nav::PathFollower` (all seven abilities: jump, crouch, ladder, swim, drop), pause 1 to 4 s (camp node: 5 to 12 s), pick the next. Stuck: jump and strafe once, then `ReportStuck`, blacklist the link and re-plan. A teammate close ahead: step aside. `Freeze`: no move. No `.pwf` for the map: the bots hold (look around), one `TFBOT nav=none map=<m>` line per map.
- **Fix in `CBasePlayer::Spawn`:** it cleared `FL_FAKECLIENT` (`pev->flags &= FL_PROXY`), so a bot was seen as a human by `EmptyWeaponPolicy`, the radar and the mission image; it now keeps `FL_PROXY | FL_FAKECLIENT`.
- **Modules:** pure, in both DLLs, `game_shared/bot/`: `tf_bot_types.h`, `tf_bot_profile` (difficulty and personality rows, argument parsing), `tf_bot_names`, `tf_bot_quota` (`Decide`), `tf_bot_steer` (turn rate, move vector, buttons, msec), `tf_bot_goals` (roam pick; the mission picks come in phase C). Server, `server/bot/`: `tf_bot_manager` (create, kick, quota, commands, the per-frame loop), `tf_bot`, `tf_bot_nav`.
- **Logs (both builds):** `TFBOT add slot= name= team= difficulty= personality= why=`, `TFBOT add refused why=singleplayer|maxplayers-1|no-slot|engine|connect`, `TFBOT quota ignored why=singleplayer quota=`, `TFBOT kick slot= name= why=`, `TFBOT disconnect slot=`, `TFBOT quota want= have= humans= mode=`, `TFBOT nav=none map=`.
- **Test build only (`TF_DEV_TESTS`):** client `tf_bot_selftest` (profile, names, quota, steer, roam: every branch of the pure modules); server cvar `tf_bot_debug` (1: roam goal lines `TFBOT task slot= task=roam goal=`, stuck lines; 2: also draws the path), commands `tf_dev_bot_pause 0|1`, `tf_dev_bot_info <bot>`, `tf_dev_bot_order <bot> goto <node>`, `tf_dev_bot_place <bot> x y z [yaw]`, `tf_dev_bot_duck <bot> 0|1`, `tf_dev_bot_spots` (drops and stairs on the graph).

### Bots, phase B: perception and combat (P15o, tf-base-128)

Bots now see, remember, hunt, aim and fire the real weapon; bots stay multiplayer only. Mission tasks (plant, defuse, guard, search, fetch) are phase C: under bomb defuse a bot fights and roams but does no mission task.

- **The knowledge contract (anti-wallhack):** the brain (`server/bot/tf_bot_brain.cpp`) never reads another entity. `server/bot/tf_bot_perception.cpp` is the only code that does, and every source is one a human in the bot's seat has: `Seen` (view cone `tf_bot_fov`, default 100, plus a clear trace from the eye to the head, chest or feet; candidates are gathered in a sphere but admitted only through that gate; `FL_NOTARGET`, dead and same-team targets are skipped; NPCs only when their `IRelationship` is hostile), `Radar` (team modes: an enemy a living teammate spots, `TFRadar_IsSpottedBy`), `Heard` (`CSoundEnt` combat and player sounds within the hearing scale of the difficulty, position error +-10 % of the distance), `Hit` (`CBasePlayer::TakeDamage` of the bot: the inflictor origin, what the Damage message carries) and items in view. A bot aims and fires only at a `Seen` entry of the current tick that is at least `reaction` seconds old (`tf_bot::Memory::CanAimAt`); `Radar`, `Heard`, `Hit` and `LastSeen` give only a position to walk to or look at. Memory (`game_shared/bot/tf_bot_knowledge`): 16 entries, a `Seen` entry not refreshed for 0.25 s is `LastSeen`, forgotten after 8 s (`Hit` 3 s, `Heard` 5 s).
- **Tasks (`tf_bot_tasks`, SyPB `PushTask`):** `FightEnemy` 85 (90 when hit in the last second, 70 below 30 health), `SeekCover` 75, `HuntEnemy` 60, `PickupItem` 50, `Normal` 10 (the phase-A roam). A target lost for 3 x `reaction` becomes a hunt to its last known position; a heard shot, a hit or a radar dot also starts a hunt (the bot walks there, it never aims at what it does not see).
- **Combat (`tf_bot_combat`):** target scoring (nearer, facing the bot, shooting, the C4 carrier x2), `DecideFire` (own sighting, view cone, no teammate within the 16 u line (`FriendInLine`, also with `mp_friendlyfire 1`), no fire while frozen, Semi weapons release between rounds, a non-sniper above 1000 u taps until the weapon's sustained accuracy is back above `tapAccuracy`, scoped weapons zoom above 800 u and shoot only when zoomed), weapon rating per class and distance (`RateWeapon`, `SelectItem`), reload when no enemy is known and the clip is under a third (the empty magazine stays P15k's bot policy), pickup of a better primary lying in view (`ShouldPickUp`, `tf_bot_pickup_weapons`, never while an enemy is known). The aim error (`tf_npc_aim::CurrentAccuracy` / `Deviate`, the difficulty's min / max / aim-in) is applied to the shot's direction **on top of** the weapon's own cone and the sustained-fire rule, never instead of them (a bot standing still recovers its accuracy like a player).
- **Settings (both builds):** `tf_bot_fov` (100, 60..140), `tf_bot_trace_budget` (600 perception traces per second, all bots), `tf_bot_pickup_weapons` (1). **Logs:** `TFBOT task slot= task= goal=` (`at_aiconsole`), `TFBOT fire slot= target= seen-for= reaction= source=seen dist=` (first shot at a target). **Test build:** `tf_dev_bot_knows <bot>` (`TFKNOWS` lines: every memory entry with its source), `tf_test_bot_vision <target index>` (`TFVISION`: sees / memory / can-aim per bot), `tf_bot_selftest` (+ `TestBotKnowledge`, `TestBotTasks`, `TestBotCombat`).
- **Fake clients and `fixangle` (tf-base-130):** a spawn sets `pev->fixangle`, which the engine clears when it sends the update to a real client and never for a fake client; left set, `SV_RunCmd` ignores the bot's view angles (`v_angle` stays 0, the bot sees and aims along +x). `CTfBot::Send` clears it on every move.

### Bots, phase C: the bomb-defuse mission (P15o, tf-base-131)

Under the bomb-defuse mode (`ITfGameMode::GetMissionFacts`: phase, round clock; no mission in any other mode) every bot has a role. No mission task runs during Freeze, Idle or after the round ended. Bots stay multiplayer only.

- **Bot knowledge (lenient, human decision 2026-12-03):** a bot knows every living enemy player's position (`KnowSource::Server`, refreshed each perception tick, forgotten after 0.5 s, never allows aim or fire) and the bomb's kind and position (`tf_bomb_vis::Current`, for both teams). **A bot still fires only at an enemy it sees itself** (view cone + clear trace, then the difficulty's `reaction` delay: `CanAimAt`); no shot through a wall. Human clients are unchanged (P13q culling, P15e/P15i `tf_bomb_vis::AllowsClient` gates; `tf_dev_vis_dump` shows a hidden bot is not in the human's packet). The brain uses the server positions to hunt (`HuntEnemy` follows the enemy's current position), to pre-aim (while walking the view leads up to 60 degrees toward the nearest known enemy within 1500 u) and to pick roles.
- **Sites (`server/bot/tf_bot_map`, pure rule `game_shared/bot/tf_bot_sites`):** built at level start from `func_bomb_target` / `info_bomb_target` / `info_tf_objective` (named A, B, ... in entity order). Goal waypoints inside a zone box or within 384 u of its centre are the site's nodes (`pwf`); a site without goal waypoints uses the usable nodes in its box, else the nearest node within 512 u (`derived`). Log `TFBOT sites map= count= A=<n> (pwf|derived[, straight])`; no site: `TFBOT sites none`, no mission. Test cvar `+tf_bot_sites_nogoals 1` ignores the goal waypoints.
- **Rebels (R1-R5):** the plan site is picked once per round by `PickAttackSite` (weight 1 / path distance, every reachable site at least 30 %, Rusher x2 on the nearest, Careful x2 on the site with fewer Special Force, a site planted at in the last two rounds x0.5; log `TFBOT plan weights=`); it moves once to the other site when 2+ more Special Force stand at the planned site 20 s into the round, and when the carrier changes and the new one is nearer to the other site by 30 %. The carrier walks to the site and runs on past an enemy farther than 800 u (and past a duel that lasts over 4 s); inside the zone he plants by holding attack with the C4 selected and fights only a seen enemy within 600 u or when hit; three aborted plants move him to another node of the site; under 40 s left he plants at the nearest zone point. The others escort; a dropped C4 is fetched by the nearest Rebel (hysteresis 25 %); a planted bomb is guarded (camp nodes around it) until the escape time.
- **Special Force (S1, S2, S3, S5):** before the plant the SF bots defend the sites (dealt in index order; when the carrier comes within 1500 u of a site half the defenders of the other sites rotate to it; a Rusher hunts the carrier's current position); once planted the nearest SF bot by path (he keeps it unless another is nearer by 25 %) defuses while the others cover and the second takes over if he dies; a defuse in progress is carried on while it can still finish; fight first when an enemy is seen within 800 u and time allows; escape when the defuse cannot finish. (The old S4 search is removed: the position is known.)
- **Duels:** a bot that has fought the same far target for 6 s advances on him in turns of 2 s (a grate or equal aim decides nothing); defenders, guards, cover and defuse bots stand.
- **Breakables (P14g):** the path cost opens blocked links (+150) and a bot whose way is blocked by a qualifying breakable shoots it (a semi-automatic weapon is released between shots; explosive crates are left alone). Log `TFBOT break slot= ent= start|result=`.
- **Logs (`at_aiconsole`/console):** `TFBOT mission slot= role= site=`, `TFBOT plan ...`, `TFBOT plant start|done|abort|relocate`, `TFBOT defuse start`, `TFBOT rotate`, `TFBOT bombknow slot= kind= source=server|carrier`. Test commands: `tf_dev_bot_cam <bot|carrier|defuser> [dist] [eyeUp]`, `tf_dev_bot_view <bot|carrier|defuser>`, `tf_dev_bot_killcarrier`; `tf_dev_bot_info` prints the view yaw, `v_angle` and `fixangle`.

### Corpse support (P15o phase B, tf-base-128)

A dead body (a player, a bot, an NPC corpse) that comes to rest on a support too thin for it (a narrow ledge, rail, wall trim, the edge of an awning) no longer hangs there. The dead player is a `MOVETYPE_TOSS` box and the engine rests it on any brush its hull touches, so a strip a few units wide could carry a body whose model is far longer than the strip. `tf_npc_corpse.h` (pure, both DLLs) takes 5 samples with the engine hull (a line trace misses a player-clip brush, the invisible top of a crate, which a body really rests on): the body's own box where it is and shifted 32 u along the body axis both ways and 24 u to each side, each dropped up to 28 u; a sample is supported when its box comes to rest not more than 20 u below the body (a stair step or a ramp end passes, a drop does not), and, as a second test for the visible surface, the same 5 samples by lines (16 u along the axis, 12 u across: the edge of an awning or a wall top has no hull of its own that reaches 32 u); both tests must pass at all 5 samples (a body half over an edge is pushed off; one lying wholly on a crate top or a stack, a stair or a ramp is fine). `server/tf_corpse_support.{h,cpp}` applies it: in `CBasePlayer::PlayerDeathThink`, before the body freezes (and so before `CopyToBodyQue`), an unsupported body is pushed off toward the air side (140 u/s, harder each try, up to 8 tries) and is not frozen until it rests on a supported floor; after 8 tries or 2 s it is moved at once to the nearest supported floor beside the support (a hull-fit check; the NPC corpse settle uses the same move). Standing and crouched alike. Log (both builds): `TFCORPSE slide ent= supported=k/5 dir=`, `TFCORPSE settled ent= supported=k/5 tries= rest= floors= yaw=`, `TFCORPSE relocate ent= from= to=`. Test build: `tf_corpse_selftest`, `tf_corpse_support 0` (rule off, for before shots), `tf_dev_corpse_cam <player> [dist] [eyeUp]` (the host beside the body, side-on; a negative distance views from the other side), `tf_dev_corpse_scan` (lists thin elevated tops on the map).
