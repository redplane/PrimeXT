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
#include "tf_loadout_ui.h"
#include "tf_vip_rules.h"
#include "tf_variant_names.h"
#include <string>
#include <vector>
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

// P15db.2 (V19): the variant names go just before the wire they belong to (nothing for a loadout of Default guns: the same bytes as before)
void SendNameSends( const std::vector<tf_loadout_profile::NameSend> &list )
{
	for( const tf_loadout_profile::NameSend &n : list )
		TF_Loadout_SendNames( n.wire.c_str(), n.names.name[0], n.names.name[1] );
}

void SendSelected( void )
{
	SendNameSends( tf_loadout_profile::NameSendsForSelected( g_store ));
	SendWire( tf_loadout_profile::WireForSelected( g_store ).c_str());
}

bool ReadFile( void );	// reads the profile file into g_store; false when there is no folder (the empty wire is sent then)

// P15aq.3: the verdict of the server for the B change, as the cvar tf_loadout_state = "<verdict> <event> <sequence> <tag>" (the menu reads it).
// The sequence grows on every message, so the screen sees a new reply even when the text is the same.
int g_stateSeq = 0;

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
	gEngfuncs.Con_DPrintf( "TFLOADOUT client state verdict=%s event=%d tag=%d\n", tf_loadout_choice::VerdictName( (tf_loadout_choice::Verdict)verdict ), event, tag );
	return 1;
}

// P15da.2: the server's answer to the profile this client registered (task 90) and the Change in progress. Mirrored in the cvar
// tf_loadout_profile_state (tf_loadout_lock::FormatUiState); the registered wires in tf_loadout_profile_w1..w3 and _sel. The menu reads them.
namespace tl = tf_loadout_lock;
tl::UiState g_ui;
int g_mapSeq = 0, g_registeredMap = -1;
double g_sentAt = 0.0;		// client time of the last registration / Change (0 = nothing waits for an answer)
bool g_pendingOn = false;	// a Change is waiting for its answer
unsigned g_pendingTag = 0;	// the SetTag of the profile asked for

void Publish( void )
{
	char text[96];
	++g_ui.seq;
	g_ui.mapSeq = g_mapSeq;
	if( tl::FormatUiState( g_ui, text, sizeof( text )) > 0 )
		gEngfuncs.Cvar_Set( "tf_loadout_profile_state", text );
}

const char *PhaseName( tl::Phase p )
{
	return p == tl::Phase::Waiting ? "waiting" : p == tl::Phase::Known ? "known" : p == tl::Phase::Pending ? "pending" : "unsupported";
}

// tf_loadout_profile 1 "<w1>" "<w2>" "<w3>" <selected 1-3>: every wire quoted, "" for an empty one (the name is never sent, L11)
void SendProfile( const tf_loadout_profile::Profile *p )
{
	char cmd[512];
	tl::ProfileSet set;
	tl::Clear( set );
	if( p )
		set = tl::SetOf( *p );
	if( p )
		SendNameSends( tf_loadout_profile::NameSendsForProfile( *p ));	// P15db.2: the names of the 3 loadouts, the selected one last, before the registration
	snprintf( cmd, sizeof( cmd ), "tf_loadout_profile %d \"%s\" \"%s\" \"%s\" %d", tl::kRequestVersion, set.wire[0], set.wire[1], set.wire[2], set.selected + 1 );
	gEngfuncs.pfnServerCmd( cmd );
}

const tf_loadout_profile::Profile *SelectedProfile( void )
{
	return g_store.selectedProfile >= 0 && g_store.selectedProfile < (int)g_store.profiles.size() ? &g_store.profiles[g_store.selectedProfile] : nullptr;
}

