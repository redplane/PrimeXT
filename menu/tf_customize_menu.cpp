/*
tf_customize_menu.cpp - Tactical Force P15bg.1: the Customize screen (Multiplayer > Customize)

Replaces mainui's menus/PlayerSetup.cpp (the PrimeXT CMakeLists removes that file from the menu library, so mainui needs no edit).
Shown: player name and the Crosshair section: type (Cross, Cross with dot,
Circle with dot), colour and size, with a preview. A crosshair choice writes the client's archived cvars at once (tf_crosshair_style, _color,
_size, _thickness, _dot; game_shared/tf_crosshair_options), so it is kept across restarts and the HUD draws it the same in single-player
and multiplayer. Removed (their cvars keep their values, a fresh install the defaults): the player model viewer and model choice (the
server forces the team model), the top and bottom colour sliders, the voice options (enable, transmit and receive volume, codec notice),
Show 3D preview, the Game options and Adv. Options buttons, (P15bg.2) High quality models, and (P15bj.1) the spray image and its
colour button (sprays are not supported: the server ignores the spray impulse and custom logos).
Test build only: tf_dev_customize <type|color|size> <row> | state, drives the crosshair rows without a mouse (logged as TFCUSTOMIZE).

Based on mainui_cpp menus/PlayerSetup.cpp:
Copyright (C) 1997-2001 Id Software, Inc.

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

See the GNU General Public License for more details.
*/

#include "Framework.h"
#include "Field.h"
#include "Action.h"
#include "SpinControl.h"
#include "YesNoMessageBox.h"
#include "StringArrayModel.h"
#include "tf_crosshair_options.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <string>

#define ART_BANNER		"gfx/shell/head_customize"

namespace xo = tf_crosshair_options;

namespace
{
const char *const kCustom = "Custom";	// shown when the cvars were set by hand (no row matches)

// the rest shape of the HUD crosshair (client/crosshair_math.h: kBaseGap 4, kMinRadius 5, kDefaultSize 5; 480-line units), drawn in the preview
constexpr float kBaseGap = 4.0f;
constexpr float kMinRadius = 5.0f;
constexpr float kDefaultSize = 5.0f;
}

// the crosshair as the HUD draws it at rest, from the current cvars (so a console change shows too)
class CTFCrosshairPreview : public CMenuBaseItem
{
public:
	void Draw( void ) override;
};

void CTFCrosshairPreview::Draw( void )
{
	UI_FillRect( m_scPos, m_scSize, uiPromptBgColor );
	UI_DrawRectangle( m_scPos, m_scSize, uiInputFgColor );
	const int textY = m_scPos.y - (int)( m_scChSize * 1.5f );
	UI_DrawString( font, m_scPos.x, textY, m_scSize.w, m_scChSize, szName, uiColorHelp, m_scChSize, QM_LEFT, ETF_FORCECOL | ETF_NOSIZELIMIT );

	const int style = (int)EngFuncs::GetCvarFloat( xo::kStyleCvar );
	int r = 50, g = 250, b = 50;
	char extra = 0;
	if( sscanf( EngFuncs::GetCvarString( xo::kColorCvar ), "%d %d %d %c", &r, &g, &b, &extra ) != 3 )
		r = 50, g = 250, b = 50;
	float alpha = EngFuncs::GetCvarFloat( "tf_crosshair_alpha" );
	if( !( alpha >= 25.0f )) alpha = 130.0f;
	if( alpha > 255.0f ) alpha = 255.0f;
	const unsigned int col = PackRGBA( (unsigned)Q_max( 0, Q_min( 255, r )), (unsigned)Q_max( 0, Q_min( 255, g )), (unsigned)Q_max( 0, Q_min( 255, b )), (unsigned)alpha );

	auto clampf = []( float v, float lo, float hi, float def ) { return !( v == v ) ? def : ( v < lo ? lo : ( v > hi ? hi : v )); };
	const float s = ScreenHeight / 480.0f;	// the in-game pixel size of one 480-line unit
	const float size = clampf( EngFuncs::GetCvarFloat( xo::kSizeCvar ), 1.0f, 40.0f, 5.0f );
	const float th = Q_max( 1.0f, clampf( EngFuncs::GetCvarFloat( xo::kThicknessCvar ), 0.5f, 10.0f, 1.0f ) * s );
	const float dot = clampf( EngFuncs::GetCvarFloat( xo::kDotCvar ), 0.5f, 8.0f, 2.0f ) * s;
	const float userGap = clampf( EngFuncs::GetCvarFloat( "tf_crosshair_gap" ), -4.0f, 20.0f, 0.0f );
	const int cx = m_scPos.x + m_scSize.w / 2, cy = m_scPos.y + m_scSize.h / 2;
	const int t = (int)( th + 0.5f );

	if( style == 2 )
	{
		float factor = size / kDefaultSize;
		factor = factor < 0.2f ? 0.2f : ( factor > 8.0f ? 8.0f : factor );
		float radius = kMinRadius * s * factor;
		const float clear = dot * 0.5f + th + 2.0f;
		if( radius < clear ) radius = clear;
		const int steps = Q_max( 48, (int)( 2.0f * 3.14159265f * radius ));
		for( int i = 0; i < steps; i++ )
		{
			const float a = (float)i / steps * 2.0f * 3.14159265f;
			UI_FillRect( cx + (int)( cosf( a ) * radius ) - t / 2, cy + (int)( sinf( a ) * radius ) - t / 2, t, t, col );
		}
	}
	else
	{
		const int gap = (int)(( kBaseGap + ( userGap > 0.0f ? userGap : 0.0f )) * s + 0.5f );
		const int len = Q_max( 1, (int)( size * s + 0.5f ));
		UI_FillRect( cx - t / 2, cy - gap - len, t, len, col );
		UI_FillRect( cx - t / 2, cy + gap, t, len, col );
		UI_FillRect( cx - gap - len, cy - t / 2, len, t, col );
		UI_FillRect( cx + gap, cy - t / 2, len, t, col );
	}
	if( style == 1 || style == 2 )
	{
		const int n = Q_max( 1, (int)( dot + 0.5f ));
		UI_FillRect( cx - n / 2, cy - n / 2, n, n, col );
	}
}

