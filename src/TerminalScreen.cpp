/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// The terminal screen model (TerminalEngine.h): cells, cursor, modes, scroll region, alternate screen, scrollback;
// the key and paste encodings and the command-line quoting.

#include "stdafx.h"
#include "TerminalEngine.h"

#include <algorithm>
#include <cstdio>

namespace Terminal
{
	Screen::Screen(int cols, int rows, size_t maxScrollback)
		: m_parser(*this)
		, m_cols((std::max)(cols, 1))
		, m_rows((std::max)(rows, 1))
		, m_maxScrollback(maxScrollback)
	{
		m_primary.assign(m_rows, BlankLine());
		m_alt.assign(m_rows, BlankLine());
		m_bottom = m_rows - 1;
		m_tabs.assign(m_cols, 0);
		for (int i = 8; i < m_cols; i += 8) m_tabs[i] = 1;
		m_damage.assign(m_rows, 1);
	}

	void Screen::HardReset()
	{
		m_parser.Reset();
		m_decoder.Reset();
		m_style = Style();
		m_modes = Modes();
		m_bAlt = false;
		m_primary.assign(m_rows, BlankLine());
		m_alt.assign(m_rows, BlankLine());
		m_x = m_y = 0;
		m_bPendingWrap = false;
		m_top = 0;
		m_bottom = m_rows - 1;
		m_tabs.assign(m_cols, 0);
		for (int i = 8; i < m_cols; i += 8) m_tabs[i] = 1;
		m_charsetG0 = m_charsetG1 = m_activeCharset = 0;
		m_saved = m_savedAlt = Saved();
		m_bDamageAll = true;
	}

	Cell Screen::BlankCell() const
	{
		Cell c;
		c.style.bg = m_style.bg;  // erased cells take the current background (like xterm)
		return c;
	}

	Line Screen::BlankLine() const
	{
		Line l;
		l.cells.assign(m_cols, BlankCell());
		return l;
	}

	void Screen::Feed(const char* data, size_t size)
	{
		m_decoded.clear();
		m_decoder.Decode(data, size, m_decoded);
		if (!m_decoded.empty()) m_parser.Feed(m_decoded.data(), m_decoded.size());
	}

	void Screen::FeedText(const std::u32string& cps)
	{
		m_parser.Feed(cps.data(), cps.size());
	}

	void Screen::SetMaxScrollback(size_t lines)
	{
		m_maxScrollback = lines;
		TrimScrollback();
	}

	const Line& Screen::LineAt(size_t index) const
	{
		const size_t sb = ScrollbackSize();
		if (index < sb) return m_scrollback[index];
		index -= sb;
		return Buf()[(std::min)(index, static_cast<size_t>(m_rows - 1))];
	}

	bool Screen::TakeDamage(std::vector<uint8_t>& rows, bool& all)
	{
		all = m_bDamageAll;
		rows = m_damage;
		bool any = all;
		for (uint8_t d : m_damage) any = any || d;
		std::fill(m_damage.begin(), m_damage.end(), static_cast<uint8_t>(0));
		m_bDamageAll = false;
		return any;
	}

	size_t Screen::MemoryEstimate() const
	{
		size_t cells = 0;
		for (const Line& l : m_scrollback) cells += l.cells.capacity();
		for (const Line& l : m_primary) cells += l.cells.capacity();
		for (const Line& l : m_alt) cells += l.cells.capacity();
		return cells * sizeof(Cell) + (m_scrollback.size() + m_primary.size() + m_alt.size()) * sizeof(Line);
	}

	// ---------------------------------------------------------------- printing
	char32_t Screen::MapCharset(char32_t cp) const
	{
		const int set = m_activeCharset ? m_charsetG1 : m_charsetG0;
		if (set != 1 || cp < 0x5F || cp > 0x7E) return cp;
		// DEC special graphics (line drawing)
		static const char32_t kDec[] = {
			0x00A0, 0x25C6, 0x2592, 0x2409, 0x240C, 0x240D, 0x240A, 0x00B0, 0x00B1, 0x2424, 0x240B, 0x2518, 0x2510, 0x250C,
			0x2514, 0x253C, 0x23BA, 0x23BB, 0x2500, 0x23BC, 0x23BD, 0x251C, 0x2524, 0x2534, 0x252C, 0x2502, 0x2264, 0x2265,
			0x03C0, 0x2260, 0x00A3, 0x00B7 };
		return kDec[cp - 0x5F];
	}

	void Screen::FixWideAt(int row, int col)
	{
		if (col < 0 || col >= m_cols) return;
		std::vector<Cell>& cells = Buf()[row].cells;
		Cell& c = cells[col];
		if (c.width == 0 && col > 0)
		{
			cells[col - 1] = BlankCell();
			c = BlankCell();
		}
		else if (c.width == 2 && col + 1 < m_cols)
		{
			cells[col + 1] = BlankCell();
			c = BlankCell();
		}
	}

