/*
tf_viewmodel_hand.h - fixed view model handedness (Tactical Force P11g)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_viewmodel
{
// TF (P11g): the first-person view model is always mirrored (the former cl_righthand > 0 path). The CS v_ models
// used by the mod are authored for the other hand; the mirror draws them on the right. There is no cvar.
constexpr bool kMirrored = true;
}
