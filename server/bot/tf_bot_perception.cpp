/*
tf_bot_perception.cpp - Tactical Force P15o phase B: bot perception (see tf_bot_perception.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "monsters.h"
#include "soundent.h"
#include "gamerules.h"
#include "gamerules/tf_mode.h"
#include "tf_vip_server.h"
#include "tf_radar.h"
#include "tf_bomb_vis.h"
#include "weapons/tf_weapon_registry.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_perception.h"
#include "bot/tf_bot_combat.h"
#include "entities/armoury_entity.h"
#include <string.h>
#include <math.h>

namespace
{
cvar_t tf_bot_fov = { "tf_bot_fov", "100", FCVAR_SERVER };
cvar_t tf_bot_trace_budget = { "tf_bot_trace_budget", "600", FCVAR_SERVER };
cvar_t tf_bot_pickup_weapons = { "tf_bot_pickup_weapons", "0", FCVAR_SERVER };

float g_windowStart = 0.0f;
int g_traces = 0;

bool TakeTrace( void )		// one perception trace out of the shared per-second budget
{
	if( gpGlobals->time - g_windowStart >= 1.0f || gpGlobals->time < g_windowStart )
	{
		g_windowStart = gpGlobals->time;
		g_traces = 0;
	}
	if( g_traces >= (int)tf_bot_trace_budget.value )
		return false;
	g_traces++;
	return true;
}

bool IsHostileMonster( CBasePlayer *pl, CBaseEntity *e )
{
	if( !( e->pev->flags & FL_MONSTER ) || e->pev->deadflag != DEAD_NO || e->pev->health <= 0 )
		return false;
	const int rel = pl->IRelationship( e );
	return rel == R_DL || rel == R_HT || rel == R_NM;
}

bool IsHostilePlayer( CBasePlayer *pl, CBaseEntity *e )
{
	if( !e->IsPlayer() || e == pl || e->pev->deadflag != DEAD_NO || e->pev->health <= 0 )
		return false;
	if( g_pGameRules && g_pGameRules->PlayerRelationship( pl, e ) == GR_TEAMMATE )
		return false;
	return true;
}
}

bool tf_bot_perception::IsHostile( CBasePlayer *bot, CBaseEntity *e )
{
	return bot && e && IsHostilePlayer( bot, e );
}

float tf_bot_perception::Fov( void )
{
	const float f = tf_bot_fov.value;
	return f < 60.0f ? 60.0f : ( f > 140.0f ? 140.0f : f );
}

int tf_bot_perception::FindWeaponsInReach( CBasePlayer *pl, int slot, const char *skipClass, float radius, WeaponSpot *out, int max )
{
	int n = 0;
	float dist[8];
	if( max > 8 ) max = 8;
	CBaseEntity *it = nullptr;
	while(( it = UTIL_FindEntityInSphere( it, pl->pev->origin, radius )) != nullptr )
	{
		if( it->pev->flags & FL_KILLME )
			continue;
		const char *cn = STRING( it->pev->classname );
		const char *wc = nullptr;
		if( !strcmp( cn, "weaponbox" ))
		{
			if( it->pev->owner == pl->edict() || !( it->pev->flags & FL_ONGROUND ))
				continue;		// the box the bot dropped itself, or one still in the air
			CWeaponBox *box = (CWeaponBox *)it;
			if( box->TF_IsBomb())
				continue;
			for( int s = 0; s < MAX_ITEM_TYPES && !wc; s++ )
			{
				CBasePlayerItem *bi = box->m_rgpPlayerItems[s];
				if( !bi || bi->TF_IsBomb() || bi->iWeaponID() <= 0 || bi->iWeaponID() >= MAX_WEAPONS || CBaseWeaponContext::ItemInfoArray[bi->iWeaponID()].iSlot != slot )
					continue;
				const tf_weapon_registry::WeaponEntry *bwe = tf_weapon_registry::FindById( bi->iWeaponID());
				if( bwe && !tf_weapon_registry::BotMayCarry( bwe->weaponClass ))
					continue;		// P15az.5 (D12): a bot never walks to a shield
				if( tf_vip_server::Banned( pl, bi->iWeaponID()))
					continue;		// P15ba.4: nor to a weapon the VIP round bans
				CBasePlayerWeapon *gun = (CBasePlayerWeapon *)bi->GetWeaponPtr();
				if( gun && gun->m_pWeaponContext && gun->iMaxClip() > 0 && tf_bot::MagazineLow( gun->m_pWeaponContext->m_iClip, gun->iMaxClip()))
					continue;		// a dropped weapon with an empty or nearly empty magazine does not help
				wc = STRING( bi->pev->classname );
			}
		}
		else if( !strcmp( cn, "armoury_entity" ))
		{
			CArmoury *a = (CArmoury *)it;
			const char *c = a->HasItem() ? a->WeaponClassname() : nullptr;
			const tf_weapon_registry::WeaponEntry *we = c ? tf_weapon_registry::FindByClassname( c ) : nullptr;
			if( we && we->weaponClass != tf_weapon_registry::WeaponClass::Equipment && tf_weapon_registry::BotMayCarry( we->weaponClass ) && CBaseWeaponContext::ItemInfoArray[we->weaponId].iSlot == slot && !tf_vip_server::Banned( pl, we->weaponId ))
				wc = c;
		}
		if( !wc || ( skipClass && !strcmp( wc, skipClass )))
			continue;
		const float d = ( it->pev->origin - pl->pev->origin ).Length();
		int at = n;
		while( at > 0 && dist[at - 1] > d )
			at--;
		if( at >= max )
			continue;
		const int last = n < max ? n : max - 1;
		for( int k = last; k > at; k-- )
		{
			out[k] = out[k - 1];
			dist[k] = dist[k - 1];
		}
		out[at].ent = it->entindex();
		out[at].pos = it->pev->origin;
		strncpy( out[at].classname, wc, sizeof( out[at].classname ) - 1 );
		out[at].classname[sizeof( out[at].classname ) - 1] = 0;
		dist[at] = d;
		if( n < max ) n++;
	}
	return n;
}

bool tf_bot_perception::ShotPasses( CBasePlayer *shooter, const Vector &from, const Vector &to, int targetEnt )
{
	Vector start = from;
	edict_t *ignore = shooter->edict();
	for( int pass = 0; pass < 4; pass++ )
	{
		TraceResult tr;
		UTIL_TraceLine( start, to, dont_ignore_monsters, dont_ignore_glass, ignore, &tr );
		if( tr.flFraction >= 1.0f )
			return true;
		CBaseEntity *hit = tr.pHit ? CBaseEntity::Instance( tr.pHit ) : nullptr;
		if( !hit )
			return false;
		if( hit->entindex() == targetEnt )
			return true;
		if( strcmp( STRING( hit->pev->classname ), "func_breakable" ) || hit->pev->health <= 0 )
			return false;		// a solid wall, a door, the world, anything else: the shot does not pass (no wall penetration)
		start = tr.vecEndPos + ( to - from ).Normalize() * 2.0f;
		ignore = hit->edict();
	}
	return false;
}

bool tf_bot_perception::PickupEnabled( void )
{
	return tf_bot_pickup_weapons.value != 0.0f;
}

int tf_bot_perception::TracesUsedThisSecond( void )
{
	return g_traces;
}

void tf_bot_perception::RegisterCvars( void )
{
	CVAR_REGISTER( &tf_bot_fov );
	CVAR_REGISTER( &tf_bot_trace_budget );
	CVAR_REGISTER( &tf_bot_pickup_weapons );
}

bool tf_bot_perception::Sees( CBasePlayer *viewer, CBaseEntity *target )
{
	if( !viewer || !target )
		return false;
	const Vector eye = viewer->EyePosition();
	const Vector centre = target->pev->origin + ( target->pev->mins + target->pev->maxs ) * 0.5f;
	Vector to = centre - eye;
	const float dist = to.Length();
	if( dist < 1.0f )
		return true;
	UTIL_MakeVectors( viewer->pev->v_angle );
	const float cosHalf = cosf( Fov() * 0.5f * 3.14159265f / 180.0f );
	if( DotProduct( gpGlobals->v_forward, to * ( 1.0f / dist )) < cosHalf )
		return false;
	// head, chest, feet (SyPB CheckVisibility body parts)
	const Vector pts[3] = { Vector( centre.x, centre.y, target->pev->origin.z + target->pev->maxs.z - 4.0f ), centre, Vector( centre.x, centre.y, target->pev->origin.z + target->pev->mins.z + 6.0f ) };
	for( int i = 0; i < 3; i++ )
	{
		if( !TakeTrace())
			return false;
		TraceResult tr;
		UTIL_TraceLine( eye, pts[i], dont_ignore_monsters, dont_ignore_glass, viewer->edict(), &tr );
		if( tr.flFraction >= 1.0f || tr.pHit == target->edict())
			return true;
	}
	return false;
}

bool tf_bot_perception::FriendInLine( CBasePlayer *shooter, const Vector &aimDir, float dist )
{
	if( !shooter || !g_pGameRules )
		return false;
	const Vector eye = shooter->EyePosition();
	Vector side = CrossProduct( aimDir, Vector( 0, 0, 1 ));
	if( side.Length() < 0.01f )
		side = Vector( 1, 0, 0 );
	side = side.Normalize();
	const float off[3] = { 0.0f, tf_bot::kFriendCapsule, -tf_bot::kFriendCapsule };
	for( int i = 0; i < 3; i++ )
	{
		TraceResult tr;
		const Vector from = eye + side * off[i];
		UTIL_TraceLine( from, from + aimDir * dist, dont_ignore_monsters, dont_ignore_glass, shooter->edict(), &tr );
		if( tr.pHit && tr.flFraction < 1.0f )
		{
			CBaseEntity *e = CBaseEntity::Instance( tr.pHit );
			if( e && e->IsPlayer() && e != shooter && g_pGameRules->PlayerRelationship( shooter, e ) == GR_TEAMMATE )
				return true;
		}
	}
	return false;
}

void tf_bot_perception::Update( CTfBot &bot, float now )
{
	CBaseEntity *self = CBaseEntity::Instance( bot.Edict());
	if( !self || !self->IsPlayer())
		return;
	CBasePlayer *pl = (CBasePlayer *)self;
	if( !pl->IsAlive())
		return;
	tf_bot::Memory &mem = bot.Mem();
	CTfBot::Percept &pc = bot.Pc();
	pc.seenCount = 0;
	pc.item.valid = false;
	pc.preAim = false;
	const tf_bot::DifficultyRow &row = tf_bot::RowFor( bot.Difficulty());
	const Vector eye = pl->EyePosition();

	// ---- Seen: candidates in a sphere, admitted only through the cone and trace gate ----
	// P15ba.9: a bot under a flashbang's white screen sees nothing new (it keeps what it remembered); the afterimage only slows its reaction (the brain)
	const bool blind = bot.SightNow( now ) == tf_bot::Sight::Blind;
	CBaseEntity *e = nullptr;
	while( !blind && ( e = UTIL_FindEntityInSphere( e, eye, 2500.0f )) != nullptr && pc.seenCount < 8 )
	{
		if( e == pl || ( e->pev->flags & FL_NOTARGET ))
			continue;
		if( !IsHostilePlayer( pl, e ) && !IsHostileMonster( pl, e ))
			continue;
		if( !Sees( pl, e ))
			continue;
		const Vector chest = e->pev->origin + ( e->pev->mins + e->pev->maxs ) * 0.5f;
		const float dist = ( chest - eye ).Length();
		bool facingMe = false;
		if( true )
		{
			UTIL_MakeVectors( e->pev->v_angle.Length() > 0.0f ? e->pev->v_angle : e->pev->angles );
			const Vector toMe = ( eye - chest ).Normalize();
			facingMe = DotProduct( gpGlobals->v_forward, toMe ) > 0.7f;
		}
		const bool shooting = e->IsPlayer() && ( e->pev->button & IN_ATTACK ) != 0;
		tf_bot::Vec3 p = { chest.x, chest.y, chest.z };
		mem.Note( e->entindex(), tf_bot::KnowSource::Seen, p, now, false );
		// P15s D12: a respawned (protected) enemy is known but not picked as the fight target while his 3 s of protection run
		if( e->IsPlayer() && tf_mode::Active() && tf_mode::Active()->IsSpawnProtected( (CBasePlayer *)e ))
		{
			static float s_loggedAt[33][33];
			const int bi = bot.Index(), ei = e->entindex();
			if( bi > 0 && bi < 33 && ei > 0 && ei < 33 && now - s_loggedAt[bi][ei] > 5.0f )
			{
				s_loggedAt[bi][ei] = now;
				ALERT( at_aiconsole, "TFBOT skip-target slot=%d enemy=%d why=protected\n", bi, ei );
			}
			continue;
		}
		CTfBot::SeenInfo &s = pc.seen[pc.seenCount++];
		s.ent = e->entindex();
		s.dist = dist;
		s.facingMe = facingMe;
		s.shooting = shooting;
		s.carriesC4 = false;
	}

	// ---- Server (Q-B12, lenient bots): every living enemy player's position, refreshed each tick; never allows aim or fire (only Seen does, Q-B13) ----
	// P15y: only the nearest tf_bot::kServerKnowMax hostile players are noted (a crowded server must not push the bot's own sightings out of its 16 entries)
	ITfGameMode *mode = tf_mode::Active();
	const int dropsBefore = mem.Drops();
	CBasePlayer *cand[32];
	float candDist[32];
	int nCand = 0;
	for( int i = 1; i <= gpGlobals->maxClients && nCand < 32; i++ )
	{
		CBasePlayer *enemy = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !enemy || enemy == pl || !enemy->IsPlayer() || !enemy->IsAlive() || !IsHostilePlayer( pl, enemy ) || ( enemy->pev->flags & FL_NOTARGET ))
			continue;
		cand[nCand] = enemy;
		candDist[nCand++] = ( enemy->pev->origin - pl->pev->origin ).Length();
	}
	int order[tf_bot::kServerKnowMax];
	const int nNear = tf_bot::NearestK( candDist, nCand, tf_bot::kServerKnowMax, order );
	for( int k = 0; k < nNear; k++ )
	{
		CBasePlayer *enemy = cand[order[k]];
		tf_bot::Vec3 p = { enemy->pev->origin.x, enemy->pev->origin.y, enemy->pev->origin.z };
		mem.Note( enemy->entindex(), tf_bot::KnowSource::Server, p, now, false );
		const float d = ( enemy->pev->origin - pl->pev->origin ).Length();
		if( d < 1500.0f && ( !pc.preAim || d < ( pc.preAimPos - pl->pev->origin ).Length()))
		{
			pc.preAim = true;		// pre-aim (6.6): the view leads toward the nearest known enemy while the bot walks; firing still waits for a sighting
			pc.preAimPos = enemy->pev->origin + Vector( 0, 0, 20 );
		}
	}
	if( mem.Drops() != dropsBefore )
	{
		static float s_nextFullLog[33];
		const int bi = bot.Index();
		if( bi > 0 && bi < 33 && now >= s_nextFullLog[bi] )
		{
			s_nextFullLog[bi] = now + 5.0f;
			int keptSeen = 0;
			for( int k = 0; k < mem.Count(); k++ )
				if( mem.At( k ).src == tf_bot::KnowSource::Seen && now - mem.At( k ).time <= tf_bot::kSeenStale )
					keptSeen++;
			const tf_bot::KnowSource d = mem.LastDropped();
			ALERT( at_aiconsole, "TFBOT memory full slot=%d dropped=%s kept-seen=%d\n", bi, d == tf_bot::KnowSource::Server ? "server" : ( d == tf_bot::KnowSource::Heard ? "heard" : ( d == tf_bot::KnowSource::Seen ? "seen" : ( d == tf_bot::KnowSource::LastSeen ? "lastseen" : ( d == tf_bot::KnowSource::Hit ? "hit" : "other" )))), keptSeen );
		}
	}

	// ---- Heard: combat and player sounds that reach the bot (the hearing scale of the difficulty), the position with an error of +-10 % of the distance ----
	for( int i = bot.DeafNow( now ) ? SOUNDLIST_EMPTY : CSoundEnt::ActiveList(); i != SOUNDLIST_EMPTY; )		// P15ba.9: the ears ring: nothing is heard
	{
		CSound *snd = CSoundEnt::SoundPointerForIndex( i );
		if( !snd )
			break;
		if(( snd->m_iType & ( bits_SOUND_COMBAT | bits_SOUND_PLAYER )) && snd->m_iVolume > 0 )
		{
			const float d = ( snd->m_vecOrigin - pl->pev->origin ).Length();
			// a footstep is only heard close by (400 u); gunfire and explosions as far as their volume reaches
			const float reach = ( snd->m_iType & bits_SOUND_COMBAT ) ? snd->m_iVolume * row.hearing : fminf( 400.0f, snd->m_iVolume * row.hearing );
			if( d > 64.0f && d <= reach )
			{
				const float err = d * 0.1f;
				tf_bot::Vec3 p = { snd->m_vecOrigin.x + RANDOM_FLOAT( -err, err ), snd->m_vecOrigin.y + RANDOM_FLOAT( -err, err ), snd->m_vecOrigin.z };
				mem.Note( -1, tf_bot::KnowSource::Heard, p, now, false );
			}
		}
		i = snd->m_iNext;
	}

	// ---- the bomb (phase C): only what the visibility rule allows this bot (a Special Force bot: while a living SF player sees it or defuses it) ----
	if( mode && mode->KeepsBombSites())
	{
		CBaseEntity *be = nullptr;
		tf_bomb_vis::Kind kind = tf_bomb_vis::Kind::Carried;
		CBasePlayer *carrier = nullptr;
		if( tf_bomb_vis::Current( be, kind, carrier ))
		{
			// Q-B12: every bot knows the bomb (carried, dropped or planted) and where it is; human clients keep the P15i gates
			const Vector bp = ( kind == tf_bomb_vis::Kind::Carried && carrier ) ? carrier->pev->origin : ( be ? be->pev->origin : pl->pev->origin );
			const tf_bot::BombKind bk = kind == tf_bomb_vis::Kind::Carried ? tf_bot::BombKind::Carried : ( kind == tf_bomb_vis::Kind::Dropped ? tf_bot::BombKind::Dropped : tf_bot::BombKind::Planted );
			tf_bot::Vec3 p = { bp.x, bp.y, bp.z };
			mem.NoteBomb( bk, &p, true, now );
			const int src = ( carrier == pl ) ? 2 : 4;		// carrier / server
			if( src != bot.BombSource() )
			{
				bot.SetBombSource( src );
				ALERT( at_aiconsole, "TFBOT bombknow slot=%d kind=%s source=%s\n", bot.Index(), tf_bomb_vis::KindName( kind ), src == 2 ? "carrier" : "server" );
			}
		}
		else
			mem.NoteBomb( tf_bot::BombKind::None, nullptr, false, now );
	}

	// ---- items: a weapon lying in view within 600 u (a human sees it), never while an enemy is known ----
	if( PickupEnabled() && !bot.IsVipBot())		// P15ba.6: the bot VIP never looks for a weapon on the ground
	{
		float best = 1e9f;
		CBaseEntity *it = nullptr;
		while(( it = UTIL_FindEntityInSphere( it, pl->pev->origin, 600.0f )) != nullptr )
		{
			const char *cn = STRING( it->pev->classname );
			int wclass = -1;
			if( !strcmp( cn, "weaponbox" ))
			{
				CWeaponBox *box = (CWeaponBox *)it;
				for( int s = 0; s < MAX_ITEM_TYPES && wclass < 0; s++ )
					if( box->m_rgpPlayerItems[s] )
					{
						const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindById( box->m_rgpPlayerItems[s]->iWeaponID());
						if( we && !tf_vip_server::Banned( pl, we->weaponId ))	// P15ba.4: a banned weapon is no pickup target
							wclass = (int)we->weaponClass;
					}
			}
			else if( !strncmp( cn, "weapon_", 7 ) && it->pev->owner == nullptr && !( it->pev->effects & EF_NODRAW ))
			{
				const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindByClassname( cn );
				if( we && !tf_vip_server::Banned( pl, we->weaponId ))
					wclass = (int)we->weaponClass;
			}
			if( wclass < 0 || wclass > 5 )
				continue;
			const float d = ( it->pev->origin - pl->pev->origin ).Length();
			if( d >= best || !TFRadar_IsPointSpottedBy( pl, it->pev->origin + Vector( 0, 0, 4 ), it ))
				continue;
			best = d;
			pc.item.valid = true;
			pc.item.ent = it->entindex();
			pc.item.pos = it->pev->origin;
			pc.item.weaponClass = wclass;
		}
	}
}
