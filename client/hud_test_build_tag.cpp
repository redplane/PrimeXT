/*
hud_test_build_tag.cpp - Tactical Force P14e: the "TEST BUILD" tag in the top-right corner of the HUD (test build only)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "hud.h"
#include "utils.h"

#ifdef TF_DEV_TESTS

int CHudTestBuildTag::Init( void )
{
	m_iFlags |= HUD_ACTIVE;
	gHUD.AddHudElem( this );
	return 1;
}

int CHudTestBuildTag::VidInit( void )
{
	return 1;
}

int CHudTestBuildTag::Draw( float flTime )
{
	// small, the default HUD colour at half brightness (about 50 % alpha)
	gHUD.DrawHudStringReverse( ScreenWidth - 8, 6, 0, "TEST BUILD", 128, 110, 30 );
	return 1;
}

#endif	// TF_DEV_TESTS
