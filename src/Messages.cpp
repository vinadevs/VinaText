/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "ResourceText.h"
#include "Messages.h"
#include "Log.h"
#include "AppSettings.h"
#include "PathUtil.h"
#include "IconManager.h"
#include "VirtualFile.h"
#include <unordered_map>
#include <set>

#pragma comment(lib, "comctl32.lib")

namespace Msg
{
	namespace
	{
		struct Def
		{
			const char* id;
			Severity severity;
			Presentation presentation;
			const wchar_t* buttons;       // "IDYES=Save|IDNO=Don't Save|IDCANCEL=Cancel" (empty: OK)
			const wchar_t* defaultButton; // "IDYES"
			const wchar_t* title;
			const wchar_t* instruction;
			const wchar_t* description;
			const wchar_t* params;
		};

#define PARAMS(...) L"" #__VA_ARGS__
#define MSG_DEF(id, severity, presentation, buttons, defaultButton, title, instruction, description, params) \
		{ id, Severity::severity, Presentation::presentation, buttons, defaultButton, title, instruction, description, params },
		const Def g_defs[] =
		{
#include "MessageCatalog.inc"
		};
#undef MSG_DEF
#undef PARAMS

		const Def* Find(const char* id)
		{
			static std::unordered_map<std::string, const Def*> map;
			if (map.empty()) for (const Def& d : g_defs) map[d.id] = &d;
			auto it = map.find(id);
			return it == map.end() ? nullptr : it->second;
		}

		const Def& Lookup(const char* id)
		{
			if (const Def* d = Find(id)) return *d;
			// an identifier missing from the catalog is a programming error: shown as a generic message, logged
			ASSERT(FALSE);
			static Def unknown = { "Application.UnknownMessage", Severity::Information, Presentation::Dialog, L"", L"", L"VinaText", L"{id}", L"", L"" };
			Log::Write(Log::Level::Error, Log::Component::Diagnostics, std::wstring(L"Message identifier not in the catalog: ") + CA2W(id).m_psz);
			return unknown;
		}

		// the texts of a message in the current language: tools/localization reads the keys from MessageCatalog.inc.
		// A translation that lost a parameter is not used.
		CString Localize(const std::string& key, const wchar_t* s)
		{
			if (!s || !*s) return CString();
			const wchar_t* text = Loc::T(key.c_str(), s);
			return text == s || Loc::Placeholders(text) == Loc::Placeholders(s) ? text : s;
		}
		CString TitleOf(const Def& d) { return d.title && *d.title ? Localize("message.title." + Loc::Slug(d.title), d.title) : CString(); }
		CString InstructionOf(const Def& d) { return Localize(std::string("message.") + d.id + ".instruction", d.instruction); }
		CString DescriptionOf(const Def& d) { return Localize(std::string("message.") + d.id + ".description", d.description); }

		CString Sanitize(const CString& v)
		{
			// parameter values come from files and the system: control characters (except line breaks) removed
			CString out;
			for (int i = 0; i < v.GetLength(); ++i)
			{
				const wchar_t c = v[i];
				if (c == L'\n' || c == L'\t' || c >= 0x20) out += c;
			}
			return out;
		}

		// "{name}" and "{count|singular|plural}"
		CString Format(const CString& text, Args args, const char* id)
		{
			CString out;
			int i = 0;
			while (i < text.GetLength())
			{
				const int open = text.Find(L'{', i);
				if (open < 0) { out += text.Mid(i); break; }
				const int close = text.Find(L'}', open);
				if (close < 0) { out += text.Mid(i); break; }
				out += text.Mid(i, open - i);
				const CString token = text.Mid(open + 1, close - open - 1);
				const int bar = token.Find(L'|');
				const CString name = bar >= 0 ? token.Left(bar) : token;
				const Arg* arg = nullptr;
				for (const Arg& a : args) if (name == a.name) { arg = &a; break; }
				if (!arg)
				{
					ASSERT(FALSE);   // a parameter of the text was not given
					Log::Write(Log::Level::Warning, Log::Component::Diagnostics, std::wstring(L"Message ") + CA2W(id).m_psz + L": parameter {" + static_cast<LPCWSTR>(name) + L"} missing.");
					out += L"{" + token + L"}";
				}
				else if (bar >= 0)
				{
					// as many forms as the grammar of the language needs (Loc::PluralIndex)
					std::vector<CString> forms;
					CString rest = token.Mid(bar + 1);
					for (int at; (at = rest.Find(L'|')) >= 0; rest = rest.Mid(at + 1)) forms.push_back(rest.Left(at));
					forms.push_back(rest);
					const size_t form = Loc::PluralIndex(Loc::CurrentLanguage(), arg->hasNumber ? arg->number : _wtoi64(arg->value));
					out += forms[(std::min)(form, forms.size() - 1)];
				}
				else if (VirtualFile::Is(arg->value)) out += Sanitize(CString(VirtualFile::DisplayPath(arg->value).c_str()));   // "D:\\a.zip!/src/main.cpp"
				else out += Sanitize(arg->value);
				i = close + 1;
			}
			return out;
		}

