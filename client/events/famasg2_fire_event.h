/*
hkusp_fire_event.h - Tactical Force P11c: the HK USP fire event (events/hkusp.sc)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "base_game_event.h"
#include "matrix.h"

class CFamasG2FireEvent : public CBaseGameEvent
{
public:
	CFamasG2FireEvent(event_args_t *args);
	~CFamasG2FireEvent() = default;

	void Execute();

private:
	Vector GetShootDirection(const matrix3x3 &camera) const;
};
