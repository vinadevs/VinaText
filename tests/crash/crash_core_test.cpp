/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// Unit tests of the crash reporting core (src/crash/CrashCore.cpp). Deterministic fixtures only: the minidump is built
// in memory, the sensitive values are synthetic. Built and run by tests/crash/run.py.
#include <windows.h>
#include <dbghelp.h>
#include <shellapi.h>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#include "../../src/crash/CrashCore.h"

#pragma comment(lib, "shell32.lib")

static int g_failures = 0, g_checks = 0;
#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failures; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_EQ(a, b) do { ++g_checks; if (!((a) == (b))) { ++g_failures; printf("FAIL %s:%d  %s == %s\n", __FILE__, __LINE__, #a, #b); } } while (0)

using namespace Crash;

// ---------------------------------------------------------------------------------------------------------------------
// minidump fixture

struct Builder
{
	std::vector<uint8_t> bytes;
	uint32_t Here() const { return static_cast<uint32_t>(bytes.size()); }
	template <typename T> uint32_t Put(const T& v) { const uint32_t at = Here(); const uint8_t* p = reinterpret_cast<const uint8_t*>(&v); bytes.insert(bytes.end(), p, p + sizeof(T)); return at; }
	void PutAt(uint32_t at, const void* p, size_t n) { memcpy(&bytes[at], p, n); }
	void Align() { while (bytes.size() % 4) bytes.push_back(0); }
	uint32_t Utf8(const std::string& s) { Align(); const uint32_t at = Put(static_cast<uint32_t>(s.size())); bytes.insert(bytes.end(), s.begin(), s.end()); bytes.push_back(0); return at; }
	uint32_t Utf16(const std::wstring& s) { Align(); const uint32_t at = Put(static_cast<uint32_t>(s.size() * 2)); const uint8_t* p = reinterpret_cast<const uint8_t*>(s.c_str()); bytes.insert(bytes.end(), p, p + s.size() * 2 + 2); return at; }
};

constexpr uint64_t kBase = 0x7FF600000000ull;
constexpr uint32_t kCreate = 1796950000;   // fixed times: deterministic output

