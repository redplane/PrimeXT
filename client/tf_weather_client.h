/*
tf_weather_client.h - Tactical Force P15ck.2: the client's copy of the server's weather plan (the TFWeather message)
The message exists in multiplayer only, so a client in single-player (or on an Off server) never has an active plan and every later weather effect (P15ck.3 to P15ck.7)
leaves the map exactly as it is. The plan is reset at VidInit (a new map) and replaced by the next TFWeather message.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "tf_weather_rules.h"

namespace tf_weather_client
{
const tf_weather_rules::Plan &Current( void );
unsigned char Flags( void );	// tf_weather_rules::Flag bits: storm, sky darkened by time, active
bool Active( void );		// a TFWeather message made an Open or Dark plan current
void Reset( void );		// back to "no plan": VidInit
// The TFWeather message body (also the self-test's entry): false when it is refused (wrong length, version, out-of-range value); the previous plan is then kept
bool Feed( const unsigned char *bytes, int len );
int MsgTFWeather( const char *pszName, int iSize, void *pbuf );	// the user message hook
}
