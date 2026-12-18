/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "Resource.h"
#include "DialogBase.h"
#include "IconManager.h"
#include "ResourceText.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif //#ifdef _DEBUG

#pragma warning(suppress: 26455)

namespace
{
	const TCHAR* const DIALOG_STATE_SECTION = _T("DialogState");
	const UINT WM_DIALOG_THEME_CHANGED = DialogTheme::ThemeChangedMessage();
}

void CBrowseEdit::EnableFileBrowse(LPCTSTR lpszDefExt, LPCTSTR lpszFilter, DWORD dwFlags)
{
	ENSURE(GetSafeHwnd() != NULL);
	m_Mode = BrowseMode_File;
	m_strDefFileExt = lpszDefExt ? lpszDefExt : _T("");
	m_strFileFilter = lpszFilter ? lpszFilter : _T("");
	m_dwFileDialogFlags = dwFlags;
	LoadBrowseImage();
	OnChangeLayout();
}

void CBrowseEdit::EnableFolderBrowse(LPCTSTR lpszTitle, UINT ulFlags)
{
	ENSURE(GetSafeHwnd() != NULL);
	ENSURE(afxShellManager != NULL);
	m_Mode = BrowseMode_Folder;
	m_strBrowseFolderTitle = lpszTitle ? lpszTitle : _T("");
	m_ulBrowseFolderFlags = ulFlags;
	LoadBrowseImage();
	OnChangeLayout();
}

void CBrowseEdit::LoadBrowseImage()
{
	// MFC's default browse picture, as CMFCEditBrowseCtrl::SetInternalImage loads it, but the bitmap is freed
	// once the image list holds its copy
	if (m_ImageBrowse.GetSafeHandle()) m_ImageBrowse.DeleteImageList();
	const UINT resId = GetGlobalData()->Is32BitIcons() ? IDB_AFXBARRES_BROWSE32 : IDB_AFXBARRES_BROWSE;
	LPCTSTR lpszName = MAKEINTRESOURCE(resId);
	HBITMAP hbmp = static_cast<HBITMAP>(::LoadImage(AfxFindResourceHandle(lpszName, RT_BITMAP), lpszName, IMAGE_BITMAP, 0, 0, LR_CREATEDIBSECTION));
	if (!hbmp) return;
	BITMAP bmp = {};
	::GetObject(hbmp, sizeof(bmp), &bmp);
	UINT nFlags = ILC_MASK;
	switch (bmp.bmBitsPixel)
	{
	case 8: nFlags |= ILC_COLOR8; break;
	case 16: nFlags |= ILC_COLOR16; break;
	case 24: nFlags |= ILC_COLOR24; break;
	case 32: nFlags |= ILC_COLOR32; break;
	default: nFlags |= ILC_COLOR4; break;
	}
	m_ImageBrowse.Create(16, 16, nFlags, 0, 0);
	m_ImageBrowse.Add(CBitmap::FromHandle(hbmp), RGB(255, 0, 255));
	::DeleteObject(hbmp);
	m_sizeImage = CSize(16, 16);
	m_bDefaultImage = TRUE;
}

CDlgBase::CDlgBase(UINT nIDTemplate, CWnd * pParent)
	: CDialogEx(nIDTemplate, pParent)
{
}

BEGIN_MESSAGE_MAP(CDlgBase, CDialogEx)
	ON_WM_CTLCOLOR()
	ON_WM_ERASEBKGND()
	ON_WM_DESTROY()
	ON_WM_SYSCOLORCHANGE()
	ON_WM_SETTINGCHANGE()
	ON_WM_GETMINMAXINFO()
	ON_WM_SIZE()
	ON_REGISTERED_MESSAGE(WM_DIALOG_THEME_CHANGED, &CDlgBase::OnThemeChanged)
END_MESSAGE_MAP()

BOOL CDlgBase::OnInitDialog()
{
	CDialogEx::OnInitDialog();
	// the labels and buttons of the template; the code of the dialog comes after this
	ResourceText::ApplyDialog(GetSafeHwnd(), static_cast<UINT>(reinterpret_cast<UINT_PTR>(m_lpszTemplateName)));

	if (!(GetStyle() & WS_CHILD))
	{
		HICON hIcon = AfxGetApp()->LoadIcon(IDR_MAINFRAME);
		SetIcon(hIcon, TRUE);
		SetIcon(hIcon, FALSE);
	}
	if (!m_strDlgCaption.IsEmpty())
	{
		SetWindowText(m_strDlgCaption);
	}
	DialogTheme::Register(GetSafeHwnd());
	PreventChildFlicker();
	ApplyTheme();
	return TRUE;
}

