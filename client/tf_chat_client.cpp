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
#include "tf_chat_mute.h"
#include "tf_game_mode.h"
#include <time.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <string>
#include <vector>
#include <algorithm>

namespace tf_chat_client
{
namespace
{
tf_chat_history::History g_history;
int g_channel = 0;		// the channel the box opens on: the one selected when it last closed on this connection
tf_chat_history::Filter g_filter = tf_chat_history::Filter::All;	// P15co.2: the history filter of the box, kept through map changes, reset with the identity
int g_publishedNewest = -1;	// the newest history seq the open box was last sent (-1 = none yet): a change while open publishes again
int g_seq = 0;
tf_chat_mute::MuteSet g_mute;	// P15co.3: the chat ids this player muted on this connection (never saved; cleared with the identity)
struct RosterSlot { bool used = false; unsigned chatId = 0; bool bot = false; };
RosterSlot g_roster[MAX_PLAYERS + 1];	// P15co.3: who is connected, by slot (from TFChatRoster); the name and the team are read live
std::string g_publishedRoster;		// the roster text the open box was last sent
float g_nextRosterCheck = 0.0f;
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
	const int n = tf_chat_history::View( g_history, g_filter, g_mute, view, tf_chat_history::History::kCapacity );
	gEngfuncs.Cvar_Set( "tf_chat_history", tf_chat_bridge::EncodeHistory( view, n ).c_str());
	g_publishedNewest = g_history.Count() ? g_history.At( g_history.Count() - 1 ).seq : 0;
}

std::string SlotName( int slot )
{
	if( slot < 1 || slot > MAX_PLAYERS )
		return "";
	GetPlayerInfo( slot, &g_PlayerInfoList[slot] );
	const char *n = g_PlayerInfoList[slot].name;
	return n ? n : "";
}

// a roster slot is a connected player when the engine still knows his name
bool Connected( int slot )
{
	return slot >= 1 && slot <= MAX_PLAYERS && g_roster[slot].used && !SlotName( slot ).empty();
}

tf_teams::Team SlotTeam( int slot )
{
	return slot >= 1 && slot <= MAX_PLAYERS ? tf_teams::FromDisplayName( g_PlayerExtraInfo[slot].teamname ) : tf_teams::Team::Unassigned;
}

int SlotOfChatId( unsigned id )
{
	for( int i = 1; i <= MAX_PLAYERS; i++ )
		if( g_roster[i].used && g_roster[i].chatId == id )
			return i;
	return 0;
}

// the rows of the "Players and mute" panel: every connected player, sorted by team then name
std::vector<tf_chat_bridge::RosterRow> BuildRoster( void )
{
	std::vector<tf_chat_bridge::RosterRow> rows;
	const tf_teams::Team own = OwnTeam();
	for( int i = 1; i <= MAX_PLAYERS; i++ )
	{
		if( !Connected( i ))
			continue;
		tf_chat_bridge::RosterRow r;
		r.slot = i;
		r.chatId = g_roster[i].chatId;
		r.bot = g_roster[i].bot;
		const tf_teams::Team t = SlotTeam( i );
		r.teamId = t == tf_teams::Team::Rebel ? 1 : ( t == tf_teams::Team::SpecialForce ? 2 : 0 );
		if( i == g_ownSlot )
			r.relation = 3;
		else if( TeamsNow() && t != tf_teams::Team::Unassigned && own != tf_teams::Team::Unassigned )
			r.relation = t == own ? 1 : 2;
		r.muted = g_mute.Has( r.chatId );
		r.name = SlotName( i );
		rows.push_back( r );
	}
	std::sort( rows.begin(), rows.end(), []( const tf_chat_bridge::RosterRow &a, const tf_chat_bridge::RosterRow &b ) {
		if( a.teamId != b.teamId ) return a.teamId < b.teamId;
		return _stricmp( a.name.c_str(), b.name.c_str()) < 0;
	} );
	return rows;
}

int MutedAmongConnected( void )
{
	int n = 0;
	for( int i = 1; i <= MAX_PLAYERS; i++ )
		if( Connected( i ) && g_mute.Has( g_roster[i].chatId ))
			n++;
	return n;
}

void WriteRoster( void )
{
	g_publishedRoster = tf_chat_bridge::EncodeRoster( BuildRoster());
	gEngfuncs.Cvar_Set( "tf_chat_roster", g_publishedRoster.c_str());
}

void WriteState( void )
{
	tf_chat_bridge::State s;
	s.seq = ++g_seq;
	s.teamAllowed = tf_chat::TeamChannelAllowed( TeamsNow(), OwnTeam());
	s.channel = ( g_channel == 1 && s.teamAllowed ) ? 1 : 0;
	s.filter = g_filter == tf_chat_history::Filter::TeamOnly ? 1 : 0;
	s.mutedCount = MutedAmongConnected();
	s.ownChatId = g_ownChatId;
	gEngfuncs.Cvar_Set( "tf_chat_state", tf_chat_bridge::EncodeState( s ).c_str());
}

// the history first, then the state: the state's seq is what the menu watches, so it never sees a new seq with an old history
void Publish( void )
{
	WriteHistory();
	WriteRoster();
	WriteState();
}

// a local grey-green note for the muter only (never sent): subject 0, so no mute hides it
void LocalNote( const std::string &text )
{
	tf_chat::Line n;
	n.kind = tf_chat::LineKind::Note;
	n.text = text.size() > (size_t)tf_chat::kMaxNoteText ? text.substr( 0, tf_chat::kMaxNoteText ) : text;
	OnLine( n );
}

// the name to show for a chat id: the live name of a connected player, else the last name he used in a line
std::string NameOfChatId( unsigned id )
{
	const int slot = SlotOfChatId( id );
	if( slot && Connected( slot ))
		return SlotName( slot );
	for( int i = g_history.Count() - 1; i >= 0; i-- )
		if( g_history.At( i ).line.chatId == id && g_history.At( i ).line.kind == tf_chat::LineKind::Player )
			return g_history.At( i ).line.name;
	return "that player";
}

// op: true = mute. The notes go to the muter only; the server is told nothing (D3.1).
void DoMute( bool mute, unsigned id, const char *name )
{
	const char *result = "ok";
	if( id == 0 || id == g_ownChatId )
	{
		LocalNote( tf_chat_mute::kSelfText );
		result = "self";
	}
	else if( mute )
	{
		if( g_mute.Add( id ))
			LocalNote( tf_chat_mute::MutedText( name ));
		else
		{
			LocalNote( tf_chat_mute::AlreadyMutedText( name ));
			result = "already";
		}
	}
	else
	{
		if( g_mute.Remove( id ))
			LocalNote( tf_chat_mute::UnmutedText( name ));
		else
		{
			LocalNote( tf_chat_mute::NotMutedText( name ));
			result = "not-muted";
		}
	}
	gEngfuncs.Con_DPrintf( "TFCHAT client mute op=%s chatid=%u result=%s\n", mute ? "mute" : "unmute", id, result );
	if( IsOpen())
		Publish();
}

void Slash( const std::string &text )
{
	const tf_chat_mute::Parsed p = tf_chat_mute::ParseCommand( text.c_str());
	if( p.cmd == tf_chat_mute::Command::Usage )
	{
		LocalNote( tf_chat_mute::kUsageText );
		gEngfuncs.Con_DPrintf( "TFCHAT client slash cmd=usage\n" );
		return;
	}
	if( p.cmd != tf_chat_mute::Command::Mute && p.cmd != tf_chat_mute::Command::Unmute )
	{
		LocalNote( tf_chat_mute::UnknownCommandText( p.word.c_str()));
		gEngfuncs.Con_DPrintf( "TFCHAT client slash cmd=unknown word=%s\n", p.word.c_str());
		return;
	}
	std::vector<tf_chat_mute::Candidate> cand;
	for( int i = 1; i <= MAX_PLAYERS; i++ )
		if( Connected( i ))
			cand.push_back( { i, g_roster[i].chatId, SlotName( i ) } );
	int at = -1;
	const tf_chat_mute::Match m = tf_chat_mute::Resolve( p.name.c_str(), cand, g_ownSlot, at );
	const bool mute = p.cmd == tf_chat_mute::Command::Mute;
	if( m == tf_chat_mute::Match::Found )
		DoMute( mute, cand[at].chatId, cand[at].name.c_str());
	else if( m == tf_chat_mute::Match::Self )
		DoMute( mute, g_ownChatId, cand[at].name.c_str());
	else
	{
		LocalNote( m == tf_chat_mute::Match::Ambiguous ? tf_chat_mute::AmbiguousText( p.name.c_str()) : tf_chat_mute::NotFoundText( p.name.c_str()));
		gEngfuncs.Con_DPrintf( "TFCHAT client mute op=%s chatid=0 result=%s\n", mute ? "mute" : "unmute", m == tf_chat_mute::Match::Ambiguous ? "ambiguous" : "not-found" );
	}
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
	tf_chat::RosterMsg m;
	if( !tf_chat::DecodeRoster( (const unsigned char *)pbuf, iSize, m ))
	{
		gEngfuncs.Con_DPrintf( "TFCHAT client bad roster size=%d\n", iSize );
		return 1;
	}
	if( m.op == tf_chat::RosterOp::Full )
	{
		// a new connection (or another server) is a different (session, own chat id): the per-connection state restarts; a map change of the same connection keeps it
		if( !g_haveIdentity || m.session != g_session || m.yourChatId != g_ownChatId )
		{
			g_channel = 0;
			g_filter = tf_chat_history::Filter::All;
			g_mute.Clear();
			gEngfuncs.Con_DPrintf( "TFCHAT client identity new session=%u chatid=%u slot=%d\n", m.session, m.yourChatId, m.yourSlot );
		}
		g_session = m.session;
		g_ownChatId = m.yourChatId;
		g_ownSlot = m.yourSlot;
		g_haveIdentity = true;
		for( RosterSlot &r : g_roster )
			r = RosterSlot();	// the players follow as Put messages
#ifdef TF_DEV_TESTS
		if( g_scriptArmed && g_scriptT0 < 0.0f )
			g_scriptT0 = gEngfuncs.GetClientTime();
#endif
	}
	else
	{
		for( const tf_chat::RosterEntry &e : m.entries )
		{
			if( e.slot < 1 || e.slot > MAX_PLAYERS )
				continue;
			if( m.op == tf_chat::RosterOp::Put )
			{
				g_roster[e.slot].used = true;
				g_roster[e.slot].chatId = e.chatId;
				g_roster[e.slot].bot = e.bot;
			}
			else
				g_roster[e.slot] = RosterSlot();
		}
	}
	gEngfuncs.Con_DPrintf( "TFCHAT client roster op=%s entries=%d\n", m.op == tf_chat::RosterOp::Full ? "full" : ( m.op == tf_chat::RosterOp::Put ? "put" : "remove" ), (int)m.entries.size());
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
		Slash( text );	// /mute <name>, /unmute <name>; any other slash text is a note to him: it is never sent to the server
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

// tf_chat_mute <chatId> / tf_chat_unmute <chatId>: the Mute / Muted buttons of the players panel and the name bar of the history
void MuteId_f( bool mute )
{
	if( !InGame() || gEngfuncs.Cmd_Argc() < 2 )
		return;
	const unsigned id = (unsigned)strtoul( gEngfuncs.Cmd_Argv( 1 ), NULL, 10 );
	DoMute( mute, id, NameOfChatId( id ).c_str());
}
void Mute_f( void ) { MuteId_f( true ); }
void Unmute_f( void ) { MuteId_f( false ); }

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
	const bool onRoster = gEngfuncs.Cmd_Argc() > 2 && !strcmp( gEngfuncs.Cmd_Argv( 2 ), "roster" );	// a second argument "roster": the times count from the next TFChatRoster (arm it before a disconnect to script the next connection)
	g_scriptT0 = ( !onRoster && ( g_haveIdentity || ( gEngfuncs.Cmd_Argc() > 2 && !strcmp( gEngfuncs.Cmd_Argv( 2 ), "now" )))) ? gEngfuncs.GetClientTime() : -1.0f;	// armed before the connection is up: the times count from the first TFChatRoster; a second argument "now" starts at once (single-player has no roster)
	g_scriptArmed = true;
	std::string all = gEngfuncs.Cmd_Argc() > 1 ? gEngfuncs.Cmd_Argv( 1 ) : "";
	if( !all.empty() && all[0] == '@' )
		all = gEngfuncs.pfnGetCvarString( "tf_dev_chat_post" );	// "@": the steps are in the cvar tf_dev_chat_post (a step cannot carry a quoted script inside a quoted script)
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
	if( !strcmp( what, "roster" ))
	{
		// tf_dev_chat roster: the connected players as the client knows them, with the mute flag
		const std::vector<tf_chat_bridge::RosterRow> rows = BuildRoster();
		for( const tf_chat_bridge::RosterRow &r : rows )
			gEngfuncs.Con_Printf( "TFCHATROSTER slot=%d chatid=%u bot=%d team=%d relation=%d muted=%d name=\"%s\"\n", r.slot, r.chatId, r.bot ? 1 : 0, r.teamId, r.relation, r.muted ? 1 : 0, r.name.c_str());
		gEngfuncs.Con_Printf( "TFCHATROSTERSUM players=%d muted=%d ownslot=%d ownchatid=%u\n", (int)rows.size(), g_mute.Count(), g_ownSlot, g_ownChatId );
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
			gEngfuncs.Con_Printf( "TFCHATLINE %d [%s] kind=%s muted=%d chatid=%u team=%d bot=%d from=%d teamid=%d name=\"%s\" text=\"%s\"\n", e.seq, e.clock, e.line.kind == tf_chat::LineKind::Note ? "note" : "line", g_mute.Has( e.line.chatId ) ? 1 : 0, e.line.chatId, e.line.team ? 1 : 0, e.line.bot ? 1 : 0,
				e.line.senderSlot, e.line.teamId, e.line.name.c_str(), e.line.text.c_str());
		}
	}
}
#endif
}

