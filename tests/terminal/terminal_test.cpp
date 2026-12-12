/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// Unit, integration and stress tests of the terminal engine (TerminalEngine, TerminalScreen, TerminalSession).
// Built and run by tests/terminal/run.py; the integration tests start vtfixture.exe (same folder) in pseudoconsoles.
#include <windows.h>
#include <psapi.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <chrono>
#include <cstdio>
#include <random>
#include <string>
#include <vector>
#include "TerminalEngine.h"
#include "TerminalSession.h"

using namespace Terminal;

static int g_checks = 0, g_failures = 0;
#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failures; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_EQ(a, b) do { ++g_checks; auto _a = (a); auto _b = (b); if (!(_a == _b)) { ++g_failures; printf("FAIL %s:%d  %s == %s\n", __FILE__, __LINE__, #a, #b); } } while (0)

static void Feed(Screen& s, const std::string& bytes) { s.Feed(bytes.data(), bytes.size()); }
static std::string U8(const std::wstring& w) { return ToUtf8(w); }
static double Now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

// ================================================================ unit tests
static void TestUtf8()
{
	Utf8Decoder d;
	std::u32string out;
	const std::string text = U8(L"Vi\x1EC7t \x65E5\x672C \xD83D\xDE00");
	for (char c : text) d.Decode(&c, 1, out);  // one byte at a time
	CHECK(out == U"Vi\x1EC7t \x65E5\x672C \x1F600");
	CHECK(!d.HasPending());
	out.clear();
	d.Decode("\xE6\x97", 2, out);  // split in the middle of a character
	CHECK(out.empty() && d.HasPending());
	d.Decode("\xA5" "A", 2, out);
	CHECK(out == U"\x65E5" U"A");
	out.clear();
	d.Decode("\xC0\xAF", 2, out);  // overlong
	CHECK_EQ(out, std::u32string(U"\xFFFD"));
	out.clear();
	d.Decode("\xED\xA0\x80", 3, out);  // a surrogate
	CHECK_EQ(out, std::u32string(U"\xFFFD"));
	out.clear();
	d.Decode("\xE6" "A", 2, out);  // cut short
	CHECK(out == U"\xFFFD" U"A");
	out.clear();
	d.Decode("\xFF\x80", 2, out);
	CHECK_EQ(out.size(), static_cast<size_t>(2));
	CHECK(ToUtf8(L"\xD83D\xDE00") == "\xF0\x9F\x98\x80");
	CHECK(ToUtf8(std::wstring(1, static_cast<wchar_t>(0xD800))) == "\xEF\xBF\xBD");
}

static void TestWidths()
{
	CHECK_EQ(CharWidth(U'a'), 1);
	CHECK_EQ(CharWidth(0x1EC7), 1);    // Vietnamese
	CHECK_EQ(CharWidth(0x65E5), 2);    // CJK
	CHECK_EQ(CharWidth(0xD55C), 2);    // Hangul
	CHECK_EQ(CharWidth(0x1F600), 2);   // emoji
	CHECK_EQ(CharWidth(0x0301), 0);    // combining acute
	CHECK_EQ(CharWidth(0x200D), 0);    // ZWJ
	CHECK_EQ(CharWidth(0xFF21), 2);    // fullwidth A
	CHECK_EQ(CharWidth(0x2500), 1);    // box drawing
}

static void TestPrintAndWrap()
{
	Screen s(10, 3, 100);
	Feed(s, "0123456789AB");
	CHECK(s.RowText(0) == L"0123456789");
	CHECK(s.RowText(1) == L"AB");
	CHECK(s.LineAt(0).wrapped);
	CHECK_EQ(s.CursorX(), 2);
	// pending wrap: a CR at the last column does not wrap
	Screen t(5, 2, 10);
	Feed(t, "abcde\rX");
	CHECK(t.RowText(0) == L"Xbcde");
	CHECK_EQ(t.CursorY(), 0);
	// autowrap off: the last column is overwritten
	Screen u(5, 2, 10);
	Feed(u, "\x1b[?7labcdefg");
	CHECK(u.RowText(0) == L"abcdg");
	// progress bar redrawn with CR
	Screen p(20, 2, 10);
	Feed(p, "[##   ]  40%\r[#####]  100%");
	CHECK(p.RowText(0) == L"[#####]  100%");
}

static void TestWide()
{
	Screen s(6, 3, 10);
	Feed(s, U8(L"a\x65E5" L"b"));
	CHECK_EQ(s.LineAt(0).cells[1].width, 2);
	CHECK_EQ(s.LineAt(0).cells[2].width, 0);
	CHECK_EQ(s.CursorX(), 4);
	CHECK(s.RowText(0) == L"a\x65E5" L"b");
	// a wide character that does not fit in the last column moves to the next line
	Screen t(5, 3, 10);
	Feed(t, U8(L"abcd\x65E5"));
	CHECK(t.RowText(0) == L"abcd");
	CHECK(t.RowText(1) == L"\x65E5");
	// overwriting half of a wide character leaves no half behind
	Screen u(6, 2, 10);
	Feed(u, U8(L"\x65E5\x672C") + "\x1b[1;2HX");
	CHECK(u.RowText(0) == L" X\x672C");
	// combining mark goes on the previous cell
	Screen v(6, 2, 10);
	Feed(v, U8(L"e\x0301x"));
	CHECK_EQ(v.LineAt(0).cells[0].comb, static_cast<char32_t>(0x0301));
	CHECK(v.RowText(0) == L"e\x0301x");
	// emoji (surrogate pair in UTF-16) takes two cells
	Screen e(6, 2, 10);
	Feed(e, U8(L"\xD83D\xDE00!"));
	CHECK_EQ(e.CursorX(), 3);
	CHECK(e.RowText(0) == L"\xD83D\xDE00!");
}

