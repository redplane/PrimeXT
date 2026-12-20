/*
tf_bot_steer.cpp - Tactical Force P15o: bot steering helpers (see tf_bot_steer.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_steer.h"
#include <math.h>

namespace tf_bot
{
float NormalizeAngle( float a )
{
	if( a != a )
		return 0.0f;
	a = fmodf( a, 360.0f );
	if( a > 180.0f ) a -= 360.0f;
	else if( a < -180.0f ) a += 360.0f;
	return a;
}

float TurnToward( float current, float wanted, float rate, float dt )
{
	const float diff = NormalizeAngle( wanted - current );
	float step = rate * dt;
	if( !( step > 0.0f ))
		return NormalizeAngle( current );
	if( fabsf( diff ) <= step )
		return NormalizeAngle( current + diff );
	return NormalizeAngle( current + ( diff > 0.0f ? step : -step ));
}

void MoveFromDirection( float viewYaw, float moveYaw, float speed, float &forward, float &side )
{
	const float d = NormalizeAngle( moveYaw - viewYaw ) * ( 3.14159265f / 180.0f );
	forward = cosf( d ) * speed;
	side = -sinf( d ) * speed;
}

unsigned short ButtonsFor( int navStyle, bool onGround, bool attack, bool attack2, bool use, bool duck )
{
	unsigned short b = 0;
	if( attack ) b |= kBtnAttack;
	if( attack2 ) b |= kBtnAttack2;
	if( use ) b |= kBtnUse;
	if( duck || navStyle == 2 )
		b |= kBtnDuck;
	if( navStyle == 3 && onGround )
		b |= kBtnJump;
	if( navStyle == 7 )
		b |= onGround ? kBtnJump : kBtnDuck;		// P15cb.6: a crouch-jump: jump from the ground, duck in the air (the duck lifts the feet 18 u)
	return b;
}

NavStatus NavStatusFor( bool graphLoaded, bool building )
{
	return graphLoaded ? NavStatus::Ready : ( building ? NavStatus::Building : NavStatus::None );
}

const char *NavStatusName( NavStatus s )
{
	switch( s )
	{
	case NavStatus::Ready: return "ready";
	case NavStatus::Building: return "building";
	case NavStatus::None: return "none";
	}
	return "";
}

unsigned char Msec( float frametime )
{
	if( frametime != frametime || frametime < 0.0f )
		return 1;
	int ms = (int)( frametime * 1000.0f + 0.5f );
	if( ms < 1 ) ms = 1;
	if( ms > 100 ) ms = 100;
	return (unsigned char)ms;
}
}
