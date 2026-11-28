/*
tf_semiauto.h - Tactical Force P11c: the semi-automatic trigger latch as a pure function
A semi-automatic weapon fires once per press: after a shot (or a dry click) the latch stays 1 until IN_ATTACK is
released. Shared by the client prediction and the server (weapon_data_t.iuser2 carries it).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_semiauto
{

// latch: current value (0/1); attackHeld: IN_ATTACK is down this frame; fired: a shot or dry click happened this frame
inline int NextTriggerLatch( int latch, bool attackHeld, bool fired )
{
	if( !attackHeld && !fired )
		return 0;	// released: the next press may fire again
	return ( latch || fired ) ? 1 : 0;
}

}
