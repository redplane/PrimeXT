/*
galil_fire_event.h - Tactical Force P15ay.2: the Galil fire event (events/galil.sc)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "base_game_event.h"
#include "matrix.h"

class CGalilFireEvent : public CBaseGameEvent
{
public:
	CGalilFireEvent(event_args_t *args);
	~CGalilFireEvent() = default;

	void Execute();

private:
	Vector GetShootDirection(const matrix3x3 &camera) const;
};
