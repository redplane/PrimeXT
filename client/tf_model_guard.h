/*
tf_model_guard.h - Tactical Force P13n: a weapon model index must name a loaded studio model before the renderer reads its studio header

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once

#include "com_model.h"

// Mod_Extradata of a sprite, a brush model or an unloaded model is NULL: reading it as a studio header would crash
inline bool TF_IsStudioModel( const model_t *m )
{
	return m && m->type == mod_studio;
}
