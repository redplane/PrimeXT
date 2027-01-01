// tf_loadout_variant_pages_selftest.inc - P15db.3: the Variants and Create pages' pure texts and states (included by tf_loadout_selftest.cpp, test build only; pure code, SP and MP alike)

// ---- P15db.3
namespace tvp
{
using namespace tf_loadout_profile;

tf_weapon_attach::Mounted Acog( void )
{
	tf_weapon_attach::Mounted m;
	m.item[(int)tf_weapon_attach::SlotKind::Scope] = tf_weapon_attach::ItemId::Acog;
	return m;
}

bool Has( const std::string &s, const char *needle ) { return s.find( needle ) != std::string::npos; }

// the texts of a loadout screen and a page that must never name an attachment unless it is the variant's own name
bool NamesAttachment( const std::string &s ) { return Has( s, "Scope" ) || Has( s, "ACOG" ) || Has( s, "Acog" ); }

void TestOpensVariantsPage( void )
{
	int guns = 0, others = 0;
	bool exact = true;
	for( int i = 0; i < Count(); i++ )
	{
		const Choice &c = At( i );
		const bool gun = ( c.slot == Slot::Primary || c.slot == Slot::Secondary ) && strcmp( c.classname, "weapon_ballisticshield" );
		exact = exact && OpensVariantsPage( c ) == gun;
		guns += gun ? 1 : 0;
		others += gun ? 0 : 1;
	}
	Check( exact && guns > 20 && others > 5, "P15db.3 opens-page: true exactly for the Primary and Secondary guns, false for the shield, knife, grenades, armour" );
	const Choice *tmp = FindByClassname( "weapon_tmp" ), *serbu = FindByClassname( "weapon_serbu" ), *shield = FindByClassname( "weapon_ballisticshield" );
	Check( tmp && serbu && OpensVariantsPage( *tmp ) && OpensVariantsPage( *serbu ) && tmp->slot == Slot::Secondary, "P15db.3 opens-page: the Secondary TMP and the Serbu open the page like a Primary" );
	Check( shield && shield->slot == Slot::Primary && !OpensVariantsPage( *shield ) && IsShieldChoice( "weapon_ballisticshield" ) && !IsShieldChoice( "weapon_m4a1" ) && !IsShieldChoice( nullptr ), "P15db.3 opens-page: the ballistic shield is a Primary and keeps the click-to-place" );
	bool agree = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		if( FindByClassname( e.classname ))
			agree = agree && ( e.weaponClass == tf_weapon_registry::WeaponClass::Shield ) == IsShieldChoice( e.classname );
	}
	Check( agree, "P15db.3 opens-page: IsShieldChoice agrees with the registry's Shield rows (a new shield is added to the one list)" );
}

void TestCardMarkText( void )
{
	Store s;
	CreateProfile( s, "P" );
	CreateVariant( s, "weapon_m4a1", "Long range", Acog());
	CreateVariant( s, "weapon_m4a1", "Rapid", Acog());
	Slot pl;
	Profile &p = s.profiles[0];
	Check( CardMarkText( p, "weapon_m4a1" ).empty() && CardMarkText( p, nullptr ).empty() && CardMarkText( p, "" ).empty(), "P15db.3 card mark: a gun in no loadout has no mark" );
	EquipVariant( s, 0, "weapon_m4a1", "Long range", &pl, nullptr );
	Check( CardMarkText( s.profiles[0], "weapon_m4a1" ) == "Loadout 1 (Long range)", "P15db.3 card mark: Loadout 1 with a variant" );
	EquipVariant( s, 2, "weapon_m4a1", "", &pl, nullptr );
	Check( CardMarkText( s.profiles[0], "weapon_m4a1" ) == "Loadout 1 (Long range), 3", "P15db.3 card mark: Loadout 1 (Long range), 3 (Default shows the number alone)" );
	PlaceWeapon( s, 0, "weapon_m4a1", &pl );
	EquipVariant( s, 2, "weapon_m4a1", "Rapid", &pl, nullptr );
	Check( CardMarkText( s.profiles[0], "weapon_m4a1" ) == "Loadout 1, 3 (Rapid)", "P15db.3 card mark: Loadout 1, 3 (Rapid): each number followed by its own variant" );
	EquipVariant( s, 1, "weapon_m4a1", "Long range", &pl, nullptr );
	Check( CardMarkText( s.profiles[0], "weapon_m4a1" ) == "Loadout 1, 2 (Long range), 3 (Rapid)", "P15db.3 card mark: two variants in two loadouts" );
	PlaceWeapon( s, 0, "weapon_ak47", &pl );
	Check( CardMarkText( s.profiles[0], "weapon_ak47" ) == "Loadout 1", "P15db.3 card mark: a gun that takes nothing shows a plain number" );
}

