// tf_loadout_lock_selftest.inc - P15da.1: the self-tests of game_shared/tf_loadout_lock (included by tf_loadout_selftest.cpp inside its anonymous namespace; test build only)
tf_loadout_lock::Request LockReq( const char *a, const char *b, const char *c, int sel, const char *version = "1" )
{
	char s[8];
	snprintf( s, sizeof( s ), "%d", sel );
	const char *argv[6] = { "tf_loadout_profile", version, a, b, c, s };
	return tf_loadout_lock::ParseRequest( 6, argv );
}

void TestProfileRequestParse( void )
{
	using namespace tf_loadout_lock;
	Request r = LockReq( "3,ak47,,,,", "", "3,awp,,,,", 2 );
	Check( r.malformed == BadRequest::None && r.set.selected == 1 && !strcmp( r.set.wire[0], "3,ak47,,,," ) && r.set.wire[1][0] == 0 && !strcmp( r.set.wire[2], "3,awp,,,," ), "P15da.1 request: a good request, an empty loadout and the selected tab are read" );
	const char *a5[5] = { "tf_loadout_profile", "1", "a", "b", "c" };
	const char *a7[7] = { "tf_loadout_profile", "1", "a", "b", "c", "1", "x" };
	Check( ParseRequest( 5, a5 ).malformed == BadRequest::Args && ParseRequest( 7, a7 ).malformed == BadRequest::Args && ParseRequest( 6, nullptr ).malformed == BadRequest::Args, "P15da.1 request: 5 or 7 arguments (or none) are Args" );
	Check( LockReq( "a", "b", "c", 1, "0" ).malformed == BadRequest::Version && LockReq( "a", "b", "c", 1, "2" ).malformed == BadRequest::Version && LockReq( "a", "b", "c", 1, "x" ).malformed == BadRequest::Version, "P15da.1 request: version 0, 2 and text are Version" );
	char w79[80], w80[81];
	memset( w79, 'a', 79 ); w79[79] = 0;
	memset( w80, 'a', 80 ); w80[80] = 0;
	Check( LockReq( w79, "", "", 1 ).malformed == BadRequest::None && LockReq( w80, "", "", 1 ).malformed == BadRequest::TooLong, "P15da.1 request: 79 characters fit, 80 are TooLong" );
	Check( LockReq( "a", "b", "c", 0 ).malformed == BadRequest::Selected && LockReq( "a", "b", "c", 4 ).malformed == BadRequest::Selected && LockReq( "a", "b", "c", 3 ).malformed == BadRequest::None, "P15da.1 request: the selected tab is 1 to 3" );
	const char *nul[6] = { "tf_loadout_profile", "1", nullptr, nullptr, nullptr, "1" };
	Request n = ParseRequest( 6, nul );
	Check( n.malformed == BadRequest::None && n.set.wire[0][0] == 0, "P15da.1 request: null wire entries read as empty loadouts, no crash" );
}