	void Screen::Print(char32_t cp)
	{
		cp = MapCharset(cp);
		int width = CharWidth(cp);
		std::vector<Line>& rows = Buf();
		if (width == 0)
		{
			// a combining mark goes over the character before the cursor
			int x = m_bPendingWrap ? m_x : m_x - 1;
			if (x < 0) return;
			Cell* c = &rows[m_y].cells[x];
			if (c->width == 0 && x > 0) c = &rows[m_y].cells[x - 1];
			if (c->comb == 0) c->comb = cp;
			Damage(m_y);
			return;
		}
		if (m_bPendingWrap)
		{
			m_bPendingWrap = false;
			if (m_modes.autoWrap)
			{
				rows[m_y].wrapped = true;
				m_x = 0;
				LineFeed();
			}
		}
		if (width == 2 && m_cols < 2) width = 1;
		if (width == 2 && m_x == m_cols - 1)
		{
			// a wide character does not fit in the last column
			if (m_modes.autoWrap)
			{
				ClearCells(m_y, m_x, m_x);
				Buf()[m_y].wrapped = true;
				m_x = 0;
				LineFeed();
			}
			else m_x = m_cols - 2;
		}
		if (m_modes.insertMode) InsertCells(width);
		FixWideAt(m_y, m_x);
		if (width == 2) FixWideAt(m_y, m_x + 1);
		std::vector<Cell>& cells = Buf()[m_y].cells;
		Cell& c = cells[m_x];
		c.ch = cp;
		c.comb = 0;
		c.style = m_style;
		c.width = static_cast<uint8_t>(width);
		if (width == 2)
		{
			Cell& c2 = cells[m_x + 1];
			c2.ch = U' ';
			c2.comb = 0;
			c2.style = m_style;
			c2.width = 0;
		}
		Damage(m_y);
		m_lastPrinted = cp;
		m_x += width;
		if (m_x >= m_cols)
		{
			m_x = m_cols - 1;
			m_bPendingWrap = m_modes.autoWrap;  // the next character wraps (DEC "last column" rule)
		}
	}

	// ---------------------------------------------------------------- controls
	void Screen::Execute(char32_t control)
	{
		switch (control)
		{
		case 0x07: if (onBell) onBell(); break;
		case 0x08:
			if (m_bPendingWrap) m_bPendingWrap = false;
			else if (m_x > 0) --m_x;
			break;
		case 0x09: Tab(1); break;
		case 0x0A: case 0x0B: case 0x0C:
			m_bPendingWrap = false;
			LineFeed();
			if (m_modes.newLineMode) m_x = 0;
			break;
		case 0x0D: m_x = 0; m_bPendingWrap = false; break;
		case 0x0E: m_activeCharset = 1; break;  // SO: G1
		case 0x0F: m_activeCharset = 0; break;  // SI: G0
		case 0x84: m_bPendingWrap = false; LineFeed(); break;              // IND
		case 0x85: m_bPendingWrap = false; m_x = 0; LineFeed(); break;     // NEL
		case 0x88: if (m_x < m_cols) m_tabs[m_x] = 1; break;               // HTS
		case 0x8D: ReverseIndex(); break;                                  // RI
		default: break;
		}
	}

	void Screen::LineFeed()
	{
		if (m_y == m_bottom) ScrollUp(m_top, m_bottom, 1);
		else if (m_y < m_rows - 1) ++m_y;
	}

	void Screen::ReverseIndex()
	{
		m_bPendingWrap = false;
		if (m_y == m_top) ScrollDown(m_top, m_bottom, 1);
		else if (m_y > 0) --m_y;
	}

	void Screen::PushScrollback(Line&& line)
	{
		if (m_maxScrollback == 0) { ++m_nDroppedLines; ++m_nPushedLines; return; }
		// only the cells up to the last one that is not blank are kept
		size_t n = line.cells.size();
		while (n > 0 && line.cells[n - 1].IsBlank()) --n;
		Line kept;
		kept.cells.assign(line.cells.begin(), line.cells.begin() + n);
		kept.wrapped = line.wrapped;
		m_scrollback.push_back(std::move(kept));
		++m_nPushedLines;
		TrimScrollback();
	}

	void Screen::TrimScrollback()
	{
		while (m_scrollback.size() > m_maxScrollback)
		{
			m_scrollback.pop_front();
			++m_nDroppedLines;
		}
	}

	void Screen::ScrollUp(int top, int bottom, int count)
	{
		std::vector<Line>& rows = Buf();
		count = (std::min)(count, bottom - top + 1);
		if (count <= 0) return;
		// lines leaving the top of the whole primary screen go to the scrollback
		if (!m_bAlt && top == 0)
		{
			for (int i = 0; i < count; ++i) PushScrollback(std::move(rows[i]));
		}
		std::rotate(rows.begin() + top, rows.begin() + top + count, rows.begin() + bottom + 1);
		for (int r = bottom - count + 1; r <= bottom; ++r) rows[r] = BlankLine();
		DamageRange(top, bottom);
	}

	void Screen::ScrollDown(int top, int bottom, int count)
	{
		std::vector<Line>& rows = Buf();
		count = (std::min)(count, bottom - top + 1);
		if (count <= 0) return;
		std::rotate(rows.begin() + top, rows.begin() + bottom + 1 - count, rows.begin() + bottom + 1);
		for (int r = top; r < top + count; ++r) rows[r] = BlankLine();
		DamageRange(top, bottom);
	}

