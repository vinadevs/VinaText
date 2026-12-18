/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// See ReporterTheme.h. The drawing mirrors src/DialogTheme.cpp (VinaText's dialogs) without MFC.

#include "ReporterTheme.h"
#include "../Localization.h"
#include "../ResourceText.h"
#include "../crash/CrashCore.h"

#include <commctrl.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <algorithm>
#include <cstdlib>
#include <map>

#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "uxtheme.lib")

namespace ReporterTheme
{
	namespace
	{
		struct Palette
		{
			bool themed = false;     // false: the Windows colors (no file, damaged file, high contrast)
			bool dark = false;
			COLORREF back = 0, card = 0, side = 0, border = 0, text = 0, secondary = 0, accent = 0, accentText = 0;
			COLORREF field = 0, hover = 0, selection = 0, error = 0, titleBack = 0, titleText = 0, titleBorder = 0;
		};

		std::wstring g_folder;
		Palette g_pal;
		std::map<COLORREF, HBRUSH> g_brushes;

		const wchar_t* kBanner = L"VinaText.Reporter.BannerUntil";
		const wchar_t* kPrimary = L"VinaText.Reporter.Primary";
		const wchar_t* kWarning = L"VinaText.Reporter.Warning";

		// the colors of the Windows look the crash warning had before themes (white content, light footer)
		constexpr COLORREF kPlainFooter = RGB(243, 243, 243), kPlainLine = RGB(223, 223, 223), kPlainWarning = RGB(170, 60, 0);

		HBRUSH Brush(COLORREF c)
		{
			auto it = g_brushes.find(c);
			if (it != g_brushes.end()) return it->second;
			HBRUSH b = ::CreateSolidBrush(c);
			g_brushes[c] = b;
			return b;
		}

		void ClearBrushes()
		{
			for (auto& b : g_brushes) ::DeleteObject(b.second);
			g_brushes.clear();
		}

		COLORREF Blend(COLORREF a, COLORREF b, int percentB)
		{
			auto mix = [&](int x, int y) { return static_cast<BYTE>((x * (100 - percentB) + y * percentB) / 100); };
			return RGB(mix(GetRValue(a), GetRValue(b)), mix(GetGValue(a), GetGValue(b)), mix(GetBValue(a), GetBValue(b)));
		}

		bool HighContrast()
		{
			HIGHCONTRASTW hc = { sizeof(hc) };
			return ::SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0) && (hc.dwFlags & HCF_HIGHCONTRASTON);
		}

