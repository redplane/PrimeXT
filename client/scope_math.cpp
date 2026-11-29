/*
scope_math.cpp - Tactical Force P11o: pure helpers of the scope overlay and the movement blur (see scope_math.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "scope_math.h"
#include <math.h>

namespace scope_math
{
namespace
{
float Clamp01( float v ) { return v < 0.0f ? 0.0f : ( v > 1.0f ? 1.0f : v ); }
}

float StepBlurAmount( float amount, bool zoomed, bool steady, float dt, float fadeTime )
{
	if( !zoomed )
		return 0.0f;

	amount = isfinite( amount ) ? Clamp01( amount ) : 0.0f;
	const float target = steady ? 0.0f : 1.0f;

	if( !( dt > 0.0f ) || !isfinite( dt ))
		return amount;
	if( !( fadeTime > 0.0f ))
		return target;

	const float step = dt / fadeTime;
	if( amount < target )
		return amount + step > target ? target : amount + step;
	return amount - step < target ? target : amount - step;
}

Layout ComputeLayout( int w, int h )
{
	Layout l;
	l.cx = (float)w * 0.5f;
	l.cy = (float)h * 0.5f;
	l.radius = (float)h * 0.5f;
	l.left = w > h ? (float)( w - h ) * 0.5f : 0.0f;
	l.right = w > h ? l.left + (float)h : (float)w;
	return l;
}

float MaskAlpha( float x, float y, float featherUnits )
{
	const float d = sqrtf( x * x + y * y );
	if( !( featherUnits > 0.0f ))
		return d >= 1.0f ? 255.0f : 0.0f;
	return Clamp01( 0.5f + ( d - 1.0f ) / ( 2.0f * featherUnits )) * 255.0f;
}
}

namespace scope_math
{
float CrosshairSize( int screenH )
{
	return screenH > 0 ? (float)screenH : 0.0f;
}

namespace
{
int ReadInt( const unsigned char *p )
{
	return (int)( (unsigned)p[0] | ( (unsigned)p[1] << 8 ) | ( (unsigned)p[2] << 16 ) | ( (unsigned)p[3] << 24 ));
}
}

bool DecodeSpriteAlpha( const unsigned char *data, int size, unsigned char *alpha, int capacity, int &w, int &h )
{
	const int kHeader = 40, kPalette = 2 + 768, kFrameHeader = 4 + 16;
	if( !data || !alpha || size < kHeader + kPalette + kFrameHeader )
		return false;
	if( ReadInt( data ) != 0x50534449 || ReadInt( data + 4 ) != 2 )	// "IDSP", version 2
		return false;
	const int texFormat = ReadInt( data + 12 );
	const int numFrames = ReadInt( data + 28 );
	if( numFrames < 1 )
		return false;
	const unsigned char *frame = data + kHeader + kPalette;
	if( ReadInt( frame ) != 0 )	// a frame group, not a single frame
		return false;
	const int fw = ReadInt( frame + 12 ), fh = ReadInt( frame + 16 );
	if( fw <= 0 || fh <= 0 || fw > 4096 || fh > 4096 || fw * fh > capacity )
		return false;
	if( size < kHeader + kPalette + kFrameHeader + fw * fh )
		return false;
	const unsigned char *px = frame + kFrameHeader;
	for( int i = 0; i < fw * fh; i++ )
	{
		if( texFormat == 2 )	// SPR_INDEXALPHA
			alpha[i] = px[i];
		else if( texFormat == 3 )	// SPR_ALPHTEST: index 255 is transparent
			alpha[i] = px[i] == 255 ? 0 : 255;
		else
			alpha[i] = 255;
	}
	w = fw;
	h = fh;
	return true;
}
}

namespace scope_math
{
int BlurLevel( float amount )
{
	if( !isfinite( amount ))
		return 0;
	const float a = amount < 0.0f ? 0.0f : ( amount > 1.0f ? 1.0f : amount );
	return (int)floorf( a * (float)( kBlurLevels - 1 ) + 0.5f );
}

float SigmaFraction( float tapPx1080 )
{
	if( !( tapPx1080 > 0.0f ) || !isfinite( tapPx1080 ))
		return 0.0f;
	return tapPx1080 / kReferenceTapPx * kReferenceSigmaPx / 1080.0f;
}

float BlurFeather( float sigmaFraction )
{
	if( !( sigmaFraction > 0.0f ) || !isfinite( sigmaFraction ))
		return 0.0f;
	return 1.8f * sigmaFraction * 2.0f;
}

bool BlurAlpha( const unsigned char *src, unsigned char *dst, unsigned char *tmp, int w, int h, float sigmaPx )
{
	if( w <= 0 || h <= 0 || !src || !dst || !tmp )
		return false;
	if( !( sigmaPx > 0.0f ) || !isfinite( sigmaPx ))
	{
		for( int i = 0; i < w * h; i++ )
			dst[i] = src[i];
		return true;
	}

	int radius = (int)ceilf( sigmaPx * 3.0f );
	if( radius > 64 )
		radius = 64;
	float kernel[129];
	float sum = 0.0f;
	for( int i = -radius; i <= radius; i++ )
	{
		kernel[i + radius] = expf( -( (float)( i * i )) / ( 2.0f * sigmaPx * sigmaPx ));
		sum += kernel[i + radius];
	}
	for( int i = 0; i <= 2 * radius; i++ )
		kernel[i] /= sum;

	for( int y = 0; y < h; y++ )		// horizontal
	{
		for( int x = 0; x < w; x++ )
		{
			float v = 0.0f;
			for( int k = -radius; k <= radius; k++ )
			{
				int xx = x + k;
				xx = xx < 0 ? 0 : ( xx >= w ? w - 1 : xx );
				v += kernel[k + radius] * (float)src[y * w + xx];
			}
			tmp[y * w + x] = (unsigned char)( v + 0.5f );
		}
	}
	for( int y = 0; y < h; y++ )		// vertical
	{
		for( int x = 0; x < w; x++ )
		{
			float v = 0.0f;
			for( int k = -radius; k <= radius; k++ )
			{
				int yy = y + k;
				yy = yy < 0 ? 0 : ( yy >= h ? h - 1 : yy );
				v += kernel[k + radius] * (float)tmp[yy * w + x];
			}
			dst[y * w + x] = (unsigned char)( v + 0.5f );
		}
	}
	return true;
}
}

namespace scope_math
{
unsigned char BlendBlurredAlpha( unsigned char sharp, unsigned char blurred, float t )
{
	const float tt = isfinite( t ) ? Clamp01( t ) : 0.0f;
	float v = (float)sharp + ( (float)blurred - (float)sharp ) * tt;
	const float floorValue = (float)( sharp < kMinOpacityByte ? sharp : kMinOpacityByte );
	if( v < floorValue )
		v = floorValue;
	return (unsigned char)( v + 0.5f );
}

float BlurredMaskAlpha( float x, float y, float sharpFeather, float blurFeather )
{
	const float s = MaskAlpha( x, y, sharpFeather );
	const float b = MaskAlpha( x, y, blurFeather );
	return b > s ? b : s;
}

int PickReticleSlot( const int *ids, const unsigned *lastUse, int n, int weaponId )
{
	if( !ids || !lastUse || n <= 0 )
		return -1;
	for( int i = 0; i < n; i++ )
		if( ids[i] == weaponId )
			return i;
	for( int i = 0; i < n; i++ )
		if( ids[i] == 0 )
			return i;
	int best = 0;
	for( int i = 1; i < n; i++ )
		if( lastUse[i] < lastUse[best] )
			best = i;
	return best;
}
}
