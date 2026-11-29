/*
p90_fire_event.h - Tactical Force P13c: the HK P90 fire event (events/p90.sc)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "base_game_event.h"
#include "matrix.h"

class CP90FireEvent : public CBaseGameEvent
{
public:
	CP90FireEvent(event_args_t *args);
	~CP90FireEvent() = default;

	void Execute();

private:
	Vector GetShootDirection(const matrix3x3 &camera) const;
};
