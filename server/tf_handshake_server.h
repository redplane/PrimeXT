/*
tf_handshake_server.h - Tactical Force P15ax.5: the server side of the Tactical Force handshake
See game_shared/tf_handshake.h and TACTICAL_FORCE.md "Handshake (P15ax.5)".
*/
#pragma once

#include "tf_game_mode.h"
#include "tf_version.h"

namespace tf_handshake_server
{
void RegisterCvars( void );	// GameDLLInit: the seven published sv_tf_* cvars (FCVAR_SERVER | FCVAR_UNLOGGED) and, in the test build, the two overrides
void Publish( const tf_game_mode::Resolution &res );	// InstallGameRules, after the mode is resolved: version, accepted range, game play (follows every map change)
void Reassert( void );	// every server frame: a published value an operator changed is set back and logged (TFLOCKED ... when=frame)
tf_version::Range ServerRange( void );	// what the server accepts: [min, next major of its version), test-build overrides applied

// ClientConnect: false and a refusal text (at most 127 characters) when a human client's _tfver is missing, malformed or outside the range. A fake client (a bot) is not checked.
bool CheckConnect( edict_t *e, char reason[128] );
}

#ifdef TF_DEV_TESTS
void TF_Handshake_RegisterTest( void );	// server/tf_handshake_test.cpp: tf_test_handshake
#endif
