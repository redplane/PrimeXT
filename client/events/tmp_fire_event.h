/*
tmp_fire_event.h - Tactical Force P14w: the MAC-10 fire event (events/tmp.sc)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "base_game_event.h"
#include "matrix.h"

class CTMPFireEvent : public CBaseGameEvent
{
public:
	CTMPFireEvent(event_args_t *args);
	~CTMPFireEvent() = default;

	void Execute();

private:
	Vector GetShootDirection(const matrix3x3 &camera) const;
};
