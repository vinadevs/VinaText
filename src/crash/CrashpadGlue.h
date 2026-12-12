/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// The only code that includes Crashpad headers (they need the newest C++ standard; CrashpadGlue.cpp is compiled with
// /std:c++latest, everything else of VinaText stays C++14). Official client and database APIs only: the database
// folder's internals are never touched directly.

#include <windows.h>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace CrashpadGlue
{
	struct StartOptions
	{
		std::wstring handler;                              // trusted, application-relative crashpad_handler.exe
		std::wstring database;
		std::map<std::string, std::string> annotations;    // process annotations (version, build, ...)
		std::vector<std::string> arguments;                // extra handler arguments
	};

	// starts crashpad_handler.exe in the background (asynchronous: no wait at start-up) and installs Crashpad's
	// unhandled-exception filter; no upload URL is ever given
	bool StartHandler(const StartOptions& options);
	bool IsStarted();
	// result of the background start: true when the handler runs and this process is registered
	bool WaitForHandler(unsigned milliseconds);

	// dynamic annotations (captured in the dump of this process); call from one thread
	enum class Slot { Component, Phase, Events };
	void SetAnnotation(Slot slot, const std::string& value);

	// writes a dump with this exception code through the handler and ends the process (fatal-error handlers)
	[[noreturn]] void DumpAndCrash(DWORD code);

	struct Report
	{
		std::wstring id;          // UUID
		std::wstring dumpPath;
		int64_t created = 0;      // unix seconds
		uint64_t bytes = 0;
		bool pending = false;     // finished but never "uploaded" (always the case: uploads are disabled)
	};
	// completed and pending reports (reports still being written are not listed: Crashpad keeps them apart)
	bool ListReports(const std::wstring& database, std::vector<Report>& reports, std::wstring* error = nullptr);
	bool DeleteReport(const std::wstring& database, const std::wstring& id);
	bool DisableUploads(const std::wstring& database);   // creates the database when needed
	int CleanDatabase(const std::wstring& database);     // removes files of reports that were never finished
}
