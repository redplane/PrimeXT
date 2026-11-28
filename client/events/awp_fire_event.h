/*
awp_fire_event.h - Tactical Force P11o: the AWP fire event (events/awp.sc)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "base_game_event.h"
#include "matrix.h"

class CAWPFireEvent : public CBaseGameEvent
{
public:
	CAWPFireEvent(event_args_t *args);
	~CAWPFireEvent() = default;

	void Execute();

private:
	Vector GetShootDirection(const matrix3x3 &camera) const;
};
