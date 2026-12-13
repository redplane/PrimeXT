/*
tf_vip_test.h - Tactical Force P15ba.1: the VIP test commands (test build only; empty in the real game)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_vip_test
{
void Think( void );	// the zone beams of tf_dev_vip_draw 1 (test build)
void Register( void );	// tf_test_vip status|zone|start, tf_dev_vip_draw (test build)
}
