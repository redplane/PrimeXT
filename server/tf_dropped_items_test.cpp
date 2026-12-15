/*
tf_dropped_items_test.cpp - tf_test_dropclean (Tactical Force P15bd.1)
Compiled only when TF_DEV_TESTS is defined. Usage: tf_test_dropclean <client#> <cap|redrop|keep|rule|backstop|race|stress [n]|all>
Runs on the ACTIVE rules class (single-player or multiplayer). Steps run one per frame, 0.2 s apart (a removed box is only freed by the engine
at the end of the frame). Prints TFDROPTEST <case> PASS|FAIL <what> and TFDROPTEST summary passed=<p> failed=<f> rules=<sp|mp>.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#ifdef TF_DEV_TESTS

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "monsters.h"
#include "weapons.h"
#include "player.h"
#include "gamerules.h"
#include "gamerules/tf_mode.h"
#include "game.h"
#include "weapons/tf_grenade.h"
#include "weapons/m61.h"
#include "weapons/tf_loadout.h"
#include "tf_player_grenade.h"
#include "tf_dropped_items.h"
#include "tf_dropped_items_server.h"
#include "tf_dropped_items_test.h"
#include <functional>
#include <vector>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

using namespace tf_dropped_items;

namespace
{
struct Step { const char *name; std::function<bool()> fn; };	// fn returns true when finished
std::vector<Step> g_steps;
size_t g_step = 0;
float g_next = 0.0f;
int g_pass = 0, g_fail = 0;
edict_t *g_player = nullptr;
const char *g_case = "";

CBasePlayer *Pl() { return g_player ? (CBasePlayer *)CBaseEntity::Instance( g_player ) : nullptr; }
const char *Rules() { return g_pGameRules->IsMultiplayer() ? "mp" : "sp"; }

void Check( bool ok, const char *what )
{
	ALERT( at_console, "TFDROPTEST %s %s %s\n", g_case, ok ? "PASS" : "FAIL", what );
	if( ok ) g_pass++; else g_fail++;
}

CWeaponBox *DropOne( CBasePlayer *pl, const char *cls, edict_t *owner )
{
	CBasePlayerItem *item = (CBasePlayerItem *)CBaseEntity::Create( (char *)cls, pl->GetAbsOrigin(), g_vecZero, nullptr );
	if( !item )
		return nullptr;
	CWeaponBox *box = TF_PackWeaponInBox( item, pl->GetAbsOrigin(), g_vecZero, g_vecZero, owner, 0, 0 );
	if( box )
	{
		box->pev->solid = SOLID_NOT;	// the test boxes are never touched by the engine
		box->m_flDropperNoTakeUntil = 0.0f;
	}
	return box;
}

int Highest( CWeaponBox **b, int n )
{
	int best = -1;
	for( int i = 0; i < n; i++ )
		if( b[i] && !( b[i]->pev->flags & FL_KILLME ) && ( best < 0 || b[i]->m_iTFDropSeq > b[best]->m_iTFDropSeq ))
			best = i;
	return best;
}

bool Killed( CWeaponBox *b ) { return !b || ( b->pev->flags & FL_KILLME ); }

void TakeBox( CBasePlayer *pl, CWeaponBox *box )
{
	box->pev->flags |= FL_ONGROUND;
	box->m_flDropperNoTakeUntil = 0.0f;
	( (CBaseEntity *)box )->Touch( pl );
}

int Owned( CBasePlayer *pl, const char *cls )
{
	int n = 0;
	for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, cls )) != nullptr; )
		if( e->pev->owner == pl->edict() && !( e->pev->flags & FL_KILLME ) && e->pev->movetype == MOVETYPE_FOLLOW )
			n++;
	return n;
}

CWeaponBox *g_b[512];
CWeaponBox *g_keepC4 = nullptr, *g_keepVip = nullptr;
CBaseEntity *g_keepGren = nullptr;
CBaseEntity *g_vipDropper = nullptr;
int g_armouries = 0;
int g_stressLeft = 0, g_stressDone = 0, g_stressMax = 0, g_stressFiredBase = 0;
float g_stressNext = 0.0f;

int CountArmouries()
{
	int n = 0;
	for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, "armoury_entity" )) != nullptr; )
		if( !( e->pev->flags & FL_KILLME )) n++;
	return n;
}

void Add( const char *name, std::function<bool()> fn ) { g_steps.push_back( { name, fn } ); }
void AddOnce( const char *name, std::function<void()> fn ) { g_steps.push_back( { name, [fn]() { fn(); return true; } } ); }

void AddClear()
{
	AddOnce( "clear", []() {
		for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, "weaponbox" )) != nullptr; )
			( (CWeaponBox *)e )->TF_RemoveNow();	// the box and the weapons packed in it
		if( g_vipDropper ) { UTIL_Remove( g_vipDropper ); g_vipDropper = nullptr; }
		for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, "grenade" )) != nullptr; )
			UTIL_Remove( e );
		tf_dropped_server::DevForceUsed( -1 );
		tf_dropped_server::DevVipStandIn( nullptr );
		memset( g_b, 0, sizeof( g_b ));
		if( CBasePlayer *pl = Pl() ) pl->RemoveAllItems( FALSE );
	} );
}

void CaseCap()
{
	AddClear();
	AddOnce( "cap", []() {
		g_case = "cap";
		CBasePlayer *pl = Pl();
		for( int i = 0; i < 130; i++ )
			g_b[i] = DropOne( pl, "weapon_ak47", pl->edict());
		Check( tf_dropped_server::CountDropped() == 128, "130 drops -> CountDropped() == 128" );
		Check( Killed( g_b[0] ) && Killed( g_b[1] ), "the first 2 boxes are removed" );
		Check( !Killed( g_b[2] ) && !Killed( g_b[129] ), "the 3rd and the 130th box are live" );
		int gone = 0;
		for( int i = 0; i < 130; i++ ) if( Killed( g_b[i] )) gone++;
		Check( gone == 2, "exactly 2 cap removals" );
	} );
}

void CaseRedrop()
{
	AddClear();
	AddOnce( "redrop", []() {
		g_case = "redrop";
		CBasePlayer *pl = Pl();
		for( int i = 0; i < 128; i++ )
			g_b[i] = DropOne( pl, "weapon_ak47", pl->edict());
		TakeBox( pl, g_b[2] );
		Check( Killed( g_b[2] ) && Owned( pl, "weapon_ak47" ) == 1, "the player took the 3rd-oldest box" );
		pl->DropPlayerItem( (char *)"weapon_ak47" );
		g_b[128] = nullptr;
		CWeaponBox *rd = nullptr;
		for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, "weaponbox" )) != nullptr; )
			if( !( e->pev->flags & FL_KILLME ) && ( !rd || ((CWeaponBox *)e)->m_iTFDropSeq > rd->m_iTFDropSeq )) rd = (CWeaponBox *)e;
		Check( rd && rd->m_iTFDropSeq > g_b[127]->m_iTFDropSeq, "the re-dropped weapon is a new box with the newest drop sequence" );
		Check( tf_dropped_server::CountDropped() == 128, "128 counted after the re-drop" );
		CWeaponBox *extra = DropOne( pl, "weapon_ak47", pl->edict());
		Check( extra && Killed( g_b[0] ) && !Killed( g_b[1] ), "one more drop removes the oldest original" );
		Check( rd && !Killed( rd ), "the re-dropped box stays" );
		Check( tf_dropped_server::CountDropped() == 128, "still 128" );
	} );
}

void CaseKeep()
{
	AddClear();
	AddOnce( "keep", []() {
		g_case = "keep";
		CBasePlayer *pl = Pl();
		g_armouries = CountArmouries();
		g_keepC4 = DropOne( pl, "weapon_c4", pl->edict());
		g_vipDropper = CBaseEntity::Create( (char *)"info_target", pl->GetAbsOrigin(), g_vecZero, nullptr );
		tf_dropped_server::DevVipStandIn( g_vipDropper->edict());
		g_keepVip = DropOne( pl, "weapon_ak47", g_vipDropper->edict());
		tf_dropped_server::DevVipStandIn( g_vipDropper->edict());
		pl->GiveNamedItem( "weapon_hkusp" );
		const tf_grenade::Def *td = tf_grenade::DefFor( WEAPON_M61 );
		int before = 0;
		for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, "grenade" )) != nullptr; ) before++;
		if( td ) TF_ThrowPlayerGrenade( pl, *td, 100.0f, "test" );
		g_keepGren = nullptr;
		for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, "grenade" )) != nullptr; ) g_keepGren = e;
		Check( g_keepC4 && g_keepVip && g_keepGren, "the C4 box, the VIP box and a live grenade exist" );
		for( int i = 0; i < 140; i++ )
			g_b[i] = DropOne( pl, "weapon_ak47", pl->edict());
		Check( g_keepC4 && !Killed( g_keepC4 ), "the C4 box is never removed" );
		Check( g_keepVip && !Killed( g_keepVip ), "the VIP's box is never removed" );
		Check( g_keepGren && !( g_keepGren->pev->flags & FL_KILLME ), "the live grenade stays" );
		Check( pl->HasNamedPlayerItem( "weapon_hkusp" ), "the carried weapon stays" );
		Check( CountArmouries() == g_armouries, "the map's armoury items are unchanged" );
		Check( tf_dropped_server::CountDropped() == 128, "CountDropped() == 128 after 140 drops" );
		Check( g_keepC4 && g_keepC4->pev->nextthink <= 0.0f, "the C4 box has no expiry think" );
		Check( g_keepVip && g_keepVip->pev->nextthink <= 0.0f, "the VIP's box has no expiry think" );
		tf_dropped_server::DevVipStandIn( nullptr );
	} );
}

void CaseRule()
{
	AddClear();
	AddOnce( "rule", []() {
		g_case = "rule";
		CBasePlayer *pl = Pl();
		CWeaponBox *b = DropOne( pl, "weapon_ak47", pl->edict());
		const bool mp = g_pGameRules->IsMultiplayer();
		float stay = tf_loadout::ClampStayTime( tf_weapon_staytime.value );
		if( mp ) stay = g_pGameRules->Mode()->WeaponStayTime( stay );
		if( !b ) { Check( false, "a box was made" ); return; }
		if( mp && stay > 0.0f )
		{
			const float want = gpGlobals->time + stay;
			char msg[96];
			_snprintf( msg, sizeof( msg ), "MP: the box expires at the stay time (%.0f s)", stay );
			Check( b->pev->nextthink > 0.0f && fabsf( b->pev->nextthink - want ) < 0.1f, msg );
		}
		else
			Check( b->pev->nextthink <= 0.0f, mp ? "MP with stay time 0: no expiry think" : "SP: no expiry think" );
		for( int i = 0; i < 130; i++ )
			DropOne( pl, "weapon_ak47", pl->edict());
		Check( tf_dropped_server::CountDropped() == 128, "the cap applies in this rules class too" );
	} );
}

void CaseBackstop()
{
	AddClear();
	AddOnce( "backstop1", []() {
		g_case = "backstop";
		CBasePlayer *pl = Pl();
		for( int i = 0; i < 20; i++ )
			g_b[i] = DropOne( pl, "weapon_ak47", pl->edict());
		const int max = gpGlobals->maxEntities, margin = MarginEdicts( max );
		const int fired = tf_dropped_server::DevBackstopFired();
		tf_dropped_server::DevForceUsed( max - margin + 5 );
		tf_dropped_server::DevBackstopNow();
		int gone = 0;
		for( int i = 0; i < 20; i++ ) if( Killed( g_b[i] )) gone++;
		Check( gone == 3 && Killed( g_b[0] ) && Killed( g_b[1] ) && Killed( g_b[2] ) && !Killed( g_b[3] ), "5 edicts missing -> the 3 oldest boxes removed (low-edicts)" );
		Check( tf_dropped_server::DevBackstopFired() == fired + 1, "one TFDROPCLEAN backstop event" );
		tf_dropped_server::DevForceUsed( -1 );
	} );
	AddClear();
	AddOnce( "backstop2", []() {
		g_case = "backstop";
		CBasePlayer *pl = Pl();
		for( int i = 0; i < 20; i++ )
			g_b[i] = DropOne( pl, "weapon_ak47", pl->edict());
		const int max = gpGlobals->maxEntities, margin = MarginEdicts( max );
		const int fired = tf_dropped_server::DevBackstopFired();
		tf_dropped_server::DevForceUsed( max - margin );
		tf_dropped_server::DevBackstopNow();
		Check( tf_dropped_server::CountDropped() == 20 && tf_dropped_server::DevBackstopFired() == fired, "exactly the margin free -> nothing removed" );
		tf_dropped_server::DevForceUsed( -1 );
	} );
}

void CaseRace()
{
	AddClear();
	AddOnce( "race-a", []() {
		g_case = "race";
		CBasePlayer *pl = Pl();
		CWeaponBox *b = DropOne( pl, "weapon_ak47", pl->edict());
		CBaseEntity *wpn = nullptr;
		for( int i = 0; i < MAX_ITEM_TYPES && !wpn; i++ ) wpn = b->m_rgpPlayerItems[i];
		Check( tf_dropped_server::Remove( b, Reason::Cap ), "Remove returns true on a live box" );
		TakeBox( pl, b );
		Check( Owned( pl, "weapon_ak47" ) == 0 && wpn && ( wpn->pev->flags & FL_KILLME ), "(a) removed first: the player gets nothing, the weapon entity is removed" );
		Check( !tf_dropped_server::Remove( b, Reason::Cap ), "Remove on a removed box returns false" );
	} );
	AddClear();
	AddOnce( "race-b", []() {
		g_case = "race";
		CBasePlayer *pl = Pl();
		CWeaponBox *b = DropOne( pl, "weapon_ak47", pl->edict());
		CBaseEntity *wpn = nullptr;
		for( int i = 0; i < MAX_ITEM_TYPES && !wpn; i++ ) wpn = b->m_rgpPlayerItems[i];
		TakeBox( pl, b );
		const bool second = tf_dropped_server::Remove( b, Reason::Cap );
		Check( !second, "(b) taken first: Remove returns false" );
		Check( Owned( pl, "weapon_ak47" ) == 1 && wpn && !( wpn->pev->flags & FL_KILLME ), "(b) the player holds exactly 1 and the weapon is not removed" );
	} );
	AddClear();
	AddOnce( "race-c1", []() {
		g_case = "race";
		CBasePlayer *pl = Pl();
		for( int i = 0; i < 128; i++ ) g_b[i] = DropOne( pl, "weapon_ak47", pl->edict());
		TakeBox( pl, g_b[0] );
		CWeaponBox *n = DropOne( pl, "weapon_ak47", pl->edict());
		Check( n && Owned( pl, "weapon_ak47" ) == 1, "(c) take the oldest, then the 129th drop: one weapon owned, no duplicate" );
		Check( tf_dropped_server::CountDropped() == 128 && !Killed( g_b[1] ), "(c) 128 counted, nothing else removed (the taken box already freed a slot)" );
	} );
	AddClear();
	AddOnce( "race-c2", []() {
		g_case = "race";
		CBasePlayer *pl = Pl();
		for( int i = 0; i < 128; i++ ) g_b[i] = DropOne( pl, "weapon_ak47", pl->edict());
		DropOne( pl, "weapon_ak47", pl->edict());
		TakeBox( pl, g_b[0] );
		Check( Killed( g_b[0] ) && Owned( pl, "weapon_ak47" ) == 0, "(c) the 129th drop first removes the oldest: the touch gives nothing" );
		Check( tf_dropped_server::CountDropped() == 128, "(c) 128 counted" );
	} );
}

void CaseStress( int n )
{
	AddClear();
	AddOnce( "stress-start", [n]() {
		g_case = "stress";
		g_stressLeft = n; g_stressDone = 0; g_stressMax = 0; g_stressNext = 0.0f;
		g_stressFiredBase = tf_dropped_server::DevBackstopFired();
	} );
	Add( "stress", []() {
		CBasePlayer *pl = Pl();
		if( gpGlobals->time < g_stressNext ) return false;
		g_stressNext = gpGlobals->time + 0.1f;
		for( int k = 0; k < 10 && g_stressLeft > 0; k++, g_stressLeft-- )
		{
			DropOne( pl, "weapon_ak47", pl->edict());
			g_stressDone++;
			const int c = tf_dropped_server::CountDropped();
			if( c > g_stressMax ) g_stressMax = c;
			if( g_stressDone % 50 == 0 )
				ALERT( at_console, "TFDROPTEST stress drops=%d counted=%d edicts=%d\n", g_stressDone, c, NUMBER_OF_ENTITIES());
		}
		if( g_stressLeft > 0 )
			return false;
		char msg[96];
		_snprintf( msg, sizeof( msg ), "%d drops, highest counted %d (<= 128), no backstop", g_stressDone, g_stressMax );
		Check( g_stressMax <= kMaxDroppedItems && tf_dropped_server::DevBackstopFired() == g_stressFiredBase, msg );
		return true;
	} );
}

void Start( CBasePlayer *pl, const char *what, int n )
{
	g_steps.clear();
	g_step = 0; g_pass = g_fail = 0; g_next = 0.0f;
	g_player = pl->edict();
	const bool all = !strcmp( what, "all" );
	if( all || !strcmp( what, "cap" )) CaseCap();
	if( all || !strcmp( what, "redrop" )) CaseRedrop();
	if( all || !strcmp( what, "keep" )) CaseKeep();
	if( all || !strcmp( what, "rule" )) CaseRule();
	if( all || !strcmp( what, "backstop" )) CaseBackstop();
	if( all || !strcmp( what, "race" )) CaseRace();
	if( !strcmp( what, "stress" )) CaseStress( n );
	if( g_steps.empty())
	{
		ALERT( at_console, "usage: tf_test_dropclean <client#> <cap|redrop|keep|rule|backstop|race|stress [n]|all>\n" );
		return;
	}
	AddClear();
	AddOnce( "summary", []() {
		ALERT( at_console, "TFDROPTEST summary passed=%d failed=%d rules=%s\n", g_pass, g_fail, Rules());
	} );
	ALERT( at_console, "TFDROPTEST start %s rules=%s\n", what, Rules());
}

void Cmd_DropClean_f( void )
{
	if( CMD_ARGC() < 3 )
	{
		ALERT( at_console, "usage: tf_test_dropclean <client#> <cap|redrop|keep|rule|backstop|race|stress [n]|all>\n" );
		return;
	}
	edict_t *pent = INDEXENT( atoi( CMD_ARGV( 1 )));
	if( FNullEnt( pent ) || !( pent->v.flags & FL_CLIENT ))
	{
		ALERT( at_console, "not a client: %s\n", CMD_ARGV( 1 ));
		return;
	}
	Start( (CBasePlayer *)CBaseEntity::Instance( pent ), CMD_ARGV( 2 ), CMD_ARGC() > 3 ? atoi( CMD_ARGV( 3 )) : 400 );
}
}

void TF_DroppedItems_TestFrame( void )
{
	if( g_step >= g_steps.size() || gpGlobals->time < g_next || !Pl())
		return;
	Step &s = g_steps[g_step];
	if( s.fn())
	{
		g_step++;
		g_next = gpGlobals->time + 0.2f;
	}
}

void TF_DroppedItems_RegisterTest( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_dropclean", Cmd_DropClean_f );
	tf_dropped_server::RegisterCommands();
}

#else
void TF_DroppedItems_RegisterTest( void ) {}
#endif