void TestProfileDecideOrder( void )
{
	using namespace tf_loadout_lock;
	Entry fresh;
	Entry reg;
	reg.hasSet = true;
	reg.set = LockReq( "A", "B", "C", 1 ).set;
	const Request good = LockReq( "A", "B", "C", 2 );
	const Request other = LockReq( "B", "C", "A", 1 );
	const Request bad = LockReq( "B", "C", "A", 9 );
	DecideIn in = { &fresh, &other, false, true, false };
	DecideOut o = Decide( in );
	Check( o.event == ProfileEvent::Registered && !o.counts, "P15da.1 decide: the first registration is free" );
	in.allValid = false; in.modeForbids = true;
	o = Decide( in );
	Check( o.event == ProfileEvent::Registered && !o.counts, "P15da.1 decide: the first registration is free in Gun game and with invalid wires (stored as sent)" );
	in.req = &bad;
	o = Decide( in );
	Check( o.event == ProfileEvent::Refused && o.refusal == Refusal::Malformed, "P15da.1 decide: a malformed request beats everything, even the first registration" );
	in.entry = &reg; in.req = &good; in.allValid = true; in.modeForbids = true;
	o = Decide( in );
	Check( o.event == ProfileEvent::Same && !o.counts, "P15da.1 decide: the same three loadouts (another tab) are Same, before Gun game" );
	in.req = &other;
	o = Decide( in );
	Check( o.event == ProfileEvent::Refused && o.refusal == Refusal::ModeForbids, "P15da.1 decide: Gun game refuses a different profile" );
	in.allValid = false; in.modeForbids = false;
	reg.changes = 2;
	o = Decide( in );
	Check( o.refusal == Refusal::Invalid, "P15da.1 decide: an invalid loadout is refused before the count" );
	in.allValid = true;
	o = Decide( in );
	Check( o.refusal == Refusal::NoChangesLeft && !o.counts, "P15da.1 decide: 0 left refuses a different profile" );
	reg.changes = 0;
	o = Decide( in );
	Check( o.event == ProfileEvent::Changed && o.counts && ChangesLeft( reg ) == 2, "P15da.1 decide: 2 left, a change counts" );
	reg.changes = 1;
	o = Decide( in );
	Check( o.event == ProfileEvent::Changed && o.counts && ChangesLeft( reg ) == 1, "P15da.1 decide: 1 left, a change counts" );
	reg.changes = 5;
	Check( ChangesLeft( reg ) == 0, "P15da.1 decide: the changes left never go below 0" );
	in.lockOff = true;
	o = Decide( in );
	Check( o.event == ProfileEvent::Changed && !o.counts, "P15da.1 decide: the test switch makes a change free and never refused for the count" );
	Check( kChangesPerMap == 2, "P15da.1 decide: 2 changes per map (L2, changed only by the human)" );
}

void TestProfileSetCompare( void )
{
	using namespace tf_loadout_lock;
	const ProfileSet a = LockReq( "A", "B", "C", 1 ).set;
	const ProfileSet b = LockReq( "A", "B", "C", 3 ).set;
	const ProfileSet c = LockReq( "A", "B", "D", 1 ).set;
	Check( SameSet( a, b ) && !SameSet( a, c ), "P15da.1 set: the selected tab is ignored, one different loadout differs (a renamed copy is the same)" );
	Check( IndexInSet( a, "B" ) == 1 && IndexInSet( a, "A" ) == 0 && IndexInSet( a, "Z" ) == -1 && IndexInSet( a, "" ) == -1 && IndexInSet( a, nullptr ) == -1 && IndexInSet( a, "AB" ) == -1, "P15da.1 set: IndexInSet is exact, an empty or null wire is not in a full set" );
	const ProfileSet e = LockReq( "", "B", "", 1 ).set;
	Check( IndexInSet( e, "" ) == 0, "P15da.1 set: an empty wire is in a set that has an empty loadout" );
}

// P15db.1: an ACOG change is a different loadout (the wires differ), a name-only difference is not (the names are not part of the wires)
void TestProfileSetAttach( void )
{
	using namespace tf_loadout_lock;
	const char *plain = "3,m4a1,tmp,knife,,,,,";
	const char *acog = "6,m4a1,tmp,knife,,,,,,000000000000,a0";
	const ProfileSet a = LockReq( plain, "B", "C", 1 ).set;
	const ProfileSet b = LockReq( acog, "B", "C", 1 ).set;
	Check( !SameSet( a, b ) && SetTag( a ) != SetTag( b ), "P15db.1 set: a loadout that only gains an ACOG is not the same set" );
	Entry reg;
	reg.hasSet = true;
	reg.set = a;
	const Request req = LockReq( acog, "B", "C", 1 );
	DecideIn in = { &reg, &req, false, true, false };
	const DecideOut o = Decide( in );
	Check( o.event == ProfileEvent::Changed && o.counts, "P15db.1 set: the ACOG change is a counted profile change" );
	const ProfileSet c = LockReq( acog, "B", "C", 1 ).set;
	Check( SameSet( b, c ) && SetTag( b ) == SetTag( c ), "P15db.1 set: the same wires with other variant names are the same profile (the names are not in the wires)" );
	Check( IndexInSet( b, acog ) == 0 && IndexInSet( b, plain ) == -1, "P15db.1 set: the ACOG wire is in the set, the plain one is not" );
}

