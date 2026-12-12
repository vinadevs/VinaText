/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// Unit tests of SettingsSchema.cpp: run tests/settings/run.py
#include <windows.h>
#include <cstdio>
#include "../../src/SettingsSchema.h"
using namespace Settings;

static int g_checks = 0, g_failed = 0;
#define CHECK(x) do { ++g_checks; if (!(x)) { ++g_failed; printf("FAILED line %d: %s\n", __LINE__, #x); } } while (0)

static bool Valid(const char* id, const wchar_t* text, std::wstring* out = nullptr)
{
	std::wstring c, e;
	const bool ok = Validate(*Find(id), text, c, e);
	CHECK(ok == e.empty());
	if (out) *out = c;
	return ok;
}

static void TestSchema()
{
	std::map<std::string, int> seen;
	for (const Def& d : Schema())
	{
		CHECK(++seen[d.id] == 1);
		std::wstring c, e;
		const bool ok = Validate(d, d.def, c, e);
		CHECK(ok && c == d.def); // every default is valid and in its canonical form
		if (!ok || c != d.def) printf("   %s\n", d.id);
		if (d.Visible())
		{
			CHECK(*d.name && *d.category && *d.section);
			bool known = false;
			for (const Category& cat : Categories()) known = known || std::wstring(cat.name) == d.category;
			CHECK(known);
		}
		if (d.type == Type::Enum && !d.Is(Dynamic)) CHECK(d.Choices().size() >= 2);
		if (d.type == Type::Int || d.type == Type::Double) CHECK(d.min < d.max);
		if (*d.parent) CHECK(Find(d.parent) && Find(d.parent)->type == Type::Bool);
	}
	CHECK(Defaults().size() == Schema().size());
	CHECK(Find("NoSuchSetting") == nullptr);
}

static void TestValidate()
{
	std::wstring c;
	CHECK(Valid("EditorFontPointSize", L" 14 ", &c) && c == L"14");
	CHECK(Valid("EditorFontPointSize", L"4") && Valid("EditorFontPointSize", L"72"));
	for (const wchar_t* bad : { L"3", L"73", L"", L"abc", L"12x", L"-1", L"1.5", L"99999999999999999" }) CHECK(!Valid("EditorFontPointSize", bad));
	CHECK(Valid("EnableCaretBlink", L"true", &c) && c == L"1");
	CHECK(!Valid("EnableCaretBlink", L"2") && !Valid("EnableCaretBlink", L""));
	CHECK(Valid("DefaultFileEOL", L"2") && !Valid("DefaultFileEOL", L"3"));
	CHECK(Valid("ApplicationThemeColor", L"RGB( 39, 40, 34 )", &c) && c == L"RGB(39,40,34)");
	CHECK(Valid("ApplicationThemeColor", L"RGB(1,2,3)")); // any color: it mirrors the background of the active application theme
	CHECK(!Valid("ApplicationThemeColor", L"RGB(1,2,300)"));
	CHECK(!Valid("IconColor", L"RGB(1,2,300)") && !Valid("IconColor", L"red") && Valid("IconColor", L"RGB(1,0,0)", &c) && c == L"1");
	CHECK(Valid("PdfViewerWheelScrollFactor", L"0,05", &c) && c == L"0.05");
	for (const wchar_t* bad : { L"0.5", L"0", L"nan", L"inf", L"" }) CHECK(!Valid("PdfViewerWheelScrollFactor", bad));
	CHECK(ToShown(*Find("PdfViewerWheelScrollFactor"), L"0.08") == L"8" && FromShown(*Find("PdfViewerWheelScrollFactor"), L"8") == L"0.08");
	CHECK(FromShown(*Find("PdfViewerWheelScrollFactor"), L"x") == L"x");
	CHECK(!Valid("LogDirectory", L"C:\\a?b") && Valid("LogDirectory", L""));
	CHECK(!Valid("EditorFontName", L""));
}

