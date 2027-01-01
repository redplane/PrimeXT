/*
tf_kill_mark_server.cpp - Tactical Force P15ca.6: the server side of the kill mark image effect (see tf_kill_mark_server.h)
Every counted kill of a human (a player killed by him, or a monster killed by him) goes through Count(): the streak, the precedence and the image come from the pure
tf_kill_mark rules. The message goes only to the killer and only when he is a human (never a bot). A team kill and a suicide show nothing.
The "first kill" flag is the match mode's round number (KillMarkEpoch): a new round or match makes the next counted kill a first kill again (multiplayer only).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "monsters.h"
#include "player.h"
#include "weapons.h"
#include "user_messages.h"
#include "gamerules/gamerules.h"
#include "gamerules/tf_mode.h"
#include "tf_kill_mark_server.h"
#include "tf_player_grenade.h"
#include "weapons/tf_grenade.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_grenade_weapon.h"
#include "weapons/m61.h"
#include "tf_teams.h"
#include <string.h>
#include <stdio.h>
#include <stdarg.h>

namespace tf_kill_mark_server
{
using tf_kill_mark::Mark;

namespace
{
int g_firstEpoch = -1;	// the KillMarkEpoch of the last first kill; -1 = none since the level started
#ifdef TF_DEV_TESTS
int g_sentTotal[33] = {};
Mark g_lastSent[33] = {};
#endif

bool IsHuman( CBaseEntity *e )
{
	return e && e->IsPlayer() && ( e->pev->flags & FL_CLIENT ) && !( e->pev->flags & FL_FAKECLIENT );
}

bool Multiplayer( void )
{
	return g_pGameRules && g_pGameRules->IsMultiplayer();
}

// the first counted kill of the round / match (multiplayer only); asking marks it done
bool TakeFirstKill( void )
{
	if( !Multiplayer())
		return false;
	const int epoch = g_pGameRules->Mode()->KillMarkEpoch();
	if( epoch == g_firstEpoch )
		return false;
	g_firstEpoch = epoch;
	return true;
}

bool KnifeKill( CBasePlayer *killer, entvars_t *inflictor )
{
	if( !killer->m_pActiveItem || !inflictor || inflictor != killer->pev )
		return false;
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( STRING( killer->m_pActiveItem->pev->classname ));
	return e && e->weaponClass == tf_weapon_registry::WeaponClass::Melee;
}

bool GrenadeKill( entvars_t *inflictor )
{
	if( !inflictor )
		return false;
	CPlayerGrenade *g = dynamic_cast<CPlayerGrenade *>( CBaseEntity::Instance( inflictor ));
	if( !g )
		return false;
	const tf_grenade::Def *def = tf_grenade::DefFor( g->m_iWeaponId );
	return def && def->blastKind == tf_grenade::BlastKind::Frag;
}

// a counted kill by `killer` (a player, human or bot): the streak, the mark, the message. victimIndex 0 = a monster.
void Count( CBasePlayer *killer, int victimIndex, bool headshot, bool knife, bool grenade )
{
	const bool first = TakeFirstKill();	// any counted kill uses the round's first kill, a bot's too
	if( !IsHuman( killer ))
		return;
	tf_kill_mark::KillFacts k = {};
	k.now = gpGlobals->time;
	k.headshot = headshot;
	k.knife = knife;
	k.grenade = grenade;
	k.firstKill = first;
	k.lastKill = Multiplayer() && g_pGameRules->Mode()->IsMatchWinningKill( killer );
	k.victimIndex = victimIndex;
	const Mark m = tf_kill_mark::OnKill( killer->m_tfKillMark, k );
	const char *why = first ? "first" : k.lastKill ? "last" : headshot ? "headshot" : knife ? "knife" : grenade ? "grenade" : "kill";
	Send( killer, m, why );
}
}

bool KnifeKillOf( CBasePlayer *killer, entvars_t *inflictor )
{
	return killer && KnifeKill( killer, inflictor );
}

void Send( CBasePlayer *to, Mark m, const char *why )
{
	if( !IsHuman( to ) || !tf_kill_mark::IsValid( (int)m ))
		return;
	MESSAGE_BEGIN( MSG_ONE, gmsgTFKillMark, NULL, to->edict());
		WRITE_BYTE( (int)m );
	MESSAGE_END();
	ALERT( at_console, "TFKILLMARK player=%d mark=%s level=%d why=%s\n", to->entindex(), tf_kill_mark::Name( m ), to->m_tfKillMark.level, why ? why : "" );
#ifdef TF_DEV_TESTS
	const int i = to->entindex();
	if( i > 0 && i < 33 )
	{
		g_sentTotal[i]++;
		g_lastSent[i] = m;
	}
#endif
}

void OnPlayerKilled( CBasePlayer *victim, entvars_t *pKiller, entvars_t *inflictor )
{
	if( !victim )
		return;
	CBaseEntity *k = pKiller ? CBaseEntity::Instance( pKiller ) : nullptr;
	CBasePlayer *killer = ( k && k->IsPlayer()) ? (CBasePlayer *)k : nullptr;
	const int killerIndex = ( killer && killer != victim ) ? killer->entindex() : 0;
	tf_kill_mark::OnKilledBy( victim->m_tfKillMark, killerIndex );	// the victim's streak ends; he remembers who killed him
	if( !killer )
		return;
	if( killer == victim )
	{
		tf_kill_mark::KillFacts s = {};
		s.now = gpGlobals->time;
		s.suicide = true;
		tf_kill_mark::OnKill( killer->m_tfKillMark, s );
		return;
	}
	if( tf_teams::SameTeam( killer->m_tfTeam, victim->m_tfTeam ))
	{
		ALERT( at_console, "TFKILLMARK none killer=%d victim=%d why=teamkill\n", killer->entindex(), victim->entindex());
		return;
	}
	Count( killer, victim->entindex(), victim->m_LastHitGroup == HITGROUP_HEAD, KnifeKill( killer, inflictor ), GrenadeKill( inflictor ));
}

void OnNpcKilled( CBaseMonster *victim, entvars_t *attacker, entvars_t *inflictor )
{
	if( !victim || victim->IsPlayer() || !attacker )
		return;
	CBaseEntity *k = CBaseEntity::Instance( attacker );
	if( !k || !k->IsPlayer())
		return;
	CBasePlayer *killer = (CBasePlayer *)k;
	if( !tf_kill_mark::NpcKillCounts( STRING( victim->pev->classname )))	// P15cm.6: a hostage kill is a penalised act (-1 frag): no mark, no streak
	{
		ALERT( at_console, "TFKILLMARK none killer=%d victim=%d why=hostage\n", killer->entindex(), victim->entindex());
		return;
	}
	if( victim->IRelationship( killer ) == R_AL )	// an ally of the player is no kill
	{
		ALERT( at_console, "TFKILLMARK none killer=%d victim=%d why=ally\n", killer->entindex(), victim->entindex());
		return;
	}
	Count( killer, 0, victim->m_LastHitGroup == HITGROUP_HEAD, KnifeKill( killer, inflictor ), GrenadeKill( inflictor ));
}

void OnBombPlanted( CBasePlayer *planter )
{
	Send( planter, Mark::BombPlanted, "plant" );
}

void OnBombDefused( CBasePlayer *defuser )
{
	Send( defuser, Mark::BombDefused, "defuse" );
}

void OnPlayerSpawn( CBasePlayer *pl )
{
	if( pl )
		tf_kill_mark::OnSpawn( pl->m_tfKillMark );
}

void OnLevelStart( void )
{
	g_firstEpoch = -1;
#ifdef TF_DEV_TESTS
	memset( g_sentTotal, 0, sizeof( g_sentTotal ));
	memset( g_lastSent, 0, sizeof( g_lastSent ));
#endif
}

#ifdef TF_DEV_TESTS
int SentTotal( int playerIndex )
{
	return ( playerIndex > 0 && playerIndex < 33 ) ? g_sentTotal[playerIndex] : 0;
}

Mark LastSent( int playerIndex )
{
	return ( playerIndex > 0 && playerIndex < 33 ) ? g_lastSent[playerIndex] : Mark::None;
}

namespace
{
struct Result
{
	const char *rules;
	const char *stage;
	bool ok = true;
	char why[512] = "";
	void Fail( const char *fmt, ... )
	{
		if( ok )
		{
			va_list a;
			va_start( a, fmt );
			vsnprintf( why, sizeof( why ), fmt, a );
			va_end( a );
		}
		ok = false;
	}
	void Check( bool cond, const char *what ) { if( !cond ) Fail( "%s", what ); }
	void Print() { ALERT( at_console, "TFKILLMARKTEST %s %s: %s%s%s\n", rules, stage, ok ? "ok" : "FAIL", ok ? "" : " ", ok ? "" : why ); }
};

CBasePlayer *Client( int argIndex )
{
	edict_t *pent = INDEXENT( atoi( CMD_ARGV( argIndex )));
	if( FNullEnt( pent ) || !( pent->v.flags & FL_CLIENT ))
		return nullptr;
	return (CBasePlayer *)CBaseEntity::Instance( pent );
}

// the victim: the client named by argument 3, else the first other connected player (a bot)
CBasePlayer *VictimFor( CBasePlayer *killer )
{
	if( CMD_ARGC() > 3 )
		if( CBasePlayer *v = Client( 3 ))
			return v;
	CBasePlayer *any = nullptr;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || p == killer || !p->IsPlayer() || !( p->pev->flags & FL_FAKECLIENT ))
			continue;
		if( !tf_teams::SameTeam( p->m_tfTeam, killer->m_tfTeam ))	// an enemy when the mode has teams
			return p;
		if( !any )
			any = p;
	}
	return any;
}

void Respawn( CBasePlayer *pl )
{
	pl->pev->health = 100;
	pl->pev->deadflag = DEAD_NO;
	pl->pev->takedamage = DAMAGE_AIM;
	pl->Spawn();
}

// the next kill is no first kill, and the killer starts with no streak
void Prime( CBasePlayer *killer )
{
	if( Multiplayer())
		g_firstEpoch = g_pGameRules->Mode()->KillMarkEpoch();
	killer->m_tfKillMark = tf_kill_mark::PlayerState();
}

// the killer kills the victim through the real damage path: Killed -> PlayerKilled -> this module. inflictor null = the world (a bullet's inflictor is the shooter, which a knife kill needs: pass killer->pev).
void KillPlayer( CBasePlayer *killer, CBasePlayer *victim, int hitgroup, entvars_t *inflictor, int dmgType )
{
	Respawn( victim );
	victim->m_LastHitGroup = hitgroup;
	victim->m_iTfDamageHitgroup = hitgroup;
	victim->TakeDamage( inflictor ? inflictor : VARS( INDEXENT( 0 )), killer->pev, 1000.0f, dmgType );
}

bool Sent( CBasePlayer *pl, Mark m ) { return LastSent( pl->entindex()) == m; }

void Cmd_f( void )
{
	if( CMD_ARGC() < 3 )
	{
		ALERT( at_console, "usage: tf_test_killmark <client#> <streak|headshot|knife-select|knife|grenade|revenge|teamkill-none|bot-killer-none|npc-kill|hostage-kill|bomb|first|last|arm|fire|spawn-reset|suicide-reset> [victim# | last: victim# n]\n" );
		return;
	}
	CBasePlayer *killer = Client( 1 );
	Result r;
	r.rules = Multiplayer() ? "multiplayer" : "single-player";
	r.stage = CMD_ARGV( 2 );
	if( !killer )
	{
		r.Fail( "client %s is not a client", CMD_ARGV( 1 ));
		r.Print();
		return;
	}
	const char *stage = CMD_ARGV( 2 );
	CBasePlayer *victim = VictimFor( killer );
	const bool needsVictim = strcmp( stage, "knife-select" ) && strcmp( stage, "npc-kill" ) && strcmp( stage, "hostage-kill" ) && strcmp( stage, "bomb" ) && strcmp( stage, "spawn-reset" ) && strcmp( stage, "suicide-reset" );
	if( needsVictim && !victim )
	{
		r.Fail( "no second player to kill (single-player has no bots: use npc-kill)" );
		r.Print();
		return;
	}

	if( !strcmp( stage, "streak" ))
	{
		// nine kills inside the window: 1 .. 8, then 1 again
		Prime( killer );
		const Mark want[9] = { Mark::Kill1, Mark::Kill2, Mark::Kill3, Mark::Kill4, Mark::Kill5, Mark::Kill6, Mark::Kill7, Mark::Kill8, Mark::Kill1 };
		const int before = SentTotal( killer->entindex());
		for( int i = 0; i < 9; i++ )
		{
			KillPlayer( killer, victim, HITGROUP_CHEST, nullptr, DMG_BULLET );
			if( !Sent( killer, want[i] ))
				r.Fail( "kill %d showed %s, expected %s", i + 1, tf_kill_mark::Name( LastSent( killer->entindex())), tf_kill_mark::Name( want[i] ));
		}
		r.Check( SentTotal( killer->entindex()) - before == 9, "nine kills must send exactly nine marks" );
		r.Check( killer->m_tfKillMark.level == 0, "the ninth kill restarts the streak at level 0" );
	}
	else if( !strcmp( stage, "headshot" ))
	{
		Prime( killer );
		KillPlayer( killer, victim, HITGROUP_HEAD, nullptr, DMG_BULLET );
		r.Check( Sent( killer, Mark::Headshot ), "a head hit kill must show headshot" );
	}
	else if( !strcmp( stage, "knife-select" ))
	{
		if( !killer->HasNamedPlayerItem( "weapon_knife" ))
			killer->GiveNamedItem( "weapon_knife" );
		killer->SelectItem( "weapon_knife" );
	}
	else if( !strcmp( stage, "knife" ))
	{
		Prime( killer );
		if( !killer->HasNamedPlayerItem( "weapon_knife" ))
			killer->GiveNamedItem( "weapon_knife" );
		if( !killer->m_pActiveItem || !FClassnameIs( killer->m_pActiveItem->pev, "weapon_knife" ))
			killer->SelectItem( "weapon_knife" );	// the switch holsters first (P15p): run "knife-select" some frames before "knife"
		if( !killer->m_pActiveItem || !FClassnameIs( killer->m_pActiveItem->pev, "weapon_knife" ))
			r.Fail( "the knife is not the active weapon (run knife-select first)" );
		else
		{
			KillPlayer( killer, victim, HITGROUP_GENERIC, killer->pev, DMG_SLASH | DMG_NEVERGIB );
			r.Check( Sent( killer, Mark::Knife ), "a knife kill at level 0 must show knife_kill" );
			KillPlayer( killer, victim, HITGROUP_GENERIC, killer->pev, DMG_SLASH | DMG_NEVERGIB );
			r.Check( Sent( killer, Mark::Kill2 ), "a knife kill as the second of a streak must show kill_2" );
		}
	}
	else if( !strcmp( stage, "grenade" ))
	{
		Prime( killer );
		const tf_grenade::Def *def = tf_grenade::DefFor( WEAPON_M61 );
		CPlayerGrenade *g = def ? CPlayerGrenade::Throw( killer, *def, victim->GetAbsOrigin() + Vector( 0, 0, 40 ), g_vecZero, 60.0f, "killmark" ) : nullptr;
		if( !g )
			r.Fail( "no M61 grenade type" );
		else
		{
			g->pev->movetype = MOVETYPE_NONE;
			KillPlayer( killer, victim, HITGROUP_GENERIC, g->pev, DMG_BLAST | DMG_NEVERGIB );
			r.Check( Sent( killer, Mark::Grenade ), "a frag grenade kill at level 0 must show grenade_kill" );
			UTIL_Remove( g );
		}
	}
	else if( !strcmp( stage, "revenge" ))
	{
		Prime( killer );
		Respawn( killer );
		Prime( killer );
		victim->m_tfKillMark = tf_kill_mark::PlayerState();
		const int before = SentTotal( killer->entindex());
		killer->m_LastHitGroup = HITGROUP_CHEST;
		killer->m_iTfDamageHitgroup = HITGROUP_CHEST;
		killer->TakeDamage( victim->pev, victim->pev, 1000.0f, DMG_BULLET );	// the victim kills the human first
		r.Check( killer->m_tfKillMark.lastKilledBy == victim->entindex(), "the human must remember who killed him" );
		r.Check( SentTotal( killer->entindex()) == before, "the bot's kill must send the human nothing" );
		Respawn( killer );
		KillPlayer( killer, victim, HITGROUP_CHEST, nullptr, DMG_BULLET );
		r.Check( Sent( killer, Mark::Revenge ), "killing the player who killed him must show revenge" );
		r.Check( killer->m_tfKillMark.lastKilledBy == 0, "revenge is taken once" );
		KillPlayer( killer, victim, HITGROUP_CHEST, nullptr, DMG_BULLET );
		r.Check( !Sent( killer, Mark::Revenge ), "the second kill is no revenge" );
	}
	else if( !strcmp( stage, "teamkill-none" ))
	{
		Prime( killer );
		const tf_teams::Team k0 = killer->m_tfTeam, v0 = victim->m_tfTeam;
		killer->m_tfTeam = victim->m_tfTeam = tf_teams::Team::Rebel;
		const int before = SentTotal( killer->entindex());
		KillPlayer( killer, victim, HITGROUP_HEAD, nullptr, DMG_BULLET );
		const bool silent = SentTotal( killer->entindex()) == before;
		const int level = killer->m_tfKillMark.level;
		killer->m_tfTeam = k0;
		victim->m_tfTeam = v0;
		r.Check( silent, "a team kill must show nothing" );
		r.Check( level == -1, "a team kill must not count in the streak" );
	}
	else if( !strcmp( stage, "bot-killer-none" ))
	{
		// the bot kills the human: the bot gets no message and no streak state matters; the human remembers the bot
		Prime( killer );
		Respawn( killer );
		const int human = SentTotal( killer->entindex()), bot = SentTotal( victim->entindex());
		killer->m_LastHitGroup = HITGROUP_HEAD;
		killer->m_iTfDamageHitgroup = HITGROUP_HEAD;
		Respawn( victim );
		killer->TakeDamage( victim->pev, victim->pev, 1000.0f, DMG_BULLET );
		r.Check( SentTotal( victim->entindex()) == bot, "a bot killer must get no kill mark" );
		r.Check( SentTotal( killer->entindex()) == human, "the dead human must get no kill mark" );
	}
	else if( !strcmp( stage, "npc-kill" ))
	{
		Prime( killer );
		Respawn( killer );
		int n = 0, wrongs = 0;
		const char *classes[] = { "npc_blackops", "npc_zombie" };
		for( const char *cls : classes )
			for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, cls )) != nullptr; )
			{
				if( !e->IsAlive() || n >= 3 )
					continue;
				e->TakeDamage( VARS( INDEXENT( 0 )), killer->pev, 5000.0f, DMG_BULLET | DMG_NEVERGIB );
				const Mark want = (Mark)( (int)Mark::Kill1 + n );
				if( !Sent( killer, want ))
				{
					r.Fail( "NPC kill %d showed %s, expected %s", n + 1, tf_kill_mark::Name( LastSent( killer->entindex())), tf_kill_mark::Name( want ));
					wrongs++;
				}
				n++;
			}
		if( !n )
			r.Fail( "no living npc_blackops or npc_zombie (tf_dev_npc_spawn 3)" );
	}
	else if( !strcmp( stage, "hostage-kill" ))
	{
		// P15cm.6: killing a hostage shows no kill mark and does not count in the streak (a hostage kill is a penalised act); the next real kill is still kill_1
		Prime( killer );
		Respawn( killer );
		Prime( killer );
		int n = 0;
		const int before = SentTotal( killer->entindex());
		for( CBaseEntity *e = nullptr; ( e = UTIL_FindEntityByClassname( e, "hostage_entity" )) != nullptr && n < 2; )
		{
			if( !e->IsAlive())
				continue;
			e->TakeDamage( killer->pev, killer->pev, 5000.0f, DMG_BULLET | DMG_NEVERGIB );
			n++;
		}
		if( !n )
			r.Fail( "no living hostage_entity (tf_test_hostage / a cs_ map with hostages)" );
		r.Check( SentTotal( killer->entindex()) == before, "a hostage kill must send no kill mark" );
		r.Check( killer->m_tfKillMark.level == -1, "a hostage kill must not start or extend a streak" );
	}
	else if( !strcmp( stage, "bomb" ))
	{
		Prime( killer );
		killer->m_tfKillMark.level = 3;
		OnBombPlanted( killer );
		r.Check( Sent( killer, Mark::BombPlanted ), "planting must show set_c4" );
		OnBombDefused( killer );
		r.Check( Sent( killer, Mark::BombDefused ), "defusing must show defused_c4" );
		r.Check( killer->m_tfKillMark.level == 3, "the bomb marks leave the streak alone" );
		const int before = SentTotal( killer->entindex());
		OnBombPlanted( nullptr );
		OnBombDefused( nullptr );
		r.Check( SentTotal( killer->entindex()) == before, "an owner-less bomb sends nothing" );
	}
	else if( !strcmp( stage, "first" ))
	{
		// multiplayer: the first counted kill of the round / match is first_kill, the second is not; single-player has no first kill
		Prime( killer );
		g_firstEpoch = -1;
		KillPlayer( killer, victim, HITGROUP_CHEST, nullptr, DMG_BULLET );
		r.Check( Sent( killer, Multiplayer() ? Mark::FirstKill : Mark::Kill1 ), Multiplayer() ? "the first kill must show first_kill" : "single-player has no first kill: kill_1" );
		KillPlayer( killer, victim, HITGROUP_CHEST, nullptr, DMG_BULLET );
		r.Check( Sent( killer, Mark::Kill2 ), "the second kill must show kill_2, not first_kill" );
	}
	else if( !strcmp( stage, "last" ))
	{
		// last <n>: n kills in a row (arg 4); the n-th must be last_kill and none before it (set mp_tdm_killlimit / mp_ffa_fraglimit to n first)
		const int n = CMD_ARGC() > 4 ? atoi( CMD_ARGV( 4 )) : 10;
		Prime( killer );
		int lastAt = 0;
		for( int i = 1; i <= n; i++ )
		{
			KillPlayer( killer, victim, HITGROUP_CHEST, nullptr, DMG_BULLET );
			if( Sent( killer, Mark::LastKill ) && !lastAt )
				lastAt = i;
		}
		ALERT( at_console, "TFKILLMARKTEST last_kill_at=%d of %d\n", lastAt, n );
		r.Check( lastAt == n, "last_kill must appear exactly at the kill that reaches the limit" );
	}
	else if( !strcmp( stage, "arm" ))
	{
		// arm / fire: one kill across two commands (a respawned victim is spawn protected for a frame in team deathmatch / free-for-all): the script spaces them
		Respawn( victim );
		r.Check( victim->IsAlive(), "the victim must be alive" );
	}
	else if( !strcmp( stage, "fire" ))
	{
		victim->m_LastHitGroup = HITGROUP_CHEST;
		victim->m_iTfDamageHitgroup = HITGROUP_CHEST;
		victim->TakeDamage( VARS( INDEXENT( 0 )), killer->pev, 1000.0f, DMG_BULLET );
		r.Check( !victim->IsAlive(), "the victim must be dead (spawn protection over)" );
	}
	else if( !strcmp( stage, "spawn-reset" ))
	{
		killer->m_tfKillMark.level = 5;
		killer->m_tfKillMark.lastKilledBy = 7;
		Respawn( killer );
		r.Check( killer->m_tfKillMark.level == -1, "a respawn ends the streak" );
		r.Check( killer->m_tfKillMark.lastKilledBy == 7, "a respawn keeps the revenge memory" );
	}
	else if( !strcmp( stage, "suicide-reset" ))
	{
		Prime( killer );
		killer->m_tfKillMark.level = 4;
		const int before = SentTotal( killer->entindex());
		OnPlayerKilled( killer, killer->pev, killer->pev );	// what the multiplayer rules call at his own death (the single-player rules have no hook: his respawn ends the streak)
		r.Check( killer->m_tfKillMark.level == -1, "a suicide ends the streak" );
		r.Check( SentTotal( killer->entindex()) == before, "a suicide shows nothing" );
	}
	else
	{
		r.Fail( "unknown stage" );
	}
	r.Print();
}
}

void RegisterTest( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_killmark", Cmd_f );
}
#endif
}
