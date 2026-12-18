// Unit tests of src/Localization.cpp: language files (also damaged ones), lookup, fallback, placeholders, plural forms,
// the regional number format, threads. usage: t.exe <folder of the real language files> <empty work folder>
#include <windows.h>
#include "Localization.h"
#include <cstdio>
#include <fstream>
#include <random>
#include <thread>
#include <atomic>
#include <psapi.h>

static int g_checks = 0, g_failed = 0;
static void Check(bool ok, const char* what) { ++g_checks; if (!ok) { ++g_failed; printf("FAILED: %s\n", what); } }
static std::vector<std::wstring> g_reports;
static void Reporter(const std::wstring& s) { g_reports.push_back(s); }
static const std::string HEAD = "{\"schemaVersion\":1,\"locale\":\"de-DE\",\"nativeName\":\"Deutsch\",\"strings\":";
static bool Parse(const std::string& s) { Loc::Pack p; std::wstring e; const bool ok = Loc::ParsePack(s, p, e); if (ok != e.empty()) ++g_failed; return ok; }
static void Write(const std::wstring& path, const std::string& s) { std::ofstream f(path.c_str(), std::ios::binary); f << s; }
static std::string Read(const std::wstring& path) { std::ifstream f(path.c_str(), std::ios::binary); return std::string(std::istreambuf_iterator<char>(f), {}); }

static void Files()
{
	Check(Parse(HEAD + "{\"a.b\":\"x\"}}"), "a small file");
	Check(Parse("\xEF\xBB\xBF" + HEAD + "{\"a.b\":\"x\"}}"), "a byte order mark");
	Loc::Pack p; std::wstring e;
	Check(Loc::ParsePack(HEAD + "{\"a\":\"\\u0041\\n\\t\\\"\\\\\\/ \xC3\xA4 \\ud83d\\ude00\"}}", p, e) && p.strings["a"] == L"A\n\t\"\\/ \x00E4 \xD83D\xDE00", "escapes and UTF-8");
	const char* bad[] = { "", "{", "[]", "null", "{}", "{\"schemaVersion\":1}" };
	for (const char* b : bad) Check(!Parse(b), b);
	Check(!Parse(HEAD + "{\"a\":\"x\"}"), "no end");
	Check(!Parse(HEAD + "{\"a\":\"x\"}} x"), "text after the end");
	Check(!Parse(HEAD + "{}}"), "no texts");
	Check(!Parse(HEAD + "{\"a\":\"x\",\"a\":\"y\"}}"), "a key twice");
	Check(!Parse(HEAD + "{\"a\":\"x\",}}"), "a comma too many");
	Check(!Parse(HEAD + "{\"a\":1}}"), "a number as a text");
	Check(!Parse(HEAD + "{\"a\":{\"b\":\"x\"}}}"), "an object as a text");
	Check(!Parse(HEAD + "{\"..\\\\a\":\"x\"}}"), "a key with a path");
	Check(!Parse(HEAD + "{\"a b\":\"x\"}}"), "a key with a space");
	Check(!Parse(HEAD + "{\"" + std::string(121, 'k') + "\":\"x\"}}"), "a long key");
	Check(!Parse(HEAD + "{\"a\":\"" + std::string(8001, 'x') + "\"}}"), "a long text");
	Check(!Parse(HEAD + "{\"a\":\"\xFF\xFE\"}}"), "not UTF-8");
	Check(!Parse(HEAD + "{\"a\":\"\xC0\x80\"}}"), "overlong UTF-8");
	Check(!Parse(HEAD + "{\"a\":\"\\ud83d\"}}"), "half a character");
	Check(!Parse(HEAD + "{\"a\":\"\\u0000\"}}"), "a null character");
	Check(!Parse(HEAD + "{\"a\":\"\x01\"}}"), "a control character");
	Check(!Parse(HEAD + "{\"a\":\"\\x\"}}"), "an unknown escape");
	Check(!Parse("{\"schemaVersion\":2,\"locale\":\"de-DE\",\"strings\":{\"a\":\"x\"}}"), "another schema");
	Check(!Parse("{\"schemaVersion\":1,\"locale\":\"de-DE\",\"script\":\"x\",\"strings\":{\"a\":\"x\"}}"), "an unknown member");
	Check(!Parse("{\"schemaVersion\":1,\"locale\":\"../x\",\"strings\":{\"a\":\"x\"}}"), "a path as the locale");
	Check(!Parse("{\"schemaVersion\":1,\"locale\":\"de-DE\",\"locale\":\"de-DE\",\"strings\":{\"a\":\"x\"}}"), "a member twice");
	Check(!Parse(std::string(4 * 1024 * 1024 + 1, ' ')), "a file that is too large");
	std::string many = HEAD + "{";
	for (int i = 0; i < 20001; ++i) many += (i ? ",\"k" : "\"k") + std::to_string(i) + "\":\"x\"";
	Check(!Parse(many + "}}"), "too many keys");
	Check(!Parse(HEAD + std::string(100000, '{')), "deep nesting");
}

