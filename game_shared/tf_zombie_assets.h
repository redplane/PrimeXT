/*
tf_zombie_assets.h - Tactical Force: the files a Zombie match cannot run without (pure, engine-free, both DLLs)
A Zombie match needs the zombie player model (models/player/<key>/<key>.mdl, the Classic row) and the hand (v_ knife) model of every zombie class. When one is missing the server does not start
the server (tf_zombie_server::Refuse: a listen server goes back to the main menu with a message box, a dedicated server stops the map) and says which files and how to fix it. Sounds are not required (a missing sound is a warning, the stock sound plays).
See TACTICAL_FORCE.md "Zombie game play (P15ci)", "A missing zombie model is an error".

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_zombie_assets
{
constexpr int kMaxRequired = 8, kPathMax = 96, kErrorMax = 1024;
enum class Kind : unsigned char { PlayerModel = 0, HandModel };
struct Required
{
	Kind kind;
	char path[kPathMax];
};
// the required files in the order the zombie class table gives them: the Classic player model, then the hand model of every class (at most maxOut; a nullptr or maxOut <= 0 gives 0)
int RequiredFiles( Required *out, int maxOut );
// the index of the first file that is not present (present[i] false), -1 when every one is there or the input is unusable (no list, n <= 0)
int FirstMissing( const bool *present, int n );
const char *KindName( Kind k );		// "zombie player model" "zombie hand model (v_ knife)"; anything else "file"
// "Zombie mode cannot start on <map>: the <kind> <path> is not installed. Run scripts\import-dev-assets.bat, then start the server again." naming EVERY missing file of req (present[i] false):
// "the A p1 and the B p2 are not installed" (three or more: "the A, the B and the C are not installed"). The map may be nullptr or "" (then "Zombie mode cannot start: ..."). Nothing missing gives "".
// Returns the length written (0 for a null buffer, size <= 0, no list or nothing missing); the text is always terminated and cut to fit.
int ErrorText( char *buf, int size, const Required *req, const bool *present, int n, const char *map );
// what the server does about a refused match this frame: a dedicated server stops at once, a listen server waits for its host to be in the game (so the engine log and the menu both get the error)
// and then sends him back to the main menu; with no human after kHostWait seconds it goes on without him
enum class Refuse : unsigned char { Wait = 0, ReturnToMenu, StopServer };
constexpr float kHostWait = 20.0f;
Refuse RefuseAction( bool dedicated, bool humanInGame, float waited );
}
