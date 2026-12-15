/*
tf_dropped_items.cpp - dropped items are bounded (Tactical Force P15bd.1), see tf_dropped_items.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_dropped_items.h"
#include <math.h>

namespace tf_dropped_items
{
const char *ReasonName( Reason r )
{
	switch( r )
	{
	case Reason::Expired:   return "expired";
	case Reason::Cap:       return "cap";
	case Reason::LowEdicts: return "low-edicts";
	}
	return "?";
}

bool Counts( const ItemFacts &f )
{
	return f.droppedBox && !f.pendingRemoval && !f.holdsBomb && !f.droppedByVip;
}

bool MayExpire( bool multiplayer, bool holdsBomb, bool droppedByVip )
{
	return multiplayer && !holdsBomb && !droppedByVip;
}

bool OlderThan( const Candidate &a, const Candidate &b )
{
	if( a.dropTime != b.dropTime )
		return a.dropTime < b.dropTime;
	return a.seq < b.seq;
}

int NextSeq( int highestSeqInWorld )
{
	return highestSeqInWorld < 0 ? 1 : highestSeqInWorld + 1;
}

namespace
{
// the indices 0..n-1 sorted oldest first (insertion sort: n is a few hundred at most); returns false when n is too big for the buffer
constexpr int kMaxSort = 4096;
int SortOldestFirst( const Candidate *c, int n, int *idx )
{
	if( n > kMaxSort )
		n = kMaxSort;
	for( int i = 0; i < n; i++ )
	{
		int j = i;
		while( j > 0 && OlderThan( c[i], c[idx[j - 1]] ))
		{
			idx[j] = idx[j - 1];
			j--;
		}
		idx[j] = i;
	}
	return n;
}
}

int ChooseCapRemovals( const Candidate *c, int n, int cap, int *out, int maxOut )
{
	if( cap < 0 || n <= cap || n <= 0 || maxOut <= 0 || !c || !out )
		return 0;
	static thread_local int idx[kMaxSort];
	const int m = SortOldestFirst( c, n, idx );
	int need = n - cap;
	if( need > m )
		need = m;
	if( need > maxOut )
		need = maxOut;
	for( int i = 0; i < need; i++ )
		out[i] = idx[i];
	return need;
}

int MarginEdicts( int maxEdicts )
{
	if( maxEdicts <= 0 )
		return 0;
	return (int)ceilf( kLowEdictMarginFraction * (float)maxEdicts - 0.0001f );
}

int ChooseBackstopRemovals( const Candidate *c, int n, int usedEdicts, int maxEdicts, int pendingFree, int *out, int maxOut )
{
	const int margin = MarginEdicts( maxEdicts );
	int missing = margin - ( maxEdicts - usedEdicts + pendingFree );
	if( missing <= 0 || n <= 0 || maxOut <= 0 || !c || !out )
		return 0;
	static thread_local int idx[kMaxSort];
	const int m = SortOldestFirst( c, n, idx );
	int written = 0;
	for( int i = 0; i < m && written < maxOut && missing > 0; i++ )
	{
		out[written++] = idx[i];
		missing -= c[idx[i]].edicts;
	}
	return written;
}
}
