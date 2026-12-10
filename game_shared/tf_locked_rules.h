/*
tf_locked_rules.h - Tactical Force P15ax.3: the server rules a host cannot change
Compiled into the client and the server DLL. Pure functions, no engine calls. See TACTICAL_FORCE.md "Locked server rules (P15ax.3)".

The table is the one place of the locked cvar values. The game rules use the constants below instead of reading the cvars, and the server's
watcher (server/tf_locked_server.cpp) sets each cvar back to its locked value and logs the attempt.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_locked_rules
{
struct Row { const char *cvar; const char *value; };

int Count( void );	// 8
const Row &At( int i );	// fixed order; an index out of range gives the first row
const Row *Find( const char *cvar );	// case-insensitive; nullptr when the cvar is not locked (or nullptr)

// numeric compare when both texts are whole numbers ("1" = "1.0" = "1.000000"), else exact text; nullptr and "" are never equal to anything
bool SameValue( const char *current, const char *locked );

constexpr float kFallDamage = 10.0f;	// the stock fixed fall damage (mp_falldamage 0)
constexpr bool kWeaponStay = false;	// mp_weaponstay 0
constexpr bool kForceRespawn = true;	// mp_forcerespawn 1
constexpr bool kFootsteps = true;	// mp_footsteps 1 (the walk / run rule still decides who is heard)
constexpr bool kAutoCrosshair = false;	// mp_autocrosshair 0
}
