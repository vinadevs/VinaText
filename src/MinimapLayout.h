#pragma once
/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// The geometry of the editor minimap: where each row of the document is drawn, where the visible-area box is, and
// which editor scroll position a click or a drag means. No windows here (unit tests: tests/minimap).
//
// A "row" is a display line of the editor: what Scintilla shows on one line of the screen. A long line that word
// wrap splits in 3 is 3 rows; the lines inside a folded block are no rows at all. Scintilla's scroll position
// (SCI_GETFIRSTVISIBLELINE) counts rows too, so the visible area and the minimap always agree. Document lines are
// turned into rows (and back) with SCI_VISIBLEFROMDOCLINE / SCI_DOCLINEFROMVISIBLE.

#include <cstdint>
#include <vector>

namespace Minimap
{
	enum class SizeMode : int { Proportional = 0, Fit = 1, Fill = 2 };
	enum class ClickAction : int { Center = 0, Page = 1 };

	// what the layout is made from
	struct Input
	{
		int height = 0;                 // minimap height in pixels
		double rowHeight = 2;           // pixels per row in Proportional mode (scale and screen DPI included)
		SizeMode mode = SizeMode::Proportional;
		int64_t totalRows = 1;          // rows of the document (at least 1)
		int64_t firstRow = 0;           // the editor's first visible row
		int64_t rowsOnScreen = 1;       // rows the editor shows
		int64_t maxFirstRow = 0;        // the largest first row the editor allows
		int minSliderHeight = 8;        // the visible-area box is never smaller (pixels)
	};

	struct Layout
	{
		double rowH = 2;          // pixels per row (below 1: several rows share a pixel row)
		double contentH = 0;      // height of the whole document drawn at rowH
		int top = 0;              // the content pixel shown at the top of the minimap (whole pixels)
		double sliderY = 0;       // the visible-area box
		double sliderH = 0;
		double travel = 0;        // how far the box can move (pixels)
		int64_t totalRows = 1;
		int64_t firstRow = 0;
		int64_t rowsOnScreen = 1;
		int64_t maxFirstRow = 0;
		int height = 0;
		bool Sampled() const { return rowH < 1.0; }
	};

	Layout Compute(const Input& in);

	// the row under a minimap pixel (fractional: for exact navigation even when many rows share a pixel)
	double RowAtY(const Layout& l, double y);
	// the first row the editor should show after a click at y
	int64_t FirstRowForClick(const Layout& l, double y, ClickAction action);
	// the first row while the box is dragged dy pixels from where the drag started (at startFirst)
	int64_t FirstRowForDrag(const Layout& l, int64_t startFirst, double dy);
	bool InSlider(const Layout& l, double y);

	// one drawn row: rows [row] at pixel y, h pixels high. When rows are smaller than a pixel, one row per pixel
	// row is drawn (the first row of that pixel); the list never has more entries than the minimap has pixels.
	struct Span { int64_t row; int y; int h; };
	void VisibleSpans(const Layout& l, std::vector<Span>& out);

	// the kinds of markers, from the least to the most important
	enum class Mark : uint8_t { None = 0, Saved, Modified, Bookmark, Search, Diagnostic, Count };
	// after text changes in document lines [firstLine, lastLine]: which drawn spans must be drawn again.
	// spanLines[i] = the document line of span i. When lines were added or removed (linesChanged), every line from
	// firstLine down got a new number, so each span from there down is drawn again.
	void DirtySpans(const std::vector<int64_t>& spanLines, int64_t firstLine, int64_t lastLine, bool linesChanged,
		std::vector<bool>& dirty);

	// the sizes of one character cell for a scale (1-3) at a screen DPI
	struct Cell { int w = 1; int h = 2; };
	Cell CellFor(int scale, int dpi);
	// display columns of a Unicode character in the minimap: 0 (combining marks), 1, or 2 (wide Asian characters, emoji)
	int ColumnsOf(uint32_t codePoint);
}
