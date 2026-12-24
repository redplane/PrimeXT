/*
tf_weather_light.h - Tactical Force P15ck.4: the darkness and colour of dawn, dusk and night, and the light floor of the player models
Compiled into the client DLL (and the self-test). No engine calls, so tf_weather_selftest checks every branch.

The client multiplies the map's main light style (style 0, where GoldSrc / Counter-Strike maps bake the sun and the lamps) by StyleShaderFactor(time); the lights that switch
(styles 32 and up), the fullbright textures and the dynamic lights (muzzle flashes) are not style 0 and keep their full brightness. A player model (a human or a bot) is lit by
at least kPlayerFloor of its normal light. The 3D scene gets a colour tint in the post pass; the HUD, menus, minimap and the player's own brightness / gamma are never touched.
See TACTICAL_FORCE.md "Dynamic sky and weather (P15ck)".

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_weather_rules.h"

namespace tf_weather_light
{
// The light level of the time of day (1.0 = today's look): Original 1.00, Dawn 0.85, Dusk 0.62, Night 0.32. Tuned on de_dust2 screenshots so that the floor and the walls come out at about
// 0.80 / 0.60 / 0.37 of the pixel brightness of Original (the human's 0.80 / 0.60 / 0.38 targets; a lightmap keeps some light that is not in style 0).
float StyleFactor( tf_weather_rules::TimeOfDay t );
// The renderer applies a display gamma after the scene is lit (the sky needs 2.2, tf_weather_skies::kSkyShaderGamma), so the factor a light style is multiplied by is the level to the
// power kStyleGamma. 1.6 was measured on de_dust2 with the auto exposure held at the unweathered light (the exposure shader divides the scene luminance by LightFactor).
constexpr float kStyleGamma = 1.6f;
float ShaderFactor( float perceived );			// perceived to the power kStyleGamma; 1.0 stays 1.0
float StyleShaderFactor( tf_weather_rules::TimeOfDay t );

// A player model keeps at least this perceived light
constexpr float kPlayerFloor = 0.5f;
float PlayerFloorShader( void );				// ShaderFactor( kPlayerFloor )
float ModelStyleScale( float shaderFactor, bool isPlayer, float floorShader = -1.0f );	// isPlayer ? max( shaderFactor, floor ) : shaderFactor, floor = PlayerFloorShader() unless floorShader >= 0 (the test build tuning command); a factor of 1 stays 1

// The minimap is baked at the normal light of the map
float MinimapStyleScale( void );				// 1

struct Tint { float r, g, b, saturation; };
Tint TintFor( tf_weather_rules::TimeOfDay t );		// identity (1, 1, 1, 1) for Original
// The tint is applied whenever a weather plan is active, even with r_postfx_enable 0 (no client setting turns the weather off)
bool TintApplies( bool weatherActive, bool postfxEnabled );
}
