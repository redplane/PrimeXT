/*
tf_player_marks_server.h - Tactical Force P15ch.1: the server side of the player marks (TFMarks) and the Tab scoreboard DEAD tag
Every frame the server keeps the stable place of every team player (tf_player_marks::Places), builds the list of the players on team 1 / 2 in place order with
their alive flag, and sends it to every human client when it changed (and once to a new client). Only team and alive flag travel: nothing a client may not know.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_player_marks_server
{
void Reset( void );	// ServerActivate: places cleared, every receiver's cache invalid (a full send follows)
void OnPutInServer( int index );	// ClientPutInServer: a full send to this receiver
void OnDisconnect( int index );	// ClientDisconnect: his place goes and he leaves the list
void Frame( void );	// StartFrame: update the places, build the list, send TFMarks to the receivers that need it; logs TFMARKS
#ifdef TF_DEV_TESTS
void RegisterDevCommands( void );	// tf_test_playermarks
#endif
}
