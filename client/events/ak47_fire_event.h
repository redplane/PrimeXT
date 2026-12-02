/*
ak47_fire_event.h - Tactical Force P14v: the AK-47 fire event (events/ak47.sc)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "base_game_event.h"
#include "matrix.h"

class CAK47FireEvent : public CBaseGameEvent
{
public:
	CAK47FireEvent(event_args_t *args);
	~CAK47FireEvent() = default;

	void Execute();

private:
	Vector GetShootDirection(const matrix3x3 &camera) const;
};