std::vector<uint8_t> MakeDump(uint32_t code, uint64_t address, const std::vector<uint64_t>& params, bool withAnnotations = true)
{
	Builder b;
	MINIDUMP_HEADER h = {};
	h.Signature = MINIDUMP_SIGNATURE;
	h.Version = MINIDUMP_VERSION;
	h.NumberOfStreams = 5;
	h.TimeDateStamp = kCreate + 125;
	h.StreamDirectoryRva = sizeof(MINIDUMP_HEADER);
	b.Put(h);
	const uint32_t dirAt = b.Here();
	for (int i = 0; i < 5; ++i) b.Put(MINIDUMP_DIRECTORY{});
	std::vector<MINIDUMP_DIRECTORY> dirs;

	MINIDUMP_EXCEPTION_STREAM ex = {};
	ex.ThreadId = 42;
	ex.ExceptionRecord.ExceptionCode = code;
	ex.ExceptionRecord.ExceptionAddress = address;
	ex.ExceptionRecord.NumberParameters = static_cast<ULONG32>(params.size());
	for (size_t i = 0; i < params.size(); ++i) ex.ExceptionRecord.ExceptionInformation[i] = params[i];
	b.Align();
	dirs.push_back({ ExceptionStream, { sizeof(ex), b.Put(ex) } });

	MINIDUMP_SYSTEM_INFO si = {};
	si.ProcessorArchitecture = PROCESSOR_ARCHITECTURE_AMD64;
	si.ProductType = VER_NT_WORKSTATION;
	si.MajorVersion = 10; si.MinorVersion = 0; si.BuildNumber = 26100;
	b.Align();
	dirs.push_back({ SystemInfoStream, { sizeof(si), b.Put(si) } });

	MINIDUMP_MISC_INFO mi = {};
	mi.SizeOfInfo = sizeof(mi);
	mi.Flags1 = MINIDUMP_MISC1_PROCESS_ID | MINIDUMP_MISC1_PROCESS_TIMES;
	mi.ProcessId = 4242;
	mi.ProcessCreateTime = kCreate;
	b.Align();
	dirs.push_back({ MiscInfoStream, { sizeof(mi), b.Put(mi) } });

	// modules: VinaText.exe and a DLL; the path contains a (synthetic) user name that must never appear
	const uint32_t name1 = b.Utf16(L"C:\\Users\\jdoe_synthetic\\VinaText\\VinaText.exe");
	const uint32_t name2 = b.Utf16(L"C:\\Windows\\System32\\KERNELBASE.dll");
	b.Align();
	const uint32_t modsAt = b.Put(static_cast<uint32_t>(2));
	MINIDUMP_MODULE m1 = {}, m2 = {};
	m1.BaseOfImage = kBase; m1.SizeOfImage = 0x500000; m1.ModuleNameRva = name1;
	m1.VersionInfo.dwSignature = VS_FFI_SIGNATURE; m1.VersionInfo.dwFileVersionMS = MAKELONG(0, 1); m1.VersionInfo.dwFileVersionLS = MAKELONG(1, 0);
	m2.BaseOfImage = 0x7FFA00000000ull; m2.SizeOfImage = 0x300000; m2.ModuleNameRva = name2;
	b.Put(m1); b.Put(m2);
	dirs.push_back({ ModuleListStream, { 4 + 2 * static_cast<ULONG32>(sizeof(MINIDUMP_MODULE)), modsAt } });

	// Crashpad info: process annotations (simple dictionary) and one module with string annotation objects
	std::vector<std::pair<std::string, std::string>> simple = { { "prod", "VinaText" }, { "ver", "1.16" }, { "vt_build", "1.0.0.1" }, { "vt_config", "Release" },
		{ "vt_commit", "abc123def456" }, { "vt_arch", "x64" } };
	std::vector<std::pair<uint32_t, uint32_t>> rvas;
	for (const auto& kv : simple) { const uint32_t k = b.Utf8(kv.first); const uint32_t v = b.Utf8(kv.second); rvas.push_back({ k, v }); }
	b.Align();
	const uint32_t dictAt = b.Put(static_cast<uint32_t>(simple.size()));
	for (const auto& r : rvas) { b.Put(r.first); b.Put(r.second); }
	const uint32_t dictSize = b.Here() - dictAt;

	std::vector<std::pair<std::string, std::string>> objects = { { "vt_component", "Text Editor" }, { "vt_phase", "running" },
		{ "vt_events", "+0s start;+3s running;+9s view PDF Viewer" }, { "vt_secret", "C:\\Users\\jdoe_synthetic\\notes.txt" } };
	std::vector<std::pair<uint32_t, uint32_t>> orvas;
	for (const auto& kv : objects) { const uint32_t k = b.Utf8(kv.first); const uint32_t v = b.Utf8(kv.second); orvas.push_back({ k, v }); }
	b.Align();
	const uint32_t objAt = b.Put(static_cast<uint32_t>(objects.size()));
	for (const auto& r : orvas) { b.Put(r.first); b.Put(static_cast<uint16_t>(1)); b.Put(static_cast<uint16_t>(0)); b.Put(r.second); }
	const uint32_t objSize = b.Here() - objAt;

	b.Align();
	const uint32_t modInfoAt = b.Put(static_cast<uint32_t>(1));   // MinidumpModuleCrashpadInfo.version
	b.Put(MINIDUMP_LOCATION_DESCRIPTOR{});                          // list_annotations
	b.Put(MINIDUMP_LOCATION_DESCRIPTOR{});                          // simple_annotations
	b.Put(MINIDUMP_LOCATION_DESCRIPTOR{ withAnnotations ? objSize : 0, objAt });
	b.Align();
	const uint32_t linkAt = b.Put(static_cast<uint32_t>(1));
	b.Put(static_cast<uint32_t>(0));                                // module index
	b.Put(MINIDUMP_LOCATION_DESCRIPTOR{ 28, modInfoAt });
	b.Align();
	const uint32_t infoAt = b.Put(static_cast<uint32_t>(1));      // version
	b.bytes.insert(b.bytes.end(), 32, 0);                           // report_id, client_id
	b.Put(MINIDUMP_LOCATION_DESCRIPTOR{ withAnnotations ? dictSize : 0, dictAt });
	b.Put(MINIDUMP_LOCATION_DESCRIPTOR{ 16, linkAt });
	b.Put(static_cast<uint32_t>(0));
	b.Put(static_cast<uint64_t>(0));
	dirs.push_back({ 0x43500001, { b.Here() - infoAt, infoAt } });

	b.PutAt(dirAt, dirs.data(), dirs.size() * sizeof(MINIDUMP_DIRECTORY));
	return b.bytes;
}

