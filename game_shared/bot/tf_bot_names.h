/*
tf_bot_names.h - Tactical Force P15o: bot names from content/tactical-force/data/bots/names.txt (engine-free)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_bot
{
constexpr int kMaxNames = 32;		// lines kept
constexpr int kNameLen = 32;		// 31 characters and the end
// text: one name per line, '#' comments, blank lines skipped, CRLF or LF; a name over 31 characters is cut. Returns how many were stored (0..kMaxNames).
int ParseNames( const char *text, char out[kMaxNames][kNameLen] );
// A name for a new bot: a listed name nobody uses (the roll in [0,1) picks among them); when all are used the same names with " (2)", " (3)" ...;
// with no list at all "Bot 1", "Bot 2" ... (the lowest one unused). inUse are the names of the players on the server (case-insensitive compare).
void PickName( const char names[][kNameLen], int count, const char *const *inUse, int inUseCount, float roll, char *out, int outSize );
}