	void Screen::ClearCells(int row, int from, int to)
	{
		from = (std::max)(from, 0);
		to = (std::min)(to, m_cols - 1);
		if (from > to) return;
		FixWideAt(row, from);
		FixWideAt(row, to);
		std::vector<Cell>& cells = Buf()[row].cells;
		const Cell blank = BlankCell();
		for (int c = from; c <= to; ++c) cells[c] = blank;
		Damage(row);
	}

	void Screen::InsertCells(int count)
	{
		std::vector<Cell>& cells = Buf()[m_y].cells;
		count = (std::min)(count, m_cols - m_x);
		if (count <= 0) return;
		FixWideAt(m_y, m_x);
		std::move_backward(cells.begin() + m_x, cells.end() - count, cells.end());
		const Cell blank = BlankCell();
		for (int c = m_x; c < m_x + count; ++c) cells[c] = blank;
		if (cells[m_cols - 1].width == 2) cells[m_cols - 1] = blank;  // a wide character pushed out of the line
		Damage(m_y);
	}

	void Screen::DeleteCells(int count)
	{
		std::vector<Cell>& cells = Buf()[m_y].cells;
		count = (std::min)(count, m_cols - m_x);
		if (count <= 0) return;
		FixWideAt(m_y, m_x);
		FixWideAt(m_y, m_x + count - 1);
		std::move(cells.begin() + m_x + count, cells.end(), cells.begin() + m_x);
		const Cell blank = BlankCell();
		for (int c = m_cols - count; c < m_cols; ++c) cells[c] = blank;
		if (cells[m_x].width == 0) cells[m_x] = blank;
		Damage(m_y);
	}

	void Screen::InsertLines(int count)
	{
		if (m_y < m_top || m_y > m_bottom) return;
		ScrollDown(m_y, m_bottom, count);
		m_x = 0;
		m_bPendingWrap = false;
	}

	void Screen::DeleteLines(int count)
	{
		if (m_y < m_top || m_y > m_bottom) return;
		// lines deleted inside the screen never go to the scrollback
		std::vector<Line>& rows = Buf();
		count = (std::min)(count, m_bottom - m_y + 1);
		std::rotate(rows.begin() + m_y, rows.begin() + m_y + count, rows.begin() + m_bottom + 1);
		for (int r = m_bottom - count + 1; r <= m_bottom; ++r) rows[r] = BlankLine();
		DamageRange(m_y, m_bottom);
		m_x = 0;
		m_bPendingWrap = false;
	}

	void Screen::EraseInDisplay(int mode)
	{
		switch (mode)
		{
		case 0:
			EraseInLine(0);
			for (int r = m_y + 1; r < m_rows; ++r) { Buf()[r] = BlankLine(); Damage(r); }
			break;
		case 1:
			for (int r = 0; r < m_y; ++r) { Buf()[r] = BlankLine(); Damage(r); }
			EraseInLine(1);
			break;
		case 2:
			for (int r = 0; r < m_rows; ++r) Buf()[r] = BlankLine();
			DamageRange(0, m_rows - 1);
			break;
		case 3:  // the scrollback (xterm)
			if (!m_bAlt)
			{
				m_nDroppedLines += m_scrollback.size();
				m_scrollback.clear();
				m_scrollback.shrink_to_fit();
				m_bDamageAll = true;
			}
			break;
		}
	}

	void Screen::EraseInLine(int mode)
	{
		switch (mode)
		{
		case 0: ClearCells(m_y, m_x, m_cols - 1); Buf()[m_y].wrapped = false; break;
		case 1: ClearCells(m_y, 0, m_x); break;
		case 2: ClearCells(m_y, 0, m_cols - 1); Buf()[m_y].wrapped = false; break;
		}
	}

	void Screen::MoveTo(int x, int y)
	{
		if (m_modes.originMode)
		{
			y += m_top;
			y = (std::max)(m_top, (std::min)(y, m_bottom));
		}
		else y = (std::max)(0, (std::min)(y, m_rows - 1));
		m_x = (std::max)(0, (std::min)(x, m_cols - 1));
		m_y = y;
		m_bPendingWrap = false;
	}

	void Screen::ClampCursor()
	{
		m_x = (std::max)(0, (std::min)(m_x, m_cols - 1));
		m_y = (std::max)(0, (std::min)(m_y, m_rows - 1));
	}

	void Screen::Tab(int count)
	{
		m_bPendingWrap = false;
		while (count-- > 0 && m_x < m_cols - 1)
		{
			++m_x;
			while (m_x < m_cols - 1 && !m_tabs[m_x]) ++m_x;
		}
	}

	void Screen::BackTab(int count)
	{
		m_bPendingWrap = false;
		while (count-- > 0 && m_x > 0)
		{
			--m_x;
			while (m_x > 0 && !m_tabs[m_x]) --m_x;
		}
	}

