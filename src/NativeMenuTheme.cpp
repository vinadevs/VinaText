/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "NativeMenuTheme.h"
#include "AppTheme.h"
#include "DialogTheme.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

namespace
{
	// undocumented: the messages and structures of the menu bar drawing (user32 "UAH" = user api hook)
	constexpr UINT WM_UAHDRAWMENU = 0x0091;
	constexpr UINT WM_UAHDRAWMENUITEM = 0x0092;

	struct UAHMENU { HMENU hmenu; HDC hdc; DWORD dwFlags; };
	union UAHMENUITEMMETRICS
	{
		struct { DWORD cx; DWORD cy; } rgsizeBar[2];
		struct { DWORD cx; DWORD cy; } rgsizePopup[4];
	};
	struct UAHMENUPOPUPMETRICS { DWORD rgcx[4]; DWORD fUpdateMaxWidths : 2; };
	struct UAHMENUITEM { int iPosition; UAHMENUITEMMETRICS umim; UAHMENUPOPUPMETRICS umpm; };
	struct UAHDRAWMENUITEM { DRAWITEMSTRUCT dis; UAHMENU um; UAHMENUITEM umi; };

	void Fill(HDC hdc, const RECT& rc, COLORREF color)
	{
		HBRUSH brush = ::CreateSolidBrush(color);
		::FillRect(hdc, &rc, brush);
		::DeleteObject(brush);
	}

	// the bar in window coordinates
	bool MenuBarRect(HWND hWnd, RECT& rc)
	{
		MENUBARINFO mbi = { sizeof(mbi) };
		if (!::GetMenuBarInfo(hWnd, OBJID_MENU, 0, &mbi)) return false;
		RECT window;
		::GetWindowRect(hWnd, &window);
		rc = mbi.rcBar;
		::OffsetRect(&rc, -window.left, -window.top);
		return true;
	}

	// Windows draws a light line between the menu bar and the client area after the bar
	void PaintLineBelowBar(HWND hWnd)
	{
		if (!::GetMenu(hWnd)) return;
		RECT client, window;
		::GetClientRect(hWnd, &client);
		::MapWindowPoints(hWnd, nullptr, reinterpret_cast<POINT*>(&client), 2);
		::GetWindowRect(hWnd, &window);
		::OffsetRect(&client, -window.left, -window.top);
		RECT line = client;
		line.bottom = line.top;
		line.top--;
		HDC hdc = ::GetWindowDC(hWnd);
		Fill(hdc, line, THEME_COLOR(MenuBarBackground));
		::ReleaseDC(hWnd, hdc);
	}
}

namespace NativeMenuTheme
{
	namespace { bool g_menusDark = false; }

	bool MenusDark() { return g_menusDark; }

	void SetMenusDark(bool dark)
	{
		HMODULE uxtheme = ::GetModuleHandle(_T("uxtheme.dll"));
		if (!uxtheme) uxtheme = ::LoadLibraryEx(_T("uxtheme.dll"), nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
		if (!uxtheme) return;
		using SetPreferredAppModeFn = int(WINAPI*)(int);   // 0 default, 1 allow dark, 2 force dark, 3 force light
		using FlushMenuThemesFn = void(WINAPI*)();
		auto setMode = reinterpret_cast<SetPreferredAppModeFn>(::GetProcAddress(uxtheme, MAKEINTRESOURCEA(135)));
		auto flush = reinterpret_cast<FlushMenuThemesFn>(::GetProcAddress(uxtheme, MAKEINTRESOURCEA(136)));
		if (!setMode) return;
		setMode(dark ? 2 : 3);
		if (flush) flush();
		g_menusDark = dark;
	}

	bool HandleMessage(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam, LRESULT& result, bool bEnabled)
	{
		if (!bEnabled) return false;
		switch (message)
		{
		case WM_UAHDRAWMENU:
		{
			const UAHMENU* menu = reinterpret_cast<const UAHMENU*>(lParam);
			RECT rc;
			if (!MenuBarRect(hWnd, rc)) return false;
			rc.top -= 1;
			Fill(menu->hdc, rc, THEME_COLOR(MenuBarBackground));
			result = TRUE;
			return true;
		}
		case WM_UAHDRAWMENUITEM:
		{
			const UAHDRAWMENUITEM* item = reinterpret_cast<const UAHDRAWMENUITEM*>(lParam);
			wchar_t text[256] = {};
			MENUITEMINFOW mii = { sizeof(mii) };
			mii.fMask = MIIM_STRING;
			mii.dwTypeData = text;
			mii.cch = _countof(text) - 1;
			::GetMenuItemInfoW(item->um.hmenu, item->umi.iPosition, TRUE, &mii);

			const UINT state = item->dis.itemState;
			const bool disabled = (state & (ODS_GRAYED | ODS_DISABLED)) != 0;
			const bool pushed = (state & ODS_SELECTED) != 0;
			const bool hot = (state & ODS_HOTLIGHT) != 0;
			const bool inactive = (state & ODS_INACTIVE) != 0;
			COLORREF back = THEME_COLOR(MenuBarBackground);
			COLORREF fore = THEME_COLOR(MenuForeground);
			if (disabled) fore = THEME_COLOR(MenuDisabledForeground);
			else if (pushed) { back = THEME_COLOR(MenuHoverBackground); fore = THEME_COLOR(MenuHoverForeground); }
			else if (hot) back = THEME_COLOR(Hover);
			else if (inactive) fore = THEME_COLOR(ForegroundSecondary);
			Fill(item->um.hdc, item->dis.rcItem, back);
			UINT format = DT_CENTER | DT_SINGLELINE | DT_VCENTER;
			if (state & ODS_NOACCEL) format |= DT_HIDEPREFIX;
			::SetBkMode(item->um.hdc, TRANSPARENT);
			::SetTextColor(item->um.hdc, fore);
			RECT rc = item->dis.rcItem;
			::DrawTextW(item->um.hdc, text, -1, &rc, format);
			result = TRUE;
			return true;
		}
		}
		return false;
	}

	void PaintLineBelowMenuBar(HWND hWnd)
	{
		PaintLineBelowBar(hWnd);
	}
}

// scroll bars ---------------------------------------------------------------------------------------------------
// The scroll bars of the editor, the panels and the viewers belong to their windows, and Windows draws them.
// The "DarkMode_Explorer" visual style (Windows 10 1809+) makes Windows draw them dark. Dialogs do this themselves
// (DialogTheme), so only the main window, its panes and floating panes are handled here.
namespace
{
	bool g_scrollBarsDark = false;
	HHOOK g_createHook = nullptr;