static void Formats()
{
	using Loc::Arg;
	auto f = [](const wchar_t* t, std::vector<Arg> a, const char* tag) { return Loc::Format(t, a.data(), a.size(), tag); };
	Check(f(L"{1} of {2}", { 3, 9 }, "en-US") == L"3 of 9", "two numbers");
	Check(f(L"{2}: {1}", { L"a", L"b" }, "de-DE") == L"b: a", "another order");
	Check(f(L"{1} {1}", { L"a" }, "en-US") == L"a a", "used twice");
	Check(f(L"{1} {3} {x} {", { L"a" }, "en-US") == L"a {3} {x} {", "an unknown placeholder stays visible");
	Check(f(L"{1}", { L"{2} %s %n" }, "en-US") == L"{2} %s %n", "a value is never a format");
	Check(f(L"{name}", { Arg(L"name", L"v", false, 0) }, "en-US") == L"v", "a name");
	Check(f(L"{1|file|files}", { Arg(12345, L"12,345") }, "en-US") == L"files", "the number chooses the form");
	const wchar_t* en = L"{1} {1|file|files}"; const wchar_t* fr = L"{1} {1|fichier|fichiers}"; const wchar_t* ru = L"{1} {1|\x0444\x0430\x0439\x043B|\x0444\x0430\x0439\x043B\x0430|\x0444\x0430\x0439\x043B\x043E\x0432}";
	Check(f(en, { 0 }, "en-US") == L"0 files" && f(en, { 1 }, "en-US") == L"1 file" && f(en, { 2 }, "en-US") == L"2 files", "English plural");
	Check(f(fr, { 0 }, "fr-FR") == L"0 fichier" && f(fr, { 1 }, "fr-FR") == L"1 fichier" && f(fr, { 2 }, "fr-FR") == L"2 fichiers", "French plural");
	struct { int n; size_t form; } russian[] = { {0,2},{1,0},{2,1},{4,1},{5,2},{10,2},{11,2},{12,2},{14,2},{15,2},{20,2},{21,0},{22,1},{25,2},{101,0},{111,2},{112,2},{121,0},{1000,2},{1001,0},{1012,2},{1022,1} };
	for (const auto& r : russian) Check(Loc::PluralIndex("ru-RU", r.n) == r.form, "Russian plural");
	Check(f(ru, { 22 }, "ru-RU") == L"22 \x0444\x0430\x0439\x043B\x0430", "Russian text");
	for (const char* tag : { "vi-VN", "zh-CN", "ja-JP", "ko-KR" }) for (int n : { 0, 1, 2, 11 }) Check(Loc::PluralIndex(tag, n) == 0, "no plural");
	for (const char* tag : { "de-DE", "es-ES" }) Check(Loc::PluralIndex(tag, 1) == 0 && Loc::PluralIndex(tag, 0) == 1 && Loc::PluralIndex(tag, 2) == 1, "two forms");
	Check(Loc::PluralIndex("ru-RU", -21) == 0, "a negative number");
	Check(Loc::Placeholders(L"{2} {1} {1|a|b}") == L"1 2 " && Loc::Placeholders(L"{1|a|b}").empty(), "the list of placeholders");
	Check(Loc::Slug(L"Save As...") == "save_as_dots" && Loc::Slug(L"Recent files") == "recent_files", "keys of tables");
	wchar_t decimal[8]; ::GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_SDECIMAL, decimal, 8);
	Check(Loc::Decimal(1.5, 1) == std::wstring(L"1") + decimal + L"5", "the regional decimal sign");
	Check(Loc::Wide(Loc::Utf8(L"\x4E2D \xD83D\xDE00 \x1EBF")) == L"\x4E2D \xD83D\xDE00 \x1EBF", "UTF-8 and back");
}

