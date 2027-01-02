// tf_loadout_variant_selftest.inc - P15db.2: the variants in the player's profile file (included by tf_loadout_selftest.cpp, test build only; pure code, SP and MP alike)

// ---- P15db.2
namespace tv
{
using namespace tf_loadout_profile;

tf_weapon_attach::Mounted Acog( void )
{
	tf_weapon_attach::Mounted m;
	m.item[(int)tf_weapon_attach::SlotKind::Scope] = tf_weapon_attach::ItemId::Acog;
	return m;
}

Store TwoProfiles( void )
{
	Store s;
	CreateProfile( s, "Main" );
	CreateProfile( s, "Other" );
	SelectProfile( s, 0 );
	return s;
}

std::string Long( int n ) { return std::string( n, 'x' ); }

// a one-profile file: VARS is the "variants" value (JSON text, "" = no key), SLOTS the loadout 1 keys
LoadReport Read( const char *vars, const char *slots, Store &out )
{
	std::string t = "{\"format\":1,\"selectedProfile\":\"Main\",";
	if( vars && *vars )
		t += std::string( "\"variants\":" ) + vars + ",";
	t += std::string( "\"profiles\":[{\"name\":\"Main\",\"selectedLoadout\":1,\"loadouts\":[{" ) + slots + "}]}]}";
	return ParseJson( t.c_str(), out );
}

const char *kM4Slots = "\"primary\":\"weapon_m4a1\",\"primaryVariant\":\"Long range\",\"secondary\":\"weapon_hkusp\"";
const char *kOneOk = "{\"weapon_m4a1\":[{\"name\":\"Long range\",\"attachments\":{\"scope\":\"acog\"}}]}";

void TestVariantCreate( void )
{
	Store s = TwoProfiles();
	const auto acog = Acog();
	Check( CreateVariant( s, "weapon_ak47", "A", acog ) == VariantCheck::NotSupported, "P15db.2 create: a gun that takes nothing (AK-47) -> NotSupported" );
	Check( CreateVariant( s, "weapon_m4a1", "A", tf_weapon_attach::Mounted()) == VariantCheck::NoAttachment, "P15db.2 create: no attachment -> NoAttachment" );
	Check( CreateVariant( s, "weapon_m4a1", "", acog ) == VariantCheck::Empty, "P15db.2 create: empty name" );
	Check( CreateVariant( s, "weapon_m4a1", Long( 25 ).c_str(), acog ) == VariantCheck::TooLong && CreateVariant( s, "weapon_m4a1", Long( 24 ).c_str(), acog ) == VariantCheck::Ok, "P15db.2 create: 25 characters too long, 24 fine" );
	Check( CreateVariant( s, "weapon_m4a1", "a\"b", acog ) == VariantCheck::BadChar, "P15db.2 create: a double quote is a bad character" );
	Check( CreateVariant( s, "weapon_m4a1", " Long", acog ) == VariantCheck::Spaces && CreateVariant( s, "weapon_m4a1", "Long ", acog ) == VariantCheck::Spaces, "P15db.2 create: a leading or trailing space" );
	Check( CreateVariant( s, "weapon_m4a1", "default", acog ) == VariantCheck::Reserved && CreateVariant( s, "weapon_m4a1", "DEFAULT", acog ) == VariantCheck::Reserved, "P15db.2 create: Default is reserved in any letter case" );
	Check( CreateVariant( s, "weapon_m4a1", "Long range", acog ) == VariantCheck::Ok && CreateVariant( s, "weapon_m4a1", "long RANGE", acog ) == VariantCheck::Duplicate, "P15db.2 create: a duplicate in any letter case" );
	Check( CreateVariant( s, "weapon_tmp", "Long range", acog ) == VariantCheck::Ok, "P15db.2 create: the same name on another gun is fine" );
	tf_weapon_attach::Mounted bad;
	bad.item[0] = (tf_weapon_attach::ItemId)9;
	Check( CreateVariant( s, "weapon_m4a1", "Z", bad ) == VariantCheck::NotSupported, "P15db.2 create: an item the gun does not take -> NotSupported" );
	int made = (int)VariantsOf( s, "weapon_m4a1" )->size();	// "xxxx" (24), "Long range"
	for( int i = made; i < kMaxVariantsPerWeapon; i++ )
		CreateVariant( s, "weapon_m4a1", ( "V" + std::to_string( i )).c_str(), acog );
	Check( (int)VariantsOf( s, "weapon_m4a1" )->size() == kMaxVariantsPerWeapon && CreateVariant( s, "weapon_m4a1", "Eleven", acog ) == VariantCheck::TooMany, "P15db.2 create: the 11th variant of a gun -> TooMany" );
	Store none;
	Check( CreateVariant( none, "weapon_m4a1", "A", acog ) == VariantCheck::NoProfile, "P15db.2 create: no profile -> NoProfile" );
	Check( VariantCheckText( VariantCheck::Reserved )[0] == '"' && !strcmp( VariantCheckText( VariantCheck::NotSupported ), "This weapon takes no attachments yet" ), "P15db.2 create: the status texts" );
}

void TestVariantRename( void )
{
	Store s = TwoProfiles();
	const auto acog = Acog();
	CreateVariant( s, "weapon_m4a1", "Long range", acog );
	CreateVariant( s, "weapon_m4a1", "Short", acog );
	Slot placed;
	int cost = 0;
	EquipVariant( s, 0, "weapon_m4a1", "Long range", &placed, &cost );
	SelectProfile( s, 1 );
	EquipVariant( s, 2, "weapon_m4a1", "long range", &placed, &cost );
	SelectProfile( s, 0 );
	Check( RenameVariant( s, "weapon_m4a1", "Long range", "Sniping" ) == VariantCheck::Ok && FindVariant( s, "weapon_m4a1", "sniping" ), "P15db.2 rename: Ok" );
	Check( s.profiles[0].loadouts[0].variant[0] == "Sniping" && s.profiles[1].loadouts[2].variant[0] == "Sniping", "P15db.2 rename: the loadouts of two profiles both follow" );
	Check( RenameVariant( s, "weapon_m4a1", "Sniping", "SNIPING" ) == VariantCheck::Ok && s.profiles[0].loadouts[0].variant[0] == "SNIPING", "P15db.2 rename: its own name in another letter case is allowed" );
	Check( RenameVariant( s, "weapon_m4a1", "Short", "sniping" ) == VariantCheck::Duplicate, "P15db.2 rename: another variant's name (any case) -> Duplicate" );
	Check( RenameVariant( s, "weapon_m4a1", "Short", "Default" ) == VariantCheck::Reserved, "P15db.2 rename: Default is reserved" );
	Check( RenameVariant( s, "weapon_m4a1", "Short", "" ) == VariantCheck::Empty && RenameVariant( s, "weapon_m4a1", "Short", Long( 25 ).c_str()) == VariantCheck::TooLong
		&& RenameVariant( s, "weapon_m4a1", "Short", "a\\b" ) == VariantCheck::BadChar && RenameVariant( s, "weapon_m4a1", "Short", "x " ) == VariantCheck::Spaces, "P15db.2 rename: the name rule" );
	Check( RenameVariant( s, "weapon_m4a1", "Default", "X" ) == VariantCheck::IsDefault && RenameVariant( s, "weapon_m4a1", "", "X" ) == VariantCheck::IsDefault, "P15db.2 rename: the Default cannot be renamed" );
	Check( RenameVariant( s, "weapon_m4a1", "Nope", "X" ) == VariantCheck::NotFound && RenameVariant( s, "weapon_tmp", "Short", "X" ) == VariantCheck::NotFound, "P15db.2 rename: an unknown variant (or one of another gun) -> NotFound" );
}

void TestVariantDelete( void )
{
	Store s = TwoProfiles();
	const auto acog = Acog();
	CreateVariant( s, "weapon_m4a1", "Long range", acog );
	Slot placed;
	int cost = 0;
	EquipVariant( s, 0, "weapon_m4a1", "Long range", &placed, &cost );
	EquipVariant( s, 0, "weapon_hkusp", "", &placed, &cost );
	SelectProfile( s, 1 );
	EquipVariant( s, 1, "weapon_m4a1", "Long range", &placed, &cost );
	SelectProfile( s, 0 );
	const std::string withAcog = WireForLoadout( s.profiles[0], 0 );
	Check( withAcog.size() > 2 && withAcog[0] == '6', "P15db.2 delete: the loadout with the variant sends a v6 wire" );
	int fell = -1;
	Check( DeleteVariant( s, "weapon_m4a1", "LONG RANGE", &fell ) == VariantCheck::Ok && fell == 2, "P15db.2 delete: Ok, two slots of two profiles fall back" );
	Store plain = TwoProfiles();
	EquipVariant( plain, 0, "weapon_m4a1", "", &placed, &cost );
	EquipVariant( plain, 0, "weapon_hkusp", "", &placed, &cost );
	Check( WireForLoadout( s.profiles[0], 0 ) == WireForLoadout( plain.profiles[0], 0 ) && WireForLoadout( s.profiles[0], 0 )[0] == '3', "P15db.2 delete: the wire drops the attachment, byte-identical to a plain loadout" );
	Check( s.profiles[1].loadouts[1].variant[0].empty() && !VariantsOf( s, "weapon_m4a1" ), "P15db.2 delete: both read Default, the list is gone" );
	Check( DeleteVariant( s, "weapon_m4a1", "Default", &fell ) == VariantCheck::IsDefault && DeleteVariant( s, "weapon_m4a1", "Long range", &fell ) == VariantCheck::NotFound, "P15db.2 delete: Default -> IsDefault, an unknown one -> NotFound" );
}

void TestEquipVariant( void )
{
	Store s = TwoProfiles();
	const auto acog = Acog();
	CreateVariant( s, "weapon_m4a1", "Long range", acog );
	CreateVariant( s, "weapon_tmp", "TMP ACOG", acog );
	Slot placed = Slot::Melee;
	int cost = 0;
	Check( EquipVariant( s, 0, "weapon_m4a1", "Long range", &placed, &cost ) == PlaceResult::Placed && placed == Slot::Primary && s.profiles[0].loadouts[0].variant[0] == "Long range", "P15db.2 equip: a variant into an empty Primary" );
	Check( EquipVariant( s, 0, "weapon_tmp", "tmp acog", &placed, &cost ) == PlaceResult::Placed && placed == Slot::Secondary && s.profiles[0].loadouts[0].variant[1] == "TMP ACOG", "P15db.2 equip: the slot of the gun's kind (the TMP is a Secondary), the display case kept" );
	const int before = LoadoutCost( s.profiles[0].loadouts[0] );
	Store plain = TwoProfiles();
	EquipVariant( plain, 0, "weapon_m4a1", "", &placed, &cost );
	EquipVariant( plain, 0, "weapon_tmp", "", &placed, &cost );
	Check( before == LoadoutCost( plain.profiles[0].loadouts[0] ), "P15db.2 equip: the ACOG adds 0 points" );
	ClearSlot( s, 0, Slot::Secondary );	// keeps the replacement inside the budget whatever the guns cost
	Check( EquipVariant( s, 0, "weapon_awp", "", &placed, &cost ) == PlaceResult::Placed && s.profiles[0].loadouts[0].variant[0].empty() && tf_weapon_attach::IsEmpty( s.profiles[0].loadouts[0].attach[0] ), "P15db.2 equip: over a slot holding another gun the old variant is cleared" );
	EquipVariant( s, 0, "weapon_m4a1", "Long range", &placed, &cost );
	PlaceWeapon( s, 0, "weapon_m4a1", &placed );
	Check( s.profiles[0].loadouts[0].variant[0].empty(), "P15db.2 equip: PlaceWeapon after an equip resets the variant (the plain gun)" );
	EquipVariant( s, 0, "weapon_m4a1", "Long range", &placed, &cost );
	Check( ClearSlot( s, 0, Slot::Primary ) && s.profiles[0].loadouts[0].variant[0].empty() && tf_weapon_attach::IsEmpty( s.profiles[0].loadouts[0].attach[0] ), "P15db.2 equip: ClearSlot clears the variant" );
	Check( EquipVariant( s, 0, "weapon_m4a1", "Nope", &placed, &cost ) == PlaceResult::NotChoosable && EquipVariant( s, 0, "weapon_ak47", "Long range", &placed, &cost ) == PlaceResult::NotChoosable, "P15db.2 equip: an unknown variant, or one of another gun, is refused" );
	Check( EquipVariant( s, 7, "weapon_m4a1", "", &placed, &cost ) == PlaceResult::NoProfile, "P15db.2 equip: a bad loadout number" );
	// over budget: fill loadout 2 with packs until the budget is reached, then a gun costs too much
	for( int t = 0; t < tf_loadout_choice::kPackTypes; t++ )
		while( StepPacks( s, 1, t, 1 ) == CountResult::Set ) {}
	Check( EquipVariant( s, 1, "weapon_m4a1", "Long range", &placed, &cost ) == PlaceResult::OverBudget && cost > tf_loadout_choice::kBudget && s.profiles[0].loadouts[1].slot[(int)Slot::Primary].empty(), "P15db.2 equip: over the 10-point budget is refused with the cost, nothing placed" );
}

void TestVariantFileRead( void )
{
	Store s;
	LoadReport r;
	r = Read( "5", kM4Slots, s );
	Check( r.droppedVariants == 1 && r.variantFallbacks == 1 && s.variants.empty(), "P15db.2 read: variants that is not an object is dropped; the slot naming a missing variant reads Default" );
	r = Read( "{\"weapon_m4a1\":5}", "", s );
	Check( r.droppedVariants == 1 && s.variants.empty(), "P15db.2 read: a class value that is not an array" );
	r = Read( "{\"weapon_m4a1\":[{\"attachments\":{\"scope\":\"acog\"}},{\"name\":\"A\"},{\"name\":5,\"attachments\":{}}]}", "", s );
	Check( r.droppedVariants == 3 && s.variants.empty(), "P15db.2 read: an entry without a string name or an attachments object" );
	r = Read( "{\"weapon_m4a1\":[{\"name\":\"A\",\"attachments\":{\"muzzle\":\"acog\"}}]}", "", s );
	Check( r.droppedVariants == 1 && s.variants.empty(), "P15db.2 read: an unknown slot token drops the entry" );
	r = Read( "{\"weapon_m4a1\":[{\"name\":\"A\",\"attachments\":{\"scope\":\"holo\"}},{\"name\":\"B\",\"attachments\":{\"scope\":5}}]}", "", s );
	Check( r.droppedVariants == 2 && s.variants.empty(), "P15db.2 read: an unknown item token drops the entry" );
	r = Read( "{\"weapon_ak47\":[{\"name\":\"A\",\"attachments\":{\"scope\":\"acog\"}}]}", "", s );
	Check( r.droppedVariants == 1 && s.variants.empty(), "P15db.2 read: an item its gun does not take drops the entry (never kept with a silently removed attachment)" );
	r = Read( "{\"weapon_m4a1\":[{\"name\":\"A\",\"attachments\":{}}]}", "", s );
	Check( r.droppedVariants == 1 && s.variants.empty(), "P15db.2 read: no attachment left drops the entry" );
	r = Read( "{\"weapon_m4a1\":[{\"name\":\"a\\\"b\",\"attachments\":{\"scope\":\"acog\"}},{\"name\":\" A\",\"attachments\":{\"scope\":\"acog\"}},{\"name\":\"Default\",\"attachments\":{\"scope\":\"acog\"}}]}", "", s );
	Check( r.droppedVariants == 3 && s.variants.empty(), "P15db.2 read: a bad name (character, space, reserved) drops the entry" );
	r = Read( "{\"weapon_m4a1\":[{\"name\":\"Long\",\"attachments\":{\"scope\":\"acog\"}},{\"name\":\"LONG\",\"attachments\":{\"scope\":\"acog\"}}]}", "", s );
	Check( r.droppedVariants == 1 && s.variants.size() == 1 && s.variants[0].second.size() == 1 && s.variants[0].second[0].name == "Long", "P15db.2 read: a duplicate in another letter case drops the later one (file order)" );
	std::string twelve = "{\"weapon_m4a1\":[";
	for( int i = 0; i < 12; i++ )
		twelve += std::string( i ? "," : "" ) + "{\"name\":\"V" + std::to_string( i ) + "\",\"attachments\":{\"scope\":\"acog\"}}";
	twelve += "]}";
	r = Read( twelve.c_str(), "", s );
	Check( r.droppedVariants == 2 && s.variants[0].second.size() == 10 && s.variants[0].second[9].name == "V9", "P15db.2 read: 12 on one gun -> the first 10 kept, 2 dropped and counted" );
	r = Read( kOneOk, kM4Slots, s );
	Check( r.droppedVariants == 0 && r.variantFallbacks == 0 && s.profiles[0].loadouts[0].variant[0] == "Long range" && s.profiles[0].loadouts[0].attach[0].item[0] == tf_weapon_attach::ItemId::Acog, "P15db.2 read: a good variant resolves on its slot" );
	r = Read( kOneOk, "\"primary\":\"weapon_m4a1\",\"primaryVariant\":\"LONG RANGE\",\"secondary\":\"weapon_hkusp\",\"secondaryVariant\":\"Ghost\"", s );
	Check( r.variantFallbacks == 1 && s.profiles[0].loadouts[0].variant[0] == "Long range" && s.profiles[0].loadouts[0].variant[1].empty(), "P15db.2 read: a slot's name is matched in any case and written in the list's case; a missing one reads Default (counted)" );
	r = Read( kOneOk, "\"primary\":\"weapon_ak47\",\"primaryVariant\":\"Long range\"", s );
	Check( r.variantFallbacks == 1 && s.profiles[0].loadouts[0].variant[0].empty(), "P15db.2 read: a variant of another gun reads Default" );
	r = Read( kOneOk, "\"primary\":\"\",\"primaryVariant\":\"Long range\"", s );
	Check( r.variantFallbacks == 1, "P15db.2 read: a variant on an empty slot reads Default" );
	// a retired class moves its variants to its replacement (the AUG A1 -> AUG A3; P15de.1: the AUG A3 takes the ACOG, so they are kept)
	Store moved;
	moved.variants.push_back( std::make_pair( std::string( "weapon_auga1" ), std::vector<Variant>( 1, Variant())));
	moved.variants.push_back( std::make_pair( std::string( "weapon_aug" ), std::vector<Variant>( 1, Variant())));
	RenameRetiredAll( moved );
	Check( moved.variants.size() == 1 && moved.variants[0].first == "weapon_aug" && moved.variants[0].second.size() == 2, "P15db.2 read: a retired class's variants move to the replacement (after its own)" );
	r = Read( "{\"weapon_auga1\":[{\"name\":\"A\",\"attachments\":{\"scope\":\"acog\"}}]}", "", s );
	Check( r.droppedVariants == 0 && s.variants.size() == 1 && s.variants[0].first == "weapon_aug", "P15db.2 / P15de.1 read: the moved variants are checked against the replacement gun (the AUG A3 takes the ACOG: kept)" );
	// the relocation carries the variant name with the gun (the TMP moves Primary -> Secondary)
	r = Read( "{\"weapon_tmp\":[{\"name\":\"T\",\"attachments\":{\"scope\":\"acog\"}}]}", "\"primary\":\"weapon_tmp\",\"primaryVariant\":\"T\"", s );
	Check( s.profiles[0].loadouts[0].slot[(int)Slot::Secondary] == "weapon_tmp" && s.profiles[0].loadouts[0].variant[1] == "T" && s.profiles[0].loadouts[0].variant[0].empty() && r.variantFallbacks == 0, "P15db.2 read: a misplaced gun takes its variant to its own slot" );
}

void TestVariantFileRoundTrip( void )
{
	Store s = TwoProfiles();
	const auto acog = Acog();
	CreateVariant( s, "weapon_m4a1", "Long range", acog );
	CreateVariant( s, "weapon_m4a1", "Second", acog );
	CreateVariant( s, "weapon_tmp", "TMP ACOG", acog );
	Slot placed;
	int cost = 0;
	EquipVariant( s, 0, "weapon_m4a1", "Second", &placed, &cost );
	EquipVariant( s, 0, "weapon_tmp", "TMP ACOG", &placed, &cost );
	SelectProfile( s, 1 );
	EquipVariant( s, 2, "weapon_m4a1", "Long range", &placed, &cost );
	SelectProfile( s, 0 );
	const std::string text = ToJson( s );
	Store back;
	const LoadReport r = ParseJson( text.c_str(), back );
	Check( r.result == LoadResult::Ok && r.droppedVariants == 0 && r.variantFallbacks == 0, "P15db.2 file: the written file reads back clean" );
	Check( back.variants.size() == 2 && back.variants[0].first == "weapon_m4a1" && back.variants[0].second.size() == 2 && back.variants[0].second[1].name == "Second", "P15db.2 file: the lists keep their class and creation order" );
	bool same = back.profiles.size() == s.profiles.size();
	for( size_t p = 0; same && p < s.profiles.size(); p++ )
		for( int l = 0; l < kLoadouts; l++ )
			for( int k = 0; k < tf_loadout_choice::kAttachSlots; k++ )
				same = same && back.profiles[p].loadouts[l].variant[k] == s.profiles[p].loadouts[l].variant[k] && tf_weapon_attach::Same( back.profiles[p].loadouts[l].attach[k], s.profiles[p].loadouts[l].attach[k] );
	Check( same && ToJson( back ) == text, "P15db.2 file: a round trip gives an equal store and the same text" );
	Store plain = TwoProfiles();
	EquipVariant( plain, 0, "weapon_m4a1", "", &placed, &cost );
	const std::string plainText = ToJson( plain );
	Check( plainText.find( "ariant" ) == std::string::npos && plainText.find( "\"format\": 1" ) != std::string::npos, "P15db.2 file: a store with no variants writes today's text (no variant key, format 1)" );
	Store old;
	const LoadReport ro = ParseJson( "{\"format\":1,\"selectedProfile\":\"A\",\"profiles\":[{\"name\":\"A\",\"selectedLoadout\":2,\"loadouts\":[{\"primary\":\"weapon_ak47\",\"secondary\":\"weapon_glock18\",\"melee\":\"weapon_knife\"}]}]}", old );
	Check( ro.droppedVariants == 0 && ro.variantFallbacks == 0 && old.variants.empty() && WireForLoadout( old.profiles[0], 0 )[0] == '3' && ToJson( old ).find( "ariant" ) == std::string::npos, "P15db.2 file: a file written before P15db reads with no variants, no fallbacks, a v3 wire" );
}

void TestVariantWire( void )
{
	Store s = TwoProfiles();
	const auto acog = Acog();
	CreateVariant( s, "weapon_m4a1", "Long range", acog );
	CreateVariant( s, "weapon_tmp", "TMP ACOG", acog );
	Slot placed;
	int cost = 0;
	EquipVariant( s, 0, "weapon_m4a1", "Long range", &placed, &cost );
	EquipVariant( s, 0, "weapon_hkusp", "", &placed, &cost );
	std::string w = WireForLoadout( s.profiles[0], 0 );
	Check( w[0] == '6' && w.size() > 3 && w.compare( w.size() - 3, 3, ",a0" ) == 0, "P15db.2 wire: an ACOG Primary is the v6 wire ending a0" );
	const tf_loadout_choice::Parsed parsed = tf_loadout_choice::ParseWire( w.c_str(), nullptr );
	Check( parsed.rejectCount == 0 && parsed.loadout.attach[0].item[0] == tf_weapon_attach::ItemId::Acog, "P15db.2 wire: the server's parser reads the attachment back" );
	EquipVariant( s, 0, "weapon_tmp", "TMP ACOG", &placed, &cost );
	w = WireForLoadout( s.profiles[0], 0 );
	Check( w.compare( w.size() - 3, 3, ",aa" ) == 0, "P15db.2 wire: both guns with an ACOG end aa" );
	Store plain = TwoProfiles();
	EquipVariant( plain, 0, "weapon_m4a1", "", &placed, &cost );
	Check( WireForLoadout( plain.profiles[0], 0 )[0] == '3' && WireForSelected( plain ) == WireForLoadout( plain.profiles[0], 0 ), "P15db.2 wire: Default guns only send today's v3 wire" );
	tf_variant_names::Names n = NamesForLoadout( s.profiles[0], 0 );
	Check( !strcmp( n.name[0], "Long range" ) && !strcmp( n.name[1], "TMP ACOG" ), "P15db.2 wire: NamesForLoadout gives the display case" );
	// two tabs with the same wire: the preferred tab wins; none -> false
	s.profiles[0].loadouts[2] = s.profiles[0].loadouts[0];
	s.profiles[0].loadouts[2].variant[0] = "Long range";
	s.profiles[0].loadouts[0].variant[0] = "LR";	// a name only (the attach is the same, so the wire is the same)
	tf_variant_names::Names got;
	Check( NamesForWire( s, w.c_str(), 2, got ) && !strcmp( got.name[0], "Long range" ), "P15db.2 wire: the preferred tab wins when two tabs share a wire" );
	Check( NamesForWire( s, w.c_str(), -1, got ) && !strcmp( got.name[0], "LR" ), "P15db.2 wire: no preferred tab -> the first that equals" );
	Check( !NamesForWire( s, "3,ak47,,knife,,,,,", 0, got ) && !NamesForWire( s, "", 0, got ) && !NamesForWire( plain, WireForSelected( plain ).c_str(), 0, got ), "P15db.2 wire: an unknown wire, an empty one and a loadout with no name -> false" );
	// the P15da set: a changed attachment changes the tag, a changed name alone does not
	s.profiles[0].loadouts[0].variant[0] = "Long range";
	ResolveVariants( s );
	const unsigned tag = tl::SetTag( tl::SetOf( s.profiles[0] ));
	s.variants[0].second[0].name = "Renamed";
	s.profiles[0].loadouts[0].variant[0] = "Renamed";
	Check( tl::SetTag( tl::SetOf( s.profiles[0] )) == tag, "P15db.2 wire: the P15da set tag is the same when only a name changes" );
	s.variants[0].second[0].attach = tf_weapon_attach::Mounted();
	ResolveVariants( s );
	Check( tl::SetTag( tl::SetOf( s.profiles[0] )) != tag && s.profiles[0].loadouts[0].variant[0] == "Renamed", "P15db.2 wire: a changed attachment changes the set tag (read from the file at the next send)" );
	// the menu's read-only profile keeps the attachments of a v6 wire
	Store t = TwoProfiles();
	CreateVariant( t, "weapon_m4a1", "A", acog );
	EquipVariant( t, 0, "weapon_m4a1", "A", &placed, &cost );
	const tl::ProfileSet set = tl::SetOf( t.profiles[0] );
	const Profile rebuilt = tl::ProfileFromWires( set );
	Check( tl::SameSet( tl::SetOf( rebuilt ), set ) && rebuilt.loadouts[0].attach[0].item[0] == tf_weapon_attach::ItemId::Acog && rebuilt.loadouts[0].variant[0].empty(), "P15db.2 rebuild: a v6 wire keeps its attachment, the same tag, no variant name" );
	Check( SlotLabelWithVariant( s.profiles[0].loadouts[0], Slot::Primary ) == "M4A1 (Renamed)" || SlotLabelWithVariant( s.profiles[0].loadouts[0], Slot::Primary ).find( "(Renamed)" ) != std::string::npos, "P15db.2 label: the gun name with the variant in brackets" );
	Check( SlotLabelWithVariant( rebuilt.loadouts[0], Slot::Primary ).find( '(' ) == std::string::npos && SlotLabelWithVariant( rebuilt.loadouts[0], Slot::Explosive ).empty(), "P15db.2 label: Default shows the gun alone, an empty slot nothing" );
}

void TestVariantSendNames( void )
{
	Store s = TwoProfiles();
	const auto acog = Acog();
	Slot placed;
	int cost = 0;
	EquipVariant( s, 0, "weapon_m4a1", "", &placed, &cost );
	Check( NameSendsForSelected( s ).empty() && NameSendsForProfile( s.profiles[0] ).empty(), "P15db.2 send: a Default-only profile sends no tf_loadout_names" );
	CreateVariant( s, "weapon_m4a1", "A", acog );
	CreateVariant( s, "weapon_tmp", "T", acog );
	EquipVariant( s, 0, "weapon_m4a1", "A", &placed, &cost );
	EquipVariant( s, 1, "weapon_m4a1", "A", &placed, &cost );
	EquipVariant( s, 1, "weapon_tmp", "T", &placed, &cost );
	EquipVariant( s, 2, "weapon_tmp", "T", &placed, &cost );
	s.profiles[0].selectedLoadout = 0;
	const std::vector<NameSend> sel = NameSendsForSelected( s );
	Check( sel.size() == 1 && sel[0].wire == WireForLoadout( s.profiles[0], 0 ) && !strcmp( sel[0].names.name[0], "A" ), "P15db.2 send: the selected loadout sends its names with its wire" );
	const std::vector<NameSend> all = NameSendsForProfile( s.profiles[0] );
	Check( all.size() == 3 && all[2].wire == WireForLoadout( s.profiles[0], 0 ) && all[0].wire == WireForLoadout( s.profiles[0], 1 ), "P15db.2 send: one per named loadout, the selected one last (before tf_loadout_profile)" );
	s.profiles[0].loadouts[1] = s.profiles[0].loadouts[0];
	Check( NameSendsForProfile( s.profiles[0] ).size() == 2, "P15db.2 send: two loadouts with the same wire send it once" );
	char cmd[192];
	Check( tf_variant_names::Format( cmd, sizeof( cmd ), sel[0].wire.c_str(), sel[0].names ) && strstr( cmd, "tf_loadout_names" ) && strstr( cmd, "\"A\"" ), "P15db.2 send: the command text of the carrier" );
}

void TestVariantSuite( void )
{
	TestVariantCreate();
	TestVariantRename();
	TestVariantDelete();
	TestEquipVariant();
	TestVariantFileRead();
	TestVariantFileRoundTrip();
	TestVariantWire();
	TestVariantSendNames();
}
}
