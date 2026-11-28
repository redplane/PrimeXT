/*
hud_style_draw.cpp - draws the grey rounded backing box behind a HUD read-out (Tactical Force P12a)
Normal alpha blending (pfnFillRGBABlend): the additive FillRGBA cannot darken a bright background.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "hud.h"
#include "utils.h"
#include "hud_style.h"

void HUD_DrawBackingBox( const hud_style::Rect &content, const char *name )
{
	using namespace hud_style;
	const Rect box = BoxAround( content, ScreenWidth, ScreenHeight );
	if( box.w <= 0 || box.h <= 0 ) return;
	const int radius = CornerRadius( box, ScreenHeight );

	static Rect s_last[2] = { { -1, 0, 0, 0 }, { -1, 0, 0, 0 } };
	Rect &last = s_last[name[0] == 'a' ? 1 : 0];
	if( last.x != box.x || last.y != box.y || last.w != box.w || last.h != box.h )
	{
		last = box;
		gEngfuncs.Con_DPrintf( "TFHUD box %s x=%d y=%d w=%d h=%d radius=%d screen=%dx%d\n", name, box.x, box.y, box.w, box.h, radius, ScreenWidth, ScreenHeight );
	}

	for( int r = 0; r < box.h; r++ )
	{
		const int grey = RowGrey( r, box.h );
		const RowSpan span = Row( r, box.h, radius, kBoxAlpha );
		const int e = span.edgeAlpha ? 1 : 0;
		const int x = box.x + span.inset + e;
		const int w = box.w - 2 * ( span.inset + e );
		if( w > 0 )
			gEngfuncs.pfnFillRGBABlend( x, box.y + r, w, 1, grey, grey, grey, kBoxAlpha );
		if( e )
		{
			gEngfuncs.pfnFillRGBABlend( box.x + span.inset, box.y + r, 1, 1, grey, grey, grey, span.edgeAlpha );
			gEngfuncs.pfnFillRGBABlend( box.x + box.w - 1 - span.inset, box.y + r, 1, 1, grey, grey, grey, span.edgeAlpha );
		}
	}
}
