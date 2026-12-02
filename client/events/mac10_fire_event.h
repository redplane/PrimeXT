/*
mac10_fire_event.h - Tactical Force P14w: the MAC-10 fire event (events/mac10.sc)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "base_game_event.h"
#include "matrix.h"

class CMac10FireEvent : public CBaseGameEvent
{
public:
	CMac10FireEvent(event_args_t *args);
	~CMac10FireEvent() = default;

	void Execute();

private:
	Vector GetShootDirection(const matrix3x3 &camera) const;
};
