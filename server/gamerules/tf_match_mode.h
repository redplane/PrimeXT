/*
tf_match_mode.h - Tactical Force P15y: the round / match tools shared by every mode that plays in phases (bomb defuse, team deathmatch, free-for-all)
CMatchModeBase holds what CTeamModeBase (P15s) kept that is not about teams: the phase fields, the clock, the TFRound message, the mission-result image message,
the map clean-up of a restart, the respawn of the dead and the test build's scripted steps. CTeamModeBase adds the teams on top; CFreeForAllMode (P15y) adds the
single-player scoring and has no teams. Moved here unchanged from tf_team_mode.cpp.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_mode.h"
#include "tf_round_rules.h"
#include "tf_mission_result.h"

class CMatchModeBase : public ITfGameMode
{
public:
	CMatchModeBase();
	~CMatchModeBase() override;
	static CMatchModeBase *Active( void );		// the running phase mode (bomb defuse, team deathmatch or free-for-all), or null

	void InitHUD( CBasePlayer *pl ) override;
	void Think() override;
	int KillMarkEpoch() const override { return m_round; }	// P15ca.6
#ifdef TF_DEV_TESTS
	int DevRoundWinner() const override { return (int)m_winner; }	// P15cl.1
#endif

#ifdef TF_DEV_TESTS
	void DevEndRound( void );			// tf_dev_round_restart: ends the round / match as a draw now (why "dev")
	void DevSetClock( float seconds );		// tf_dev_round_time
	bool DevAddStep( int round, tf_round_rules::Phase phase, float delay, int target, const char *cmd );
#endif

protected:
	using Phase = tf_round_rules::Phase;
	using Winner = tf_round_rules::Winner;

	Phase m_phase = Phase::Idle;
	float m_phaseEnd = 0.0f;	// the end of the freeze, or of the round-end delay
	float m_liveStart = 0.0f;
	float m_liveEnd = 0.0f;		// the round (match) clock runs out
	int m_round = 0;		// the round (match) that is running, or ran last
	Winner m_winner = Winner::None;

	virtual void RoundThink( void ) = 0;
	virtual void EndRoundDev( void ) = 0;		// DevEndRound: the mode's draw
	virtual void RoundBytes( int &b5, int &b6, int &b7 ) const = 0;	// the bytes 5 to 7 of TFRound (team modes: Rebel score, Special Force score, kill limit; free-for-all: top score, top slot, frag limit), each clamped to 0..255 by SendRound
	virtual void SendModeState( CBasePlayer *pl ) {}		// InitHUD: what a late joiner needs besides the round (bomb defuse: the bomb state)

	void SendRound( CBasePlayer *to );
	void SendMission( CBasePlayer *to, tf_mission_result::Result r );
	void CleanUpMapCommon( int &boxes, int &armouries, int &bodies );
	void RespawnDead( CBasePlayer *p );

#ifdef TF_DEV_TESTS
	float m_endStart = 0.0f, m_freezeStart = 0.0f;
#endif

private:
#ifdef TF_DEV_TESTS
	// tf_dev_round_when <round> <freeze|live|ended> <seconds> <host|p2|server> "<command>": a scripted run's steps
	struct DevStep { int round; Phase phase; float delay; int target; char cmd[96]; };	// target: 0 server, 1 player 1 (host), 2 player 2 (P15h)
	DevStep m_steps[64] = {};
	int m_nSteps = 0, m_stepHead = 0;
	void DevPump( void );
#endif
};
