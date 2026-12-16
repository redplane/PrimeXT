/*
tf_menu_dropdown.cpp - Tactical Force P15bt.1: see tf_menu_dropdown.h
*/
#include "extdll_menu.h"
#include "BaseMenu.h"
#include "Utils.h"
#include "tf_menu_dropdown.h"
#include "tf_dropdown_rule.h"

namespace dr = tf_dropdown_rule;

void CTFDropDownGroup::Add( CTFDropDownStr &d, const char *tag )
{
	m_lists.push_back( &d );
	m_tags.push_back( tag ? tag : "" );
	m_before.push_back( 0 );
}

CTFDropDownStr *CTFDropDownGroup::OpenList( void )
{
	for( CTFDropDownStr *l : m_lists )
		if( l->IsOpen())
			return l;
	return nullptr;
}

int CTFDropDownGroup::OpenCount( void ) const
{
	int n = 0;
	for( const CTFDropDownStr *l : m_lists )
		if( l->IsOpen()) n++;
	return n;
}

const char *CTFDropDownGroup::OpenName( void ) const
{
	for( size_t i = 0; i < m_lists.size(); i++ )
		if( m_lists[i]->IsOpen())
			return m_tags[i].c_str();
	return "none";
}

void CTFDropDownGroup::CloseAll( void )
{
	for( CTFDropDownStr *l : m_lists )
		if( l->IsOpen())
			l->MenuClose();
	m_swallowRelease = false;
}

bool CTFDropDownGroup::KeyDown( int key )
{
	CTFDropDownStr *open = OpenList();
	if( UI::Key::IsEscape( key ))
	{
		if( !dr::EscapeClosesList( open != nullptr ))
			return false;
		CloseAll();
		return true;
	}
	if( !UI::Key::IsLeftMouse( key ))
		return false;

	const bool inside = open && UI_CursorInRect( open->GetRenderPosition(), open->GetRenderSize());
	bool onOther = false;	// another list's closed button that a click can open (not hidden, greyed or inactive)
	for( CTFDropDownStr *l : m_lists )
		if( l != open && l->IsVisible() && !( l->iFlags & ( QMF_GRAYED | QMF_INACTIVE )) && UI_CursorInRect( l->GetRenderPosition(), l->GetRenderSize()))
			onOther = true;

	switch( dr::OnMousePress( open != nullptr, inside, onOther ))
	{
	case dr::PressAction::CloseAllAndSwallow:
		CloseAll();
		m_swallowRelease = true;
		return true;
	case dr::PressAction::CloseAllThenPassOn:
		CloseAll();
		return false;
	case dr::PressAction::PassOn:
		break;
	}
	return false;
}

bool CTFDropDownGroup::KeyUp( int key )
{
	const bool left = UI::Key::IsLeftMouse( key );
	const bool swallow = dr::SwallowRelease( m_swallowRelease, left );
	if( left )
		m_swallowRelease = false;
	return swallow;
}

void CTFDropDownGroup::BeforeKey( void )
{
	for( size_t i = 0; i < m_lists.size(); i++ )
		m_before[i] = m_lists[i]->IsOpen() ? 1 : 0;
}

void CTFDropDownGroup::AfterKey( void )
{
	const int n = (int)m_lists.size();
	bool before[16] = {}, after[16] = {};
	if( n > 16 )
		return;
	for( int i = 0; i < n; i++ )
	{
		before[i] = m_before[i] != 0;
		after[i] = m_lists[i]->IsOpen();
	}
	const int keep = dr::KeepAfterKey( before, after, n );
	for( int i = 0; i < n; i++ )
		if( i != keep && after[i] )
			m_lists[i]->MenuClose();
}
