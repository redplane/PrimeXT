/*
tf_weapon_switch.h - Tactical Force P15p: the weapon switch state machine with a holster wait (pure, no engine calls)
Server (CBasePlayer::SelectItem / SelectLastItem) and client prediction (HandleWeaponSwitch) ask OnRequest the same question on the same
networked inputs. A weapon with a holster animation is put away for its length first; the player's next-attack timer carries the wait,
so fire, reload and zoom are refused for free; the pending target id rides in clientdata_t.vuser3.x.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_weapon_switch
{
enum class How { Holster, Instant };	// Instant: a system selection (give, loadout, drop auto-select, test command): never waits
enum class Request { Ignore, SwitchNow, StartHolster, Retarget, CancelHolster, Defer };	// P15ac: Defer = the weapon in hand is busy (a grenade): the switch waits for its animation

struct RequestIn
{
	bool hasActive;
	bool activeCanHolster;
	int activeId;
	int requestedId;
	int pendingId;		// 0 = no holster running
	float holsterLen;	// seconds the weapon in hand needs to put away; <= 0 = none (instant)
	How how;
	float activeBusyLeft = 0.0f;	// P15ac (D16): seconds the weapon in hand is busy (BusyAnimLeft); 0 for every gun
};

// Instant -> SwitchNow (a running holster is dropped by the caller). A holster is running: the weapon in hand requested -> CancelHolster,
// the pending target requested again -> Ignore, another weapon -> Retarget (the last request wins). No holster running (P15ac: a queued switch counts as pending): the Q4 rule
// (tf_weapon_select::AllowSwitch) may refuse (Ignore); a holster length > 0 -> StartHolster; else SwitchNow.
Request OnRequest( const RequestIn &in );

constexpr bool CompleteDue( int pendingId, float playerNextAttack ) { return pendingId != 0 && playerNextAttack <= 0.0f; }
// P15ac: a queued switch (Request::Defer) whose weapon is no longer busy starts its holster now
constexpr bool DeferDue( int pendingId, bool deferred, float activeBusyLeft ) { return pendingId != 0 && deferred && activeBusyLeft <= 0.0f; }
const char *RequestName( Request r );	// "ignore", "switch-now", "start-holster", "retarget", "cancel-holster", "defer"; "" out of range
}
