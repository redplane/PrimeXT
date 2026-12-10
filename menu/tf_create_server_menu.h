/*
tf_create_server_menu.h - Tactical Force P15ax.4: the Create server form of the game's menu (menu_amd64.dll, command menu_tfcreateserverform)
The rules (names, labels, validation, the start plan) are game_shared/tf_create_server.h; this is the screen.
*/
#pragma once

#include <string>

namespace tf_create_server_menu
{
#ifdef TF_DEV_TESTS
// test-build driver (tf_dev_createserver): runs the handler a widget calls; returns a log text "ok ..." or "refused <reason>"
std::string Dev( const char *action, const char *value );
#endif
}