	void Screen::SaveCursor()
	{
		Saved& s = m_bAlt ? m_savedAlt : m_saved;
		s.x = m_x; s.y = m_y; s.style = m_style; s.originMode = m_modes.originMode; s.autoWrap = m_modes.autoWrap;
		s.charsetG0 = m_charsetG0; s.charsetG1 = m_charsetG1; s.activeCharset = m_activeCharset; s.pendingWrap = m_bPendingWrap;
	}

	void Screen::RestoreCursor()
	{
		const Saved& s = m_bAlt ? m_savedAlt : m_saved;
		m_x = s.x; m_y = s.y; m_style = s.style; m_modes.originMode = s.originMode; m_modes.autoWrap = s.autoWrap;
		m_charsetG0 = s.charsetG0; m_charsetG1 = s.charsetG1; m_activeCharset = s.activeCharset; m_bPendingWrap = s.pendingWrap;
		ClampCursor();
	}

	void Screen::SwitchScreen(bool alt, bool clear)
	{
		if (alt == m_bAlt) { if (alt && clear) { m_alt.assign(m_rows, BlankLine()); m_bDamageAll = true; } return; }
		m_bAlt = alt;
		if (alt && clear) m_alt.assign(m_rows, BlankLine());
		m_top = 0;
		m_bottom = m_rows - 1;
		m_bPendingWrap = false;
		m_bDamageAll = true;
	}

	// ---------------------------------------------------------------- ESC
	void Screen::EscDispatch(const char* intermediates, char32_t final)
	{
		const char i0 = intermediates[0];
		if (i0 == 0)
		{
			switch (final)
			{
			case '7': SaveCursor(); break;
			case '8': RestoreCursor(); break;
			case 'D': m_bPendingWrap = false; LineFeed(); break;
			case 'E': m_bPendingWrap = false; m_x = 0; LineFeed(); break;
			case 'H': if (m_x < m_cols) m_tabs[m_x] = 1; break;
			case 'M': ReverseIndex(); break;
			case 'c': HardReset(); break;
			case '=': m_modes.appKeypad = true; break;
			case '>': m_modes.appKeypad = false; break;
			default: break;
			}
		}
		else if (i0 == '(' || i0 == ')')
		{
			const int set = final == '0' ? 1 : 0;
			(i0 == '(' ? m_charsetG0 : m_charsetG1) = set;
		}
		else if (i0 == '#' && final == '8')  // DECALN: the screen filled with E
		{
			for (Line& l : Buf()) { for (Cell& c : l.cells) { c = Cell(); c.ch = U'E'; } l.wrapped = false; }
			m_top = 0; m_bottom = m_rows - 1;
			MoveTo(0, 0);
			m_bDamageAll = true;
		}
	}

