/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "ReleaseChecker.h"
#include "ReleaseCheckCore.h"
#include "AppSettings.h"
#include "Localization.h"
#include "Log.h"
#include "Messages.h"
#include <process.h>
#include <ctime>
#include <memory>
#include <set>
#include <vector>

namespace ReleaseChecker
{
	namespace
	{
		constexpr ULONGLONG kStartupDelayMs = 5000;     // after the main window is shown
		constexpr ULONGLONG kEvaluateEveryMs = 60000;   // a long session: is a check due again?
		constexpr ULONGLONG kSafetyCancelMs = 12000;    // the core ends a request at 10 s; this is a second guard
		constexpr DWORD kShutdownWaitMs = 3000;

		// one check: owned together by the UI thread and the worker; the worker writes result, then done
		struct Job
		{
			ReleaseCheck::Cancellation cancel;
			std::atomic<bool> done{ false };
			std::atomic<bool> manual{ false };
			ReleaseCheck::CheckResult result;
			std::wstring endpoint, userAgent;
			std::string current;
			bool allowLoopback = false;
			int64_t now = 0;
			ULONGLONG started = 0;
		};

		std::shared_ptr<Job> g_job;      // the running check (UI thread only)
		HANDLE g_thread = nullptr;
		ULONGLONG g_readyTick = 0, g_lastEvaluation = 0;
		bool g_shutdown = false, g_inDialog = false;
		bool g_hasPending = false;       // an automatic result waits for a moment that does not interrupt the user
		ReleaseCheck::ReleaseInfo g_pending;
		std::set<std::string> g_shown;   // versions shown in this session (Close: not again until the next start)
		HWND g_listener = nullptr;

		int64_t Now() { return static_cast<int64_t>(std::time(nullptr)); }
		int64_t ToTime(const CString& s) { return s.IsEmpty() ? 0 : _wtoi64(s); }
		CString FromTime(int64_t t) { CString s; if (t > 0) s.Format(L"%lld", t); return s; }
		std::string Narrow(const CString& s) { return Loc::Utf8(std::wstring(s.GetString())); }
		CString Wide(const std::string& s) { return CString(Loc::Wide(s).c_str()); }

		// the test switch: VINATEXT_RELEASE_CHECK_URL=off (no request at all: the other application tests) or a mock
		// server on 127.0.0.1 (tests/releasecheck/mockgithub.py); VINATEXT_RELEASE_CHECK_OPEN_LOG: the release page is
		// written to that file instead of opened in the browser. Without them: the GitHub API, the browser.
		CString Env(const wchar_t* name)
		{
			wchar_t value[1024] = {};
			const DWORD n = ::GetEnvironmentVariableW(name, value, _countof(value));
			return n > 0 && n < _countof(value) ? CString(value) : CString();
		}
		bool Disabled() { return Env(L"VINATEXT_RELEASE_CHECK_URL").CompareNoCase(L"off") == 0; }
		std::wstring Endpoint(bool& loopback)
		{
			const CString test = Env(L"VINATEXT_RELEASE_CHECK_URL");
			loopback = !test.IsEmpty();
			return loopback ? std::wstring(test.GetString()) : std::wstring(ReleaseCheck::kApiUrl);
		}

		ReleaseCheck::ScheduleState State()
		{
			ReleaseCheck::ScheduleState s;
			s.lastAttempt = ToTime(AppSettingMgr.m_strUpdateLastAttempt);
			s.lastSuccess = ToTime(AppSettingMgr.m_strUpdateLastSuccess);
			s.notBefore = ToTime(AppSettingMgr.m_strUpdateNotBefore);
			return s;
		}

		void Save() { AppSettingMgr.SaveSettingData(); }

		void NotifyListener()
		{
			if (g_listener && ::IsWindow(g_listener)) ::PostMessage(g_listener, ChangedMessage(), 0, 0);
		}