int TF_MsgLoadSet( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pszName, pbuf, iSize );
	const int index = READ_BYTE();
	const int selected = READ_BYTE();
	const char *wire = READ_STRING();
	END_READ();
	if( index >= 0 && index < 3 )
	{
		char name[32];
		snprintf( name, sizeof( name ), "tf_loadout_profile_w%d", index + 1 );
		gEngfuncs.Cvar_Set( name, wire ? wire : "" );
		char sel[8];
		snprintf( sel, sizeof( sel ), "%d", selected );
		gEngfuncs.Cvar_Set( "tf_loadout_profile_sel", sel );
	}
	return 1;
}

int TF_MsgLoadProf( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pszName, pbuf, iSize );
	const int left = READ_BYTE();
	const int event = READ_BYTE();
	const int reason = READ_BYTE();
	const int flags = READ_BYTE();
	const int tag = READ_SHORT() & 0xFFFF;
	END_READ();
#ifdef TF_DEV_TESTS
	if( gEngfuncs.pfnGetCvarFloat( "tf_dev_loadout_profile_noanswer" ) != 0.0f )
	{
		gEngfuncs.Con_DPrintf( "TFLOADOUT client profile answer dropped (tf_dev_loadout_profile_noanswer)\n" );
		return 1;
	}
#endif
	g_ui.left = left > tl::kChangesPerMap ? tl::kChangesPerMap : left;
	g_ui.event = event >= 0 && event <= (int)tl::ProfileEvent::Refused ? (tl::ProfileEvent)event : tl::ProfileEvent::Status;
	g_ui.reason = reason >= 0 && reason <= (int)tl::Refusal::Malformed ? (tl::Refusal)reason : tl::Refusal::None;
	g_ui.flags = flags & 15;
	g_ui.tag = (unsigned)tag;
	const bool answer = g_ui.event == tl::ProfileEvent::Changed || g_ui.event == tl::ProfileEvent::Same || g_ui.event == tl::ProfileEvent::Refused;
	if( g_pendingOn && answer )
	{
		if( g_ui.event == tl::ProfileEvent::Changed )
		{
			const int idx = tl::FindViewProfile( g_store, g_pendingTag );	// L9: the accepted profile is now the selected one in the saved file
			if( idx >= 0 )
			{
				tf_loadout_profile::SelectProfile( g_store, idx );
				if( !g_haveDir || tf_loadout_profile::SaveFile( g_dir, g_store, false, nullptr ) != tf_loadout_profile::SaveResult::Ok )
					gEngfuncs.Con_DPrintf( "TFLOADOUT client profile save-failed dir=%s\n", g_dir.c_str());	// the change stays accepted on the server
				SendSelected();
			}
			else
				gEngfuncs.Con_DPrintf( "TFLOADOUT client profile changed-but-not-found tag=%u\n", g_pendingTag );
		}
		g_pendingOn = false;
		g_sentAt = 0.0;
	}
	if( g_pendingOn )
		g_ui.phase = tl::Phase::Pending;	// a status push while a Change waits does not end the wait
	else
	{
		g_ui.phase = tl::Phase::Known;
		if( !answer )
			g_sentAt = 0.0;
	}
	Publish();
	gEngfuncs.Con_DPrintf( "TFLOADOUT client profile answer event=%s reason=%s left=%d flags=%d tag=%d\n", tl::EventName( g_ui.event ), tl::RefusalName( g_ui.reason ), g_ui.left, g_ui.flags, tag );
	return 1;
}

// tf_loadout_profile_change <index> <tag> (the menu's Yes): the profile at that index of the file, when it still has that tag, is asked for
void ChangeRequest( int index, unsigned tag )
{
	const tl::ChangeButton b = tl::ButtonFor( g_ui );
	if( b.why != tl::ButtonWhy::Enabled )
	{
		gEngfuncs.Con_DPrintf( "TFLOADOUT client profile change-ignored why=%s\n", tl::ButtonWhyName( b.why ));
		Publish();	// the screen leaves its own wait
		return;
	}
	ReadFile();
	if( index < 0 || index >= (int)g_store.profiles.size() || tl::SetTag( tl::SetOf( g_store.profiles[index] )) != tag )
	{
		gEngfuncs.Con_DPrintf( "TFLOADOUT client profile change-stale index=%d tag=%u\n", index, tag );
		Publish();
		return;
	}
	g_pendingOn = true;
	g_pendingTag = tag;
	g_sentAt = gEngfuncs.GetClientTime();
	SendProfile( &g_store.profiles[index] );
	g_ui.phase = tl::Phase::Pending;
	Publish();
	gEngfuncs.Con_DPrintf( "TFLOADOUT client profile send why=change index=%d tag=%u\n", index, tag );
}

