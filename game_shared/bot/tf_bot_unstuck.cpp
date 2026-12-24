/*
tf_bot_unstuck.cpp - Tactical Force (bot-stuck-crouch-jump): the nudges of a stuck bot (see tf_bot_unstuck.h)
Original Tactical Force code.
*/
#include "tf_bot_unstuck.h"

namespace tf_bot
{
#ifdef TF_DEV_TESTS
static bool s_legacyUnstuck = false;
void SetLegacyUnstuck( bool on ) { s_legacyUnstuck = on; }
bool LegacyUnstuck( void ) { return s_legacyUnstuck; }
#endif

bool UnstuckNudgeFor( int step, float firstStrafe, UnstuckNudge &out )
{
	out = UnstuckNudge();
#ifdef TF_DEV_TESTS
	if( s_legacyUnstuck && step > 0 )
		return false;
#endif
	const float side = firstStrafe < 0.0f ? -1.0f : 1.0f;
	switch( step )
	{
	case 0:		// SyPB CheckTerrain: jump and strafe aside
		out.jump = true;
		out.strafe = side;
		out.seconds = 0.5f;
		return true;
	case 1:		// the same, the duck held in the air, the other side
		out.jump = true;
		out.airDuck = true;
		out.strafe = -side;
		out.seconds = 0.9f;
		return true;
	case 2:		// crouched, straight on: under a low edge, through a narrow gap
		out.duck = true;
		out.seconds = 1.0f;
		return true;
	default:
		return false;
	}
}

int UnstuckStepAfter( int step, float lastAt, float now )
{
	if( step > 0 && now - lastAt > kUnstuckForget )
		return 0;
	return step < 0 ? 0 : step;
}
}