void CDlgBase::PreventChildFlicker()
{
	// the dialog does not paint its background over its controls (they flickered while a pane or dialog was resized)
	ModifyStyle(0, WS_CLIPCHILDREN);
	// a group box draws only its frame and label: it stays transparent, so the dialog still paints the area inside it
	for (CWnd* pChild = GetWindow(GW_CHILD); pChild; pChild = pChild->GetWindow(GW_HWNDNEXT))
	{
		TCHAR cls[16] = {};
		::GetClassName(pChild->m_hWnd, cls, _countof(cls));
		if (!_tcsicmp(cls, _T("Button")) && (pChild->GetStyle() & BS_TYPEMASK) == BS_GROUPBOX)
			pChild->ModifyStyleEx(0, WS_EX_TRANSPARENT);
	}
}

int CDlgBase::Scale(int n) const
{
	return ::MulDiv(n, IconMgr.SystemDpi(), 96);
}

void CDlgBase::ApplyTheme()
{
	m_Palette = m_bPaneDialog ? DialogPalette::ForPane() : DialogPalette::Current();
	m_Brushes.Clear();
	DialogTheme::UseDarkTitleBar(GetSafeHwnd(), m_Palette.dark && !m_Palette.highContrast);
	DialogTheme::ApplyToChildren(this, m_Palette);
	RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_FRAME);
}

HBRUSH CDlgBase::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor)
{
	if (HBRUSH hBrush = DialogTheme::CtlColor(m_Palette, m_Brushes, pDC, pWnd, nCtlColor)) return hBrush;
	return CDialogEx::OnCtlColor(pDC, pWnd, nCtlColor);
}

BOOL CDlgBase::OnEraseBkgnd(CDC* pDC)
{
	if (m_Palette.highContrast) return CDialogEx::OnEraseBkgnd(pDC);
	CRect rc;
	GetClientRect(&rc);
	pDC->FillSolidRect(rc, m_Palette.back);
	return TRUE;
}

BOOL CDlgBase::OnNotify(WPARAM wParam, LPARAM lParam, LRESULT* pResult)
{
	NMHDR* pHdr = reinterpret_cast<NMHDR*>(lParam);
	if (pHdr && pHdr->code == NM_CUSTOMDRAW && !m_Palette.highContrast)
	{
		TCHAR cls[16] = {};
		::GetClassName(pHdr->hwndFrom, cls, _countof(cls));
		if (_tcsicmp(cls, _T("Button")) == 0)
		{
			NMCUSTOMDRAW* p = reinterpret_cast<NMCUSTOMDRAW*>(lParam);
			if (p->dwDrawStage == CDDS_PREPAINT)
			{
				// the primary button: the dialog's default button
				const DWORD defId = static_cast<DWORD>(SendMessage(DM_GETDEFID));
				const bool bPrimary = HIWORD(defId) == DC_HASDEFID && LOWORD(defId) == static_cast<UINT>(::GetDlgCtrlID(pHdr->hwndFrom));
				if (DialogTheme::DrawButton(m_Palette, p, m_Palette.back, bPrimary, IconMgr.SystemDpi()))
				{
					*pResult = CDRF_SKIPDEFAULT;
					return TRUE;
				}
			}
		}
	}
	return CDialogEx::OnNotify(wParam, lParam, pResult);
}

LRESULT CDlgBase::OnThemeChanged(WPARAM, LPARAM)
{
	ApplyTheme();
	return 0;
}

void CDlgBase::OnSysColorChange()
{
	CDialogEx::OnSysColorChange();
	ApplyTheme(); // high contrast turned on or off
}

void CDlgBase::OnSettingChange(UINT uFlags, LPCTSTR lpszSection)
{
	CDialogEx::OnSettingChange(uFlags, lpszSection);
	if (uFlags == SPI_SETHIGHCONTRAST) ApplyTheme();
}