void TestProfileSetTag( void )
{
	using namespace tf_loadout_lock;
	const ProfileSet a = LockReq( "A", "B", "C", 1 ).set;
	const ProfileSet swapped = LockReq( "B", "A", "C", 1 ).set;
	const ProfileSet d = LockReq( "A", "B", "D", 1 ).set;
	const ProfileSet empty = LockReq( "", "", "", 1 ).set;
	Check( SetTag( a ) == SetTag( LockReq( "A", "B", "C", 2 ).set ) && SetTag( a ) != 0 && SetTag( empty ) != 0, "P15da.1 tag: stable, never 0" );
	Check( SetTag( a ) != SetTag( d ) && SetTag( a ) != SetTag( swapped ), "P15da.1 tag: a changed wire and two swapped wires give another tag" );
}

void TestProfileIdentity( void )
{
	using namespace tf_loadout_lock;
	Check( IdentityKey( "ID_1", "1.2.3.4:27005" ) == "ID_1|1.2.3.4" && IdentityKey( "ID_LOOPBACK", "loopback" ) == "ID_LOOPBACK|loopback" && IdentityKey( nullptr, nullptr ) == "|", "P15da.1 identity: the port is removed, loopback and null are safe" );
	Table t;
	t.Reset();
	bool restored = false, clash = false;
	const int a = t.Attach( 1, "ID_LAN", "10.0.0.5:27005", &restored, &clash );
	Check( a >= 0 && !restored && !clash && t.EntryOf( 1 ) == a && t.At( a )->owner == 1, "P15da.1 identity: a new player gets a new entry" );
	t.At( a )->hasSet = true; t.At( a )->changes = 1;
	t.Detach( 1 );
	Check( t.EntryOf( 1 ) == -1 && t.At( a )->owner == -1 && t.Count() == 1, "P15da.1 identity: a leaving player's entry stays, unowned" );
	const int b = t.Attach( 3, "ID_LAN", "10.0.0.5:27999", &restored, &clash );
	Check( b == a && restored && !clash && t.At( b )->changes == 1 && t.At( b )->hasSet, "P15da.1 identity: the same identity (another port, another slot) gets his count and set back" );
	const int c = t.Attach( 4, "ID_LAN", "10.0.0.5:28000", &restored, &clash );
	Check( c != b && clash && !restored && t.At( c )->changes == 0 && !t.At( c )->hasSet && t.At( b )->changes == 1, "P15da.1 identity: a second connected player of one address has his own entry and never overwrites the first" );
	t.Detach( 4 );
	const int d = t.Attach( 4, "ID_LAN", "10.0.0.5:28001", &restored, &clash );
	Check( d == c && restored, "P15da.1 identity: a detached clash entry is taken again by the same slot" );
	t.Detach( 4 );
	const int host = t.Attach( 5, "ID_LOOPBACK", "loopback", &restored, &clash );
	const int lan = t.Attach( 6, "ID_LAN", "127.0.0.1:27005", &restored, &clash );
	Check( host != lan && !clash, "P15da.1 identity: the listen host (ID_LOOPBACK) is apart from a LAN instance on 127.0.0.1" );
	Check( t.Attach( 5, "ID_LOOPBACK", "loopback" ) == host, "P15da.1 identity: an attached slot keeps its entry" );
	const unsigned serial = t.Serial();
	t.Reset();
	Check( t.Count() == 0 && t.EntryOf( 5 ) == -1 && t.Serial() != serial, "P15da.1 identity: a map load clears every entry and bumps the serial" );
	// the cap drops the oldest unowned entry, never an owned one
	Table full;
	full.Reset();
	for( int i = 0; i < kMaxEntries; i++ )
	{
		char id[16];
		snprintf( id, sizeof( id ), "ID_%d", i );
		full.Attach( 1, id, "1.1.1.1" );	// every earlier player leaves (slot 1 is taken again and again)
		if( i != kMaxEntries - 1 )
			full.Detach( 1 );
	}
	const int owner = full.EntryOf( 1 );
	Check( full.Count() == kMaxEntries && owner >= 0, "P15da.1 identity: the table fills to the cap" );
	const int added = full.Attach( 7, "ID_new", "2.2.2.2" );
	Check( added >= 0 && full.Count() == kMaxEntries && full.EntryOf( 1 ) >= 0 && full.At( full.EntryOf( 1 ) )->key == "ID_63|1.1.1.1" && full.At( added )->key == "ID_new|2.2.2.2",
		"P15da.1 identity: at the cap the oldest unowned entry goes, an owned one never" );
	Table owned;
	owned.Reset();
	int attached = 0;
	for( int i = 0; i < 32; i++ )
	{
		char id[16];
		snprintf( id, sizeof( id ), "ID_%d", i );
		if( owned.Attach( 1 + i, id, "3.3.3.3" ) >= 0 ) attached++;
	}
	Check( attached == 32, "P15da.1 identity: 32 connected players are always attached" );
	Check( ChangesLeft( Entry() ) == 2, "P15da.1 identity: a fresh entry has 2 changes left" );
}