	// ---------------------------------------------------------------- CSI
	void Screen::CsiDispatch(char privateMarker, const Params& p, const char* intermediates, char32_t final)
	{
		const char i0 = intermediates[0];
		if (privateMarker == '?')
		{
			switch (final)
			{
			case 'h': SetMode('?', p, true); break;
			case 'l': SetMode('?', p, false); break;
			case 'J': EraseInDisplay(p.Get(0, 0)); break;  // DECSED (no protected cells: same as ED)
			case 'K': EraseInLine(p.Get(0, 0)); break;
			case 'n':
				if (p.Get(0, 0) == 6)
				{
					char buf[48];
					sprintf_s(buf, "\x1b[?%d;%dR", m_y - (m_modes.originMode ? m_top : 0) + 1, m_x + 1);
					Reply(buf);
				}
				break;
			default: break;
			}
			return;
		}
		if (privateMarker == '>')
		{
			if (final == 'c') Reply("\x1b[>0;10;1c");  // secondary device attributes
			return;  // other '>' sequences (modifyOtherKeys...) are not supported
		}
		if (privateMarker != 0) return;
		if (i0 == ' ' && final == 'q') { m_modes.cursorShape = (std::min)(p.Get(0, 0), 6); Damage(m_y); return; }
		if (i0 == '!' && final == 'p')  // DECSTR soft reset
		{
			m_modes.cursorVisible = true; m_modes.insertMode = false; m_modes.originMode = false; m_modes.autoWrap = true;
			m_modes.appCursorKeys = false; m_modes.appKeypad = false;
			m_style = Style(); m_top = 0; m_bottom = m_rows - 1; m_saved = Saved(); m_charsetG0 = m_charsetG1 = m_activeCharset = 0;
			return;
		}
		if (i0 != 0) return;

		switch (final)
		{
		case '@': InsertCells(p.Nz(0, 1)); break;
		case 'A': { const int top = m_y >= m_top ? m_top : 0; m_y = (std::max)(top, m_y - p.Nz(0, 1)); m_bPendingWrap = false; break; }
		case 'B': case 'e': { const int bottom = m_y <= m_bottom ? m_bottom : m_rows - 1; m_y = (std::min)(bottom, m_y + p.Nz(0, 1)); m_bPendingWrap = false; break; }
		case 'C': case 'a': m_x = (std::min)(m_cols - 1, m_x + p.Nz(0, 1)); m_bPendingWrap = false; break;
		case 'D': m_x = (std::max)(0, m_x - p.Nz(0, 1)); m_bPendingWrap = false; break;
		case 'E': { const int bottom = m_y <= m_bottom ? m_bottom : m_rows - 1; m_y = (std::min)(bottom, m_y + p.Nz(0, 1)); m_x = 0; m_bPendingWrap = false; break; }
		case 'F': { const int top = m_y >= m_top ? m_top : 0; m_y = (std::max)(top, m_y - p.Nz(0, 1)); m_x = 0; m_bPendingWrap = false; break; }
		case 'G': case '`': m_x = (std::max)(0, (std::min)(m_cols - 1, p.Nz(0, 1) - 1)); m_bPendingWrap = false; break;
		case 'H': case 'f': MoveTo(p.Nz(1, 1) - 1, p.Nz(0, 1) - 1); break;
		case 'I': Tab(p.Nz(0, 1)); break;
		case 'J': EraseInDisplay(p.Get(0, 0)); break;
		case 'K': EraseInLine(p.Get(0, 0)); break;
		case 'L': InsertLines(p.Nz(0, 1)); break;
		case 'M': DeleteLines(p.Nz(0, 1)); break;
		case 'P': DeleteCells(p.Nz(0, 1)); break;
		case 'S': ScrollUp(m_top, m_bottom, p.Nz(0, 1)); break;
		case 'T': if (p.count <= 1) ScrollDown(m_top, m_bottom, p.Nz(0, 1)); break;
		case 'X': { const int n = p.Nz(0, 1); ClearCells(m_y, m_x, m_x + n - 1); break; }
		case 'Z': BackTab(p.Nz(0, 1)); break;
		case 'b':  // REP: the last printed character again (bounded by the screen size)
			if (m_lastPrinted)
			{
				const int n = (std::min)(p.Nz(0, 1), m_cols * m_rows);
				for (int i = 0; i < n; ++i) Print(m_lastPrinted);
			}
			break;
		case 'c': if (p.Get(0, 0) == 0) Reply("\x1b[?62;22c"); break;  // primary device attributes: VT220 with ANSI color
		case 'd': MoveTo(m_x, p.Nz(0, 1) - 1); break;
		case 'g':
			if (p.Get(0, 0) == 0) { if (m_x < m_cols) m_tabs[m_x] = 0; }
			else if (p.Get(0, 0) == 3) std::fill(m_tabs.begin(), m_tabs.end(), static_cast<uint8_t>(0));
			break;
		case 'h': SetMode(0, p, true); break;
		case 'l': SetMode(0, p, false); break;
		case 'm': SelectGraphicRendition(p); break;
		case 'n':
			if (p.Get(0, 0) == 5) Reply("\x1b[0n");
			else if (p.Get(0, 0) == 6)
			{
				char buf[48];
				sprintf_s(buf, "\x1b[%d;%dR", m_y - (m_modes.originMode ? m_top : 0) + 1, m_x + 1);
				Reply(buf);
			}
			break;
		case 'r':
		{
			const int top = p.Nz(0, 1) - 1;
			const int bottom = p.Nz(1, m_rows) - 1;
			if (top < bottom && bottom < m_rows) { m_top = top; m_bottom = bottom; }
			else if (p.count == 0) { m_top = 0; m_bottom = m_rows - 1; }
			MoveTo(0, 0);
			break;
		}
		case 's': if (p.count == 0) SaveCursor(); break;
		case 'u': if (p.count == 0) RestoreCursor(); break;
		case 't':
			if (p.Get(0, 0) == 18)  // the text area size (other window operations are not answered)
			{
				char buf[48];
				sprintf_s(buf, "\x1b[8;%d;%dt", m_rows, m_cols);
				Reply(buf);
			}
			break;
		default: break;
		}
	}

	void Screen::SetMode(char privateMarker, const Params& p, bool set)
	{
		for (int i = 0; i < p.count; ++i)
		{
			const int mode = p.value[i];
			if (privateMarker == '?')
			{
				switch (mode)
				{
				case 1: m_modes.appCursorKeys = set; break;
				case 5: m_modes.reverseVideo = set; m_bDamageAll = true; break;
				case 6: m_modes.originMode = set; MoveTo(0, 0); break;
				case 7: m_modes.autoWrap = set; if (!set) m_bPendingWrap = false; break;
				case 25: m_modes.cursorVisible = set; Damage(m_y); break;
				case 47: SwitchScreen(set, false); break;
				case 1047: if (!set && m_bAlt) m_alt.assign(m_rows, BlankLine()); SwitchScreen(set, false); break;
				case 1048: if (set) SaveCursor(); else RestoreCursor(); break;
				case 1049:
					if (set) { if (!m_bAlt) SaveCursor(); SwitchScreen(true, true); MoveTo(0, 0); }
					else if (m_bAlt) { SwitchScreen(false, false); RestoreCursor(); }
					break;
				case 1004: m_modes.focusEvents = set; break;
				case 2004: m_modes.bracketedPaste = set; break;
				case 9: case 1000: case 1002: case 1003: m_modes.mouseTracking = set ? mode : 0; break;
				default: break;
				}
			}
			else
			{
				if (mode == 4) m_modes.insertMode = set;
				else if (mode == 20) m_modes.newLineMode = set;
			}
		}
	}

