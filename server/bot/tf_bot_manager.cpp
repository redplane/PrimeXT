/*
tf_bot_manager.cpp - Tactical Force P15o: creation, removal, quota, commands and the per-frame loop of the bots (see tf_bot_manager.h)
Portions ported from SyPB (CCNHsK-Dev), Project SyPB/SyPB_BOT/source/control.cpp (CreateBot, MaintainBotQuota, RemoveFromTeam, KillAll) @4c364fb.
SyPB is GPL-3.0 (repository) with MIT notices (files): see licenses/NOTICE.txt.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "gamerules.h"
#include "gamerules/tf_mode.h"
#include "tf_intermission_server.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_nav.h"
#include "bot/tf_bot_names.h"
#include "bot/tf_bot_quota.h"
#include "bot/tf_bot_profile.h"
#include "bot/tf_bot_loadout.h"
#include "bot/tf_bot_grenade.h"
#include "weapons.h"
#include "bot/tf_bot_perception.h"
#include "bot/tf_bot_map.h"
#include "bot/tf_bot_team.h"
#include "bot/tf_bot_flank_run.h"
#include "bot/tf_bot_cover_board.h"
#include "bot/tf_bot_shieldcarry.h"
#include "tf_ghost_rules.h"
#include "weapons/ballistic_shield.h"
#include "tf_loadout_server.h"
#include "tf_vip_server.h"
#include "tf_ghost_server.h"
#include "tf_zombie_server.h"
#include "bot/tf_bot_zombie_server.h"
#include "bot/tf_bot_ghost_server.h"
#include "tf_bomb_vis.h"
#include "nav/tf_nav_world.h"
#include "bot/tf_bot_roam_run.h"
#include "bot/tf_bot_chat_server.h"
#include <string.h>
#include <stdlib.h>
#include <string>

extern BOOL ClientConnect( edict_t *pEntity, const char *pszName, const char *pszAddress, char szRejectReason[128] );
extern void ClientPutInServer( edict_t *pEntity );
#ifdef TF_DEV_TESTS
extern void TF_Bot_RegisterAmmoCvars( void );
extern void TF_Bot_RegisterSecondaryTest( void );		// P15bn.1
#endif

namespace
{
cvar_t tf_bot_quota = { "tf_bot_quota", "0", FCVAR_SERVER };
cvar_t tf_bot_quota_mode = { "tf_bot_quota_mode", "normal", FCVAR_SERVER };
cvar_t tf_bot_keep_slot = { "tf_bot_keep_slot", "1", FCVAR_SERVER };
cvar_t tf_bot_auto_kick = { "tf_bot_auto_kick", "1", FCVAR_SERVER };	// P15ca.21: 0 = a joining human never makes a bot leave
cvar_t tf_bot_difficulty = { "tf_bot_difficulty", "1", FCVAR_SERVER };
cvar_t tf_bot_join_team = { "tf_bot_join_team", "any", FCVAR_SERVER };
cvar_t tf_bot_class_chance_min = { "tf_bot_class_chance_min", "40", FCVAR_SERVER };
cvar_t tf_bot_class_chance_max = { "tf_bot_class_chance_max", "70", FCVAR_SERVER };
cvar_t tf_bot_class_weights = { "tf_bot_class_weights", "1 1 1 1", FCVAR_SERVER };
cvar_t tf_bot_random_primary = { "tf_bot_random_primary", "1", FCVAR_SERVER };
cvar_t tf_bot_unlimited_ammo = { "tf_bot_unlimited_ammo", "1", FCVAR_SERVER };
// ---- P15bb.6 / P15bc.1: shield carriers (tf_bot_shieldcarry.h): a number of bots per team (the table of the team size) carry the ballistic shield ----
// the group of a bot: its team in the team modes, 0 (one server-wide group) in classic and free-for-all
bool g_shieldCountDrawn[3] = {};
int g_shieldCount[3] = {};		// the drawn count per group, 0 = not drawn yet (respawn modes: once per map; round modes: redrawn every round)
int g_kitCarriers[3] = {};		// the carriers given in this round start so far, per group (the k of the log)
bool g_roundCarrier[33] = {};		// round modes: the bots the round start picked
int g_shieldSkipKey = -1;		// the round (or 1000000 for the map) the skip line was printed for
#ifdef TF_DEV_TESTS
cvar_t tf_dev_ghost_probe_cvar = { "tf_dev_ghost_probe", "1", 0 };	// P15cl.3: 0 = a Special Force bot fires no probing shot (the live tests that count checking shots)
cvar_t tf_dev_ghost_hitcut_cvar = { "tf_dev_ghost_hitcut", "1", 0 };	// P15cl.2: 0 = the Special Force aim cut against a ghost is off (the A/B live measurement)
cvar_t tf_dev_bot_shieldcount_cvar = { "tf_dev_bot_shieldcount", "-1", 0 };	// -1 the random rule, 0 none, 1 to 4 fixed (the regression runs)
#endif
int TeamOf( const CBasePlayer *pl );
int ShieldGroupOf( const CBasePlayer *pl )
{
	ITfGameMode *mode = tf_mode::Active();
	return mode && mode->HasTeams() ? TeamOf( pl ) : 0;
}
bool ShieldRoundMode( void )
{
	ITfGameMode *mode = tf_mode::Active();
	return mode && tf_game_mode::PlaysTeamRounds( mode->Kind());
}
// D1: are shield bots allowed here; why = the skip reason when not
bool ShieldsOn( const char **why )
{
	ITfGameMode *mode = tf_mode::Active();
	const bool vipRound = mode && mode->Kind() == tf_game_mode::Mode::VipAssassination;
	const tf_bot::ShieldMapRule rule = tf_loadout_server::CurrentMapRule() == tf_map_loadout::MapRule::MeleeOnly ? tf_bot::ShieldMapRule::MeleeOnly : tf_bot::ShieldMapRule::Normal;
	const bool ghostMatch = tf_ghost_server::MatchOn();	// P15cg.4 (D4.5): no Special Force bot carries a shield in a Ghost match
	const bool zombieMatch = tf_zombie_server::MatchOn();	// P15ci.1 (Z25): nor in a Zombie match
	if( why )
		*why = zombieMatch ? "zombie" : ghostMatch ? "ghost" : rule == tf_bot::ShieldMapRule::MeleeOnly ? "melee-only" : "vip-round";
	return mode && tf_bot::ShieldBotsAllowed( rule, vipRound, ghostMatch, zombieMatch );
}
void NoteShieldSkip( const char *why, int key )
{
	if( g_shieldSkipKey == key )
		return;
	g_shieldSkipKey = key;
	ALERT( at_console, "TFBOT shield-skip why=%s\n", why );
}
const char *ShieldGroupName( int group )
{
	return group == 1 ? "rebel" : ( group == 2 ? "sf" : "all" );
}
CBasePlayer *PlayerOf( int i );
extern CTfBot *g_bots[33];
int LivingBotCarriers( int group, const CBasePlayer *except );
int g_shieldRow[3] = { -1, -1, -1 };	// the table row the group's count was drawn for (-1 = none); respawn modes redraw when the people move into another row
float g_shieldCheckAt = 0.0f;
#ifdef TF_DEV_TESTS
int g_shieldKept[3] = {};		// the living bot carriers a lowering redraw found (the test stages)
#endif
// D3: every connected human and bot of the group (a team in the team modes, every player in classic / free-for-all); dead ones count, a human with a shield counts
int ShieldPeopleOf( int group )
{
	ITfGameMode *mode = tf_mode::Active();
	const bool teams = mode && mode->HasTeams();
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = PlayerOf( i );
		if( !p || !p->IsPlayer() || FBitSet( p->pev->flags, FL_PROXY ) || ( g_bots[i] && g_bots[i]->Kicking()))
			continue;
		if( teams )
		{
			const int t = TeamOf( p );
			if( t != group || t < 1 || t > 2 )
				continue;
		}
		n++;
	}
	return n;
}
int DrawShieldCount( int group, const char *scope, int round )
{
	const int people = ShieldPeopleOf( group );
	const int row = tf_bot::ShieldCapRow( people );
	int count = tf_bot::ShieldCountDraw( people, RANDOM_FLOAT( 0.0f, 0.9999f ));
#ifdef TF_DEV_TESTS
	const int forced = (int)tf_dev_bot_shieldcount_cvar.value;
	if( forced >= 0 && forced <= tf_bot::kShieldMaxCount )
		count = forced;
	g_shieldKept[group] = !strcmp( scope, "redraw" ) ? LivingBotCarriers( group, nullptr ) : 0;
#endif
	g_shieldCount[group] = count;
	g_shieldRow[group] = row;
	ALERT( at_console, "TFBOT shield-count team=%s people=%d row=%s cap=%d count=%d scope=%s round=%d\n", ShieldGroupName( group ), people, tf_bot::ShieldRowName( row ), tf_bot::ShieldCapOfRow( row ), count, scope, round );
	return count;
}
int ShieldCountFor( int group )	// the count of a group in a respawn mode (drawn on first use, redrawn on a row change), or the round's count (a late joiner)
{
	tf_bot::MissionFacts mf = { false, tf_bot::Phase::NoMission, 0, 0.0f, 0, 0.0f };
	if( g_shieldCountDrawn[group] )
	{
		if( ShieldRoundMode() || !tf_bot::ShieldCountRedraw( g_shieldRow[group], ShieldPeopleOf( group )))
			return g_shieldCount[group];
		if( tf_mode::Active())
			tf_mode::Active()->GetMissionFacts( mf );
		return DrawShieldCount( group, "redraw", mf.round );
	}
	if( tf_mode::Active())
		tf_mode::Active()->GetMissionFacts( mf );
	g_shieldCountDrawn[group] = true;
	return DrawShieldCount( group, ShieldRoundMode() ? "round" : "map", mf.round );
}
bool g_ghostCarrier[33] = {};		// P15cj.1 (D5): the Rebel bots the Ghost round start picked to carry the shield (round modes; the Special Force table g_roundCarrier stays empty in a Ghost match)
bool HoldsC4( CBasePlayer *p )
{
	for( int t = 0; t < MAX_ITEM_TYPES; t++ )
		for( CBasePlayerItem *it = p->m_rgpPlayerItems[t]; it; it = it->m_pNext )
			if( it->TF_IsBomb())
				return true;
	return false;
}
CBasePlayer *PlayerOf( int i ) { return (CBasePlayer *)UTIL_PlayerByIndex( i ); }
CTfBot *g_bots[33];
int LivingBotCarriers( int group, const CBasePlayer *except )
{
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = PlayerOf( i );
		if( g_bots[i] && p && p != except && p->IsAlive() && !g_bots[i]->Kicking() && ShieldGroupOf( p ) == group && g_bots[i]->ShieldCarrier())
			n++;
	}
	return n;
}

// P15ba.10: what a bot gets at a round start / spawn: the grenades (D1), then the rolled primary (tf_bot_random_primary 0 keeps the loadout's own)
// P15bb.6: or, for a shield carrier, the ballistic shield (D4): the round start's pick, or (respawn modes, a late joiner) the spawn rule
// P15bv.2 (human 2026-12-16): hard and expert bots always have armour, easy and normal ones with a 70 % chance per spawn / round start; the kind (Kevlar or Kevlar + Helmet) is rolled each time.
// The VIP's fixed kit (armour 200) is left alone. Bots are multiplayer only, so this has no single-player twin by design.
void GiveBotArmour( CTfBot *b, CBasePlayer *pl, const char *why )
{
	if( !pl || !pl->IsAlive() || ( g_pGameRules && g_pGameRules->Mode() && g_pGameRules->Mode()->IsVip( pl )))
		return;
	if( tf_ghost_server::IsGhostTeam( pl ))		// P15cf.6 (D6.4): a Rebel bot of a Ghost match has no armour
	{
		tf_loadout_server::ApplyArmour( pl, tf_loadout_choice::ArmorKind::None );
		ALERT( at_console, "TFBOT armor slot=%d difficulty=%s kind=none armour=0 why=%s ghost=1\n", pl->entindex(), tf_bot::Name( b->Difficulty()), why ? why : "" );
		return;
	}
	const tf_loadout_choice::ArmorKind kind = tf_bot::RollBotArmor( b->Difficulty(), RANDOM_FLOAT( 0.0f, 0.9999f ), RANDOM_FLOAT( 0.0f, 0.9999f ));
	tf_loadout_server::ApplyArmour( pl, kind );
	ALERT( at_console, "TFBOT armor slot=%d difficulty=%s kind=%s armour=%d why=%s\n", pl->entindex(), tf_bot::Name( b->Difficulty()), tf_loadout_choice::ArmorKindName( kind ), (int)pl->pev->armorvalue, why ? why : "" );
}

void GiveBotKit( CTfBot *b, CBasePlayer *pl, const char *why )
{
	GiveBotArmour( b, pl, why );
	b->GiveRoundGrenades( pl, why );
	b->GiveRolledSecondary( pl, why );		// P15bn.1: the HK USP or, one in four, the TMP; before the shield / primary branch so a shield carrier is covered too
	bool shield = false;
	const char *skip = nullptr;
	if( tf_ghost_server::IsGhostTeam( pl ))		// P15cf.6 (D6.4): a Rebel bot of a Ghost match carries no gun; P15cj.1 (D5, D6): 70 % of them (the round start's draw) carry the shield on the back
	{
		b->GiveRolledPrimary( pl, why );	// logs "skipped why=ghost"
		bool ghostShield = false;
		if( tf_ghost_server::ShieldAllowed())
		{
			const int idx = pl->entindex();
			if( !strcmp( why ? why : "", "round" ))
				ghostShield = idx >= 0 && idx < 33 && g_ghostCarrier[idx];
			else
				ghostShield = tf_bot::SpawnTakesShield( LivingBotCarriers( 1, pl ), tf_bot_manager::GhostShieldCountNow());
		}
		if( ghostShield )
			b->GiveGhostShieldKit( pl, why );
		else
			b->RemoveGhostShield( pl, why );
		b->LogGhostEquip( pl, why );
		return;
	}
	if( ShieldsOn( &skip ))
	{
		const int idx = pl->entindex();
		if( !strcmp( why ? why : "", "round" ))
			shield = idx >= 0 && idx < 33 && g_roundCarrier[idx];
		else
		{
			const int group = ShieldGroupOf( pl );
			shield = tf_bot::SpawnTakesShield( LivingBotCarriers( group, pl ), ShieldCountFor( group ));
		}
	}
	else if( skip && !ShieldRoundMode())
		NoteShieldSkip( skip, 1000000 );
	if( shield )
	{
		b->GiveShieldKit( pl, why );
		const int group = ShieldGroupOf( pl );
		ALERT( at_console, "TFBOT shield-carrier slot=%d team=%s why=%s carriers=%d/%d\n", pl->entindex(), ShieldGroupName( group ), why ? why : "", ( !strcmp( why ? why : "", "round" ) ? ++g_kitCarriers[group] : LivingBotCarriers( group, pl ) + 1 ), g_shieldCount[group] );
		return;
	}
	if( tf_bot_random_primary.value != 0.0f )
		b->GiveRolledPrimary( pl, why );
}
bool g_inRoundStart = false;
// P15ba.10 (D7): the team spot table: where a teammate's grenade is on its way (one table per team, the oldest entry replaced when full), cleared at every round start
tf_bot::TeamSpot g_spots[3][tf_bot::kTeamSpotMax];
int g_spotCount[3] = {};
int TeamOf( const CBasePlayer *pl ) { const int t = pl ? (int)pl->m_tfTeam : 0; return t >= 0 && t < 3 ? t : 0; }

char g_names[tf_bot::kMaxNames][tf_bot::kNameLen];
int g_nameCount = 0;
float g_quotaAt = 0.0f;		// the next quota check
float g_levelAt = 0.0f;		// when the level started
tf_bot::PendingHumans g_pending = {};		// P15ca.21: humans who hold an engine slot but have not spawned yet
bool g_gone[33] = {};		// P15ca.21: the client of this slot disconnected (its edict stays and ClientDisconnect clears its flags, so it would look like a human): not counted until the slot is connected again
int g_expectedBack = 0;		// P15ca.21: the humans (spawned + connecting) the last level ended with

int MaxClients( void ) { return gpGlobals->maxClients; }

bool IsHuman( CBaseEntity *e ) { return e && e->IsPlayer() && !FBitSet( e->pev->flags, FL_FAKECLIENT ); }


struct Counts { int humans, bots, rebel, sf, humansRebel, humansSf, pendingHumans; };

Counts Count( void )
{
	Counts c = { 0, 0, 0, 0, 0, 0, 0 };
	for( int i = 1; i <= MaxClients(); i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || g_gone[i] )
			continue;
		CTfBot *b = g_bots[i];
		if( b )
		{
			if( b->Kicking())
				continue;
			c.bots++;
			if( p->m_tfTeam == tf_teams::Team::Rebel ) c.rebel++;
			else if( p->m_tfTeam == tf_teams::Team::SpecialForce ) c.sf++;
		}
		else if( !FBitSet( p->pev->flags, FL_FAKECLIENT ))
		{
			c.humans++;
			if( p->m_tfTeam == tf_teams::Team::Rebel ) c.humansRebel++;
			else if( p->m_tfTeam == tf_teams::Team::SpecialForce ) c.humansSf++;
		}
	}
	c.pendingHumans = g_pending.Count( gpGlobals->time );
	return c;
}

// P15ca.21: the humans the quota counts (spawned + connecting, and the humans of the last level during the return window)
int QuotaHumans( const Counts &c )
{
	return tf_bot::HumansForQuota( c.humans, c.pendingHumans, g_expectedBack, gpGlobals->time - g_levelAt );
}

tf_bot::QuotaInput Input( void )
{
	const Counts c = Count();
	tf_bot::QuotaInput in = {};
	in.quota = (int)tf_bot_quota.value;
	in.mode = _stricmp( tf_bot_quota_mode.string, "fill" ) == 0 ? tf_bot::QuotaMode::Fill : tf_bot::QuotaMode::Normal;
	in.humans = QuotaHumans( c );
	in.bots = c.bots;
	in.maxPlayers = MaxClients();
	in.keepSlot = (int)tf_bot_keep_slot.value;
	in.botsRebel = c.rebel;
	in.botsSf = c.sf;
	in.playersRebel = c.humansRebel + c.rebel;	// P15ca.16: humans counted
	in.playersSf = c.humansSf + c.sf;
	in.teams = g_pGameRules && g_pGameRules->Mode() && g_pGameRules->Mode()->HasTeams();
	in.multiplayerRules = g_pGameRules && g_pGameRules->IsMultiplayer();
	in.noAutoKick = tf_bot_auto_kick.value == 0.0f;
	return in;
}

// after a command added or removed a bot the quota follows, so the quota loop does not undo it
void SyncQuota( void )
{
	const Counts c = Count();
	const bool fill = _stricmp( tf_bot_quota_mode.string, "fill" ) == 0;
	CVAR_SET_FLOAT( "tf_bot_quota", (float)( fill ? QuotaHumans( c ) + c.bots : c.bots ));
}

void LoadNames( void )
{
	g_nameCount = 0;
	int len = 0;
	byte *f = LOAD_FILE( "data/bots/names.txt", &len );
	if( !f )
	{
		ALERT( at_console, "TFBOT names file missing (data/bots/names.txt): Bot 1, Bot 2 ...\n" );
		return;
	}
	std::string text( (const char *)f, (size_t)len );
	FREE_FILE( f );
	g_nameCount = tf_bot::ParseNames( text.c_str(), g_names );
}

void Remove( int idx )
{
	delete g_bots[idx];
	g_bots[idx] = nullptr;
}

CTfBot *Resolve( const char *s )	// "<index>" or a name
{
	if( !s || !s[0] )
		return nullptr;
	const int n = atoi( s );
	if( n >= 1 && n <= MaxClients() && g_bots[n] )
		return g_bots[n];
#ifdef TF_DEV_TESTS
	if( !_stricmp( s, "carrier" ) && tf_bot_team::CarrierIndex() >= 1 && tf_bot_team::CarrierIndex() <= MaxClients() )	// the C4 carrier (a test shortcut: evidence cameras)
		return g_bots[tf_bot_team::CarrierIndex()];
	if( !_stricmp( s, "shield" ) || !_stricmp( s, "shield2" ) || !_stricmp( s, "shield3" ) || !_stricmp( s, "shield4" ))	// P15bb.6: the 1st .. 4th living shield carrier (evidence cameras)
	{
		int want = s[6] ? s[6] - '0' : 1;
		for( int i = 1; i <= MaxClients(); i++ )
			if( g_bots[i] && g_bots[i]->ShieldCarrier() && --want == 0 )
				return g_bots[i];
	}
	if( !_stricmp( s, "defuser" ))
		for( int i = 1; i <= MaxClients(); i++ )
			if( g_bots[i] && tf_bot_team::IsDefuser( i ))
				return g_bots[i];
	if( !_stricmp( s, "fetcher" ) && tf_bot_team::Fetcher() >= 1 && tf_bot_team::Fetcher() <= MaxClients())		// P15cf.1: the Rebel fetching a dropped C4 (evidence cameras)
		return g_bots[tf_bot_team::Fetcher()];
	if( !_stricmp( s, "dropguard" ))		// P15cf.1: the first Special Force drop guard
		for( int i = 1; i <= MaxClients(); i++ )
			if( g_bots[i] && tf_bot_team::IsDropGuard( i ))
				return g_bots[i];
#endif
	for( int i = 1; i <= MaxClients(); i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( g_bots[i] && p && !_stricmp( STRING( p->pev->netname ), s ))
			return g_bots[i];
	}
	return nullptr;
}

void KickOne( int idx, const char *why )
{
	CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( idx );
	if( !g_bots[idx] || !p )
		return;
	g_bots[idx]->SetKicking();
	ALERT( at_console, "TFBOT kick slot=%d name=%s why=%s team=%s\n", idx, STRING( p->pev->netname ), why, p->m_tfTeam == tf_teams::Team::Rebel ? "rebel" : ( p->m_tfTeam == tf_teams::Team::SpecialForce ? "sf" : "none" ));
	SERVER_COMMAND( UTIL_VarArgs( "kick #%d\n", GETPLAYERUSERID( p->edict())));
}

void PrintUsageAdd( void )
{
	ALERT( at_console, "usage: tf_bot_add [team] [difficulty] [class] [name]   (fixed positions; '-' or 'auto' = the default for that position)\n" );
	ALERT( at_console, "  team: t|ct|rebel|sf|auto   difficulty: easy|normal|hard|expert|0-3   class: shotgunner|rifleman|sniper|smg|submachinegunner   name: any text (never read as a class)\n" );
}

bool IsDefaultToken( const char *a ) { return !strcmp( a, "-" ) || !_stricmp( a, "auto" ); }

void Cmd_Add_f( void )
{
	tf_bot::TeamArg team = tf_bot::TeamArg::Auto;
	tf_bot::Difficulty diff = tf_bot::ClampDifficulty( tf_bot_difficulty.value );
	int cls = -1;
	const char *name = nullptr;
	if( !tf_bot::ParseTeamArg( tf_bot_join_team.string, team ))
		team = tf_bot::TeamArg::Auto;
	if( CMD_ARGC() > 5 )
	{
		PrintUsageAdd();
		return;
	}
	for( int i = 1; i < CMD_ARGC(); i++ )
	{
		const char *a = CMD_ARGV( i );
		tf_bot::TeamArg t;
		tf_bot::Difficulty d;
		tf_bot::BotClass c;
		if( i == 4 )
			name = a;		// the name: any text, position 4 only
		else if( IsDefaultToken( a ))
			continue;
		else if( i == 1 && tf_bot::ParseTeamArg( a, t ))
			team = t;
		else if( i == 2 && tf_bot::ParseDifficulty( a, d ))
			diff = d;
		else if( i == 3 && tf_bot::ParseBotClass( a, c ))
			cls = (int)c;
		else
		{
			PrintUsageAdd();
			return;
		}
	}
	if( tf_bot_manager::Add( team, diff, name, "command", cls ))
		SyncQuota();
}

void Cmd_Kick_f( void )
{
	if( CMD_ARGC() != 2 )
	{
		ALERT( at_console, "usage: tf_bot_kick <name|#userid|all|t|ct|rebel|sf>\n" );
		return;
	}
	const int n = tf_bot_manager::Kick( CMD_ARGV( 1 ), "command" );
	ALERT( at_console, "tf_bot_kick: %d bot(s) removed\n", n );
	if( n > 0 )
		SyncQuota();
}

void Cmd_Kill_f( void )
{
	tf_bot::TeamArg team = tf_bot::TeamArg::Auto;
	if( CMD_ARGC() > 2 || ( CMD_ARGC() == 2 && !tf_bot::ParseTeamArg( CMD_ARGV( 1 ), team ) && _stricmp( CMD_ARGV( 1 ), "all" )))
	{
		ALERT( at_console, "usage: tf_bot_kill [all|t|ct]\n" );
		return;
	}
	int n = 0;
	for( int i = 1; i <= MaxClients(); i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !g_bots[i] || !p || !p->IsAlive())
			continue;
		if( team == tf_bot::TeamArg::Rebel && p->m_tfTeam != tf_teams::Team::Rebel ) continue;
		if( team == tf_bot::TeamArg::SpecialForce && p->m_tfTeam != tf_teams::Team::SpecialForce ) continue;
		const float frags = p->pev->frags;
		const int deaths = p->m_iDeaths;
		p->pev->health = 0;
		p->Killed( p->pev, GIB_NEVER );
		p->pev->frags = frags;
		p->m_iDeaths = deaths;
		n++;
	}
	ALERT( at_console, "tf_bot_kill: %d bot(s) killed\n", n );
}

void Cmd_List_f( void )
{
	int n = 0;
	for( int i = 1; i <= MaxClients(); i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		CTfBot *b = g_bots[i];
		if( !b || !p )
			continue;
		ALERT( at_console, "slot=%d name=%s team=%s difficulty=%s personality=%s class=%s p=%.0f task=%s health=%d\n", i, STRING( p->pev->netname ), p->m_szTeamName[0] ? p->m_szTeamName : "none",
			tf_bot::Name( b->Difficulty()), tf_bot::Name( b->Personality()), tf_bot::ClassName( b->Class()), b->Preference(), b->TaskName(), (int)p->pev->health );
		n++;
	}
	ALERT( at_console, "tf_bot_list: %d bot(s)\n", n );
}

#ifdef TF_DEV_TESTS
void Cmd_DevPause_f( void )
{
	const bool p = atoi( CMD_ARGV( 1 )) != 0;
	// P15cq.11: tf_dev_bot_pause <0|1> [sf|rebel]: only the bots of that team (the evidence runs of the Rebel defence pause the Special Force bots)
	const char *only = CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "";
	for( int i = 1; i <= MaxClients(); i++ )
		if( g_bots[i] )
		{
			CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( *only && ( !pl || pl->m_tfTeam != ( !strcmp( only, "sf" ) ? tf_teams::Team::SpecialForce : tf_teams::Team::Rebel )))
				continue;
			g_bots[i]->SetPaused( p );
		}
	ALERT( at_console, "tf_dev_bot_pause: %d %s\n", p ? 1 : 0, *only ? only : "all" );
}

void Cmd_DevInfo_f( void )
{
	CTfBot *b = Resolve( CMD_ARGV( 1 ));
	CBasePlayer *p = b ? (CBasePlayer *)CBaseEntity::Instance( b->Edict()) : nullptr;
	if( !b || !p )
	{
		ALERT( at_console, "tf_dev_bot_info <bot index|name>: no such bot\n" );
		return;
	}
	{
		CBasePlayerWeapon *w = p->m_pActiveItem ? (CBasePlayerWeapon *)p->m_pActiveItem->GetWeaponPtr() : nullptr;
		const int ai = w ? w->PrimaryAmmoIndex() : -1;
		ALERT( at_console, "TFBOT info slot=%d class=%s p=%.0f weapon=%s clip=%d reserve=%d ammoaction=%d\n", b->Index(), tf_bot::ClassName( b->Class()), b->Preference(), w ? STRING( w->pev->classname ) : "none",
			( w && w->m_pWeaponContext ) ? w->m_pWeaponContext->m_iClip : -1, ai >= 0 ? p->m_rgAmmo[ai] : -1, b->AmmoActionNow());
	}
	ALERT( at_console, "TFBOT info slot=%d name=%s task=%s goal=%d alive=%d origin=(%.0f %.0f %.0f) paused=%d view-yaw=%.0f v_angle=(%.0f %.0f) fixangle=%d\n", b->Index(), STRING( p->pev->netname ), b->TaskName(), b->GoalNode(),
		p->IsAlive() ? 1 : 0, p->pev->origin.x, p->pev->origin.y, p->pev->origin.z, b->Paused() ? 1 : 0, b->ViewYaw(), p->pev->v_angle.x, p->pev->v_angle.y, (int)p->pev->fixangle );
}

// tf_dev_bot_ammo <bot> <clip> [reserve] [weapon classname]: set the magazine (and the reserve) of the weapon in hand, or of the named carried weapon (the low-magazine runs)
void Cmd_DevAmmo_f( void )
{
	CTfBot *b = Resolve( CMD_ARGV( 1 ));
	CBasePlayer *p = b ? (CBasePlayer *)CBaseEntity::Instance( b->Edict()) : nullptr;
	CBasePlayerItem *it = p ? p->m_pActiveItem : nullptr;
	if( p && CMD_ARGC() > 4 )
	{
		it = nullptr;
		for( int s = 0; s < MAX_ITEM_TYPES && !it; s++ )
			for( CBasePlayerItem *c = p->m_rgpPlayerItems[s]; c; c = c->m_pNext )
				if( !_stricmp( STRING( c->pev->classname ), CMD_ARGV( 4 )))
					it = c;
	}
	CBasePlayerWeapon *w = it ? (CBasePlayerWeapon *)it->GetWeaponPtr() : nullptr;
	if( !w || !w->m_pWeaponContext || CMD_ARGC() < 3 )
	{
		ALERT( at_console, "usage: tf_dev_bot_ammo <bot index|name> <clip> [reserve|-] [weapon classname]  (the weapon in hand unless named)\n" );
		return;
	}
	w->m_pWeaponContext->m_iClip = atoi( CMD_ARGV( 2 ));
	const int ai = w->PrimaryAmmoIndex();
	if( CMD_ARGC() > 3 && strcmp( CMD_ARGV( 3 ), "-" ) && ai >= 0 )
		p->m_rgAmmo[ai] = atoi( CMD_ARGV( 3 ));
	ALERT( at_console, "TFBOT ammo set slot=%d weapon=%s clip=%d reserve=%d\n", b->Index(), STRING( w->pev->classname ), w->m_pWeaponContext->m_iClip, ai >= 0 ? p->m_rgAmmo[ai] : -1 );
}

void Cmd_DevPlace_f( void )
{
	CTfBot *b = Resolve( CMD_ARGV( 1 ));
	CBaseEntity *p = b ? CBaseEntity::Instance( b->Edict()) : nullptr;
	if( !p || CMD_ARGC() < 5 )
	{
		ALERT( at_console, "usage: tf_dev_bot_place <bot index|name> <x> <y> <z> [yaw]  (the origin, like tf_dev_setpos)\n" );
		return;
	}
	p->SetAbsOrigin( Vector( atof( CMD_ARGV( 2 )), atof( CMD_ARGV( 3 )), atof( CMD_ARGV( 4 ))));
	p->SetAbsVelocity( g_vecZero );
	if( CMD_ARGC() > 5 )
	{
		p->pev->angles.y = p->pev->v_angle.y = (float)atof( CMD_ARGV( 5 ));
		b->SetView((float)atof( CMD_ARGV( 5 )));
	}
}

// P15ct.9: tf_dev_bot_shuttle <bot index|name> <0|1|2>: 1 = the bot runs forward and back along its view yaw, 2 = crouch-walks, 0 = off
void Cmd_DevShuttle_f( void )
{
	CTfBot *b = Resolve( CMD_ARGV( 1 ));
	if( !b )
	{
		ALERT( at_console, "usage: tf_dev_bot_shuttle <bot index|name> <0|1|2>\n" );
		return;
	}
	b->SetShuttle( atoi( CMD_ARGV( 2 )));
}

void Cmd_DevDuck_f( void )
{
	CTfBot *b = Resolve( CMD_ARGV( 1 ));
	if( !b )
	{
		ALERT( at_console, "usage: tf_dev_bot_duck <bot index|name> 0|1\n" );
		return;
	}
	b->SetDuck( atoi( CMD_ARGV( 2 )) != 0 );
}

// tf_dev_bot_spots: places on the waypoint graph for the death-on-the-floor runs: drops, and chains of 4 stair-like steps
void Cmd_DevSpots_f( void )
{
	if( !tf_bot_nav::Available())
	{
		ALERT( at_console, "tf_dev_bot_spots: no waypoint graph\n" );
		return;
	}
	const tf_nav::Graph &g = tf_nav_world::Graph();
	int drops = 0, stairs = 0, jumps = 0, crouches = 0;
	for( int i = 0; i < g.Count() && ( drops < 4 || stairs < 4 || jumps < 4 || crouches < 2 ); i++ )
	{
		const tf_nav::Node &a = g.At( i );
		for( int s = 0; s < a.linkCount; s++ )
		{
			const tf_nav::Link &l = a.links[s];
			if( !g.Valid( l.to ))
				continue;
			const tf_nav::Node &b = g.At( l.to );
			const float dz = b.floor.z - a.floor.z;
			if(( l.derived & tf_nav::kLinkDerivedDrop ) && dz < -80.0f && drops < 4 )
			{
				ALERT( at_console, "SPOT drop from=%d (%.0f %.0f %.0f) to=%d (%.0f %.0f %.0f) dz=%.0f\n", i, a.floor.x, a.floor.y, a.floor.z, l.to, b.floor.x, b.floor.y, b.floor.z, dz );
				drops++;
			}
			if(( l.flags & tf_nav::kLinkJump ) && jumps < 4 )
			{
				ALERT( at_console, "SPOT jump from=%d (%.0f %.0f %.0f) to=%d (%.0f %.0f %.0f) dz=%.0f\n", i, a.floor.x, a.floor.y, a.floor.z, l.to, b.floor.x, b.floor.y, b.floor.z, dz );
				jumps++;
			}
			if(( b.flags & tf_nav::kNodeCrouch ) && crouches < 2 && !( a.flags & tf_nav::kNodeCrouch ))
			{
				ALERT( at_console, "SPOT crouch from=%d (%.0f %.0f %.0f) to=%d (%.0f %.0f %.0f)\n", i, a.floor.x, a.floor.y, a.floor.z, l.to, b.floor.x, b.floor.y, b.floor.z );
				crouches++;
			}
			if( dz > 6.0f && dz <= 18.0f && tf_nav::Dist2( a.floor, b.floor ) < 64.0f && stairs < 4 )
			{
				for( int s2 = 0; s2 < b.linkCount; s2++ )
				{
					const tf_nav::Link &l2 = b.links[s2];
					if( !g.Valid( l2.to ))
						continue;
					const tf_nav::Node &c = g.At( l2.to );
					const float dz2 = c.floor.z - b.floor.z;
					if( dz2 > 6.0f && dz2 <= 18.0f && tf_nav::Dist2( b.floor, c.floor ) < 64.0f )
					{
						ALERT( at_console, "SPOT stairs from=%d (%.0f %.0f %.0f) via=%d to=%d (%.0f %.0f %.0f)\n", i, a.floor.x, a.floor.y, a.floor.z, l.to, l2.to, c.floor.x, c.floor.y, c.floor.z );
						stairs++;
						break;
					}
				}
			}
		}
	}
}

// tf_dev_bot_knows <bot>: the memory of the bot, every entry with its source (the dump of the world view, design 5)
void Cmd_DevKnows_f( void )
{
	CTfBot *b = Resolve( CMD_ARGV( 1 ));
	if( !b )
	{
		ALERT( at_console, "usage: tf_dev_bot_knows <bot index|name>\n" );
		return;
	}
	static const char *const src[] = { "seen", "last-seen", "radar", "heard", "hit", "bomb", "team", "server" };
	tf_bot::Memory &m = b->Mem();
	if( b->Pc().item.valid )
		ALERT( at_console, "TFKNOWS slot=%d item ent=%d class=%d pos=(%.0f %.0f %.0f)\n", b->Index(), b->Pc().item.ent, b->Pc().item.weaponClass, b->Pc().item.pos.x, b->Pc().item.pos.y, b->Pc().item.pos.z );
	ALERT( at_console, "TFKNOWS slot=%d task=%s entries=%d traces=%d\n", b->Index(), b->TaskName(), m.Count(), tf_bot_perception::TracesUsedThisSecond());
	for( int i = 0; i < m.Count(); i++ )
	{
		const tf_bot::Entry &e = m.At( i );
		ALERT( at_console, "TFKNOWS slot=%d ent=%d source=%s pos=(%.0f %.0f %.0f) age=%.2f first=%.2f\n", b->Index(), e.ent, src[(int)e.src], e.pos.x, e.pos.y, e.pos.z, gpGlobals->time - e.time, e.firstSeen );
	}
}

// tf_test_bot_vision <target index>: for every bot: does it see the target now (cone + clear trace), and what does its memory hold about it
void Cmd_TestVision_f( void )
{
	const int t = atoi( CMD_ARGV( 1 ));
	CBaseEntity *target = CBaseEntity::Instance( INDEXENT( t ));
	if( !target )
	{
		ALERT( at_console, "usage: tf_test_bot_vision <target index>\n" );
		return;
	}
	static const char *const src[] = { "seen", "last-seen", "radar", "heard", "hit", "bomb", "team", "server" };
	for( int i = 1; i <= MaxClients(); i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !g_bots[i] || !p || !p->IsAlive())
			continue;
		const tf_bot::Entry *e = g_bots[i]->Mem().LastKnown( t );
		ALERT( at_console, "TFVISION bot=%d target=%d sees=%d memory=%s age=%.2f canaim=%d notarget=%d\n", i, t, tf_bot_perception::Sees( p, target ) ? 1 : 0, e ? src[(int)e->src] : "none", e ? gpGlobals->time - e->time : -1.0f,
			g_bots[i]->Mem().CanAimAt( t, gpGlobals->time, tf_bot::RowFor( g_bots[i]->Difficulty()).reaction ) ? 1 : 0, ( target->pev->flags & FL_NOTARGET ) ? 1 : 0 );
	}
}

// tf_dev_bot_pairs [min] [max]: node pairs for the vision runs: the first with a wall between them and the first with a clear line (floors + 36)
void Cmd_DevPairs_f( void )
{
	if( !tf_bot_nav::Available())
	{
		ALERT( at_console, "tf_dev_bot_pairs: no waypoint graph\n" );
		return;
	}
	const float lo = CMD_ARGC() > 1 ? (float)atof( CMD_ARGV( 1 )) : 400.0f, hi = CMD_ARGC() > 2 ? (float)atof( CMD_ARGV( 2 )) : 700.0f;
	const tf_nav::Graph &g = tf_nav_world::Graph();
	bool wall = false, clear = false;
	for( int i = 0; i < g.Count() && !( wall && clear ); i++ )
		for( int j = i + 1; j < g.Count() && !( wall && clear ); j++ )
		{
			const tf_nav::Node &a = g.At( i ), &b = g.At( j );
			const float d = tf_nav::Dist3( a.floor, b.floor );
			if( d < lo || d > hi || fabsf( a.floor.z - b.floor.z ) > 30.0f )
				continue;
			TraceResult tr;
			const Vector pa( a.floor.x, a.floor.y, a.floor.z + 36.0f ), pb( b.floor.x, b.floor.y, b.floor.z + 36.0f );
			UTIL_TraceLine( pa, pb, ignore_monsters, nullptr, &tr );
			const bool blocked = tr.flFraction < 1.0f;
			if(( blocked && wall ) || ( !blocked && clear ))
				continue;
			(blocked ? wall : clear) = true;
			const float yaw = atan2f( pb.y - pa.y, pb.x - pa.x ) * ( 180.0f / 3.14159265f );
			ALERT( at_console, "SPOT %s a=(%.0f %.0f %.0f) b=(%.0f %.0f %.0f) dist=%.0f yawAB=%.0f yawBA=%.0f\n", blocked ? "wall" : "clear", pa.x, pa.y, pa.z, pb.x, pb.y, pb.z, d, yaw, yaw > 0.0f ? yaw - 180.0f : yaw + 180.0f );
		}
}

void Cmd_DevStand_f( void )
{
	CTfBot *b = Resolve( CMD_ARGV( 1 ));
	if( !b )
	{
		ALERT( at_console, "usage: tf_dev_bot_stand <bot index|name> 0|1  (it sees, aims and fires but never walks)\n" );
		return;
	}
	b->SetStand( atoi( CMD_ARGV( 2 )) != 0 );
}

// tf_dev_bot_cam <bot> [dist] [eyeUp]: the host (noclip) beside a bot, side-on, outside solid geometry (the mission evidence screenshots)
void Cmd_DevCam_f( void )
{
	CTfBot *b = Resolve( CMD_ARGV( 1 ));
	edict_t *host = INDEXENT( 1 );
	CBaseEntity *p = b ? CBaseEntity::Instance( b->Edict()) : nullptr;
	if( !p || FNullEnt( host ))
	{
		ALERT( at_console, "usage: tf_dev_bot_cam <bot index|name> [dist] [eyeUp]\n" );
		return;
	}
	float dist = CMD_ARGC() > 2 ? (float)atof( CMD_ARGV( 2 )) : 130.0f;
	const float eyeUp = CMD_ARGC() > 3 ? (float)atof( CMD_ARGV( 3 )) : 20.0f;
	const float yaw = p->pev->angles.y * 3.14159265f / 180.0f;
	const Vector right( sinf( yaw ), -cosf( yaw ), 0.0f );
	Vector pos = p->pev->origin + right * dist + Vector( 0, 0, eyeUp - host->v.view_ofs.z );
	while( POINT_CONTENTS( pos ) == CONTENTS_SOLID && fabsf( dist ) > 50.0f )
	{
		dist += dist > 0.0f ? -20.0f : 20.0f;
		pos = p->pev->origin + right * dist + Vector( 0, 0, eyeUp - host->v.view_ofs.z );
	}
	UTIL_SetOrigin( CBaseEntity::Instance( host ), pos );
	host->v.velocity = g_vecZero;
	const Vector d = p->pev->origin + Vector( 0, 0, 20 ) - pos;		// look at the bot's chest
	const float hd = sqrtf( d.x * d.x + d.y * d.y );
	const float cy = atan2f( d.y, d.x ) * ( 180.0f / 3.14159265f ), cp = -atan2f( d.z, hd > 1.0f ? hd : 1.0f ) * ( 180.0f / 3.14159265f );
	host->v.v_angle = Vector( cp, cy, 0.0f );
	host->v.angles = Vector( -cp / 3.0f, cy, 0.0f );
	host->v.punchangle = g_vecZero;
	host->v.fixangle = 1;
}

// tf_dev_bot_view <bot>: the host at the bot's eye with the bot's view (what the bot sees)
void Cmd_DevView_f( void )
{
	CTfBot *b = Resolve( CMD_ARGV( 1 ));
	edict_t *host = INDEXENT( 1 );
	CBasePlayer *p = b ? (CBasePlayer *)CBaseEntity::Instance( b->Edict()) : nullptr;
	if( !p || FNullEnt( host ))
		return;
	UTIL_SetOrigin( CBaseEntity::Instance( host ), p->pev->origin );
	host->v.velocity = g_vecZero;
	host->v.angles = host->v.v_angle = p->pev->v_angle;
	host->v.fixangle = 1;
}

// tf_dev_bot_killcarrier: kills the Rebel who carries the C4 now (no frag or death change), as tf_dev_kill does (the C3 run)
void Cmd_DevKillCarrier_f( void )
{
	CBaseEntity *be = nullptr;
	tf_bomb_vis::Kind kind;
	CBasePlayer *carrier = nullptr;
	if( !tf_bomb_vis::Current( be, kind, carrier ) || kind != tf_bomb_vis::Kind::Carried || !carrier || !carrier->IsAlive())
	{
		ALERT( at_console, "tf_dev_bot_killcarrier: nobody carries the C4\n" );
		return;
	}
	const float frags = carrier->pev->frags;
	const int deaths = carrier->m_iDeaths;
	carrier->pev->health = 0;
	carrier->Killed( carrier->pev, GIB_NEVER );
	carrier->pev->frags = frags;
	carrier->m_iDeaths = deaths;
	ALERT( at_console, "TFBOT dev killed the carrier slot=%d\n", carrier->entindex());
}

void Cmd_DevOrder_f( void )
{
	CTfBot *b = Resolve( CMD_ARGV( 1 ));
	if( !b || CMD_ARGC() < 4 || _stricmp( CMD_ARGV( 2 ), "goto" ))
	{
		ALERT( at_console, "usage: tf_dev_bot_order <bot index|name> goto <node>\n" );
		return;
	}
	b->OrderGoto( atoi( CMD_ARGV( 3 )));
}
#endif
}

#ifdef TF_DEV_TESTS
cvar_t tf_bot_debug_cvar = { "tf_bot_debug", "0", 0 };
cvar_t tf_dev_flash_spare_cvar = { "tf_dev_flash_spare_host", "0", 0 };		// P15ba.9: 1 = the host (slot 1) is not flashed (the evidence camera)
cvar_t tf_dev_bot_throwwill_cvar = { "tf_dev_bot_throwwill", "-1", 0 };		// P15ba.10: -1 roll the throw once per opportunity, 0 never, 1 always
cvar_t tf_dev_bot_throwhold_cvar = { "tf_dev_bot_throwhold", "0", 0 };		// P15ba.10: seconds the pin stays out before the release (the abort test)
cvar_t tf_dev_bot_zombie_quiet_cvar = { "tf_dev_bot_zombie_quiet", "0", 0 };		// P15ci.5c: seconds of quiet before an aggressive human bot of a Zombie match hunts (0 = the real 45 s)
cvar_t tf_dev_bot_climb_careful_cvar = { "tf_dev_bot_climb_careful", "1", 0 };		// P15ci.5c: 0 = a human bot of a Zombie match does not use the careful climb (the before of the evidence)
cvar_t tf_dev_bot_blindfire_cvar = { "tf_dev_bot_blindfire", "-1", 0 };		// P15ba.9: -1 roll the blind fire once per flash, 0 never, 1 always
void TF_Bot_RegisterBlindTest( void );
void TF_Bot_RegisterGrenadeTest( void );
void TF_Bot_RegisterShieldTest( void );
void TF_Bot_RegisterReactTest( void );
void TF_Bot_RegisterAimTest( void );
void TF_Bot_RegisterSplitTest( void );
void TF_Bot_RegisterSpacingTest( void );
void TF_Bot_RegisterCoverTest( void );
void TF_Bot_RegisterBombDropTest( void );	// P15cf.1
void TF_Bot_RegisterHostageTest( void );	// P15cm.6
void TF_Bot_RegisterFlankTest( void );	// P15cm.7
void TF_BotFlankTestFrame( void );	// P15cm.7
void TF_Bot_RegisterTacticsTest( void );	// P15cf.4
void TF_Bot_RegisterReactionTest( void );	// P15ct.1
void TF_Bot_ReactionTestFrame( float now );
void TF_Bot_TacticsTestFrame( float now );
void TF_Bot_RegisterGhostSfTest( void );	// P15cf.9
void TF_GhostSf_TestFrame( void );	// P15cf.9
void TF_Bot_RegisterGhostRebelTest( void );	// P15cf.10
void TF_GhostRebel_TestFrame( void );	// P15cf.10
void TF_Bot_RegisterCrouchTest( void );	// P15cf.5
void TF_Bot_RegisterZombieTest( void );	// P15ci.5
void TF_Bot_RegisterZReachTest( void );	// P15cj
void TF_Bot_ZReachFrame( float now );
cvar_t tf_dev_bot_tactics_log_cvar = { "tf_dev_bot_tactics_log", "0", 0 };		// P15cf.4: 1 = one tactics line per second per fighting bot
int g_tfFriendlyVictim[33] = {};
int g_tfFriendlyPair[33][33] = {};		// [attacker][victim]		// P15bb.7: friendly-damage lines by victim (the shield cover evidence)
void TF_Bot_SpacingStatsFrame( void );
cvar_t tf_dev_bot_spacing_cvar = { "tf_dev_bot_spacing", "1", 0 };		// P15bb.5: 0 = the spacing rule is off (the baseline of the evidence)
void TF_Bot_RegisterShieldCarryTest( void );
void TF_Bot_RegisterNavMeshTest( void );	// P15cb.4
void TF_Bot_NavMeshTestFrame( float now );
void TF_Bot_RegisterRerouteTest( void );	// P15cg.1
void TF_Bot_RerouteTestFrame( float now );
void TF_Bot_ShieldCarryNoteRound( const int count[3], const bool *carrier );
#endif

void tf_bot_manager::RegisterCvars( void )
{
	CVAR_REGISTER( &tf_bot_quota );
	CVAR_REGISTER( &tf_bot_quota_mode );
	CVAR_REGISTER( &tf_bot_keep_slot );
	CVAR_REGISTER( &tf_bot_auto_kick );
	CVAR_REGISTER( &tf_bot_difficulty );
	CVAR_REGISTER( &tf_bot_join_team );
	CVAR_REGISTER( &tf_bot_class_chance_min );
	CVAR_REGISTER( &tf_bot_class_chance_max );
	CVAR_REGISTER( &tf_bot_class_weights );
	CVAR_REGISTER( &tf_bot_random_primary );
	CVAR_REGISTER( &tf_bot_unlimited_ammo );
	tf_bot_perception::RegisterCvars();
	tf_bot_map::RegisterCvars();
	tf_bot_chat_server::RegisterCvars();		// P15co.5: tf_bot_chat (the host setting)
	g_engfuncs.pfnAddServerCommand( "tf_bot_add", Cmd_Add_f );
	g_engfuncs.pfnAddServerCommand( "tf_bot_kick", Cmd_Kick_f );
	g_engfuncs.pfnAddServerCommand( "tf_bot_kill", Cmd_Kill_f );
	g_engfuncs.pfnAddServerCommand( "tf_bot_list", Cmd_List_f );
#ifdef TF_DEV_TESTS
	CVAR_REGISTER( &tf_bot_debug_cvar );
	CVAR_REGISTER( &tf_dev_bot_blindfire_cvar );
	CVAR_REGISTER( &tf_dev_bot_shieldcount_cvar );
	CVAR_REGISTER( &tf_dev_ghost_hitcut_cvar );
	CVAR_REGISTER( &tf_dev_ghost_probe_cvar );
	TF_Bot_RegisterShieldCarryTest();
	CVAR_REGISTER( &tf_dev_bot_throwwill_cvar );
	CVAR_REGISTER( &tf_dev_bot_throwhold_cvar );
	CVAR_REGISTER( &tf_dev_bot_zombie_quiet_cvar );
	CVAR_REGISTER( &tf_dev_bot_climb_careful_cvar );
	TF_Bot_RegisterGrenadeTest();
	TF_Bot_RegisterShieldTest();
	TF_Bot_RegisterReactTest();
	TF_Bot_RegisterAimTest();
	TF_Bot_RegisterSplitTest();
	CVAR_REGISTER( &tf_dev_bot_spacing_cvar );
	tf_bot_roam_server::RegisterCvars();
	TF_Bot_RegisterSpacingTest();
	TF_Bot_RegisterCoverTest();
	TF_Bot_RegisterBombDropTest();
	TF_Bot_RegisterHostageTest();
	TF_Bot_RegisterFlankTest();	// P15cm.7
	CVAR_REGISTER( &tf_dev_bot_tactics_log_cvar );
	TF_Bot_RegisterTacticsTest();
	TF_Bot_RegisterReactionTest();
	TF_Bot_RegisterGhostSfTest();
	TF_Bot_RegisterGhostRebelTest();	// P15cf.10
	TF_Bot_RegisterCrouchTest();
	TF_Bot_RegisterZombieTest();	// P15ci.5
	TF_Bot_RegisterZReachTest();	// P15cj
	TF_Bot_RegisterRoamTest();
	TF_Bot_RegisterNavMeshTest();	// P15cb.4
	TF_Bot_RegisterRerouteTest();	// P15cg.1
	CVAR_REGISTER( &tf_dev_flash_spare_cvar );
	TF_Bot_RegisterBlindTest();
	g_engfuncs.pfnAddServerCommand( "tf_dev_bot_pause", Cmd_DevPause_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_bot_ammo", Cmd_DevAmmo_f );
	TF_Bot_RegisterAmmoCvars();
	TF_Bot_RegisterSecondaryTest();
	g_engfuncs.pfnAddServerCommand( "tf_dev_bot_info", Cmd_DevInfo_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_bot_order", Cmd_DevOrder_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_bot_knows", Cmd_DevKnows_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_bot_cam", Cmd_DevCam_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_bot_killcarrier", Cmd_DevKillCarrier_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_bot_view", Cmd_DevView_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_bot_pairs", Cmd_DevPairs_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_bot_stand", Cmd_DevStand_f );
	g_engfuncs.pfnAddServerCommand( "tf_test_bot_vision", Cmd_TestVision_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_bot_place", Cmd_DevPlace_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_bot_duck", Cmd_DevDuck_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_bot_shuttle", Cmd_DevShuttle_f );	// P15ct.9
	g_engfuncs.pfnAddServerCommand( "tf_dev_bot_spots", Cmd_DevSpots_f );
#endif
}

static int g_navGeneration = -1;		// P15cb.4: the navigation generation the bots last saw
static bool g_wasBuilding = false;

void tf_bot_manager::LevelStart( void )
{
	for( int i = 0; i < 33; i++ )
		Remove( i );		// the engine dropped every fake client with the map change
	LoadNames();
	g_wasBuilding = tf_nav_world::Building();
	g_navGeneration = tf_nav_world::Generation();		// P15cb.4: the graph of the level start (waypoints, cache or the first part of a build) is the one seen here
	tf_bot_nav::LevelInit();
	tf_bot_map::LevelInit();		// phase C: the bomb sites of the map
	tf_bot_team::Reset();
	tf_bot_flank_server::Reset();		// P15cm.7
	tf_bot_zombie_server::LevelStart();		// P15ci.5
	tf_bot_chat_server::LevelStart();		// P15co.5: the lines file, every bot forgotten
	tf_bot_cover::Reset();		// P15bb.7
	memset( g_shieldCount, 0, sizeof( g_shieldCount ));
	memset( g_shieldCountDrawn, 0, sizeof( g_shieldCountDrawn ));
	for( int g = 0; g < 3; g++ )
		g_shieldRow[g] = -1;
	g_shieldCheckAt = 0.0f;
	memset( g_roundCarrier, 0, sizeof( g_roundCarrier ));
	g_shieldSkipKey = -1;
	memset( g_gone, 0, sizeof( g_gone ));
	g_levelAt = gpGlobals->time;
	g_quotaAt = gpGlobals->time + 2.0f;		// the host is in by then
	if( g_expectedBack > 0 )
		ALERT( at_console, "TFBOT quota expect-back humans=%d window=%d\n", g_expectedBack, (int)tf_bot::kReturnWindow );
}

void tf_bot_manager::LevelEnd( void )
{
	for( int i = 0; i < 33; i++ )
		Remove( i );
	// P15ca.21: the humans of this level are expected back; the pending list is cleared here (not at the next start) so the ClientConnect the engine makes for each returning client survives
	const Counts c = ::Count();
	g_expectedBack = c.humans + c.pendingHumans;
	g_pending.Clear();
}

void tf_bot_manager::OnClientConnect( edict_t *e )
{
	if( !e || FBitSet( e->v.flags, FL_FAKECLIENT ))
		return;
	const int idx = ENTINDEX( e );
	if( idx < 1 || idx > 32 )
		return;
	g_pending.Connect( idx, gpGlobals->time );
	ALERT( at_console, "TFBOT pending connect slot=%d\n", idx );
}

void tf_bot_manager::OnPutInServer( edict_t *e )
{
	const int idx = e ? ENTINDEX( e ) : 0;
	if( idx >= 1 && idx < 33 )
		g_gone[idx] = false;	// the slot holds a spawned client again (a connecting human in a reused slot is counted as pending, not as the old occupant)
	if( idx < 1 || idx > 32 || g_pending.since[idx] <= 0.0f )
		return;
	g_pending.Done( idx );
	ALERT( at_console, "TFBOT pending done slot=%d why=spawn\n", idx );
}

bool tf_bot_manager::Kicking( edict_t *e )
{
	const int idx = e ? ENTINDEX( e ) : 0;
	return idx >= 1 && idx < 33 && g_bots[idx] && g_bots[idx]->Kicking();
}

void tf_bot_manager::OnDisconnect( edict_t *e )
{
	const int idx = e ? ENTINDEX( e ) : 0;
	if( idx >= 1 && idx < 33 )
		g_gone[idx] = true;
	if( idx >= 1 && idx < 33 && g_pending.since[idx] > 0.0f )
	{
		g_pending.Done( idx );
		ALERT( at_console, "TFBOT pending done slot=%d why=drop\n", idx );
	}
	if( idx >= 1 && idx < 33 && g_bots[idx] )
	{
		ALERT( at_console, "TFBOT disconnect slot=%d\n", idx );
		tf_bot_chat_server::OnBotGone( idx );		// P15co.5
		Remove( idx );
	}
}

bool tf_bot_manager::IsBot( const CBasePlayer *pl )
{
	const int idx = pl ? const_cast<CBasePlayer *>( pl )->entindex() : 0;
	return idx >= 1 && idx < 33 && g_bots[idx] != nullptr;
}

void tf_bot_manager::OnDamageDealt( CBasePlayer *attacker, CBasePlayer *victim, float damage )
{
	if( !( damage > 0.0f ) || !attacker || !victim || attacker == victim || !tf_ghost_server::MatchOn())
		return;
	CTfBot *b = Find( attacker->entindex());
	if( !b || attacker->m_tfTeam != tf_teams::Team::SpecialForce || !tf_ghost_server::IsGhost( victim ))
		return;
	b->OnGhostDamaged( victim->entindex(), victim->pev->origin, gpGlobals->time );
}

void tf_bot_manager::OnDamaged( CBasePlayer *victim, entvars_t *inflictor, entvars_t *attacker, float damage )
{
	CTfBot *b = victim ? Find( victim->entindex()) : nullptr;
#ifdef TF_DEV_TESTS
	if( b )
		ALERT( at_aiconsole, "TFBOT damaged slot=%d health=%.0f\n", victim->entindex(), victim->pev->health );
#endif
	// P15bb.2 D1: who is the attacker. A bullet or blow: a living hostile player. A blast (the inflictor is not a player): the thrower, only when the bot knows him.
	// The world, a fall, a trigger, a teammate and the bot himself are no attacker: no hit knowledge and no turn.
	if( b )
	{
		const float now = gpGlobals->time;
		CBaseEntity *a = attacker ? CBaseEntity::Instance( attacker ) : nullptr;
		CBaseEntity *inf = inflictor ? CBaseEntity::Instance( inflictor ) : nullptr;
		tf_bot::HitFacts f = {};
		f.attackerIsPlayer = a && a->IsPlayer();
		f.attackerAlive = f.attackerIsPlayer && a->IsAlive();
		f.attackerIsVictim = a == victim;
		f.attackerHostile = f.attackerIsPlayer && tf_bot_perception::IsHostile( victim, a );
		f.inflictorIsPlayer = inf ? inf->IsPlayer() : f.attackerIsPlayer;
		if( f.attackerIsPlayer )
		{
			const tf_bot::Entry *k = b->Mem().LastKnown( a->entindex());
			f.attackerKnown = k && ( k->src == tf_bot::KnowSource::Seen || k->src == tf_bot::KnowSource::LastSeen );
		}
		const tf_bot::HitKind kind = tf_bot::AttributeHit( f );
		if( kind != tf_bot::HitKind::None && f.attackerIsPlayer && victim->m_tfTeam == tf_teams::Team::SpecialForce && tf_ghost_server::IsGhost( (CBasePlayer *)a ))
			b->NoteGhostHitBy( a->entindex(), a->pev->origin, now );		// P15cf.9 (D9.3): a ghost hit this bot: he is noticed for 1.5 s, then his position is a cue
		if( kind != tf_bot::HitKind::None )
		{
			const Vector eye = ((CBasePlayer *)a )->EyePosition();
			b->NoteHit( eye, now );
			b->OnHit( a->entindex(), kind, eye, damage, now );
		}
		else
		{
			const char *why = !f.attackerIsPlayer ? "world" : ( f.attackerIsVictim ? "self" : ( !f.attackerHostile ? "teammate" : ( !f.attackerAlive ? "gone" : "unknown-thrower" )));
			b->LogHitIgnored( why, now );
			if( f.attackerIsPlayer && f.attackerAlive && f.attackerHostile && !f.inflictorIsPlayer && inflictor )
				b->NoteHit( inflictor->origin, now );		// an unknown thrower's blast: the hit knowledge as before (P15ba.10), no turn
		}
	}
	// a bot that hurts a teammate: logged (the friendly-fire evidence; a bot never fires with a teammate in the line)
	if( attacker && victim && attacker != victim->pev && ( attacker->flags & FL_FAKECLIENT ) && tf_mode::Active() && tf_mode::Active()->HasTeams())
	{
		CBaseEntity *a = CBaseEntity::Instance( attacker );
		if( a && a->IsPlayer() && ((CBasePlayer *)a)->m_tfTeam == victim->m_tfTeam )
		{
			ALERT( at_console, "TFBOT friendly-damage attacker=%d victim=%d\n", a->entindex(), victim->entindex());
#ifdef TF_DEV_TESTS
			if( victim->entindex() > 0 && victim->entindex() < 33 )
			{
				g_tfFriendlyVictim[victim->entindex()]++;
				if( a->entindex() > 0 && a->entindex() < 33 )
					g_tfFriendlyPair[a->entindex()][victim->entindex()]++;
			}
#endif
		}
	}
}

void tf_bot_manager::OnPlayerFlashed( CBasePlayer *pl, float img, float tin, float effectTime, const Vector &blast )
{
	CTfBot *b = pl ? Find( pl->entindex()) : nullptr;
	if( b )
		b->OnFlashed( img, tin, effectTime, blast );
}

CTfBot *tf_bot_manager::Find( int entIndex )
{
	return entIndex >= 1 && entIndex < 33 ? g_bots[entIndex] : nullptr;
}

static int g_roundEpoch = 0;

int tf_bot_manager::RoundEpoch( void ) { return g_roundEpoch; }

void tf_bot_manager::RoundStartBegin( void )
{
	g_roundEpoch++;
	g_inRoundStart = true;
	for( int t = 0; t < 3; t++ )
		g_spotCount[t] = 0;
}

void tf_bot_manager::MarkSpot( CBasePlayer *thrower, const Vector &pos, float now, float hold )
{
	const int t = TeamOf( thrower );
	tf_bot::TeamSpot s = { { pos.x, pos.y, pos.z }, now + hold };
	if( g_spotCount[t] < tf_bot::kTeamSpotMax )
	{
		g_spots[t][g_spotCount[t]++] = s;
		return;
	}
	int oldest = 0;
	for( int i = 1; i < g_spotCount[t]; i++ )
		if( g_spots[t][i].until < g_spots[t][oldest].until )
			oldest = i;
	g_spots[t][oldest] = s;
}

bool tf_bot_manager::SpotTaken( CBasePlayer *thrower, const Vector &pos, float now )
{
	const int t = TeamOf( thrower );
	const tf_bot::Vec3 p = { pos.x, pos.y, pos.z };
	return tf_bot::SpotTaken( g_spots[t], g_spotCount[t], p, now );
}

// P15bb.6 (D2, D3): a round start draws the count of each team and picks the carriers among its bots (after the C4 give, so a C4 carrier is never picked)
static void AssignShieldCarriers( void )
{
	memset( g_roundCarrier, 0, sizeof( g_roundCarrier ));
	memset( g_kitCarriers, 0, sizeof( g_kitCarriers ));
	tf_bot::MissionFacts mf = { false, tf_bot::Phase::NoMission, 0, 0.0f, 0, 0.0f };
	if( tf_mode::Active())
		tf_mode::Active()->GetMissionFacts( mf );
	const char *skip = nullptr;
	if( !ShieldsOn( &skip ))
	{
		NoteShieldSkip( skip, mf.round );
		return;
	}
	const bool teams = tf_mode::Active() && tf_mode::Active()->HasTeams();
	for( int group = teams ? 1 : 0; group <= ( teams ? 2 : 0 ); group++ )
	{
		g_shieldCountDrawn[group] = true;
		const int count = DrawShieldCount( group, "round", mf.round );
		tf_bot::CarrierCand cands[33];
		int n = 0;
		for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
		{
			CBasePlayer *p = PlayerOf( i );
			if( !g_bots[i] || !p || ShieldGroupOf( p ) != group )
				continue;
			cands[n].ent = i;
			cands[n].alive = p->IsAlive();
			cands[n].kicking = g_bots[i]->Kicking();
			cands[n].isVip = ( tf_mode::Active() && tf_mode::Active()->IsVip( p )) || tf_ghost_server::IsGhostTeam( p );	// P15cf.6: a Ghost Rebel bot is never a shield carrier
			cands[n].carriesC4 = HoldsC4( p );
			n++;
		}
		float rolls[tf_bot::kShieldMaxCount];	// the pick needs `count` values
		for( int k = 0; k < tf_bot::kShieldMaxCount; k++ )
			rolls[k] = RANDOM_FLOAT( 0.0f, 0.9999f );
		int out[tf_bot::kShieldMaxCount];
		const int got = tf_bot::PickCarriers( cands, n, count, rolls, out );
		for( int k = 0; k < got; k++ )
			g_roundCarrier[out[k]] = true;
		if( got == 0 && count > 0 )
			NoteShieldSkip( "no-eligible", mf.round * 4 + group );
	}
#ifdef TF_DEV_TESTS
	TF_Bot_ShieldCarryNoteRound( g_shieldCount, g_roundCarrier );
#endif
}

// P15cj.1 (D4, D5): a Ghost round start draws 70 % of the living Rebel bots (round( 0.70 x n ), 0 on an as_ map) to carry the shield; the C4 carrier is not excluded (a ghost plants with it on his back)
static void AssignGhostShieldCarriers( void )
{
	memset( g_ghostCarrier, 0, sizeof( g_ghostCarrier ));
	if( !tf_ghost_server::MatchOn())
		return;
	tf_bot::MissionFacts mf = { false, tf_bot::Phase::NoMission, 0, 0.0f, 0, 0.0f };
	if( tf_mode::Active())
		tf_mode::Active()->GetMissionFacts( mf );
	tf_bot::CarrierCand cands[33];
	int n = 0, eligible = 0;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = PlayerOf( i );
		if( !g_bots[i] || !p || !tf_ghost_server::IsGhostTeam( p ))
			continue;
		cands[n].ent = i;
		cands[n].alive = p->IsAlive();
		cands[n].kicking = g_bots[i]->Kicking();
		cands[n].isVip = false;
		cands[n].carriesC4 = false;
		if( cands[n].alive && !cands[n].kicking )
			eligible++;
		n++;
	}
	const bool allowed = tf_ghost_server::ShieldAllowed();
	const int count = tf_ghost_rules::GhostShieldCount( eligible, allowed );
	float rolls[33];
	for( int k = 0; k < 33; k++ )
		rolls[k] = RANDOM_FLOAT( 0.0f, 0.9999f );
	int out[33];
	const int got = tf_bot::PickCarriers( cands, n, count, rolls, out );
	char list[160] = "";
	for( int k = 0; k < got; k++ )
	{
		g_ghostCarrier[out[k]] = true;
		snprintf( list + strlen( list ), sizeof( list ) - strlen( list ), "%s%d", k ? "," : "", out[k] );
	}
	ALERT( at_console, "TFGHOST bot-shield round=%d rebels=%d count=%d carriers=%s allowed=%d\n", mf.round, eligible, got, got ? list : "none", allowed ? 1 : 0 );
}

void tf_bot_manager::OnRoundStart( void )
{
	g_inRoundStart = false;
	AssignGhostShieldCarriers();
	AssignShieldCarriers();
	for( int i = 1; i <= MaxClients(); i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( g_bots[i] && p && p->IsAlive() && !g_bots[i]->Kicking())
			GiveBotKit( g_bots[i], p, "round" );
	}
}

#ifdef TF_DEV_TESTS
void TF_Bot_ShieldCarryNoteRound( const int count[3], const bool *carrier );
int tf_bot_manager::ShieldCountOf( int group ) { return group >= 0 && group < 3 ? g_shieldCount[group] : 0; }
int tf_bot_manager::ShieldRowOf( int group ) { return group >= 0 && group < 3 ? g_shieldRow[group] : -1; }
int tf_bot_manager::ShieldPeopleCount( int group ) { return ShieldPeopleOf( group ); }
int tf_bot_manager::ShieldKeptOf( int group ) { return group >= 0 && group < 3 ? g_shieldKept[group] : 0; }
int tf_bot_manager::ShieldCarriersOf( int group, int *eligibleBots )
{
	if( eligibleBots )
	{
		*eligibleBots = 0;
		for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
		{
			CBasePlayer *p = PlayerOf( i );
			if( g_bots[i] && p && p->IsAlive() && !g_bots[i]->Kicking() && ShieldGroupOf( p ) == group && !( tf_mode::Active() && tf_mode::Active()->IsVip( p )))
				( *eligibleBots )++;
		}
	}
	return LivingBotCarriers( group, nullptr );
}
#endif

int tf_bot_manager::GhostShieldCountNow( void )
{
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = PlayerOf( i );
		if( g_bots[i] && p && p->IsAlive() && !g_bots[i]->Kicking() && tf_ghost_server::IsGhostTeam( p ))
			n++;
	}
	return tf_ghost_rules::GhostShieldCount( n, tf_ghost_server::ShieldAllowed());
}

int tf_bot_manager::GhostShieldCarriers( int *eligible )
{
	if( eligible )
	{
		*eligible = 0;
		for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
		{
			CBasePlayer *p = PlayerOf( i );
			if( g_bots[i] && p && p->IsAlive() && !g_bots[i]->Kicking() && tf_ghost_server::IsGhostTeam( p ))
				( *eligible )++;
		}
	}
	return LivingBotCarriers( 1, nullptr );
}

bool tf_bot_manager::ShieldPickupOk( CBasePlayer *pl, bool enemySeen )
{
	if( !pl || !pl->IsAlive() || !FBitSet( pl->pev->flags, FL_FAKECLIENT ))
		return false;
	if( tf_ghost_server::IsGhostTeam( pl ))		// P15cj.1 (D5): a Rebel bot of a Ghost match may take a dropped shield while the living ghost carriers are fewer than the 70 % count (never on an as_ map)
	{
		tf_bot::ShieldPickupIn gin = {};
		gin.allowed = tf_ghost_server::ShieldAllowed();
		gin.itemIsShield = true;
		gin.primaryFree = pl->TF_CountItemsInSlot( 0, nullptr, 0 ) == 0;
		gin.enemySeen = enemySeen;
		gin.isVip = false;
		gin.banned = tf_vip_server::Banned( pl, WEAPON_BALLISTICSHIELD );
		gin.livingCarriers = gin.allowed ? LivingBotCarriers( 1, pl ) : 0;
		gin.count = gin.allowed ? GhostShieldCountNow() : 0;
		return tf_bot::MayPickUpShield( gin );
	}
	const int group = ShieldGroupOf( pl );
	tf_bot::ShieldPickupIn in = {};
	in.allowed = ShieldsOn( nullptr );
	in.itemIsShield = true;
	in.primaryFree = pl->TF_CountItemsInSlot( 0, nullptr, 0 ) == 0;		// HUD slot 1 (iSlot 0), not the item list 0
	in.enemySeen = enemySeen;
	in.isVip = tf_mode::Active() && tf_mode::Active()->IsVip( pl );
	in.banned = tf_vip_server::Banned( pl, WEAPON_BALLISTICSHIELD ) || tf_ghost_server::IsGhostTeam( pl );	// P15cf.6: a Ghost Rebel bot takes no shield
	in.livingCarriers = in.allowed ? LivingBotCarriers( group, pl ) : 0;
	in.count = in.allowed ? ShieldCountFor( group ) : 0;
	return tf_bot::MayPickUpShield( in );
}

void tf_bot_manager::OnBotSpawn( CBasePlayer *pl )
{
	if( g_inRoundStart || !pl || !FBitSet( pl->pev->flags, FL_FAKECLIENT ))
		return;
	CTfBot *b = Find( pl->entindex());
	if( b && !b->Kicking())
		GiveBotKit( b, pl, "spawn" );
}

int tf_bot_manager::Count( void )
{
	return ::Count().bots;
}

bool tf_bot_manager::Add( tf_bot::TeamArg team, tf_bot::Difficulty d, const char *name, const char *why, int botClass )
{
	if( !g_pGameRules || !g_pGameRules->IsMultiplayer())
	{
		ALERT( at_console, "TFBOT add refused why=singleplayer\n" );
		ALERT( at_console, "tf_bot_add: bots are multiplayer only (single-player uses NPCs)\n" );
		return false;
	}
	if( MaxClients() <= 1 )
	{
		ALERT( at_console, "TFBOT add refused why=maxplayers-1\n" );
		return false;
	}
	if( tf_bot::FreeSlots( Input()) <= 0 )
	{
		ALERT( at_console, "TFBOT add refused why=no-slot\n" );
		return false;
	}
	char nm[tf_bot::kNameLen];
	if( name && name[0] )
	{
		strncpy( nm, name, sizeof( nm ) - 1 );
		nm[sizeof( nm ) - 1] = 0;
	}
	else
	{
		const char *inUse[33];
		int used = 0;
		for( int i = 1; i <= MaxClients(); i++ )
		{
			CBaseEntity *p = UTIL_PlayerByIndex( i );
			if( p && p->IsPlayer())
				inUse[used++] = STRING( p->pev->netname );
		}
		tf_bot::PickName( g_names, g_nameCount, inUse, used, RANDOM_FLOAT( 0.0f, 0.9999f ), nm, sizeof( nm ));
	}
	edict_t *e = g_engfuncs.pfnCreateFakeClient( nm );
	if( !e )
	{
		ALERT( at_console, "TFBOT add refused why=engine\n" );
		return false;
	}
	char reject[128] = "";
	if( !ClientConnect( e, nm, "127.0.0.1", reject ))
	{
		ALERT( at_console, "TFBOT add refused why=connect (%s)\n", reject );
		SERVER_COMMAND( UTIL_VarArgs( "kick #%d\n", GETPLAYERUSERID( e )));
		return false;
	}
	CBasePlayer *pl = GetClassPtr((CBasePlayer *)&e->v );
	const int idx = ENTINDEX( e );
	const tf_bot::Personality pers = tf_bot::PersonalityFor( RANDOM_FLOAT( 0.0f, 0.9999f ));
	if( g_pGameRules && g_pGameRules->Mode())
		g_pGameRules->Mode()->RequestTeam( pl, (int)team, "bot" );	// before the spawn: the first spawn then keeps the asked team (classic: no teams, nothing)
	ClientPutInServer( e );
	Remove( idx );
	g_bots[idx] = new CTfBot( e, d, pers );
	{
		// phase D: the class (balanced inside the team, or the one asked for) and the preference, both for the bot's life
		tf_bot::BotClass cls = (tf_bot::BotClass)( botClass >= 0 && botClass < tf_bot::kClassCount ? botClass : 0 );
		if( botClass < 0 || botClass >= tf_bot::kClassCount )
		{
			int counts[4] = { 0, 0, 0, 0 };
			for( int i = 1; i <= MaxClients(); i++ )
			{
				CBasePlayer *o = (CBasePlayer *)UTIL_PlayerByIndex( i );
				if( i != idx && g_bots[i] && o && !g_bots[i]->Kicking() && o->m_tfTeam == pl->m_tfTeam )
					counts[(int)g_bots[i]->Class()]++;
			}
			float wts[4];
			tf_bot::ParseClassWeights( tf_bot_class_weights.string, wts );
			cls = tf_bot::AssignBalanced( counts, wts, RANDOM_FLOAT( 0.0f, 0.9999f ));
		}
		g_bots[idx]->SetClass( cls, tf_bot::DrawPreference( tf_bot_class_chance_min.value, tf_bot_class_chance_max.value, RANDOM_FLOAT( 0.0f, 1.0f )));
	}
	ALERT( at_console, "TFBOT add slot=%d name=%s team=%s difficulty=%s personality=%s why=%s\n", idx, nm, pl->m_szTeamName[0] ? pl->m_szTeamName : "none", tf_bot::Name( d ), tf_bot::Name( pers ), why ? why : "" );
	ALERT( at_console, "TFBOT class slot=%d class=%s p=%.0f\n", idx, tf_bot::ClassName( g_bots[idx]->Class()), g_bots[idx]->Preference());
	if( pl->IsAlive() && !tf_intermission_server::IsHeld( pl ))	// P15bi.2 (D4): a bot added during the intermission is held: no kit until the map change
		GiveBotKit( g_bots[idx], pl, "spawn" );
	return true;
}

int tf_bot_manager::Kick( const char *selector, const char *why )
{
	if( !selector || !selector[0] )
		return 0;
	int n = 0;
	tf_bot::TeamArg team = tf_bot::TeamArg::Auto;
	const bool all = !_stricmp( selector, "all" );
	const bool byTeam = !all && tf_bot::ParseTeamArg( selector, team ) && team != tf_bot::TeamArg::Auto;
	for( int i = 1; i <= MaxClients(); i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !g_bots[i] || !p || g_bots[i]->Kicking())
			continue;
		bool hit = all;
		if( byTeam )
			hit = ( team == tf_bot::TeamArg::Rebel ) ? p->m_tfTeam == tf_teams::Team::Rebel : p->m_tfTeam == tf_teams::Team::SpecialForce;
		else if( selector[0] == '#' )
			hit = GETPLAYERUSERID( p->edict()) == atoi( selector + 1 );
		else if( !all )
			hit = !_stricmp( STRING( p->pev->netname ), selector );
		if( hit )
		{
			KickOne( i, why );
			n++;
		}
	}
	return n;
}


int tf_bot_manager::NavGeneration( void ) { return g_navGeneration; }

void tf_bot_manager::OnNavChanged( void )
{
	g_navGeneration = tf_nav_world::Generation();
	tf_bot_nav::LevelInit();		// the parts of the graph, one TFBOT nav line
	tf_bot_map::LevelInit();		// the bomb sites and VIP zones from the new graph
	tf_bot_cover::Reset();
	tf_bot_team::OnNavReady();
	int woken = 0;
	for( int i = 1; i <= MaxClients(); i++ )
		if( g_bots[i] )
		{
			g_bots[i]->OnNavChanged();
			woken++;
		}
	ALERT( at_console, "TFBOT nav changed generation=%d bots=%d sites=%d vipzones=%d\n", g_navGeneration, woken, tf_bot_map::SiteCount(), tf_bot_map::VipZoneCount());
}

void tf_bot_manager::Frame( void )
{
	if( tf_nav_world::Generation() != g_navGeneration )
		tf_bot_manager::OnNavChanged();		// P15cb.4: before the bots think in this frame
	else if( tf_nav_world::Building() != g_wasBuilding )
	{
		g_wasBuilding = tf_nav_world::Building();
		if( g_wasBuilding )
			tf_bot_nav::LevelInit();		// one "TFBOT nav=building" line when a build starts mid-map
	}
	g_wasBuilding = tf_nav_world::Building();
	tf_bot_team::Update();		// phase C: the team board, once per 0.5 s, before the bots run
	tf_bot_flank_server::Frame();		// P15cm.7: the Special Force flank / distract plan (hostage rescue and the retake of a planted bomb), 2 Hz
	tf_ghost_bot::Frame();		// P15cf.9 (D9.5): the footstep cues of running ghosts
	tf_bot_zombie_server::Frame();		// P15ci.5: the groups and camp spots of a Zombie countdown
	tf_bot_cover::Update( gpGlobals->time );		// P15bb.7: shield cover: a follower for every shield holder
	tf_bot_chat_server::Frame();		// P15co.5: bot chat: spawn tracking, scheduled greetings, the typing queue
	tf_bot_perception::StartFrame();		// P15ct.1 (R3): the trace-budget window and its share per living bot
#ifdef TF_DEV_TESTS
	TF_Bot_SpacingStatsFrame();
	TF_Bot_RoamTestFrame( gpGlobals->time );
	TF_Bot_ReactionTestFrame( gpGlobals->time );	// P15ct.1
	TF_Bot_TacticsTestFrame( gpGlobals->time );
	TF_Bot_NavMeshTestFrame( gpGlobals->time );	// P15cb.4
	TF_BotFlankTestFrame();	// P15cm.7
	TF_Bot_ZReachFrame( gpGlobals->time );	// P15cj
	TF_Bot_RerouteTestFrame( gpGlobals->time );	// P15cg.1
	TF_GhostSf_TestFrame();	// P15cf.9
	TF_GhostRebel_TestFrame();	// P15cf.10
#endif
	for( int i = 1; i <= MaxClients(); i++ )
	{
		if( !g_bots[i] )
			continue;
		CBaseEntity *e = UTIL_PlayerByIndex( i );
		if( !e || !FBitSet( e->pev->flags, FL_FAKECLIENT ))
			continue;
		if( !g_bots[i]->Kicking())
		{
			g_bots[i]->Frame();
			if( !tf_intermission_server::IsHeld( (CBasePlayer *)e ))	// P15bi.2 (D4): a held bot carries nothing
				g_bots[i]->RefillReserve( tf_bot_unlimited_ammo.value != 0.0f );		// P15t: after the weapon frame of pfnRunPlayerMove
		}
	}
	if( gpGlobals->time >= g_shieldCheckAt )		// P15bc.1 (D5): a join, leave or team change that moves a respawn-mode group into another row redraws its count now
	{
		g_shieldCheckAt = gpGlobals->time + 1.0f;
		if( !ShieldRoundMode() && ShieldsOn( nullptr ))
			for( int g = 0; g < 3; g++ )
				if( g_shieldCountDrawn[g] )
					ShieldCountFor( g );
	}
	if( gpGlobals->time < g_quotaAt )
		return;
	g_quotaAt = gpGlobals->time + 1.0f;
	if( MaxClients() <= 1 || !g_pGameRules || !g_pGameRules->IsMultiplayer())
	{
		// bots are multiplayer only (human decision 2026-12-03): single-player has NPCs; one line per level when a quota is set
		static float s_loggedFor = -1.0f;
		if( tf_bot_quota.value > 0.0f && s_loggedFor != g_levelAt )
		{
			s_loggedFor = g_levelAt;
			ALERT( at_console, "TFBOT quota ignored why=%s quota=%d\n", g_pGameRules && g_pGameRules->IsMultiplayer() ? "maxplayers-1" : "singleplayer", (int)tf_bot_quota.value );
		}
		return;
	}
	for( int guard = 0; guard < 8; guard++ )
	{
		const tf_bot::QuotaInput in = Input();
		const tf_bot::QuotaStep st = tf_bot::Decide( in );
		if( st.add > 0 )
		{
			ALERT( at_console, "TFBOT quota want=%d have=%d humans=%d mode=%s autokick=%d\n", tf_bot::Wanted( in ), in.bots, in.humans, in.mode == tf_bot::QuotaMode::Fill ? "fill" : "normal", in.noAutoKick ? 0 : 1 );
			tf_bot::TeamArg team = tf_bot::TeamArg::Auto;
			tf_bot::ParseTeamArg( tf_bot_join_team.string, team );
			if( !Add( team, tf_bot::ClampDifficulty( tf_bot_difficulty.value ), nullptr, "quota" ))
				break;
		}
		else if( st.remove > 0 )
		{
			ALERT( at_console, "TFBOT quota want=%d have=%d humans=%d mode=%s autokick=%d\n", tf_bot::Wanted( in ), in.bots, in.humans, in.mode == tf_bot::QuotaMode::Fill ? "fill" : "normal", in.noAutoKick ? 0 : 1 );
			int pick = 0;
			for( int pass = 0; pass < 2 && !pick; pass++ )	// P15ca.16: the larger team may hold only humans: then any bot goes (second pass)
				for( int i = MaxClients(); i >= 1 && !pick; i-- )		// the last added slot first, from the larger team when there are teams
			{
				CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
				if( !g_bots[i] || !p || g_bots[i]->Kicking())
					continue;
				if( pass == 0 && st.removeTeam == 1 && p->m_tfTeam != tf_teams::Team::Rebel ) continue;
				if( pass == 0 && st.removeTeam == 2 && p->m_tfTeam != tf_teams::Team::SpecialForce ) continue;
				pick = i;
			}
			if( !pick )
				break;
			KickOne( pick, "quota" );
		}
		else
		{
			if( st.held > 0 )
			{
				static int s_holdHumans = -1, s_holdBots = -1;
				if( s_holdHumans != in.humans || s_holdBots != in.bots )
				{
					s_holdHumans = in.humans;
					s_holdBots = in.bots;
					ALERT( at_console, "TFBOT quota hold bots=%d humans=%d want=%d kept=%d why=autokick-off\n", in.bots, in.humans, tf_bot::Wanted( in ), tf_bot::Kept( in ));
				}
			}
			break;
		}
	}
}

// P15by.1 (D15, D19, D20): a heard shot becomes a Radar note of the shooter at the firing position (never aimed at: only Seen allows that), shared by the hearing bot's team
void tf_bot_manager::OnShotHeard( int botIndex, int shooterIndex, const Vector &firingPos, float now, float dist, int viaHearer )
{
	CTfBot *b = Find( botIndex );
	if( !b )
		return;
	b->Mem().Note( shooterIndex, tf_bot::KnowSource::Radar, tf_bot::Vec3{ firingPos.x, firingPos.y, firingPos.z }, now );
	if( viaHearer > 0 )
		ALERT( at_console, "TFBOT shot-heard slot=%d shooter=%d dist=%.1fm via=team:%d action=%s\n", botIndex, shooterIndex, dist / 39.37f, viaHearer, b->ShotNewsAction());
	else
		ALERT( at_console, "TFBOT shot-heard slot=%d shooter=%d dist=%.1fm via=heard action=%s\n", botIndex, shooterIndex, dist / 39.37f, b->ShotNewsAction());
}

void tf_bot_manager::TeamPlayers( int &rebel, int &sf )
{
	const tf_bot::QuotaInput in = Input();
	rebel = in.playersRebel;
	sf = in.playersSf;
}

bool tf_bot_manager::IsFlashedBot( int botIndex, float now )
{
	CTfBot *b = Find( botIndex );
	return b && ( b->SightNow( now ) == tf_bot::Sight::Blind || b->DeafNow( now ));
}
