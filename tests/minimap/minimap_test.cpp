/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// Unit tests of the minimap geometry (src/MinimapLayout.cpp): rows and pixels, the visible-area box, clicks and
// drags, the drawn rows of long files, the marker strip, what an edit makes out of date, cells and wide characters.
// Built and run by tests/minimap/run.py.
#include "stdafx.h"
#include "MinimapLayout.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace Minimap;

static int g_checks = 0, g_failed = 0;
#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failed; std::printf("FAILED line %d: %s\n", __LINE__, #cond); } } while (0)
#define CHECK_NEAR(a, b, eps) CHECK(std::fabs(static_cast<double>(a) - static_cast<double>(b)) <= (eps))

static Input Make(int height, double rowH, SizeMode mode, int64_t total, int64_t first, int64_t onScreen, bool endAtLast = true)
{
	Input in;
	in.height = height; in.rowHeight = rowH; in.mode = mode; in.totalRows = total; in.firstRow = first; in.rowsOnScreen = onScreen;
	in.maxFirstRow = endAtLast ? (total > onScreen ? total - onScreen : 0) : total - 1;
	in.minSliderHeight = 8;
	return in;
}

// the drawn rows cover each pixel of the content at most once, in order, and never more rows than pixels
static void CheckSpans(const Layout& l)
{
	std::vector<Span> spans;
	VisibleSpans(l, spans);
	CHECK(static_cast<int>(spans.size()) <= (std::max)(l.height, 1) + 1);
	int lastBottom = -1000000;
	int64_t lastRow = -1;
	bool ordered = true, inside = true;
	for (const Span& s : spans)
	{
		if (s.row <= lastRow || s.y < lastBottom) ordered = false;
		if (s.row < 0 || s.row >= l.totalRows || s.h <= 0 || s.y >= l.height || s.y + s.h <= 0) inside = false;
		lastRow = s.row; lastBottom = s.y + s.h;
	}
	CHECK(ordered);
	CHECK(inside);
}

static void TestProportional()
{
	// a short file: everything at the top, no scrolling of the minimap
	Layout l = Compute(Make(600, 2, SizeMode::Proportional, 100, 0, 40));
	CHECK_NEAR(l.rowH, 2, 1e-12);
	CHECK_NEAR(l.contentH, 200, 1e-9);
	CHECK(l.top == 0);
	CHECK_NEAR(l.sliderH, 80, 1e-9);
	CHECK_NEAR(l.sliderY, 0, 1e-9);
	CHECK_NEAR(l.travel, 120, 1e-9);           // the box moves over the drawn rows only
	l = Compute(Make(600, 2, SizeMode::Proportional, 100, 60, 40));
	CHECK_NEAR(l.sliderY, 120, 1e-9);          // at the end: the box ends with the content
	CHECK_NEAR(l.sliderY + l.sliderH, l.contentH, 1e-9);
	CheckSpans(l);

	// a long file: the minimap content scrolls with the editor so that the box stays over its rows
	for (int64_t first : { (int64_t)0, (int64_t)1, (int64_t)500, (int64_t)4321, (int64_t)9960 })
	{
		l = Compute(Make(600, 2, SizeMode::Proportional, 10000, first, 40));
		const double rowAtBoxTop = (l.sliderY + l.top) / l.rowH;
		CHECK(std::fabs(rowAtBoxTop - static_cast<double>(first)) <= 1.0);   // within the whole-pixel rounding of top
		CHECK(l.top >= 0 && l.top <= l.contentH - l.height);
		CHECK(l.sliderY >= 0 && l.sliderY + l.sliderH <= l.height + 1e-9);
		CheckSpans(l);
	}
	l = Compute(Make(600, 2, SizeMode::Proportional, 10000, 9960, 40));
	CHECK(l.top == static_cast<int>(20000 - 600));
	CHECK_NEAR(l.sliderY + l.sliderH, 600, 1e-9);

	// the box has a smallest size
	l = Compute(Make(600, 2, SizeMode::Proportional, 10000, 0, 2));
	CHECK_NEAR(l.sliderH, 8, 1e-9);
	// and is never taller than the minimap
	l = Compute(Make(100, 3, SizeMode::Proportional, 1000, 0, 200));
	CHECK_NEAR(l.sliderH, 100, 1e-9);
	CHECK_NEAR(l.travel, 0, 1e-9);
}

