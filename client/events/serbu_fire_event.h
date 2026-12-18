/*
serbu_fire_event.h - Tactical Force P15ca.9: the Serbu fire event (events/serbu.sc)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "base_game_event.h"

class CSerbuFireEvent : public CBaseGameEvent
{
public:
	CSerbuFireEvent(event_args_t *args);
	~CSerbuFireEvent() = default;

	void Execute();
};
