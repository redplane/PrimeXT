/*
tf_loadout_menu.cpp - Tactical Force P15aq.2: see tf_loadout_menu.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "extdll_menu.h"
#include "BaseMenu.h"
#include "Utils.h"
#include "keydefs.h"
#include "FontManager.h"
#include "FontRenderer.h"
#include "tf_loadout_menu.h"
#include "tf_loadout_gate.h"
#include "tf_vip_rules.h"
#include "weapons/tf_magazines.h"
#include "weapons/tf_ammo_packs.h"
#include <stdio.h>
#include <string.h>
#include <stdint.h>

using namespace tf_loadout_choice;
using namespace tf_loadout_profile;
namespace st = tf_menu_style;

namespace
{
constexpr int kPackBtn = 24;		// P15cu.8: the width of a pack card's "-" and "+"
constexpr int kSmallChar = 12;		// P15cu.8: the small font of the pack cards' info and warning lines and of the gun rows
CTFLoadoutMenu *Me( CMenuBaseItem *item ) { return static_cast<CTFLoadoutMenu *>( item->Parent()); }
bool InGameNow( void ) { return CL_IsActive() != 0; }
bool g_fromCreate = false;	// P15ba.4: the screen was opened by the Create server screen (menu_tfloadout_create), which has set the ban context itself

const char *NameCheckText( NameCheck c )
{
	switch( c )
	{
	case NameCheck::Empty:     return "Type a name (1 to 24 characters)";
	case NameCheck::TooLong:   return "Use 1 to 24 characters";
	case NameCheck::Duplicate: return "A profile with this name already exists";
	case NameCheck::BadChar:   return "Do not use quotes, backslashes or control characters";
	case NameCheck::TooMany:   return "You can have at most 10 profiles";
	default:                   return "";
	}
}

void CbCard( CMenuBaseItem *s, void *ex ) { Me( s )->OnCardIndex( (int)(intptr_t)ex ); }
void CbCardVar( CMenuBaseItem *s, void *ex ) { Me( s )->OnCardVariants( (int)(intptr_t)ex ); }
void CbTrack( CMenuBaseItem *s, void * ) { Me( s )->OnTrackClick(); }
void CbThumb( CMenuBaseItem *s, void * ) { Me( s )->OnThumbPress(); }
void CbRemove( CMenuBaseItem *s, void *ex ) { Me( s )->OnRemove( (Slot)(int)(intptr_t)ex ); }
void CbCount( CMenuBaseItem *s, void *ex )	// P15bv.4: ex = grenade * 2 + ( plus ? 1 : 0 )
{
	const int v = (int)(intptr_t)ex;
	Me( s )->OnGrenadeCount( ( v >> 1 ) == 0 ? Slot::Explosive : Slot::Flash, ( v & 1 ) ? 1 : -1 );
}
void CbPack( CMenuBaseItem *s, void *ex )	// P15cu.8: ex = window slot * 2 + ( plus ? 1 : 0 )
{
	const int v = (int)(intptr_t)ex;
	Me( s )->OnPackStepAt( v >> 1, ( v & 1 ) ? 1 : -1 );
}
void CbTab( CMenuBaseItem *s, void *ex ) { Me( s )->OnTab( (int)(intptr_t)ex ); }
void CbFilter( CMenuBaseItem *s, void *ex ) { Me( s )->OnFilter( (Filter)(int)(intptr_t)ex ); }
void CbProfileStep( CMenuBaseItem *s, void *ex )
{
	CTFLoadoutMenu *m = Me( s );
	const int n = (int)m->Store().profiles.size();
	if( n > 0 )
		m->OnProfileSelect(( m->Store().selectedProfile + (int)(intptr_t)ex + n ) % n );
}
void CbNew( CMenuBaseItem *s, void * ) { Me( s )->BeginEdit( CTFLoadoutMenu::Edit::New ); }
void CbRename( CMenuBaseItem *s, void * ) { Me( s )->BeginEdit( CTFLoadoutMenu::Edit::Rename ); }
void CbDelete( CMenuBaseItem *s, void * ) { Me( s )->OnDeleteAsk(); }
void CbBack( CMenuBaseItem *s, void * ) { Me( s )->Close(); }
void CbUse( CMenuBaseItem *s, void * ) { Me( s )->OnUseNow(); }
void CbChange( CMenuBaseItem *s, void * ) { Me( s )->OnChangeOpen(); }
void CbPick( CMenuBaseItem *s, void *ex ) { Me( s )->OnChangePick( (int)(intptr_t)ex ); }
void CbPickCancel( CMenuBaseItem *s, void * ) { Me( s )->OnChangeCancel(); }
void CbYes( CMenuBaseItem *s, void * ) { Me( s )->OnChangeYes(); }
void CbNo( CMenuBaseItem *s, void * ) { Me( s )->OnChangeNo(); }
void CbNameOk( CMenuBaseItem *s, void * ) { Me( s )->OnNameOk(); }
void CbNameCancel( CMenuBaseItem *s, void * ) { Me( s )->OnNameCancel(); }
}

CTFLoadoutMenu::CTFLoadoutMenu() : CMenuFramework( "CTFLoadoutMenu" ), m_confirm( false ), m_alert( true )
{
}

CMenuAction &CTFLoadoutMenu::Mk( CMenuAction &a, const char *text, int x, int y, int w, int h, unsigned int color, unsigned int focus, bool inactive )
{
	a.szName = text;
	a.SetRect( x, y, w, h );
	a.SetCharSize( QM_SMALLFONT );
	a.eTextAlignment = QM_CENTER;
	a.colorBase = st::Text();
	a.colorFocus = st::Amber();
	a.bIgnoreColorstring = true;
	if( color )
	{
		a.SetBackground( Look( color ), Look( focus ? focus : color ));
		m_filled.push_back( { &a, color, focus ? focus : color } );
	}
	if( inactive )
		a.iFlags |= QMF_INACTIVE;
	return a;
}

CMenuAction &CTFLoadoutMenu::MkOv( CMenuAction &a, const char *text, int x, int y, int w, int h, unsigned int color, unsigned int focus, bool inactive )
{
	Mk( a, text, x, y, w, h, 0, 0, inactive );
	if( color )
		a.SetBackground( color, focus ? focus : color );	// opaque: the list and the box are read over the game, they are not in m_filled (Look never softens them)
	return a;
}

void CTFLoadoutMenu::_Init()
{
	using namespace st;
	Mk( m_title, "LOADOUTS", 24, 14, 220, 36, 0, 0, true );
	m_title.SetCharSize( QM_BIGFONT );
	m_title.eTextAlignment = QM_LEFT;
	m_title.colorBase = Amber();

	Mk( m_profLabel, m_profText, 300, 16, 250, 32, Graphite(), Graphite(), true );
	Mk( m_profPrev, "<", 262, 16, 34, 32, Button(), ButtonFocus() );
	Mk( m_profNext, ">", 554, 16, 34, 32, Button(), ButtonFocus() );
	Mk( m_btnNew, "New", 600, 16, 76, 32, Button(), ButtonFocus() );
	Mk( m_btnRename, "Rename", 682, 16, 90, 32, Button(), ButtonFocus() );
	Mk( m_btnDelete, "Delete", 778, 16, 82, 32, Button(), ButtonFocus() );
	Mk( m_btnBack, "Back", 900, 16, 100, 32, Button(), ButtonFocus() );
	m_profPrev.onReleased = CEventCallback( CbProfileStep, (void *)(intptr_t)-1 );
	m_profNext.onReleased = CEventCallback( CbProfileStep, (void *)(intptr_t)1 );
	m_btnNew.onReleased = CbNew;
	m_btnRename.onReleased = CbRename;
	m_btnDelete.onReleased = CbDelete;
	m_btnBack.onReleased = CbBack;

	Mk( m_editLabel, "Profile name", 262, 56, 120, 32, 0, 0, true );
	m_editLabel.eTextAlignment = QM_RIGHT;
	m_editField.SetRect( 390, 56, 250, 32 );
	m_editField.iMaxLength = kNameMax;
	m_editField.bAllowColorstrings = false;
	Mk( m_editOk, "OK", 648, 56, 60, 32, Button(), ButtonFocus() );
	Mk( m_editCancel, "Cancel", 712, 56, 80, 32, Button(), ButtonFocus() );
	Mk( m_editMsg, m_editMsgText, 798, 56, 210, 32, 0, 0, true );
	m_editMsg.colorBase = Warn();
	m_editMsg.eTextAlignment = QM_LEFT;
	m_editOk.onReleased = CbNameOk;
	m_editCancel.onReleased = CbNameCancel;

	Mk( m_leftPanel, "", kLeftX, kLeftY, kLeftW, kPanelH, Panel(), Panel(), true );
	Mk( m_rightPanel, "", kRightX, kRightY, kRightW, kPanelH, Panel(), Panel(), true );
	Mk( m_leftHint, "Click a weapon on the right.", kLeftX + 12, kLeftY + kPanelH - 56, kLeftW - 24, 44, 0, 0, true );
	m_leftHint.colorBase = Dim();

	static const char *tabNames[kLoadouts] = { "Loadout 1", "Loadout 2", "Loadout 3" };
	for( int i = 0; i < kLoadouts; i++ )
	{
		Mk( m_tab[i], tabNames[i], kTabX + i * ( kTabW + kTabGap ), kTabY, kTabW, kTabH, Button(), ButtonFocus() );
		m_tab[i].onReleased = CEventCallback( CbTab, (void *)(intptr_t)i );
	}
	Mk( m_noProfile, m_noProfileText, kLeftX + 12, 200, kLeftW - 24, 80, 0, 0, true );
	m_noProfile.colorBase = Amber();
	Mk( m_btnCreate, "Create profile", kLeftX + 90, 296, 200, 36, Button(), ButtonFocus() );
	m_btnCreate.onReleased = CbNew;

	for( int s = 0; s < kSlotCount; s++ )
	{
		int x, y, w, h;
		if( s < 3 )
		{
			x = kRowX; y = kRowY0 + s * kRowStep; w = kRowW; h = kRowH;
		}
		else if( s == (int)Slot::Armor )
		{
			x = kRowX; y = kArmorY; w = kRowW; h = kArmorH;
		}
		else
		{
			x = kRowX + ( s - 3 ) * ( kGrenW + kGrenGap ); y = kGrenY; w = kGrenW; h = kGrenH;
		}
		Mk( m_rowBg[s], "", x, y, w, h, Cell(), Cell(), true );
		const bool armorRow = s == (int)Slot::Armor;
		Mk( m_rowKind[s], s == (int)Slot::Explosive ? "Explosive" : SlotLabel( (Slot)s ), x + 8, armorRow ? y + 8 : y + 4, armorRow ? 70 : w - 16, 20, 0, 0, true );
		m_rowKind[s].eTextAlignment = QM_LEFT;
		m_rowKind[s].colorBase = RowTitle();
		m_rowKind[s].charSize = kRowCharHeight;
		// P15bv.5: the points of the filled slot, right-aligned on the title line (the armour row: between its name and Remove)
		if( armorRow )
			Mk( m_rowCost[s], m_rowCostText[s], x + w - kRemoveW - 8 - 8 - 52, y + 8, 52, 20, 0, 0, true );
		else
			Mk( m_rowCost[s], m_rowCostText[s], x + 8, y + 4, w - 16, 20, 0, 0, true );
		m_rowCost[s].eTextAlignment = QM_RIGHT;
		m_rowCost[s].colorBase = Dim();
		m_rowCost[s].charSize = kRowCharHeight;
		if( armorRow )
			Mk( m_rowName[s], m_rowText[s], x + 62, y + 8, 138, 24, 0, 0, true );
		else
			Mk( m_rowName[s], m_rowText[s], x + 8, y + 26, s < 3 ? w - 110 : ( s == (int)Slot::Explosive || s == (int)Slot::Flash ) ? w - 16 - 2 * kCountBtn - 8 : w - 16, 24, 0, 0, true );
		m_rowName[s].eTextAlignment = QM_LEFT;
		m_rowName[s].charSize = kRowCharHeight;
		if( s < 3 || armorRow )
			Mk( m_rowRemove[s], "Remove", x + w - kRemoveW - 8, y + h - kRemoveH - ( armorRow ? 7 : 8 ), kRemoveW, kRemoveH, Button(), ButtonFocus() );
		else
			Mk( m_rowRemove[s], "Remove", x + 8, y + h - kRemoveH - 8, kRemoveW, kRemoveH, Button(), ButtonFocus() );
		m_rowRemove[s].onReleased = CEventCallback( CbRemove, (void *)(intptr_t)s );
		if( s == (int)Slot::Explosive || s == (int)Slot::Flash )	// P15bv.4: "-" and "+" on the name line, right side of the cell
		{
			const int g = s == (int)Slot::Explosive ? 0 : 1;
			Mk( m_cntPlus[g], "+", x + w - 8 - kCountBtn, y + 26, kCountBtn, kCountBtn, Button(), ButtonFocus() );
			Mk( m_cntMinus[g], "-", x + w - 8 - 2 * kCountBtn - 4, y + 26, kCountBtn, kCountBtn, Button(), ButtonFocus() );
			m_cntPlus[g].onReleased = CEventCallback( CbCount, (void *)(intptr_t)( g * 2 + 1 ));
			m_cntMinus[g].onReleased = CEventCallback( CbCount, (void *)(intptr_t)( g * 2 ));
		}
	}

	for( int f = 0; f < kFilterCount; f++ )
	{
		Mk( m_filterBtn[f], FilterLabel( (Filter)f ), kFilterX + f * ( kFilterW + kFilterGap ), kFilterY, kFilterW, kFilterH, Button(), ButtonFocus() );
		m_filterBtn[f].onReleased = CEventCallback( CbFilter, (void *)(intptr_t)f );
	}
	for( int i = 0; i < kVisibleCards; i++ )
	{
		const int x = kCardX + ( i % st::kCardCols ) * ( kCardW + kCardGapX ), y = kCardY0 + ( i / st::kCardCols ) * kCardStepY;
		Mk( m_card[i], m_cardText[i], x, y, kCardW, kCardH, Cell(), CellFocus() );
		m_card[i].eTextAlignment = QM_TOPLEFT;
		m_card[i].colorBase = Text();
		m_card[i].onReleased = CEventCallback( CbCard, (void *)(intptr_t)i );
		Mk( m_cardKind[i], m_kindText[i], x + 8, y + 24, kCardW - 16, 20, 0, 0, true );
		m_cardKind[i].eTextAlignment = QM_LEFT;
		m_cardKind[i].colorBase = Dim();
		Mk( m_cardCost[i], m_cardCostText[i], x + kCardW - 8 - 56, y + 2, 56, 22, 0, 0, true );	// P15bv.5 (human 2026-12-16): the points at the TOP RIGHT of the card, on the name line, right-aligned
		m_cardCost[i].eTextAlignment = QM_RIGHT;
		m_cardCost[i].colorBase = Dim();
		Mk( m_cardMark[i], m_markText[i], x + 8, y + 46, kCardW - 16, 20, 0, 0, true );
		m_cardMark[i].eTextAlignment = QM_LEFT;
		m_cardMark[i].colorBase = Amber();
		// P15db.3: the Variants button on the kind line of a gun card (right side; the kind text "Secondary" ends before it)
		Mk( m_cardVar[i], "Variants", x + kCardW - 6 - 66, y + 24, 66, 22, Button(), ButtonFocus());
		m_cardVar[i].onReleased = CEventCallback( CbCardVar, (void *)(intptr_t)i );
		m_cardOpens[i] = false;
		// P15cu.8: the ammo pack card's warning line and its "-" / "+" over the lower right corner (shown only where a pack card is)
		Mk( m_cardWarn[i], m_warnText[i], x + 8, y + 37, kCardW - 16, 12, 0, 0, true );
		m_cardWarn[i].eTextAlignment = QM_LEFT;
		m_cardWarn[i].colorBase = Dim();
		Mk( m_packPlus[i], "+", x + kCardW - 6 - kPackBtn, y + kCardH - 20 - 2, kPackBtn, 20, Button(), ButtonFocus() );
		Mk( m_packMinus[i], "-", x + kCardW - 6 - 2 * kPackBtn - 4, y + kCardH - 20 - 2, kPackBtn, 20, Button(), ButtonFocus() );
		m_packPlus[i].onReleased = CEventCallback( CbPack, (void *)(intptr_t)( i * 2 + 1 ));
		m_packMinus[i].onReleased = CEventCallback( CbPack, (void *)(intptr_t)( i * 2 ));
		m_packTypeAt[i] = -1;
	}
	// P15bv.5: the points bar under the Armor row: the dark track, the fill (its width set by Refresh), the number centred on top
	Mk( m_barTrack, "", kRowX, kBarY, kRowW, kBarH, Graphite(), Graphite(), true );
	Mk( m_barFill, "", kRowX, kBarY, kRowW, kBarH, 0, 0, true );
	Mk( m_barText, m_barLabel, kRowX, kBarY, kRowW, kBarH, 0, 0, true );
	m_barText.eTextAlignment = QM_CENTER;
	// P15bv.1: the scroll bar (track and thumb) at the right edge of the panel; the thumb is placed by RefreshThumb
	Mk( m_scrollTrack, "", kScrollX, kCardY0, kScrollW, kTrackH, Button(), ButtonFocus() );
	m_scrollTrack.iFlags |= QMF_MOUSEONLY;
	m_scrollTrack.onReleased = CbTrack;
	Mk( m_scrollThumb, "", kScrollX, kCardY0, kScrollW, kTrackH, Amber(), Amber() );
	m_scrollThumb.iFlags |= QMF_MOUSEONLY;
	m_scrollThumb.onPressed = CbThumb;
	Mk( m_emptyNote, "", kRightX + 20, 170, kRightW - 40, 40, 0, 0, true );
	m_emptyNote.colorBase = Amber();
	Mk( m_readOnlyNote, "In a game your loadouts are read-only.\nPick loadout 1, 2 or 3 with the tabs.\nEdit weapons and profiles outside a game\nin Multiplayer > Loadouts.", kRightX + 20, 170, kRightW - 40, 90, 0, 0, true );
	m_readOnlyNote.colorBase = Text();
	Mk( m_statusLine, m_statusText, 24, st::kStatusY, 976, st::kStatusH, Graphite(), Graphite(), true );
	m_statusLine.eTextAlignment = QM_LEFT;

	Mk( m_inUseLine, m_inUseText, kLeftX + 12, kInUseY, kLeftW - 24, kInUseH, 0, 0, true );
	m_inUseLine.eTextAlignment = QM_LEFT;
	m_inUseLine.colorBase = Amber();
	Mk( m_stateLine, m_stateText, kLeftX + 12, kStateY, kLeftW - 24, kStateH, Graphite(), Graphite(), true );
	m_stateLine.eTextAlignment = QM_LEFT;
	Mk( m_btnUse, "Use now", kLeftX + 12, kUseY, kUseW, kUseH, Button(), ButtonFocus() );
	m_btnUse.onReleased = CbUse;
	Mk( m_useHint, m_hintText, kLeftX + 12, kHintY, kLeftW - 24, kHintH, 0, 0, true );
	m_useHint.eTextAlignment = QM_TOPLEFT;
	m_useHint.colorBase = Dim();
	m_useHint.charSize = kRowCharHeight;

	// P15da.2: the Change button (in a game, beside the profile name), its hint line, the list of profiles and the confirm box (drawn last, over everything)
	Mk( m_btnChange, m_changeLabel, 664, 16, 200, 32, Button(), ButtonFocus());
	m_btnChange.onReleased = CbChange;
	Mk( m_changeHint, m_changeHintText, 262, 54, 738, 30, 0, 0, true );
	m_changeHint.eTextAlignment = QM_LEFT;
	m_changeHint.colorBase = Dim();
	MkOv( m_ovBack, "", 0, 0, 1024, 768, PackRGBA( 0, 0, 0, 165 ), PackRGBA( 0, 0, 0, 165 ), false );	// swallows the clicks on the screen below while a list or a box is open
	MkOv( m_pickPanel, "", 262, 96, 500, 508, PackRGBA( 26, 30, 26, 255 ), PackRGBA( 26, 30, 26, 255 ), true );	// opaque: the screen below must not show through the list
	MkOv( m_pickTitle, m_pickTitleText, 278, 104, 468, 32, 0, 0, true );
	m_pickTitle.eTextAlignment = QM_LEFT;
	m_pickTitle.colorBase = Amber();
	for( int i = 0; i < kMaxProfiles; i++ )
	{
		MkOv( m_pickRow[i], m_pickText[i], 278, 144 + i * 40, 468, 36, Button(), ButtonFocus(), false );
		m_pickRow[i].eTextAlignment = QM_LEFT;
		m_pickRow[i].onReleased = CEventCallback( CbPick, (void *)(intptr_t)i );
	}
	MkOv( m_pickCancel, "Cancel", 626, 556, 120, 34, Button(), ButtonFocus(), false );
	m_pickCancel.onReleased = CbPickCancel;
	MkOv( m_cfPanel, "", 112, 196, 800, 318, PackRGBA( 26, 30, 26, 255 ), PackRGBA( 26, 30, 26, 255 ), true );
	MkOv( m_cfTitle, m_cfTitleText, 128, 206, 768, 34, 0, 0, true );
	m_cfTitle.eTextAlignment = QM_LEFT;
	m_cfTitle.colorBase = Amber();
	for( int i = 0; i < 6; i++ )
	{
		MkOv( m_cfLine[i], m_cfText[i], 128, 252 + ( i / 2 ) * 58 + ( i % 2 ) * 24, 768, 22, 0, 0, true );
		m_cfLine[i].eTextAlignment = QM_LEFT;
		m_cfLine[i].colorBase = i % 2 ? Dim() : Text();
	}
	MkOv( m_cfYes, "Yes", 620, 464, 120, 36, Button(), ButtonFocus(), false );
	MkOv( m_cfNo, "No", 756, 464, 120, 36, Button(), ButtonFocus(), false );
	m_cfYes.onReleased = CbYes;
	m_cfNo.onReleased = CbNo;

	m_confirm.Link( this );
	m_alert.Link( this );
	m_confirm.onPositive = VoidCb( &CTFLoadoutMenu::OnDeleteYes );

	AddItem( m_title ); AddItem( m_profLabel ); AddItem( m_profPrev ); AddItem( m_profNext ); AddItem( m_btnNew ); AddItem( m_btnRename ); AddItem( m_btnDelete ); AddItem( m_btnBack );
	AddItem( m_leftPanel ); AddItem( m_rightPanel ); AddItem( m_leftHint );
	for( int i = 0; i < kLoadouts; i++ ) AddItem( m_tab[i] );
	AddItem( m_noProfile ); AddItem( m_btnCreate );
	for( int s = 0; s < kSlotCount; s++ ) { AddItem( m_rowBg[s] ); AddItem( m_rowKind[s] ); AddItem( m_rowName[s] ); AddItem( m_rowRemove[s] ); }
	for( int f = 0; f < kFilterCount; f++ ) AddItem( m_filterBtn[f] );
	for( int g = 0; g < 2; g++ ) { AddItem( m_cntMinus[g] ); AddItem( m_cntPlus[g] ); }
	for( int s = 0; s < kSlotCount; s++ ) AddItem( m_rowCost[s] );
	AddItem( m_barTrack ); AddItem( m_barFill ); AddItem( m_barText );
	for( int i = 0; i < kVisibleCards; i++ ) { AddItem( m_card[i] ); AddItem( m_cardKind[i] ); AddItem( m_cardCost[i] ); AddItem( m_cardMark[i] ); AddItem( m_cardWarn[i] ); }
	for( int i = 0; i < kVisibleCards; i++ ) { AddItem( m_packMinus[i] ); AddItem( m_packPlus[i] ); AddItem( m_cardVar[i] ); }
	AddItem( m_scrollTrack ); AddItem( m_scrollThumb );
	AddItem( m_emptyNote ); AddItem( m_readOnlyNote );
	AddItem( m_editLabel ); AddItem( m_editField ); AddItem( m_editOk ); AddItem( m_editCancel ); AddItem( m_editMsg );
	AddItem( m_statusLine );
	AddItem( m_inUseLine ); AddItem( m_stateLine ); AddItem( m_btnUse ); AddItem( m_useHint );
	AddItem( m_btnChange ); AddItem( m_changeHint );
	AddItem( m_ovBack ); AddItem( m_pickPanel ); AddItem( m_pickTitle );
	for( int i = 0; i < kMaxProfiles; i++ ) AddItem( m_pickRow[i] );
	AddItem( m_pickCancel );
	AddItem( m_cfPanel ); AddItem( m_cfTitle );
	for( int i = 0; i < 6; i++ ) AddItem( m_cfLine[i] );
	AddItem( m_cfYes ); AddItem( m_cfNo );
}

void CTFLoadoutMenu::_VidInit()
{
	if( m_renderWorldOwned && !InGameNow())
		RestoreRenderWorld();	// a disconnect while the screen was open
	// the layout is 1024 wide: centre it on a wider window (the items are moved by the change of the shift)
	int shift = ( uiStatic.width - 1024 ) / 2;
	if( shift < 0 )
		shift = 0;
	for( int i = 0; i < ItemCount(); i++ )
		GetItemByIndex( i )->pos.x += shift - m_shift;
	m_shift = shift;
	// the slot titles and weapon names use their own, about 15 % smaller font (the menu has only the three fixed sizes); the menu deletes every font when the
	// window scale changes, so the handle is checked and the font is built again when it is gone or built for another scale
	const int tall = (int)( st::kRowCharHeight * uiStatic.scaleY );
	if( !g_FontMgr->GetIFontFromHandle( m_rowFont ) || m_rowFontTall != tall )
	{
		m_rowFont = CFontBuilder( "Trebuchet MS", tall, 500 ).Create();
		m_rowFontTall = tall;
	}
	const int smallTall = (int)( kSmallChar * uiStatic.scaleY );
	if( !g_FontMgr->GetIFontFromHandle( m_smallFont ) || m_smallFontTall != smallTall )
	{
		m_smallFont = CFontBuilder( "Trebuchet MS", smallTall, 500 ).Create();
		m_smallFontTall = smallTall;
	}
	for( int s = 0; s < kSlotCount; s++ )
	{
		m_rowKind[s].font = m_rowFont;
		m_rowName[s].font = m_rowFont;
		m_rowCost[s].font = m_rowFont;
	}
	for( int s = (int)Slot::Primary; s <= (int)Slot::Secondary; s++ )	// P15cu.8: "M4A1 - 2 spare magazines + 120 rounds" needs the smaller font
	{
		m_rowName[s].font = m_smallFont;
		m_rowName[s].charSize = kSmallChar + 1;
	}
	for( int f = 0; f < kFilterCount; f++ )	// P15bv.2: six tabs: the smaller font keeps "Secondary" and "Equipment" whole
	{
		m_filterBtn[f].font = m_rowFont;
		m_filterBtn[f].charSize = st::kRowCharHeight;
	}
	for( int i = 0; i < st::kVisibleCards; i++ )
	{
		m_cardVar[i].font = m_smallFont;	// the 66-unit button keeps "Variants" whole at the smallest window
		m_cardVar[i].charSize = kSmallChar + 1;
	}
	m_useHint.font = m_rowFont;
	m_changeHint.font = m_rowFont;
	m_changeHint.charSize = st::kRowCharHeight;
	m_pickTitle.font = m_rowFont;
	m_cfTitle.font = m_rowFont;
	for( int i = 0; i < kMaxProfiles; i++ )
		m_pickRow[i].font = m_rowFont;
	for( int i = 0; i < 6; i++ )
		m_cfLine[i].font = m_smallFont;
	m_stateLine.font = m_rowFont;
	m_stateLine.charSize = st::kRowCharHeight;
	Refresh();
}

void CTFLoadoutMenu::SetStatus( const char *text, bool warn )
{
	snprintf( m_status, sizeof( m_status ), "%s", text );
	m_statusWarn = warn;
	snprintf( m_statusText, sizeof( m_statusText ), "%s", text );
	m_statusLine.colorBase = warn ? st::Warn() : st::Text();
}

const Profile *CTFLoadoutMenu::Selected( void ) const
{
	if( m_mode == Mode::InGame )	// P15da.2 (AC3): the profile the server registered, not the one the file says now
	{
		if( m_viewLocked )
			return &m_lockedView;
		return m_viewIndex >= 0 && m_viewIndex < (int)m_store.profiles.size() ? &m_store.profiles[m_viewIndex] : nullptr;
	}
	return m_store.selectedProfile >= 0 && m_store.selectedProfile < (int)m_store.profiles.size() ? &m_store.profiles[m_store.selectedProfile] : nullptr;
}

void CTFLoadoutMenu::PushWire( void )
{
	// the client reads the file once at its own start; a menu change reaches a running connection and the next connect through this cvar
	const Profile *p = Selected();
	EngFuncs::CvarSetString( kUserInfoKey, m_mode == Mode::InGame ? ( p ? WireForLoadout( *p, p->selectedLoadout ).c_str() : "" ) : WireForSelected( m_store ).c_str());
}

// P15da.2 (AC3, AC13, L12): in a game the screen shows the profile of the registered set: the first saved profile with the same 3 loadouts (matched by tag, never by name);
// with no match a read-only profile rebuilt from the 3 wires the server sent; before any answer (or on a server that never answers) the file's selected profile, as before.
void CTFLoadoutMenu::RecomputeView( void )
{
	m_viewLocked = false;
	m_viewIndex = m_store.selectedProfile;
	if( m_mode != Mode::InGame )
		return;
	if( m_prof.phase == tf_loadout_lock::Phase::Unsupported || m_prof.phase == tf_loadout_lock::Phase::Waiting || !( m_prof.flags & tf_loadout_lock::kFlagHasSet ))
		return;
	tf_loadout_lock::ProfileSet set;
	tf_loadout_lock::Clear( set );
	for( int i = 0; i < 3; i++ )
	{
		char name[32];
		snprintf( name, sizeof( name ), "tf_loadout_profile_w%d", i + 1 );
		snprintf( set.wire[i], sizeof( set.wire[i] ), "%s", EngFuncs::GetCvarString( name ));
	}
	set.selected = atoi( EngFuncs::GetCvarString( "tf_loadout_profile_sel" ));
	if( set.selected < 0 || set.selected > 2 )
		set.selected = 0;
	if( tf_loadout_lock::SetIsEmpty( set ))
	{
		m_viewIndex = -1;	// he registered with no profile
		return;
	}
	const int idx = tf_loadout_lock::FindViewProfile( m_store, tf_loadout_lock::SetTag( set ));
	if( idx >= 0 )
	{
		m_viewIndex = idx;
		return;
	}
	m_viewIndex = -1;
	m_viewLocked = true;
	m_lockedView = tf_loadout_lock::ProfileFromWires( set );
}

void CTFLoadoutMenu::ReloadFile( void )
{
	m_store = Store();
	m_unreadable = false;
	m_haveDir = Directory( m_dir );
	if( !m_haveDir )
	{
		SetStatus( "No folder for your loadouts could be found; changes are kept only until you quit", true );
		RecomputeView();
		return;
	}
	const LoadReport rep = LoadFile( m_dir, m_store );
	switch( rep.result )
	{
	case LoadResult::Ok:
		if( rep.droppedProfiles > 0 )
		{
			char b[96];
			snprintf( b, sizeof( b ), "%d saved profile(s) could not be used and were left out", rep.droppedProfiles );
			SetStatus( b, true );
		}
		if( rep.convertedMags > 0 )	// P15cu.7: the old extra magazines became ammo packs: save the file in the new form at once
		{
			const SaveResult sr = SaveFile( m_dir, m_store, false, nullptr );
			Con_DPrintf( "TFLOADOUT profile converted mags=%d saved=%d\n", rep.convertedMags, sr == SaveResult::Ok ? 1 : 0 );
		}
		break;
	case LoadResult::Missing:
		break;	// a first start: no profile, nothing to say
	default:
		m_unreadable = true;
		m_unreadableWhy = rep.detail;
		{
			char b[200];
			snprintf( b, sizeof( b ), "Your saved loadouts could not be read (%s). The file was not changed.", rep.detail.c_str());
			SetStatus( b, true );
		}
		break;
	}
	RecomputeView();
	PushWire();
}

void CTFLoadoutMenu::Save( void )
{
	if( !m_haveDir )
	{
		SetStatus( "Could not save: no folder for your loadouts", true );
		PushWire();
		return;
	}
	std::string kept;
	const SaveResult r = SaveFile( m_dir, m_store, m_unreadable, &kept );
	if( r != SaveResult::Ok )
	{
		char b[260];
		snprintf( b, sizeof( b ), "Could not save: %s", m_dir.c_str());
		SetStatus( b, true );
	}
	else if( m_unreadable )
	{
		m_unreadable = false;
		const size_t cut = kept.find_last_of( "\\/" );
		char b[260];
		snprintf( b, sizeof( b ), "Saved. Your old file was kept as %s", kept.empty() ? "(not kept)" : kept.c_str() + ( cut == std::string::npos ? 0 : cut + 1 ));
		SetStatus( b );
	}
	else
		SetStatus( "Saved" );
	PushWire();
}

void CTFLoadoutMenu::Show()
{
	SetStatus( "" );
	m_mode = InGameNow() ? Mode::InGame : Mode::PreJoin;
	m_prof = tf_loadout_lock::ParseUiState( EngFuncs::GetCvarString( "tf_loadout_profile_state" ));
	m_changeNote[0] = 0;
	CloseOverlays();
	ReloadFile();
	if( m_mode == Mode::PreJoin && !g_fromCreate )
		EngFuncs::CvarSetString( tf_vip_rules::kBanCvar, "" );	// P15ba.4: the main menu knows no map: nothing is marked
	g_fromCreate = false;
	m_state = ParseState( EngFuncs::GetCvarString( "tf_loadout_state" ));
	if( m_mode == Mode::InGame )
		EngFuncs::ClientCmd( false, "tf_loadout_status\n" );	// the server answers with its verdict now (the push only happens when it changes)
	else
		m_hadProfile = false;
	m_edit = Edit::None;
	m_filter = Filter::All;
	m_scrollRow = 0;
	m_dragging = false;
	m_closeOnAppliedSeq = -1;
	if( m_mode == Mode::InGame && !m_renderWorldOwned )
	{
		// P15az.3: draw the game behind the screen (the engine draws no world under a menu unless ui_renderworld is set); Hide puts the user's value back
		snprintf( m_renderWorldSaved, sizeof( m_renderWorldSaved ), "%s", EngFuncs::GetCvarString( "ui_renderworld" ));
		EngFuncs::CvarSetString( "ui_renderworld", "1" );
		m_renderWorldOwned = true;
		EngFuncs::CvarSetString( "tf_loadout_screen_open", "1" );	// P15da.3: the HUD scoreboard and the floating chat lines stay hidden behind the screen
	}
	ApplyLook();
	CMenuFramework::Show();
	Refresh();
	if( m_unreadable && !m_unreadableShown )
	{
		m_unreadableShown = true;
		snprintf( m_alertText, sizeof( m_alertText ), "Your saved loadouts could not be read (%s).\nThe file was not changed. You start with no profile.", m_unreadableWhy.c_str());
		m_alert.SetMessage( m_alertText );
		m_alert.Show();
	}
	if( !m_unreadable )
		m_unreadableShown = false;
}

void CTFLoadoutMenu::RestoreRenderWorld( void )
{
	if( !m_renderWorldOwned )
		return;
	EngFuncs::CvarSetString( "ui_renderworld", m_renderWorldSaved );
	EngFuncs::CvarSetString( "tf_loadout_screen_open", "0" );
	m_renderWorldOwned = false;
	m_closeOnAppliedSeq = -1;
}

void CTFLoadoutMenu::Hide()
{
	CloseOverlays();
	RestoreRenderWorld();
	CMenuFramework::Hide();
}

void CTFLoadoutMenu::ApplyLook( void )
{
	for( const Filled &f : m_filled )
		f.item->SetBackground( Look( f.color ), Look( f.focus ));
}

void CTFLoadoutMenu::Acknowledge( void )
{
	m_alert.Hide();
}

void CTFLoadoutMenu::Close( void )
{
	Hide();
}

bool CTFLoadoutMenu::KeyDown( int key )
{
	if( m_mode == Mode::InGame && m_overlay != Overlay::None )	// P15da.2: a list or a box is open: Esc backs out of it (nothing sent), the B binding closes the screen, the mouse works, every other key is swallowed
	{
		if( UI::Key::IsEscape( key ))
		{
			if( m_overlay == Overlay::Confirm )
				OnChangeNo();
			else
				OnChangeCancel();
			return true;
		}
		const char *bound = EngFuncs::KEY_GetBinding( key );
		if( bound && !stricmp( bound, "tf_loadout_menu" ))
		{
			Close();
			return true;
		}
		if( key < K_MWHEELUP )
			return true;
		return CMenuFramework::KeyDown( key );
	}
	if( m_edit == Edit::None )
	{
		// P15az.3: 1, 2, 3 (and the keypad twins) pick a loadout; the screen owns the digits, so the slot binds behind it do not fire
		const int tab = TabForKey( key, K_KP_END, K_KP_DOWNARROW, K_KP_PGDN );
		if( tab >= 0 )
			return OnTabKey( tab );
	}
	if( m_mode == Mode::InGame && m_edit == Edit::None )
	{
		// the key bound to tf_loadout_menu (B by default) closes the screen it opened
		const char *bound = EngFuncs::KEY_GetBinding( key );
		if( bound && !stricmp( bound, "tf_loadout_menu" ))
		{
			Close();
			return true;
		}
	}
	if(( key == K_MWHEELDOWN || key == K_MWHEELUP ) && m_mode == Mode::PreJoin && m_edit == Edit::None )
	{
		// P15bv.1: the wheel over the right panel scrolls the catalogue by one row per notch
		const Point pp = m_rightPanel.GetRenderPosition();
		const Size ps = m_rightPanel.GetRenderSize();
		if( uiStatic.cursorX >= pp.x && uiStatic.cursorX <= pp.x + ps.w && uiStatic.cursorY >= pp.y && uiStatic.cursorY <= pp.y + ps.h )
		{
			OnScroll( key == K_MWHEELDOWN ? 1 : -1 );
			return true;
		}
	}
	if( UI::Key::IsEscape( key ) && m_edit != Edit::None )
	{
		OnNameCancel();
		return true;
	}
	if( UI::Key::IsEnter( key ) && m_edit != Edit::None )
	{
		OnNameOk();
		return true;
	}
	return CMenuFramework::KeyDown( key );
}

bool CTFLoadoutMenu::OnTabKey( int tab )
{
	const KeyAction act = ActionForTabKey( m_mode == Mode::InGame, Selected() != nullptr, tab, m_inUse );
	Con_DPrintf( "TFMENU loadout key tab=%d action=%s\n", tab + 1, KeyActionName( act ));
	switch( act )
	{
	case KeyAction::SelectOnly:
		OnTab( tab );
		break;
	case KeyAction::Close:
		if( OnTab( tab ))
			Close();
		break;
	case KeyAction::Apply:
		if( OnTab( tab ) && OnUseNow())
		{
			m_closeOnAppliedSeq = m_state.sequence;
			m_keyApplyAt = uiStatic.realTime;
		}
		break;
	default:
		break;
	}
	return true;
}

void CTFLoadoutMenu::Draw()
{
	if( m_renderWorldOwned && !InGameNow())
	{
		RestoreRenderWorld();	// disconnected while open: the screen goes back to the pre-join look
		m_mode = Mode::PreJoin;
		ApplyLook();
		Refresh();
	}
	PollState();
	PollDrag();
	CMenuFramework::Draw();
}

void CTFLoadoutMenu::PollState( void )
{
	if( m_mode != Mode::InGame )
		return;
	if( m_closeOnAppliedSeq >= 0 && uiStatic.realTime - m_keyApplyAt > 1000 )
	{
		Close();	// P15az.3: no answer within a second of the key: the game goes on (a refusal is also printed by the server)
		return;
	}
	{
		const tf_loadout_lock::UiState ps = tf_loadout_lock::ParseUiState( EngFuncs::GetCvarString( "tf_loadout_profile_state" ));
		if( ps.seq != m_prof.seq || ps.mapSeq != m_prof.mapSeq )
			OnProfileState( ps );
	}
	const UiState s = ParseState( EngFuncs::GetCvarString( "tf_loadout_state" ));
	if( s.sequence == m_state.sequence && s.verdict == m_state.verdict && s.event == m_state.event && s.tag == m_state.tag )
		return;
	const bool news = s.sequence != m_state.sequence;
	m_state = s;
	RefreshState();
	if( news && s.event == (int)Event::Applied )
	{
		SetStatus( "Loadout changed" );
		if( m_closeOnAppliedSeq >= 0 )
			Close();	// P15az.3: the key asked for it and the server did it
	}
	else if( news && s.event == (int)Event::Refused )
	{
		m_closeOnAppliedSeq = -1;
		char b[200];
		snprintf( b, sizeof( b ), "%s. The chosen loadout will be used at your next spawn.", UiStatusLine( s ));
		SetStatus( b, true );
	}
}

bool CTFLoadoutMenu::UseNowEnabled( void ) const
{
	const Profile *p = Selected();
	return m_mode == Mode::InGame && p && UiCanApply( m_state ) && p->selectedLoadout != m_inUse;
}

// the lines under the rows (in game only): the loadout in use, the server's verdict, Use now and a hint
void CTFLoadoutMenu::RefreshState( void )
{
	const bool in = m_mode == Mode::InGame;
	const Profile *p = Selected();
	if( in && p )
		m_hadProfile = true;

	// which tab is in use: the server tells the tag of the wire it equipped; the tab whose wire has that tag is it
	m_inUse = -1;
	if( in && p && m_state.tag )
	{
		for( int l = 0; l < kLoadouts && m_inUse < 0; l++ )
			if( (int)WireTag( WireForLoadout( *p, l ).c_str()) == m_state.tag )
				m_inUse = l;
	}
	if( m_inUse >= 0 )
		snprintf( m_inUseText, sizeof( m_inUseText ), "In use now: Loadout %d", m_inUse + 1 );
	else
		snprintf( m_inUseText, sizeof( m_inUseText ), "In use now: not known" );
	for( int i = 0; i < kLoadouts; i++ )
	{
		const bool on = p && p->selectedLoadout == i;
		const bool used = in && i == m_inUse;
		m_tab[i].SetBackground( Look( on ? st::TabOn() : ( used ? st::CellInLoadout() : st::Button() )), Look( on ? st::TabOn() : ( used ? st::CellInLoadout() : st::ButtonFocus() )));
	}

	const char *line = UiStatusLine( m_state );
	unsigned int color = st::Warn();
	m_hintText[0] = 0;
	const bool chosenDiffers = p && p->selectedLoadout != m_inUse;
	if( in && !p && m_hadProfile )
	{
		line = "Your profile was deleted. Your weapons are kept.";
	}
	else if( m_state.verdict < 0 )
		color = st::Dim();
	else if( m_state.event == (int)Event::Applied )
	{
		color = st::Good();
		snprintf( m_hintText, sizeof( m_hintText ), "Your weapons were replaced by this loadout." );
	}
	else if( UiCanApply( m_state ))
	{
		color = st::Good();
		if( chosenDiffers )
			snprintf( m_hintText, sizeof( m_hintText ), "Use now gives you the chosen loadout at once.\nYour weapons are replaced, not dropped." );
		else
			snprintf( m_hintText, sizeof( m_hintText ), "This loadout is in use.\nChoose another one to change." );
	}
	else if( chosenDiffers )
		snprintf( m_hintText, sizeof( m_hintText ), "The chosen loadout will be used\nat your next spawn." );
	snprintf( m_stateText, sizeof( m_stateText ), "%s", line );
	m_stateLine.colorBase = color;

	const bool show = in && p;
	m_inUseLine.SetVisibility( show );
	m_stateLine.SetVisibility( in );
	m_btnUse.SetVisibility( show );
	m_btnUse.SetGrayed( !UseNowEnabled());
	m_btnUse.colorBase = UseNowEnabled() ? st::Text() : st::Dim();	// P15db.6: a greyed button stays readable
	m_useHint.SetVisibility( show );
}

void CTFLoadoutMenu::Refresh( void )
{
	const bool pre = m_mode == Mode::PreJoin;
	const Profile *p = Selected();
	const bool editing = m_edit != Edit::None;

	// top bar
	if( p )
	{
		char shown[48];
		FitText( p->name.c_str(), pre ? 26 : 40, shown, sizeof( shown ));
		if( m_viewLocked && !pre )
			snprintf( m_profText, sizeof( m_profText ), "%s", shown );	// "Previous profile (locked on this map)" reads whole
		else
			snprintf( m_profText, sizeof( m_profText ), "Profile: %s", shown );
	}
	else
		snprintf( m_profText, sizeof( m_profText ), "No profile" );
	{
		// P15da.2: in a game the name has the room of the hidden < > buttons (the Change button sits at 664)
		m_profLabel.pos.x = ( pre ? 300 : 262 ) + m_shift;
		m_profLabel.size.w = pre ? 250 : 394;
		m_profLabel.CalcPosition();
		m_profLabel.CalcSizes();
	}
	m_profPrev.SetVisibility( pre && m_store.profiles.size() > 1 );
	m_profNext.SetVisibility( pre && m_store.profiles.size() > 1 );
	m_btnNew.SetVisibility( pre );
	m_btnRename.SetVisibility( pre && p );
	m_btnDelete.SetVisibility( pre && p );
	RefreshChange();
	m_editLabel.SetVisibility( editing );
	m_editField.SetVisibility( editing );
	m_editOk.SetVisibility( editing );
	m_editCancel.SetVisibility( editing );
	m_editMsg.SetVisibility( editing );

	// left panel
	m_leftHint.SetVisibility( pre && p );
	for( int i = 0; i < kLoadouts; i++ )
	{
		m_tab[i].SetVisibility( p != nullptr );
		const bool on = p && p->selectedLoadout == i;
		m_tab[i].SetBackground( Look( on ? st::TabOn() : st::Button()), Look( on ? st::TabOn() : st::ButtonFocus()));
		m_tab[i].colorBase = on ? PackRGBA( 20, 20, 20, 255 ) : st::Text();
	}
	snprintf( m_noProfileText, sizeof( m_noProfileText ), pre ? "Create a profile to start.\nWithout one you play with the knife only." : "No profile.\nYou play with the knife only." );
	m_noProfile.SetVisibility( !p );
	m_btnCreate.SetVisibility( !p && pre );
	for( int s = 0; s < kSlotCount; s++ )
	{
		const std::string &stored = p ? p->loadouts[p->selectedLoadout].slot[s] : std::string();
		const bool filled = p && !stored.empty();
		const Choice *c = filled ? FindByClassname( stored.c_str()) : nullptr;
		const int maxc = s < 3 ? 34 : s == (int)Slot::Armor ? 16 : 17;
		if( !filled )
			snprintf( m_rowText[s], sizeof( m_rowText[s] ), "Empty" );
		else if( c && IsGrenadeSlot( (Slot)s ))	// P15bv.4: "M61 x3"
		{
			const int cnt = p->loadouts[p->selectedLoadout].count[s] > 0 ? p->loadouts[p->selectedLoadout].count[s] : kDefaultGrenadeCount;
			char b[80];
			snprintf( b, sizeof( b ), "%s x%d", c->displayName, cnt );
			FitText( b, 12, m_rowText[s], sizeof( m_rowText[s] ));
		}
		else if( c && ( s == (int)Slot::Primary || s == (int)Slot::Secondary ) && tf_magazines::Find( c->classname ))	// P15cu.8: "M4A1 - 2 spare magazines + 60 rounds"
		{
			const int type = tf_ammo_packs::TypeOfGun( c->classname );
			const int other = s == (int)Slot::Primary ? (int)Slot::Secondary : (int)Slot::Primary;
			char b[96];
			// P15cz.7 (R8): the real spare in rounds where the floor raises it, the type's total marked shared when both guns use it
			const tf_ammo_packs::GunRowSpareInfo sp = tf_ammo_packs::GunRowSpare( c->classname, p->loadouts[p->selectedLoadout].slot[other].c_str());
			// P15db.3 (AC9): "M4A1 (Long range) - 2 spare magazines ...": the variant name in brackets; a long name is cut so the spare text stays whole
			const std::string lbl = SlotLabelWithVariant( p->loadouts[p->selectedLoadout], (Slot)s );
			const int packRounds = tf_ammo_packs::RoundsFor( type, p->loadouts[p->selectedLoadout].packs[type >= 0 ? type : 0] );
			tf_ammo_packs::GunRowSpareText( lbl.c_str(), sp, packRounds, b, sizeof( b ));
			if( (int)strlen( b ) > 50 && lbl.size() > 12 )
			{
				char cut[64];
				const int keep = (int)lbl.size() - ( (int)strlen( b ) - 50 );
				FitText( lbl.c_str(), keep < 12 ? 12 : keep, cut, sizeof( cut ));
				tf_ammo_packs::GunRowSpareText( cut, sp, packRounds, b, sizeof( b ));
			}
			FitText( b, 50, m_rowText[s], sizeof( m_rowText[s] ));
			}
			else if( c )
			{
				const std::string lbl = ( s == (int)Slot::Primary || s == (int)Slot::Secondary ) ? SlotLabelWithVariant( p->loadouts[p->selectedLoadout], (Slot)s ) : std::string( c->displayName );
				FitText( lbl.c_str(), maxc, m_rowText[s], sizeof( m_rowText[s] ));
			}
		else
		{
			char b[80];
			snprintf( b, sizeof( b ), "Unknown: %s", stored.c_str());
			FitText( b, maxc, m_rowText[s], sizeof( m_rowText[s] ));
		}
		m_rowName[s].colorBase = filled ? ( c ? st::Text() : st::Warn() ) : st::Dim();
		m_rowBg[s].SetVisibility( p != nullptr );
		m_rowKind[s].SetVisibility( p != nullptr );
		m_rowName[s].SetVisibility( p != nullptr );
		if( IsGrenadeSlot( (Slot)s ))	// P15bv.4: "-" and "+" (pre-join, filled), greyed at 1 and at the cap
		{
			const int g = s == (int)Slot::Explosive ? 0 : 1;
			const int cnt = filled ? ( p->loadouts[p->selectedLoadout].count[s] > 0 ? p->loadouts[p->selectedLoadout].count[s] : kDefaultGrenadeCount ) : 0;
			m_cntMinus[g].SetVisibility( pre && filled );
			m_cntPlus[g].SetVisibility( pre && filled );
			m_cntMinus[g].colorBase = cnt > 1 ? st::Text() : st::Dim();
			m_cntPlus[g].colorBase = cnt < kMaxGrenadeCount ? st::Text() : st::Dim();
		}
		// P15bv.5: the points of this slot (a grenade slot: its total, cost x count); nothing for an empty slot, "0 pts" for the knife
		m_rowCostText[s][0] = 0;
		if( filled && c )
			snprintf( m_rowCostText[s], sizeof( m_rowCostText[s] ), "%d pts", SlotCostOf( p->loadouts[p->selectedLoadout], (Slot)s ));
		m_rowCost[s].SetVisibility( p != nullptr && filled && c );
		m_rowRemove[s].SetVisibility( pre && filled && s != (int)Slot::Melee );	// P15as.3: a loadout always has a melee weapon, no Remove for it
	}

	// P15bv.5: the points bar of the selected loadout (also in a game)
	{
		const int cost = p ? LoadoutCost( p->loadouts[p->selectedLoadout] ) : 0;
		m_pointsLeft = kBudget - cost;
		m_barLow = BarIsLow( m_pointsLeft );
		m_barFillW = BarFill( m_pointsLeft, st::kRowW );
		if( m_pointsLeft >= 0 )
			snprintf( m_barLabel, sizeof( m_barLabel ), m_pointsLeft == 1 ? "%d point left" : "%d points left", m_pointsLeft );
		else
			snprintf( m_barLabel, sizeof( m_barLabel ), "%d points over", -m_pointsLeft );
		m_barTrack.SetVisibility( p != nullptr );
		m_barFill.SetVisibility( p != nullptr && m_barFillW > 0 );
		m_barText.SetVisibility( p != nullptr );
		m_barFill.size.w = m_barFillW > 0 ? m_barFillW : 1;
		m_barFill.CalcSizes();
		m_barFill.SetBackground( Look( m_barLow ? st::Warn() : st::Good()), Look( m_barLow ? st::Warn() : st::Good()));
		m_barText.colorBase = m_barLow ? st::Warn() : st::Text();	// red text too when low or over (the fill alone is invisible at 0 and over budget)
	}

	RefreshState();

	// right panel
	m_readOnlyNote.SetVisibility( !pre );
	for( int f = 0; f < kFilterCount; f++ )
	{
		m_filterBtn[f].SetVisibility( pre );
		const bool on = m_filter == (Filter)f;
		m_filterBtn[f].SetBackground( Look( on ? st::TabOn() : st::Button()), Look( on ? st::TabOn() : st::ButtonFocus()));
		m_filterBtn[f].colorBase = on ? PackRGBA( 20, 20, 20, 255 ) : st::Text();
	}
	const char *banCtx = EngFuncs::GetCvarString( tf_vip_rules::kBanCvar );
	m_banZombie = tf_vip_rules::BanContextIsZombie( banCtx );	// P15ci.1: a Zombie match bans the shield only
	m_banVip = tf_vip_rules::BanContextIsVip( banCtx ) || m_banZombie;
	for( int s = 0; s < kSlotCount; s++ )
	{
		const std::string &stored = p ? p->loadouts[p->selectedLoadout].slot[s] : std::string();
		const Choice *c = stored.empty() ? nullptr : FindByClassname( stored.c_str());
		m_rowBanned[s] = m_banVip && c && tf_vip_rules::BannedChoiceIn( banCtx, *c );
		if( m_rowBanned[s] )	// P15ba.4: the row shows what the server will not give on an as_ map
		{
			char b[80];
			if( m_banZombie )
				snprintf( b, sizeof( b ), "%s - not in Zombie", c->displayName );
			else
				snprintf( b, sizeof( b ), "%s - not on as_%s", c->displayName, s < 3 ? " maps" : "" );
			FitText( b, s < 3 ? 34 : s == (int)Slot::Armor ? 16 : 17, m_rowText[s], sizeof( m_rowText[s] ));
			m_rowName[s].colorBase = st::Warn();
		}
	}
	// P15bv.1: the full filtered list (no cap); the 21 widgets show the window starting at m_scrollRow
	m_filtered.clear();
	for( int i = 0; i < Count() && pre; i++ )
		if( MatchesFilter( At( i ), m_filter ))
			m_filtered.push_back( i );
	if( pre && p && m_filter == Filter::Equipment )	// P15cu.8: after the armour cards, one card per ammo pack type: the loadout's types first (entries -1, -2 ... = display order index)
	{
		const tf_loadout_profile::Loadout *ld = p ? &p->loadouts[p->selectedLoadout] : nullptr;
		tf_ammo_packs::DisplayOrder( ld ? ld->slot[(int)Slot::Primary].c_str() : nullptr, ld ? ld->slot[(int)Slot::Secondary].c_str() : nullptr, m_packOrder );
		for( int t = 0; t < tf_ammo_packs::kTypes; t++ )
			m_filtered.push_back( -( t + 1 ));
	}
	m_scrollRow = ClampScrollRow( m_scrollRow, (int)m_filtered.size(), st::kCardCols, st::kVisibleCardRows );
	m_cardCount = 0;
	for( int k = 0; k < st::kVisibleCards; k++ )
		m_packTypeAt[k] = -1;
	for( int k = 0; k < st::kVisibleCards; k++ )
	{
		const int idx = m_scrollRow * st::kCardCols + k;
		if( idx >= (int)m_filtered.size())
			break;
		m_card[k].colorBase = st::Text();
		m_card[k].SetCharSize( QM_SMALLFONT );
		m_cardKind[k].SetCharSize( QM_SMALLFONT );
		m_cardWarn[k].SetCharSize( QM_SMALLFONT );
		m_cardMark[k].SetCharSize( QM_SMALLFONT );
			m_cardMark[k].font = m_rowFont;
			m_cardMark[k].charSize = st::kRowCharHeight;
		m_warnText[k][0] = 0;
		{
			const int cardY = st::kCardY0 + ( k / st::kCardCols ) * st::kCardStepY;	// a pack card's info line sits 3 units higher, its warning line below it
			m_cardKind[k].pos.y = cardY + ( m_filtered[idx] < 0 ? 21 : 24 );
			m_cardKind[k].CalcPosition();
			m_cardWarn[k].pos.y = cardY + 37;
			m_cardWarn[k].CalcPosition();
		}
		if( m_filtered[idx] < 0 )	// P15cu.8: an ammo pack card
		{
			const int type = m_packOrder[-m_filtered[idx] - 1];
			const tf_ammo_packs::Row &row = tf_ammo_packs::At( type );
			const tf_loadout_profile::Loadout *ld = &p->loadouts[p->selectedLoadout];
			const int n = p ? ld->packs[type] : 0;
			const bool compat = tf_ammo_packs::Compatible( type, ld->slot[(int)Slot::Primary].c_str(), ld->slot[(int)Slot::Secondary].c_str());
			m_cardCount++;
			m_packTypeAt[k] = type;
			m_cardClass[k] = nullptr;
			m_cardOpens[k] = false;
			m_card[k].font = m_rowFont;	// the title in the row font, the info and warning lines in the small font
			m_card[k].charSize = st::kRowCharHeight;
			m_cardKind[k].font = m_smallFont;
			m_cardKind[k].charSize = kSmallChar;
			m_cardWarn[k].font = m_smallFont;
			m_cardWarn[k].charSize = kSmallChar;
			m_cardMark[k].font = m_rowFont;
			m_cardMark[k].charSize = st::kRowCharHeight;
			FitText( row.displayName, 17, m_cardText[k], sizeof( m_cardText[k] ));
			snprintf( m_kindText[k], sizeof( m_kindText[k] ), "%d rounds - %d point", row.rounds, tf_ammo_packs::kPackCost );
			snprintf( m_markText[k], sizeof( m_markText[k] ), "Packs: %d", n );
			if( !compat )
				snprintf( m_warnText[k], sizeof( m_warnText[k] ), "(No gun compatible)" );
			m_cardCostText[k][0] = 0;
			m_cardBanned[k] = false;
			m_cardMark[k].colorBase = st::Amber();
			m_cardWarn[k].colorBase = st::Warn();
			m_card[k].SetBackground( Look( n > 0 ? st::CellInLoadout() : st::Cell()), Look( st::CellFocus()));
			continue;
		}
		const Choice &c = At( m_filtered[idx] );
		m_cardCount++;
		m_cardClass[k] = c.classname;
		FitText( c.displayName, 16, m_cardText[k], sizeof( m_cardText[k] ));	// P15bv.5: 16 characters (Ballistic Shield) never reach the points at the top right
		snprintf( m_kindText[k], sizeof( m_kindText[k] ), "%s", c.slot == Slot::Primary ? "Primary" : c.slot == Slot::Secondary ? "Secondary" : c.slot == Slot::Explosive ? "Explosive" : c.slot == Slot::Flash ? "Flash" : c.slot == Slot::Armor ? "Armor" : "Melee" );
		if( IsGrenadeSlot( c.slot ))
			snprintf( m_kindText[k], sizeof( m_kindText[k] ), "%s - each", c.slot == Slot::Explosive ? "Explosive" : "Flash" );
		// P15bv.5: the points of every catalogue item at the top right (the knife "0"); a grenade card says "each" on its kind line ("Explosive - each")
		snprintf( m_cardCostText[k], sizeof( m_cardCostText[k] ), "%d", c.cost );
		const unsigned marks = p ? LoadoutMarks( *p, c.classname ) : 0;
		m_markText[k][0] = 0;
		if( marks )	// P15db.3 (AC2): "Loadout 1 (Long range), 3": each number followed by its own variant name when it is not Default
		{
			const std::string mk = CardMarkText( *p, c.classname );
			FitText( mk.c_str(), 30, m_markText[k], sizeof( m_markText[k] ));
		}
		m_cardOpens[k] = OpensVariantsPage( c );
		if( strchr( m_markText[k], '(' ))	// P15db.3: "Loadout 1 (Long range), 3" is longer than the card: the small font of the gun rows
		{
			m_cardMark[k].font = m_smallFont;
			m_cardMark[k].charSize = kSmallChar + 1;
		}
		m_cardBanned[k] = m_banVip && tf_vip_rules::BannedChoiceIn( banCtx, c );
		if( m_cardBanned[k] )
			snprintf( m_markText[k], sizeof( m_markText[k] ), "%s", m_banZombie ? "Not in Zombie" : "Not on as_ maps" );	// P15ba.4: a banned weapon cannot be chosen for an as_ map
		m_cardMark[k].colorBase = m_cardBanned[k] ? st::Warn() : st::Amber();
		const bool inSelected = p && ( marks & ( 1u << p->selectedLoadout ));
		m_card[k].SetBackground( Look( inSelected ? st::CellInLoadout() : st::Cell()), Look( st::CellFocus()));
	}
	for( int i = 0; i < st::kVisibleCards; i++ )
	{
		const bool on = i < m_cardCount;
		m_card[i].SetVisibility( on );
		m_cardKind[i].SetVisibility( on );
		m_cardCost[i].SetVisibility( on );
		m_cardMark[i].SetVisibility( on );
		m_cardVar[i].SetVisibility( on && m_cardOpens[i] && m_packTypeAt[i] < 0 );	// P15db.3
		m_cardWarn[i].SetVisibility( on && m_warnText[i][0] );
		const bool pack = on && m_packTypeAt[i] >= 0;	// P15cu.8: "-" and "+" over a pack card, dim at the ends
		const int n = pack && p ? p->loadouts[p->selectedLoadout].packs[m_packTypeAt[i]] : 0;
		m_packMinus[i].SetVisibility( pack );
		m_packPlus[i].SetVisibility( pack );
		m_packMinus[i].colorBase = n > 0 ? st::Text() : st::Dim();
		m_packPlus[i].colorBase = n < tf_ammo_packs::kMaxPacksPerType && m_pointsLeft > 0 ? st::Text() : st::Dim();
	}
	RefreshThumb();
	m_emptyNote.szName = "Nothing to show.";
	m_emptyNote.SetVisibility( pre && m_filtered.empty());
}

int CTFLoadoutMenu::ScrollMax( void ) const
{
	return ScrollMaxRow( (int)m_filtered.size(), st::kCardCols, st::kVisibleCardRows );
}

int CTFLoadoutMenu::CursorLayoutY( void ) const
{
	return (int)( uiStatic.cursorY / uiStatic.scaleY );
}

void CTFLoadoutMenu::RefreshThumb( void )
{
	const ScrollThumb t = ThumbFor( m_scrollRow, (int)m_filtered.size(), st::kCardCols, st::kVisibleCardRows, st::kCardY0, st::kTrackH, st::kMinThumbH );
	const bool show = m_mode == Mode::PreJoin && t.shown;
	if( !show )
		m_dragging = false;
	m_scrollTrack.SetVisibility( show );
	m_scrollThumb.SetVisibility( show );
	if( !show )
		return;
	m_thumbY = t.y;
	m_thumbH = t.h;
	m_scrollThumb.pos.y = t.y;
	m_scrollThumb.size.h = t.h;
	m_scrollThumb.CalcPosition();
	m_scrollThumb.CalcSizes();
}

void CTFLoadoutMenu::PollDrag( void )
{
	if( !m_dragging )
		return;
	if( !EngFuncs::KEY_IsDown( K_MOUSE1 ))
	{
		m_dragging = false;
		return;
	}
	const int row = RowForThumbDrag( CursorLayoutY() - m_dragGrabDy, st::kCardY0, st::kTrackH, m_thumbH, (int)m_filtered.size(), st::kCardCols, st::kVisibleCardRows );
	if( row != m_scrollRow )
	{
		m_scrollRow = row;
		Refresh();
	}
}

void CTFLoadoutMenu::OnTrackClick( void )
{
	const ScrollThumb t = ThumbFor( m_scrollRow, (int)m_filtered.size(), st::kCardCols, st::kVisibleCardRows, st::kCardY0, st::kTrackH, st::kMinThumbH );
	OnScrollTo( RowForTrackClick( m_scrollRow, CursorLayoutY(), t, (int)m_filtered.size(), st::kCardCols, st::kVisibleCardRows ));
}

void CTFLoadoutMenu::OnThumbPress( void )
{
	if( m_mode != Mode::PreJoin )
		return;
	m_dragging = true;
	m_dragGrabDy = CursorLayoutY() - m_thumbY;
}

bool CTFLoadoutMenu::OnScroll( int notches )
{
	if( m_mode != Mode::PreJoin || ScrollMax() == 0 )
		return false;
	return OnScrollTo( ScrollRowAfterWheel( m_scrollRow, notches, (int)m_filtered.size(), st::kCardCols, st::kVisibleCardRows ));
}

bool CTFLoadoutMenu::OnScrollTo( int row )
{
	if( m_mode != Mode::PreJoin )
		return false;
	m_scrollRow = ClampScrollRow( row, (int)m_filtered.size(), st::kCardCols, st::kVisibleCardRows );
	Refresh();
	return true;
}

bool CTFLoadoutMenu::OnCard( const char *classname )
{
	if( m_mode != Mode::PreJoin )
	{
		SetStatus( "Read-only in a game: change your weapons in Multiplayer > Loadouts", true );
		return false;
	}
	if( const Choice *banned = FindByClassname( classname ))
		if( tf_vip_rules::BannedChoiceIn( EngFuncs::GetCvarString( tf_vip_rules::kBanCvar ), *banned ))
		{
			SetStatus( tf_vip_rules::BanContextIsZombie( EngFuncs::GetCvarString( tf_vip_rules::kBanCvar )) ? "Not available in Zombie matches" : "Not available on as_ maps (VIP rounds)", true );	// P15ba.4: the server would not give it; refused before joining
			return false;
		}
	Slot placed;
	int costAfter = 0;
	switch( TryPlace( m_store, Selected() ? Selected()->selectedLoadout : 0, classname, &placed, &costAfter ))
	{
	case PlaceResult::OverBudget:
		{
			// the points that slot may use: the budget minus the rest of the loadout (the item it replaces frees its own points)
			const Choice *want = FindByClassname( classname );
			tf_loadout_profile::Loadout rest = Selected()->loadouts[Selected()->selectedLoadout];
			rest.slot[(int)want->slot].clear();
			rest.count[(int)want->slot] = 0;
			char b[120];
			snprintf( b, sizeof( b ), "Not enough points: %s costs %d, %d left", want->displayName, want->cost, kBudget - LoadoutCost( rest ));
			SetStatus( b, true );
		}
		return false;
	case PlaceResult::NoProfile:
		SetStatus( "Create a profile first", true );
		return false;
	case PlaceResult::NotChoosable:
		SetStatus( "That weapon cannot be put in a loadout", true );
		return false;
	default:
		break;
	}
	Save();
	Refresh();
	return true;
}

void CTFLoadoutMenu::OnCardIndex( int index )
{
	if( index >= 0 && index < m_cardCount )
	{
		if( !m_cardClass[index] )	// P15cu.8: an ammo pack card: its buttons buy and sell
			SetStatus( "A pack is kept whatever your guns: its rounds are carried from the spawn and fill any gun of this type you pick up" );
		else if( m_cardOpens[index] )	// P15db.3 (V1): a gun card opens the gun's Variants page; the card click no longer places it
			OnVariantsOpen( m_cardClass[index] );
		else
			OnCard( m_cardClass[index] );
	}	// bound by Refresh to the item the widget shows
}

bool CTFLoadoutMenu::OnVariantsOpen( const char *classname )
{
	if( m_mode != Mode::PreJoin )
	{
		SetStatus( "Read-only in a game: change your weapons in Multiplayer > Loadouts", true );
		return false;
	}
	const Choice *c = classname ? FindByClassname( classname ) : nullptr;
	if( !c || !OpensVariantsPage( *c ) || !TF_VariantsMenu())
	{
		SetStatus( "That weapon has no variants page", true );
		return false;
	}
	if( tf_vip_rules::BannedChoiceIn( EngFuncs::GetCvarString( tf_vip_rules::kBanCvar ), *c ))
	{
		SetStatus( tf_vip_rules::BanContextIsZombie( EngFuncs::GetCvarString( tf_vip_rules::kBanCvar )) ? "Not available in Zombie matches" : "Not available on as_ maps (VIP rounds)", true );	// P15ba.4: the same refusal as the click had
		return false;
	}
	return TF_VariantsMenu()->Open( this, c->classname );
}

// the page changed the store (Equip, Create, Rename, Delete): save the file, push the wire, show the new rows and cards at once
void CTFLoadoutMenu::VariantsChanged( const char *status, bool warn )
{
	Save();
	if( strncmp( m_status, "Could not", 9 ))	// a failed save keeps its own warning
		SetStatus( status ? status : "", warn );
	Refresh();
}

bool CTFLoadoutMenu::OnRemove( Slot slot )
{
	const Profile *p = Selected();
	if( m_mode != Mode::PreJoin )
	{
		SetStatus( "Read-only in a game: change your weapons in Multiplayer > Loadouts", true );
		return false;
	}
	if( !p || !ClearSlot( m_store, p->selectedLoadout, slot ))
	{
		SetStatus( slot == Slot::Melee ? "A loadout always has a melee weapon" : "Nothing to remove", true );
		return false;
	}
	Save();
	Refresh();
	return true;
}

bool CTFLoadoutMenu::OnGrenadeCount( Slot slot, int delta )
{
	const Profile *p = Selected();
	if( m_mode != Mode::PreJoin )
	{
		SetStatus( "Read-only in a game: change your weapons in Multiplayer > Loadouts", true );
		return false;
	}
	if( !p )
	{
		SetStatus( "Create a profile first", true );
		return false;
	}
	switch( StepGrenadeCount( m_store, p->selectedLoadout, slot, delta ))
	{
	case CountResult::Set:
		break;
	case CountResult::OverBudget:
		{
			const Choice *g = FindByClassname( p->loadouts[p->selectedLoadout].slot[(int)slot].c_str());
			char b[120];
			snprintf( b, sizeof( b ), "Not enough points: one more %s costs %d, %d left", g ? g->displayName : "grenade", g ? g->cost : 0, kBudget - LoadoutCost( p->loadouts[p->selectedLoadout] ));
			SetStatus( b, true );
		}
		return false;
	case CountResult::OutOfRange:
		{
			char b[64];
			snprintf( b, sizeof( b ), delta > 0 ? "At most %d of a grenade" : "At least 1 of a grenade", kMaxGrenadeCount );
			SetStatus( b, true );
		}
		return false;
	case CountResult::Empty:
		SetStatus( "Choose a grenade first", true );
		return false;
	default:
		SetStatus( "Not a grenade slot", true );
		return false;
	}
	Save();
	Refresh();
	return true;
}

bool CTFLoadoutMenu::OnPackStepAt( int slot, int delta )
{
	return slot >= 0 && slot < st::kVisibleCards && m_packTypeAt[slot] >= 0 && OnPackStep( m_packTypeAt[slot], delta );
}

bool CTFLoadoutMenu::OnPackStep( int type, int delta )
{
	const Profile *p = Selected();
	if( m_mode != Mode::PreJoin )
	{
		SetStatus( "Read-only in a game: change your ammunition in Multiplayer > Loadouts", true );
		return false;
	}
	if( !p )
	{
		SetStatus( "Create a profile first", true );
		return false;
	}
	if( type < 0 || type >= tf_ammo_packs::kTypes )
	{
		SetStatus( "Not an ammunition type", true );
		return false;
	}
	const char *name = tf_ammo_packs::At( type ).displayName;
	char b[160];
	switch( StepPacks( m_store, p->selectedLoadout, type, delta ))
	{
	case CountResult::Set:
		break;
	case CountResult::OverBudget:
		snprintf( b, sizeof( b ), "Not enough points: one more %s pack costs %d, %d left", name, tf_ammo_packs::kPackCost, kBudget - LoadoutCost( p->loadouts[p->selectedLoadout] ));
		SetStatus( b, true );
		return false;
	case CountResult::OutOfRange:
		if( delta > 0 )
			snprintf( b, sizeof( b ), "At most %d %s packs", tf_ammo_packs::kMaxPacksPerType, name );
		else
			snprintf( b, sizeof( b ), "No %s packs to give back", name );
		SetStatus( b, true );
		return false;
	default:
		SetStatus( "Not an ammunition type", true );
		return false;
	}
	Save();
	Refresh();
	return true;
}

// P15bv.5: the server's rule on the wire of loadout 0-2 of the selected profile (no profile: usable)
bool CTFLoadoutMenu::LoadoutUsable( int loadout, char *why, int size ) const
{
	const Profile *p = Selected();
	if( why && size > 0 )
		why[0] = 0;
	if( !p || loadout < 0 || loadout >= kLoadouts )
		return true;
	const Validity v = Validate( ParseWire( WireForLoadout( *p, loadout ).c_str(), nullptr ));
	if( v.kind == ValidityKind::Valid )
		return true;
	if( why && size > 0 )
	{
		char t[96];
		ValidityText( v, t, sizeof( t ));
		snprintf( why, size, "Loadout %d is not valid: %s. Fix it outside a game, in Multiplayer > Loadouts", loadout + 1, t );
	}
	return false;
}

bool CTFLoadoutMenu::OnTab( int loadout )
{
	if( m_mode == Mode::InGame && Selected())	// P15bv.5: a loadout the server would refuse is never selected (nor pushed) in a game
	{
		char why[200];
		if( !LoadoutUsable( loadout, why, sizeof( why )))
		{
			SetStatus( why, true );
			return false;
		}
	}
	if( m_mode == Mode::InGame )	// P15da.2: the tab of the profile shown (a saved one keeps the tab in the file, a locked one only here); the file's selected profile is never touched
	{
		Profile *vp = m_viewLocked ? &m_lockedView : ( m_viewIndex >= 0 && m_viewIndex < (int)m_store.profiles.size() ? &m_store.profiles[m_viewIndex] : nullptr );
		if( !vp || loadout < 0 || loadout >= kLoadouts )
		{
			SetStatus( "Create a profile first", true );
			return false;
		}
		vp->selectedLoadout = loadout;
		if( m_viewLocked )
			PushWire();
		else
			Save();
		Refresh();
		return true;
	}
	if( !SelectLoadout( m_store, loadout ))
	{
		SetStatus( "Create a profile first", true );
		return false;
	}
	Save();
	Refresh();
	return true;
}

bool CTFLoadoutMenu::OnUseNow( void )
{
	if( m_mode != Mode::InGame )
		return false;
	if( !Selected())
	{
		SetStatus( "No profile: nothing to use", true );
		return false;
	}
	if( !UseNowEnabled())
	{
		SetStatus( UiCanApply( m_state ) ? "This loadout is already in use" : "Not possible now: it will be used at your next spawn", true );
		return false;
	}
	PushWire();	// the chosen tab's loadout
	{
		char cmd[32];
		snprintf( cmd, sizeof( cmd ), "tf_loadout_apply %d\n", ( Selected() ? Selected()->selectedLoadout : 0 ) + 1 );	// P15co.4: the loadout number for the chat notes
		EngFuncs::ClientCmd( false, cmd );
	}
	SetStatus( "Asked the server..." );
	return true;
}

bool CTFLoadoutMenu::OnFilter( Filter f )
{
	if( m_mode != Mode::PreJoin )
		return false;
	m_filter = f;
	m_scrollRow = 0;	// P15bv.1: a new tab starts at its top
	Refresh();
	return true;
}

bool CTFLoadoutMenu::OnProfileSelect( int index )
{
	if( m_mode != Mode::PreJoin )
	{
		SetStatus( "Read-only in a game: pick the profile in Multiplayer > Loadouts", true );
		return false;
	}
	if( !SelectProfile( m_store, index ))
		return false;
	Save();
	Refresh();
	return true;
}

bool CTFLoadoutMenu::OnProfileNew( const char *name )
{
	if( m_mode != Mode::PreJoin )
	{
		SetStatus( "Read-only in a game: profiles are made in Multiplayer > Loadouts", true );
		return false;
	}
	const NameCheck c = CreateProfile( m_store, name );
	if( c != NameCheck::Ok )
	{
		snprintf( m_editMsgText, sizeof( m_editMsgText ), "%s", NameCheckText( c ));
		SetStatus( NameCheckText( c ), true );
		return false;
	}
	m_edit = Edit::None;
	m_editMsgText[0] = 0;
	Save();
	Refresh();
	return true;
}

bool CTFLoadoutMenu::OnProfileRename( const char *name )
{
	if( m_mode != Mode::PreJoin )
	{
		SetStatus( "Read-only in a game: profiles are changed in Multiplayer > Loadouts", true );
		return false;
	}
	const NameCheck c = m_store.selectedProfile < 0 ? NameCheck::Empty : RenameProfile( m_store, m_store.selectedProfile, name );
	if( c != NameCheck::Ok )
	{
		snprintf( m_editMsgText, sizeof( m_editMsgText ), "%s", NameCheckText( c ));
		SetStatus( NameCheckText( c ), true );
		return false;
	}
	m_edit = Edit::None;
	m_editMsgText[0] = 0;
	Save();
	Refresh();
	return true;
}

bool CTFLoadoutMenu::OnProfileDelete( void )
{
	if( m_mode != Mode::PreJoin )
	{
		SetStatus( "Read-only in a game: profiles are deleted in Multiplayer > Loadouts", true );
		return false;
	}
	if( m_store.selectedProfile < 0 || !DeleteProfile( m_store, m_store.selectedProfile ))
		return false;
	Save();
	Refresh();
	return true;
}

void CTFLoadoutMenu::BeginEdit( Edit e )
{
	if( m_mode != Mode::PreJoin )
		return;
	if( e == Edit::New && m_store.profiles.size() >= (size_t)kMaxProfiles )
	{
		SetStatus( NameCheckText( NameCheck::TooMany ), true );
		return;
	}
	m_edit = e;
	m_editMsgText[0] = 0;
	m_editField.SetBuffer( e == Edit::Rename && Selected() ? Selected()->name.c_str() : "" );
	Refresh();
}

void CTFLoadoutMenu::OnNameOk( void )
{
	if( m_edit == Edit::New )
		OnProfileNew( m_editField.GetBuffer());
	else if( m_edit == Edit::Rename )
		OnProfileRename( m_editField.GetBuffer());
}

void CTFLoadoutMenu::OnNameCancel( void )
{
	m_edit = Edit::None;
	Refresh();
}

void CTFLoadoutMenu::OnDeleteAsk( void )
{
	const Profile *p = Selected();
	if( !p || m_mode != Mode::PreJoin )
		return;
	snprintf( m_confirmText, sizeof( m_confirmText ), "Delete profile %s?", p->name.c_str());
	m_confirm.SetMessage( m_confirmText );
	m_confirm.Show();
}

void CTFLoadoutMenu::OnDeleteYes( void )
{
	OnProfileDelete();
}

// ---- P15da.2: the Change button, the list of profiles, the confirm box

void CTFLoadoutMenu::SetChangeNote( const char *text, bool warn )
{
	snprintf( m_changeNote, sizeof( m_changeNote ), "%s", text ? text : "" );
	m_changeNoteWarn = warn;
}

void CTFLoadoutMenu::CloseOverlays( void )
{
	m_overlay = Overlay::None;
	m_pickIndex = -1;
}

// the button (label, greyed), its hint line (the reason it is greyed, else the last answer) and the list / box widgets
void CTFLoadoutMenu::RefreshChange( void )
{
	const bool in = m_mode == Mode::InGame;
	const tf_loadout_lock::ChangeButton b = tf_loadout_lock::ButtonFor( m_prof );
	snprintf( m_changeLabel, sizeof( m_changeLabel ), "%s", b.label );
	m_btnChange.SetVisibility( in );
	m_btnChange.SetGrayed( b.why != tf_loadout_lock::ButtonWhy::Enabled );
	m_btnChange.colorBase = b.why == tf_loadout_lock::ButtonWhy::Enabled ? st::Text() : st::Dim();
	const char *hint = b.hint[0] ? b.hint : m_changeNote;
	snprintf( m_changeHintText, sizeof( m_changeHintText ), "%s", hint );
	m_changeHint.colorBase = b.hint[0] || m_changeNoteWarn ? st::Warn() : st::Good();
	m_changeHint.SetVisibility( in && hint[0] );

	const bool pick = in && m_overlay == Overlay::Picker, confirm = in && m_overlay == Overlay::Confirm;
	m_ovBack.SetVisibility( pick || confirm );
	m_pickPanel.SetVisibility( pick );
	m_pickTitle.SetVisibility( pick );
	m_pickCancel.SetVisibility( pick );
	const unsigned inUseTag = ( m_prof.flags & tf_loadout_lock::kFlagHasSet ) ? m_prof.tag : 0;
	for( int i = 0; i < kMaxProfiles; i++ )
	{
		const bool has = pick && i < (int)m_store.profiles.size();
		m_pickRow[i].SetVisibility( has );
		if( !has )
			continue;
		const Profile &p = m_store.profiles[i];
		const tf_loadout_lock::PickerRow r = tf_loadout_lock::PickerRowFor( p, i == m_viewIndex ? inUseTag : 0 );	// only the profile shown is "In use"; a twin with the same loadouts is "Same profile" for the server
		char nm[32];
		FitText( p.name.c_str(), 24, nm, sizeof( nm ));
		snprintf( m_pickText[i], sizeof( m_pickText[i] ), r.note[0] ? "%s    (%s)" : "%s", nm, r.note );
		const unsigned base = r.inUse ? st::CellInLoadout() : ( r.pickable ? st::Button() : st::Graphite());
		m_pickRow[i].SetBackground( base, r.pickable ? st::ButtonFocus() : base );
		m_pickRow[i].colorBase = r.pickable ? st::Text() : ( r.inUse ? st::Amber() : st::Dim());
	}
	m_cfPanel.SetVisibility( confirm );
	m_cfTitle.SetVisibility( confirm );
	m_cfYes.SetVisibility( confirm );
	m_cfNo.SetVisibility( confirm );
	for( int i = 0; i < 6; i++ )
		m_cfLine[i].SetVisibility( confirm );
}

void CTFLoadoutMenu::FillConfirm( void )
{
	if( m_pickIndex < 0 || m_pickIndex >= (int)m_store.profiles.size())
		return;
	const Profile &p = m_store.profiles[m_pickIndex];
	char nm[40];
	FitText( p.name.c_str(), 30, nm, sizeof( nm ));
	tf_loadout_lock::ConfirmTitle( nm, m_prof.left, m_cfTitleText, sizeof( m_cfTitleText ));
	for( int l = 0; l < kLoadouts; l++ )
	{
		tf_loadout_lock::PreviewLine( p, l, 0, m_cfText[l * 2], sizeof( m_cfText[0] ));
		tf_loadout_lock::PreviewLine( p, l, 1, m_cfText[l * 2 + 1], sizeof( m_cfText[0] ));
		m_cfLine[l * 2].colorBase = l == p.selectedLoadout ? st::Amber() : st::Text();
		m_cfLine[l * 2 + 1].colorBase = st::Dim();
	}
}

bool CTFLoadoutMenu::OnChangeOpen( void )
{
	if( m_mode != Mode::InGame )
		return false;
	const tf_loadout_lock::ChangeButton b = tf_loadout_lock::ButtonFor( m_prof );
	if( b.why != tf_loadout_lock::ButtonWhy::Enabled )
	{
		SetChangeNote( b.hint, true );
		Refresh();
		return false;
	}
	const Overlay was = m_overlay;
	if( was == Overlay::None )
		ReloadFile();	// the list shows the file as it is now
	m_overlay = Overlay::Picker;
	SetChangeNote( "", false );
	Refresh();
	return true;
}

bool CTFLoadoutMenu::OnChangePick( int index )
{
	if( m_mode != Mode::InGame || m_overlay != Overlay::Picker || index < 0 || index >= (int)m_store.profiles.size())
		return false;
	const unsigned inUseTag = ( m_prof.flags & tf_loadout_lock::kFlagHasSet ) ? m_prof.tag : 0;
	const tf_loadout_lock::PickerRow r = tf_loadout_lock::PickerRowFor( m_store.profiles[index], index == m_viewIndex ? inUseTag : 0 );
	if( r.inUse )
	{
		SetStatus( "That profile is already in use", false );
		return false;	// a pick of it does nothing
	}
	if( !r.pickable )
	{
		SetStatus( r.note, true );
		return false;
	}
	m_pickIndex = index;
	m_overlay = Overlay::Confirm;
	FillConfirm();
	Refresh();
	return true;
}

bool CTFLoadoutMenu::OnChangeYes( void )
{
	if( m_mode != Mode::InGame || m_overlay != Overlay::Confirm || m_pickIndex < 0 || m_pickIndex >= (int)m_store.profiles.size())
		return false;
	const tf_loadout_lock::ChangeButton b = tf_loadout_lock::ButtonFor( m_prof );
	if( b.why != tf_loadout_lock::ButtonWhy::Enabled )	// the answer of another change came first (a second Yes, a map change)
	{
		CloseOverlays();
		SetChangeNote( b.hint, true );
		Refresh();
		return false;
	}
	const unsigned tag = tf_loadout_lock::SetTag( tf_loadout_lock::SetOf( m_store.profiles[m_pickIndex] ));
	char req[64];
	snprintf( req, sizeof( req ), "%d %d %u", atoi( EngFuncs::GetCvarString( "tf_loadout_profile_req" )) + 1, m_pickIndex, tag );
	EngFuncs::CvarSetString( "tf_loadout_profile_req", req );	// the client DLL takes it on its next frame (tf_loadout_profile_change does the same for a typed request)
	m_prof.phase = tf_loadout_lock::Phase::Pending;	// the button waits until the answer (the client's next state replaces this)
	CloseOverlays();
	SetChangeNote( "", false );
	SetStatus( "Asked the server..." );
	Refresh();
	return true;
}

void CTFLoadoutMenu::OnChangeNo( void )
{
	if( m_overlay != Overlay::Confirm )
		return;
	m_overlay = Overlay::Picker;	// back to the list, nothing sent
	m_pickIndex = -1;
	Refresh();
}

void CTFLoadoutMenu::OnChangeCancel( void )
{
	if( m_overlay == Overlay::None )
		return;
	CloseOverlays();
	Refresh();
}

// the client's tf_loadout_profile_state changed: a registration answer, a status push, the answer to our Change, a timeout or a new map
void CTFLoadoutMenu::OnProfileState( const tf_loadout_lock::UiState &s )
{
	using tf_loadout_lock::Phase;
	using tf_loadout_lock::ProfileEvent;
	const tf_loadout_lock::UiState was = m_prof;
	const bool newMap = s.mapSeq != was.mapSeq;
	m_prof = s;
	if( newMap )
		CloseOverlays();	// a list or box never outlives its map
	const bool answered = was.phase == Phase::Pending && s.phase != Phase::Pending && !newMap;
	if( answered && s.event == ProfileEvent::Changed )
		ReloadFile();	// the client saved the file: the accepted profile is the selected one
	else
		RecomputeView();
	if( tf_loadout_lock::ButtonFor( m_prof ).why != tf_loadout_lock::ButtonWhy::Enabled )
		CloseOverlays();
	if( answered )
	{
		if( s.event == ProfileEvent::Changed )
		{
			const Profile *p = Selected();
			char b[120];
			snprintf( b, sizeof( b ), "Profile changed to %s", p ? p->name.c_str() : "" );
			SetChangeNote( b, false );
			SetStatus( b );
		}
		else if( s.event == ProfileEvent::Same )
		{
			SetChangeNote( "Same profile", false );
			SetStatus( "Same profile" );
		}
		else if( s.event == ProfileEvent::Refused )
		{
			SetChangeNote( tf_loadout_lock::RefusalText( s.reason ), true );
			SetStatus( tf_loadout_lock::RefusalText( s.reason ), true );
		}
		else
		{
			SetChangeNote( "No answer from the server; nothing was changed", true );
			SetStatus( "No answer from the server; nothing was changed", true );
		}
	}
	Con_DPrintf( "TFMENU profile-change state phase=%d left=%d event=%s reason=%s flags=%d tag=%u\n", (int)s.phase, s.left, tf_loadout_lock::EventName( s.event ), tf_loadout_lock::RefusalName( s.reason ), s.flags, s.tag );
	Refresh();
}

std::string CTFLoadoutMenu::StateLine( void ) const
{
	std::string warn;
	const Profile *p = Selected();
	std::string s = "TFMENUSTATE mode=" + std::string( m_mode == Mode::PreJoin ? "prejoin" : "ingame" ) + " profiles=" + std::to_string( m_store.profiles.size());
	s += " profile=" + ( p ? p->name : std::string( "none" ));
	if( p )
	{
		s += " tab=" + std::to_string( p->selectedLoadout + 1 ) + " rows=";
		for( int i = 0; i < kSlotCount; i++ )
			s += ( i ? "|" : "" ) + std::string( m_rowText[i] );
		s += " points=" + std::to_string( m_pointsLeft ) + "/" + std::to_string( m_barFillW ) + ( m_barLow ? "/low" : "/ok" ) + " costs=";
		for( int i = 0; i < kSlotCount; i++ )
			s += ( i ? "|" : "" ) + std::string( m_rowCost[i].IsVisible() ? m_rowCostText[i] : "" );
		s += " removeShown=";
		for( int i = 0; i < kSlotCount; i++ )
			s += m_rowRemove[i].IsVisible() ? "1" : "0";
	}
	s += " ban=" + std::string( m_banZombie ? tf_vip_rules::kBanZombie : m_banVip ? tf_vip_rules::kBanVip : "none" );
	for( int i = 0; i < kSlotCount; i++ )
		if( m_rowBanned[i] )
			s += " row-" + std::string( SlotName( (Slot)i )) + "[banned]";
	s += " filter=" + std::string( FilterLabel( m_filter )) + " cards=" + std::to_string( m_filtered.size()) + " visible=" + std::to_string( m_cardCount )
		+ " scroll=" + std::to_string( m_scrollRow ) + "/" + std::to_string( ScrollMax()) + " bar=" + ( m_scrollThumb.IsVisible() ? "1" : "0" );
	if( p )	// P15cu.8: the packs of the selected loadout, the pack cards' order, the types shown with the warning and the buttons shown (one bit per type, table order)
	{
		const tf_loadout_profile::Loadout &ld = p->loadouts[p->selectedLoadout];
		s += " packs=";
		for( int t = 0; t < tf_ammo_packs::kTypes; t++ )
			s += ( t ? "," : "" ) + std::string( tf_ammo_packs::At( t ).ammo ) + ":" + std::to_string( ld.packs[t] );
		s += " order=";
		warn = "";
		if( m_filter == Filter::Equipment && m_mode == Mode::PreJoin )
		{
			for( int t = 0; t < tf_ammo_packs::kTypes; t++ )
			{
				s += ( t ? "," : "" ) + std::string( tf_ammo_packs::At( m_packOrder[t] ).ammo );
				if( !tf_ammo_packs::Compatible( m_packOrder[t], ld.slot[(int)Slot::Primary].c_str(), ld.slot[(int)Slot::Secondary].c_str()))
					warn += ( warn.empty() ? "" : "," ) + std::string( tf_ammo_packs::At( m_packOrder[t] ).ammo );
		}
		}
		std::string bits( tf_ammo_packs::kTypes, '0' );
		for( int k = 0; k < st::kVisibleCards; k++ )
			if( m_packTypeAt[k] >= 0 && m_packPlus[k].IsVisible())
				bits[m_packTypeAt[k]] = '1';
		s += " warn=" + ( warn.empty() ? std::string( "none" ) : warn ) + " packButtons=" + bits;
	}
	for( int idx : m_filtered )	// every filtered item, whatever the scroll position (P15bv.1)
	{
		if( idx < 0 )
			continue;
		const Choice &c = At( idx );
		const unsigned marks = p ? LoadoutMarks( *p, c.classname ) : 0;
		if( m_banVip && tf_vip_rules::BannedChoiceIn( EngFuncs::GetCvarString( tf_vip_rules::kBanCvar ), c ))
			s += std::string( " " ) + c.classname + "[banned]";
		else if( marks )
		{
			s += std::string( " " ) + c.classname + "[Loadout";
			bool first = true;
			for( int l = 0; l < kLoadouts; l++ )
				if( marks & ( 1u << l ))
				{
					s += ( first ? " " : ", " ) + std::to_string( l + 1 );
					first = false;
				}
			s += "]";
		}
	}
	if( p )	// P15db.3: the variant of the Primary and the Secondary of the selected loadout ("" = Default) and the Variants buttons shown
	{
		const tf_loadout_profile::Loadout &vl = p->loadouts[p->selectedLoadout];
		s += " variants=primary:" + vl.variant[0] + ",secondary:" + vl.variant[1];
	}
	{
		int vb = 0;
		for( int k = 0; k < st::kVisibleCards; k++ )
			vb += m_cardVar[k].IsVisible() ? 1 : 0;
		s += " variantButtons=" + std::to_string( vb );
	}
	s += std::string( " catalogueShown=" ) + ( m_card[0].IsVisible() ? "1" : "0" ) + " status=\"" + m_status + "\"";
	if( m_mode == Mode::InGame )
		s += " server=" + std::string( m_state.verdict < 0 ? "waiting" : VerdictName( (Verdict)m_state.verdict )) + " event=" + std::to_string( m_state.event ) + " inuse=" + std::to_string( m_inUse + 1 )
			+ " useNow=" + ( UseNowEnabled() ? "1" : "0" ) + " line=\"" + m_stateText + "\" hint=\"" + m_hintText + "\"";
	if( m_mode == Mode::InGame )	// P15da.2: the profile shown, the changes left, the Change button and the open list / box
		s += " profile-view=" + std::string( m_viewLocked ? "locked" : m_viewIndex >= 0 ? std::to_string( m_viewIndex + 1 ) : "none" ) + " left=" + std::to_string( m_prof.left )
			+ " change=" + tf_loadout_lock::ButtonWhyName( tf_loadout_lock::ButtonFor( m_prof ).why ) + " changeLabel=\"" + m_changeLabel + "\" note=\"" + m_changeHintText + "\" overlay="
			+ ( m_overlay == Overlay::Picker ? "picker" : m_overlay == Overlay::Confirm ? "confirm" : "none" );
	s += std::string( " translucent=" ) + ( TranslucentNow() ? "1" : "0" ) + " renderworld=" + EngFuncs::GetCvarString( "ui_renderworld" );
	return s;
}

ADD_MENU( menu_tfloadout, CTFLoadoutMenu, UI_TFLoadout_Menu );

// P15aq.3: the key B (client command tf_loadout_menu) opens the same screen, only while a game is running
static void UI_TFLoadout_InGame( void )
{
	if( InGameNow())
		menu_tfloadout->Show();
}
ADD_COMMAND( menu_tfloadout_ingame, UI_TFLoadout_InGame );

// P15ba.4: the Create server screen opens the loadouts for its chosen map and mode (it has set tf_loadout_ban); the main menu's menu_tfloadout clears the context
void UI_TFLoadout_Create( void )
{
	g_fromCreate = true;
	menu_tfloadout->Show();
}
ADD_COMMAND( menu_tfloadout_create, UI_TFLoadout_Create );

#ifdef TF_DEV_TESTS
// P15db.3 (AC12): the Variants and Create pages: variants <class>, variant-equip <n>, variant-rename <n> "<name>", variant-delete <n>, variant-delete-yes / -no,
// variant-create-open, variant-create-slot scope, variant-create-item <none|acog>, variant-create-ok "<name>", variant-create-cancel, variant-back, variant-state
// (card index 0 = Default, 1.. = the player's variants in creation order). handled = false for an unknown action.
static void TFDevVariantAction( const char *a, const char *arg, const char *arg2, bool &handled, bool &ok )
{
	handled = true;
	CTFVariantsMenu *v = TF_VariantsMenu();
	if( !v )
	{
		ok = false;
		return;
	}
	if( !strcmp( a, "variant-equip" ))
		ok = v->OnEquip( atoi( arg ));
	else if( !strcmp( a, "variant-rename" ))
		ok = v->OnRenameOpen( atoi( arg )) && v->OnRenameOk( arg2 );
	else if( !strcmp( a, "variant-rename-open" ))
		ok = v->OnRenameOpen( atoi( arg ));
	else if( !strcmp( a, "variant-rename-ok" ))
		ok = v->OnRenameOk( arg );
	else if( !strcmp( a, "variant-rename-cancel" ))
		v->OnRenameCancel();
	else if( !strcmp( a, "variant-delete" ))
		ok = v->OnDeleteAsk( atoi( arg ));
	else if( !strcmp( a, "variant-delete-yes" ))
		ok = v->OnDeleteYes();
	else if( !strcmp( a, "variant-delete-no" ))
		v->OnDeleteNo();
	else if( !strcmp( a, "variant-create-open" ))
		ok = v->OnCreateOpen();
	else if( !strcmp( a, "variant-create-slot" ))
		ok = !stricmp( arg, "scope" ) && v->OnCreateSlot( tf_weapon_attach::SlotKind::Scope );
	else if( !strcmp( a, "variant-create-item" ))
	{
		const tf_weapon_attach::Item *it = tf_weapon_attach::FindItemByToken( arg );
		ok = ( !stricmp( arg, "none" ) || it ) && v->OnCreateItem( it ? it->id : tf_weapon_attach::ItemId::None );
	}
	else if( !strcmp( a, "variant-create-ok" ))
		ok = v->OnCreateOk( arg );
	else if( !strcmp( a, "variant-create-cancel" ))
		v->OnCreateCancel();
	else if( !strcmp( a, "variant-name" ))
		v->SetNameText( arg );
	else if( !strcmp( a, "variant-back" ))
		v->Back();
	else if( !strcmp( a, "variant-state" ))
		;
	else
		handled = false;
}

// Test build only: tf_dev_loadoutmenu <action> [args] drives the screen without a mouse; each action calls the handler the widget calls.
// Logged as "TFMENU <action> ok|refused <status>" and a "TFMENUSTATE ..." line (what the screen shows).
static void TFDevLoadoutMenu_f( void )
{
	const char *a = EngFuncs::CmdArgc() > 1 ? EngFuncs::CmdArgv( 1 ) : "";
	const char *arg = EngFuncs::CmdArgc() > 2 ? EngFuncs::CmdArgv( 2 ) : "";
	CTFLoadoutMenu *m = menu_tfloadout;
	if( !m )
	{
		Con_Printf( "TFMENU %s refused no-menu\n", a );
		return;
	}
	bool ok = true;
	if( !strcmp( a, "open" ))
		m->Show();
	else if( !strcmp( a, "close" ))
		m->Close();
	else if( !strcmp( a, "ack" ))
		m->Acknowledge();
	else if( !strcmp( a, "reload" ))
		m->ReloadFile();
	else if( !strcmp( a, "state" ))
		;
	else if( !strcmp( a, "profile-new" ))
		ok = m->OnProfileNew( arg );
	else if( !strcmp( a, "profile-rename" ))
		ok = m->OnProfileRename( arg );
	else if( !strcmp( a, "profile-delete" ))
		ok = m->OnProfileDelete();
	else if( !strcmp( a, "profile-select" ))
		ok = m->OnProfileSelect( atoi( arg ) - 1 );
	else if( !strcmp( a, "edit-new" ))
		m->BeginEdit( CTFLoadoutMenu::Edit::New );
	else if( !strcmp( a, "edit-rename" ))
		m->BeginEdit( CTFLoadoutMenu::Edit::Rename );
	else if( !strcmp( a, "tab" ))
		ok = m->OnTab( atoi( arg ) - 1 );
	else if( !strcmp( a, "use" ))
		ok = m->OnUseNow();
	else if( !strcmp( a, "key" ))
		ok = m->KeyDown( arg[0] );	// a character key: b closes the screen when it is bound to tf_loadout_menu; 1, 2, 3 are the loadout keys (P15az.3)
	else if( !strcmp( a, "scroll" ))
		ok = m->OnScroll( atoi( arg ));
	else if( !strcmp( a, "scrollto" ))
		ok = m->OnScrollTo( atoi( arg ));
	else if( !strcmp( a, "wheel" ))
	{
		// the real wheel path: the cursor goes to the right panel, then KeyDown( wheel ) once per notch
		uiStatic.cursorX = (int)( ( 420 + 290 + ( uiStatic.width - 1024 ) / 2 ) * uiStatic.scaleX );
		uiStatic.cursorY = (int)( 400 * uiStatic.scaleY );
		const int n = atoi( arg );
		ok = false;
		for( int i = 0; i < ( n < 0 ? -n : n ); i++ )
			ok = m->KeyDown( n > 0 ? K_MWHEELDOWN : K_MWHEELUP ) || ok;
	}
	else if( !strcmp( a, "card" ))
		m->OnCardIndex( atoi( arg ));
	else if( !strcmp( a, "place" ))
		ok = m->OnCard( arg );
	else if( !strcmp( a, "filter" ))
	{
		int f = -1;
		for( int i = 0; i < kFilterCount; i++ )
			if( !stricmp( arg, FilterLabel( (Filter)i )))
				f = i;
		ok = f >= 0 && m->OnFilter( (Filter)f );
	}
	else if( !strcmp( a, "count" ))	// P15bv.4: count <explosive|flash> <+n|-n|=n>
	{
		const char *how = EngFuncs::CmdArgc() > 3 ? EngFuncs::CmdArgv( 3 ) : "";
		const Slot sl = !stricmp( arg, "flash" ) ? Slot::Flash : Slot::Explosive;
		const Store &st = m->Store();
		ok = st.selectedProfile >= 0 && how[0];
		if( ok && how[0] == '=' )
		{
			const int target = atoi( how + 1 );
			for( int guard = 0; ok && guard < 12; guard++ )
			{
				const Profile &p = st.profiles[st.selectedProfile];
				const int cur = p.loadouts[p.selectedLoadout].count[(int)sl];
				if( cur == target )
					break;
				ok = m->OnGrenadeCount( sl, target > cur ? 1 : -1 );
			}
		}
		else if( ok )
		{
			const int n = atoi( how );
			for( int k = 0; k < ( n < 0 ? -n : n ) && ok; k++ )
				ok = m->OnGrenadeCount( sl, n < 0 ? -1 : 1 );
		}
	}
	else if( !strcmp( a, "packs" ))	// P15cu.8: packs <type token, e.g. 556nato> <+n|-n|=n>
	{
		const char *how = EngFuncs::CmdArgc() > 3 ? EngFuncs::CmdArgv( 3 ) : "";
		const int type = tf_ammo_packs::IndexOf( arg );
		const Store &st = m->Store();
		ok = st.selectedProfile >= 0 && how[0] && type >= 0;
		if( ok && how[0] == '=' )
		{
			const int target = atoi( how + 1 );
			for( int guard = 0; ok && guard < 14; guard++ )
			{
				const Profile &p = st.profiles[st.selectedProfile];
				const int cur = p.loadouts[p.selectedLoadout].packs[type];
				if( cur == target )
					break;
				ok = m->OnPackStep( type, target > cur ? 1 : -1 );
			}
		}
		else if( ok )
		{
			const int n = atoi( how );
			for( int k = 0; k < ( n < 0 ? -n : n ) && ok; k++ )
				ok = m->OnPackStep( type, n < 0 ? -1 : 1 );
		}
	}
	else if( !strcmp( a, "points" ))	// P15bv.5: the bar and the costs are in the state line below
		ok = m->Store().selectedProfile >= 0;
	else if( !strcmp( a, "gate" ))	// P15bv.5: what Create server / Join server ask before they start or connect
	{
		char why[300];
		ok = LoadoutGateOk( why, sizeof( why ));
		Con_Printf( "TFMENU gate %s %s\n", ok ? "ok" : "refused", why );
	}
	else if( !strcmp( a, "change-open" ))
		ok = m->OnChangeOpen();
	else if( !strcmp( a, "change-pick" ))
		ok = m->OnChangePick( atoi( arg ) - 1 );
	else if( !strcmp( a, "change-yes" ))
		ok = m->OnChangeYes();
	else if( !strcmp( a, "change-no" ))
	{
		m->OnChangeNo();
	}
	else if( !strcmp( a, "change-cancel" ))
	{
		m->OnChangeCancel();
	}
	else if( !strcmp( a, "change-state" ))
		;
	else if( !strcmp( a, "remove" ))
	{
		int sl = -1;
		for( int i = 0; i < kSlotCount; i++ )
			if( !strcmp( arg, SlotName( (Slot)i )))
				sl = i;
		ok = sl >= 0 && m->OnRemove( (Slot)sl );
	}
	else if( !strcmp( a, "variants" ))	// P15db.3: open the Variants page of a gun (the card click)
	{
		ok = m->OnVariantsOpen( arg );
		if( ok && TF_VariantsMenu())
			Con_Printf( "TFMENU variants-page %s\n%s\n", arg, TF_VariantsMenu()->StateLine().c_str());
	}
	else if( !strncmp( a, "variant-", 8 ))
	{
		bool handled = false;
		TFDevVariantAction( a, arg, EngFuncs::CmdArgc() > 3 ? EngFuncs::CmdArgv( 3 ) : "", handled, ok );
		if( !handled )
		{
			Con_Printf( "TFMENU %s refused unknown-action\n", a );
			return;
		}
		Con_Printf( "TFMENU %s %s %s\n", a, ok ? "ok" : "refused", TF_VariantsMenu() ? TF_VariantsMenu()->Status() : "no-menu" );
		if( TF_VariantsMenu())
			Con_Printf( "%s\n", TF_VariantsMenu()->StateLine().c_str());
		Con_Printf( "%s\n", m->StateLine().c_str());
		return;
	}
	else
	{
		Con_Printf( "TFMENU %s refused unknown-action\n", a );
		return;
	}
	if( !strncmp( a, "change-", 7 ))
		Con_Printf( "TFMENU profile-change %s %s %s | %s\n", a + 7, ok ? "ok" : "refused", m->ChangeNote(), tf_loadout_lock::ButtonWhyName( m->ChangeWhy()));
	Con_Printf( "TFMENU %s %s %s\n", a, ok ? "ok" : "refused", m->Status());
	Con_Printf( "%s\n", m->StateLine().c_str());
}
ADD_COMMAND( tf_dev_loadoutmenu, TFDevLoadoutMenu_f );
#endif
