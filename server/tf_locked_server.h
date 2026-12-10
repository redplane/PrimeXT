/*
tf_locked_server.h - Tactical Force P15ax.3: the watcher of the locked server rules, and the match-end request
See game_shared/tf_locked_rules.h and TACTICAL_FORCE.md "Locked server rules (P15ax.3)".
*/
#pragma once

namespace tf_locked_server
{
// Sets every locked cvar (game_shared/tf_locked_rules.cpp) back to its locked value. when = "init" (silent: not an attempt), "map-start", "frame", "test".
// A change is logged once: TFLOCKED cvar=<name> tried="<value>" kept=<locked> when=<when>. Returns the number of cvars it had to put back.
int Enforce( const char *when );

// logs TFSERVER hostname="..." password=<set|empty> maxplayers=N public=N mode=<default|tdm|ffa> target=N (called at the start of every map)
void LogServer( void );

// A match ended (bomb defuse by its rounds, team deathmatch and free for all by their limits): after the end pause the stock intermission runs and the
// server changes to a random map of the same kind (CHalfLifeMultiplay::ChangeLevel). `who` names the mode for the log.
void RequestMatchEnd( const char *who );

#ifdef TF_DEV_TESTS
void CaptureMatchEnd( bool on );	// while on, RequestMatchEnd only records the request (the self-test of the modes does not leave its map)
int CapturedMatchEnds( void );
void ClearCapturedMatchEnds( void );
#endif
}

#ifdef TF_DEV_TESTS
void TF_Locked_RegisterTest( void );	// server/tf_locked_test.cpp: tf_test_locked
#endif