	void Screen::SelectGraphicRendition(const Params& p)
	{
		if (p.count == 0) { m_style = Style(); return; }
		for (int i = 0; i < p.count; ++i)
		{
			const int v = p.Get(i, 0);
			if (p.sub[i]) continue;  // sub-parameters are read with their parameter
			switch (v)
			{
			case 0: m_style = Style(); break;
			case 1: m_style.flags |= AttrBold; break;
			case 2: m_style.flags |= AttrFaint; break;
			case 3: m_style.flags |= AttrItalic; break;
			case 4:
			{
				m_style.flags &= ~(AttrUnderline | AttrDoubleUnderline);
				const int kind = (i + 1 < p.count && p.sub[i + 1]) ? p.Get(i + 1, 1) : 1;  // 4:0 none, 4:2 double, 4:3 curly...
				if (kind == 2) m_style.flags |= AttrDoubleUnderline;
				else if (kind != 0) m_style.flags |= AttrUnderline;
				break;
			}
			case 5: case 6: m_style.flags |= AttrBlink; break;
			case 7: m_style.flags |= AttrInverse; break;
			case 8: m_style.flags |= AttrHidden; break;
			case 9: m_style.flags |= AttrStrike; break;
			case 21: m_style.flags &= ~AttrUnderline; m_style.flags |= AttrDoubleUnderline; break;
			case 22: m_style.flags &= ~(AttrBold | AttrFaint); break;
			case 23: m_style.flags &= ~AttrItalic; break;
			case 24: m_style.flags &= ~(AttrUnderline | AttrDoubleUnderline); break;
			case 25: m_style.flags &= ~AttrBlink; break;
			case 27: m_style.flags &= ~AttrInverse; break;
			case 28: m_style.flags &= ~AttrHidden; break;
			case 29: m_style.flags &= ~AttrStrike; break;
			case 39: m_style.fg = Color::Default; break;
			case 49: m_style.bg = Color::Default; break;
			case 38: case 48: case 58:
			{
				// 38;5;n  38;2;r;g;b  38:5:n  38:2::r:g:b  38:2:r:g:b
				uint32_t color = Color::Default;
				bool ok = false;
				if (i + 1 < p.count && p.sub[i + 1])
				{
					int j = i + 1;
					const int kind = p.Get(j, 0);
					int n = 0;
					while (j + 1 + n < p.count && p.sub[j + 1 + n]) ++n;  // sub-parameters after the kind
					if (kind == 5 && n >= 1) { color = Color::Index(p.Get(j + 1, 0)); ok = true; }
					else if (kind == 2 && n >= 3)
					{
						const int first = n >= 4 ? j + 2 : j + 1;  // with a color space id or without
						color = Color::FromRgb(p.Get(first, 0), p.Get(first + 1, 0), p.Get(first + 2, 0));
						ok = true;
					}
					i = j + n;
				}
				else if (i + 1 < p.count)
				{
					const int kind = p.Get(i + 1, 0);
					if (kind == 5 && i + 2 < p.count) { color = Color::Index(p.Get(i + 2, 0)); ok = true; i += 2; }
					else if (kind == 2 && i + 4 < p.count)
					{
						color = Color::FromRgb(p.Get(i + 2, 0), p.Get(i + 3, 0), p.Get(i + 4, 0));
						ok = true;
						i += 4;
					}
					else i = p.count;  // malformed: the rest is ignored
				}
				if (ok && v == 38) m_style.fg = color;
				else if (ok && v == 48) m_style.bg = color;
				break;  // 58: underline color, read and ignored
			}
			case 59: break;
			default:
				if (v >= 30 && v <= 37) m_style.fg = Color::Index(v - 30);
				else if (v >= 40 && v <= 47) m_style.bg = Color::Index(v - 40);
				else if (v >= 90 && v <= 97) m_style.fg = Color::Index(v - 90 + 8);
				else if (v >= 100 && v <= 107) m_style.bg = Color::Index(v - 100 + 8);
				break;
			}
		}
	}

	// ---------------------------------------------------------------- OSC
	void Screen::OscDispatch(const std::u32string& text)
	{
		// The terminal output is not trusted. Window titles (0, 2) do not change the tab title (it stays the shell's
		// name), hyperlinks (8) show their text only, clipboard access (52) and color queries (4, 10, 11...) are
		// ignored: nothing in the output can read or write the clipboard, open links or run commands.
		(void)text;
	}

