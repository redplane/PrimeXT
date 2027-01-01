/*
tf_variant_pool_server.h - Tactical Force P15db.5 (V17, V18, R3, R4): the server's pool of random variants for one multiplayer map load, and the draw of bots and Gun game
The pure rules are game_shared/tf_variant_pool. The pool is built at every multiplayer map load (ServerActivate), lives in server memory only and is cleared at map
change (ServerDeactivate); nothing is written to disk. A bot that is given a gun and a Gun game roll draw Default or one of the gun's pool variants, each with equal
chance (today 50 % plain, 50 % ACOG); the HK USP and every gun with no pool variant is always Default.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

class CBasePlayer;
class CBasePlayerItem;

namespace tf_variant_pool_server
{
constexpr int kDraw = -2;	// DrawAndMount's `forced`: roll the draw

void BeginMap( void );		// ServerActivate, multiplayer only: one variant per gun that takes an item; "TFVARIANT pool map=<m> n=<n> list=<...>"
void EndMap( void );		// ServerDeactivate: the pool is cleared; "TFVARIANT pool cleared"
int PoolSize( void );
// after a bot or a Gun game player was given the gun `item`: draw (forced = kDraw) and mount, or mount the pool variant `forced` (-1 = Default; the Gun game's kept gun).
// Returns the pool index (-1 = Default). why: bot | gungame
int DrawAndMount( CBasePlayer *pl, CBasePlayerItem *item, const char *why, int forced = kDraw );
const char *NameOf( int index );	// the variant's name ("ACOG"); "" for -1 or an index the pool does not hold
CBasePlayerItem *FindGiven( CBasePlayer *pl, const char *classname );	// the item of that class the player carries now; nullptr when none
#ifdef TF_DEV_TESTS
void DevSetRoll( float roll );	// the next draws use this roll (test stages); < 0 = random again
#endif
}
