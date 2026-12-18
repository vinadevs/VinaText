/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "CrashReporting.h"
#include "crash/CrashCore.h"
#include "crash/CrashpadGlue.h"
#include "AppSettings.h"
#include "Log.h"
#include "Messages.h"
#include "AppTheme.h"
#include "DialogTheme.h"

#include <werapi.h>
#include <atomic>
#include <csignal>
#include <deque>
#include <exception>
#include <stdexcept>
#include <thread>

#if defined(__has_include)
#if __has_include("crash/BuildInfo.generated.h")
#include "crash/BuildInfo.generated.h"   // written before each build by tools/build/make_buildinfo.cmd
#endif
#endif
// the CRT's assertion failure routine (declared by <assert.h> only without NDEBUG): the "assert" crash test
extern "C" _ACRTIMP void __cdecl _wassert(wchar_t const* message, wchar_t const* file, unsigned line);

#ifndef VINATEXT_SOURCE_REVISION
#define VINATEXT_SOURCE_REVISION "unknown"
#endif

namespace CrashReporting
{
	namespace
	{
		bool g_active = false;
		bool g_annotations = true;            // "Include approved diagnostic annotations"
		std::wstring g_exeDirectory;
		std::wstring g_database;
		ULONGLONG g_startTick = 0;
		ULONGLONG g_readyTick = 0;
		std::string g_phase;
		std::string g_component;
		std::deque<std::string> g_events;

		// deferred start-up check (handler registration, reports not reviewed yet), off the UI thread
		std::thread g_checkThread;
		bool g_checkStarted = false;
		std::atomic<int> g_checkDone(0);      // 0 running, 1 finished
		std::atomic<int> g_unreviewed(0);
		std::atomic<bool> g_handlerOk(false);
		bool g_checkReported = false;
		bool g_crashTestRunningDone = false;

		std::wstring EnvironmentValue(const wchar_t* name)
		{
			wchar_t buf[1024] = {};
			const DWORD n = ::GetEnvironmentVariableW(name, buf, _countof(buf));
			return n > 0 && n < _countof(buf) ? std::wstring(buf) : std::wstring();
		}

		std::wstring ResolveDatabase()
		{
			// tests isolate their reports; only an absolute, plain path is accepted
			const std::wstring forced = EnvironmentValue(L"VINATEXT_CRASH_REPORTS_DIR");
			if (!forced.empty() && Crash::IsSafeAbsolutePath(forced)) return forced;
			return Crash::ResolveDatabaseDirectory(g_exeDirectory.empty() ? Crash::ModuleDirectory() : g_exeDirectory, L"", nullptr);
		}

		void PublishEvents()
		{
			if (!g_active || !g_annotations) return;
			std::string joined;
			for (const auto& e : g_events) joined += (joined.empty() ? "" : ";") + e;
			while (joined.size() > 1000 && !g_events.empty())
			{
				g_events.pop_front();
				joined.clear();
				for (const auto& e : g_events) joined += (joined.empty() ? "" : ";") + e;
			}
			CrashpadGlue::SetAnnotation(CrashpadGlue::Slot::Events, joined);
		}

		void InstallFatalHandlers()
		{
			// fatal CRT and C++ failures become Crashpad reports instead of a silent fail-fast; recoverable exceptions
			// (try/catch, MFC's CException handling) are not affected: these run only when the process must end
			_set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
			// a failed assert() (third-party code; VinaText's own are compiled out in Release) aborts with a report
			// instead of waiting in the CRT's "Assertion failed" message box
			_set_error_mode(_OUT_TO_STDERR);
			signal(SIGABRT, [](int) { CrashpadGlue::DumpAndCrash(Crash::kCodeAbort); });
			std::set_terminate([] { CrashpadGlue::DumpAndCrash(Crash::kCodeTerminate); });
			_set_purecall_handler([] { CrashpadGlue::DumpAndCrash(Crash::kCodePureCall); });
			_set_invalid_parameter_handler([](const wchar_t*, const wchar_t*, const wchar_t*, unsigned, uintptr_t)
				{ CrashpadGlue::DumpAndCrash(Crash::kCodeInvalidParameter); });
			// room for Crashpad's exception filter when the main thread overflows its stack
			ULONG guarantee = 64 * 1024;
			::SetThreadStackGuarantee(&guarantee);
			// the crash warning of VinaText replaces the Windows Error Reporting dialog (fail-fast crashes included)
			::WerSetFlags(WER_FAULT_REPORTING_NO_UI);
		}

