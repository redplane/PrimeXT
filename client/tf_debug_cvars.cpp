/*
tf_debug_cvars.cpp - force the debug display cvars off in the real game (Tactical Force P15bz.2)
See tf_debug_cvars.h. TF_DebugCvars_Init at client start, TF_DebugCvars_Frame every HUD_Frame. No-op in the test build.
*/
#include "hud.h"
#include "utils.h"
#include "tf_debug_cvars.h"
#include "tf_build.h"
#include "tf_debug_cvars_client.h"

static double s_last = -1.0;

static void ForceAllOff( void )
{
	for( int i = 0; i < tf_debug_cvars::kCount; i++ )
	{
		cvar_t *cv = gEngfuncs.pfnGetCvarPointer( tf_debug_cvars::kForcedOff[i] );
		if( cv && tf_debug_cvars::NeedsReset( cv->value ))
			gEngfuncs.Cvar_SetValue( tf_debug_cvars::kForcedOff[i], 0.0f );
	}
}

void TF_DebugCvars_Init( void )
{
	if( !tf_debug_cvars::Applies( tf_build::kTestBuild )) return;
	s_last = -1.0;
	ForceAllOff();
}

void TF_DebugCvars_Frame( double time )
{
	if( !tf_debug_cvars::Applies( tf_build::kTestBuild )) return;
	if( !tf_debug_cvars::Due( time, s_last )) return;
	ForceAllOff();
}