// ---------------------------------------------------------------------------------------------------------------------

void TestMinidump()
{
	const auto d = MakeDump(EXCEPTION_ACCESS_VIOLATION, kBase + 0x1A2B3, { 1, 0x10 });
	const MinidumpInfo info = ParseMinidump(d.data(), d.size());
	CHECK(info.valid);
	CHECK(info.hasException);
	CHECK_EQ(info.exceptionCode, static_cast<uint32_t>(EXCEPTION_ACCESS_VIOLATION));
	CHECK_EQ(info.exceptionThread, 42u);
	CHECK_EQ(info.processId, 4242u);
	CHECK_EQ(info.processCreateTime, kCreate);
	CHECK_EQ(info.osBuild, 26100u);
	CHECK_EQ(info.modules.size(), 2u);
	if (info.modules.size() < 2 || !info.annotations.count("ver") || !info.annotations.count("vt_component")) { printf("fixture not parsed: valid=%d modules=%zu annotations=%zu error=%ls\n", info.valid, info.modules.size(), info.annotations.size(), info.error.c_str()); return; }
	CHECK(info.modules[0].name == L"VinaText.exe");   // file name only
	CHECK(info.modules[0].version == L"1.0.0.1");
	CHECK(info.annotations.at("ver") == "1.16");
	CHECK(info.annotations.at("vt_component") == "Text Editor");
	CHECK(info.ModuleAt(kBase + 0x10) == &info.modules[0]);
	CHECK(info.ModuleAt(0x1000) == nullptr);

	// metadata generation
	const Summary s = BuildSummary(info, L"0f1e2d3c-4b5a-6978-8796-a5b4c3d2e1f0");
	CHECK(s.version == L"1.16");
	CHECK(s.build == L"1.0.0.1");
	CHECK(s.configuration == L"Release");
	CHECK(s.commit == L"abc123def456");
	CHECK(s.architecture == L"x64");
	CHECK(s.windows == L"Windows 11 (10.0 build 26100)");
	CHECK(s.crashTime == L"2026-12-11T00:48:45Z");
	CHECK(s.exceptionCode == L"0xC0000005");
	CHECK(s.category == L"Access violation");
	CHECK(s.detail == L"writing a null or near-null address");
	CHECK(s.faultModule == L"VinaText.exe");
	CHECK(s.faultOffset == L"0x1A2B3");
	CHECK(s.uptime == L"2 min 5 s");
	CHECK(s.component == L"Text Editor");
	CHECK(s.phase == L"running");
	CHECK_EQ(s.events.size(), 3u);
	CHECK(s.events[2] == L"+9s view PDF Viewer");
	CHECK(s.dumpStatus == DumpStatus::Valid);
	CHECK(s.signature == Signature(L"1.16", L"0xC0000005", L"VinaText.exe", L"0x1A2B3"));

	// privacy: only approved fields reach the summary; the user name in module paths and annotations never does
	const std::wstring text = SummaryText(s);
	const std::string json = SummaryJson(s);
	CHECK(text.find(L"jdoe_synthetic") == std::wstring::npos);
	CHECK(json.find("jdoe_synthetic") == std::string::npos);
	CHECK(json.find("vt_secret") == std::string::npos);
	CHECK(json.find("notes.txt") == std::string::npos);
	CHECK(IssueUrl(s, L"").find(L"jdoe_synthetic") == std::wstring::npos);

	// C++ exception: the throwing module (4th parameter) is blamed, without an offset
	const auto cpp = MakeDump(kCodeCppException, 0x7FFA00001000ull, { 0x19930520, 0x1234, 0x5678, kBase });
	const Summary sc = BuildSummary(ParseMinidump(cpp.data(), cpp.size()), L"");
	CHECK(sc.category == L"Unhandled C++ exception");
	CHECK(sc.faultModule == L"VinaText.exe");
	CHECK(sc.faultOffset.empty());

	// without annotations: the values are missing, never invented
	const auto bare = MakeDump(EXCEPTION_STACK_OVERFLOW, kBase + 0x10, {}, false);
	const Summary sb = BuildSummary(ParseMinidump(bare.data(), bare.size()), L"");
	CHECK(sb.version.empty() && sb.commit.empty() && sb.component.empty());
	CHECK(sb.architecture == L"x64");   // from the system stream
	CHECK(SummaryText(sb).find(L"Version:         (not available)") != std::wstring::npos);

	// an annotation that is not a plain value is dropped
	auto weird = MakeDump(EXCEPTION_ACCESS_VIOLATION, kBase, { 0, 0 });
	const std::string marker = "Text Editor";
	auto it = std::search(weird.begin(), weird.end(), marker.begin(), marker.end());
	if (it != weird.end()) { *(it + 4) = '\\'; }
	CHECK(BuildSummary(ParseMinidump(weird.data(), weird.size()), L"").component.empty());
}

