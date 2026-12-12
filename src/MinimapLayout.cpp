/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h" // the unit tests build with a small stdafx.h of their own (tests/minimap)
#include "MinimapLayout.h"
#include <algorithm>
#include <cmath>

namespace Minimap
{
	namespace
	{
		int64_t Clamp(int64_t v, int64_t lo, int64_t hi) { return v < lo ? lo : (v > hi ? hi : v); }
	}

	Layout Compute(const Input& in)
	{
		Layout l;
		l.height = (std::max)(0, in.height);
		l.totalRows = std::max<int64_t>(1, in.totalRows);
		l.rowsOnScreen = std::max<int64_t>(1, in.rowsOnScreen);
		l.maxFirstRow = Clamp(in.maxFirstRow, 0, l.totalRows - 1);
		l.firstRow = Clamp(in.firstRow, 0, l.maxFirstRow);
		const double base = in.rowHeight > 0 ? in.rowHeight : 2;
		const double fitted = l.height > 0 ? static_cast<double>(l.height) / static_cast<double>(l.totalRows) : base;
		switch (in.mode)
		{
		case SizeMode::Fit: l.rowH = (std::min)(base, fitted); break;   // shrinks long files to fit, never enlarges
		case SizeMode::Fill: l.rowH = fitted; break;                      // always the whole height
		default: l.rowH = base; break;
		}
		if (!(l.rowH > 0)) l.rowH = base;
		l.contentH = static_cast<double>(l.totalRows) * l.rowH;

		// the box: the rows the editor shows, at least minSliderHeight, at most the minimap
		l.sliderH = (std::min)(static_cast<double>(l.height), (std::max)(static_cast<double>(l.rowsOnScreen) * l.rowH, static_cast<double>(in.minSliderHeight)));
		// how far the editor can scroll, in pixels: the last first row plus one screen. That is the document's height,
		// or more when the editor may scroll past the last line (then the box can go below the last row)
		const double scrollH = (std::max)(l.contentH, static_cast<double>(l.maxFirstRow + l.rowsOnScreen) * l.rowH);
		const double shown = (std::max)((std::min)(static_cast<double>(l.height), scrollH), l.sliderH);
		l.travel = (std::max)(0.0, shown - l.sliderH);
		const double ratio = l.maxFirstRow > 0 ? static_cast<double>(l.firstRow) / static_cast<double>(l.maxFirstRow) : 0.0;
		l.sliderY = ratio * l.travel;
		// the document is taller than the minimap: it scrolls with the editor, so that the box stays over the rows
		// it stands for (the box moves at the same speed as the content under it)
		if (scrollH > l.height && l.rowH >= 1.0)
			l.top = static_cast<int>(std::floor(ratio * (scrollH - l.height)));
		else
			l.top = 0;
		return l;
	}

	double RowAtY(const Layout& l, double y)
	{
		if (l.rowH <= 0) return 0;
		double row = (y + l.top) / l.rowH;
		if (row < 0) row = 0;
		const double last = static_cast<double>(l.totalRows) - 1e-9;
		return row > last ? last : row;
	}

	int64_t FirstRowForClick(const Layout& l, double y, ClickAction action)
	{
		const int64_t target = static_cast<int64_t>(RowAtY(l, y));
		int64_t first;
		if (action == ClickAction::Page)
		{
			if (target < l.firstRow) first = l.firstRow - l.rowsOnScreen;
			else if (target >= l.firstRow + l.rowsOnScreen) first = l.firstRow + l.rowsOnScreen;
			else first = l.firstRow;
		}
		else first = target - l.rowsOnScreen / 2;
		return Clamp(first, 0, l.maxFirstRow);
	}

	int64_t FirstRowForDrag(const Layout& l, int64_t startFirst, double dy)
	{
		if (l.travel <= 0 || l.maxFirstRow <= 0) return Clamp(startFirst, 0, l.maxFirstRow);
		const double rows = dy * static_cast<double>(l.maxFirstRow) / l.travel;
		const double first = static_cast<double>(startFirst) + rows;
		if (first <= 0) return 0;
		if (first >= static_cast<double>(l.maxFirstRow)) return l.maxFirstRow;
		return static_cast<int64_t>(std::llround(first));
	}