		// reporter-theme.ini: key=RRGGBB lines; every color must be there, or the Windows colors are used
		Palette Load()
		{
			Palette p;
			if (g_folder.empty()) return p;
			HANDLE f = ::CreateFileW((g_folder + L"\\" + Crash::kThemeFile).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
				nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (f == INVALID_HANDLE_VALUE) return p;
			char buf[4096];
			DWORD read = 0;
			const BOOL ok = ::ReadFile(f, buf, sizeof(buf) - 1, &read, nullptr);
			::CloseHandle(f);
			if (!ok) return p;
			buf[read] = 0;
			std::map<std::string, std::string> values;
			for (const char* line = buf; *line; )
			{
				const char* end = line;
				while (*end && *end != '\r' && *end != '\n') ++end;
				const std::string l(line, end);
				const size_t eq = l.find('=');
				if (!l.empty() && l[0] != ';' && eq != std::string::npos) values[l.substr(0, eq)] = l.substr(eq + 1);
				line = end;
				while (*line == '\r' || *line == '\n') ++line;
			}
			if (values["version"] != "1") return p;
			Loc::SetLanguage(values["language"], nullptr); // English when the line or its file is missing
			if (HighContrast() || values["themed"] != "1") return p;
			bool complete = true;
			auto color = [&](const char* key) -> COLORREF
			{
				const std::string& v = values[key];
				if (v.size() != 6 || v.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) { complete = false; return 0; }
				const unsigned long n = std::strtoul(v.c_str(), nullptr, 16);
				return RGB((n >> 16) & 0xFF, (n >> 8) & 0xFF, n & 0xFF);
			};
			p.back = color("back"); p.card = color("card"); p.side = color("side"); p.border = color("border");
			p.text = color("text"); p.secondary = color("secondary"); p.accent = color("accent"); p.accentText = color("accentText");
			p.field = color("field"); p.hover = color("hover"); p.selection = color("selection"); p.error = color("error");
			p.titleBack = color("titleBack"); p.titleText = color("titleText"); p.titleBorder = color("titleBorder");
			p.dark = values["dark"] == "1";
			p.themed = complete;
			return p;
		}

		void Reload()
		{
			ClearBrushes();
			g_pal = Load();
		}

		bool IsClass(HWND h, const wchar_t* name)
		{
			wchar_t cls[64] = {};
			::GetClassNameW(h, cls, _countof(cls));
			return _wcsicmp(cls, name) == 0;
		}

		int Dpi(HWND h)
		{
			const UINT dpi = ::GetDpiForWindow(h);
			return dpi ? static_cast<int>(dpi) : 96;
		}

		// top of the crash warning's footer band, in dialog coordinates (INT_MAX: the dialog has none)
		int FooterTop(HWND dlg)
		{
			const int id = static_cast<int>(reinterpret_cast<INT_PTR>(::GetPropW(dlg, kBanner)));
			HWND ctl = id ? ::GetDlgItem(dlg, id) : nullptr;
			if (!ctl) return INT_MAX;
			RECT r;
			::GetWindowRect(ctl, &r);
			::MapWindowPoints(nullptr, dlg, reinterpret_cast<POINT*>(&r), 2);
			return r.top - (r.bottom - r.top) / 2 - 2;
		}

		// the color behind a control: the content area or the footer band of the crash warning, or the dialog
		COLORREF Behind(HWND dlg, HWND ctl)
		{
			const int footer = FooterTop(dlg);
			if (footer == INT_MAX) return g_pal.themed ? g_pal.back : ::GetSysColor(COLOR_BTNFACE);
			RECT r;
			::GetWindowRect(ctl, &r);
			::MapWindowPoints(nullptr, dlg, reinterpret_cast<POINT*>(&r), 2);
			if (r.top >= footer) return g_pal.themed ? g_pal.side : kPlainFooter;
			return g_pal.themed ? g_pal.card : ::GetSysColor(COLOR_WINDOW);
		}

		void RoundRect(HDC dc, const RECT& rc, int radius, COLORREF fill, COLORREF border)
		{
			HBRUSH brush = ::CreateSolidBrush(fill);
			HPEN pen = ::CreatePen(PS_SOLID, 1, border);
			HGDIOBJ oldBrush = ::SelectObject(dc, brush), oldPen = ::SelectObject(dc, pen);
			::RoundRect(dc, rc.left, rc.top, rc.right, rc.bottom, radius, radius);
			::SelectObject(dc, oldPen);
			::SelectObject(dc, oldBrush);
			::DeleteObject(pen);
			::DeleteObject(brush);
		}

		void FocusFrame(HDC dc, const RECT& rc, int radius, COLORREF color)
		{
			HPEN pen = ::CreatePen(PS_SOLID, 1, color);
			HGDIOBJ oldPen = ::SelectObject(dc, pen), oldBrush = ::SelectObject(dc, ::GetStockObject(NULL_BRUSH));
			::RoundRect(dc, rc.left, rc.top, rc.right, rc.bottom, radius, radius);
			::SelectObject(dc, oldBrush);
			::SelectObject(dc, oldPen);
			::DeleteObject(pen);
		}

		// push buttons and check boxes in the theme colors (NM_CUSTOMDRAW); false: Windows draws it
		bool DrawButton(HWND dlg, NMCUSTOMDRAW* p)
		{
			const HWND h = p->hdr.hwndFrom;
			const DWORD style = static_cast<DWORD>(::GetWindowLongW(h, GWL_STYLE));
			const DWORD type = style & BS_TYPEMASK;
			if (style & (BS_ICON | BS_BITMAP)) return false;
			const bool push = type == BS_PUSHBUTTON || type == BS_DEFPUSHBUTTON;
			const bool check = type == BS_CHECKBOX || type == BS_AUTOCHECKBOX;
			if (!push && !check) return false;

			const HDC dc = p->hdc;
			const RECT rc = p->rc;
			const int dpi = Dpi(h);
			auto s = [&](int n) { return ::MulDiv(n, dpi, 96); };
			const bool disabled = !::IsWindowEnabled(h);
			const bool hot = (p->uItemState & CDIS_HOT) != 0;
			const bool pressed = (p->uItemState & CDIS_SELECTED) != 0;
			const bool focus = (p->uItemState & CDIS_FOCUS) != 0;
			const LRESULT ui = ::SendMessageW(h, WM_QUERYUISTATE, 0, 0);
			const UINT prefix = (ui & UISF_HIDEACCEL) ? DT_HIDEPREFIX : 0;
			const bool showFocus = focus && !(ui & UISF_HIDEFOCUS);
			wchar_t text[256] = {};
			::GetWindowTextW(h, text, _countof(text));
			HGDIOBJ oldFont = ::SelectObject(dc, reinterpret_cast<HFONT>(::SendMessageW(h, WM_GETFONT, 0, 0)));
			::SetBkMode(dc, TRANSPARENT);
			const COLORREF behind = Behind(dlg, h);
			::FillRect(dc, &rc, Brush(behind));
			const COLORREF textColor = disabled ? Blend(g_pal.secondary, behind, 40) : g_pal.text;
			const Palette& pal = g_pal;

			if (push)
			{
				const bool primary = !disabled && ::GetDlgCtrlID(h) == static_cast<int>(reinterpret_cast<INT_PTR>(::GetPropW(dlg, kPrimary)));
				COLORREF fill = primary ? pal.accent : pressed ? pal.selection : hot ? pal.hover : pal.field;
				if (primary && (hot || pressed)) fill = Blend(pal.accent, pal.text, pressed ? 25 : 15);
				RECT body = rc;
				::InflateRect(&body, -1, -1);
				RoundRect(dc, body, s(8), fill, primary ? pal.accent : pal.border);
				::SetTextColor(dc, primary ? pal.accentText : textColor);
				RECT t = body;
				::InflateRect(&t, -s(6), 0);
				::DrawTextW(dc, text, -1, &t, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | prefix);
				if (showFocus)
				{
					RECT f = body;
					::InflateRect(&f, -s(3), -s(3));
					FocusFrame(dc, f, s(5), primary ? pal.accentText : pal.text);
				}
			}
			else
			{
				const int box = s(16);
				RECT b = { rc.left, rc.top + (rc.bottom - rc.top - box) / 2, 0, 0 };
				b.right = b.left + box;
				b.bottom = b.top + box;
				const bool on = ::SendMessageW(h, BM_GETCHECK, 0, 0) == BST_CHECKED;
				const COLORREF boxFill = disabled ? pal.hover : on ? pal.accent : hot ? pal.hover : pal.field;
				const COLORREF boxBorder = disabled ? pal.border : on ? pal.accent : pal.secondary;
				RoundRect(dc, b, s(5), boxFill, boxBorder);
				if (on)
				{
					HPEN pen = ::CreatePen(PS_SOLID, (std::max)(1, s(2)), disabled ? pal.secondary : pal.accentText);
					HGDIOBJ oldPen = ::SelectObject(dc, pen);
					POINT pts[3] = { { b.left + s(4), b.top + s(8) }, { b.left + s(7), b.top + s(11) }, { b.left + s(12), b.top + s(5) } };
					::Polyline(dc, pts, 3);
					::SelectObject(dc, oldPen);
					::DeleteObject(pen);
				}
				RECT t = rc;
				t.left = b.right + s(6);
				::SetTextColor(dc, textColor);
				const UINT format = DT_LEFT | DT_NOCLIP | DT_SINGLELINE | DT_VCENTER | prefix;
				::DrawTextW(dc, text, -1, &t, format);
				if (showFocus && text[0])
				{
					RECT calc = t;
					::DrawTextW(dc, text, -1, &calc, (format & ~DT_VCENTER) | DT_CALCRECT);
					::OffsetRect(&calc, 0, ((t.bottom - t.top) - (calc.bottom - calc.top)) / 2);
					::InflateRect(&calc, s(2), 0);
					::SetTextColor(dc, pal.text);
					::SetBkColor(dc, behind);
					::DrawFocusRect(dc, &calc);
				}
			}
			::SelectObject(dc, oldFont);
			return true;
		}

		// group box: its title and a thin rounded frame (the themed group box draws its title in black)
		LRESULT CALLBACK GroupBoxProc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR)
		{
			if (msg == WM_NCDESTROY) ::RemoveWindowSubclass(h, GroupBoxProc, id);
			if (msg != WM_PAINT || !g_pal.themed) return ::DefSubclassProc(h, msg, wp, lp);
			PAINTSTRUCT ps;
			HDC dc = ::BeginPaint(h, &ps);
			RECT rc;
			::GetClientRect(h, &rc);
			wchar_t text[128] = {};
			::GetWindowTextW(h, text, _countof(text));
			HGDIOBJ oldFont = ::SelectObject(dc, reinterpret_cast<HFONT>(::SendMessageW(h, WM_GETFONT, 0, 0)));
			SIZE ext = {};
			::GetTextExtentPoint32W(dc, text[0] ? text : L"X", text[0] ? static_cast<int>(wcslen(text)) : 1, &ext);
			auto s = [&](int n) { return ::MulDiv(n, Dpi(h), 96); };
			const COLORREF behind = Behind(::GetParent(h), h);
			RECT frame = rc;
			frame.top += ext.cy / 2;
			HPEN pen = ::CreatePen(PS_SOLID, 1, g_pal.border);
			HGDIOBJ oldPen = ::SelectObject(dc, pen), oldBrush = ::SelectObject(dc, ::GetStockObject(NULL_BRUSH));
			::RoundRect(dc, frame.left, frame.top, frame.right, frame.bottom, s(8), s(8));
			::SelectObject(dc, oldBrush);
			::SelectObject(dc, oldPen);
			::DeleteObject(pen);
			if (text[0])
			{
				RECT t = { rc.left + s(8), rc.top, rc.left + s(8) + ext.cx + s(8), rc.top + ext.cy };
				::FillRect(dc, &t, Brush(behind));
				::SetBkMode(dc, TRANSPARENT);
				::SetTextColor(dc, ::IsWindowEnabled(h) ? g_pal.text : g_pal.secondary);
				t.left += s(4);
				::DrawTextW(dc, text, -1, &t, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);
			}
			::SelectObject(dc, oldFont);
			::EndPaint(h, &ps);
			return 0;
		}

