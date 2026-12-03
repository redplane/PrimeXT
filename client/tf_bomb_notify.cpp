/*
tf_bomb_notify.cpp - Tactical Force P15g: the bomb-planted notification, pure rules (no engine calls)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bomb_notify.h"
#include <math.h>
#include <string.h>

namespace tf_bomb_notify
{

int PercentLeft( int pulseIndex, float timer )
{
	if( timer <= 0.0f )
		return -1;
	return 100 - (int)roundf( (float)pulseIndex / timer * 100.0f );	// roundf = AMX floatround, half away from zero
}

bool BandColour( int percent, unsigned char &r, unsigned char &g, unsigned char &b )
{
	if( percent < 0 )
		return false;
	if( percent <= 20 ) { r = 255; g = 0; b = 0; }	// red
	else if( percent <= 40 ) { r = 255; g = 127; b = 0; }	// orange
	else if( percent <= 60 ) { r = 255; g = 255; b = 0; }	// yellow
	else if( percent <= 80 ) { r = 144; g = 248; b = 8; }	// yellow-green
	else { r = 0; g = 255; b = 0; }	// green
	return true;
}

static Look Hidden() { Look l = { false, 0.0f, 0, 0, 0 }; return l; }

// pulse k (k >= 1) at `phase` seconds into it
static Look PulseAt( int k, float phase, float timer )
{
	Look l = Hidden();
	if( k < 1 || phase < 0.0f || phase >= kPulse || timer <= 0.0f )
		return l;
	if( !BandColour( PercentLeft( k, timer ), l.r, l.g, l.b ))
		return Hidden();
	l.visible = true;
	l.alpha = phase < kFadeIn ? phase / kFadeIn : ( kPulse - phase ) / kFadeOut;
	if( l.alpha < 0.0f ) l.alpha = 0.0f;
	if( l.alpha > 1.0f ) l.alpha = 1.0f;
	return l;
}

Look Pulse( float secondsSincePlant, float timer )
{
	if( !( secondsSincePlant >= kFirstDelay ))	// also catches NaN
		return Hidden();
	const int k = (int)floorf( secondsSincePlant / kPulse );
	return PulseAt( k, secondsSincePlant - k * kPulse, timer );
}

Look PulseAfterHide( float secondsSincePlant, float hiddenAt, float timer )
{
	if( !( secondsSincePlant >= kFirstDelay ))
		return Hidden();
	const int k = (int)floorf( secondsSincePlant / kPulse );
	// only the pulse that was running when the bomb stopped is finished; later ones never start
	if( !( hiddenAt >= (float)k * kPulse ))
		return Hidden();
	return PulseAt( k, secondsSincePlant - k * kPulse, timer );
}

Rect PlaceBeside( int frameX, int frameY, int frameW, int frameH )
{
	( void )frameW;
	const int fh = frameH < 1 ? 1 : frameH;
	const float s = (float)fh * kIconInkOfFrame / kInkH;
	Rect r;
	r.w = (int)( kCanvasW * s + 0.5f );
	r.h = (int)( kCanvasH * s + 0.5f );
	if( r.w < 1 ) r.w = 1;
	if( r.h < 1 ) r.h = 1;
	const float gap = (float)fh * kIconGapOfFrame;
	const float inkRight = (float)frameX - gap;
	r.x = (int)floorf( inkRight - ( kInkCX + kInkW * 0.5f ) * s + 0.5f );
	r.y = (int)floorf( (float)frameY + (float)fh * 0.5f - kInkCY * s + 0.5f );
	return r;
}

Rect Place( int screenW, int screenH, float scaleMul, int yOffset )
{
	const float s = (float)screenH / kReferenceHeight * kScale * scaleMul;
	Rect r;
	r.w = (int)( kCanvasW * s + 0.5f );
	r.h = (int)( kCanvasH * s + 0.5f );
	if( r.w < 1 ) r.w = 1;
	if( r.h < 1 ) r.h = 1;
	r.x = ( screenW - r.w ) / 2;
	r.y = (int)( kTopY * s + 0.5f ) + yOffset;
	return r;
}

bool TgaToRgba( const unsigned char *f, size_t size, int &w, int &h, unsigned char *rgba, size_t rgbaSize )
{
	if( !f || !rgba || size < 18 )
		return false;
	const int idLen = f[0], cmapType = f[1], type = f[2];
	const int iw = f[12] | ( f[13] << 8 ), ih = f[14] | ( f[15] << 8 );
	const int bpp = f[16], desc = f[17];
	if( cmapType != 0 || type != 2 || ( bpp != 24 && bpp != 32 ) || iw <= 0 || ih <= 0 )
		return false;
	const size_t bytes = (size_t)( bpp / 8 );
	const size_t off = 18 + (size_t)idLen;
	if( size < off + (size_t)iw * ih * bytes || rgbaSize < (size_t)iw * ih * 4 )
		return false;
	const bool topDown = ( desc & 0x20 ) != 0;
	for( int row = 0; row < ih; row++ )
	{
		const unsigned char *src = f + off + (size_t)row * iw * bytes;
		unsigned char *dst = rgba + (size_t)( topDown ? row : ih - 1 - row ) * iw * 4;
		for( int x = 0; x < iw; x++, src += bytes, dst += 4 )
		{
			dst[0] = src[2]; dst[1] = src[1]; dst[2] = src[0];	// BGR -> RGB
			dst[3] = bytes == 4 ? src[3] : 255;
		}
	}
	w = iw; h = ih;
	return true;
}

}