		std::wstring Arguments(bool includeMonitor)
		{
			const auto& s = AppSettingMgr;
			std::wstring args = L" --db " + Crash::QuoteArgument(g_database);
			args += L" --keep " + std::to_wstring(s.m_nCrashMaxReports);
			args += L" --days " + std::to_wstring(s.m_nCrashRetentionDays);
			args += L" --mb " + std::to_wstring(s.m_nCrashMaxStorageMB);
			const std::wstring logs = Log::Directory();
			if (!logs.empty() && Crash::IsSafeAbsolutePath(logs)) args += L" --logs " + Crash::QuoteArgument(logs);
			if (includeMonitor)
			{
				FILETIME created = {}, exited = {}, kernel = {}, user = {};
				::GetProcessTimes(::GetCurrentProcess(), &created, &exited, &kernel, &user);
				const unsigned long long t = (static_cast<unsigned long long>(created.dwHighDateTime) << 32) | created.dwLowDateTime;
				args = L" --monitor --pid " + std::to_wstring(::GetCurrentProcessId()) + L" --created " + std::to_wstring(t) + args;
				args += s.m_bCrashShowWarning ? L" --show 1" : L" --show 0";
			}
			return args;
		}

		// monitor: true hands the reporter an inheritable handle to this process (only that handle is inherited), so it
		// can watch this process even when it crashes before the reporter has started
		bool LaunchReporter(const std::wstring& arguments, bool monitor = false)
		{
			const std::wstring exe = (g_exeDirectory.empty() ? Crash::ModuleDirectory() : g_exeDirectory) + Crash::kReporterExe;
			if (::GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES)
			{
				Log::Write(Log::Level::Warning, Log::Component::Diagnostics, _T("The crash reporter (VinaTextCrashReporter.exe) is missing."));
				return false;
			}
			std::wstring cmd = Crash::QuoteArgument(exe) + arguments;
			HANDLE self = nullptr;
			std::vector<BYTE> attributeBuffer;
			LPPROC_THREAD_ATTRIBUTE_LIST attributes = nullptr;
			if (monitor && ::DuplicateHandle(::GetCurrentProcess(), ::GetCurrentProcess(), ::GetCurrentProcess(), &self,
				SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, TRUE, 0))
			{
				SIZE_T size = 0;
				::InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
				attributeBuffer.resize(size);
				attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attributeBuffer.data());
				if (::InitializeProcThreadAttributeList(attributes, 1, 0, &size)
					&& ::UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, &self, sizeof(self), nullptr, nullptr))
				{
					cmd += L" --handle " + std::to_wstring(reinterpret_cast<ULONG_PTR>(self));
				}
				else
				{
					attributes = nullptr;
				}
			}
			STARTUPINFOEXW si = {};
			si.StartupInfo.cb = sizeof(si);
			si.lpAttributeList = attributes;
			PROCESS_INFORMATION pi = {};
			const std::wstring dir = exe.substr(0, exe.find_last_of(L'\\'));
			const BOOL ok = ::CreateProcessW(exe.c_str(), &cmd[0], nullptr, nullptr, attributes != nullptr,
				CREATE_DEFAULT_ERROR_MODE | (attributes ? EXTENDED_STARTUPINFO_PRESENT : 0), nullptr, dir.c_str(), &si.StartupInfo, &pi);
			const DWORD error = ::GetLastError();
			if (attributes) ::DeleteProcThreadAttributeList(attributes);
			if (self) ::CloseHandle(self);
			if (!ok)
			{
				Log::Write(Log::Level::Warning, Log::Component::Diagnostics, _T("The crash reporter could not be started."), _T(""), error);
				return false;
			}
			::CloseHandle(pi.hThread);
			::CloseHandle(pi.hProcess);
			return true;
		}

		std::string ComponentOfFocus()
		{
			if (g_phase == "startup") return "Application Startup";
			if (g_phase == "shutdown") return "Application Shutdown";
			// a docking pane with the focus
			for (HWND h = ::GetFocus(); h; h = ::GetParent(h))
			{
				CWnd* w = CWnd::FromHandlePermanent(h);
				if (!w) continue;
				const char* cls = w->GetRuntimeClass()->m_lpszClassName;
				if (!strcmp(cls, "CFileExplorerWindow")) return "File Explorer";
				if (!strcmp(cls, "CMessageWindow")) return "Output Panel";
				if (!strcmp(cls, "CSearchAndReplaceWindow") || !strcmp(cls, "CSearchResultWindow")) return "Search";
				if (!strcmp(cls, "CBookmarkWindow")) return "Bookmarks";
				if (!strcmp(cls, "CPathResultWindow")) return "Path Results";
				if (w->IsKindOf(RUNTIME_CLASS(CMDIChildWnd))) break;
			}
			// the active document
			CMDIFrameWnd* frame = DYNAMIC_DOWNCAST(CMDIFrameWnd, AfxGetMainWnd());
			CMDIChildWnd* child = frame ? frame->MDIGetActive() : nullptr;
			CDocument* doc = child ? child->GetActiveDocument() : nullptr;
			if (!doc) return "Main Window";
			const char* cls = doc->GetRuntimeClass()->m_lpszClassName;
			if (!strcmp(cls, "CEditorDoc")) return "Text Editor";
			if (!strcmp(cls, "CTextCompareDoc")) return "Text Compare Viewer";
			if (!strcmp(cls, "CMarkdownDoc")) return "Markdown Preview Viewer";
			if (!strcmp(cls, "CPdfDoc")) return "PDF Viewer";
			if (!strcmp(cls, "COfficeDoc")) return "Office Document Viewer";
			if (!strcmp(cls, "CArchiveDoc")) return "Archive Viewer";
			if (!strcmp(cls, "CPromptStudioDoc")) return "Prompt Studio";
			if (!strcmp(cls, "CImageDoc")) return "Image Viewer";
			if (!strcmp(cls, "CMediaDoc")) return "Audio and Video Player";
			if (!strcmp(cls, "CHostDoc")) return "Terminal";
			return "Main Window";
		}

		void StartupCheck(std::wstring database, int64_t processStart, bool notify)
		{
			// uploads are off in the database settings as well (no URL is configured anyway)
			CrashpadGlue::DisableUploads(database);
			g_handlerOk = CrashpadGlue::WaitForHandler(5000);
			int unreviewed = 0;
			if (notify)
			{
				std::vector<CrashpadGlue::Report> reports;
				CrashpadGlue::ListReports(database, reports);
				Crash::ReviewStore store(database);
				store.Load();
				for (const auto& r : reports)
					if (r.created < processStart && store.Get(r.id) == Crash::Review::Unreviewed) ++unreviewed;
			}
			g_unreviewed = unreviewed;
			g_checkDone = 1;
		}

		__declspec(noinline) int Recurse(volatile int n) { volatile char pad[4096]; pad[0] = static_cast<char>(n); if (n < 0) return 0; return Recurse(n + 1) + pad[0]; }
		struct PureBase { PureBase() { Call(); } virtual ~PureBase() {} virtual void Pure() = 0; void Call() { Pure(); } };
		struct PureDerived : PureBase { void Pure() override {} };
		int* volatile g_null = nullptr;
		volatile int g_zero = 0;
	}

	void Start()
	{
		g_startTick = ::GetTickCount64();
		g_exeDirectory = Crash::ModuleDirectory();
		g_database = ResolveDatabase();
		if (!AppSettingMgr.m_bCrashCaptureEnabled)
		{
			Log::Write(Log::Level::Info, Log::Component::Diagnostics, _T("Crash capture is turned off in the settings."));
			return;
		}
		const std::wstring handler = g_exeDirectory + Crash::kHandlerExe;
		if (::GetFileAttributesW(handler.c_str()) == INVALID_FILE_ATTRIBUTES)
		{
			Log::Write(Log::Level::Warning, Log::Component::Diagnostics, _T("Crash capture is not available: crashpad_handler.exe is missing."));
			return;
		}
		if (g_database.empty() || !Crash::CreatePrivateDirectory(g_database))
		{
			Log::Write(Log::Level::Warning, Log::Component::Diagnostics, _T("Crash capture is not available: the crash report folder cannot be created."), _T(""), ::GetLastError());
			return;
		}
		const std::wstring exe = g_exeDirectory + Crash::kAppExe;
		CrashpadGlue::StartOptions o;
		o.handler = handler;
		o.database = g_database;
		o.annotations = {
			{ "prod", "VinaText" },
			{ "ver", Crash::ToUtf8(Crash::FileVersionOf(exe, true)) },
			{ "vt_build", Crash::ToUtf8(Crash::FileVersionOf(exe, false)) },
#ifdef _DEBUG
			{ "vt_config", "Debug" },
#else
			{ "vt_config", "Release" },
#endif
			{ "vt_commit", VINATEXT_SOURCE_REVISION },
#if defined(_M_X64)
			{ "vt_arch", "x64" },
#elif defined(_M_ARM64)
			{ "vt_arch", "ARM64" },
#else
			{ "vt_arch", "x86" },
#endif
		};
		// the database is pruned by VinaText's own retention settings (the reporter applies them)
		o.arguments = { "--no-periodic-tasks" };
		if (!CrashpadGlue::StartHandler(o))
		{
			Log::Write(Log::Level::Warning, Log::Component::Diagnostics, _T("Crash capture is not available: the crash handler could not be started."));
			return;
		}
		g_active = true;
		g_annotations = AppSettingMgr.m_bCrashIncludeAnnotations != FALSE;
		InstallFatalHandlers();
		SetPhase("startup");
		AddEvent("start");
		LaunchReporter(Arguments(true), true);
		Log::Writef(Log::Level::Info, Log::Component::Diagnostics, _T("Crash capture is on. Reports are stored in %s."), g_database.c_str());
	}

	bool IsActive() { return g_active; }

	void SetPhase(const char* phase)
	{
		if (!g_active || g_phase == phase) return;
		g_phase = phase;
		if (g_annotations) CrashpadGlue::SetAnnotation(CrashpadGlue::Slot::Phase, g_phase);
		if (strcmp(phase, "startup")) AddEvent(phase);
		const std::string component = ComponentOfFocus();
		if (component != g_component && g_annotations)
		{
			g_component = component;
			CrashpadGlue::SetAnnotation(CrashpadGlue::Slot::Component, g_component);
		}
	}

	void AddEvent(const char* event)
	{
		if (!g_active || !g_annotations || !event) return;
		char prefix[32];
		sprintf_s(prefix, "+%llus ", (::GetTickCount64() - g_startTick) / 1000);
		g_events.push_back(std::string(prefix) + event);
		while (g_events.size() > 24) g_events.pop_front();
		PublishEvents();
	}

	void StartupFinished()
	{
		g_readyTick = ::GetTickCount64();
		SetPhase("running");
		ThemeChanged();
	}

	void ThemeChanged()
	{
		// the crash reporter is another process: it reads the colors from a file in the crash report folder, also when
		// it shows a crash warning after VinaText has ended
		if (g_database.empty() || ::GetFileAttributesW(g_database.c_str()) == INVALID_FILE_ATTRIBUTES) return;
		const DialogPalette p = DialogPalette::Current();
		std::string text = "; the dialog colors of the VinaText theme for VinaTextCrashReporter.exe (written by VinaText)\r\nversion=1\r\n";
		text += std::string("themed=") + (p.highContrast ? "0" : "1") + "\r\n";
		text += std::string("language=") + Loc::CurrentLanguage() + "\r\n";
		text += std::string("dark=") + (p.dark && !p.highContrast ? "1" : "0") + "\r\n";
		auto add = [&](const char* key, COLORREF c)
		{
			char line[64];
			sprintf_s(line, "%s=%02X%02X%02X\r\n", key, GetRValue(c), GetGValue(c), GetBValue(c));
			text += line;
		};
		add("back", p.back);
		add("card", p.card);
		add("side", p.side);
		add("border", p.border);
		add("text", p.text);
		add("secondary", p.secondary);
		add("accent", p.accent);
		add("accentText", p.accentText);
		add("field", p.field);
		add("hover", p.hover);
		add("selection", p.selection);
		add("error", p.error);
		add("titleBack", THEME_COLOR(TitleBackground));
		add("titleText", THEME_COLOR(TitleForeground));
		add("titleBorder", THEME_COLOR(BorderActive));
		if (!Crash::WriteFileAtomically(g_database + L"\\" + Crash::kThemeFile, text)) return;

		// open crash reporter windows (the crash report list, a crash warning) take the new colors at once
		const std::wstring reporter = (g_exeDirectory.empty() ? Crash::ModuleDirectory() : g_exeDirectory) + Crash::kReporterExe;
		struct Find { const std::wstring* reporter; UINT message; } find = { &reporter, ::RegisterWindowMessageW(Crash::kThemeChangedMessage) };
		::EnumWindows([](HWND h, LPARAM l) -> BOOL
		{
			const Find& f = *reinterpret_cast<const Find*>(l);
			DWORD pid = 0;
			::GetWindowThreadProcessId(h, &pid);
			if (HANDLE process = ::OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid))
			{
				wchar_t path[MAX_PATH * 2] = {};
				DWORD size = _countof(path);
				if (::QueryFullProcessImageNameW(process, 0, path, &size) && _wcsicmp(path, f.reporter->c_str()) == 0)
				{
					::PostMessageW(h, f.message, 0, 0);
				}
				::CloseHandle(process);
			}
			return TRUE;
		}, reinterpret_cast<LPARAM>(&find));
	}

	void Tick()
	{
		if (g_readyTick == 0) return;
		if (g_active && g_annotations)
		{
			const std::string component = ComponentOfFocus();
			if (component != g_component)
			{
				g_component = component;
				CrashpadGlue::SetAnnotation(CrashpadGlue::Slot::Component, g_component);
				AddEvent(("view " + component).c_str());
			}
		}
		const ULONGLONG since = ::GetTickCount64() - g_readyTick;
		if (g_active && !g_checkStarted && since >= 3000)
		{
			g_checkStarted = true;
			FILETIME created = {}, exited = {}, kernel = {}, user = {};
			::GetProcessTimes(::GetCurrentProcess(), &created, &exited, &kernel, &user);
			const int64_t unix = static_cast<int64_t>(((static_cast<unsigned long long>(created.dwHighDateTime) << 32) | created.dwLowDateTime) / 10000000ull) - 11644473600ll;
			g_checkThread = std::thread(StartupCheck, g_database, unix, AppSettingMgr.m_bCrashNotifyUnreviewed != FALSE);
		}
		if (g_checkStarted && g_checkDone && !g_checkReported)
		{
			g_checkReported = true;
			if (g_checkThread.joinable()) g_checkThread.join();
			if (!g_handlerOk) Log::Write(Log::Level::Warning, Log::Component::Diagnostics, _T("The crash handler did not register this process; crashes are not captured."));
			const int n = g_unreviewed;
			if (n > 0)
			{
				Msg::Notify("Crash.Unreviewed", { Msg::Arg(L"count", static_cast<long long>(n)) }, Msg::Details(),
					[] { OpenManager(false); }, Loc::T("crash.review", L"Review"));
			}
		}
		if (!g_crashTestRunningDone && since >= 2000)
		{
			g_crashTestRunningDone = true;
			RunCrashTest("running");
		}
	}

	void Shutdown()
	{
		SetPhase("shutdown");
		if (g_checkThread.joinable()) g_checkThread.join();
	}

	void OpenManager(bool chooseToReport)
	{
		if (g_database.empty()) g_database = ResolveDatabase();
		if (!LaunchReporter(L" --manage" + std::wstring(chooseToReport ? L" --choose" : L"") + Arguments(false)))
			Msg::Show("Crash.Reporter.LaunchFailed");
	}

	void OpenFolder()
	{
		if (g_database.empty()) g_database = ResolveDatabase();
		if (g_database.empty() || !Crash::CreatePrivateDirectory(g_database))
		{
			Msg::Show("Crash.Folder.Unavailable");
			return;
		}
		::ShellExecuteW(nullptr, L"open", g_database.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
	}

	int DeleteAllReports()
	{
		if (g_database.empty()) g_database = ResolveDatabase();
		std::vector<CrashpadGlue::Report> reports;
		if (!CrashpadGlue::ListReports(g_database, reports)) return 0;
		int deleted = 0;
		Crash::ReviewStore store(g_database);
		store.Load();
		for (const auto& r : reports)
			if (CrashpadGlue::DeleteReport(g_database, r.id)) { ++deleted; store.Remove(r.id); }
		store.Save();
		CrashpadGlue::CleanDatabase(g_database);
		Log::Writef(Log::Level::Info, Log::Component::Diagnostics, _T("%d crash reports were deleted."), deleted);
		return deleted;
	}

	CString DatabaseDirectory()
	{
		if (g_database.empty()) g_database = ResolveDatabase();
		return CString(g_database.c_str());
	}

	void OpenBugReportPage()
	{
		::ShellExecuteW(nullptr, L"open", (std::wstring(Crash::kRepositoryUrl) + L"/issues/new").c_str(), nullptr, nullptr, SW_SHOWNORMAL);
	}

	void RunCrashTest(const char* when)
	{
		const std::wstring value = EnvironmentValue(L"VINATEXT_CRASH_TEST");
		if (value.empty()) return;
		const size_t at = value.find(L'@');
		const std::wstring kind = value.substr(0, at);
		const std::wstring phase = at == std::wstring::npos ? L"running" : value.substr(at + 1);
		if (Crash::ToUtf8(phase) != when) return;
		Log::Writef(Log::Level::Warning, Log::Component::Diagnostics, _T("Crash test: %s (%S)."), kind.c_str(), when);
		AddEvent("crash test");
		if (kind == L"access-violation") *g_null = 1;
		else if (kind == L"divide-by-zero") { volatile int x = 1 / g_zero; (void)x; }
		else if (kind == L"stack-overflow") Recurse(0);
		else if (kind == L"cpp-exception") throw std::runtime_error("crash test");
		else if (kind == L"abort") abort();
		else if (kind == L"terminate") std::terminate();
		else if (kind == L"purecall") { PureDerived d; }
		else if (kind == L"invalid-parameter") { char* p = nullptr; strcpy_s(p, 1, "x"); }
		else if (kind == L"assert") _wassert(L"crash test assertion", _CRT_WIDE(__FILE__), __LINE__);
		else if (kind == L"fail-fast") __fastfail(7);
		else if (kind == L"thread-access-violation") { std::thread t([] { *g_null = 2; }); t.join(); }
		else if (kind == L"illegal-instruction")
		{
			void* p = ::VirtualAlloc(nullptr, 4096, MEM_COMMIT, PAGE_EXECUTE_READWRITE);
			if (p) { static const unsigned char ud2[] = { 0x0F, 0x0B }; memcpy(p, ud2, 2); reinterpret_cast<void(*)()>(p)(); }
		}
		else if (kind == L"heap-corruption")
		{
			HANDLE heap = ::HeapCreate(0, 0, 0);
			::HeapSetInformation(heap, HeapEnableTerminationOnCorruption, nullptr, 0);
			char* p = static_cast<char*>(::HeapAlloc(heap, 0, 16));
			::HeapFree(heap, 0, p);
			::HeapFree(heap, 0, p);
		}
	}
}