static void TestCursorAndErase()
{
	Screen s(10, 5, 10);
	Feed(s, "\x1b[3;4HX");
	CHECK(s.RowText(2) == L"   X");
	Feed(s, "\x1b[2AY");
	CHECK(s.RowText(0) == L"    Y");
	Feed(s, "\x1b[10D\x1b[5CZ");
	CHECK(s.RowText(0) == L"    YZ");
	Feed(s, "\x1b[99;99HE");
	CHECK_EQ(s.CursorY(), 4);
	CHECK(s.RowText(4) == L"         E");
	Feed(s, "\x1b[1;1Habcdefghij\x1b[1;4H\x1b[K");
	CHECK(s.RowText(0) == L"abc");
	Feed(s, "\x1b[2;1Habcdefghij\x1b[2;4H\x1b[1K");
	CHECK(s.RowText(1) == L"    efghij");
	Feed(s, "\x1b[2J");
	for (int r = 0; r < 5; ++r) CHECK(s.RowText(r).empty());
	// save / restore cursor
	Feed(s, "\x1b[2;3H\x1b" "7\x1b[5;5H\x1b" "8Q");
	CHECK(s.RowText(1) == L"  Q");
	// ECH, ICH, DCH
	Feed(s, "\x1b[3;1Habcdef\x1b[3;2H\x1b[2X");
	CHECK(s.RowText(2) == L"a  def");
	Feed(s, "\x1b[3;1H\x1b[2@");
	CHECK(s.RowText(2) == L"  a  def");
	Feed(s, "\x1b[3;1H\x1b[3P");
	CHECK(s.RowText(2) == L"  def");
	// tabs
	Screen t(20, 2, 10);
	Feed(t, "a\tb\x1b[3gc\td");
	CHECK(t.RowText(0) == L"a       bc         d");
}

static void TestScrollRegionAndLines()
{
	Screen s(5, 5, 100);
	Feed(s, "1\r\n2\r\n3\r\n4\r\n5");
	Feed(s, "\x1b[2;4r\x1b[4;1H\n");  // scroll inside rows 2..4
	CHECK(s.RowText(0) == L"1");
	CHECK(s.RowText(1) == L"3");
	CHECK(s.RowText(2) == L"4");
	CHECK(s.RowText(3).empty());
	CHECK(s.RowText(4) == L"5");
	CHECK_EQ(s.ScrollbackSize(), static_cast<size_t>(0));  // a region scroll is not history
	Feed(s, "\x1b[r\x1b[2;1H\x1b[L");
	CHECK(s.RowText(1).empty());
	CHECK(s.RowText(2) == L"3");
	Feed(s, "\x1b[2;1H\x1b[M");
	CHECK(s.RowText(1) == L"3");
	// reverse index at the top scrolls down
	Feed(s, "\x1b[1;1H\x1bM");
	CHECK(s.RowText(0).empty());
	CHECK(s.RowText(1) == L"1");
}

static void TestColors()
{
	Screen s(40, 2, 10);
	Feed(s, "\x1b[31mA\x1b[1;92mB\x1b[0;38;5;208mC\x1b[38;2;1;2;3mD\x1b[48;5;17mE\x1b[0m\x1b[38:2::4:5:6mF\x1b[38:5:99mG\x1b[0mH\x1b[7;4;9mI");
	const auto& c = s.LineAt(0).cells;
	CHECK_EQ(c[0].style.fg, Color::Index(1));
	CHECK_EQ(c[1].style.fg, Color::Index(10));
	CHECK(c[1].style.flags & AttrBold);
	CHECK_EQ(c[2].style.fg, Color::Index(208));
	CHECK(!(c[2].style.flags & AttrBold));
	CHECK_EQ(c[3].style.fg, Color::FromRgb(1, 2, 3));
	CHECK_EQ(c[4].style.bg, Color::Index(17));
	CHECK_EQ(c[5].style.fg, Color::FromRgb(4, 5, 6));
	CHECK_EQ(c[6].style.fg, Color::Index(99));
	CHECK(c[7].style == Style());
	CHECK((c[8].style.flags & (AttrInverse | AttrUnderline | AttrStrike)) == (AttrInverse | AttrUnderline | AttrStrike));
	// malformed extended colors do not crash or leak into the next parameter
	Feed(s, "\x1b[0;38;2;1mJ\x1b[38;5mK\x1b[48:2mL");
	CHECK(true);
	// erase keeps the background color (BCE)
	Feed(s, "\x1b[2;1H\x1b[44m\x1b[K\x1b[0m");
	CHECK_EQ(s.LineAt(1).cells[10].style.bg, Color::Index(4));
}

