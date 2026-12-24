/*
tf_mission_result.h - Tactical Force P15h: the mission-result image at the end of a bomb-defuse round (pure, no engine calls)
The winners see mission_success, the losers mission_failed, white, fully opaque, centred, no fade, for 5 s (the human's TFM_MissionMessage plugin: MMCL_DrawTGA with
255 255 255 255, centre, fade 0 / 0, hold 5.0). The server decides per player (TFMission, one byte); the client draws. Compiled into both DLLs and the server
so the client self-test (tf_bomb_selftest) can check every branch.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_mission_result
{
enum class Result : unsigned char { None = 0, Success = 1, Failed = 2, ZombieWin = 3, HumanWin = 4 };	// the wire value of TFMission (0 clears the image); P15ci.3: the Zombie round's winner images (zombie_win, human_win), shown to everybody

constexpr float kHoldSeconds = 5.0f;	// MMCL_DrawTGA hold 5.0, fade in 0, fade out 0

// the canvas of both TGAs (512 x 256) at a 1080 px high screen, and where its centre sits (a fraction of the screen height, judged on screenshots)
constexpr int kCanvasW = 512, kCanvasH = 256, kRefScreenH = 1080;
constexpr float kCentreY = 0.38f;

// myTeam: tf_teams numbers (1 Rebel, 2 Special Force, other = none); winner: 1 Rebel, 2 Special Force, anything else (draw, none) -> None
Result ResultFor( int myTeam, int winner );
// P15y free-for-all: the winner sees Success, every other human Failed; a draw shows no image (None)
Result ResultForFfa( bool isWinner, bool draw );

bool Visible( float secondsSinceShown );	// 0 <= s < kHoldSeconds; negative (a clock jump) and NaN hidden

struct Rect { int x, y, w, h; };
Rect Place( int screenW, int screenH );	// the canvas, 2:1, scaled by screenH / 1080, centred horizontally to the pixel, integer pixels
}