static void TestFitAndFill()
{
	// Fit: a long file shrinks to the height; a short one keeps its rows' size
	Layout l = Compute(Make(600, 2, SizeMode::Fit, 1200, 0, 40));
	CHECK_NEAR(l.rowH, 0.5, 1e-12);
	CHECK(l.Sampled());
	CHECK(l.top == 0);
	CHECK_NEAR(l.contentH, 600, 1e-9);
	l = Compute(Make(600, 2, SizeMode::Fit, 100, 0, 40));
	CHECK_NEAR(l.rowH, 2, 1e-12);
	CHECK(!l.Sampled());
	// Fill: always the whole height, also enlarged
	l = Compute(Make(600, 2, SizeMode::Fill, 100, 0, 40));
	CHECK_NEAR(l.rowH, 6, 1e-12);
	CHECK_NEAR(l.contentH, 600, 1e-9);
	l = Compute(Make(600, 2, SizeMode::Fill, 1000000, 500000, 40));
	CHECK(l.Sampled());
	CHECK(l.top == 0);
	CHECK_NEAR(l.sliderH, 8, 1e-9);
	CheckSpans(l);
	// sampled: one drawn row per pixel row, never more
	std::vector<Span> spans;
	VisibleSpans(l, spans);
	CHECK(spans.size() == 600);
	CHECK(spans.front().row == 0);
	CHECK(spans.back().row < 1000000 && spans.back().row >= 1000000 - 1000000 / 600 - 1);
	for (size_t i = 0; i < spans.size(); ++i) { if (spans[i].h != 1 || spans[i].y != static_cast<int>(i)) { CHECK(false); break; } }
}

static void TestHugeFiles()
{
	// a billion rows: no overflow, the numbers stay in range
	const int64_t big = 1000000000LL;
	Layout l = Compute(Make(1000, 2, SizeMode::Proportional, big, big / 2, 50));
	CHECK(l.top > 0);
	CHECK(l.sliderY >= 0 && l.sliderY + l.sliderH <= 1000 + 1e-6);
	CheckSpans(l);
	std::vector<Span> spans;
	VisibleSpans(l, spans);
	CHECK(spans.size() <= 501);
	l = Compute(Make(1000, 2, SizeMode::Fit, big, big - 50, 50));
	CHECK_NEAR(l.sliderY + l.sliderH, 1000, 1e-6);
	CHECK(FirstRowForClick(l, 1000, ClickAction::Center) == big - 50);   // the bottom edge: the last rows
	CHECK(FirstRowForClick(l, 999, ClickAction::Center) >= big - big / 1000 - 50); // the last pixel row stands for a million rows
	CHECK(FirstRowForClick(l, 0, ClickAction::Center) == 0);
}

