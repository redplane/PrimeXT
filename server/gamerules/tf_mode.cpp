/*
tf_mode.cpp - Tactical Force P15b: game mode strategies (see tf_mode.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "tf_killcam_server.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "user_messages.h"
#include "tf_mode.h"
#include "tf_teams.h"
#include "tf_team_mode.h"
#include "tf_team_round_mode.h"
#include "tf_tdm_mode.h"
#include "tf_vip_mode.h"
#include "tf_hostage_mode.h"
#include "tf_ffa_mode.h"
#include "tf_zombie_mode.h"
#include "tf_match_mode.h"
#include "gamerules.h"
#include "weapons.h"
#include "tf_bomb.h"
#include "tf_bomb_vis.h"
#include "tf_bomb_drop.h"
#include "entities/tf_planted_c4.h"
#include "tf_map_reset.h"
#include "entities/armoury_entity.h"
#include <math.h>
#include <string.h>
#include "tf_round_rules.h"
#include "tf_mission_result.h"
#include "bot/tf_bot_manager.h"
#include "tf_locked_server.h"
#include "weapons/tf_weapon_registry.h"

extern DLL_GLOBAL BOOL g_fGameOver;
extern void respawn( CBaseEntity *pClient, BOOL fCopyCorpse );

cvar_t tf_mode_cvar = { "tf_mode", "", FCVAR_SERVER };	// "" = by map prefix; classic | de (see TACTICAL_FORCE.md "Game modes (P15b)")

void ITfGameMode::InitHUD( CBasePlayer *pl )
{
	// the client reads this to filter the radar bomb sites (and, from P15c, the scoreboard)
	MESSAGE_BEGIN( MSG_ONE, gmsgTFMode, NULL, pl->edict() );
		WRITE_BYTE( (int)Kind() );
	MESSAGE_END();
}

class CClassicMode : public ITfGameMode
{
public:
	tf_game_mode::Mode Kind() const override { return tf_game_mode::Mode::Classic; }
	const char *GetGameDescription() const override { return "Tactical Force"; }
	// P15c: there are no teams here; the command says so instead of "Unknown command" (single-player always, and multiplayer classic maps)
	bool ClientCommand( CBasePlayer *pl, const char *cmd ) override
	{
		if( !pl || !cmd || Q_stricmp( cmd, "jointeam" ))
			return false;
		ClientPrint( pl->pev, HUD_PRINTCONSOLE, "jointeam: only in team modes\n" );
		return true;
	}
};

// P15f round settings (design 4; the CS names, the TFM values)
cvar_t mp_roundtime_cvar = { "mp_roundtime", "0", FCVAR_SERVER };		// minutes, clamped 1..9; 0 = the mode's own default (P15cm.7: hostage rescue 5, Zombie 3, else 2.5)
cvar_t mp_freezetime_cvar = { "mp_freezetime", "0", FCVAR_SERVER };		// seconds, clamped 0..60
cvar_t tf_rounds_target_cvar = { "tf_rounds_target", "9", FCVAR_SERVER };	// P15ax.3: the bomb-defuse match is a best of N rounds: 5, 7, 9, 11 or 13 (anything else: 9); latched when the match starts. mp_maxrounds is retired
cvar_t mp_round_restart_delay_cvar = { "mp_round_restart_delay", "5", FCVAR_SERVER };	// seconds, clamped 1..15

cvar_t mp_friendlyfire_cvar = { "mp_friendlyfire", "0", FCVAR_SERVER };	// P15c Q-C3: 0 = teammates do not hurt each other (the CS default)

static bool g_sasInstalled = false;
static bool g_sasMissingLogged = false;

using tf_teams::Team;

// P15c: bomb defuse has two teams, Rebel and Special Force (D1 to D8 of the design). P15s: the team machinery and the round tools moved to CTeamModeBase
// (tf_team_mode.h), shared with the team deathmatch. P15az.7: the rounds moved to CTeamRoundModeBase (tf_team_round_mode.h), shared with the elimination mode
// (fy_ / aim_ / cs_ maps); this class keeps what is bomb specific: the C4, the bomb events and the CS win table with the bomb rows.
class CBombDefuseMode : public CTeamRoundModeBase
{
public:
	tf_game_mode::Mode Kind() const override { return tf_game_mode::Mode::BombDefuse; }
	const char *GetGameDescription() const override { return "Tactical Force - Bomb Defuse"; }
	bool KeepsBombSites() const override { return true; }

	// P15o phase C: the public mission facts (the round clock and the bomb clock every HUD shows; never a bomb position)
	void GetMissionFacts( tf_bot::MissionFacts &out ) const override
	{
		out.hasMission = true;
		out.round = m_round;
		out.phase = m_phase == Phase::Freeze ? tf_bot::Phase::Freeze : ( m_phase == Phase::Live ? tf_bot::Phase::Live : ( m_phase == Phase::Ended ? tf_bot::Phase::Ended : tf_bot::Phase::Idle ));
		out.roundLeft = m_phase == Phase::Live ? ( m_liveEnd > gpGlobals->time ? m_liveEnd - gpGlobals->time : 0.0f ) : 0.0f;
		out.bombState = m_bombState;
		CPlantedC4 *b = tf_bomb::Planted();
		out.bombLeft = ( m_bombState == tf_bomb::StatePlanted && b ) ? b->SecondsLeft() : 0.0f;
	}

	CBombDefuseMode()
	{
		tf_bomb::ResetMap();	// the radius, the planted bomb and the visibility answers start fresh with every map
		tf_bomb_drop::Reset();
	}

	// P15e (design 3.1 S5): the bomb sites of the map
	void OnLevelStart() override
	{
		tf_map_reset::Seal();	// P15j: the entities the round restart puts back
		int brush = 0, point = 0;
		CBaseEntity *e = nullptr;
		while(( e = UTIL_FindEntityByClassname( e, "func_bomb_target" )) != nullptr )
			brush++;
		while(( e = UTIL_FindEntityByClassname( e, "info_bomb_target" )) != nullptr )
			point++;
		if( brush + point == 0 )
			ALERT( at_console, "TFBOMB map has no bomb target\n" );
		else
			ALERT( at_console, "TFBOMB sites=%d kind=%s radius=%d timer=%d\n", brush > 0 ? brush : point, brush > 0 ? "brush" : "point", tf_bomb::BombRadius(), tf_bomb::C4Timer());
	}

	// P15e (design 3.5) sends the state; P15f (R1) turns the three events into round ends: Think evaluates tf_round_rules::Decide every frame, so the
	// explosion (the flag is set after the blast killed people, in the same frame) always beats an extermination. After the round ended the events change nothing.
	void OnBombPlanted( CBasePlayer *planter, CBaseEntity *site ) override
	{
		if( m_phase == Phase::Ended )
		{
			ALERT( at_console, "TFMODE bomb planted after the round end\n" );
			return;
		}
		m_bombState = tf_bomb::StatePlanted;
		tf_bomb::SendState( nullptr, m_bombState );
		UTIL_ClientPrintAll( HUD_PRINTCENTER, "The bomb has been planted!" );
		ALERT( at_console, "TFMODE bomb planted planter=%d\n", planter ? planter->entindex() : 0 );
	}

	void OnBombDefused( CBasePlayer *defuser ) override
	{
		if( m_phase == Phase::Ended )
		{
			ALERT( at_console, "TFMODE bomb defused after the round end\n" );
			return;
		}
		m_bombState = tf_bomb::StateDefused;
		m_bombDefused = true;
		tf_bomb::SendState( nullptr, m_bombState );
		// P15j (human): no round-end text; the mission-result image says who won
		ALERT( at_console, "TFMODE bomb defused defuser=%d\n", defuser ? defuser->entindex() : 0 );
	}

	void OnBombExploded() override
	{
		if( m_phase == Phase::Ended )
		{
			ALERT( at_console, "TFMODE bomb exploded after the round end\n" );
			return;
		}
		m_bombState = tf_bomb::StateExploded;
		m_bombExploded = true;
		tf_bomb::SendState( nullptr, m_bombState );
		ALERT( at_console, "TFMODE bomb exploded\n" );
	}

	void Think() override
	{
		tf_bomb_vis::Update();	// P15e: who may know the bomb (every 0.1 s)
		tf_bomb_drop::Think();	// P15cf.1: the dropped C4 as one event (the Rebel text, the Special Force latch)
		CTeamModeBase::Think();
	}

	void ClientDisconnected( CBasePlayer *pl ) override
	{
		if( !pl )
			return;
		tf_bomb::PlantAbort( pl, "disconnected" );
		CTeamRoundModeBase::ClientDisconnected( pl );
	}

	// P15d (design D3): only a Rebel carries the C4; a Special Force touch on a dropped C4 does nothing (no message, CS)
	bool CanHavePlayerItem( CBasePlayer *pl, CBasePlayerItem *item, bool defaultAnswer ) override
	{
		if( !defaultAnswer || !item || !item->TF_IsBomb() )
			return defaultAnswer;
		const bool can = pl && tf_teams::CanCarryC4( pl->m_tfTeam );
		if( !can )
		{
			static float s_nextLog = 0.0f;	// a refused C4 is touched every frame: log once a second
			if( gpGlobals->time >= s_nextLog )
			{
				s_nextLog = gpGlobals->time + 1.0f;
				ALERT( at_aiconsole, "TFC4 pickup refused: player=%d team=%s (only a Rebel carries the C4)\n", pl ? pl->entindex() : 0, pl ? tf_team_mode::LogName( pl->m_tfTeam ) : "none" );
			}
		}
		return can;
	}

protected:
	bool TeamDamageExempt( void ) const override { return tf_bomb::BlastInProgress(); }	// the bomb blast (CS: it hurts everyone) is not team damage
	void SendModeState( CBasePlayer *pl ) override
	{
		if( m_bombState != tf_bomb::StateNone )
			tf_bomb::SendState( pl, m_bombState );	// P15e: a late joiner learns the bomb state (no position)
	}

	tf_round_rules::Decision DecideRound( const tf_round_rules::Counts &c, bool clockExpired ) override
	{
		const tf_round_rules::BombState b = { m_bombState == tf_bomb::StatePlanted, m_bombExploded, m_bombDefused };
		// P15cl.1: every Rebel (every ghost of a Ghost match) is dead and the bomb is planted: the round goes on, the bomb decides (tf_round_rules::Decide); one line per round
		if( b.planted && !m_loggedRebelsDead && c.rebels > 0 && c.rebelsAlive <= 0 )
		{
			m_loggedRebelsDead = true;
			CPlantedC4 *bomb = tf_bomb::Planted();
			ALERT( at_console, "TFROUND rebels-dead bomb=planted left=%.1f\n", bomb ? bomb->SecondsLeft() : 0.0f );
		}
		return tf_round_rules::Decide( c, b, clockExpired, true );
	}
	const char *MatchKind( void ) const override { return "bomb-defuse"; }

	void OnRoundReset( void ) override
	{
		m_bombExploded = m_bombDefused = false;
		m_loggedRebelsDead = false;
		m_bombState = tf_bomb::StateNone;
		tf_bomb_drop::Reset();	// P15cf.1: the drop, the Special Force latch, the fetch and the guards of the last round
	}

	// R3: the map back to a fresh round (Q-F5): the planted bomb goes (the shared clean-up does the rest)
	int OnRoundCleanup( void ) override
	{
		int bombs = 0;
		CBaseEntity *e = nullptr;
		while(( e = UTIL_FindEntityByClassname( e, "tf_planted_c4" )) != nullptr )
		{
			UTIL_Remove( e );
			bombs++;
		}
		tf_bomb::SetPlanted( nullptr );
		return bombs;
	}

	void OnRoundPlayer( CBasePlayer *p ) override
	{
		StripC4( p );
		tf_bomb::PlantAbort( p, "round restart" );
		tf_bomb::SendBar( p, 0 );
	}

	void OnRoundSpawned( CBasePlayer **rebels, int nRebels ) override
	{
		const int pick = tf_round_rules::PickC4Carrier( nRebels, (unsigned)RANDOM_LONG( 0, 0x7fffff ));
		if( pick >= 0 )
		{
			rebels[pick]->GiveNamedItem( "weapon_c4" );
			ALERT( at_console, "TFROUND give-c4 player=%d\n", rebels[pick]->entindex());
		}
		else
			ALERT( at_console, "TFROUND give-c4 player=none (no Rebel)\n" );
	}

	void OnRoundBegun( void ) override
	{
		tf_bomb::SendState( nullptr, tf_bomb::StateNone );
	}

	void OnRoundEnded( const tf_round_rules::Decision &d ) override
	{
		if( m_bombState == tf_bomb::StatePlanted )
		{
			m_bombState = tf_bomb::StateNone;		// the icon of P15g goes away with the round
			tf_bomb::SendState( nullptr, m_bombState );
		}
	}

private:
	bool m_bombExploded = false;
	bool m_bombDefused = false;
	bool m_loggedRebelsDead = false;	// P15cl.1
	int m_bombState = 0;	// P15e: tf_bomb::BombState, for the late joiner

	// the C4 is taken from whoever still carries it (the next carrier is drawn again)
	static void StripC4( CBasePlayer *p )
	{
		for( int t = 0; t < MAX_ITEM_TYPES; t++ )
		{
			for( CBasePlayerItem *it = p->m_rgpPlayerItems[t]; it; it = it->m_pNext )
			{
				if( !it->TF_IsBomb())
					continue;
				if( g_pGameRules && p->m_pActiveItem == it )
					g_pGameRules->GetNextBestWeapon( p, it );
				p->RemovePlayerItem( it );
				it->Kill();
				return;
			}
		}
	}
};

// P15az.7: team rounds on fy_, aim_ and cs_ maps (and by `tf_mode elimination`): the bomb defuse rounds without a bomb. A team wiped out loses (a team of one included),
// every player of both teams dead is a draw, the round clock running out is a draw. No mission: the bots hunt and roam, no C4, no bomb sites.
class CEliminationMode : public CTeamRoundModeBase
{
public:
	tf_game_mode::Mode Kind() const override { return tf_game_mode::Mode::Elimination; }
	const char *GetGameDescription() const override { return "Tactical Force - Team Rounds"; }

	// D6: no mission (the bots' mission code needs bomb sites), but the real phase, round and clock: the bots respect the freeze and the restart
	void GetMissionFacts( tf_bot::MissionFacts &out ) const override
	{
		out.hasMission = false;
		out.round = m_round;
		out.phase = m_phase == Phase::Freeze ? tf_bot::Phase::Freeze : ( m_phase == Phase::Live ? tf_bot::Phase::Live : ( m_phase == Phase::Ended ? tf_bot::Phase::Ended : tf_bot::Phase::Idle ));
		out.roundLeft = m_phase == Phase::Live ? ( m_liveEnd > gpGlobals->time ? m_liveEnd - gpGlobals->time : 0.0f ) : 0.0f;
		out.bombState = 0;
		out.bombLeft = 0.0f;
	}

	void OnLevelStart() override
	{
		tf_map_reset::Seal();	// P15j: the entities the round restart puts back
	}

protected:
	tf_round_rules::Decision DecideRound( const tf_round_rules::Counts &c, bool clockExpired ) override
	{
		return tf_round_rules::DecideElimination( c, clockExpired, true );
	}
	const char *MatchKind( void ) const override { return "elimination"; }
};

namespace tf_mode
{
ITfGameMode *Create( tf_game_mode::Mode m )
{
	if( m == tf_game_mode::Mode::BombDefuse )
		return new CBombDefuseMode;
	if( m == tf_game_mode::Mode::Elimination )
		return new CEliminationMode;	// P15az.7
	if( m == tf_game_mode::Mode::HostageRescue )
		return tf_hostage_mode::Create();	// P15cm.1
	if( m == tf_game_mode::Mode::VipAssassination )
		return tf_vip_mode::Create();	// P15ba.1
	if( m == tf_game_mode::Mode::TeamDeathmatch )
		return tf_tdm_mode::Create();	// P15s
	if( m == tf_game_mode::Mode::FreeForAll )
		return tf_ffa_mode::Create();	// P15y
	if( m == tf_game_mode::Mode::Zombie )
		return tf_zombie_mode::Create();	// P15ci.1
	return new CClassicMode;
}

ITfGameMode *Active( void )
{
	return g_pGameRules ? g_pGameRules->Mode() : nullptr;
}

bool RoundFrozen( void )
{
	return CTeamRoundModeBase::Frozen() || tf_killcam_server::FreezesPlayers();	// P15ca.14: the final killcam freezes alive players too
}

#ifdef TF_DEV_TESTS
// tf_dev_breakables: logs the intact func_breakable count (P15j evidence: before, after the explosion, after the restart)
static void Cmd_Breakables_f( void )
{
	int total = 0;
	const int live = tf_map_reset::CountLive( total, "func_breakable" );
	ALERT( at_console, "TFMAPRESET count func_breakable=%d/%d t=%.1f\n", live, total, gpGlobals->time );
}

// tf_dev_boxes: logs how many weaponboxes lie in the map now (P15s2 evidence: a dropped weapon expires after 15 s in team deathmatch, 300 s elsewhere)
static void Cmd_Boxes_f( void )
{
	int n = 0;
	CBaseEntity *e = nullptr;
	while(( e = UTIL_FindEntityByClassname( e, "weaponbox" )) != nullptr )
		n++;
	ALERT( at_console, "TFDROP boxes=%d t=%.1f\n", n, gpGlobals->time );
}

static void Cmd_RoundRestart_f( void )
{
	if( CMatchModeBase *m = CMatchModeBase::Active())
		m->DevEndRound();
	else
		ALERT( at_console, "tf_dev_round_restart: the game mode has no rounds or matches\n" );
}

static void Cmd_RoundWhen_f( void )
{
	CMatchModeBase *m = CMatchModeBase::Active();
	if( !m || CMD_ARGC() < 6 )
	{
		ALERT( at_console, "usage: tf_dev_round_when <round> <freeze|live|ended> <seconds> <host|p2|server> <command> (round and match modes only)\n" );
		return;
	}
	const char *ph = CMD_ARGV( 2 );
	m->DevAddStep( atoi( CMD_ARGV( 1 )), FStrEq( ph, "ended" ) ? tf_round_rules::Phase::Ended : ( FStrEq( ph, "freeze" ) ? tf_round_rules::Phase::Freeze : tf_round_rules::Phase::Live ), (float)atof( CMD_ARGV( 3 )), FStrEq( CMD_ARGV( 4 ), "p2" ) ? 2 : ( FStrEq( CMD_ARGV( 4 ), "host" ) ? 1 : 0 ), CMD_ARGV( 5 ));
}

static void Cmd_RoundTime_f( void )
{
	if( CMatchModeBase *m = CMatchModeBase::Active())
		m->DevSetClock( (float)atof( CMD_ARGV( 1 )));
	else
		ALERT( at_console, "tf_dev_round_time: the game mode has no rounds or matches\n" );
}

// tf_test_round (P15f, rewritten P15bi.1): the armoury take and the armoury reset of a round restart. The test owns its premise: the taker's Primary slot is emptied for
// its cases and restored after (fy_ maps put an armoury under every spawn, so the slot is often full a frame after the spawn), the take uses the AK-47 (never banned),
// the taker is not the VIP. Cases that need a VIP, a ban or a second player are skipped (and said so) where the game has none.
static CBasePlayer *RoundTestTaker( void )
{
	CBasePlayer *first = nullptr;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || !p->IsAlive())
			continue;
		if( g_pGameRules && g_pGameRules->Mode() && g_pGameRules->Mode()->IsVip( p ))
			continue;
		if( i == 1 )
			return p;
		if( !first )
			first = p;
	}
	return first;
}

// removes (no drop) every item the player holds in a HUD slot; lists the class names (space separated) in out; returns the count
static int RoundTestClearSlot( CBasePlayer *pl, int hudSlot, char *out, int outSize )
{
	CBasePlayerItem *held[ 16 ];
	const int n = pl->TF_CountItemsInSlot( hudSlot, held, 16 );
	if( out && outSize > 0 )
		out[0] = '\0';
	char names[ 16 ][ 40 ];
	int m = n < 16 ? n : 16;
	for( int i = 0; i < m; i++ )
		Q_strncpy( names[i], STRING( held[i]->pev->classname ), sizeof( names[i] ));
	for( int i = 0; i < m; i++ )
		held[i]->DestroyItem();
	for( int i = 0; i < m; i++ )
		if( out && (int)( strlen( out ) + strlen( names[i] ) + 2 ) < outSize )
		{
			strcat( out, names[i] );
			strcat( out, " " );
		}
	return n;
}

static void RoundTestRestore( CBasePlayer *pl, int hudSlot, const char *classes )
{
	RoundTestClearSlot( pl, hudSlot, nullptr, 0 );
	char buf[ 256 ];
	Q_strncpy( buf, classes ? classes : "", sizeof( buf ));
	for( char *tok = strtok( buf, " " ); tok; tok = strtok( nullptr, " " ))
		pl->GiveNamedItem( tok );
	if( !pl->m_pActiveItem && g_pGameRules )
		g_pGameRules->GetNextBestWeapon( pl, nullptr );
}

static void Cmd_TestRound_f( void )
{
	int passed = 0, failed = 0, skipped = 0;
	auto check = [&]( bool ok, const char *name ) { ( ok ? passed : failed )++; ALERT( at_console, "%s tf_test_round %s\n", ok ? "PASS" : "FAIL", name ); };
	auto skip = [&]( const char *name, const char *why ) { skipped++; ALERT( at_console, "SKIP tf_test_round %s: %s\n", name, why ); };
	CBasePlayer *taker = RoundTestTaker();
	if( !taker )
	{
		ALERT( at_console, "FAIL tf_test_round needs a living non-VIP player\n" );
		return;
	}
	ITfGameMode *mode = g_pGameRules ? g_pGameRules->Mode() : nullptr;
	const tf_weapon_registry::WeaponEntry *akEntry = tf_weapon_registry::FindByClassname( "weapon_ak47" );
	const tf_weapon_registry::WeaponEntry *awpEntry = tf_weapon_registry::FindByClassname( "weapon_awp" );
	if( !akEntry || !awpEntry )
	{
		ALERT( at_console, "FAIL tf_test_round the AK-47 and the AWP are in the registry\n" );
		return;
	}
	const int hudSlot = CBaseWeaponContext::ItemInfoArray[ akEntry->weaponId ].iSlot;
	CBasePlayer *other = nullptr;	// another living player (index order), for the second-taker case
	CBasePlayer *vip = nullptr;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || !p->IsAlive())
			continue;
		if( mode && mode->IsVip( p ))
			vip = p;
		else if( p != taker && !other )
			other = p;
	}
	const char *akAmmo = CBaseWeaponContext::ItemInfoArray[ akEntry->weaponId ].pszAmmo1;
	char before[ 256 ];
	const int nBefore = RoundTestClearSlot( taker, hudSlot, before, sizeof( before ));
	ALERT( at_console, "TFROUNDTEST premise taker=%s primary-before=%d [%s] vip=%s other=%s\n", STRING( taker->pev->netname ), nBefore, before,
		vip ? STRING( vip->pev->netname ) : "none", other ? STRING( other->pev->netname ) : "none" );

	auto make = [&]( const char *item, CBasePlayer *at ) -> CArmoury *
	{
		CBaseEntity *e = CreateEntityByName( "armoury_entity" );
		if( !e )
			return nullptr;
		e->SetAbsOrigin( at->GetAbsOrigin() + Vector( 0, 0, 8 ));
		KeyValueData kv;
		char key[] = "item";
		kv.szClassName = (char *)"armoury_entity";
		kv.szKeyName = key;
		kv.szValue = (char *)item;
		kv.fHandled = FALSE;
		e->KeyValue( &kv );
		DispatchSpawn( e->edict());
		return static_cast<CArmoury *>( e );
	};
	auto shown = []( CArmoury *a ) { return ( a->pev->effects & EF_NODRAW ) == 0 && a->pev->solid == SOLID_TRIGGER && a->HasItem(); };
	auto hidden = []( CArmoury *a ) { return ( a->pev->effects & EF_NODRAW ) != 0 && a->pev->solid == SOLID_NOT; };

	CArmoury *a = make( "4", taker );	// the AK-47
	check( a != nullptr, "an armoury is created" );
	if( a )
	{
		const Vector home = a->GetAbsOrigin();
		check( !a->ResetForRound(), "an untouched armoury needs no reset" );

		taker->GiveNamedItem( "weapon_m4a1" );
		a->ArmouryTouch( taker );
		check( shown( a ) && !taker->HasNamedPlayerItem( "weapon_ak47" ), "a different weapon in the slot refuses the take" );
		check( !a->ResetForRound() && ( a->GetAbsOrigin() - home ).Length() < 1.0f, "a refused take is not counted by the reset" );

		RoundTestClearSlot( taker, hudSlot, nullptr, 0 );
		a->ArmouryTouch( taker );
		check( hidden( a ) && taker->HasNamedPlayerItem( "weapon_ak47" ), "taking the armoury hides it" );

		if( other )
		{
			const int items = other->TF_CountItemsInSlot( hudSlot, nullptr, 0 );
			const int reserve = other->AmmoInventory( other->GetAmmoIndex( akAmmo ));
			a->ArmouryTouch( other );
			const int ammoAfter = other->AmmoInventory( other->GetAmmoIndex( akAmmo ));
			check( other->TF_CountItemsInSlot( hudSlot, nullptr, 0 ) == items && ammoAfter == reserve && hidden( a ), "a second player cannot take it again" );
		}
		else
			skip( "a second player cannot take it again", "no second living player" );

		check( a->ResetForRound(), "the reset reports a taken armoury" );
		check(( a->pev->effects & EF_NODRAW ) == 0 && a->pev->solid == SOLID_TRIGGER && a->HasItem(), "the reset shows it again and makes it touchable" );
		check(( a->GetAbsOrigin() - home ).Length() < 1.0f, "the reset leaves it at its place" );
		UTIL_SetOrigin( a, home + Vector( 60, 0, 0 ));
		check( !a->ResetForRound() && ( a->GetAbsOrigin() - home ).Length() < 1.0f, "a slid armoury goes home (not counted as taken)" );
		UTIL_Remove( a );
	}

	if( vip )
	{
		RoundTestClearSlot( vip, hudSlot, nullptr, 0 );
		CArmoury *v = make( "4", vip );
		if( v )
		{
			v->ArmouryTouch( vip );
			check( shown( v ) && !v->ResetForRound() && !vip->HasNamedPlayerItem( "weapon_ak47" ), "the VIP takes nothing (not counted)" );
			UTIL_Remove( v );
		}
		else
			check( false, "the VIP takes nothing (not counted)" );
	}
	else
		skip( "the VIP takes nothing (not counted)", "no living VIP in this mode" );

	if( mode && mode->WeaponBanned( taker, awpEntry->weaponId ))
	{
		RoundTestClearSlot( taker, hudSlot, nullptr, 0 );
		CArmoury *b = make( "10", taker );	// the AWP
		if( b )
		{
			b->ArmouryTouch( taker );
			check( shown( b ) && !taker->HasNamedPlayerItem( "weapon_awp" ) && !b->ResetForRound(), "a banned weapon is left (not counted)" );
			UTIL_Remove( b );
		}
		else
			check( false, "a banned weapon is left (not counted)" );
	}
	else
		skip( "a banned weapon is left (not counted)", "the AWP is not banned in this mode" );

	CArmoury *u = make( "9999", taker );	// an item the map filter removes
	check( u == nullptr || ( u->pev->flags & FL_KILLME ) != 0 || !u->ResetForRound(), "an unknown item stays removed" );

	RoundTestRestore( taker, hudSlot, before );
	ALERT( at_console, "TFROUNDTEST map=%s rules=%s mode=%s skipped=%d\n", STRING( gpGlobals->mapname ), g_pGameRules && g_pGameRules->IsMultiplayer() ? "mp" : "sp",
		mode ? tf_game_mode::Name( mode->Kind()) : "none", skipped );
	ALERT( at_console, "tf_test_round: %d passed, %d failed\n", passed, failed );
}

// tf_dev_armouries (P15bi.1): one line per armoury (item, shown, count, home, place) and a summary; the evidence that a taken item comes back at the next round
static void Cmd_Armouries_f( void )
{
	int total = 0, nShown = 0, taken = 0;
	CBaseEntity *e = nullptr;
	while(( e = UTIL_FindEntityByClassname( e, "armoury_entity" )) != nullptr )
	{
		CArmoury *a = static_cast<CArmoury *>( e );
		if( e->pev->flags & FL_KILLME )
			continue;
		total++;
		const bool sh = a->HasItem();
		( sh ? nShown : taken )++;
		const Vector &h = a->Home(), p = a->GetAbsOrigin();
		ALERT( at_console, "TFARMOURY state ent=%d item=%d shown=%d count=%d home=%.0f %.0f %.0f at=%.0f %.0f %.0f\n", a->entindex(), a->Item(), sh ? 1 : 0, a->Count(),
			h.x, h.y, h.z, p.x, p.y, p.z );
	}
	ALERT( at_console, "TFARMOURY summary total=%d shown=%d taken=%d t=%.1f\n", total, nShown, taken, gpGlobals->time );
}

// tf_dev_kill <player index>: kills that player now (a scripted run needs a death at a known time); no frag or death is changed
static void Cmd_DevKill_f( void )
{
	CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( atoi( CMD_ARGV( 1 )));
	if( !p || !p->IsPlayer() || !p->IsAlive())
	{
		ALERT( at_console, "tf_dev_kill: no living player with that index\n" );
		return;
	}
	const float frags = p->pev->frags;
	const int deaths = p->m_iDeaths;
	p->pev->health = 0;
	p->Killed( p->pev, GIB_NEVER );
	p->pev->frags = frags;
	p->m_iDeaths = deaths;
	ALERT( at_console, "TFROUND dev kill player=%d\n", p->entindex());
}
#endif

void RegisterCvars( void )
{
	CVAR_REGISTER( &mp_roundtime_cvar );
	CVAR_REGISTER( &mp_freezetime_cvar );
	CVAR_REGISTER( &tf_rounds_target_cvar );	// P15ax.3
	CVAR_REGISTER( &mp_round_restart_delay_cvar );
	tf_tdm_mode::RegisterCvars();	// P15s
	tf_ffa_mode::RegisterCvars();	// P15y
	tf_vip_mode::RegisterCvars();	// P15ba.1
	tf_hostage_mode::RegisterCvars();	// P15cm.1
#ifdef TF_DEV_TESTS
	g_engfuncs.pfnAddServerCommand( "tf_dev_round_restart", Cmd_RoundRestart_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_breakables", Cmd_Breakables_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_boxes", Cmd_Boxes_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_round_time", Cmd_RoundTime_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_kill", Cmd_DevKill_f );
	g_engfuncs.pfnAddServerCommand( "tf_test_round", Cmd_TestRound_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_armouries", Cmd_Armouries_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_round_when", Cmd_RoundWhen_f );
	tf_team_mode::RegisterDev();	// P15ca.16
#endif
	CVAR_REGISTER( &tf_mode_cvar );
	CVAR_REGISTER( &mp_friendlyfire_cvar );
}

bool SpecialForceModelInstalled( void )
{
	return g_sasInstalled;
}

void NoteSpecialForceModel( bool installed )
{
	g_sasInstalled = installed;
	if( !installed && !g_sasMissingLogged )
	{
		g_sasMissingLogged = true;
		ALERT( at_console, "TFPLAYERMODEL missing path=%s fallback=terror\n", tf_teams::ModelPath( Team::SpecialForce ));
	}
}

const char *Setting( void )
{
	return tf_mode_cvar.string ? tf_mode_cvar.string : "";
}
}