void Change_f( void )
{
	if( gEngfuncs.Cmd_Argc() < 3 )
		return;
	ChangeRequest( atoi( gEngfuncs.Cmd_Argv( 1 )), (unsigned)strtoul( gEngfuncs.Cmd_Argv( 2 ), nullptr, 10 ));
}

// the menu asks through the cvar tf_loadout_profile_req = "<n> <index> <tag>" (n grows with every request): the console buffer may hold commands ahead of a queued
// command (a script with waits), a cvar is seen by the next frame whatever the buffer holds. The command above does the same for a typed request.
int g_lastReq = 0;
void PollRequest( void )
{
	int n = 0, index = -1;
	unsigned tag = 0;
	if( sscanf( gEngfuncs.pfnGetCvarString( "tf_loadout_profile_req" ), "%d %d %u", &n, &index, &tag ) != 3 || n == g_lastReq )
		return;
	g_lastReq = n;
	gEngfuncs.Con_DPrintf( "TFLOADOUT client profile request n=%d index=%d tag=%u\n", n, index, tag );
	ChangeRequest( index, tag );
}

// the key B (tf_loadout_menu): in a game the screen always opens (P15da.2, L7; menu_tfloadout_ingame, menu_amd64.dll); the screen asks the server for the verdict itself
void Menu_f( void )
{
	const bool inGame = gEngfuncs.GetMaxClients() >= 1;
	gEngfuncs.Con_DPrintf( "TFLOADOUT client key maxclients=%d\n", gEngfuncs.GetMaxClients());
	const bool open = tf_loadout_choice::BOpensScreen( inGame );
	const tf_loadout_choice::UiState last = tf_loadout_choice::ParseState( gEngfuncs.pfnGetCvarString( "tf_loadout_state" ));
	gEngfuncs.Con_DPrintf( "TFLOADOUT client B decision=%s verdict=%s\n", open ? "open" : "nothing", last.verdict < 0 ? "waiting" : tf_loadout_choice::VerdictName( (tf_loadout_choice::Verdict)last.verdict ));
	if( open )
		gEngfuncs.pfnClientCmd( "menu_tfloadout_ingame\n" );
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
	{	// P15db.2: the names of the loadout being applied, found in the file by its wire (the tab first); the file is read without sending anything
		std::string dir;
		tf_loadout_profile::Store st;
		tf_variant_names::Names names;
		const char *wire = gEngfuncs.pfnGetCvarString( tf_loadout_choice::kUserInfoKey );
		if( tf_loadout_profile::Directory( dir ) && tf_loadout_profile::LoadFile( dir, st ).result == tf_loadout_profile::LoadResult::Ok && tf_loadout_profile::NamesForWire( st, wire, number - 1, names ))
			TF_Loadout_SendNames( wire, names.name[0], names.name[1] );
	}
	gEngfuncs.pfnServerCmd( cmd );
	gEngfuncs.Con_DPrintf( "TFLOADOUT client apply wire=%s\n", gEngfuncs.pfnGetCvarString( tf_loadout_choice::kUserInfoKey ));
}
}

