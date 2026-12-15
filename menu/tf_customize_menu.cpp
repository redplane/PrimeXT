/*
tf_customize_menu.cpp - Tactical Force P15bg.1: the Customize screen (Multiplayer > Customize)

Replaces mainui's menus/PlayerSetup.cpp (the PrimeXT CMakeLists removes that file from the menu library, so mainui needs no edit).
Shown: player name, spray image (with its colour button), high quality models, and the Crosshair section: type (Cross, Cross with dot,
Circle), colour and size, with a preview. A crosshair choice writes the client's archived cvars at once (tf_crosshair_style, _color,
_size, _thickness, _dot; game_shared/tf_crosshair_options), so it is kept across restarts and the HUD draws it the same in single-player
and multiplayer. Removed (their cvars keep their values, a fresh install the defaults): the player model viewer and model choice (the
server forces the team model), the top and bottom colour sliders, the voice options (enable, transmit and receive volume, codec notice),
Show 3D preview, and the Game options and Adv. Options buttons.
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
#include "Bitmap.h"
#include "PicButton.h"
#include "CheckBox.h"
#include "Field.h"
#include "Action.h"
#include "SpinControl.h"
#include "YesNoMessageBox.h"
#include "StringVectorModel.h"
#include "StringArrayModel.h"
#include "ColorPickerDialog.h"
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
	void UpdateLogo();
	void ApplyColorToLogoPreview();
	void WriteNewLogo();
	void ShowColorPicker();
	void OnColorPickerOk();
	void SaveAndPopMenu() override;

	// P15bg.1: the crosshair rows; the spin controls and tf_dev_customize call exactly these
	void OnCrosshairType();
	void OnCrosshairColor();
	void OnCrosshairSize();
	void ReadCrosshair();
	std::string CrosshairState();
	bool m_reading = false;	// ReadCrosshair (and the test driver) set the spin controls: their change event must not write the cvars

	class CLogosListModel : public CStringVectorModel
	{
	public:
		void Update() override;

		int GetFullPath( char *buf, size_t size, int pos )
		{
			const char *file, *ext;

			file = Element( pos ).String();
			ext = IsPng( pos ) ? "png" : "bmp";

			return snprintf( buf, size, "logos/%s.%s", file, ext );
		}

		bool IsPng( int pos )
		{
			return m_isPngs[pos];
		}

	private:
		CUtlVector<bool> m_isPngs;
	} logosModel;

	CMenuCheckBox hiModels;
	CMenuField	name;

	class CMenuLogoPreview : public CMenuBaseItem
	{
	public:
		virtual void Draw();
		HIMAGE hImage;
		const byte ( *stripes )[3];
		int stripeCount;
		bool colorable;
		const bool *horizontal;
	} logoImage;

	CMenuSpinControl	logo;
	CMenuPicButton		btnChooseColor;
	CMenuColorPickerDialog	colorPickerDlg;
	byte			m_stripes[MAX_LOGO_STRIPES][3];
	int			m_stripeCount;
	bool			m_horizontal;
	bool			m_logoColorable;

	void ParseLogoColorCvar();
	void WriteLogoColorCvar();

	CMenuAction crosshairTitle;
	CMenuSpinControl crosshairType, crosshairColor, crosshairSize;
	CTFCrosshairPreview crosshairPreview;

	CMenuYesNoMessageBox msgBox;

	bool hideLogos;
};

void CTFCustomizeMenu::CMenuLogoPreview::Draw()
{
	if( !hImage )
	{
		// draw the background
		UI_FillRect( m_scPos, m_scSize, uiPromptBgColor );

		UI_DrawString( font, m_scPos, m_scSize, L( "No logo" ), colorBase, m_scChSize, QM_CENTER, ETF_SHADOW );
	}
	else if( !colorable || stripeCount <= 1 )
	{
		byte r = colorable ? stripes[0][0] : 255;
		byte g = colorable ? stripes[0][1] : 255;
		byte b = colorable ? stripes[0][2] : 255;
		EngFuncs::PIC_Set( hImage, r, g, b );
		EngFuncs::PIC_DrawTrans( m_scPos, m_scSize );
	}
	else
	{
		const Size img_sz = EngFuncs::PIC_Size( hImage );
		const bool hz = horizontal && *horizontal;

		const double tex_per_stripe = ( hz ? img_sz.w  : img_sz.h  ) / (double)stripeCount;
		const double scr_per_stripe = ( hz ? m_scSize.w : m_scSize.h ) / (double)stripeCount;

		for( int i = 0; i < stripeCount; i++ )
		{
			int scr_start = (int)( i * scr_per_stripe + 0.5 );
			int scr_next  = (int)(( i + 1 ) * scr_per_stripe + 0.5 );
			int tex_start = (int)( i * tex_per_stripe + 0.5 );
			int tex_next  = (int)(( i + 1 ) * tex_per_stripe + 0.5 );

			wrect_t rc = {};
			if( hz )
			{
				rc.left   = tex_start;
				rc.right  = tex_next;
				rc.bottom = img_sz.h;
			}
			else
			{
				rc.right  = img_sz.w;
				rc.top    = tex_start;
				rc.bottom = tex_next;
			}

			Point ui_pt = hz ? Point( m_scPos.x + scr_start, m_scPos.y ) : Point( m_scPos.x, m_scPos.y + scr_start );
			Size  ui_sz = hz ? Size( scr_next - scr_start, m_scSize.h ) : Size( m_scSize.w, scr_next - scr_start );

			EngFuncs::PIC_Set( hImage, stripes[i][0], stripes[i][1], stripes[i][2] );
			EngFuncs::PIC_DrawTrans( ui_pt, ui_sz, &rc );
		}
	}

	int textHeight = m_scPos.y - (m_scChSize * 1.5f);
	uint textflags = ( iFlags & QMF_DROPSHADOW ) ? ETF_SHADOW : 0;
	UI_DrawString( font, m_scPos.x, textHeight, m_scSize.w, m_scChSize, szName, uiColorHelp, m_scChSize, QM_LEFT, textflags | ETF_FORCECOL | ETF_NOSIZELIMIT );

	// draw the rectangle
	if( eFocusAnimation == QM_HIGHLIGHTIFFOCUS && IsCurrentSelected() )
		UI_DrawRectangle( m_scPos, m_scSize, uiInputTextColor );
	else
		UI_DrawRectangle( m_scPos, m_scSize, uiInputFgColor );
}

void CTFCustomizeMenu::CLogosListModel::Update( )
{
	char	**filenames;
	int numFiles, i;

	m_isPngs.RemoveAll();
	RemoveAll();

	// Get file list
	filenames = EngFuncs::GetFilesList( "logos/*.*", &numFiles, false );

	// build the model list
	for( i = 0; i < numFiles; i++ )
	{
		CUtlString logoFileName = filenames[i];
		char temp[256];
		bool png = logoFileName.BEndsWithCaseless( ".png" );

		if( png || logoFileName.BEndsWithCaseless( ".bmp" ))
		{
			COM_FileBase( logoFileName.String(), temp, sizeof( temp ));

			if( !stricmp( temp, "remapped" ))
				continue;

			AddToTail( temp );
			m_isPngs.AddToTail( png );
		}
	}
}

void CTFCustomizeMenu::SetConfig( void )
{
	name.WriteCvar();
	hiModels.WriteCvar();
	WriteNewLogo();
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

void CTFCustomizeMenu::UpdateLogo()
{
	const int pos = logo.GetCurrentValue();
	bool colorable = false;

	if( pos < 0 )
	{
		logoImage.hImage = 0;
	}
	else
	{
		char filename[1024];
		const int temp = logosModel.GetFullPath( filename, sizeof( filename ), pos );
		if(( temp < 0 ) || ( temp > (int)sizeof( filename )))
		{
			logoImage.hImage = 0;
		}
		else
		{
			logoImage.hImage = EngFuncs::PIC_Load( filename, 0 );

			if( !logosModel.IsPng( pos ))
			{
				CBMP *bmpFile = CBMP::LoadFile( filename );
				if( bmpFile && bmpFile->GetBitmapHdr()->bitsPerPixel == 8 )
					colorable = true;
				delete bmpFile;
			}
		}
	}

	m_logoColorable    = colorable;
	logoImage.colorable    = m_logoColorable;
	logoImage.stripes      = m_stripes;
	logoImage.stripeCount  = m_stripeCount;
	logoImage.horizontal   = &m_horizontal;

	btnChooseColor.SetGrayed( !m_logoColorable );
}

void CTFCustomizeMenu::ShowColorPicker()
{
	if( !m_logoColorable )
		return;

	colorPickerDlg.Show( m_stripes, m_stripeCount, m_horizontal, logoImage.hImage );
}

void CTFCustomizeMenu::OnColorPickerOk()
{
	colorPickerDlg.GetStripes( m_stripes, m_stripeCount, m_horizontal );
	EngFuncs::CvarSetValue( "ui_logohorizontal", m_horizontal ? 1.f : 0.f );
	ApplyColorToLogoPreview();
}

void CTFCustomizeMenu::ApplyColorToLogoPreview()
{
	logoImage.colorable = m_logoColorable;
	logoImage.stripes = m_stripes;
	logoImage.stripeCount = m_stripeCount;
	logoImage.horizontal = &m_horizontal;
}

void CTFCustomizeMenu::ParseLogoColorCvar()
{
	m_stripeCount = 1;
	m_stripes[0][0] = m_stripes[0][1] = m_stripes[0][2] = 255;

	const char *logoColor = EngFuncs::GetCvarString( "cl_logocolor" );
	if( !logoColor || !*logoColor )
		return;

	int parsed = 0;
	const char *p = logoColor;
	while( parsed < MAX_LOGO_STRIPES )
	{
		int r, g, b, n = 0;
		while( *p == ' ' || *p == '\t' || *p == ',' )
			p++;
		if( !*p )
			break;
		if( sscanf( p, "%d %d %d%n", &r, &g, &b, &n ) != 3 || n <= 0 )
			break;
		m_stripes[parsed][0] = (byte)Q_max( 0, Q_min( 255, r ));
		m_stripes[parsed][1] = (byte)Q_max( 0, Q_min( 255, g ));
		m_stripes[parsed][2] = (byte)Q_max( 0, Q_min( 255, b ));
		parsed++;
		p += n;
	}

	if( parsed > 0 )
		m_stripeCount = parsed;
}

void CTFCustomizeMenu::WriteLogoColorCvar()
{
	CUtlString s;
	for( int i = 0; i < m_stripeCount; i++ )
	{
		if( i > 0 )
			s += " ";
		CUtlString triple;
		triple.Format( "%d %d %d", m_stripes[i][0], m_stripes[i][1], m_stripes[i][2] );
		s += triple;
	}
	EngFuncs::CvarSetString( "cl_logocolor", s.String() );
}

void CTFCustomizeMenu::WriteNewLogo( void )
{
	char filename[1024];
	int pos = logo.GetCurrentValue();

	if( pos < 0 || hideLogos )
		return;

	EngFuncs::DeleteFile( "logos/remapped.png" );
	EngFuncs::DeleteFile( "logos/remapped.bmp" );

	logosModel.GetFullPath( filename, sizeof( filename ), pos );

	if( logosModel.IsPng( pos ))
	{
		int len;
		void *afile = EngFuncs::COM_LoadFile( filename, &len );

		// just copy file, nothing special
		EngFuncs::COM_SaveFile( "logos/remapped.png", afile, len );

		EngFuncs::COM_FreeFile( afile );

		EngFuncs::CvarSetString( "cl_logoext", "png" );
	}
	else
	{
		CBMP *bmpFile = CBMP::LoadFile( filename );

		// not valid logo BMP file
		if( !bmpFile )
			return;

		// remap logo if needed
		if( m_logoColorable )
			bmpFile->RemapLogo( m_stripeCount, &m_stripes[0][0], m_horizontal );

		bmpFile->Save( "logos/remapped.bmp" );
		EngFuncs::CvarSetString( "cl_logoext", "bmp" );

		delete bmpFile;
	}

	if( m_logoColorable )
		WriteLogoColorCvar();

	logo.WriteCvar();

	EngFuncs::CvarSetValue( "@cl_logoupdate", !EngFuncs::GetCvarFloat( "@cl_logoupdate" ));
}

// P15bg.1: a crosshair row writes its cvars at once (the HUD reads them every frame; FCVAR_ARCHIVE keeps them in config.cfg)
void CTFCustomizeMenu::OnCrosshairType()
{
	if( m_reading )
		return;
	const xo::TypeRow &row = xo::TypeAt( (int)crosshairType.GetCurrentValue());
	EngFuncs::CvarSetValue( xo::kStyleCvar, (float)row.style );
	Con_Printf( "TFCUSTOMIZE crosshair type=\"%s\" %s=%d\n", row.label, xo::kStyleCvar, row.style );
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
	Con_Printf( "TFCUSTOMIZE crosshair color=\"%s\" %s=\"%s\"\n", xo::ColorAt( i ).label, xo::kColorCvar, buf );
}

void CTFCustomizeMenu::OnCrosshairSize()
{
	if( m_reading )
		return;
	const xo::SizeRow &row = xo::SizeAt( (int)crosshairSize.GetCurrentValue());
	EngFuncs::CvarSetValue( xo::kSizeCvar, row.size );
	EngFuncs::CvarSetValue( xo::kThicknessCvar, row.thickness );
	EngFuncs::CvarSetValue( xo::kDotCvar, row.dot );
	Con_Printf( "TFCUSTOMIZE crosshair size=\"%s\" %s=%g %s=%g %s=%g\n", row.label, xo::kSizeCvar, row.size, xo::kThicknessCvar, row.thickness, xo::kDotCvar, row.dot );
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
	hideLogos = false;

	ParseLogoColorCvar();
	m_horizontal = EngFuncs::GetCvarFloat( "ui_logohorizontal" ) != 0.f;
	m_logoColorable = false;
	logoImage.stripes = m_stripes;
	logoImage.stripeCount = m_stripeCount;
	logoImage.horizontal = &m_horizontal;
	logoImage.colorable = false;

	banner.SetPicture( ART_BANNER );

	name.szName = L( "GameUI_PlayerName" );
	name.iMaxLength = 32;
	name.LinkCvar( "name" );
	name.SetRect( 360, 270, 300, 36 );

	msgBox.SetMessage( L( "Please, choose another player name" ) );
	msgBox.Link( this );

	AddItem( banner );

	AddButton( L( "Done" ), nullptr, PC_DONE, VoidCb( &CTFCustomizeMenu::SaveAndPopMenu ) );

	hiModels.szName = L( "GameUI_HighModels" );
	hiModels.onCvarChange = CMenuEditable::WriteCvarCb;
	hiModels.LinkCvar( "cl_himodels" );
	hiModels.SetCoord( 77, 400 );	// below the buttons, clear of the name field (the long label would run into it on the name row)

	logosModel.Update();
	if( !logosModel.GetRows() )
	{
		// don't add to framework
		hideLogos = true;
	}
	else
	{
		logoImage.szName = L( "GameUI_SpraypaintImage" );
		logoImage.SetRect( 460, 370, 200, 200 );

		logo.Setup( &logosModel );
		logo.LinkCvar( "cl_logofile", CMenuEditable::CVAR_STRING );
		logo.onChanged = VoidCb( &CTFCustomizeMenu::UpdateLogo );
		logo.SetRect( 460, logoImage.pos.y + logoImage.size.h + UI_OUTLINE_WIDTH, 200, 32 );

		btnChooseColor.szName = L( "Choose logo color" );
		btnChooseColor.SetRect( 460, logo.pos.y + logo.size.h + UI_OUTLINE_WIDTH, 200, 32 );
		btnChooseColor.onReleased = VoidCb( &CTFCustomizeMenu::ShowColorPicker );

		colorPickerDlg.Link( this );
		colorPickerDlg.onOk = VoidCb( &CTFCustomizeMenu::OnColorPickerOk );
	}

	// P15bg.1: the Crosshair section (where the model viewer was)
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
	crosshairTitle.SetRect( 700, 200, 260, 40 );

	crosshairType.szName = "Type";
	crosshairType.Setup( &typeModel );
	crosshairType.onChanged = VoidCb( &CTFCustomizeMenu::OnCrosshairType );
	crosshairType.SetRect( 700, 300, 260, 32 );

	crosshairColor.szName = "Color";
	crosshairColor.Setup( &colorModel );
	crosshairColor.onChanged = VoidCb( &CTFCustomizeMenu::OnCrosshairColor );
	crosshairColor.SetRect( 700, 370, 260, 32 );

	crosshairSize.szName = "Size";
	crosshairSize.Setup( &sizeModel );
	crosshairSize.onChanged = VoidCb( &CTFCustomizeMenu::OnCrosshairSize );
	crosshairSize.SetRect( 700, 440, 260, 32 );

	crosshairPreview.szName = "Preview";
	crosshairPreview.iFlags |= QMF_INACTIVE;
	crosshairPreview.SetRect( 700, 510, 260, 160 );

	AddItem( name );

	if( !hideLogos )
	{
		UpdateLogo();
		AddItem( logo );
		AddItem( btnChooseColor );
		AddItem( logoImage );
	}

	AddItem( hiModels );
	AddItem( crosshairTitle );
	AddItem( crosshairType );
	AddItem( crosshairColor );
	AddItem( crosshairSize );
	AddItem( crosshairPreview );
}

void CTFCustomizeMenu::Reload()
{
	if( !hideLogos )
	{
		ParseLogoColorCvar();
		m_horizontal = EngFuncs::GetCvarFloat( "ui_logohorizontal" ) != 0.f;
		UpdateLogo();
	}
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
