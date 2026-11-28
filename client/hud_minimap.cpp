/*
hud_minimap.cpp - circular HUD minimap (Tactical Force P9)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

#include "hud.h"
#include "utils.h"
#include "triangleapi.h"
#include "gl_minimap.h"

int CHudMinimap::Init( void )
{
	m_iFlags |= HUD_ACTIVE;
	gHUD.AddHudElem( this );
	return 1;
}

int CHudMinimap::VidInit( void )
{
	return 1;
}

int CHudMinimap::Draw( float flTime )
{
	if( !tf_minimap || tf_minimap->value == 0.0f || gHUD.m_iIntermission )
		return 1;

	if( !g_Minimap.HasWorld() || !g_Minimap.HasFullPass( ))
		return 1;

	// M1 spike: a plain square draw of the full pass, to prove TriAPI samples the baked texture
	const MinimapFrame &f = g_Minimap.GetFrame();
	const float size = 256.0f;
	const float w = f.width >= f.height ? size : size * f.width / f.height;
	const float h = f.height >= f.width ? size : size * f.height / f.width;
	const float x = 16.0f, y = 16.0f;

	GL_Bind( 0, g_Minimap.GetFull().GetColor( ));
	gEngfuncs.pTriAPI->RenderMode( kRenderTransTexture );
	gEngfuncs.pTriAPI->CullFace( TRI_NONE );
	gEngfuncs.pTriAPI->Color4f( 1.0f, 1.0f, 1.0f, 1.0f );
	gEngfuncs.pTriAPI->Begin( TRI_QUADS );
		gEngfuncs.pTriAPI->TexCoord2f( 0.0f, 1.0f );
		gEngfuncs.pTriAPI->Vertex3f( x, y, 0 );
		gEngfuncs.pTriAPI->TexCoord2f( 0.0f, 0.0f );
		gEngfuncs.pTriAPI->Vertex3f( x, y + h, 0 );
		gEngfuncs.pTriAPI->TexCoord2f( 1.0f, 0.0f );
		gEngfuncs.pTriAPI->Vertex3f( x + w, y + h, 0 );
		gEngfuncs.pTriAPI->TexCoord2f( 1.0f, 1.0f );
		gEngfuncs.pTriAPI->Vertex3f( x + w, y, 0 );
	gEngfuncs.pTriAPI->End();
	gEngfuncs.pTriAPI->CullFace( TRI_FRONT );
	return 1;
}

void CHudMinimap::Reset( void )
{
}
