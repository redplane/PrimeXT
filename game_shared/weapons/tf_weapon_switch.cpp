/*
tf_weapon_switch.cpp - Tactical Force P15p: the weapon switch state machine (see tf_weapon_switch.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/tf_weapon_switch.h"
#include "weapons/tf_weapon_select.h"

namespace tf_weapon_switch
{
Request OnRequest( const RequestIn &in )
{
	if( in.how == How::Instant )
		return Request::SwitchNow;

	if( in.pendingId != 0 )
	{
		if( in.hasActive && in.requestedId == in.activeId )
			return Request::CancelHolster;
		if( in.requestedId == in.pendingId )
			return Request::Ignore;
		return Request::Retarget;
	}

	if( !tf_weapon_select::AllowSwitch( in.hasActive, in.activeCanHolster, in.hasActive && in.requestedId == in.activeId ))
		return Request::Ignore;
	if( in.hasActive && in.activeBusyLeft > 0.0f )
		return Request::Defer;	// P15ac: a busy grenade finishes its animation first
	if( in.hasActive && in.holsterLen > 0.0f )
		return Request::StartHolster;
	return Request::SwitchNow;
}

const char *RequestName( Request r )
{
	switch( r )
	{
	case Request::Ignore:		return "ignore";
	case Request::SwitchNow:	return "switch-now";
	case Request::StartHolster:	return "start-holster";
	case Request::Retarget:		return "retarget";
	case Request::CancelHolster:	return "cancel-holster";
	case Request::Defer:		return "defer";
	}
	return "";
}
}
