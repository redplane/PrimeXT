/*
glock18_fire_event.h - Tactical Force P14m: the Glock 18 fire event (events/glock18.sc)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "base_game_event.h"
#include "matrix.h"

class CGlock18FireEvent : public CBaseGameEvent
{
public:
	CGlock18FireEvent(event_args_t *args);
	~CGlock18FireEvent() = default;

	void Execute();

private:
	Vector GetShootDirection(const matrix3x3 &camera) const;
};
