/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// The terminal engine: what a terminal tab shows, independent of windows and processes.
//  - Utf8Decoder: bytes from the pseudoconsole (UTF-8) to code points, also when a character is split between reads
//  - CharWidth: how many cells a character takes (0 combining, 1, 2 East Asian wide and emoji)
//  - VtParser: the DEC/ANSI escape sequence state machine (CSI, OSC, DCS, ESC); its state lasts between reads,
//    strings and parameters are bounded, malformed sequences are dropped
//  - Screen: the cell grid of the primary and alternate screens, the cursor, the modes, the bounded scrollback,
//    and which rows changed (the view repaints only those)
//  - TerminalInput: keys and pasted text to the bytes the shell reads
// No MFC and no window: the unit tests build these files on their own (tests/terminal).

#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <vector>

namespace Terminal
{
	// ---------------------------------------------------------------- UTF-8
	class Utf8Decoder
	{
	public:
		// appends the complete code points of the bytes; an incomplete character at the end waits for the next call;
		// malformed sequences become U+FFFD
		void Decode(const char* data, size_t size, std::u32string& out);
		bool HasPending() const { return m_nNeed != 0; }
		void Reset() { m_nNeed = 0; m_nHave = 0; m_cp = 0; }
	private:
		char32_t m_cp = 0;
		int m_nNeed = 0;  // continuation bytes still expected
		int m_nHave = 0;  // continuation bytes seen
		char32_t m_min = 0;
	};
	std::string ToUtf8(const std::wstring& text);  // UTF-16 to UTF-8 (lone surrogates become U+FFFD)
	void AppendUtf16(char32_t cp, std::wstring& out);

	// cells taken by a character: 0 (combining, zero width), 1 or 2 (wide)
	int CharWidth(char32_t cp);

	// ---------------------------------------------------------------- cells
	// a color: the high byte says which kind
	namespace Color
	{
		constexpr uint32_t Default = 0;
		constexpr uint32_t Indexed = 0x01000000;   // low byte: palette index 0..255
		constexpr uint32_t Rgb = 0x02000000;       // low 24 bits: 0xRRGGBB
		inline uint32_t Index(int i) { return Indexed | static_cast<uint32_t>(i & 0xFF); }
		inline uint32_t FromRgb(int r, int g, int b) { return Rgb | (static_cast<uint32_t>(r & 0xFF) << 16) | (static_cast<uint32_t>(g & 0xFF) << 8) | static_cast<uint32_t>(b & 0xFF); }
		inline uint32_t Kind(uint32_t c) { return c & 0xFF000000; }
	}

	enum Attribute : uint16_t
	{
		AttrBold = 0x0001, AttrFaint = 0x0002, AttrItalic = 0x0004, AttrUnderline = 0x0008, AttrBlink = 0x0010,
		AttrInverse = 0x0020, AttrHidden = 0x0040, AttrStrike = 0x0080, AttrDoubleUnderline = 0x0100,
	};

	struct Style
	{
		uint32_t fg = Color::Default;
		uint32_t bg = Color::Default;
		uint16_t flags = 0;
		bool operator==(const Style& o) const { return fg == o.fg && bg == o.bg && flags == o.flags; }
		bool operator!=(const Style& o) const { return !(*this == o); }
	};

	struct Cell
	{
		char32_t ch = U' ';
		char32_t comb = 0;      // one combining mark or zero-width character drawn over ch
		Style style;
		uint8_t width = 1;      // 1, 2 (first half of a wide character) or 0 (second half)
		bool IsBlank() const { return ch == U' ' && comb == 0 && style == Style(); }
	};

	struct Line
	{
		std::vector<Cell> cells;
		bool wrapped = false;   // the text goes on in the next line (no line break when copied)
	};

	// ---------------------------------------------------------------- parser
	struct Params
	{
		static const int Max = 32;
		int value[Max];
		bool sub[Max];          // the value follows a ':' (a sub-parameter of the one before)
		int count = 0;
		// the parameter, def when it is missing; Nz: also def when it is 0 (counts like CUU)
		int Get(int i, int def) const { return i < count && value[i] >= 0 ? value[i] : def; }
		int Nz(int i, int def) const { int v = Get(i, def); return v == 0 ? def : v; }
	};