static void TestFile()
{
	Values v = Defaults();
	v["EditorFontName"] = L"Caf\u00e9 \"Mono\" \\ \u0111";
	v["EditorFontPointSize"] = L"20";
	Document d;
	std::wstring e;
	CHECK(Parse(Serialize(v, { { "FutureSetting", "keep" } }), d, e) == ParseResult::Ok);
	CHECK(MergeWithDefaults(d.values) == v && d.issues.empty() && d.version == FILE_VERSION);
	CHECK(d.unknown.size() == 1 && d.unknown["FutureSetting"] == "keep");
	CHECK(Serialize(d.values, d.unknown) == Serialize(v, { { "FutureSetting", "keep" } })); // stable
	// old file: no version, missing settings, an invalid one
	CHECK(Parse("\xEF\xBB\xBF{\"VinaText Setting\":{\"EditorFontPointSize\":\"18\",\"EnableCaretBlink\":\"7\",\"WordX\":\"1\"}}", d, e) == ParseResult::Ok);
	CHECK(d.version == 0 && d.values.size() == 1 && d.issues.size() == 1 && d.issues[0].id == "EnableCaretBlink" && d.unknown.size() == 1);
	CHECK(MergeWithDefaults(d.values)["EditorFontPointSize"] == L"18" && MergeWithDefaults(d.values)["EnableCaretBlink"] == L"0");
	// removed features are not kept
	CHECK(Parse("{\"VinaText Setting\":{\"AntiVirusProgram\":\"x\",\"AntiVirusArgument\":\"y\"}}", d, e) == ParseResult::Ok && d.unknown.empty() && d.values.empty());
	CHECK(Parse("{\"VinaText Setting\":{\"LanguageTranslateTo\":\"vi\",\"LanguageTranslateFrom\":\"en\",\"ApplicationLanguage\":2}}", d, e) == ParseResult::Ok && d.unknown.empty() && d.values.empty());
	// numbers and booleans instead of text
	CHECK(Parse("{\"VinaText Setting\":{\"EditorFontPointSize\":18,\"EnableCaretBlink\":true,\"EditorFontName\":null}}", d, e) == ParseResult::Ok);
	CHECK(d.values["EditorFontPointSize"] == L"18" && d.values["EnableCaretBlink"] == L"1");
	// damaged files
	const std::string good = Serialize(v, {});
	const size_t end = good.find_last_of('}'); // a missing line break at the end is no damage
	for (size_t n = 0; n <= end; ++n) CHECK(Parse(good.substr(0, n), d, e) != ParseResult::Ok && d.values.empty());
	for (const char* bad : { "", "null", "[]", "5", "\"x\"", "{", "{}", "{\"VinaText Setting\":5}", "{\"Other\":{}}", "\xff\xfe" })
		CHECK(Parse(bad, d, e) != ParseResult::Ok && !e.empty());
	unsigned seed = 1;
	for (int i = 0; i < 2000; ++i) // random damage never crashes
	{
		std::string t = good;
		for (int k = 0; k < 5; ++k) { seed = seed * 1103515245 + 12345; t[(seed >> 8) % t.size()] = static_cast<char>(seed >> 20); }
		Parse(t, d, e);
		for (const auto& x : d.values) { std::wstring c, er; if (!Validate(*Find(x.first), x.second, c, er)) CHECK(false); }
	}
	std::string big = "{\"VinaText Setting\":{"; // large file
	for (int i = 0; i < 50000; ++i) big += "\"Unknown" + std::to_string(i) + "\":\"x\",";
	CHECK(Parse(big + "\"EditorFontPointSize\":\"9\"}}", d, e) == ParseResult::Ok && d.unknown.size() == 50000 && d.values.size() == 1);
}

