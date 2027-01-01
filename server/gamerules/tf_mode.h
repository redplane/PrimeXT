/*
tf_mode.h - Tactical Force P15b: the game mode strategy behind the rules classes
CGameRules owns one ITfGameMode (created in InstallGameRules). Both CHalfLifeRules (single-player) and CHalfLifeMultiplay
delegate the hooks below to it, so a mode needs no rules class of its own. CClassicMode returns "not handled" from every
hook (today's behaviour); CBombDefuseMode is a skeleton that P15c to P15f fill. The mode is picked once per map load from the
server cvar tf_mode, else from the map-name prefix (game_shared/tf_game_mode.h).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_game_mode.h"
#include "tf_teams.h"
#include "bot/tf_bot_types.h"

class CBasePlayer;
class CBaseEntity;
class CBasePlayerItem;

class ITfGameMode
{
public:
	virtual ~ITfGameMode() {}
	virtual tf_game_mode::Mode Kind() const = 0;
	virtual const char *GetGameDescription() const = 0;
	virtual void OnLevelStart() {}
	virtual void Think() {}
	virtual bool HasTeams() const { return false; }
	virtual void AssignTeam( CBasePlayer *pl ) {}					// P15c: called first in CBasePlayer::Spawn (auto-assign on the first spawn)
	virtual int GetTeamIndex( const char *teamName ) { return -1; }	// P15c: 0 Rebel, 1 Special Force (ScoreInfo sends index + 1 = the CS number); -1 = no team
	virtual const char *PlayerModelKey( CBasePlayer *pl ) const { return nullptr; }	// nullptr = not handled (terror)
	virtual const char *PlayerModelPath( CBasePlayer *pl ) const { return nullptr; }
	virtual bool GetPlayerSpawnSpot( CBasePlayer *pl, CBaseEntity *&spot ) { return false; }
	// P15ct.3: the spawn spot class of a team (the hostage round reverses the two teams' spawns); the default is the team's own class
	virtual const char *SpawnClassFor( tf_teams::Team t ) const { return tf_teams::SpawnClass( t ); }
	virtual bool ClientCommand( CBasePlayer *pl, const char *cmd ) { return false; }
	// P15o: the one path that puts a player on a team, for the jointeam command and for the bots. arg: 0 auto, 1 Rebel, 2 Special Force; why: "command", "bot" ...
	// Returns true when the mode handled it (a mode without teams: false). A "bot" request is silent (no console message).
	virtual bool RequestTeam( CBasePlayer *pl, int arg, const char *why ) { return false; }
	virtual void InitHUD( CBasePlayer *pl );		// sends TFMode
	virtual void PlayerSpawn( CBasePlayer *pl ) {}
	virtual void PlayerKilled( CBasePlayer *victim, entvars_t *killer, entvars_t *inflictor ) {}	// P15cz.1: the inflictor (a knife kill needs it)
	virtual void ClientDisconnected( CBasePlayer *pl ) {}
	virtual bool FPlayerCanRespawn( CBasePlayer *pl, bool defaultAnswer ) { return defaultAnswer; }
	virtual bool FPlayerCanTakeDamage( CBasePlayer *pl, CBaseEntity *attacker, bool defaultAnswer ) { return defaultAnswer; }
	virtual int PlayerRelationship( CBaseEntity *pl, CBaseEntity *target, int defaultAnswer ) { return defaultAnswer; }
	virtual bool CanHavePlayerItem( CBasePlayer *pl, CBasePlayerItem *item, bool defaultAnswer ) { return defaultAnswer; }
	virtual bool AllowsLoadoutChange( const CBasePlayer *pl ) const { return true; }	// P15aq.3 (OQ-B): every mode allows the B loadout change; a later decision is one override
	virtual bool AllowsDrop( const CBasePlayer *pl ) const { return true; }	// P15ba.3: the VIP cannot drop a weapon (TF_DropItem)
	virtual bool AllowsWorldPickup( const CBasePlayer *pl ) const { return true; }	// P15ba.3: the VIP picks nothing up from the ground, a box or an armoury
	virtual bool WeaponBanned( const CBasePlayer *pl, int weaponId ) const { return false; }	// P15ba.4: a VIP round bans shields, sniper rifles and explosive grenades for everyone but the VIP
	virtual bool PickupBanned( const CBasePlayer *pl, int weaponId ) const { return WeaponBanned( pl, weaponId ); }	// P15cq.1 (D1.3): the pick-up verdict; a hostage round lets a Rebel pick up what his loadout bans
	virtual bool StripsAtSpawn( const CBasePlayer *pl ) const { return false; }	// P15ba.3: a bot of this mode that did not keep his weapons starts from nothing (the former VIP bot loses the VIP kit)
	virtual bool SkipSpawnLoadout( CBasePlayer *pl ) { return false; }	// P15f: a survivor of a bomb-defuse round keeps what he carries (no USP top-up at the round restart)
	// P15e: the bomb's three events (P15f turns them into round ends). planter / defuser may be null (an owner-less dev bomb, a disconnected player).
	virtual void OnBombPlanted( CBasePlayer *planter, CBaseEntity *site ) {}
	virtual void OnBombDefused( CBasePlayer *defuser ) {}
	virtual void OnBombExploded() {}
	// P15o phase C: the public facts of the mission (phase, round clock, bomb state and its clock; never a position) for the bots. Default: no mission.
	virtual void GetMissionFacts( tf_bot::MissionFacts &out ) const { out = tf_bot::MissionFacts{ false, tf_bot::Phase::NoMission, 0, 0.0f, 0, 0.0f }; }
	virtual bool KeepsBombSites() const { return false; }	// CBombDefuseMode: true (design 3.5)
	// P15cm.1: hostage rescue (cs_ maps): the hostages and rescue zones of the map stay only in this mode (the map filter asks KeepsHostages), and the three hostage events
	virtual bool KeepsHostages() const { return false; }			// CHostageMode: true
	virtual void OnHostageKilled( CBaseEntity *hostage, CBaseEntity *attacker ) {}	// the hostage died; attacker may be null (the world)
	virtual void OnHostageRescued( CBaseEntity *hostage, CBasePlayer *leader ) {}	// the hostage reached a rescue zone and was removed; leader may be null
	// P15s2: seconds a dropped weapon (weaponbox) stays on the ground; `defaultSeconds` is tf_weapon_staytime (0 = never). Team deathmatch: 15 s. The map armouries and the C4 are not weaponboxes.
	virtual float WeaponStayTime( float defaultSeconds ) const { return defaultSeconds; }
	virtual float CorpseStayTime() const { return -1.0f; }	// P15bm.1: seconds a dead player's body stays after the death; < 0 = until its body-queue slot is reused (today). Team deathmatch and free-for-all: 5 s
	virtual bool IsSpawnProtected( const CBasePlayer *pl ) const { return false; }	// P15s: the team deathmatch protects a respawned player for 3 s (the bots do not target him)
	// P15y: what a death adds to the killer's frags. The multiplayer rules ask it in the three branches of PlayerKilled (self, another player, the world) with the HL answer
	// (-1, IPointsForKill, -1) as `defaultDelta`; `killer` is the killing entity (null when none). Free-for-all: +1 for another player in a live match, otherwise 0.
	// P15ba.1: a living player touches a func_vip_safetyzone (the escape zone). A no-op in every mode until the VIP rules (task 2).
	virtual void OnVipZoneTouch( CBasePlayer *pl ) {}
	// P15ba.2: the VIP of a VIP round (null / 0 in every other mode and in single-player)
	virtual bool IsVip( const CBasePlayer *pl ) const { return false; }
	virtual int VipIndex( void ) const { return 0; }	// the VIP's player index, 0 = none (task 5 sends it)
	virtual int FragDelta( CBasePlayer *victim, CBaseEntity *killer, int defaultDelta ) const { return defaultDelta; }
	// P15ca.6: the kill mark. KillMarkEpoch changes when a new round (match) starts: the next counted kill is a "first kill" again. IsMatchWinningKill: this kill reached the team deathmatch kill limit or the free-for-all frag limit (asked at the end of PlayerKilled, the scores are updated).
	virtual int KillMarkEpoch() const { return 0; }
	virtual bool IsMatchWinningKill( CBasePlayer *killer ) const { return false; }
	// P15cz.1: the Gun game standing of a player: his score (FFA: frags; TDM: his team's kills) and the limit (frag / kill limit); false when the mode has none (or an unassigned TDM player)
	virtual bool GunGameStanding( const CBasePlayer *pl, int &score, int &limit ) const { return false; }
#ifdef TF_DEV_TESTS
	virtual void DevGunGameSetScores( int rebel, int sf ) {}	// P15cz.1: the TDM kill counts of the two teams (tf_test_gungame)
	virtual int DevRoundWinner() const { return -1; }	// P15cl.1: tf_round_rules::Winner of the round that ran last (-1 = no rounds)
#endif
};

namespace tf_mode
{
ITfGameMode *Create( tf_game_mode::Mode m );	// never null (unknown -> Classic)
void RegisterCvars( void );			// tf_mode
const char *Setting( void );			// the cvar string ("" when unset)
bool RoundFrozen( void );			// P15f: the freeze time of a bomb-defuse round is running (players cannot move or fire)
bool SpecialForceModelInstalled( void );	// P15c: models/player/sas/sas.mdl was found and precached
void NoteSpecialForceModel( bool installed );	// ClientPrecache
ITfGameMode *Active( void );			// P15o: the mode of the running game rules, or null before the rules exist
}
