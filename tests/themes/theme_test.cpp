/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// Unit tests of AppThemeCore.cpp (application themes): run tests/themes/run.py
#include <windows.h>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <set>
#include "AppTheme.h"
using namespace AppTheme;

static int g_checks = 0, g_failed = 0;
#define CHECK(x) do { ++g_checks; if (!(x)) { ++g_failed; printf("FAILED line %d: %s\n", __LINE__, #x); } } while (0)

static bool HasError(const std::vector<Issue>& issues)
{
	for (const Issue& i : issues) if (i.error) return true;
	return false;
}

// a theme with only the colors no rule can make
static std::string Minimal(const char* id, const char* extra = "", const char* type = "light")
{
	std::string colors;
	for (const RoleInfo& r : Roles())
		if (!*r.rule) colors += std::string(colors.empty() ? "" : ",") + "\"" + r.key + "\":\"#808080\"";
	return std::string("{\"schemaVersion\":1,\"id\":\"") + id + "\",\"name\":\"Test " + id + "\",\"type\":\"" + type + "\"" + extra +
		",\"colors\":{" + colors + "}}";
}

static void TestRoles()
{
	std::set<std::string> keys;
	int required = 0;
	for (const RoleInfo& r : Roles())
	{
		CHECK(keys.insert(r.key).second);                  // unique keys
		CHECK(FindRole(r.key) == &r);
		CHECK(&Info(r.role) == &r);
		CHECK(*r.group && *r.name);                        // a description is optional
		if (!*r.rule) ++required;
	}
	CHECK(Roles().size() == static_cast<size_t>(Role::Count));
	CHECK(FindRole("no.such.role") == nullptr);
	CHECK(required >= 1 && required <= 6);                // a theme needs only a few colors
	// every rule names roles that exist and resolves (a minimal theme fills every role)
	Definition d; std::vector<Issue> issues;
	CHECK(ParseDefinition(Minimal("minimal"), d, issues));
	Palette p; std::wstring error;
	CHECK(Resolve(d, [](const std::string&) -> const Definition* { return nullptr; }, p, error));
	CHECK(error.empty());
}

static void TestColors()
{
	COLORREF c = 0;
	CHECK(ParseHexColor("#FF8000", c) && c == RGB(255, 128, 0));
	CHECK(ParseHexColor("#ff8000", c) && c == RGB(255, 128, 0));
	CHECK(!ParseHexColor("FF8000x", c));
	CHECK(!ParseHexColor("#GG0000", c));
	CHECK(!ParseHexColor("", c));
	CHECK(!ParseHexColor("#FF80", c));
	CHECK(HexColor(RGB(1, 2, 255)) == "#0102FF");
	for (COLORREF x : { RGB(0, 0, 0), RGB(255, 255, 255), RGB(18, 52, 86), RGB(200, 100, 7) })
		CHECK(ParseHexColor(HexColor(x), c) && c == x);   // round trip
	CHECK(Mix(RGB(0, 0, 0), RGB(200, 100, 50), 0) == RGB(0, 0, 0));
	CHECK(Mix(RGB(0, 0, 0), RGB(200, 100, 50), 100) == RGB(200, 100, 50));
	const COLORREF half = Mix(RGB(0, 0, 0), RGB(200, 100, 50), 50);
	CHECK(abs(GetRValue(half) - 100) <= 1 && abs(GetGValue(half) - 50) <= 1 && abs(GetBValue(half) - 25) <= 1);
	CHECK(fabs(ContrastRatio(RGB(0, 0, 0), RGB(255, 255, 255)) - 21.0) < 0.01);
	CHECK(fabs(ContrastRatio(RGB(255, 255, 255), RGB(0, 0, 0)) - 21.0) < 0.01); // order does not matter
	CHECK(fabs(ContrastRatio(RGB(90, 90, 90), RGB(90, 90, 90)) - 1.0) < 0.01);
	CHECK(fabs(ContrastRatio(RGB(118, 118, 118), RGB(255, 255, 255)) - 4.54) < 0.05); // the WCAG example
	CHECK(RelativeLuminance(RGB(0, 0, 0)) == 0.0 && fabs(RelativeLuminance(RGB(255, 255, 255)) - 1.0) < 1e-9);
	CHECK(IsValidId("my-theme_2.dark") && !IsValidId("") && !IsValidId("a b") && !IsValidId("../x") && !IsValidId(std::string(65, 'a')));
	CHECK(!ContrastChecks().empty());
}

