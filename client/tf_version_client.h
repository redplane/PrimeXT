/*
tf_version_client.h - Tactical Force P15ax.1: the client side of the version (log line, tf_version command, test-build override)
*/
#pragma once
#include "tf_version.h"

void TF_Version_Init( void );	// HUD init: logs TFVERSION client, registers the tf_version command (and, in the test build, tf_dev_client_version)

// The version this client claims to a server (P15ax.5 userinfo, P15ax.6 list verdict): the build's own version, except that the test build
// cvar tf_dev_client_version replaces it when it parses. Never changes the corner text or the build's constants.
tf_version::Version TF_Version_ClientClaim( void );

// every frame (HUD_Frame): the userinfo key _tfver, sent to a server with every connect, holds this build's version (P15ax.5);
// the test build sends the text of tf_dev_client_version instead when it is not empty (a malformed text is sent as it is, for the server-side checks)
void TF_Version_Frame( void );
