/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// no precompiled header: the crash reporter builds this file too
#include "ResourceText.h"
#include "Localization.h"
#include <commctrl.h>
#include <algorithm>
#include <vector>

namespace ResourceText
{
	namespace
	{
		const Entry* g_entries = nullptr;
		size_t g_count = 0;
		const wchar_t* const PROP_TEMPLATE = L"VinaText.DialogTemplate";

		bool IsClass(HWND h, const wchar_t* name)
		{
			wchar_t cls[32] = {};
			::GetClassNameW(h, cls, _countof(cls));
			return _wcsicmp(cls, name) == 0;
		}

		std::wstring TextOf(HWND h)
		{
			const int n = ::GetWindowTextLengthW(h);
			std::wstring s(static_cast<size_t>(n) + 1, L'\0');
			s.resize(::GetWindowTextW(h, &s[0], n + 1));
			return s;
		}

		// a label with several lines, painted as Windows does it but with WrapFlag
		void PaintLabel(HWND h, HDC dc)
		{
			const std::wstring text = TextOf(h);
			const LONG style = ::GetWindowLongW(h, GWL_STYLE), type = style & SS_TYPEMASK;
			RECT rc;
			::GetClientRect(h, &rc);
			const HFONT font = reinterpret_cast<HFONT>(::SendMessageW(h, WM_GETFONT, 0, 0));
			const int saved = ::SaveDC(dc);
			if (font) ::SelectObject(dc, font);
			const HBRUSH brush = reinterpret_cast<HBRUSH>(::SendMessageW(::GetParent(h), WM_CTLCOLORSTATIC, reinterpret_cast<WPARAM>(dc), reinterpret_cast<LPARAM>(h)));
			::FillRect(dc, &rc, brush ? brush : ::GetSysColorBrush(COLOR_3DFACE));
			if (!::IsWindowEnabled(h)) ::SetTextColor(dc, ::GetSysColor(COLOR_GRAYTEXT));
			const UINT state = static_cast<UINT>(::SendMessageW(h, WM_QUERYUISTATE, 0, 0));
			::DrawTextW(dc, text.c_str(), -1, &rc, DT_WORDBREAK | DT_EXPANDTABS | WrapFlag(text.c_str()) | (type == SS_CENTER ? DT_CENTER : type == SS_RIGHT ? DT_RIGHT : DT_LEFT)
				| (style & SS_NOPREFIX ? DT_NOPREFIX : state & UISF_HIDEACCEL ? DT_HIDEPREFIX : 0));
			::RestoreDC(dc, saved);
		}

		LRESULT CALLBACK LabelProc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR)
		{
			switch (msg)
			{
			case WM_PAINT:
			{
				PAINTSTRUCT ps;
				PaintLabel(h, ::BeginPaint(h, &ps));
				::EndPaint(h, &ps);
				return 0;
			}
			case WM_PRINTCLIENT:
				PaintLabel(h, reinterpret_cast<HDC>(wp));
				return 0;
			case WM_SETTEXT:
			case WM_ENABLE:
			{
				// the control paints these changes itself, without WM_PAINT
				const LRESULT r = ::DefSubclassProc(h, msg, wp, lp);
				::InvalidateRect(h, nullptr, TRUE);
				return r;
			}
			case WM_NCDESTROY:
				::RemoveWindowSubclass(h, LabelProc, id);
				break;
			}
			return ::DefSubclassProc(h, msg, wp, lp);
		}

		void WrapLabels(HWND dlg)
		{
			RECT lines = { 0, 0, 0, 14 };   // dialog units: two lines need 16
			::MapDialogRect(dlg, &lines);
			for (HWND h = ::GetWindow(dlg, GW_CHILD); h; h = ::GetWindow(h, GW_HWNDNEXT))
			{
				RECT rc;
				::GetClientRect(h, &rc);
				if (rc.bottom >= lines.bottom && IsClass(h, L"Static") && (::GetWindowLongW(h, GWL_STYLE) & SS_TYPEMASK) <= SS_RIGHT) ::SetWindowSubclass(h, LabelProc, 1, 0);
			}
		}

