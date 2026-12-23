/*
tf_instance_handle.h - Tactical Force P15cg.8: who owns a studio model instance (a renderer slot named by cl_entity_t::modelhandle)
Pure rules, no engine calls (compiled into the client DLL and its test build self-test).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_instance_handle
{
constexpr int kInvalid = 0xFFFF;	// INVALID_HANDLE (gl_local.h)

// D8.1: an entity may use the instance its handle names only when the handle is not kInvalid, the slot is a live element of the instance list, and the slot was set up for this very entity
// (slotEntity is ModelInstance_t::m_pEntity). A handle kept across a map change (the instances were all destroyed), a zeroed cl_entity_t (handle 0 names the first slot, which belongs to
// somebody else) and a slot that was freed and handed to another entity all fail it: the entity then gets an instance of its own and never shares one.
inline bool Owns( int handle, bool slotLive, const void *slotEntity, const void *entity )
{
	return handle != kInvalid && handle >= 0 && slotLive && slotEntity != nullptr && slotEntity == entity;
}

// D8.2: how far a sweep over a CUtlLinkedList of instances must run to reach every live element. The indices of a linked list are sparse after removals (a live element can sit at an index
// >= Count()), so the bound is MaxElementIndex(), never Count(); a dead index inside it is skipped with IsValidIndex().
inline int SweepEnd( int count, int maxElementIndex )
{
	return maxElementIndex > count ? maxElementIndex : count;
}
}