	// marks the windows this code made dark, so only those go back when the theme turns light
	ATOM DarkMark()
	{
		static const ATOM atom = ::GlobalAddAtom(_T("VinaText.DarkScrollBars"));
		return atom;
	}

	bool ClassIs(const TCHAR* name, const TCHAR* what) { return _tcsicmp(name, what) == 0; }

	bool InsideDocumentArea(HWND hWnd)
	{
		TCHAR name[64];
		for (HWND h = ::GetParent(hWnd); h; h = ::GetParent(h))
		{
			if (::GetClassName(h, name, _countof(name)) && ClassIs(name, _T("MDIClient"))) return true;
		}
		return false;
	}

	// the theme a window gets: nullptr = do not touch it
	LPCWSTR DarkThemeFor(HWND hWnd)
	{
		TCHAR name[64] = {};
		if (!::GetClassName(hWnd, name, _countof(name))) return nullptr;
		if (ClassIs(name, _T("Scintilla")) || ClassIs(name, _T("SysTreeView32")) || ClassIs(name, _T("SysListView32")) ||
			ClassIs(name, _T("ListBox")) || ClassIs(name, _T("ScrollBar")) ||
			ClassIs(name, _T("RichEdit20W")) || ClassIs(name, _T("RICHEDIT50W")))
			return L"DarkMode_Explorer";
		if (ClassIs(name, _T("Edit")) && (::GetWindowLong(hWnd, GWL_STYLE) & ES_MULTILINE))
			return (::GetWindowLong(hWnd, GWL_STYLE) & (WS_VSCROLL | WS_HSCROLL)) ? L"DarkMode_Explorer" : L"DarkMode_CFD"; // as the dialogs: with scroll bars, they are dark too
		// the column headers of the lists in the panels (Search Result, Path Result, Bookmark): they stayed white
		if (ClassIs(name, _T("SysHeader32")))
			return L"DarkMode_ItemsView"; // the same as the dialogs use for list headers
		// the push buttons of the viewers (Cancel, Try Again): they stayed white
		if (ClassIs(name, _T("Button")) && (::GetWindowLong(hWnd, GWL_STYLE) & BS_TYPEMASK) <= BS_DEFPUSHBUTTON && InsideDocumentArea(hWnd))
			return L"DarkMode_Explorer";
		// the image and PDF viewers draw their own pages and use the scroll bars of their own window
		if (_tcsnicmp(name, _T("Afx"), 3) == 0 && InsideDocumentArea(hWnd))
			return L"DarkMode_Explorer";
		return nullptr;
	}

	// tree and list views are shown in the Windows Explorer style in light themes
	LPCWSTR LightThemeFor(HWND hWnd)
	{
		TCHAR name[64] = {};
		::GetClassName(hWnd, name, _countof(name));
		return ClassIs(name, _T("SysTreeView32")) || ClassIs(name, _T("SysListView32")) ? L"Explorer" : nullptr;
	}

