/*
tf_owned_texture.h - Tactical Force P15ca.19: a HUD element frees only a texture it still owns
The engine frees a client's textures behind its back (a map change, a video restart) and reuses the slot for the next map's textures. A handle kept
across that holds a slot that now belongs to another texture, and freeing it deletes that texture. Every HUD owner therefore knows the name it
created its texture under: Valid() is true only while the slot still carries that name, Release() frees only a valid handle.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "render/texture_handle.h"

namespace tf_tex
{
// true when the handle is set and its slot still carries `name`. A set handle whose slot carries another name is stale: it is nulled, and logged
// ("TFTEX stale owner=<elem> slot=<n> has=<name>", both builds) when the slot is owned by another texture (a freed slot is silent), so the owner rebuilds it and never draws or frees it.
bool Valid( TextureHandle &h, const char *name, const char *elem );
// frees the texture only when Valid; always leaves the handle null
void Release( TextureHandle &h, const char *name, const char *elem );
// how many stale handles were found since the start (the self-test and the audit read it)
int StaleCount( void );
// the name of the texture in a slot ("" for a freed or invalid slot)
const char *SlotName( const TextureHandle &h );
}