static void TestModesAndReplies()
{
	Screen s(20, 5, 10);
	std::string reply;
	s.onReply = [&](const std::string& r) { reply += r; };
	Feed(s, "\x1b[?1h\x1b[?2004h\x1b[?25l\x1b=");
	CHECK(s.GetModes().appCursorKeys);
	CHECK(s.GetModes().bracketedPaste);
	CHECK(!s.GetModes().cursorVisible);
	CHECK(s.GetModes().appKeypad);
	Feed(s, "\x1b[?1l\x1b[?2004l\x1b[?25h\x1b>");
	CHECK(!s.GetModes().appCursorKeys && !s.GetModes().bracketedPaste && s.GetModes().cursorVisible && !s.GetModes().appKeypad);
	Feed(s, "\x1b[3;7H\x1b[6n");
	CHECK(reply == "\x1b[3;7R");
	reply.clear();
	Feed(s, "\x1b[c");
	CHECK(reply == "\x1b[?62;22c");
	reply.clear();
	Feed(s, "\x1b[5n\x1b[18t");
	CHECK(reply == "\x1b[0n\x1b[8;5;20t");
	Feed(s, "\x1b[2 q");
	CHECK_EQ(s.GetModes().cursorShape, 2);
	// insert mode
	Screen t(10, 2, 10);
	Feed(t, "abc\x1b[1;1H\x1b[4hX\x1b[4l");
	CHECK(t.RowText(0) == L"Xabc");
	// DEC line drawing
	Screen g(10, 2, 10);
	Feed(g, "\x1b(0lqk\x1b(B");
	CHECK(g.RowText(0) == L"\x250C\x2500\x2510");
}

static void TestAltScreen()
{
	Screen s(10, 3, 100);
	Feed(s, "prompt> ls\r\nfile1\r\nfile2\r\nfile3");
	const size_t sb = s.ScrollbackSize();
	Feed(s, "\x1b[?1049h");
	CHECK(s.AltScreen());
	CHECK(s.RowText(0).empty());
	CHECK_EQ(s.ScrollbackSize(), static_cast<size_t>(0));  // the history is not part of the alternate screen
	Feed(s, "FULLSCREEN\r\n\r\n\r\n\r\n\r\n");               // scrolling on the alternate screen adds no history
	Feed(s, "\x1b[?1049l");
	CHECK(!s.AltScreen());
	CHECK_EQ(s.ScrollbackSize(), sb);
	CHECK(s.RowText(2) == L"file3");
	CHECK_EQ(s.CursorX(), 5);  // cursor restored
}

static void TestResize()
{
	Screen s(10, 5, 100);
	Feed(s, "1\r\n2\r\n3\r\n4\r\n5");
	s.Resize(8, 3);
	CHECK_EQ(s.Rows(), 3);
	CHECK_EQ(s.Cols(), 8);
	CHECK(s.RowText(2) == L"5");           // the cursor line stays visible
	CHECK_EQ(s.CursorY(), 2);
	CHECK_EQ(s.ScrollbackSize(), static_cast<size_t>(2));
	s.Resize(12, 6);
	CHECK_EQ(s.Rows(), 6);
	CHECK(s.RowText(2) == L"5");
	Feed(s, "\x1b[6;12HZ");
	CHECK(s.RowText(5) == L"           Z");
	s.Resize(0, 0);  // clamped, no crash
	CHECK(s.Cols() >= 1 && s.Rows() >= 1);
	// resize on the alternate screen keeps the primary one
	Screen t(10, 4, 100);
	Feed(t, "keep\x1b[?1049hALT");
	t.Resize(6, 2);
	Feed(t, "\x1b[?1049l");
	CHECK(t.TotalLines() >= 2);
}

static void TestScrollback()
{
	Screen s(20, 5, 1000);
	std::string text;
	for (int i = 0; i < 10000; ++i) text += "line " + std::to_string(i) + "\r\n";
	Feed(s, text);
	CHECK_EQ(s.ScrollbackSize(), static_cast<size_t>(1000));
	CHECK_EQ(s.PushedLines(), static_cast<uint64_t>(9996));
	CHECK_EQ(s.FirstLineNumber(), static_cast<uint64_t>(8996));
	CHECK(s.Text(s.FirstLineNumber(), 0, s.FirstLineNumber(), 100) == L"line 8996");
	CHECK(s.MemoryEstimate() < 1000 * 64 * sizeof(Cell));  // trimmed lines
	s.SetMaxScrollback(10);
	CHECK_EQ(s.ScrollbackSize(), static_cast<size_t>(10));
	Feed(s, "\x1b[3J");
	CHECK_EQ(s.ScrollbackSize(), static_cast<size_t>(0));
	Screen none(10, 2, 0);
	Feed(none, "a\r\nb\r\nc\r\n");
	CHECK_EQ(none.ScrollbackSize(), static_cast<size_t>(0));
}

