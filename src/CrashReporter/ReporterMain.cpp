/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// VinaTextCrashReporter.exe: a small Win32 program, independent of VinaText.exe (no MFC, no VinaText framework).
//   --monitor --pid <pid> --created <FILETIME> --db <folder> [--show 0|1] [retention] [--logs <folder>]
//       started by VinaText at start-up; waits for that process to end. A normal exit ends the monitor silently; after
//       a crash it finds the Crashpad report of that process (bounded wait) and shows the crash warning.
//   --report <uuid> --db <folder>        the crash warning of one stored report
//   --manage [--choose] --db <folder>    the list of stored reports (Help > Report a Crash, Settings Center)
//   retention: --keep <reports> --days <days> --mb <megabytes>
// See doc/crash_reporting.md.

#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <windowsx.h>
#include <algorithm>
#include <ctime>
#include <memory>
#include <string>
#include <vector>

#include "../Localization.h"
#include "../ResourceText.h"
#include "../crash/CrashCore.h"
#include "../crash/CrashpadGlue.h"
#include "resource.h"
#include "ReporterTheme.h"

#pragma comment(lib, "comctl32.lib")

namespace
{
	// =================================================================================================================
	// options

	enum class Mode { None, Monitor, Report, Manage };

	struct Options
	{
		Mode mode = Mode::None;
		DWORD pid = 0;
		unsigned long long created = 0;    // FILETIME of the watched process
		HANDLE handle = nullptr;           // inherited handle to the watched process
		std::wstring db;
		std::wstring logs;
		std::wstring reportId;
		bool show = true;
		bool choose = false;
		Crash::RetentionPolicy policy;
	};

	Options g_options;
	HINSTANCE g_instance = nullptr;

	bool ParseNumber(const wchar_t* text, unsigned long long* value)
	{
		if (!text || !*text) return false;
		wchar_t* end = nullptr;
		*value = wcstoull(text, &end, 10);
		return end && *end == 0;
	}

