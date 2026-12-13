/*
tf_vip_rules.h - Tactical Force P15ba: the pure rules of VIP assassination (tasks 2 to 4 add to this namespace)
Compiled into the client, server and menu DLL. No engine calls.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_vip_rules
{
// the base name of a map (after the last '/' or '\', without a trailing ".bsp") starts with "as_" in any letter case; nullptr and "" are false
bool IsVipMapName( const char *map );
}