	class ParserHandler
	{
	public:
		virtual ~ParserHandler() {}
		virtual void Print(char32_t cp) = 0;
		virtual void Execute(char32_t control) = 0;
		virtual void EscDispatch(const char* intermediates, char32_t final) = 0;
		virtual void CsiDispatch(char privateMarker, const Params& params, const char* intermediates, char32_t final) = 0;
		virtual void OscDispatch(const std::u32string& text) = 0;
	};

	class VtParser
	{
	public:
		static const size_t MaxOscLength = 8192;  // longer OSC strings are dropped (not kept in memory)
		explicit VtParser(ParserHandler& handler) : m_handler(handler) {}
		void Feed(const char32_t* cps, size_t count);
		void Reset();
		size_t DroppedSequences() const { return m_nDropped; }
	private:
		enum class State { Ground, Escape, EscapeIntermediate, CsiEntry, CsiParam, CsiIntermediate, CsiIgnore, OscString, StringIgnore, StringEsc };
		void Clear();
		void Dispatch(char32_t cp);  // one code point outside the Ground fast path
		ParserHandler& m_handler;
		State m_state = State::Ground;
		State m_stringState = State::Ground;   // OscString or StringIgnore, for ESC inside a string
		Params m_params;
		bool m_bParamStarted = false;
		bool m_bNextSub = false;
		char m_privateMarker = 0;
		char m_intermediates[3] = {};
		int m_nIntermediates = 0;
		std::u32string m_osc;
		bool m_bOscOverflow = false;
		size_t m_nDropped = 0;
	};

	// ---------------------------------------------------------------- screen
	struct Modes
	{
		bool appCursorKeys = false;     // DECCKM
		bool appKeypad = false;         // DECKPAM
		bool bracketedPaste = false;    // 2004
		bool focusEvents = false;       // 1004
		bool cursorVisible = true;      // DECTCEM
		bool autoWrap = true;           // DECAWM
		bool originMode = false;        // DECOM
		bool insertMode = false;        // IRM
		bool newLineMode = false;       // LNM
		bool reverseVideo = false;      // DECSCNM
		int mouseTracking = 0;          // 9, 1000, 1002, 1003 (recorded, not reported: see the limitations)
		int cursorShape = 0;            // DECSCUSR 0..6
	};

	class Screen : public ParserHandler
	{
	public:
		Screen(int cols, int rows, size_t maxScrollback);

		// feeding: bytes from the shell (UTF-8 + escape sequences)
		void Feed(const char* data, size_t size);
		void FeedText(const std::u32string& cps);
		// answers to queries (cursor position, device attributes) go back to the shell through this
		std::function<void(const std::string&)> onReply;
		std::function<void()> onBell;

		void Resize(int cols, int rows);
		void SetMaxScrollback(size_t lines);
		void HardReset();

		int Cols() const { return m_cols; }
		int Rows() const { return m_rows; }
		int CursorX() const { return m_x; }
		int CursorY() const { return m_y; }
		const Modes& GetModes() const { return m_modes; }
		bool AltScreen() const { return m_bAlt; }

		// lines for drawing and copying: the scrollback (oldest first, the primary screen only) then the rows
		size_t ScrollbackSize() const { return m_bAlt ? 0 : m_scrollback.size(); }
		size_t TotalLines() const { return ScrollbackSize() + static_cast<size_t>(m_rows); }
		const Line& LineAt(size_t index) const;   // 0 = oldest scrollback line
		// a line number that stays with its line while the scrollback drops its oldest lines
		uint64_t FirstLineNumber() const { return m_bAlt ? 0 : m_nDroppedLines; }
		uint64_t PushedLines() const { return m_nPushedLines; }   // lines that ever went to the scrollback

		// text of a range (line numbers from FirstLineNumber), wrapped lines joined, trailing blanks removed
		std::wstring Text(uint64_t fromLine, int fromCol, uint64_t toLine, int toCol) const;
		std::wstring RowText(int row) const;   // one row of the screen (tests, dumps)

		// what changed since the last TakeDamage: rows (screen coordinates) and whether everything moved
		bool TakeDamage(std::vector<uint8_t>& rows, bool& all);
		void DamageAll() { m_bDamageAll = true; }

		// ParserHandler
		void Print(char32_t cp) override;
		void Execute(char32_t control) override;
		void EscDispatch(const char* intermediates, char32_t final) override;
		void CsiDispatch(char privateMarker, const Params& params, const char* intermediates, char32_t final) override;
		void OscDispatch(const std::u32string& text) override;

