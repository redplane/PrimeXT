/*
tf_zombie_mode.cpp - Tactical Force P15ci.1: the Zombie round mode
Two sides, Human and Zombie, on the two player team numbers (Zombie 1 = the Rebel slot, Human 2 = the Special Force slot): every team-aware system (relationship, damage, radar, name tags,
scoreboard, spectating, bots) keeps working. The team a human joins is his look (CBasePlayer::m_tfLookTeam: Rebel or Special Force): it gives his model and his spawn points. Every round every
player on a side starts as a human; the round has no freeze time and no mission (no C4, no VIP, the sites and the zone do nothing); no shield is carried. This task has no zombies yet, so the
clock decides: the Humans win. See TACTICAL_FORCE.md "Zombie game play (P15ci)".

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
#include "enginecallback.h"
#include "user_messages.h"
#include "tf_zombie_mode.h"
#include "tf_team_round_mode.h"
#include "tf_map_reset.h"
#include "tf_round_rules.h"
#include "tf_zombie_rules.h"
#include "tf_zombie_server.h"
#include "tf_zombie_type_server.h"
#include "tf_survivor_rules.h"
#include "tf_nemesis_rules.h"
#include "bot/tf_bot_chat_server.h"
#include "tf_team_choice.h"
#include "tf_spawn_pick.h"
#include "tf_spawn_file_server.h"
#include "weapons/tf_weapon_registry.h"
#include "tf_mission_result.h"
#include <math.h>
#include <string.h>
#include <stdio.h>

namespace
{
const char *LookLogName( tf_teams::Team t )
{
	return t == tf_teams::Team::Rebel ? "rebel" : ( t == tf_teams::Team::SpecialForce ? "sf" : "none" );
}
}

class CZombieMode : public CTeamRoundModeBase
{
public:
	tf_game_mode::Mode Kind() const override { return tf_game_mode::Mode::Zombie; }
	const char *GetGameDescription() const override { return tf_zombie_server::GameDescription(); }

	// no mission (the bots' mission code needs bomb sites), but the real phase, round and clock: the bots respect the restart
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

	// D1.7: a human joins the Human side; the team he asked for (or the smaller look) is his look
	void AssignTeam( CBasePlayer *pl ) override
	{
		if( !pl || pl->m_tfTeam != Team::Unassigned )
			return;
		int counts[3] = { 0, 0, 0 };
		CountLooks( pl, counts );
		const bool human = !FBitSet( pl->pev->flags, FL_FAKECLIENT );
		const char *raw = human ? g_engfuncs.pfnInfoKeyValue( g_engfuncs.pfnGetInfoKeyBuffer( pl->edict()), tf_team_choice::kUserInfoKey ) : nullptr;
		const tf_team_choice::Choice pref = tf_team_choice::FromUserInfo( raw );
		Team look = tf_teams::AutoAssign( counts[1], counts[2] );
		const char *why = "auto";
		if( pref == tf_team_choice::Choice::Rebel ) { look = Team::Rebel; why = "choice"; }
		else if( pref == tf_team_choice::Choice::SpecialForce ) { look = Team::SpecialForce; why = "choice"; }
		pl->m_tfLookTeam = look;
		ALERT( at_console, "TFZOMBIE assign player=%d look=%s why=%s\n", pl->entindex(), LookLogName( look ), why );
		ApplyTeam( pl, (Team)tf_zombie_rules::kHumanTeam, why, false );
		if( pl->entindex() > 0 && pl->entindex() < 33 )
			m_joined[pl->entindex()] = true;	// a late joiner is looked at in the next Think
	}

	// the body of jointeam, shared with the bots: arg 0 auto (the smaller look), 1 Rebel look, 2 Special Force look
	bool RequestTeam( CBasePlayer *pl, int arg, const char *why ) override
	{
		if( !pl )
			return false;
		const bool quiet = why && !strcmp( why, "bot" );
		Team look = arg == 1 ? Team::Rebel : ( arg == 2 ? Team::SpecialForce : Team::Unassigned );
		if( look == Team::Unassigned )
		{
			int counts[3] = { 0, 0, 0 };
			CountLooks( pl, counts );
			look = tf_teams::AutoAssign( counts[1], counts[2] );
		}
		const Team side = pl->m_tfTeam == (Team)tf_zombie_rules::kZombieTeam ? pl->m_tfTeam : (Team)tf_zombie_rules::kHumanTeam;
		if( look == pl->m_tfLookTeam && side == pl->m_tfTeam )
		{
			if( !quiet )
				ClientPrint( pl->pev, HUD_PRINTCONSOLE, UTIL_VarArgs( "jointeam: already looking like a %s\n", tf_teams::DisplayName( look )));
			return true;
		}
		const bool first = pl->m_tfTeam == Team::Unassigned;
		const bool alive = pl->IsAlive();
		const float frags = pl->pev->frags;
		const int deaths = pl->m_iDeaths;
		if( alive && !first )
		{
			pl->pev->health = 0;
			pl->Killed( pl->pev, GIB_NEVER );
			pl->pev->frags = frags;		// a look change is not a suicide
			pl->m_iDeaths = deaths;
		}
		pl->m_tfLookTeam = look;
		ALERT( at_console, "TFZOMBIE look player=%d look=%s reason=%s\n", pl->entindex(), LookLogName( look ), why ? why : "command" );
		ApplyTeam( pl, side, why ? why : "command", alive );
		if( first && pl->entindex() > 0 && pl->entindex() < 33 )
			m_joined[pl->entindex()] = true;	// like AssignTeam: a late joiner is looked at in the next Think
		return true;
	}

	// D1.7: a human wears the model of his look; P15ci.2 (D2.1): a zombie wears the class's model when it is installed (else his look)
	const char *PlayerModelKey( CBasePlayer *pl ) const override
	{
		if( const tf_zombie_class::Def *z = tf_zombie_server::ClassOf( pl ))
			if( tf_zombie_server::PlayerModelInstalled())
				return z->modelKey;
		const Team look = LookOf( pl );
		return ( look == Team::SpecialForce && tf_mode::SpecialForceModelInstalled()) ? tf_teams::ModelKey( Team::SpecialForce ) : nullptr;
	}
	const char *PlayerModelPath( CBasePlayer *pl ) const override
	{
		if( tf_zombie_server::ClassOf( pl ) && tf_zombie_server::PlayerModelInstalled())
			return tf_zombie_server::PlayerModelPath();
		const Team look = LookOf( pl );
		return ( look == Team::SpecialForce && tf_mode::SpecialForceModelInstalled()) ? tf_teams::ModelPath( Team::SpecialForce ) : nullptr;
	}

	// D2.8 (Z21): a zombie takes nothing from the world (armouries, weapon boxes, ammo, armour, a dropped C4), carries only his hand and cannot change his loadout
	bool AllowsWorldPickup( const CBasePlayer *pl ) const override { return !tf_zombie_server::IsZombie( pl ); }
	bool AllowsLoadoutChange( const CBasePlayer *pl ) const override { return !tf_zombie_server::IsZombie( pl ); }

	// D2.3 / D2.9: the side change in place (TeamInfo and ScoreInfo go to every client)
	void MoveToSide( CBasePlayer *pl, Team side, const char *why )
	{
		ApplyTeam( pl, side, why ? why : "zombie", false );
	}

	// D1.7 (Z9, replaced by P15ci.7 where the map has a CSDM spawn file): every player spawns on the spawn points of his look team (Rebel: info_player_deathmatch, Special Force: info_player_start), the other class when the map has none
	bool GetPlayerSpawnSpot( CBasePlayer *pl, CBaseEntity *&spot ) override
	{
		if( !pl || pl->m_tfTeam == Team::Unassigned )
			return false;
		if( CBaseEntity *fp = tf_spawn_file_server::Pick( pl, false ))	// P15ci.7: a random point of the map's CSDM spawn file, any team column (as team deathmatch); no file: the look team's spawns below
		{
			spot = fp;
			ALERT( at_aiconsole, "TFZOMBIE spawn player=%d side=%s file point origin=(%.0f %.0f %.0f)\n", pl->entindex(), tf_zombie_rules::SideName( (int)pl->m_tfTeam ), fp->GetAbsOrigin().x, fp->GetAbsOrigin().y, fp->GetAbsOrigin().z );
			return true;
		}
		const Team look = LookOf( pl );
		const Team other = look == Team::Rebel ? Team::SpecialForce : Team::Rebel;
		spot = PickSpot( pl, look, tf_teams::SpawnClass( look ));
		if( !spot )
		{
			spot = PickSpot( pl, look, tf_teams::SpawnClass( other ));
			if( spot && !m_spawnFallbackLogged[(int)look] )
			{
				m_spawnFallbackLogged[(int)look] = true;
				ALERT( at_console, "TFZOMBIE spawn fallback look=%s class=%s\n", LookLogName( look ), tf_teams::SpawnClass( other ));
			}
		}
		if( spot )
			ALERT( at_aiconsole, "TFZOMBIE spawn player=%d side=%s look=%s class=%s origin=(%.0f %.0f %.0f)\n", pl->entindex(), tf_zombie_rules::SideName( (int)pl->m_tfTeam ), LookLogName( look ),
				STRING( spot->pev->classname ), spot->GetAbsOrigin().x, spot->GetAbsOrigin().y, spot->GetAbsOrigin().z );
		return spot != nullptr;
	}

	// Z25: nobody carries a shield in a Zombie match (the base rule is the Ghost one: false outside a Ghost match)
	bool WeaponBanned( const CBasePlayer *pl, int weaponId ) const override
	{
		if( CTeamRoundModeBase::WeaponBanned( pl, weaponId ) || tf_zombie_server::WeaponBanned( pl, weaponId ))	// P15ci.2 (D2.8): a zombie carries melee only
			return true;
		const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindById( weaponId );
		return we && we->weaponClass == tf_weapon_registry::WeaponClass::Shield;
	}

	// D3.6 (Z17, Z18): the same side never hurts itself (whatever mp_friendlyfire), a human hurts a zombie with anything (bullets, the knife, every grenade), a zombie hurts a human only through the
	// infection (OnMeleeHit); the world, the falls and the NPCs keep the default answer
	bool FPlayerCanTakeDamage( CBasePlayer *pl, CBaseEntity *attacker, bool defaultAnswer ) override
	{
		if( !defaultAnswer || !pl || !attacker || !attacker->IsPlayer())
			return defaultAnswer;
		const bool ok = tf_survivor_rules::SidesMayHurt( tf_zombie_server::RoundKind(), (int)static_cast<CBasePlayer *>( attacker )->m_tfTeam, (int)pl->m_tfTeam, attacker == pl );	// P15cr.4: in a Survivor round a zombie's hand hurts a survivor
		if( !ok )
			ALERT( at_aiconsole, "TFZOMBIE damage blocked attacker=%d victim=%d side=%s\n", attacker->entindex(), pl->entindex(), tf_zombie_rules::SideName( (int)pl->m_tfTeam ));
		return ok;
	}

	// the late joiners (Z8): a player who joins before the first zombies are picked (the countdown, or the wait for players) spawns as a human, later he waits for the next round
	bool JoinsLateRound( float secondsIntoLive ) const override
	{
		return m_roundActive && m_zphase != tf_zombie_rules::ZPhase::Live;
	}

	void CheckRound( void ) { CheckRoundNow(); }
	bool LivePhaseNow( void ) const { return m_phase == Phase::Live; }

protected:
	const char *SideName( Team t ) const override
	{
		const char *n = tf_zombie_rules::SideName( (int)t );
		return n[0] ? n : tf_teams::DisplayName( t );
	}

	// Z5: no freeze time (mp_freezetime is left alone)
	float FreezeSeconds( void ) const override { return 0.0f; }

	tf_round_rules::Decision DecideRound( const tf_round_rules::Counts &c, bool clockExpired ) override
	{
		// the Zombie side is the Rebel slot, the Human side the Special Force slot; `selected` = the first zombies were picked (P15ci.3)
		const tf_zombie_rules::ZombieCounts z = { c.sf, c.sfAlive, c.rebels, c.rebelsAlive, m_roundActive && m_zphase == tf_zombie_rules::ZPhase::Live };
		if( m_kind == tf_zombie_type::RoundKind::Survivor )
			return tf_survivor_rules::Decide( z, clockExpired );	// P15cr.4
		if( m_kind == tf_zombie_type::RoundKind::Nemesis )
			return tf_nemesis_rules::Decide( z, clockExpired );	// P15cs.1
		return tf_zombie_rules::DecideZombie( z, clockExpired );
	}
	const char *MatchKind( void ) const override { return "zombie"; }

	// every player on a side starts the round as a human (P15ci.2 adds Humanize: a zombie's state goes)
	void OnRoundPlayer( CBasePlayer *p ) override
	{
		tf_zombie_server::Humanize( p, "round" );	// P15ci.2: a zombie is a human again (side, class, key, look model); the respawn gives the loadout
	}

	// P15ci.3: a new round: the last round's first zombies are remembered (they are skipped when the others suffice), the round state is cleared
	void OnRoundReset( void ) override
	{
		m_roundActive = false;
		m_zphase = tf_zombie_rules::ZPhase::Countdown;
		if( m_nCurFirst > 0 )
		{
			memcpy( m_prevFirst, m_curFirst, sizeof( m_prevFirst ));
			m_nPrevFirst = m_nCurFirst;
			m_nCurFirst = 0;
		}
		if( m_nCurSurv > 0 )	// P15cr.4: the last Survivor round's survivors are skipped by the next pick while enough others remain
		{
			memcpy( m_prevSurv, m_curSurv, sizeof( m_prevSurv ));
			m_nPrevSurv = m_nCurSurv;
			m_nCurSurv = 0;
		}
		if( m_nCurNem > 0 )	// P15cs.1: the last Nemesis round's nemeses are skipped by the next pick while enough others remain
		{
			memcpy( m_prevNem, m_curNem, sizeof( m_prevNem ));
			m_nPrevNem = m_nCurNem;
			m_nCurNem = 0;
		}
		m_kind = tf_zombie_type_server::NextRoundKind( m_round );	// P15cr.4 (D4.2): Classic, Survivor, or the Mix roll of this round
		tf_zombie_server::SetRound( false, m_zphase, 0 );
		tf_zombie_server::BeginRound( m_kind );
	}

	// D3.1: the round is Live: the countdown of the first 20 s of the round clock starts (Z5: the clock includes it)
	void OnRoundLive( void ) override
	{
		m_roundActive = true;
		m_zphase = tf_zombie_rules::ZPhase::Countdown;
		m_lastSecond = -1;
		m_waitLogged = false;
		m_countdownEnd = m_liveStart + CountdownSeconds();
		ALERT( at_console, "TFZOMBIE countdown start round=%d seconds=%.0f\n", m_round, m_countdownEnd - m_liveStart );
		OnRoundTick();
	}

	// D3.1 - D3.3: the countdown (a sound per whole second from 10), then the selection of the first zombies; fewer than 2 living players wait (Z11)
	void OnRoundTick( void ) override
	{
		if( !m_roundActive )
			return;
		const float now = gpGlobals->time;
		if( m_zphase == tf_zombie_rules::ZPhase::Countdown && now < m_countdownEnd )
		{
			const int left = (int)ceilf( m_countdownEnd - now - 0.001f );
			if( left != m_lastSecond )
			{
				m_lastSecond = left;
				if( left <= tf_zombie_rules::kCountdownSoundFrom )
					tf_zombie_server::PlayCountdown( left );
				else
					ALERT( at_console, "TFZOMBIE countdown n=%d sound=none\n", left );
			}
			tf_zombie_server::SetRound( true, m_zphase, left );
			return;
		}
		if( m_zphase == tf_zombie_rules::ZPhase::Live )
		{
			tf_zombie_server::SetRound( true, m_zphase, 0 );
			return;
		}
		// the countdown is over: the selection among the living humans (humans and bots alike)
		int candidates[33], n = 0;
		for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
#ifdef TF_DEV_TESTS
			if( p && p->IsPlayer() && !( p->pev->flags & FL_FAKECLIENT ) && m_kind == tf_zombie_type::RoundKind::Nemesis && CVAR_GET_FLOAT( "tf_dev_nemesis_hostout" ) > 0.0f && p->IsAlive() && !( p->m_afPhysicsFlags & PFLAG_OBSERVER ))
			{
				p->pev->flags &= ~FL_GODMODE;	// P15cs.4 evidence: the host sits the round out (dies, then spectates like a late joiner), bots only play
				p->TakeDamage( VARS( INDEXENT( 0 )), VARS( INDEXENT( 0 )), 100000.0f, DMG_GENERIC );
			}
#endif
			if( p && p->IsPlayer() && m_inRound[i] && p->IsAlive() && !( p->m_afPhysicsFlags & PFLAG_OBSERVER ) && tf_zombie_server::IsHuman( p ))
				candidates[n++] = i;
		}
		if( n < tf_zombie_rules::kMinPlayersToStart )
		{
			if( !m_waitLogged )
				ALERT( at_console, "TFZOMBIE waiting living=%d need=%d\n", n, tf_zombie_rules::kMinPlayersToStart );
			m_waitLogged = true;
			m_zphase = tf_zombie_rules::ZPhase::Waiting;
			tf_zombie_server::SetRound( true, m_zphase, 0 );
			return;
		}
		int forced = 0;
		if( m_kind == tf_zombie_type::RoundKind::Nemesis )	// P15cs.1 (D1.5): a few nemeses are picked, everybody else stays human
		{
#ifdef TF_DEV_TESTS
			forced = (int)CVAR_GET_FLOAT( "tf_dev_nemesis_pick" );
#endif
			m_nCurNem = tf_zombie_server::SelectNemeses( candidates, n, m_prevNem, m_nPrevNem, m_curNem, 4, forced );
#ifdef TF_DEV_TESTS
			if( const char *cmd = CVAR_GET_STRING( "tf_dev_nemesis_cmd" ); cmd && cmd[0] )	// evidence runs: this console text runs at the pick
				SERVER_COMMAND( UTIL_VarArgs( "%s\n", cmd ));
#endif
		}
		else if( m_kind == tf_zombie_type::RoundKind::Survivor )	// P15cr.4 (D4.3): a few survivors stay humans, everybody else becomes a zombie
		{
#ifdef TF_DEV_TESTS
			forced = (int)CVAR_GET_FLOAT( "tf_dev_survivor_pick" );
#endif
			m_nCurSurv = tf_zombie_server::SelectSurvivors( candidates, n, m_prevSurv, m_nPrevSurv, m_curSurv, 4, forced );
#ifdef TF_DEV_TESTS
			if( const char *cmd = CVAR_GET_STRING( "tf_dev_survivor_cmd" ); cmd && cmd[0] )	// evidence runs: this console text runs at the pick
				SERVER_COMMAND( UTIL_VarArgs( "%s\n", cmd ));
#endif
		}
		else
		{
#ifdef TF_DEV_TESTS
		forced = (int)CVAR_GET_FLOAT( "tf_dev_zombie_pick" );
#endif
		m_nCurFirst = tf_zombie_server::SelectFirstZombies( candidates, n, m_prevFirst, m_nPrevFirst, m_curFirst, 4, forced );
		}
		m_zphase = tf_zombie_rules::ZPhase::Live;
		tf_zombie_server::SetRound( true, m_zphase, 0 );
		tf_zombie_server::PlayAppear();
	}

	// D3.7: the winning side's sound (everybody hears it) and the log line; the winner image goes in SendMissionResults
	void OnRoundEnded( const tf_round_rules::Decision &d ) override
	{
		const bool zombies = d.winner == tf_round_rules::Winner::Rebel;
		ALERT( at_console, "TFZOMBIE round-end winner=%s why=%s kind=%s\n", d.winner == tf_round_rules::Winner::SpecialForce ? "human" : ( zombies ? "zombie" : "draw" ), tf_round_rules::WhyName( d.why ), tf_zombie_type::RoundKindWord( m_kind ));
		if( d.winner == tf_round_rules::Winner::Rebel || d.winner == tf_round_rules::Winner::SpecialForce )
			tf_zombie_server::PlayWin( zombies );
		tf_zombie_server::EndNemesisSprints( "round-end" );	// P15cs.2: a sprint running at the round end stops, the gravity is normal again
		m_roundActive = false;
		tf_zombie_server::SetRound( false, m_zphase, 0 );
	}

	// Z34: the winning side's image (zombie_win / human_win) to every human client, whatever his side; a draw shows none
	void SendMissionResults( int round, Winner w ) override
	{
		if( w != Winner::Rebel && w != Winner::SpecialForce )
			return;
		tf_bot_chat_server::OnRoundResult( w == Winner::Rebel ? (int)Team::Rebel : (int)Team::SpecialForce );	// P15co.5: human-side bots react; zombie-side bots say nothing here
		const tf_mission_result::Result r = w == Winner::Rebel ? tf_mission_result::Result::ZombieWin : tf_mission_result::Result::HumanWin;
		int sent = 0;
		for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !p || !p->IsPlayer() || ( p->pev->flags & FL_FAKECLIENT ))
				continue;
			SendMission( p, r );
			sent++;
		}
		ALERT( at_console, "TFMISSION round=%d winner=%s image=%s sent=%d\n", round, w == Winner::Rebel ? "zombie" : "human", w == Winner::Rebel ? "zombie_win" : "human_win", sent );
	}

private:
	bool m_spawnFallbackLogged[3] = { false, false, false };
	// P15ci.3: the round's own state
	bool m_roundActive = false, m_waitLogged = false;
	tf_zombie_rules::ZPhase m_zphase = tf_zombie_rules::ZPhase::Countdown;
	float m_countdownEnd = 0.0f;
	int m_lastSecond = -1;
	int m_curFirst[4] = { 0, 0, 0, 0 }, m_prevFirst[4] = { 0, 0, 0, 0 }, m_nCurFirst = 0, m_nPrevFirst = 0;
	// P15cr.4: the kind of this round and the survivors of this and the last round
	tf_zombie_type::RoundKind m_kind = tf_zombie_type::RoundKind::Classic;
	int m_curSurv[4] = { 0, 0, 0, 0 }, m_prevSurv[4] = { 0, 0, 0, 0 }, m_nCurSurv = 0, m_nPrevSurv = 0;
	int m_curNem[4] = { 0, 0, 0, 0 }, m_prevNem[4] = { 0, 0, 0, 0 }, m_nCurNem = 0, m_nPrevNem = 0;	// P15cs.1: the nemeses of this and the last Nemesis round

	static float CountdownSeconds( void )
	{
#ifdef TF_DEV_TESTS
		const float dev = CVAR_GET_FLOAT( "tf_dev_zombie_countdown" );
		if( dev > 0.0f )
			return dev;
#endif
		return (float)tf_zombie_rules::kCountdownSeconds;
	}

	// the look of a player: his chosen one, else (not chosen yet) the Rebel look
	static Team LookOf( const CBasePlayer *pl )
	{
		return ( pl && pl->m_tfLookTeam != Team::Unassigned ) ? pl->m_tfLookTeam : Team::Rebel;
	}

	// the players of each look (the player `except` not counted: he is being assigned)
	void CountLooks( CBasePlayer *except, int counts[3] ) const
	{
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !p || p == except || !p->IsPlayer() || p->m_tfTeam == Team::Unassigned )
				continue;
			const int t = (int)p->m_tfLookTeam;
			if( t >= 1 && t <= 2 )
				counts[t]++;
		}
	}
};

namespace tf_zombie_mode
{
ITfGameMode *Create( void )
{
	return new CZombieMode;
}

bool CheckRound( void )
{
	CZombieMode *m = dynamic_cast<CZombieMode *>( tf_mode::Active());
	if( !m )
		return false;
	m->CheckRound();
	return true;
}

bool LivePhase( void )
{
	CZombieMode *m = dynamic_cast<CZombieMode *>( tf_mode::Active());
	return m && m->LivePhaseNow();
}

bool MoveToSide( CBasePlayer *pl, int team, const char *why )
{
	CZombieMode *m = dynamic_cast<CZombieMode *>( tf_mode::Active());
	if( !m || !pl || ( team != tf_zombie_rules::kZombieTeam && team != tf_zombie_rules::kHumanTeam ))
		return false;
	m->MoveToSide( pl, (tf_teams::Team)team, why );
	return true;
}
}
