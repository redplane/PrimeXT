/*
tf_score_panel.h - Tactical Force P15az.2: which top-centre score display the HUD draws (pure, no engine calls; client DLL and self-test)

  Teams       SF | limit or round target | REB   (bomb defuse in Freeze / Live / Ended, team deathmatch in Live / Ended)
  FreeForAll  YOU | frag limit | TOP           (free-for-all in Live / Ended, P15s / P15y)
  None        classic (plain) deathmatch and single-player (no teams, no rounds, no other player), an idle round, the intermission, an unknown mode

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_score_panel
{
enum class Panel : unsigned char { None = 0, Teams, FreeForAll };

// Keyed on the MODE (human 2026-12-12: the default game play is team rounds): every team-round mode shows the Teams frames (SF round wins | best-of target |
// REB round wins). Today that mode is bomb defuse; a future team-round mode for fy_ / aim_ / cs_ maps adds its wire value to PanelFor.
// mode = tf_game_mode::Mode wire value, phase = tf_round_rules::Phase wire value, multiplayer = more than one client slot,
// intermission = the stock intermission is on
Panel PanelFor( int mode, int phase, bool multiplayer, bool intermission );

// The middle number of a Teams panel: the kill limit (team deathmatch) or the round target (bomb defuse); both ride in TFRound byte 7. 0 = empty frame.
int MiddleNumber( int mode, int limitByte );
}
