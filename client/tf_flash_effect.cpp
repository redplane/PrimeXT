/*
tf_flash_effect.cpp - Tactical Force P15ag: the client side of the flashbang (see tf_flash_effect.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "hud.h"
#include "utils.h"
#include "parsemsg.h"
#include "event_api.h"
#include "tf_flash_effect.h"
#include "weapons/tf_flashbang.h"
#include "weapons/flashbang.h"
#include <math.h>

namespace
{
constexpr int kSndChangeVol = 1 << 6, kSndStop = 1 << 5;	// the standard GoldSrc sound flags
constexpr double kRingStep = 0.1;				// s between the ring volume steps

struct Running
{
	bool active = false;
	float strength = 0.0f;		// 0..1
	float effectTime = 0.0f;	// s (the server's effect time property)
	double start = 0.0;
};
Running g_screen, g_ring;
bool g_needCapture = false, g_captured = false;
double g_ringNext = 0.0;
float g_ringLastVol = 0.0f;

bool Wins( const Running &r, double now, float strength, float effectTime )
{
	if( !r.active )
		return true;
	return tf_flashbang::NewFlashWins( { r.strength, (float)r.start, r.effectTime }, (float)now, strength, effectTime );
}

void RingSound( float volume, int flags )
{
	cl_entity_t *pl = gEngfuncs.GetLocalPlayer();
	if( !pl )
		return;
	gEngfuncs.pEventAPI->EV_PlaySound( pl->index, pl->origin, CHAN_STREAM, FLASHBANG_RING_SOUND, volume, ATTN_NONE, flags, PITCH_NORM );
}
}

int TF_MsgFlash( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pszName, pbuf, iSize );
	const float img = tf_flashbang::UnpackStrength( (unsigned char)READ_BYTE());
	const float tin = tf_flashbang::UnpackStrength( (unsigned char)READ_BYTE());
	const float T = READ_SHORT() * 0.01f;
	const float bx = READ_COORD(), by = READ_COORD(), bz = READ_COORD();
	END_READ();
	const double now = gEngfuncs.GetClientTime();
	bool captured = false;

	if( img >= tf_flashbang::kMinStrength && T > 0.0f && Wins( g_screen, now, img, T ))
	{
		g_screen.active = true;
		g_screen.strength = img;
		g_screen.effectTime = T;
		g_screen.start = now;
		g_needCapture = true;	// the frame as it is now, before the white: drawn after the next scene (render/gl_flash.cpp)
		g_captured = false;
		captured = true;
	}
	if( tin >= tf_flashbang::kMinStrength && T > 0.0f && Wins( g_ring, now, tin, T ))
	{
		g_ring.active = true;
		g_ring.strength = tin;
		g_ring.effectTime = T;
		g_ring.start = now;
		g_ringNext = now + kRingStep;
		g_ringLastVol = tin;
		RingSound( tin, 0 );
	}
	gEngfuncs.Con_DPrintf( "TFFLASH show img=%.3f tin=%.3f dur=%.2f captured=%d blast=(%.0f %.0f %.0f)\n", img, tin, tf_flashbang::EffectDuration( img, T ), captured ? 1 : 0, bx, by, bz );
	return 1;
}

void TF_FlashEffect_Frame( double time )
{
	if( !g_ring.active )
		return;
	const double t = time - g_ring.start;
	const float dur = tf_flashbang::EffectDuration( g_ring.strength, g_ring.effectTime );
	if( t >= dur )
	{
		RingSound( 0.0f, kSndStop );
		g_ring.active = false;
		return;
	}
	if( time >= g_ringNext )
	{
		g_ringNext = time + kRingStep;
		const float v = tf_flashbang::RingVolumeAt( (float)t, g_ring.strength, g_ring.effectTime );
		if( fabsf( v - g_ringLastVol ) > 0.005f )
		{
			g_ringLastVol = v;
			RingSound( v, kSndChangeVol );
		}
	}
}

void TF_FlashEffect_Reset( void )
{
	if( g_ring.active )
		RingSound( 0.0f, kSndStop );
	g_screen = Running();
	g_ring = Running();
	g_needCapture = g_captured = false;
	TF_FlashFrame_Release();
}

TFFlashDraw TF_FlashEffect_Query( double time )
{
	TFFlashDraw d = { 0.0f, 0.0f, false, g_captured };
	if( !g_screen.active )
		return d;
	const tf_flashbang::Overlay o = tf_flashbang::OverlayAt( (float)( time - g_screen.start ), g_screen.strength, g_screen.effectTime );
	if( o.white <= 0.0f && o.frame <= 0.0f )
	{
		g_screen.active = false;
		g_needCapture = g_captured = false;
		d.captured = false;
		return d;
	}
	d.white = o.white;
	d.frame = o.frame;
	d.needCapture = g_needCapture;
	return d;
}

void TF_FlashEffect_Captured( void )
{
	g_needCapture = false;
	g_captured = true;
}
