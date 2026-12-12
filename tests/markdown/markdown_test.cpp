/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// Markdown renderer tests: CommonMark / GFM spec fixtures, unit tests, security fixtures, stress and timing.
// Built by tests/markdown/run.py with src/MarkdownRenderer.cpp and MD4C. The code highlighting tests load the
// application's Lexilla (bin/x64/<cfg>/VinaTextLexer.dll) when it is there.
#define NOMINMAX
#include <windows.h>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include "MarkdownRenderer.h"
#include "MarkdownResource.h"

using namespace Markdown;

static int g_pass = 0, g_fail = 0;
#define CHECK(cond, name) do { if (cond) ++g_pass; else { ++g_fail; std::printf("FAIL %s  (%s:%d)\n", name, __FILE__, __LINE__); } } while (0)
static bool Has(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }
static double Ms(std::chrono::steady_clock::time_point a) { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count(); }

static Options Preview() { Options o; return o; }
static std::string Body(const std::string& md, Options o = Preview(), const HighlightSet* hs = nullptr) { return Render(md, o, hs).body; }

// ------------------------------------------------------------------------------------------------ spec fixtures

static std::string ReadFile(const std::string& path)
{
	std::ifstream f(path, std::ios::binary);
	std::stringstream ss;
	ss << f.rdbuf();
	return ss.str();
}

static std::string Normalize(std::string h)
{
	// differences that are part of the VinaText output, not of the parsing
	auto erase = [&](const std::string& what) { size_t p; while ((p = h.find(what)) != std::string::npos) h.erase(p, what.size()); };
	auto replace = [&](const std::string& a, const std::string& b) { size_t p = 0; while ((p = h.find(a, p)) != std::string::npos) { h.replace(p, a.size(), b); p += b.size(); } };
	erase(" loading=\"lazy\"");
	erase(" class=\"external\"");
	replace("<pre class=\"code-block\">", "<pre>");
	replace("<div class=\"table-wrap\">", "");
	replace("</table></div>", "</table>");
	replace(" class=\"al-l\"", " align=\"left\"");
	replace(" class=\"al-c\"", " align=\"center\"");
	replace(" class=\"al-r\"", " align=\"right\"");
	replace("<hr />", "<hr>");
	replace("<br />", "<br>");
	replace(" />", ">");
	// like the normalizer of the CommonMark test suite: white space between tags removed, runs of white space
	// collapsed (except inside <pre>), white space next to tags trimmed
	std::string out;
	int pre = 0;
	for (size_t i = 0; i < h.size(); ++i)
	{
		if (h.compare(i, 4, "<pre") == 0) ++pre;
		if (h.compare(i, 6, "</pre>") == 0 && pre > 0) --pre;
		const char c = h[i];
		if (!pre && (c == ' ' || c == '\t' || c == '\n'))
		{
			size_t j = i;
			while (j < h.size() && (h[j] == ' ' || h[j] == '\t' || h[j] == '\n')) ++j;
			const bool afterTag = !out.empty() && out.back() == '>';
			const bool beforeTag = j < h.size() && h[j] == '<';
			if (!afterTag && !beforeTag && j < h.size() && !out.empty()) out += ' ';
			i = j - 1;
			continue;
		}
		out += c;
	}
	return out;
}

struct SpecResult { int total = 0, passed = 0, rawHtml = 0, rawHtmlPassed = 0, policy = 0; };

static SpecResult RunSpec(const std::string& file, bool gfm, bool verbose)
{
	SpecResult r;
	const std::string text = ReadFile(file);
	if (text.empty()) { std::printf("missing fixture %s\n", file.c_str()); ++g_fail; return r; }
	const std::string fence = "```````````````````````````````` example";
	size_t pos = 0;
	int number = 0;
	while ((pos = text.find(fence, pos)) != std::string::npos)
	{
		size_t start = text.find('\n', pos) + 1;
		size_t dot = text.find("\n.\n", start - 1);
		size_t end = text.find("\n````````````````````````````````", dot + 2);
		if (dot == std::string::npos || end == std::string::npos) break;
		std::string md = text.substr(start, dot + 1 - start);
		std::string expected = text.substr(dot + 3, end + 1 - (dot + 3));
		if (dot + 1 == start) md.clear();
		// the MD4C extension fixtures end an example with ".\n--fflags": not part of the HTML
		const size_t flagsDot = expected.find("\n.\n");
		if (flagsDot != std::string::npos) expected.resize(flagsDot + 1);
		pos = end + 10;
		++number;
		auto tabs = [](std::string s) { size_t p; while ((p = s.find("\xE2\x86\x92")) != std::string::npos) s.replace(p, 3, "\t"); return s; };
		md = tabs(md);
		expected = tabs(expected);
		Options o;
		o.sourceLines = false;
		o.headingAnchors = false;
		o.alerts = false;
		o.imageMode = ImageMode::Export;
		o.allowRemoteImages = true;
		o.allowRawHtml = true;
		o.highlight = false;
		o.tables = o.strikethrough = o.taskLists = o.autolinks = gfm;
		const bool raw = (md.find('<') != std::string::npos);
		if (verbose) std::printf("=== %s example %d\n", file.c_str(), number);
		const std::string got = Normalize(Render(md, o, nullptr).body);
		const bool ok = got == Normalize(expected);
		++r.total;
		if (expected.find("ftp://") != std::string::npos && !ok) { ++r.policy; continue; }   // ftp: is not an allowed link scheme
		if (raw) { ++r.rawHtml; if (ok) ++r.rawHtmlPassed; }
		else if (ok) ++r.passed;
		else if (verbose) std::printf("--- %s example %d\n%s\n--- expected\n%s\n--- got\n%s\n", file.c_str(), number, md.c_str(), Normalize(expected).c_str(), got.c_str());
	}
	return r;
}

