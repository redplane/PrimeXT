/*
berettam9_fire_event.h - Tactical Force P15ca.8: the Beretta M9 fire event (events/berettam9.sc)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "base_game_event.h"
#include "matrix.h"

class CBerettaM9FireEvent : public CBaseGameEvent
{
public:
	CBerettaM9FireEvent(event_args_t *args);
	~CBerettaM9FireEvent() = default;

	void Execute();

private:
	Vector GetShootDirection(const matrix3x3 &camera) const;
};
