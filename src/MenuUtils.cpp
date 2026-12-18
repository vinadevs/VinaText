/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "Resource.h"
#include "MenuUtils.h"
#include "IconManager.h"
#include "LanguageUI.h"
#include <algorithm>

namespace MenuUtils
{
	void Remove(CMenu* pMenu, std::initializer_list<UINT> ids)
	{
		for (const UINT id : ids) pMenu->DeleteMenu(id, MF_BYCOMMAND);
	}

	void KeepOnly(CMenu* pMenu, std::initializer_list<UINT> ids)
	{
		for (int i = pMenu->GetMenuItemCount() - 1; i >= 0; --i)
		{
			if (CMenu* pSub = pMenu->GetSubMenu(i)) { KeepOnly(pSub, ids); continue; }
			const UINT id = pMenu->GetMenuItemID(i);
			if (id != 0 && std::find(ids.begin(), ids.end(), id) == ids.end()) pMenu->DeleteMenu(i, MF_BYPOSITION);
		}
	}

	void Enable(CMenu* pMenu, std::initializer_list<UINT> ids, bool bEnable)
	{
		for (const UINT id : ids) pMenu->EnableMenuItem(id, MF_BYCOMMAND | (bEnable ? MF_ENABLED : MF_GRAYED));
	}

	static bool IsSeparator(CMenu* pMenu, int nPos)
	{
		return (pMenu->GetMenuState(nPos, MF_BYPOSITION) & MF_SEPARATOR) != 0 && pMenu->GetSubMenu(nPos) == nullptr;
	}

	void Tidy(CMenu* pMenu)
	{
		for (int i = pMenu->GetMenuItemCount() - 1; i >= 0; --i)
		{
			CMenu* pSub = pMenu->GetSubMenu(i);
			if (!pSub) continue;
			Tidy(pSub);
			if (pSub->GetMenuItemCount() == 0) pMenu->DeleteMenu(i, MF_BYPOSITION); // destroys the submenu
		}
		bool bNeedItem = true; // a separator here would be trailing, or directly followed by another one
		for (int i = pMenu->GetMenuItemCount() - 1; i >= 0; --i)
		{
			if (!IsSeparator(pMenu, i)) bNeedItem = false;
			else if (bNeedItem || i == 0) pMenu->DeleteMenu(i, MF_BYPOSITION);
			else bNeedItem = true;
		}
		while (pMenu->GetMenuItemCount() > 0 && IsSeparator(pMenu, 0)) pMenu->DeleteMenu(0, MF_BYPOSITION);
	}

	void SetState(CMenu* pMenu, int nPos, const CString& strState)
	{
		CString strText;
		pMenu->GetMenuString(nPos, strText, MF_BYPOSITION);
		CString strKey;
		const int nTab = strText.Find(_T('\t'));
		if (nTab >= 0) { strKey = strText.Mid(nTab); strText = strText.Left(nTab); }
		const int nOld = strText.Find(_T(" ["));
		if (nOld >= 0) strText = strText.Left(nOld);
		if (!strState.IsEmpty())
		{
			CString strValue(strState);
			strValue.Replace(_T("&"), _T("&&"));
			strText += _T(" [") + strValue + _T("]");
		}
		strText += strKey;
		MENUITEMINFO mii = { sizeof(mii) };
		mii.fMask = MIIM_STRING;
		mii.dwTypeData = const_cast<LPTSTR>(static_cast<LPCTSTR>(strText));
		pMenu->SetMenuItemInfo(nPos, &mii, TRUE);
	}

	CPoint ScreenPoint(CWnd* pWnd, CPoint point)
	{
		if (point.x == -1 && point.y == -1)
		{
			CRect rc;
			pWnd->GetWindowRect(&rc);
			point = CPoint(rc.left + rc.Width() / 4, rc.top + rc.Height() / 4);
		}
		return point;
	}

	void ShowListMenu(CListCtrl* pList, UINT nMenuID, CPoint point)
	{
		CMenu menu;
		if (!LanguageUI::LoadMenu(menu, nMenuID)) return;
		CMenu* pPopup = menu.GetSubMenu(0);
		if (!pPopup) return;
		const bool bRows = pList->GetItemCount() > 0;
		const bool bSelected = pList->GetSelectedCount() > 0;
		Enable(pPopup, { ID_EDIT_SELECT_ALL, ID_EDIT_CLEAR_ALL, ID_EDIT_LOG_TO_EDITOR, ID_EDIT_SAVE_LOG_TO_FILE }, bRows);
		Enable(pPopup, { ID_EDIT_COPY, ID_EDIT_COPY_FULL_PATH, ID_EDIT_COUNT_SELECTION, ID_EDIT_DELETE_FROM_LIST, ID_EDIT_CLEAR_SELECTED,
			ID_EDIT_SEND_RECYCLE_BIN, ID_EDIT_SEARCH_RESULT_WINDOWN_REVEALPATH, ID_EDIT_PATH_RESULT_WINDOWN_REVEALPATH,
			ID_EDIT_BOOKMARK_WINDOWN_REVEALPATH }, bSelected);
		IconMgr.ApplyToMenu(pPopup->GetSafeHmenu()); // icons of the active icon theme
		point = ScreenPoint(pList, point);
		pPopup->TrackPopupMenu(TPM_LEFTALIGN | TPM_RIGHTBUTTON, point.x, point.y, pList);
	}
}