static void TestText()
{
	Screen s(5, 4, 10);
	Feed(s, "abcdefg\r\nxy   \r\n" + U8(L"\x65E5\x672C"));
	const uint64_t f = s.FirstLineNumber();
	CHECK(s.Text(f, 0, f + 2, 99) == L"abcdefg\r\nxy");  // rows 0-1 are one wrapped line, joined; trailing blanks removed
	CHECK(s.Text(f + 3, 0, f + 3, 99) == L"\x65E5\x672C");
	CHECK(s.Text(f, 2, f, 3) == L"cd");
	CHECK(s.Text(f + 50, 0, f + 60, 0).empty());
}

static void TestFragmentation()
{
	// the same stream fed whole and in random pieces gives the same screen
	std::string stream = "\x1b[1;31mred\x1b[0m " + U8(L"\x65E5\x672C\x8A9E Vi\x1EC7t \xD83D\xDE00") + " \x1b[10;5H\x1b[?1049h\x1b]0;title\x07"
		"\x1b[38;2;100;150;200mtrue\x1b[0m\x1b[?1049l\x1b[2;3Hx\x1b[Kz\r\nnext\x1b[3;3r\x1b[r\x1b(0lqk\x1b(B";
	std::string big;
	for (int i = 0; i < 50; ++i) big += stream + "\r\n";
	Screen whole(30, 10, 100);
	Feed(whole, big);
	std::mt19937 rng(42);
	for (int round = 0; round < 20; ++round)
	{
		Screen pieces(30, 10, 100);
		size_t i = 0;
		while (i < big.size())
		{
			const size_t n = (std::min)(big.size() - i, static_cast<size_t>(1 + rng() % 7));
			pieces.Feed(big.data() + i, n);
			i += n;
		}
		bool same = pieces.CursorX() == whole.CursorX() && pieces.CursorY() == whole.CursorY() && pieces.TotalLines() == whole.TotalLines();
		for (size_t l = 0; same && l < whole.TotalLines(); ++l)
		{
			const Line& a = whole.LineAt(l);
			const Line& b = pieces.LineAt(l);
			same = a.cells.size() == b.cells.size() && a.wrapped == b.wrapped;
			for (size_t c = 0; same && c < a.cells.size(); ++c) same = a.cells[c].ch == b.cells[c].ch && a.cells[c].style == b.cells[c].style;
		}
		CHECK(same);
	}
}

static void TestMalformed()
{
	Screen s(80, 24, 100);
	// huge numbers, too many parameters, long OSC, unknown sequences, lone ESC, 8-bit controls
	Feed(s, "\x1b[99999999999999;99999999999H\x1b[" + std::string(5000, '1') + "m");
	std::string params = "\x1b[";
	for (int i = 0; i < 1000; ++i) params += "1;";
	Feed(s, params + "m");
	Feed(s, "\x1b]0;" + std::string(1000000, 'x') + "\x07");
	CHECK(s.DroppedSequences() >= 1);
	Feed(s, "\x1bP" + std::string(100000, 'q') + "\x1b\\");
	Feed(s, "\x1b[?9999h\x1b[>4;2m\x1b[=c\x1b#3\x1b%G\xc2\x9b" "31m\x1b\x1b\x1b[");
	Feed(s, "ok");
	CHECK(true);
	// random bytes
	std::mt19937 rng(7);
	std::string noise(2000000, '\0');
	for (char& c : noise) { const unsigned r = rng() % 100; c = r < 10 ? '\x1b' : r < 20 ? '[' : r < 30 ? static_cast<char>('0' + rng() % 10) : r < 35 ? ';' : static_cast<char>(rng() % 256); }
	Screen n(50, 20, 500);
	n.Feed(noise.data(), noise.size());
	CHECK(n.Cols() == 50 && n.Rows() == 20 && n.ScrollbackSize() <= 500);
	CHECK(n.MemoryEstimate() < 10 * 1024 * 1024);
}

