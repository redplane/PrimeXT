/*
tf_sprint_fx.h - Tactical Force P15cr.1: the zombie sprint's screen effect (a wider view and speed streaks)
Pure rules, compiled into the client DLL only (the effect and the self-test). No engine calls.
The server sends only "the viewed player's sprint is running" (clientdata vuser2.y); the ramp below turns the flag into a level 0..1.
*/
#pragma once

namespace tf_sprint_fx
{
constexpr float kWidenDeg = 15.0f;	// the view widens by this much at level 1 (human 2026-12-29)
constexpr float kRampInS = 0.3f;	// level 0 -> 1 when the flag turns on
constexpr float kRampOutS = 0.5f;	// level 1 -> 0 when it turns off
constexpr float kBandInner = 0.42f;	// the streaks stay in this band of the normalised radius (1 = the screen edge along each axis): nothing in the crosshair area
constexpr float kBandOuter = 0.75f;
constexpr float kStreakLifeS = 0.35f;	// one streak moves outward for this long, then restarts elsewhere
constexpr float kStreakAlpha = 0.35f;	// the strongest streak alpha (at level 1)
constexpr int kStreakCount = 24;
constexpr float kStreakLength = 0.14f;	// the tail length in normalised radius

struct Ramp
{
	bool on = false;
	float changedAt = -1.0f;
	float levelAtChange = 0.0f;
};

// the flag at client time `now`: the same value as before changes nothing, a change keeps the level continuous; a NaN time is ignored
void Note( Ramp &r, bool on, float now );
float Level( const Ramp &r, float now );	// 0..1; NaN -> 0; an untouched ramp is 0
float FovAdd( const Ramp &r, float now );	// kWidenDeg * smoothstep( Level )
float Smoothstep( float level );

// one streak in normalised screen coordinates ( 0.5, 0.5 ) = the centre, ( 0, 0 ) the top-left corner
struct Streak { float x0, y0, x1, y1, alpha; };
// i in 0..kStreakCount-1 (out of range: alpha 0 at the centre); alpha 0 when level is 0; the pixel position is x * width, y * height.
// `aspect` (width / height) is accepted for a caller that wants a circular band: the band here is the screen's own ellipse, so it is not used.
Streak StreakAt( int i, float now, float level, float aspect );
}