// ------------------------------------------------------------------------------------------------ highlighting

static HighlightSet g_cpp;
static bool g_haveLexilla = false;

static void LoadLexilla(const std::string& root)
{
	for (const char* cfg : { "Release", "Debug" })
	{
		const std::string dll = root + "\\bin\\x64\\" + cfg + "\\VinaTextLexer.dll";
		HMODULE h = ::LoadLibraryA(dll.c_str());
		if (!h) continue;
		g_cpp.createLexer = reinterpret_cast<CreateLexerFn>(::GetProcAddress(h, "CreateLexer"));
		if (!g_cpp.createLexer) continue;
		HighlightLanguage cpp;
		cpp.id = "cpp";
		cpp.lexer = "cpp";
		cpp.keywords[0] = "int return if else for while class";
		cpp.styles[5] = { 0xFF0000, -1, 1, -1, -1 };     // SCE_C_WORD
		cpp.styles[6] = { 0x0000FF, -1, -1, -1, -1 };    // SCE_C_STRING
		cpp.styles[2] = { 0x008000, -1, -1, 1, -1 };     // SCE_C_COMMENTLINE
		g_cpp.languages.push_back(cpp);
		HighlightLanguage py;
		py.id = "python";
		py.lexer = "python";
		py.keywords[0] = "def return import";
		py.styles[5] = { 0x00AA00, -1, -1, -1, -1 };     // SCE_P_WORD
		g_cpp.languages.push_back(py);
		g_cpp.lookup = { { "cpp", 0 }, { "c++", 0 }, { "python", 1 }, { "py", 1 } };
		g_cpp.editorFore = 0x000000;
		g_cpp.editorBack = 0xFFFFFF;
		g_haveLexilla = true;
		std::printf("Lexilla: %s\n", dll.c_str());
		return;
	}
	std::printf("Lexilla not found: highlighting tests skipped\n");
}

// ------------------------------------------------------------------------------------------------ tests

static void TestBasics()
{
	const std::string md = "# Title\n\nSome *em* and **strong** and ~~gone~~ and `code`.\n\n- a\n- b\n  1. x\n  2. y\n\n---\n\n> quote\n";
	const Result r = Render(md, Preview(), nullptr);
	CHECK(Has(r.body, "<h1 id=\"title\" data-line=\"1\">Title</h1>"), "heading with id and line");
	CHECK(Has(r.body, "<p data-line=\"3\">Some <em>em</em> and <strong>strong</strong> and <del>gone</del> and <code>code</code>.</p>"), "inline formatting and line");
	CHECK(Has(r.body, "<ul data-line=\"5\">") && Has(r.body, "<ol data-line=\"7\">"), "nested lists with lines");
	CHECK(Has(r.body, "<hr>"), "rule");
	CHECK(Has(r.body, "<blockquote data-line=\"12\">"), "blockquote line");
	CHECK(r.outline.size() == 1 && r.outline[0].level == 1 && r.outline[0].line == 1 && r.outline[0].id == "title", "outline");
	CHECK(!Has(r.body, "data-line=\"  "), "no padded placeholder left");
	CHECK(Body("a\\*b \\# c") == "<p data-line=\"1\">a*b # c</p>\n", "escaped characters");
	CHECK(Has(Body("&copy; &#x1F600; &amp;"), "\xC2\xA9 \xF0\x9F\x98\x80 &amp;"), "entities decoded");
	CHECK(Has(Body("line one  \nline two"), "line one<br>\nline two"), "hard break");
	CHECK(Has(Body("    indented code\n"), "<pre class=\"code-block\" data-line=\"1\"><code>indented code\n</code></pre>"), "indented code");
	CHECK(Has(Body("<https://example.com> and www.example.org"), "<a href=\"https://example.com\" class=\"external\">https://example.com</a>"), "autolink");
	CHECK(Has(Body("www.example.org"), "href=\"http://www.example.org\""), "www autolink");
	CHECK(Has(Body("mail me@example.com"), "href=\"mailto:me@example.com\""), "email autolink");
	CHECK(Has(Body("\r\n# CRLF\r\n\r\ntext\r\n"), "<h1 id=\"crlf\" data-line=\"2\">CRLF</h1>"), "CRLF lines");
	CHECK(Has(Body("\xEF\xBB\xBF# BOM"), "<h1 id=\"bom\" data-line=\"1\">BOM</h1>"), "UTF-8 BOM skipped");
}

