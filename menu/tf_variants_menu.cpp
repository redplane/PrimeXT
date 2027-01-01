/*
tf_variants_menu.cpp - Tactical Force P15db.3: see tf_variants_menu.h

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
#include "tf_variants_menu.h"
#include "tf_vip_rules.h"
#include <stdio.h>
#include <string.h>
#include <stdint.h>

using namespace tf_loadout_choice;
using namespace tf_loadout_profile;
namespace st = tf_menu_style;

namespace
{
// layout (virtual 1024 x 768 menu space, the loadout screen's grid)
constexpr int kVPanelX = 24, kVPanelY = 98, kVPanelW = 976, kVPanelH = 592;
constexpr int kVCols = 4, kVCardW = 228, kVCardH = 112, kVGapX = 12, kVGapY = 12, kVCardX = 38, kVCardY0 = 112;
constexpr int kVBtnH = 26, kVBtnW = 68;
constexpr int kVStatusY = 700, kVStatusH = 28;
constexpr int kVBackX = 24, kVBackY = 732, kVBackW = 100, kVBackH = 30;
constexpr int kRowChar = st::kRowCharHeight;

CTFVariantsMenu *Me( CMenuBaseItem *item ) { return static_cast<CTFVariantsMenu *>( item->Parent()); }
void CbEquip( CMenuBaseItem *s, void *ex ) { Me( s )->OnEquipIndex( (int)(intptr_t)ex ); }
void CbRename( CMenuBaseItem *s, void *ex ) { Me( s )->OnRenameIndex( (int)(intptr_t)ex ); }
void CbDelete( CMenuBaseItem *s, void *ex ) { Me( s )->OnDeleteIndex( (int)(intptr_t)ex ); }
void CbBack( CMenuBaseItem *s, void * ) { Me( s )->Back(); }
void CbCreate( CMenuBaseItem *s, void * ) { Me( s )->OnCreateButton(); }
void CbRenOk( CMenuBaseItem *s, void * ) { Me( s )->OnRenameOkButton(); }
void CbRenCancel( CMenuBaseItem *s, void * ) { Me( s )->OnRenameCancel(); }
void CbSlot( CMenuBaseItem *s, void *ex ) { Me( s )->OnCreateSlotIndex( (int)(intptr_t)ex ); }
void CbItem( CMenuBaseItem *s, void *ex ) { Me( s )->OnCreateItemIndex( (int)(intptr_t)ex ); }
void CbCpOk( CMenuBaseItem *s, void * ) { Me( s )->OnCreateOkButton(); }
void CbCpCancel( CMenuBaseItem *s, void * ) { Me( s )->OnCreateCancel(); }

bool SameText( const char *a, const char *b ) { return !strcmp( a ? a : "", b ? b : "" ); }
}

void CTFVariantNameField::Char( int key )
{
	if(( key >= 32 || key < 0 ) && !VariantCharAllowed( key ))
		return;	// a character the variant-name rule refuses is not entered (typed or pasted)
	CMenuField::Char( key );
}

CTFVariantsMenu::CTFVariantsMenu() : CMenuFramework( "CTFVariantsMenu" ), m_confirm( false )
{
}

CMenuAction &CTFVariantsMenu::Mk( CMenuAction &a, const char *text, int x, int y, int w, int h, unsigned int color, unsigned int focus, bool inactive )
{
	a.szName = text;
	a.SetRect( x, y, w, h );
	a.SetCharSize( QM_SMALLFONT );
	a.eTextAlignment = QM_CENTER;
	a.colorBase = st::Text();
	a.colorFocus = st::Amber();
	a.bIgnoreColorstring = true;
	if( color )
		a.SetBackground( color, focus ? focus : color );
	if( inactive )
		a.iFlags |= QMF_INACTIVE;
	return a;
}

void CTFVariantsMenu::_Init()
{
	using namespace st;
	Mk( m_title, m_titleText, 24, 14, 500, 36, 0, 0, true );
	m_title.SetCharSize( QM_BIGFONT );
	m_title.eTextAlignment = QM_LEFT;
	m_title.colorBase = Amber();
	Mk( m_btnCreate, "+ Create", 860, 16, 140, 32, Button(), ButtonFocus());
	m_btnCreate.onReleased = CbCreate;
	Mk( m_createHint, m_createHintText, 530, 16, 320, 32, 0, 0, true );
	m_createHint.eTextAlignment = QM_RIGHT;
	m_createHint.colorBase = Dim();
	Mk( m_countLine, m_countText, 24, 56, 300, 30, 0, 0, true );
	m_countLine.eTextAlignment = QM_LEFT;
	m_countLine.colorBase = Dim();

	Mk( m_renLabel, "New name", 24, 56, 120, 32, 0, 0, true );
	m_renLabel.eTextAlignment = QM_LEFT;
	m_renameField.SetRect( 150, 56, 300, 32 );
	m_renameField.iMaxLength = kVariantNameMax;
	m_renameField.bAllowColorstrings = false;
	Mk( m_renOk, "OK", 458, 56, 60, 32, Button(), ButtonFocus());
	Mk( m_renCancel, "Cancel", 522, 56, 80, 32, Button(), ButtonFocus());
	Mk( m_renMsg, m_renMsgText, 608, 56, 392, 32, 0, 0, true );
	m_renMsg.eTextAlignment = QM_LEFT;
	m_renMsg.colorBase = Warn();
	m_renOk.onReleased = CbRenOk;
	m_renCancel.onReleased = CbRenCancel;

	Mk( m_panelBg, "", kVPanelX, kVPanelY, kVPanelW, kVPanelH, st::Panel(), st::Panel(), true );
	Mk( m_hintLine, m_hintText, kVCardX, 500, 948, 26, 0, 0, true );
	m_hintLine.eTextAlignment = QM_LEFT;
	m_hintLine.colorBase = Dim();

	for( int i = 0; i < kMaxCards; i++ )
	{
		const int x = kVCardX + ( i % kVCols ) * ( kVCardW + kVGapX ), y = kVCardY0 + ( i / kVCols ) * ( kVCardH + kVGapY );
		Mk( m_card[i], "", x, y, kVCardW, kVCardH, Cell(), Cell(), true );
		Mk( m_cardName[i], m_nameTxt[i], x + 8, y + 6, kVCardW - 16, 24, 0, 0, true );
		m_cardName[i].eTextAlignment = QM_LEFT;
		Mk( m_cardPts[i], m_ptsTxt[i], x + 8, y + 32, kVCardW - 16, 20, 0, 0, true );
		m_cardPts[i].eTextAlignment = QM_LEFT;
		m_cardPts[i].colorBase = Dim();
		Mk( m_cardMark[i], m_markTxt[i], x + 8, y + 52, kVCardW - 16, 20, 0, 0, true );
		m_cardMark[i].eTextAlignment = QM_LEFT;
		m_cardMark[i].colorBase = Amber();
		const int by = y + kVCardH - kVBtnH - 8;
		if( i == 0 )
			Mk( m_btnEquip[i], "Equip", x + 8, by, kVCardW - 16, kVBtnH, Button(), ButtonFocus());
		else
		{
			Mk( m_btnEquip[i], "Equip", x + 8, by, kVBtnW, kVBtnH, Button(), ButtonFocus());
			Mk( m_btnRename[i], "Rename", x + 8 + kVBtnW + 4, by, kVBtnW, kVBtnH, Button(), ButtonFocus());
			Mk( m_btnDelete[i], "Delete", x + 8 + 2 * ( kVBtnW + 4 ), by, kVBtnW, kVBtnH, Button(), ButtonFocus());
			m_btnRename[i].onReleased = CEventCallback( CbRename, (void *)(intptr_t)i );
			m_btnDelete[i].onReleased = CEventCallback( CbDelete, (void *)(intptr_t)i );
		}
		m_btnEquip[i].onReleased = CEventCallback( CbEquip, (void *)(intptr_t)i );
	}

	// the Create page
	Mk( m_cpLeft, "", kVPanelX, kVPanelY, 300, kVPanelH, st::Panel(), st::Panel(), true );
	Mk( m_cpLeftHdr, "Attachment slots", kVPanelX + 12, kVPanelY + 10, 276, 24, 0, 0, true );
	m_cpLeftHdr.eTextAlignment = QM_LEFT;
	m_cpLeftHdr.colorBase = Dim();
	for( int i = 0; i < tf_weapon_attach::kSlotKinds; i++ )
	{
		Mk( m_slotBtn[i], m_slotText[i], kVPanelX + 12, kVPanelY + 44 + i * 48, 276, 40, Button(), ButtonFocus());
		m_slotBtn[i].onReleased = CEventCallback( CbSlot, (void *)(intptr_t)i );
	}
	Mk( m_cpMid, "", kVPanelX + 312, kVPanelY, 300, kVPanelH, st::Panel(), st::Panel(), true );
	Mk( m_cpMidHdr, m_midHdrText, kVPanelX + 324, kVPanelY + 10, 276, 24, 0, 0, true );
	m_cpMidHdr.eTextAlignment = QM_LEFT;
	m_cpMidHdr.colorBase = Dim();
	Mk( m_cpMidHint, "Click a slot on the left\nto see what fits.", kVPanelX + 324, kVPanelY + 44, 276, 60, 0, 0, true );
	m_cpMidHint.eTextAlignment = QM_TOPLEFT;
	m_cpMidHint.colorBase = Dim();
	for( int j = 0; j < kMaxItems; j++ )
	{
		Mk( m_itemBtn[j], m_itemText[j], kVPanelX + 324, kVPanelY + 44 + j * 48, 276, 40, Button(), ButtonFocus());
		m_itemBtn[j].onReleased = CEventCallback( CbItem, (void *)(intptr_t)j );
	}
	Mk( m_cpRight, "", kVPanelX + 624, kVPanelY, kVPanelW - 624, kVPanelH, st::Panel(), st::Panel(), true );
	Mk( m_nameLabel, "Variant name", kVPanelX + 636, kVPanelY + 10, 328, 24, 0, 0, true );
	m_nameLabel.eTextAlignment = QM_LEFT;
	m_nameLabel.colorBase = Dim();
	m_nameField.SetRect( kVPanelX + 636, kVPanelY + 42, 328, 32 );
	m_nameField.iMaxLength = kVariantNameMax;
	m_nameField.bAllowColorstrings = false;
	Mk( m_nameMsg, m_nameMsgText, kVPanelX + 636, kVPanelY + 80, 328, 26, 0, 0, true );
	m_nameMsg.eTextAlignment = QM_LEFT;
	m_nameMsg.colorBase = Warn();
	Mk( m_nameHint, "1 to 24 characters, not \"Default\".\nPick an attachment and type a name.", kVPanelX + 636, kVPanelY + 112, 328, 60, 0, 0, true );
	m_nameHint.eTextAlignment = QM_TOPLEFT;
	m_nameHint.colorBase = Dim();
	Mk( m_cpOk, "Create", kVPanelX + 636, kVPanelY + 190, 156, 38, Button(), ButtonFocus());
	Mk( m_cpCancel, "Cancel", kVPanelX + 808, kVPanelY + 190, 156, 38, Button(), ButtonFocus());
	m_cpOk.onReleased = CbCpOk;
	m_cpCancel.onReleased = CbCpCancel;

	Mk( m_statusLine, m_statusBuf, 24, kVStatusY, 976, kVStatusH, Graphite(), Graphite(), true );
	m_statusLine.eTextAlignment = QM_LEFT;
	Mk( m_btnBack, "Back", kVBackX, kVBackY, kVBackW, kVBackH, Button(), ButtonFocus());
	m_btnBack.onReleased = CbBack;

	m_confirm.Link( this );
	m_confirm.onPositive = VoidCb( &CTFVariantsMenu::OnDeleteYesConfirm );

	AddItem( m_title ); AddItem( m_btnCreate ); AddItem( m_createHint ); AddItem( m_countLine );
	AddItem( m_renLabel ); AddItem( m_renameField ); AddItem( m_renOk ); AddItem( m_renCancel ); AddItem( m_renMsg );
	AddItem( m_panelBg ); AddItem( m_hintLine );
	for( int i = 0; i < kMaxCards; i++ )
	{
		AddItem( m_card[i] ); AddItem( m_cardName[i] ); AddItem( m_cardPts[i] ); AddItem( m_cardMark[i] ); AddItem( m_btnEquip[i] );
		if( i > 0 ) { AddItem( m_btnRename[i] ); AddItem( m_btnDelete[i] ); }
	}
	AddItem( m_cpLeft ); AddItem( m_cpLeftHdr );
	for( int i = 0; i < tf_weapon_attach::kSlotKinds; i++ ) AddItem( m_slotBtn[i] );
	AddItem( m_cpMid ); AddItem( m_cpMidHdr ); AddItem( m_cpMidHint );
	for( int j = 0; j < kMaxItems; j++ ) AddItem( m_itemBtn[j] );
	AddItem( m_cpRight ); AddItem( m_nameLabel ); AddItem( m_nameField ); AddItem( m_nameMsg ); AddItem( m_nameHint ); AddItem( m_cpOk ); AddItem( m_cpCancel );
	AddItem( m_statusLine ); AddItem( m_btnBack );
}

void CTFVariantsMenu::_VidInit()
{
	// the layout is 1024 wide: centre it on a wider window (the items are moved by the change of the shift)
	int shift = ( uiStatic.width - 1024 ) / 2;
	if( shift < 0 )
		shift = 0;
	for( int i = 0; i < ItemCount(); i++ )
		GetItemByIndex( i )->pos.x += shift - m_shift;
	m_shift = shift;
	const int tall = (int)( kRowChar * uiStatic.scaleY );
	if( !g_FontMgr->GetIFontFromHandle( m_rowFont ) || m_rowFontTall != tall )
	{
		m_rowFont = CFontBuilder( "Trebuchet MS", tall, 500 ).Create();
		m_rowFontTall = tall;
	}
	CMenuAction *small[] = { &m_createHint, &m_countLine, &m_hintLine, &m_renMsg, &m_nameMsg, &m_nameHint, &m_cpMidHint, &m_cpLeftHdr, &m_cpMidHdr, &m_nameLabel, &m_renLabel };
	for( CMenuAction *a : small )
	{
		a->font = m_rowFont;
		a->charSize = kRowChar;
	}
	for( int i = 0; i < kMaxCards; i++ )
	{
		m_cardName[i].font = m_rowFont;
		m_cardName[i].charSize = kRowChar;
		m_cardPts[i].font = m_rowFont;
		m_cardPts[i].charSize = kRowChar;
		m_cardMark[i].font = m_rowFont;
		m_cardMark[i].charSize = kRowChar;
		m_btnEquip[i].font = m_rowFont;
		m_btnEquip[i].charSize = kRowChar;
		if( i > 0 )
		{
			m_btnRename[i].font = m_rowFont;
			m_btnRename[i].charSize = kRowChar;
			m_btnDelete[i].font = m_rowFont;
			m_btnDelete[i].charSize = kRowChar;
		}
	}
	Refresh();
}

ADD_MENU( menu_tfvariants, CTFVariantsMenu, UI_TFVariants_Menu );
CTFVariantsMenu *TF_VariantsMenu( void ) { return menu_tfvariants; }

bool CTFVariantsMenu::Open( ITFVariantsHost *host, const char *classname )
{
	const Choice *c = classname ? FindByClassname( classname ) : nullptr;
	if( !host || !c || !OpensVariantsPage( *c ))
		return false;
	m_host = host;
	m_class = c->classname;
	m_choice = c;
	m_panel = Panel::List;
	m_renaming = m_deleteCard = m_focusCard = m_openSlot = -1;
	SetStatus( "" );
	m_renMsgText[0] = m_nameMsgText[0] = 0;
	Show();
	Refresh();
	return true;
}

void CTFVariantsMenu::Show()
{
	CMenuFramework::Show();
	Refresh();
}

void CTFVariantsMenu::Hide()
{
	m_confirm.Hide();
	m_renaming = -1;
	CMenuFramework::Hide();
}

void CTFVariantsMenu::Back( void )
{
	if( m_panel == Panel::Create )
	{
		OnCreateCancel();
		return;
	}
	Hide();
}

void CTFVariantsMenu::SetStatus( const char *text, bool warn )
{
	snprintf( m_status, sizeof( m_status ), "%s", text ? text : "" );
	m_statusWarn = warn;
	snprintf( m_statusBuf, sizeof( m_statusBuf ), "%s", m_status );
	m_statusLine.colorBase = warn ? st::Warn() : st::Text();
}

const Profile *CTFVariantsMenu::Selected( void ) const
{
	if( !m_host )
		return nullptr;
	const Store &s = m_host->VariantStore();
	return s.selectedProfile >= 0 && s.selectedProfile < (int)s.profiles.size() ? &s.profiles[s.selectedProfile] : nullptr;
}

const std::vector<Variant> *CTFVariantsMenu::Variants( void ) const
{
	return m_host ? VariantsOf( m_host->VariantStore(), m_class.c_str()) : nullptr;
}

int CTFVariantsMenu::CardCount( void ) const
{
	const std::vector<Variant> *v = Variants();
	return 1 + ( v ? (int)v->size() : 0 );
}

bool CTFVariantsMenu::CreateReady( void ) const
{
	bool any = false;
	for( int i = 0; i < m_slotCount; i++ )
		any = any || m_chosen[i] != tf_weapon_attach::ItemId::None;
	return any && const_cast<CTFVariantNameField &>( m_nameField ).GetBuffer()[0] != 0;
}

void CTFVariantsMenu::RefreshCreateEnabled( void )
{
	m_cpOk.SetGrayed( !CreateReady());
	m_cpOk.colorBase = CreateReady() ? st::Text() : st::Dim();
}

void CTFVariantsMenu::Draw()
{
	if( m_panel == Panel::Create )
	{
		// P15db.6: an error about the name ("Default" is reserved, a duplicate) goes away as soon as the name is edited
		const std::string now = const_cast<CTFVariantNameField &>( m_nameField ).GetBuffer();
		if( now != m_lastNameText )
		{
			m_lastNameText = now;
			if( m_nameMsgText[0] )
			{
				m_nameMsgText[0] = 0;
				if( m_statusWarn )
					SetStatus( "" );
			}
		}
		RefreshCreateEnabled();
	}
	CMenuFramework::Draw();
}

bool CTFVariantsMenu::KeyDown( int key )
{
	if( m_panel == Panel::Create )
	{
		if( UI::Key::IsEscape( key ))
		{
			OnCreateCancel();
			return true;
		}
		if( UI::Key::IsEnter( key ))
		{
			if( CreateReady())
				OnCreateOk( m_nameField.GetBuffer());
			return true;
		}
	}
	else if( m_renaming >= 0 )
	{
		if( UI::Key::IsEscape( key ))
		{
			OnRenameCancel();
			return true;
		}
		if( UI::Key::IsEnter( key ))
		{
			OnRenameOk( m_renameField.GetBuffer());
			return true;
		}
	}
	return CMenuFramework::KeyDown( key );
}

void CTFVariantsMenu::Refresh( void )
{
	if( !m_host || !m_choice )
		return;
	const Store &store = m_host->VariantStore();
	const Profile *p = Selected();
	const bool list = m_panel == Panel::List;
	const bool create = m_panel == Panel::Create;
	const bool renaming = list && m_renaming >= 0;
	const std::vector<Variant> *vars = Variants();
	const int n = CardCount();

	// title
	{
		const std::string t = create ? std::string( "Create " ) + m_choice->displayName + " variant" : VariantsPageTitle( m_choice->displayName );
		FitText( t.c_str(), 34, m_titleText, sizeof( m_titleText ));
	}
	// the top right: Create (greyed with its reason beside it), the count, the rename row
	const CreateState cs = CreateStateFor( store, m_class.c_str());
	m_btnCreate.SetVisibility( list );
	m_btnCreate.SetGrayed( cs != CreateState::Enabled );
	m_btnCreate.colorBase = cs == CreateState::Enabled ? st::Text() : st::Dim();
	snprintf( m_createHintText, sizeof( m_createHintText ), "%s", CreateStateText( cs ));
	m_createHint.SetVisibility( list && m_createHintText[0] );
	snprintf( m_countText, sizeof( m_countText ), "%d / %d variants", vars ? (int)vars->size() : 0, kMaxVariantsPerWeapon );
	m_countLine.SetVisibility( list && !renaming );
	m_renLabel.SetVisibility( renaming );
	m_renameField.SetVisibility( renaming );
	m_renOk.SetVisibility( renaming );
	m_renCancel.SetVisibility( renaming );
	m_renMsg.SetVisibility( renaming );

	// the cards
	m_panelBg.SetVisibility( list );
	m_cardsShown = n;
	const int sel = p ? p->selectedLoadout : -1;
	for( int i = 0; i < kMaxCards; i++ )
	{
		const bool on = list && i < n;
		m_cardNames[i].clear();
		m_usedBits[i] = 0;
		m_card[i].SetVisibility( on );
		m_cardName[i].SetVisibility( on );
		m_cardPts[i].SetVisibility( on );
		m_cardMark[i].SetVisibility( on );
		m_btnEquip[i].SetVisibility( on );
		if( i > 0 )
		{
			m_btnRename[i].SetVisibility( on );
			m_btnDelete[i].SetVisibility( on );
		}
		if( !on )
			continue;
		int cost = m_choice->cost;
		if( i == 0 )
			snprintf( m_nameTxt[i], sizeof( m_nameTxt[i] ), "%s", "Default" );
		else
		{
			const Variant &v = ( *vars )[i - 1];
			m_cardNames[i] = v.name;
			FitText( v.name.c_str(), 30, m_nameTxt[i], sizeof( m_nameTxt[i] ));
			cost += tf_weapon_attach::Cost( v.attach );
		}
		snprintf( m_ptsTxt[i], sizeof( m_ptsTxt[i] ), cost == 1 ? "%d point" : "%d points", cost );
		m_usedBits[i] = p ? VariantUsedIn( *p, m_class.c_str(), m_cardNames[i].c_str()) : 0;
		m_markTxt[i][0] = 0;
		if( m_usedBits[i] )
		{
			int len = snprintf( m_markTxt[i], sizeof( m_markTxt[i] ), "In Loadout" );
			bool first = true;
			for( int l = 0; l < kLoadouts; l++ )
				if( m_usedBits[i] & ( 1u << l ))
				{
					len += snprintf( m_markTxt[i] + len, sizeof( m_markTxt[i] ) - len, "%s%d", first ? " " : ", ", l + 1 );
					first = false;
				}
		}
		else if( i == m_focusCard )
			snprintf( m_markTxt[i], sizeof( m_markTxt[i] ), "New" );
		const bool inSel = sel >= 0 && ( m_usedBits[i] & ( 1u << sel ));
		const unsigned color = inSel ? st::CellInLoadout() : ( i == m_focusCard ? st::CellFocus() : st::Cell());
		m_card[i].SetBackground( color, color );
	}
	if( p )
		snprintf( m_hintText, sizeof( m_hintText ), "Equip puts the gun, with that variant, into Loadout %d of %s.", p->selectedLoadout + 1, p->name.c_str());
	else
		snprintf( m_hintText, sizeof( m_hintText ), "Create a profile first: a gun is equipped into a loadout of your profile." );
	m_hintLine.SetVisibility( list );

	// the Create page
	tf_weapon_attach::SlotKind slots[tf_weapon_attach::kSlotKinds];
	m_slotCount = tf_weapon_attach::SlotsFor( m_class.c_str(), slots );
	for( int i = 0; i < tf_weapon_attach::kSlotKinds; i++ )
		m_slots[i] = i < m_slotCount ? slots[i] : tf_weapon_attach::SlotKind::Scope;
	m_cpLeft.SetVisibility( create );
	m_cpLeftHdr.SetVisibility( create );
	m_cpMid.SetVisibility( create );
	m_cpRight.SetVisibility( create );
	m_nameLabel.SetVisibility( create );
	m_nameField.SetVisibility( create );
	m_nameMsg.SetVisibility( create );
	m_nameHint.SetVisibility( create );
	m_cpOk.SetVisibility( create );
	m_cpCancel.SetVisibility( create );
	for( int i = 0; i < tf_weapon_attach::kSlotKinds; i++ )
	{
		const bool on = create && i < m_slotCount;
		m_slotBtn[i].SetVisibility( on );
		if( !on )
			continue;
		snprintf( m_slotText[i], sizeof( m_slotText[i] ), "%s", SlotRowText( m_slots[i], m_chosen[i] ).c_str());
		const bool open = m_openSlot == i;
		m_slotBtn[i].SetBackground( open ? st::TabOn() : st::Button(), open ? st::TabOn() : st::ButtonFocus());
		m_slotBtn[i].colorBase = open ? PackRGBA( 20, 20, 20, 255 ) : st::Text();
	}
	const bool hasList = create && m_openSlot >= 0 && m_openSlot < m_slotCount;
	m_cpMidHdr.SetVisibility( hasList );
	m_cpMidHint.SetVisibility( create && !hasList );
	if( hasList )
		snprintf( m_midHdrText, sizeof( m_midHdrText ), "%s", tf_weapon_attach::SlotLabel( m_slots[m_openSlot] ));
	for( int j = 0; j < kMaxItems; j++ )
	{
		const bool on = hasList && j < m_itemCount;
		m_itemBtn[j].SetVisibility( on );
		if( !on )
			continue;
		const tf_weapon_attach::Item *it = tf_weapon_attach::FindItem( m_items[j] );
		snprintf( m_itemText[j], sizeof( m_itemText[j] ), "%s", it ? it->displayName : "None" );
		const bool chosen = m_chosen[m_openSlot] == m_items[j];
		m_itemBtn[j].SetBackground( chosen ? st::TabOn() : st::Button(), chosen ? st::TabOn() : st::ButtonFocus());
		m_itemBtn[j].colorBase = chosen ? PackRGBA( 20, 20, 20, 255 ) : st::Text();
	}
	if( create )
		RefreshCreateEnabled();
	m_btnBack.SetVisibility( list );
	m_statusLine.SetVisibility( true );
	snprintf( m_statusBuf, sizeof( m_statusBuf ), "%s", m_status );
}

// ---- the handlers ----

bool CTFVariantsMenu::OnEquip( int card )
{
	if( !m_host || !m_choice || card < 0 || card >= CardCount())
		return false;
	if( tf_vip_rules::BannedChoiceIn( EngFuncs::GetCvarString( tf_vip_rules::kBanCvar ), *m_choice ))
	{
		SetStatus( tf_vip_rules::BanContextIsZombie( EngFuncs::GetCvarString( tf_vip_rules::kBanCvar )) ? "Not available in Zombie matches" : "Not available on as_ maps (VIP rounds)", true );
		Refresh();
		return false;
	}
	const Store &cs = m_host->VariantStore();
	const Variant *v = card > 0 ? &( *VariantsOf( cs, m_class.c_str()))[card - 1] : nullptr;
	const std::string name = v ? v->name : std::string();
	Slot placed;
	int costAfter = 0;
	const int loadout = m_host->SelectedLoadoutIndex();
	switch( EquipVariant( m_host->VariantStore(), loadout < 0 ? 0 : loadout, m_class.c_str(), name.c_str(), &placed, &costAfter ))
	{
	case PlaceResult::OverBudget:
		{
			Validity ov = {};
			ov.kind = ValidityKind::OverBudget;
			ov.cost = costAfter;
			char b[120];
			ValidityText( ov, b, sizeof( b ));
			SetStatus( b, true );
			Refresh();
			return false;
		}
	case PlaceResult::NoProfile:
		SetStatus( "Create a profile first", true );
		Refresh();
		return false;
	case PlaceResult::NotChoosable:
		SetStatus( v || card == 0 ? "That weapon cannot be put in a loadout" : VariantCheckText( VariantCheck::NotFound ), true );
		Refresh();
		return false;
	default:
		break;
	}
	char b[160];
	if( v )
		snprintf( b, sizeof( b ), "Equipped %s (%s) in Loadout %d", m_choice->displayName, v->name.c_str(), loadout + 1 );
	else
		snprintf( b, sizeof( b ), "Equipped %s in Loadout %d", m_choice->displayName, loadout + 1 );
	m_focusCard = -1;
	SetStatus( b );
	m_host->VariantsChanged( b, false );
	Refresh();
	return true;
}

bool CTFVariantsMenu::OnRenameOpen( int card )
{
	if( !m_host || m_panel != Panel::List )
		return false;
	if( card <= 0 )
	{
		SetStatus( VariantCheckText( VariantCheck::IsDefault ), true );
		Refresh();
		return false;
	}
	if( card >= CardCount())
		return false;
	m_renaming = card;
	m_renMsgText[0] = 0;
	m_renameField.SetBuffer(( *Variants())[card - 1].name.c_str());
	SetStatus( "" );
	Refresh();
	SetCursorToItem( m_renameField, false );	// the keyboard types into it at once
	return true;
}

bool CTFVariantsMenu::OnRenameOk( const char *name )
{
	if( !m_host || m_panel != Panel::List || m_renaming <= 0 || m_renaming >= CardCount())
		return false;
	const std::string old = ( *Variants())[m_renaming - 1].name;
	const VariantCheck c = RenameVariant( m_host->VariantStore(), m_class.c_str(), old.c_str(), name ? name : "" );
	if( c != VariantCheck::Ok )
	{
		snprintf( m_renMsgText, sizeof( m_renMsgText ), "%s", VariantCheckText( c ));
		SetStatus( VariantCheckText( c ), true );	// the old name is kept
		Refresh();
		return false;
	}
	m_renaming = -1;
	m_renMsgText[0] = 0;
	char b[120];
	snprintf( b, sizeof( b ), "Renamed to %s", name );
	SetStatus( b );
	m_host->VariantsChanged( b, false );
	Refresh();
	return true;
}

void CTFVariantsMenu::OnRenameCancel( void )
{
	m_renaming = -1;
	m_renMsgText[0] = 0;
	Refresh();
}

bool CTFVariantsMenu::OnDeleteAsk( int card )
{
	if( !m_host || m_panel != Panel::List )
		return false;
	if( card <= 0 )
	{
		SetStatus( VariantCheckText( VariantCheck::IsDefault ), true );
		Refresh();
		return false;
	}
	if( card >= CardCount())
		return false;
	m_deleteCard = card;
	snprintf( m_confirmText, sizeof( m_confirmText ), "Delete %s?\nLoadouts using it will use Default.", ( *Variants())[card - 1].name.c_str());
	m_confirm.SetMessage( m_confirmText );
	m_confirm.Show();
	return true;
}

bool CTFVariantsMenu::OnDeleteYes( void )
{
	if( !m_host || m_deleteCard <= 0 || m_deleteCard >= CardCount())
		return false;
	const std::string name = ( *Variants())[m_deleteCard - 1].name;
	m_deleteCard = -1;
	m_confirm.Hide();
	int fell = 0;
	const VariantCheck c = DeleteVariant( m_host->VariantStore(), m_class.c_str(), name.c_str(), &fell );
	if( c != VariantCheck::Ok )
	{
		SetStatus( VariantCheckText( c ), true );
		Refresh();
		return false;
	}
	m_focusCard = -1;
	m_renaming = -1;
	char b[120];
	if( fell > 0 )
		snprintf( b, sizeof( b ), fell == 1 ? "Variant deleted; %d loadout now uses Default" : "Variant deleted; %d loadouts now use Default", fell );
	else
		snprintf( b, sizeof( b ), "Variant deleted" );
	SetStatus( b );
	m_host->VariantsChanged( b, false );
	Refresh();
	return true;
}

void CTFVariantsMenu::OnDeleteNo( void )
{
	m_deleteCard = -1;
	m_confirm.Hide();
}

bool CTFVariantsMenu::OnCreateOpen( void )
{
	if( !m_host || m_panel != Panel::List )
		return false;
	const CreateState cs = CreateStateFor( m_host->VariantStore(), m_class.c_str());
	if( cs != CreateState::Enabled )
	{
		SetStatus( CreateStateText( cs ), true );
		Refresh();
		return false;
	}
	m_panel = Panel::Create;
	m_renaming = -1;
	m_openSlot = -1;
	m_itemCount = 0;
	for( int i = 0; i < tf_weapon_attach::kSlotKinds; i++ )
		m_chosen[i] = tf_weapon_attach::ItemId::None;
	m_nameMsgText[0] = 0;
	m_nameField.SetBuffer( "" );
	m_lastNameText.clear();
	SetStatus( "" );
	Refresh();
	SetCursorToItem( m_nameField, false );	// the keyboard types into it at once
	return true;
}

bool CTFVariantsMenu::OnCreateSlot( tf_weapon_attach::SlotKind slot )
{
	if( !m_host || m_panel != Panel::Create )
		return false;
	int idx = -1;
	for( int i = 0; i < m_slotCount; i++ )
		if( m_slots[i] == slot )
			idx = i;
	if( idx < 0 )
		return false;
	m_openSlot = idx;
	tf_weapon_attach::ItemId ids[kMaxItems];
	const int n = tf_weapon_attach::ItemsFor( m_class.c_str(), slot, ids, kMaxItems - 1 );
	m_itemCount = 1;
	m_items[0] = tf_weapon_attach::ItemId::None;
	for( int i = 0; i < n && m_itemCount < kMaxItems; i++ )
		m_items[m_itemCount++] = ids[i];
	Refresh();
	return true;
}

bool CTFVariantsMenu::OnCreateItem( tf_weapon_attach::ItemId item )
{
	if( !m_host || m_panel != Panel::Create || m_openSlot < 0 || m_openSlot >= m_slotCount )
		return false;
	bool listed = false;
	for( int i = 0; i < m_itemCount; i++ )
		listed = listed || m_items[i] == item;
	if( !listed )
		return false;
	m_chosen[m_openSlot] = item;
	m_nameMsgText[0] = 0;
	Refresh();
	return true;
}

void CTFVariantsMenu::OnCreateItemIndex( int item )
{
	if( item >= 0 && item < m_itemCount )
		OnCreateItem( m_items[item] );
}

bool CTFVariantsMenu::OnCreateOk( const char *name )
{
	if( !m_host || m_panel != Panel::Create )
		return false;
	tf_weapon_attach::Mounted m;
	for( int i = 0; i < m_slotCount; i++ )
		m.item[(int)m_slots[i]] = m_chosen[i];
	const VariantCheck c = CreateVariant( m_host->VariantStore(), m_class.c_str(), name ? name : "", m );
	if( c != VariantCheck::Ok )
	{
		snprintf( m_nameMsgText, sizeof( m_nameMsgText ), "%s", VariantCheckText( c ));
		m_lastNameText = m_nameField.GetBuffer();	// P15db.6: the error belongs to this text; editing it clears the error
		SetStatus( VariantCheckText( c ), true );
		Refresh();
		return false;
	}
	m_panel = Panel::List;
	m_openSlot = -1;
	m_nameMsgText[0] = 0;
	m_focusCard = CardCount() - 1;	// the new variant is the last of the list (creation order); it is NOT equipped (V14)
	SetStatus( "Variant created" );
	m_host->VariantsChanged( "Variant created", false );
	Refresh();
	return true;
}

void CTFVariantsMenu::SetNameText( const char *text )
{
	std::string f;
	for( const char *c = text ? text : ""; *c; c++ )
		if( VariantCharAllowed( (unsigned char)*c ) && (int)f.size() < kVariantNameMax )
			f += *c;
	if( m_panel == Panel::Create )
		m_nameField.SetBuffer( f.c_str());
	else if( m_renaming > 0 )
		m_renameField.SetBuffer( f.c_str());
	Refresh();
}

void CTFVariantsMenu::OnCreateCancel( void )
{
	if( m_panel != Panel::Create )
		return;
	m_panel = Panel::List;
	m_openSlot = -1;
	m_nameMsgText[0] = 0;
	SetStatus( "" );
	Refresh();
}

std::string CTFVariantsMenu::StateLine( void ) const
{
	std::string s = "TFMENUSTATE variants panel=" + std::string( m_panel == Panel::List ? "list" : "create" ) + " class=" + m_class;
	if( !m_host || !m_choice )
		return s + " open=0";
	const Store &store = m_host->VariantStore();
	const CreateState cs = CreateStateFor( store, m_class.c_str());
	static const char *const kStateName[] = { "enabled", "no-profile", "no-slot", "at-cap" };
	s += " title=\"" + std::string( m_titleText ) + "\" cards=";
	const std::vector<Variant> *vars = VariantsOf( store, m_class.c_str());
	const int n = 1 + ( vars ? (int)vars->size() : 0 );
	const Profile *p = Selected();
	for( int i = 0; i < n; i++ )
	{
		const std::string nm = i == 0 ? std::string( "Default" ) : ( *vars )[i - 1].name;
		const bool used = p && ( VariantUsedIn( *p, m_class.c_str(), i == 0 ? "" : nm.c_str()) & ( 1u << p->selectedLoadout ));
		s += ( i ? "," : "" ) + nm + ( used ? "*" : "" ) + ( i == m_focusCard ? "!" : "" );
	}
	s += " count=" + std::to_string( vars ? vars->size() : 0 ) + "/" + std::to_string( kMaxVariantsPerWeapon ) + " focus=" + std::to_string( m_focusCard )
		+ " create=" + kStateName[(int)cs] + " createGreyed=" + ( m_btnCreate.iFlags & QMF_GRAYED ? "1" : "0" ) + " createHint=\"" + CreateStateText( cs ) + "\"";
	s += " renaming=" + std::to_string( m_renaming );
	if( p )
	{
		s += " loadout=" + std::to_string( p->selectedLoadout + 1 ) + " slotRow=\"" + SlotLabelWithVariant( p->loadouts[p->selectedLoadout], m_choice->slot ) + "\"";
		s += " used=";
		for( int i = 0; i < n; i++ )
			s += ( i ? "," : "" ) + std::string( m_markTxt[i] );
	}
	if( m_panel == Panel::Create )
	{
		s += " slots=";
		for( int i = 0; i < m_slotCount; i++ )
			s += ( i ? "," : "" ) + SlotRowText( m_slots[i], m_chosen[i] );
		s += " openSlot=" + std::to_string( m_openSlot ) + " list=";
		for( int i = 0; i < m_itemCount && m_openSlot >= 0; i++ )
		{
			const tf_weapon_attach::Item *it = tf_weapon_attach::FindItem( m_items[i] );
			s += ( i ? "," : "" ) + std::string( it ? it->displayName : "None" );
		}
		s += " name=\"" + std::string( const_cast<CTFVariantNameField &>( m_nameField ).GetBuffer()) + "\" createEnabled=" + ( CreateReady() ? "1" : "0" ) + " nameMsg=\"" + m_nameMsgText + "\"";
	}
	s += " status=\"" + std::string( m_status ) + "\"";
	return s;
}
