/*
tf_mission_result.cpp - Tactical Force P15h: the pure rules of the mission-result image (see tf_mission_result.h)
*/
#include "tf_mission_result.h"
#include <math.h>

namespace tf_mission_result
{
Result ResultFor( int myTeam, int winner )
{
	if(( myTeam != 1 && myTeam != 2 ) || ( winner != 1 && winner != 2 ))
		return Result::None;
	return myTeam == winner ? Result::Success : Result::Failed;
}

Result ResultForFfa( bool isWinner, bool draw )
{
	if( draw )
		return Result::None;
	return isWinner ? Result::Success : Result::Failed;
}

bool Visible( float secondsSinceShown )
{
	return secondsSinceShown >= 0.0f && secondsSinceShown < kHoldSeconds;	// false for NaN too
}

Rect Place( int screenW, int screenH )
{
	if( screenW < 2 ) screenW = 2;
	if( screenH < 2 ) screenH = 2;
	const float scale = (float)screenH / (float)kRefScreenH;
	int w = (int)floorf( kCanvasW * scale + 0.5f );
	if( w < 2 ) w = 2;
	if(( screenW - w ) & 1 )
		w++;			// the same parity as the screen: centred to the pixel
	Rect r;
	r.w = w;
	r.h = w / 2;
	r.x = ( screenW - w ) / 2;
	r.y = (int)floorf( kCentreY * screenH + 0.5f ) - r.h / 2;
	return r;
}
}