void CDlgBase::EnableResize(std::initializer_list<Anchor> anchors, LPCTSTR strStateKey)
{
	// a sizing frame that keeps the client area of the template
	CRect client;
	GetClientRect(&client);
	ModifyStyle(0, WS_THICKFRAME | WS_MAXIMIZEBOX);
	CRect window(client);
	::AdjustWindowRectEx(&window, GetStyle(), FALSE, GetExStyle());
	SetWindowPos(nullptr, 0, 0, window.Width(), window.Height(), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
	CRect rcWindow;
	GetWindowRect(&rcWindow);
	m_MinTrackSize = rcWindow.Size();

	EnableDynamicLayout(TRUE);
	CMFCDynamicLayout* pLayout = GetDynamicLayout();
	pLayout->Create(this);
	for (const Anchor& a : anchors)
	{
		CWnd* pCtrl = GetDlgItem(a.id);
		if (!pCtrl) continue;
		pLayout->AddItem(pCtrl->GetSafeHwnd(), CMFCDynamicLayout::MoveHorizontalAndVertical(a.moveX, a.moveY), CMFCDynamicLayout::SizeHorizontalAndVertical(a.sizeX, a.sizeY));
	}

	if (strStateKey && *strStateKey)
	{
		m_strStateKey = strStateKey;
		CWinApp* pApp = AfxGetApp();
		const int x = pApp->GetProfileInt(DIALOG_STATE_SECTION, m_strStateKey + _T("X"), INT_MIN);
		const int y = pApp->GetProfileInt(DIALOG_STATE_SECTION, m_strStateKey + _T("Y"), INT_MIN);
		const int w = pApp->GetProfileInt(DIALOG_STATE_SECTION, m_strStateKey + _T("Width"), 0);
		const int h = pApp->GetProfileInt(DIALOG_STATE_SECTION, m_strStateKey + _T("Height"), 0);
		if (x != INT_MIN && y != INT_MIN && w >= m_MinTrackSize.cx && h >= m_MinTrackSize.cy)
		{
			// only where a monitor still shows it, and no larger than that monitor's work area
			CRect saved(x, y, x + w, y + h);
			if (HMONITOR hMon = ::MonitorFromRect(&saved, MONITOR_DEFAULTTONULL))
			{
				MONITORINFO mi = { sizeof(mi) };
				::GetMonitorInfo(hMon, &mi);
				const CRect work(mi.rcWork);
				saved.right = saved.left + (std::min)(saved.Width(), work.Width());
				saved.bottom = saved.top + (std::min)(saved.Height(), work.Height());
				if (saved.right > work.right) saved.OffsetRect(work.right - saved.right, 0);
				if (saved.bottom > work.bottom) saved.OffsetRect(0, work.bottom - saved.bottom);
				if (saved.left < work.left) saved.OffsetRect(work.left - saved.left, 0);
				if (saved.top < work.top) saved.OffsetRect(0, work.top - saved.top);
				MoveWindow(saved);
			}
		}
	}
}

void CDlgBase::SetFillColumn(UINT listId, int column)
{
	for (auto& fill : m_FillColumns)
	{
		if (fill.first == listId) { fill.second = column; FitFillColumns(); return; }
	}
	m_FillColumns.emplace_back(listId, column);
	FitFillColumns();
}

void CDlgBase::FitFillColumns()
{
	for (const auto& fill : m_FillColumns)
	{
		CListCtrl* pList = static_cast<CListCtrl*>(GetDlgItem(fill.first));
		if (!pList || !pList->GetHeaderCtrl()) continue;
		const int nColumns = pList->GetHeaderCtrl()->GetItemCount();
		if (fill.second < 0 || fill.second >= nColumns) continue;
		CRect rc;
		pList->GetClientRect(&rc);
		int others = 0;
		for (int i = 0; i < nColumns; ++i)
		{
			if (i != fill.second) others += pList->GetColumnWidth(i);
		}
		pList->SetColumnWidth(fill.second, (std::max)(Scale(80), rc.Width() - others));
	}
}

void CDlgBase::OnSize(UINT nType, int cx, int cy)
{
	CDialogEx::OnSize(nType, cx, cy); // the dynamic layout moves the controls here
	if (nType != SIZE_MINIMIZED) FitFillColumns();
}

void CDlgBase::OnGetMinMaxInfo(MINMAXINFO* lpMMI)
{
	CDialogEx::OnGetMinMaxInfo(lpMMI);
	if (m_MinTrackSize.cx > 0)
	{
		lpMMI->ptMinTrackSize.x = m_MinTrackSize.cx;
		lpMMI->ptMinTrackSize.y = m_MinTrackSize.cy;
	}
}

void CDlgBase::OnDestroy()
{
	if (!m_strStateKey.IsEmpty() && !IsIconic())
	{
		WINDOWPLACEMENT wp = { sizeof(wp) };
		if (GetWindowPlacement(&wp))
		{
			// screen coordinates (the placement's normal position is in work area coordinates)
			CRect rc;
			if (IsZoomed()) rc = wp.rcNormalPosition;
			else GetWindowRect(&rc);
			CWinApp* pApp = AfxGetApp();
			pApp->WriteProfileInt(DIALOG_STATE_SECTION, m_strStateKey + _T("X"), rc.left);
			pApp->WriteProfileInt(DIALOG_STATE_SECTION, m_strStateKey + _T("Y"), rc.top);
			pApp->WriteProfileInt(DIALOG_STATE_SECTION, m_strStateKey + _T("Width"), rc.Width());
			pApp->WriteProfileInt(DIALOG_STATE_SECTION, m_strStateKey + _T("Height"), rc.Height());
		}
	}
	DialogTheme::Unregister(GetSafeHwnd());
	CDialogEx::OnDestroy();
}