static void TestHeadings()
{
	const Result r = Render("# Hello World\n## Hello World\n### Tiếng Việt có dấu\n#### C++ & C# (2024)!\n##### 日本語の見出し\n###### *emph* `code`\n# \n", Preview(), nullptr);
	CHECK(r.outline.size() == 7, "seven headings");
	if (r.outline.size() == 7)
	{
		CHECK(r.outline[0].id == "hello-world" && r.outline[1].id == "hello-world-1", "duplicate anchors");
		CHECK(r.outline[2].id == "tiếng-việt-có-dấu", "Vietnamese anchor");
		CHECK(r.outline[3].id == "c--c-2024", "punctuation removed");
		CHECK(r.outline[4].id == "日本語の見出し", "CJK anchor");
		CHECK(r.outline[5].text == "emph code" && r.outline[5].id == "emph-code", "inline markup in heading text");
		CHECK(r.outline[6].id == "section", "empty heading anchor");
		CHECK(r.outline[2].level == 3 && r.outline[2].line == 3, "level and line");
	}
	std::map<std::string, int> used;
	CHECK(Slugify("A", used) == "a" && Slugify("a", used) == "a-1" && Slugify("a-1", used) == "a-1-1", "slug collisions");
	CHECK(Has(Body("Setext\n======\n"), "<h1 id=\"setext\" data-line=\"1\">Setext</h1>"), "setext heading");
	CHECK(Has(Body("[go](#hello-world)\n\n# Hello World"), "href=\"#hello-world\""), "anchor link kept");
}

static void TestTablesAndTasks()
{
	const std::string b = Body("| Left | Center | Right |\n|:-----|:------:|------:|\n| a | b | c |\n| d | e | f |\n");
	CHECK(Has(b, "<div class=\"table-wrap\"><table data-line=\"1\">"), "table wrapper");
	CHECK(Has(b, "<th class=\"al-l\">Left</th>") && Has(b, "<th class=\"al-c\">Center</th>") && Has(b, "<td class=\"al-r\">f</td>"), "alignment");
	CHECK(Has(b, "<tr data-line=\"4\">"), "row line");
	const std::string t = Body("- [ ] todo\n- [x] done\n- [X] also\n");
	CHECK(Has(t, "<li class=\"task-list-item\" data-line=\"1\"><input type=\"checkbox\" class=\"task-list-item-checkbox\" disabled>"), "unchecked task");
	CHECK(Has(t, "<li class=\"task-list-item\" data-line=\"2\"><input type=\"checkbox\" class=\"task-list-item-checkbox\" disabled checked>"), "checked task");
	Options plain;
	plain.tables = plain.taskLists = false;
	CHECK(!Has(Body("| a |\n|---|\n| b |", plain), "<table"), "tables can be turned off");
	const std::string big = [] { std::string s = "|"; for (int c = 0; c < 50; ++c) s += " h" + std::to_string(c) + " |"; s += "\n|"; for (int c = 0; c < 50; ++c) s += "---|"; s += "\n"; for (int r = 0; r < 2000; ++r) { s += "|"; for (int c = 0; c < 50; ++c) s += " v |"; s += "\n"; } return s; }();
	const auto t0 = std::chrono::steady_clock::now();
	const Result rb = Render(big, Preview(), nullptr);
	std::printf("     large table (2000 x 50, %zu KB): %.1f ms\n", big.size() / 1024, Ms(t0));
	CHECK(rb.ok && Has(rb.body, "<tr data-line=\"2002\">"), "large table");
}