void TestMinidumpRobustness()
{
	CHECK(!ParseMinidump(nullptr, 0).valid);
	const uint8_t junk[64] = { 'M', 'D', 'M', 'P' };
	CHECK(!ParseMinidump(junk, sizeof(junk)).valid);
	const auto d = MakeDump(EXCEPTION_ACCESS_VIOLATION, kBase + 0x10, { 0, 0 });
	for (size_t n = 0; n < d.size(); n += 7) ParseMinidump(d.data(), n);   // every truncation: no crash
	std::mt19937 rng(12345);
	for (int i = 0; i < 3000; ++i)
	{
		auto m = d;
		for (int k = 0; k < 8; ++k) m[rng() % m.size()] = static_cast<uint8_t>(rng());
		const MinidumpInfo info = ParseMinidump(m.data(), m.size());
		BuildSummary(info, L"");
	}
	CHECK(true);
	CHECK(!ParseMinidumpFile(L"C:\\this\\file\\does\\not\\exist.dmp").valid);
}

void TestJson()
{
	Summary s;
	s.reportId = L"id";
	s.version = L"1.16";
	s.category = L"Quote \" and \\ and \x01";
	s.events = { L"+0s start", L"+1s running" };
	const std::string j = SummaryJson(s);
	CHECK(j.find("\"schemaVersion\": 1") != std::string::npos);
	CHECK(j.find(std::string("\"$schema\": \"") + kJsonSchema + "\"") != std::string::npos);
	CHECK(j.find("\"exceptionCategory\": \"Quote \\\" and \\\\ and \\u0001\"") != std::string::npos);
	CHECK(j.find("\"recentEvents\": [\"+0s start\", \"+1s running\"]") != std::string::npos);
	CHECK(j.find("\"dumpStatus\": \"missing\"") != std::string::npos);
	CHECK(j == SummaryJson(s));   // deterministic
}