	// ---------------------------------------------------------------- resize
	void Screen::Resize(int cols, int rows)
	{
		cols = (std::max)(cols, 1);
		rows = (std::max)(rows, 1);
		if (cols == m_cols && rows == m_rows) return;
		const int oldCols = m_cols;
		m_cols = cols;
		auto fitLine = [&](Line& l)
		{
			if (static_cast<int>(l.cells.size()) > cols)
			{
				l.cells.resize(cols);
				if (l.cells[cols - 1].width == 2) l.cells[cols - 1] = Cell();
				l.wrapped = false;
			}
			else if (static_cast<int>(l.cells.size()) < cols) l.cells.resize(cols, Cell());
		};
		for (Line& l : m_primary) fitLine(l);
		for (Line& l : m_alt) fitLine(l);

		auto fitRows = [&](std::vector<Line>& buffer, bool active, bool primary)
		{
			int removedTop = 0;
			while (static_cast<int>(buffer.size()) > rows)
			{
				// blank lines below the cursor go first, then the top lines (to the scrollback for the primary screen)
				const int last = static_cast<int>(buffer.size()) - 1;
				bool blank = true;
				for (const Cell& c : buffer[last].cells) if (!c.IsBlank()) { blank = false; break; }
				if (blank && (!active || last > m_y)) { buffer.pop_back(); continue; }
				if (primary) PushScrollback(std::move(buffer.front()));
				buffer.erase(buffer.begin());
				++removedTop;
			}
			while (static_cast<int>(buffer.size()) < rows)
			{
				Line l;
				l.cells.assign(cols, Cell());
				buffer.push_back(std::move(l));
			}
			if (active) m_y -= removedTop;
		};
		fitRows(m_primary, !m_bAlt, true);
		fitRows(m_alt, m_bAlt, false);
		m_rows = rows;
		m_saved.y = (std::min)(m_saved.y, rows - 1);
		m_savedAlt.y = (std::min)(m_savedAlt.y, rows - 1);
		m_saved.x = (std::min)(m_saved.x, cols - 1);
		m_savedAlt.x = (std::min)(m_savedAlt.x, cols - 1);
		m_tabs.resize(cols, 0);
		for (int i = (oldCols / 8 + 1) * 8; i < cols; i += 8) m_tabs[i] = 1;
		m_top = 0;
		m_bottom = rows - 1;
		m_bPendingWrap = false;
		ClampCursor();
		m_damage.assign(rows, 1);
		m_bDamageAll = true;
	}

	// ---------------------------------------------------------------- text
	static void AppendCellText(const Cell& c, std::wstring& out)
	{
		if (c.width == 0) return;  // the second half of a wide character
		AppendUtf16(c.ch, out);
		if (c.comb) AppendUtf16(c.comb, out);
	}

	std::wstring Screen::Text(uint64_t fromLine, int fromCol, uint64_t toLine, int toCol) const
	{
		std::wstring out;
		const uint64_t first = FirstLineNumber();
		const uint64_t last = first + TotalLines() - 1;
		if (toLine < first || fromLine > last || fromLine > toLine) return out;
		if (fromLine < first) { fromLine = first; fromCol = 0; }
		if (toLine > last) { toLine = last; toCol = INT_MAX; }
		for (uint64_t n = fromLine; n <= toLine; ++n)
		{
			const Line& line = LineAt(static_cast<size_t>(n - first));
			const int size = static_cast<int>(line.cells.size());
			const int c0 = n == fromLine ? (std::max)(fromCol, 0) : 0;
			const int c1 = n == toLine ? (std::min)(toCol, size - 1) : size - 1;
			std::wstring part;
			for (int c = c0; c <= c1; ++c) AppendCellText(line.cells[c], part);
			const bool joined = line.wrapped && n != toLine && c1 == size - 1;
			if (!joined)
			{
				while (!part.empty() && part.back() == L' ') part.pop_back();
			}
			out += part;
			if (n != toLine && !joined) out += L"\r\n";
		}
		return out;
	}

	std::wstring Screen::RowText(int row) const
	{
		std::wstring out;
		if (row < 0 || row >= m_rows) return out;
		for (const Cell& c : Buf()[row].cells) AppendCellText(c, out);
		while (!out.empty() && out.back() == L' ') out.pop_back();
		return out;
	}

