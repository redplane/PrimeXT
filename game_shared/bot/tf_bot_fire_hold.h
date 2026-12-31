/*
tf_bot_fire_hold.h - Tactical Force P15ct.1: why a bot that sees an enemy has not fired yet (pure, engine-free, compiled into both DLLs)
One contact = one target seen from its first sighting to the first shot. Every think that holds the shot is classified; the reason that held longest after the reaction
delay is logged with the first shot (TFBOTREACT, test build).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_bot
{
enum class HoldWhy : unsigned char { None = 0, Reaction, Turn, Mode, Burst, Budget, Hostage, Teammate, Leash, Zoom, Tap, Release, Frozen, NoGun, Other, Ambush, Count };
const char *HoldWhyName( HoldWhy w );		// "none" "reaction" "turn" "mode" "burst" "budget" "hostage" "teammate" "leash" "zoom" "tap" "release" "frozen" "nogun" "other" "ambush" (P15cx.3: an ambusher holds the shot until the target is inside its weapon's useful range)

struct ContactLog
{
	int target = -1;
	float firstSeen = 0.0f, firstShot = -1.0f, angle = 180.0f;		// angle: view to target at the first sighting (degrees)
	float heldFor[(int)HoldWhy::Count] = {};
	void Begin( int targetEnt, float seenAt );		// a new contact: every counter cleared
	void Note( HoldWhy why, float dt );			// this think held the shot for `why`
	bool Fire( float now );					// the first shot of the contact: true once (firstShot is set)
	HoldWhy Dominant( void ) const;				// the reason held longest, Reaction and Turn excluded; None when nothing else held
};
}