static void TestNavigation()
{
	Layout l = Compute(Make(600, 2, SizeMode::Proportional, 1000, 100, 40));
	// RowAtY follows the content (top) and stays inside the document
	CHECK_NEAR(RowAtY(l, 0), l.top / 2.0, 1e-9);
	CHECK(RowAtY(l, -1e9) == 0);
	CHECK(RowAtY(l, 1e9) < 1000);
	// a click centers the row under the mouse
	const int64_t target = static_cast<int64_t>(RowAtY(l, 300));
	CHECK(FirstRowForClick(l, 300, ClickAction::Center) == target - 20);
	// near the start and the end the first row is kept in range
	CHECK(FirstRowForClick(l, 0, ClickAction::Center) == std::max<int64_t>(0, static_cast<int64_t>(RowAtY(l, 0)) - 20));
	Layout end = Compute(Make(600, 2, SizeMode::Proportional, 1000, 960, 40));
	CHECK(FirstRowForClick(end, 599, ClickAction::Center) == 960);
	// page: one screen toward the click, nothing when the click is on the shown rows
	l = Compute(Make(600, 2, SizeMode::Proportional, 300, 100, 40));
	CHECK(FirstRowForClick(l, 290 * 2, ClickAction::Page) == 140);
	CHECK(FirstRowForClick(l, 10, ClickAction::Page) == 60);
	CHECK(FirstRowForClick(l, 110 * 2, ClickAction::Page) == 100);
	CHECK(FirstRowForClick(Compute(Make(600, 2, SizeMode::Proportional, 300, 20, 40)), 0, ClickAction::Page) == 0);

	// the box: inside it, a press starts a drag; the drag moves the box with the mouse
	l = Compute(Make(600, 2, SizeMode::Proportional, 1000, 100, 40));
	CHECK(InSlider(l, l.sliderY + 1));
	CHECK(!InSlider(l, l.sliderY + l.sliderH + 1));
	CHECK(FirstRowForDrag(l, 100, 0) == 100);
	CHECK(FirstRowForDrag(l, 100, l.travel) == l.maxFirstRow);
	CHECK(FirstRowForDrag(l, 100, -l.travel) == 0);
	CHECK(FirstRowForDrag(l, 100, 1e9) == l.maxFirstRow);
	// moving the mouse by the box's travel over a fraction of it moves the editor by that fraction of the file
	const int64_t half = FirstRowForDrag(l, 0, l.travel / 2);
	CHECK(std::llabs(half - l.maxFirstRow / 2) <= 1);
	// after the drag the box is where the mouse put it (the new layout agrees with the drag)
	Layout after = Compute(Make(600, 2, SizeMode::Proportional, 1000, half, 40));
	CHECK(std::fabs(after.sliderY - (l.sliderY * 0 + l.travel / 2)) <= l.travel / l.maxFirstRow + 1e-9);
	// nothing to scroll
	Layout tiny = Compute(Make(600, 2, SizeMode::Proportional, 10, 0, 40));
	CHECK(tiny.maxFirstRow == 0);
	CHECK(FirstRowForDrag(tiny, 0, 100) == 0);
	CHECK(FirstRowForClick(tiny, 500, ClickAction::Center) == 0);
	// "end at last line" off: the editor scrolls up to the last row
	Layout open = Compute(Make(600, 2, SizeMode::Proportional, 1000, 999, 40, false));
	CHECK(open.maxFirstRow == 999);
	CHECK(open.firstRow == 999);
	CHECK(open.sliderY + open.sliderH <= 600 + 1e-9);
	// and the box is still over the first shown row, anywhere in the file
	for (int64_t first : { (int64_t)0, (int64_t)1, (int64_t)333, (int64_t)500, (int64_t)990, (int64_t)999 })
	{
		const Layout o = Compute(Make(600, 2, SizeMode::Proportional, 1000, first, 40, false));
		CHECK(std::fabs((o.sliderY + o.top) / o.rowH - static_cast<double>(first)) <= 1.0);
		CHECK(o.sliderY >= 0 && o.sliderY + o.sliderH <= 600 + 1e-9);
	}
	// a short file: the box goes below the last row at the end
	const Layout shortOpen = Compute(Make(600, 2, SizeMode::Proportional, 100, 99, 40, false));
	CHECK(std::fabs(shortOpen.sliderY / shortOpen.rowH - 99) <= 1e-9);
	CHECK(shortOpen.top == 0);
}

static void TestEmptyAndOdd()
{
	// an empty document still has its one row
	Layout l = Compute(Make(600, 2, SizeMode::Proportional, 0, 0, 40));
	CHECK(l.totalRows == 1);
	CHECK(l.maxFirstRow == 0);
	std::vector<Span> spans;
	VisibleSpans(l, spans);
	CHECK(spans.size() == 1 && spans[0].row == 0 && spans[0].y == 0 && spans[0].h == 2);
	// no height: no rows, no crash
	l = Compute(Make(0, 2, SizeMode::Fill, 100, 0, 40));
	VisibleSpans(l, spans);
	CHECK(spans.empty());
	// a scroll position past the end is held at the end
	Input in = Make(600, 2, SizeMode::Proportional, 100, 500, 40);
	l = Compute(in);
	CHECK(l.firstRow == 60);
	// a fractional row height (Fill of 7 rows in 100 px): rows of 14 and 15 px, no gaps, no overlaps
	l = Compute(Make(100, 2, SizeMode::Fill, 7, 0, 40));
	VisibleSpans(l, spans);
	CHECK(spans.size() == 7);
	int y = 0; bool tiled = true;
	for (const Span& s : spans) { if (s.y != y || s.h < 14 || s.h > 15) tiled = false; y = s.y + s.h; }
	CHECK(tiled);
	CHECK(y == 100);
	// Proportional with a content top: the first span may start above the minimap (cut), never below 0 rows
	l = Compute(Make(101, 3, SizeMode::Proportional, 1000, 333, 40));
	VisibleSpans(l, spans);
	CHECK(!spans.empty() && spans.front().y <= 0 && spans.front().y > -3);
	CheckSpans(l);
}

static void TestDirty()
{
	std::vector<int64_t> lines = { 0, 1, 2, 2, 3, 10, 11, 12 }; // line 2 wraps into two rows
	std::vector<bool> dirty;
	DirtySpans(lines, 2, 2, false, dirty);
	CHECK(dirty == std::vector<bool>({ false, false, true, true, false, false, false, false }));
	// lines added or removed at line 3: every row from there down shows another line now
	DirtySpans(lines, 3, 4, true, dirty);
	CHECK(dirty == std::vector<bool>({ false, false, false, false, true, true, true, true }));
	// a range given backwards
	DirtySpans(lines, 11, 10, false, dirty);
	CHECK(dirty == std::vector<bool>({ false, false, false, false, false, true, true, false }));
	// a change below every drawn row
	DirtySpans(lines, 100, 120, true, dirty);
	CHECK(dirty == std::vector<bool>(8, false));
	DirtySpans({}, 0, 5, true, dirty);
	CHECK(dirty.empty());
}

