/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "MainFrm.h"
#include "BaseDoc.h"
#include "ViewBase.h"
#include "AppUtil.h"
#include "AppSettings.h"
#include "ArchiveDoc.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

/////////////////////////////////////////////////////////////////////////////
// CViewBase

IMPLEMENT_DYNCREATE(CViewBase, CView)

CViewBase::~CViewBase()
{
}

BEGIN_MESSAGE_MAP(CViewBase, CView)
	ON_WM_SETFOCUS()
END_MESSAGE_MAP()

/////////////////////////////////////////////////////////////////////////////
// CViewBase diagnostics

#ifdef _DEBUG
void CViewBase::AssertValid() const
{
	CView::AssertValid();
}

void CViewBase::Dump(CDumpContext& dc) const
{
	CView::Dump(dc);
}
#endif //_DEBUG

/////////////////////////////////////////////////////////////////////////////
// CViewBase message handlers

void CViewBase::OnActivateView(BOOL bActivate, CView * pActivateView, CView * pDeactiveView)
{
	CMainFrame* pFrame = AppUtils::GetMainFrame();
	if (!pFrame) return;
	CView::OnActivateView(bActivate, pActivateView, pDeactiveView);
	if (AppSettingMgr.m_bRevealExplorerWhenSwitchFile)
	{
		pFrame->OnOpenFileExplorer();
	}
	pFrame->PostMessage(WM_COMMAND, (WPARAM)UMW_SET_COLOR_ACTIVE_TAB_MDI);
}

// an archive and the entries opened from it are read-only: commands that change something stop here
BOOL CViewBase::OnCmdMsg(UINT nID, int nCode, void* pExtra, AFX_CMDHANDLERINFO* pHandlerInfo)
{
	if (!pHandlerInfo && ArchiveViewer::FilterCommand(m_pDocument, nID, nCode, pExtra)) return TRUE;
	return CView::OnCmdMsg(nID, nCode, pExtra, pHandlerInfo);
}

BOOL CViewBase::PreTranslateMessage(MSG* pMsg)
{
	if (pMsg->message == WM_KEYDOWN && !TextBoxesAreDocument() && ::GetKeyState(VK_CONTROL) < 0 && ::GetKeyState(VK_MENU) >= 0 && ::GetKeyState(VK_SHIFT) >= 0)
	{
		const WPARAM vk = pMsg->wParam;
		TCHAR cls[16] = {};
		if ((vk == 'Z' || vk == 'Y' || vk == 'X' || vk == 'C' || vk == 'V' || vk == 'A' || vk == VK_INSERT) && ::GetClassName(pMsg->hwnd, cls, _countof(cls))
			&& _tcsicmp(cls, _T("Edit")) == 0 && ::IsChild(m_hWnd, pMsg->hwnd))
		{
			if (vk == 'A') { ::SendMessage(pMsg->hwnd, EM_SETSEL, 0, -1); return TRUE; }
			::TranslateMessage(pMsg);
			::DispatchMessage(pMsg);
			return TRUE;
		}
	}
	return CView::PreTranslateMessage(pMsg);
}

void CViewBase::OnDraw(CDC * pDC)
{
}

CBaseDoc* CViewBase::GetBaseDocument() const // non-debug version is inline
{
	ASSERT(m_pDocument->IsKindOf(RUNTIME_CLASS(CBaseDoc)));
	return (CBaseDoc*)m_pDocument;
}