		Log::Level LevelOf(Severity s)
		{
			switch (s)
			{
			case Severity::Warning: return Log::Level::Warning;
			case Severity::Error: return Log::Level::Error;
			case Severity::Critical: return Log::Level::Critical;
			default: return Log::Level::Info;
			}
		}

		const wchar_t* ComponentOf(const char* id)
		{
			static const struct { const char* prefix; const wchar_t* component; } map[] =
			{
				{ "File.", Log::Component::FileIO }, { "Editor.", Log::Component::Editor }, { "Encoding.", Log::Component::Encoding },
				{ "Search.", Log::Component::Search }, { "Replace.", Log::Component::Search }, { "Explorer.", Log::Component::Explorer },
				{ "Path.", Log::Component::Explorer }, { "Image.", Log::Component::Image }, { "Pdf.", Log::Component::Pdf }, { "Markdown.", Log::Component::Markdown }, { "Office.", Log::Component::Office }, { "Archive.", Log::Component::Archive }, { "Prompt.", Log::Component::Prompt },
				{ "Media.", Log::Component::Media }, { "Settings.", Log::Component::Settings }, { "Bookmark.", Log::Component::Bookmarks },
				{ "Syntax.", Log::Component::Syntax }, { "Security.", Log::Component::Security }, { "Tools.", Log::Component::Tools },
				{ "Extension.", Log::Component::Extensions }, { "Output.", Log::Component::Diagnostics }, { "Workspace.", Log::Component::Workspace },
				{ "Backup.", Log::Component::Backup }, { "Clipboard.", Log::Component::Editor }, { "Update.", Log::Component::Updates },
			};
			for (const auto& m : map) if (strncmp(id, m.prefix, strlen(m.prefix)) == 0) return m.component;
			return Log::Component::Application;
		}

		struct ButtonSpec { int id; CString label; };
		int ButtonId(const CString& name)
		{
			static const struct { const wchar_t* n; int id; } ids[] = { { L"IDOK", IDOK }, { L"IDCANCEL", IDCANCEL }, { L"IDABORT", IDABORT }, { L"IDRETRY", IDRETRY },
				{ L"IDIGNORE", IDIGNORE }, { L"IDYES", IDYES }, { L"IDNO", IDNO }, { L"IDCLOSE", IDCLOSE }, { L"IDCONTINUE", IDCONTINUE } };
			for (const auto& x : ids) if (name == x.n) return x.id;
			return IDOK;
		}

		std::vector<ButtonSpec> ParseButtons(const wchar_t* spec)
		{
			std::vector<ButtonSpec> buttons;
			CString s(spec ? spec : L"");
			if (s.IsEmpty()) s = L"IDOK=OK";
			int pos = 0;
			CString item = s.Tokenize(L"|", pos);
			while (!item.IsEmpty())
			{
				const int eq = item.Find(L'=');
				const CString label = eq >= 0 ? item.Mid(eq + 1) : CString(L"OK");
				buttons.push_back({ ButtonId(eq >= 0 ? item.Left(eq) : item), Localize("message.button." + Loc::Slug(label), label) });
				item = s.Tokenize(L"|", pos);
			}
			return buttons;
		}

		CString DetailsText(const char* id, const Details& d)
		{
			CString s;
			s = Loc::F("notification.message", L"Message: {1}", static_cast<LPCWSTR>(CString(id)));
			if (!d.text.IsEmpty()) s += L"\n" + d.text;
			if (d.win32) { CString e; e = Loc::F("notification.error", L"\nError {1}: {2}", d.win32, static_cast<LPCWSTR>(SystemErrorText(d.win32))); s += e; }
			if (d.hr != S_OK) { CString e; e.Format(L"\nHRESULT 0x%08X: %s", static_cast<unsigned>(d.hr), static_cast<LPCWSTR>(HResultText(d.hr))); s += e; }
			FILETIME now;
			::GetSystemTimeAsFileTime(&now);
			s += Loc::F("notification.time", L"\nTime: {1}", CString(Log::FormatLocalTime(now, true).c_str()));
			return s;
		}

