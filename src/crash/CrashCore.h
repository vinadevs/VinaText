/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// Crash reporting core shared by VinaText.exe and VinaTextCrashReporter.exe: no MFC, no Crashpad headers, no UI.
// - where reports are stored (installed and portable layouts)
// - reading the facts of a Crashpad minidump (exception, faulting module, system, annotations) without dbghelp
// - the public diagnostic summary (text, versioned JSON, GitHub issue title, body and URL) built only from approved
//   fields and sanitized again before it leaves the computer
// - local review states (kept beside the Crashpad database, never inside it), retention, signatures, restart command
// See doc/crash_reporting.md.

#include <windows.h>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace Crash
{
	// official repository (README, About dialog, Help menu)
	constexpr const wchar_t* kRepositoryUrl = L"https://github.com/vinadevs/VinaText";
	constexpr const wchar_t* kIssueTemplate = L"crash_report.yml";
	constexpr const wchar_t* kReporterExe = L"VinaTextCrashReporter.exe";
	constexpr const wchar_t* kHandlerExe = L"crashpad_handler.exe";
	constexpr const wchar_t* kAppExe = L"VinaText.exe";
	constexpr const wchar_t* kReviewFile = L"review-state.json";
	// the dialog colors of VinaText's current theme for the crash reporter (written by VinaText, read by the reporter),
	// and the message VinaText posts to open reporter windows when they change
	constexpr const wchar_t* kThemeFile = L"reporter-theme.ini";
	constexpr const wchar_t* kThemeChangedMessage = L"VinaText.CrashReporterThemeChanged";

	// exception codes used by VinaText's own fatal-error handlers (Crashpad DumpAndCrash), "VT" in the middle bytes
	constexpr DWORD kCodeAbort = 0xE0564101;
	constexpr DWORD kCodeTerminate = 0xE0564102;
	constexpr DWORD kCodePureCall = 0xE0564103;
	constexpr DWORD kCodeInvalidParameter = 0xE0564104;
	constexpr DWORD kCodeCppException = 0xE06D7363;

	// ---------------------------------------------------------------------------------------------------------------
	// paths

	std::wstring ModuleDirectory(HMODULE module = nullptr);    // with a trailing backslash
	// portable: <exe>\AppData\CrashReports when <exe>\AppData exists and is writable; otherwise
	// <localAppData>\VinaText\CrashReports. localAppData empty: %LOCALAPPDATA% (SHGetKnownFolderPath)
	std::wstring ResolveDatabaseDirectory(const std::wstring& exeDirectory, const std::wstring& localAppData, bool* portable);
	bool IsDirectoryWritable(const std::wstring& directory);
	// creates the folder (and parents); a folder created here gets an access list for the current user and SYSTEM only
	bool CreatePrivateDirectory(const std::wstring& directory);
	bool IsSafeAbsolutePath(const std::wstring& path);         // absolute, no quotes, no control characters, no "..\"
	std::wstring QuoteArgument(const std::wstring& argument);  // CommandLineToArgvW rules
	// "<dir>\VinaText.exe" [/safeMode]; empty when the folder is not safe
	std::wstring BuildRestartCommandLine(const std::wstring& exeDirectory, bool safeMode);

	// ---------------------------------------------------------------------------------------------------------------
	// minidump

	struct ModuleInfo
	{
		std::wstring name;              // file name only (never the folder: it can contain the user name)
		uint64_t base = 0;
		uint32_t size = 0;
		uint32_t timeDateStamp = 0;
		std::wstring version;           // file version from VS_FIXEDFILEINFO, empty if none
	};

	struct MinidumpInfo
	{
		bool valid = false;
		std::wstring error;             // why it is not valid
		uint32_t timeDateStamp = 0;     // when the dump was written (UTC, seconds since 1970)

		bool hasException = false;
		uint32_t exceptionCode = 0;
		uint32_t exceptionFlags = 0;
		uint64_t exceptionAddress = 0;
		uint32_t exceptionThread = 0;
		std::vector<uint64_t> exceptionParameters;

		bool hasSystem = false;
		uint16_t processorArchitecture = 0;   // PROCESSOR_ARCHITECTURE_*
		uint32_t osMajor = 0, osMinor = 0, osBuild = 0;
		uint8_t productType = 0;

		bool hasProcess = false;
		uint32_t processId = 0;
		uint32_t processCreateTime = 0;       // UTC, seconds since 1970

		std::vector<ModuleInfo> modules;
		std::map<std::string, std::string> annotations;  // Crashpad simple annotations and string annotation objects

		const ModuleInfo* ModuleAt(uint64_t address) const;
	};

	MinidumpInfo ParseMinidump(const uint8_t* data, size_t size);
	MinidumpInfo ParseMinidumpFile(const std::wstring& path);

	// ---------------------------------------------------------------------------------------------------------------
	// public summary: only these fields ever leave the computer, and only after the user saw them

	enum class DumpStatus { Valid, Missing, Invalid };

	struct Summary
	{
		std::wstring reportId;          // Crashpad report UUID, empty when no report exists
		DumpStatus dumpStatus = DumpStatus::Missing;
		std::wstring dumpProblem;       // why there is no usable dump
		std::wstring application = L"VinaText";
		std::wstring version;           // product version
		std::wstring build;             // file version
		std::wstring configuration;     // Release / Debug
		std::wstring commit;            // source revision
		std::wstring architecture;      // x64
		std::wstring windows;           // "Windows 11 (10.0 build 26100)"
		std::wstring crashTime;         // ISO 8601 UTC
		std::wstring exceptionCode;     // 0xC0000005
		std::wstring category;          // Access violation
		std::wstring detail;            // "reading address" style detail, never the address itself
		std::wstring faultModule;       // file name
		std::wstring faultModuleVersion;
		std::wstring faultOffset;       // 0x1A2B3 (module relative)
		std::wstring uptime;            // "2 min 5 s"
		std::wstring component;         // part of VinaText in use
		std::wstring phase;             // startup / running / shutdown
		std::vector<std::wstring> events;  // recent high-level events
		std::wstring signature;         // stable identifier of similar crashes
	};

	std::wstring ExceptionCategory(uint32_t code);
	std::wstring WindowsName(uint32_t major, uint32_t minor, uint32_t build, uint8_t productType);
	std::wstring FormatUptime(int64_t seconds);
	std::wstring FormatUtc(int64_t unixSeconds);   // 2026-12-11T09:30:00Z
	std::wstring Signature(const std::wstring& version, const std::wstring& code, const std::wstring& module, const std::wstring& offset);
	bool IsCrashExitCode(DWORD exitCode);           // a process that ended this way stopped because of a fatal error

	// facts of a dump (reportId empty when there is none)
	Summary BuildSummary(const MinidumpInfo& dump, const std::wstring& reportId);
	// no dump: what the monitor knows (exit code, version of the executable)
	Summary BuildSummaryWithoutDump(DWORD exitCode, const std::wstring& version, const std::wstring& problem);

	std::wstring SummaryText(const Summary& s);          // crash-report.txt, also the clipboard text
	std::string SummaryJson(const Summary& s);           // crash-report.json, UTF-8, schema below
	constexpr const char* kJsonSchema = "https://github.com/vinadevs/VinaText/crash-report/v1";

	std::wstring IssueTitle(const Summary& s);
	std::wstring IssueBody(const Summary& s, const std::wstring& extraLog);
	// the new-issue page with the crash form prefilled; the body is shortened so the URL stays below maxUrl
	std::wstring IssueUrl(const Summary& s, const std::wstring& extraLog, size_t maxUrl = 7500, bool* shortened = nullptr);
	std::wstring IssueSearchUrl(const Summary& s);
	std::string UrlEncode(const std::string& utf8);

	// ---------------------------------------------------------------------------------------------------------------
	// sanitizer: removes what could identify the user from free text (user and computer names, folders of the user,
	// any absolute path, e-mail addresses, long secrets, IP addresses)

	struct SanitizeContext
	{
		std::vector<std::wstring> secrets;   // literal values to remove (user name, computer name, profile folder)
		static SanitizeContext FromSystem();
	};
	std::wstring Sanitize(const std::wstring& text, const SanitizeContext& context);
	// last lines of the newest VinaText log file, sanitized (empty when there is none)
	std::wstring RecentLogLines(const std::wstring& logDirectory, size_t maxLines, const SanitizeContext& context);

	// ---------------------------------------------------------------------------------------------------------------
	// review states (local only; Crashpad's own upload state is never used: uploads are disabled)

	enum class Review { Unreviewed, Reviewed, PageOpened, MarkedReported };
	const wchar_t* ReviewName(Review r);
	bool CanTransition(Review from, Review to);   // forward only; Unreviewed -> anything, MarkedReported is final

	class ReviewStore
	{
	public:
		explicit ReviewStore(const std::wstring& databaseDirectory);
		bool Load();
		bool Save() const;                    // written to a temporary file and moved in place
		Review Get(const std::wstring& id) const;
		bool Set(const std::wstring& id, Review r);   // false when the transition is not allowed
		void Remove(const std::wstring& id);
		void Retain(const std::vector<std::wstring>& existing);   // forget reports that no longer exist
		size_t Size() const { return m_states.size(); }
	private:
		std::wstring m_path;
		std::map<std::wstring, Review> m_states;
	};

	// ---------------------------------------------------------------------------------------------------------------
	// retention

	struct StoredReport
	{
		std::wstring id;
		int64_t created = 0;      // unix seconds
		uint64_t bytes = 0;
	};
	struct RetentionPolicy
	{
		int maxReports = 20;
		int maxDays = 30;
		uint64_t maxBytes = 200ull * 1024 * 1024;
	};
	// reports to delete, oldest first; the newest report and the protected ones are always kept
	std::vector<std::wstring> SelectForDeletion(std::vector<StoredReport> reports, int64_t now, const RetentionPolicy& policy,
		const std::vector<std::wstring>& protectedIds);

	// ---------------------------------------------------------------------------------------------------------------
	// helpers

	bool IsUuid(const std::wstring& text);
	std::string ToUtf8(const std::wstring& text);
	std::wstring FromUtf8(const std::string& text);
	std::wstring Hex(uint64_t value, int digits = 0);
	std::wstring FileVersionOf(const std::wstring& path, bool product);   // "2.0" / "2.0.0.0"
	bool WriteFileAtomically(const std::wstring& path, const std::string& bytes);
}
