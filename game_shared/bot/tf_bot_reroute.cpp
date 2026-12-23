/*
tf_bot_reroute.cpp - Tactical Force P15cg.1: a bot that makes no progress on a walk finds another way (pure, engine-free)
Original Tactical Force code.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_reroute.h"
#include <math.h>

namespace tf_bot_reroute
{
const char *WalkKindName( WalkKind k )
{
	switch( k )
	{
	case WalkKind::Roam: return "roam";
	case WalkKind::Site: return "site";
	case WalkKind::Bomb: return "bomb";
	case WalkKind::VipZone: return "vip-zone";
	case WalkKind::VipFollow: return "vip-follow";
	case WalkKind::Guard: return "guard";
	case WalkKind::Hunt: return "hunt";
	case WalkKind::Cover: return "cover";
	case WalkKind::Pickup: return "pickup";
	case WalkKind::Flee: return "flee";
	case WalkKind::Escape: return "escape";
	case WalkKind::Retreat: return "retreat";
	case WalkKind::FollowShield: return "follow-shield";
	case WalkKind::Count: break;
	}
	return "?";
}

const char *StepName( Step s )
{
	switch( s )
	{
	case Step::None: return "none";
	case Step::Reroute: return "reroute";
	case Step::OtherTarget: return "other-target";
	case Step::Retry: return "retry";
	case Step::Wait: return "wait";
	}
	return "?";
}

void Reset( Watch &w ) { w = Watch(); }

void Rebase( Watch &w, float remaining )
{
	if( w.started && !isnan( remaining ))
		w.best = remaining;
}

bool Note( Watch &w, int goal, float remaining, LinkRef link, bool counts, float dt )
{
	if( isnan( remaining ))
		return false;
	if( !w.started || goal != w.goal )
	{
		w = Watch();
		w.goal = goal;
		w.best = remaining;
		w.started = true;
		w.atBest = w.now = link;
		return false;
	}
	if( w.stale )
	{
		w.atBest = link;
		w.stale = false;
	}
	w.now = link;
	if( remaining <= w.best - kNoProgressDistance )
	{
		w.best = remaining;
		w.counted = 0.0f;
		w.atBest = link;
		return false;
	}
	if( !counts )
		return false;
	w.counted += dt;
	if( w.counted >= kNoProgressSeconds - 0.0001f )
	{
		w.counted = 0.0f;
		w.best = remaining;
		w.stale = true;
		return true;
	}
	return false;
}

int FailedStretch( const Watch &w, LinkRef out[kMaxFailedLinks] )
{
	int n = 0;
	const LinkRef c[2] = { w.atBest, w.now };
	for( int i = 0; i < 2; i++ )
	{
		if( c[i].from < 0 || c[i].to < 0 )
			continue;
		bool dup = false;
		for( int k = 0; k < n; k++ )
			if( out[k].from == c[i].from && out[k].to == c[i].to )
				dup = true;
		if( !dup )
			out[n++] = c[i];
	}
	return n;
}

bool Waiting( const Ladder &l, float now ) { return now < l.waitUntil; }

void AddLinks( Ladder &l, const LinkRef *links, int n )
{
	for( int i = 0; i < n; i++ )
	{
		if( links[i].from < 0 )
			continue;
		bool have = false;
		for( int k = 0; k < l.nLinks; k++ )
			if( l.links[k].from == links[i].from && l.links[k].to == links[i].to )
				have = true;
		if( have )
			continue;
		if( l.nLinks >= kMaxLadderLinks )
		{
			for( int k = 1; k < kMaxLadderLinks; k++ )
				l.links[k - 1] = l.links[k];
			l.nLinks = kMaxLadderLinks - 1;
		}
		l.links[l.nLinks++] = links[i];
	}
}

Step Next( Ladder &l, int goal, const Facts &f, float now )
{
	if( goal != l.goal )
	{
		l = Ladder();
		l.goal = goal;
	}
	if( f.searchBusy )
		return Step::None;
	if( f.routeAvoiding )
		return Step::Reroute;
	if( f.otherTarget )
		return Step::OtherTarget;
	if( !l.retried )
	{
		l.retried = true;
		return Step::Retry;
	}
	l.retried = false;			// the cycle starts over after the wait
	l.waitUntil = now + kRetryWaitSeconds;
	return Step::Wait;
}
}
