/*
tf_vip_server.h - Tactical Force P15ba.2: the server side of the VIP's model (task 3 adds the kit and the pickup guard here)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_vip_server
{
constexpr const char *kModelKey = "vip";
constexpr const char *kModelPath = "models/player/vip/vip.mdl";

void NoteModel( bool installed );	// ClientPrecache: models/player/vip/vip.mdl was found and precached (resets the once-per-map missing log)
bool ModelInstalled( void );
void LogModelMissingOnce( void );	// "TFVIP model missing path=..." once per map when the model is not installed
}
