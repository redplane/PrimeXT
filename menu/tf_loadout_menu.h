/*
tf_loadout_menu.h - Tactical Force P15aq.2: the loadout screen of the game's menu (menu_amd64.dll, command menu_tfloadout)
Profiles and the 3 loadouts of the selected profile on the left, the catalogue of weapons on the right. Every action is a call into
tf_loadout_profile (shared with the client and the server), then a save, then a refresh. In game (a connection is active) the screen is
read-only: no Remove, no catalogue, no profile changes, only the tabs 1-3 (human decision 2026-12-09; P15aq.3 adds "Use now").

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "Framework.h"
#include "Action.h"
#include "YesNoMessageBox.h"
#include "Field.h"
#include "tf_loadout_profile.h"
#include "tf_loadout_ui.h"
#include "tf_menu_style.h"
#include "tf_variants_menu.h"
#include <string>
#include <vector>

class CTFLoadoutMenu : public CMenuFramework, public ITFVariantsHost
{
public:
	enum class Mode { PreJoin, InGame };
	enum class Edit { None, New, Rename };

	CTFLoadoutMenu();
	void Show() override;
	void Hide() override;					// P15az.3: puts ui_renderworld back (D2), then CMenuFramework::Hide
	bool KeyDown( int key ) override;
	void Draw() override;

	// handlers: the widgets and tf_dev_loadoutmenu call exactly these. true = done, false = refused (the status line says why)
	bool OnCard( const char *classname );
	bool OnRemove( tf_loadout_choice::Slot slot );
	// P15db.3 (V1, V2): a Primary or Secondary gun card (and its Variants button) opens the gun's page; a click no longer places these guns (OnCard still places, for the hooks and the other cards)
	bool OnVariantsOpen( const char *classname );
	tf_loadout_profile::Store &VariantStore( void ) override { return m_store; }
	int SelectedLoadoutIndex( void ) const override { const tf_loadout_profile::Profile *p = Selected(); return p ? p->selectedLoadout : -1; }
	void VariantsChanged( const char *status, bool warn ) override;
	int PointsLeft( void ) const { return m_pointsLeft; }
	bool PointsLow( void ) const { return m_barLow; }
	bool OnGrenadeCount( tf_loadout_choice::Slot slot, int delta );	// P15bv.4: the "-" and "+" of a grenade cell (1 to 5); pre-join only; false when refused (the status line says why)
	bool OnPackStep( int type, int delta );			// P15cu.8: the "-" and "+" of an ammo pack card (type = tf_ammo_packs index); pre-join only; false when refused (the status line says why)
	bool OnPackStepAt( int slot, int delta );		// P15cu.8: the button of the pack card shown in window slot `slot`
	bool OnTab( int loadout );				// 0-2
	bool OnFilter( tf_loadout_choice::Filter f );
	bool OnScroll( int notches );				// P15bv.1: the wheel; notches > 0 scroll down. false when the tab does not scroll or the screen is in game
	bool OnScrollTo( int row );				// P15bv.1: the bar (track click, drag); clamped. false in game
	int ScrollRow( void ) const { return m_scrollRow; }
	int ScrollMax( void ) const;
	bool OnProfileSelect( int index );
	bool OnProfileNew( const char *name );
	bool OnProfileRename( const char *name );
	bool OnProfileDelete( void );				// after the confirm box
	bool OnUseNow( void );					// P15aq.3: "Use now": asks the server (tf_loadout_apply); it judges. false = refused here (the status line says why)
	void ReloadFile( void );
	void Close( void );
	void Acknowledge( void );				// the OK of the "could not be read" box (the test build can press it without a mouse)

	const tf_loadout_profile::Store &Store( void ) const { return m_store; }
	Mode GetMode( void ) const { return m_mode; }
	const char *Status( void ) const { return m_status; }
	std::string StateLine( void ) const;			// one line describing what the screen shows (evidence)
	const tf_loadout_choice::UiState &ServerState( void ) const { return m_state; }
	int InUseTab( void ) const { return m_inUse; }		// 0-2, -1 unknown
	bool UseNowEnabled( void ) const;

	// P15da.2: the Change button (in a game only): the list of saved profiles, the confirm box with the preview, the server's answer.
	// true = done, false = refused (the hint line says why). The widgets and tf_dev_loadoutmenu call exactly these.
	enum class Overlay { None, Picker, Confirm };
	bool OnChangeOpen( void );				// the button: opens the list (enabled button only)
	bool OnChangePick( int index );				// a row of the list (0-based); the profile in use and an invalid one are refused; a valid one opens the confirm box
	bool OnChangeYes( void );				// the confirm box's Yes: asks the client (tf_loadout_profile_change), which asks the server
	void OnChangeNo( void );				// the confirm box's No: back to the list, nothing sent
	void OnChangeCancel( void );				// the list's Cancel: closes it, nothing sent
	Overlay GetOverlay( void ) const { return m_overlay; }
	tf_loadout_lock::ButtonWhy ChangeWhy( void ) const { return tf_loadout_lock::ButtonFor( m_prof ).why; }
	int ChangesLeft( void ) const { return m_prof.left; }
	const char *ChangeNote( void ) const { return m_changeNote; }
	bool OnTabKey( int tab );				// P15az.3: the key path (1, 2, 3): select, ask the server, close; true = handled
	bool TranslucentNow( void ) const { return m_mode == Mode::InGame; }	// P15az.3: over a game the see-through colour set is used
	bool RenderWorldOwned( void ) const { return m_renderWorldOwned; }

	// widget callbacks
	void OnCardIndex( int index );
	void OnCardVariants( int index ) { OnCardIndex( index ); }	// the Variants button: the same click as the card body
	void OnTrackClick( void );				// P15bv.1: a click on the bar's track: one page towards the click
	void OnThumbPress( void );				// P15bv.1: starts a thumb drag
	void OnNameOk( void );
	void OnNameCancel( void );
	void OnDeleteAsk( void );
	void OnDeleteYes( void );
	void BeginEdit( Edit e );

private:
	void _Init() override;
	void _VidInit() override;
	void Save( void );
	void Refresh( void );
	void PushWire( void );
	void SetStatus( const char *text, bool warn = false );
	void PollState( void );					// the cvar tf_loadout_state (the server's verdict) changed: show it
	void RefreshState( void );				// the in-game lines under the rows
	void RecomputeView( void );				// P15da.2: which profile the in-game screen shows (the registered one)
	void OnProfileState( const tf_loadout_lock::UiState &s );	// P15da.2: the client's tf_loadout_profile_state changed
	void RefreshChange( void );				// the Change button, its hint and the two overlays
	void CloseOverlays( void );
	void FillConfirm( void );
	void SetChangeNote( const char *text, bool warn );
	CMenuAction &MkOv( CMenuAction &a, const char *text, int x, int y, int w, int h, unsigned int color, unsigned int focus, bool inactive );	// an overlay widget: opaque colours (never softened)
	void ApplyLook( void );					// P15az.3: the colour set of every filled widget for the current mode
	unsigned int Look( unsigned int color ) const { return TranslucentNow() ? tf_menu_style::ingame::Soften( color ) : color; }
	void RestoreRenderWorld( void );
	CMenuAction &Mk( CMenuAction &a, const char *text, int x, int y, int w, int h, unsigned int color = 0, unsigned int focus = 0, bool inactive = false );
	const tf_loadout_profile::Profile *Selected( void ) const;

	// P15da.2
	tf_loadout_lock::UiState m_prof;			// the client's mirror of the server's answer (tf_loadout_profile_state)
	int m_viewIndex = -1;					// in a game: the index in m_store of the profile shown (-1 = a rebuilt one or none)
	bool m_viewLocked = false;				// the registered set matches no saved profile: m_lockedView is shown
	tf_loadout_profile::Profile m_lockedView;
	Overlay m_overlay = Overlay::None;
	int m_pickIndex = -1;
	CTFReadableAction m_btnChange;
	CMenuAction m_changeHint;
	CMenuAction m_ovBack, m_pickPanel, m_pickTitle, m_pickRow[tf_loadout_profile::kMaxProfiles], m_pickCancel;
	CMenuAction m_cfPanel, m_cfTitle, m_cfLine[6], m_cfYes, m_cfNo;
	char m_changeLabel[32] = "", m_changeHintText[160] = "", m_changeNote[160] = "", m_pickTitleText[48] = "Choose a profile", m_pickText[tf_loadout_profile::kMaxProfiles][140] = {}, m_cfTitleText[140] = "", m_cfText[6][200] = {};
	bool m_changeNoteWarn = false;

	tf_loadout_profile::Store m_store;
	std::string m_dir;
	bool m_haveDir = false;
	bool m_unreadable = false;
	bool m_unreadableShown = false;
	std::string m_unreadableWhy;
	Mode m_mode = Mode::PreJoin;
	Edit m_edit = Edit::None;
	tf_loadout_choice::Filter m_filter = tf_loadout_choice::Filter::All;
	char m_status[200] = "";
	bool m_statusWarn = false;

	// items (drawn in this order)
	CMenuAction m_title, m_profLabel, m_profPrev, m_profNext, m_btnNew, m_btnRename, m_btnDelete, m_btnBack;
	CMenuAction m_editLabel, m_editOk, m_editCancel, m_editMsg;
	CMenuField m_editField;
	CMenuAction m_leftPanel, m_rightPanel, m_leftHint;
	CMenuAction m_tab[tf_loadout_profile::kLoadouts];
	CMenuAction m_noProfile, m_btnCreate;
	CMenuAction m_rowBg[tf_loadout_choice::kSlotCount], m_rowKind[tf_loadout_choice::kSlotCount], m_rowName[tf_loadout_choice::kSlotCount], m_rowRemove[tf_loadout_choice::kSlotCount];
	CMenuAction m_filterBtn[tf_loadout_choice::kFilterCount];
	CMenuAction m_cntMinus[2], m_cntPlus[2];
	CMenuAction m_packMinus[tf_menu_style::kVisibleCards], m_packPlus[tf_menu_style::kVisibleCards];	// P15cu.8: the "-" and "+" laid over the ammo pack card shown in that window slot
	CMenuAction m_cardWarn[tf_menu_style::kVisibleCards];	// P15cu.8: "(No gun compatible)" on a pack card
	int m_packTypeAt[tf_menu_style::kVisibleCards];		// the pack type the card in that window slot shows (-1 = a catalogue card or none)
	int m_packOrder[tf_loadout_choice::kPackTypes] = {};	// the pack cards' order now (tf_ammo_packs::DisplayOrder)
	char m_warnText[tf_menu_style::kVisibleCards][24] = {};
	CMenuAction m_rowCost[tf_loadout_choice::kSlotCount], m_cardCost[tf_menu_style::kVisibleCards];	// P15bv.5: the points of a filled slot / of a catalogue item, right-aligned on the title line
	CMenuAction m_barTrack, m_barFill, m_barText;	// P15bv.5: the points bar		// P15bv.4: the count buttons of the explosive (0) and flash (1) cells
	CMenuAction m_card[tf_menu_style::kVisibleCards], m_cardKind[tf_menu_style::kVisibleCards], m_cardMark[tf_menu_style::kVisibleCards];
	CMenuAction m_cardVar[tf_menu_style::kVisibleCards];	// P15db.3: the Variants button laid over the kind line of a gun card
	bool m_cardOpens[tf_menu_style::kVisibleCards] = {};	// the card in that window slot opens a Variants page
	CMenuAction m_scrollTrack, m_scrollThumb;		// P15bv.1
	CMenuAction m_emptyNote, m_readOnlyNote, m_statusLine;
	CMenuAction m_inUseLine, m_stateLine, m_useHint;
	CTFReadableAction m_btnUse;	// P15aq.3
	tf_loadout_choice::UiState m_state;
	// P15az.3
	struct Filled { CMenuAction *item; unsigned int color, focus; };
	std::vector<Filled> m_filled;				// every widget with a background fill, with its opaque colours
	bool m_renderWorldOwned = false;			// we set ui_renderworld and must put it back
	char m_renderWorldSaved[16] = "";
	int m_closeOnAppliedSeq = -1;				// the tf_loadout_state sequence after which an Applied event closes the screen (-1 = none)
	int m_keyApplyAt = 0;					// menu real time (ms) of the key request; 1000 ms without an answer closes the screen
	int m_inUse = -1;
	bool m_hadProfile = false;
	CMenuYesNoMessageBox m_confirm, m_alert;

	// text buffers (the items keep pointers)
	char m_profText[96] = "", m_rowText[tf_loadout_choice::kSlotCount][80] = {}, m_cardText[tf_menu_style::kVisibleCards][40] = {}, m_markText[tf_menu_style::kVisibleCards][40] = {},
		m_kindText[tf_menu_style::kVisibleCards][40] = {}, m_confirmText[96] = "", m_alertText[260] = "", m_statusText[200] = "", m_editMsgText[64] = "", m_noProfileText[96] = "",
		m_inUseText[48] = "", m_stateText[120] = "", m_hintText[200] = "";
	const char *m_cardClass[tf_menu_style::kVisibleCards] = {};
	bool m_banZombie = false;				// P15ci.1: the context is "zombie": only the shield is not available
	bool m_banVip = false;					// P15ba.4: the context cvar tf_loadout_ban is "vip": shields, sniper rifles and explosive grenades are not available (VIP rounds on as_ maps)
	bool m_cardBanned[tf_menu_style::kVisibleCards] = {};
	bool m_rowBanned[tf_loadout_choice::kSlotCount] = {};
	char m_rowCostText[tf_loadout_choice::kSlotCount][16] = {}, m_cardCostText[tf_menu_style::kVisibleCards][16] = {}, m_barLabel[40] = "";
	int m_barFillW = 0, m_pointsLeft = 10;
	bool m_barLow = false;
	bool LoadoutUsable( int loadout, char *why, int size ) const;	// P15bv.5: the server's rule on the wire of this loadout
	int m_cardCount = 0;					// the cards shown now (visible widgets)
	std::vector<int> m_filtered;				// P15bv.1: catalogue indices of the current filter (no cap)
	int m_scrollRow = 0;
	bool m_dragging = false;
	int m_dragGrabDy = 0;					// layout units from the thumb top to the cursor when the drag began
	int m_thumbY = 0, m_thumbH = 0;				// the thumb now (layout units)
	void RefreshThumb( void );
	void PollDrag( void );
	int CursorLayoutY( void ) const;
	int m_shift = 0;
	HFont m_rowFont = 0;
	HFont m_smallFont = 0;				// P15cu.8: 12 px, the pack cards' info lines and the gun rows
	int m_smallFontTall = 0;
	int m_rowFontTall = 0;
};
