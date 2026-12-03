/*
tf_empty_weapon.h - Tactical Force P15k: an empty weapon stays in hand and is reloaded by hand (players)
The pure decision CBaseWeaponContext::ItemPostFrame runs when no fire button is down, so the self-test drives exactly what the game runs.
A player never gets an automatic switch away from an empty weapon and never an automatic reload; a bot (a fake client or a CBasePlayer
subclass overriding CBasePlayer::EmptyWeaponPolicy) keeps both. NPCs never run a weapon context.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_reload_gate.h"

namespace tf_empty_weapon
{
enum class Owner { Player, Bot };

struct Policy
{
	bool autoReload;	// reload an empty weapon by itself
	bool autoSwitch;	// put an empty weapon away by itself (GetNextBestWeapon)
};

constexpr Policy kPlayerPolicy = { false, false };	// the human's requests 3 and 4
constexpr Policy kBotPolicy = { true, true };		// the hook for future bots: today's behaviour

constexpr Policy ForOwner( Owner o ) { return o == Owner::Bot ? kBotPolicy : kPlayerPolicy; }
inline const char *OwnerName( Owner o ) { return o == Owner::Bot ? "bot" : "player"; }

enum class Action { Idle, Switch, Reload, HoldEmpty };

struct In
{
	bool serverSide;	// the switch is decided on the server only
	bool useable;		// CBaseWeaponContext::IsUseable() (clip or reserve)
	bool cycleOver;		// m_flNextPrimaryAttack < time base
	bool animOver;		// ReloadAnimOver()
	int clip;
	bool noAutoSwitchFlag;	// ITEM_FLAG_NOAUTOSWITCHEMPTY
	bool noAutoReloadFlag;	// ITEM_FLAG_NOAUTORELOAD
	Policy policy;
};

// The old order of the branch is kept: first the empty-weapon switch (server), else the automatic reload.
// A weapon that is not useable and whose cycle is over never reaches the reload (as before), also when the switch is refused.
inline Action Decide( const In &in )
{
	if( in.serverSide && !in.useable && in.cycleOver )
	{
		if( in.noAutoSwitchFlag )
			return Action::Idle;		// the weapon asks to be kept: not a player rule, nothing to hold
		return in.policy.autoSwitch ? Action::Switch : Action::HoldEmpty;
	}
	if( tf_reload_gate::AutoReloadDue( in.clip, in.noAutoReloadFlag, in.cycleOver, in.animOver ))
		return in.policy.autoReload ? Action::Reload : Action::HoldEmpty;
	return Action::Idle;
}
}
