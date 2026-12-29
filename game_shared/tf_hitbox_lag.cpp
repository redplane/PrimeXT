/*
tf_hitbox_lag.cpp - Tactical Force P15ct.9: see tf_hitbox_lag.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_hitbox_lag.h"

namespace tf_hitbox_lag
{
Out Times( const In &in )
{
	Out out = { false, in.now, in.now };
	if( in.maxClients <= 1 || !in.gameAllows || in.svUnlag == 0.0f || !in.clientLc || in.fakeClient || !in.spawned )
		return out;
	float latency = in.latency < 1.5f ? in.latency : 1.5f;
	if( latency < 0.0f )
		latency = 0.0f;
	if( in.maxUnlag != 0.0f )
	{
		const float cap = in.maxUnlag < 0.0f ? 0.0f : in.maxUnlag;	// a negative sv_maxunlag is reset to 0 by the engine
		if( latency > cap )
			latency = cap;
	}
	float lerp = in.lerpMsec * 0.001f;
	if( lerp > 0.1f )
		lerp = 0.1f;
	if( lerp < in.updateInterval )
		lerp = in.updateInterval;
	const double age = latency + ( in.batchAge > 0.0f ? in.batchAge : 0.0f );
	double root = ( in.now - age - lerp ) + in.unlagPush;
	if( root > in.now )
		root = in.now;
	out.rewind = true;
	out.clientTime = in.now - age;
	out.rootTime = root;
	return out;
}
}