static void TestCode()
{
	const std::string b = Body("```cpp\nint main() { return \"<x>\"; }\n```\n");
	CHECK(Has(b, "<pre class=\"code-block\" data-line=\"1\"><code class=\"language-cpp\">int main() { return &quot;&lt;x&gt;&quot;; }\n</code></pre>"), "code without highlighting is escaped");
	CHECK(Has(Body("```\n<script>alert(1)</script>\n```"), "&lt;script&gt;alert(1)&lt;/script&gt;"), "script in code block is text");
	CHECK(Has(Body("~~~ {.python title=x}\nx\n~~~"), "<code class=\"language-python\">"), "info string: first word as language");
	CHECK(Has(Body("```\"><script>\nx\n```"), "class=\"language-&quot;&gt;&lt;script&gt;\""), "info string escaped");
	if (!g_haveLexilla) return;
	const Result r = Render("```cpp\n// note\nint x = 1; return \"s\";\n```\n\n```py\ndef f(): return 1\n```\n\n```unknownlang\nint x\n```\n", Preview(), &g_cpp);
	CHECK(Has(r.body, "<span class=\"hl0-5\">int</span>") && Has(r.body, "<span class=\"hl0-5\">return</span>"), "C++ keywords highlighted");
	CHECK(Has(r.body, "<span class=\"hl0-6\">&quot;s&quot;</span>"), "C++ string highlighted and escaped");
	CHECK(Has(r.body, "<span class=\"hl0-2\">// note\n</span>") || Has(r.body, "<span class=\"hl0-2\">// note</span>"), "C++ comment highlighted");
	CHECK(Has(r.body, "<span class=\"hl1-5\">def</span>"), "Python keyword highlighted (alias py)");
	CHECK(Has(r.body, "<code class=\"language-unknownlang\">int x\n</code>"), "unknown language plain");
	CHECK(Has(r.codeCss, ".hl0-5{color:#0000ff;font-weight:bold;}") && Has(r.codeCss, ".hl0-2{color:#008000;font-style:italic;}"), "highlight CSS of used styles");
	CHECK(!Has(r.codeCss, ".hl1-6"), "no CSS for unused styles");
	CHECK(r.codeBlocks == 3 && r.highlightedBlocks == 2, "code block counts");
	CHECK(Has(Body("```c++\nint\n```", Preview(), &g_cpp), "hl0-5"), "fence alias c++");
	CHECK(Has(Body("```{.cpp}\nint\n```", Preview(), &g_cpp), "hl0-5"), "fence {.cpp}");
	const std::string unicode = Body("```cpp\nint việt = 1; // 日本語 😀\n```", Preview(), &g_cpp);
	CHECK(Has(unicode, "việt") && Has(unicode, "日本語 😀"), "Unicode in highlighted code");
	std::string huge = "```cpp\n";
	for (int i = 0; i < 40000; ++i) huge += "int value" + std::to_string(i) + " = " + std::to_string(i) + "; // comment\n";
	huge += "```\n";
	auto t0 = std::chrono::steady_clock::now();
	const Result rh = Render(huge, Preview(), &g_cpp);
	std::printf("     code block over the highlight limit (%zu KB): %.1f ms, highlighted %d\n", huge.size() / 1024, Ms(t0), rh.highlightedBlocks);
	CHECK(rh.highlightedBlocks == 0, "huge code block not highlighted");
	std::string many;
	for (int i = 0; i < 300; ++i) many += "```cpp\nfor (int i = 0; i < n; ++i) { if (a[i]) return \"x\"; } // loop\n```\n\n";
	t0 = std::chrono::steady_clock::now();
	const Result rm = Render(many, Preview(), &g_cpp);
	std::printf("     300 highlighted code blocks: %.1f ms\n", Ms(t0));
	CHECK(rm.highlightedBlocks == 300, "many highlighted blocks");
}

static void TestUrls()
{
	struct { const char* url; UrlKind kind; } cases[] = {
		{ "#top", UrlKind::Anchor }, { "docs/setup.md", UrlKind::Relative }, { "../img/a b.png", UrlKind::Relative }, { "/root.md", UrlKind::Relative },
		{ "https://example.com", UrlKind::Web }, { "HTTP://EXAMPLE.COM", UrlKind::Web }, { "//evil.example/x.png", UrlKind::Web },
		{ "mailto:a@b.c", UrlKind::Mail }, { "C:\\Windows\\win.ini", UrlKind::LocalAbsolute }, { "c:/x.png", UrlKind::LocalAbsolute },
		{ "\\\\server\\share\\x", UrlKind::LocalAbsolute }, { "file:///C:/secret.txt", UrlKind::LocalAbsolute },
		{ "data:image/png;base64,AAAA", UrlKind::Data }, { "javascript:alert(1)", UrlKind::Unsafe }, { "JaVaScRiPt:alert(1)", UrlKind::Unsafe },
		{ "  javascript:alert(1)", UrlKind::Unsafe }, { "java\tscript:alert(1)", UrlKind::Unsafe }, { "vbscript:msgbox", UrlKind::Unsafe },
		{ "ms-settings:privacy", UrlKind::Unsafe }, { "search-ms:query=x", UrlKind::Unsafe }, { "foo:bar", UrlKind::Unsafe },
		{ ":nothing", UrlKind::Unsafe }, { "a/b:c", UrlKind::Relative }, { "x\x01y", UrlKind::Unsafe },
	};
	for (const auto& c : cases)
	{
		const bool ok = ClassifyUrl(c.url) == c.kind;
		if (!ok) std::printf("     url: %s\n", c.url);
		CHECK(ok, "URL classification");
	}
	CHECK(IsSafeDataImage("data:image/png;base64,AAA") && IsSafeDataImage("data:image/svg+xml,<svg/>") && !IsSafeDataImage("data:text/html,<script>") && !IsSafeDataImage("data:image/pngx,"), "data images");
	CHECK(PercentDecode(PercentEncodePath("a b/ảnh 1.png")) == "a b/ảnh 1.png" && PercentEncodePath("a b") == "a%20b", "percent encoding");
	const std::string l = Body("[rel](<docs/a b.md>) [web](https://x.org \"T\") [js](javascript:alert(1)) [ent](jav&#x61;script:alert(1)) [file](file:///C:/x) [anchor](#a)");
	CHECK(Has(l, "<a href=\"https://vinatext.md/link/docs%2Fa%20b.md\">rel</a>"), "relative link through the host");
	CHECK(Has(l, "<a href=\"https://x.org\" title=\"T\" class=\"external\">web</a>"), "web link");
	CHECK(!Has(l, "javascript") && Has(l, "<span class=\"md-link-blocked\" title=\"Link not allowed\">js</span>") && Has(l, ">ent</span>"), "javascript links removed (also entity encoded)");
	CHECK(Has(l, "href=\"https://vinatext.md/link/file%3A%2F%2F%2FC%3A%2Fx\""), "local link through the host");
	Options e; e.imageMode = ImageMode::Export;
	const std::string le = Body("[rel](docs/a.md) [file](file:///C:/x)", e);
	CHECK(Has(le, "href=\"docs/a.md\"") && !Has(le, "C:") && Has(le, "md-link-blocked"), "export: relative kept, private path removed");
}