void TestSanitizer()
{
	SanitizeContext c;
	c.secrets = { L"C:\\Users\\jdoe_synthetic", L"jdoe_synthetic", L"WORKSTATION-77" };
	const std::wstring in = L"Opened C:\\Users\\jdoe_synthetic\\Documents\\plan.txt on WORKSTATION-77 by jdoe_synthetic; "
		L"mail jdoe@example.com, share \\\\server\\share\\x.txt, D:/work/a b.txt, ip 192.168.1.20, "
		L"password=hunter2 token: abcdefghijklmnopqrstuvwxyz0123456789ABCD api_key=XYZ";
	const std::wstring out = Sanitize(in, c);
	CHECK(out.find(L"jdoe_synthetic") == std::wstring::npos);
	CHECK(out.find(L"WORKSTATION-77") == std::wstring::npos);
	CHECK(out.find(L"plan.txt") == std::wstring::npos);
	CHECK(out.find(L"example.com") == std::wstring::npos);
	CHECK(out.find(L"server") == std::wstring::npos);
	CHECK(out.find(L"D:/work") == std::wstring::npos);
	CHECK(out.find(L"192.168") == std::wstring::npos);
	CHECK(out.find(L"hunter2") == std::wstring::npos);
	CHECK(out.find(L"abcdefghijklmnopqrstuvwxyz0123456789ABCD") == std::wstring::npos);
	CHECK(out.find(L"XYZ") == std::wstring::npos);
	CHECK(out.find(L"Opened") != std::wstring::npos);   // ordinary words stay
	CHECK(Sanitize(L"JDOE_SYNTHETIC", c) == L"<redacted>");   // case-insensitive

	// log tail: newest file, last lines, sanitized
	wchar_t tmp[MAX_PATH];
	::GetTempPathW(MAX_PATH, tmp);
	const std::wstring dir = std::wstring(tmp) + L"vt_crash_test_logs_" + std::to_wstring(::GetCurrentProcessId());
	::CreateDirectoryW(dir.c_str(), nullptr);
	std::string log;
	for (int i = 0; i < 50; ++i) log += "line " + std::to_string(i) + " C:\\Users\\jdoe_synthetic\\f" + std::to_string(i) + ".txt\r\n";
	WriteFileAtomically(dir + L"\\vinatext.log", log);
	const std::wstring tail = RecentLogLines(dir, 5, c);
	CHECK(tail.find(L"line 49") != std::wstring::npos);
	CHECK(tail.find(L"line 44") == std::wstring::npos);
	CHECK(tail.find(L"jdoe_synthetic") == std::wstring::npos);
	::DeleteFileW((dir + L"\\vinatext.log").c_str());
	::RemoveDirectoryW(dir.c_str());
	CHECK(RecentLogLines(dir, 5, c).empty());
}

void TestIssue()
{
	Summary s;
	s.version = L"1.16";
	s.category = L"Access violation";
	s.exceptionCode = L"0xC0000005";
	s.faultModule = L"VinaText.exe";
	s.faultOffset = L"0x1A2B3";
	s.signature = Signature(s.version, s.exceptionCode, s.faultModule, s.faultOffset);
	CHECK(IssueTitle(s) == L"[Crash] VinaText 1.16 - Access violation - VinaText.exe");
	Summary empty;
	CHECK(IssueTitle(empty) == L"[Crash] VinaText (unknown version) - unknown error - unknown module");

	CHECK(UrlEncode("a b&c=d/e?f#g") == "a%20b%26c%3Dd%2Fe%3Ff%23g");
	CHECK(UrlEncode("AZaz09-_.~") == "AZaz09-_.~");
	CHECK(UrlEncode(ToUtf8(L"\u00fc\u4e2d")) == "%C3%BC%E4%B8%AD");
	CHECK(UrlEncode("\r\n") == "%0D%0A");

	bool shortened = true;
	const std::wstring url = IssueUrl(s, L"", 7500, &shortened);
	CHECK(!shortened);
	CHECK(url.find(L"https://github.com/vinadevs/VinaText/issues/new?template=crash_report.yml&title=%5BCrash%5D%20VinaText%201.16") == 0);
	CHECK(url.find(L"&version=1.16") != std::wstring::npos);
	CHECK(url.find(L"&module=VinaText.exe%20%2B%200x1A2B3") != std::wstring::npos);
	CHECK(url.find(L"&summary=") != std::wstring::npos);
	CHECK(url.find(L' ') == std::wstring::npos);

	// long content is shortened below the limit and says so
	std::wstring longLog(20000, L'x');
	const std::wstring shortUrl = IssueUrl(s, longLog, 4000, &shortened);
	CHECK(shortened);
	CHECK(shortUrl.size() <= 4000);
	CHECK(shortUrl.find(L"shortened") != std::wstring::npos);

	const std::wstring body = IssueBody(s, L"log line");
	CHECK(body.find(L"### Steps to reproduce") != std::wstring::npos);
	CHECK(body.find(L"log line") != std::wstring::npos);
	CHECK(body.find(L"crash dump stays on my computer") != std::wstring::npos);
	CHECK(IssueSearchUrl(s).find(L"https://github.com/vinadevs/VinaText/issues?q=is%3Aissue%20%22VTC-") == 0);
}

