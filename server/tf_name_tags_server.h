/*
tf_name_tags_server.h - Tactical Force P15ca.20: the server side of the overhead teammate names
Every frame the server builds, for each human client, the list of the players who may carry a tag above their heads for him (tf_name_tags::SubjectOf:
his living teammates, or every living player on a team for a pure Spectator, nobody in a mode without teams or in single-player) with their health and
armour percent, and sends it as the TFTags user message when it changed. The client draws a subject only when it also sees him (tf_name_tags_client).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_name_tags_server
{
void Reset( void );	// ServerActivate: every receiver's cache is invalid (a full send follows)
void OnPutInServer( int index );	// ClientPutInServer: a forced full send to this receiver
void OnDisconnect( int index );	// ClientDisconnect: the receiver's cache goes, and the subject leaves every list this frame
void Frame( void );	// StartFrame: build, compare, send TFTags; logs TFTAGS
#ifdef TF_DEV_TESTS
void RegisterDevCommands( void );	// tf_test_nametags
void NoteMessage( int msgType );	// MESSAGE_BEGIN hook of the test build: counts StatusText / StatusValue (the removed crosshair readout)
#endif
}
