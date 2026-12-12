/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// compiled with /std:c++latest and without the precompiled header (see CrashpadGlue.h)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "client/annotation.h"
#include "client/annotation_list.h"
#include "client/crash_report_database.h"
#include "client/crashpad_client.h"
#include "client/settings.h"
#include "util/misc/uuid.h"

#include "CrashpadGlue.h"

#include <memory>

namespace CrashpadGlue
{
	namespace
	{
		crashpad::CrashpadClient& Client()
		{
			static crashpad::CrashpadClient client;
			return client;
		}
		bool g_started = false;

		crashpad::StringAnnotation<64>& ComponentAnnotation() { static crashpad::StringAnnotation<64> a("vt_component"); return a; }
		crashpad::StringAnnotation<16>& PhaseAnnotation() { static crashpad::StringAnnotation<16> a("vt_phase"); return a; }
		crashpad::StringAnnotation<1024>& EventsAnnotation() { static crashpad::StringAnnotation<1024> a("vt_events"); return a; }

		std::unique_ptr<crashpad::CrashReportDatabase> Open(const std::wstring& database, bool create)
		{
			const base::FilePath path(database);
			return create ? crashpad::CrashReportDatabase::Initialize(path) : crashpad::CrashReportDatabase::InitializeWithoutCreating(path);
		}

		bool ParseUuid(const std::wstring& id, crashpad::UUID* uuid)
		{
			return uuid->InitializeFromString(std::wstring_view(id));
		}
	}

	bool StartHandler(const StartOptions& options)
	{
		if (g_started) return true;
		// the annotations must be registered before the first dynamic value is set
		crashpad::AnnotationList::Register();
		ComponentAnnotation();
		PhaseAnnotation();
		EventsAnnotation();
		g_started = Client().StartHandler(base::FilePath(options.handler), base::FilePath(options.database), base::FilePath(),
			std::string() /* no upload URL: reports never leave the computer */, options.annotations, options.arguments,
			false /* restartable */, true /* asynchronous_start */);
		return g_started;
	}

	bool IsStarted() { return g_started; }

	bool WaitForHandler(unsigned milliseconds)
	{
		return g_started && Client().WaitForHandlerStart(milliseconds);
	}

	void SetAnnotation(Slot slot, const std::string& value)
	{
		switch (slot)
		{
		case Slot::Component: ComponentAnnotation().Set(std::string_view(value)); break;
		case Slot::Phase: PhaseAnnotation().Set(std::string_view(value)); break;
		case Slot::Events: EventsAnnotation().Set(std::string_view(value)); break;
		}
	}

	void DumpAndCrash(DWORD code)
	{
		// the context of this thread, with a non-continuable exception record of VinaText's own code
		static CONTEXT context;
		static EXCEPTION_RECORD record;
		::RtlCaptureContext(&context);
		record = {};
		record.ExceptionCode = code;
		record.ExceptionFlags = EXCEPTION_NONCONTINUABLE;
#if defined(_M_X64)
		record.ExceptionAddress = reinterpret_cast<void*>(context.Rip);
#elif defined(_M_ARM64)
		record.ExceptionAddress = reinterpret_cast<void*>(context.Pc);
#endif
		EXCEPTION_POINTERS pointers = { &record, &context };
		if (g_started) crashpad::CrashpadClient::DumpAndCrash(&pointers);
		::TerminateProcess(::GetCurrentProcess(), code);
		for (;;) ::Sleep(INFINITE);
	}

	bool ListReports(const std::wstring& database, std::vector<Report>& reports, std::wstring* error)
	{
		reports.clear();
		auto db = Open(database, false);
		if (!db)
		{
			if (error) *error = L"The crash report database cannot be opened.";
			return false;
		}
		std::vector<crashpad::CrashReportDatabase::Report> completed, pending;
		const bool okCompleted = db->GetCompletedReports(&completed) == crashpad::CrashReportDatabase::kNoError;
		const bool okPending = db->GetPendingReports(&pending) == crashpad::CrashReportDatabase::kNoError;
		auto add = [&](const crashpad::CrashReportDatabase::Report& r, bool isPending)
		{
			Report out;
			out.id = r.uuid.ToWString();
			out.dumpPath = r.file_path.value();
			out.created = static_cast<int64_t>(r.creation_time);
			out.pending = isPending;
			WIN32_FILE_ATTRIBUTE_DATA fa = {};
			if (::GetFileAttributesExW(out.dumpPath.c_str(), GetFileExInfoStandard, &fa))
				out.bytes = (static_cast<uint64_t>(fa.nFileSizeHigh) << 32) | fa.nFileSizeLow;
			reports.push_back(out);
		};
		for (const auto& r : pending) add(r, true);
		for (const auto& r : completed) add(r, false);
		if (!okCompleted || !okPending)
		{
			if (error) *error = L"Some crash reports could not be read.";
			return !reports.empty();
		}
		return true;
	}

	bool DeleteReport(const std::wstring& database, const std::wstring& id)
	{
		crashpad::UUID uuid;
		if (!ParseUuid(id, &uuid)) return false;
		auto db = Open(database, false);
		return db && db->DeleteReport(uuid) == crashpad::CrashReportDatabase::kNoError;
	}

	bool DisableUploads(const std::wstring& database)
	{
		auto db = Open(database, true);
		if (!db) return false;
		crashpad::Settings* settings = db->GetSettings();
		return settings && settings->SetUploadsEnabled(false);
	}

	int CleanDatabase(const std::wstring& database)
	{
		auto db = Open(database, false);
		return db ? db->CleanDatabase(24 * 60 * 60) : 0;
	}
}
