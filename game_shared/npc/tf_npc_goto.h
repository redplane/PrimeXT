/*
tf_npc_goto.h - Tactical Force P14d: where tf_npc_goto (test build command) tries to put the player next to an NPC (pure, no engine calls)
A fixed list of candidate spots around the NPC, behind and beside it first: the command tests them in order (standing hull, line of
sight to the NPC) and takes the first free one, so the player is never put into geometry.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_npc_goto
{
int CandidateCount( void );						// 4 distances x 8 directions
// Horizontal offset of candidate i from the NPC (i clamped to the list), for an NPC facing npcYawDeg: behind first, then the sides, then the front;
// 170 u away, then 130, 100 and 220.
void Candidate( int i, float npcYawDeg, float &dx, float &dy );
float YawToward( float dx, float dy );					// the yaw (degrees, 0..360) that looks along ( dx, dy )
}
