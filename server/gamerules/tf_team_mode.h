/*
tf_team_mode.h - Tactical Force P15s: the team machinery shared by the two team modes (bomb defuse and team deathmatch)
CTeamModeBase holds what P15c and P15f built inside CBombDefuseMode and that is not bomb specific: the two teams (Rebel, Special Force), their models,
auto-assign, jointeam, team spawns, relationship, friendly fire, the TeamInfo resend. The round tools (phase fields, TFRound, the mission-result images, the map clean-up, the respawn of
the dead, the test build's scripted steps) are in CMatchModeBase (tf_match_mode.h, P15y), which it derives from. A mode derives from it and adds its rules (RoundThink).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_match_mode.h"
#include "tf_teams.h"

namespace tf_team_mode
{
const char *LogName( tf_teams::Team t );	// "rebel", "sf", "none"
#ifdef TF_DEV_TESTS
void RegisterDev( void );	// P15ca.16: tf_dev_team_change, tf_test_teamchoice
#endif
tf_teams::Team TeamOf( CBaseEntity *e );	// the player team of an entity; Unassigned for a non-player
}
extern cvar_t mp_friendlyfire_cvar;	// P15c Q-C3 (tf_mode.cpp)

class CTeamModeBase : public CMatchModeBase
{
public:
	CTeamModeBase();
	~CTeamModeBase() override;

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

protected:
	using Team = tf_teams::Team;

	int m_score[3] = { 0, 0, 0 };	// by tf_teams::Team: bomb defuse = round wins, team deathmatch = team kills
	bool m_joined[33] = {};		// was put on a team since the last check

	virtual const char *SideName( Team t ) const { return tf_teams::DisplayName( t ); }	// P15ci.1: the name written to m_szTeamName and the TeamInfo message (a Zombie match: Human / Zombie)
	virtual bool TeamDamageExempt( void ) const { return false; }	// bomb defuse: the blast hurts everyone
	virtual int KillLimitByte( void ) const { return 0; }		// the 8th byte of TFRound (team deathmatch: the kill limit)
	void RoundBytes( int &b5, int &b6, int &b7 ) const override;	// Rebel score, Special Force score, KillLimitByte()

	virtual void SendMissionResults( int round, Winner w );	// the P15h image per player + the TFMISSION line (P15ci.3: virtual, the Zombie round shows the winning side to everybody)
	int PlayersOnTeams( void );
	void CountTeams( CBasePlayer *except, int counts[3] );
	void ApplyTeam( CBasePlayer *pl, Team team, const char *reason, bool killed );
	virtual int SpotStart( Team team, int count, int cursor ) { return cursor; }	// P15ct.3: where the spot search starts (round robin; the hostage round starts a Rebel at a random spot)
	CBaseEntity *PickSpot( CBasePlayer *pl, Team team, const char *cls );	// a free spot of the class (P15ci.1: protected, the Zombie mode picks by the look team)

private:
	float m_nextTeamInfo = 0.0f;
	bool m_fallbackLogged[3] = { false, false, false };
	int m_cursor[3] = { 0, 0, 0 };

	static void SendTeamInfo( CBasePlayer *p, CBasePlayer *to );
	static void SendAllTeamInfo( CBasePlayer *to );
};
