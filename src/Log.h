/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// Diagnostic log of the application: structured records (time, sequence, level, component, event, message, thread,
// error code), a bounded in-memory history for the Output panel and an asynchronous UTF-8 log file with rotation.
// Log::Write can be called from any thread; it never touches a window (the Output panel is told with one posted
// message and reads the new records itself). See doc/messages.md.

#include <atomic>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace Log
{
	enum class Level : int { Trace = 0, Debug = 1, Info = 2, Warning = 3, Error = 4, Critical = 5 };

	// components (one name per area of the application: filters and the log file use them)
	namespace Component
	{
		constexpr const wchar_t* Application = L"Application";
		constexpr const wchar_t* Editor = L"Text Editor";
		constexpr const wchar_t* Documents = L"Document Manager";
		constexpr const wchar_t* FileIO = L"File I/O";
		constexpr const wchar_t* Encoding = L"Encoding";
		constexpr const wchar_t* Search = L"Search";
		constexpr const wchar_t* Workspace = L"Workspace";
		constexpr const wchar_t* Explorer = L"File Explorer";
		constexpr const wchar_t* Syntax = L"Syntax Engine";
		constexpr const wchar_t* Image = L"Image Viewer";
		constexpr const wchar_t* Pdf = L"PDF Viewer";
		constexpr const wchar_t* Markdown = L"Markdown Preview";
		constexpr const wchar_t* Office = L"Office Viewer";
		constexpr const wchar_t* Archive = L"Archive Viewer";
		constexpr const wchar_t* Prompt = L"Prompt Studio";
		constexpr const wchar_t* Media = L"Media Player";
		constexpr const wchar_t* Settings = L"Settings";
		constexpr const wchar_t* Icons = L"Icon Manager";
		constexpr const wchar_t* Bookmarks = L"Bookmarks";
		constexpr const wchar_t* Backup = L"Backup";
		constexpr const wchar_t* Security = L"Security";
		constexpr const wchar_t* Tools = L"Tools";
		constexpr const wchar_t* Extensions = L"Extensions";
		constexpr const wchar_t* Performance = L"Performance";
		constexpr const wchar_t* Diagnostics = L"Diagnostics";
		constexpr const wchar_t* Updates = L"Release Check";
	}

	struct Record
	{
		unsigned long long seq = 0;     // ingestion order
		FILETIME utc = {};
		Level level = Level::Info;
		std::wstring component;
		std::wstring event;             // stable identifier (message id), may be empty
		std::wstring message;           // control characters other than line breaks and tabs removed
		DWORD thread = 0;
		long long code = 0;             // Win32 error / HRESULT, 0 none
	};

	struct Stats
	{
		unsigned long long total = 0;   // records written since start
		unsigned long long dropped = 0; // records not written to the file (queue overflow)
		unsigned long long counts[6] = {};
		size_t retained = 0;            // in memory
		bool fileFailing = false;
	};

	struct Config
	{
		Level minLevel = Level::Info;           // records below are discarded
		size_t historyRecords = 10000;
		bool fileEnabled = true;
		Level fileMinLevel = Level::Info;
		std::wstring directory;                 // empty: %AppData% folder of the application\logs
		unsigned long long maxFileBytes = 10ull * 1024 * 1024;
		int maxFiles = 5;
		int retentionDays = 30;
	};

	void Start(const Config& config);       // UI thread, at start-up
	void Configure(const Config& config);   // settings changed
	void Shutdown();                        // flushes and stops the file writer

	void Write(Level level, const wchar_t* component, const std::wstring& message, const wchar_t* event = nullptr, long long code = 0);
	inline void Write(Level level, const wchar_t* component, const wchar_t* message, const wchar_t* event = nullptr, long long code = 0) { Write(level, component, std::wstring(message ? message : L""), event, code); }
	inline void Write(Level level, const wchar_t* component, const CString& message, const wchar_t* event = nullptr, long long code = 0) { Write(level, component, std::wstring(static_cast<LPCWSTR>(message)), event, code); }
	void Writef(Level level, const wchar_t* component, const wchar_t* format, ...);
	inline void Trace(const wchar_t* c, const std::wstring& m) { Write(Level::Trace, c, m); }
	inline void Debug(const wchar_t* c, const std::wstring& m) { Write(Level::Debug, c, m); }
	inline void Info(const wchar_t* c, const std::wstring& m) { Write(Level::Info, c, m); }
	inline void Warning(const wchar_t* c, const std::wstring& m) { Write(Level::Warning, c, m); }
	inline void Error(const wchar_t* c, const std::wstring& m, long long code = 0) { Write(Level::Error, c, m, nullptr, code); }
	bool IsEnabled(Level level);

	// Output panel: one posted message (coalesced) when new records exist; the panel reads them with Read
	void SetListener(HWND hWnd, UINT message);
	void ListenerDone();                                   // the panel has read: the next record posts again
	size_t Read(unsigned long long afterSeq, std::vector<Record>& out, size_t maxRecords = 100000);
	Stats GetStats();

	std::wstring Directory();
	void Flush();
	void DeleteFiles();                                    // persistent log files (after a confirmation)

	const wchar_t* LevelName(Level level);                 // "Information", "Warning", ...
	const wchar_t* LevelTag(Level level);                  // "INFO", "WARN", ...
	std::wstring FormatLocalTime(const FILETIME& utc, bool bDate);
	std::wstring FormatRecord(const Record& r, bool bUtc);  // one line of the log file / of a copy
}
