/*
tf_loadout_lock_test.cpp - tf_test_loadout <client#> profile-* (Tactical Force P15da.1)
Compiled only when TF_DEV_TESTS is defined (never in real builds). The stages judge the server's profile lock on the ACTIVE rules class (single-player or
a listen server); each calls Receive with a built argv, as the tf_loadout_profile command does.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#ifdef TF_DEV_TESTS

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "gamerules.h"
#include "client.h"
#include "tf_loadout_server.h"
#include "tf_loadout_lock_server.h"
#include "tf_loadout_lock_test.h"
#include <string.h>
#include <stdio.h>
#include <stdarg.h>

namespace tf_loadout_lock_test
{
namespace
{
using namespace tf_loadout_lock;
namespace ls = tf_loadout_lock_server;

// three valid loadouts (10, 9 and 7 points) and the three sets made of them: different sets, never the same three wires
const char *kW1 = "3,awp,deagle,knife,,,,,";
const char *kW2 = "3,ak47,hkusp,knife,m61,,,1,";
const char *kW3 = "3,m4a1,glock18,knife,,,,,";
const char *kOut = "3,galil,hkusp,knife,,,,,";	// a valid loadout that is in none of the sets
const char *kOver = "3,awp,deagle,knife,m61,flashbang,,2,2";	// over the 10-point budget
const char *kBadVersion = "9,ak47,,,,";

struct Result
{
	bool ok = true;
	char why[400] = "";
	void Fail( const char *fmt, ... )
	{
		if( !ok )
			return;
		va_list a;
		va_start( a, fmt );
		vsnprintf( why, sizeof( why ), fmt, a );
		va_end( a );
		ok = false;
	}
	void Check( bool c, const char *what ) { if( !c ) Fail( "%s", what ); }
};

bool Has( CBasePlayer *pl, const char *cls ) { return pl->HasNamedPlayerItem( cls ) != FALSE; }

void SetKey( CBasePlayer *pl, const char *wire )
{
	char *info = g_engfuncs.pfnGetInfoKeyBuffer( pl->edict());
	if( info )
		g_engfuncs.pfnSetClientKeyValue( pl->entindex(), info, (char *)tf_loadout_choice::kUserInfoKey, (char *)wire );
}

// the real path of a changed _tfl: the info buffer, then the engine's ClientUserInfoChanged
void UserInfo( CBasePlayer *pl, const char *wire )
{
	SetKey( pl, wire );
	char *info = g_engfuncs.pfnGetInfoKeyBuffer( pl->edict());
	ClientUserInfoChanged( pl->edict(), info );
}

void Respawn( CBasePlayer *pl )
{
	pl->pev->health = 100;
	pl->pev->deadflag = DEAD_NO;
	pl->pev->button = 0;
	pl->m_afButtonPressed = 0;
	pl->Spawn();
	pl->m_flTfLastApply = -1000.0f;
}

bool Send( CBasePlayer *pl, const char *a, const char *b, const char *c, int selected, const char *version = "1" )
{
	char sel[8];
	snprintf( sel, sizeof( sel ), "%d", selected );
	const char *argv[6] = { "tf_loadout_profile", version, a, b, c, sel };
	ls::Receive( pl, 6, argv );
	return true;
}

// the lock is on, the table is cleared (a new map load), he is respawned with the first wire in his userinfo and his client has registered nothing yet
void Clean( CBasePlayer *pl )
{
	CVAR_SET_FLOAT( "tf_dev_loadout_profile_lock", 1.0f );
	CVAR_SET_FLOAT( "tf_dev_loadout_kick", 0.0f );
	ls::TestModeForbids( false );
	tf_loadout_server::TestForbidMode( false );
	ls::LevelStart();
	pl->RemoveAllItems( FALSE );
	SetKey( pl, kW1 );
	tf_loadout_server::SetFromProfile( pl, kW1 );
	Respawn( pl );
}

// Clean + the joining registration (Set 1, tab 1): 2 changes left
void Registered( CBasePlayer *pl )
{
	Clean( pl );
	Send( pl, kW1, kW2, kW3, 1 );
}

int Left( CBasePlayer *pl )
{
	int left = -1, sel = -1;
	bool has = false;
	return ls::TestEntryInfo( pl, &left, &sel, &has ) ? left : -1;
}
int Sel( CBasePlayer *pl )
{
	int left = -1, sel = -1;
	bool has = false;
	return ls::TestEntryInfo( pl, &left, &sel, &has ) ? sel : -1;
}
bool HasSet( CBasePlayer *pl )
{
	int left = -1, sel = -1;
	bool has = false;
	return ls::TestEntryInfo( pl, &left, &sel, &has ) && has;
}
const char *Raw( CBasePlayer *pl ) { return pl->m_tfLoadout.raw; }
const char *Rules( void ) { return g_pGameRules->IsMultiplayer() ? "multiplayer" : "single-player"; }

bool IsBot( CBasePlayer *p ) { return p && FBitSet( p->pev->flags, FL_FAKECLIENT ); }

CBasePlayer *FirstBot( void )
{
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && IsBot( p ))
			return p;
	}
	return nullptr;
}

void Stage( CBasePlayer *pl, const char *stage, Result &r )
{
	const bool mp = g_pGameRules->IsMultiplayer();
	if( !strcmp( stage, "profile-register" ))
	{
		Clean( pl );
		r.Check( !HasSet( pl ) && ls::TestEntries() <= 1, "a fresh map: a registered set already exists" );
		const int before = ls::TestLines( "register" );
		Send( pl, kW1, kW2, kW3, 1 );
		r.Check( HasSet( pl ) && Left( pl ) == 2 && Sel( pl ) == 0, "the joining profile was not registered free with 2 changes left" );
		r.Check( ls::TestLines( "register" ) == before + 1, "not exactly one register line" );
		r.Check( !strcmp( Raw( pl ), kW1 ) && Has( pl, "weapon_awp" ), "the registered selected loadout is not his loadout" );
		// stored exactly as sent, even with an invalid loadout (the connect check and the kick still judge it when it is used)
		Clean( pl );
		const int refuse = ls::TestLines( "refuse" );
		Send( pl, kOver, kW2, kW3, 2 );
		r.Check( HasSet( pl ) && Left( pl ) == 2 && Sel( pl ) == 1 && ls::TestLines( "refuse" ) == refuse, "an invalid joining profile was refused or counted" );
	}
	else if( !strcmp( stage, "profile-change" ))
	{
		Registered( pl );
		const int before = ls::TestLines( "change" );
		Send( pl, kW2, kW3, kW1, 1 );
		r.Check( Left( pl ) == 1 && ls::TestLines( "change" ) == before + 1, "the first change did not leave 1" );
		r.Check( !strcmp( Raw( pl ), kW2 ) && Has( pl, "weapon_ak47" ) && !Has( pl, "weapon_awp" ), "the new profile's loadout was not equipped at once" );
		Send( pl, kW3, kW1, kW2, 2 );
		r.Check( Left( pl ) == 0 && Sel( pl ) == 1, "the second change did not leave 0 with the selected tab stored" );
		r.Check( !strcmp( Raw( pl ), kW1 ) && Has( pl, "weapon_awp" ), "the second change's selected loadout (tab 2) is not in use" );
		r.Check( ls::TestLines( "change" ) == before + 2, "not two change lines" );
	}
	else if( !strcmp( stage, "profile-same" ))
	{
		Registered( pl );
		const int before = ls::TestLines( "same" );
		Send( pl, kW1, kW2, kW3, 2 );	// a renamed copy: the name is not sent; only the tab differs
		r.Check( Left( pl ) == 2 && ls::TestLines( "same" ) == before + 1, "a renamed copy was counted or not said to be the same" );
		r.Check( !strcmp( Raw( pl ), kW1 ) && Has( pl, "weapon_awp" ), "the same profile changed his loadout" );
		Send( pl, kW1, kW2, kW3, 1 );	// a double click
		r.Check( Left( pl ) == 2 && ls::TestLines( "same" ) == before + 2, "the repeated message was not the same again" );
		// a set with one loadout different is a change
		Send( pl, kW1, kW2, kW1, 1 );
		r.Check( Left( pl ) == 1, "a set with another loadout was not a change" );
	}
	else if( !strcmp( stage, "profile-limit" ))
	{
		Registered( pl );
		Send( pl, kW2, kW3, kW1, 1 );
		Send( pl, kW3, kW1, kW2, 1 );
		r.Check( Left( pl ) == 0, "setup: 0 changes left expected" );
		const int refuse = ls::TestLines( "refuse" ), change = ls::TestLines( "change" );
		const char *raw = Raw( pl );
		char keep[96];
		snprintf( keep, sizeof( keep ), "%s", raw );
		Send( pl, kW1, kW2, kW3, 1 );
		r.Check( ls::TestLines( "refuse" ) == refuse + 1 && ls::TestLines( "change" ) == change, "the third change was not refused" );
		r.Check( Left( pl ) == 0 && !strcmp( Raw( pl ), keep ) && Has( pl, "weapon_m4a1" ), "the refused change altered the registered profile or the loadout" );
		Send( pl, kW3, kW1, kW2, 1 );	// the registered set itself is still "same", not a refusal
		r.Check( ls::TestLines( "refuse" ) == refuse + 1, "the registered profile again was refused instead of the same" );
	}
	else if( !strcmp( stage, "profile-invalid" ))
	{
		Registered( pl );
		const int kicks = tf_loadout_server::TestKickLines(), refuse = ls::TestLines( "refuse" );
		Send( pl, kW2, kOver, kW3, 1 );
		r.Check( ls::TestLines( "refuse" ) == refuse + 1 && Left( pl ) == 2, "an over-budget profile was accepted or counted" );
		Send( pl, kW2, kW3, kBadVersion, 1 );
		r.Check( ls::TestLines( "refuse" ) == refuse + 2 && Left( pl ) == 2, "a profile with a malformed loadout was accepted or counted" );
		r.Check( tf_loadout_server::TestKickLines() == kicks && !pl->m_tfLoadout.kicked, "an invalid profile kicked the player" );
		r.Check( !strcmp( Raw( pl ), kW1 ) && Has( pl, "weapon_awp" ), "an invalid profile changed his loadout" );
	}
	else if( !strcmp( stage, "profile-malformed" ))
	{
		Registered( pl );
		const int refuse = ls::TestLines( "refuse" );
		char longWire[96];
		memset( longWire, 'a', 80 );
		longWire[80] = 0;
		const char *argv5[5] = { "tf_loadout_profile", "1", kW1, kW2, kW3 };
		const char *argv7[7] = { "tf_loadout_profile", "1", kW1, kW2, kW3, "1", "x" };
		ls::Receive( pl, 5, argv5 );
		ls::Receive( pl, 7, argv7 );
		Send( pl, kW2, kW3, kW1, 1, "0" );
		Send( pl, kW2, kW3, kW1, 1, "2" );
		Send( pl, longWire, kW3, kW1, 1 );
		Send( pl, kW2, kW3, kW1, 0 );
		Send( pl, kW2, kW3, kW1, 4 );
		r.Check( ls::TestLines( "refuse" ) == refuse + 7, UTIL_VarArgs( "%d malformed messages refused, not 7", ls::TestLines( "refuse" ) - refuse ));
		r.Check( Left( pl ) == 2 && !strcmp( Raw( pl ), kW1 ), "a malformed message counted or changed his loadout" );
	}
	else if( !strcmp( stage, "profile-lock-userinfo" ))
	{
		Registered( pl );
		const int lock = ls::TestLines( "lock" ), kicks = tf_loadout_server::TestKickLines();
		UserInfo( pl, kOut );
		r.Check( !strcmp( Raw( pl ), kW1 ) && ls::TestLines( "lock" ) == lock + 1, "a loadout outside the profile (_tfl) was accepted or not logged" );
		UserInfo( pl, kOut );
		r.Check( ls::TestLines( "lock" ) == lock + 1, "the same ignored value was logged twice" );
		r.Check( !pl->m_tfLoadout.kicked && tf_loadout_server::TestKickLines() == kicks, "a valid loadout outside the profile kicked the player" );
		UserInfo( pl, kW2 );	// an in-set tab (the keys 1-3): never counted
		r.Check( !strcmp( Raw( pl ), kW2 ) && Sel( pl ) == 1 && Left( pl ) == 2, "an in-profile tab was refused, not followed or counted" );
		SetKey( pl, kOut );	// a stale value in the buffer at the spawn
		Respawn( pl );
		r.Check( !strcmp( Raw( pl ), kW2 ) && Has( pl, "weapon_ak47" ), "the spawn used a loadout outside the profile" );
	}
	else if( !strcmp( stage, "profile-lock-apply" ))
	{
		Registered( pl );
		const int lock = ls::TestLines( "lock" );
		tf_loadout_server::ApplyCommand( pl, kOut, 0 );
		r.Check( !strcmp( Raw( pl ), kW1 ) && Has( pl, "weapon_awp" ) && !Has( pl, "weapon_galil" ) && ls::TestLines( "lock" ) == lock + 1, "an apply outside the profile was accepted or not logged" );
		r.Check( !pl->m_tfLoadout.kicked, "an apply outside the profile kicked him" );
		pl->m_flTfLastApply = -1000.0f;
		tf_loadout_server::ApplyCommand( pl, kW2, 2 );
		r.Check( !strcmp( Raw( pl ), kW2 ) && Has( pl, "weapon_ak47" ) && Left( pl ) == 2 && Sel( pl ) == 1, "an in-profile apply was refused or counted" );
		// Apply() itself is the unlocked core the older stages call
		pl->m_flTfLastApply = -1000.0f;
		tf_loadout_server::Apply( pl, kW3, nullptr, 3 );
		r.Check( !strcmp( Raw( pl ), kW3 ), "Apply() is locked (it must stay the unlocked core)" );
	}
	else if( !strcmp( stage, "profile-now" ))
	{
		Registered( pl );
		Send( pl, kW2, kW3, kW1, 1 );
		r.Check( tf_loadout_server::CurrentVerdict( pl ) == tf_loadout_choice::Verdict::Allowed && !strcmp( Raw( pl ), kW2 ), "setup: the change was not allowed right after the spawn" );
		r.Check( Has( pl, "weapon_ak47" ) && Has( pl, "weapon_m61" ) && !Has( pl, "weapon_awp" ) && Has( pl, "weapon_knife" ), "not re-equipped at once with the new profile's loadout" );
		r.Check( pl->m_tfLoadout.hasEquipped && !strcmp( pl->m_tfLoadout.equipped, kW2 ), "the equipped wire is not the new one" );
	}
	else if( !strcmp( stage, "profile-next-spawn" ))
	{
		for( int cond = 0; cond < 4 && r.ok; cond++ )
		{
			Registered( pl );
			const char *name = "dead";
			if( cond == 0 ) pl->pev->deadflag = DEAD_DEAD;
			else if( cond == 1 ) { name = "far"; pl->pev->origin = pl->pev->origin + Vector( 0, 0, 600 ); }
			else if( cond == 2 ) { name = "weapon-used"; pl->m_fTfWeaponUsed = TRUE; }
			else { name = "no-spawn-point"; pl->m_fTfHasSpawnPoint = FALSE; }
			Send( pl, kW2, kW3, kW1, 1 );
			r.Check( Left( pl ) == 1, UTIL_VarArgs( "%s: the change was not counted", name ));
			r.Check( !strcmp( Raw( pl ), kW2 ), UTIL_VarArgs( "%s: the new loadout is not kept for the next spawn", name ));
			r.Check( Has( pl, "weapon_awp" ) || cond == 0 , UTIL_VarArgs( "%s: he was re-equipped though the gate is closed", name ));
			Respawn( pl );
			r.Check( Has( pl, "weapon_ak47" ) && !Has( pl, "weapon_awp" ), UTIL_VarArgs( "%s: the next spawn did not use the new loadout", name ));
		}
	}
	else if( !strcmp( stage, "profile-reconnect" ))
	{
		Registered( pl );
		Send( pl, kW2, kW3, kW1, 1 );
		ls::TestReconnect( pl );
		r.Check( HasSet( pl ) && Left( pl ) == 1 && Sel( pl ) == 0, "the reconnect lost the count or the registered profile" );
		r.Check( !strcmp( Raw( pl ), kW2 ), "the reconnect did not bring back his registered loadout" );
		Send( pl, kW3, kW1, kW2, 1 );	// coming back with another profile: a change while one is left
		r.Check( Left( pl ) == 0, "a different profile after a reconnect did not count" );
		ls::TestReconnect( pl );
		SetKey( pl, kW1 );	// the file was edited outside the game
		Send( pl, kW1, kW2, kW3, 1 );
		r.Check( Left( pl ) == 0 && ls::TestLines( "refuse" ) >= 1, "a different profile with 0 left was not refused after a reconnect" );
		Respawn( pl );
		r.Check( !strcmp( Raw( pl ), kW3 ) && Has( pl, "weapon_m4a1" ), "the registered profile was not kept and equipped (AC13)" );
	}
	else if( !strcmp( stage, "profile-clash" ))
	{
		Clean( pl );
		ls::TestIdentity( pl, "ID_LAN", "127.0.0.1:27005" );
		ls::TestReconnect( pl );	// this slot now holds the key ID_LAN|127.0.0.1
		const int a = ls::TestAttachFake( 20, "ID_LAN", "127.0.0.1:27006" );	// a second instance on the same PC: the same key (the port is removed)
		const int b = ls::TestAttachFake( 21, "ID_LOOPBACK", "loopback" );
		r.Check( a >= 0 && b >= 0 && a != b, "two connected players of one address share an entry" );
		Send( pl, kW1, kW2, kW3, 1 );
		Send( pl, kW2, kW3, kW1, 1 );
		r.Check( Left( pl ) == 1, "his own count was not kept apart" );
		ls::TestDetachFake( 20 );
		ls::TestDetachFake( 21 );
		r.Check( ls::TestEntries() >= 3, "the table did not keep one entry per connected player" );
		ls::TestReconnect( pl );	// his own entry is the one he gets back
		r.Check( Left( pl ) == 1 && HasSet( pl ), "a reconnect did not restore his own entry among the others" );
		ls::TestIdentity( pl, nullptr, nullptr );	// the real identity again
	}
	else if( !strcmp( stage, "profile-mapchange" ))
	{
		Registered( pl );
		Send( pl, kW2, kW3, kW1, 1 );
		pl->pev->deadflag = DEAD_DEAD;
		Send( pl, kW3, kW1, kW2, 1 );	// pending for the next spawn
		r.Check( Left( pl ) == 0, "setup: 0 left expected" );
		const int reset = ls::TestLines( "reset" );
		ls::LevelStart();
		r.Check( ls::TestLines( "reset" ) == reset + 1 && ls::TestEntries() == 0, "the map load did not clear the table" );
		pl->pev->deadflag = DEAD_NO;
		Send( pl, kW1, kW2, kW3, 1 );
		r.Check( HasSet( pl ) && Left( pl ) == 2, "the profile sent at the new map was not registered free with 2 changes" );
		r.Check( ls::TestLines( "register" ) >= 1, "no register line at the new map" );
	}
	else if( !strcmp( stage, "profile-gungame" ))
	{
		Clean( pl );
		ls::TestModeForbids( true );
		const int refuse = ls::TestLines( "refuse" );
		Send( pl, kW1, kW2, kW3, 1 );
		r.Check( HasSet( pl ) && Left( pl ) == 2, "the first registration was refused in Gun game" );
		Send( pl, kW2, kW3, kW1, 1 );
		r.Check( ls::TestLines( "refuse" ) == refuse + 1 && Left( pl ) == 2 && !strcmp( Raw( pl ), kW1 ), "a different profile was accepted or counted in Gun game" );
		const int same = ls::TestLines( "same" );
		Send( pl, kW1, kW2, kW3, 1 );
		r.Check( ls::TestLines( "same" ) == same + 1, "the same profile in Gun game was not said to be the same (Same beats Gun game)" );
		ls::TestModeForbids( false );
		Send( pl, kW2, kW3, kW1, 1 );
		r.Check( Left( pl ) == 1, "the refusal in Gun game was remembered (the count dropped or the change stayed refused)" );
	}
	else if( !strcmp( stage, "profile-legacy" ))
	{
		Clean( pl );	// no registration: an old client
		const int sent = ls::TestSent(), legacy = ls::TestLines( "legacy" ), lock0 = ls::TestLines( "lock" );
		r.Check( !ls::Knows( pl ), "setup: he already registered" );
		ls::TestSetFirstSpawn( pl, gpGlobals->time - 11.0f );
		ls::Think( pl );
		ls::Think( pl );
		r.Check( ls::TestLines( "legacy" ) == legacy + 1, "not exactly one legacy line" );
		UserInfo( pl, kOut );
		r.Check( !strcmp( Raw( pl ), kOut ), "an old client's valid loadout was refused" );
		UserInfo( pl, kW2 );
		r.Check( !strcmp( Raw( pl ), kW2 ) && ls::TestLines( "lock" ) == lock0, "an old client was locked" );
		Respawn( pl );
		r.Check( ls::TestSent() == sent, "an old client was sent the new profile messages" );
	}
	else if( !strcmp( stage, "profile-bot" ))
	{
		CBasePlayer *bot = FirstBot();
		if( !bot )
		{
			ALERT( at_console, "TFLOADOUTTEST %s profile-bot: no bot in this run (%s)\n", Rules(), mp ? "add one" : "bots are multiplayer only" );
			return;
		}
		Clean( pl );
		const int before = ls::TestEntries(), reg = ls::TestLines( "register" ), refuse = ls::TestLines( "refuse" );
		Send( bot, kW1, kW2, kW3, 1 );
		r.Check( ls::TestEntries() == before && ls::TestLines( "register" ) == reg && ls::TestLines( "refuse" ) == refuse && !ls::Knows( bot ), "a bot registered" );
		r.Check( ls::Allows( bot, kOut, "userinfo" ) && ls::EntryFor( bot ) == nullptr, "a bot was locked or given an entry" );
	}
	else if( !strcmp( stage, "profile-rounds" ))
	{
		Registered( pl );
		Send( pl, kW2, kW3, kW1, 1 );
		tf_loadout_server::SetSpawnReason( "round", 2 );
		Respawn( pl );
		tf_loadout_server::SetSpawnReason( "spawn", 0 );
		r.Check( Left( pl ) == 1 && HasSet( pl ) && !strcmp( Raw( pl ), kW2 ), "a new round reset the count or changed the registered profile" );
	}
	else if( !strcmp( stage, "profile-notes" ))
	{
		Registered( pl );
		Send( pl, kW2, kW3, kW1, 1 );	// applied now
		pl->pev->deadflag = DEAD_DEAD;
		Send( pl, kW3, kW1, kW2, 1 );	// kept for the next spawn
		Send( pl, kW1, kW2, kW3, 1 );	// refused, no changes left
		Send( pl, kW3, kW1, kW2, 2 );	// the same
		pl->pev->deadflag = DEAD_NO;
		ALERT( at_console, "TFLOADOUTTEST %s profile-notes: the notes are in the TFCHAT note lines above (%s)\n", Rules(), mp ? "him only for the last three; teammates only for the applied change" : "single-player: centre print only" );
	}
	else
		r.Fail( "unknown profile stage" );
}
}

bool Run( CBasePlayer *pl, const char *stage, const char *rules, bool *ok, char *why, int whySize )
{
	if( strncmp( stage, "profile-", 8 ))
		return false;
	Result r;
	Stage( pl, stage, r );
	*ok = r.ok;
	snprintf( why, whySize, "%s", r.why );
	(void)rules;
	return true;
}
}

#endif // TF_DEV_TESTS
