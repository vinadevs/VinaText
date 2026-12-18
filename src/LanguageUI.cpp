/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "Resource.h"
#include "LanguageUI.h"
#include "ResourceText.h"
#include "AppSettings.h"
#include "PathUtil.h"
#include "Log.h"
#include <unordered_map>

namespace LanguageUI
{
	namespace
	{
		const ResourceText::Entry g_resources[] =
		{
#include "ResourceStrings.inc"
		};

		std::unordered_map<std::wstring, const wchar_t*> g_changes; // while the windows are told

		bool IsClass(LPCTSTR cls, LPCTSTR name) { return _tcsicmp(cls, name) == 0; }

		void RetextWindow(HWND h)
		{
			CString s;
			const int n = ::GetWindowTextLength(h);
			if (n <= 0 || n > 2000) return;
			::GetWindowText(h, s.GetBuffer(n + 1), n + 1);
			s.ReleaseBuffer();
			const wchar_t* text = Translated(static_cast<const wchar_t*>(s));
			if (text != static_cast<LPCTSTR>(s)) ::SetWindowText(h, text);
		}

		void RetextHeader(HWND h)
		{
			for (int i = 0, n = Header_GetItemCount(h); i < n; ++i)
			{
				TCHAR text[300] = {};
				HDITEM item = { HDI_TEXT };
				item.pszText = text;
				item.cchTextMax = _countof(text);
				if (!Header_GetItem(h, i, &item)) continue;
				const wchar_t* shown = Translated(static_cast<const wchar_t*>(text));
				if (shown == text) continue;
				item.pszText = const_cast<LPTSTR>(shown);
				Header_SetItem(h, i, &item);
			}
		}

		void RetextTabs(HWND h)
		{
			for (int i = 0, n = TabCtrl_GetItemCount(h); i < n; ++i)
			{
				TCHAR text[300] = {};
				TCITEM item = { TCIF_TEXT };
				item.pszText = text;
				item.cchTextMax = _countof(text);
				if (!TabCtrl_GetItem(h, i, &item)) continue;
				const wchar_t* shown = Translated(static_cast<const wchar_t*>(text));
				if (shown == text) continue;
				item.pszText = const_cast<LPTSTR>(shown);
				TabCtrl_SetItem(h, i, &item);
			}
		}

		// the choices of a drop-down list; the selection and the item data stay
		void RetextCombo(HWND h)
		{
			if ((::GetWindowLong(h, GWL_STYLE) & 3) != CBS_DROPDOWNLIST) return;
			const int selected = ComboBox_GetCurSel(h), count = ComboBox_GetCount(h);
			if (count <= 0 || count > 200 || (::GetWindowLong(h, GWL_STYLE) & CBS_SORT)) return;
			for (int i = 0; i < count; ++i)
			{
				const int n = ComboBox_GetLBTextLen(h, i);
				if (n <= 0 || n > 500) continue;
				CString s;
				ComboBox_GetLBText(h, i, s.GetBuffer(n + 1));
				s.ReleaseBuffer();
				const wchar_t* shown = Translated(static_cast<const wchar_t*>(s));
				if (shown == static_cast<LPCTSTR>(s)) continue;
				const LRESULT data = ComboBox_GetItemData(h, i);
				ComboBox_DeleteString(h, i);
				ComboBox_InsertString(h, i, shown);
				ComboBox_SetItemData(h, i, data);
			}
			if (ComboBox_GetCurSel(h) != selected) ComboBox_SetCurSel(h, selected);
		}

		void RetextTips(HWND h)
		{
			const int count = static_cast<int>(::SendMessage(h, TTM_GETTOOLCOUNT, 0, 0));
			for (int i = 0; i < count && i < 500; ++i)
			{
				TCHAR text[1024] = {};
				TOOLINFO tool = { sizeof(tool) };
				tool.lpszText = text;
				if (!::SendMessage(h, TTM_ENUMTOOLS, i, reinterpret_cast<LPARAM>(&tool)) || tool.lpszText == LPSTR_TEXTCALLBACK) continue;
				TCHAR full[2048] = {};
				tool.lpszText = full;
				::SendMessage(h, TTM_GETTEXT, _countof(full), reinterpret_cast<LPARAM>(&tool));
				const wchar_t* shown = Translated(static_cast<const wchar_t*>(full));
				if (shown == full) continue;
				tool.lpszText = const_cast<LPTSTR>(shown);
				::SendMessage(h, TTM_UPDATETIPTEXT, 0, reinterpret_cast<LPARAM>(&tool));
			}
		}

		void RetextHint(HWND h)
		{
			TCHAR text[500] = {};
			if (!::SendMessage(h, EM_GETCUEBANNER, reinterpret_cast<WPARAM>(text), _countof(text)) || !*text) return;
			const wchar_t* shown = Translated(static_cast<const wchar_t*>(text));
			if (shown != text) ::SendMessage(h, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(shown));
		}

		void Collect(HWND h, std::vector<HWND>& windows)
		{
			for (HWND c = ::GetWindow(h, GW_CHILD); c; c = ::GetWindow(c, GW_HWNDNEXT)) Collect(c, windows);
			windows.push_back(h);
		}

