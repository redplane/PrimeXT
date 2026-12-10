/*
tf_handshake_client.cpp - Tactical Force P15ax.5 / P15ax.6: see tf_handshake_client.h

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
#include <vector>
#include <string.h>
#include <stdio.h>

namespace
{
double NowSec( void ) { return std::chrono::duration<double>( std::chrono::steady_clock::now().time_since_epoch()).count(); }

struct Waiter { CTFHandshakeQueue::Done cb; void *user; };

struct Entry
{
	netadr_t adr;
	std::vector<Waiter> waiters;
	CTFHandshakeQueue::State state;
	int tries;
	int context;
	double firstSec;	// the first request
	double lastSendSec;	// the last try sent
	double notBefore;	// a queued try does not start before this
	bool knownAlive;
};

std::deque<Entry> g_entries;	// queued and pending, in order of arrival
CTFHandshakeQueue g_queue;
double g_nextStart = 0.0;	// the next new address may start at this time
bool g_legacy = false;

int TriesFor( const Entry &e ) { return g_legacy ? tf_handshake::kTries : tf_handshake::TriesAllowed( e.knownAlive ); }

void Finish( std::deque<Entry>::iterator it, CTFHandshakeQueue::State state, const tf_handshake::Answer *answer, tf_version::Verdict verdict )
{
	CTFHandshakeQueue::Result r;
	memset( &r, 0, sizeof( r ));
	r.state = state;
	r.tries = it->tries;
	r.ms = ( NowSec() - it->firstSec ) * 1000.0;
	r.verdict = verdict;
	if( answer )
		r.answer = *answer;
	const netadr_t adr = it->adr;
	std::vector<Waiter> waiters = it->waiters;
	g_entries.erase( it );

	char ver[24] = "-", lo[24] = "-", hi[24] = "-";
	if( answer )
	{
		tf_version::Format( answer->version, ver, sizeof( ver ));
		tf_version::Format( answer->accepts.min, lo, sizeof( lo ));
		tf_version::Format( answer->accepts.below, hi, sizeof( hi ));
	}
	Con_DPrintf( "TFHANDSHAKE client addr=%s state=%s tries=%d ms=%.0f version=%s accepts=%s..%s gameplay=%s%s%s verdict=%s waiters=%d" "\n", EngFuncs::NET_AdrToString( adr ),
		state == CTFHandshakeQueue::State::Answered ? "answered" : "no-answer", r.tries, r.ms, ver, lo, hi, answer ? "\"" : "-", answer ? tf_handshake::GameplayName( answer->gameplay ) : "", answer ? "\"" : "",
		state == CTFHandshakeQueue::State::Answered ? tf_version::VerdictName( verdict ) : "-", (int)waiters.size());
	for( const Waiter &w : waiters )
		if( w.cb )
			w.cb( adr, r, w.user );
}

void OnResponse( net_response_t *resp )
{
	for( auto it = g_entries.begin(); it != g_entries.end(); ++it )
	{
		if( it->state != CTFHandshakeQueue::State::Pending || it->context != resp->context )
			continue;
		if( resp->error != NET_SUCCESS || !resp->response )
		{
			if( it->tries < TriesFor( *it ))
			{
				// a timeout is not an answer: try again (a known-alive server gets one more, after a back-off); never closer than the bucket gap to the last try
				it->state = CTFHandshakeQueue::State::Queued;
				it->context = -1;
				if( !g_legacy )
				{
					const double now = NowSec();
					double at = now + tf_handshake::RetryDelay( it->tries, it->knownAlive );
					if( at < it->lastSendSec + tf_handshake::kMinGapSameAddress )
						at = it->lastSendSec + tf_handshake::kMinGapSameAddress;
					it->notBefore = at;
				}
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

void CTFHandshakeQueue::SetLegacy( bool on ) { g_legacy = on; }

void CTFHandshakeQueue::Request( const netadr_s &adr, Done cb, void *user, bool knownAlive )
{
	if( !g_legacy )
	{
		for( Entry &e : g_entries )
			if( EngFuncs::textfuncs.pfnCompareAdr( &e.adr, &adr ) == 0 )
			{
				e.waiters.push_back( { cb, user } );
				e.knownAlive = e.knownAlive || knownAlive;
				return;
			}
	}
	Entry e;
	e.adr = adr;
	e.waiters.push_back( { cb, user } );
	e.state = State::Queued;
	e.tries = 0;
	e.context = -1;
	e.firstSec = NowSec();
	e.lastSendSec = 0.0;
	e.notBefore = 0.0;
	e.knownAlive = knownAlive;
	g_entries.push_back( e );
}

void CTFHandshakeQueue::CancelAll( void )
{
	std::deque<Entry> pending;
	pending.swap( g_entries );	// a cancel calls the response function: with the list already empty it finds nothing
	for( const Entry &e : pending )
		if( e.state == State::Pending )
			EngFuncs::textfuncs.pNetAPI->CancelRequest( e.context );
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
		const double now = NowSec();
		Entry *next = nullptr;
		for( Entry &e : g_entries )
		{
			if( e.state != State::Queued )
				continue;
			if( !g_legacy && ( e.notBefore > now || ( e.tries == 0 && g_nextStart > now )))
				continue;	// paced: not yet
			next = &e;
			break;
		}
		if( !next )
			break;
		next->tries++;
		next->state = State::Pending;
		next->lastSendSec = now;
		next->context = EngFuncs::RandomLong( 0, 0x7fffffff );	// the engine checks the context of an answer
		if( next->tries == 1 && !g_legacy )
			g_nextStart = now + tf_handshake::kStartGap;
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
