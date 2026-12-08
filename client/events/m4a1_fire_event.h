/*
m4a1_fire_event.h - Tactical Force P15ao: the M4A1 fire event (events/m4a1.sc)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "base_game_event.h"
#include "matrix.h"

class CM4A1FireEvent : public CBaseGameEvent
{
public:
	CM4A1FireEvent(event_args_t *args);
	~CM4A1FireEvent() = default;

	void Execute();

private:
	Vector GetShootDirection(const matrix3x3 &camera) const;
};