		CString DateText(int64_t t, bool withTime)
		{
			if (t <= 0) return CString();
			ULARGE_INTEGER u;
			u.QuadPart = (static_cast<ULONGLONG>(t) + 11644473600ULL) * 10000000ULL;
			FILETIME utc = { u.LowPart, u.HighPart }, local = {};
			SYSTEMTIME st = {};
			if (!::FileTimeToLocalFileTime(&utc, &local) || !::FileTimeToSystemTime(&local, &st)) return CString();
			wchar_t date[80] = {}, time[40] = {};
			::GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &st, L"d MMMM yyyy", date, _countof(date), nullptr);
			if (!withTime) return date;
			::GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &st, nullptr, time, _countof(time));
			return CString(date) + L" " + time;
		}

		unsigned __stdcall Worker(void* parameter)
		{
			// the worker owns its reference: the job stays valid even if the UI side has given up on it (shutdown)
			std::unique_ptr<std::shared_ptr<Job>> holder(static_cast<std::shared_ptr<Job>*>(parameter));
			std::shared_ptr<Job> job = *holder;
			holder.reset();
			::SetThreadDescription(::GetCurrentThread(), L"VinaText release check");
			::SetThreadPriority(::GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
			const ReleaseCheck::FetchResult fetched = ReleaseCheck::Fetch(job->endpoint, job->userAgent, job->cancel, ReleaseCheck::Limits(), job->allowLoopback, job->now);
			job->result = ReleaseCheck::Evaluate(fetched, job->current);   // the answer itself is not kept
			job->done.store(true);
			return 0;
		}

		void OpenReleasePage(const ReleaseCheck::ReleaseInfo& info)
		{
			// checked again here: only the release page of the official repository is ever opened
			if (!ReleaseCheck::IsOfficialReleaseUrl(info.url, info.tag))
			{
				Log::Write(Log::Level::Warning, Log::Component::Updates, L"The release page was not opened: its address is not the official release page.");
				return;
			}
			const CString url = Wide(info.url);
			const CString log = Env(L"VINATEXT_RELEASE_CHECK_OPEN_LOG");
			if (!log.IsEmpty())
			{
				FILE* f = nullptr;
				if (_wfopen_s(&f, log, L"a, ccs=UTF-8") == 0 && f) { fwprintf(f, L"%s\n", url.GetString()); fclose(f); }
			}
			else ::ShellExecuteW(AfxGetMainWnd() ? AfxGetMainWnd()->GetSafeHwnd() : nullptr, L"open", url, nullptr, nullptr, SW_SHOWNORMAL);
			Log::Write(Log::Level::Info, Log::Component::Updates, L"Release page opened: " + std::wstring(url.GetString()));
		}

		void ShowRelease(const ReleaseCheck::ReleaseInfo& info)
		{
			g_shown.insert(info.version);
			g_inDialog = true;
			const int answer = Msg::Show("Update.Available", { { L"current", CurrentVersion() }, { L"latest", Wide(info.version) }, { L"name", Wide(info.name) },
				{ L"date", DateText(info.published, false) }, { L"url", Wide(info.url) } });
			g_inDialog = false;
			if (g_shutdown) return;
			if (answer == IDYES) OpenReleasePage(info);
			else if (answer == IDNO)
			{
				AppSettingMgr.m_strUpdateSkippedVersion = Wide(info.version);
				Save();
				Log::Write(Log::Level::Info, Log::Component::Updates, L"Version " + Loc::Wide(info.version) + L" is skipped: automatic checks do not show it.");
				NotifyListener();
			}
		}

		void ShowFailure(const ReleaseCheck::CheckResult& r)
		{
			CString details;
			details.Format(L"%S", ReleaseCheck::ToString(r.fetch));
			if (r.http) details.AppendFormat(L", HTTP %d", r.http);
			if (r.win32) details.AppendFormat(L", WinHTTP error %lu", r.win32);
			if (r.fetch == ReleaseCheck::FetchStatus::Ok) details.AppendFormat(L", %S", ReleaseCheck::ToString(r.parse));
			const Msg::Details d(details);
			switch (r.fetch)
			{
			case ReleaseCheck::FetchStatus::Offline: Msg::Show("Update.Failed.Offline", {}, d); break;
			case ReleaseCheck::FetchStatus::Certificate: Msg::Show("Update.Failed.Certificate", {}, d); break;
			case ReleaseCheck::FetchStatus::RateLimited: Msg::Show("Update.Failed.RateLimited", { { L"time", DateText(r.notBefore, true) } }, d); break;
			case ReleaseCheck::FetchStatus::Ok:
			case ReleaseCheck::FetchStatus::TooLarge:
			case ReleaseCheck::FetchStatus::Redirect: Msg::Show("Update.Failed.Invalid", {}, d); break;
			default: Msg::Show("Update.Failed.Unavailable", {}, d); break;
			}
		}

		// a moment when a dialog interrupts nobody: VinaText in front, no other window or menu open, no input for 2 s.
		// With the mock server of the tests, "in front" is not asked: a test cannot bring a window to the front
		// (Windows refuses it to a background process); the rest is the same (UAT-RELEASE-001 checks the front).
		bool CanInterrupt()
		{
			CWnd* pMain = AfxGetMainWnd();
			if (!pMain || !pMain->IsWindowEnabled() || pMain->IsIconic()) return false;
			bool loopback = false;
			Endpoint(loopback);
			if (!loopback && ::GetForegroundWindow() != pMain->GetSafeHwnd()) return false;
			GUITHREADINFO gui = { sizeof(gui) };
			if (::GetGUIThreadInfo(::GetCurrentThreadId(), &gui) && (gui.flags & (GUI_INMENUMODE | GUI_INMOVESIZE | GUI_POPUPMENUMODE | GUI_SYSTEMMENUMODE))) return false;
			if (::GetCapture()) return false;
			LASTINPUTINFO input = { sizeof(input) };
			return !::GetLastInputInfo(&input) || ::GetTickCount() - input.dwTime >= 2000;
		}

		void Finish(const std::shared_ptr<Job>& job)
		{
			const ReleaseCheck::CheckResult& r = job->result;
			const bool manual = job->manual.load();
			const int64_t now = Now();
			if (r.fetch == ReleaseCheck::FetchStatus::RateLimited) AppSettingMgr.m_strUpdateNotBefore = FromTime(r.notBefore);
			if (r.outcome != ReleaseCheck::Outcome::Failed)
			{
				AppSettingMgr.m_strUpdateLastSuccess = FromTime(now);
				AppSettingMgr.m_strUpdateNotBefore.Empty();
			}
			Save();
			CString line;
			line.Format(L"Release check (%s): %S", manual ? L"manual" : L"automatic", r.outcome == ReleaseCheck::Outcome::NewerAvailable ? "a newer version is available"
				: r.outcome == ReleaseCheck::Outcome::UpToDate ? "up to date" : r.outcome == ReleaseCheck::Outcome::NoRelease ? "no release published" : "failed");
			if (r.outcome == ReleaseCheck::Outcome::NewerAvailable || r.outcome == ReleaseCheck::Outcome::UpToDate) line += L", latest " + Wide(r.release.tag);
			if (r.outcome == ReleaseCheck::Outcome::Failed)
			{
				line.AppendFormat(L" (%S", ReleaseCheck::ToString(r.fetch));
				if (r.http) line.AppendFormat(L", HTTP %d", r.http);
				if (r.win32) line.AppendFormat(L", error %lu", r.win32);
				if (r.fetch == ReleaseCheck::FetchStatus::Ok) line.AppendFormat(L", %S", ReleaseCheck::ToString(r.parse));
				line += L")";
			}
			line.AppendFormat(L", %llu ms.", ::GetTickCount64() - job->started);
			Log::Write(r.outcome == ReleaseCheck::Outcome::Failed && manual ? Log::Level::Warning : Log::Level::Info, Log::Component::Updates, std::wstring(line.GetString()));
			NotifyListener();
			if (g_shutdown) return;

			switch (r.outcome)
			{
			case ReleaseCheck::Outcome::NewerAvailable:
				if (manual) { g_hasPending = false; ShowRelease(r.release); }
				else if (Wide(r.release.version) != AppSettingMgr.m_strUpdateSkippedVersion && !g_shown.count(r.release.version))
				{
					g_pending = r.release;
					g_hasPending = true;   // shown by Tick when it interrupts nobody
				}
				break;
			case ReleaseCheck::Outcome::UpToDate:
			case ReleaseCheck::Outcome::NoRelease:
				if (manual) { g_inDialog = true; Msg::Show("Update.UpToDate", { { L"current", CurrentVersion() } }); g_inDialog = false; }
				break;
			case ReleaseCheck::Outcome::Failed:
				if (manual) { g_inDialog = true; ShowFailure(r); g_inDialog = false; }
				break;
			}
		}

		// false: no request was started
		bool Start(bool manual)
		{
			if (g_shutdown) return false;
			if (g_job)
			{
				if (manual) g_job->manual.store(true);   // the automatic check that runs becomes the one the user waits for
				return true;
			}
			const int64_t now = Now();
			if (Disabled() || (manual && ReleaseCheck::SecondsUntilDue(now, [] { ReleaseCheck::ScheduleState s = State(); s.lastAttempt = 0; return s; }()) > 0))
			{
				// no request: switched off for the tests, or GitHub asked to wait (a manual check respects it too)
				if (manual)
				{
					ReleaseCheck::CheckResult r;
					r.fetch = Disabled() ? ReleaseCheck::FetchStatus::BadEndpoint : ReleaseCheck::FetchStatus::RateLimited;
					r.notBefore = ToTime(AppSettingMgr.m_strUpdateNotBefore);
					Log::Write(Log::Level::Info, Log::Component::Updates, Disabled() ? L"Release check switched off (VINATEXT_RELEASE_CHECK_URL=off)." : L"Release check not sent: GitHub asked to wait.");
					g_inDialog = true;
					ShowFailure(r);
					g_inDialog = false;
				}
				return false;
			}
			auto job = std::make_shared<Job>();
			job->endpoint = Endpoint(job->allowLoopback);
			job->userAgent = L"VinaText/" + std::wstring(CurrentVersion().GetString()) + L" (release check)";   // no identifier of the user or computer
			job->current = Narrow(CurrentVersion());
			job->manual.store(manual);
			job->now = now;
			job->started = ::GetTickCount64();
			AppSettingMgr.m_strUpdateLastAttempt = FromTime(now);   // also when it fails: no request at each restart
			Save();
			auto* holder = new std::shared_ptr<Job>(job);
			const uintptr_t thread = _beginthreadex(nullptr, 0, Worker, holder, 0, nullptr);
			if (!thread)
			{
				delete holder;
				Log::Write(Log::Level::Warning, Log::Component::Updates, L"The release check could not start a thread.");
				return false;
			}
			g_job = job;
			g_thread = reinterpret_cast<HANDLE>(thread);
			if (manual) Msg::Status("Update.Checking");
			NotifyListener();
			return true;
		}
	}

	CString CurrentVersion()
	{
		static CString version;
		if (version.IsEmpty())
		{
			wchar_t exe[MAX_PATH] = {};
			::GetModuleFileNameW(nullptr, exe, MAX_PATH);
			DWORD dummy = 0;
			const DWORD size = ::GetFileVersionInfoSizeW(exe, &dummy);
			std::vector<BYTE> data(size);
			LPWSTR text = nullptr;
			UINT len = 0;
			if (size && ::GetFileVersionInfoW(exe, 0, size, data.data())
				&& ::VerQueryValueW(data.data(), L"\\StringFileInfo\\040904B0\\ProductVersion", reinterpret_cast<void**>(&text), &len) && text && len)
				version = text;
		}
		return version;
	}

	UINT ChangedMessage()
	{
		static const UINT message = ::RegisterWindowMessageW(L"VinaText.ReleaseCheck.Changed");
		return message;
	}

	void SetListener(HWND hWnd) { g_listener = hWnd; }
	bool IsChecking() { return g_job != nullptr; }
	CString SkippedVersion() { return AppSettingMgr.m_strUpdateSkippedVersion; }

	void ShowSkippedVersionAgain()
	{
		const CString version = AppSettingMgr.m_strUpdateSkippedVersion;
		if (version.IsEmpty()) return;
		AppSettingMgr.m_strUpdateSkippedVersion.Empty();
		Save();
		Msg::Notify("Update.Skipped.Reset", { { L"version", version } });
		NotifyListener();
	}

	CString Summary()
	{
		if (IsChecking()) return Loc::T("update.checking_for_updates", L"Checking for updates...");
		const int64_t last = ToTime(AppSettingMgr.m_strUpdateLastSuccess);
		if (last <= 0) return Loc::W("update.installed_not_checked", L"VinaText {1} is installed. Not checked yet.", std::wstring(CurrentVersion().GetString())).c_str();
		return Loc::W("update.installed_last_check", L"VinaText {1} is installed. Last successful check: {2}.", std::wstring(CurrentVersion().GetString()),
			std::wstring(DateText(last, true).GetString())).c_str();
	}

	void StartupFinished()
	{
		g_readyTick = ::GetTickCount64();
	}

	void CheckNow()
	{
		if (g_inDialog) return;
		Start(true);
	}

	void SettingsChanged()
	{
		if (!AppSettingMgr.m_bCheckForUpdates && g_job && !g_job->manual.load())
		{
			g_job->cancel.Cancel();
			Log::Write(Log::Level::Info, Log::Component::Updates, L"Automatic release checks were turned off: the running check is cancelled.");
		}
	}

	void Tick()
	{
		if (g_shutdown || g_readyTick == 0 || g_inDialog) return;   // g_inDialog: the timer also runs inside our own dialogs
		const ULONGLONG tick = ::GetTickCount64();
		if (g_job)
		{
			if (!g_job->done.load())
			{
				if (tick - g_job->started > kSafetyCancelMs) g_job->cancel.Cancel();
				return;
			}
			::WaitForSingleObject(g_thread, INFINITE);   // done: the worker has only its return left
			::CloseHandle(g_thread);
			g_thread = nullptr;
			std::shared_ptr<Job> job;
			job.swap(g_job);
			Finish(job);
			return;
		}
		if (g_hasPending && CanInterrupt())
		{
			g_hasPending = false;
			if (Wide(g_pending.version) != AppSettingMgr.m_strUpdateSkippedVersion && !g_shown.count(g_pending.version)) ShowRelease(g_pending);
			return;
		}
		if (tick - g_readyTick < kStartupDelayMs) return;
		if (g_lastEvaluation && tick - g_lastEvaluation < kEvaluateEveryMs) return;
		g_lastEvaluation = tick;
		if (!AppSettingMgr.m_bCheckForUpdates || Disabled()) return;
		if (ReleaseCheck::AutomaticCheckDue(Now(), State())) Start(false);
	}

	void Shutdown()
	{
		if (g_shutdown) return;
		g_shutdown = true;
		g_hasPending = false;
		g_listener = nullptr;
		if (g_job)
		{
			g_job->cancel.Cancel();   // closes the request: the worker returns at once
			const DWORD wait = ::WaitForSingleObject(g_thread, kShutdownWaitMs);
			if (wait == WAIT_OBJECT_0) ReleaseCheck::CloseSharedSession();
			else Log::Write(Log::Level::Warning, Log::Component::Updates, L"The release check did not end in time; it ends with the process.");
			::CloseHandle(g_thread);
			g_thread = nullptr;
			g_job.reset();   // the worker keeps its own reference while it runs
		}
		else ReleaseCheck::CloseSharedSession();
	}
}