static void TestImages()
{
	const Result r = Render("![logo](<images/logo 1.png> \"Logo\") ![remote](https://tracker.example/p.gif) ![data](data:image/png;base64,iVBOR) ![bad](javascript:x) ![abs](C:\\pics\\a.png) ![**rich** alt](x.png)", Preview(), nullptr);
	CHECK(Has(r.body, "<img src=\"https://vinatext.md/res/images%2Flogo%201.png\" alt=\"logo\" title=\"Logo\" loading=\"lazy\">") || Has(r.body, "res/images%2Flogo"), "relative image through the resource address");
	CHECK(!Has(r.body, "<img src=\"https://tracker.example") && Has(r.body, "<a class=\"md-image-blocked external\" href=\"https://tracker.example/p.gif\""), "remote image not loaded by default");
	CHECK(Has(r.body, "<img src=\"data:image/png;base64,iVBOR\""), "data image");
	CHECK(Has(r.body, "<span class=\"md-image-blocked\" title=\"Image not allowed\">bad</span>"), "javascript image blocked");
	CHECK(Has(r.body, "res/C%3A%5Cpics%5Ca.png"), "absolute image goes to the host check");
	CHECK(Has(r.body, "alt=\"rich alt\""), "alt text is plain");
	CHECK(r.blockedImages == 2, "blocked image count");
	Options remote; remote.allowRemoteImages = true;
	CHECK(Has(Body("![r](https://x.example/p.png)", remote), "<img src=\"https://x.example/p.png\""), "remote images when allowed");
	Options e; e.imageMode = ImageMode::Export;
	const std::string ex = Body("![a](img/a.png) ![b](C:\\Users\\me\\b.png) ![c](file:///C:/c.png)", e);
	CHECK(Has(ex, "<img src=\"img/a.png\"") && !Has(ex, "Users") && !Has(ex, "file:"), "export: no private paths");
}

static void TestRawHtml()
{
	const std::string off = Body("<script>alert(1)</script>\n\nText <b onclick=\"x()\">bold</b> <img src=x onerror=alert(1)>");
	CHECK(!Has(off, "<script") && Has(off, "&lt;script&gt;alert(1)&lt;/script&gt;") && !Has(off, "<b ") && !Has(off, "<img"), "raw HTML is text by default");
	Options on; on.allowRawHtml = true;
	struct { const char* html; const char* mustNot; const char* must; } cases[] = {
		{ "<script>alert(1)</script>after", "alert", "after" },
		{ "<SCRIPT SRC=//evil/x.js></SCRIPT>ok", "evil", "ok" },
		{ "<img src=x onerror=alert(1)>", "onerror", "<img src=\"https://vinatext.md/res/x\"" },
		{ "<a href=\"javascript:alert(1)\">x</a>", "javascript", "<a>x</a>" },
		{ "<a href=\"jav&#x09;ascript:alert(1)\">x</a>", "ascript", "<a>x</a>" },
		{ "<a href=\"https://ok.example\" onmouseover=\"x()\" style=\"position:fixed\">x</a>", "onmouseover", "href=\"https://ok.example\"" },
		{ "<iframe src=\"https://evil\"></iframe>ok", "iframe", "ok" },
		{ "<object data=x></object><embed src=x>ok", "embed", "ok" },
		{ "<svg onload=alert(1)><circle/></svg>ok", "svg", "ok" },
		{ "<style>body{display:none}</style>ok", "display", "ok" },
		{ "<!-- comment --><p>ok</p>", "comment", "<p>ok</p>" },
		{ "<details open><summary>More</summary>Body</details>", "onclick", "<details open=\"\"><summary>More</summary>" },
		{ "<form action=x><input name=a></form>ok", "input", "ok" },
		{ "<meta http-equiv=refresh content=\"0;url=https://evil\">ok", "refresh", "ok" },
		{ "<base href=\"https://evil/\">ok", "base", "ok" },
		{ "<div id=\"vt-content\" class=\"x\">ok</div>", "vt-content", "<div>ok</div>" },
		{ "<img src=\"https://tracker/p.gif\" alt=\"t\">", "tracker", "md-image-blocked" },
		{ "<p>unclosed <b>bold", "onerror", "<b>bold" },
		{ "<scr<script>ipt>alert(1)</script>", "<script", "" },
		{ "a < b > c & d &amp; e", "<b", "a &lt; b &gt; c &amp; d &amp; e" },
	};
	for (const auto& c : cases)
	{
		const std::string got = SanitizeHtml(c.html, on);
		const bool ok = !Has(got, c.mustNot) && Has(got, c.must);
		if (!ok) std::printf("     sanitize: %s -> %s\n", c.html, got.c_str());
		CHECK(ok, "sanitizer");
	}
	const std::string block = Body("<div align=\"center\">\n<img src=\"logo.png\" width=\"100\" onerror=\"x\">\n</div>\n\n*md*", on);
	CHECK(Has(block, "<div align=\"center\">") && Has(block, "width=\"100\"") && !Has(block, "onerror") && Has(block, "<em>md</em>"), "raw HTML block sanitized");
}

