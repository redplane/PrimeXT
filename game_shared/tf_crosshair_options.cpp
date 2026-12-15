/*
tf_crosshair_options.cpp - Tactical Force P15bg.1: the crosshair choices of the Customize screen (pure tables)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_crosshair_options.h"
#include <math.h>
#include <stdio.h>

namespace tf_crosshair_options
{

namespace
{
// the order the menu lists them; the style values are those of client/crosshair_math.h
const TypeRow kTypes[] = {
	{ "Cross", 0 },
	{ "Cross with dot", 1 },
	{ "Circle with dot", 2 },	// P15bg.2: the label says what is drawn (the circle keeps its centre dot)
};

// Green is the client default (tf_crosshair_color "50 250 50")
const ColorRow kColors[] = {
	{ "Green", 50, 250, 50 },
	{ "Red", 250, 50, 50 },
	{ "Yellow", 250, 250, 50 },
	{ "Cyan", 50, 250, 250 },
	{ "Blue", 50, 120, 250 },
	{ "Magenta", 250, 50, 250 },
	{ "White", 250, 250, 250 },
};

// Medium is the client default (size 5, thickness 1, dot 2). The size is the line length; for the circle it scales the smallest radius
// (crosshair_math::CircleSizeFactor), the thickness is the line and ring width, the dot the centre dot's diameter
const SizeRow kSizes[] = {
	{ "Small", 3.0f, 1.0f, 1.5f },
	{ "Medium", 5.0f, 1.0f, 2.0f },
	{ "Large", 8.0f, 1.5f, 3.0f },
	{ "Extra large", 12.0f, 2.0f, 4.0f },
};

template<typename T, size_t N> constexpr int Count( const T ( & )[N] ) { return (int)N; }
int Clamp( int i, int n ) { return i < 0 ? 0 : ( i >= n ? n - 1 : i ); }
bool Finite( float v ) { return v == v && v - v == 0.0f; }
bool Same( float a, float b ) { return fabsf( a - b ) < 0.01f; }
}

int TypeCount( void ) { return Count( kTypes ); }
int ColorCount( void ) { return Count( kColors ); }
int SizeCount( void ) { return Count( kSizes ); }
const TypeRow &TypeAt( int i ) { return kTypes[Clamp( i, TypeCount())]; }
const ColorRow &ColorAt( int i ) { return kColors[Clamp( i, ColorCount())]; }
const SizeRow &SizeAt( int i ) { return kSizes[Clamp( i, SizeCount())]; }
int DefaultType( void ) { return 0; }
int DefaultColor( void ) { return 0; }
int DefaultSize( void ) { return 1; }

int TypeIndexForStyle( float style )
{
	if( !Finite( style ))
		return -1;
	for( int i = 0; i < TypeCount(); i++ )
		if( Same( style, (float)kTypes[i].style ))
			return i;
	return -1;
}

int ColorIndexFor( const char *colorCvar )
{
	if( !colorCvar )
		return -1;
	int r = 0, g = 0, b = 0;
	char extra = 0;
	if( sscanf( colorCvar, "%d %d %d %c", &r, &g, &b, &extra ) != 3 )
		return -1;
	for( int i = 0; i < ColorCount(); i++ )
		if( kColors[i].r == r && kColors[i].g == g && kColors[i].b == b )
			return i;
	return -1;
}

int SizeIndexFor( float size, float thickness, float dot )
{
	if( !Finite( size ) || !Finite( thickness ) || !Finite( dot ))
		return -1;
	for( int i = 0; i < SizeCount(); i++ )
		if( Same( size, kSizes[i].size ) && Same( thickness, kSizes[i].thickness ) && Same( dot, kSizes[i].dot ))
			return i;
	return -1;
}

bool ColorString( int i, char *buf, size_t size )
{
	if( !buf || size == 0 )
		return false;
	const ColorRow &c = ColorAt( i );
	const int n = snprintf( buf, size, "%d %d %d", c.r, c.g, c.b );
	return n > 0 && (size_t)n < size;
}

}