	bool InSlider(const Layout& l, double y)
	{
		return y >= l.sliderY && y < l.sliderY + l.sliderH;
	}

	void VisibleSpans(const Layout& l, std::vector<Span>& out)
	{
		out.clear();
		if (l.height <= 0) return;
		if (l.Sampled())
		{
			// one row per pixel row: the first row whose top is in that pixel
			for (int y = 0; y < l.height; ++y)
			{
				const int64_t row = static_cast<int64_t>(std::floor((static_cast<double>(y) + l.top) / l.rowH));
				if (row >= l.totalRows) break;
				out.push_back({ row, y, 1 });
			}
			return;
		}
		int64_t row = static_cast<int64_t>(std::floor(static_cast<double>(l.top) / l.rowH));
		for (; row < l.totalRows; ++row)
		{
			const int y0 = static_cast<int>(std::floor(static_cast<double>(row) * l.rowH - l.top + 1e-9));
			const int y1 = static_cast<int>(std::floor(static_cast<double>(row + 1) * l.rowH - l.top + 1e-9));
			if (y0 >= l.height) break;
			if (y1 <= y0) continue;
			const int top = (std::max)(0, y0);
			const int bottom = (std::min)(l.height, y1);
			if (bottom > top) out.push_back({ row, y0, y1 - y0 }); // y0 may be above 0: the row is cut at the top
		}
	}

	void DirtySpans(const std::vector<int64_t>& spanLines, int64_t firstLine, int64_t lastLine, bool linesChanged,
		std::vector<bool>& dirty)
	{
		dirty.assign(spanLines.size(), false);
		if (lastLine < firstLine) std::swap(firstLine, lastLine);
		for (size_t i = 0; i < spanLines.size(); ++i)
			dirty[i] = linesChanged ? spanLines[i] >= firstLine : (spanLines[i] >= firstLine && spanLines[i] <= lastLine);
	}

	Cell CellFor(int scale, int dpi)
	{
		scale = (std::max)(1, (std::min)(3, scale));
		if (dpi <= 0) dpi = 96;
		const double k = scale * dpi / 96.0;
		Cell c;
		c.w = (std::max)(1, static_cast<int>(std::lround(1.0 * k)));
		c.h = (std::max)(2, static_cast<int>(std::lround(2.0 * k)));
		return c;
	}

	int ColumnsOf(uint32_t cp)
	{
		if (cp == 0) return 0;
		// combining marks (accents written as separate characters, as in decomposed Vietnamese)
		if ((cp >= 0x0300 && cp <= 0x036F) || (cp >= 0x1AB0 && cp <= 0x1AFF) || (cp >= 0x1DC0 && cp <= 0x1DFF) ||
			(cp >= 0x20D0 && cp <= 0x20FF) || (cp >= 0xFE20 && cp <= 0xFE2F) || cp == 0x200B || cp == 0x200D || (cp >= 0xFE00 && cp <= 0xFE0F))
			return 0;
		// wide: Hangul Jamo, CJK, Hiragana/Katakana, Hangul syllables, full-width forms, emoji
		if ((cp >= 0x1100 && cp <= 0x115F) || (cp >= 0x2E80 && cp <= 0x303E) || (cp >= 0x3041 && cp <= 0x33FF) ||
			(cp >= 0x3400 && cp <= 0x4DBF) || (cp >= 0x4E00 && cp <= 0x9FFF) || (cp >= 0xA000 && cp <= 0xA4CF) ||
			(cp >= 0xAC00 && cp <= 0xD7A3) || (cp >= 0xF900 && cp <= 0xFAFF) || (cp >= 0xFE30 && cp <= 0xFE4F) ||
			(cp >= 0xFF00 && cp <= 0xFF60) || (cp >= 0xFFE0 && cp <= 0xFFE6) || (cp >= 0x1F300 && cp <= 0x1F64F) ||
			(cp >= 0x1F900 && cp <= 0x1F9FF) || (cp >= 0x20000 && cp <= 0x3FFFD))
			return 2;
		return 1;
	}
}