		void Broadcast(const std::string& oldLanguage)
		{
			std::vector<HWND> windows;
			::EnumThreadWindows(::GetCurrentThreadId(), [](HWND h, LPARAM l) -> BOOL { Collect(h, *reinterpret_cast<std::vector<HWND>*>(l)); return TRUE; }, reinterpret_cast<LPARAM>(&windows));
			const HWND hMain = AfxGetMainWnd() ? AfxGetMainWnd()->GetSafeHwnd() : nullptr;
			for (const HWND h : windows)
			{
				if (!::IsWindow(h)) continue;
				TCHAR cls[64] = {};
				::GetClassName(h, cls, _countof(cls));
				// an edit box, an editor or a list has the user's text: never touched
				if (IsClass(cls, _T("#32770"))) { if (!ResourceText::Reapply(h, oldLanguage.c_str())) RetextWindow(h); }
				else if (IsClass(cls, WC_STATIC) || IsClass(cls, WC_BUTTON)) RetextWindow(h);
				else if (IsClass(cls, WC_HEADER)) RetextHeader(h);
				else if (IsClass(cls, WC_TABCONTROL)) RetextTabs(h);
				else if (IsClass(cls, TOOLTIPS_CLASS)) RetextTips(h);
				else if (IsClass(cls, WC_EDIT)) RetextHint(h);
				else if (IsClass(cls, WC_COMBOBOX)) RetextCombo(h);
				else if (_tcsnicmp(cls, _T("Afx:"), 4) == 0 && !(::GetWindowLong(h, GWL_STYLE) & WS_CAPTION)) RetextWindow(h); // the names of the parts of a viewer, for screen readers
				if (h != hMain) ::SendMessage(h, ChangedMessage(), 0, 0);
			}
			if (hMain) ::SendMessage(hMain, ChangedMessage(), 0, 0); // last: menus, panes, the layout
			for (const HWND h : windows)
				if (::IsWindow(h) && !::GetParent(h) && ::IsWindowVisible(h)) ::RedrawWindow(h, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
		}

		std::string SettingTag() { return std::string(CT2A(AppSettingMgr.m_strApplicationLanguage)); }
	}

	UINT ChangedMessage()
	{
		static const UINT msg = ::RegisterWindowMessage(_T("VinaText.LanguageChanged"));
		return msg;
	}

	const UINT WM_CHANGED = ChangedMessage();

	void Start()
	{
		ResourceText::SetTable(g_resources, _countof(g_resources));
		Loc::SetFolder(std::wstring(static_cast<LPCTSTR>(PathUtils::GetVinaTextPackagePath())) + L"localization");
		Loc::SetReporter([](const std::wstring& message) { Log::Write(Log::Level::Debug, Log::Component::Diagnostics, message); });
		std::wstring problem;
		if (!Loc::SetLanguage(SettingTag(), &problem))
			Log::Writef(Log::Level::Warning, Log::Component::Settings, _T("The language \"%s\" cannot be used, VinaText starts in English: %s"), AppSettingMgr.m_strApplicationLanguage.GetString(), problem.c_str());
	}

	bool Apply(CString* pProblem)
	{
		const std::string old = Loc::CurrentLanguage(), tag = SettingTag();
		std::wstring problem;
		const bool ok = Loc::SetLanguage(tag, &problem);
		if (pProblem) *pProblem = problem.c_str();
		if (old == Loc::CurrentLanguage()) return ok;
		const ULONGLONG start = ::GetTickCount64();
		g_changes = Loc::Changes(old);
		Broadcast(old);
		g_changes.clear();
		Log::Writef(Log::Level::Info, Log::Component::Settings, _T("The application language is now %S (%llu ms)."), Loc::CurrentLanguage(), ::GetTickCount64() - start);
		return ok;
	}

	BOOL LoadMenu(CMenu& menu, UINT id)
	{
		if (!menu.LoadMenu(id)) return FALSE;
		ResourceText::ApplyMenu(menu.GetSafeHmenu(), id);
		return TRUE;
	}

	const wchar_t* Translated(const wchar_t* text)
	{
		if (!text || !*text || g_changes.empty()) return text;
		const auto it = g_changes.find(text);
		return it == g_changes.end() ? text : it->second;
	}

	int ButtonWidth(CWnd& control)
	{
		TCHAR cls[32] = {};
		::GetClassName(control.GetSafeHwnd(), cls, _countof(cls));
		const bool bButton = _tcsicmp(cls, _T("Button")) == 0;
		if (!bButton && _tcsicmp(cls, _T("Static")) != 0) return 0;
		CString s;
		control.GetWindowText(s);
		if (s.IsEmpty()) return 0;
		CClientDC dc(&control);
		CFont* pFont = control.GetFont();
		CFont* pOld = pFont ? dc.SelectObject(pFont) : nullptr;
		CRect rc(0, 0, 0, 0);
		dc.DrawText(s, rc, DT_CALCRECT | DT_SINGLELINE | (bButton ? 0 : DT_NOPREFIX));
		const int unit = dc.GetTextExtent(_T("0")).cx;
		if (pOld) dc.SelectObject(pOld);
		const UINT type = control.GetStyle() & BS_TYPEMASK;
		const bool bPush = type == BS_PUSHBUTTON || type == BS_DEFPUSHBUTTON || type == BS_OWNERDRAW;
		return rc.Width() + (!bButton ? unit / 2 : bPush ? unit * 5 / 2 : unit * 4);
	}
}
