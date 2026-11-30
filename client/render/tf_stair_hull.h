#pragma once
// P13h: the pure decision of the stair smoothing reset (see gl_studio_draw.cpp StudioSetUpTransform).
namespace tf_stair
{
	// MOVETYPE_WALK 3, MOVETYPE_STEP 4 (const.h); kept as literals so the header is self-contained
	inline bool ShouldReset( int prevHull, int hull, bool noInterp, bool onGround, int movetype )
	{
		if( prevHull < 0 || prevHull != hull ) return true;	// unknown, or a duck / unduck (an 18 unit step, not a stair)
		if( noInterp || !onGround ) return true;
		if( movetype != 3 && movetype != 4 ) return true;
		return false;
	}
}
