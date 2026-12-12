/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// Test-only crash process (never shipped): starts Crashpad exactly like VinaText does and fails in the requested way.
// usage: crash_probe.exe <crashpad_handler.exe> <database folder> <kind> [startup-annotation-phase]
// kinds: none, access-violation, illegal-instruction, divide-by-zero, stack-overflow, cpp-exception, abort, terminate,
//        purecall, invalid-parameter, assert, heap-corruption, fail-fast, thread-access-violation, exit-ok
// Built and run by tests/crash/run.py.
#include <windows.h>
#include <cassert>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <stdexcept>
#include <string>
#include <thread>

#include "../../src/crash/CrashCore.h"
#include "../../src/crash/CrashpadGlue.h"

namespace
{
	void InstallFatalHandlers()
	{
		// the same set VinaText installs (src/CrashReporting.cpp)
		_set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
		signal(SIGABRT, [](int) { CrashpadGlue::DumpAndCrash(Crash::kCodeAbort); });
		std::set_terminate([] { CrashpadGlue::DumpAndCrash(Crash::kCodeTerminate); });
		_set_purecall_handler([] { CrashpadGlue::DumpAndCrash(Crash::kCodePureCall); });
		_set_invalid_parameter_handler([](const wchar_t*, const wchar_t*, const wchar_t*, unsigned, uintptr_t) { CrashpadGlue::DumpAndCrash(Crash::kCodeInvalidParameter); });
		ULONG guarantee = 64 * 1024;
		::SetThreadStackGuarantee(&guarantee);
	}

	volatile int g_zero = 0;
	int* volatile g_null = nullptr;

	__declspec(noinline) int Recurse(volatile int n) { volatile char pad[4096]; pad[0] = static_cast<char>(n); if (n < 0) return 0; return Recurse(n + 1) + pad[0]; }

	struct Base
	{
		Base() { CallPure(); }
		virtual ~Base() {}
		virtual void Pure() = 0;
		void CallPure() { Pure(); }
	};
	struct Derived : Base { void Pure() override {} };

	void Fail(const std::wstring& kind)
	{
		if (kind == L"access-violation") *g_null = 1;
		else if (kind == L"illegal-instruction") { unsigned char ud2[] = { 0x0F, 0x0B }; void* p = ::VirtualAlloc(nullptr, 4096, MEM_COMMIT, PAGE_EXECUTE_READWRITE); memcpy(p, ud2, 2); reinterpret_cast<void(*)()>(p)(); }
		else if (kind == L"divide-by-zero") { volatile int x = 1 / g_zero; (void)x; }
		else if (kind == L"stack-overflow") Recurse(0);
		else if (kind == L"cpp-exception") throw std::runtime_error("crash test");
		else if (kind == L"abort") abort();
		else if (kind == L"terminate") std::terminate();
		else if (kind == L"purecall") { Derived d; }
		else if (kind == L"invalid-parameter") { char* p = nullptr; printf(p); fflush(stdout); strcpy_s(p, 1, "x"); }
		else if (kind == L"assert") _wassert(L"crash test assertion", _CRT_WIDE(__FILE__), __LINE__);
		else if (kind == L"heap-corruption") { HANDLE heap = ::HeapCreate(0, 0, 0); ULONG lfh = 2; ::HeapSetInformation(heap, HeapEnableTerminationOnCorruption, nullptr, 0); char* p = static_cast<char*>(::HeapAlloc(heap, 0, 16)); ::HeapFree(heap, 0, p); ::HeapFree(heap, 0, p); (void)lfh; ::HeapDestroy(heap); }
		else if (kind == L"fail-fast") __fastfail(7);
		else if (kind == L"thread-access-violation") { std::thread t([] { *g_null = 2; }); t.join(); }
		else if (kind == L"exit-ok") ExitProcess(0);
	}
}

int wmain(int argc, wchar_t** argv)
{
	// inspection modes for the tests: list a database, print the facts of a dump as JSON
	if (argc == 3 && std::wstring(argv[1]) == L"--list")
	{
		std::vector<CrashpadGlue::Report> reports;
		std::wstring error;
		const bool ok = CrashpadGlue::ListReports(argv[2], reports, &error);
		for (const auto& r : reports) wprintf(L"%s\t%lld\t%llu\t%d\t%s\n", r.id.c_str(), r.created, r.bytes, r.pending ? 1 : 0, r.dumpPath.c_str());
		return ok ? 0 : 1;
	}
	if (argc == 3 && std::wstring(argv[1]) == L"--summary")
	{
		const Crash::MinidumpInfo info = Crash::ParseMinidumpFile(argv[2]);
		Crash::Summary s = Crash::BuildSummary(info, L"");
		printf("%s", Crash::SummaryJson(s).c_str());
		printf("pid=%u created=%u modules=%zu\n", info.processId, info.processCreateTime, info.modules.size());
		for (const auto& a : info.annotations) printf("annotation %s=%s\n", a.first.c_str(), a.second.c_str());
		return info.valid ? 0 : 1;
	}
	if (argc < 4) { fwprintf(stderr, L"usage: crash_probe <handler> <db> <kind>\n"); return 2; }
	CrashpadGlue::StartOptions o;
	o.handler = argv[1];
	o.database = argv[2];
	o.annotations = { { "prod", "VinaText" }, { "ver", "0.0-test" }, { "vt_build", "0.0.0.0" }, { "vt_config", "Test" }, { "vt_commit", "test" }, { "vt_arch", "x64" } };
	o.arguments = { "--no-periodic-tasks" };
	if (!Crash::CreatePrivateDirectory(o.database)) { fwprintf(stderr, L"cannot create database\n"); return 3; }
	if (!CrashpadGlue::StartHandler(o)) { fwprintf(stderr, L"StartHandler failed\n"); return 4; }
	InstallFatalHandlers();
	CrashpadGlue::SetAnnotation(CrashpadGlue::Slot::Phase, "running");
	CrashpadGlue::SetAnnotation(CrashpadGlue::Slot::Component, "Crash Probe");
	CrashpadGlue::SetAnnotation(CrashpadGlue::Slot::Events, "start;probe " + Crash::ToUtf8(argv[3]));
	const bool ready = CrashpadGlue::WaitForHandler(15000);
	wprintf(L"handler=%d pid=%lu\n", ready ? 1 : 0, ::GetCurrentProcessId());
	fflush(stdout);
	Fail(argv[3]);
	return 0;
}