static void TestAlerts()
{
	const std::string n = Body("> [!NOTE]\n> Useful information.\n");
	CHECK(Has(n, "<div class=\"markdown-alert markdown-alert-note\" data-line=\"1\">\n<p class=\"markdown-alert-title\">Note</p>\n<p data-line=\"1\">Useful information.</p>\n</div>"), "note alert");
	CHECK(Has(Body("> [!warning]\n> Careful"), "markdown-alert-warning"), "lower case alert");
	CHECK(Has(Body("> [!TIP]\n>\n> Para"), "markdown-alert-tip\" data-line=\"1\">\n<p class=\"markdown-alert-title\">Tip</p>\n<p data-line=\"3\">Para</p>"), "alert with marker paragraph");
	CHECK(!Has(Body("> [!NOTE] text on the same line"), "markdown-alert"), "marker with text is a quote");
	CHECK(!Has(Body("> [!UNKNOWN]\n> x"), "markdown-alert"), "unknown alert type is a quote");
	Options off; off.alerts = false;
	CHECK(!Has(Body("> [!NOTE]\n> x", off), "markdown-alert"), "alerts can be turned off");
	CHECK(Has(Body("- > [!CAUTION]\n  > nested"), "markdown-alert-caution"), "alert inside a list");
}

static void TestMalformedAndStress()
{
	const char* nasty[] = { "```", "```\nunclosed", "[a](", "![", "<", "*_*_*_", "|||\n|-|-|", "- [", "> > > > >", "\x00\x01\x02", "&#;&#x;&#99999999999;", "[x]: <>\n[x]" };
	bool fine = true;
	for (const char* s : nasty) fine = Render(std::string(s, std::strlen(s) + (s[0] == 0 ? 3 : 0)), Preview(), nullptr).ok && fine;
	CHECK(fine, "malformed input");
	std::string nested, quotes, emph, brackets;
	for (int i = 0; i < 5000; ++i) { nested += std::string(static_cast<size_t>(i % 200) * 2, ' ') + "- item\n"; }
	for (int i = 0; i < 2000; ++i) quotes += ">";
	quotes += " deep\n";
	for (int i = 0; i < 30000; ++i) emph += "*a ";
	for (int i = 0; i < 30000; ++i) brackets += "[";
	auto t0 = std::chrono::steady_clock::now();
	CHECK(Render(nested, Preview(), nullptr).ok, "deeply nested lists");
	std::printf("     5000 nested list items: %.1f ms\n", Ms(t0));
	t0 = std::chrono::steady_clock::now();
	CHECK(Render(quotes, Preview(), nullptr).ok, "2000 nested quotes");
	std::printf("     2000 nested quotes: %.1f ms\n", Ms(t0));
	t0 = std::chrono::steady_clock::now();
	CHECK(Render(emph, Preview(), nullptr).ok && Render(brackets, Preview(), nullptr).ok, "pathological emphasis and brackets");
	std::printf("     pathological emphasis and brackets: %.1f ms\n", Ms(t0));

	// a large document: headings, paragraphs, lists, tables, code
	std::string doc;
	for (int s = 0; s < 3000; ++s)
	{
		doc += "## Section " + std::to_string(s) + "\n\nParagraph with *emphasis*, `code`, a [link](https://example.com/" + std::to_string(s) + ") and Unicode: Tiếng Việt, 日本語, Ελληνικά.\n\n";
		doc += "- one\n- two\n  - three\n\n| a | b |\n|---|---|\n| 1 | 2 |\n\n```cpp\nint f() { return " + std::to_string(s) + "; }\n```\n\n";
	}
	t0 = std::chrono::steady_clock::now();
	const Result r = Render(doc, Preview(), g_haveLexilla ? &g_cpp : nullptr);
	const double ms = Ms(t0);
	std::printf("     large document: %zu KB, 3000 headings, 3000 code blocks: %.1f ms (%s)\n", doc.size() / 1024, ms, g_haveLexilla ? "highlighted" : "plain");
	CHECK(r.ok && r.outline.size() == 3000 && r.outline.back().id == "section-2999", "large document outline");
	std::string big;
	while (big.size() < 8 * 1024 * 1024) big += "Lorem ipsum dolor sit amet, **consectetur** adipiscing elit. Sed do eiusmod tempor.\n\n";
	t0 = std::chrono::steady_clock::now();
	const Result rb = Render(big, Preview(), nullptr);
	std::printf("     8 MB of paragraphs: %.1f ms, HTML %zu KB\n", Ms(t0), rb.body.size() / 1024);
	CHECK(rb.ok, "8 MB document");
}

