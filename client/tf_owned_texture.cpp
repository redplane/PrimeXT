/*
tf_owned_texture.cpp - Tactical Force P15ca.19: see tf_owned_texture.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "hud.h"
#include "enginecallback.h"
#include "tf_owned_texture.h"
#include <string.h>

namespace tf_tex
{
static int g_stale = 0;

const char *SlotName( const TextureHandle &h )
{
	if( !h.Initialized( ))
		return "";
	const char *n = GET_TEXTURE_NAME( (unsigned int)h.ToInt( ));
	return n ? n : "";
}

bool Valid( TextureHandle &h, const char *name, const char *elem )
{
	if( !h.Initialized( ))
		return false;
	const char *has = SlotName( h );
	if( !strcmp( has, name ))
		return true;
	if( has[0] )	// a slot freed by the engine (a map change) is not an error: only a slot that another texture now owns is reported
	{
		g_stale++;
		gEngfuncs.Con_Printf( "TFTEX stale owner=%s slot=%d has=%s\n", elem, (int)h.ToInt( ), has );
	}
	h = TextureHandle::Null();
	return false;
}

void Release( TextureHandle &h, const char *name, const char *elem )
{
	if( Valid( h, name, elem ))
		FREE_TEXTURE( h );
	h = TextureHandle::Null();
}

int StaleCount( void )
{
	return g_stale;
}
}
