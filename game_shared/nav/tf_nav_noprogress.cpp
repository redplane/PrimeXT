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
int NoProgressLedger::Report( int from, int to, int reporter, int epoch )
{
	if( from < 0 || to < 0 || reporter < 1 || reporter > 64 )
		return 0;
	const uint64_t bit = 1ull << ( reporter - 1 );
	const uint64_t key = (uint64_t)reporter | ( (uint64_t)( epoch < 0 ? 0 : epoch ) << 8 );
	for( Entry &e : m_e )
		if( e.from == from && e.to == to )
		{
			e.mask |= bit;
			bool seen = false;
			for( uint64_t k : e.keys )
				if( k == key )
					seen = true;
			if( !seen )
				e.keys.push_back( key );
			return (int)e.keys.size();
		}
	m_e.push_back( Entry{ from, to, bit, std::vector<uint64_t>( 1, key ) } );
	return 1;
}

int NoProgressLedger::LinksFailedFrom( int from, int reporter, int epoch, int *out, int maxOut ) const
{
	if( reporter < 1 || reporter > 64 )
		return 0;
	const uint64_t key = (uint64_t)reporter | ( (uint64_t)( epoch < 0 ? 0 : epoch ) << 8 );
	int n = 0;
	for( const Entry &e : m_e )
	{
		if( e.from != from )
			continue;
		for( uint64_t k : e.keys )
			if( k == key )
			{
				if( out && n < maxOut )
					out[n] = e.to;
				n++;
				break;
			}
	}
	return n;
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
