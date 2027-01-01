/*
tf_variants_menu.h - Tactical Force P15db.3: the Variants page and the Create page of a gun (menu_amd64.dll)
A full page pushed over the loadout screen (CTFLoadoutMenu). Two panels: List (the Default card and the player's variants: Equip, Rename, Delete;
Create at the top right) and Create (the attachment-slot column, the scope list, the name field, Create and Cancel). The page keeps no data of its own:
it works on the loadout screen's store through ITFVariantsHost, so the file is saved by one owner. Every action is a call into tf_loadout_profile
(CreateVariant, RenameVariant, DeleteVariant, EquipVariant). No attachment text on a variant card (the variant name says it); only the Create page's
slot column names an attachment.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "Framework.h"
#include "Action.h"
#include "tf_menu_action.h"
#include "YesNoMessageBox.h"
#include "Field.h"
#include "tf_loadout_profile.h"
#include "tf_menu_style.h"
#include <string>
#include <vector>

// implemented by the loadout screen
class ITFVariantsHost
{
public:
	virtual ~ITFVariantsHost() {}
	virtual tf_loadout_profile::Store &VariantStore( void ) = 0;
	virtual int SelectedLoadoutIndex( void ) const = 0;	// 0-2 of the selected profile; -1 = no profile
	virtual void VariantsChanged( const char *status, bool warn ) = 0;	// Save(), PushWire(), Refresh(), SetStatus( status )
};

// the name field: a key whose character the variant-name rule refuses is not entered (a pasted text is filtered the same way)
class CTFVariantNameField : public CMenuField
{
public:
	void Char( int key ) override;
};

class CTFVariantsMenu : public CMenuFramework
{
public:
	enum class Panel { List, Create };
	static constexpr int kMaxCards = 1 + tf_loadout_profile::kMaxVariantsPerWeapon;	// the Default and at most 10 variants
	static constexpr int kMaxItems = 4;	// the scope list: None and up to 3 scopes

	CTFVariantsMenu();
	void Show() override;
	void Hide() override;
	bool KeyDown( int key ) override;
	void Draw() override;

	bool Open( ITFVariantsHost *host, const char *classname );	// false for a class that does not open the page
	// the handlers the widgets and tf_dev_loadoutmenu call; true = done, false = refused (the status line says why)
	bool OnEquip( int card );				// 0 = Default, 1.. = the player's variants in creation order (AC4)
	bool OnRenameOpen( int card );				// Default refused
	bool OnRenameOk( const char *name );			// AC5: a refused name keeps the old one and shows VariantCheckText
	void OnRenameCancel( void );
	bool OnDeleteAsk( int card );				// opens the confirm box; Default refused
	bool OnDeleteYes( void );				// the loadouts using it show Default; status "Variant deleted; <n> loadout(s) now use Default"
	void OnDeleteNo( void );
	bool OnCreateOpen( void );				// refused with CreateStateText unless Enabled (AC6)
	bool OnCreateSlot( tf_weapon_attach::SlotKind slot );	// shows that slot's item list (None + ItemsFor)
	bool OnCreateItem( tf_weapon_attach::ItemId item );	// None allowed (clears the slot)
	bool OnCreateOk( const char *name );			// CreateVariant; Ok -> List, the new card focused, status "Variant created", NOT equipped (V14, AC8)
	void OnCreateCancel( void );
	void SetNameText( const char *text );			// puts a text in the name field of the open page (Create: the new name; List while renaming: the new name), filtered like typing (the test-build hook; the field itself is typed)
	void Back( void );
	Panel GetPanel( void ) const { return m_panel; }
	const char *Status( void ) const { return m_status; }
	const char *ClassName( void ) const { return m_class.c_str(); }
	std::string StateLine( void ) const;			// the TFMENUSTATE detail for evidence
	bool IsOpen( void ) const { return m_host != nullptr && IsVisible(); }

	// widget callbacks (the buttons pass their index)
	void OnEquipIndex( int card ) { OnEquip( card ); }
	void OnRenameIndex( int card ) { OnRenameOpen( card ); }
	void OnDeleteIndex( int card ) { OnDeleteAsk( card ); }
	void OnCreateSlotIndex( int slot ) { OnCreateSlot( (tf_weapon_attach::SlotKind)slot ); }
	void OnCreateItemIndex( int item );
	void OnRenameOkButton( void ) { OnRenameOk( m_renameField.GetBuffer()); }
	void OnCreateOkButton( void ) { OnCreateOk( m_nameField.GetBuffer()); }
	void OnCreateButton( void ) { OnCreateOpen(); }
	void OnDeleteYesConfirm( void ) { OnDeleteYes(); }

private:
	void _Init() override;
	void _VidInit() override;
	void Refresh( void );
	void SetStatus( const char *text, bool warn = false );
	CMenuAction &Mk( CMenuAction &a, const char *text, int x, int y, int w, int h, unsigned int color = 0, unsigned int focus = 0, bool inactive = false );
	const tf_loadout_profile::Profile *Selected( void ) const;
	const std::vector<tf_loadout_profile::Variant> *Variants( void ) const;
	int CardCount( void ) const;
	bool CreateReady( void ) const;	// the name field is read through a const_cast (CMenuField::GetBuffer is not const)
	void RefreshCreateEnabled( void );

	ITFVariantsHost *m_host = nullptr;
	std::string m_class;
	const tf_loadout_choice::Choice *m_choice = nullptr;
	Panel m_panel = Panel::List;
	int m_renaming = -1;				// the card being renamed (1..) or -1
	int m_deleteCard = -1;				// the card the confirm box asks about
	int m_focusCard = -1;				// the card drawn focused (the variant just created)
	int m_openSlot = -1;				// the attachment slot whose list is shown on the Create page (-1 = none)
	tf_weapon_attach::ItemId m_chosen[tf_weapon_attach::kSlotKinds] = {};
	tf_weapon_attach::SlotKind m_slots[tf_weapon_attach::kSlotKinds] = {};
	int m_slotCount = 0;
	tf_weapon_attach::ItemId m_items[kMaxItems] = {};	// the list of the open slot; entry 0 is None
	int m_itemCount = 0;
	char m_status[200] = "";
	bool m_statusWarn = false;
	int m_shift = 0;
	HFont m_rowFont = 0;
	int m_rowFontTall = 0;

	// widgets
	CMenuAction m_title, m_btnBack, m_statusLine, m_panelBg, m_createHint, m_countLine, m_hintLine;
	CMenuAction m_renLabel, m_renOk, m_renCancel, m_renMsg;
	CTFVariantNameField m_renameField;
	CMenuAction m_card[kMaxCards], m_cardName[kMaxCards], m_cardPts[kMaxCards], m_cardMark[kMaxCards], m_btnEquip[kMaxCards], m_btnRename[kMaxCards], m_btnDelete[kMaxCards];
	CMenuAction m_cpLeft, m_cpLeftHdr, m_slotBtn[tf_weapon_attach::kSlotKinds], m_cpMid, m_cpMidHdr, m_cpMidHint, m_itemBtn[kMaxItems];
	CMenuAction m_cpRight, m_nameLabel, m_nameMsg, m_nameHint, m_cpCancel;
	CTFReadableAction m_btnCreate, m_cpOk;	// P15db.6: a greyed button stays readable
	CTFVariantNameField m_nameField;
	CMenuYesNoMessageBox m_confirm;

	// text buffers (the items keep pointers)
	std::string m_lastNameText;			// P15db.6: the name field as last drawn; a change clears the name error
	char m_titleText[96] = "", m_statusBuf[200] = "", m_createHintText[64] = "", m_countText[40] = "", m_hintText[160] = "", m_renMsgText[80] = "", m_nameMsgText[80] = "",
		m_confirmText[120] = "", m_slotText[tf_weapon_attach::kSlotKinds][40] = {}, m_midHdrText[40] = "", m_itemText[kMaxItems][24] = {};
	char m_nameTxt[kMaxCards][40] = {}, m_ptsTxt[kMaxCards][24] = {}, m_markTxt[kMaxCards][40] = {};
	std::string m_cardNames[kMaxCards];			// the variant name of each card ("" = Default)
	unsigned m_usedBits[kMaxCards] = {};			// the loadouts of the selected profile that hold this card
	int m_cardsShown = 0;
};

CTFVariantsMenu *TF_VariantsMenu( void );		// the one instance (null before the menu is built)