static void TestParse()
{
	Definition d; std::vector<Issue> issues;
	CHECK(ParseDefinition(Minimal("ok"), d, issues) && !HasError(issues));
	CHECK(d.id == "ok" && d.name == "Test ok" && !d.dark);
	// the schema
	issues.clear(); CHECK(!ParseDefinition("{not json", d, issues) && HasError(issues));
	issues.clear(); CHECK(!ParseDefinition("[1,2]", d, issues) && HasError(issues));
	issues.clear(); CHECK(!ParseDefinition("{\"id\":\"x\",\"name\":\"X\",\"colors\":{}}", d, issues)); // no schemaVersion
	issues.clear(); CHECK(!ParseDefinition("{\"schemaVersion\":99,\"id\":\"x\",\"name\":\"X\",\"colors\":{}}", d, issues)); // newer
	issues.clear(); CHECK(!ParseDefinition("{\"schemaVersion\":1,\"id\":\"bad id\",\"name\":\"X\",\"colors\":{}}", d, issues));
	issues.clear(); CHECK(!ParseDefinition("{\"schemaVersion\":1,\"id\":\"x\",\"colors\":{}}", d, issues)); // no name
	issues.clear(); CHECK(!ParseDefinition("{\"schemaVersion\":1,\"id\":\"x\",\"name\":\"X\",\"type\":\"blue\",\"colors\":{}}", d, issues));
	issues.clear(); CHECK(!ParseDefinition("{\"schemaVersion\":1,\"id\":\"x\",\"name\":\"X\",\"extends\":\"x\",\"colors\":{}}", d, issues)); // itself
	// colors
	issues.clear(); CHECK(!ParseDefinition(Minimal("c", "", "light").replace(Minimal("c").rfind("}}"), 2, ",\"accent\":\"#12345\"}}"), d, issues));
	issues.clear(); CHECK(!ParseDefinition(Minimal("c").replace(Minimal("c").rfind("}}"), 2, ",\"accent\":12}}"), d, issues));
	// unknown keys are a warning, not an error (themes of newer versions still load)
	issues.clear();
	CHECK(ParseDefinition(Minimal("w").replace(Minimal("w").rfind("}}"), 2, ",\"no.such.role\":\"#000000\"}}"), d, issues));
	CHECK(!issues.empty() && !HasError(issues));
	// comments and a byte order mark are accepted (theme files are edited by hand)
	issues.clear();
	CHECK(ParseDefinition("\xEF\xBB\xBF// my theme\n/* note: \"//\" in here */" + Minimal("cm", ",\"description\":\"a // b\""), d, issues) && !HasError(issues));
	CHECK(d.description == "a // b");
	// too large
	issues.clear();
	CHECK(!ParseDefinition(Minimal("big") + std::string(MAX_THEME_FILE_BYTES, ' '), d, issues) && HasError(issues));
	// type: given, or guessed from the background
	issues.clear(); CHECK(ParseDefinition(Minimal("dk", "", "dark"), d, issues) && d.dark);
	issues.clear();
	CHECK(ParseDefinition("{\"schemaVersion\":1,\"id\":\"g\",\"name\":\"G\",\"colors\":{\"background\":\"#101010\",\"foreground\":\"#EEEEEE\",\"accent\":\"#3388FF\"}}", d, issues));
	CHECK(d.dark);
}

static void TestWrite()
{
	Definition d; std::vector<Issue> issues;
	CHECK(ParseDefinition(Minimal("rt", ",\"author\":\"A \\\"quoted\\\" name\",\"extends\":\"base\",\"syntaxTheme\":\"monokai\"", "dark"), d, issues));
	d.colors["menu.background"] = RGB(1, 2, 3);
	const std::string text = WriteDefinition(d);
	Definition back; issues.clear();
	CHECK(ParseDefinition(text, back, issues) && !HasError(issues));
	CHECK(back.id == d.id && back.name == d.name && back.author == d.author && back.extends == d.extends &&
		back.syntaxTheme == d.syntaxTheme && back.dark == d.dark && back.colors == d.colors);
	CHECK(text.find("\"schemaVersion\": 1") != std::string::npos);
}

