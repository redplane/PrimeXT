/*
tf_handshake_client.h - Tactical Force P15ax.5: the client side of the Tactical Force handshake (menu DLL), used by the server list of P15ax.6
Asks a server for its rules (the engine's NETAPI_REQUEST_RULES, the query a stock server already answers) and reads the answer with tf_handshake::ParseAnswer.
A try waits tf_handshake::kTryTimeout seconds; one retry; then "no answer". At most tf_handshake::kMaxInFlight handshakes are in flight, the rest wait in the queue.
*/
#pragma once

#include "tf_handshake.h"

struct netadr_s;

class CTFHandshakeQueue
{
public:
	enum class State : unsigned char { Queued = 0, Pending, Answered, NoAnswer };
	struct Result
	{
		State state;
		int tries;	// tries used (1 or 2)
		double ms;	// from the first try to the end
		tf_handshake::Answer answer;	// valid when state is Answered
		tf_version::Verdict verdict;	// this client's version against the server's range; valid when Answered
	};
	typedef void ( *Done )( const struct netadr_s &adr, const Result &r, void *user );

	// queues a handshake. A request for an address that is already queued or in flight shares its handshake (every callback is called when it ends): one handshake
	// per address at a time. knownAlive: the address answered an info query (a timeout may then be a busy server: tf_handshake::kTriesKnownAlive tries).
	void Request( const struct netadr_s &adr, Done cb, void *user, bool knownAlive = false );
	void CancelAll( void );	// a refresh, or the screen closing: nothing is called back
	void Frame( void );	// starts queued tries up to kMaxInFlight, paced (tf_handshake.h: one new address per kStartGap, kMinGapSameAddress between two tries to one address); the screen calls it every frame
	int InFlight( void ) const;
	int Waiting( void ) const;	// queued, not started
	bool Idle( void ) const { return InFlight() == 0 && Waiting() == 0; }

	static void SetLegacy( bool on );	// test build: the P15ax.5 behaviour (no coalescing, no pacing, no extra try), to show the cause of the flood result
	static tf_version::Version ClientVersion( void );	// kVersion, or tf_dev_client_version when it parses (test build)
};

CTFHandshakeQueue &TFHandshake( void );	// the one queue of the menu