	// ================================================================ input
	bool EncodeKey(unsigned vk, unsigned modifiers, bool extended, const Modes& modes, std::string& out)
	{
		const bool shift = (modifiers & ModShift) != 0, alt = (modifiers & ModAlt) != 0, ctrl = (modifiers & ModCtrl) != 0;
		const int mod = 1 + (shift ? 1 : 0) + (alt ? 2 : 0) + (ctrl ? 4 : 0);
		const std::string m = std::to_string(mod);
		out.clear();
		switch (vk)
		{
		case VK_UP: case VK_DOWN: case VK_RIGHT: case VK_LEFT: case VK_HOME: case VK_END:
		{
			const char f = vk == VK_UP ? 'A' : vk == VK_DOWN ? 'B' : vk == VK_RIGHT ? 'C' : vk == VK_LEFT ? 'D' : vk == VK_HOME ? 'H' : 'F';
			if (mod > 1) out = "\x1b[1;" + m + f;
			else out = std::string(modes.appCursorKeys ? "\x1bO" : "\x1b[") + f;
			return true;
		}
		case VK_INSERT: case VK_DELETE: case VK_PRIOR: case VK_NEXT:
		{
			const char* n = vk == VK_INSERT ? "2" : vk == VK_DELETE ? "3" : vk == VK_PRIOR ? "5" : "6";
			out = std::string("\x1b[") + n + (mod > 1 ? ";" + m : "") + "~";
			return true;
		}
		case VK_F1: case VK_F2: case VK_F3: case VK_F4:
		{
			const char f = static_cast<char>('P' + (vk - VK_F1));
			out = mod > 1 ? "\x1b[1;" + m + f : std::string("\x1bO") + f;
			return true;
		}
		case VK_F5: case VK_F6: case VK_F7: case VK_F8: case VK_F9: case VK_F10: case VK_F11: case VK_F12:
		{
			static const char* codes[] = { "15", "17", "18", "19", "20", "21", "23", "24" };
			out = std::string("\x1b[") + codes[vk - VK_F5] + (mod > 1 ? ";" + m : "") + "~";
			return true;
		}
		case VK_RETURN:
			if (extended && modes.appKeypad && modifiers == 0) out = "\x1bOM";
			else out = std::string(alt ? "\x1b" : "") + (modes.newLineMode ? "\r\n" : "\r");
			return true;
		case VK_BACK:
			out = std::string(alt ? "\x1b" : "") + (ctrl ? "\x08" : "\x7f");
			return true;
		case VK_TAB:
			if (ctrl) return false;  // Ctrl+Tab belongs to the application (next tab)
			out = shift ? "\x1b[Z" : std::string(alt ? "\x1b" : "") + "\t";
			return true;
		case VK_ESCAPE:
			out = alt ? "\x1b\x1b" : "\x1b";
			return true;
		default: break;
		}
		// Ctrl combinations that do not arrive as characters (AltGr is Ctrl+Alt: never taken here)
		if (ctrl && !alt)
		{
			switch (vk)
			{
			case VK_SPACE: case '2': out.assign(1, '\0'); return true;
			case '6': out = "\x1e"; return true;
			case VK_OEM_2: case VK_OEM_MINUS: out = "\x1f"; return true;
			default: break;
			}
		}
		if (modes.appKeypad && modifiers == 0)
		{
			if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) { out = std::string("\x1bO") + static_cast<char>('p' + (vk - VK_NUMPAD0)); return true; }
			const char* k = nullptr;
			switch (vk)
			{
			case VK_MULTIPLY: k = "\x1bOj"; break;
			case VK_ADD: k = "\x1bOk"; break;
			case VK_SEPARATOR: k = "\x1bOl"; break;
			case VK_SUBTRACT: k = "\x1bOm"; break;
			case VK_DECIMAL: k = "\x1bOn"; break;
			case VK_DIVIDE: k = "\x1bOo"; break;
			default: break;
			}
			if (k) { out = k; return true; }
		}
		return false;
	}

	std::string EncodeText(const std::wstring& text, bool alt)
	{
		if (!alt) return ToUtf8(text);
		std::string out;
		for (size_t i = 0; i < text.size(); ++i)  // ESC before each character (a surrogate pair is one character)
		{
			size_t n = 1;
			if (text[i] >= 0xD800 && text[i] <= 0xDBFF && i + 1 < text.size() && text[i + 1] >= 0xDC00 && text[i + 1] <= 0xDFFF) n = 2;
			out.push_back('\x1b');
			out += ToUtf8(text.substr(i, n));
			i += n - 1;
		}
		return out;
	}

	bool PasteHasLineBreak(const std::wstring& text)
	{
		return text.find_first_of(L"\r\n") != std::wstring::npos;
	}

	std::string EncodePaste(const std::wstring& text, bool bracketed)
	{
		std::string body;
		body.reserve(text.size());
		for (size_t i = 0; i < text.size(); ++i)
		{
			const wchar_t ch = text[i];
			if (ch == L'\r') { body.push_back('\r'); if (i + 1 < text.size() && text[i + 1] == L'\n') ++i; continue; }
			if (ch == L'\n') { body.push_back('\r'); continue; }
			if (ch == L'\t') { body.push_back('\t'); continue; }
			if (ch < 0x20 || ch == 0x7F || (ch >= 0x80 && ch <= 0x9F)) continue;  // no ESC or other control from the clipboard
			// one code point (surrogate pairs kept together)
			std::wstring one(1, ch);
			if (ch >= 0xD800 && ch <= 0xDBFF && i + 1 < text.size()) one.push_back(text[++i]);
			body += ToUtf8(one);
		}
		return bracketed ? "\x1b[200~" + body + "\x1b[201~" : body;
	}

	// ================================================================ command lines
	std::wstring QuoteArgument(const std::wstring& arg)
	{
		if (!arg.empty() && arg.find_first_of(L" \t\n\v\"") == std::wstring::npos) return arg;
		std::wstring r = L"\"";
		for (size_t i = 0; ; ++i)
		{
			size_t backslashes = 0;
			while (i < arg.size() && arg[i] == L'\\') { ++i; ++backslashes; }
			if (i == arg.size()) { r.append(backslashes * 2, L'\\'); break; }
			if (arg[i] == L'"') { r.append(backslashes * 2 + 1, L'\\'); r.push_back(L'"'); }
			else { r.append(backslashes, L'\\'); r.push_back(arg[i]); }
		}
		r.push_back(L'"');
		return r;
	}

	std::wstring BuildCommandLine(const std::wstring& program, const std::wstring& arguments)
	{
		std::wstring line = QuoteArgument(program);
		if (!arguments.empty()) { line += L' '; line += arguments; }
		return line;
	}
}