static void TestExport()
{
	Values v = Defaults();
	v["LogDirectory"] = L"C:\\Private";
	v["RecentLanguages"] = L"cpp";
	v["EditorFontPointSize"] = L"30";
	const std::string text = SerializeExport(v);
	CHECK(text.find("Private") == std::string::npos && text.find("RecentLanguages") == std::string::npos && text.find("\"InitialFilePickerPath\"") == std::string::npos);
	Document d;
	std::wstring e;
	CHECK(Parse(text, d, e) == ParseResult::WrongFile);      // not loadable as the settings file
	CHECK(Parse(text, d, e, true) == ParseResult::Ok && d.values["EditorFontPointSize"] == L"30");
	for (int i = 0; i < 50; ++i)
	{
		Values m = MergeWithDefaults(d.values);
		CHECK(Parse(SerializeExport(m), d, e, true) == ParseResult::Ok && d.values["EditorFontPointSize"] == L"30");
	}
	CHECK(Parse("{\"VinaText Settings Export\":{\"SettingsVersion\":\"99\"}}", d, e, true) == ParseResult::NewerVersion);
	// a settings file can be imported too; machine settings are left out
	CHECK(Parse(Serialize(v, {}), d, e, true) == ParseResult::Ok && !d.values.count("LogDirectory") && !d.values.count("IconSettingsVersion"));
	// partial import: the bad setting is reported, the good one is kept
	CHECK(Parse("{\"VinaText Settings Export\":{\"EditorFontPointSize\":\"999\",\"LineSpaceAbove\":\"3\"}}", d, e, true) == ParseResult::Ok);
	CHECK(d.values.size() == 1 && d.values["LineSpaceAbove"] == L"3" && d.issues.size() == 1);
}

static void TestChangesAndSearch()
{
	Values a = Defaults(), b = a;
	CHECK(Changed(a, b).empty());
	b["LineSpaceAbove"] = L"5";
	CHECK(Changed(a, b).size() == 1 && Changed(a, b)[0] == "LineSpaceAbove");
	b = Defaults();
	CHECK(Changed(a, b).empty());
	auto count = [](const wchar_t* q) { int n = 0; for (const Def& d : Schema()) if (d.Visible() && Matches(q, SearchText(d))) ++n; return n; };
	CHECK(count(L"font") > 3 && count(L"FONT") == count(L"font") && count(L"fon") >= count(L"font"));
	CHECK(count(L"jpeg quality") == 1 && count(L"quality jpeg") == 1);
	CHECK(count(L"zzzz") == 0 && count(L"") == 0 && count(L"   ") == 0);
	CHECK(count(L"typography") > 0 && count(L"Appearance") > 5);
	CHECK(DisplayValue(*Find("EnableCaretBlink"), L"1") == L"On" && DisplayValue(*Find("DefaultFileEOL"), L"2") == L"Unix (LF)");
}