static void TestKeys()
{
	Modes m;
	std::string out;
	CHECK(EncodeKey(VK_UP, 0, false, m, out) && out == "\x1b[A");
	m.appCursorKeys = true;
	CHECK(EncodeKey(VK_UP, 0, false, m, out) && out == "\x1bOA");
	CHECK(EncodeKey(VK_LEFT, ModCtrl, false, m, out) && out == "\x1b[1;5D");
	m.appCursorKeys = false;
	CHECK(EncodeKey(VK_HOME, ModShift, false, m, out) && out == "\x1b[1;2H");
	CHECK(EncodeKey(VK_DELETE, 0, false, m, out) && out == "\x1b[3~");
	CHECK(EncodeKey(VK_NEXT, ModCtrl, false, m, out) && out == "\x1b[6;5~");
	CHECK(EncodeKey(VK_F1, 0, false, m, out) && out == "\x1bOP");
	CHECK(EncodeKey(VK_F5, 0, false, m, out) && out == "\x1b[15~");
	CHECK(EncodeKey(VK_F12, ModAlt, false, m, out) && out == "\x1b[24;3~");
	CHECK(EncodeKey(VK_RETURN, 0, false, m, out) && out == "\r");
	CHECK(EncodeKey(VK_BACK, 0, false, m, out) && out == "\x7f");
	CHECK(EncodeKey(VK_BACK, ModCtrl, false, m, out) && out == "\x08");
	CHECK(EncodeKey(VK_TAB, ModShift, false, m, out) && out == "\x1b[Z");
	CHECK(!EncodeKey(VK_TAB, ModCtrl, false, m, out));  // Ctrl+Tab is the application's
	CHECK(EncodeKey(VK_SPACE, ModCtrl, false, m, out) && out == std::string(1, '\0'));
	CHECK(!EncodeKey(VK_SPACE, 0, false, m, out));
	CHECK(!EncodeKey('A', ModCtrl | ModAlt, false, m, out));  // AltGr stays text
	CHECK(EncodeKey(VK_ESCAPE, 0, false, m, out) && out == "\x1b");
	m.appKeypad = true;
	CHECK(EncodeKey(VK_NUMPAD5, 0, false, m, out) && out == "\x1bOu");
	CHECK(EncodeKey(VK_RETURN, 0, true, m, out) && out == "\x1bOM");
	CHECK(EncodeText(L"a\x1EC7", false) == "a\xE1\xBB\x87");
	CHECK(EncodeText(L"x", true) == "\x1bx");
}

static void TestPaste()
{
	CHECK(EncodePaste(L"a\r\nb\nc", false) == "a\rb\rc");
	CHECK(EncodePaste(L"echo hi", true) == "\x1b[200~echo hi\x1b[201~");
	// an ESC in the clipboard cannot end the bracketed paste early or send keys
	CHECK(EncodePaste(L"x\x1b[201~rm -rf\r", true) == "\x1b[200~x[201~rm -rf\r\x1b[201~");
	CHECK(EncodePaste(L"a\x03" L"b\x7f", false) == "ab");
	CHECK(EncodePaste(L"\x65E5\xD83D\xDE00", false) == "\xE6\x97\xA5\xF0\x9F\x98\x80");
	CHECK(PasteHasLineBreak(L"a\nb"));
	CHECK(!PasteHasLineBreak(L"ab"));
}

static void TestCommandLine()
{
	const wchar_t* cases[] = { L"simple", L"with space", L"quote\"inside", L"trailing\\", L"back\\\\slash \"q\"", L"", L"C:\\Program Files\\x\\" };
	for (const wchar_t* c : cases)
	{
		std::wstring line = L"prog.exe " + QuoteArgument(c);
		int argc = 0;
		LPWSTR* argv = CommandLineToArgvW(line.c_str(), &argc);
		CHECK(argc == 2 && std::wstring(argv[1]) == c);
		LocalFree(argv);
	}
	CHECK(BuildCommandLine(L"C:\\Program Files\\a b\\x.exe", L"-NoLogo") == L"\"C:\\Program Files\\a b\\x.exe\" -NoLogo");
	CHECK(BuildCommandLine(L"C:\\Windows\\System32\\cmd.exe", L"") == L"C:\\Windows\\System32\\cmd.exe");
}

static void BenchParser()
{
	std::string sample;
	for (int i = 0; i < 2000; ++i)
		sample += "\x1b[32mINFO\x1b[0m line " + std::to_string(i) + " the quick brown fox jumps over the lazy dog " + U8(L"Vi\x1EC7t \x65E5\x672C") + "\r\n";
	std::string plain;
	for (int i = 0; i < 2000; ++i) plain += "plain ascii text line number " + std::to_string(i) + " with some more words to fill it\r\n";
	auto run = [](const std::string& data, const char* name)
	{
		Screen s(120, 40, 10000);
		const int reps = static_cast<int>((50u * 1024 * 1024) / data.size());
		const double t0 = Now();
		for (int i = 0; i < reps; ++i) s.Feed(data.data(), data.size());
		const double dt = Now() - t0;
		printf("BENCH parser %-14s %7.1f MB/s  (%d MB, scrollback %zu lines, %.1f MB of cells)\n", name,
			(reps * data.size()) / dt / 1048576.0, static_cast<int>(reps * data.size() / 1048576), s.ScrollbackSize(), s.MemoryEstimate() / 1048576.0);
	};
	run(plain, "plain ascii");
	run(sample, "colored+unicode");
}

// ================================================================ integration tests (ConPTY)
static std::wstring g_fixture;
static const UINT WM_OUT = WM_APP + 1, WM_EXIT = WM_APP + 2;

