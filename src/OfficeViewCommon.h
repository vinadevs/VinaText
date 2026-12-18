/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// helpers shared by OfficeView.cpp, OfficeViewWord.cpp, OfficeViewExcel.cpp and OfficeViewSlides.cpp

#include "OfficeCore.h"
#include "AppTheme.h"
#include "OfficeRender.h"

namespace OfficeViewCommon
{
	constexpr UINT WM_OFFICE_OPEN_LINKS = WM_APP + 0x341;
	constexpr UINT WM_OFFICE_KEY_COMMAND = WM_APP + 0x342;   // wParam = command (KeyCommand)
	constexpr UINT WM_OFFICE_APP_KEY = WM_APP + 0x343;       // an application shortcut pressed in the Word page
	constexpr UINT_PTR TIMER_FIND = 1;
	constexpr UINT_PTR TIMER_SLIDE_RENDER = 2;
	constexpr UINT_PTR TIMER_GRID_SCROLL = 3;
	constexpr UINT KEY_CLOSE_FIND = 1;                       // pseudo commands of KeyCommand
	constexpr UINT KEY_NOTHING = 2;                          // swallowed (editing shortcuts of a read-only document)
	constexpr UINT KEY_APPLY_ZOOM = 3;
	constexpr size_t MAX_COPY_CELLS = 1000000;               // Excel range copy (TSV)
	constexpr size_t MAX_COPY_CHARS = 32u * 1024 * 1024;

	bool IsDark();
	COLORREF BarBackground();
	COLORREF BarText();
	COLORREF BarSecondaryText();
	COLORREF BarHot();
	COLORREF BarChecked();
	COLORREF BarLine();
	HBRUSH InputBrush(CDC* pDC, UINT nCtlColor, CWnd* pWnd);
	COLORREF ViewerBackground();
	COLORREF NoticeBackground();
	COLORREF NoticeText();
	COLORREF Accent();

	CString W(const std::wstring& s);
	std::wstring S(const CString& s);
	std::wstring TakeString(LPWSTR p);
	bool StartsWith(const std::wstring& s, const wchar_t* prefix);
	CString Thousands(unsigned long long n);
	CString SizeText(unsigned long long bytes);
	void FillAlpha(CDC& dc, const CRect& rc, COLORREF color, BYTE alpha);
	void DrawBitmap(CDC& dc, const Office::Bitmap& b, const CRect& dest);
	bool IsWebAddress(const std::wstring& address);
	bool CopyToClipboard(HWND hOwner, const CString& strText);
	inline COLORREF ToColorRef(const Office::Rgba& c) { return RGB(c.r, c.g, c.b); }

	// the viewer's shortcuts: a command, KEY_CLOSE_FIND, KEY_NOTHING, or 0 (not a shortcut of the viewer)
	UINT KeyCommand(UINT vk, bool bCtrl, bool bShift, bool bAlt, bool bFindBar, Office::Kind kind);

	// WebView2 page scripts (run by the view; the page runs no script of its own)
	std::wstring JsString(const CString& s);
	std::wstring JsonValueToText(const std::wstring& json);
	int JsonNumber(const std::wstring& json, const wchar_t* key);
	extern const wchar_t SCRIPT_FIND[];
	extern const wchar_t SCRIPT_CLEAR_FIND[];
	extern const wchar_t SCRIPT_SELECT_ALL[];
	extern const wchar_t SCRIPT_SELECTION[];
}
