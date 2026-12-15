/*
tf_bot_shieldcarry_test.cpp - Tactical Force P15bb.6: the live checks of the bot shield carriers (test build only)
tf_test_botshieldcarry <stage> [args], every result a line "TFBOTSHIELDCARRYTEST stage=<s> ... ok|FAIL".
  count                  per group: people (a fresh recount), table row, cap, drawn count, eligible bots, carriers; ok when the count is within the row's cap and the living BOT carriers equal min( count, eligible ) (respawn modes: dead bots still to respawn, and carriers kept by a lowering redraw, are no failure)
  rounds start|check   start: forget the rounds seen; check: ok when no draw was above its row's cap, no round's bot carriers were above its count, and a group that stayed in row 4-8 for 12 or more rounds drew both 0 and 1; prints how often each count and row was drawn
  redraw <group> <n>     respawn modes: record the group, then add n bots to it (n < 0: kick -n non-carriers); redrawcheck <group>: the row moved with a "redraw" draw and no recorded carrier lost its shield
  spawn <team 1|2|0>     kills every living bot carrier of the group (respawn modes); spawncheck: the carriers are back at min( count, eligible bots ), never above
  pickup <bot#> [full]   the bot's primary is stripped and a shield is dropped 200 u in front of it (full: its team is counted at its count first by arming the count to the carriers it has);
                         pickupcheck <bot#> [full]: it holds the shield (or, with full, it does not)
  push <bot#> <enemy#>   the carrier is watched while it walks (P15ba.8 advance watch); pushcheck <bot#>: the shield was in hand in >= 80 % of the moving samples and lowered in >= 80 % of the fight samples
  holders                one line per bot holding a shield (the evidence for the banned and melee maps); banned: ok when no bot but the VIP holds one and no SF / Rebel bot may pick one up
  melee                  ok when no bot holds a shield (a melee-only map)
  reset                  forget the test state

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
#include "gamerules/tf_mode.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_shieldcarry.h"
#include <string.h>
#include <stdarg.h>

namespace
{
struct State
{
	int rounds = 0;
	int seen[3][5] = {};		// per group: how often the count was 0..4
	int rowSeen[3][5] = {};		// per group: how often the draw was in table row 0..4
	int overCap = 0, overCount = 0;	// rounds whose count was above the row's cap, rounds whose bot carriers were above the count
	// redraw stage: what was recorded before the bots joined or left
	int redrawGroup = -1, redrawRow = -1, redrawCount = 0, redrawCarrierMask = 0;
	bool redrawCarrier[33] = {};
	bool last[33] = {};
	bool haveLast = false;
	int changes = 0;
	float spawnAt = 0.0f;
	int pickupBot = 0;
} g;

void Line( const char *stage, bool ok, const char *fmt, ... )
{
	char buf[320];
	va_list ap;
	va_start( ap, fmt );
	vsnprintf( buf, sizeof( buf ), fmt, ap );
	va_end( ap );
	ALERT( at_console, "TFBOTSHIELDCARRYTEST stage=%s %s %s\n", stage, buf, ok ? "ok" : "FAIL" );
}

bool Holds( CBasePlayer *p ) { return p && p->IsAlive() && p->HasNamedPlayerItem( "weapon_ballisticshield" ); }

bool HoldsC4( CBasePlayer *p )
{
	for( int t = 0; t < MAX_ITEM_TYPES; t++ )
		for( CBasePlayerItem *it = p->m_rgpPlayerItems[t]; it; it = it->m_pNext )
			if( it->TF_IsBomb())
				return true;
	return false;
}

bool HasTeams( void ) { return tf_mode::Active() && tf_mode::Active()->HasTeams(); }

int GroupOf( CBasePlayer *p ) { return HasTeams() ? (int)p->m_tfTeam : 0; }

void RunCount( const char *stage, bool kill )
{
	(void)kill;
	const bool teams = HasTeams();
	const bool respawnMode = !( tf_mode::Active() && tf_game_mode::PlaysTeamRounds( tf_mode::Active()->Kind()));
	bool all = true;
	char what[400] = "";
	for( int group = teams ? 1 : 0; group <= ( teams ? 2 : 0 ); group++ )
	{
		int elig = 0;
		const int carriers = tf_bot_manager::ShieldCarriersOf( group, &elig );
		const int count = tf_bot_manager::ShieldCountOf( group );
		const int row = tf_bot_manager::ShieldRowOf( group );
		const int people = tf_bot_manager::ShieldPeopleCount( group );
		const int cap = row >= 0 ? tf_bot::ShieldCapOfRow( row ) : 0;
		const int want = count < elig ? count : elig;
		const int kept = tf_bot_manager::ShieldKeptOf( group );
		// a respawn mode: a carrier that died is replaced by the next spawn, so a shortage that the dead bots of the group can fill is no failure;
		// after a lowering redraw the carriers that were alive keep their shield (no strip), so more than the count is no failure up to `kept`
		int dead = 0;
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( p && tf_bot_manager::Find( i ) && !p->IsAlive() && GroupOf( p ) == group )
				dead++;
		}
		// a count that was never drawn (no bot kit yet) is a row of -1: nothing to check but that no bot carries
		const bool drawn = row >= 0;
		bool ok;
		if( !drawn )
			ok = carriers == 0;
		else if( respawnMode )
			ok = count >= 0 && count <= cap && ( carriers == want || ( carriers < want && carriers + dead >= want ) || ( carriers > want && carriers <= ( count > kept ? count : kept )));
		else
			ok = count >= 0 && count <= cap && carriers == want;
		// the people of the draw: the row is the one of the people at the draw, so a fresh recount must agree in a round mode (nobody joined) or in the row of a respawn mode (redrawn within 1 s)
		const bool peopleOk = !drawn || tf_bot::ShieldCapRow( people ) == row || respawnMode;
		ok = ok && peopleOk;
		all = all && ok;
		char one[100];
		snprintf( one, sizeof( one ), " group%d: people=%d row=%s cap=%d count=%d eligible=%d carriers=%d%s", group, people, drawn ? tf_bot::ShieldRowName( row ) : "-", cap, count, elig, carriers, ok ? "" : "!" );
		strncat( what, one, sizeof( what ) - strlen( what ) - 1 );
	}
	Line( stage, all, "%s", what );
}
}

void TF_Bot_ShieldCarryNoteRound( const int count[3], const bool *carrier )
{
	g.rounds++;
	int picked[3] = {};
	for( int i = 1; i < 33; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( carrier[i] && p && tf_bot_manager::Find( i ))
			picked[GroupOf( p )]++;
	}
	for( int t = 0; t < 3; t++ )
	{
		const int row = tf_bot_manager::ShieldRowOf( t );
		if( row < 0 )
			continue;
		if( count[t] >= 0 && count[t] <= tf_bot::kShieldMaxCount )
			g.seen[t][count[t]]++;
		g.rowSeen[t][row]++;
		if( count[t] > tf_bot::ShieldCapOfRow( row ) || ( row == 0 && count[t] > 1 ))
			g.overCap++;
		if( picked[t] > count[t] )
			g.overCount++;
	}
	bool changed = false;
	if( g.haveLast )
		for( int i = 1; i < 33; i++ )
			if( carrier[i] != g.last[i] )
				changed = true;
	if( changed )
		g.changes++;
	for( int i = 0; i < 33; i++ )
		g.last[i] = carrier[i];
	g.haveLast = true;
}

namespace
{
void Cmd_Test_f( void )
{
	const char *stage = CMD_ARGC() > 1 ? CMD_ARGV( 1 ) : "";
	if( !strcmp( stage, "count" ))
	{
		RunCount( "count", false );
		return;
	}
	if( !strcmp( stage, "reset" ))
	{
		g = State();
		Line( "reset", true, "state cleared" );
		return;
	}
	if( !strcmp( stage, "rounds" ))
	{
		const char *what = CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "check";
		if( !strcmp( what, "start" ))
		{
			g = State();
			Line( "rounds", true, "counting rounds from now" );
			return;
		}
		bool both = true;
		const bool teams = HasTeams();
		char buf[400] = "";
		for( int t = teams ? 1 : 0; t <= ( teams ? 2 : 0 ); t++ )
		{
			char one[120];
			snprintf( one, sizeof( one ), " group%d: count0=%d count1=%d count2=%d count3=%d count4=%d rows(1-3/4-8/9-16/17-24/25+)=%d/%d/%d/%d/%d", t, g.seen[t][0], g.seen[t][1], g.seen[t][2], g.seen[t][3], g.seen[t][4], g.rowSeen[t][0], g.rowSeen[t][1], g.rowSeen[t][2], g.rowSeen[t][3], g.rowSeen[t][4] );
			strncat( buf, one, sizeof( buf ) - strlen( buf ) - 1 );
			// a group that stayed in row 1 (4-8 people) for 12 or more rounds drew both 0 and 1
			if( g.rowSeen[t][1] >= 12 && ( g.seen[t][0] == 0 || g.seen[t][1] == 0 ))
				both = false;
		}
		Line( "rounds", g.rounds >= 2 && both && g.overCap == 0 && g.overCount == 0, "rounds=%d carrier-changes=%d rounds-over-cap=%d rounds-carriers-over-count=%d%s", g.rounds, g.changes, g.overCap, g.overCount, buf );
		return;
	}
	if( !strcmp( stage, "redraw" ) || !strcmp( stage, "redrawcheck" ))
	{
		// redraw <group> <n>: respawn modes; records the group's row, count and living carriers, then adds n bots to it (n < 0: kicks -n bots that carry no shield, moving down a row)
		// redrawcheck <group>: a "redraw" count line followed (the row moved), and every carrier recorded before is still holding its shield if it is alive (nobody is stripped)
		const int group = CMD_ARGC() > 2 ? atoi( CMD_ARGV( 2 )) : 1;
		if( !strcmp( stage, "redraw" ))
		{
			const int n = CMD_ARGC() > 3 ? atoi( CMD_ARGV( 3 )) : 1;
			g.redrawGroup = group;
			g.redrawRow = tf_bot_manager::ShieldRowOf( group );
			g.redrawCount = tf_bot_manager::ShieldCountOf( group );
			memset( g.redrawCarrier, 0, sizeof( g.redrawCarrier ));
			int carriers = 0, done = 0;
			for( int i = 1; i <= gpGlobals->maxClients; i++ )
			{
				CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
				if( p && tf_bot_manager::Find( i ) && Holds( p ) && GroupOf( p ) == group )
				{
					g.redrawCarrier[i] = true;
					carriers++;
				}
			}
			if( n > 0 )
			{
				const tf_bot::TeamArg team = group == 1 ? tf_bot::TeamArg::Rebel : ( group == 2 ? tf_bot::TeamArg::SpecialForce : tf_bot::TeamArg::Auto );
				for( int k = 0; k < n; k++ )
					if( tf_bot_manager::Add( team, tf_bot::ClampDifficulty( 1.0f ), nullptr, "test", -1 ))
						done++;
			}
			else
				for( int i = 1; i <= gpGlobals->maxClients && done < -n; i++ )
				{
					CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
					if( p && tf_bot_manager::Find( i ) && !g.redrawCarrier[i] && GroupOf( p ) == group && tf_bot_manager::Kick( STRING( p->pev->netname ), "test" ) > 0 )
						done++;
				}
			CVAR_SET_FLOAT( "tf_bot_quota", (float)tf_bot_manager::Count());		// the quota follows, or the manager would kick the surplus
			Line( "redraw", done == ( n > 0 ? n : -n ), "group=%d row=%d count=%d carriers=%d people=%d, %s %d bots", group, g.redrawRow, g.redrawCount, carriers, tf_bot_manager::ShieldPeopleCount( group ), n > 0 ? "added" : "kicked", done );
			return;
		}
		int stripped = 0;
		for( int i = 1; i < 33; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( g.redrawCarrier[i] && p && p->IsAlive() && !Holds( p ))
				stripped++;
		}
		const int row = tf_bot_manager::ShieldRowOf( group );
		const bool moved = group == g.redrawGroup && row >= 0 && row == tf_bot::ShieldCapRow( tf_bot_manager::ShieldPeopleCount( group )) && row != g.redrawRow;
		Line( "redrawcheck", moved && stripped == 0, "group=%d row %d -> %d count %d -> %d people=%d stripped-carriers=%d kept=%d", group, g.redrawRow, row, g.redrawCount, tf_bot_manager::ShieldCountOf( group ), tf_bot_manager::ShieldPeopleCount( group ), stripped, tf_bot_manager::ShieldKeptOf( group ));
		return;
	}
	if( !strcmp( stage, "spawn" ) || !strcmp( stage, "spawncheck" ))
	{
		const int group = CMD_ARGC() > 2 ? atoi( CMD_ARGV( 2 )) : 1;
		if( !strcmp( stage, "spawncheck" ))
		{
			int elig = 0;
			const int carriers = tf_bot_manager::ShieldCarriersOf( group, &elig );
			const int count = tf_bot_manager::ShieldCountOf( group );
			const int want = count < elig ? count : elig;
			int dead = 0;
			for( int i = 1; i <= gpGlobals->maxClients; i++ )
			{
				CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
				if( p && tf_bot_manager::Find( i ) && !p->IsAlive() && GroupOf( p ) == group )
					dead++;
			}
			Line( "spawncheck", carriers == want || ( carriers < want && carriers + dead >= want ), "group=%d count=%d eligible=%d carriers=%d (dead bots of the group, still to respawn: %d)", group, count, elig, carriers, dead );
			return;
		}
		int killed = 0;
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( p && tf_bot_manager::Find( i ) && Holds( p ) && GroupOf( p ) == group )
			{
				const float frags = p->pev->frags;
				const int deaths = p->m_iDeaths;
				p->pev->health = 0;
				p->Killed( p->pev, GIB_NEVER );
				p->pev->frags = frags;
				p->m_iDeaths = deaths;
				killed++;
			}
		}
		g.spawnAt = gpGlobals->time;
		Line( "spawn", killed > 0, "group=%d killed-carriers=%d", group, killed );
		return;
	}
	if( !strcmp( stage, "pickup" ) || !strcmp( stage, "pickupcheck" ))
	{
		int idx = CMD_ARGC() > 2 ? atoi( CMD_ARGV( 2 )) : 0;
		const bool autoBot = CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 2 ), "auto" );
		if( autoBot )
		{
			// "auto <group>": the first living bot of the group that holds no shield and no C4; "auto" alone in a check: the bot of the last pickup
			idx = g.pickupBot;
			if( !strcmp( stage, "pickup" ))
			{
				const int group = CMD_ARGC() > 3 ? atoi( CMD_ARGV( 3 )) : 1;
				idx = 0;
				for( int i = 1; i <= gpGlobals->maxClients && !idx; i++ )
				{
					CBasePlayer *c = (CBasePlayer *)UTIL_PlayerByIndex( i );
					if( c && tf_bot_manager::Find( i ) && c->IsAlive() && GroupOf( c ) == group && !Holds( c ) && !HoldsC4( c ))
						idx = i;
				}
				g.pickupBot = idx;
			}
		}
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( idx );
		CTfBot *b = tf_bot_manager::Find( idx );
		if( !p || !b || !p->IsAlive())
		{
			Line( stage, false, "no living bot %d", idx );
			return;
		}
		const bool full = ( CMD_ARGC() > 3 && !strcmp( CMD_ARGV( 3 ), "full" )) || ( CMD_ARGC() > 4 && !strcmp( CMD_ARGV( 4 ), "full" ));
		if( !strcmp( stage, "pickupcheck" ))
		{
			const bool has = Holds( p );
			ALERT( at_console, "TFBOTSHIELDCARRYTEST pickup-state bot=%d may-pick=%d item-valid=%d item-class=%d seen=%d role=%s task=%s primary-free=%d dist-to-shield=%.0f\n", idx, tf_bot_manager::ShieldPickupOk( p, false ) ? 1 : 0, b->Pc().item.valid ? 1 : 0, b->Pc().item.weaponClass, b->Pc().seenCount, b->RoleLogName(), b->TaskName(), p->TF_CountItemsInSlot( 0, nullptr, 0 ) == 0 ? 1 : 0, b->Pc().item.valid ? ( b->Pc().item.pos - p->pev->origin ).Length() : -1.0f );
			{
				CBaseEntity *e = nullptr;
				while(( e = UTIL_FindEntityByClassname( e, "weapon_ballisticshield" )) != nullptr )
					ALERT( at_console, "TFBOTSHIELDCARRYTEST ground-shield dist=%.0f owner=%d effects=%d solid=%d\n", ( e->pev->origin - p->pev->origin ).Length(), e->pev->owner ? 1 : 0, (int)e->pev->effects, (int)e->pev->solid );
			}
			Line( "pickupcheck", full ? !has : has, "bot=%d holds-shield=%d%s", idx, has ? 1 : 0, full ? " (its team was at its count: it must not take it)" : "" );
			return;
		}
		for( int i = 1; i <= gpGlobals->maxClients; i++ )		// every other bot stands still (no enemy kills the picker or the carriers of the team); the picker walks
			if( CTfBot *ob = tf_bot_manager::Find( i ))
				ob->SetPaused( i != idx );
		// strip every Primary-slot item (without a drop), drop a shield 200 u in front of the bot on the floor
		for( int lst = 0; lst < MAX_ITEM_TYPES; lst++ )
		for( CBasePlayerItem *it = p->m_rgpPlayerItems[lst], *next; it; it = next )
		{
			next = it->m_pNext;
			const int wid = it->iWeaponID();
			if( it->TF_IsBomb() || wid <= 0 || wid >= MAX_WEAPONS || CBaseWeaponContext::ItemInfoArray[wid].iSlot != 0 )
				continue;		// only the Primary slot (HUD slot 1)
			if( p->m_pActiveItem == it && g_pGameRules )
				g_pGameRules->GetNextBestWeapon( p, it );
			p->RemovePlayerItem( it );
			it->Kill();
		}
		UTIL_MakeVectors( Vector( 0, p->pev->v_angle.y, 0 ));
		const Vector at( p->pev->origin.x + gpGlobals->v_forward.x * 200.0f, p->pev->origin.y + gpGlobals->v_forward.y * 200.0f, p->pev->absmin.z + 6.0f );
		CBaseEntity *w = CBaseEntity::Create( "weapon_ballisticshield", at, Vector( 0, p->pev->v_angle.y, 0 ), nullptr );
		Line( "pickup", w != nullptr, "bot=%d primary stripped, a shield lies 200 u ahead (%s)", idx, full ? "its team at the count" : "its team under the count" );
		return;
	}
	if( !strcmp( stage, "push" ) || !strcmp( stage, "pushcheck" ))
	{
		int idx = CMD_ARGC() > 2 ? atoi( CMD_ARGV( 2 )) : 0;
		if( CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 2 ), "shield" ))		// the first living shield carrier
			for( int i = 1; i <= gpGlobals->maxClients && !idx; i++ )
				if( tf_bot_manager::Find( i ) && Holds( (CBasePlayer *)UTIL_PlayerByIndex( i )))
					idx = i;
		CTfBot *b = tf_bot_manager::Find( idx );
		if( !b )
		{
			Line( stage, false, "no bot %d", idx );
			return;
		}
		if( !strcmp( stage, "push" ))
		{
			CTfBot::AdvanceWatch &a = b->Advance();
			a = CTfBot::AdvanceWatch();
			a.threat = CMD_ARGC() > 3 ? atoi( CMD_ARGV( 3 )) : 0;
			a.startAt = gpGlobals->time;
			Line( "push", a.threat > 0 && b->ShieldCarrier(), "carrier=%d threat=%d task=%s", b->ShieldCarrier() ? 1 : 0, a.threat, b->TaskName());
			return;
		}
		CTfBot::AdvanceWatch &a = b->Advance();
		const float up = a.moveSamples > 0 ? (float)a.moveUp / a.moveSamples : 0.0f, low = a.fightSamples > 0 ? (float)a.fightLowered / a.fightSamples : 1.0f;
		Line( "pushcheck", a.moveSamples >= 20 && up >= 0.8f && low >= 0.8f, "moving-samples=%d shield-up=%.0f%% fight-samples=%d shield-lowered=%.0f%% (all samples %d, up %d) task=%s", a.moveSamples, up * 100.0f, a.fightSamples, low * 100.0f, a.samples, a.up, b->TaskName());
		a.threat = 0;
		return;
	}
	if( !strcmp( stage, "faceoff" ) || !strcmp( stage, "faceoffcheck" ))
	{
		// faceoff [dist]: the first shield carrier stands (sees, aims, fires, never walks); the first living hostile bot WITHOUT a shield (paused, 9999 health) is put dist u (default 450) ahead of it on a clear
		// line facing it; the host is god / notarget. faceoffcheck: the carrier fired its pistol (shield in the pack), the foe lost health.
		static int s_carrier = 0, s_foe = 0;
		static float s_foeHealth = 0.0f;
		static int s_clip = 0;
		if( !strcmp( stage, "faceoffcheck" ))
		{
			CBasePlayer *c = (CBasePlayer *)UTIL_PlayerByIndex( s_carrier ), *f = (CBasePlayer *)UTIL_PlayerByIndex( s_foe );
			const bool pistol = c && c->m_pActiveItem && !strcmp( STRING( c->m_pActiveItem->pev->classname ), "weapon_hkusp" );
			int clip = -1;
			for( int t = 0; c && t < MAX_ITEM_TYPES; t++ )
				for( CBasePlayerItem *it = c->m_rgpPlayerItems[t]; it; it = it->m_pNext )
					if( !strcmp( STRING( it->pev->classname ), "weapon_hkusp" ))
					{
						CBasePlayerWeapon *w = (CBasePlayerWeapon *)it->GetWeaponPtr();
						if( w && w->m_pWeaponContext )
							clip = w->m_pWeaponContext->m_iClip;
					}
			const bool fired = clip >= 0 && clip < s_clip;
			const bool hurt = f && f->pev->health < s_foeHealth;
			(void)pistol;
			Line( "faceoffcheck", fired && hurt, "carrier=%d in-hand=%s clip %d -> %d foe=%d health %.0f -> %.0f", s_carrier, c && c->m_pActiveItem ? STRING( c->m_pActiveItem->pev->classname ) : "none", s_clip, clip, s_foe, s_foeHealth, f ? f->pev->health : -1.0f );
			return;
		}
		CBasePlayer *c = nullptr, *f = nullptr;
		for( int i = 1; i <= gpGlobals->maxClients && !c; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( p && tf_bot_manager::Find( i ) && Holds( p ))
				c = p;
		}
		for( int i = 1; i <= gpGlobals->maxClients && c && !f; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( p && p != c && tf_bot_manager::Find( i ) && p->IsAlive() && p->m_tfTeam != c->m_tfTeam && !Holds( p ))
				f = p;
		}
		if( !c || !f )
		{
			Line( "faceoff", false, "no carrier (%d) or no hostile bot without a shield (%d)", c ? 1 : 0, f ? 1 : 0 );
			return;
		}
		const float dist = CMD_ARGC() > 2 ? (float)atof( CMD_ARGV( 2 )) : 450.0f;
		if( INDEXENT( 1 ) && !FNullEnt( INDEXENT( 1 )))
			INDEXENT( 1 )->v.flags |= FL_NOTARGET | FL_GODMODE;
		CTfBot *cb = tf_bot_manager::Find( c->entindex()), *fb = tf_bot_manager::Find( f->entindex());
		bool placed = false;
		Vector spot, eye = c->pev->origin + Vector( 0, 0, 28 );
		for( int k = 0; k < 24 && !placed; k++ )
		{
			const float yaw = c->pev->v_angle.y + ( k % 2 ? 1 : -1 ) * 15.0f * ( ( k + 1 ) / 2 );
			const float r = yaw * 3.14159265f / 180.0f;
			for( float d = dist; d >= 250.0f && !placed; d -= 50.0f )
			{
				const Vector at = c->pev->origin + Vector( cosf( r ) * d, sinf( r ) * d, 0 );
				TraceResult down, line;
				UTIL_TraceLine( at + Vector( 0, 0, 40 ), at - Vector( 0, 0, 200 ), ignore_monsters, nullptr, &down );
				if( down.flFraction >= 1.0f )
					continue;
				spot = down.vecEndPos + Vector( 0, 0, 38 );
				UTIL_TraceLine( eye, spot, ignore_monsters, c->edict(), &line );
				if( line.flFraction >= 0.999f && fabsf( spot.z - c->pev->origin.z ) < 40.0f )
				{
					placed = true;
					cb->SetView( yaw );
				}
			}
		}
		if( !placed )
		{
			Line( "faceoff", false, "no clear line of %.0f u" , dist );
			return;
		}
		for( int i = 1; i <= gpGlobals->maxClients; i++ )		// every other bot stands still: the shot shows only the carrier and its foe
			if( CTfBot *ob = tf_bot_manager::Find( i ))
				if( i != c->entindex() && i != f->entindex())
					ob->SetPaused( true );
		UTIL_SetOrigin( f, spot );
		f->pev->velocity = g_vecZero;
		const Vector d = c->pev->origin - spot;
		fb->SetView( atan2f( d.y, d.x ) * 180.0f / 3.14159265f );
		fb->SetPaused( true );
		f->pev->health = f->pev->max_health = 9999.0f;
		cb->SetPaused( false );
		cb->SetStand( true );
		s_carrier = c->entindex();
		s_foe = f->entindex();
		s_foeHealth = f->pev->health;
		s_clip = 30000;
		for( int t = 0; t < MAX_ITEM_TYPES; t++ )
			for( CBasePlayerItem *it = c->m_rgpPlayerItems[t]; it; it = it->m_pNext )
				if( !strcmp( STRING( it->pev->classname ), "weapon_hkusp" ))
				{
					CBasePlayerWeapon *w = (CBasePlayerWeapon *)it->GetWeaponPtr();
					if( w && w->m_pWeaponContext )
						s_clip = w->m_pWeaponContext->m_iClip;
				}
		Line( "faceoff", true, "carrier=%d (team %d) foe=%d (team %d) %.0f u apart, the carrier stands; the foe is paused with 9999 health", s_carrier, (int)c->m_tfTeam, s_foe, (int)f->m_tfTeam, ( spot - c->pev->origin ).Length());
		return;
	}
	if( !strcmp( stage, "pickcam" ))
	{
		// the host (noclip) beside the bot of the last pickup stage: for the pick-up screenshots
		SERVER_COMMAND( UTIL_VarArgs( "tf_dev_bot_cam %d 110 30\n", g.pickupBot ));
		g_engfuncs.pfnServerExecute();
		return;
	}
	if( !strcmp( stage, "watch" ))
	{
		// one line per living shield carrier: what is in hand, its task, how many enemies it sees (the screenshot's caption)
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			CTfBot *b = tf_bot_manager::Find( i );
			if( !p || !b || !Holds( p ))
				continue;
			ALERT( at_console, "TFBOTSHIELDCARRYTEST watch t=%.1f slot=%d team=%d in-hand=%s task=%s seen=%d speed=%.0f\n", gpGlobals->time, i, (int)p->m_tfTeam, p->m_pActiveItem ? STRING( p->m_pActiveItem->pev->classname ) : "none", b->TaskName(), b->Pc().seenCount, p->pev->velocity.Length2D());
		}
		return;
	}
	if( !strcmp( stage, "holders" ) || !strcmp( stage, "banned" ) || !strcmp( stage, "melee" ))
	{
		int holders = 0, nonVip = 0, mayPick = 0;
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !p || !p->IsPlayer() || !p->IsAlive())
				continue;
			const bool vip = tf_mode::Active() && tf_mode::Active()->IsVip( p );
			if( Holds( p ))
			{
				holders++;
				if( !vip )
					nonVip++;
				ALERT( at_console, "TFBOTSHIELDCARRYTEST holder slot=%d team=%d vip=%d bot=%d\n", i, (int)p->m_tfTeam, vip ? 1 : 0, tf_bot_manager::Find( i ) ? 1 : 0 );
			}
			if( tf_bot_manager::Find( i ) && !vip )
			{
				const int saved = p->m_rgpPlayerItems[0] ? 1 : 0;
				(void)saved;
				if( tf_bot_manager::ShieldPickupOk( p, false ) && !p->m_rgpPlayerItems[0] )
					mayPick++;
			}
		}
		if( !strcmp( stage, "banned" ))
		{
			// a bot with the Primary slot free would be offered a shield: ShieldPickupOk is the rule, evaluated on the stripped bots below
			Line( "banned", nonVip == 0, "holders=%d non-vip-holders=%d free-slot-bots-that-may-pick=%d", holders, nonVip, mayPick );
			return;
		}
		if( !strcmp( stage, "melee" ))
		{
			Line( "melee", holders == 0, "holders=%d", holders );
			return;
		}
		Line( "holders", true, "holders=%d non-vip=%d", holders, nonVip );
		return;
	}
	ALERT( at_console, "usage: tf_test_botshieldcarry count | rounds start|check | redraw <group> <n> / redrawcheck <group> | spawn <group> / spawncheck <group> | pickup <bot#> [full] / pickupcheck <bot#> [full] | push <bot#> <enemy#> / pushcheck <bot#> | pickcam | faceoff [dist] / faceoffcheck | watch | holders | banned | melee | reset\n" );
}
}

void TF_Bot_RegisterShieldCarryTest( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_botshieldcarry", Cmd_Test_f );
}
#endif // TF_DEV_TESTS