static void TestCells()
{
	CHECK(CellFor(1, 96).w == 1 && CellFor(1, 96).h == 2);
	CHECK(CellFor(2, 96).w == 2 && CellFor(2, 96).h == 4);
	CHECK(CellFor(1, 144).w == 2 && CellFor(1, 144).h == 3);   // 150 %
	CHECK(CellFor(1, 192).w == 2 && CellFor(1, 192).h == 4);   // 200 %
	CHECK(CellFor(1, 120).w == 1 && CellFor(1, 120).h == 3);   // 125 %
	CHECK(CellFor(3, 192).w == 6 && CellFor(3, 192).h == 12);
	CHECK(CellFor(9, 96).w == 3 && CellFor(0, 96).w == 1);       // scale kept in 1-3
	CHECK(CellFor(1, 0).h == 2);
	// display columns
	CHECK(ColumnsOf('a') == 1);
	CHECK(ColumnsOf(0x00E9) == 1);    // é
	CHECK(ColumnsOf(0x1EA1) == 1);    // ạ (Vietnamese, precomposed)
	CHECK(ColumnsOf(0x0301) == 0);    // combining acute accent
	CHECK(ColumnsOf(0x0323) == 0);    // combining dot below
	CHECK(ColumnsOf(0x4E2D) == 2);    // 中
	CHECK(ColumnsOf(0x3042) == 2);    // あ
	CHECK(ColumnsOf(0xAC00) == 2);    // 가
	CHECK(ColumnsOf(0xFF21) == 2);    // full-width A
	CHECK(ColumnsOf(0x1F600) == 2);   // emoji
	CHECK(ColumnsOf(0x0410) == 1);    // Cyrillic А
	CHECK(ColumnsOf(0x05D0) == 1);    // Hebrew א
	CHECK(ColumnsOf(0x200D) == 0);    // zero width joiner
	CHECK(ColumnsOf(0) == 0);
}

// every combination of sizes: the box stays in the minimap, a click on the box's middle keeps the position, and the
// drawn rows stay in range
static void TestSweep()
{
	const SizeMode modes[] = { SizeMode::Proportional, SizeMode::Fit, SizeMode::Fill };
	const int heights[] = { 1, 7, 100, 777, 1440 };
	const int64_t totals[] = { 1, 2, 39, 40, 41, 1000, 123457, 50000000 };
	const double rowHs[] = { 2, 3, 4, 12 };
	int bad = 0, badSpans = 0, badClick = 0;
	for (SizeMode mode : modes)
		for (int h : heights)
			for (int64_t total : totals)
				for (double rh : rowHs)
					for (int64_t onScreen : { (int64_t)1, (int64_t)40 })
						for (int step = 0; step <= 4; ++step)
						{
							Input in = Make(h, rh, mode, total, 0, onScreen);
							in.firstRow = in.maxFirstRow * step / 4;
							const Layout l = Compute(in);
							if (l.sliderY < -1e-9 || l.sliderY + l.sliderH > h + 1e-6 || l.sliderH < (std::min)(8, h) - 1e-9 || l.top < 0) ++bad;
							std::vector<Span> spans;
							VisibleSpans(l, spans);
							if (static_cast<int>(spans.size()) > h + 1) ++badSpans;
							for (const Span& s : spans) if (s.row < 0 || s.row >= l.totalRows) { ++badSpans; break; }
							// a click in the middle of the box keeps the editor about where it is (centered on its middle row)
							if (l.maxFirstRow > 0 && !l.Sampled() && l.rowsOnScreen * l.rowH >= 8 && l.sliderH < h)
							{
								const int64_t first = FirstRowForClick(l, l.sliderY + l.sliderH / 2, ClickAction::Center);
								if (std::llabs(first - l.firstRow) > 2) ++badClick;
							}
						}
	CHECK(bad == 0);
	CHECK(badSpans == 0);
	CHECK(badClick == 0);
	if (bad || badSpans || badClick) std::printf("sweep: box %d, spans %d, click %d\n", bad, badSpans, badClick);
}

int main()
{
	TestProportional();
	TestFitAndFill();
	TestHugeFiles();
	TestNavigation();
	TestEmptyAndOdd();
	TestDirty();
	TestCells();
	TestSweep();
	std::printf("%d checks, %d failed\n", g_checks, g_failed);
	return g_failed ? 1 : 0;
}