	bool ParseOptions(Options& o)
	{
		int argc = 0;
		LPWSTR* argv = ::CommandLineToArgvW(::GetCommandLineW(), &argc);
		if (!argv) return false;
		bool ok = true;
		for (int i = 1; i < argc && ok; ++i)
		{
			const std::wstring a = argv[i];
			const wchar_t* next = i + 1 < argc ? argv[i + 1] : nullptr;
			unsigned long long n = 0;
			if (a == L"--monitor") o.mode = Mode::Monitor;
			else if (a == L"--manage") o.mode = Mode::Manage;
			else if (a == L"--choose") o.choose = true;
			else if (a == L"--report" && next) { o.mode = Mode::Report; o.reportId = next; ++i; ok = Crash::IsUuid(o.reportId); }
			else if (a == L"--pid" && ParseNumber(next, &n)) { o.pid = static_cast<DWORD>(n); ++i; }
			else if (a == L"--created" && ParseNumber(next, &n)) { o.created = n; ++i; }
			else if (a == L"--handle" && ParseNumber(next, &n)) { o.handle = reinterpret_cast<HANDLE>(static_cast<ULONG_PTR>(n)); ++i; }
			else if (a == L"--db" && next) { o.db = next; ++i; ok = Crash::IsSafeAbsolutePath(o.db); }
			else if (a == L"--logs" && next) { o.logs = next; ++i; if (!Crash::IsSafeAbsolutePath(o.logs)) o.logs.clear(); }
			else if (a == L"--show" && ParseNumber(next, &n)) { o.show = n != 0; ++i; }
			else if (a == L"--keep" && ParseNumber(next, &n)) { o.policy.maxReports = static_cast<int>((std::min)(n, 1000ull)); ++i; }
			else if (a == L"--days" && ParseNumber(next, &n)) { o.policy.maxDays = static_cast<int>((std::min)(n, 3650ull)); ++i; }
			else if (a == L"--mb" && ParseNumber(next, &n)) { o.policy.maxBytes = (std::min)(n, 100000ull) * 1024 * 1024; ++i; }
			else ok = false;   // unknown arguments are refused (the reporter does nothing it was not built for)
		}
		::LocalFree(argv);
		if (o.db.empty()) o.db = Crash::ResolveDatabaseDirectory(Crash::ModuleDirectory(), L"", nullptr);
		if (o.logs.empty())
		{
			PWSTR roaming = nullptr;
			if (SUCCEEDED(::SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &roaming)) && roaming) o.logs = std::wstring(roaming) + L"\\VinaText\\logs";
			::CoTaskMemFree(roaming);
		}
		return ok && !o.db.empty();
	}

	// =================================================================================================================
	// reports

	struct ReportEntry
	{
		CrashpadGlue::Report stored;     // empty id: no report was generated
		Crash::MinidumpInfo dump;
		Crash::Summary summary;
		DWORD exitCode = 0;              // when there is no report
	};

	ReportEntry LoadEntry(const CrashpadGlue::Report& r)
	{
		ReportEntry e;
		e.stored = r;
		e.dump = Crash::ParseMinidumpFile(r.dumpPath);
		e.summary = Crash::BuildSummary(e.dump, r.id);
		return e;
	}

	std::vector<ReportEntry> LoadAll()
	{
		std::vector<CrashpadGlue::Report> reports;
		CrashpadGlue::ListReports(g_options.db, reports);
		std::sort(reports.begin(), reports.end(), [](const CrashpadGlue::Report& a, const CrashpadGlue::Report& b) { return a.created > b.created; });
		std::vector<ReportEntry> out;
		for (const auto& r : reports) out.push_back(LoadEntry(r));
		return out;
	}

	bool FindReport(const std::wstring& id, ReportEntry& out)
	{
		std::vector<CrashpadGlue::Report> reports;
		CrashpadGlue::ListReports(g_options.db, reports);
		for (const auto& r : reports)
			if (_wcsicmp(r.id.c_str(), id.c_str()) == 0) { out = LoadEntry(r); return true; }
		return false;
	}

	void SetReview(const std::wstring& id, Crash::Review state)
	{
		if (id.empty()) return;
		Crash::ReviewStore store(g_options.db);
		store.Load();
		if (store.Set(id, state)) store.Save();
	}

	const wchar_t* ReviewText(Crash::Review r)
	{
		switch (r)
		{
		case Crash::Review::Reviewed: return Loc::T("crash.review_reviewed", L"Reviewed");
		case Crash::Review::PageOpened: return Loc::T("crash.review_page_opened", L"Reporting page opened");
		case Crash::Review::MarkedReported: return Loc::T("crash.review_marked_as_reported", L"Marked as reported");
		default: return Loc::T("crash.review_not_reviewed", L"Not reviewed");
		}
	}

	Crash::Review GetReview(const std::wstring& id)
	{
		Crash::ReviewStore store(g_options.db);
		store.Load();
		return store.Get(id);
	}

	int ApplyRetention(const std::vector<std::wstring>& protectedIds)
	{
		std::vector<CrashpadGlue::Report> reports;
		if (!CrashpadGlue::ListReports(g_options.db, reports)) return 0;
		std::vector<Crash::StoredReport> stored;
		for (const auto& r : reports) stored.push_back({ r.id, r.created, r.bytes });
		const auto doomed = Crash::SelectForDeletion(stored, static_cast<int64_t>(time(nullptr)), g_options.policy, protectedIds);
		int deleted = 0;
		for (const auto& id : doomed) if (CrashpadGlue::DeleteReport(g_options.db, id)) ++deleted;
		CrashpadGlue::ListReports(g_options.db, reports);
		std::vector<std::wstring> existing;
		for (const auto& r : reports) existing.push_back(r.id);
		Crash::ReviewStore store(g_options.db);
		store.Load();
		const size_t before = store.Size();
		store.Retain(existing);
		if (store.Size() != before) store.Save();
		if (deleted) CrashpadGlue::CleanDatabase(g_options.db);
		return deleted;
	}

	// =================================================================================================================
	// shell helpers

	bool CopyText(HWND owner, const std::wstring& text)
	{
		if (!::OpenClipboard(owner)) return false;
		::EmptyClipboard();
		const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
		HGLOBAL mem = ::GlobalAlloc(GMEM_MOVEABLE, bytes);
		bool ok = false;
		if (mem)
		{
			memcpy(::GlobalLock(mem), text.c_str(), bytes);
			::GlobalUnlock(mem);
			ok = ::SetClipboardData(CF_UNICODETEXT, mem) != nullptr;
			if (!ok) ::GlobalFree(mem);
		}
		::CloseClipboard();
		return ok;
	}

	void Message(HWND owner, const wchar_t* title, const std::wstring& text, UINT icon = MB_ICONINFORMATION)
	{
		::MessageBoxW(owner, text.c_str(), title, MB_OK | icon);
	}

	bool OpenUrl(HWND owner, const std::wstring& url)
	{
		// only https URLs of the official repository are opened
		if (url.compare(0, wcslen(Crash::kRepositoryUrl), Crash::kRepositoryUrl) != 0) return false;
		SHELLEXECUTEINFOW sei = { sizeof(sei) };
		sei.fMask = SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
		sei.hwnd = owner;
		sei.lpVerb = L"open";
		sei.lpFile = url.c_str();
		sei.nShow = SW_SHOWNORMAL;
		return ::ShellExecuteExW(&sei) != FALSE;
	}

	void OpenFolder(HWND owner, const std::wstring& folder)
	{
		const DWORD a = ::GetFileAttributesW(folder.c_str());
		if (a == INVALID_FILE_ATTRIBUTES || !(a & FILE_ATTRIBUTE_DIRECTORY))
		{
			Message(owner, Loc::T("crash.crash_reports", L"Crash Reports"), Loc::T("crash.the_crash_report_folder_does_not_exist_yet", L"The crash report folder does not exist yet."), MB_ICONWARNING);
			return;
		}
		::ShellExecuteW(owner, L"open", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
	}

	bool PickFolder(HWND owner, std::wstring& folder)
	{
		IFileOpenDialog* dialog = nullptr;
		if (FAILED(::CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) return false;
		DWORD flags = 0;
		dialog->GetOptions(&flags);
		dialog->SetOptions(flags | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
		dialog->SetTitle(Loc::T("crash.choose_where_to_save_the_diagnostic_report", L"Choose where to save the diagnostic report"));
		bool ok = false;
		if (SUCCEEDED(dialog->Show(owner)))
		{
			IShellItem* item = nullptr;
			if (SUCCEEDED(dialog->GetResult(&item)))
			{
				PWSTR path = nullptr;
				if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) { folder = path; ok = true; }
				::CoTaskMemFree(path);
				item->Release();
			}
		}
		dialog->Release();
		return ok;
	}

	bool AskYesNo(HWND owner, const wchar_t* title, const wchar_t* instruction, const wchar_t* content, const wchar_t* yes, const wchar_t* no, bool warning)
	{
		TASKDIALOG_BUTTON buttons[] = { { IDYES, yes }, { IDNO, no } };
		TASKDIALOGCONFIG c = { sizeof(c) };
		c.hwndParent = owner;
		c.dwFlags = TDF_POSITION_RELATIVE_TO_WINDOW | TDF_ALLOW_DIALOG_CANCELLATION;
		c.pszWindowTitle = title;
		c.pszMainIcon = warning ? TD_WARNING_ICON : TD_INFORMATION_ICON;
		c.pszMainInstruction = instruction;
		c.pszContent = content;
		c.cButtons = 2;
		c.pButtons = buttons;
		c.nDefaultButton = IDNO;
		int pressed = IDNO;
		return SUCCEEDED(::TaskDialogIndirect(&c, &pressed, nullptr, nullptr)) && pressed == IDYES;
	}

	std::wstring SafeFileName(std::wstring s)
	{
		for (auto& c : s) if (wcschr(L"<>:\"/\\|?*", c) || c < 32) c = L'-';
		return s;
	}

	// writes crash-report.txt, crash-report.json and, when asked, crash.dmp into a new folder below parent
	bool ExportReport(const ReportEntry& e, const std::wstring& parent, bool withDump, std::wstring& written)
	{
		std::wstring name = Loc::W("crash.vinatext_crash", L"VinaText crash {1}", SafeFileName(e.summary.crashTime.empty() ? Loc::T("crash.unknown_time", L"unknown time") : e.summary.crashTime));
		if (!e.stored.id.empty()) name += L" " + e.stored.id.substr(0, 8);
		std::wstring dir = parent;
		if (!dir.empty() && dir.back() != L'\\') dir += L'\\';
		dir += name;
		if (!::CreateDirectoryW(dir.c_str(), nullptr) && ::GetLastError() != ERROR_ALREADY_EXISTS) return false;
		const std::string text = "\xEF\xBB\xBF" + Crash::ToUtf8(Crash::SummaryText(e.summary));
		if (!Crash::WriteFileAtomically(dir + L"\\crash-report.txt", text)) return false;
		if (!Crash::WriteFileAtomically(dir + L"\\crash-report.json", Crash::SummaryJson(e.summary))) return false;
		// the dump is copied while the report is open for reading: Crashpad cannot delete it in the meantime
		if (withDump && !e.stored.dumpPath.empty() && !::CopyFileW(e.stored.dumpPath.c_str(), (dir + L"\\crash.dmp").c_str(), FALSE)) return false;
		written = dir;
		return true;
	}

	void SaveReports(HWND owner, const std::vector<const ReportEntry*>& entries)
	{
		if (entries.empty()) return;
		std::wstring parent;
		if (!PickFolder(owner, parent)) return;
		bool anyDump = false;
		for (auto* e : entries) anyDump |= !e->stored.dumpPath.empty();
		const bool withDump = anyDump && AskYesNo(owner, Loc::T("crash.save_diagnostic_report", L"Save Diagnostic Report"), Loc::T("crash.also_save_the_crash_dump_crash_dmp", L"Also save the crash dump (crash.dmp)?"),
			Loc::T("crash.the_crash_dump_helps_the_developer_most_but", L"The crash dump helps the developer most, but it is a copy of part of VinaText's memory: it can contain text of your open documents, file and folder names, your user name and other private data. Never attach it to a public GitHub issue. Share it only with someone you trust.\n\nThe text and JSON reports are saved either way."),
			Loc::T("crash.save_the_crash_dump_too", L"Save the crash dump too"), Loc::T("crash.save_only_the_text_and_json_reports", L"Save only the text and JSON reports"), true);
		int ok = 0;
		std::wstring last;
		for (auto* e : entries) if (ExportReport(*e, parent, withDump, last)) ++ok;
		if (ok == static_cast<int>(entries.size()))
			Message(owner, Loc::T("crash.save_diagnostic_report", L"Save Diagnostic Report"), entries.size() == 1 ? Loc::W("crash.diagnostic_report_was_saved_in", L"The diagnostic report was saved in:\n{1}", last) : Loc::W("crash.diagnostic_reports_were_saved_in", L"{1} diagnostic reports were saved in:\n{2}", std::to_wstring(ok), parent));
		else
			Message(owner, Loc::T("crash.save_diagnostic_report", L"Save Diagnostic Report"), Loc::W("crash.some_files_could_not_be_saved_in_check_that", L"Some files could not be saved in:\n{1}\n\nCheck that the folder can be written to and that the disk is not full.", parent), MB_ICONWARNING);
	}

	bool RestartVinaText(HWND owner, bool safeMode)
	{
		const std::wstring dir = Crash::ModuleDirectory();
		std::wstring cmd = Crash::BuildRestartCommandLine(dir, safeMode);
		const std::wstring exe = dir + Crash::kAppExe;
		STARTUPINFOW si = { sizeof(si) };
		PROCESS_INFORMATION pi = {};
		if (cmd.empty() || ::GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES
			|| !::CreateProcessW(exe.c_str(), &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, dir.c_str(), &si, &pi))
		{
			Message(owner, Loc::T("crash.restart_vinatext", L"Restart VinaText"), Loc::T("crash.vinatext_could_not_be_started_start_it_from", L"VinaText could not be started. Start it from the Start menu or from its folder."), MB_ICONWARNING);
			return false;
		}
		::AllowSetForegroundWindow(pi.dwProcessId);
		::CloseHandle(pi.hThread);
		::CloseHandle(pi.hProcess);
		return true;
	}

	// =================================================================================================================
	// dialog helpers

	HFONT g_boldFont = nullptr, g_monoFont = nullptr;

	void CreateFonts(HWND dlg)
	{
		if (g_boldFont) ::DeleteObject(g_boldFont);
		if (g_monoFont) ::DeleteObject(g_monoFont);
		LOGFONTW lf = {};
		::GetObjectW(reinterpret_cast<HFONT>(::SendMessageW(dlg, WM_GETFONT, 0, 0)), sizeof(lf), &lf);
		LOGFONTW bold = lf;
		bold.lfWeight = FW_SEMIBOLD;
		bold.lfHeight = lf.lfHeight * 4 / 3;
		g_boldFont = ::CreateFontIndirectW(&bold);
		LOGFONTW mono = lf;
		wcscpy_s(mono.lfFaceName, L"Consolas");
		g_monoFont = ::CreateFontIndirectW(&mono);
	}

	void SetText(HWND dlg, int id, const std::wstring& text) { ::SetDlgItemTextW(dlg, id, text.c_str()); }

	// edit controls keep CR LF line breaks
	std::wstring ForEdit(const std::wstring& s)
	{
		std::wstring out;
		out.reserve(s.size() + 64);
		for (size_t i = 0; i < s.size(); ++i)
		{
			if (s[i] == L'\n' && (i == 0 || s[i - 1] != L'\r')) out += L'\r';
			out += s[i];
		}
		return out;
	}

	// keeps controls attached to the right/bottom edges of a resizable dialog
	struct Anchor { int id; bool left, top, right, bottom; RECT start; };
	struct Layout
	{
		std::vector<Anchor> anchors;
		SIZE start = {};
		void Init(HWND dlg, std::vector<Anchor> a)
		{
			RECT rc;
			::GetClientRect(dlg, &rc);
			start = { rc.right, rc.bottom };
			anchors = std::move(a);
			for (auto& x : anchors)
			{
				::GetWindowRect(::GetDlgItem(dlg, x.id), &x.start);
				::MapWindowPoints(nullptr, dlg, reinterpret_cast<POINT*>(&x.start), 2);
			}
		}
		void Apply(HWND dlg)
		{
			if (anchors.empty()) return;
			RECT rc;
			::GetClientRect(dlg, &rc);
			const int dx = rc.right - start.cx, dy = rc.bottom - start.cy;
			HDWP dwp = ::BeginDeferWindowPos(static_cast<int>(anchors.size()));
			for (const auto& x : anchors)
			{
				RECT r = x.start;
				if (x.left && x.right) r.right += dx; else if (x.right) { r.left += dx; r.right += dx; }
				if (x.top && x.bottom) r.bottom += dy; else if (x.bottom) { r.top += dy; r.bottom += dy; }
				dwp = ::DeferWindowPos(dwp, ::GetDlgItem(dlg, x.id), nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
			}
			::EndDeferWindowPos(dwp);
			::InvalidateRect(dlg, nullptr, TRUE);
		}
	};

	// =================================================================================================================
	// details

	struct DetailsState { const ReportEntry* entry; std::wstring log; Layout layout; };

	std::wstring ShareableText(const ReportEntry& e, const std::wstring& log)
	{
		std::wstring text = Crash::SummaryText(e.summary);
		if (!log.empty()) text += Loc::W("crash.recent_log_lines_sanitized", L"\r\nRecent log lines (sanitized)\r\n{1}\r\n", log);
		return text;
	}

	std::wstring DetailsText(const ReportEntry& e, const std::wstring& log)
	{
		std::wstring t = L"DIAGNOSTIC SUMMARY (shareable)\r\n\r\n" + ShareableText(e, log);
		t += Loc::T("crash.local_information_not_shared_not_copied", L"\r\n\r\nLOCAL INFORMATION (not shared, not copied)\r\n\r\n");
		t += Loc::T("crash.stack_trace_not_shown_a_readable_stack_trace", L"Stack trace: not shown. A readable stack trace needs the developer's symbol files; the developer can\r\nread it from the crash dump if you choose to share the dump privately.\r\n");
		if (!e.stored.id.empty())
		{
			wchar_t size[64];
			swprintf_s(size, L"%s KB", Loc::Decimal(e.stored.bytes / 1024.0, 1).c_str());
			t += Loc::W("crash.crash_dump_in_the_crash_report_folder_raw", L"Crash dump: {1}, in the crash report folder (raw process memory: it can contain private data)\r\n", size);
			t += Loc::W("crash.review_state", L"Review state: {1}\r\n", std::wstring(ReviewText(GetReview(e.stored.id))));
		}
		else t += Loc::T("crash.crash_dump_none_was_generated_for_this_crash", L"Crash dump: none was generated for this crash.\r\n");
		if (e.dump.valid)
		{
			t += Loc::W("crash.loaded_modules", L"Loaded modules: {1}\r\n", std::to_wstring(e.dump.modules.size()));
			t += Loc::T("crash.annotations_recorded_by_vinatext", L"\r\nAnnotations recorded by VinaText\r\n");
			for (const auto& a : e.dump.annotations) t += L"  " + Crash::FromUtf8(a.first) + L" = " + Crash::FromUtf8(a.second) + L"\r\n";
		}
		return t;
	}

	INT_PTR CALLBACK DetailsProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp)
	{
		auto* st = reinterpret_cast<DetailsState*>(::GetWindowLongPtrW(dlg, DWLP_USER));
		switch (msg)
		{
		case WM_INITDIALOG:
			st = reinterpret_cast<DetailsState*>(lp);
			::SetWindowLongPtrW(dlg, DWLP_USER, lp);
			ReporterTheme::Attach(dlg, IDD_DETAILS);
			CreateFonts(dlg);
			::SendDlgItemMessageW(dlg, IDC_TEXT, WM_SETFONT, reinterpret_cast<WPARAM>(g_monoFont), TRUE);
			SetText(dlg, IDC_TEXT, DetailsText(*st->entry, st->log));
			st->layout.Init(dlg, { { IDC_NOTE, true, true, true, false }, { IDC_TEXT, true, true, true, true }, { IDC_INCLUDELOG, true, false, false, true },
				{ IDC_COPY, false, false, true, true }, { IDCANCEL, false, false, true, true } });
			if (!st->entry->stored.id.empty()) SetReview(st->entry->stored.id, Crash::Review::Reviewed);
			::SetFocus(::GetDlgItem(dlg, IDCANCEL));   // not the text: it would be shown all selected
			return FALSE;
		case WM_SIZE:
			if (st) st->layout.Apply(dlg);
			return TRUE;
		case WM_DPICHANGED:
			CreateFonts(dlg);
			::SendDlgItemMessageW(dlg, IDC_TEXT, WM_SETFONT, reinterpret_cast<WPARAM>(g_monoFont), TRUE);
			return FALSE;
		case WM_COMMAND:
			switch (LOWORD(wp))
			{
			case IDC_INCLUDELOG:
				st->log = ::IsDlgButtonChecked(dlg, IDC_INCLUDELOG) ? Crash::RecentLogLines(g_options.logs, 30, Crash::SanitizeContext::FromSystem()) : std::wstring();
				if (::IsDlgButtonChecked(dlg, IDC_INCLUDELOG) && st->log.empty()) st->log = Loc::T("crash.no_log_file_was_found", L"(no log file was found)");
				SetText(dlg, IDC_TEXT, DetailsText(*st->entry, st->log));
				return TRUE;
			case IDC_COPY:
				if (!CopyText(dlg, ShareableText(*st->entry, st->log))) Message(dlg, Loc::T("common.copy", L"Copy"), Loc::T("crash.the_clipboard_is_not_available_select_the", L"The clipboard is not available. Select the text and press Ctrl+C."), MB_ICONWARNING);
				return TRUE;
			case IDCANCEL:
				::EndDialog(dlg, IDCANCEL);
				return TRUE;
			}
			break;
		}
		return FALSE;
	}

	void ShowDetails(HWND owner, const ReportEntry& e)
	{
		DetailsState st = { &e };
		::DialogBoxParamW(g_instance, MAKEINTRESOURCEW(IDD_DETAILS), owner, DetailsProc, reinterpret_cast<LPARAM>(&st));
	}

	// =================================================================================================================
	// GitHub

	struct GitHubState { const ReportEntry* entry; std::wstring log; std::wstring url; Layout layout; bool opened = false; };

	void UpdateGitHubPreview(HWND dlg, GitHubState* st)
	{
		bool shortened = false;
		st->url = Crash::IssueUrl(st->entry->summary, st->log, 7500, &shortened);
		std::wstring preview = Loc::W("crash.title_diagnostic_summary_field", L"Title:\r\n{1}\r\n\r\nDiagnostic summary field:\r\n{2}", Crash::IssueTitle(st->entry->summary), ShareableText(*st->entry, st->log));
		SetText(dlg, IDC_TEXT, ForEdit(preview));
		SetText(dlg, IDC_SHORTENED, shortened ? Loc::T("crash.the_summary_is_too_long_for_a_link_and", L"The summary is too long for a link and will be shortened. Use Copy to paste the full text into the issue.") : L"");
	}

	INT_PTR CALLBACK GitHubProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp)
	{
		auto* st = reinterpret_cast<GitHubState*>(::GetWindowLongPtrW(dlg, DWLP_USER));
		switch (msg)
		{
		case WM_INITDIALOG:
			st = reinterpret_cast<GitHubState*>(lp);
			::SetWindowLongPtrW(dlg, DWLP_USER, lp);
			ReporterTheme::Attach(dlg, IDD_GITHUB);
			CreateFonts(dlg);
			::SendDlgItemMessageW(dlg, IDC_TEXT, WM_SETFONT, reinterpret_cast<WPARAM>(g_monoFont), TRUE);
			UpdateGitHubPreview(dlg, st);
			st->layout.Init(dlg, { { IDC_NOTE, true, true, true, false }, { IDC_TEXT, true, true, true, true }, { IDC_INCLUDELOG, true, false, false, true },
				{ IDC_SHORTENED, true, false, true, true }, { IDC_SEARCH, true, false, false, true }, { IDC_COPY, false, false, true, true },
				{ IDOK, false, false, true, true }, { IDCANCEL, false, false, true, true } });
			::SetFocus(::GetDlgItem(dlg, IDOK));
			return FALSE;
		case WM_SIZE:
			if (st) st->layout.Apply(dlg);
			return TRUE;
		case WM_COMMAND:
			switch (LOWORD(wp))
			{
			case IDC_INCLUDELOG:
				st->log = ::IsDlgButtonChecked(dlg, IDC_INCLUDELOG) ? Crash::RecentLogLines(g_options.logs, 30, Crash::SanitizeContext::FromSystem()) : std::wstring();
				UpdateGitHubPreview(dlg, st);
				return TRUE;
			case IDC_COPY:
				if (!CopyText(dlg, ShareableText(*st->entry, st->log))) Message(dlg, Loc::T("common.copy", L"Copy"), Loc::T("crash.the_clipboard_is_not_available_select_the", L"The clipboard is not available. Select the text and press Ctrl+C."), MB_ICONWARNING);
				return TRUE;
			case IDC_SEARCH:
				if (!OpenUrl(dlg, Crash::IssueSearchUrl(st->entry->summary)))
					Message(dlg, Loc::T("crash.search_existing_issues", L"Search Existing Issues"), Loc::W("crash.the_browser_could_not_be_opened_search_the", L"The browser could not be opened. Search the issues of {1} for {2}.", std::wstring(Crash::kRepositoryUrl), st->entry->summary.signature), MB_ICONWARNING);
				return TRUE;
			case IDOK:
				if (OpenUrl(dlg, st->url))
				{
					// the page was opened; whether an issue is submitted is only known to the user
					st->opened = true;
					SetReview(st->entry->stored.id, Crash::Review::PageOpened);
					::EndDialog(dlg, IDOK);
				}
				else
				{
					Message(dlg, Loc::T("crash.report_on_github", L"Report on GitHub"), Loc::W("crash.the_browser_could_not_be_opened_copy_the", L"The browser could not be opened.\n\nCopy the diagnostic summary with Copy, then open\n{1}/issues/new\nin a browser and paste it into a new issue.", std::wstring(Crash::kRepositoryUrl)), MB_ICONWARNING);
				}
				return TRUE;
			case IDCANCEL:
				::EndDialog(dlg, IDCANCEL);
				return TRUE;
			}
			break;
		}
		return FALSE;
	}

	bool ShowGitHub(HWND owner, const ReportEntry& e)
	{
		GitHubState st = { &e };
		::DialogBoxParamW(g_instance, MAKEINTRESOURCEW(IDD_GITHUB), owner, GitHubProc, reinterpret_cast<LPARAM>(&st));
		return st.opened;
	}

	// =================================================================================================================
	// crash warning

	struct CrashState
	{
		ReportEntry entry;
		bool deleted = false;
	};

	std::wstring StatusText(const CrashState& st)
	{
		if (st.deleted) return Loc::T("crash.deleted", L"Deleted");
		const auto& s = st.entry.summary;
		if (st.entry.stored.id.empty()) return Loc::W("crash.not_generated", L"Not generated: {1}", (s.dumpProblem.empty() ? std::wstring(Loc::T("crash.no_crash_dump_was_written", L"no crash dump was written")) : s.dumpProblem));
		if (s.dumpStatus != Crash::DumpStatus::Valid) return Loc::T("crash.saved_but_the_crash_dump_is_damaged", L"Saved, but the crash dump is damaged");
		return Loc::W("crash.saved_on_this_computer_id", L"Saved on this computer (ID {1})", st.entry.stored.id.substr(0, 8));
	}

	void UpdateCrashDialog(HWND dlg, CrashState* st)
	{
		const auto& s = st->entry.summary;
		SetText(dlg, IDC_VAL_VERSION, s.version.empty() ? Loc::T("crash.not_available", L"(not available)") : s.version + (s.configuration.empty() ? L"" : L" (" + s.configuration + L", " + s.architecture + L")"));
		SetText(dlg, IDC_VAL_OS, s.windows.empty() ? Loc::T("crash.not_available", L"(not available)") : s.windows);
		SetText(dlg, IDC_VAL_EXCEPTION, s.category.empty() ? Loc::T("crash.not_available", L"(not available)") : s.category + L" (" + s.exceptionCode + L")");
		SetText(dlg, IDC_VAL_MODULE, s.faultModule.empty() ? Loc::T("crash.not_available", L"(not available)") : s.faultModule + (s.faultOffset.empty() ? L"" : L" + " + s.faultOffset));
		SetText(dlg, IDC_VAL_STATUS, StatusText(*st));
		ReporterTheme::SetWarning(::GetDlgItem(dlg, IDC_VAL_STATUS), st->entry.stored.id.empty());
		if (st->entry.stored.id.empty())
			SetText(dlg, IDC_MESSAGE, Loc::T("crash.vinatext_stopped_because_of_a_fatal_error_but", L"VinaText stopped because of a fatal error, but no diagnostic crash report could be generated for it.\n\nYou can still help by reporting what you were doing on GitHub."));
		const bool hasReport = !st->entry.stored.id.empty() && !st->deleted;
		for (int id : { IDC_FOLDER, IDC_DELETE }) ::EnableWindow(::GetDlgItem(dlg, id), hasReport);
		::EnableWindow(::GetDlgItem(dlg, IDC_SAVE), hasReport || st->entry.stored.id.empty());
	}

	INT_PTR CALLBACK CrashProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp)
	{
		auto* st = reinterpret_cast<CrashState*>(::GetWindowLongPtrW(dlg, DWLP_USER));
		switch (msg)
		{
		case ReporterTheme::kLanguageChanged:
			UpdateCrashDialog(dlg, st);
			return TRUE;
		case WM_INITDIALOG:
		{
			st = reinterpret_cast<CrashState*>(lp);
			::SetWindowLongPtrW(dlg, DWLP_USER, lp);
			ReporterTheme::Attach(dlg, IDD_CRASH, IDC_GITHUB);   // white content area above the Report on GitHub row
			CreateFonts(dlg);
			::SendDlgItemMessageW(dlg, IDC_HEADING, WM_SETFONT, reinterpret_cast<WPARAM>(g_boldFont), TRUE);
			HICON icon = nullptr;
			::LoadIconWithScaleDown(nullptr, IDI_WARNING, ::GetSystemMetrics(SM_CXICON), ::GetSystemMetrics(SM_CYICON), &icon);
			::SendDlgItemMessageW(dlg, IDC_WARNICON, STM_SETICON, reinterpret_cast<WPARAM>(icon), 0);
			HICON app = static_cast<HICON>(::LoadImageW(g_instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE));
			::SendMessageW(dlg, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(app));
			// a crash during start-up may come from a document that is reopened: offer to start without them
			::CheckDlgButton(dlg, IDC_SAFEMODE, st->entry.summary.phase == L"startup" ? BST_CHECKED : BST_UNCHECKED);
			UpdateCrashDialog(dlg, st);
			if (!st->entry.stored.id.empty()) SetReview(st->entry.stored.id, Crash::Review::Reviewed);
			::SetForegroundWindow(dlg);
			::SetFocus(::GetDlgItem(dlg, IDC_GITHUB));
			return FALSE;
		}
		case WM_DPICHANGED:
			CreateFonts(dlg);
			::SendDlgItemMessageW(dlg, IDC_HEADING, WM_SETFONT, reinterpret_cast<WPARAM>(g_boldFont), TRUE);
			return FALSE;
		case WM_COMMAND:
			switch (LOWORD(wp))
			{
			case IDC_DETAILS: ShowDetails(dlg, st->entry); return TRUE;
			case IDC_COPY:
				if (!CopyText(dlg, Crash::SummaryText(st->entry.summary))) Message(dlg, Loc::T("common.copy", L"Copy"), Loc::T("crash.the_clipboard_is_not_available", L"The clipboard is not available."), MB_ICONWARNING);
				return TRUE;
			case IDC_FOLDER: OpenFolder(dlg, g_options.db); return TRUE;
			case IDC_SAVE: SaveReports(dlg, { &st->entry }); return TRUE;
			case IDC_DELETE:
				if (AskYesNo(dlg, Loc::T("crash.delete_report", L"Delete Report"), Loc::T("crash.delete_this_crash_report", L"Delete this crash report?"), Loc::T("crash.the_report_and_its_crash_dump_are_removed", L"The report and its crash dump are removed from this computer."), Loc::T("common.delete", L"Delete"), Loc::T("common.cancel", L"Cancel"), true))
				{
					if (CrashpadGlue::DeleteReport(g_options.db, st->entry.stored.id))
					{
						Crash::ReviewStore store(g_options.db);
						store.Load();
						store.Remove(st->entry.stored.id);
						store.Save();
						st->deleted = true;
						UpdateCrashDialog(dlg, st);
					}
					else Message(dlg, Loc::T("crash.delete_report", L"Delete Report"), Loc::T("crash.the_report_could_not_be_deleted_it_may_be", L"The report could not be deleted. It may be open in another program."), MB_ICONWARNING);
				}
				return TRUE;
			case IDC_GITHUB: ShowGitHub(dlg, st->entry); return TRUE;
			case IDC_RESTART:
				if (RestartVinaText(dlg, ::IsDlgButtonChecked(dlg, IDC_SAFEMODE) == BST_CHECKED)) ::EndDialog(dlg, IDC_RESTART);
				return TRUE;
			case IDCANCEL: ::EndDialog(dlg, IDCANCEL); return TRUE;
			}
			break;
		}
		return FALSE;
	}

	void ShowCrash(ReportEntry entry)
	{
		CrashState st;
		st.entry = std::move(entry);
		::DialogBoxParamW(g_instance, MAKEINTRESOURCEW(IDD_CRASH), nullptr, CrashProc, reinterpret_cast<LPARAM>(&st));
	}

	// =================================================================================================================
	// manager

	struct ManagerState { std::vector<ReportEntry> entries; Layout layout; };

	std::vector<int> Selected(HWND dlg)
	{
		std::vector<int> out;
		HWND list = ::GetDlgItem(dlg, IDC_LIST);
		for (int i = ListView_GetNextItem(list, -1, LVNI_SELECTED); i >= 0; i = ListView_GetNextItem(list, i, LVNI_SELECTED)) out.push_back(i);
		return out;
	}

	std::wstring LocalTime(int64_t unix)
	{
		if (unix <= 0) return L"";
		const time_t t = static_cast<time_t>(unix);
		tm l = {};
		localtime_s(&l, &t);
		wchar_t buf[64];
		wcsftime(buf, 64, L"%Y-%m-%d %H:%M", &l);
		return buf;
	}

	void FillList(HWND dlg, ManagerState* st, int select)
	{
		HWND list = ::GetDlgItem(dlg, IDC_LIST);
		ListView_DeleteAllItems(list);
		uint64_t total = 0;
		Crash::ReviewStore store(g_options.db);
		store.Load();
		for (size_t i = 0; i < st->entries.size(); ++i)
		{
			const auto& e = st->entries[i];
			total += e.stored.bytes;
			std::wstring date = LocalTime(e.stored.created);
			LVITEMW item = { LVIF_TEXT };
			item.iItem = static_cast<int>(i);
			item.pszText = &date[0];
			ListView_InsertItem(list, &item);
			wchar_t size[32];
			swprintf_s(size, L"%s KB", Loc::Decimal(e.stored.bytes / 1024.0, 0).c_str());
			const std::wstring cols[] = { e.summary.version, e.summary.category, e.summary.faultModule, size, ReviewText(store.Get(e.stored.id)) };
			for (int c = 0; c < 5; ++c) ListView_SetItemText(list, static_cast<int>(i), c + 1, const_cast<LPWSTR>(cols[c].c_str()));
		}
		if (select >= 0 && select < static_cast<int>(st->entries.size()))
		{
			ListView_SetItemState(list, select, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
			ListView_EnsureVisible(list, select, FALSE);
		}
		SetText(dlg, IDC_STATUS, Loc::W("crash.manager_status", L"{1} {1|report|reports}, {2} MB.  Reports are kept for {3} {3|day|days}, at most {4} {4|report|reports} and {5} MB.  Folder: {6}", st->entries.size(),
			Loc::Decimal(total / 1048576.0, 1), g_options.policy.maxDays, g_options.policy.maxReports, g_options.policy.maxBytes / 1048576ull, g_options.db));
	}

	void UpdateManagerButtons(HWND dlg, ManagerState* st)
	{
		const auto sel = Selected(dlg);
		const bool one = sel.size() == 1, any = !sel.empty();
		for (int id : { IDC_DETAILS, IDC_GITHUB, IDC_MARK, IDC_COPY }) ::EnableWindow(::GetDlgItem(dlg, id), one);
		for (int id : { IDC_SAVE, IDC_DELETE }) ::EnableWindow(::GetDlgItem(dlg, id), any);
		::EnableWindow(::GetDlgItem(dlg, IDC_DELETEALL), !st->entries.empty());
	}

	void Reload(HWND dlg, ManagerState* st, int select)
	{
		st->entries = LoadAll();
		FillList(dlg, st, select);
		UpdateManagerButtons(dlg, st);
	}

	// the window of the manager, whatever its language
	const wchar_t kManagerProp[] = L"VinaText.CrashReportManager";
	HWND FindManager()
	{
		HWND found = nullptr;
		::EnumWindows([](HWND h, LPARAM l) -> BOOL
		{
			if (!::GetPropW(h, kManagerProp)) return TRUE;
			*reinterpret_cast<HWND*>(l) = h;
			return FALSE;
		}, reinterpret_cast<LPARAM>(&found));
		return found;
	}

	// the texts that are not in the dialog template
	void ManagerTexts(HWND dlg)
	{
		if (g_options.choose)
		{
			::SetWindowTextW(dlg, Loc::T("crash.report_a_crash", L"Report a Crash"));
			SetText(dlg, IDC_NOTE, Loc::T("crash.select_the_crash_you_want_to_report_then", L"Select the crash you want to report, then choose Report on GitHub. Crash reports stay on this computer until you share them."));
		}
		const wchar_t* names[] = { Loc::T("crash.date", L"Date"), Loc::T("common.version", L"Version"), Loc::T("crash.exception", L"Exception"), Loc::T("crash.module", L"Module"), Loc::T("common.size", L"Size"), Loc::T("crash.status", L"Status") };
		for (int i = 0; i < 6; ++i)
		{
			LVCOLUMNW c = { LVCF_TEXT };
			c.pszText = const_cast<LPWSTR>(names[i]);
			ListView_SetColumn(::GetDlgItem(dlg, IDC_LIST), i, &c);
		}
	}

	INT_PTR CALLBACK ManagerProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp)
	{
		auto* st = reinterpret_cast<ManagerState*>(::GetWindowLongPtrW(dlg, DWLP_USER));
		switch (msg)
		{
		case ReporterTheme::kLanguageChanged:
			ManagerTexts(dlg);
			FillList(dlg, st, Selected(dlg).empty() ? -1 : Selected(dlg).front());
			return TRUE;
		case WM_INITDIALOG:
		{
			st = reinterpret_cast<ManagerState*>(lp);
			::SetWindowLongPtrW(dlg, DWLP_USER, lp);
			ReporterTheme::Attach(dlg, IDD_MANAGER);
			HICON app = static_cast<HICON>(::LoadImageW(g_instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE));
			::SendMessageW(dlg, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(app));
			HWND list = ::GetDlgItem(dlg, IDC_LIST);
			ListView_SetExtendedListViewStyle(list, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
			RECT rc;
			::GetClientRect(list, &rc);
			const int w = rc.right;
			const int widths[] = { 18, 10, 24, 18, 10, 20 };
			for (int i = 0; i < 6; ++i)
			{
				LVCOLUMNW c = { LVCF_WIDTH | LVCF_TEXT };
				c.pszText = const_cast<LPWSTR>(L" ");   // a column without a text at first never shows one (ManagerTexts)
				c.cx = w * widths[i] / 100;
				ListView_InsertColumn(list, i, &c);
			}
			ManagerTexts(dlg);
			::SetPropW(dlg, kManagerProp, reinterpret_cast<HANDLE>(1));
			st->layout.Init(dlg, { { IDC_NOTE, true, true, true, false }, { IDC_LIST, true, true, true, true }, { IDC_DETAILS, false, true, true, false },
				{ IDC_GITHUB, false, true, true, false }, { IDC_MARK, false, true, true, false }, { IDC_COPY, false, true, true, false }, { IDC_SAVE, false, true, true, false },
				{ IDC_DELETE, false, true, true, false }, { IDC_DELETEALL, false, true, true, false }, { IDC_FOLDER, false, true, true, false },
				{ IDCANCEL, false, false, true, true }, { IDC_STATUS, true, false, true, true } });
			Reload(dlg, st, 0);
			::SetFocus(list);
			return FALSE;
		}
		case WM_SIZE:
			if (st) st->layout.Apply(dlg);
			return TRUE;
		case WM_NOTIFY:
		{
			const NMHDR* n = reinterpret_cast<const NMHDR*>(lp);
			if (n->idFrom == IDC_LIST && n->code == LVN_ITEMCHANGED) UpdateManagerButtons(dlg, st);
			if (n->idFrom == IDC_LIST && n->code == NM_DBLCLK && Selected(dlg).size() == 1) ::SendMessageW(dlg, WM_COMMAND, IDC_DETAILS, 0);
			break;
		}
		case WM_COMMAND:
		{
			const auto sel = Selected(dlg);
			const int first = sel.empty() ? -1 : sel[0];
			switch (LOWORD(wp))
			{
			case IDC_DETAILS: if (first >= 0) { ShowDetails(dlg, st->entries[first]); FillList(dlg, st, first); } return TRUE;
			case IDC_GITHUB: if (first >= 0) { ShowGitHub(dlg, st->entries[first]); FillList(dlg, st, first); } return TRUE;
			case IDC_MARK:
				if (first >= 0 && AskYesNo(dlg, Loc::T("crash.mark_as_reported", L"Mark as Reported"), Loc::T("crash.did_you_submit_this_crash_on_github", L"Did you submit this crash on GitHub?"),
					Loc::T("crash.vinatext_cannot_see_what_happens_on_github_it", L"VinaText cannot see what happens on GitHub; it only remembers your answer."), Loc::T("crash.yes_mark_it_as_reported", L"Yes, mark it as reported"), Loc::T("common.cancel", L"Cancel"), false))
				{
					SetReview(st->entries[first].stored.id, Crash::Review::MarkedReported);
					FillList(dlg, st, first);
				}
				return TRUE;
			case IDC_COPY:
				if (first >= 0 && !CopyText(dlg, Crash::SummaryText(st->entries[first].summary))) Message(dlg, Loc::T("common.copy", L"Copy"), Loc::T("crash.the_clipboard_is_not_available", L"The clipboard is not available."), MB_ICONWARNING);
				return TRUE;
			case IDC_SAVE:
			{
				std::vector<const ReportEntry*> entries;
				for (int i : sel) entries.push_back(&st->entries[i]);
				SaveReports(dlg, entries);
				return TRUE;
			}
			case IDC_DELETE:
			case IDC_DELETEALL:
			{
				std::vector<int> doomed = sel;
				if (LOWORD(wp) == IDC_DELETEALL) { doomed.clear(); for (size_t i = 0; i < st->entries.size(); ++i) doomed.push_back(static_cast<int>(i)); }
				if (doomed.empty()) return TRUE;
				const std::wstring question = doomed.size() == 1 ? Loc::T("crash.delete_this_crash_report", L"Delete this crash report?") : Loc::W("crash.delete_crash_reports", L"Delete {1} crash reports?", std::to_wstring(doomed.size()));
				if (!AskYesNo(dlg, Loc::T("crash.delete_crash_reports_2", L"Delete Crash Reports"), question.c_str(), Loc::T("crash.the_reports_and_their_crash_dumps_are_removed", L"The reports and their crash dumps are removed from this computer. This cannot be undone."), Loc::T("common.delete", L"Delete"), Loc::T("common.cancel", L"Cancel"), true)) return TRUE;
				Crash::ReviewStore store(g_options.db);
				store.Load();
				int failed = 0;
				for (int i : doomed)
				{
					if (CrashpadGlue::DeleteReport(g_options.db, st->entries[i].stored.id)) store.Remove(st->entries[i].stored.id);
					else ++failed;
				}
				store.Save();
				CrashpadGlue::CleanDatabase(g_options.db);
				if (failed) Message(dlg, Loc::T("crash.delete_crash_reports_2", L"Delete Crash Reports"), Loc::W("crash.reports_could_not_be_deleted_they_may_be_open", L"{1} reports could not be deleted. They may be open in another program.", std::to_wstring(failed)), MB_ICONWARNING);
				Reload(dlg, st, 0);
				return TRUE;
			}
			case IDC_FOLDER: OpenFolder(dlg, g_options.db); return TRUE;
			case IDCANCEL: ::EndDialog(dlg, IDCANCEL); return TRUE;
			}
			break;
		}
		}
		return FALSE;
	}

	// =================================================================================================================
	// monitor

	int64_t FileTimeToUnix(unsigned long long ft) { return static_cast<int64_t>(ft / 10000000ull) - 11644473600ll; }

	int RunMonitor()
	{
		const Options& o = g_options;
		// the inherited handle stays valid even if VinaText already crashed; without it, the process is opened by ID
		HANDLE process = nullptr;
		if (o.handle && ::GetProcessId(o.handle) == o.pid) process = o.handle;
		else process = ::OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, o.pid);
		if (!process) return 1;
		// the process must be the VinaText.exe of this folder, started at the given time (not a reused process ID)
		FILETIME created = {}, exited = {}, kernel = {}, user = {};
		wchar_t image[MAX_PATH * 4] = {};
		DWORD imageLen = _countof(image);
		const bool same = ::GetProcessTimes(process, &created, &exited, &kernel, &user)
			&& ((static_cast<unsigned long long>(created.dwHighDateTime) << 32) | created.dwLowDateTime) == o.created
			&& ::QueryFullProcessImageNameW(process, 0, image, &imageLen)
			&& _wcsicmp(image, (Crash::ModuleDirectory() + Crash::kAppExe).c_str()) == 0;
		if (!same) { ::CloseHandle(process); return 2; }

		// one monitor per VinaText process
		const std::wstring mutexName = L"Local\\VinaText.CrashMonitor." + std::to_wstring(o.pid) + L"." + std::to_wstring(o.created);
		HANDLE mutex = ::CreateMutexW(nullptr, TRUE, mutexName.c_str());
		if (!mutex || ::GetLastError() == ERROR_ALREADY_EXISTS) { ::CloseHandle(process); if (mutex) ::CloseHandle(mutex); return 3; }

		// retention while VinaText runs (never during a crash: the new report is handled below)
		ApplyRetention({});
		// low priority while waiting: the monitor uses no CPU until VinaText ends
		::SetPriorityClass(::GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
		::WaitForSingleObject(process, INFINITE);
		DWORD exitCode = 0;
		::GetExitCodeProcess(process, &exitCode);
		::CloseHandle(process);
		::SetPriorityClass(::GetCurrentProcess(), NORMAL_PRIORITY_CLASS);

		const int64_t startUnix = FileTimeToUnix(o.created);
		const bool crashed = Crash::IsCrashExitCode(exitCode);
		// Crashpad's handler has finished the report before it ends the process; a short bounded wait covers a slow
		// disk and a report that is still being moved into place
		const ULONGLONG deadline = ::GetTickCount64() + (crashed ? 15000 : 0);
		ReportEntry found;
		bool haveReport = false;
		for (;;)
		{
			std::vector<CrashpadGlue::Report> reports;
			CrashpadGlue::ListReports(o.db, reports);
			for (const auto& r : reports)
			{
				if (r.created + 5 < startUnix) continue;
				ReportEntry e = LoadEntry(r);
				const bool sameProcess = e.dump.hasProcess && e.dump.processId == o.pid
					&& (e.dump.processCreateTime == 0 || std::abs(static_cast<int64_t>(e.dump.processCreateTime) - startUnix) <= 2);
				if (sameProcess) { found = std::move(e); haveReport = true; break; }
			}
			if (haveReport || ::GetTickCount64() >= deadline) break;
			::Sleep(250);
		}
		if (!haveReport && !crashed) { ::CloseHandle(mutex); return 0; }   // a normal exit: nothing to show

		if (!haveReport)
		{
			std::wstring problem = Loc::T("crash.the_crash_bypassed_the_crash_handler_fail", L"the crash bypassed the crash handler (fail-fast or heap corruption), or the handler was not running");
			if (exitCode == 0xCFFFFFFF) problem = Loc::T("crash.vinatext_stopped_responding_and_windows", L"VinaText stopped responding and Windows closed it. This is a freeze, not a crash, so no dump was written");
			if (exitCode == 0xFFFF7001 || exitCode == 0xFFFF7003) problem = Loc::T("crash.the_crash_handler_was_not_available", L"the crash handler was not available");
			found.summary = Crash::BuildSummaryWithoutDump(exitCode, Crash::FileVersionOf(Crash::ModuleDirectory() + Crash::kAppExe, true), problem);
			found.exitCode = exitCode;
		}
		if (o.show)
		{
			// one warning per report, also if a second monitor looks at the same report
			HANDLE shown = haveReport ? ::CreateMutexW(nullptr, TRUE, (L"Local\\VinaText.CrashReporter." + found.stored.id).c_str()) : nullptr;
			if (!haveReport || (shown && ::GetLastError() != ERROR_ALREADY_EXISTS)) ShowCrash(std::move(found));
			if (shown) ::CloseHandle(shown);
		}
		// --show 0: the report stays "not reviewed" and VinaText mentions it at its next start
		::CloseHandle(mutex);
		return 0;
	}
}

