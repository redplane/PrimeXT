/*
tf_menu_action.h - Tactical Force P15db.6: a button whose greyed state stays readable (menu_amd64.dll)
The stock CMenuAction draws a QMF_GRAYED item with uiColorDkGrey (64, 64, 64, 128), which is almost invisible on our button fills. This action keeps
QMF_GRAYED (the item still cannot be focused or clicked) but draws its label in its own colorBase while greyed: the caller sets a dim colour (tf_menu_style
Dim()), so a disabled button reads dimmer than an enabled one but is still readable.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "Action.h"

class CTFReadableAction : public CMenuAction
{
public:
	void Draw( void ) override
	{
		const bool grayed = ( iFlags & QMF_GRAYED ) != 0;
		if( grayed )
			iFlags &= ~QMF_GRAYED;	// draw as an ordinary unfocused item: the fill and colorBase (dim) are used, not the stock dark grey
		CMenuAction::Draw();
		if( grayed )
			iFlags |= QMF_GRAYED;
	}
};
