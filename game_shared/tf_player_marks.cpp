/*
tf_player_marks.cpp - Tactical Force P15cg.1: the pure rules of the player marks and the DEAD tag (see tf_player_marks.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_player_marks.h"
#include "tf_score_panel.h"
#include <string.h>

namespace tf_player_marks
{
bool Applies( tf_game_mode::Mode mode, bool multiplayer )
{
	return multiplayer && tf_game_mode::HasTeams( mode );
}

bool SubjectOf( int team, bool connected )
{
	return connected && ( team == 1 || team == 2 );
}

bool AliveOf( bool isAlive, bool spectating, int iuser1 )
{
	return isAlive && !spectating && iuser1 == 0;
}

bool Same( const List &a, const List &b )
{
	if( a.n != b.n ) return false;
	for( int i = 0; i < a.n; i++ )
		if( a.e[i].index != b.e[i].index || a.e[i].team != b.e[i].team || a.e[i].alive != b.e[i].alive ) return false;
	return true;
}

int Encode( const List &l, unsigned char *out, int outSize )
{
	if( !out || outSize < 1 ) return 0;
	int n = l.n < 0 ? 0 : ( l.n > kMaxSubjects ? kMaxSubjects : l.n );
	const int fit = ( outSize - 1 ) / 2;
	if( n > fit ) n = fit;
	out[0] = (unsigned char)n;
	for( int i = 0; i < n; i++ )
	{
		out[1 + 2 * i] = l.e[i].index;
		out[2 + 2 * i] = (unsigned char)( ( l.e[i].team & kTeamMask ) | ( l.e[i].alive ? kAliveBit : 0 ));
	}
	return 1 + 2 * n;
}

bool Decode( const unsigned char *in, int size, List &out )
{
	out.n = 0;
	if( !in || size < 1 ) return false;
	const int n = in[0];
	if( n > kMaxSubjects || size < 1 + 2 * n ) return false;
	bool seen[kMaxSubjects + 1];
	memset( seen, 0, sizeof( seen ));
	List tmp;
	tmp.n = 0;
	for( int i = 0; i < n; i++ )
	{
		const int index = in[1 + 2 * i], flags = in[2 + 2 * i];
		const int team = flags & kTeamMask;
		if( index < 1 || index > kMaxSubjects || seen[index] || ( team != 1 && team != 2 )) return false;
		seen[index] = true;
		Entry &e = tmp.e[tmp.n++];
		e.index = (unsigned char)index;
		e.team = (unsigned char)team;
		e.alive = ( flags & kAliveBit ) != 0;
	}
	out = tmp;
	return true;
}

void ResetPlaces( Places &p )
{
	memset( &p, 0, sizeof( p ));
}

void UpdatePlace( Places &p, int index, int team, bool connected )
{
	if( index < 1 || index > kMaxSubjects ) return;
	if( !SubjectOf( team, connected ))
	{
		p.team[index] = 0;
		p.seq[index] = 0;
		return;
	}
	if( p.team[index] == team ) return;
	p.team[index] = (unsigned char)team;
	p.seq[index] = p.next++;
}

int PlaceOrder( const Places &p, int team, unsigned char *outIndexes, int max )
{
	int n = 0;
	for( int i = 1; i <= kMaxSubjects && n < max; i++ )
	{
		if( p.team[i] != team ) continue;
		int at = n++;	// insertion sort by seq: the gap after a leave closes by itself
		while( at > 0 && p.seq[outIndexes[at - 1]] > p.seq[i] ) { outIndexes[at] = outIndexes[at - 1]; at--; }
		outIndexes[at] = (unsigned char)i;
	}
	return n;
}

void Split( const List &l, Side &sf, Side &rebel )
{
	sf.n = sf.alive = rebel.n = rebel.alive = 0;
	for( int i = 0; i < l.n; i++ )
	{
		Side &s = l.e[i].team == 2 ? sf : rebel;
		s.e[s.n++] = l.e[i];
		if( l.e[i].alive ) s.alive++;
	}
}

int Rows( int count )
{
	return count <= 0 ? 0 : ( count + kPerRow - 1 ) / kPerRow;
}

bool Shown( int scorePanel )
{
	return scorePanel == (int)tf_score_panel::Panel::Teams;
}

bool ShowsDeadTag( const List &l, int index )
{
	for( int i = 0; i < l.n; i++ )
		if( l.e[i].index == index ) return !l.e[i].alive;
	return false;
}

int RowTags( bool vip, bool dead, Tag out[2] )
{
	int n = 0;
	if( dead ) out[n++] = Tag::Dead;
	if( vip ) out[n++] = Tag::Vip;
	return n;
}
}
