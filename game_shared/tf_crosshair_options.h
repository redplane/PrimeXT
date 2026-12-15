/*
tf_crosshair_options.h - Tactical Force P15be.1: the crosshair choices of the Customize screen (pure, no engine calls)

The menu (menu/tf_customize_menu.cpp) offers three lists: type, colour and size. Each choice writes the client's archived crosshair
cvars (client/hud_crosshair.cpp registers them); the HUD reads only the cvars, so single-player and multiplayer draw the same crosshair.
Reading back: the menu shows the row matching the current cvars, or "Custom" when they were set by hand in the console.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include <stddef.h>

namespace tf_crosshair_options
{

// the client cvars the menu writes (FCVAR_ARCHIVE, registered by the client HUD)
constexpr const char *kStyleCvar = "tf_crosshair_style";
constexpr const char *kColorCvar = "tf_crosshair_color";
constexpr const char *kSizeCvar = "tf_crosshair_size";
constexpr const char *kThicknessCvar = "tf_crosshair_thickness";
constexpr const char *kDotCvar = "tf_crosshair_dot";

struct TypeRow { const char *label; int style; };	// style: the tf_crosshair_style value (0 lines, 1 lines + dot, 2 circle + dot)
struct ColorRow { const char *label; int r, g, b; };
struct SizeRow { const char *label; float size, thickness, dot; };	// 480-line units, as the cvars

int TypeCount( void );
int ColorCount( void );
int SizeCount( void );
const TypeRow &TypeAt( int i );		// i is clamped into the table
const ColorRow &ColorAt( int i );
const SizeRow &SizeAt( int i );
int DefaultType( void );	// the rows equal to the client's cvar defaults
int DefaultColor( void );
int DefaultSize( void );

// the row the current cvar values show; -1 = none matches (set by hand: the menu shows "Custom")
int TypeIndexForStyle( float style );
int ColorIndexFor( const char *colorCvar );	// "r g b", the parse of the client (exactly three integers)
int SizeIndexFor( float size, float thickness, float dot );

// "r g b" of a colour row, for tf_crosshair_color; false when the buffer is too small
bool ColorString( int i, char *buf, size_t size );

}