static void Manager(const std::wstring& real, const std::wstring& work)
{
	Loc::SetReporter(Reporter);
	std::wstring problem;
	const std::string good = "{\"schemaVersion\":1,\"locale\":\"fr-FR\",\"strings\":{\"a\":\"x\",\"empty\":\"\",\"f\":\"{2}\",\"g\":\"{2} et {1}\"}}";
	Loc::SetFolder(work);
	Check(Loc::SetLanguage("en-US") && !strcmp(Loc::CurrentLanguage(), "en-US") && !wcscmp(Loc::T("a", L"A"), L"A"), "English needs no file");
	Check(!Loc::SetLanguage("de-DE", &problem) && !problem.empty() && !strcmp(Loc::CurrentLanguage(), "en-US") && !wcscmp(Loc::T("a", L"A"), L"A"), "a missing file: English");
	for (const char* tag : { "xx-XX", "..\\fr-FR", "../../x", "C:\\x", "fr-FR\0x" }) if (strcmp(tag, "fr-FR")) Check(!Loc::SetLanguage(tag, &problem), "an unknown language never reaches the disk");
	Write(work + L"\\de-DE.json", "{ damaged"); problem.clear();
	Check(!Loc::SetLanguage("de-DE", &problem) && !problem.empty(), "a damaged file: English");
	Write(work + L"\\de-DE.json", good); problem.clear();
	Check(!Loc::SetLanguage("de-DE", &problem) && !problem.empty(), "the file of another language");
	Write(work + L"\\fr-FR.json", good);
	Check(Loc::SetLanguage("fr-FR", &problem) && !strcmp(Loc::CurrentLanguage(), "fr-FR"), "a good file");
	Check(!wcscmp(Loc::T("a", L"A"), L"x"), "a translation");
	g_reports.clear();
	Check(!wcscmp(Loc::T("missing", L"English"), L"English") && !wcscmp(Loc::T("missing", L"English"), L"English") && g_reports.size() == 1 && g_reports[0].find(L"English") == std::wstring::npos, "a missing key: English, reported once, without the text");
	Check(!wcscmp(Loc::T("empty", L"English"), L"English"), "an empty translation is never shown");
	const Loc::Arg args[] = { Loc::Arg(L"one"), Loc::Arg(L"two") };
	Check(Loc::FormatKey("f", L"{1} and {2}", args, 2) == L"one and two", "other placeholders: the English sentence");
	Check(Loc::FormatKey("g", L"{1} and {2}", args, 2) == L"two et one", "reordered placeholders");
	const wchar_t* kept = Loc::T("a", L"A");
	Loc::SetLanguage("en-US"); Check(!wcscmp(kept, L"x"), "a text stays valid after the language changes");

	// the real files
	Loc::SetFolder(real);
	Loc::Pack english; std::wstring error;
	Check(Loc::ParsePack(Read(real + L"\\en-US.json"), english, error), "en-US.json");
	for (const Loc::Language& l : Loc::Languages())
	{
		Loc::Pack p;
		const std::string tag = l.tag;
		Check(Loc::ParsePack(Read(real + L"\\" + std::wstring(tag.begin(), tag.end()) + L".json"), p, error) && p.locale == tag && p.nativeName == l.nativeName, l.tag);
		Check(p.strings.size() == english.strings.size(), "the same number of texts");
		for (const auto& s : english.strings)
		{
			const auto it = p.strings.find(s.first);
			const bool ok = it != p.strings.end() && !it->second.empty() && Loc::Placeholders(it->second.c_str()) == Loc::Placeholders(s.second.c_str());
			if (!ok) printf("%s: %s\n", l.tag, s.first.c_str());
			Check(ok, "a text with its placeholders");
		}
		if (tag != "fr-FR") Check(Loc::SetLanguage(tag, &error), "switch");   // fr-FR: the small file of above is loaded
		if (tag != "en-US" && tag != "fr-FR") Check(!Loc::Changes("en-US").empty() && Loc::Lookup(l.tag, "common.cancel"), "texts of open windows");
	}

	// threads: readers while the language changes
	std::atomic<bool> stop{ false }; std::atomic<int> wrong{ 0 }; std::vector<std::thread> readers;
	for (int i = 0; i < 6; ++i) readers.emplace_back([&]()
	{
		while (!stop) { const wchar_t* t = Loc::T("common.cancel", L"Cancel"); if (!t || !*t) ++wrong; Loc::W("common.of", L"{1} of {2}", 1, 2); }
	});
	for (int i = 0; i < 20000; ++i) Loc::SetLanguage(Loc::Languages()[i % Loc::Languages().size()].tag);
	stop = true; for (auto& t : readers) t.join();
	Check(wrong == 0, "readers on other threads");
	PROCESS_MEMORY_COUNTERS a = { sizeof(a) }, b = { sizeof(b) };
	::GetProcessMemoryInfo(::GetCurrentProcess(), &a, sizeof(a));
	for (int i = 0; i < 200000; ++i) Loc::SetLanguage(Loc::Languages()[i % Loc::Languages().size()].tag);
	::GetProcessMemoryInfo(::GetCurrentProcess(), &b, sizeof(b));
	Check(b.PagefileUsage < a.PagefileUsage + 2 * 1024 * 1024, "switching does not use more memory");
	Loc::SetLanguage("en-US");
}