void TestCreateState( void )
{
	Store none;
	Check( CreateStateFor( none, "weapon_m4a1" ) == CreateState::NoProfile && CreateStateFor( none, "weapon_ak47" ) == CreateState::NoProfile, "P15db.3 create state: no profile wins over no slot" );
	Store s;
	CreateProfile( s, "P" );
	Check( CreateStateFor( s, "weapon_ak47" ) == CreateState::NoSlot && CreateStateFor( s, nullptr ) == CreateState::NoSlot, "P15db.3 create state: the AK-47 has no slot" );
	Check( CreateStateFor( s, "weapon_m4a1" ) == CreateState::Enabled && CreateStateFor( s, "weapon_tmp" ) == CreateState::Enabled, "P15db.3 create state: the M4A1 and the Secondary TMP are enabled" );
	for( int i = 0; i < kMaxVariantsPerWeapon; i++ )
		CreateVariant( s, "weapon_m4a1", ( "V" + std::to_string( i )).c_str(), Acog());
	Check( CreateStateFor( s, "weapon_m4a1" ) == CreateState::AtCap && CreateStateFor( s, "weapon_tmp" ) == CreateState::Enabled && CreateStateFor( s, "weapon_ak47" ) == CreateState::NoSlot, "P15db.3 create state: the 10th variant -> AtCap (per weapon)" );
	Check( !strcmp( CreateStateText( CreateState::Enabled ), "" ) && !strcmp( CreateStateText( CreateState::NoProfile ), "Create a profile first" )
		&& !strcmp( CreateStateText( CreateState::NoSlot ), "This weapon takes no attachments yet" ) && !strcmp( CreateStateText( CreateState::AtCap ), "10 variants at most" ), "P15db.3 create state: the reason texts" );
	Store big = s;
	big.profiles.clear();
	Check( CreateStateFor( big, "weapon_m4a1" ) == CreateState::NoProfile, "P15db.3 create state: no profile wins over the cap" );
}

void TestPageTitleSlotRowUsedIn( void )
{
	Check( VariantsPageTitle( "M4A1" ) == "M4A1 variants" && VariantsPageTitle( "" ) == "Weapon variants" && VariantsPageTitle( nullptr ) == "Weapon variants", "P15db.3 title: \"<gun> variants\"" );
	Check( SlotRowText( tf_weapon_attach::SlotKind::Scope, tf_weapon_attach::ItemId::None ) == "Scope: None" && SlotRowText( tf_weapon_attach::SlotKind::Scope, tf_weapon_attach::ItemId::Acog ) == "Scope: ACOG", "P15db.3 slot row: Scope: None / Scope: ACOG (the Create page's own column)" );
	Store s;
	CreateProfile( s, "P" );
	CreateVariant( s, "weapon_m4a1", "Long range", Acog());
	Slot pl;
	EquipVariant( s, 1, "weapon_m4a1", "Long range", &pl, nullptr );
	PlaceWeapon( s, 2, "weapon_m4a1", &pl );
	const Profile &p = s.profiles[0];
	Check( VariantUsedIn( p, "weapon_m4a1", "Long range" ) == 2u && VariantUsedIn( p, "weapon_m4a1", "long RANGE" ) == 2u, "P15db.3 used-in: the variant's loadout (any letter case)" );
	Check( VariantUsedIn( p, "weapon_m4a1", "" ) == 4u && VariantUsedIn( p, "weapon_m4a1", "Default" ) == 4u && VariantUsedIn( p, "weapon_m4a1", nullptr ) == 4u, "P15db.3 used-in: Default is a gun with no variant (\"\", \"Default\", null)" );
	Check( VariantUsedIn( p, "weapon_ak47", "" ) == 0u && VariantUsedIn( p, nullptr, "" ) == 0u && VariantUsedIn( p, "weapon_m4a1", "Other" ) == 0u, "P15db.3 used-in: another gun, a null class, an unknown variant -> none" );
}