static void TestDisk()
{
	wchar_t dir[MAX_PATH];
	GetTempPathW(MAX_PATH, dir);
	const std::wstring folder = std::wstring(dir) + L"vinatext-settings-test-" + std::to_wstring(GetCurrentProcessId());
	CreateDirectoryW(folder.c_str(), nullptr);
	const std::wstring f = folder + L"\\s.json";
	unsigned long err = 0;
	std::string t;
	CHECK(!ReadTextFile(f, t, err) && err == ERROR_FILE_NOT_FOUND);
	CHECK(WriteTextFile(f, "one", true, err) && ReadTextFile(f, t, err) && t == "one");
	CHECK(WriteTextFile(f, "two", true, err) && ReadTextFile(f, t, err) && t == "two");
	CHECK(ReadTextFile(f + L".bak", t, err) && t == "one");
	for (int i = 0; i < 200; ++i) CHECK(WriteTextFile(f, std::to_string(i), true, err));
	// write failures keep the old file and leave no temporary file
	SetFileAttributesW(f.c_str(), FILE_ATTRIBUTE_READONLY);
	CHECK(!WriteTextFile(f, "x", true, err) && err != 0);
	SetFileAttributesW(f.c_str(), FILE_ATTRIBUTE_NORMAL);
	HANDLE h = CreateFileW(f.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
	CHECK(!WriteTextFile(f, "x", true, err) && err == ERROR_SHARING_VIOLATION);
	CHECK(!ReadTextFile(f, t, err));
	CloseHandle(h);
	CHECK(ReadTextFile(f, t, err) && t == "199");
	CHECK(!WriteTextFile(folder + L"\\missing\\s.json", "x", true, err) && err == ERROR_PATH_NOT_FOUND);
	WIN32_FIND_DATAW fd;
	HANDLE hf = FindFirstFileW((folder + L"\\*.tmp").c_str(), &fd);
	CHECK(hf == INVALID_HANDLE_VALUE);
	DeleteFileW(f.c_str());
	DeleteFileW((f + L".bak").c_str());
	CHECK(RemoveDirectoryW(folder.c_str()));
}

// the minimap settings (Text Editor > Minimap): all there, in their sections, with sensible limits; the old
// tracking bar setting is gone (AppSettings drops it)
static void TestMinimap()
{
	const char* ids[] = { "MinimapEnabled", "MinimapSide", "MinimapRenderMode", "MinimapSizeMode", "MinimapScale",
		"MinimapMaxColumns", "MinimapViewportVisibility", "MinimapViewportOpacity", "MinimapViewportBorder", "MinimapClickAction",
		"MinimapShowHoverLine", "MinimapShowSearch", "MinimapShowBookmarks", "MinimapShowModified", "MinimapShowDiagnostics",
		"MinimapShowSeparator", "MinimapCustomColors", "MinimapBackgroundColor", "MinimapViewportColor",
		"MinimapViewportBorderColor", "MinimapSeparatorColor", "MinimapAutoSimplify", "MinimapBlockModeLines", "MinimapDisableAboveMB" };
	for (const char* id : ids)
	{
		const Def* d = Find(id);
		CHECK(d != nullptr);
		if (!d) { printf("   missing %s\n", id); continue; }
		CHECK(d->Visible());
		CHECK(std::wstring(d->category) == L"Text Editor");
		CHECK(std::wstring(d->section).find(L"Minimap") == 0);
		CHECK(*d->description);
		// everything but the switch itself only matters when the minimap is on (colors: when custom colors are on)
		if (std::string(id) != "MinimapEnabled")
			CHECK(std::string(d->parent) == "MinimapEnabled" || std::string(d->parent) == "MinimapCustomColors" || std::string(d->parent) == "MinimapAutoSimplify");
	}
	CHECK(Find("ShowTrackingBar") == nullptr);
	CHECK(std::wstring(Find("MinimapEnabled")->def) == L"1");
	CHECK(Find("MinimapWidth") == nullptr && Find("MinimapShowOverviewRuler") == nullptr); // fixed width, no marker strip
	CHECK(Valid("MinimapScale", L"1") && Valid("MinimapScale", L"3") && !Valid("MinimapScale", L"4"));
	CHECK(Valid("MinimapViewportOpacity", L"5") && Valid("MinimapViewportOpacity", L"80") && !Valid("MinimapViewportOpacity", L"0") && !Valid("MinimapViewportOpacity", L"100"));
	CHECK(Valid("MinimapDisableAboveMB", L"0") && !Valid("MinimapDisableAboveMB", L"-1"));
	CHECK(Valid("MinimapBlockModeLines", L"100000") && !Valid("MinimapBlockModeLines", L"10"));
	CHECK(Valid("MinimapViewportColor", L"RGB(1,2,3)") && !Valid("MinimapViewportColor", L"blue"));
	CHECK(Find("MinimapSide")->Choices().size() == 2 && Find("MinimapRenderMode")->Choices().size() == 2);
	CHECK(Find("MinimapSizeMode")->Choices().size() == 3 && Find("MinimapViewportVisibility")->Choices().size() == 2);
	CHECK(Find("MinimapClickAction")->Choices().size() == 2);
	CHECK(DisplayValue(*Find("MinimapSide"), L"0") == L"Right");
	// found by searching for the word people use
	int found = 0;
	for (const Def& def : Schema()) if (Matches(L"minimap", std::wstring(def.name) + L" " + def.section + L" " + def.keywords)) ++found;
	CHECK(found >= 24);
}

int main()
{
	TestSchema(); TestValidate(); TestFile(); TestExport(); TestChangesAndSearch(); TestDisk(); TestMinimap();
	printf("%d checks, %d failed\n", g_checks, g_failed);
	return g_failed ? 1 : 0;
}
