/*
tf_loadout_client.cpp - Tactical Force P15aq.1: see tf_loadout_client.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "hud.h"
#include "utils.h"
#include "parsemsg.h"
#include "tf_loadout_client.h"
#include "tf_loadout_profile.h"
#include "tf_vip_rules.h"
#include <string>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

namespace
{
tf_loadout_profile::Store g_store;
std::string g_dir;
bool g_haveDir = false;

void SendWire( const char *wire )
{
	gEngfuncs.Cvar_Set( tf_loadout_choice::kUserInfoKey, wire );
	gEngfuncs.Con_DPrintf( "TFLOADOUT client wire=%s\n", wire[0] ? wire : "(empty)" );
}

void SendSelected( void )
{
	SendWire( tf_loadout_profile::WireForSelected( g_store ).c_str());
}

// P15aq.3: the verdict of the server for the B change, as the cvar tf_loadout_state = "<verdict> <event> <sequence> <tag>" (the menu reads it).
// The sequence grows on every message, so the screen sees a new reply even when the text is the same.
int g_stateSeq = 0;
double g_bPendingUntil = 0.0;	// B was pressed: the server's next verdict decides whether the screen opens (until this client time)

void SetState( int verdict, int event, int tag )
{
	char text[48];
	snprintf( text, sizeof( text ), "%d %d %d %d", verdict, event, ++g_stateSeq, tag );
	gEngfuncs.Cvar_Set( "tf_loadout_state", text );
}

int TF_MsgLoadout( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pszName, pbuf, iSize );
	const int verdict = READ_BYTE();
	const int event = READ_BYTE();
	const int tag = READ_SHORT() & 0xFFFF;
	END_READ();
	SetState( verdict, event, tag );
	if( g_bPendingUntil > 0.0 )
	{
		const bool fresh = gEngfuncs.GetClientTime() <= g_bPendingUntil;
		g_bPendingUntil = 0.0;
		tf_loadout_choice::UiState st;
		st.verdict = verdict;
		st.event = event;
		const bool open = fresh && tf_loadout_choice::ShouldOpenOnB( st );
		gEngfuncs.Con_DPrintf( "TFLOADOUT client B decision=%s verdict=%s\n", open ? "open" : "nothing", tf_loadout_choice::VerdictName( (tf_loadout_choice::Verdict)verdict ));
		if( open )
			gEngfuncs.pfnClientCmd( "menu_tfloadout_ingame\n" );
	}
	gEngfuncs.Con_DPrintf( "TFLOADOUT client state verdict=%s event=%d tag=%d\n", tf_loadout_choice::VerdictName( (tf_loadout_choice::Verdict)verdict ), event, tag );
	return 1;
}

// the key B (tf_loadout_menu): ask the server for the verdict; the screen opens (menu_tfloadout_ingame, menu_amd64.dll) only on an Allowed answer, otherwise nothing happens
void Menu_f( void )
{
	gEngfuncs.Con_DPrintf( "TFLOADOUT client key maxclients=%d\n", gEngfuncs.GetMaxClients());
	if( gEngfuncs.GetMaxClients() < 1 )
		return;
	g_bPendingUntil = gEngfuncs.GetClientTime() + 1.0;	// the screen opens only if the server answers Allowed (a stale verdict never opens it; locked = B does nothing)
	gEngfuncs.pfnServerCmd( "tf_loadout_status" );
}

void Status_f( void )
{
	gEngfuncs.pfnServerCmd( "tf_loadout_status" );
}

// "Use now": the loadout the screen chose (_tfl holds its wire) is sent to the server, which judges and answers with TFLoadout.
// The wire is quoted: the engine splits an unquoted argument at every comma.
void Apply_f( void )
{
	char cmd[176];
	const int number = gEngfuncs.Cmd_Argc() > 1 ? atoi( gEngfuncs.Cmd_Argv( 1 )) : 0;	// P15co.4: the loadout tab 1..3 from the menu (for the chat notes), 0 = unknown
	if( number >= 1 && number <= 3 )
		snprintf( cmd, sizeof( cmd ), "tf_loadout_apply \"%s\" %d", gEngfuncs.pfnGetCvarString( tf_loadout_choice::kUserInfoKey ), number );
	else
		snprintf( cmd, sizeof( cmd ), "tf_loadout_apply \"%s\"", gEngfuncs.pfnGetCvarString( tf_loadout_choice::kUserInfoKey ));
	gEngfuncs.pfnServerCmd( cmd );
	gEngfuncs.Con_DPrintf( "TFLOADOUT client apply wire=%s\n", gEngfuncs.pfnGetCvarString( tf_loadout_choice::kUserInfoKey ));
}
}

void TF_Loadout_VidInit( void )
{
	gEngfuncs.Cvar_Set( tf_vip_rules::kBanCvar, "" );	// P15ba.4: a new map: the server's TFMode message sets the context again
	SetState( -1, 0, 0 );
}

void TF_Loadout_Reload( void )
{
	g_store = tf_loadout_profile::Store();
	g_haveDir = tf_loadout_profile::Directory( g_dir );
	if( !g_haveDir )
	{
		gEngfuncs.Con_Printf( "Loadout: your saved loadouts could not be read (no folder); you will get the knife only\n" );
		SendWire( "" );
		return;
	}
	const tf_loadout_profile::LoadReport rep = tf_loadout_profile::LoadFile( g_dir, g_store );
	switch( rep.result )
	{
	case tf_loadout_profile::LoadResult::Ok:
		if( rep.droppedProfiles > 0 )
			gEngfuncs.Con_Printf( "Loadout: %d profile(s) in your saved loadouts could not be used\n", rep.droppedProfiles );
		if( rep.renamedSlots > 0 )
			gEngfuncs.Con_DPrintf( "TFLOADOUT profile renamed=%d\n", rep.renamedSlots );
		if( rep.filledMelee > 0 )
			gEngfuncs.Con_DPrintf( "TFLOADOUT profile melee-filled=%d\n", rep.filledMelee );
		if( rep.rejectedPacks > 0 )
			gEngfuncs.Con_DPrintf( "TFLOADOUT profile packs-rejected=%d\n", rep.rejectedPacks );
		if( rep.convertedMags > 0 )	// P15cu.7: the old extra magazines became ammo packs: save the file in the new form at once
		{
			const tf_loadout_profile::SaveResult sr = tf_loadout_profile::SaveFile( g_dir, g_store, false, nullptr );
			gEngfuncs.Con_DPrintf( "TFLOADOUT profile converted mags=%d saved=%d\n", rep.convertedMags, sr == tf_loadout_profile::SaveResult::Ok ? 1 : 0 );
		}
		break;
	case tf_loadout_profile::LoadResult::Missing:
		break;	// a brand-new player: no profile, an empty loadout, nothing to say
	default:
		gEngfuncs.Con_Printf( "Loadout: your saved loadouts could not be read (%s); you will get the knife only\n", rep.detail.c_str());
		break;
	}
	SendSelected();
}

#ifdef TF_DEV_TESTS
namespace
{
using namespace tf_loadout_profile;

void Save( void )
{
	if( !g_haveDir )
		return;
	if( SaveFile( g_dir, g_store, false, nullptr ) != SaveResult::Ok )
		gEngfuncs.Con_Printf( "Loadout: the loadouts could not be saved in %s\n", g_dir.c_str());
	SendSelected();
}

void Show_f( void )
{
	gEngfuncs.Con_Printf( "loadouts: dir=%s profiles=%d selected=%d wire=%s\n", g_dir.c_str(), (int)g_store.profiles.size(), g_store.selectedProfile, WireForSelected( g_store ).c_str());
	for( int i = 0; i < (int)g_store.profiles.size(); i++ )
	{
		const Profile &p = g_store.profiles[i];
		for( int l = 0; l < kLoadouts; l++ )
			gEngfuncs.Con_Printf( "  %s%s #%d%s: %s / %s / %s / %s / %s\n", i == g_store.selectedProfile ? "*" : " ", p.name.c_str(), l + 1, l == p.selectedLoadout ? " (selected)" : "",
				p.loadouts[l].slot[0].c_str(), p.loadouts[l].slot[1].c_str(), p.loadouts[l].slot[2].c_str(), p.loadouts[l].slot[3].c_str(), p.loadouts[l].slot[4].c_str());
	}
}

void Profile_f( void )
{
	if( gEngfuncs.Cmd_Argc() < 2 )
	{
		gEngfuncs.Con_Printf( "usage: tf_dev_loadout_profile <name>\n" );
		return;
	}
	const char *name = gEngfuncs.Cmd_Argv( 1 );
	for( int i = 0; i < (int)g_store.profiles.size(); i++ )
		if( g_store.profiles[i].name == name )
		{
			SelectProfile( g_store, i );
			Save();
			return;
		}
	const NameCheck c = CreateProfile( g_store, name );
	if( c != NameCheck::Ok )
		gEngfuncs.Con_Printf( "tf_dev_loadout_profile: refused (%d)\n", (int)c );
	Save();
}

void Select_f( void )
{
	if( gEngfuncs.Cmd_Argc() < 2 || !SelectLoadout( g_store, atoi( gEngfuncs.Cmd_Argv( 1 )) - 1 ))
		gEngfuncs.Con_Printf( "usage: tf_dev_loadout_select <1-3> (needs a profile)\n" );
	Save();
}

void Set_f( void )
{
	if( gEngfuncs.Cmd_Argc() < 4 )
	{
		gEngfuncs.Con_Printf( "usage: tf_dev_loadout_set <1-3> <primary|secondary|melee|explosive|flash> <classname|->\n" );
		return;
	}
	const int l = atoi( gEngfuncs.Cmd_Argv( 1 )) - 1;
	const char *slotName = gEngfuncs.Cmd_Argv( 2 );
	const char *cls = gEngfuncs.Cmd_Argv( 3 );
	if( g_store.selectedProfile < 0 || l < 0 || l >= kLoadouts )
	{
		gEngfuncs.Con_Printf( "tf_dev_loadout_set: needs a profile and a loadout 1-3\n" );
		return;
	}
	int slot = -1;
	for( int s = 0; s < tf_loadout_choice::kSlotCount; s++ )
		if( !strcmp( slotName, tf_loadout_choice::SlotName( (tf_loadout_choice::Slot)s )))
			slot = s;
	if( slot < 0 )
	{
		gEngfuncs.Con_Printf( "tf_dev_loadout_set: unknown slot %s\n", slotName );
		return;
	}
	// a dev command: any class name is stored as typed (the server judges it), "-" clears
	g_store.profiles[g_store.selectedProfile].loadouts[l].slot[slot] = strcmp( cls, "-" ) ? cls : "";
	Save();
}

void Wire_f( void )
{
	std::string w = gEngfuncs.Cmd_Argc() > 1 ? gEngfuncs.Cmd_Argv( 1 ) : "";
	for( char &c : w )
		if( c == '.' )
			c = ',';	// P15co.4: a script step cannot carry commas (the console splits at them): "." stands for ","
	SendWire( w.c_str());	// raw, bypassing the file (the malformed cases)
}
}
#endif

void TF_Loadout_Init( void )
{
	gEngfuncs.pfnRegisterVariable( tf_loadout_choice::kUserInfoKey, "", FCVAR_USERINFO );
	gEngfuncs.pfnRegisterVariable( "tf_loadout_state", "-1 0 0 0", 0 );	// P15aq.3: not archived
	gEngfuncs.pfnRegisterVariable( tf_vip_rules::kBanCvar, "", 0 );	// P15ba.4: the map context of the loadout screen (the menu sets and reads the same engine cvar), not archived
	gEngfuncs.pfnHookUserMsg( "TFLoadout", TF_MsgLoadout );
	gEngfuncs.pfnAddCommand( "tf_loadout_menu", Menu_f );
	gEngfuncs.pfnAddCommand( "tf_loadout_status", Status_f );
	gEngfuncs.pfnAddCommand( "tf_loadout_apply", Apply_f );
#ifdef TF_DEV_TESTS
	gEngfuncs.pfnAddCommand( "tf_dev_loadout_show", Show_f );
	gEngfuncs.pfnAddCommand( "tf_dev_loadout_profile", Profile_f );
	gEngfuncs.pfnAddCommand( "tf_dev_loadout_select", Select_f );
	gEngfuncs.pfnAddCommand( "tf_dev_loadout_set", Set_f );
	gEngfuncs.pfnAddCommand( "tf_dev_loadout_wire", Wire_f );
#endif
	TF_Loadout_Reload();
}
