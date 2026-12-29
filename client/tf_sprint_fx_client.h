/*
tf_sprint_fx_client.h - Tactical Force P15cr.1: the client side of the zombie sprint effect
The server sends the flag in clientdata vuser2.y (the zombie's own, or the watched zombie's for an in-eye spectator).
*/
#pragma once

namespace tf_sprint_fx_client
{
void NoteServer( int flag );	// HUD_TxferLocalOverrides: client->vuser2.y; logs "TFZOMBIE sprintfx on|off" on a change
float FovAdd( void );		// CHud::UpdateClientData: cdata->fov = m_iFOV + FovAdd() (the kill cam override stays after it)
void Draw( void );		// CHud::Redraw, before the HUD elements; nothing when the level is 0
void Reset( void );		// VidInit and an observer-target change
void NoteObserverTarget( int target );	// the watched player (0 = none); a change resets the effect
float LevelNow( void );		// for the self-test and the evidence logs
}