	// a list in a panel: its column header asks the list for its text color, and the dark style alone leaves it
	// dark gray (unreadable). The color is read when the header draws, so it follows theme changes.
	LRESULT CALLBACK PanelListProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR)
	{
		if (msg == WM_NCDESTROY) ::RemoveWindowSubclass(hWnd, PanelListProc, id);
		if (msg == WM_NOTIFY)
		{
			const NMHDR* pHdr = reinterpret_cast<const NMHDR*>(lParam);
			if (pHdr->code == NM_CUSTOMDRAW && pHdr->hwndFrom == ListView_GetHeader(hWnd))
			{
				const NMCUSTOMDRAW* p = reinterpret_cast<const NMCUSTOMDRAW*>(lParam);
				if (p->dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
				if (p->dwDrawStage == CDDS_ITEMPREPAINT)
				{
					::SetTextColor(p->hdc, DialogPalette::ForPane().text);
					return CDRF_DODEFAULT;
				}
			}
		}
		return ::DefSubclassProc(hWnd, msg, wParam, lParam);
	}

	bool IsListView(HWND hWnd)
	{
		TCHAR name[64] = {};
		return ::GetClassName(hWnd, name, _countof(name)) && ClassIs(name, _T("SysListView32"));
	}

	bool g_applying = false; // true while this code changes a visual style (it sends WM_THEMECHANGED)

	void SetStyle(HWND hWnd, LPCWSTR name)
	{
		g_applying = true;
		::SetWindowTheme(hWnd, name, nullptr);
		g_applying = false;
	}

	// force: apply again even when the window is marked (its own code changed its style)
	void ThemeOne(HWND hWnd, bool force = false)
	{
		const bool marked = ::GetProp(hWnd, MAKEINTATOM(DarkMark())) != nullptr;
		if (g_scrollBarsDark == marked && !force) return; // already right: no repaint
		const LPCWSTR dark = DarkThemeFor(hWnd);
		if (!dark) return;
		if (g_scrollBarsDark)
		{
			SetStyle(hWnd, dark);
			if (!marked) ::SetProp(hWnd, MAKEINTATOM(DarkMark()), reinterpret_cast<HANDLE>(1));
			if (IsListView(hWnd)) ::SetWindowSubclass(hWnd, PanelListProc, 1, 0);
		}
		else if (marked)
		{
			SetStyle(hWnd, LightThemeFor(hWnd));
			::RemoveProp(hWnd, MAKEINTATOM(DarkMark()));
			if (IsListView(hWnd)) ::RemoveWindowSubclass(hWnd, PanelListProc, 1);
		}
	}

	BOOL CALLBACK ThemeChild(HWND hWnd, LPARAM) { ThemeOne(hWnd); return TRUE; }

	void ThemeTree(HWND hTop)
	{
		ThemeOne(hTop);
		::EnumChildWindows(hTop, ThemeChild, 0);
	}

	// the main window and its floating panes (top-level windows of this thread that are not dialogs)
	BOOL CALLBACK ThemeTopLevel(HWND hWnd, LPARAM)
	{
		TCHAR name[64] = {};
		::GetClassName(hWnd, name, _countof(name));
		if (!ClassIs(name, _T("#32770"))) ThemeTree(hWnd);
		return TRUE;
	}

	bool OutsideDialogs(HWND hWnd)
	{
		TCHAR name[64] = {};
		const HWND hTop = ::GetAncestor(hWnd, GA_ROOT);
		return hTop && ::GetClassName(hTop, name, _countof(name)) && !ClassIs(name, _T("#32770"));
	}

	// windows made later (a new document, a new panel) get the theme as soon as they exist
	LRESULT CALLBACK AfterMessage(int code, WPARAM wParam, LPARAM lParam)
	{
		if (code == HC_ACTION && g_scrollBarsDark)
		{
			const CWPRETSTRUCT* p = reinterpret_cast<const CWPRETSTRUCT*>(lParam);
			if (p->message == WM_CREATE && p->lResult != -1 && OutsideDialogs(p->hwnd))
				ThemeOne(p->hwnd);
			// some windows set their own visual style after they are made (the file explorer tree sets "Explorer"):
			// a marked window whose style changed without this code gets the dark one back
			else if (p->message == WM_THEMECHANGED && !g_applying && ::GetProp(p->hwnd, MAKEINTATOM(DarkMark())))
				ThemeOne(p->hwnd, true);
		}
		return ::CallNextHookEx(g_createHook, code, wParam, lParam);
	}
}

namespace NativeMenuTheme
{
	void SetScrollBarsDark(bool dark)
	{
		const bool first = !g_createHook;
		const bool changed = dark != g_scrollBarsDark;
		g_scrollBarsDark = dark;
		if (first)
			g_createHook = ::SetWindowsHookEx(WH_CALLWNDPROCRET, AfterMessage, nullptr, ::GetCurrentThreadId());
		// windows already marked are skipped, so this only touches windows that need it
		if (first || changed) ::EnumThreadWindows(::GetCurrentThreadId(), ThemeTopLevel, 0);
	}

	void EndScrollBarTheme()
	{
		if (g_createHook) ::UnhookWindowsHookEx(g_createHook);
		g_createHook = nullptr;
	}
}
