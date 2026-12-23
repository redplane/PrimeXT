/*
tf_nav_noprogress.cpp - Tactical Force P15cg.1: which different bots failed to make progress on a link (engine-free)
Original Tactical Force code.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_nav_noprogress.h"

namespace tf_nav
{
static int PopCount( uint64_t m )
{
	int n = 0;
	for( ; m; m &= m - 1 )
		n++;
	return n;
}

int NoProgressLedger::Report( int from, int to, int reporter )
{
	if( from < 0 || to < 0 || reporter < 1 || reporter > 64 )
		return 0;
	const uint64_t bit = 1ull << ( reporter - 1 );
	for( Entry &e : m_e )
		if( e.from == from && e.to == to )
		{
			e.mask |= bit;
			return PopCount( e.mask );
		}
	m_e.push_back( Entry{ from, to, bit } );
	return 1;
}

int NoProgressLedger::Reporters( int from, int to, int *out, int maxOut ) const
{
	for( const Entry &e : m_e )
		if( e.from == from && e.to == to )
		{
			int n = 0;
			for( int i = 0; i < 64; i++ )
				if( e.mask & ( 1ull << i ))
				{
					if( out && n < maxOut )
						out[n] = i + 1;
					n++;
				}
			return n;
		}
	return 0;
}
}
