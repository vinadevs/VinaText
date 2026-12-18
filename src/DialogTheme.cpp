/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "ResourceText.h"
#include "DialogTheme.h"
#include "AppTheme.h"
#include "AppSettings.h"
#include <uxtheme.h>
#include <dwmapi.h>
#include <set>

#pragma comment(lib, "uxtheme.lib")
#pragma comment(lib, "dwmapi.lib")

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

DialogPalette DialogPalette::Current()
{
	DialogPalette p;
	HIGHCONTRAST hc = { sizeof(hc) };
	p.highContrast = ::SystemParametersInfo(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0) && (hc.dwFlags & HCF_HIGHCONTRASTON);
	if (p.highContrast)
	{
		p.back = p.side = p.card = p.field = ::GetSysColor(COLOR_WINDOW);
		p.border = p.text = p.secondary = p.error = ::GetSysColor(COLOR_WINDOWTEXT);
		p.accent = p.selection = p.hover = p.mark = ::GetSysColor(COLOR_HIGHLIGHT);
		p.accentText = ::GetSysColor(COLOR_HIGHLIGHTTEXT);
		return p;
	}
	// the colors of the application theme (AppTheme.h)
	const AppTheme::Palette& t = ThemeMgr.Active();
	using AppTheme::Role;
	p.dark = t.dark;
	p.back = t[Role::DialogBackground];
	p.side = AppTheme::Mix(t[Role::DialogBackground], t[Role::Foreground], 4);
	p.card = t[Role::Background];
	p.border = t[Role::Border];
	p.text = t[Role::Foreground];
	p.secondary = t[Role::ForegroundSecondary];
	p.accent = t[Role::Accent];
	p.accentText = t[Role::AccentForeground];
	p.field = t[Role::InputBackground];
	p.hover = t[Role::Hover];
	p.selection = t[Role::SelectionBackground];
	p.error = t[Role::Error];
	p.mark = AppTheme::Mix(t[Role::Background], t[Role::Warning], 40);
	return p;
}

DialogPalette DialogPalette::ForPane()
{
	DialogPalette p = Current();
	if (!p.highContrast)
	{
		p.back = ThemeMgr.Color(AppTheme::Role::PanelBackground);
		p.field = ThemeMgr.Color(AppTheme::Role::InputBackground);
	}
	return p;
}

bool DialogPalette::operator==(const DialogPalette& o) const
{
	return dark == o.dark && highContrast == o.highContrast && back == o.back && field == o.field && text == o.text && accent == o.accent;
}

namespace DialogTheme
{
	COLORREF Blend(COLORREF a, COLORREF b, int percentB)
	{
		auto mix = [&](int x, int y) { return static_cast<BYTE>((x * (100 - percentB) + y * percentB) / 100); };
		return RGB(mix(GetRValue(a), GetRValue(b)), mix(GetGValue(a), GetGValue(b)), mix(GetBValue(a), GetBValue(b)));
	}

	void FillRound(CDC& dc, const CRect& rc, int radius, COLORREF fill, COLORREF border)
	{
		CBrush brush(fill);
		CPen pen(PS_SOLID, 1, border);
		CBrush* pOldBrush = dc.SelectObject(&brush);
		CPen* pOldPen = dc.SelectObject(&pen);
		dc.RoundRect(rc, CPoint(radius, radius));
		dc.SelectObject(pOldPen);
		dc.SelectObject(pOldBrush);
	}

	void ThemeControl(HWND hWnd, bool dark, LPCWSTR darkTheme)
	{
		if (::IsWindow(hWnd)) ::SetWindowTheme(hWnd, dark ? darkTheme : nullptr, nullptr);
	}

	void UseDarkTitleBar(HWND hWnd, bool dark)
	{
		if (!::IsWindow(hWnd) || (::GetWindowLong(hWnd, GWL_STYLE) & WS_CHILD)) return;
		const BOOL value = dark ? TRUE : FALSE;
		::DwmSetWindowAttribute(hWnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &value, sizeof(value));
	}

