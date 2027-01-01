/*
tf_loadout_ui.h - Tactical Force P15da.2: the in-game loadout screen's profile rules (pure, no engine calls; compiled into the client and the menu)
The state of the server's answer (the client cvar tf_loadout_profile_state), the Change button, the profile the screen shows (matched by the
tag of the registered set, never by name), the picker rows and the confirm box preview. Decisions L6 - L9, L12, L14, L17 of
plans/2026-12-28_2027-01-01/loadout-profile-change-p15da/goal.md. It lives beside tf_loadout_lock (same namespace) but in its own file because it
needs the profile file model, which the server does not link.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_loadout_lock.h"
#include "tf_loadout_profile.h"

namespace tf_loadout_lock
{
constexpr float kAnswerTimeout = 3.0f;	// seconds without an answer: a registration becomes "Unsupported", a Change comes back
constexpr const char *kLockedProfileName = "Previous profile (locked on this map)";

enum class Phase : unsigned char { Waiting = 0, Known, Pending, Unsupported };
struct UiState
{
	Phase phase = Phase::Waiting;
	int left = kChangesPerMap;
	ProfileEvent event = ProfileEvent::Status;
	Refusal reason = Refusal::None;
	int flags = 0;		// TFLoadProf flags: 1 Gun game, 2 a set is registered, 4 applied now, 8 kept for the next spawn
	unsigned tag = 0;
	int seq = 0;
	int mapSeq = 0;
};
constexpr int kFlagGunGame = 1, kFlagHasSet = 2;
UiState ParseUiState( const char *text );	// null / damaged / out of range -> a default Waiting state
int FormatUiState( const UiState &s, char *out, int size );	// "<phase> <left> <event> <reason> <flags> <tag> <seq> <mapseq>"; the length, -1 when size is too small

// the Change button (AC4 - AC6, AC9, the old-server case). Order of the reasons: Unsupported, Waiting, Pending, GunGame, NoChangesLeft, Enabled.
enum class ButtonWhy : unsigned char { Enabled = 0, Waiting, Pending, NoChangesLeft, GunGame, Unsupported };
struct ChangeButton { ButtonWhy why; char label[24]; const char *hint; };	// enabled only for Enabled
ChangeButton ButtonFor( const UiState &s );
const char *ButtonWhyName( ButtonWhy w );	// "enabled", "waiting", "pending", "no-changes-left", "gungame", "unsupported"

// the profile the screen shows (AC3, AC13)
ProfileSet SetOf( const tf_loadout_profile::Profile &p );	// WireForLoadout x 3 + selectedLoadout
int FindViewProfile( const tf_loadout_profile::Store &s, unsigned tag );	// the first profile whose SetTag( SetOf ) is tag; -1 none (tag 0 never matches)
tf_loadout_profile::Profile ProfileFromWires( const ProfileSet &set );	// kLockedProfileName, the loadouts read back from the three wires
bool SetIsEmpty( const ProfileSet &s );	// the three wires empty (a player with no profile)

// the picker (AC7) and the confirm box (AC8, L17)
struct PickerRow { bool pickable; bool inUse; char note[96]; };	// note: "In use" / "Invalid: Loadout 2: <reason>" / ""
PickerRow PickerRowFor( const tf_loadout_profile::Profile &p, unsigned inUseTag );
// part 0: "Loadout 1 (selected): Primary AK-47 | Secondary Glock 18" (+ " | Melee X" when it is not the knife); part 1: "Explosive 2 x M61 | Flashbang none | Armor Kevlar | Packs 2 x 5.56 NATO"
int PreviewLine( const tf_loadout_profile::Profile &p, int loadout, int part, char *out, int size );
int ConfirmTitle( const char *profileName, int left, char *out, int size );	// "Change to <name>? <left> changes left on this map" (1: "change")
}
