/*
tf_handshake_client.cpp - Tactical Force P15ax.5: see tf_handshake_client.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "extdll_menu.h"
#include "BaseMenu.h"
#include "Utils.h"
#include "tf_handshake_client.h"
#include <chrono>
#include <deque>
#include <string.h>
#include <stdio.h>

namespace
{
double NowMs( void ) { return std::chrono::duration<double, std::milli>( std::chrono::steady_clock::now().time_since_epoch()).count(); }

struct Entry
{
	netadr_t adr;
	CTFHandshakeQueue::Done cb;
	void *user;
	CTFHandshakeQueue::State state;
	int tries;
	int context;
	double firstMs;
};

std::deque<Entry> g_entries;	// queued and pending, in order
CTFHandshakeQueue g_queue;

void Finish( std::deque<Entry>::iterator it, CTFHandshakeQueue::State state, const tf_handshake::Answer *answer, tf_version::Verdict verdict )
{
	CTFHandshakeQueue::Result r;
	memset( &r, 0, sizeof( r ));
	r.state = state;
	r.tries = it->tries;
	r.ms = NowMs() - it->firstMs;
	r.verdict = verdict;
	if( answer )
		r.answer = *answer;
	const netadr_t adr = it->adr;
	CTFHandshakeQueue::Done cb = it->cb;
	void *user = it->user;
	g_entries.erase( it );

	char ver[24] = "-", lo[24] = "-", hi[24] = "-";
	if( answer )
	{
		tf_version::Format( answer->version, ver, sizeof( ver ));
		tf_version::Format( answer->accepts.min, lo, sizeof( lo ));
		tf_version::Format( answer->accepts.below, hi, sizeof( hi ));
	}
	Con_DPrintf( "TFHANDSHAKE client addr=%s state=%s tries=%d ms=%.0f version=%s accepts=%s..%s gameplay=\"%s\" verdict=%s\n", EngFuncs::NET_AdrToString( adr ),
		state == CTFHandshakeQueue::State::Answered ? "answered" : "no-answer", r.tries, r.ms, ver, lo, hi, answer ? tf_handshake::GameplayName( answer->gameplay ) : "-",
		state == CTFHandshakeQueue::State::Answered ? tf_version::VerdictName( verdict ) : "-" );
	if( cb )
		cb( adr, r, user );
}

void OnResponse( net_response_t *resp )
{
	Con_DPrintf( "TFHANDSHAKE response context=%d error=%d len=%d head=%.120s\n", resp->context, resp->error, resp->response ? (int)strlen( (const char *)resp->response ) : -1, resp->response ? (const char *)resp->response : "" );
	for( auto it = g_entries.begin(); it != g_entries.end(); ++it )
	{
		if( it->state != CTFHandshakeQueue::State::Pending || it->context != resp->context )
			continue;
		if( resp->error != NET_SUCCESS || !resp->response )
		{
			if( it->tries < tf_handshake::kTries )
			{
				it->state = CTFHandshakeQueue::State::Queued;	// the retry
				it->context = -1;
			}
			else
				Finish( it, CTFHandshakeQueue::State::NoAnswer, nullptr, tf_version::Verdict::Malformed );
			return;
		}
		tf_handshake::Answer a;
		if( !tf_handshake::ParseAnswer( (const char *)resp->response, a ))	// another game's rules, a missing or bad field: no answer at once
		{
			Finish( it, CTFHandshakeQueue::State::NoAnswer, nullptr, tf_version::Verdict::Malformed );
			return;
		}
		Finish( it, CTFHandshakeQueue::State::Answered, &a, tf_version::Check( CTFHandshakeQueue::ClientVersion(), a.accepts ));
		return;
	}
}
}

CTFHandshakeQueue &TFHandshake( void ) { return g_queue; }

void CTFHandshakeQueue::Request( const netadr_s &adr, Done cb, void *user )
{
	Entry e;
	e.adr = adr;
	e.cb = cb;
	e.user = user;
	e.state = State::Queued;
	e.tries = 0;
	e.context = -1;
	e.firstMs = NowMs();
	g_entries.push_back( e );
}

void CTFHandshakeQueue::CancelAll( void )
{
	for( const Entry &e : g_entries )
		if( e.state == State::Pending )
			EngFuncs::textfuncs.pNetAPI->CancelRequest( e.context );
	g_entries.clear();
}

int CTFHandshakeQueue::InFlight( void ) const
{
	int n = 0;
	for( const Entry &e : g_entries )
		if( e.state == State::Pending ) n++;
	return n;
}

int CTFHandshakeQueue::Waiting( void ) const
{
	int n = 0;
	for( const Entry &e : g_entries )
		if( e.state == State::Queued ) n++;
	return n;
}

void CTFHandshakeQueue::Frame( void )
{
	if( Waiting() > 0 )
		EngFuncs::textfuncs.pNetAPI->InitNetworking();	// the client sockets are opened only when something asked for them (a server list, a connect)
	// SendRequest may answer at once (an error) and so erase entries: after each start the scan begins again
	while( InFlight() < tf_handshake::kMaxInFlight )
	{
		Entry *next = nullptr;
		for( Entry &e : g_entries )
			if( e.state == State::Queued ) { next = &e; break; }
		if( !next )
			break;
		next->tries++;
		next->state = State::Pending;
		next->context = EngFuncs::RandomLong( 0, 0x7fffffff );	// the engine checks the context of an answer
		netadr_t adr = next->adr;
		const int context = next->context;
		EngFuncs::textfuncs.pNetAPI->SendRequest( context, NETAPI_REQUEST_RULES, 0, tf_handshake::kTryTimeout, &adr, OnResponse );
	}
}

tf_version::Version CTFHandshakeQueue::ClientVersion( void )
{
	tf_version::Version v = tf_version::kVersion;
#ifdef TF_DEV_TESTS
	tf_version::Version o;
	if( tf_version::Parse( EngFuncs::GetCvarString( "tf_dev_client_version" ), o ))
		v = o;
#endif
	return v;
}