		void LogMessage(const Def& def, const char* id, const CString& instruction, const CString& description, const Details& d)
		{
			CString text = instruction;
			if (!description.IsEmpty()) text += L" " + description;
			if (!d.text.IsEmpty()) text += L"\n" + d.text;
			// the names of what is in an archive are private to it: the log only says which message was shown
			if (strncmp(id, "Archive.", 8) == 0) text = Loc::T("notification.a_message_about_an_archive_was_shown", L"A message about an archive was shown.");
			if (strncmp(id, "Prompt.", 7) == 0) text = Loc::T("notification.a_message_about_a_prompt_was_shown", L"A message about a prompt was shown.");   // so is what somebody writes in a prompt
			long long code = d.win32 ? static_cast<long long>(d.win32) : (d.hr != S_OK ? static_cast<long long>(static_cast<unsigned>(d.hr)) : 0);
			if (d.win32) text += L"\n" + SystemErrorText(d.win32);
			Log::Write(LevelOf(def.severity), ComponentOf(id), static_cast<LPCWSTR>(text), CA2W(id).m_psz, code);
		}

		bool OnUiThread()
		{
			CWinApp* app = AfxGetApp();
			return app && ::GetCurrentThreadId() == app->m_nThreadID;
		}

		bool CopyToClipboard(HWND owner, const CString& text)
		{
			const size_t bytes = (text.GetLength() + 1) * sizeof(wchar_t);
			HGLOBAL h = ::GlobalAlloc(GMEM_MOVEABLE, bytes);
			if (!h) return false;
			memcpy(::GlobalLock(h), static_cast<LPCWSTR>(text), bytes);
			::GlobalUnlock(h);
			if (!::OpenClipboard(owner)) { ::GlobalFree(h); return false; }
			::EmptyClipboard();
			if (!::SetClipboardData(CF_UNICODETEXT, h)) ::GlobalFree(h);
			::CloseClipboard();
			return true;
		}

		constexpr int ID_COPY_DETAILS = 0x7F01;
		struct DialogContext { CString copyText; };

		HRESULT CALLBACK TaskDialogCallback(HWND hwnd, UINT msg, WPARAM wParam, LPARAM, LONG_PTR ref)
		{
			DialogContext* ctx = reinterpret_cast<DialogContext*>(ref);
			if (msg == TDN_BUTTON_CLICKED && static_cast<int>(wParam) == ID_COPY_DETAILS)
			{
				// copies and keeps the dialog open
				CopyToClipboard(hwnd, ctx->copyText);
				return S_FALSE;
			}
			if (msg == TDN_HYPERLINK_CLICKED) return S_OK;
			return S_OK;
		}

		HWND OwnerWindow()
		{
			HWND active = ::GetActiveWindow();
			if (active && ::IsWindowVisible(active) && ::IsWindowEnabled(active)) return active;
			CWnd* main = AfxGetMainWnd();
			HWND h = main ? main->GetSafeHwnd() : nullptr;
			if (h && ::IsWindowVisible(h))
			{
				HWND popup = ::GetLastActivePopup(h);
				return (popup && ::IsWindowEnabled(popup)) ? popup : h;
			}
			return nullptr;
		}

		std::set<std::string> g_open;   // messages on screen (the same message is not stacked)
		bool g_shutdown = false;

