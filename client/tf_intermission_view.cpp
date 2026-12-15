/*
tf_intermission_view.cpp - the intermission view choice (see tf_intermission_view.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_intermission_view.h"

namespace tf_intermission_view
{
int ChooseSpot( const SpotCandidate *list, int count, unsigned draw )
{
	if( !list || count <= 0 )
		return -1;

	int presentCount = 0;
	for( int i = 0; i < count; i++ )
		if( list[i].present )
			presentCount++;

	if( presentCount == 0 )
		return -1;

	int pick = (int)( draw % (unsigned)presentCount );
	for( int i = 0; i < count; i++ )
	{
		if( !list[i].present )
			continue;
		if( pick == 0 )
			return i;
		pick--;
	}
	return -1;	// not reached
}

Source Resolve( int chosen, bool playerReadable )
{
	if( chosen >= 0 )
		return Source::Spot;
	return playerReadable ? Source::PlayerView : Source::PreviousFrame;
}

const char *SourceName( Source s )
{
	switch( s )
	{
	case Source::Spot: return "spot";
	case Source::PlayerView: return "player-view";
	case Source::PreviousFrame: return "previous-frame";
	}
	return "?";
}

EyeSource PlayerEye( bool predicted, const float simorg[3], const float viewheight[3], bool packetValid, const float packetOrigin[3], float standEye, float out[3] )
{
	if( !out )
		return EyeSource::None;
	if( predicted && simorg && viewheight )
	{
		for( int i = 0; i < 3; i++ )
			out[i] = simorg[i] + viewheight[i];
		return EyeSource::Predicted;
	}
	if( packetValid && packetOrigin )
	{
		out[0] = packetOrigin[0];
		out[1] = packetOrigin[1];
		out[2] = packetOrigin[2] + standEye;
		return EyeSource::Packet;
	}
	return EyeSource::None;
}

const char *EyeSourceName( EyeSource s )
{
	switch( s )
	{
	case EyeSource::None: return "-";
	case EyeSource::Predicted: return "predicted";
	case EyeSource::Packet: return "packet";
	}
	return "?";
}

void Latch::Reset( void )
{
	m_armed = true;
	m_has = false;
}

bool Latch::Begin( bool intermission )
{
	if( !intermission )
	{
		m_armed = true;
		m_has = false;
		return false;
	}
	if( !m_armed )
		return false;
	m_armed = false;
	m_serial++;
	return true;
}

void Latch::Store( Source s, int entIndex, const float origin[3], const float angles[3] )
{
	m_kind = s;
	m_entIndex = entIndex;
	for( int i = 0; i < 3; i++ )
	{
		m_origin[i] = origin[i];
		m_angles[i] = angles[i];
	}
	m_has = true;
}
}
