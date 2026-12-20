/*
tf_navmesh_debug.h - Tactical Force P15cb.2: tf_dev_navmesh_show, the navigation mesh drawn with beams to the listen-server host (test build only)
Original Tactical Force code.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#ifdef TF_DEV_TESTS
namespace tf_navmesh_draw
{
void Frame( void );		// called from tf_nav_world::StartFrame
}
#endif
