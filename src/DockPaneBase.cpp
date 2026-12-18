/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "StdAfx.h"
#include <afxribbonres.h>
#include "DockPaneBase.h"
#include "MainFrm.h"

IMPLEMENT_DYNCREATE(CDockPaneBase, CDockablePane)

CDockPaneBase::CDockPaneBase(void) 
{
}

CDockPaneBase::~CDockPaneBase(void)
{
}

int CDockPaneBase::OnCreate(LPCREATESTRUCT lp)
{
	if (CDockablePane::OnCreate(lp) == -1)
		return -1;

	return 0;
}

void CDockPaneBase::OnSize(UINT nType, int cx, int cy)
{
	CDockablePane::OnSize(nType, cx, cy);
}

BOOL CDockPaneBase::OnBeforeFloat(CRect & rectFloat, AFX_DOCK_METHOD dockMethod)
{
	CMainFrame* pFrame = DYNAMIC_DOWNCAST(CMainFrame, AfxGetMainWnd());
	ASSERT(pFrame);
	if (!pFrame) return FALSE;
	pFrame->ReactiveTabAfterFloatPane();
	return TRUE;
}

// the menu of the pane caption: MFC made it with its own English texts
BOOL CDockPaneBase::OnBeforeShowPaneMenu(CMenu& menu)
{
	// the items are found by MFC's own text: their command ids are private to MFC
	const struct { UINT idEnglish; LPCTSTR text; } items[] = {
		{ IDS_AFXBARRES_FLOATING, Loc::T("main.pane_floating", L"&Floating") }, { IDS_AFXBARRES_DOCKING, Loc::T("main.pane_docking", L"Doc&king") },
		{ IDS_AFXBARRES_TABBED, Loc::T("main.pane_tabbed", L"&Tabbed Document") }, { IDS_AFXBARRES_AUTOHIDE, Loc::T("main.pane_auto_hide", L"&Auto Hide") },
		{ IDS_AFXBARRES_HIDE, Loc::T("main.pane_hide", L"&Hide") } };
	for (int i = menu.GetMenuItemCount() - 1; i >= 0; --i)
	{
		CString shown;
		menu.GetMenuString(i, shown, MF_BYPOSITION);
		for (const auto& item : items)
		{
			CString english;
			if (!english.LoadString(item.idEnglish) || english != shown) continue;
			MENUITEMINFO info = { sizeof(info) };
			info.fMask = MIIM_STRING;
			info.dwTypeData = const_cast<LPTSTR>(item.text);
			menu.SetMenuItemInfo(i, &info, TRUE);
			break;
		}
	}
	return CDockablePane::OnBeforeShowPaneMenu(menu);
}

BEGIN_MESSAGE_MAP(CDockPaneBase, CDockablePane)
	ON_WM_ERASEBKGND()
END_MESSAGE_MAP()


