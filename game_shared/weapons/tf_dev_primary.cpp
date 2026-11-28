/*
tf_dev_primary.cpp - Tactical Force P11d: the DEV-ONLY dummy primary weapon (see tf_dev_primary.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "tf_dev_primary.h"
#include <utility>

CTFDevPrimaryWeaponContext::CTFDevPrimaryWeaponContext( std::unique_ptr<IWeaponLayer> &&layer ) :
	CHKUSPWeaponContext( std::move( layer ))
{
	m_iId = WEAPON_TF_DEVPRIMARY;
}

int CTFDevPrimaryWeaponContext::GetItemInfo( ItemInfo *p ) const
{
	CHKUSPWeaponContext::GetItemInfo( p );
	p->pszName = "weapon_tf_devprimary";
	p->iSlot = 0;		// Primary
	p->iPosition = 0;
	p->iId = WEAPON_TF_DEVPRIMARY;
	return 1;
}

#endif // TF_DEV_TESTS
