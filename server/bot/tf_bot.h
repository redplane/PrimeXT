/*
tf_bot.h - Tactical Force P15o: CTfBot, the controller of one bot player (phase A: roaming)
A bot is a CBasePlayer edict made by pfnCreateFakeClient; this object decides what its user command says every frame. It is not a CBasePlayer subclass
(no save layout or class factory change). It never reads another entity: its only knowledge is the waypoint graph, its own state and (teammate avoidance)
the positions the radar shows a human of the same team.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "bot/tf_bot_types.h"
#include "bot/tf_bot_profile.h"
#include "nav/tf_nav_follow.h"

class CBasePlayer;

class CTfBot
{
public:
	CTfBot( edict_t *e, tf_bot::Difficulty d, tf_bot::Personality p );

	edict_t *Edict( void ) const { return m_edict; }
	int Index( void ) const { return m_index; }
	tf_bot::Difficulty Difficulty( void ) const { return m_difficulty; }
	tf_bot::Personality Personality( void ) const { return m_personality; }
	const char *TaskName( void ) const;
	int GoalNode( void ) const { return m_goalNode; }

	void Frame( void );					// once per server frame: decide and run the user command
	void OrderGoto( int node );			// test build: walk to this node now (then roam on)
	bool Paused( void ) const { return m_paused; }
	bool Kicking( void ) const { return m_kicking; }
	void SetKicking( void ) { m_kicking = true; }
	void SetPaused( bool p ) { m_paused = p; }
	void SetDuck( bool d ) { m_forceDuck = d; }	// test build: stand or crouch while paused

private:
	enum class Roam : unsigned char { Dead, NeedGoal, Walking, Pausing, Hold };

	CBasePlayer *Player( void ) const;
	void RunDead( CBasePlayer *pl, float dt );
	void RunAlive( CBasePlayer *pl, float dt );
	void RunHold( CBasePlayer *pl, float dt );
	bool PlanTo( CBasePlayer *pl, int goal );
	bool PickGoal( CBasePlayer *pl );
	bool Replan( CBasePlayer *pl );
	void HandleStuck( CBasePlayer *pl, const tf_nav::Steer &s );
	void StepWalk( CBasePlayer *pl, float dt );
	void Send( CBasePlayer *pl, float forward, float side, float up, unsigned short buttons, float dt );
	float Avoid( CBasePlayer *pl, float moveYaw ) const;

	edict_t *m_edict;
	int m_index;
	tf_bot::Difficulty m_difficulty;
	tf_bot::Personality m_personality;
	Roam m_state = Roam::Dead;
	bool m_paused = false;
	bool m_kicking = false;
	bool m_forceDuck = false;
	bool m_pressLogged = false;
	float m_respawnAt = 0.0f;
	float m_pauseUntil = 0.0f;
	float m_retryAt = 0.0f;
	float m_holdTurnAt = 0.0f;
	float m_holdYaw = 0.0f;
	float m_viewYaw = 0.0f, m_viewPitch = 0.0f;
	bool m_viewInit = false;
	int m_goalNode = -1;
	int m_stuckSteps = 0;
	float m_jumpAt = 0.0f;
	float m_strafeUntil = 0.0f, m_strafeDir = 1.0f;
	float m_lastFrameTime = 0.0f;
	tf_nav::PathFollower m_follower;
	tf_nav::EdgeBlacklist m_blacklist;
};
