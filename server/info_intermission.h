/*
info_intermission.h - the multiplayer intermission spot (Tactical Force P15be.1)

The spot the map maker placed for the view after a match. Its view angles (the map's angles, or the aim at its target once found) are what the client shows; the spot is sent to every client
invisibly (tf_intermission_server::FillSpotState), so the client can choose one at random.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

class CInfoIntermission : public CPointEntity
{
	DECLARE_CLASS( CInfoIntermission, CPointEntity );
	DECLARE_DATADESC();
public:
	void Spawn( void );
	void Think( void );
	const Vector &ViewAngles( void ) const { return m_vecViewAngles; }	// the view convention (positive pitch looks down)
	void SetViewAngles( const Vector &angles ) { m_vecViewAngles = angles; }
private:
	Vector m_vecViewAngles;
};
