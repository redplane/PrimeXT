/*
m3_fire_event.h - Tactical Force P12d: the M3 fire event (events/m3.sc)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "base_game_event.h"

class CM3FireEvent : public CBaseGameEvent
{
public:
	CM3FireEvent(event_args_t *args);
	~CM3FireEvent() = default;

	void Execute();
};