static void TestPage()
{
	ThemeColors dark; dark.dark = true; dark.background = 0x1E1E1E; dark.text = 0xD4D4D4;
	Appearance a; a.fontFamily = "Segoe UI\"; } body { display:none } x{\"";
	const std::string css = BuildCss(dark, a);
	CHECK(Has(css, "color-scheme:dark") && Has(css, "background:#1e1e1e") && Has(css, "color:#d4d4d4"), "theme colors in CSS");
	CHECK(!Has(css, "} body") && Has(css, "font-family:\"Segoe UI  body  display:none  x\",system-ui"), "font family cannot inject CSS");
	CHECK(Has(css, "@media print{html,body{background:#fff!important"), "print stylesheet");
	ThemeColors light;
	CHECK(Has(BuildCss(light, Appearance()), "color-scheme:light") && !Has(BuildCss(light, Appearance()), "[class^=\"hl\"]"), "light theme keeps syntax colors when printing");
	Options o;
	const std::string csp = BuildCsp(o);
	CHECK(Has(csp, "script-src 'none'") && Has(csp, "img-src https://vinatext.md data:;") && Has(csp, "frame-src 'none'") && Has(csp, "default-src 'none'"), "CSP");
	o.allowRemoteImages = true;
	CHECK(Has(BuildCsp(o), "https: http:"), "CSP with remote images");
	const std::string page = BuildPage("A <b>\"title\"", css, ".x{}", "<p>x</p>", csp);
	CHECK(Has(page, "<title>A &lt;b&gt;&quot;title&quot;</title>") && Has(page, "<style id=\"vt-code\">\n.x{}") && Has(page, "id=\"vt-content\""), "page");
	CHECK(JsonString("a\"b\\c\n</script>\xE2\x80\xA8") == "\"a\\\"b\\\\c\\n\\u003c/script>\\u2028\"", "JavaScript string");
}

static void WriteFileW(const std::wstring& path, const std::string& data)
{
	HANDLE h = ::CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
	DWORD n = 0;
	if (h != INVALID_HANDLE_VALUE) { ::WriteFile(h, data.data(), static_cast<DWORD>(data.size()), &n, nullptr); ::CloseHandle(h); }
}

