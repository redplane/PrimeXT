/*
tf_bot_tasks.cpp - Tactical Force P15o phase B: the task stack (see tf_bot_tasks.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_tasks.h"

namespace tf_bot
{
float TaskStack::DefaultDesire( TaskId id )
{
	switch( id )
	{
	case TaskId::EscapeFromBomb: return 100.0f;
	case TaskId::AnswerHit: return 97.0f;		// P15bb.2: a bot answers an attack: above Defuse / Retreat, below the bomb escape
	case TaskId::DefuseBomb: return 95.0f;
	case TaskId::PlantBomb: return 89.0f;
	case TaskId::Retreat: return 96.0f;		// P15ba.9: above a fight while hit (90), below the bomb escape (100)
	case TaskId::ThrowGrenade: return 88.0f;	// P15ba.10: above a fight (85), below the plant (89) and a fight while hit (90)
	case TaskId::FightEnemy: return 85.0f;
	case TaskId::FollowShield: return 65.0f;		// P15bb.7: above a hunt (60) and the mission walk, below a fight (85)
	case TaskId::SeekCover: return 75.0f;
	case TaskId::HuntEnemy: return 60.0f;
	case TaskId::PickupItem: return 50.0f;
	case TaskId::Camp: return 40.0f;
	case TaskId::MoveToPosition: return 30.0f;
	case TaskId::DestroyBreakable: return 35.0f;
	case TaskId::Pause: return 5.0f;
	default: return 10.0f;
	}
}

Task TaskStack::Make( TaskId id, int data, float until, bool canContinue )
{
	Task t = { id, DefaultDesire( id ), data, until, canContinue };
	return t;
}

void TaskStack::Reset( void )
{
	m_n = 0;
}

void TaskStack::Remove( TaskId id )
{
	int w = 0;
	for( int i = 0; i < m_n; i++ )
		if( m_t[i].id != id )
			m_t[w++] = m_t[i];
	m_n = w;
}

void TaskStack::Push( const Task &t )
{
	Remove( t.id );
	int w = 0;
	for( int i = 0; i < m_n; i++ )
		if( m_t[i].canContinue || m_t[i].desire >= t.desire )
			m_t[w++] = m_t[i];
	m_n = w;
	if( m_n >= kMax )
	{
		int lowest = 0;
		for( int i = 1; i < m_n; i++ )
			if( m_t[i].desire < m_t[lowest].desire )
				lowest = i;
		for( int i = lowest; i < m_n - 1; i++ )
			m_t[i] = m_t[i + 1];
		m_n--;
	}
	m_t[m_n++] = t;
}

const Task &TaskStack::Current( void ) const
{
	static const Task kNormal = { TaskId::Normal, 10.0f, 0, 0.0f, true };
	int best = -1;
	for( int i = 0; i < m_n; i++ )
		if( best < 0 || m_t[i].desire >= m_t[best].desire )
			best = i;
	return best < 0 ? kNormal : m_t[best];
}

bool TaskStack::Has( TaskId id ) const
{
	for( int i = 0; i < m_n; i++ )
		if( m_t[i].id == id )
			return true;
	return false;
}

void TaskStack::Complete( void )
{
	if( m_n <= 0 )
		return;
	int best = 0;
	for( int i = 1; i < m_n; i++ )
		if( m_t[i].desire >= m_t[best].desire )
			best = i;
	for( int i = best; i < m_n - 1; i++ )
		m_t[i] = m_t[i + 1];
	m_n--;
}
}
