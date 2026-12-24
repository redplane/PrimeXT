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
#include "tf_team_choice.h"
#include "tf_spawn_pick.h"
#include "tf_spawn_file_server.h"
#include "weapons/tf_weapon_registry.h"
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
		// the Zombie side is the Rebel slot, the Human side the Special Force slot; nobody is a zombie before P15ci.2, so `selected` stays false
		const tf_zombie_rules::ZombieCounts z = { c.sf, c.sfAlive, c.rebels, c.rebelsAlive, false };
		return tf_zombie_rules::DecideZombie( z, clockExpired );
	}
	const char *MatchKind( void ) const override { return "zombie"; }

	// every player on a side starts the round as a human (P15ci.2 adds Humanize: a zombie's state goes)
	void OnRoundPlayer( CBasePlayer *p ) override
	{
		tf_zombie_server::Humanize( p, "round" );	// P15ci.2: a zombie is a human again (side, class, key, look model); the respawn gives the loadout
	}

	void OnRoundEnded( const tf_round_rules::Decision &d ) override
	{
		ALERT( at_console, "TFZOMBIE round-end winner=%s why=%s\n", d.winner == tf_round_rules::Winner::SpecialForce ? "human" : ( d.winner == tf_round_rules::Winner::Rebel ? "zombie" : "draw" ),
			tf_round_rules::WhyName( d.why ));
	}

private:
	bool m_spawnFallbackLogged[3] = { false, false, false };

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

bool MoveToSide( CBasePlayer *pl, int team, const char *why )
{
	CZombieMode *m = dynamic_cast<CZombieMode *>( tf_mode::Active());
	if( !m || !pl || ( team != tf_zombie_rules::kZombieTeam && team != tf_zombie_rules::kHumanTeam ))
		return false;
	m->MoveToSide( pl, (tf_teams::Team)team, why );
	return true;
}
}
