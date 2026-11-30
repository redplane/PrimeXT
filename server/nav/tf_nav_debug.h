/*
tf_nav_debug.h - Tactical Force P14b: tf_nav_show / path drawing (test build only; the real build compiles nothing here)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "nav/tf_nav_search.h"

#ifdef TF_DEV_TESTS
namespace tf_nav_draw
{
void Frame( void );											// called from tf_nav_world::StartFrame
void SetPath( const tf_nav::Path &p, float now );			// the path drawn for 10 s
}
#endif