tf_chat_history::History &History( void ) { return g_history; }

int Floating( float now, const tf_chat_history::Entry **out, int cap )
{
	return g_history.Floating( now, g_mute, out, cap );
}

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
	if( l.kind == tf_chat::LineKind::Player && !own && !g_mute.Has( l.chatId ))
	{
		static char sound[] = "misc/talk.wav";
		PlaySound( sound, tf_chat::kTickVolume );
	}
	gEngfuncs.Con_DPrintf( "TFCHAT client recv kind=%s from=%d channel=%s bot=%d tick=%d\n", l.kind == tf_chat::LineKind::Note ? "note" : "line", l.senderSlot, l.team ? "team" : "all", l.bot ? 1 : 0,
		( l.kind == tf_chat::LineKind::Player && !own && !g_mute.Has( l.chatId )) ? 1 : 0 );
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
	gEngfuncs.pfnRegisterVariable( "tf_chat_roster", "", 0 );	// P15co.3: the players of the "Players and mute" panel
	gEngfuncs.pfnHookUserMsg( "TFChat", MsgChat );
	gEngfuncs.pfnHookUserMsg( "TFChatRoster", MsgRoster );
	gEngfuncs.pfnAddCommand( "tf_chat", Open_f );
	gEngfuncs.pfnAddCommand( "tf_chat_send", Send_f );
	gEngfuncs.pfnAddCommand( "tf_chat_closed", Closed_f );
	gEngfuncs.pfnAddCommand( "tf_chat_filter", Filter_f );
	gEngfuncs.pfnAddCommand( "tf_chat_mute", Mute_f );
	gEngfuncs.pfnAddCommand( "tf_chat_unmute", Unmute_f );
#ifdef TF_DEV_TESTS
	gEngfuncs.pfnAddCommand( "tf_dev_chat", Dev_f );
	gEngfuncs.pfnAddCommand( "tf_dev_chat_script", Script_f );
	gEngfuncs.pfnRegisterVariable( "tf_dev_chat_post", "", 0 );
#endif
}

void Frame( void )
{
	// the open box: a line that arrived since the last publish goes to the menu (the history of the box follows the game)
	if( IsOpen())
	{
		bool changed = g_history.Count() && g_history.At( g_history.Count() - 1 ).seq != g_publishedNewest;
		// a name, a team or a connection changes the players panel: checked twice a second while open
		if( !changed && gHUD.m_flTime >= g_nextRosterCheck )
		{
			g_nextRosterCheck = gHUD.m_flTime + 0.5f;
			changed = tf_chat_bridge::EncodeRoster( BuildRoster()) != g_publishedRoster;
		}
		if( changed )
			Publish();
	}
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
