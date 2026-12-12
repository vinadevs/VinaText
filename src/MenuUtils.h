/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

#include <initializer_list>

// helpers shared by the menus of the application. Items are addressed by command ID, never by position.
namespace MenuUtils
{
	void Remove(CMenu* pMenu, std::initializer_list<UINT> ids);       // at any depth
	void KeepOnly(CMenu* pMenu, std::initializer_list<UINT> ids);     // at any depth
	void Enable(CMenu* pMenu, std::initializer_list<UINT> ids, bool bEnable);
	void Tidy(CMenu* pMenu);                                          // empty submenus and useless separators
	// shows the current value next to an item or a submenu: "Encoding [UTF-8]"
	void SetState(CMenu* pMenu, int nPos, const CString& strState);
	// Shift+F10 / menu key: (-1,-1) becomes a point inside the window
	CPoint ScreenPoint(CWnd* pWnd, CPoint point);
	// context menu of a result list: translated, themed, unavailable commands disabled
	void ShowListMenu(CListCtrl* pList, UINT nMenuID, CPoint point);
}
