/*
xm1014_fire_event.h - Tactical Force P14l: the XM1014 fire event (events/xm1014.sc)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "base_game_event.h"

class CXM1014FireEvent : public CBaseGameEvent
{
public:
	CXM1014FireEvent(event_args_t *args);
	~CXM1014FireEvent() = default;

	void Execute();
};