class CTFCustomizeMenu : public CMenuFramework
{
private:
	void _Init() override;
	void Reload() override;
public:
	CTFCustomizeMenu() : CMenuFramework( "CMenuPlayerSetup" ), msgBox( true ) { }

	void SetConfig();
	void SaveAndPopMenu() override;

	// P15bg.1: the crosshair rows; the spin controls and tf_dev_customize call exactly these
	void OnCrosshairType();
	void OnCrosshairColor();
	void OnCrosshairSize();
	void ReadCrosshair();
	std::string CrosshairState();
	bool m_reading = false;	// ReadCrosshair (and the test driver) set the spin controls: their change event must not write the cvars

	CMenuField	name;

	CMenuAction crosshairTitle;
	CMenuSpinControl crosshairType, crosshairColor, crosshairSize;
	CTFCrosshairPreview crosshairPreview;

	CMenuYesNoMessageBox msgBox;
};

void CTFCustomizeMenu::SetConfig( void )
{
	name.WriteCvar();
}

void CTFCustomizeMenu::SaveAndPopMenu()
{
	if( !UI::Names::CheckIsNameValid( name.GetBuffer() ) )
	{
		msgBox.Show();
		return;
	}

	SetConfig();
	CMenuFramework::SaveAndPopMenu();
}

// P15bg.1: a crosshair row writes its cvars at once (the HUD reads them every frame; FCVAR_ARCHIVE keeps them in config.cfg)
void CTFCustomizeMenu::OnCrosshairType()
{
	if( m_reading )
		return;
	const xo::TypeRow &row = xo::TypeAt( (int)crosshairType.GetCurrentValue());
	EngFuncs::CvarSetValue( xo::kStyleCvar, (float)row.style );
	Con_DPrintf( "TFCUSTOMIZE crosshair type=\"%s\" %s=%d\n", row.label, xo::kStyleCvar, row.style );
}

void CTFCustomizeMenu::OnCrosshairColor()
{
	if( m_reading )
		return;
	const int i = (int)crosshairColor.GetCurrentValue();
	char buf[32];
	if( !xo::ColorString( i, buf, sizeof( buf )))
		return;
	EngFuncs::CvarSetString( xo::kColorCvar, buf );
	Con_DPrintf( "TFCUSTOMIZE crosshair color=\"%s\" %s=\"%s\"\n", xo::ColorAt( i ).label, xo::kColorCvar, buf );
}

