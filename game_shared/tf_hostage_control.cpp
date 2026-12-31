/*
tf_hostage_control.cpp - Tactical Force P15cq.3, P15cv.2: who controls a hostage (see the header)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_hostage_control.h"

namespace tf_hostage_control
{
static bool Living( Control c )
{
	return c != Control::Rescued && c != Control::Dead && (unsigned char)c < (unsigned char)Control::Count;
}

Control Transition( Control from, Event e )
{
	if( (unsigned char)from >= (unsigned char)Control::Count )
		return from;
	switch( e )
	{
	case Event::RoundStart:
		return Control::Held;
	case Event::SfFollow:	// a take-over from any living state
		return Living( from ) ? Control::LedBySf : from;
	case Event::LeaderDied:
	case Event::LeaderLeft:
		return from == Control::LedBySf ? Control::Lost : from;
	case Event::StoppedBySf:	// H18, H59: his second Use stops it, it stays his while he lives
		return from;
	case Event::ZoneRunStart:
		return ( from == Control::Held || from == Control::Lost ) ? Control::EscapingAlone : from;
	case Event::ZoneRunEnd:
		return from == Control::EscapingAlone ? Control::Held : from;	// Apply restores Lost when it was Lost before the run
	case Event::RunAhead:	// P15cx.1, H146: a hostage led by Special Force that sees a zone runs in alone
		return from == Control::LedBySf ? Control::EscapingAlone : from;
	case Event::Rescued:
		return Living( from ) ? Control::Rescued : from;
	case Event::Killed:
		return Living( from ) ? Control::Dead : from;
	default:
		return from;
	}
}

void Apply( ControlState &s, Event e, int leader, float now )
{
	const Control before = s.now;
	Control to = Transition( before, e );
	if( e == Event::ZoneRunStart && to == Control::EscapingAlone && before != Control::EscapingAlone )
		s.beforeRun = before;
	if( e == Event::RunAhead && to == Control::EscapingAlone && before == Control::LedBySf )
	{
		s.beforeRun = before;
		s.runAheadLeader = s.leader;
	}
	if( e == Event::ZoneRunEnd && before == Control::EscapingAlone )
		to = s.beforeRun == Control::LedBySf ? Control::Lost : ( s.beforeRun == Control::Lost ? Control::Lost : Control::Held );
	if( e == Event::RoundStart || e == Event::SfFollow || e == Event::Rescued || e == Event::Killed )
		s.runAheadLeader = 0;
	s.now = to;
	if( to == Control::LedBySf )
	{
		if( e == Event::SfFollow )
			s.leader = leader;	// a take-over or a new leader
	}
	else
		s.leader = 0;
	if( to != before )
		s.since = now;
}

bool BeingRescued( Control c ) { return c == Control::LedBySf; }

bool RescuableInZone( Control c ) { return c == Control::LedBySf || c == Control::EscapingAlone; }

const char *ControlName( Control c )
{
	switch( c )
	{
	case Control::Held: return "held";
	case Control::LedBySf: return "led-sf";
	case Control::Lost: return "lost";
	case Control::EscapingAlone: return "escaping";
	case Control::Rescued: return "rescued";
	case Control::Dead: return "dead";
	default: return "";
	}
}

const char *EventName( Event e )
{
	switch( e )
	{
	case Event::RoundStart: return "round-start";
	case Event::SfFollow: return "sf-follow";
	case Event::LeaderDied: return "leader-died";
	case Event::LeaderLeft: return "leader-left";
	case Event::StoppedBySf: return "stopped-sf";
	case Event::ZoneRunStart: return "zone-run-start";
	case Event::ZoneRunEnd: return "zone-run-end";
	case Event::Rescued: return "rescued";
	case Event::Killed: return "killed";
	case Event::RunAhead: return "run-ahead";
	default: return "";
	}
}
}