void TestRowAndPreviewTexts( void )
{
	Store s;
	CreateProfile( s, "P" );
	CreateVariant( s, "weapon_m4a1", "Long range", Acog());
	CreateVariant( s, "weapon_tmp", "TMP ACOG", Acog());
	Slot pl;
	EquipVariant( s, 0, "weapon_m4a1", "Long range", &pl, nullptr );
	EquipVariant( s, 0, "weapon_tmp", "TMP ACOG", &pl, nullptr );
	Profile p = s.profiles[0];
	Check( SlotLabelWithVariant( p.loadouts[0], Slot::Primary ) == "M4A1 (Long range)" && SlotLabelWithVariant( p.loadouts[0], Slot::Secondary ) == "TMP (TMP ACOG)", "P15db.3 rows: the gun name with the variant in brackets" );
	PlaceWeapon( s, 0, "weapon_m4a1", &pl );
	Check( SlotLabelWithVariant( s.profiles[0].loadouts[0], Slot::Primary ) == "M4A1" && SlotLabelWithVariant( s.profiles[0].loadouts[1], Slot::Primary ).empty(), "P15db.3 rows: Default shows the gun name alone; an empty slot shows nothing" );
	char a[200], b[200];
	tl::PreviewLine( p, 0, 0, a, sizeof( a ));
	tl::PreviewLine( p, 0, 1, b, sizeof( b ));
	Check( !strcmp( a, "Loadout 1 (selected): Primary M4A1 (Long range) | Secondary TMP (TMP ACOG)" ), "P15db.3 preview: part 0 shows the variant names in brackets" );
	Check( !Has( b, "(" ) || !NamesAttachment( b ), "P15db.3 preview: part 1 names no attachment" );
	// the no-attachment-text rule: the card mark, the row label and the preview name an attachment only through the variant's own name
	Store t;
	CreateProfile( t, "P" );
	CreateVariant( t, "weapon_m4a1", "Long range", Acog());
	EquipVariant( t, 0, "weapon_m4a1", "Long range", &pl, nullptr );
	const Profile &q = t.profiles[0];
	char pv[200];
	tl::PreviewLine( q, 0, 0, pv, sizeof( pv ));
	Check( !NamesAttachment( CardMarkText( q, "weapon_m4a1" )) && !NamesAttachment( SlotLabelWithVariant( q.loadouts[0], Slot::Primary )) && !NamesAttachment( pv ) && !NamesAttachment( VariantsPageTitle( "M4A1" )),
		"P15db.3 no attachment text: no mark, row label, preview or title says Scope or ACOG unless it is the variant's own name" );
	Check( NamesAttachment( SlotRowText( tf_weapon_attach::SlotKind::Scope, tf_weapon_attach::ItemId::Acog )), "P15db.3 no attachment text: only the Create page's own slot column names an attachment" );
	// a variant whose own name says ACOG shows it (it is the player's name, not attachment text)
	CreateVariant( t, "weapon_m4a1", "ACOG", Acog());
	EquipVariant( t, 0, "weapon_m4a1", "ACOG", &pl, nullptr );
	Check( SlotLabelWithVariant( t.profiles[0].loadouts[0], Slot::Primary ) == "M4A1 (ACOG)" && CardMarkText( t.profiles[0], "weapon_m4a1" ) == "Loadout 1 (ACOG)", "P15db.3 rows: a variant named ACOG shows its own name" );
	// a hand-built loadout with an unknown gun keeps its stored name; a profile from wires (the locked view) has no variant names
	Profile u = p;
	u.loadouts[2].slot[0] = "weapon_zzz_future";
	char uo[200];
	tl::PreviewLine( u, 2, 0, uo, sizeof( uo ));
	Check( Has( uo, "Primary weapon_zzz_future" ), "P15db.3 preview: an unknown stored name is shown as stored" );
}

void TestVariantCharFilter( void )
{
	bool ok = true;
	for( int c = 0; c < 256; c++ )
	{
		const bool want = c >= 0x20 && c <= 0x7E && c != '"' && c != '\\';
		ok = ok && VariantNameCharOk( c ) == want && VariantCharAllowed( c ) == want;
	}
	Check( ok, "P15db.3 filter: refuses \", \\, control bytes and bytes above 0x7E; accepts every other printable character" );
	Check( !VariantNameCharOk( -1 ) && !VariantNameCharOk( 0x7F ) && VariantNameCharOk( ' ' ) && VariantNameCharOk( '~' ) && VariantNameCharOk( '^' ), "P15db.3 filter: edge characters" );
}

void TestVariantPagesSuite( void )
{
	TestOpensVariantsPage();
	TestCardMarkText();
	TestCreateState();
	TestPageTitleSlotRowUsedIn();
	TestRowAndPreviewTexts();
	TestVariantCharFilter();
}
}
