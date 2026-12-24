/*
tf_server_list.cpp - Tactical Force P15ax.6: see tf_server_list.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_server_list.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace tf_server_list
{
namespace
{
std::string Val( const char *info, const char *key )
{
	char buf[256];
	return tf_handshake::InfoValue( info, key, buf, sizeof( buf )) ? std::string( buf ) : std::string();
}
bool SameId( const Row &a, const Row &b ) { return !strcmp( a.answer.id, b.answer.id ); }
}

int Model::IndexOf( const char *address ) const
{
	for( int i = 0; i < (int)m_rows.size(); i++ )
		if( m_rows[i].address == ( address ? address : "" ))
			return i;
	return -1;
}

const Row *Model::Find( const char *address ) const
{
	const int i = IndexOf( address );
	return i >= 0 ? &m_rows[i] : nullptr;
}

int Model::Pending( void ) const
{
	int n = 0;
	for( const Row &r : m_rows )
		if( r.state == RowState::Pending ) n++;
	return n;
}

void Model::Clear( void )
{
	m_rows.clear();
	m_removed = 0;
}

bool Model::Found( const char *address, const char *info, bool lan, int ping )
{
	if( !address || !address[0] || Val( info, "gamedir" ) != kGameDir )
		return false;
	const int i = IndexOf( address );
	Row *r;
	if( i >= 0 )
		r = &m_rows[i];
	else
	{
		m_rows.push_back( Row());
		r = &m_rows.back();
		r->address = address;
		r->state = RowState::Pending;
		r->favorite = false;
		r->verdict = tf_version::Verdict::Malformed;
		memset( &r->answer, 0, sizeof( r->answer ));
	}
	r->name = Val( info, "host" );
	r->map = Val( info, "map" );
	r->players = atoi( Val( info, "numcl" ).c_str());
	r->maxPlayers = atoi( Val( info, "maxcl" ).c_str());
	r->password = Val( info, "password" ) == "1";
	r->lan = lan || ( i >= 0 && r->lan );
	r->ping = ping;
	r->knownAlive = true;
	return true;
}

void Model::Handshake( const char *address, bool answered, const tf_handshake::Answer &a, tf_version::Verdict v )
{
	const int i = IndexOf( address );
	if( i < 0 )
		return;
	if( !answered )
	{
		m_rows.erase( m_rows.begin() + i );
		m_removed++;
		return;
	}
	Row &r = m_rows[i];
	r.answer = a;
	r.verdict = v;
	r.state = v == tf_version::Verdict::Accepted ? RowState::Ok : RowState::Greyed;
	// the same server seen twice (LAN and Internet, or two addresses): one row, the LAN one, else the lower ping
	for( int j = 0; j < (int)m_rows.size(); j++ )
	{
		if( j == i || m_rows[j].state == RowState::Pending || !SameId( m_rows[j], r ))
			continue;
		const Row &o = m_rows[j];
		const bool dropOther = r.lan != o.lan ? r.lan : r.ping <= o.ping;
		const int drop = dropOther ? j : i;
		const bool favorite = m_rows[i].favorite || m_rows[j].favorite;
		const std::string id = m_rows[i].answer.id;	// a copy: erase invalidates the references
		m_rows.erase( m_rows.begin() + drop );
		m_removed++;
		for( Row &x : m_rows )
			if( x.state != RowState::Pending && id == x.answer.id )
				x.favorite = favorite;
		return;
	}
}

void Model::Remove( const char *address )
{
	const int i = IndexOf( address );
	if( i >= 0 )
		m_rows.erase( m_rows.begin() + i );
}

void Model::SetFavorite( const char *address, bool favorite )
{
	const int i = IndexOf( address );
	if( i >= 0 )
		m_rows[i].favorite = favorite;
}

void Model::MarkUnconfirmed( const char *address )
{
	const int i = IndexOf( address );
	if( i >= 0 )
		m_rows[i].knownAlive = false;
}

bool Model::Passes( const Row &r, const char *modeFilter )
{
	if( !modeFilter || !modeFilter[0] || !strcmp( modeFilter, "All" ) || r.state == RowState::Pending )
		return true;
	return !strcmp( tf_handshake::DisplayName( r.answer ), modeFilter );	// P15cf.2: a Ghost match is "Ghost"
}

JoinCheck CheckJoin( const Row &listed, bool answered, const tf_handshake::Answer &now, tf_version::Verdict v )
{
	if( !answered )
		return JoinCheck::NoAnswer;
	if( v != tf_version::Verdict::Accepted )
		return JoinCheck::NotAccepted;
	if( listed.state != RowState::Pending )
	{
		if( now.gameplay != listed.answer.gameplay || now.ghost != listed.answer.ghost || now.zombie != listed.answer.zombie || tf_version::Compare( now.version, listed.answer.version ) != 0 )
			return JoinCheck::Changed;
	}
	return JoinCheck::Join;
}

int ChangeText( const Row &listed, const tf_handshake::Answer &now, char *out, int size )
{
	if( !out || size <= 0 )
		return 0;
	out[0] = '\0';
	const bool gp = listed.state != RowState::Pending && ( now.gameplay != listed.answer.gameplay || now.ghost != listed.answer.ghost || now.zombie != listed.answer.zombie );
	const bool ver = listed.state != RowState::Pending && tf_version::Compare( now.version, listed.answer.version ) != 0;
	if( !gp && !ver )
		return 0;
	char nv[24], ov[24];
	tf_version::Format( now.version, nv, sizeof( nv ));
	tf_version::Format( listed.answer.version, ov, sizeof( ov ));
	char gpText[96] = "", verText[96] = "";
	if( gp )
		snprintf( gpText, sizeof( gpText ), "now plays %s (was %s)", tf_handshake::DisplayName( now ), tf_handshake::DisplayName( listed.answer ));
	if( ver )
		snprintf( verText, sizeof( verText ), "%s Tactical Force %s (was %s)", gp ? "runs" : "now runs", nv, ov );
	const int n = snprintf( out, size, "This server %s%s%s. Join anyway?", gp ? gpText : "", ( gp && ver ) ? " and " : "", ver ? verText : "" );
	if( n < 0 || n >= size )
	{
		out[size - 1] = '\0';
		return (int)strlen( out );
	}
	return n;
}

int VersionReason( const char *clientVersion, tf_version::Verdict v, const tf_version::Range &r, char *out, int size )
{
	if( !out || size <= 0 )
		return 0;
	out[0] = '\0';
	if( v != tf_version::Verdict::TooOld && v != tf_version::Verdict::TooNew )
		return 0;
	char lo[24], hi[24], cv[24] = "";
	tf_version::Format( r.min, lo, sizeof( lo ));
	tf_version::Format( r.below, hi, sizeof( hi ));
	tf_version::Version c;
	if( clientVersion && tf_version::Parse( clientVersion, c ))
		tf_version::Format( c, cv, sizeof( cv ));
	const int n = snprintf( out, size, "Your version %s is too %s for this server (it accepts %s to below %s).", cv, v == tf_version::Verdict::TooOld ? "old" : "new", lo, hi );
	if( n < 0 || n >= size )
	{
		out[size - 1] = '\0';
		return (int)strlen( out );
	}
	return n;
}

bool NormalizeAddress( const char *typed, std::string &out )
{
	if( !typed )
		return false;
	size_t a = 0, b = strlen( typed );
	while( a < b && typed[a] == ' ' ) a++;
	while( b > a && typed[b - 1] == ' ' ) b--;
	if( a == b )
		return false;
	std::string s( typed + a, b - a );
	if( s.find( ' ' ) != std::string::npos || s.find( '\t' ) != std::string::npos )
		return false;
	// a port: after the last colon of a name or IPv4 address, after "]:" of an IPv6 address
	const bool v6 = s[0] == '[';
	const size_t colon = s.rfind( ':' );
	const bool hasPort = v6 ? ( s.find( "]:" ) != std::string::npos ) : ( colon != std::string::npos );
	out = hasPort ? s : s + ":" + std::to_string( kDefaultPort );
	return true;
}

bool IsLanAddress( const char *address )
{
	int a, b, c, d;
	if( !address || sscanf( address, "%d.%d.%d.%d", &a, &b, &c, &d ) != 4 )
		return false;
	return a == 10 || a == 127 || ( a == 192 && b == 168 ) || ( a == 172 && b >= 16 && b <= 31 ) || ( a == 169 && b == 254 );
}
}