void CTFCustomizeMenu::OnCrosshairSize()
{
	if( m_reading )
		return;
	const xo::SizeRow &row = xo::SizeAt( (int)crosshairSize.GetCurrentValue());
	EngFuncs::CvarSetValue( xo::kSizeCvar, row.size );
	EngFuncs::CvarSetValue( xo::kThicknessCvar, row.thickness );
	EngFuncs::CvarSetValue( xo::kDotCvar, row.dot );
	Con_DPrintf( "TFCUSTOMIZE crosshair size=\"%s\" %s=%g %s=%g %s=%g\n", row.label, xo::kSizeCvar, row.size, xo::kThicknessCvar, row.thickness, xo::kDotCvar, row.dot );
}

// the rows the current cvars show; a hand-set value shows "Custom" (the first row is then one press away)
void CTFCustomizeMenu::ReadCrosshair()
{
	const int t = xo::TypeIndexForStyle( EngFuncs::GetCvarFloat( xo::kStyleCvar ));
	const int c = xo::ColorIndexFor( EngFuncs::GetCvarString( xo::kColorCvar ));
	const int z = xo::SizeIndexFor( EngFuncs::GetCvarFloat( xo::kSizeCvar ), EngFuncs::GetCvarFloat( xo::kThicknessCvar ), EngFuncs::GetCvarFloat( xo::kDotCvar ));
	CMenuSpinControl *spins[3] = { &crosshairType, &crosshairColor, &crosshairSize };
	const int rows[3] = { t, c, z };
	m_reading = true;	// showing the cvars never writes them (a hand-set value stays, shown as "Custom")
	for( int i = 0; i < 3; i++ )
	{
		spins[i]->SetCurrentValue( (float)( rows[i] < 0 ? 0 : rows[i] ));
		if( rows[i] < 0 )
			spins[i]->ForceDisplayString( kCustom );
	}
	m_reading = false;
}

std::string CTFCustomizeMenu::CrosshairState()
{
	const int t = xo::TypeIndexForStyle( EngFuncs::GetCvarFloat( xo::kStyleCvar ));
	const int c = xo::ColorIndexFor( EngFuncs::GetCvarString( xo::kColorCvar ));
	const int z = xo::SizeIndexFor( EngFuncs::GetCvarFloat( xo::kSizeCvar ), EngFuncs::GetCvarFloat( xo::kThicknessCvar ), EngFuncs::GetCvarFloat( xo::kDotCvar ));
	char buf[512];
	snprintf( buf, sizeof( buf ), "type=\"%s\" color=\"%s\" size=\"%s\" %s=%g %s=\"%s\" %s=%g %s=%g %s=%g",
		t < 0 ? kCustom : xo::TypeAt( t ).label, c < 0 ? kCustom : xo::ColorAt( c ).label, z < 0 ? kCustom : xo::SizeAt( z ).label,
		xo::kStyleCvar, EngFuncs::GetCvarFloat( xo::kStyleCvar ), xo::kColorCvar, EngFuncs::GetCvarString( xo::kColorCvar ),
		xo::kSizeCvar, EngFuncs::GetCvarFloat( xo::kSizeCvar ), xo::kThicknessCvar, EngFuncs::GetCvarFloat( xo::kThicknessCvar ), xo::kDotCvar, EngFuncs::GetCvarFloat( xo::kDotCvar ));
	return buf;
}

