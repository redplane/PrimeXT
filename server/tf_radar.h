/*
tf_radar.h - minimap radar data for Tactical Force (P9)
Sends each client the positions of teammates (also outside its PVS) and of the enemies that
the client or one of its teammates can see right now ("spotted"), as the TFRadar user message.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include <vector>

#define TFRADAR_MAX_ENTRIES	64
#define TFRADAR_FLAG_TEAMMATE	(1 << 0)
#define TFRADAR_FLAG_SPOTTED	(1 << 1)
#define TFRADAR_FLAG_MONSTER	(1 << 2)

class CBaseEntity;
class CBasePlayer;

class CTFRadar
{
public:
	void Think();	// StartFrame; rate-limited by tf_radar_hz
	void Reset();	// map change
private:
	bool IsSpottedBy( CBaseEntity *viewer, CBaseEntity *target );
	void SendTo( CBasePlayer *client, const std::vector<CBaseEntity *> &teammates, const std::vector<CBaseEntity *> &spotted );

	float m_flNext = 0.0f;
	int m_iTraces = 0;		// traces in the current one second window (developer log)
	float m_flLogTime = 0.0f;
};

extern CTFRadar g_TFRadar;

// registers the tf_radar* cvars (and the dev-only tf_test_radar command), called from GameDLLInit
void TFRadar_RegisterCvars( void );
