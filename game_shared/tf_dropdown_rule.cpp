/*
tf_dropdown_rule.cpp - Tactical Force P15bt.1: see tf_dropdown_rule.h
*/
#include "tf_dropdown_rule.h"

namespace tf_dropdown_rule
{
PressAction OnMousePress( bool anyOpen, bool cursorInOpenList, bool cursorOnOtherDropDownButton )
{
	if( !anyOpen || cursorInOpenList )
		return PressAction::PassOn;
	if( cursorOnOtherDropDownButton )
		return PressAction::CloseAllThenPassOn;
	return PressAction::CloseAllAndSwallow;
}

bool EscapeClosesList( bool anyOpen )
{
	return anyOpen;
}

bool SwallowRelease( bool pressSwallowed, bool isLeftMouse )
{
	return pressSwallowed && isLeftMouse;
}

int KeepAfterKey( const bool *openBefore, const bool *openAfter, int count )
{
	if( !openBefore || !openAfter || count <= 0 )
		return -1;
	int firstNew = -1, firstOpen = -1;
	for( int i = 0; i < count; i++ )
	{
		if( !openAfter[i] )
			continue;
		if( firstOpen < 0 )
			firstOpen = i;
		if( !openBefore[i] && firstNew < 0 )
			firstNew = i;
	}
	return firstNew >= 0 ? firstNew : firstOpen;
}
}
