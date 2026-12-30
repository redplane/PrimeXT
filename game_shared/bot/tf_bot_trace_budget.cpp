/*
tf_bot_trace_budget.cpp - Tactical Force P15ct.1 (R3): see tf_bot_trace_budget.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_trace_budget.h"

namespace tf_bot
{
void TraceBudget::SetBudget( int perSecond )
{
	m_budget = perSecond < 0 ? 0 : perSecond;
}

int TraceBudget::Share( void ) const
{
	const int share = m_budget / ( m_bots > 0 ? m_bots : 1 );
	return share > kMinTraceShare ? share : kMinTraceShare;
}

void TraceBudget::Roll( float now )
{
	if( now - m_start < 1.0f && now >= m_start )
		return;
	if( m_denied > 0 )
	{
		m_pending = true;
		m_pUsed = m_used;
		m_pDenied = m_denied;
		m_pBots = m_bots;
	}
	m_start = now;
	m_used = 0;
	m_denied = 0;
	for( int i = 0; i < kTraceBudgetBots; i++ )
		m_perBot[i] = 0;
}

void TraceBudget::BeginFrame( float now, int livingBots )
{
	Roll( now );
	m_bots = livingBots > 0 ? livingBots : 1;
}

bool TraceBudget::Take( int bot, bool priority )
{
	const int b = bot >= 0 && bot < kTraceBudgetBots ? bot : 0;
	if( m_firstCome ? m_used < m_budget : ( priority || m_perBot[b] < Share()))
	{
		m_perBot[b]++;
		m_used++;
		return true;
	}
	m_denied++;
	return false;
}

bool TraceBudget::WindowClosed( float now, int &usedOut, int &deniedOut, int &botsOut )
{
	Roll( now );
	if( !m_pending )
		return false;
	m_pending = false;
	usedOut = m_pUsed;
	deniedOut = m_pDenied;
	botsOut = m_pBots;
	return true;
}
}
