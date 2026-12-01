/*
tf_npc_goto.cpp - Tactical Force P14d: candidate spots next to an NPC (see tf_npc_goto.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_npc_goto.h"
#include <math.h>

namespace tf_npc_goto
{
namespace
{
const float kDistances[] = { 170.0f, 130.0f, 100.0f, 220.0f };
const float kRelative[] = { 180.0f, 135.0f, -135.0f, 90.0f, -90.0f, 45.0f, -45.0f, 0.0f };	// relative to where the NPC faces
const int kDirs = (int)( sizeof( kRelative ) / sizeof( kRelative[0] ));
const int kCount = (int)( sizeof( kDistances ) / sizeof( kDistances[0] )) * kDirs;
const float kDeg2Rad = 3.14159265358979f / 180.0f;
}

int CandidateCount( void ) { return kCount; }

void Candidate( int i, float npcYawDeg, float &dx, float &dy )
{
	if( i < 0 ) i = 0;
	if( i >= kCount ) i = kCount - 1;
	const float a = ( npcYawDeg + kRelative[i % kDirs] ) * kDeg2Rad;
	dx = cosf( a ) * kDistances[i / kDirs];
	dy = sinf( a ) * kDistances[i / kDirs];
}

float YawToward( float dx, float dy )
{
	float yaw = atan2f( dy, dx ) / kDeg2Rad;
	if( yaw < 0.0f ) yaw += 360.0f;
	return yaw;
}
}
