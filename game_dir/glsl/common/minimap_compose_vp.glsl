/*
minimap_compose_vp.glsl - minimap slice compose pass (Tactical Force P9)
Fullscreen triangle, texture coordinates derived from the position.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

attribute vec2 attr_Position;	// fullscreen triangle in clip space

varying vec2 var_TexCoord;

void main()
{
	var_TexCoord = attr_Position * 0.5 + 0.5;
	gl_Position = vec4( attr_Position, 0.0, 1.0 );
}
