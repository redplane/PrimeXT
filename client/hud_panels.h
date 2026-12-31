/*
hud_panels.h - HUD corner panels: AC/HP bottom-left, AMMO bottom-right (Tactical Force P12f)
Pure functions and tables, no engine calls, so tf_hud_selftest can check them.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#ifndef HUD_PANELS_H
#define HUD_PANELS_H

#include "hud_style.h"
#include "weapons/tf_trigger_mode.h"
#include "tf_player_marks.h"

namespace hud_panels
{
using hud_style::Rect;

// ---- fixed values ----
constexpr float kMarginAt1080 = 16.0f;	// panel distance from the screen edges at 1080 lines
constexpr float kRowPadAt1080 = 4.0f;	// space above and below the tallest item of a strip at 1080 lines
constexpr int   kMaxDisplay = 1000;	// HP, AC and reserve ammo are shown 0..1000 (4 digits); larger values clamp to 1000
constexpr int   kMaxHealthDisplay = 99999;	// P15ci.2: the HP row shows a zombie's real health; P15cs.1: up to 16383 (a nemesis has 10000, 5 digits)
constexpr int   kMaxClip = 999;	// the clip is shown 0..999 (3 digits)
constexpr int   kHealthCells = 4, kClipCells = 3, kReserveCells = 4;	// fixed digit cells of each field (P12k): nothing shifts as a value changes
constexpr int   kMinClipCells = 2;	// clip field is at least 2 digit cells (no width jump 10 -> 9)
constexpr int   kSmallDigitRes = 320;	// hud.txt resolution whose number_0..9 are the small digits (12x16)
constexpr int   kSmallDigitInkDy = 0;	// vertical ink correction of the small digits, px
constexpr float kMinDigitRatio = 0.5f, kMaxDigitRatio = 0.7f;
constexpr int   kLabelAlpha = 160;	// labels and weapon name: normal blend, soft white
constexpr int   kSilhouetteAlpha = 160;	// silhouette: additive, soft white scaled by this
constexpr bool  kDrawWeaponStrip = false;	// weapon name and silhouette above the AMMO row; off since P12h (human: the ammo panel is too big). Set true to bring it back
constexpr int   kHistoryLead = 32;	// the "32" of AMMO_PICKUP_PICK_HEIGHT (ammohistory.cpp)

// ---- 5x7 code font (labels, weapon name) ----
constexpr int kGlyphH = 7;
struct Glyph { unsigned char width; unsigned char rows[kGlyphH]; };	// rows[0] = top; bit (width-1) = leftmost column
const Glyph *FindGlyph( char c );	// 'A'-'Z' ('a'-'z' mapped to upper), '0'-'9', ' ', '-', '.', '~' (the infinity mark, P15cr.4); anything else -> nullptr
bool IsCovered( const char *s );	// every char has a glyph; nullptr or "" -> false
int  TextWidth( const char *s, int scale );	// scale * ( sum of glyph widths + ( n - 1 ) ); uncovered count as ' '; nullptr/"" -> 0
struct Run { int x, w; };
int  RowRuns( unsigned mask, int width, Run *out, int maxRuns );	// left-to-right runs of set bits of one glyph row

// ---- the slash between clip and reserve (drawn at digit height) ----
constexpr int kSlashW = 4, kSlashH = 8;
extern const unsigned char kSlashRows[kSlashH];	// bit 3 = leftmost // legacy stair-step shape; the drawn slash uses SlashCoverage (P12h)

// ---- scale rules (HUD pixels, ScreenWidth x ScreenHeight) ----
int  Margin( int screenH );
int  RowPad( int screenH );
int  LabelScale( int digitH );
int  SlashScale( int digitH );
int  SlashCoverage( int px, int py, int scale );	// P12h: anti-aliased slash, coverage 0..255 of pixel (px,py) of the kSlashW*scale x kSlashH*scale cell
int  DisplayValue( int v );	// clamp 0..1000
int  DisplayClip( int v );	// clamp 0..999
int  Digits( int v );
bool DigitRatioOk( int smallH, int bigH );
bool AmmoIsEmpty( bool hasClip, int clip, int reserve );
int  DigitX( const Rect &field, int digitW, int value, int index, bool rightAlign );

// ---- P12k: each panel box is 10 % of the screen width x 10 % of the screen height (human requirement 2026-11-29) ----
constexpr float kBoxFraction = 0.10f;	// box = round( 0.10 W ) x round( 0.10 H ), real screen pixels
constexpr float kDigitAspect = 0.60f;	// digit cell width / height (the digits are drawn in code, so the aspect is free)
constexpr float kHealthDigitOfRow = 0.66f;	// digit height / row height (health panel: two rows)
constexpr float kSlashOfDigit = 0.40f;	// slash width / digit height
constexpr float kAmmoIconMaxH = 1.00f, kAmmoIconMaxW = 1.10f;	// ammo icon bounds, in digit heights
constexpr float kVestAspect = 0.9f;	// the armour vest is drawn in code, width = 0.9 x height
constexpr int   kMinDigit = 6;		// smallest digit height
constexpr int   kCropThreshold = 16, kInkThreshold = 48;	// max(R,G,B) above this = crop / ink (ammo icons)

int BoxW( int screenW );	// round( 0.10 * W )
int BoxH( int screenH );	// round( 0.10 * H )

struct GlyphSrc { int cropW, cropH, inkX, inkY, inkW, inkH; };	// source px; crop 0 = absent; ink 0 = whole crop
struct ScaledGlyph { int texW, texH; float inkCX, inkCY; };	// texW/H 0 = absent
ScaledGlyph ScaleGlyph( const GlyphSrc &g, float scale );

// ---- layout (REAL screen pixels) ----
struct Metrics
{
	int screenW, screenH;		// real screen size
	float hudScale;			// effective hud scale (real / HUD height); 0 or < 1 = 1
};

struct HealthLayout
{
	Rect box, acStrip, hpStrip;	// strips: the two rows of the box (top = AC, bottom = HP)
	Rect acIcon, hpIcon;		// vest, cross: whole-pixel rects, ink = the whole texture
	Rect acField, hpField;		// 3 digit cells each, left aligned
	int digitW, digitH, radius;
};
// P15cs.1: `cells` digit cells per field (kHealthCells 4; 5 while a living nemesis's health is above 9999). With more than 4 the digit height stays the common one and only the digit width shrinks, when the
// content would not fit the box otherwise; with 4 the layout is exactly the old one.
HealthLayout LayoutHealth( const Metrics &m, int cells = kHealthCells );
int HealthCellsFor( int maxHealth );	// P15cs.1: 5 for a max health above 9999, else kHealthCells
int DigitsWide( int value );	// the digits of a health value 0..99999 (1..5); negative counts as 0

struct AmmoInput
{
	int clip, reserve, maxReserve;
	bool hasClip;
	int iconW, iconH;		// ammo icon CROP size in source px, 0/0 = no icon
	int iconInkX, iconInkY, iconInkW, iconInkH;	// ink box inside the crop; 0 = whole crop
};
struct AmmoLayout
{
	Rect box, strip, iconSlot, icon, clip, slash, reserve;	// empty (w or h <= 0) = not drawn
	int clipCells, reserveCells, digitW, digitH, slashW, slashH, radius;
};
AmmoLayout LayoutAmmo( const Metrics &m, const AmmoInput &in );
int AmmoWorstWidth( int digitH );	// icon slot + 3 + 3 digits + slash and gaps (no side pads)
int CommonDigit( int screenW, int screenH );	// P12k: the digit height shared by the health rows and the ammo row

int SlashCoverageWH( int px, int py, int w, int h );	// coverage 0..255 of a w x h slash cell, thickness 0.18 h

// ---- P15j: the round clock frame, bottom centre, in the style of the HP / AMMO boxes ----
constexpr int kClockChars = 5;	// "mm:ss"
// P15k: the frame holds a clock icon left of the digits and the bomb circle sits left of the frame (H = the frame height; the pixel values are those of the approved proposal at H = 46, scaled with H)
constexpr float kClockRefH = 46.0f;		// H of the proposal at 1600 x 900
constexpr float kClockIconOfH = 0.50f;		// clock icon size / H
constexpr float kClockPadAtRef = 10.0f;		// icon distance from the frame's left edge, and the right padding, at H = kClockRefH
constexpr float kClockIconGapAtRef = 7.0f;	// gap between the icon and the digits at H = kClockRefH
constexpr float kCircleOfH = 1.00f;		// bomb circle diameter / H
constexpr float kCircleGapOfH = 0.12f;		// gap between the bomb circle and the frame / H
struct ClockLayout
{
	Rect box;			// one ammo row high, widened for the icon, centred, same bottom margin as HP / AMMO
	Rect cell[kClockChars];	// the five characters (the colon cell is colonW wide)
	Rect icon;			// P15k: the clock icon, vertically centred on the frame
	Rect circle;			// P15k: the bomb circle, diameter H, vertically centred on the frame, left of it
	int digitW, digitH, colonW, radius;
	int pad, iconGap;		// P15k: left / right padding and icon-to-digits gap, px
};
ClockLayout LayoutClock( const Metrics &m );

// ---- P15s: the team deathmatch score frames, one each side of the clock frame (left Special Force, right Rebel) and the kill-limit label above it ----
constexpr int kTdmScoreCells = 3;	// the score is shown 0..999
struct TdmLayout
{
	Rect sf, rebel;			// the two score frames: the clock frame's height and y, mirror images about the screen centre
	Rect sfLabel, rebelLabel;	// "SF" / "REB" in the code font
	Rect sfField, rebelField;	// the 3 digit cells (digitW wide each) of the score
	Rect limitLabel;		// "FIRST TO <n>", centred above the clock frame
	int labelScale, gap;		// code-font scale of every label, gap between the clock frame and a score frame
};
// ---- P15cm.5: the hostage counts: three frames (alive, rescued, dead), side by side, centred, one margin above the bottom clock frame (the clock itself is at the bottom: "under the round clock" is the edge of the screen) ----
constexpr int kHostageCells = 2;	// each count is shown 0..99
struct HostageLayout
{
	Rect frame[3];		// alive, rescued, dead: the clock frame's height, the same width each
	Rect label[3];		// "ALIVE" / "RESCUED" / "DEAD" in the code font
	Rect field[3];		// the digit cells
	Rect suffix[3];		// P15cv.3: "/ n" after the digit cells (the target of RESCUED and DEAD; ALIVE has none)
	int labelScale, gap;
};
HostageLayout LayoutHostage( const Metrics &m );
// P15cm.7d (H51): the spectator text (the name line, a gap of 4, the keys line: 2 * lineH + 4 high) never overlaps the hostage counts; its top is the usual 5 lines above the bottom edge,
// or, when the counts are shown, above their frames (one margin clear), whichever is higher
int SpectateTextTop( const Metrics &m, int lineH, bool hostageCounts );
// the limit label goes on the side of the box that faces the screen centre: above it when the box is in the lower half (beside the bottom clock), below it (one pad away) in the upper half (the top score frames)
TdmLayout LayoutTdm( const Metrics &m, const ClockLayout &clock, int limitLabelW );
// P15y (human 2026-12-04): the round clock stays at the bottom centre in every mode ("do not change the round time position"); the SCORE display of the team deathmatch and of the
// free-for-all moves to the top centre as THREE frames: left SF n / YOU n, MIDDLE the kill (frag) limit to win (the number only, no clock icon, no "FIRST TO" text), right REB n / TOP n.
// ScoreAnchor( m ) is the ClockLayout the three frames are laid out around: the bottom clock's sizes (digits, padding, row height) with `box` = the MIDDLE frame (2 pads + 3 digit cells
// wide, centred, y = Margin( H )); LayoutTdm( m, ScoreAnchor( m ), 0 ) then gives the two outer frames mirrored one pad away on each side.
ClockLayout ScoreAnchor( const Metrics &m );
// the three frames as one rectangle
Rect ScoreHudBounds( const Metrics &m );
// P15y (human 2026-12-04): the score display is always shown (also while the Tab scoreboard is open and while the player is dead); in team deathmatch and free-for-all the Tab
// scoreboard starts below it. The y of the scoreboard's first row: kScoreboardTop (HL: 15) when no score display is shown, else the bottom of the score display + Margin( H ).
constexpr int kScoreboardTop = 15;
int ScoreboardTop( const Metrics &m, bool scoreHudShown );
// ---- P15ch.1: the player marks under the top-centre team score frames (plain squares, one per player, a fixed place per player) ----
enum class MarkShape : unsigned char { Square = 0, Cross };
int MarkCoverage( int px, int py, int side, MarkShape s );	// 0..255 of pixel (px,py) of a side x side mark; side <= 0 -> 0
// human 2026-12-24: "Square must be smaller, by 75%": the square side is 25 % of the first design (0.50 of the score frame height), the gap scales with it (min 2 px) so the rows stay tidy
constexpr float kMarkSideOfFrame = 0.125f;	// the square side / the score frame height
constexpr float kMarkGapOfSide = 0.35f;	// the gap between squares and rows / the side (at least 2 px)
struct MarkSize { float sideOfFrame = kMarkSideOfFrame, gapOfSide = kMarkGapOfSide; };	// D9: the test build's tf_dev_playermarks_size overrides it
struct MarksLayout
{
	Rect sf[tf_player_marks::kMaxSubjects], rebel[tf_player_marks::kMaxSubjects];	// by place (place 0 is the innermost)
	int sfCount, rebelCount, side, gap;
	Rect bounds;	// union of every mark; empty when both counts are 0
};
MarksLayout LayoutMarks( const Metrics &m, int sfCount, int rebelCount, const MarkSize &size = MarkSize() );
Rect MatchHudBounds( const Metrics &m, const MarksLayout &marks );	// ScoreHudBounds( m ) united with the marks
int ScoreboardTopFor( const Metrics &m, const Rect &matchHud );	// kScoreboardTop when matchHud is empty, else its bottom + Margin( H ); never below kScoreboardTop

// the top-right screen corner the death notices (right aligned from the screen edge, from y = 32, 4 lines of 20 px) and the test build tag use
Rect TopRightReserve( const Metrics &m );
// where the death notices start: 32 (HL), or below the top score frames (their bottom + Margin) when those meet TopRightReserve; an empty rect means no score frames
int DeathNoticeTop( const Metrics &m, const Rect &matchHud );

// ---- neighbours ----
int ReservedAmmoTop( const Metrics &m, int maxSilH, int maxIconH = 0 );	// HUD space; both ignored since P12k

// ---- P12o: the fire-mode indicator, a strip of bullet icons above the ammo box ----
constexpr float kBulletOfPanel = 0.50f;	// bullet LENGTH (long axis, horizontal) / ammo panel (box) height: human amendments, follows the screen size and the HUD scale
constexpr float kBulletAspect = 0.34f;	// bullet thickness / bullet length
constexpr float kBulletGap = 0.20f;	// horizontal gap between bullets / bullet length
constexpr int   kFireModeCells = 3;	// the strip always has 3 cells; 1 bullet = Semi, 2 = Full-Auto, 3 = Burst (tf_trigger::BulletCount)
struct FireModeLayout
{
	Rect strip;		// the whole 3-cell row (fixed size, whatever the mode), right aligned above the ammo box
	Rect cell[kFireModeCells];	// cell[0] is the rightmost; the bullets fill from the right, so the right edge never moves with the mode
	int bullets;		// tf_trigger::BulletCount( mode ): 0 = nothing drawn
	int bulletW, bulletH, gap;	// length (horizontal), thickness, horizontal spacing
};
FireModeLayout LayoutFireMode( const Metrics &m, const AmmoLayout &a, int mode );	// REAL screen pixels
int ReservedAboveAmmo( const Metrics &m );	// HUD space: the top of the indicator strip minus one RowPad (always reserved, even for 0 bullets)
int PickupHistoryBase( int screenH, int reservedTop, int pad, int gap );
int SecondaryRowY( int reservedTop, int pad, int fontH );
int AmmoSecondaryIconY( int reservedTop, int pad, int fontH );
}

// ---- drawing (hud_panels_draw.cpp) ----
struct WEAPON;
void HUD_PanelsVidInit( void );
hud_panels::Metrics HUD_PanelMetrics( void );
void HUD_PanelEnsureBaked( void );	// bake the health glyphs for the current screen now (self-test)
// 0-9 health digits, 10 slash, 11 cross, 12 vest, 20-29 ammo digits (self-test)
bool HUD_PanelTexInfo( int which, int &w, int &h, int &engineW, int &engineH );
int HUD_PanelJitterCount( void );	// dev builds: number of frames in which a drawn rect moved without a screen or slot change
bool HUD_PanelExitModes( int &health, int &ammo );	// the TriAPI render mode the last health / ammo panel draw left behind (-1 = none yet)
void HUD_DrawPanelBox( const hud_style::Rect &box, const char *name, int radius = -1 );
void HUD_DrawHealthPanel( int health, int armour, int hpR, int hpG, int hpB );
void HUD_DrawClockPanel( const char *text, int r, int g, int b );	// P15j: "mm:ss" in the gradient frame (P15k: with the clock icon, same colour); hud_panels::LayoutClock gives the frame
void HUD_DrawTdmScorePanel( int sfScore, int rebelScore, int killLimit );	// P15s: both score frames and the "FIRST TO n" label (hud_panels::LayoutTdm)
void HUD_DrawFfaScorePanel( int ownFrags, int topFrags, int fragLimit, bool localLeads );	// P15y: YOU | frag limit | TOP at the top centre; the own number is gold while the local player leads
int HUD_ScoreboardTop( void );	// P15y: the y of the first Tab scoreboard row (15, or below the top-centre score display in team deathmatch and free-for-all)
int HUD_DeathNoticeTop( void );	// P15y: the y of the first death notice (32, or below the top-centre score frames when they would meet)
void HUD_DrawHostageCounts( int alive, int rescued, int dead, int target );	// P15cm.5: hud_panels::LayoutHostage
void HUD_DrawPlayerMarks( const tf_player_marks::List &list, int vipIndex );	// P15ch.1: the squares under the team frames (hud_panels::LayoutMarks)
void HUD_DrawBombCircle( const hud_style::Rect &circle );	// P15k: the bomb circle, the HP / AMMO box drawing with a corner radius of half the size
void HUD_DrawAmmoPanel( const WEAPON *pw, int reserve, int r, int g, int b, int a );

#endif // HUD_PANELS_H