		int ShowDialog(const Def& def, const char* id, const CString& title, const CString& instruction, const CString& description, const Details& details)
		{
			LogMessage(def, id, instruction, description, details);
			std::vector<ButtonSpec> buttons = ParseButtons(def.buttons);
			int defaultId = buttons.front().id;
			if (def.defaultButton && *def.defaultButton) defaultId = ButtonId(def.defaultButton);
			bool hasCancel = false, hasNo = false;
			for (const auto& b : buttons) { hasCancel |= b.id == IDCANCEL; hasNo |= b.id == IDNO; }
			// Escape / close: Cancel when the dialog has one, otherwise the safe answer (No), otherwise OK
			const int escapeResult = hasCancel ? IDCANCEL : (hasNo ? IDNO : buttons.front().id);
			if (!OnUiThread())
			{
				ASSERT(FALSE);   // dialogs are shown by the UI thread only: the message is logged instead
				return escapeResult;
			}
			if (g_open.count(id)) return escapeResult;   // already on screen (re-entrant call)
			std::vector<TASKDIALOG_BUTTON> tdButtons;
			for (const auto& b : buttons) tdButtons.push_back({ b.id, b.label });
			const bool bDetails = !details.IsEmpty() || def.severity == Severity::Error || def.severity == Severity::Critical;
			const CString copyLabel = Loc::T("notification.copy_details", L"Copy Details");
			if (bDetails) tdButtons.insert(tdButtons.begin(), TASKDIALOG_BUTTON{ ID_COPY_DETAILS, copyLabel });
			DialogContext ctx;
			const CString detailsText = bDetails ? DetailsText(id, details) : CString();
			ctx.copyText = title + L"\r\n\r\n" + instruction + (description.IsEmpty() ? CString() : L"\r\n\r\n" + description) + (detailsText.IsEmpty() ? CString() : L"\r\n\r\n" + detailsText);
			ctx.copyText.Replace(L"\n", L"\r\n");
			ctx.copyText.Replace(L"\r\r\n", L"\r\n");
			TASKDIALOGCONFIG cfg = { sizeof(cfg) };
			cfg.hwndParent = OwnerWindow();
			cfg.hInstance = AfxGetResourceHandle();
			cfg.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW | TDF_SIZE_TO_CONTENT;
			cfg.pszWindowTitle = title;
			cfg.pszMainInstruction = instruction;
			cfg.pszContent = description.IsEmpty() ? nullptr : static_cast<LPCWSTR>(description);
			cfg.pButtons = tdButtons.data();
			cfg.cButtons = static_cast<UINT>(tdButtons.size());
			cfg.nDefaultButton = defaultId;
			const CString showDetails = Loc::T("notification.show_technical_details", L"Show technical details"), hideDetails = Loc::T("notification.hide_technical_details", L"Hide technical details");
			if (bDetails)
			{
				cfg.pszExpandedInformation = detailsText;
				cfg.pszExpandedControlText = hideDetails;
				cfg.pszCollapsedControlText = showDetails;
			}
			switch (def.severity)
			{
			case Severity::Warning: cfg.pszMainIcon = TD_WARNING_ICON; break;
			case Severity::Error: case Severity::Critical: cfg.pszMainIcon = TD_ERROR_ICON; break;
			case Severity::Question:
				cfg.dwFlags |= TDF_USE_HICON_MAIN;
				cfg.hMainIcon = ::LoadIcon(nullptr, IDI_QUESTION);
				break;
			default: cfg.pszMainIcon = TD_INFORMATION_ICON; break;
			}
			cfg.pfCallback = TaskDialogCallback;
			cfg.lpCallbackData = reinterpret_cast<LONG_PTR>(&ctx);
			int result = 0;
			g_open.insert(id);
			const HRESULT hr = ::TaskDialogIndirect(&cfg, &result, nullptr, nullptr);
			g_open.erase(id);
			if (FAILED(hr))
			{
				// comctl32 v6 missing: plain message box (the same answers)
				UINT type = MB_OK;
				if (hasCancel && hasNo) type = MB_YESNOCANCEL; else if (hasNo) type = MB_YESNO; else if (hasCancel) type = MB_OKCANCEL;
				type |= def.severity == Severity::Error || def.severity == Severity::Critical ? MB_ICONERROR : (def.severity == Severity::Warning ? MB_ICONWARNING : (def.severity == Severity::Question ? MB_ICONQUESTION : MB_ICONINFORMATION));
				result = ::MessageBoxW(cfg.hwndParent, instruction + (description.IsEmpty() ? CString() : L"\n\n" + description), title, type);
			}
			if (result == IDCANCEL && !hasCancel) result = escapeResult;
			return result;
		}

		// =============================================================================================== notifications

		constexpr UINT TIMER_DISMISS = 1;
		struct Note
		{
			Severity severity;
			CString key, title, text, actionLabel;
			std::function<void()> action;
			int count = 1;
			bool persistent = false;
		};

		class CNotificationWnd : public CWnd
		{
		public:
			Note m_note;
			CRect m_rcClose, m_rcAction;
			bool m_bHover = false;
			int m_nHot = 0;   // 1 close, 2 action
			static CString ClassName()
			{
				static CString name;
				if (name.IsEmpty()) name = AfxRegisterWndClass(CS_DROPSHADOW, ::LoadCursor(nullptr, IDC_ARROW), nullptr, nullptr);
				return name;
			}
			void Restart()
			{
				KillTimer(TIMER_DISMISS);
				if (!m_note.persistent) SetTimer(TIMER_DISMISS, static_cast<UINT>((std::max)(2, (std::min)(60, AppSettingMgr.m_nNotificationSeconds))) * 1000, nullptr);
			}
			int Measure(int width);
		protected:
			afx_msg void OnPaint();
			afx_msg BOOL OnEraseBkgnd(CDC*) { return TRUE; }
			afx_msg int OnMouseActivate(CWnd*, UINT, UINT) { return MA_NOACTIVATE; }
			afx_msg void OnTimer(UINT_PTR id);
			afx_msg void OnMouseMove(UINT, CPoint pt);
			afx_msg void OnMouseLeave();
			afx_msg void OnLButtonUp(UINT, CPoint pt);
			virtual void PostNcDestroy();
			DECLARE_MESSAGE_MAP()
		};

