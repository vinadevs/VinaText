/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// The text comparison engine of the Text Compare viewer. No window, no MFC: it runs on a worker thread and is built
// alone by tests/textdiff. It reads two immutable texts and never changes them.
//
// Terms used everywhere (engine, viewer, documentation):
//   line        the text of a line without its line ending (CR LF, LF or CR)
//   difference  a "change group": the deleted and inserted lines between two runs of unchanged lines
//   hunk        differences close to each other, with the unchanged lines around them (context), as in git diff

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace TextDiff
{
	constexpr uint32_t NONE = 0xFFFFFFFFu;

	struct Span
	{
		const char* p = nullptr;
		size_t n = 0;
	};

	// A text that does not change: UTF-8 bytes and where every line starts. The text after the last line ending is a
	// line only when it is not empty: "a\nb\n" and "a\nb" have two lines, "" has none.
	class Text
	{
	public:
		explicit Text(std::string utf8);
		size_t LineCount() const { return m_starts.size(); }
		Span Line(size_t i) const { return { m_text.data() + m_starts[i], m_ends[i] - m_starts[i] }; }
		Span LineEnding(size_t i) const;           // "" for a last line without line ending
		size_t LineStart(size_t i) const { return m_starts[i]; }
		const std::string& Utf8() const { return m_text; }
		// line endings found: CR LF, LF, CR, and whether the last line has none
		size_t CountCRLF() const { return m_crlf; }
		size_t CountLF() const { return m_lf; }
		size_t CountCR() const { return m_cr; }
		bool HasFinalLineEnding() const { return m_starts.empty() || m_ends.back() != m_text.size(); }
	private:
		std::string m_text;
		std::vector<size_t> m_starts, m_ends;      // [start, end) of the content of each line
		size_t m_crlf = 0, m_lf = 0, m_cr = 0;
	};

	// What counts as equal. Whitespace is space, tab, form feed and vertical tab.
	struct Options
	{
		bool ignoreLeadingWhitespace = false;   // whitespace at the start of a line is not compared
		bool ignoreTrailingWhitespace = false;  // whitespace at the end of a line is not compared
		bool ignoreWhitespaceChanges = false;   // as git -b: any run of whitespace equals any other, trailing whitespace ignored
		bool ignoreAllWhitespace = false;       // as git -w: whitespace is not compared at all
		bool ignoreBlankLines = false;          // empty or whitespace-only lines take no part: they never make a difference
		bool ignoreCase = false;                // letters compared without case (Unicode simple case folding)
		bool ignoreLineEndings = false;         // CR LF, LF, CR and a missing final line ending are equal
		bool AnyIgnore() const
		{
			return ignoreLeadingWhitespace || ignoreTrailingWhitespace || ignoreWhitespaceChanges || ignoreAllWhitespace || ignoreBlankLines || ignoreCase || ignoreLineEndings;
		}
		bool IgnoresWhitespace() const { return ignoreLeadingWhitespace || ignoreTrailingWhitespace || ignoreWhitespaceChanges || ignoreAllWhitespace; }
	};

	enum class Algorithm { Patience, Myers };   // Patience: unique lines anchor the alignment, Myers in between
	enum class InlineMode { None, Words, Characters };

	struct Limits
	{
		size_t costPerLine = 2000;          // Myers work allowed per line of an unaligned region, then the region is shown as replaced
		size_t minCost = 4000000;           // ... but at least this much work for any region
		size_t maxInlineLineBytes = 4000;   // longer lines get no word or character highlighting
		size_t maxInlinePairs = 200000;     // modified line pairs that get word or character highlighting
	};

	enum class Kind : uint8_t
	{
		Equal,      // a line of each side, equal (under the options)
		Delete,     // a line of the original only
		Insert,     // a line of the modified text only
		IgnoredA,   // a blank line of the original, not compared (Ignore blank lines)
		IgnoredB,   // a blank line of the modified text, not compared
	};

	// a run of lines of one kind; a and b are where the run is on each side (the line it starts at, or would start at)
	struct Op
	{
		Kind kind;
		uint32_t a;
		uint32_t b;
		uint32_t count;
	};

	// a difference: ops [firstOp, lastOp]; lines [a0, a1) of the original and [b0, b1) of the modified text
	struct Change
	{
		uint32_t firstOp, lastOp;
		uint32_t a0, a1, b0, b1;
		uint32_t deleted, inserted;   // lines (ignored blank lines not counted)
		uint32_t alignFirst = 0, alignCount = 0;   // its rows in Result::align
	};

	// a row of a difference: a line of each side shown beside each other (NONE: nothing on that side). Lines that
	// are equal once whitespace and line endings are ignored are aligned first; the others are paired in order.
	struct Align
	{
		uint32_t a, b;
		Kind ka, kb;
	};

	struct Range   // bytes of a line's content
	{
		uint32_t start, end;
	};

	// a deleted line and the inserted line shown beside it, with what changed inside them
	struct Pair
	{
		uint32_t a, b;
		uint32_t aFirst = 0, aCount = 0;   // ranges in Result::ranges
		uint32_t bFirst = 0, bCount = 0;
		bool inlineDone = false;           // false: too long, not similar enough or over the limit (whole line marked)
	};

	struct Stats
	{
		size_t linesA = 0, linesB = 0;
		size_t deleted = 0, inserted = 0;   // git counting: a modified line is one deletion and one insertion
		size_t modifiedPairs = 0;           // deleted and inserted lines shown side by side (counted once each)
		size_t unchanged = 0;               // lines equal on both sides (pairs)
		size_t ignoredA = 0, ignoredB = 0;  // blank lines not compared
		size_t changes = 0;                 // differences
		bool identicalText = false;         // the same characters, line endings included
		bool onlyLineEndings = false;       // differences, but none once line endings are ignored
		size_t simplifiedRegions = 0;       // regions too different for line by line alignment (shown as replaced)
		size_t simplifiedLines = 0;
		bool inlineLimited = false;         // some modified lines got no word or character highlighting
	};

	struct Result
	{
		std::vector<Op> ops;
		std::vector<Change> changes;
		std::vector<Pair> pairs;             // in original order
		std::vector<Range> ranges;
		std::vector<uint32_t> pairOfA;       // line of the original -> index in pairs (NONE: not paired)
		std::vector<uint32_t> pairOfB;
		std::vector<Align> align;            // rows of the differences (Change::alignFirst)
		Stats stats;
		bool cancelled = false;
		double milliseconds = 0;
	};

	// Compares a with b. cancel (optional) is polled: a cancelled comparison returns with cancelled set.
	std::unique_ptr<Result> Compare(const Text& a, const Text& b, const Options& options, Algorithm algorithm, InlineMode inlineMode,
		const Limits& limits, const std::atomic<bool>* cancel = nullptr);

	// word or character differences of two lines (ranges in bytes); false when not computed (too long, not similar)
	bool InlineDiff(Span a, Span b, InlineMode mode, const Options& options, size_t maxBytes, std::vector<Range>& outA, std::vector<Range>& outB);

	// key of a line under the options (what is compared)
	std::string LineKey(Span line, Span ending, bool bLastLine, const Options& options);

	// One row of a view: a line of the original (a), of the modified text (b), or both. posA / posB: the line of each
	// side at this row, or the line that follows when the row has none there (hunk headers, navigation).
	struct Row
	{
		uint32_t a = NONE, b = NONE;
		uint32_t posA = 0, posB = 0;
		uint32_t change = NONE;        // the difference the row belongs to
		Kind ka = Kind::Equal, kb = Kind::Equal;
		uint32_t pair = NONE;          // index in Result::pairs (a deleted line beside its inserted line)
	};
	// side by side: the deleted lines of a difference beside its inserted lines (empty cells are alignment placeholders)
	std::vector<Row> SideBySideRows(const Result& result);
	// unified (git): unchanged lines once, then for each difference its deleted lines followed by its inserted lines
	std::vector<Row> UnifiedRows(const Result& result);
	// the rows shown with `context` unchanged rows around every difference: [start, end) ranges, merged when they touch
	std::vector<std::pair<size_t, size_t>> ContextRanges(const std::vector<Row>& rows, size_t context);
	// "@@ -12,7 +12,8 @@" for rows [start, end) of unified rows
	std::string HunkHeader(const std::vector<Row>& rows, size_t start, size_t end);
	// git style unified diff text of the differences [firstChange, lastChange] (for copying; never applied to a file)
	std::string UnifiedDiffText(const Text& a, const Text& b, const Result& result, size_t context, const std::string& nameA, const std::string& nameB,
		size_t firstChange = 0, size_t lastChange = SIZE_MAX);
}