static void TestLocalResources()
{
	wchar_t temp[MAX_PATH];
	::GetTempPathW(MAX_PATH, temp);
	const std::wstring root = std::wstring(temp) + L"vt-md-res-" + std::to_wstring(::GetCurrentProcessId());
	const std::wstring doc = root + L"\\doc folder", outside = root + L"\\outside";
	::CreateDirectoryW(root.c_str(), nullptr);
	::CreateDirectoryW(doc.c_str(), nullptr);
	::CreateDirectoryW((doc + L"\\images").c_str(), nullptr);
	::CreateDirectoryW(outside.c_str(), nullptr);
	WriteFileW(doc + L"\\images\\a b.png", "PNGDATA");
	WriteFileW(doc + L"\\images\\\x1EA3nh.png", "UNICODE");        // ảnh.png
	WriteFileW(doc + L"\\secret.txt", "secret");
	WriteFileW(doc + L"\\big.png", std::string(5000, 'x'));
	WriteFileW(doc + L"\\other.md", "# other");
	WriteFileW(outside + L"\\x.png", "OUTSIDE");
	// a junction inside the document folder that leads outside (no administrator rights needed)
	const std::wstring cmd = L"cmd /c mklink /J \"" + doc + L"\\link\" \"" + outside + L"\" >nul";
	STARTUPINFOW si = { sizeof(si) };
	PROCESS_INFORMATION pi = {};
	std::wstring cmdLine = cmd;
	if (::CreateProcessW(nullptr, &cmdLine[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
	{
		::WaitForSingleObject(pi.hProcess, 10000);
		::CloseHandle(pi.hProcess);
		::CloseHandle(pi.hThread);
	}
	const bool junction = (::GetFileAttributesW((doc + L"\\link").c_str()) & FILE_ATTRIBUTE_REPARSE_POINT) != 0 && ::GetFileAttributesW((doc + L"\\link").c_str()) != INVALID_FILE_ATTRIBUTES;
	const std::string docUtf8 = WideToUtf8(doc), outsideUtf8 = WideToUtf8(outside);
	auto load = [&](const std::string& a, LocalPolicy p = LocalPolicy::DocumentFolder) { return LoadImageFile(doc, a, p, 4096); };
	CHECK(load("images/a b.png").status == 200 && load("images/a b.png").data == "PNGDATA" && load("images/a b.png").contentType == L"image/png", "relative image with a space");
	CHECK(load("images/a%20b.png").status == 200 && load("./images/../images/a%20b.png?x=1#y").status == 200, "percent encoded, dot segments, query");
	CHECK(load("images/\xE1\xBA\xA3nh.png").data == "UNICODE" && load("images/%E1%BA%A3nh.png").data == "UNICODE", "Unicode file name");
	CHECK(load("/images/a b.png").status == 200, "leading slash: document folder");
	CHECK(load("../outside/x.png").status == 403 && load("..\\outside\\x.png").status == 403, "parent folder refused");
	CHECK(load("../outside/x.png", LocalPolicy::AnyLocal).status == 200, "parent folder with any local folder allowed");
	CHECK(load(outsideUtf8 + "\\x.png").status == 403 && load(outsideUtf8 + "\\x.png", LocalPolicy::AnyLocal).status == 200, "absolute path and policy");
	CHECK(load("file:///" + docUtf8 + "/images/a%20b.png").status == 200, "file: address inside");
	CHECK(load("file://server/share/x.png", LocalPolicy::AnyLocal).status == 403 && load("\\\\server\\share\\x.png", LocalPolicy::AnyLocal).status == 403, "network paths refused");
	CHECK(load("\\\\?\\" + docUtf8 + "\\images\\a b.png", LocalPolicy::AnyLocal).status == 403 && load("\\\\.\\PhysicalDrive0", LocalPolicy::AnyLocal).status == 403, "device paths refused");
	CHECK(load("images/a b.png:stream").status == 403 && load("images/a*.png").status == 403, "streams and wildcards refused");
	CHECK(load("secret.txt").status == 403 && load("CON").status == 403, "only image files");
	CHECK(load("missing.png").status == 404, "missing image");
	CHECK(load("big.png").status == 413, "size limit");
	CHECK(load("images/a b.png", LocalPolicy::None).status == 403, "local images turned off");
	CHECK(LoadImageFile(L"", "images/a b.png", LocalPolicy::AnyLocal, 4096).status == 403, "unsaved document: no relative images");
	if (junction) CHECK(load("link/x.png").status == 403 && load("link/x.png", LocalPolicy::AnyLocal).status == 200, "junction leading outside refused");
	else std::printf("     junction not created: test skipped\n");
	const LocalPath link = ResolveLocalPath(doc, "other.md#part%20two", LocalPolicy::AnyLocal, false);
	CHECK(link.ok && link.fragment == "part two" && link.path == doc + L"\\other.md", "link with fragment");
	const LocalPath dir = ResolveLocalPath(doc, "images/", LocalPolicy::AnyLocal, false);
	CHECK(dir.ok && dir.directory, "link to a folder");
	CHECK(ResolveLocalPath(doc, "nothing.md", LocalPolicy::AnyLocal, false).missing, "link to a missing file");
	::RemoveDirectoryW((doc + L"\\link").c_str());
	for (const wchar_t* f : { L"\\images\\a b.png", L"\\images\\\x1EA3nh.png", L"\\secret.txt", L"\\big.png", L"\\other.md" }) ::DeleteFileW((doc + f).c_str());
	::DeleteFileW((outside + L"\\x.png").c_str());
	::RemoveDirectoryW((doc + L"\\images").c_str());
	::RemoveDirectoryW(doc.c_str());
	::RemoveDirectoryW(outside.c_str());
	::RemoveDirectoryW(root.c_str());
}

int main(int argc, char** argv)
{
	SetConsoleOutputCP(CP_UTF8);
	std::setvbuf(stdout, nullptr, _IONBF, 0);
	const std::string root = argc > 1 ? argv[1] : ".";
	const bool verbose = argc > 2 && std::string(argv[2]) == "--verbose";
	LoadLexilla(root);
	TestBasics();
	TestHeadings();
	TestTablesAndTasks();
	TestCode();
	TestUrls();
	TestImages();
	TestRawHtml();
	TestAlerts();
	TestMalformedAndStress();
	TestPage();
	TestLocalResources();

	const std::string fixtures = root + "\\tests\\markdown\\fixtures\\";
	struct { const char* file; bool gfm; } specs[] = { { "spec.txt", false }, { "spec-tables.txt", true }, { "spec-strikethrough.txt", true }, { "spec-tasklists.txt", true }, { "spec-permissive-autolinks.txt", true } };
	for (const auto& s : specs)
	{
		const SpecResult r = RunSpec(fixtures + s.file, s.gfm, verbose);
		const int plain = r.total - r.rawHtml - r.policy;
		std::printf("spec %-30s %3d/%3d examples without raw HTML match, raw HTML examples (sanitized) %d/%d, policy differences %d\n", s.file, r.passed, plain, r.rawHtmlPassed, r.rawHtml, r.policy);
		CHECK(plain == 0 || r.passed * 100 >= plain * 97, "spec conformance (97% of the examples without raw HTML)");
	}
	std::printf("%d passed, %d failed\n", g_pass, g_fail);
	return g_fail ? 1 : 0;
}
