/*
tf_team_mode.h - Tactical Force P15s: the team machinery shared by the two team modes (bomb defuse and team deathmatch)
CTeamModeBase holds what P15c and P15f built inside CBombDefuseMode and that is not bomb specific: the two teams (Rebel, Special Force), their models,
auto-assign, jointeam, team spawns, relationship, friendly fire, the TeamInfo resend, and the round tools (phase fields, TFRound, the mission-result images,
the map clean-up, the respawn of the dead, the test build's scripted steps). A mode derives from it and adds its rules (RoundThink).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_mode.h"
#include "tf_teams.h"
#include "tf_round_rules.h"
#include "tf_mission_result.h"

namespace tf_team_mode
{
const char *LogName( tf_teams::Team t );	// "rebel", "sf", "none"
tf_teams::Team TeamOf( CBaseEntity *e );	// the player team of an entity; Unassigned for a non-player
}
extern cvar_t mp_friendlyfire_cvar;	// P15c Q-C3 (tf_mode.cpp)

class CTeamModeBase : public ITfGameMode
{
public:
	CTeamModeBase();
	~CTeamModeBase() override;
	static CTeamModeBase *Active( void );		// the running team mode (bomb defuse or team deathmatch), or null

	bool HasTeams() const override { return true; }
	int GetTeamIndex( const char *teamName ) override;
	const char *PlayerModelKey( CBasePlayer *pl ) const override;
	const char *PlayerModelPath( CBasePlayer *pl ) const override;
	void AssignTeam( CBasePlayer *pl ) override;
	bool ClientCommand( CBasePlayer *pl, const char *cmd ) override;
	bool RequestTeam( CBasePlayer *pl, int arg, const char *why ) override;
	bool GetPlayerSpawnSpot( CBasePlayer *pl, CBaseEntity *&spot ) override;
	int PlayerRelationship( CBaseEntity *pl, CBaseEntity *target, int defaultAnswer ) override;
	bool FPlayerCanTakeDamage( CBasePlayer *pl, CBaseEntity *attacker, bool defaultAnswer ) override;
	void InitHUD( CBasePlayer *pl ) override;
	void Think() override;
	void ClientDisconnected( CBasePlayer *pl ) override;

#ifdef TF_DEV_TESTS
	void DevEndRound( void );			// tf_dev_round_restart: ends the round / match as a draw now (why "dev")
	void DevSetClock( float seconds );		// tf_dev_round_time
	bool DevAddStep( int round, tf_round_rules::Phase phase, float delay, int target, const char *cmd );
#endif

protected:
	using Phase = tf_round_rules::Phase;
	using Winner = tf_round_rules::Winner;
	using Team = tf_teams::Team;

	Phase m_phase = Phase::Idle;
	float m_phaseEnd = 0.0f;	// the end of the freeze, or of the round-end delay
	float m_liveStart = 0.0f;
	float m_liveEnd = 0.0f;		// the round (match) clock runs out
	int m_round = 0;		// the round (match) that is running, or ran last
	Winner m_winner = Winner::None;
	int m_score[3] = { 0, 0, 0 };	// by tf_teams::Team: bomb defuse = round wins, team deathmatch = team kills
	bool m_joined[33] = {};		// was put on a team since the last check

	virtual void RoundThink( void ) = 0;
	virtual void EndRoundDev( void ) = 0;		// DevEndRound: the mode's draw
	virtual bool TeamDamageExempt( void ) const { return false; }	// bomb defuse: the blast hurts everyone
	virtual int KillLimitByte( void ) const { return 0; }		// the 8th byte of TFRound (team deathmatch: the kill limit)
	virtual void SendModeState( CBasePlayer *pl ) {}		// InitHUD: what a late joiner needs besides the teams and the round (bomb defuse: the bomb state)

	void SendRound( CBasePlayer *to );
	void SendMission( CBasePlayer *to, tf_mission_result::Result r );
	void SendMissionResults( int round, Winner w );	// the P15h image per player + the TFMISSION line
	void CleanUpMapCommon( int &boxes, int &armouries, int &bodies );
	void RespawnDead( CBasePlayer *p );
	int PlayersOnTeams( void );
	void CountTeams( CBasePlayer *except, int counts[3] );
	void ApplyTeam( CBasePlayer *pl, Team team, const char *reason, bool killed );

#ifdef TF_DEV_TESTS
	float m_endStart = 0.0f, m_freezeStart = 0.0f;
#endif

private:
	float m_nextTeamInfo = 0.0f;
	bool m_fallbackLogged[3] = { false, false, false };
	int m_cursor[3] = { 0, 0, 0 };

	CBaseEntity *PickSpot( CBasePlayer *pl, Team team, const char *cls );
	static void SendTeamInfo( CBasePlayer *p, CBasePlayer *to );
	static void SendAllTeamInfo( CBasePlayer *to );

#ifdef TF_DEV_TESTS
	// tf_dev_round_when <round> <freeze|live|ended> <seconds> <host|p2|server> "<command>": a scripted run's steps
	struct DevStep { int round; Phase phase; float delay; int target; char cmd[96]; };	// target: 0 server, 1 player 1 (host), 2 player 2 (P15h)
	DevStep m_steps[64] = {};
	int m_nSteps = 0, m_stepHead = 0;
	void DevPump( void );
#endif
};
