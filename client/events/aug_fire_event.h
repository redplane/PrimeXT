/*
aug_fire_event.h - Tactical Force P12r: the AUG A3 fire event (events/aug.sc)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "base_game_event.h"
#include "matrix.h"

class CAugA3FireEvent : public CBaseGameEvent
{
public:
	CAugA3FireEvent(event_args_t *args);
	~CAugA3FireEvent() = default;

	void Execute();

private:
	Vector GetShootDirection(const matrix3x3 &camera) const;
};
