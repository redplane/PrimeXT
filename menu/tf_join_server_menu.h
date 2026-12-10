/*
tf_join_server_menu.h - Tactical Force P15ax.6: the Join server screen of the game's menu (menu_amd64.dll, command menu_tfjoinserverlist)
The list rules are game_shared/tf_server_list.h, the handshake is menu/tf_handshake_client.h.
*/
#pragma once

#include <string>

namespace tf_join_server_menu
{
#ifdef TF_DEV_TESTS
// test-build driver (tf_dev_joinserver): runs the handler a widget calls; returns a log text "ok ..." or "refused <reason>"
std::string Dev( const char *action, const char *a, const char *b );
#endif
}