void TestSignature()
{
	const auto a = Signature(L"1.16", L"0xC0000005", L"VinaText.exe", L"0x10");
	CHECK(a == Signature(L"1.16", L"0xC0000005", L"vinatext.EXE", L"0x10"));   // module case does not matter
	CHECK(a != Signature(L"1.16", L"0xC0000005", L"VinaText.exe", L"0x11"));
	CHECK(a != Signature(L"1.17", L"0xC0000005", L"VinaText.exe", L"0x10"));
	CHECK(a.size() == 16 && a.compare(0, 4, L"VTC-") == 0);
	// absolute addresses are never part of it: two dumps of the same crash at different load addresses match
	const auto d1 = MakeDump(EXCEPTION_ACCESS_VIOLATION, kBase + 0x500, { 0, 0 });
	auto d2 = d1;
	const MinidumpInfo i1 = ParseMinidump(d1.data(), d1.size());
	MinidumpInfo i2 = ParseMinidump(d2.data(), d2.size());
	i2.modules[0].base += 0x10000000;
	i2.exceptionAddress += 0x10000000;
	CHECK(BuildSummary(i1, L"").signature == BuildSummary(i2, L"").signature);
}

void TestRetention()
{
	const int64_t now = 2000000000;
	const int64_t day = 86400;
	RetentionPolicy p;
	p.maxReports = 3; p.maxDays = 30; p.maxBytes = 100;
	std::vector<StoredReport> r = { { L"a", now - 40 * day, 10 }, { L"b", now - 10 * day, 10 }, { L"c", now - 5 * day, 10 },
		{ L"d", now - 2 * day, 10 }, { L"e", now - 1 * day, 10 } };
	auto del = SelectForDeletion(r, now, p, {});
	CHECK((del == std::vector<std::wstring>{ L"a", L"b" }));         // a: too old; b: over the count (oldest first)
	del = SelectForDeletion(r, now, p, { L"b" });
	CHECK((del == std::vector<std::wstring>{ L"a" }));               // a protected report is kept without pushing out newer ones
	p.maxReports = 20; p.maxBytes = 25;
	del = SelectForDeletion(r, now, p, {});
	CHECK((del == std::vector<std::wstring>{ L"a", L"b", L"c" }));   // size limit
	// the newest report is always kept, even alone over every limit
	std::vector<StoredReport> big = { { L"x", now - 400 * day, 1000 } };
	CHECK(SelectForDeletion(big, now, p, {}).empty());
	CHECK(SelectForDeletion({}, now, p, {}).empty());
}

