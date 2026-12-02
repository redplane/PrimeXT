/*
hud_progress_bar.cpp - Tactical Force P15e: the arming / defusing progress bar, the bomb state and the bomb sounds
TFBarTime (short seconds, 0 = hide): a thin bar at the bottom centre filling over that time. TFBomb (state, tenths since the plant, timer): kept for the
notification of P15g (no position in it). TFBombSnd: a bomb sound at a point (the server sends it only to the clients allowed to know the bomb's position,
design 3.9), played here with the event API.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "hud.h"
#include "utils.h"
#include "parsemsg.h"
#include "event_api.h"
#include <math.h>
#include <string.h>

DECLARE_MESSAGE( m_ProgressBar, TFBarTime )
DECLARE_MESSAGE( m_ProgressBar, TFBomb )
DECLARE_MESSAGE( m_ProgressBar, TFBombSnd )

// the table of the server's tf_bomb::Snd ids
static const char *const kBombSounds[] =
{
	"weapons/c4/beep1_c4.wav", "weapons/c4/beep2_c4.wav", "weapons/c4/beep3_c4.wav", "weapons/c4/beep4_c4.wav", "weapons/c4/beep5_c4.wav",
	"weapons/c4/plant_c4.wav", "weapons/c4/disarm_c4.wav", "weapons/c4/disarmed_c4.wav"
};

int CHudProgressBar::Init( void )
{
	HOOK_MESSAGE( TFBarTime );
	HOOK_MESSAGE( TFBomb );
	HOOK_MESSAGE( TFBombSnd );
	m_flStart = m_flEnd = 0.0;
	m_iFlags |= HUD_ACTIVE;
	gHUD.AddHudElem( this );
	return 1;
}

int CHudProgressBar::VidInit( void )
{
	m_flStart = m_flEnd = 0.0;
	gHUD.m_tfBombState = 0;
	return 1;
}

int CHudProgressBar::MsgFunc_TFBarTime( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pszName, pbuf, iSize );
	const int seconds = READ_SHORT();
	END_READ();

	const double now = gEngfuncs.GetClientTime();
	if( seconds <= 0 )
		m_flStart = m_flEnd = 0.0;
	else
	{
		m_flStart = now;
		m_flEnd = now + seconds;
	}
	gEngfuncs.Con_DPrintf( "TFBAR client seconds=%d\n", seconds );
	return 1;
}

int CHudProgressBar::MsgFunc_TFBomb( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pszName, pbuf, iSize );
	gHUD.m_tfBombState = READ_BYTE();
	gHUD.m_tfBombElapsed = READ_SHORT() * 0.1f;
	gHUD.m_tfBombTimer = READ_BYTE();
	END_READ();
	gHUD.m_tfBombStamp = gEngfuncs.GetClientTime();
	gEngfuncs.Con_DPrintf( "TFBOMB client state=%d elapsed=%.1f timer=%d\n", gHUD.m_tfBombState, gHUD.m_tfBombElapsed, gHUD.m_tfBombTimer );
	return 1;
}

int CHudProgressBar::MsgFunc_TFBombSnd( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pszName, pbuf, iSize );
	const int id = READ_BYTE();
	Vector origin;
	origin.x = (float)READ_LONG();
	origin.y = (float)READ_LONG();
	origin.z = (float)READ_LONG();
	const float volume = READ_BYTE() / 255.0f;
	const float attenuation = READ_BYTE() / 64.0f;
	END_READ();

	if( id < 0 || id >= (int)( sizeof( kBombSounds ) / sizeof( kBombSounds[0] )))
		return 1;
	gEngfuncs.Con_DPrintf( "TFBOMBSND client snd=%d at=(%.0f %.0f %.0f) vol=%.2f attn=%.2f\n", id, origin.x, origin.y, origin.z, volume, attenuation );
	gEngfuncs.pEventAPI->EV_PlaySound( 0, origin, id < 5 ? CHAN_VOICE : CHAN_ITEM, kBombSounds[id], volume, attenuation, 0, PITCH_NORM );
	return 1;
}

int CHudProgressBar::Draw( float flTime )
{
	if( m_flEnd <= 0.0 )
		return 1;
	const double now = gEngfuncs.GetClientTime();
	if( now >= m_flEnd + 0.15 )
	{
		m_flStart = m_flEnd = 0.0;
		return 1;
	}
	float frac = (float)(( now - m_flStart ) / ( m_flEnd - m_flStart ));
	frac = frac < 0.0f ? 0.0f : ( frac > 1.0f ? 1.0f : frac );

	const float scale = ScreenHeight / 900.0f;
	const int w = (int)( 420.0f * scale ), h = (int)( 16.0f * scale ) < 8 ? 8 : (int)( 16.0f * scale ), border = scale >= 1.0f ? 2 : 1;
	const int x = ( ScreenWidth - w ) / 2, y = ScreenHeight - (int)( 150.0f * scale );
	FillRGBA( x - border, y - border, w + 2 * border, h + 2 * border, 0, 0, 0, 170 );	// the frame
	FillRGBA( x, y, w, h, 40, 40, 40, 200 );						// the empty bar
	FillRGBA( x, y, (int)( w * frac ), h, 255, 170, 0, 255 );				// the progress
	return 1;
}
