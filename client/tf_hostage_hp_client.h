/*
tf_hostage_hp_client.h - Tactical Force P15cu.1 (H115 to H118): the client side of the hostage health bar
The server sends the hostages the player's team leads (TFHostHP: entity index, health %). A bar is drawn only when the client also sees the hostage: its entity is in the
current packet, its head is in front of the camera, on screen, within 52 m and not hidden by the world (the name-tag draw rules); one pale-yellow health bar, no name,
no armour bar.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_hostage_hp_client
{
int MsgTFHostHP( const char *pszName, int iSize, void *pbuf );	// the TFHostHP user message: the whole list, replaces the store
void Reset( void );	// VidInit: no bar from the map before
void Draw( float flTime );	// CHud::Redraw, right after tf_name_tags_client::Draw
bool Has( int ent, int &health );	// the self-test and the dev dump
int Count( void );
bool DrawBarAt( float anchorX, float anchorY, int healthPct );	// the one bar painter (the kill cam, task 49, reuses it); false when the bar is not fully on screen
}