void TF_Loadout_VidInit( void )
{
	gEngfuncs.Cvar_Set( tf_vip_rules::kBanCvar, "" );	// P15ba.4: a new map: the server's TFMode message sets the context again
	SetState( -1, 0, 0 );
	// P15da.2: a new map (single-player transitions and loaded saves too): the server has forgotten the profile, the registration is sent again at its InitHUD
	const int seq = g_ui.seq;
	g_ui = tl::UiState();
	g_ui.seq = seq;
	g_mapSeq++;
	g_pendingOn = false;
	g_sentAt = 0.0;
	for( int i = 1; i <= 3; i++ )
	{
		char name[32];
		snprintf( name, sizeof( name ), "tf_loadout_profile_w%d", i );
		gEngfuncs.Cvar_Set( name, "" );
	}
	gEngfuncs.Cvar_Set( "tf_loadout_profile_sel", "0" );
	Publish();
}

// P15da.2 (AC11, L3): once per map, at the first InitHUD after VidInit, the selected profile's 3 loadouts and the selected one are sent to the server
// (never the name), free; a respawn never sends it again. The registration goes out before _tfl is set.
void TF_Loadout_OnInitHUD( void )
{
	if( g_registeredMap == g_mapSeq || gEngfuncs.GetMaxClients() < 1 )
		return;
	g_registeredMap = g_mapSeq;
	const bool have = ReadFile();
	const tf_loadout_profile::Profile *p = have ? SelectedProfile() : nullptr;
	SendProfile( p );
	g_ui.phase = tl::Phase::Waiting;
	g_sentAt = gEngfuncs.GetClientTime();
	Publish();
	gEngfuncs.Con_DPrintf( "TFLOADOUT client profile send why=%s sel=%d tag=%u\n", g_mapSeq <= 1 ? "join" : "map", p ? p->selectedLoadout + 1 : 0, p ? tl::SetTag( tl::SetOf( *p )) : 0u );
	if( have )
		SendSelected();
}

// P15da.2: the two waits of the screen: a registration nobody answers is an old server, a Change nobody answers comes back (a late answer still applies)
void TF_Loadout_Frame( double time )
{
	(void)time;
	PollRequest();
	if( g_sentAt <= 0.0 )
		return;
	const double now = gEngfuncs.GetClientTime();
	if( now < g_sentAt )
	{
		g_sentAt = now;	// the clock restarted
		return;
	}
	if( now - g_sentAt < tl::kAnswerTimeout )
		return;
	const tl::Phase was = g_ui.phase;
	if( was == tl::Phase::Waiting )
		g_ui.phase = tl::Phase::Unsupported;
	else if( was == tl::Phase::Pending )
	{
		g_ui.phase = tl::Phase::Known;
		g_ui.event = tl::ProfileEvent::Status;	// no answer: the screen tells it apart from an accepted, same or refused one
		g_pendingOn = false;
	}
	else
	{
		g_sentAt = 0.0;
		return;
	}
	g_sentAt = 0.0;
	Publish();
	gEngfuncs.Con_DPrintf( "TFLOADOUT client profile timeout phase=%s\n", PhaseName( was ));
}

namespace
{
bool ReadFile( void )
{
	g_store = tf_loadout_profile::Store();
	g_haveDir = tf_loadout_profile::Directory( g_dir );
	if( !g_haveDir )
	{
		gEngfuncs.Con_Printf( "Loadout: your saved loadouts could not be read (no folder); you will get the knife only\n" );
		SendWire( "" );
		return false;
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
		if( rep.droppedVariants > 0 || rep.variantFallbacks > 0 )	// P15db.2 (AC5): repaired on reading, saved at once (the P15cu.7 rule)
		{
			const tf_loadout_profile::SaveResult sr = tf_loadout_profile::SaveFile( g_dir, g_store, false, nullptr );
			gEngfuncs.Con_DPrintf( "TFLOADOUT profile variants dropped=%d fallback=%d saved=%d\n", rep.droppedVariants, rep.variantFallbacks, sr == tf_loadout_profile::SaveResult::Ok ? 1 : 0 );
		}
		break;
	case tf_loadout_profile::LoadResult::Missing:
		break;	// a brand-new player: no profile, an empty loadout, nothing to say
	default:
		gEngfuncs.Con_Printf( "Loadout: your saved loadouts could not be read (%s); you will get the knife only\n", rep.detail.c_str());
		break;
	}
	return true;
}
}

