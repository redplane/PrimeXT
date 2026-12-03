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
#include "tf_radar.h"
#include "tf_bomb_vis.h"
#include "weapons/tf_weapon_registry.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_perception.h"
#include "bot/tf_bot_combat.h"
#include <math.h>

namespace
{
cvar_t tf_bot_fov = { "tf_bot_fov", "100", FCVAR_SERVER };
cvar_t tf_bot_trace_budget = { "tf_bot_trace_budget", "600", FCVAR_SERVER };
cvar_t tf_bot_pickup_weapons = { "tf_bot_pickup_weapons", "1", FCVAR_SERVER };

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

float tf_bot_perception::Fov( void )
{
	const float f = tf_bot_fov.value;
	return f < 60.0f ? 60.0f : ( f > 140.0f ? 140.0f : f );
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
	const tf_bot::DifficultyRow &row = tf_bot::RowFor( bot.Difficulty());
	const Vector eye = pl->EyePosition();

	// ---- Seen: candidates in a sphere, admitted only through the cone and trace gate ----
	CBaseEntity *e = nullptr;
	while(( e = UTIL_FindEntityInSphere( e, eye, 2500.0f )) != nullptr && pc.seenCount < 8 )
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
		CTfBot::SeenInfo &s = pc.seen[pc.seenCount++];
		s.ent = e->entindex();
		s.dist = dist;
		s.facingMe = facingMe;
		s.shooting = shooting;
		s.carriesC4 = false;
	}

	// ---- Radar: an enemy a living teammate has in his view (team modes only) ----
	ITfGameMode *mode = tf_mode::Active();
	if( mode && mode->HasTeams() && pc.seenCount == 0 )
	{
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *enemy = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !enemy || !IsHostilePlayer( pl, enemy ) || ( enemy->pev->flags & FL_NOTARGET ))
				continue;
			for( int j = 1; j <= gpGlobals->maxClients; j++ )
			{
				CBasePlayer *mate = (CBasePlayer *)UTIL_PlayerByIndex( j );
				if( !mate || mate == pl || !mate->IsPlayer() || !mate->IsAlive() || g_pGameRules->PlayerRelationship( pl, mate ) != GR_TEAMMATE )
					continue;
				if( ( mate->pev->origin - enemy->pev->origin ).Length() > 2500.0f || !TakeTrace())
					continue;
				if( TFRadar_IsSpottedBy( mate, enemy ))
				{
					tf_bot::Vec3 p = { enemy->pev->origin.x, enemy->pev->origin.y, enemy->pev->origin.z };
					mem.Note( enemy->entindex(), tf_bot::KnowSource::Radar, p, now, false );
					break;
				}
			}
		}
	}

	// ---- Heard: combat and player sounds that reach the bot (the hearing scale of the difficulty), the position with an error of +-10 % of the distance ----
	for( int i = CSoundEnt::ActiveList(); i != SOUNDLIST_EMPTY; )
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
			const bool allowed = tf_bomb_vis::AllowsClient( pl, kind );
			const Vector bp = ( kind == tf_bomb_vis::Kind::Carried && carrier ) ? carrier->pev->origin : ( be ? be->pev->origin : pl->pev->origin );
			const tf_bot::BombKind bk = kind == tf_bomb_vis::Kind::Carried ? tf_bot::BombKind::Carried : ( kind == tf_bomb_vis::Kind::Dropped ? tf_bot::BombKind::Dropped : tf_bot::BombKind::Planted );
			tf_bot::Vec3 p = { bp.x, bp.y, bp.z };
			// a planted bomb does not move: a bot that was allowed its position remembers it for the rest of the round (as a human does)
			if( kind == tf_bomb_vis::Kind::Planted && allowed )
				bot.RememberPlanted( bp );
			else if( kind != tf_bomb_vis::Kind::Planted )
				bot.ForgetPlanted();
			const bool remembered = kind == tf_bomb_vis::Kind::Planted && !allowed && bot.PlantedRemembered();
			if( remembered )
			{
				const Vector rp = bot.PlantedPos();
				tf_bot::Vec3 q = { rp.x, rp.y, rp.z };
				mem.NoteBomb( bk, &q, true, now );
			}
			else if( allowed || kind == tf_bomb_vis::Kind::Planted )
				mem.NoteBomb( bk, &p, allowed, now );		// a planted bomb is public news (the centre print); its position only when allowed
			else
				mem.NoteBomb( tf_bot::BombKind::None, nullptr, false, now );
			int src = remembered ? bot.BombSource() : 3;		// none
			if( allowed )
				src = ( carrier == pl ) ? 2 : ( TFRadar_IsPointSpottedBy( pl, bp + Vector( 0, 0, 4 ), be ) ? 0 : 1 );
			if( src != bot.BombSource() )
			{
				bot.SetBombSource( src );
				static const char *const names[] = { "seen", "teammate", "carrier", "none" };
				ALERT( at_aiconsole, "TFBOT bombknow slot=%d source=%s\n", bot.Index(), names[src] );
			}
		}
		else
		{
			bot.ForgetPlanted();
			mem.NoteBomb( tf_bot::BombKind::None, nullptr, false, now );
		}
	}

	// ---- items: a weapon lying in view within 600 u (a human sees it), never while an enemy is known ----
	if( PickupEnabled())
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
						if( we )
							wclass = (int)we->weaponClass;
					}
			}
			else if( !strncmp( cn, "weapon_", 7 ) && it->pev->owner == nullptr && !( it->pev->effects & EF_NODRAW ))
			{
				const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindByClassname( cn );
				if( we )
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