		// list view: the text of its column header (the header's custom draw reaches the list, not the dialog)
		LRESULT CALLBACK ListViewProc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR)
		{
			if (msg == WM_NCDESTROY) ::RemoveWindowSubclass(h, ListViewProc, id);
			if (msg == WM_NOTIFY && g_pal.themed)
			{
				NMHDR* hdr = reinterpret_cast<NMHDR*>(lp);
				if (hdr->code == NM_CUSTOMDRAW && hdr->hwndFrom == ListView_GetHeader(h))
				{
					NMCUSTOMDRAW* p = reinterpret_cast<NMCUSTOMDRAW*>(lp);
					if (p->dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
					if (p->dwDrawStage == CDDS_ITEMPREPAINT) { ::SetTextColor(p->hdc, g_pal.text); return CDRF_DODEFAULT; }
				}
			}
			return ::DefSubclassProc(h, msg, wp, lp);
		}

		// edit box: its border, and the square between its two scroll bars, in the theme colors (Windows draws them light)
		LRESULT CALLBACK EditProc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR)
		{
			if (msg == WM_NCDESTROY) ::RemoveWindowSubclass(h, EditProc, id);
			const LRESULT result = ::DefSubclassProc(h, msg, wp, lp);
			if (msg == WM_NCPAINT && g_pal.themed)
			{
				HDC dc = ::GetWindowDC(h);
				RECT rc;
				::GetWindowRect(h, &rc);
				::OffsetRect(&rc, -rc.left, -rc.top);
				const LONG style = ::GetWindowLongW(h, GWL_STYLE);
				const UINT dpi = static_cast<UINT>(Dpi(h));
				// a dialog's WS_BORDER edit box gets WS_EX_CLIENTEDGE (2 pixels at 96 DPI)
				const bool edge = (::GetWindowLongW(h, GWL_EXSTYLE) & WS_EX_CLIENTEDGE) != 0;
				const int frame = edge ? ::GetSystemMetricsForDpi(SM_CXEDGE, dpi) : (style & WS_BORDER) ? 1 : 0;
				if ((style & WS_VSCROLL) && (style & WS_HSCROLL))
				{
					RECT corner = { rc.right - frame - ::GetSystemMetricsForDpi(SM_CXVSCROLL, dpi), rc.bottom - frame - ::GetSystemMetricsForDpi(SM_CYHSCROLL, dpi), rc.right - frame, rc.bottom - frame };
					::FillRect(dc, &corner, Brush(g_pal.dark ? Blend(g_pal.field, g_pal.back, 50) : ::GetSysColor(COLOR_BTNFACE)));
				}
				if (frame > 0)
				{
					::FrameRect(dc, &rc, Brush(g_pal.border));
					const COLORREF inside = Blend(g_pal.field, g_pal.back, 50);   // the read-only text box color
					for (int i = 1; i < frame; ++i)
					{
						::InflateRect(&rc, -1, -1);
						::FrameRect(dc, &rc, Brush(inside));
					}
				}
				::ReleaseDC(h, dc);
			}
			return result;
		}

		// the palette on the dialog's frame and child controls
		void Apply(HWND dlg)
		{
			const Palette& pal = g_pal;
			const bool dark = pal.themed && pal.dark;
			const BOOL darkTitle = dark ? TRUE : FALSE;
			::DwmSetWindowAttribute(dlg, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &darkTitle, sizeof(darkTitle));
			const COLORREF none = 0xFFFFFFFF;  // DWMWA_COLOR_DEFAULT
			const COLORREF caption = pal.themed ? pal.titleBack : none, text = pal.themed ? pal.titleText : none, border = pal.themed ? pal.titleBorder : none;
			::DwmSetWindowAttribute(dlg, 35 /* DWMWA_CAPTION_COLOR */, &caption, sizeof(caption));
			::DwmSetWindowAttribute(dlg, 36 /* DWMWA_TEXT_COLOR */, &text, sizeof(text));
			::DwmSetWindowAttribute(dlg, 34 /* DWMWA_BORDER_COLOR */, &border, sizeof(border));
			for (HWND h = ::GetWindow(dlg, GW_CHILD); h; h = ::GetWindow(h, GW_HWNDNEXT))
			{
				if (IsClass(h, L"Edit"))
				{
					::SetWindowTheme(h, dark ? L"DarkMode_Explorer" : nullptr, nullptr);   // dark scroll bars
					::SetWindowSubclass(h, EditProc, 1, 0);
					::SetWindowPos(h, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
				}
				else if (IsClass(h, WC_LISTVIEWW))
				{
					::SetWindowTheme(h, dark ? L"DarkMode_Explorer" : nullptr, nullptr);
					::SetWindowTheme(ListView_GetHeader(h), dark ? L"DarkMode_ItemsView" : nullptr, nullptr);
					const COLORREF back = pal.themed ? pal.field : ::GetSysColor(COLOR_WINDOW);
					ListView_SetBkColor(h, back);
					ListView_SetTextBkColor(h, back);
					ListView_SetTextColor(h, pal.themed ? pal.text : ::GetSysColor(COLOR_WINDOWTEXT));
					::SetWindowSubclass(h, ListViewProc, 1, 0);
				}
				else if (IsClass(h, L"Button") && (::GetWindowLongW(h, GWL_STYLE) & BS_TYPEMASK) == BS_GROUPBOX)
				{
					::SetWindowSubclass(h, GroupBoxProc, 1, 0);
				}
			}
			::RedrawWindow(dlg, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_FRAME);
		}

		LRESULT CALLBACK DialogProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR)
		{
			static const UINT changed = ::RegisterWindowMessageW(Crash::kThemeChangedMessage);
			const Palette& pal = g_pal;
			const bool banner = ::GetPropW(dlg, kBanner) != nullptr;
			if (msg == changed || msg == WM_SYSCOLORCHANGE || msg == WM_SETTINGCHANGE)   // a theme change; high contrast on or off
			{
				// another dialog of this process may have reloaded already: reloading again is cheap
				Reload();
				Apply(dlg);
				if (msg == changed)
				{
					// another language: the texts of the dialog template, then the dialog's own ones
					if (ResourceText::Reapply(dlg, "")) ::SendMessageW(dlg, kLanguageChanged, 0, 0);
					return 0;
				}
			}
			switch (msg)
			{
			case WM_CTLCOLORDLG:
				if (pal.themed) return reinterpret_cast<LRESULT>(Brush(banner ? pal.card : pal.back));
				break;
			case WM_ERASEBKGND:
				if (banner)
				{
					// the content area, the footer band and the line between them
					RECT rc;
					::GetClientRect(dlg, &rc);
					RECT foot = rc;
					foot.top = FooterTop(dlg);
					rc.bottom = foot.top;
					HDC dc = reinterpret_cast<HDC>(wp);
					::FillRect(dc, &rc, Brush(pal.themed ? pal.card : ::GetSysColor(COLOR_WINDOW)));
					::FillRect(dc, &foot, Brush(pal.themed ? pal.side : kPlainFooter));
					RECT line = { foot.left, foot.top, foot.right, foot.top + 1 };
					::FillRect(dc, &line, Brush(pal.themed ? pal.border : kPlainLine));
					return 1;
				}
				break;
			case WM_CTLCOLORSTATIC:
			case WM_CTLCOLORBTN:
			{
				HWND ctl = reinterpret_cast<HWND>(lp);
				HDC dc = reinterpret_cast<HDC>(wp);
				const bool warning = ::GetPropW(ctl, kWarning) != nullptr;
				if (!pal.themed && !banner)
				{
					if (!warning) break;
					const LRESULT r = ::DefSubclassProc(dlg, msg, wp, lp);
					::SetTextColor(dc, kPlainWarning);
					return r;
				}
				if (pal.themed && msg == WM_CTLCOLORSTATIC && IsClass(ctl, L"Edit"))
				{
					// a read-only edit box: a field, a little set back
					const COLORREF back = Blend(pal.field, pal.back, 50);
					::SetTextColor(dc, pal.text);
					::SetBkColor(dc, back);
					return reinterpret_cast<LRESULT>(Brush(back));
				}
				const COLORREF behind = Behind(dlg, ctl);
				::SetBkMode(dc, TRANSPARENT);
				::SetBkColor(dc, behind);
				if (warning) ::SetTextColor(dc, pal.themed ? pal.error : kPlainWarning);
				else if (pal.themed) ::SetTextColor(dc, ::IsWindowEnabled(ctl) ? pal.text : pal.secondary);
				return reinterpret_cast<LRESULT>(Brush(behind));
			}
			case WM_CTLCOLOREDIT:
			case WM_CTLCOLORLISTBOX:
				if (pal.themed)
				{
					HDC dc = reinterpret_cast<HDC>(wp);
					::SetTextColor(dc, pal.text);
					::SetBkColor(dc, pal.field);
					return reinterpret_cast<LRESULT>(Brush(pal.field));
				}
				break;
			case WM_NOTIFY:
				if (pal.themed)
				{
					NMHDR* hdr = reinterpret_cast<NMHDR*>(lp);
					if (hdr->code == NM_CUSTOMDRAW && IsClass(hdr->hwndFrom, L"Button"))
					{
						NMCUSTOMDRAW* p = reinterpret_cast<NMCUSTOMDRAW*>(lp);
						if (p->dwDrawStage == CDDS_PREPAINT && DrawButton(dlg, p)) return CDRF_SKIPDEFAULT;
					}
				}
				break;
			case WM_NCDESTROY:
				::RemovePropW(dlg, kBanner);
				::RemovePropW(dlg, kPrimary);
				::RemoveWindowSubclass(dlg, DialogProc, id);
				break;
			}
			return ::DefSubclassProc(dlg, msg, wp, lp);
		}
	}

	void SetFolder(const std::wstring& folder)
	{
		g_folder = folder;
		Reload();   // also the language
	}

	void Attach(HWND dlg, unsigned resource, int bannerUntil)
	{
		Reload();   // the file as it is now: VinaText may have changed the theme or the language since this process started
		ResourceText::ApplyDialog(dlg, resource);
		if (bannerUntil) ::SetPropW(dlg, kBanner, reinterpret_cast<HANDLE>(static_cast<INT_PTR>(bannerUntil)));
		// the primary button: the dialog's default button, unless that is Close/Cancel
		for (HWND h = ::GetWindow(dlg, GW_CHILD); h; h = ::GetWindow(h, GW_HWNDNEXT))
		{
			if (IsClass(h, L"Button") && (::GetWindowLongW(h, GWL_STYLE) & BS_TYPEMASK) == BS_DEFPUSHBUTTON && ::GetDlgCtrlID(h) != IDCANCEL)
			{
				::SetPropW(dlg, kPrimary, reinterpret_cast<HANDLE>(static_cast<INT_PTR>(::GetDlgCtrlID(h))));
			}
		}
		::SetWindowSubclass(dlg, DialogProc, 1, 0);
		Apply(dlg);
	}

	void SetWarning(HWND control, bool warning)
	{
		if (warning) ::SetPropW(control, kWarning, reinterpret_cast<HANDLE>(1));
		else ::RemovePropW(control, kWarning);
		::InvalidateRect(control, nullptr, TRUE);
	}
}
