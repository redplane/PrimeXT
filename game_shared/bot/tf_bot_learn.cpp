/*
tf_bot_learn.cpp - Tactical Force P15ci.5d: the learning store of the climbs and high-ground trips (see tf_bot_learn.h)
Original Tactical Force code.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_learn.h"
#include <math.h>
#include <string.h>
#include <algorithm>

namespace tf_bot_learn
{
namespace
{
bool Finite( float v ) { return v == v && v - v == 0.0f; }
bool FiniteD( double v ) { return v == v && v - v == 0.0; }
int16_t Clamp16( float v ) { return (int16_t)( v < -32768.0f ? -32768.0f : ( v > 32767.0f ? 32767.0f : v )); }

struct Writer
{
	std::vector<uint8_t> &b;
	void U8( uint8_t v ) { b.push_back( v ); }
	void U16( uint16_t v ) { for( int i = 0; i < 2; i++ ) b.push_back( (uint8_t)( v >> ( 8 * i ))); }
	void U32( uint32_t v ) { for( int i = 0; i < 4; i++ ) b.push_back( (uint8_t)( v >> ( 8 * i ))); }
	void U64( uint64_t v ) { for( int i = 0; i < 8; i++ ) b.push_back( (uint8_t)( v >> ( 8 * i ))); }
	void F32( float f ) { uint32_t u; memcpy( &u, &f, 4 ); U32( u ); }
	void F64( double f ) { uint64_t u; memcpy( &u, &f, 8 ); U64( u ); }
	void K3( const Key3 &k ) { U16( (uint16_t)k.x ); U16( (uint16_t)k.y ); U16( (uint16_t)k.z ); }
};
struct Reader
{
	const uint8_t *p;
	size_t n, at;
	uint8_t U8( void ) { return p[at++]; }
	uint16_t U16( void ) { uint16_t v = 0; for( int i = 0; i < 2; i++ ) v |= (uint16_t)( p[at++] << ( 8 * i )); return v; }
	uint32_t U32( void ) { uint32_t v = 0; for( int i = 0; i < 4; i++ ) v |= (uint32_t)p[at++] << ( 8 * i ); return v; }
	uint64_t U64( void ) { uint64_t v = 0; for( int i = 0; i < 8; i++ ) v |= (uint64_t)p[at++] << ( 8 * i ); return v; }
	float F32( void ) { const uint32_t u = U32(); float f; memcpy( &f, &u, 4 ); return f; }
	double F64( void ) { const uint64_t u = U64(); double f; memcpy( &f, &u, 8 ); return f; }
	Key3 K3( void ) { Key3 k; k.x = (int16_t)U16(); k.y = (int16_t)U16(); k.z = (int16_t)U16(); return k; }
};
const uint8_t kMagic[8] = { 'T', 'F', 'C', 'L', 'I', 'M', 'B', 0 };
}

const char *TripResultName( TripResult r )
{
	switch( r )
	{
	case TripResult::Arrived: return "arrived";
	case TripResult::GaveUp: return "gaveup";
	case TripResult::Infected: return "infected";
	case TripResult::Killed: return "killed";
	case TripResult::RoundEnd: return "roundend";
	}
	return "?";
}

Key3 FloorKey( float x, float y, float z )
{
	Key3 k = { Clamp16( Finite( x ) ? floorf( x + 0.5f ) : 0.0f ), Clamp16( Finite( y ) ? floorf( y + 0.5f ) : 0.0f ), Clamp16( Finite( z ) ? floorf( z + 0.5f ) : 0.0f ) };
	return k;
}

Key3 StartCell( float x, float y, float z )
{
	Key3 k = { Clamp16( Finite( x ) ? floorf( x / kStartCellU ) : 0.0f ), Clamp16( Finite( y ) ? floorf( y / kStartCellU ) : 0.0f ), Clamp16( Finite( z ) ? floorf( z / kStartCellU ) : 0.0f ) };
	return k;
}

LinkKey MakeLinkKey( const Key3 &from, const Key3 &to ) { LinkKey k = { from, to }; return k; }

size_t Store::KeyHash::operator()( const LinkKey &k ) const
{
	uint64_t h = 1469598103934665603ull;
	const int16_t v[6] = { k.from.x, k.from.y, k.from.z, k.to.x, k.to.y, k.to.z };
	for( int i = 0; i < 6; i++ ) h = ( h ^ (uint16_t)v[i] ) * 1099511628211ull;
	return (size_t)h;
}
size_t Store::TKeyHash::operator()( const TripKey &k ) const
{
	uint64_t h = 1469598103934665603ull;
	const int16_t v[6] = { k.origin.x, k.origin.y, k.origin.z, k.dest.x, k.dest.y, k.dest.z };
	for( int i = 0; i < 6; i++ ) h = ( h ^ (uint16_t)v[i] ) * 1099511628211ull;
	h = ( h ^ (uint64_t)k.phase ) * 1099511628211ull;
	h = ( h ^ (uint64_t)k.originKind ) * 1099511628211ull;
	return (size_t)h;
}

Store::Store() { Clear(); }

void Store::Clear( void )
{
	m_now = 0.0;
	m_rev++;
	m_links.clear();
	m_trips.clear();
	m_walkW = 0.0f;
	m_walkMean = 1.0f;
	m_walkStamp = 0.0;
}

void Store::SetHalfLife( float s ) { m_halfLife = ( Finite( s ) && s > 0.0f ) ? s : kLearnHalfLifeS; }

void Store::Advance( double playS )
{
	if( FiniteD( playS ) && playS > 0.0 )
		m_now += playS;
}

float Store::Factor( double stamp ) const
{
	const double age = m_now - stamp;
	if( !( age > 0.0 ))
		return 1.0f;
	return (float)pow( 0.5, age / (double)m_halfLife );
}

void Store::Bring( LinkRec &r ) const
{
	const float f = Factor( r.stamp );
	r.w *= f; r.wOk *= f; r.wLink *= f;
	r.stamp = m_now;
}
void Store::Bring( TripRec &r ) const
{
	const float f = Factor( r.stamp );
	r.w *= f; r.wOk *= f; r.wInf *= f; r.s *= f;
	r.stamp = m_now;
}

void Store::CapLink( LinkRec &r )
{
	if( r.w > kWeightCap )
	{
		const float f = kWeightCap / r.w;
		r.w *= f; r.wOk *= f;
	}
	if( r.wLink > kWeightCap )
		r.wLink = kWeightCap;
}
void Store::CapTrip( TripRec &r )
{
	if( r.w > kWeightCap )
	{
		const float f = kWeightCap / r.w;
		r.w *= f; r.wOk *= f; r.wInf *= f; r.s *= f;
	}
}

void Store::Prune( void )
{
	for( auto it = m_links.begin(); it != m_links.end(); )
	{
		LinkRec r = it->second;
		Bring( r );
		if( r.w < kForgetW && r.wLink < kForgetW )
			it = m_links.erase( it );
		else
			++it;
	}
	for( auto it = m_trips.begin(); it != m_trips.end(); )
	{
		TripRec r = it->second;
		Bring( r );
		if( r.w < kForgetW )
			it = m_trips.erase( it );
		else
			++it;
	}
	while( (int)m_links.size() > kMaxLinkRecs )
	{
		auto lo = m_links.begin();
		for( auto it = m_links.begin(); it != m_links.end(); ++it )
			if( it->second.w < lo->second.w ) lo = it;
		m_links.erase( lo );
	}
	while( (int)m_trips.size() > kMaxTripRecs )
	{
		auto lo = m_trips.begin();
		for( auto it = m_trips.begin(); it != m_trips.end(); ++it )
			if( it->second.w < lo->second.w ) lo = it;
		m_trips.erase( lo );
	}
}

void Store::AddTry( const LinkKey &k, bool ok, float tryS, int reporter )
{
	if( (int)m_links.size() >= kMaxLinkRecs && m_links.find( k ) == m_links.end())
		Prune();
	if( (int)m_links.size() >= kMaxLinkRecs && m_links.find( k ) == m_links.end())
		return;
	LinkRec &r = m_links[k];
	Bring( r );
	const float wt = 1.0f;
	if( Finite( tryS ) && tryS >= 0.0f )
	{
		const float wn = r.w + wt;
		r.meanTryS = ( r.meanTryS * r.w + tryS * wt ) / wn;
	}
	r.w += wt;
	if( ok )
		r.wOk += wt;
	if( reporter > 0 && reporter < 256 )
	{
		bool have = false;
		for( int i = 0; i < 4; i++ )
			have = have || r.rep[i] == reporter;
		if( !have )
		{
			for( int i = 3; i > 0; i-- ) r.rep[i] = r.rep[i - 1];
			r.rep[0] = (uint8_t)reporter;
		}
	}
	CapLink( r );
	int nrep = 0;
	for( int i = 0; i < 4; i++ ) nrep += r.rep[i] != 0;
	// a link that keeps failing is closed for kReopenS of play (from its last try), then offered again; the decision is taken at the try, so the decay of the weight does not reopen it early
	const bool bad = r.w >= kCloseMinW * 0.99f && ( r.wOk / r.w ) < kCloseP && nrep >= 2;
	r.closedUntil = bad ? m_now + (double)kReopenS : 0.0;
	m_rev++;
}

void Store::AddLink( const LinkKey &k, float linkS )
{
	if( !Finite( linkS ) || linkS < 0.0f )
		return;
	if( (int)m_links.size() >= kMaxLinkRecs && m_links.find( k ) == m_links.end())
		Prune();
	if( (int)m_links.size() >= kMaxLinkRecs && m_links.find( k ) == m_links.end())
		return;
	LinkRec &r = m_links[k];
	Bring( r );
	const float wn = r.wLink + 1.0f;
	r.meanLinkS = ( r.meanLinkS * r.wLink + linkS ) / wn;
	r.wLink = wn;
	CapLink( r );
	m_rev++;
}

void Store::AddTrip( const TripKey &k, TripResult r, float runU )
{
	if( r == TripResult::RoundEnd )
		return;
	if( (int)m_trips.size() >= kMaxTripRecs && m_trips.find( k ) == m_trips.end())
		Prune();
	if( (int)m_trips.size() >= kMaxTripRecs && m_trips.find( k ) == m_trips.end())
		return;
	if( r == TripResult::Arrived && ( !Finite( runU ) || runU < 0.0f ))
		return;
	TripRec &t = m_trips[k];
	Bring( t );
	t.w += 1.0f;
	if( r == TripResult::Arrived )
	{
		const float wOkNew = t.wOk + 1.0f;
		const float d = runU - t.meanRunU;
		t.meanRunU += d / wOkNew;
		t.s += ( runU - t.meanRunU ) * d;		// West's weighted incremental variance, weight 1
		t.wOk = wOkNew;
	}
	else if( r == TripResult::Infected || r == TripResult::Killed )
		t.wInf += 1.0f;
	CapTrip( t );
	m_rev++;
}

void Store::AddWalk( float observedS, float plannedS )
{
	if( !Finite( observedS ) || !Finite( plannedS ) || observedS <= 0.0f || plannedS <= 0.0f )
		return;
	const float ratio = std::min( 3.0f, std::max( 0.5f, observedS / plannedS ));
	const float f = Factor( m_walkStamp );
	m_walkW *= f;
	m_walkStamp = m_now;
	m_walkMean = ( m_walkMean * m_walkW + ratio ) / ( m_walkW + 1.0f );
	m_walkW = std::min( kWeightCap, m_walkW + 1.0f );
	m_rev++;
}

float Store::WalkFactor( void ) const
{
	const float w = m_walkW * Factor( m_walkStamp );
	const float f = ( m_walkMean * w + 1.0f * 3.0f ) / ( w + 3.0f );
	return f < kWalkFactorMin ? kWalkFactorMin : ( f > kWalkFactorMax ? kWalkFactorMax : f );		// a wild record (a trip cut short, a test redirect) never makes the bots 40 % faster than they are
}

LinkEstimate Store::Link( const LinkKey &k ) const
{
	LinkEstimate e = { 0.75f, 1.0f - powf( 0.25f, (float)kClimbTries ), kClimbPriorS, false };
	const auto it = m_links.find( k );
	if( it == m_links.end())
		return e;
	LinkRec r = it->second;
	Bring( r );
	e.pTry = ( r.wOk + 3.0f ) / ( r.w + 4.0f );
	e.pWithinTries = 1.0f - powf( 1.0f - e.pTry, (float)kClimbTries );
	e.timeS = ( r.meanLinkS * r.wLink + kClimbPriorS * 1.0f ) / ( r.wLink + 1.0f );
	e.closed = m_now < r.closedUntil;
	return e;
}

bool Store::LinkRecord( const LinkKey &k, float &w, float &wOk, int &reporters ) const
{
	const auto it = m_links.find( k );
	if( it == m_links.end())
		return false;
	LinkRec r = it->second;
	Bring( r );
	w = r.w;
	wOk = r.wOk;
	reporters = 0;
	for( int i = 0; i < 4; i++ ) reporters += r.rep[i] != 0;
	return true;
}

bool Store::Trip( const TripKey &k, TripRecView &out ) const
{
	const auto it = m_trips.find( k );
	if( it == m_trips.end())
		return false;
	TripRec r = it->second;
	Bring( r );
	if( r.w < kForgetW )
		return false;
	out.w = r.w;
	out.wOk = r.wOk;
	out.meanRunU = r.meanRunU;
	out.sdRunU = r.wOk > 0.5f ? sqrtf( std::max( 0.0f, r.s ) / r.wOk ) : 0.0f;
	return true;
}

uint64_t Store::Fnv1a64( const uint8_t *data, size_t size )
{
	uint64_t h = 0xcbf29ce484222325ull;
	for( size_t i = 0; i < size; i++ )
		h = ( h ^ data[i] ) * 0x100000001b3ull;
	return h;
}

std::vector<uint8_t> Store::Serialize( const char *map, uint32_t bspSize, uint64_t bspHash ) const
{
	std::vector<uint8_t> out;
	Writer w = { out };
	for( int i = 0; i < 8; i++ ) w.U8( kMagic[i] );
	w.U32( (uint32_t)kFileVersion );
	w.U32( (uint32_t)kClimbModel );
	char name[32] = {};
	if( map ) strncpy( name, map, sizeof( name ) - 1 );
	for( int i = 0; i < 32; i++ ) w.U8( (uint8_t)name[i] );
	w.U32( bspSize );
	w.U64( bspHash );
	w.F64( m_now );
	// the records that matter (the lightest forgotten ones are left out)
	std::vector<std::pair<LinkKey, LinkRec>> links;
	for( const auto &kv : m_links )
	{
		LinkRec r = kv.second;
		Bring( r );
		if( r.w >= kForgetW || r.wLink >= kForgetW )
			links.push_back( { kv.first, r } );
	}
	std::vector<std::pair<TripKey, TripRec>> trips;
	for( const auto &kv : m_trips )
	{
		TripRec r = kv.second;
		Bring( r );
		if( r.w >= kForgetW )
			trips.push_back( { kv.first, r } );
	}
	std::sort( links.begin(), links.end(), []( const std::pair<LinkKey, LinkRec> &a, const std::pair<LinkKey, LinkRec> &b ) { return memcmp( &a.first, &b.first, sizeof( LinkKey )) < 0; } );
	std::sort( trips.begin(), trips.end(), []( const std::pair<TripKey, TripRec> &a, const std::pair<TripKey, TripRec> &b ) { return memcmp( &a.first, &b.first, sizeof( TripKey )) < 0; } );
	w.U32( (uint32_t)links.size() );
	w.U32( (uint32_t)trips.size() );
	w.U32( 1u );		// the map record
	for( const auto &kv : links )
	{
		w.K3( kv.first.from ); w.K3( kv.first.to );
		const LinkRec &r = kv.second;
		w.F32( r.w ); w.F32( r.wOk ); w.F32( r.wLink ); w.F32( r.meanTryS ); w.F32( r.meanLinkS );
		w.F32( (float)std::max( 0.0, r.closedUntil - m_now ));		// the seconds the link stays closed
		for( int i = 0; i < 4; i++ ) w.U8( r.rep[i] );
		w.U32( 0u );		// reserved
		w.U32( 0u );
	}
	for( const auto &kv : trips )
	{
		w.K3( kv.first.origin ); w.K3( kv.first.dest );
		w.U8( (uint8_t)kv.first.phase ); w.U8( kv.first.originKind );
		const TripRec &r = kv.second;
		w.F32( r.w ); w.F32( r.wOk ); w.F32( r.wInf ); w.F32( r.meanRunU ); w.F32( r.s ); w.F32( 0.0f );
	}
	{
		const float f = Factor( m_walkStamp );
		w.F32( m_walkW * f );
		w.F32( m_walkMean );
	}
	w.U64( Fnv1a64( out.data(), out.size()));
	return out;
}

bool Store::Parse( const uint8_t *data, size_t size, const char *map, uint32_t bspSize, uint64_t bspHash, const char **why )
{
	const char *dummy = nullptr;
	const char *&W = why ? *why : dummy;
	W = nullptr;
	if( !data || size < kHeaderBytes + kChecksumBytes + kWalkBytes )
	{
		W = "truncated";
		return false;
	}
	if( size > kMaxFileBytes )
	{
		W = "toobig";
		return false;
	}
	Reader r = { data, size, 0 };
	if( memcmp( data, kMagic, 8 ) != 0 )
	{
		W = "magic";
		return false;
	}
	r.at = 8;
	const uint32_t ver = r.U32(), model = r.U32();
	char name[33] = {};
	for( int i = 0; i < 32; i++ ) name[i] = (char)r.U8();
	const uint32_t size2 = r.U32();
	const uint64_t hash = r.U64();
	const double clock = r.F64();
	const uint32_t nLink = r.U32(), nTrip = r.U32(), nMap = r.U32();
	if( ver != (uint32_t)kFileVersion ) { W = "fileversion"; return false; }
	if( model != (uint32_t)kClimbModel ) { W = "model"; return false; }
	if( nLink > (uint32_t)kMaxLinkRecs || nTrip > (uint32_t)kMaxTripRecs || nMap != 1u ) { W = "counts"; return false; }
	const size_t need = kHeaderBytes + (size_t)nLink * kLinkBytes + (size_t)nTrip * kTripBytes + kWalkBytes + kChecksumBytes;
	if( need != size ) { W = "size"; return false; }
	uint64_t sum = 0;
	{
		Reader c = { data, size, size - kChecksumBytes };
		sum = c.U64();
	}
	if( sum != Fnv1a64( data, size - kChecksumBytes )) { W = "checksum"; return false; }
	if( !map || strncmp( name, map, 31 ) != 0 ) { W = "mapname"; return false; }
	if( size2 != bspSize ) { W = "bspsize"; return false; }
	if( hash != bspHash ) { W = "bsphash"; return false; }
	if( !FiniteD( clock ) || clock < 0.0 ) { W = "nonfinite"; return false; }
	std::unordered_map<LinkKey, LinkRec, KeyHash> links;
	std::unordered_map<TripKey, TripRec, TKeyHash> trips;
	auto Good = [&]( float v ) { return Finite( v ) && v >= 0.0f && v < 1e7f; };
	for( uint32_t i = 0; i < nLink; i++ )
	{
		LinkKey k;
		k.from = r.K3();
		k.to = r.K3();
		LinkRec rec;
		rec.w = r.F32(); rec.wOk = r.F32(); rec.wLink = r.F32(); rec.meanTryS = r.F32(); rec.meanLinkS = r.F32();
		const float age = r.F32();
		for( int j = 0; j < 4; j++ ) rec.rep[j] = r.U8();
		r.U32(); r.U32();
		if( !Good( rec.w ) || !Good( rec.wOk ) || !Good( rec.wLink ) || !Good( rec.meanTryS ) || !Good( rec.meanLinkS ) || !Good( age ))
		{
			W = "nonfinite";
			return false;
		}
		rec.w = std::min( rec.w, kWeightCap ); rec.wOk = std::min( rec.wOk, rec.w ); rec.wLink = std::min( rec.wLink, kWeightCap );
		rec.stamp = clock;
		rec.closedUntil = age > 0.0f ? clock + (double)age : 0.0;
		links[k] = rec;
	}
	for( uint32_t i = 0; i < nTrip; i++ )
	{
		TripKey k;
		k.origin = r.K3();
		k.dest = r.K3();
		const uint8_t ph = r.U8(), ok = r.U8();
		if( ph > 1 || ok > 1 ) { W = "values"; return false; }
		k.phase = (Phase)ph;
		k.originKind = ok;
		TripRec rec;
		rec.w = r.F32(); rec.wOk = r.F32(); rec.wInf = r.F32(); rec.meanRunU = r.F32(); rec.s = r.F32();
		r.F32();
		if( !Good( rec.w ) || !Good( rec.wOk ) || !Good( rec.wInf ) || !Good( rec.meanRunU ) || !Good( rec.s ))
		{
			W = "nonfinite";
			return false;
		}
		rec.w = std::min( rec.w, kWeightCap ); rec.wOk = std::min( rec.wOk, rec.w ); rec.wInf = std::min( rec.wInf, rec.w );
		rec.stamp = clock;
		trips[k] = rec;
	}
	const float ww = r.F32(), wm = r.F32();
	if( !Good( ww ) || !Good( wm ) || wm < 0.1f || wm > 10.0f ) { W = "nonfinite"; return false; }
	m_links.swap( links );
	m_trips.swap( trips );
	m_now = clock;
	m_walkW = std::min( ww, kWeightCap );
	m_walkMean = wm;
	m_walkStamp = clock;
	m_rev++;
	return true;
}

TripEstimate EstimateTrip( float routeCostU, float runSpeed, float walkFactor, const LinkEstimate *links, int nLinks, Phase ph, const TripRecView *rec )
{
	TripEstimate e = { 1e9f, 1e9f, 0.0f, false };
	if( !Finite( routeCostU ) || routeCostU < 0.0f || !Finite( runSpeed ) || runSpeed < 1.0f || !Finite( walkFactor ) || walkFactor <= 0.0f )
		return e;
	float tm = routeCostU / ( runSpeed * kTripSpeedShare ) * walkFactor;		// a factor above 1: the bots walk slower than the model says
	float pm = ph == Phase::Live ? kLivePriorP : 1.0f;
	for( int i = 0; links && i < nLinks; i++ )
	{
		tm += links[i].timeS;
		pm *= links[i].pWithinTries;
	}
	if( !rec || !( rec->w > 0.0f ))
	{
		e.T = tm;
		e.T80 = 1.2f * tm;
		e.P = pm;
		return e;
	}
	const float wOk = rec->wOk;
	e.T = ( wOk * rec->meanRunU / runSpeed + 2.0f * tm ) / ( wOk + 2.0f );
	const float sd = ( wOk * rec->sdRunU / runSpeed + 2.0f * 0.2f * tm ) / ( wOk + 2.0f );
	e.T80 = e.T + 0.84f * sd;
	e.P = ( wOk + 2.0f * pm ) / ( rec->w + 2.0f );
	e.fromRecord = true;
	return e;
}

float LinkExtraCostU( const LinkEstimate &e, float runSpeed )
{
	if( e.closed )
		return kClosedCostU;
	if( !Finite( e.pWithinTries ) || e.pWithinTries <= 0.0f || !Finite( e.timeS ) || !Finite( runSpeed ))
		return 0.0f;
	const float extra = ( e.timeS / e.pWithinTries - kClimbPriorS ) * runSpeed;
	return extra > 0.0f ? extra : 0.0f;
}

bool GoNow( float P, float T80, float availS )
{
	return Finite( P ) && Finite( T80 ) && Finite( availS ) && P >= kGoMinP && T80 <= availS;
}

bool UpgradeLive( float P, float T80, float quietS )
{
	return Finite( P ) && Finite( T80 ) && Finite( quietS ) && quietS >= kUpgradeQuietS && T80 <= kLiveTripMaxS && P >= kGoMinP;
}

bool GiveUp( float elapsedS, float T80, int triesSpentOnALink )
{
	if( triesSpentOnALink >= kClimbTries )
		return true;
	return Finite( elapsedS ) && Finite( T80 ) && elapsedS > T80 + kGiveUpSlackS;
}
}