struct Harness
{
	HWND hwnd = nullptr;
	Session* session = nullptr;
	Screen screen;
	bool exited = false;
	DWORD exitCode = 0;
	std::string pending;
	std::string replies;
	Harness(int cols = 100, int rows = 30, size_t scrollback = 200000) : screen(cols, rows, scrollback)
	{
		hwnd = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
		session = new Session(hwnd, WM_OUT, WM_EXIT);
		screen.onReply = [this](const std::string& r) { session->Write(r); };
	}
	~Harness() { delete session; DestroyWindow(hwnd); }
	DWORD Start(const std::wstring& program, const std::wstring& args, const std::wstring& folder = L"")
	{
		Session::Options o;
		o.program = program;
		o.arguments = args;
		o.workingFolder = folder;
		o.cols = static_cast<short>(screen.Cols());
		o.rows = static_cast<short>(screen.Rows());
		return session->Start(o);
	}
	void Pump(double seconds)
	{
		const double end = Now() + seconds;
		while (Now() < end)
		{
			MSG msg;
			while (PeekMessageW(&msg, hwnd, 0, 0, PM_REMOVE))
			{
				if (msg.message == WM_OUT) { pending.clear(); session->TakeOutput(pending, 1 << 20); screen.Feed(pending.data(), pending.size()); }
				else if (msg.message == WM_EXIT) { exited = true; exitCode = static_cast<DWORD>(msg.wParam); }
			}
			Sleep(1);
		}
	}
	std::wstring AllText() { return screen.Text(screen.FirstLineNumber(), 0, screen.FirstLineNumber() + screen.TotalLines(), 9999); }
	bool WaitFor(const std::wstring& text, double timeout = 10)
	{
		const double end = Now() + timeout;
		while (Now() < end) { Pump(0.02); if (AllText().find(text) != std::wstring::npos) return true; }
		return false;
	}
	bool WaitExit(double timeout = 10)
	{
		const double end = Now() + timeout;
		while (Now() < end && !exited) Pump(0.02);
		return exited;
	}
};

static DWORD HandleCount() { DWORD n = 0; GetProcessHandleCount(GetCurrentProcess(), &n); return n; }
static int ThreadCount()
{
	int n = 0;
	HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
	THREADENTRY32 te = { sizeof(te) };
	for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) if (te.th32OwnerProcessID == GetCurrentProcessId()) ++n;
	CloseHandle(snap);
	return n;
}
static bool ProcessAlive(DWORD pid)
{
	HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, pid);
	if (!h) return false;
	const bool alive = WaitForSingleObject(h, 0) == WAIT_TIMEOUT;
	CloseHandle(h);
	return alive;
}

static void TestSessionBasics()
{
	CHECK(Session::IsSupported());
	const std::wstring cmd = Session::SystemProgram(L"cmd.exe");
	CHECK(!cmd.empty());
	CHECK(!Session::SystemProgram(L"powershell.exe").empty());
	{
		Harness h;
		const double t0 = Now();
		CHECK_EQ(h.Start(cmd, L"/d /c echo HELLO-FROM-CMD& exit /b 3"), 0UL);
		CHECK(h.WaitFor(L"HELLO-FROM-CMD"));
		CHECK(h.WaitExit());
		CHECK_EQ(h.exitCode, 3UL);
		printf("TIME cmd start to output+exit: %.0f ms\n", (Now() - t0) * 1000);
	}
	{
		// the working folder and a path with spaces
		wchar_t tmp[MAX_PATH];
		GetTempPathW(MAX_PATH, tmp);
		std::wstring folder = std::wstring(tmp) + L"vt test \x65E5\x672C";
		CreateDirectoryW(folder.c_str(), nullptr);
		Harness h;
		CHECK_EQ(h.Start(cmd, L"/d /c cd", folder), 0UL);
		CHECK(h.WaitFor(L"vt test \x65E5\x672C"));
		RemoveDirectoryW(folder.c_str());
	}
	{
		// failures leave nothing behind
		const DWORD handles = HandleCount();
		Harness h;
		CHECK(h.Start(L"C:\\does\\not\\exist.exe", L"") != 0);
		Harness h2;
		CHECK(h2.Start(L"", L"") != 0);
		CHECK(HandleCount() <= handles + 4);
	}
}