		size_t DroppedSequences() const { return m_parser.DroppedSequences(); }
		size_t MemoryEstimate() const;  // bytes held by cells (tests, stress checks)

	private:
		struct Saved { int x = 0, y = 0; Style style; bool originMode = false; bool autoWrap = true; int charsetG0 = 0, charsetG1 = 0, activeCharset = 0; bool pendingWrap = false; };
		std::vector<Line>& Buf() { return m_bAlt ? m_alt : m_primary; }
		const std::vector<Line>& Buf() const { return m_bAlt ? m_alt : m_primary; }
		Cell BlankCell() const;
		Line BlankLine() const;
		void Damage(int row) { if (row >= 0 && row < m_rows) m_damage[row] = 1; }
		void DamageRange(int from, int to) { for (int r = from; r <= to; ++r) Damage(r); }
		void ClampCursor();
		void LineFeed();
		void ReverseIndex();
		void ScrollUp(int top, int bottom, int count);
		void ScrollDown(int top, int bottom, int count);
		void PushScrollback(Line&& line);
		void TrimScrollback();
		void ClearCells(int row, int from, int to);   // inclusive
		void FixWideAt(int row, int col);             // a half of a wide character left alone becomes a blank
		void InsertCells(int count);
		void DeleteCells(int count);
		void InsertLines(int count);
		void DeleteLines(int count);
		void EraseInDisplay(int mode);
		void EraseInLine(int mode);
		void SetMode(char privateMarker, const Params& p, bool set);
		void SelectGraphicRendition(const Params& p);
		void MoveTo(int x, int y);   // y is relative to the origin in origin mode
		void Tab(int count);
		void BackTab(int count);
		void SaveCursor();
		void RestoreCursor();
		void SwitchScreen(bool alt, bool clear);
		void Reply(const std::string& s) { if (onReply) onReply(s); }
		char32_t MapCharset(char32_t cp) const;

		VtParser m_parser;
		Utf8Decoder m_decoder;
		std::u32string m_decoded;
		int m_cols, m_rows;
		std::vector<Line> m_primary, m_alt;
		bool m_bAlt = false;
		std::deque<Line> m_scrollback;
		size_t m_maxScrollback;
		uint64_t m_nDroppedLines = 0;
		uint64_t m_nPushedLines = 0;
		int m_x = 0, m_y = 0;
		bool m_bPendingWrap = false;
		Style m_style;
		Modes m_modes;
		int m_top = 0, m_bottom = 0;  // scroll region (inclusive)
		std::vector<uint8_t> m_tabs;
		Saved m_saved, m_savedAlt;
		int m_charsetG0 = 0, m_charsetG1 = 0, m_activeCharset = 0;  // 0 ASCII, 1 DEC special graphics
		char32_t m_lastPrinted = 0;
		std::vector<uint8_t> m_damage;
		bool m_bDamageAll = true;
	};

	// ---------------------------------------------------------------- input
	enum KeyModifier : unsigned { ModShift = 1, ModAlt = 2, ModCtrl = 4 };

	// a key that is not plain text (arrows, function keys, Enter, Ctrl+Space...) to its sequence; false: not such a key
	// (the character arrives as text). vk is a Windows virtual-key code; extended: the extended-key flag (numpad Enter)
	bool EncodeKey(unsigned vk, unsigned modifiers, bool extended, const Modes& modes, std::string& out);
	// typed text (after the keyboard layout and the IME) to bytes; alt: ESC before each character (Alt+letter)
	std::string EncodeText(const std::wstring& text, bool alt);
	// pasted text: line breaks become CR; in bracketed paste mode the text goes between ESC[200~ and ESC[201~ and its
	// own ESC characters are removed (a pasted ESC[201~ cannot end the paste early); other control characters except
	// tab are removed
	std::string EncodePaste(const std::wstring& text, bool bracketed);
	bool PasteHasLineBreak(const std::wstring& text);

	// ---------------------------------------------------------------- command lines
	// one argument quoted for CommandLineToArgvW / the C runtime when it needs it
	std::wstring QuoteArgument(const std::wstring& arg);
	// the program (quoted when needed) followed by its arguments (already a command-line fragment)
	std::wstring BuildCommandLine(const std::wstring& program, const std::wstring& arguments);
}
