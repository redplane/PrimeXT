/*
tf_npc_break.cpp - Tactical Force P14g: the rules for breaking a destroyable obstacle (engine-free)
*/
#include "tf_npc_break.h"
#include <math.h>

namespace tf_npc_break
{
using tf_nav::Vec3;

namespace
{
float Clamp( float v, float lo, float hi, float def )
{
	if( v != v )
		return def;
	return v < lo ? lo : ( v > hi ? hi : v );
}
float PointToBox( const Vec3 &p, const Vec3 &mn, const Vec3 &mx )
{
	const float dx = p.x < mn.x ? mn.x - p.x : ( p.x > mx.x ? p.x - mx.x : 0.0f );
	const float dy = p.y < mn.y ? mn.y - p.y : ( p.y > mx.y ? p.y - mx.y : 0.0f );
	const float dz = p.z < mn.z ? mn.z - p.z : ( p.z > mx.z ? p.z - mx.z : 0.0f );
	return sqrtf( dx * dx + dy * dy + dz * dz );
}
}

float ClampChance( float percent ) { return Clamp( percent, 0.0f, 100.0f, kDefaultChance ); }
float ClampMaxHealth( float health ) { return Clamp( health, 1.0f, 100000.0f, kDefaultMaxHealth ); }
float ClampGiveUp( float seconds ) { return Clamp( seconds, 5.0f, 120.0f, kDefaultGiveUp ); }

bool Qualifies( const BreakableInfo &b, float maxHealth )
{
	if( !b.isBreakable && !b.isPushableBreakable )
		return false;
	if( b.triggerOnly || !b.takesDamage )
		return false;
	if( !( b.health > 0.0f ) || b.health > maxHealth )
		return false;
	return b.material != kMaterialUnbreakableGlass;
}

bool ExplosiveSafe( const Vec3 &npc, const Vec3 &boxMin, const Vec3 &boxMax, float magnitude, const Vec3 *allies, int allyCount )
{
	if( !( magnitude > 0.0f ))
		return true;
	const float radius = magnitude * kBlastScale;
	if( PointToBox( npc, boxMin, boxMax ) < radius )
		return false;
	if( allies )
		for( int i = 0; i < allyCount; i++ )
			if( PointToBox( allies[i], boxMin, boxMax ) < radius )
				return false;
	return true;
}

float BreakCost( float health, float weaponDps, float runSpeed )
{
	if( !( health > 0.0f ))
		return 0.0f;
	if( !( weaponDps > 0.0f ))
		return kHugeCost;
	const float speed = runSpeed > 0.0f ? runSpeed : 0.0f;
	const float cost = health / weaponDps * speed;
	return cost > kHugeCost ? kHugeCost : cost;
}

bool NeedsRoll( const SearchOutcome &clear, const SearchOutcome &brk )
{
	return clear.found && brk.found && brk.usesBreakable && brk.cost < clear.cost;
}

Choice Decide( const SearchOutcome &clear, const SearchOutcome &brk, GoalKind kind, float roll, float chancePercent )
{
	if( !clear.found )
	{
		if( !brk.found || kind == GoalKind::Patrol || kind == GoalKind::Wander )
			return Choice::NoPath;
		return Choice::Break;
	}
	if( !NeedsRoll( clear, brk ))
		return Choice::Detour;
	return roll < ClampChance( chancePercent ) ? Choice::Break : Choice::Detour;
}

bool RollMemo::Lookup( int serial, int goalId, float now, bool &broke ) const
{
	for( const Entry &e : m_e )
		if( e.used && e.serial == serial && e.goalId == goalId && now >= e.time && now - e.time < kMemoSeconds )
		{
			broke = e.broke;
			return true;
		}
	return false;
}

void RollMemo::Store( int serial, int goalId, float now, bool broke )
{
	int slot = -1;
	for( int i = 0; i < 4; i++ )
		if( m_e[i].used && m_e[i].serial == serial && m_e[i].goalId == goalId )
			slot = i;
	if( slot < 0 )
		for( int i = 0; i < 4 && slot < 0; i++ )
			if( !m_e[i].used )
				slot = i;
	if( slot < 0 )
	{
		slot = 0;
		for( int i = 1; i < 4; i++ )
			if( m_e[i].seq < m_e[slot].seq )
				slot = i;
	}
	m_e[slot].serial = serial;
	m_e[slot].goalId = goalId;
	m_e[slot].time = now;
	m_e[slot].broke = broke;
	m_e[slot].used = true;
	m_e[slot].seq = ++m_seq;
}

void RollMemo::Clear( void )
{
	for( Entry &e : m_e )
		e.used = false;
	m_seq = 0;
}

bool ShouldGiveUp( const GiveUp &g, float now, float giveupSeconds, float healthNow )
{
	if( now - g.started >= ClampGiveUp( giveupSeconds ))
		return true;
	return g.magazines >= kGiveUpMagazines && !( healthNow < g.healthAtStart );
}

void NoteMagazine( GiveUp &g, float healthNow )
{
	if( healthNow < g.healthAtStart )
	{
		g.healthAtStart = healthNow;
		g.magazines = 0;
	}
	else
		g.magazines++;
}

int AimPoints( const Vec3 &mins, const Vec3 &maxs, Vec3 *out )
{
	const Vec3 c = tf_nav::MakeVec3(( mins.x + maxs.x ) * 0.5f, ( mins.y + maxs.y ) * 0.5f, ( mins.z + maxs.z ) * 0.5f );
	const Vec3 h = tf_nav::MakeVec3(( maxs.x - mins.x ) * 0.125f, ( maxs.y - mins.y ) * 0.125f, ( maxs.z - mins.z ) * 0.125f );
	int n = 0;
	out[n++] = c;
	for( int sx = -1; sx <= 1; sx += 2 )
		for( int sy = -1; sy <= 1; sy += 2 )
			for( int sz = -1; sz <= 1; sz += 2 )
				out[n++] = tf_nav::MakeVec3( c.x + sx * h.x, c.y + sy * h.y, c.z + sz * h.z );
	return n;
}
}