		std::wstring MenuText(HMENU menu, int i)
		{
			const int n = ::GetMenuStringW(menu, i, nullptr, 0, MF_BYPOSITION);
			std::wstring s(static_cast<size_t>(n) + 1, L'\0');
			s.resize(::GetMenuStringW(menu, i, &s[0], n + 1, MF_BYPOSITION));
			return s;
		}

		void WalkMenu(HMENU menu, const Entry* entries, size_t count, int& index, size_t& next)
		{
			const int items = ::GetMenuItemCount(menu);
			for (int i = 0; i < items; ++i)
			{
				const std::wstring text = MenuText(menu, i);
				if (!text.empty())
				{
					while (next < count && entries[next].index < index) ++next;
					if (next < count && entries[next].index == index && text == entries[next].english)
					{
						const wchar_t* shown = Loc::T(entries[next].key, entries[next].english);
						if (shown != entries[next].english)
						{
							MENUITEMINFOW info = { sizeof(info) };
							info.fMask = MIIM_STRING;
							info.dwTypeData = const_cast<wchar_t*>(shown);
							::SetMenuItemInfoW(menu, i, TRUE, &info);
						}
					}
					++index;
				}
				if (HMENU sub = ::GetSubMenu(menu, i)) WalkMenu(sub, entries, count, index, next);
			}
		}

		// the entries of a resource follow each other in the table, ordered by index
		const Entry* Find(char kind, unsigned resource, size_t& count)
		{
			size_t i = 0;
			while (i < g_count && !(g_entries[i].kind == kind && g_entries[i].resource == resource)) ++i;
			const size_t first = i;
			while (i < g_count && g_entries[i].kind == kind && g_entries[i].resource == resource) ++i;
			count = i - first;
			return count ? g_entries + first : nullptr;
		}

		// how much wider the control must be for its text: 1.0 fits
		double WidthNeeded(HDC dc, HWND h)
		{
			const std::wstring text = TextOf(h);
			RECT rc;
			::GetClientRect(h, &rc);
			const int width = rc.right, height = rc.bottom;
			if (text.empty() || width <= 0 || height <= 0) return 1.0;
			const LONG style = ::GetWindowLongW(h, GWL_STYLE);
			TEXTMETRICW tm = {};
			::GetTextMetricsW(dc, &tm);
			const int unit = tm.tmAveCharWidth;
			if (IsClass(h, L"Button"))
			{
				const LONG type = style & BS_TYPEMASK;
				RECT r = { 0, 0, 0, 0 };
				::DrawTextW(dc, text.c_str(), -1, &r, DT_CALCRECT | DT_SINGLELINE);
				const int room = type == BS_PUSHBUTTON || type == BS_DEFPUSHBUTTON || type == BS_OWNERDRAW ? 2 * unit : type == BS_GROUPBOX ? 3 * unit : tm.tmHeight + unit;
				return static_cast<double>(r.right + room) / width;
			}
			if (!IsClass(h, L"Static")) return 1.0;
			const LONG type = style & SS_TYPEMASK;
			if (type > SS_RIGHT && type != SS_LEFTNOWORDWRAP) return 1.0;
			for (int percent = 100; percent <= 200; percent += 5)
			{
				RECT r = { 0, 0, ::MulDiv(width, percent, 100), 0 };
				::DrawTextW(dc, text.c_str(), -1, &r, DT_CALCRECT | DT_WORDBREAK | WrapFlag(text.c_str()) | (style & SS_NOPREFIX ? DT_NOPREFIX : 0));
				if (r.bottom <= height + tm.tmHeight / 3 && r.right <= ::MulDiv(width, percent, 100)) return percent / 100.0;
			}
			return 2.0;
		}

