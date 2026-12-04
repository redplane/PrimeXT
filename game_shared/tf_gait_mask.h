/*
tf_gait_mask.h - Tactical Force P13h: which bones of a player model belong to the gait (legs) layer. Pure, shared by StudioSetupBones and BlendSequence.
The old rule (PrimeXT) decided by bone ORDER (copy on from a child of Bip01 Pelvis until the next Bip01 Spine), which gave the "Bomb" bone of terror.mdl (a child of Spine2 listed after the toes)
to the gait. The rule here is the parent chain: a bone is a gait bone when it is the root or Bip01 Pelvis, or when its parents reach Bip01 Pelvis without passing Bip01 Spine.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include <string.h>

namespace tf_gait
{
// weights[i] = 1 for a gait bone, 0 for an upper-body bone. A skeleton without "Bip01 Pelvis" has no gait bones (all 0).
template<typename Bone>
// rootWeight (P14n): the weight of the root bone in the gait layer. A player uses 1; an NPC legs layer uses less, so the root of the firing sequence (the lean that aims the gun) keeps part of its pose
inline void BuildGaitWeights( const Bone *bones, int numbones, float *weights, float rootWeight = 1.0f )
{
	int pelvis = -1;
	for( int i = 0; i < numbones; i++ )
		if( !strcmp( bones[i].name, "Bip01 Pelvis" )) { pelvis = i; break; }
	for( int i = 0; i < numbones; i++ )
	{
		float w = 0.0f;
		if( pelvis >= 0 )
		{
			if( bones[i].parent < 0 )
				w = rootWeight;	// the root
			else
			{
				int p = i, guard = 0;
				while( p >= 0 && p < numbones && guard++ < numbones )
				{
					if( !strcmp( bones[p].name, "Bip01 Spine" )) { w = 0.0f; break; }	// Bip01 Spine itself and everything below it
					if( p == pelvis ) { w = 1.0f; break; }
					p = bones[p].parent;
				}
			}
		}
		weights[i] = w;
	}
}

// The weights of a fading upper-body blend on an entity with a gait: exactly 1 - the gait weights.
inline void UpperWeights( const float *gait, int numbones, float *out )
{
	for( int i = 0; i < numbones; i++ )
		out[i] = 1.0f - gait[i];
}

// The bone weights of a fading blend: true = install `out`, false = keep the default weights (all 1).
// A gait blend uses the gait weights; an upper-body blend on an entity with a gait uses 1 - the gait weights; an entity without a gait (monsters, props) is unchanged.
inline bool BlendWeights( bool gaitBlend, bool entityHasGait, const float *gait, int numbones, float *out )
{
	if( gaitBlend )
	{
		for( int i = 0; i < numbones; i++ ) out[i] = gait[i];
		return true;
	}
	if( entityHasGait )
	{
		UpperWeights( gait, numbones, out );
		return true;
	}
	return false;
}
}
