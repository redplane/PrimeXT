/*
tf_hitbox_lag.h - Tactical Force P15ct.9: the times the engine's lag compensation uses for a human's command (sv_pmove.c SV_ShouldUnlagForPlayer / SV_SetupMoveInterpolant), mirrored.
clientTime C = now - latency: the shooter's cl.time when he aimed. rootTime = C - lerp + push: the time the engine rewinds the origin to (where his client drew the target's root).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_hitbox_lag
{
struct In
{
	int maxClients;
	bool gameAllows;	// AllowLagCompensation()
	float svUnlag;		// sv_unlag
	bool clientLc;		// the client's cl_lc userinfo
	bool fakeClient;
	bool spawned;
	float latency;		// seconds (the engine's cl->latency)
	float lerpMsec;		// the command's lerp_msec
	float updateInterval;	// the client's next_messageinterval
	float maxUnlag;		// sv_maxunlag
	float unlagPush;	// sv_unlagpush
	double now;
	float batchAge;		// how much older than the last command of its packet this command is (the commands of one packet arrive together; 0 for a lone command)
};
struct Out { bool rewind; double clientTime; double rootTime; };
Out Times( const In &in );
}
