/*
tf_viewmodel_hand.h - fixed view model handedness (Tactical Force P11g, P15p: not mirrored)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_viewmodel
{
// TF (P15p, replaces P11g): v_ models are right-handed and drawn as authored; nothing is mirrored. The constant and the three renderer
// branches that read it stay (dead), so the rule lives in one place. There is no cvar. Weapons that still have a left-handed model
// (every weapon not yet moved to its new model) look left-handed until their model is replaced.
constexpr bool kMirrored = false;
}
