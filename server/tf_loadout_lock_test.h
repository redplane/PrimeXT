/*
tf_loadout_lock_test.h - the profile-* stages of tf_test_loadout (Tactical Force P15da.1, test build only)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#ifdef TF_DEV_TESTS
class CBasePlayer;
namespace tf_loadout_lock_test
{
// true when the stage name starts with "profile-" (the stage ran: *ok and why say how it went)
bool Run( CBasePlayer *pl, const char *stage, const char *rules, bool *ok, char *why, int whySize );
}
#endif
