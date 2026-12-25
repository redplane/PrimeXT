/*
tf_zombie_assets.h - Tactical Force: the files a Zombie match cannot run without (pure, engine-free, both DLLs)
A Zombie match needs the zombie player model (models/player/<key>/<key>.mdl, the Classic row) and the hand (v_ knife) model of every zombie class. When one is missing the server does not start
the match (the map plays its Default mode, tf_game_mode::Resolution::zombieAssetsMissing) and says which file and how to fix it. Sounds are not required (a missing sound is a warning, the stock sound plays).
See TACTICAL_FORCE.md "Zombie game play (P15ci)", "A missing zombie model is an error".

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_zombie_assets
{
constexpr int kMaxRequired = 8, kPathMax = 96, kErrorMax = 512;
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
// "Zombie mode is off on <map>: the <kind> <path> is not installed. Run scripts\import-dev-assets.bat, then restart the server. This match plays the map's own game play instead."; the map may be nullptr or ""
// (then "Zombie mode is off: ..."). Returns the length written (0 for a null buffer or size <= 0); the text is always terminated and cut to fit.
int ErrorText( char *buf, int size, const Required &r, const char *map );
// the chat text, two lines (line 0 and 1; each short enough for a user message): 0 "Zombie mode is off: the <kind> is not installed (<path>).", 1 "Run scripts\import-dev-assets.bat, then restart the server."
int ChatLine( char *buf, int size, const Required &r, int line );
// the short line for the centre of the screen: "Zombie mode is off: <kind> missing"
int ShortText( char *buf, int size, const Required &r );
}
