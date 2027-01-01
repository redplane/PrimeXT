/*
tf_loadout_lock_server.cpp - Tactical Force P15da.1: see tf_loadout_lock_server.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "gamerules.h"
#include "tf_loadout_lock_server.h"
#include "tf_loadout_server.h"
#include "tf_server_switch.h"
#include "tf_chat_server.h"
#include "tf_chat_notes.h"
#include "tf_gungame_server.h"
#include "user_messages.h"
#include "tf_build.h"
#include "weapons/tf_weapon_registry.h"
#include <string.h>
#include <stdio.h>

namespace tf_loadout_lock_server
{
using namespace tf_loadout_lock;
namespace lc = tf_loadout_choice;

namespace
{
struct SlotRec
{
	bool knows = false;		// he has sent tf_loadout_profile on this map
	bool suspended = false;		// test build: the lock is off for him until his next Receive
	bool legacyLogged = false;
	float firstSpawn = -1.0f;	// time of his first spawn of this map (-1 = none yet)
	unsigned lastIgnored[3] = {};	// the tag of the last ignored wire per source (userinfo, spawn, apply); 0 = none
};

Table g_table;
SlotRec g_rec[33];
char g_address[33][64];		// remembered from ClientConnect; kept until the next ClientConnect of the slot
int g_lines[8];
int g_sent = 0;
#ifdef TF_DEV_TESTS
char g_testAuth[33][64];
char g_testAddr[33][64];
bool g_testIdentity[33];
cvar_t tf_dev_loadout_profile_lock = { "tf_dev_loadout_profile_lock", "1", FCVAR_SERVER };
#endif

enum LineKind { LReg, LChange, LSame, LRefuse, LLock, LLegacy, LReset, LAttach };

bool IsBot( const CBasePlayer *pl ) { return pl && FBitSet( pl->pev->flags, FL_FAKECLIENT ); }

bool LockOff( void )
{
#ifdef TF_DEV_TESTS
	return tf_dev_loadout_profile_lock.value == 0.0f;
#else
	return false;
#endif
}

#ifdef TF_DEV_TESTS
bool g_testModeForbids = false;
#endif
bool ModeForbids( void )
{
#ifdef TF_DEV_TESTS
	if( g_testModeForbids )
		return true;
#endif
	return tf_gungame_server::MatchOn();
}

int SlotOf( CBasePlayer *pl ) { const int s = pl->entindex(); return s >= 1 && s <= 32 ? s : 0; }

int SrcIndex( const char *src )
{
	if( src && !strcmp( src, "spawn" )) return 1;
	if( src && !strcmp( src, "apply" )) return 2;
	return 0;
}

void Count( LineKind k ) { g_lines[k]++; }

const char *IdOf( const Entry *e ) { return e ? e->key.c_str() : ""; }

Entry *EntryAt( CBasePlayer *pl )
{
	const int s = SlotOf( pl );
	return s ? g_table.At( g_table.EntryOf( s )) : nullptr;
}

const char *RulesClassKind( void ) { return g_pGameRules && g_pGameRules->IsMultiplayer() ? "mp" : "sp"; }
}

void LevelStart( void )
{
	ALERT( at_console, "TFLOADOUT profile reset map=%s entries=%d\n", STRING( gpGlobals->mapname ), g_table.Count());
	Count( LReset );
	g_table.Reset();
	for( int i = 0; i < 33; i++ )
		g_rec[i] = SlotRec();
}

void OnConnect( edict_t *e, const char *address )
{
	const int s = e ? ENTINDEX( e ) : 0;
	if( s < 1 || s > 32 )
		return;
	snprintf( g_address[s], sizeof( g_address[s] ), "%s", address ? address : "" );
	g_table.Detach( s );
	g_rec[s] = SlotRec();
#ifdef TF_DEV_TESTS
	g_testIdentity[s] = false;
#endif
}

void OnDisconnect( edict_t *e )
{
	const int s = e ? ENTINDEX( e ) : 0;
	if( s < 1 || s > 32 )
		return;
	g_table.Detach( s );
	g_rec[s] = SlotRec();
}

Entry *EntryFor( CBasePlayer *pl )
{
	if( !pl || IsBot( pl ))
		return nullptr;
	const int s = SlotOf( pl );
	if( !s )
		return nullptr;
	Entry *e = g_table.At( g_table.EntryOf( s ));
	if( e )
		return e;
	const char *auth = g_engfuncs.pfnGetPlayerAuthId( pl->edict());
	const char *addr = g_address[s];
#ifdef TF_DEV_TESTS
	if( g_testIdentity[s] )
	{
		auth = g_testAuth[s];
		addr = g_testAddr[s];
	}
#endif
	bool restored = false, clash = false;
	const int idx = g_table.Attach( s, auth, addr, &restored, &clash );
	e = g_table.At( idx );
	if( !e )
		return nullptr;
	Count( LAttach );
	ALERT( at_aiconsole, "TFLOADOUT profile attach player=%d id=%.8s entry=%d restored=%d clash=%d\n", pl->entindex(), IdOf( e ), idx, restored ? 1 : 0, clash ? 1 : 0 );
	if( restored && e->hasSet )	// L12: he comes back; the registered selected loadout is his until a change is accepted
		tf_loadout_server::SetFromProfile( pl, e->set.wire[e->set.selected] );
	return e;
}

bool Locked( CBasePlayer *pl )
{
	if( !pl || IsBot( pl ) || LockOff())
		return false;
	const int s = SlotOf( pl );
	if( !s || g_rec[s].suspended )
		return false;
	const Entry *e = EntryAt( pl );
	return e && e->hasSet;
}

bool Allows( CBasePlayer *pl, const char *wire, const char *src )
{
	if( !pl || IsBot( pl ))
		return true;
	EntryFor( pl );
	if( !Locked( pl ))
		return true;
	Entry *e = EntryAt( pl );
	if( IndexInSet( e->set, wire ) >= 0 )
	{
		if( src && !strcmp( src, "spawn" ))	// the userinfo value is re-read at a spawn only for a player with no registered profile: a registered one already holds the wire of his selected loadout (a stale value of another tab is not his choice)
			return false;
		return true;
	}
	const unsigned tag = lc::WireTag( wire ? wire : "" );
	unsigned &last = g_rec[SlotOf( pl )].lastIgnored[SrcIndex( src )];
	if( last != tag )
	{
		last = tag;
		Count( LLock );
		ALERT( at_console, "TFLOADOUT profile lock player=%d src=%s why=not-in-profile tag=%u\n", pl->entindex(), src ? src : "", tag );
	}
	return false;
}

void NoteInSetWire( CBasePlayer *pl, const char *wire )
{
	if( !Locked( pl ))
		return;
	Entry *e = EntryAt( pl );
	const int i = IndexInSet( e->set, wire );
	if( i >= 0 )
		e->set.selected = i;
}

bool Knows( CBasePlayer *pl )
{
	const int s = pl ? SlotOf( pl ) : 0;
	return s && g_rec[s].knows;
}

void SendState( CBasePlayer *pl, ProfileEvent ev, Refusal why, unsigned flagsExtra )
{
	if( !pl || IsBot( pl ) || !Knows( pl ))	// an old client never gets the messages (it does not know them)
		return;
	const Entry *e = EntryAt( pl );
	unsigned flags = flagsExtra;
	if( ModeForbids())
		flags |= kFlagModeForbids;
	if( e && e->hasSet )
	{
		flags |= kFlagHasSet;
		for( int i = 0; i < kLoadouts; i++ )
		{
			MESSAGE_BEGIN( MSG_ONE, gmsgTFLoadSet, NULL, pl->pev );
				WRITE_BYTE( i );
				WRITE_BYTE( e->set.selected );
				WRITE_STRING( e->set.wire[i] );
			MESSAGE_END();
		}
	}
	const int left = e ? ChangesLeft( *e ) : kChangesPerMap;
	MESSAGE_BEGIN( MSG_ONE, gmsgTFLoadProf, NULL, pl->pev );
		WRITE_BYTE( left );
		WRITE_BYTE( (int)ev );
		WRITE_BYTE( (int)why );
		WRITE_BYTE( (int)flags );
		WRITE_SHORT( e && e->hasSet ? (int)SetTag( e->set ) : 0 );
	MESSAGE_END();
	g_sent++;
	ALERT( at_aiconsole, "TFLOADOUT profile sent player=%d event=%s left=%d flags=%u\n", pl->entindex(), EventName( ev ), left, flags );
}

void OnSpawn( CBasePlayer *pl )
{
	if( !pl || IsBot( pl ))
		return;
	const int s = SlotOf( pl );
	if( !s )
		return;
	if( g_rec[s].firstSpawn < 0.0f )
		g_rec[s].firstSpawn = gpGlobals->time;
	SendState( pl, ProfileEvent::Status, Refusal::None, 0 );
}

void Think( CBasePlayer *pl )
{
	if( !pl || IsBot( pl ))
		return;
	const int s = SlotOf( pl );
	if( !s )
		return;
	SlotRec &r = g_rec[s];
	if( r.knows || r.legacyLogged || r.firstSpawn < 0.0f || gpGlobals->time - r.firstSpawn < kLegacyAfter )
		return;
	r.legacyLogged = true;
	Count( LLegacy );
	ALERT( at_console, "TFLOADOUT profile legacy player=%d\n", pl->entindex());
}

namespace
{
void RefuseNotes( CBasePlayer *pl, const char *text )
{
	ClientPrint( pl->pev, HUD_PRINTCENTER, UTIL_VarArgs( "%s", text ));
	tf_chat_server::ProfileNotes( pl, tf_chat_notes::ApplyOutcome::ProfileRefused, 0, 0, text, false );
}
}

void Receive( CBasePlayer *pl, int argc, const char *const *argv )
{
	if( !pl || IsBot( pl ))	// a bot never registers and never changes profile
		return;
	const int s = SlotOf( pl );
	if( !s )
		return;
	g_rec[s].knows = true;
	g_rec[s].suspended = false;
	Entry *e = EntryFor( pl );
	if( !e )
		return;

	const Request req = ParseRequest( argc, argv );
	bool allValid = req.malformed == BadRequest::None;
	int badLoadout = -1;
	char badText[80] = "";
	if( req.malformed == BadRequest::None )
	{
		for( int i = 0; i < kLoadouts; i++ )
		{
			const lc::Validity v = lc::Validate( lc::ParseWire( req.set.wire[i], []( const char *c ) { return tf_weapon_registry::FindByClassname( c ) != nullptr; } ));
			if( v.kind != lc::ValidityKind::Valid )
			{
				allValid = false;
				badLoadout = i + 1;
				lc::ValidityText( v, badText, sizeof( badText ));
				break;
			}
		}
	}

	DecideIn in;
	in.entry = e;
	in.req = &req;
	in.modeForbids = ModeForbids();
	in.allValid = allValid;
	in.lockOff = LockOff();
	const DecideOut out = Decide( in );
	const int player = pl->entindex();

	if( out.event == ProfileEvent::Refused )
	{
		char text[160];
		if( out.refusal == Refusal::Invalid )
			snprintf( text, sizeof( text ), "%s (Loadout %d: %s)", RefusalText( out.refusal ), badLoadout, badText );
		else
			snprintf( text, sizeof( text ), "%s", RefusalText( out.refusal ));
		Count( LRefuse );
		ALERT( at_console, "TFLOADOUT profile refuse player=%d left=%d why=%s%s%s%s%s\n", player, ChangesLeft( *e ), RefusalName( out.refusal ),
			out.refusal == Refusal::Invalid ? UTIL_VarArgs( " loadout=%d detail=\"%s\"", badLoadout, badText ) : "",
			out.refusal == Refusal::Malformed ? " arg=" : "", out.refusal == Refusal::Malformed ? BadRequestName( req.malformed ) : "", "" );
		RefuseNotes( pl, text );
		SendState( pl, ProfileEvent::Refused, out.refusal, 0 );
		return;
	}
	if( out.event == ProfileEvent::Same )
	{
		Count( LSame );
		ALERT( at_console, "TFLOADOUT profile same player=%d left=%d tag=%u\n", player, ChangesLeft( *e ), SetTag( e->set ));
		ClientPrint( pl->pev, HUD_PRINTCENTER, "Same profile: nothing changed" );
		tf_chat_server::ProfileNotes( pl, tf_chat_notes::ApplyOutcome::ProfileSame, 0, 0, nullptr, false );
		SendState( pl, ProfileEvent::Same, Refusal::None, 0 );
		return;
	}
	if( out.event == ProfileEvent::Registered )
	{
		e->set = req.set;
		e->hasSet = true;
		Count( LReg );
		ALERT( at_console, "TFLOADOUT profile register player=%d id=%.8s left=%d tag=%u sel=%d\n", player, IdOf( e ), ChangesLeft( *e ), SetTag( e->set ), e->set.selected + 1 );
		tf_loadout_server::SetFromProfile( pl, e->set.wire[e->set.selected] );
		SendState( pl, ProfileEvent::Registered, Refusal::None, 0 );
		return;
	}

	// Changed
	if( out.counts )
		e->changes++;
	e->set = req.set;
	const char *wire = e->set.wire[e->set.selected];
	tf_loadout_server::SetFromProfile( pl, wire );
	const int left = ChangesLeft( *e );
	const int number = e->set.selected + 1;
	Count( LChange );

	const lc::Verdict v = tf_loadout_server::CurrentVerdict( pl );
	const bool allowed = v == lc::Verdict::Allowed;
	const bool same = pl->m_tfLoadout.hasEquipped && !strcmp( pl->m_tfLoadout.equipped, wire );
	const char *applied = allowed ? ( same ? "in-use" : "now" ) : "next-spawn";
	ALERT( at_console, "TFLOADOUT profile change player=%d id=%.8s left=%d tag=%u sel=%d applied=%s verdict=%s\n", player, IdOf( e ), left, SetTag( e->set ), number, applied, lc::VerdictName( v ));
	if( allowed && !same )
	{
		{
			CTfServerSwitchScope tfServerSwitch( pl, "loadout-profile" );
			tf_loadout_server::Equip( pl, "profile" );
		}
		tf_loadout_server::SendStatus( pl, lc::Event::Applied );
		ClientPrint( pl->pev, HUD_PRINTCENTER, UTIL_VarArgs( "Profile changed (%d change%s left on this map)", left, left == 1 ? "" : "s" ));
		const lc::Loadout *given = pl->m_tfLoadout.hasGiven ? &pl->m_tfLoadout.given : nullptr;
		tf_chat_server::LoadoutNotes( pl, tf_chat_notes::ApplyOutcome::Applied, number, given, pl->m_tfLoadout.givenNames );	// P15db.1: the variant names in the teammates' note
		SendState( pl, ProfileEvent::Changed, Refusal::None, kFlagAppliedNow );
		return;
	}
	if( allowed )	// the new profile's loadout is the one he holds
	{
		ClientPrint( pl->pev, HUD_PRINTCENTER, UTIL_VarArgs( "Profile changed (%d change%s left on this map)", left, left == 1 ? "" : "s" ));
		tf_chat_server::ProfileNotes( pl, tf_chat_notes::ApplyOutcome::ProfileNextSpawn, number, left, nullptr, true );
		SendState( pl, ProfileEvent::Changed, Refusal::None, kFlagAppliedNow );
		return;
	}
	ClientPrint( pl->pev, HUD_PRINTCENTER, UTIL_VarArgs( "Profile changed (%d change%s left on this map)\nIts Loadout %d will be used at your next spawn", left, left == 1 ? "" : "s", number ));
	tf_chat_server::ProfileNotes( pl, tf_chat_notes::ApplyOutcome::ProfileNextSpawn, number, left, nullptr, false );
	SendState( pl, ProfileEvent::Changed, Refusal::None, kFlagNextSpawn );
}

#ifdef TF_DEV_TESTS
void RegisterDevCvar( void ) { CVAR_REGISTER( &tf_dev_loadout_profile_lock ); }

void TestSuspend( CBasePlayer *pl )
{
	const int s = pl ? SlotOf( pl ) : 0;
	if( s )
		g_rec[s].suspended = true;
}

void TestReconnect( CBasePlayer *pl )
{
	const int s = pl ? SlotOf( pl ) : 0;
	if( !s )
		return;
	g_table.Detach( s );
	g_rec[s] = SlotRec();
	EntryFor( pl );
}

void TestIdentity( CBasePlayer *pl, const char *auth, const char *address )
{
	const int s = pl ? SlotOf( pl ) : 0;
	if( !s )
		return;
	if( !auth )
	{
		g_testIdentity[s] = false;
		return;
	}
	snprintf( g_testAuth[s], sizeof( g_testAuth[s] ), "%s", auth ? auth : "" );
	snprintf( g_testAddr[s], sizeof( g_testAddr[s] ), "%s", address ? address : "" );
	g_testIdentity[s] = true;
}

int TestLines( const char *kind )
{
	static const char *names[] = { "register", "change", "same", "refuse", "lock", "legacy", "reset", "attach" };
	for( int i = 0; i < 8; i++ )
		if( kind && !strcmp( kind, names[i] ))
			return g_lines[i];
	return -1;
}

int TestSent( void ) { return g_sent; }
void TestModeForbids( bool on ) { g_testModeForbids = on; }
void TestSetFirstSpawn( CBasePlayer *pl, float t ) { const int s = pl ? SlotOf( pl ) : 0; if( s ) g_rec[s].firstSpawn = t; }
int TestAttachFake( int slot, const char *auth, const char *address ) { return g_table.Attach( slot, auth, address ); }
void TestDetachFake( int slot ) { g_table.Detach( slot ); }
bool TestEntryInfo( CBasePlayer *pl, int *left, int *selected, bool *hasSet )
{
	const Entry *e = pl ? EntryAt( pl ) : nullptr;
	if( !e )
		return false;
	*left = ChangesLeft( *e );
	*selected = e->set.selected;
	*hasSet = e->hasSet;
	return true;
}
int TestEntries( void ) { return g_table.Count(); }
#endif
}
