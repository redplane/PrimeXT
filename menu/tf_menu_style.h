/*
tf_menu_style.h - Tactical Force P15aq.2: colours and layout of the loadout screen (virtual 1024 x 768 menu space)
No image files: fills and text only (graphite background, olive panels, amber accent).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "Utils.h"

namespace tf_menu_style
{
inline unsigned int Graphite( void )	{ return PackRGBA( 24, 26, 28, 235 ); }
inline unsigned int Panel( void )	{ return PackRGBA( 42, 48, 34, 225 ); }
inline unsigned int Cell( void )	{ return PackRGBA( 58, 66, 46, 235 ); }
inline unsigned int CellFocus( void )	{ return PackRGBA( 86, 98, 62, 245 ); }
inline unsigned int CellInLoadout( void )	{ return PackRGBA( 92, 78, 28, 240 ); }
inline unsigned int Button( void )	{ return PackRGBA( 70, 74, 66, 240 ); }
inline unsigned int ButtonFocus( void )	{ return PackRGBA( 120, 112, 60, 250 ); }
inline unsigned int TabOn( void )	{ return PackRGBA( 200, 150, 30, 250 ); }
inline unsigned int Locked( void )	{ return PackRGBA( 40, 40, 40, 235 ); }
inline unsigned int Amber( void )	{ return PackRGBA( 240, 180, 24, 255 ); }
inline unsigned int Text( void )	{ return PackRGBA( 232, 232, 220, 255 ); }
inline unsigned int Dim( void )		{ return PackRGBA( 150, 150, 140, 255 ); }
inline unsigned int Warn( void )	{ return PackRGBA( 255, 120, 90, 255 ); }
inline unsigned int Good( void )	{ return PackRGBA( 120, 220, 110, 255 ); }	// P15aq.3: "Change allowed"
inline unsigned int RowTitle( void )	{ return PackRGBA( 242, 234, 216, 255 ); }	// slot titles of the left panel: a pale warm white (was amber)

// P15az.3: the colours of the screen over a running game: the same fills with less alpha so the game shows through (the text keeps alpha 255).
// Soften() maps an opaque-look colour of the set above to its see-through twin; the factors are tuned on screenshots (human: "a bit transparent").
namespace ingame
{
constexpr float kPanelAlpha = 0.52f;	// the big panels and bars (Graphite, Panel): about 120 of 235
constexpr float kCellAlpha = 0.62f;	// cells, buttons, tabs (the things you read and click): about 150 of 240
inline unsigned int Soften( unsigned int color )
{
	int r, g, b, a;
	UnpackRGBA( r, g, b, a, color );
	// the panels are the darkest fills (alpha 225-235 and a dark colour); every other fill is a cell or a button
	const float k = ( a >= 225 && a <= 235 && r + g + b < 160 ) ? kPanelAlpha : kCellAlpha;
	return PackRGBA( r, g, b, (int)( a * k ));
}
}

// text height of the left panel rows (the small font is 20): about 15 % smaller than the cards and the buttons. Only the slot titles and the weapon names use it.
constexpr int kRowCharHeight = 17;

// geometry (x, y, w, h)
constexpr int kLeftX = 24, kLeftY = 98, kLeftW = 380, kPanelH = 592;
constexpr int kRightX = 420, kRightY = 98, kRightW = 580;
constexpr int kTabY = 110, kTabW = 110, kTabH = 36, kTabGap = 8, kTabX = 36;
constexpr int kRowX = 36, kRowW = 356, kRowH = 56, kRowY0 = 164, kRowStep = 62;	// primary, secondary, melee (P15bv.2: 66 / 74 before the Armor row)
constexpr int kGrenY = 352, kGrenW = 174, kGrenH = 96, kGrenGap = 8;		// explosive, flashbang side by side
constexpr int kBarY = 504, kBarH = 24;	// P15bv.5: the points bar (under the Armor row, x kRowX, w kRowW)
constexpr int kArmorY = 456, kArmorH = 40;	// P15bv.2: the Armor row, one line (title left, name, Remove right); y 504 to 528 is kept free for the points bar of P15bv.5
constexpr int kRemoveW = 84, kRemoveH = 26;
constexpr int kCountBtn = 26;	// P15bv.4: the "-" and "+" of a grenade cell
constexpr int kFilterY = 110, kFilterW = 90, kFilterH = 30, kFilterGap = 5, kFilterX = 428;	// P15bv.2: six filter buttons (428 + 6 x 90 + 5 x 5 = 993), drawn in the small row font
constexpr int kCardCols = 3, kCardW = 178, kCardH = 68, kCardGapX = 8, kCardStepY = 76, kCardX = 428, kCardY0 = 152;
// P15bv.1: the card grid is a window of 7 whole rows (all inside the panel, which ends at y 690) that scrolls; the bar sits at the panel's right edge
constexpr int kVisibleCardRows = 7, kVisibleCards = kCardCols * kVisibleCardRows;
constexpr int kScrollX = 984, kScrollW = 10, kTrackH = kVisibleCardRows * kCardStepY - ( kCardStepY - kCardH ), kMinThumbH = 24;
constexpr int kStatusY = 700, kStatusH = 28;
// P15aq.3 (in game only, under the rows of the left panel): the loadout in use, the verdict of the server, Use now, a hint
constexpr int kInUseY = 536, kInUseH = 24, kStateY = 562, kStateH = 30, kUseY = 598, kUseW = 170, kUseH = 36, kHintY = 640, kHintH = 44;
}