void TestReview()
{
	CHECK(CanTransition(Review::Unreviewed, Review::Reviewed));
	CHECK(CanTransition(Review::Unreviewed, Review::MarkedReported));
	CHECK(CanTransition(Review::Reviewed, Review::PageOpened));
	CHECK(!CanTransition(Review::PageOpened, Review::Reviewed));      // never backwards
	CHECK(!CanTransition(Review::MarkedReported, Review::Unreviewed));
	CHECK(CanTransition(Review::MarkedReported, Review::MarkedReported));

	wchar_t tmp[MAX_PATH];
	::GetTempPathW(MAX_PATH, tmp);
	const std::wstring dir = std::wstring(tmp) + L"vt_crash_test_review_" + std::to_wstring(::GetCurrentProcessId());
	::CreateDirectoryW(dir.c_str(), nullptr);
	const std::wstring a = L"11111111-2222-3333-4444-555555555555", b = L"aaaaaaaa-bbbb-cccc-dddd-eeeeeeeeeeee";
	{
		ReviewStore s(dir);
		CHECK(!s.Load());
		CHECK(s.Get(a) == Review::Unreviewed);
		CHECK(s.Set(a, Review::PageOpened));
		CHECK(s.Set(b, Review::Reviewed));
		CHECK(!s.Set(a, Review::Reviewed));
		CHECK(!s.Set(L"not-a-uuid", Review::Reviewed));
		CHECK(s.Save());
	}
	{
		ReviewStore s(dir);
		CHECK(s.Load());
		CHECK(s.Get(a) == Review::PageOpened);
		CHECK(s.Get(b) == Review::Reviewed);
		s.Retain({ b });
		CHECK(s.Get(a) == Review::Unreviewed);
		CHECK_EQ(s.Size(), 1u);
	}
	::DeleteFileW((dir + L"\\" + kReviewFile).c_str());
	::RemoveDirectoryW(dir.c_str());
}

void TestPathsAndRestart()
{
	wchar_t tmp[MAX_PATH];
	::GetTempPathW(MAX_PATH, tmp);
	const std::wstring exe = std::wstring(tmp) + L"vt crash test \u00fc " + std::to_wstring(::GetCurrentProcessId()) + L"\\";
	const std::wstring local = std::wstring(tmp) + L"vt_local_" + std::to_wstring(::GetCurrentProcessId());
	::CreateDirectoryW(exe.c_str(), nullptr);
	bool portable = true;
	CHECK(ResolveDatabaseDirectory(exe, local, &portable) == local + L"\\VinaText\\CrashReports");
	CHECK(!portable);
	::CreateDirectoryW((exe + L"AppData").c_str(), nullptr);
	CHECK(ResolveDatabaseDirectory(exe, local, &portable) == exe + L"AppData\\CrashReports");
	CHECK(portable);
	// a file named AppData is not a portable folder
	::RemoveDirectoryW((exe + L"AppData").c_str());
	WriteFileAtomically(exe + L"AppData", "x");
	CHECK(ResolveDatabaseDirectory(exe, local, &portable) == local + L"\\VinaText\\CrashReports");
	::DeleteFileW((exe + L"AppData").c_str());
	CHECK(IsDirectoryWritable(exe));
	CHECK(!IsDirectoryWritable(exe + L"missing"));
	const std::wstring priv = exe + L"private\\reports";
	CHECK(CreatePrivateDirectory(priv));
	CHECK(IsDirectoryWritable(priv));
	::RemoveDirectoryW(priv.c_str());
	::RemoveDirectoryW((exe + L"private").c_str());
	::RemoveDirectoryW(exe.c_str());

	CHECK(IsSafeAbsolutePath(L"C:\\Program Files\\VinaText"));
	CHECK(IsSafeAbsolutePath(L"\\\\server\\share\\x"));
	CHECK(!IsSafeAbsolutePath(L"relative\\path"));
	CHECK(!IsSafeAbsolutePath(L"C:\\a\\..\\b"));
	CHECK(!IsSafeAbsolutePath(L"C:\\a\" & calc.exe"));
	CHECK(!IsSafeAbsolutePath(L"\\\\?\\C:\\x"));
	CHECK(!IsSafeAbsolutePath(L"C:\\a\nb"));

	// restart: only the executable of the folder and an optional flag, quoted for paths with spaces
	CHECK(BuildRestartCommandLine(L"C:\\Program Files\\VinaText\\", false) == L"\"C:\\Program Files\\VinaText\\VinaText.exe\"");
	CHECK(BuildRestartCommandLine(L"C:\\Tools\\VinaText", true) == L"C:\\Tools\\VinaText\\VinaText.exe /safeMode");
	CHECK(BuildRestartCommandLine(L"C:\\bad\"dir\\", false).empty());
	CHECK(BuildRestartCommandLine(L"relative\\", false).empty());
	int argc = 0;
	LPWSTR* argv = ::CommandLineToArgvW(BuildRestartCommandLine(L"D:\\\u00fc dir\\x y\\", true).c_str(), &argc);
	CHECK(argc == 2 && std::wstring(argv[0]) == L"D:\\\u00fc dir\\x y\\VinaText.exe" && std::wstring(argv[1]) == L"/safeMode");
	::LocalFree(argv);
	for (const std::wstring& s : { std::wstring(L"plain"), std::wstring(L"with space"), std::wstring(L"trailing\\"), std::wstring(L"quote\"inside"), std::wstring(L"a\\\\\"b"), std::wstring(L"") })
	{
		argv = ::CommandLineToArgvW((L"x.exe " + QuoteArgument(s)).c_str(), &argc);
		CHECK(argc == 2 && std::wstring(argv[1]) == s);
		::LocalFree(argv);
	}
}

