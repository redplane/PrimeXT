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

## Licence

PrimeXT has no top-level LICENSE file; files carry their own headers (Valve HLSDK licence and GPLv3+).
See upstream. The licence texts shipped with Tactical Force are added by the Tactical Force repository.
