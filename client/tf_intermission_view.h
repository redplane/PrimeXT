/*
tf_intermission_view.h - the intermission view choice (Tactical Force P15be.1)

Pure logic, no engine headers. The client latches the chosen view BY VALUE (origin and angles): no cl_entity_t pointer is kept between frames, so a map change that frees the client
entity array can never leave a dangling view entity (the P15be.1 crash). The latch chooses once per intermission, again at the next one (a frame with no intermission, or Reset() from HUD_VidInit).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_intermission_view
{
struct SpotCandidate
{
	int   entIndex;		// client entity index (for the log)
	bool  present;		// in the latest packet (curstate.messagenum equal to the local player's)
	float origin[3];	// curstate.origin
	float angles[3];	// curstate.angles (view convention)
};

enum class Source : unsigned char { Spot = 0, PlayerView = 1, PreviousFrame = 2 };

// -1 when list is nullptr, count <= 0 or no entry is present; else the index in list of the (draw mod presentCount)-th present entry
int ChooseSpot( const SpotCandidate *list, int count, unsigned draw );

// chosen >= 0 -> Spot; else playerReadable -> PlayerView; else PreviousFrame
Source Resolve( int chosen, bool playerReadable );

// "spot", "player-view", "previous-frame"; any other value -> "?"
const char *SourceName( Source s );

// P15bi.2 (D5): where the player-view eye comes from. A joiner whose first drawn frame is an intermission frame never ran the prediction (CL_PredictMovement returns first), so simorg and
// viewheight are still zero: his eye is then his own entity of the latest packet plus the stand eye height.
enum class EyeSource : unsigned char { None = 0, Predicted = 1, Packet = 2 };

// predicted && simorg && viewheight -> simorg + viewheight; else packetValid && packetOrigin -> packetOrigin + ( 0, 0, standEye ); else None (out untouched). Null arrays count as not given.
EyeSource PlayerEye( bool predicted, const float simorg[3], const float viewheight[3], bool packetValid, const float packetOrigin[3], float standEye, float out[3] );

// "-", "predicted", "packet"; any other value -> "?"
const char *EyeSourceName( EyeSource s );

class Latch
{
public:
	void Reset( void );				// forget the chosen view (HUD_VidInit); the next intermission frame chooses
	bool Begin( bool intermission );		// once per drawn frame: true exactly on the first intermission frame after Reset() or after a frame with intermission == false; a frame with intermission == false clears Has()
	void Store( Source s, int entIndex, const float origin[3], const float angles[3] );	// copies the values
	bool Has( void ) const { return m_has; }
	Source Kind( void ) const { return m_kind; }
	int EntIndex( void ) const { return m_entIndex; }
	const float *Origin( void ) const { return m_origin; }
	const float *Angles( void ) const { return m_angles; }
	int Serial( void ) const { return m_serial; }	// intermissions begun since the object was made (Begin() returned true); Reset() does not clear it

private:
	bool   m_armed = true;	// the next intermission frame chooses
	bool   m_has = false;
	Source m_kind = Source::PlayerView;
	int    m_entIndex = -1;
	int    m_serial = 0;
	float  m_origin[3] = { 0, 0, 0 };
	float  m_angles[3] = { 0, 0, 0 };
};
}
