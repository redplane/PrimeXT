/*
tf_name_tags_client.h - Tactical Force P15ca.20: the client side of the overhead teammate names
The server sends the list of this player's tag subjects (TFTags: index, health %, armour %). A subject is drawn only when the client also sees him: his entity is in the
current packet, his head is in front of the camera, on screen, within 52 m and not hidden by the world (one point trace from the camera). The look is tuned on screenshots.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_name_tags_client
{
int MsgTFTags( const char *pszName, int iSize, void *pbuf );	// the TFTags user message
int MsgTFTagPos( const char *pszName, int iSize, void *pbuf );	// P15cg.2: the TFTagPos user message (the position of a hidden ghost teammate, Rebel clients only)
bool HiddenPos( int index, float now, float out[3], bool &ducking );	// P15cg.2: the delayed, smoothed position of a hidden ghost; false when there is none or it is stale
void Reset( void );	// InitHUD, ResetHUD, VidInit: no subject
void Draw( float flTime );	// CHud::Redraw
bool HasSubject( int index, int &health, int &armour );	// the self-test and the dev dump
int Count( void );
}
