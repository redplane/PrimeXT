/*
tf_multiplayer_menu.cpp - Tactical Force P15be.1: the Multiplayer screen

Replaces mainui's menus/Multiplayer.cpp (the PrimeXT CMakeLists removes that file from the menu library, so mainui needs no edit).
Buttons: Create server, Join server, Loadouts, Customize, Controls, Done. Loadouts moved here from the Create server screen (P15be.1);
it opens the loadout screen with no map context (menu_tfloadout, menu/tf_loadout_menu.cpp), in a game too.

Based on mainui_cpp menus/Multiplayer.cpp:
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
#include "YesNoMessageBox.h"
#include "keydefs.h"
#include "PlayerIntroduceDialog.h"

#define ART_BANNER			"gfx/shell/head_multi"

class CTFMultiplayerMenu : public CMenuFramework
{
public:
	CTFMultiplayerMenu() : CMenuFramework( "CMenuMultiplayer" ) { }

	void Show() override
	{
		CMenuFramework::Show();

		if( EngFuncs::GetCvarFloat( "menu_mp_firsttime2" ) && EngFuncs::GetCvarFloat( "cl_nopred" ) )
		{
			EngFuncs::CvarSetValue( "cl_nopred", 0.0f );
		}

		if( !UI::Names::CheckIsNameValid( EngFuncs::GetCvarString( "name" ) ) )
		{
			UI_PlayerIntroduceDialog_Show( this );
		}
	}

private:
	void _Init() override;
};

void CTFMultiplayerMenu::_Init( void )
{
	banner.SetPicture( ART_BANNER );
	AddItem( banner );

	// P15ax.2: Create server and Join server run console commands the mod's menu code registers (menu/tf_menu_entry.cpp)
	CMenuPicButton *createServer = AddButton( "Create server", "Start a server, visible on the LAN and the Internet", PC_LAN_GAME, CEventCallback(), QMF_NOTIFY );
	createServer->onReleased.SetCommand( false, "menu_tfcreateserver\n" );
	CMenuPicButton *joinServer = AddButton( "Join server", "Find a Tactical Force server and join it", PC_INET_GAME, CEventCallback(), QMF_NOTIFY );
	joinServer->onReleased.SetCommand( false, "menu_tfjoinserver\n" );
	// P15be.1: Loadouts (was in Create server); menu_tfloadout clears the as_ ban context, the screen marks nothing before a game
	CMenuPicButton *loadouts = AddButton( "Loadouts", "Set up your profiles and weapon loadouts", PC_CUSTOMIZE, CEventCallback(), QMF_NOTIFY );
	loadouts->onReleased.SetCommand( false, "menu_tfloadout\n" );
	AddButton( L( "GameUI_GameMenu_Customize" ), "Choose your player name, spray and crosshair", PC_CUSTOMIZE, UI_PlayerSetup_Menu, QMF_NOTIFY );
	AddButton( L( "Controls" ), L( "Change keyboard and mouse settings" ), PC_CONTROLS, UI_Controls_Menu, QMF_NOTIFY );
	AddButton( L( "Done" ), "Go back to the main menu", PC_DONE, VoidCb( &CTFMultiplayerMenu::Hide ), QMF_NOTIFY );
}

ADD_MENU( menu_multiplayer, CTFMultiplayerMenu, UI_MultiPlayer_Menu );
