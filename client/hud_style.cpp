/*
hud_style.cpp - soft-white HUD colour and backing-box geometry (Tactical Force P12a)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "hud_style.h"
#include <math.h>

namespace hud_style
{
bool NeedsColorReset( float savedRevision )
{
	return !( savedRevision >= (float)kColorRevision );	// NaN compares false -> reset
}

static int RoundI( float v ) { return (int)floorf( v + 0.5f ); }
static int MaxI( int a, int b ) { return a > b ? a : b; }
static int MinI( int a, int b ) { return a < b ? a : b; }

int Pad( int screenH )
{
	if( screenH <= 0 ) return 2;
	return MaxI( 2, RoundI( kPadAt1080 * (float)screenH / 1080.0f ));
}

int CornerRadius( const Rect &box, int screenH )
{
	if( box.w <= 0 || box.h <= 0 || screenH <= 0 ) return 0;
	int r = RoundI( kRadiusAt1080 * (float)screenH / 1080.0f );
	const int cap = MinI( box.w, box.h ) / 2;
	if( r > cap ) r = cap;
	if( r < 0 ) r = 0;
	return r;
}

Rect Union( const Rect &a, const Rect &b )
{
	const bool ea = a.w <= 0 || a.h <= 0, eb = b.w <= 0 || b.h <= 0;
	if( ea ) return eb ? Rect{ 0, 0, 0, 0 } : b;
	if( eb ) return a;
	const int x0 = MinI( a.x, b.x ), y0 = MinI( a.y, b.y );
	const int x1 = MaxI( a.x + a.w, b.x + b.w ), y1 = MaxI( a.y + a.h, b.y + b.h );
	return Rect{ x0, y0, x1 - x0, y1 - y0 };
}

Rect BoxAround( const Rect &content, int screenW, int screenH )
{
	if( content.w <= 0 || content.h <= 0 ) return Rect{ 0, 0, 0, 0 };
	const int p = Pad( screenH );
	int x0 = content.x - p, y0 = content.y - p;
	int x1 = content.x + content.w + p, y1 = content.y + content.h + p;
	if( x0 < 0 ) x0 = 0;
	if( y0 < 0 ) y0 = 0;
	if( x1 > screenW ) x1 = screenW;
	if( y1 > screenH ) y1 = screenH;
	if( x1 <= x0 || y1 <= y0 ) return Rect{ 0, 0, 0, 0 };
	return Rect{ x0, y0, x1 - x0, y1 - y0 };
}

Rect HealthContent( int screenH, int digitW, int fontH, int crossW, int crossH )
{
	const int y = screenH - fontH - fontH / 2;
	const int x0 = crossW / 2;
	const int x1 = crossW + digitW / 2 + 3 * digitW + digitW / 2 + digitW / 10;
	return Rect{ x0, y, x1 - x0, MaxI( fontH, crossH ) };
}

Rect AmmoContent( int screenW, int screenH, int digitW, int fontH, int iconW, int iconH, bool hasClip )
{
	const int y = screenH - fontH - fontH / 2;
	const int iOffset = iconH / 8;
	int x0, w;
	if( hasClip )
	{
		x0 = screenW - 8 * digitW - iconW;
		w = 3 * digitW + digitW / 2 + digitW / 10 + digitW / 2 + 3 * digitW + iconW;
	}
	else
	{
		x0 = screenW - 4 * digitW - iconW;
		w = 3 * digitW + iconW;
	}
	const int top = MinI( y, y - iOffset );
	const int bottom = MaxI( y + fontH, y - iOffset + iconH );
	return Rect{ x0, top, w, bottom - top };
}

RowSpan Row( int row, int height, int radius, int alpha )
{
	const RowSpan none = { 0, 0 };
	if( row < 0 || row >= height || radius <= 0 ) return none;
	const float cy = (float)row + 0.5f;
	float dy;
	if( cy < (float)radius ) dy = (float)radius - cy;
	else if( cy > (float)( height - radius )) dy = cy - (float)( height - radius );
	else return none;
	const float r = (float)radius;
	float inner = r * r - dy * dy;
	if( inner < 0.0f ) inner = 0.0f;
	const float insetF = r - sqrtf( inner );
	const int inset = (int)floorf( insetF );
	const float frac = insetF - (float)inset;
	RowSpan s = { inset, 0 };
	if( frac > 0.001f ) s.edgeAlpha = RoundI( (float)alpha * ( 1.0f - frac ));
	return s;
}

int RowGrey( int row, int height )
{
	if( height <= 0 ) return kTopGrey;
	float t = ( (float)row + 0.5f ) / (float)height;
	if( t < 0.0f ) t = 0.0f;
	if( t > 1.0f ) t = 1.0f;
	int g = RoundI( (float)kTopGrey + (float)( kBottomGrey - kTopGrey ) * t );
	if( g > kTopGrey ) g = kTopGrey;
	if( g < kBottomGrey ) g = kBottomGrey;
	return g;
}
}