		BEGIN_MESSAGE_MAP(CNotificationWnd, CWnd)
			ON_WM_PAINT()
			ON_WM_ERASEBKGND()
			ON_WM_MOUSEACTIVATE()
			ON_WM_TIMER()
			ON_WM_MOUSEMOVE()
			ON_WM_MOUSELEAVE()
			ON_WM_LBUTTONUP()
		END_MESSAGE_MAP()

		std::vector<CNotificationWnd*> g_notes;
		std::vector<Note> g_queue;

		float Dpi()
		{
			HDC dc = ::GetDC(nullptr);
			const float k = ::GetDeviceCaps(dc, LOGPIXELSX) / 96.0f;
			::ReleaseDC(nullptr, dc);
			return k;
		}

		CFont& NoteFont(bool bBold)
		{
			static CFont normal, bold;
			if (!normal.GetSafeHandle())
			{
				const int h = -static_cast<int>(9 * Dpi() * 96 / 72 + 0.5f);
				normal.CreateFont(h, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
				bold.CreateFont(h, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
			}
			return bBold ? bold : normal;
		}

		bool Dark() { return !(IS_LIGHT_THEME); }

		int CNotificationWnd::Measure(int width)
		{
			const float k = Dpi();
			CClientDC dc(this);
			const int textW = width - static_cast<int>(64 * k);
			CFont* old = dc.SelectObject(&NoteFont(true));
			CRect r(0, 0, textW, 0);
			CString title = m_note.title;
			if (m_note.count > 1) title.AppendFormat(L" (%d)", m_note.count);
			dc.DrawText(title, r, DT_CALCRECT | DT_WORDBREAK | ResourceText::WrapFlag(title) | DT_NOPREFIX);
			int h = r.Height();
			if (!m_note.text.IsEmpty())
			{
				dc.SelectObject(&NoteFont(false));
				CRect t(0, 0, textW, 0);
				dc.DrawText(m_note.text, t, DT_CALCRECT | DT_WORDBREAK | ResourceText::WrapFlag(m_note.text) | DT_NOPREFIX | DT_EDITCONTROL);
				h += static_cast<int>(4 * k) + (std::min)(t.Height(), static_cast<int>(120 * k));
			}
			if (!m_note.actionLabel.IsEmpty()) h += static_cast<int>(34 * k);
			dc.SelectObject(old);
			return h + static_cast<int>(24 * k);
		}

		void CNotificationWnd::OnPaint()
		{
			CPaintDC paint(this);
			CRect rc;
			GetClientRect(&rc);
			CDC dc;
			dc.CreateCompatibleDC(&paint);
			CBitmap bmp;
			bmp.CreateCompatibleBitmap(&paint, rc.Width(), rc.Height());
			CBitmap* oldBmp = dc.SelectObject(&bmp);
			const float k = Dpi();
			const COLORREF back = Dark() ? RGB(44, 44, 46) : RGB(252, 252, 252);
			const COLORREF border = Dark() ? RGB(80, 80, 84) : RGB(208, 208, 212);
			const COLORREF text = Dark() ? RGB(240, 240, 240) : RGB(30, 30, 30);
			const COLORREF sub = Dark() ? RGB(190, 190, 190) : RGB(80, 80, 80);
			dc.FillSolidRect(&rc, back);
			dc.Draw3dRect(&rc, border, border);
			// severity: icon and a colored edge (the icon and the title say it without the color)
			COLORREF edge = RGB(0, 103, 192);
			const char* icon = "status.info";
			if (m_note.severity == Severity::Warning) { edge = RGB(196, 140, 0); icon = "status.warning"; }
			else if (m_note.severity == Severity::Error || m_note.severity == Severity::Critical) { edge = RGB(196, 43, 28); icon = "status.error"; }
			else if (m_note.severity == Severity::Success) { edge = RGB(16, 124, 16); icon = "status.success"; }
			dc.FillSolidRect(rc.left, rc.top, static_cast<int>(4 * k), rc.Height(), edge);
			const int iconPx = static_cast<int>(20 * k);
			HICON hIcon = IconMgr.GetIcon(icon, iconPx, back);
			if (hIcon) ::DrawIconEx(dc.GetSafeHdc(), static_cast<int>(16 * k), static_cast<int>(12 * k), hIcon, iconPx, iconPx, 0, nullptr, DI_NORMAL);
			dc.SetBkMode(TRANSPARENT);
			const int left = static_cast<int>(46 * k), right = rc.right - static_cast<int>(18 * k);
			CFont* oldFont = dc.SelectObject(&NoteFont(true));
			dc.SetTextColor(text);
			CString title = m_note.title;
			if (m_note.count > 1) title.AppendFormat(L" (%d)", m_note.count);
			CRect r(left, static_cast<int>(12 * k), right - static_cast<int>(10 * k), rc.bottom);
			const int th = dc.DrawText(title, r, DT_WORDBREAK | ResourceText::WrapFlag(title) | DT_NOPREFIX);
			int y = r.top + th + static_cast<int>(4 * k);
			if (!m_note.text.IsEmpty())
			{
				dc.SelectObject(&NoteFont(false));
				dc.SetTextColor(sub);
				CRect t(left, y, right, (std::min)(static_cast<int>(rc.bottom - (m_note.actionLabel.IsEmpty() ? 10 * k : 44 * k)), static_cast<int>(y + 120 * k)));
				dc.DrawText(m_note.text, t, DT_WORDBREAK | ResourceText::WrapFlag(m_note.text) | DT_NOPREFIX | DT_EDITCONTROL | DT_END_ELLIPSIS);
			}
			// close (x) and action button
			m_rcClose = CRect(rc.right - static_cast<int>(26 * k), static_cast<int>(8 * k), rc.right - static_cast<int>(8 * k), static_cast<int>(26 * k));
			if (m_nHot == 1) dc.FillSolidRect(&m_rcClose, Dark() ? RGB(70, 70, 74) : RGB(230, 230, 232));
			dc.SelectObject(&NoteFont(false));
			dc.SetTextColor(sub);
			CRect rx = m_rcClose;
			dc.DrawText(L"\x2715", rx, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
			m_rcAction.SetRectEmpty();
			if (!m_note.actionLabel.IsEmpty())
			{
				CSize sz = dc.GetTextExtent(m_note.actionLabel);
				m_rcAction = CRect(left, rc.bottom - static_cast<int>(38 * k), left + sz.cx + static_cast<int>(24 * k), rc.bottom - static_cast<int>(12 * k));
				dc.FillSolidRect(&m_rcAction, m_nHot == 2 ? RGB(0, 90, 170) : RGB(0, 103, 192));
				dc.SetTextColor(RGB(255, 255, 255));
				CRect ra = m_rcAction;
				dc.DrawText(m_note.actionLabel, ra, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
			}
			dc.SelectObject(oldFont);
			paint.BitBlt(0, 0, rc.Width(), rc.Height(), &dc, 0, 0, SRCCOPY);
			dc.SelectObject(oldBmp);
		}

		void Layout();
		void Pump();

		void CNotificationWnd::OnTimer(UINT_PTR id)
		{
			if (id == TIMER_DISMISS)
			{
				if (m_bHover) return;   // not dismissed while the mouse is over it
				KillTimer(TIMER_DISMISS);
				DestroyWindow();
				return;
			}
			CWnd::OnTimer(id);
		}

		void CNotificationWnd::OnMouseMove(UINT f, CPoint pt)
		{
			if (!m_bHover)
			{
				m_bHover = true;
				TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, m_hWnd, 0 };
				::TrackMouseEvent(&tme);
			}
			const int hot = m_rcClose.PtInRect(pt) ? 1 : (m_rcAction.PtInRect(pt) ? 2 : 0);
			if (hot != m_nHot) { m_nHot = hot; Invalidate(FALSE); }
			CWnd::OnMouseMove(f, pt);
		}

		void CNotificationWnd::OnMouseLeave()
		{
			m_bHover = false;
			m_nHot = 0;
			Invalidate(FALSE);
			Restart();
		}

		void CNotificationWnd::OnLButtonUp(UINT f, CPoint pt)
		{
			if (m_rcClose.PtInRect(pt)) { DestroyWindow(); return; }
			if (m_rcAction.PtInRect(pt))
			{
				std::function<void()> action = m_note.action;
				DestroyWindow();
				if (action) action();
				return;
			}
			CWnd::OnLButtonUp(f, pt);
		}

		void CNotificationWnd::PostNcDestroy()
		{
			g_notes.erase(std::remove(g_notes.begin(), g_notes.end(), this), g_notes.end());
			delete this;
			if (!g_shutdown) { Pump(); Layout(); }
		}

		void Layout()
		{
			CWnd* main = AfxGetMainWnd();
			if (!main || !main->GetSafeHwnd()) return;
			const bool bVisible = main->IsWindowVisible() && !main->IsIconic();
			// bottom-right corner of the main window's client area, above the status bar
			CRect rc;
			main->GetClientRect(&rc);
			main->ClientToScreen(&rc);
			const float k = Dpi();
			const int width = static_cast<int>(360 * k), margin = static_cast<int>(16 * k), gap = static_cast<int>(8 * k);
			int bottom = rc.bottom - static_cast<int>(36 * k);
			for (CNotificationWnd* w : g_notes)
			{
				const int h = w->Measure(width);
				const int top = bottom - h;
				w->SetWindowPos(&CWnd::wndTop, rc.right - width - margin, top, width, h, SWP_NOACTIVATE | (bVisible ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
				w->Invalidate(FALSE);
				bottom = top - gap;
			}
		}

		void Pump()
		{
			const int maxVisible = (std::max)(1, (std::min)(10, AppSettingMgr.m_nNotificationMax));
			CWnd* main = AfxGetMainWnd();
			while (!g_queue.empty() && static_cast<int>(g_notes.size()) < maxVisible && main && main->GetSafeHwnd())
			{
				CNotificationWnd* w = new CNotificationWnd();
				w->m_note = g_queue.front();
				g_queue.erase(g_queue.begin());
				if (!w->CreateEx(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, CNotificationWnd::ClassName(), w->m_note.text.IsEmpty() ? w->m_note.title : w->m_note.title + L": " + w->m_note.text, WS_POPUP, CRect(0, 0, 10, 10), main, 0))
				{
					delete w;
					continue;
				}
				g_notes.insert(g_notes.begin(), w);
				w->Restart();
			}
		}

		void PostNote(Note note)
		{
			if (g_shutdown || !OnUiThread()) return;
			// the same notification again: counted on the visible one
			if (AppSettingMgr.m_bNotificationGroup)
			{
				for (CNotificationWnd* w : g_notes)
				{
					if (w->m_note.key == note.key) { ++w->m_note.count; w->Restart(); Layout(); return; }
				}
				for (Note& q : g_queue) if (q.key == note.key) { ++q.count; return; }
			}
			if (g_queue.size() > 50) g_queue.erase(g_queue.begin());   // flood: the oldest waiting notifications go
			g_queue.push_back(std::move(note));
			Pump();
			Layout();
		}
	}

	// ====================================================================================================== API

	bool Exists(const char* id) { return Find(id) != nullptr; }

	CString Title(const char* id, Args args) { const Def& d = Lookup(id); return Format(TitleOf(d), args, id); }
	CString Instruction(const char* id, Args args) { const Def& d = Lookup(id); return Format(InstructionOf(d), args, id); }
	CString Description(const char* id, Args args) { const Def& d = Lookup(id); return Format(DescriptionOf(d), args, id); }

	CString SystemErrorText(DWORD error)
	{
		wchar_t* buffer = nullptr;
		const DWORD n = ::FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, error, 0, reinterpret_cast<LPWSTR>(&buffer), 0, nullptr);
		CString s = n && buffer ? CString(buffer) : CString();
		if (buffer) ::LocalFree(buffer);
		s.TrimRight(L"\r\n ");
		if (s.IsEmpty()) s = Loc::F("notification.unknown_error", L"Unknown error {1}.", error);
		return s;
	}

	CString HResultText(HRESULT hr)
	{
		return SystemErrorText(static_cast<DWORD>(hr));
	}

	int Show(const char* id, Args args, const Details& details)
	{
		const Def& def = Lookup(id);
		const CString title = Format(TitleOf(def), args, id);
		const CString instruction = Format(InstructionOf(def), args, id);
		const CString description = Format(DescriptionOf(def), args, id);
		switch (def.presentation)
		{
		case Presentation::Notification: Notify(id, args, details); return IDOK;
		case Presentation::Status: Status(id, args); return IDOK;
		case Presentation::Log: LogMessage(def, id, instruction, description, details); return IDOK;
		default: return ShowDialog(def, id, title, instruction, description, details);
		}
	}

	void Notify(const char* id, Args args, const Details& details, std::function<void()> action, const CString& actionLabel)
	{
		const Def& def = Lookup(id);
		const CString instruction = Format(InstructionOf(def), args, id);
		const CString description = Format(DescriptionOf(def), args, id);
		LogMessage(def, id, instruction, description, details);
		// the settings can turn off routine notifications (errors and warnings always show)
		if (def.severity == Severity::Information && !AppSettingMgr.m_bNotifyInformation) return;
		if (def.severity == Severity::Success && !AppSettingMgr.m_bNotifySuccess) return;
		Note n;
		n.severity = def.severity;
		n.title = instruction;
		n.text = description;
		n.key = CString(id) + L"|" + instruction + L"|" + description;
		n.action = action;
		n.actionLabel = actionLabel;
		n.persistent = action != nullptr || def.severity == Severity::Critical;   // a decision is not dismissed by a timer
		PostNote(std::move(n));
	}

	void Status(const char* id, Args args)
	{
		const Def& def = Lookup(id);
		CString text = Format(InstructionOf(def), args, id);
		const CString description = Format(DescriptionOf(def), args, id);
		Log::Write(LevelOf(def.severity), ComponentOf(id), static_cast<LPCWSTR>(description.IsEmpty() ? text : text + L" " + description), CA2W(id).m_psz);
		if (!OnUiThread()) return;
		if (CFrameWnd* frame = dynamic_cast<CFrameWnd*>(AfxGetMainWnd())) frame->SetMessageText(text);
	}

	int ShowFrameworkMessage(LPCTSTR text, UINT type, UINT idPrompt)
	{
		// the save question of MFC (CDocument::SaveModified): action buttons
		CString s(text);
		if (idPrompt == AFX_IDP_ASK_TO_SAVE)
		{
			// MFC formats "Save changes to %1?" (AFX_IDP_ASK_TO_SAVE): the document name is taken from it
			CString name = s;
			if (name.Left(16).CompareNoCase(L"Save changes to ") == 0) name = name.Mid(16);
			name.TrimRight(L"?");
			return Show("File.Save.UnsavedChanges", { { L"file", name } });
		}
		// any other framework message: the same answers with the standard look
		const char* id = "Application.FrameworkMessage";
		const UINT buttons = type & MB_TYPEMASK;
		const char* ids[] = { "Application.FrameworkMessage", "Application.FrameworkQuestion", "Application.FrameworkQuestionCancel", "Application.FrameworkRetry" };
		if (buttons == MB_YESNO) id = ids[1];
		else if (buttons == MB_YESNOCANCEL) id = ids[2];
		else if (buttons == MB_RETRYCANCEL) id = ids[3];
		else if (buttons == MB_OKCANCEL) id = "Application.FrameworkOkCancel";
		CString instruction = s, description;
		const int brk = s.Find(L"\n\n");
		if (brk > 0) { instruction = s.Left(brk); description = s.Mid(brk + 2); }
		Details d;
		if (idPrompt) d.text = Loc::F("notification.framework_prompt", L"Framework prompt {1}", idPrompt);
		const UINT icon = type & MB_ICONMASK;
		const Def& def = Lookup(id);
		Def copy = def;
		copy.severity = icon == MB_ICONERROR ? Severity::Error : (icon == MB_ICONWARNING ? Severity::Warning : (icon == MB_ICONQUESTION ? Severity::Question : copy.severity));
		return ShowDialog(copy, id, TitleOf(def), instruction, description, d);
	}

	void ApplyLogSettings(bool bStart)
	{
		Log::Config c;
		c.minLevel = AppSettingMgr.m_bLogTrace ? Log::Level::Trace : (AppSettingMgr.m_bLogDebug ? Log::Level::Debug : Log::Level::Info);
		c.historyRecords = static_cast<size_t>((std::max)(1000, (std::min)(200000, AppSettingMgr.m_nLogHistoryRecords)));
		c.fileEnabled = AppSettingMgr.m_bLogToFile != FALSE;
		c.fileMinLevel = static_cast<Log::Level>((std::max)(0, (std::min)(5, AppSettingMgr.m_nLogFileLevel)));
		if (c.fileMinLevel < c.minLevel) c.fileMinLevel = c.minLevel;
		c.directory = static_cast<LPCWSTR>(AppSettingMgr.m_strLogDirectory);
		if (c.directory.empty())
		{
			// the default: "logs" in the application data folder, so a portable copy (AppData beside VinaText.exe)
			// leaves no log on the computer; otherwise it is %APPDATA%\VinaText\logs as before
			const CString strAppData = PathUtils::GetVinaTextAppDataPath();
			if (!strAppData.IsEmpty()) c.directory = static_cast<LPCWSTR>(strAppData + _T("logs"));
		}
		c.maxFileBytes = static_cast<unsigned long long>((std::max)(1, (std::min)(200, AppSettingMgr.m_nLogFileMB))) * 1024 * 1024;
		c.maxFiles = (std::max)(1, (std::min)(50, AppSettingMgr.m_nLogFileCount));
		c.retentionDays = (std::max)(0, (std::min)(3650, AppSettingMgr.m_nLogRetentionDays));
		if (bStart) Log::Start(c); else Log::Configure(c);
	}

	void OnMainWindowChanged()
	{
		if (!g_notes.empty()) Layout();
	}

	void Shutdown()
	{
		g_shutdown = true;
		g_queue.clear();
		std::vector<CNotificationWnd*> notes = g_notes;
		for (CNotificationWnd* w : notes) if (w->GetSafeHwnd()) w->DestroyWindow();
		g_notes.clear();
	}

}