// damaged copies of a real file: refused or read, never a crash
static void Damaged(const std::wstring& real)
{
	const std::string good = Read(real + L"\\ru-RU.json").substr(0, 60000);
	std::mt19937 r(7);
	for (int i = 0; i < 3000; ++i)
	{
		std::string s = good;
		for (int k = 0; k < 1 + static_cast<int>(r() % 4); ++k) { if (r() % 3) s[r() % s.size()] = static_cast<char>(r()); else s.erase(r() % s.size(), r() % 50); }
		Loc::Pack p; std::wstring e;
		const bool ok = Loc::ParsePack(s, p, e);
		Check(ok == e.empty(), "a damaged file says why");
	}
}

static void Times(const std::wstring& real)
{
	LARGE_INTEGER f, a, b; ::QueryPerformanceFrequency(&f);
	const std::string bytes = Read(real + L"\\ru-RU.json"); Loc::Pack p; std::wstring e;
	::QueryPerformanceCounter(&a); for (int i = 0; i < 20; ++i) Loc::ParsePack(bytes, p, e); ::QueryPerformanceCounter(&b);
	printf("time: one language file of %zu KB: %.1f ms", bytes.size() / 1024, 1000.0 * (b.QuadPart - a.QuadPart) / f.QuadPart / 20);
	Loc::SetLanguage("ru-RU"); size_t n = 0;
	::QueryPerformanceCounter(&a); for (int i = 0; i < 2000000; ++i) n += *Loc::T("common.cancel", L"Cancel"); ::QueryPerformanceCounter(&b);
	printf(", one lookup: %.0f ns%s\n", 1e9 * (b.QuadPart - a.QuadPart) / f.QuadPart / 2000000, n ? "" : " ");
	Loc::SetLanguage("en-US");
}

int wmain(int argc, wchar_t** argv)
{
	if (argc < 3) return 2;
	Files(); Formats(); Manager(argv[1], argv[2]); Damaged(argv[1]); Times(argv[1]);
	printf("%d checks, %d failed\n", g_checks, g_failed);
	return g_failed ? 1 : 0;
}