int APIENTRY wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR, int)
{
	g_instance = instance;
	// no "Program has stopped working" dialog of this process itself, and never a crash report loop
	::SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
	::SetDllDirectoryW(L"");   // DLLs are not searched in the current folder
	INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES };
	::InitCommonControlsEx(&icc);
	::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

	int result = 0;
	const bool parsed = ParseOptions(g_options);
	static const ResourceText::Entry resources[] =
	{
#include "ReporterStrings.inc"
	};
	ResourceText::SetTable(resources, _countof(resources));
	Loc::SetFolder(Crash::ModuleDirectory() + L"Packages\\localization");
	ReporterTheme::SetFolder(g_options.db); // the colors and the language of VinaText
	if (!parsed)
	{
		Message(nullptr, Loc::T("crash.vinatext_crash_reporter", L"VinaText Crash Reporter"), Loc::T("crash.this_program_is_started_by_vinatext_use_help", L"This program is started by VinaText. Use Help > Report a Crash in VinaText."), MB_ICONINFORMATION);
		result = 1;
	}
	else
	{
		switch (g_options.mode)
		{
		case Mode::Monitor:
			result = RunMonitor();
			break;
		case Mode::Report:
		{
			ReportEntry e;
			if (FindReport(g_options.reportId, e))
			{
				HANDLE shown = ::CreateMutexW(nullptr, TRUE, (L"Local\\VinaText.CrashReporter." + e.stored.id).c_str());
				if (shown && ::GetLastError() != ERROR_ALREADY_EXISTS) ShowCrash(std::move(e));
				if (shown) ::CloseHandle(shown);
			}
			else
			{
				Message(nullptr, Loc::T("crash.vinatext_crash_reporter", L"VinaText Crash Reporter"), Loc::T("crash.this_crash_report_no_longer_exists", L"This crash report no longer exists."), MB_ICONWARNING);
				result = 1;
			}
			break;
		}
		case Mode::None:
		case Mode::Manage:
		{
			HANDLE single = ::CreateMutexW(nullptr, TRUE, L"Local\\VinaText.CrashReportManager");
			if (single && ::GetLastError() == ERROR_ALREADY_EXISTS)
			{
				// the manager is already open: bring it to the front
				if (HWND w = FindManager()) { ::ShowWindow(w, SW_RESTORE); ::SetForegroundWindow(w); }
			}
			else
			{
				ApplyRetention({});
				ManagerState st;
				::DialogBoxParamW(g_instance, MAKEINTRESOURCEW(IDD_MANAGER), nullptr, ManagerProc, reinterpret_cast<LPARAM>(&st));
			}
			if (single) ::CloseHandle(single);
			break;
		}
		}
	}
	if (g_boldFont) ::DeleteObject(g_boldFont);
	if (g_monoFont) ::DeleteObject(g_monoFont);
	::CoUninitialize();
	return result;
}
