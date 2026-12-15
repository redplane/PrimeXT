/*
tf_bot_cover_board.h - Tactical Force P15bb.7: the team board of shield cover (one follower per shield holder; server side, tf_bot_cover_run.cpp)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_bot_cover
{
void Reset( void );			// a new level: forget every pair
void Update( float now );		// 2 Hz, from tf_bot_manager::Frame: give every shield holder without a follower the best candidate (D2)
int FollowerOf( int holderEnt );	// the bot following this player, 0 none
void Set( int holderEnt, int botEnt );	// CTfBot::StartFollow / EndFollow (bot 0 clears)
}