	HBRUSH BrushCache::Get(COLORREF color)
	{
		auto it = m_brushes.find(color);
		if (it != m_brushes.end()) return it->second;
		HBRUSH hBrush = ::CreateSolidBrush(color);
		m_brushes[color] = hBrush;
		return hBrush;
	}

	void BrushCache::Clear()
	{
		for (auto& b : m_brushes) ::DeleteObject(b.second);
		m_brushes.clear();
	}

	static bool IsClass(HWND hWnd, LPCTSTR name)
	{
		TCHAR cls[64] = {};
		::GetClassName(hWnd, cls, _countof(cls));
		return _tcsicmp(cls, name) == 0;
	}

	HBRUSH CtlColor(const DialogPalette& pal, BrushCache& brushes, CDC* pDC, CWnd* pWnd, UINT nCtlColor)
	{
		if (pal.highContrast) return nullptr;
		const HWND hWnd = pWnd ? pWnd->GetSafeHwnd() : nullptr;
		const bool enabled = !hWnd || ::IsWindowEnabled(hWnd);
		switch (nCtlColor)
		{
		case CTLCOLOR_EDIT:
		case CTLCOLOR_LISTBOX:
			pDC->SetTextColor(enabled ? pal.text : pal.secondary);
			pDC->SetBkColor(pal.field);
			return brushes.Get(pal.field);
		case CTLCOLOR_STATIC:
			if (hWnd && IsClass(hWnd, _T("Edit")))
			{
				// a read-only or disabled edit box: a field, a little set back
				const COLORREF back = Blend(pal.field, pal.back, 50);
				pDC->SetTextColor(enabled ? pal.text : pal.secondary);
				pDC->SetBkColor(back);
				return brushes.Get(back);
			}
			pDC->SetTextColor(enabled ? pal.text : pal.secondary);
			pDC->SetBkColor(pal.back);
			pDC->SetBkMode(TRANSPARENT);
			return brushes.Get(pal.back);
		case CTLCOLOR_BTN:
		case CTLCOLOR_DLG:
		default:
			pDC->SetTextColor(pal.text);
			pDC->SetBkColor(pal.back);
			return brushes.Get(pal.back);
		}
	}

