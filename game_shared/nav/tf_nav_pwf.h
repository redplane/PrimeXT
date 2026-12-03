/*
tf_nav_pwf.h - Tactical Force P14b: SyPB waypoint file (.pwf, "PODWAY!" version 7) parser (engine-free)
Portions ported from SyPB (CCNHsK-Dev), GPL-3.0, SyPB_BOT/include/core.h (WaypointHeader, Path) and
SyPB_BOT/source/waypoint.cpp (Waypoint::Load).
SyPB files carry the MIT notice: Copyright (c) 2003-2023, by HsK-Dev Blog; Copyright (c) 2003-2009, by Yet Another POD-Bot Development Team.
The port is used under GPL-3.0 and keeps that notice (see licenses/NOTICE.txt).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_nav_graph.h"

namespace tf_nav_pwf
{
constexpr int kVersion = 7, kHeaderSize = 80, kRecordSize = 204;
enum class LoadError { None, TooShort, BadMagic, BadVersion, BadCount, SizeMismatch, MapNameMismatch };
const char *LoadErrorName( LoadError e );
struct Header { int version; int count; char mapName[33]; char author[33]; };
// expectedMap may be null (no map name check). On any error the graph is left empty.
LoadError Parse( const uint8_t *data, size_t size, const char *expectedMap, tf_nav::Graph &out, Header *header = nullptr );
}