static void TestSessionIO()
{
	{
		Harness h;
		CHECK_EQ(h.Start(g_fixture, L"echo"), 0UL);
		CHECK(h.WaitFor(L"ECHO-READY"));
		h.session->Write(EncodeText(L"hello world", false) + "\r");
		CHECK(h.WaitFor(L"GOT:hello world"));
		const std::wstring intl = L"Ti\x1EBFng Vi\x1EC7t \x65E5\x672C\x8A9E \xD55C\xAD6D\xC5B4";
		h.session->Write(EncodeText(intl, false) + "\r");
		CHECK(h.WaitFor(L"GOT:" + intl));
		h.session->Write(EncodePaste(L"pasted line", true) + "\r");  // bracketed paste reaches the program as text
		h.Pump(0.3);
		h.session->Write("quit\r");
		CHECK(h.WaitExit());
		CHECK_EQ(h.exitCode, 0UL);
	}
	{
		Harness h;
		CHECK_EQ(h.Start(g_fixture, L"colors"), 0UL);
		CHECK(h.WaitFor(L"COLORS-DONE"));
		const std::wstring all = h.AllText();
		const size_t at = all.find(L"RED");
		CHECK(at != std::wstring::npos);
		bool red = false, orange = false, rgb = false;
		for (size_t l = 0; l < h.screen.TotalLines(); ++l)
			for (const Cell& c : h.screen.LineAt(l).cells)
			{
				if (c.ch == U'R' && c.style.fg == Color::Index(1)) red = true;
				if (c.ch == U'O' && c.style.fg == Color::Index(208)) orange = true;
				if (c.ch == U'T' && c.style.fg == Color::FromRgb(10, 20, 30)) rgb = true;
			}
		CHECK(red);
		CHECK(orange);
		CHECK(rgb);
	}
	{
		Harness h;
		CHECK_EQ(h.Start(g_fixture, L"unicode"), 0UL);
		CHECK(h.WaitFor(L"UNICODE-DONE"));
		const std::wstring all = h.AllText();
		CHECK(all.find(L"VI:Ti\x1EBFng Vi\x1EC7t c\x00F3 d\x1EA5u") != std::wstring::npos);
		CHECK(all.find(L"JA:\x65E5\x672C\x8A9E") != std::wstring::npos);
		CHECK(all.find(L"ZH:\x4E2D\x6587") != std::wstring::npos);
		CHECK(all.find(L"KO:\xD55C\xAD6D\xC5B4") != std::wstring::npos);
		CHECK(all.find(L"EMOJI:\xD83D\xDE00!") != std::wstring::npos);
	}
	{
		Harness h;
		CHECK_EQ(h.Start(g_fixture, L"progress"), 0UL);
		CHECK(h.WaitFor(L"PROGRESS-DONE"));
		const std::wstring all = h.AllText();
		CHECK(all.find(L"[####################] 100%") != std::wstring::npos);
		CHECK(all.find(L"  5%") == std::wstring::npos);  // redrawn in place, not appended
	}
	{
		Harness h;
		CHECK_EQ(h.Start(g_fixture, L"altscreen"), 0UL);
		CHECK(h.WaitFor(L"ALT-SCREEN-TEXT"));
		CHECK(h.screen.AltScreen());
		h.session->Write("\r");
		CHECK(h.WaitFor(L"ALT-DONE"));
		CHECK(!h.screen.AltScreen());
		CHECK(h.AllText().find(L"ALT-SCREEN-TEXT") == std::wstring::npos);
		CHECK(h.AllText().find(L"BEFORE-ALT") != std::wstring::npos);
	}
}

static void TestSessionControl()
{
	{
		Harness h(80, 25);
		CHECK_EQ(h.Start(g_fixture, L"size"), 0UL);
		CHECK(h.WaitFor(L"SIZE 80x25"));
		CHECK(h.session->Resize(100, 30));
		h.screen.Resize(100, 30);
		CHECK(!h.session->Resize(100, 30));  // the same size: no resize
		CHECK(h.WaitFor(L"SIZE 100x30"));
		for (int i = 0; i < 30; ++i) { h.session->Resize(static_cast<short>(40 + i * 3), static_cast<short>(10 + i % 20)); h.Pump(0.005); }
		h.session->Resize(90, 20);
		h.screen.Resize(90, 20);
		CHECK(h.WaitFor(L"SIZE 90x20"));
		h.session->Write("q");
		CHECK(h.WaitExit());
	}
	{
		Harness h;
		CHECK_EQ(h.Start(g_fixture, L"waitint"), 0UL);
		CHECK(h.WaitFor(L"READY"));
		h.session->Write("\x03");  // Ctrl+C
		CHECK(h.WaitFor(L"INTERRUPTED"));
		CHECK(h.WaitExit());
		CHECK_EQ(h.exitCode, 130UL);
	}
	{
		Harness h;
		CHECK_EQ(h.Start(g_fixture, L"exitcode 7"), 0UL);
		CHECK(h.WaitExit());
		CHECK_EQ(h.exitCode, 7UL);
		CHECK(h.session->HasExited());
	}
	{
		// closing the session ends the processes the shell started (job object)
		Harness h;
		CHECK_EQ(h.Start(g_fixture, L"spawn"), 0UL);
		CHECK(h.WaitFor(L"CHILD "));
		const std::wstring all = h.AllText();
		const DWORD child = static_cast<DWORD>(_wtoi(all.c_str() + all.find(L"CHILD ") + 6));
		const DWORD shell = h.session->ProcessId();
		CHECK(child != 0 && ProcessAlive(child) && ProcessAlive(shell));
		const double t0 = Now();
		h.session->Stop();
		printf("TIME stop with a running child: %.0f ms\n", (Now() - t0) * 1000);
		Sleep(200);
		CHECK(!ProcessAlive(shell));
		CHECK(!ProcessAlive(child));
	}
}