static void TestResolve()
{
	std::map<std::string, Definition> all;
	auto add = [&](const std::string& json)
	{
		Definition d; std::vector<Issue> i;
		const bool ok = ParseDefinition(json, d, i);
		CHECK(ok);
		if (!ok) for (const Issue& x : i) wprintf(L"   %S: %s\n", json.substr(0, 60).c_str(), x.text.c_str());
		all[d.id] = d;
	};
	auto lookup = [&](const std::string& id) -> const Definition* { auto it = all.find(id); return it == all.end() ? nullptr : &it->second; };
	add(Minimal("base"));
	add("{\"schemaVersion\":1,\"id\":\"child\",\"name\":\"C\",\"extends\":\"base\",\"colors\":{\"accent\":\"#FF0000\"}}");
	add("{\"schemaVersion\":1,\"id\":\"grandchild\",\"name\":\"G\",\"extends\":\"child\",\"colors\":{\"menu.background\":\"#00FF00\"}}");
	Palette p; std::wstring error;
	CHECK(Resolve(all["grandchild"], lookup, p, error));
	CHECK(p[Role::Accent] == RGB(255, 0, 0));          // from the parent
	CHECK(p[Role::MenuBackground] == RGB(0, 255, 0));  // its own
	CHECK(p[Role::Background] == RGB(128, 128, 128));  // from the grandparent
	// overrides (custom accent) win
	CHECK(Resolve(all["grandchild"], lookup, p, error, { { "accent", RGB(1, 2, 3) } }) && p[Role::Accent] == RGB(1, 2, 3));
	// a rule follows the color it names: the accent hover is made from the accent
	Palette p2;
	CHECK(Resolve(all["child"], lookup, p2, error, { { "accent", RGB(0, 0, 255) } }));
	CHECK(Resolve(all["child"], lookup, p, error));
	CHECK(p2[Role::AccentHover] != p[Role::AccentHover]);
	// missing base
	add("{\"schemaVersion\":1,\"id\":\"orphan\",\"name\":\"O\",\"extends\":\"nobody\",\"colors\":{}}");
	error.clear(); CHECK(!Resolve(all["orphan"], lookup, p, error) && !error.empty());
	// circular
	add("{\"schemaVersion\":1,\"id\":\"a\",\"name\":\"A\",\"extends\":\"b\",\"colors\":{}}");
	add("{\"schemaVersion\":1,\"id\":\"b\",\"name\":\"B\",\"extends\":\"a\",\"colors\":{}}");
	error.clear(); CHECK(!Resolve(all["a"], lookup, p, error) && !error.empty());
	// too deep (more than 16)
	add(Minimal("d0"));
	for (int i = 1; i <= 20; ++i)
		add("{\"schemaVersion\":1,\"id\":\"d" + std::to_string(i) + "\",\"name\":\"D\",\"extends\":\"d" + std::to_string(i - 1) + "\",\"colors\":{}}");
	error.clear(); CHECK(Resolve(all["d10"], lookup, p, error));
	error.clear(); CHECK(!Resolve(all["d20"], lookup, p, error) && !error.empty());
	// a theme without the required colors and no base cannot be resolved
	add("{\"schemaVersion\":1,\"id\":\"empty\",\"name\":\"E\",\"type\":\"light\",\"colors\":{}}");
	error.clear(); CHECK(!Resolve(all["empty"], lookup, p, error) && !error.empty());
}

static std::string ReadFile(const std::wstring& path)
{
	std::ifstream f(path, std::ios::binary);
	std::stringstream s; s << f.rdbuf(); return s.str();
}

// the themes shipped with VinaText
static void TestBuiltIns(const std::wstring& folder)
{
	std::map<std::string, Definition> all;
	WIN32_FIND_DATAW fd;
	HANDLE h = FindFirstFileW((folder + L"\\*.json").c_str(), &fd);
	CHECK(h != INVALID_HANDLE_VALUE);
	if (h == INVALID_HANDLE_VALUE) return;
	do
	{
		Definition d; std::vector<Issue> issues;
		const bool ok = ParseDefinition(ReadFile(folder + L"\\" + fd.cFileName), d, issues);
		CHECK(ok && issues.empty());
		for (const Issue& i : issues) wprintf(L"   %s: %s\n", fd.cFileName, i.text.c_str());
		std::wstring file(fd.cFileName);
		CHECK(file == std::wstring(d.id.begin(), d.id.end()) + L".json"); // the file is named after the id
		all[d.id] = d;
	} while (FindNextFileW(h, &fd));
	FindClose(h);
	printf("   %d built-in theme files\n", static_cast<int>(all.size()));
	CHECK(all.size() >= 15);
	for (const char* id : { "vinatext-light", "vinatext-dark", "midnight-blue", "one-dark", "dracula", "nord", "monokai",
		"solarized-light", "solarized-dark", "github-light", "github-dark", "tokyo-night", "gruvbox-dark",
		"high-contrast-dark", "high-contrast-light" })
		CHECK(all.count(id) == 1);
	auto lookup = [&](const std::string& id) -> const Definition* { auto it = all.find(id); return it == all.end() ? nullptr : &it->second; };
	int weak = 0;
	for (auto& t : all)
	{
		Palette p; std::wstring error;
		CHECK(Resolve(t.second, lookup, p, error));
		// the type matches the colors
		CHECK(t.second.dark == (RelativeLuminance(p[Role::Background]) < 0.18));
		// readable text: every pair the Theme Designer checks
		for (const ContrastCheck& c : ContrastChecks())
		{
			const double r = ContrastRatio(p[c.text], p[c.back]);
			const double need = t.second.highContrast ? (std::max)(c.minimum, 7.0) : c.minimum;
			if (r + 0.005 < need)
			{
				++weak;
				printf("   contrast %-20s %-28s on %-28s %.2f (needs %.1f)\n", t.first.c_str(), Info(c.text).key, Info(c.back).key, r, need);
			}
		}
	}
	CHECK(weak == 0);
}

int main(int argc, char** argv)
{
	TestRoles();
	TestColors();
	TestParse();
	TestWrite();
	TestResolve();
	if (argc > 1)
	{
		std::string a(argv[1]);
		TestBuiltIns(std::wstring(a.begin(), a.end()));
	}
	printf("%d checks, %d failed\n", g_checks, g_failed);
	return g_failed ? 1 : 0;
}
