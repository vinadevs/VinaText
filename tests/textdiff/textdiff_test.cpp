/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// Tests of the Text Compare engine (src/TextDiff.cpp). Built and run by tests/textdiff/run.py.
// Every comparison is also checked by rebuilding the modified text from the original and the result (test code only:
// the application never applies a difference to anything).
#include <windows.h>
#include "TextDiff.h"

#include <algorithm>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

using namespace TextDiff;

static int g_pass = 0, g_fail = 0;
static void Check(bool ok, const char* name, const std::string& detail = std::string())
{
	if (ok) ++g_pass;
	else { ++g_fail; printf("FAIL %s %s\n", name, detail.c_str()); }
}

static std::string LineWithEnding(const Text& t, size_t i)
{
	const Span s = t.Line(i), e = t.LineEnding(i);
	return std::string(s.p, s.n) + std::string(e.p, e.n);
}

// the modified text rebuilt from the original and the operations (exact options: equal lines are equal bytes)
static bool Rebuild(const Text& a, const Text& b, const Result& r, std::string* why = nullptr)
{
	std::string out;
	uint32_t pa = 0, pb = 0;
	for (const Op& op : r.ops)
	{
		if (op.kind == Kind::Equal || op.kind == Kind::Delete || op.kind == Kind::IgnoredA) { if (op.a != pa) { if (why) *why = "a position"; return false; } pa += op.count; }
		if (op.kind == Kind::Equal || op.kind == Kind::Insert || op.kind == Kind::IgnoredB) { if (op.b != pb) { if (why) *why = "b position"; return false; } pb += op.count; }
		for (uint32_t t = 0; t < op.count; ++t)
		{
			if (op.kind == Kind::Equal) out += LineWithEnding(a, op.a + t);
			else if (op.kind == Kind::Insert || op.kind == Kind::IgnoredB) out += LineWithEnding(b, op.b + t);
		}
	}
	if (pa != a.LineCount() || pb != b.LineCount()) { if (why) *why = "not all lines"; return false; }
	if (out != b.Utf8()) { if (why) *why = "text differs"; return false; }
	return true;
}

// applies a unified diff to the original (test code)
static bool ApplyUnified(const Text& a, const std::string& diff, std::string& out)
{
	std::vector<std::string> lines;
	size_t s = 0;
	while (s < diff.size()) { size_t e = diff.find('\n', s); if (e == std::string::npos) e = diff.size(); lines.push_back(diff.substr(s, e - s)); s = e + 1; }
	size_t pos = 0;   // next line of a to copy
	out.clear();
	bool lastEmitted = false;   // the line before was written to out
	for (size_t i = 2; i < lines.size(); ++i)
	{
		const std::string& l = lines[i];
		if (l.compare(0, 2, "@@") == 0)
		{
			int a0 = 0;
			sscanf_s(l.c_str(), "@@ -%d", &a0);
			size_t start = static_cast<size_t>(a0);
			// "-a0,0": no line of a: the hunk goes after line a0
			if (l.find(",0 ") == std::string::npos || l.find(",0 ") > l.find('+')) start = a0 > 0 ? static_cast<size_t>(a0 - 1) : 0;
			while (pos < start) out += LineWithEnding(a, pos++);
			continue;
		}
		if (l.compare(0, 2, "\\ ") == 0)
		{
			// the line before had no line ending
			if (lastEmitted && !out.empty() && out.back() == '\n') out.pop_back();
			continue;
		}
		const char sign = l.empty() ? ' ' : l[0];
		const std::string text = l.substr(1);
		if (sign == ' ' || sign == '-')
		{
			const Span sp = a.Line(pos);
			if (std::string(sp.p, sp.n) != text) return false;
			if (sign == ' ') out += text + "\n";
			lastEmitted = sign == ' ';
			++pos;
		}
		else if (sign == '+') { out += text + "\n"; lastEmitted = true; }
	}
	while (pos < a.LineCount()) out += LineWithEnding(a, pos++);
	return true;
}

static std::unique_ptr<Result> Run(const std::string& x, const std::string& y, const Options& o = Options(), Algorithm alg = Algorithm::Patience,
	InlineMode mode = InlineMode::Words, Limits limits = Limits())
{
	Text a(x), b(y);
	return Compare(a, b, o, alg, mode, limits, nullptr);
}

