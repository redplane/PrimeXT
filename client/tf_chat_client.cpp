/*
tf_chat_client.cpp - Tactical Force P15co.1: see tf_chat_client.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "hud.h"
#include "utils.h"
#include "parsemsg.h"
#include "tf_chat_client.h"
#include "tf_chat_bridge.h"
#include "tf_game_mode.h"
#include <time.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <string>
#include <vector>

namespace tf_chat_client
{
namespace
{
tf_chat_history::History g_history;
int g_channel = 0;		// the channel the box opens on: the one selected when it last closed on this connection
tf_chat_history::Filter g_filter = tf_chat_history::Filter::All;	// P15co.2: the history filter of the box, kept through map changes, reset with the identity
int g_publishedNewest = -1;	// the newest history seq the open box was last sent (-1 = none yet): a change while open publishes again
int g_seq = 0;
unsigned g_session = 0, g_ownChatId = 0;
int g_ownSlot = 0;
bool g_haveIdentity = false;
#ifdef TF_DEV_TESTS
struct Step { float at; std::string cmd; bool done; };
std::vector<Step> g_steps;	// the test build's tf_dev_chat_script
float g_scriptT0 = -1.0f;
bool g_scriptArmed = false;
#endif

int OwnIndex( void )
{
	cl_entity_t *lp = gEngfuncs.GetLocalPlayer();
	return lp ? lp->index : 0;
}

bool IsOpen( void )
{
	return gEngfuncs.pfnGetCvarFloat( "tf_chat_open" ) != 0.0f;
}

void SetOpen( bool open )
{
	gEngfuncs.Cvar_Set( "tf_chat_open", open ? "1" : "0" );
}

// P15co.2: the history the open box shows (the filtered view, oldest first) goes into the cvar tf_chat_history; written only while open and on a change
void WriteHistory( void )
{
	const tf_chat_history::Entry *view[tf_chat_history::History::kCapacity];
	const int n = tf_chat_history::View( g_history, g_filter, view, tf_chat_history::History::kCapacity );
	gEngfuncs.Cvar_Set( "tf_chat_history", tf_chat_bridge::EncodeHistory( view, n ).c_str());
	g_publishedNewest = g_history.Count() ? g_history.At( g_history.Count() - 1 ).seq : 0;
}

void WriteState( void )
{
	tf_chat_bridge::State s;
	s.seq = ++g_seq;
	s.teamAllowed = tf_chat::TeamChannelAllowed( TeamsNow(), OwnTeam());
	s.channel = ( g_channel == 1 && s.teamAllowed ) ? 1 : 0;
	s.filter = g_filter == tf_chat_history::Filter::TeamOnly ? 1 : 0;
	s.mutedCount = 0;
	s.ownChatId = g_ownChatId;
	gEngfuncs.Cvar_Set( "tf_chat_state", tf_chat_bridge::EncodeState( s ).c_str());
}

// the history first, then the state: the state's seq is what the menu watches, so it never sees a new seq with an old history
void Publish( void )
{
	WriteHistory();
	WriteState();
}

void Clock( char *out, int cap )
{
	time_t t = time( NULL );
	struct tm *lt = localtime( &t );
	if( lt )
		snprintf( out, cap, "%02d:%02d", lt->tm_hour, lt->tm_min );
	else
		snprintf( out, cap, "--:--" );
}

int MsgChat( const char *pszName, int iSize, void *pbuf )
{
	tf_chat::Line l;
	if( !tf_chat::DecodeLine( (const unsigned char *)pbuf, iSize, l ))
	{
		gEngfuncs.Con_DPrintf( "TFCHAT client bad message size=%d\n", iSize );
		return 1;
	}
	OnLine( l );
	return 1;
}

int MsgRoster( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pszName, pbuf, iSize );
	const int op = READ_BYTE();
	if( op == 0 )
	{
		const unsigned session = (unsigned)READ_LONG();
		const int slot = READ_BYTE();
		const unsigned own = (unsigned)READ_LONG();
		// a new connection (or another server) is a different (session, own chat id): the per-connection state restarts; a map change of the same connection keeps it
		if( !g_haveIdentity || session != g_session || own != g_ownChatId )
		{
			g_channel = 0;
			g_filter = tf_chat_history::Filter::All;
			gEngfuncs.Con_DPrintf( "TFCHAT client identity new session=%u chatid=%u slot=%d\n", session, own, slot );
		}
		g_session = session;
		g_ownChatId = own;
		g_ownSlot = slot;
		g_haveIdentity = true;
#ifdef TF_DEV_TESTS
		if( g_scriptArmed && g_scriptT0 < 0.0f )
			g_scriptT0 = gEngfuncs.GetClientTime();
#endif
	}
	END_READ();
	return 1;
}

void Open_f( void )
{
	if( !InGame())
	{
		gEngfuncs.Con_DPrintf( "TFCHAT client open refused why=%s\n", gEngfuncs.GetMaxClients() <= 1 ? "singleplayer" : "not-in-game" );
		return;
	}
	if( IsOpen())
		return;
	IN_ReleaseAllButtons( "chat" );
	Publish();
	SetOpen( true );
	gEngfuncs.Con_DPrintf( "TFCHAT client open channel=%s\n", g_channel == 1 && tf_chat::TeamChannelAllowed( TeamsNow(), OwnTeam()) ? "team" : "all" );
	gEngfuncs.pfnClientCmd( "menu_tfchat_ingame\n" );
}

void Send_f( void )
{
	if( !InGame())
		return;
	const int ch = gEngfuncs.Cmd_Argc() > 1 ? atoi( gEngfuncs.Cmd_Argv( 1 )) : 0;
	const std::string text = tf_chat::Sanitize( gEngfuncs.pfnGetCvarString( "tf_chat_input" ));
	gEngfuncs.Cvar_Set( "tf_chat_input", "" );
	if( text.empty())
		return;
	const bool team = ch == 1 && tf_chat::TeamChannelAllowed( TeamsNow(), OwnTeam());
	g_channel = team ? 1 : 0;
	if( text[0] == '/' )
	{
		// P15co.3 adds the commands; until then every slash text is refused here and never sent
		size_t e = text.find( ' ' );
		tf_chat::Line n;
		n.kind = tf_chat::LineKind::Note;
		n.text = "Unknown command: " + text.substr( 0, e );
		OnLine( n );
		return;
	}
	std::string cmd = std::string( team ? "say_team" : "say" ) + " \"" + text + "\"";
	gEngfuncs.Con_DPrintf( "TFCHAT client send channel=%s len=%d\n", team ? "team" : "all", (int)text.size());
	gEngfuncs.pfnServerCmd( cmd.c_str());
}

// tf_chat_filter <all|team>: the All / Team only buttons of the box
void Filter_f( void )
{
	if( !InGame() || gEngfuncs.Cmd_Argc() < 2 )
		return;
	const bool team = !strcmp( gEngfuncs.Cmd_Argv( 1 ), "team" );
	if( !team && strcmp( gEngfuncs.Cmd_Argv( 1 ), "all" ))
		return;
	g_filter = team ? tf_chat_history::Filter::TeamOnly : tf_chat_history::Filter::All;
	gEngfuncs.Con_DPrintf( "TFCHAT client filter=%s\n", team ? "team" : "all" );
	if( IsOpen())
		Publish();
}

void Closed_f( void )
{
	const int ch = gEngfuncs.Cmd_Argc() > 1 ? atoi( gEngfuncs.Cmd_Argv( 1 )) : 0;
	g_channel = ( ch == 1 && tf_chat::TeamChannelAllowed( TeamsNow(), OwnTeam())) ? 1 : 0;
	SetOpen( false );
}

#ifdef TF_DEV_TESTS
float GetLocalPlayer_Speed( void )
{
	cl_entity_t *lp = gEngfuncs.GetLocalPlayer();
	if( !lp )
		return 0.0f;
	const float x = lp->curstate.velocity[0], y = lp->curstate.velocity[1];
	return sqrtf( x * x + y * y );
}

// tf_dev_chat_script "<seconds>:<command>;<seconds>:<command>...": client commands run from the frame at times counted from the moment the script was armed. (A cfg cannot drive the chat box:
// the commands it queues, such as the menu command that tf_chat issues, wait in the command buffer behind the cfg's own waits.)

void Script_f( void )
{
	g_steps.clear();
	g_scriptT0 = ( g_haveIdentity || ( gEngfuncs.Cmd_Argc() > 2 && !strcmp( gEngfuncs.Cmd_Argv( 2 ), "now" ))) ? gEngfuncs.GetClientTime() : -1.0f;	// armed before the connection is up: the times count from the first TFChatRoster; a second argument "now" starts at once (single-player has no roster)
	g_scriptArmed = true;
	const std::string all = gEngfuncs.Cmd_Argc() > 1 ? gEngfuncs.Cmd_Argv( 1 ) : "";
	size_t p = 0;
	while( p < all.size())
	{
		size_t e = all.find( ';', p );
		if( e == std::string::npos ) e = all.size();
		const std::string item = all.substr( p, e - p );
		const size_t c = item.find( ':' );
		if( c != std::string::npos )
			g_steps.push_back( { (float)atof( item.substr( 0, c ).c_str()), item.substr( c + 1 ), false } );
		p = e + 1;
	}
	gEngfuncs.Con_DPrintf( "TFCHAT script armed steps=%d\n", (int)g_steps.size());
}

// tf_dev_chat state: the history count, the floating lines, the channel and the identity
void Dev_f( void )
{
	const char *what = gEngfuncs.Cmd_Argc() > 1 ? gEngfuncs.Cmd_Argv( 1 ) : "state";
	if( !strcmp( what, "fill" ))
	{
		// tf_dev_chat fill <n> [team]: n local test lines (never sent to the server); every 5th line is a (TEAM) line (all of them with "team"), every 7th a note, every 11th a long one
		const int n = gEngfuncs.Cmd_Argc() > 2 ? atoi( gEngfuncs.Cmd_Argv( 2 )) : 10;
		const bool allTeam = gEngfuncs.Cmd_Argc() > 3 && !strcmp( gEngfuncs.Cmd_Argv( 3 ), "team" );
		static int serial = 0;
		for( int i = 0; i < n && i < 500; i++ )
		{
			serial++;
			tf_chat::Line l;
			char buf[200];
			if( serial % 7 == 0 )
			{
				l.kind = tf_chat::LineKind::Note;
				snprintf( buf, sizeof( buf ), "Test note %d: a server note in grey-green", serial );
				l.text = buf;
				OnLine( l );
				continue;
			}
			static const char *const names[] = { "Alpha", "Bravo", "Cobalt", "Delta" };
			const int who = serial % 4;
			l.senderSlot = 2 + who;
			l.chatId = who == 2 || who == 3 ? 0x80000000u + (unsigned)who : (unsigned)l.senderSlot;
			l.bot = who >= 2;
			l.teamId = TeamsNow() ? ( who % 2 ? 2 : 1 ) : 0;
			l.name = names[who];
			l.team = TeamsNow() && ( allTeam || serial % 5 == 0 );
			if( serial % 11 == 0 )
				snprintf( buf, sizeof( buf ), "Test line %d long long long long long long long long long long long long long long long long long long long long long long long long long long long long long", serial );
			else
				snprintf( buf, sizeof( buf ), "Test line %d", serial );
			l.text = buf;
			OnLine( l );
		}
		gEngfuncs.Con_Printf( "TFCHATFILL added=%d history=%d\n", n, g_history.Count());
		return;
	}
	if( !strcmp( what, "state" ))
	{
		const tf_chat_history::Entry *f[tf_chat::kFloatLines];
		const int n = g_history.Floating( gHUD.m_flTime, f, tf_chat::kFloatLines );
		gEngfuncs.Con_Printf( "TFCHATSTATE alpha=%.2f history=%d floating=%d channel=%s filter=%s open=%d teams=%d own=%d session=%u chatid=%u slot=%d speed=%.0f\n", ( g_history.Count() ? tf_chat::FloatAlpha( gHUD.m_flTime - g_history.At( g_history.Count() - 1 ).at ) : 0.0f ), g_history.Count(), n, g_channel == 1 ? "team" : "all", g_filter == tf_chat_history::Filter::TeamOnly ? "team" : "all", IsOpen() ? 1 : 0,
			TeamsNow() ? 1 : 0, (int)OwnTeam(), g_session, g_ownChatId, g_ownSlot, GetLocalPlayer_Speed() );
		for( int i = 0; i < g_history.Count(); i++ )
		{
			const tf_chat_history::Entry &e = g_history.At( i );
			gEngfuncs.Con_Printf( "TFCHATLINE %d [%s] kind=%s team=%d bot=%d from=%d teamid=%d name=\"%s\" text=\"%s\"\n", e.seq, e.clock, e.line.kind == tf_chat::LineKind::Note ? "note" : "line", e.line.team ? 1 : 0, e.line.bot ? 1 : 0,
				e.line.senderSlot, e.line.teamId, e.line.name.c_str(), e.line.text.c_str());
		}
	}
}
#endif
}

tf_chat_history::History &History( void ) { return g_history; }

bool InGame( void )
{
	return gEngfuncs.GetMaxClients() > 1 && gEngfuncs.GetLocalPlayer() != NULL;
}

tf_teams::Team OwnTeam( void )
{
	const int i = OwnIndex();
	if( i < 1 || i > MAX_PLAYERS )
		return tf_teams::Team::Unassigned;
	return tf_teams::FromDisplayName( g_PlayerExtraInfo[i].teamname );
}

bool TeamsNow( void )
{
	return tf_game_mode::HasTeams( (tf_game_mode::Mode)gHUD.m_tfMode );
}

void OnLine( const tf_chat::Line &l )
{
	char clock[8];
	Clock( clock, sizeof( clock ));
	if( g_history.Count() >= tf_chat_history::History::kCapacity )
		gEngfuncs.Con_DPrintf( "TFCHAT client history drop seq=%d\n", g_history.At( 0 ).seq );
	g_history.Add( l, clock, gHUD.m_flTime );
	const bool own = l.kind == tf_chat::LineKind::Player && ( ( g_ownChatId && l.chatId == g_ownChatId ) || ( l.senderSlot && l.senderSlot == OwnIndex() && !l.bot ));
	if( l.kind == tf_chat::LineKind::Player && !own )
	{
		static char sound[] = "misc/talk.wav";
		PlaySound( sound, tf_chat::kTickVolume );
	}
	gEngfuncs.Con_DPrintf( "TFCHAT client recv kind=%s from=%d channel=%s bot=%d tick=%d\n", l.kind == tf_chat::LineKind::Note ? "note" : "line", l.senderSlot, l.team ? "team" : "all", l.bot ? 1 : 0,
		( l.kind == tf_chat::LineKind::Player && !own ) ? 1 : 0 );
}

bool OnLegacyText( const char *text )
{
	if( gEngfuncs.GetMaxClients() <= 1 || !text )
		return false;
	std::string t = text;
	if( !t.empty() && (unsigned char)t[0] == 2 )	// the stock "color on" byte
		t.erase( 0, 1 );
	while( !t.empty() && ( t.back() == '\n' || t.back() == '\r' ))
		t.pop_back();
	// legacy text may carry any byte: keep only what the chat shows
	std::string clean;
	for( char c : t )
		if( tf_chat::AcceptChar( (unsigned char)c ))
			clean += c;
	if( (int)clean.size() > tf_chat::kMaxNoteText )
		clean.resize( tf_chat::kMaxNoteText );
	if( clean.empty())
		return true;
	tf_chat::Line n;
	n.kind = tf_chat::LineKind::Note;
	n.text = clean;
	OnLine( n );
	return true;
}

void Init( void )
{
	gEngfuncs.pfnRegisterVariable( "tf_chat_open", "0", 0 );	// not archived
	gEngfuncs.pfnRegisterVariable( "tf_chat_input", "", 0 );
	gEngfuncs.pfnRegisterVariable( "tf_chat_state", "0 0 0 0 0 0", 0 );
	gEngfuncs.pfnRegisterVariable( "tf_chat_history", "", 0 );	// P15co.2: the lines the open box shows
	gEngfuncs.pfnHookUserMsg( "TFChat", MsgChat );
	gEngfuncs.pfnHookUserMsg( "TFChatRoster", MsgRoster );
	gEngfuncs.pfnAddCommand( "tf_chat", Open_f );
	gEngfuncs.pfnAddCommand( "tf_chat_send", Send_f );
	gEngfuncs.pfnAddCommand( "tf_chat_closed", Closed_f );
	gEngfuncs.pfnAddCommand( "tf_chat_filter", Filter_f );
#ifdef TF_DEV_TESTS
	gEngfuncs.pfnAddCommand( "tf_dev_chat", Dev_f );
	gEngfuncs.pfnAddCommand( "tf_dev_chat_script", Script_f );
#endif
}

void Frame( void )
{
	// the open box: a line that arrived since the last publish goes to the menu (the history of the box follows the game)
	if( IsOpen() && g_history.Count() && g_history.At( g_history.Count() - 1 ).seq != g_publishedNewest )
		Publish();
#ifdef TF_DEV_TESTS
	if( g_scriptT0 < 0.0f )
		return;
	const float t = gEngfuncs.GetClientTime() - g_scriptT0;
	for( Step &st : g_steps )
		if( !st.done && t >= st.at )
		{
			st.done = true;
			gEngfuncs.Con_DPrintf( "TFCHAT script t=%.1f cmd=%s\n", t, st.cmd.c_str());
			gEngfuncs.pfnClientCmd( ( st.cmd + "\n" ).c_str());
		}
#endif
}

void VidInit( void )
{
	g_history.Clear();
	g_publishedNewest = -1;
	gEngfuncs.Cvar_Set( "tf_chat_history", "" );
	if( IsOpen())
	{
		gEngfuncs.pfnClientCmd( "menu_tfchat_close\n" );
		SetOpen( false );
	}
}
}