		// a label or a check box grows into the free space at its right, up to the next control or the end of its group
		void GrowLabels(HWND dlg)
		{
			RECT client, margin = { 0, 0, 8, 0 };
			::GetClientRect(dlg, &client);
			::MapDialogRect(dlg, &margin);
			struct Place { HWND h; RECT rc; bool group; };
			std::vector<Place> places;
			for (HWND h = ::GetWindow(dlg, GW_CHILD); h; h = ::GetWindow(h, GW_HWNDNEXT))
			{
				RECT rc;
				::GetWindowRect(h, &rc);
				::MapWindowPoints(nullptr, dlg, reinterpret_cast<POINT*>(&rc), 2);
				places.push_back({ h, rc, IsClass(h, L"Button") && (::GetWindowLongW(h, GWL_STYLE) & BS_TYPEMASK) == BS_GROUPBOX });
			}
			HDC dc = ::GetDC(dlg);
			const HFONT font = reinterpret_cast<HFONT>(::SendMessageW(dlg, WM_GETFONT, 0, 0));
			const HGDIOBJ old = ::SelectObject(dc, font ? font : ::GetStockObject(DEFAULT_GUI_FONT));
			for (Place& p : places)
			{
				const LONG style = ::GetWindowLongW(p.h, GWL_STYLE), type = style & BS_TYPEMASK;
				const bool check = IsClass(p.h, L"Button") && type != BS_PUSHBUTTON && type != BS_DEFPUSHBUTTON && type != BS_OWNERDRAW && type != BS_GROUPBOX;
				const bool label = IsClass(p.h, L"Static") && ((style & SS_TYPEMASK) == SS_LEFT || (style & SS_TYPEMASK) == SS_LEFTNOWORDWRAP);
				if (p.group || (!check && !label)) continue;
				const double needed = WidthNeeded(dc, p.h);
				if (needed <= 1.0) continue;
				LONG limit = client.right - margin.right;
				for (const Place& q : places)
				{
					if (q.h == p.h || q.rc.bottom <= p.rc.top || q.rc.top >= p.rc.bottom) continue;
					if (q.group && q.rc.left <= p.rc.left && q.rc.right >= p.rc.right) limit = (std::min)(limit, q.rc.right - margin.right / 2);
					else if (q.rc.left >= p.rc.right) limit = (std::min)(limit, q.rc.left - margin.right / 4);
				}
				const LONG width = (std::min)(static_cast<LONG>((p.rc.right - p.rc.left) * needed) + 1, limit - p.rc.left);
				if (width <= p.rc.right - p.rc.left) continue;
				p.rc.right = p.rc.left + width;
				::SetWindowPos(p.h, nullptr, 0, 0, width, p.rc.bottom - p.rc.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
			}
			::SelectObject(dc, old);
			::ReleaseDC(dlg, dc);
		}

		void FitWidth(HWND dlg)
		{
			GrowLabels(dlg);
			if (::GetWindowLongW(dlg, GWL_STYLE) & WS_CHILD) return; // docked: the width of the pane is the choice of the user
			HDC dc = ::GetDC(dlg);
			const HFONT font = reinterpret_cast<HFONT>(::SendMessageW(dlg, WM_GETFONT, 0, 0));
			const HGDIOBJ old = ::SelectObject(dc, font ? font : ::GetStockObject(DEFAULT_GUI_FONT));
			double scale = 1.0;
			for (HWND h = ::GetWindow(dlg, GW_CHILD); h; h = ::GetWindow(h, GW_HWNDNEXT))
			{
				RECT rc;
				::GetWindowRect(h, &rc);
				// controls of 10 x 10 units are placed by the dialog itself, which measures its texts
				RECT units = { 0, 0, 12, 0 };
				::MapDialogRect(dlg, &units);
				if (rc.right - rc.left > units.right) scale = (std::max)(scale, WidthNeeded(dc, h));
			}
			::SelectObject(dc, old);
			::ReleaseDC(dlg, dc);
			scale = (std::min)(scale, 1.7);
			if (scale <= 1.01) return;
			struct Place { HWND h; RECT rc; };
			std::vector<Place> places;
			for (HWND h = ::GetWindow(dlg, GW_CHILD); h; h = ::GetWindow(h, GW_HWNDNEXT))
			{
				RECT rc;
				::GetWindowRect(h, &rc);
				::MapWindowPoints(nullptr, dlg, reinterpret_cast<POINT*>(&rc), 2);
				places.push_back({ h, rc });
			}
			RECT window, client;
			::GetWindowRect(dlg, &window);
			::GetClientRect(dlg, &client);
			const int frame = (window.right - window.left) - client.right;
			::SetWindowPos(dlg, nullptr, 0, 0, static_cast<int>(client.right * scale) + frame, window.bottom - window.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
			for (const Place& p : places)
			{
				const int left = static_cast<int>(p.rc.left * scale), width = static_cast<int>((p.rc.right - p.rc.left) * scale);
				int height = p.rc.bottom - p.rc.top;
				if (IsClass(p.h, L"ComboBox"))
				{
					// the window rectangle of a closed combo box leaves its list out
					RECT list = {};
					::SendMessageW(p.h, CB_GETDROPPEDCONTROLRECT, 0, reinterpret_cast<LPARAM>(&list));
					height = list.bottom - list.top;
				}
				::SetWindowPos(p.h, nullptr, left, p.rc.top, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
			}
		}
	}

	void SetTable(const Entry* entries, size_t count)
	{
		g_entries = entries;
		g_count = count;
	}

	void ApplyMenu(HMENU hMenu, unsigned resource)
	{
		size_t count = 0, next = 0;
		int index = 0;
		const Entry* entries = Find('m', resource, count);
		if (entries && hMenu && strcmp(Loc::CurrentLanguage(), "en-US") != 0) WalkMenu(hMenu, entries, count, index, next);
	}

	void ApplyDialog(HWND hDlg, unsigned resource)
	{
		size_t count = 0;
		const Entry* entries = Find('d', resource, count);
		if (!entries) return;
		std::vector<HWND> controls;
		for (HWND h = ::GetWindow(hDlg, GW_CHILD); h; h = ::GetWindow(h, GW_HWNDNEXT)) controls.push_back(h);
		::SetPropW(hDlg, PROP_TEMPLATE, reinterpret_cast<HANDLE>(static_cast<ULONG_PTR>(resource)));
		bool changed = false;
		for (size_t i = 0; i < count; ++i)
		{
			const Entry& e = entries[i];
			const HWND h = e.index < 0 ? hDlg : e.index < static_cast<int>(controls.size()) ? controls[e.index] : nullptr;
			if (!h) continue;
			// the order of the controls can change later (tabs, ActiveX): the entry of each control is remembered
			if (e.index >= 0) ::SetPropW(h, PROP_TEMPLATE, reinterpret_cast<HANDLE>(static_cast<ULONG_PTR>(e.index + 1)));
			const wchar_t* shown = Loc::T(e.key, e.english);
			if (shown == e.english || TextOf(h) != e.english) continue;
			::SetWindowTextW(h, shown);
			changed = true;
		}
		if (changed) FitWidth(hDlg);
		WrapLabels(hDlg);
	}

	bool Reapply(HWND hDlg, const char* oldLanguage)
	{
		const unsigned resource = static_cast<unsigned>(reinterpret_cast<ULONG_PTR>(::GetPropW(hDlg, PROP_TEMPLATE)));
		size_t count = 0;
		const Entry* entries = resource && IsClass(hDlg, L"#32770") ? Find('d', resource, count) : nullptr;
		if (!entries) return false;
		for (size_t i = 0; i < count; ++i)
		{
			const Entry& e = entries[i];
			HWND h = e.index < 0 ? hDlg : nullptr;
			for (HWND c = ::GetWindow(hDlg, GW_CHILD); c && !h; c = ::GetWindow(c, GW_HWNDNEXT))
				if (static_cast<int>(reinterpret_cast<ULONG_PTR>(::GetPropW(c, PROP_TEMPLATE))) == e.index + 1) h = c;
			if (!h) continue;
			// a text that the dialog changed itself is not touched
			const wchar_t* old = strcmp(oldLanguage, "en-US") == 0 ? e.english : Loc::Lookup(oldLanguage, e.key);
			const wchar_t* shown = Loc::T(e.key, e.english);
			if (TextOf(h) == (old ? old : e.english)) ::SetWindowTextW(h, shown);
		}
		GrowLabels(hDlg);
		return true;
	}

	UINT WrapFlag(const wchar_t* text)
	{
		for (; text && *text; ++text)
			if ((*text >= 0x2E80 && *text < 0xA000) || (*text >= 0xF900 && *text < 0xFB00) || (*text >= 0xFF00 && *text < 0xFFF0)) return 0;
		return DT_NOFULLWIDTHCHARBREAK;
	}

	const wchar_t* String(unsigned id)
	{
		size_t count = 0;
		const Entry* e = Find('s', id, count);
		return e ? Loc::T(e->key, e->english) : nullptr;
	}
}
