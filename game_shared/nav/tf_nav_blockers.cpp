/*
tf_nav_blockers.cpp - Tactical Force P14g: waypoint links blocked only by something destroyable (engine-free)
*/
#include "tf_nav_blockers.h"

namespace tf_nav
{
void LinkBlockers::Clear( void ) { m_e.clear(); }

bool LinkBlockers::Set( int from, int slot, Blocker b )
{
	for( Entry &e : m_e )
	{
		if( e.from != from || e.slot != slot )
			continue;
		return e.b.entIndex == b.entIndex && e.b.serial == b.serial;
	}
	Entry n = { from, slot, b };
	m_e.push_back( n );
	return true;
}

bool LinkBlockers::Get( int from, int slot, Blocker &out ) const
{
	for( const Entry &e : m_e )
		if( e.from == from && e.slot == slot )
		{
			out = e.b;
			return true;
		}
	return false;
}

int LinkBlockers::ClearEntity( int entIndex, int serial )
{
	int n = 0;
	for( size_t i = 0; i < m_e.size(); )
	{
		if( m_e[i].b.entIndex == entIndex && m_e[i].b.serial == serial )
		{
			m_e.erase( m_e.begin() + i );
			n++;
		}
		else
			i++;
	}
	return n;
}

bool LinkBlockers::At( int index, int &from, int &slot, Blocker &out ) const
{
	if( index < 0 || index >= (int)m_e.size())
		return false;
	from = m_e[index].from;
	slot = m_e[index].slot;
	out = m_e[index].b;
	return true;
}
}
