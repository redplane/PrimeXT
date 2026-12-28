/*
tf_hostage_control.cpp - Tactical Force P15cq.3: who controls a hostage (see the header)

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
	case Event::RebelFollow:	// H76: never from a hostage a Special Force member leads
		switch( from )
		{
		case Control::Held: case Control::GoingHome: case Control::Lost: case Control::EscapingAlone: return Control::LedByRebel;
		default: return from;
		}
	case Event::LeaderDied:
	case Event::LeaderLeft:
		if( from == Control::LedBySf )
			return Control::Lost;
		return from == Control::LedByRebel ? Control::GoingHome : from;
	case Event::SentHome:
		switch( from )
		{
		case Control::Lost: case Control::EscapingAlone: case Control::Held: return Control::GoingHome;
		default: return from;
		}
	case Event::ArrivedHome:
		return ( from == Control::GoingHome || from == Control::LedByRebel ) ? Control::Held : from;
	case Event::StoppedByRebel:
		return from == Control::LedByRebel ? Control::GoingHome : from;
	case Event::StoppedBySf:	// H18, H59: his second Use stops it, it stays his while he lives
		return from;
	case Event::ZoneRunStart:
		return ( from == Control::Held || from == Control::Lost ) ? Control::EscapingAlone : from;
	case Event::ZoneRunEnd:
		return from == Control::EscapingAlone ? Control::Held : from;	// Apply restores Lost when it was Lost before the run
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
	if( e == Event::ZoneRunEnd && before == Control::EscapingAlone )
		to = s.beforeRun == Control::Lost ? Control::Lost : Control::Held;
	s.now = to;
	if( to == Control::LedByRebel || to == Control::LedBySf )
	{
		if(( e == Event::SfFollow && to == Control::LedBySf ) || ( e == Event::RebelFollow && to == Control::LedByRebel ))
			s.leader = leader;	// a take-over or a new leader (a refused Rebel follow changes nothing)
	}
	else
		s.leader = 0;
	if( to != before )
		s.since = now;
}

bool BeingRescued( Control c ) { return c == Control::LedBySf; }

RadarTeam RadarTeamFor( Control c )
{
	switch( c )
	{
	case Control::Held: case Control::GoingHome: case Control::LedByRebel: return RadarTeam::Rebels;
	case Control::LedBySf: return RadarTeam::SpecialForce;
	default: return RadarTeam::Nobody;
	}
}

bool RescuableInZone( Control c ) { return c == Control::LedBySf || c == Control::EscapingAlone; }
bool CountsAsHeld( Control c ) { return c == Control::Held || c == Control::GoingHome || c == Control::LedByRebel; }

const char *ControlName( Control c )
{
	switch( c )
	{
	case Control::Held: return "held";
	case Control::GoingHome: return "going-home";
	case Control::LedByRebel: return "led-rebel";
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
	case Event::RebelFollow: return "rebel-follow";
	case Event::LeaderDied: return "leader-died";
	case Event::LeaderLeft: return "leader-left";
	case Event::SentHome: return "sent-home";
	case Event::ArrivedHome: return "arrived-home";
	case Event::StoppedByRebel: return "stopped-rebel";
	case Event::StoppedBySf: return "stopped-sf";
	case Event::ZoneRunStart: return "zone-run-start";
	case Event::ZoneRunEnd: return "zone-run-end";
	case Event::Rescued: return "rescued";
	case Event::Killed: return "killed";
	default: return "";
	}
}
}
