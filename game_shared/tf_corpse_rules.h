/*
tf_corpse_rules.h - Tactical Force P15bm.1: when a dead player's body is hidden (pure rule, no engine calls)
In team deathmatch and free-for-all a body is hidden `stay` seconds after the death; a negative stay keeps today's behaviour (until the
body-queue slot is reused).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_corpse_rules
{
enum class CorpseAction : unsigned char { Keep, HideAt, HideNow };

// Keep: never hide (stay < 0 or a non-finite input). HideAt: hide at `hideAt`. HideNow: the time has passed (hideAt <= now).
CorpseAction Decide( float now, float diedAt, float stay, float &hideAt );
const char *ActionName( CorpseAction a );
}