void TF_Loadout_Reload( void )
{
	if( ReadFile())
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
		gEngfuncs.Con_Printf( "usage: tf_dev_loadout_set <1-3> <primary|secondary|melee|explosive|flash> <classname|-> [variant name]\n" );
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
	{	// P15db.2: an optional variant name (a gun slot only); a name that does not exist in the file's variants reads as Default
		Loadout &ld = g_store.profiles[g_store.selectedProfile].loadouts[l];
		for( int k = 0; k < tf_loadout_choice::kAttachSlots; k++ )
			if( k == slot )
				ld.variant[k] = gEngfuncs.Cmd_Argc() > 4 ? gEngfuncs.Cmd_Argv( 4 ) : "";
		ResolveVariants( g_store );
	}
	Save();
}

// tf_dev_variant <create|rename|delete> <classname> "<name>" [scope token | new name]: drives the store functions and saves (evidence only)
void Variant_f( void )
{
	if( gEngfuncs.Cmd_Argc() < 4 )
	{
		gEngfuncs.Con_Printf( "usage: tf_dev_variant <create|rename|delete> <classname> \"<name>\" [scope token | new name]\n" );
		return;
	}
	const char *op = gEngfuncs.Cmd_Argv( 1 ), *cls = gEngfuncs.Cmd_Argv( 2 ), *name = gEngfuncs.Cmd_Argv( 3 );
	VariantCheck c = VariantCheck::NotFound;
	int fell = 0;
	if( !strcmp( op, "create" ))
	{
		tf_weapon_attach::Mounted m;
		if( gEngfuncs.Cmd_Argc() > 4 )
			if( const tf_weapon_attach::Item *it = tf_weapon_attach::FindItemByToken( gEngfuncs.Cmd_Argv( 4 )))
				m.item[(int)it->slot] = it->id;
		c = CreateVariant( g_store, cls, name, m );
	}
	else if( !strcmp( op, "rename" ))
		c = RenameVariant( g_store, cls, name, gEngfuncs.Cmd_Argc() > 4 ? gEngfuncs.Cmd_Argv( 4 ) : "" );
	else if( !strcmp( op, "delete" ))
		c = DeleteVariant( g_store, cls, name, &fell );
	gEngfuncs.Con_Printf( "TFLOADOUT variant %s %s \"%s\" -> %s%s fell-back=%d\n", op, cls, name, c == VariantCheck::Ok ? "ok" : "refused: ", VariantCheckText( c ), fell );
	if( c == VariantCheck::Ok )
		Save();
}

void ProfileState_f( void )
{
	gEngfuncs.Con_Printf( "TFLOADOUT client profile state cvar=\"%s\" phase=%s left=%d sentAt=%.2f pending=%d w1=%s sel=%s\n", gEngfuncs.pfnGetCvarString( "tf_loadout_profile_state" ), PhaseName( g_ui.phase ), g_ui.left,
		g_sentAt, g_pendingOn ? 1 : 0, gEngfuncs.pfnGetCvarString( "tf_loadout_profile_w1" ), gEngfuncs.pfnGetCvarString( "tf_loadout_profile_sel" ));
}

// tf_dev_queue "<commands>": puts the text at the END of the console buffer (a client command from the game DLL is queued there), so a script can run a step after
// the commands the screen queued itself (B opens the screen that way)
void Queue_f( void )
{
	if( gEngfuncs.Cmd_Argc() > 1 )
		gEngfuncs.pfnClientCmd( gEngfuncs.Cmd_Argv( 1 ));
}

void ProfileSend_f( void )
{
	g_registeredMap = -1;
	TF_Loadout_OnInitHUD();
}