	bool DrawButton(const DialogPalette& pal, NMCUSTOMDRAW* p, COLORREF behind, bool bPrimary, int dpi)
	{
		if (pal.highContrast) return false;
		const HWND hWnd = p->hdr.hwndFrom;
		const DWORD style = static_cast<DWORD>(::GetWindowLong(hWnd, GWL_STYLE));
		const DWORD type = style & BS_TYPEMASK;
		if (style & (BS_ICON | BS_BITMAP)) return false;
		const bool push = type == BS_PUSHBUTTON || type == BS_DEFPUSHBUTTON || (style & BS_PUSHLIKE);
		const bool check = !push && (type == BS_CHECKBOX || type == BS_AUTOCHECKBOX || type == BS_3STATE || type == BS_AUTO3STATE);
		const bool radio = !push && (type == BS_RADIOBUTTON || type == BS_AUTORADIOBUTTON);
		if (!push && !check && !radio) return false;

		CDC& dc = *CDC::FromHandle(p->hdc);
		CRect rc(p->rc);
		auto s = [&](int n) { return ::MulDiv(n, dpi, 96); };
		const bool disabled = !::IsWindowEnabled(hWnd);
		const bool hot = (p->uItemState & CDIS_HOT) != 0;
		const bool pressed = (p->uItemState & CDIS_SELECTED) != 0;
		const bool focus = (p->uItemState & CDIS_FOCUS) != 0;
		const LRESULT state = ::SendMessage(hWnd, BM_GETCHECK, 0, 0);
		CString text;
		CWnd::FromHandle(hWnd)->GetWindowText(text);
		CFont* pFont = CFont::FromHandle(reinterpret_cast<HFONT>(::SendMessage(hWnd, WM_GETFONT, 0, 0)));
		CFont* pOldFont = dc.SelectObject(pFont);
		dc.SetBkMode(TRANSPARENT);
		const UINT prefix = (::SendMessage(hWnd, WM_QUERYUISTATE, 0, 0) & UISF_HIDEACCEL) ? DT_HIDEPREFIX : 0;
		dc.FillSolidRect(rc, behind);
		const COLORREF textColor = disabled ? Blend(pal.secondary, behind, 40) : pal.text;

		if (push)
		{
			const bool checked = (style & BS_PUSHLIKE) && state == BST_CHECKED;
			const bool primary = bPrimary && !disabled;
			COLORREF fill = primary ? pal.accent : (pressed || checked) ? pal.selection : hot ? pal.hover : pal.field;
			if (primary && (hot || pressed)) fill = Blend(pal.accent, pal.text, pressed ? 25 : 15);
			CRect body(rc);
			body.DeflateRect(1, 1);
			FillRound(dc, body, s(8), fill, primary ? pal.accent : pal.border);
			dc.SetTextColor(primary ? pal.accentText : textColor);
			CRect textRc(body);
			textRc.DeflateRect(s(6), 0);
			dc.DrawText(text, &textRc, ((style & BS_CENTER) == BS_LEFT ? DT_LEFT : DT_CENTER) | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | prefix);
			if (focus && !(::SendMessage(hWnd, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS))
			{
				CRect f(body);
				f.DeflateRect(s(3), s(3));
				CPen pen(PS_SOLID, 1, primary ? pal.accentText : pal.text);
				CPen* pOldPen = dc.SelectObject(&pen);
				CBrush* pOldBrush = static_cast<CBrush*>(dc.SelectStockObject(NULL_BRUSH));
				dc.RoundRect(f, CPoint(s(5), s(5)));
				dc.SelectObject(pOldBrush);
				dc.SelectObject(pOldPen);
			}
		}
		else
		{
			// the box (or circle) and the text beside it; BS_LEFTTEXT puts the box on the right
			const int box = s(16);
			const bool boxRight = (style & BS_LEFTTEXT) != 0;
			CRect b(boxRight ? rc.right - box : rc.left, rc.top + (rc.Height() - box) / 2, 0, 0);
			b.right = b.left + box;
			b.bottom = b.top + box;
			const bool on = state == BST_CHECKED, mixed = state == BST_INDETERMINATE;
			const COLORREF boxFill = disabled ? pal.hover : (on || mixed) ? pal.accent : hot ? pal.hover : pal.field;
			const COLORREF boxBorder = disabled ? pal.border : (on || mixed) ? pal.accent : pal.secondary;
			if (radio)
			{
				FillRound(dc, b, box, (on && !disabled) ? pal.accent : boxFill, boxBorder);
				if (on)
				{
					CRect dot(b);
					dot.DeflateRect(s(5), s(5));
					FillRound(dc, dot, dot.Width(), disabled ? pal.secondary : pal.accentText, disabled ? pal.secondary : pal.accentText);
				}
			}
			else
			{
				FillRound(dc, b, s(5), boxFill, boxBorder);
				const COLORREF mark = disabled ? pal.secondary : pal.accentText;
				CPen pen(PS_SOLID, (std::max)(1, s(2)), mark);
				CPen* pOldPen = dc.SelectObject(&pen);
				if (on)
				{
					// a check mark
					POINT pts[3] = { { b.left + s(4), b.top + s(8) }, { b.left + s(7), b.top + s(11) }, { b.left + s(12), b.top + s(5) } };
					dc.Polyline(pts, 3);
				}
				else if (mixed)
				{
					dc.MoveTo(b.left + s(4), b.top + box / 2);
					dc.LineTo(b.right - s(4), b.top + box / 2);
				}
				dc.SelectObject(pOldPen);
			}
			CRect t(rc);
			if (boxRight) t.right = b.left - s(6);
			else t.left = b.right + s(6);
			dc.SetTextColor(textColor);
			UINT format = DT_LEFT | DT_NOCLIP | prefix | ((style & BS_MULTILINE) ? DT_WORDBREAK | ResourceText::WrapFlag(text) : (DT_SINGLELINE | DT_VCENTER));
			if (style & BS_MULTILINE)
			{
				CRect calc(t);
				dc.DrawText(text, &calc, format | DT_CALCRECT);
				t.top += (t.Height() - calc.Height()) / 2;
			}
			CRect drawn(t);
			dc.DrawText(text, &drawn, format);
			if (focus && !(::SendMessage(hWnd, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS) && !text.IsEmpty())
			{
				CRect calc(t);
				dc.DrawText(text, &calc, (format & ~DT_VCENTER) | DT_CALCRECT);
				calc.OffsetRect(0, (t.Height() - calc.Height()) / 2 * !(style & BS_MULTILINE));
				calc.InflateRect(s(2), 0);
				dc.SetTextColor(pal.text);
				dc.SetBkColor(behind);
				dc.DrawFocusRect(calc);
			}
		}
		dc.SelectObject(pOldFont);
		return true;
	}

	// group box: its title and a thin rounded frame in the palette (the themed group box draws its title in black)
	static LRESULT CALLBACK GroupBoxProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR data)
	{
		if (msg == WM_NCDESTROY) ::RemoveWindowSubclass(hWnd, GroupBoxProc, id);
		if (msg != WM_PAINT) return ::DefSubclassProc(hWnd, msg, wParam, lParam);
		const DialogPalette& pal = *reinterpret_cast<const DialogPalette*>(data);
		PAINTSTRUCT ps;
		CDC* pDC = CDC::FromHandle(::BeginPaint(hWnd, &ps));
		CRect rc;
		::GetClientRect(hWnd, &rc);
		CString text;
		CWnd::FromHandle(hWnd)->GetWindowText(text);
		CFont* pOld = pDC->SelectObject(CFont::FromHandle(reinterpret_cast<HFONT>(::SendMessage(hWnd, WM_GETFONT, 0, 0))));
		const CSize ext = pDC->GetTextExtent(text.IsEmpty() ? CString(_T("X")) : text);
		const int dpi = ::GetDpiForWindow(hWnd);
		auto s = [&](int n) { return ::MulDiv(n, dpi ? dpi : 96, 96); };
		CRect frame(rc);
		frame.top += ext.cy / 2;
		CPen pen(PS_SOLID, 1, pal.border);
		CPen* pOldPen = pDC->SelectObject(&pen);
		CBrush* pOldBrush = static_cast<CBrush*>(pDC->SelectStockObject(NULL_BRUSH));
		pDC->RoundRect(frame, CPoint(s(8), s(8)));
		pDC->SelectObject(pOldBrush);
		pDC->SelectObject(pOldPen);
		if (!text.IsEmpty())
		{
			CRect t(rc.left + s(8), rc.top, rc.left + s(8) + ext.cx + s(8), rc.top + ext.cy);
			pDC->FillSolidRect(t, pal.back);
			pDC->SetBkMode(TRANSPARENT);
			pDC->SetTextColor(::IsWindowEnabled(hWnd) ? pal.text : pal.secondary);
			t.left += s(4);
			const UINT prefix = (::SendMessage(::GetParent(hWnd), WM_QUERYUISTATE, 0, 0) & UISF_HIDEACCEL) ? DT_HIDEPREFIX : 0;
			pDC->DrawText(text, &t, DT_LEFT | DT_TOP | DT_SINGLELINE | prefix);
		}
		pDC->SelectObject(pOld);
		::EndPaint(hWnd, &ps);
		return 0;
	}

	// list view: its column header's text in the palette (custom draw of the header reaches the list, not the dialog)
	static LRESULT CALLBACK ListViewProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR data)
	{
		if (msg == WM_NCDESTROY) ::RemoveWindowSubclass(hWnd, ListViewProc, id);
		if (msg == WM_NOTIFY)
		{
			NMHDR* pHdr = reinterpret_cast<NMHDR*>(lParam);
			if (pHdr->code == NM_CUSTOMDRAW && pHdr->hwndFrom == ListView_GetHeader(hWnd))
			{
				const DialogPalette& pal = *reinterpret_cast<const DialogPalette*>(data);
				NMCUSTOMDRAW* p = reinterpret_cast<NMCUSTOMDRAW*>(lParam);
				if (p->dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
				if (p->dwDrawStage == CDDS_ITEMPREPAINT)
				{
					::SetTextColor(p->hdc, pal.text);
					return CDRF_DODEFAULT;
				}
			}
		}
		return ::DefSubclassProc(hWnd, msg, wParam, lParam);
	}

	// date picker: Windows has no dark style for its field (it stays white). The control paints itself into a bitmap,
	// then the light colors become the palette's: white -> field, black -> text, gray in between; saturated colors
	// (the highlighted part of the date) are kept. Typing, choosing a part and the drop-down calendar stay native.
	// the picker's text is drawn with grayscale smoothing while it is recolored (ClearType's colored edges would stay)
	static const TCHAR* const kDateFontProp = _T("VinaText.DatePickerFont");
	static const TCHAR* const kDateOldFontProp = _T("VinaText.DatePickerOldFont");

	static void SetGrayscaleFont(HWND h, bool on)
	{
		HFONT mine = static_cast<HFONT>(::GetProp(h, kDateFontProp));
		if (on && !mine)
		{
			HFONT current = reinterpret_cast<HFONT>(::SendMessage(h, WM_GETFONT, 0, 0));
			LOGFONT lf = {};
			if (!::GetObject(current ? current : static_cast<HFONT>(::GetStockObject(DEFAULT_GUI_FONT)), sizeof(lf), &lf)) return;
			lf.lfQuality = ANTIALIASED_QUALITY;
			mine = ::CreateFontIndirect(&lf);
			if (!mine) return;
			::SetProp(h, kDateFontProp, mine);
			::SetProp(h, kDateOldFontProp, current);
			::SendMessage(h, WM_SETFONT, reinterpret_cast<WPARAM>(mine), TRUE);
		}
		else if (!on && mine)
		{
			HFONT old = static_cast<HFONT>(::GetProp(h, kDateOldFontProp));
			if (::IsWindow(h)) ::SendMessage(h, WM_SETFONT, reinterpret_cast<WPARAM>(old), TRUE);
			::RemoveProp(h, kDateFontProp);
			::RemoveProp(h, kDateOldFontProp);
			::DeleteObject(mine);
		}
	}

	static LRESULT CALLBACK DatePickerProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR data)
	{
		if (msg == WM_NCDESTROY)
		{
			::RemoveWindowSubclass(hWnd, DatePickerProc, id);
			if (HFONT mine = static_cast<HFONT>(::GetProp(hWnd, kDateFontProp)))
			{
				::RemoveProp(hWnd, kDateFontProp);
				::RemoveProp(hWnd, kDateOldFontProp);
				const LRESULT r = ::DefSubclassProc(hWnd, msg, wParam, lParam);
				::DeleteObject(mine);
				return r;
			}
		}
		if (msg == WM_ERASEBKGND) return 1;   // WM_PAINT fills everything
		if (msg != WM_PAINT && msg != WM_PRINTCLIENT) return ::DefSubclassProc(hWnd, msg, wParam, lParam);
		const DialogPalette& pal = *reinterpret_cast<const DialogPalette*>(data);
		PAINTSTRUCT ps = {};
		HDC hdc = msg == WM_PRINTCLIENT ? reinterpret_cast<HDC>(wParam) : (wParam ? reinterpret_cast<HDC>(wParam) : ::BeginPaint(hWnd, &ps));
		RECT rc;
		::GetClientRect(hWnd, &rc);
		const int w = rc.right - rc.left, h = rc.bottom - rc.top;
		if (w > 0 && h > 0)
		{
			BITMAPINFO bi = {};
			bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
			bi.bmiHeader.biWidth = w;
			bi.bmiHeader.biHeight = -h;
			bi.bmiHeader.biPlanes = 1;
			bi.bmiHeader.biBitCount = 32;
			bi.bmiHeader.biCompression = BI_RGB;
			void* bits = nullptr;
			HDC mem = ::CreateCompatibleDC(hdc);
			HBITMAP bmp = ::CreateDIBSection(hdc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
			if (mem && bmp && bits)
			{
				HGDIOBJ old = ::SelectObject(mem, bmp);
				HBRUSH white = static_cast<HBRUSH>(::GetStockObject(WHITE_BRUSH));
				::FillRect(mem, &rc, white);
				::DefSubclassProc(hWnd, WM_PAINT, reinterpret_cast<WPARAM>(mem), 0);
				const bool enabled = ::IsWindowEnabled(hWnd) != FALSE;
				const COLORREF light = enabled ? pal.field : pal.back, darkInk = enabled ? pal.text : pal.secondary;
				const int lr = GetRValue(light), lg = GetGValue(light), lb = GetBValue(light);
				const int dr = GetRValue(darkInk), dg = GetGValue(darkInk), db = GetBValue(darkInk);
				DWORD* px = static_cast<DWORD*>(bits);
				for (int i = 0, n = w * h; i < n; ++i)
				{
					const int b0 = px[i] & 0xFF, g0 = (px[i] >> 8) & 0xFF, r0 = (px[i] >> 16) & 0xFF;
					const int hi = (std::max)({ r0, g0, b0 }), lo = (std::min)({ r0, g0, b0 });
					if (hi - lo > 60) continue;                       // a color (the selection): kept
					const int l = (r0 * 299 + g0 * 587 + b0 * 114) / 1000;   // 0 black .. 255 white
					const int r = dr + (lr - dr) * l / 255, g = dg + (lg - dg) * l / 255, b = db + (lb - db) * l / 255;
					px[i] = static_cast<DWORD>((r << 16) | (g << 8) | b);
				}
				::BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
				::SelectObject(mem, old);
			}
			if (bmp) ::DeleteObject(bmp);
			if (mem) ::DeleteDC(mem);
		}
		if (msg == WM_PAINT && !wParam) ::EndPaint(hWnd, &ps);
		return 0;
	}

	void ApplyToChildren(CWnd* pDlg, const DialogPalette& pal)
	{
		if (!pDlg || !::IsWindow(pDlg->GetSafeHwnd())) return;
		const bool dark = pal.dark && !pal.highContrast;
		for (HWND h = ::GetWindow(pDlg->GetSafeHwnd(), GW_CHILD); h; h = ::GetWindow(h, GW_HWNDNEXT))
		{
			TCHAR cls[64] = {};
			::GetClassName(h, cls, _countof(cls));
			if (!_tcsicmp(cls, _T("Edit")) || !_tcsicmp(cls, _T("ComboBox")) || !_tcsicmp(cls, _T("SysDateTimePick32")))
			{
				// "CFD" draws the border of an edit box dark but leaves its scroll bars white
				ThemeControl(h, dark, (::GetWindowLong(h, GWL_STYLE) & (WS_VSCROLL | WS_HSCROLL)) ? L"DarkMode_Explorer" : L"DarkMode_CFD");
			}
			else if (!_tcsicmp(cls, _T("ListBox")) || !_tcsicmp(cls, _T("ScrollBar")) || !_tcsicmp(cls, _T("msctls_updown32")) || !_tcsicmp(cls, _T("msctls_trackbar32")) ||
				!_tcsicmp(cls, _T("Scintilla")) || !_tcsicmp(cls, _T("RichEdit20W")) || !_tcsicmp(cls, _T("RICHEDIT50W")))   // their scroll bars
			{
				ThemeControl(h, dark, L"DarkMode_Explorer");
			}
			else if (!_tcsicmp(cls, _T("SysListView32")))
			{
				ThemeControl(h, dark, L"DarkMode_Explorer");
				ThemeControl(ListView_GetHeader(h), dark, L"DarkMode_ItemsView");
				ListView_SetBkColor(h, pal.highContrast ? ::GetSysColor(COLOR_WINDOW) : pal.field);
				ListView_SetTextBkColor(h, pal.highContrast ? ::GetSysColor(COLOR_WINDOW) : pal.field);
				ListView_SetTextColor(h, pal.highContrast ? ::GetSysColor(COLOR_WINDOWTEXT) : pal.text);
				if (pal.highContrast) ::RemoveWindowSubclass(h, ListViewProc, 1);
				else ::SetWindowSubclass(h, ListViewProc, 1, reinterpret_cast<DWORD_PTR>(&pal));
			}
			else if (!_tcsicmp(cls, _T("SysTreeView32")))
			{
				ThemeControl(h, dark, L"DarkMode_Explorer");
				TreeView_SetBkColor(h, pal.highContrast ? static_cast<COLORREF>(-1) : pal.field);
				TreeView_SetTextColor(h, pal.highContrast ? static_cast<COLORREF>(-1) : pal.text);
			}
			else if (!_tcsicmp(cls, _T("Button")) && (::GetWindowLong(h, GWL_STYLE) & BS_TYPEMASK) == BS_GROUPBOX)
			{
				if (pal.highContrast) ::RemoveWindowSubclass(h, GroupBoxProc, 1);
				else ::SetWindowSubclass(h, GroupBoxProc, 1, reinterpret_cast<DWORD_PTR>(&pal));
			}
			if (!_tcsicmp(cls, _T("SysDateTimePick32")))
			{
				if (dark) ::SetWindowSubclass(h, DatePickerProc, 1, reinterpret_cast<DWORD_PTR>(&pal));
				else ::RemoveWindowSubclass(h, DatePickerProc, 1);
				SetGrayscaleFont(h, dark);
				DateTime_SetMonthCalColor(h, MCSC_BACKGROUND, pal.field);
				DateTime_SetMonthCalColor(h, MCSC_MONTHBK, pal.field);
				DateTime_SetMonthCalColor(h, MCSC_TEXT, pal.text);
				DateTime_SetMonthCalColor(h, MCSC_TITLEBK, pal.side);
				DateTime_SetMonthCalColor(h, MCSC_TITLETEXT, pal.text);
				DateTime_SetMonthCalColor(h, MCSC_TRAILINGTEXT, pal.secondary);
			}
			::InvalidateRect(h, nullptr, TRUE);
		}
	}

	static std::set<HWND>& Registered()
	{
		static std::set<HWND> windows;
		return windows;
	}

	void Register(HWND hWnd) { if (hWnd) Registered().insert(hWnd); }
	void Unregister(HWND hWnd) { Registered().erase(hWnd); }

	UINT ThemeChangedMessage()
	{
		static const UINT msg = ::RegisterWindowMessage(_T("VinaText.DialogThemeChanged"));
		return msg;
	}

	void NotifyThemeChanged()
	{
		// a copy: a dialog may close (and unregister) while it is told
		const std::set<HWND> windows = Registered();
		for (HWND h : windows)
		{
			if (::IsWindow(h)) ::SendMessage(h, ThemeChangedMessage(), 0, 0);
			else Unregister(h);
		}
	}
}
