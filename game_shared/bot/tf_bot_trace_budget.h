/*
tf_bot_trace_budget.h - Tactical Force P15ct.1 (R3): the shared sight-trace budget of the bots (pure, engine-free, compiled into both DLLs)
A budget of traces per second for all bots together, shared fairly: every living bot may take budget / living-bots traces per 1 s window (at least 3), whoever asks first.
A bot's current target gets its trace whatever the share (a priority trace). A refused trace is counted; once per closed window that had a denial the caller logs it.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_bot
{
constexpr int kDefaultTraceBudget = 2000;
constexpr int kPriorityPerThink = 3;		// the target's head, chest and feet: the most a bot asks with priority in one think
constexpr int kMinTraceShare = 3;
constexpr int kTraceBudgetBots = 64;

class TraceBudget
{
public:
	void SetBudget( int perSecond );
	void SetFirstCome( bool on ) { m_firstCome = on; }		// the pre-P15ct.1 rule (first come, first served; the evidence "before")
	void BeginFrame( float now, int livingBots );		// rolls the 1 s window (a window older than 1 s, or a time that went backwards, starts a new one) and sets the bot count
	bool Take( int bot, bool priority );
	int Used( void ) const { return m_used; }
	int Denied( void ) const { return m_denied; }
	int Share( void ) const;
	// true once per closed window that had at least one denial: its used / denied / bots
	bool WindowClosed( float now, int &usedOut, int &deniedOut, int &botsOut );
private:
	void Roll( float now );
	int m_budget = kDefaultTraceBudget, m_bots = 1, m_used = 0, m_denied = 0;
	float m_start = 0.0f;
	int m_perBot[kTraceBudgetBots] = {};
	bool m_pending = false, m_firstCome = false;
	int m_pUsed = 0, m_pDenied = 0, m_pBots = 0;
};
}