void TestProfileNoteTexts( void )
{
	using namespace tf_chat_notes;
	LoadoutFacts f = {};
	f.outcome = ApplyOutcome::ProfileNextSpawn; f.number = 2; f.changesLeft = 1; f.inUse = false;
	LoadoutNoteTexts t = LoadoutNotes( f );
	Check( t.self == "Profile changed (1 change left on this map). Its Loadout 2 will be used at your next spawn" && t.mates.empty(), "P15da.1 notes: kept for the next spawn tells only him, with the loadout number" );
	f.changesLeft = 0; f.inUse = true;
	t = LoadoutNotes( f );
	Check( t.self == "Profile changed (0 changes left on this map)." && t.mates.empty(), "P15da.1 notes: the loadout already in use has no next-spawn sentence" );
	f.changesLeft = 2; f.inUse = false; f.number = 0;
	t = LoadoutNotes( f );
	Check( t.self == "Profile changed (2 changes left on this map). Its loadout will be used at your next spawn", "P15da.1 notes: an unknown loadout number says 'its loadout'" );
	f.outcome = ApplyOutcome::ProfileRefused; f.refusal = "No profile changes left on this map";
	t = LoadoutNotes( f );
	Check( t.self == "No profile changes left on this map" && t.mates.empty(), "P15da.1 notes: a refusal tells only him, with the reason" );
	f.refusal = nullptr;
	Check( LoadoutNotes( f ).self.empty(), "P15da.1 notes: a refusal with no text says nothing" );
	f.outcome = ApplyOutcome::ProfileSame;
	t = LoadoutNotes( f );
	Check( t.self == "Same profile: nothing changed" && t.mates.empty(), "P15da.1 notes: the same profile tells only him" );
	Check( !strcmp( tf_loadout_lock::RefusalText( tf_loadout_lock::Refusal::NoChangesLeft ), "No profile changes left on this map" ) && !strcmp( tf_loadout_lock::RefusalText( tf_loadout_lock::Refusal::ModeForbids ), "Loadouts are not used in Gun game" )
		&& !strcmp( tf_loadout_lock::RefusalText( tf_loadout_lock::Refusal::Invalid ), "That profile has an invalid loadout" ) && !strcmp( tf_loadout_lock::RefusalText( tf_loadout_lock::Refusal::None ), "" ), "P15da.1 notes: the refusal texts" );
	Check( !strcmp( tf_loadout_lock::EventName( tf_loadout_lock::ProfileEvent::Registered ), "register" ) && !strcmp( tf_loadout_lock::RefusalName( tf_loadout_lock::Refusal::NoChangesLeft ), "no-changes-left" ) && !strcmp( tf_loadout_lock::BadRequestName( tf_loadout_lock::BadRequest::TooLong ), "too-long" ), "P15da.1 notes: the log names" );
}