// tf_dev_loadout_names "<wire>" "<primary name>" "<secondary name>": P15db.1, sends the tf_loadout_names command raw (a "." in the wire stands for ",")
void Names_f( void )
{
	std::string w = gEngfuncs.Cmd_Argc() > 1 ? gEngfuncs.Cmd_Argv( 1 ) : "";
	for( char &c : w )
		if( c == '.' )
			c = ',';
	TF_Loadout_SendNames( w.c_str(), gEngfuncs.Cmd_Argc() > 2 ? gEngfuncs.Cmd_Argv( 2 ) : "", gEngfuncs.Cmd_Argc() > 3 ? gEngfuncs.Cmd_Argv( 3 ) : "" );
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

void TF_Loadout_SendNames( const char *wire, const char *primaryName, const char *secondaryName )
{
	tf_variant_names::Names n;
	snprintf( n.name[0], sizeof( n.name[0] ), "%s", primaryName ? primaryName : "" );
	snprintf( n.name[1], sizeof( n.name[1] ), "%s", secondaryName ? secondaryName : "" );
	char cmd[192];
	if( !wire || !tf_variant_names::Format( cmd, sizeof( cmd ) - 1, wire, n ))
	{
		gEngfuncs.Con_DPrintf( "TFLOADOUT client names not-sent\n" );
		return;
	}
	strcat( cmd, "\n" );
	gEngfuncs.pfnServerCmd( cmd );
	gEngfuncs.Con_DPrintf( "TFLOADOUT client names wire=%s p=\"%s\" s=\"%s\"\n", wire, n.name[0], n.name[1] );
}

void TF_Loadout_Init( void )
{
	gEngfuncs.pfnRegisterVariable( tf_loadout_choice::kUserInfoKey, "", FCVAR_USERINFO );
	gEngfuncs.pfnRegisterVariable( "tf_loadout_state", "-1 0 0 0", 0 );	// P15aq.3: not archived
	gEngfuncs.pfnRegisterVariable( "tf_loadout_profile_state", "0 2 0 0 0 0 0 0", 0 );	// P15da.2: see tf_loadout_ui.h (not archived)
	gEngfuncs.pfnRegisterVariable( "tf_loadout_screen_open", "0", 0 );	// P15da.3: 1 while the in-game loadout screen is open (set by the menu DLL; not archived)
	gEngfuncs.pfnRegisterVariable( "tf_loadout_profile_w1", "", 0 );
	gEngfuncs.pfnRegisterVariable( "tf_loadout_profile_w2", "", 0 );
	gEngfuncs.pfnRegisterVariable( "tf_loadout_profile_w3", "", 0 );
	gEngfuncs.pfnRegisterVariable( "tf_loadout_profile_sel", "0", 0 );
	gEngfuncs.pfnRegisterVariable( "tf_loadout_profile_req", "0 0 0", 0 );	// the menu's Change request (see PollRequest)
	gEngfuncs.pfnHookUserMsg( "TFLoadProf", TF_MsgLoadProf );
	gEngfuncs.pfnHookUserMsg( "TFLoadSet", TF_MsgLoadSet );
	gEngfuncs.pfnAddCommand( "tf_loadout_profile_change", Change_f );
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
	gEngfuncs.pfnAddCommand( "tf_dev_variant", Variant_f );	// P15db.2
	gEngfuncs.pfnAddCommand( "tf_dev_loadout_wire", Wire_f );
	gEngfuncs.pfnAddCommand( "tf_dev_loadout_names", Names_f );
	gEngfuncs.pfnRegisterVariable( "tf_dev_loadout_profile_noanswer", "0", 0 );	// P15da.2: 1 drops every TFLoadProf (the old-server and lost-answer paths)
	gEngfuncs.pfnAddCommand( "tf_dev_loadout_profile_state", ProfileState_f );
	gEngfuncs.pfnAddCommand( "tf_dev_loadout_profile_send", ProfileSend_f );
	gEngfuncs.pfnAddCommand( "tf_dev_queue", Queue_f );
#endif
	TF_Loadout_Reload();
}
