/*
glow_studio_fp.glsl - Tactical Force P15s: the glow shell of a studio model (see glow_studio_vp.glsl)
Colour = the shell colour times a rim term (brighter where the surface turns away from the viewer), added to the frame.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

uniform vec4		u_RenderColor;

varying vec3		var_Normal;
varying vec3		var_ViewDir;

void main( void )
{
	float ndv = abs( dot( normalize( var_Normal ), normalize( var_ViewDir )));
	float rim = 0.35 + 0.65 * pow( 1.0 - ndv, 2.0 );

	gl_FragColor = vec4( u_RenderColor.rgb * rim, 1.0 );
}