void CTFCustomizeMenu::_Init( void )
{
	banner.SetPicture( ART_BANNER );

	name.szName = L( "GameUI_PlayerName" );
	name.iMaxLength = 32;
	name.LinkCvar( "name" );
	name.SetRect( 360, 270, 300, 36 );	// P15bj.1: the column: name, then the Crosshair section

	msgBox.SetMessage( L( "Please, choose another player name" ) );
	msgBox.Link( this );

	AddItem( banner );

	AddButton( L( "Done" ), nullptr, PC_DONE, VoidCb( &CTFCustomizeMenu::SaveAndPopMenu ) );

	// P15bg.1: the Crosshair section. P15bj.1: one column under the name (the spray image is gone), the preview beside the rows
	static const char *typeItems[8], *colorItems[16], *sizeItems[8];
	for( int i = 0; i < xo::TypeCount() && i < 8; i++ ) typeItems[i] = xo::TypeAt( i ).label;
	for( int i = 0; i < xo::ColorCount() && i < 16; i++ ) colorItems[i] = xo::ColorAt( i ).label;
	for( int i = 0; i < xo::SizeCount() && i < 8; i++ ) sizeItems[i] = xo::SizeAt( i ).label;
	static CStringArrayModel typeModel( typeItems, Q_min( xo::TypeCount(), 8 ));
	static CStringArrayModel colorModel( colorItems, Q_min( xo::ColorCount(), 16 ));
	static CStringArrayModel sizeModel( sizeItems, Q_min( xo::SizeCount(), 8 ));

	crosshairTitle.szName = "Crosshair";
	crosshairTitle.iFlags |= QMF_INACTIVE;
	crosshairTitle.eTextAlignment = QM_LEFT;
	crosshairTitle.SetCharSize( QM_BIGFONT );
	crosshairTitle.SetRect( 360, 336, 300, 40 );

	crosshairType.szName = "Type";
	crosshairType.Setup( &typeModel );
	crosshairType.onChanged = VoidCb( &CTFCustomizeMenu::OnCrosshairType );
	crosshairType.SetRect( 360, 420, 300, 32 );

	crosshairColor.szName = "Color";
	crosshairColor.Setup( &colorModel );
	crosshairColor.onChanged = VoidCb( &CTFCustomizeMenu::OnCrosshairColor );
	crosshairColor.SetRect( 360, 490, 300, 32 );

	crosshairSize.szName = "Size";
	crosshairSize.Setup( &sizeModel );
	crosshairSize.onChanged = VoidCb( &CTFCustomizeMenu::OnCrosshairSize );
	crosshairSize.SetRect( 360, 560, 300, 32 );

	crosshairPreview.szName = "Preview";
	crosshairPreview.iFlags |= QMF_INACTIVE;
	crosshairPreview.SetRect( 700, 420, 260, 172 );

	AddItem( name );
	AddItem( crosshairTitle );
	AddItem( crosshairType );
	AddItem( crosshairColor );
	AddItem( crosshairSize );
	AddItem( crosshairPreview );
}

void CTFCustomizeMenu::Reload()
{
	ReadCrosshair();
}

ADD_MENU( menu_playersetup, CTFCustomizeMenu, UI_PlayerSetup_Menu );

#ifdef TF_DEV_TESTS
// Test build only: tf_dev_customize <type|color|size> <row> sets a crosshair row through the handler the spin control calls;
// tf_dev_customize open opens the screen; tf_dev_customize state logs what the cvars show. Logged as "TFCUSTOMIZE <action> ok|refused ...".
static void TFDevCustomize_f( void )
{
	const char *a = EngFuncs::CmdArgc() > 1 ? EngFuncs::CmdArgv( 1 ) : "";
	const int row = EngFuncs::CmdArgc() > 2 ? atoi( EngFuncs::CmdArgv( 2 )) : -1;
	if( !strcmp( a, "open" ))
	{
		UI_PlayerSetup_Menu();
		Con_Printf( "TFCUSTOMIZE open ok\n" );
		return;
	}
	CTFCustomizeMenu *m = menu_playersetup;
	if( !strcmp( a, "state" ))
	{
		Con_Printf( "TFCUSTOMIZE state %s\n", m ? m->CrosshairState().c_str() : "no-menu" );
		return;
	}
	struct { const char *name; int count; CMenuSpinControl CTFCustomizeMenu::*spin; void ( CTFCustomizeMenu::*apply )(); } rows[3] = {
		{ "type", xo::TypeCount(), &CTFCustomizeMenu::crosshairType, &CTFCustomizeMenu::OnCrosshairType },
		{ "color", xo::ColorCount(), &CTFCustomizeMenu::crosshairColor, &CTFCustomizeMenu::OnCrosshairColor },
		{ "size", xo::SizeCount(), &CTFCustomizeMenu::crosshairSize, &CTFCustomizeMenu::OnCrosshairSize },
	};
	for( auto &r : rows )
	{
		if( strcmp( a, r.name ))
			continue;
		if( !m || row < 0 || row >= r.count )
		{
			Con_Printf( "TFCUSTOMIZE %s refused row=%d (0..%d)%s\n", a, row, r.count - 1, m ? "" : " no-menu" );
			return;
		}
		m->m_reading = true;	// the spin shows the row, then the handler runs once (as one key press does)
		( m->*r.spin ).SetCurrentValue( (float)row );
		m->m_reading = false;
		( m->*r.apply )();
		Con_Printf( "TFCUSTOMIZE %s ok %s\n", a, m->CrosshairState().c_str());
		return;
	}
	Con_Printf( "TFCUSTOMIZE refused usage: tf_dev_customize <open|state|type|color|size> [row]\n" );
}
ADD_COMMAND( tf_dev_customize, TFDevCustomize_f );
#endif