static void TestSessionStress()
{
	// high-volume output: every line arrives, in order
	{
		Harness h(120, 40, 300000);
		const int lines = 200000;
		const double t0 = Now();
		CHECK_EQ(h.Start(g_fixture, L"flood " + std::to_wstring(lines)), 0UL);
		CHECK(h.WaitFor(L"FLOOD-DONE", 120));
		const double dt = Now() - t0;
		int expect = 1, bad = 0;
		for (size_t l = 0; l < h.screen.TotalLines(); ++l)
		{
			const Line& line = h.screen.LineAt(l);
			if (line.cells.size() > 8 && line.cells[0].ch == U'L')
			{
				int v = 0;
				for (int c = 1; c <= 7; ++c) v = v * 10 + static_cast<int>(line.cells[c].ch - U'0');
				if (v != expect) ++bad;
				expect = v + 1;
			}
		}
		CHECK_EQ(bad, 0);
		CHECK_EQ(expect, lines + 1);
		printf("BENCH flood %d lines (%.1f MB from the pseudoconsole) in %.2f s: %.0f lines/s, %.1f MB/s\n", lines,
			h.session->BytesRead() / 1048576.0, dt, lines / dt, h.session->BytesRead() / dt / 1048576.0);
	}
	// backpressure: the window does not read for a while; nothing is lost and memory stays bounded
	{
		Harness h(120, 40, 300000);
		CHECK_EQ(h.Start(g_fixture, L"flood 400000"), 0UL);
		Sleep(3000);  // no messages handled
		PROCESS_MEMORY_COUNTERS pmc = { sizeof(pmc) };
		GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc));
		printf("STRESS backpressure: %.1f MB read while the window waited, working set %.1f MB\n", h.session->BytesRead() / 1048576.0, pmc.WorkingSetSize / 1048576.0);
		CHECK(h.session->BytesRead() < Session::MaxPending + 4 * 1024 * 1024);
		CHECK(h.WaitFor(L"FLOOD-DONE", 180));
		CHECK(h.AllText().find(L"L0400000") != std::wstring::npos);
	}
	// several sessions at the same time stay separate
	{
		std::vector<Harness*> all;
		for (int i = 0; i < 4; ++i) { all.push_back(new Harness(80, 25, 100000)); CHECK_EQ(all.back()->Start(g_fixture, L"flood " + std::to_wstring(20000 + i)), 0UL); }
		const double end = Now() + 60;
		bool done = false;
		while (!done && Now() < end)
		{
			done = true;
			for (Harness* h : all) { h->Pump(0.005); done = done && h->AllText().find(L"FLOOD-DONE") != std::wstring::npos; }
		}
		CHECK(done);
		for (int i = 0; i < 4; ++i)
		{
			wchar_t last[32];
			swprintf_s(last, L"L%07d", 20000 + i);
			wchar_t next[32];
			swprintf_s(next, L"L%07d", 20001 + i);
			CHECK(all[i]->AllText().find(last) != std::wstring::npos);
			CHECK(all[i]->AllText().find(next) == std::wstring::npos);
		}
		for (Harness* h : all) delete h;
	}
	// repeated start and stop, also in the middle of output: no handle or thread leak, bounded stop time
	{
		const DWORD handles0 = HandleCount();
		const int threads0 = ThreadCount();
		double worst = 0;
		for (int i = 0; i < 30; ++i)
		{
			Harness h;
			CHECK_EQ(h.Start(i % 2 ? g_fixture : Session::SystemProgram(L"cmd.exe"), i % 2 ? L"flood 1000000" : L"/d /k"), 0UL);
			h.Pump(0.05 + (i % 5) * 0.03);
			const double t0 = Now();
			h.session->Stop();
			worst = (std::max)(worst, Now() - t0);
		}
		Sleep(500);
		printf("STRESS 30 sessions started and closed: worst stop %.0f ms, handles %lu -> %lu, threads %d -> %d\n", worst * 1000, handles0, HandleCount(), threads0, ThreadCount());
		CHECK(worst < 4.0);
		CHECK(HandleCount() <= handles0 + 10);
		CHECK(ThreadCount() <= threads0 + 4);
	}
}

int wmain(int argc, wchar_t** argv)
{
	SetConsoleOutputCP(CP_UTF8);
	const bool quick = argc > 1 && std::wstring(argv[1]) == L"--unit";
	wchar_t self[MAX_PATH];
	GetModuleFileNameW(nullptr, self, MAX_PATH);
	g_fixture = self;
	g_fixture = g_fixture.substr(0, g_fixture.find_last_of(L'\\') + 1) + L"vtfixture.exe";

	TestUtf8();
	TestWidths();
	TestPrintAndWrap();
	TestWide();
	TestCursorAndErase();
	TestScrollRegionAndLines();
	TestColors();
	TestModesAndReplies();
	TestAltScreen();
	TestResize();
	TestScrollback();
	TestText();
	TestFragmentation();
	TestMalformed();
	TestKeys();
	TestPaste();
	TestCommandLine();
	printf("unit: %d checks, %d failed\n", g_checks, g_failures);
	BenchParser();
	if (!quick)
	{
		const int before = g_checks, failedBefore = g_failures;
		TestSessionBasics();
		TestSessionIO();
		TestSessionControl();
		TestSessionStress();
		printf("integration and stress: %d checks, %d failed\n", g_checks - before, g_failures - failedBefore);
	}
	printf("%d checks, %d failed\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
