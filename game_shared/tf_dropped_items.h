/*
tf_dropped_items.h - dropped items are bounded (Tactical Force P15bd.1)
Pure rules (no engine types), built into the server and the client DLL: what counts as a dropped item, the cap of 128, the low-edict backstop.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#ifndef TF_DROPPED_ITEMS_H
#define TF_DROPPED_ITEMS_H

namespace tf_dropped_items
{
constexpr int   kMaxDroppedItems        = 128;    // never more dropped items in the world, every mode, SP and MP
constexpr float kLowEdictMarginFraction = 0.10f;  // the backstop keeps at least 10 % of the edicts free
constexpr float kBackstopPeriod         = 1.0f;   // seconds between two backstop checks (also checked after every drop)
constexpr float kCensusPeriod           = 60.0f;  // seconds between two TFEDICTS lines (test build reader)

enum class Reason { Expired, Cap, LowEdicts };
const char *ReasonName( Reason r );                // "expired", "cap", "low-edicts"; out of range -> "?"

struct ItemFacts
{
	bool droppedBox;       // stamped by OnDropped
	bool pendingRemoval;   // FL_KILLME already set
	bool holdsBomb;        // the box holds the C4
	bool droppedByVip;     // the dropper is the current VIP
};
bool Counts( const ItemFacts &f );                                        // droppedBox && !pendingRemoval && !holdsBomb && !droppedByVip
bool MayExpire( bool multiplayer, bool holdsBomb, bool droppedByVip );   // multiplayer && !holdsBomb && !droppedByVip

struct Candidate
{
	float dropTime;    // gpGlobals->time of the drop
	int   seq;         // drop sequence, higher = newer
	int   edicts;      // 1 (the box) + the items packed in it
};
bool OlderThan( const Candidate &a, const Candidate &b );                 // dropTime, then seq; strict weak order
int  NextSeq( int highestSeqInWorld );                                    // highest + 1; a negative input gives 1

// Indices into c[] of the items to remove so that at most `cap` remain, oldest first; returns how many were written (<= maxOut).
// n <= cap or cap < 0 -> 0. out may be null only when maxOut is 0.
int ChooseCapRemovals( const Candidate *c, int n, int cap, int *out, int maxOut );

int MarginEdicts( int maxEdicts );                                        // ceil( fraction x max ); maxEdicts <= 0 -> 0
// Oldest-first removals until ( maxEdicts - usedEdicts + pendingFree + the removed items' edicts ) >= MarginEdicts( maxEdicts ).
// 0 when the margin already holds; when every candidate is not enough, all of them (oldest first).
int ChooseBackstopRemovals( const Candidate *c, int n, int usedEdicts, int maxEdicts, int pendingFree, int *out, int maxOut );
}

#endif