void TestExitCodes()
{
	CHECK(!IsCrashExitCode(0));
	CHECK(!IsCrashExitCode(1));             // Task Manager, taskkill /F
	CHECK(!IsCrashExitCode(0x40010004));    // debugger / shutdown termination
	CHECK(!IsCrashExitCode(0xC000013A));    // Ctrl+C, console closed
	CHECK(IsCrashExitCode(0xC0000005));
	CHECK(IsCrashExitCode(0xC0000409));     // fail-fast
	CHECK(IsCrashExitCode(0xCFFFFFFF));     // closed by Windows after a freeze
	CHECK(BuildSummaryWithoutDump(0xCFFFFFFF, L"2.1", L"x").category.find(L"Stopped responding") == 0);
	CHECK(IsCrashExitCode(0xC0000374));     // heap corruption
	CHECK(IsCrashExitCode(kCodeAbort));
	CHECK(IsCrashExitCode(kCodeCppException));
	CHECK(IsCrashExitCode(0xFFFF7001));
	CHECK(ExceptionCategory(0xC00000FD) == L"Stack overflow");
	CHECK(ExceptionCategory(0x12345678) == L"Exception 0x12345678");
	const Summary s = BuildSummaryWithoutDump(0xC0000409, L"1.16", L"bypassed");
	CHECK(s.dumpStatus == DumpStatus::Missing);
	CHECK(s.reportId.empty());
	CHECK(s.category == L"Fail-fast (security check)");
	CHECK(SummaryText(s).find(L"Not generated: bypassed") != std::wstring::npos);
	CHECK(IsUuid(L"0f1e2d3c-4b5a-6978-8796-a5b4c3d2e1f0"));
	CHECK(!IsUuid(L"0f1e2d3c-4b5a-6978-8796-a5b4c3d2e1fz"));
	CHECK(!IsUuid(L"--report"));
	CHECK(FormatUptime(0) == L"0 s" && FormatUptime(3725) == L"1 h 2 min" && FormatUptime(-1).empty());
	CHECK(WindowsName(10, 0, 19045, 1) == L"Windows 10 (10.0 build 19045)");
	CHECK(WindowsName(10, 0, 20348, 3) == L"Windows Server (10.0 build 20348)");
}

int main()
{
	setvbuf(stdout, nullptr, _IONBF, 0);
	TestMinidump();
	TestMinidumpRobustness();
	TestJson();
	TestSanitizer();
	TestIssue();
	TestSignature();
	TestRetention();
	TestReview();
	TestPathsAndRestart();
	TestExitCodes();
	printf("%d checks, %d failures\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