static size_t LcsLength(const std::vector<int>& x, const std::vector<int>& y)
{
	std::vector<std::vector<size_t>> d(x.size() + 1, std::vector<size_t>(y.size() + 1, 0));
	for (size_t i = 1; i <= x.size(); ++i)
		for (size_t j = 1; j <= y.size(); ++j)
			d[i][j] = x[i - 1] == y[j - 1] ? d[i - 1][j - 1] + 1 : (std::max)(d[i - 1][j], d[i][j - 1]);
	return d[x.size()][y.size()];
}

static std::string Ranges(const Result& r, const Text& t, bool sideA, uint32_t line)
{
	const uint32_t pi = sideA ? r.pairOfA[line] : r.pairOfB[line];
	if (pi == NONE) return "<unpaired>";
	const Pair& p = r.pairs[pi];
	if (!p.inlineDone) return "<whole>";
	std::string s;
	const Span l = t.Line(line);
	const uint32_t first = sideA ? p.aFirst : p.bFirst, count = sideA ? p.aCount : p.bCount;
	for (uint32_t i = 0; i < count; ++i)
	{
		const Range& g = r.ranges[first + i];
		if (!s.empty()) s += "|";
		s += std::string(l.p + g.start, g.end - g.start);
	}
	return s;
}

int main()
{
	// ---------------------------------------------------------------- texts and lines
	{
		Text t("a\r\nb\nc\rd");
		Check(t.LineCount() == 4, "lines of mixed endings");
		Check(t.CountCRLF() == 1 && t.CountLF() == 1 && t.CountCR() == 1, "line ending counts");
		Check(!t.HasFinalLineEnding(), "no final line ending");
		Check(std::string(t.LineEnding(0).p, t.LineEnding(0).n) == "\r\n", "CRLF ending");
		Check(Text("").LineCount() == 0, "empty text has no line");
		Check(Text("\n").LineCount() == 1 && Text("x\n").LineCount() == 1 && Text("x").LineCount() == 1, "final line ending makes no empty line");
	}
	// ---------------------------------------------------------------- identical and empty
	{
		auto r = Run("a\nb\nc\n", "a\nb\nc\n");
		Check(r->changes.empty() && r->stats.identicalText && r->stats.unchanged == 3, "identical files");
		r = Run("", "");
		Check(r->changes.empty() && r->stats.identicalText && r->ops.empty(), "two empty files");
		r = Run("", "x\ny\n");
		Check(r->changes.size() == 1 && r->stats.inserted == 2 && r->stats.deleted == 0, "empty original");
		r = Run("x\ny\n", "");
		Check(r->changes.size() == 1 && r->stats.deleted == 2, "empty modified");
	}
	// ---------------------------------------------------------------- added, deleted, modified, groups
	{
		Text a("1\n2\n3\n4\n5\n6\n7\n8\n9\n"), b("1\n2\nX\n3\n4\n6\n7\n8b\n9\n10\n");
		auto r = Compare(a, b, Options(), Algorithm::Patience, InlineMode::Words, Limits());
		Check(r->changes.size() == 4, "four differences", std::to_string(r->changes.size()));
		Check(r->stats.inserted == 3 && r->stats.deleted == 2, "insert and delete counts", std::to_string(r->stats.inserted) + "/" + std::to_string(r->stats.deleted));
		Check(r->stats.modifiedPairs == 1, "one modified pair (8 -> 8b)");
		Check(r->stats.unchanged == 7, "unchanged lines", std::to_string(r->stats.unchanged));
		std::string why;
		Check(Rebuild(a, b, *r, &why), "rebuild after groups", why);
		const Change& c = r->changes[0];
		Check(c.a0 == 2 && c.a1 == 2 && c.b0 == 2 && c.b1 == 3, "insertion position");
	}
	// ---------------------------------------------------------------- repeated lines and reordered blocks
	{
		const std::string x = "int f()\n{\n  return 1;\n}\n\nint g()\n{\n  return 2;\n}\n";
		const std::string y = "int g()\n{\n  return 2;\n}\n\nint f()\n{\n  return 1;\n}\n";
		Text a(x), b(y);
		for (Algorithm alg : { Algorithm::Patience, Algorithm::Myers })
		{
			auto r = Compare(a, b, Options(), alg, InlineMode::Words, Limits());
			std::string why;
			Check(Rebuild(a, b, *r, &why), alg == Algorithm::Patience ? "reordered: patience rebuild" : "reordered: myers rebuild", why);
		}
		// patience keeps "int g()" block together instead of matching scattered braces
		auto r = Compare(a, b, Options(), Algorithm::Patience, InlineMode::Words, Limits());
		Check(r->stats.unchanged >= 4, "reordered: a block stays aligned");
	}
	// ---------------------------------------------------------------- Myers is minimal; both are valid (random)
	{
		std::mt19937 rng(12345);
		bool minimal = true, valid = true;
		std::string detail;
		for (int round = 0; round < 400; ++round)
		{
			std::vector<int> x(rng() % 40), y(rng() % 40);
			const int alphabet = 2 + static_cast<int>(rng() % 6);
			for (int& v : x) v = static_cast<int>(rng() % alphabet);
			for (int& v : y) v = static_cast<int>(rng() % alphabet);
			std::string sx, sy;
			for (int v : x) sx += "L" + std::to_string(v) + "\n";
			for (int v : y) sy += "L" + std::to_string(v) + "\n";
			Text a(sx), b(sy);
			for (Algorithm alg : { Algorithm::Myers, Algorithm::Patience })
			{
				auto r = Compare(a, b, Options(), alg, InlineMode::None, Limits());
				if (!Rebuild(a, b, *r, &detail)) valid = false;
				if (alg == Algorithm::Myers && r->stats.unchanged != LcsLength(x, y)) { minimal = false; detail = sx + " / " + sy; }
			}
		}
		Check(valid, "random: rebuild is exact", detail);
		Check(minimal, "random: Myers finds a longest common subsequence", detail);
	}
	// ---------------------------------------------------------------- word and character differences
	{
		Text a("int total = count + 1;\n"), b("int total = amount + 1;\n");
		auto r = Compare(a, b, Options(), Algorithm::Patience, InlineMode::Words, Limits());
		Check(Ranges(*r, a, true, 0) == "count" && Ranges(*r, b, false, 0) == "amount", "word difference", Ranges(*r, a, true, 0) + " / " + Ranges(*r, b, false, 0));
		r = Compare(a, b, Options(), Algorithm::Patience, InlineMode::Characters, Limits());
		Check(Ranges(*r, a, true, 0) == "c" && Ranges(*r, b, false, 0) == "am", "character difference", Ranges(*r, a, true, 0) + " / " + Ranges(*r, b, false, 0));
		Text c("completely different line\n"), d("nothing alike here at all!\n");
		r = Compare(c, d, Options(), Algorithm::Patience, InlineMode::Words, Limits());
		Check(Ranges(*r, c, true, 0) == "<whole>", "dissimilar lines are marked whole");
		std::string longLine(5000, 'x');
		Text e(longLine + "\n"), f(longLine + "y\n");
		r = Compare(e, f, Options(), Algorithm::Patience, InlineMode::Words, Limits());
		Check(Ranges(*r, e, true, 0) == "<whole>" && r->stats.inlineLimited, "very long lines: no inline highlighting, reported");
	}
	// ---------------------------------------------------------------- Unicode: clusters are never split
	{
		std::vector<Range> ra, rb;
		const std::string decomposed = "cafe\xCC\x81 au lait", plain = "cafe au lait";   // e + combining acute
		InlineDiff({ decomposed.data(), decomposed.size() }, { plain.data(), plain.size() }, InlineMode::Characters, Options(), 4000, ra, rb);
		Check(ra.size() == 1 && decomposed.substr(ra[0].start, ra[0].end - ra[0].start) == "e\xCC\x81", "combining mark stays with its letter");
		const std::string emojiA = "ok \xF0\x9F\x91\x8D\xF0\x9F\x8F\xBD done", emojiB = "ok \xF0\x9F\x91\x8D done";   // thumbs up + skin tone
		InlineDiff({ emojiA.data(), emojiA.size() }, { emojiB.data(), emojiB.size() }, InlineMode::Characters, Options(), 4000, ra, rb);
		Check(ra.size() == 1 && ra[0].end - ra[0].start == 8, "emoji with modifier is one unit");
		const std::string cjkA = "\xE4\xBD\xA0\xE5\xA5\xBD\xE4\xB8\x96\xE7\x95\x8C", cjkB = "\xE4\xBD\xA0\xE5\xA5\xBD\xE5\x90\x84\xE7\x95\x8C";   // 你好世界 / 你好各界
		InlineDiff({ cjkA.data(), cjkA.size() }, { cjkB.data(), cjkB.size() }, InlineMode::Words, Options(), 4000, ra, rb);
		Check(ra.size() == 1 && ra[0].end - ra[0].start == 3 && rb.size() == 1 && rb[0].end - rb[0].start == 3, "CJK characters are separate words");
		const std::string supA = "a\xF0\x9D\x90\x80z", supB = "a\xF0\x9D\x90\x81z";   // mathematical bold A / B (4-byte UTF-8)
		InlineDiff({ supA.data(), supA.size() }, { supB.data(), supB.size() }, InlineMode::Characters, Options(), 4000, ra, rb);
		bool whole = !ra.empty();
		for (const Range& g : ra) if ((g.end - g.start) % 4 != 0) whole = false;
		Check(whole, "4-byte characters are never split");
		const std::string bad = "ab\xFF\xFE" "cd", good = "abcd";
		Check(InlineDiff({ bad.data(), bad.size() }, { good.data(), good.size() }, InlineMode::Characters, Options(), 4000, ra, rb) && ra.size() == 1 && ra[0].end - ra[0].start == 2, "invalid UTF-8 bytes are single units");
		Text u("na\xC3\xAFve caf\xC3\xA9\n"), v("NA\xC3\x8FVE CAF\xC3\x89\n");   // naïve café / NAÏVE CAFÉ
		Options ic;
		ic.ignoreCase = true;
		auto r = Compare(u, v, ic, Algorithm::Patience, InlineMode::Words, Limits());
		Check(r->changes.empty(), "ignore case: Unicode letters");
	}
	// ---------------------------------------------------------------- whitespace options
	{
		const std::string x = "  a  b\t\nc   \nd e\n", y = "a b\nc\n\td  e  \n";
		Options o;
		auto r = Run(x, y, o);
		Check(r->changes.size() == 1 && r->stats.modifiedPairs == 3, "exact: whitespace counts");
		o.ignoreWhitespaceChanges = true;
		r = Run(x, y, o);
		Check(r->stats.changes == 2 && r->stats.unchanged == 1, "ignore whitespace changes: leading whitespace still counts (git -b)", std::to_string(r->stats.changes));
		o.ignoreLeadingWhitespace = true;
		r = Run(x, y, o);
		Check(r->changes.empty(), "ignore whitespace changes and leading whitespace");
		Options all;
		all.ignoreAllWhitespace = true;
		r = Run("a b c\n", "abc\n", all);
		Check(r->changes.empty(), "ignore all whitespace");
		Options tr;
		tr.ignoreTrailingWhitespace = true;
		r = Run("abc   \n  x\n", "abc\nx\n", tr);
		Check(r->stats.changes == 1 && r->stats.modifiedPairs == 1, "ignore trailing whitespace only");
		Options ld;
		ld.ignoreLeadingWhitespace = true;
		r = Run("abc   \n  x\n", "abc\nx\n", ld);
		Check(r->stats.changes == 1 && r->changes[0].a0 == 0, "ignore leading whitespace only");
		// inline highlighting follows the options
		Text a("f(a,  b);\n"), b("f(a, c);\n");
		Options ws;
		ws.ignoreWhitespaceChanges = true;
		auto q = Compare(a, b, ws, Algorithm::Patience, InlineMode::Words, Limits());
		Check(Ranges(*q, a, true, 0) == "b" && Ranges(*q, b, false, 0) == "c", "inline: whitespace changes not highlighted", Ranges(*q, a, true, 0));
	}
	// ---------------------------------------------------------------- case
	{
		Options o;
		o.ignoreCase = true;
		auto r = Run("Hello World\n", "hello world\n", o);
		Check(r->changes.empty(), "ignore case");
		r = Run("Hello World\n", "hello world\n");
		Check(r->changes.size() == 1, "case counts by default");
	}
	// ---------------------------------------------------------------- blank lines
	{
		Options o;
		o.ignoreBlankLines = true;
		Text a("a\n\nb\nc\n"), b("a\nb\n\n\nc\n");
		auto r = Compare(a, b, o, Algorithm::Patience, InlineMode::Words, Limits());
		Check(r->changes.empty(), "ignore blank lines: no difference");
		Check(r->stats.ignoredA + r->stats.ignoredB + r->stats.unchanged >= 5, "ignore blank lines: lines kept in the model");
		std::string why;
		Check(Rebuild(a, b, *r, &why), "ignore blank lines: rebuild", why);
		r = Compare(a, b, Options(), Algorithm::Patience, InlineMode::Words, Limits());
		Check(!r->changes.empty(), "blank lines count by default");
		Text c("a\n\nx\nb\n"), d("a\ny\n\n\nb\n");
		r = Compare(c, d, o, Algorithm::Patience, InlineMode::Words, Limits());
		Check(r->changes.size() == 1 && r->stats.deleted == 1 && r->stats.inserted == 1, "ignore blank lines: a real change among blank lines");
		Check(Rebuild(c, d, *r, &why), "ignore blank lines: rebuild with a change", why);
	}
	// ---------------------------------------------------------------- line endings and final newline
	{
		auto r = Run("a\r\nb\r\n", "a\nb\n");
		Check(r->changes.size() == 1 && r->stats.onlyLineEndings, "CRLF vs LF: differences, only line endings");
		Options o;
		o.ignoreLineEndings = true;
		r = Run("a\r\nb\r\n", "a\nb\n", o);
		Check(r->changes.empty() && !r->stats.identicalText, "ignore line endings: equivalent, not identical");
		r = Run("a\nb", "a\nb\n");
		Check(r->changes.size() == 1 && r->stats.deleted == 1 && r->stats.inserted == 1 && r->stats.onlyLineEndings, "missing final newline is a difference");
		r = Run("a\nb", "a\nb\n", o);
		Check(r->changes.empty(), "ignore line endings: missing final newline");
		r = Run("a\rb\r", "a\nb\n", o);
		Check(r->changes.empty(), "ignore line endings: CR");
	}
	// ---------------------------------------------------------------- rows, alignment and line numbers
	{
		Text a("1\n2\n3\n4\n"), b("1\nB\nC\nD\n4\n");
		auto r = Compare(a, b, Options(), Algorithm::Patience, InlineMode::Words, Limits());
		auto sbs = SideBySideRows(*r);
		Check(sbs.size() == 5, "side by side rows", std::to_string(sbs.size()));
		Check(sbs[1].a == 1 && sbs[1].b == 1 && sbs[2].a == 2 && sbs[2].b == 2 && sbs[3].a == NONE && sbs[3].b == 3, "deleted lines beside inserted lines, placeholder after");
		Check(sbs[4].a == 3 && sbs[4].b == 4, "line numbers after the difference");
		Check(sbs[1].pair != NONE && sbs[3].pair == NONE, "pairs on their rows");
		auto uni = UnifiedRows(*r);
		Check(uni.size() == 7, "unified rows", std::to_string(uni.size()));
		Check(uni[1].a == 1 && uni[1].b == NONE && uni[3].a == NONE && uni[3].b == 1, "unified: deletions then insertions");
		Check(uni[3].posA == 3, "unified: position of an insertion in the original");
	}
	// ---------------------------------------------------------------- alignment inside a difference
	{
		// every line differs (CRLF / LF) and one line was inserted: the equal texts still stand beside each other
		Text a("alpha\r\nbeta\r\ngamma\r\ndelta\r\n"), b("alpha\nNEW\nbeta\ngamma\ndelta changed\n");
		auto r = Compare(a, b, Options(), Algorithm::Patience, InlineMode::Words, Limits());
		auto rows = SideBySideRows(*r);
		Check(r->changes.size() == 1 && rows.size() == 5, "aligned difference rows", std::to_string(rows.size()));
		Check(rows.size() == 5 && rows[0].a == 0 && rows[0].b == 0 && rows[1].a == NONE && rows[1].b == 1 && rows[2].a == 1 && rows[2].b == 2
			&& rows[3].a == 2 && rows[3].b == 3 && rows[4].a == 3 && rows[4].b == 4, "nearly equal lines aligned, the inserted line alone");
		Check(r->pairOfA[3] != NONE && r->pairs[r->pairOfA[3]].b == 4, "the remaining lines paired in order");
		Check(rows.size() == 5 && rows[1].posA == 1, "placeholder position");
		std::string why;
		Check(Rebuild(a, b, *r, &why), "aligned difference: rebuild", why);
		// random: alignment rows cover each line of the difference exactly once, in order
		std::mt19937 rng(99);
		bool ok = true;
		for (int round = 0; round < 300 && ok; ++round)
		{
			std::string x, y;
			const int n = 1 + static_cast<int>(rng() % 30), m = 1 + static_cast<int>(rng() % 30);
			for (int i = 0; i < n; ++i) x += "w" + std::to_string(rng() % 5) + (rng() % 2 ? "\r\n" : "\n");
			for (int i = 0; i < m; ++i) y += "w" + std::to_string(rng() % 5) + (rng() % 3 ? " \n" : "\n");
			Text p(x), q(y);
			auto res = Compare(p, q, Options(), Algorithm::Patience, InlineMode::Words, Limits());
			auto sr = SideBySideRows(*res);
			uint32_t na = 0, nb = 0;
			for (const Row& row : sr)
			{
				if (row.a != NONE) { if (row.a != na) ok = false; ++na; }
				if (row.b != NONE) { if (row.b != nb) ok = false; ++nb; }
			}
			if (na != p.LineCount() || nb != q.LineCount()) ok = false;
		}
		Check(ok, "random: side by side rows show every line once, in order");
	}
	// ---------------------------------------------------------------- hunks and unified diff
	{
		std::string x, y;
		for (int i = 1; i <= 30; ++i) { x += "line " + std::to_string(i) + "\n"; y += (i == 5 ? std::string("changed 5") : i == 25 ? std::string("changed 25") : "line " + std::to_string(i)) + "\n"; }
		y += "line 31\n";
		Text a(x), b(y);
		auto r = Compare(a, b, Options(), Algorithm::Patience, InlineMode::Words, Limits());
		Check(r->changes.size() == 3, "three differences for hunks", std::to_string(r->changes.size()));
		auto rows = UnifiedRows(*r);
		auto ranges = ContextRanges(rows, 3);
		Check(ranges.size() == 2, "two hunks with 3 context lines", std::to_string(ranges.size()));
		Check(HunkHeader(rows, ranges[0].first, ranges[0].second) == "@@ -2,7 +2,7 @@", "first hunk header", HunkHeader(rows, ranges[0].first, ranges[0].second));
		Check(HunkHeader(rows, ranges[1].first, ranges[1].second) == "@@ -22,9 +22,10 @@", "second hunk header (merged)", HunkHeader(rows, ranges[1].first, ranges[1].second));
		Check(ContextRanges(rows, 20).size() == 1, "hunks merge with more context");
		const std::string diff = UnifiedDiffText(a, b, *r, 3, "a/f.txt", "b/f.txt");
		Check(diff.find("--- a/f.txt\n+++ b/f.txt\n@@ -2,7 +2,7 @@\n line 2\n") == 0, "unified diff text", diff.substr(0, 80));
		Check(diff.find("-line 5\n+changed 5\n") != std::string::npos, "unified diff body");
		std::string applied;
		Check(ApplyUnified(a, diff, applied) && applied == b.Utf8(), "unified diff rebuilds the modified text");
		Text c("x\ny"), d("x\nz");
		auto q = Compare(c, d, Options(), Algorithm::Patience, InlineMode::Words, Limits());
		const std::string nl = UnifiedDiffText(c, d, *q, 3, "a", "b");
		Check(nl.find("-y\n\\ No newline at end of file\n+z\n\\ No newline at end of file\n") != std::string::npos, "no newline at end of file", nl);
		Check(ApplyUnified(c, nl, applied) && applied == d.Utf8(), "unified diff without final newline rebuilds");
		Text e(""), f("only\n");
		q = Compare(e, f, Options(), Algorithm::Patience, InlineMode::Words, Limits());
		Check(UnifiedDiffText(e, f, *q, 3, "a", "b").find("@@ -0,0 +1 @@") != std::string::npos, "hunk header of a new file");
		const std::string second = UnifiedDiffText(a, b, *r, 3, "a", "b", 1, 2);
		Check(second.find("@@ -2,7") == std::string::npos && second.find("@@ -22,9") != std::string::npos, "unified diff of some differences only");
	}
	// ---------------------------------------------------------------- statistics
	{
		auto r = Run("a\nb\nc\nd\n", "a\nB\nc\nd\ne\n");
		Check(r->stats.linesA == 4 && r->stats.linesB == 5 && r->stats.deleted == 1 && r->stats.inserted == 2 && r->stats.modifiedPairs == 1 && r->stats.unchanged == 3 && r->stats.changes == 2, "statistics");
	}
	// ---------------------------------------------------------------- cancellation
	{
		std::string x, y;
		for (int i = 0; i < 20000; ++i) { x += std::to_string(i * 7) + "\n"; y += std::to_string(i * 13) + "\n"; }
		Text a(x), b(y);
		std::atomic<bool> cancel(true);
		auto r = Compare(a, b, Options(), Algorithm::Patience, InlineMode::Words, Limits(), &cancel);
		Check(r->cancelled, "cancelled comparison");
	}
	// ---------------------------------------------------------------- resource limits
	{
		std::string x, y;
		std::mt19937 rng(7);
		for (int i = 0; i < 3000; ++i) { x += "a" + std::to_string(rng() % 40) + "\n"; y += "a" + std::to_string(rng() % 40) + "\n"; }
		Text a(x), b(y);
		Limits tight;
		tight.costPerLine = 1;
		tight.minCost = 1000;
		auto r = Compare(a, b, Options(), Algorithm::Myers, InlineMode::None, tight);
		std::string why;
		Check(r->stats.simplifiedRegions > 0 && r->stats.simplifiedLines > 0, "work limit: simplified and reported");
		Check(Rebuild(a, b, *r, &why), "work limit: result still exact", why);
		auto full = Compare(a, b, Options(), Algorithm::Myers, InlineMode::None, Limits());
		Check(full->stats.simplifiedRegions == 0, "default limits: 3000 random lines aligned");
	}
	// ---------------------------------------------------------------- performance (informational)
	{
		std::string x, y;
		std::mt19937 rng(3);
		for (int i = 0; i < 200000; ++i)
		{
			const std::string line = "    value_" + std::to_string(i) + " = compute(" + std::to_string(i % 97) + ");\n";
			x += line;
			if (rng() % 50 == 0) y += "    changed_" + std::to_string(i) + " = other();\n";
			else if (rng() % 80 != 0) y += line;
		}
		Text a(x), b(y);
		auto r = Compare(a, b, Options(), Algorithm::Patience, InlineMode::Words, Limits());
		std::string why;
		Check(Rebuild(a, b, *r, &why) && r->stats.simplifiedRegions == 0, "200,000 lines: exact", why);
		printf("info 200,000 lines (%zu differences): %.0f ms\n", r->stats.changes, r->milliseconds);
		std::string p, q;
		for (int i = 0; i < 100000; ++i) { p += "}\n"; q += (i % 3 ? "}\n" : "{\n"); }
		Text c(p), d(q);
		r = Compare(c, d, Options(), Algorithm::Patience, InlineMode::Words, Limits());
		Check(Rebuild(c, d, *r, &why), "100,000 repeated lines: exact", why);
		printf("info 100,000 repeated lines: %.0f ms, simplified regions %zu\n", r->milliseconds, r->stats.simplifiedRegions);
		std::string u, v;
		for (int i = 0; i < 100000; ++i) { u += "left " + std::to_string(i) + "\n"; v += "right " + std::to_string(i) + "\n"; }
		Text e(u), f(v);
		r = Compare(e, f, Options(), Algorithm::Patience, InlineMode::Words, Limits());
		Check(Rebuild(e, f, *r, &why) && r->stats.changes == 1, "completely different files: one difference", why);
		printf("info 100,000 completely different lines: %.0f ms\n", r->milliseconds);
	}
	printf("%d passed, %d failed\n", g_pass, g_fail);
	return g_fail ? 1 : 0;
}
