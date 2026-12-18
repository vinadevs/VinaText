/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// VS Code style selection, line manipulation, multi-cursor, occurrence and column selection.
// Built on the native Scintilla 5 multiple selection engine: Scintilla owns all carets,
// selections, rectangular selection, virtual space, undo/redo and multi-paste; this file
// only adds the commands Scintilla does not provide directly.
// All positions are Scintilla document byte offsets (UTF-8), never CString lengths.

#include "stdafx.h"
#include "Log.h"
#include "VinaTextApp.h"
#include "EditorDoc.h"
#include "EditorView.h"
#include "AppUtil.h"
#include "AppSettings.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

namespace
{
	inline bool IsOpenBracket(int ch) { return ch == '(' || ch == '[' || ch == '{'; }
	inline bool IsCloseBracket(int ch) { return ch == ')' || ch == ']' || ch == '}'; }
	inline int MatchingBracket(int ch)
	{
		switch (ch)
		{
		case '(': return ')';
		case '[': return ']';
		case '{': return '}';
		case ')': return '(';
		case ']': return '[';
		case '}': return '{';
		}
		return 0;
	}
	inline bool IsSpaceChar(int ch) { return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n'; }
	inline bool IsQuoteChar(int ch) { return ch == '"' || ch == '\'' || ch == '`'; }
	// above this number of line blocks, line commands rebuild the affected span with one replacement
	const size_t BULK_EDIT_BLOCKS = 64;

	inline bool IsAsciiWordChar(int ch) { return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_' || ch >= 0x80; }

	// Saves and restores the Scintilla target + search flags, so occurrence and line commands
	// never disturb the state used by the Find/Replace features.
	class ScintillaTargetGuard
	{
	public:
		explicit ScintillaTargetGuard(CEditorCtrl& editor) : m_Editor(editor)
		{
			m_TargetStart = m_Editor.DoCommand(SCI_GETTARGETSTART);
			m_TargetEnd = m_Editor.DoCommand(SCI_GETTARGETEND);
			m_SearchFlags = m_Editor.DoCommand(SCI_GETSEARCHFLAGS);
		}
		~ScintillaTargetGuard()
		{
			const LRESULT length = m_Editor.DoCommand(SCI_GETLENGTH);
			m_Editor.DoCommand(SCI_SETSEARCHFLAGS, m_SearchFlags);
			m_Editor.DoCommand(SCI_SETTARGETRANGE, (std::min)(m_TargetStart, length), (std::min)(m_TargetEnd, length));
		}
	private:
		CEditorCtrl& m_Editor;
		LRESULT m_TargetStart = 0;
		LRESULT m_TargetEnd = 0;
		LRESULT m_SearchFlags = 0;
	};

	// Find text (UTF-8 bytes) in [from, to); when from > to Scintilla searches backwards.
	bool FindInTarget(CEditorCtrl& editor, const std::string& text, int from, int to, int flags, int& foundStart, int& foundEnd)
	{
		editor.DoCommand(SCI_SETSEARCHFLAGS, flags);
		editor.DoCommand(SCI_SETTARGETRANGE, from, to);
		const LRESULT pos = editor.DoCommand(SCI_SEARCHINTARGET, text.size(), reinterpret_cast<LPARAM>(text.c_str()));
		if (pos < 0) return false;
		foundStart = static_cast<int>(editor.DoCommand(SCI_GETTARGETSTART));
		foundEnd = static_cast<int>(editor.DoCommand(SCI_GETTARGETEND));
		return true;
	}

	void ReplaceRange(CEditorCtrl& editor, int start, int end, const std::string& text)
	{
		editor.DoCommand(SCI_SETTARGETRANGE, start, end);
		editor.DoCommand(SCI_REPLACETARGET, text.size(), reinterpret_cast<LPARAM>(text.c_str()));
	}

	std::string ToUtf8(const CString& str)
	{
		if (str.IsEmpty()) return std::string();
		const int nBytes = ::WideCharToMultiByte(CP_UTF8, 0, str, str.GetLength(), NULL, 0, NULL, NULL);
		std::string result(nBytes, '\0');
		::WideCharToMultiByte(CP_UTF8, 0, str, str.GetLength(), &result[0], nBytes, NULL, NULL);
		return result;
	}

	CString FromUtf8(const std::string& str)
	{
		if (str.empty()) return CString();
		const int nChars = ::MultiByteToWideChar(CP_UTF8, 0, str.c_str(), static_cast<int>(str.size()), NULL, 0);
		CString result;
		::MultiByteToWideChar(CP_UTF8, 0, str.c_str(), static_cast<int>(str.size()), result.GetBuffer(nChars), nChars);
		result.ReleaseBuffer(nChars);
		return result;
	}

	struct LineBlock
	{
		int first = 0;
		int last = 0;
	};

	// Lines covered by each selection, sorted and merged (overlapping, plus adjacent when bMergeAdjacent).
	// A multi-line selection ending at column 0 does not include its last line (VS Code behavior).
	std::vector<LineBlock> GetLineBlocks(CEditorCtrl& editor, const EditorSelectionSnapshot& snapshot, bool bMergeAdjacent)
	{
		std::vector<LineBlock> blocks;
		blocks.reserve(snapshot.size());
		for (const auto& range : snapshot)
		{
			const int s = range.Start(), e = range.End();
			LineBlock block;
			block.first = static_cast<int>(editor.DoCommand(SCI_LINEFROMPOSITION, s));
			block.last = static_cast<int>(editor.DoCommand(SCI_LINEFROMPOSITION, e));
			if (block.last > block.first && e == static_cast<int>(editor.DoCommand(SCI_POSITIONFROMLINE, block.last)))
			{
				--block.last;
			}
			blocks.push_back(block);
		}
		std::sort(blocks.begin(), blocks.end(), [](const LineBlock& a, const LineBlock& b) { return a.first < b.first; });
		std::vector<LineBlock> merged;
		for (const auto& block : blocks)
		{
			if (!merged.empty() && block.first <= merged.back().last + (bMergeAdjacent ? 1 : 0))
			{
				merged.back().last = (std::max)(merged.back().last, block.last);
			}
			else
			{
				merged.push_back(block);
			}
		}
		return merged;
	}

	int FindBlockOfLine(const std::vector<LineBlock>& blocks, int line)
	{
		auto it = std::upper_bound(blocks.begin(), blocks.end(), line, [](int l, const LineBlock& b) { return l < b.first; });
		if (it == blocks.begin()) return -1;
		--it;
		return (line <= it->last) ? static_cast<int>(it - blocks.begin()) : -1;
	}

	//////////////////////////////////////////////////////////////////////////////////////////
	// Smart selection: lexical + delimiter based structure scanner.
	// Uses lexer style metadata (SCI_TAGSOFSTYLE) to skip brackets, quotes and ';' that are
	// inside comments or strings. Without metadata it falls back to plain delimiter matching.

	class SmartSelectionScanner
	{
	public:
		explicit SmartSelectionScanner(CEditorCtrl& editor) : m_Editor(editor)
		{
			m_nLength = static_cast<int>(Sci(SCI_GETLENGTH));
			m_nEndStyled = static_cast<int>(Sci(SCI_GETENDSTYLED));
			m_StyleKind.assign(256, KIND_CODE);
			for (int style = 0; style < 256; ++style)
			{
				const int nLen = static_cast<int>(Sci(SCI_TAGSOFSTYLE, style, 0));
				if (nLen <= 0) continue;
				std::string tags(nLen + 1, '\0');
				Sci(SCI_TAGSOFSTYLE, style, reinterpret_cast<LPARAM>(&tags[0]));
				if (tags.find("comment") != std::string::npos)
				{
					m_StyleKind[style] = KIND_COMMENT;
					m_bHasStyleInfo = true;
				}
				else if (tags.find("string") != std::string::npos || tags.find("character") != std::string::npos || tags.find("regex") != std::string::npos)
				{
					m_StyleKind[style] = KIND_STRING;
					m_bHasStyleInfo = true;
				}
			}
		}

		bool NextExpansion(int s, int e, int& ns, int& ne)
		{
			m_nBestStart = 0;
			m_nBestEnd = m_nLength;
			m_nCurStart = s;
			m_nCurEnd = e;
			m_bFound = (m_nLength > e - s);
			if (!m_bFound) return false;

			AddWordCandidates();
			AddStringCandidates();
			AddLineCandidate();
			AddBracketCandidates();

			ns = m_nBestStart;
			ne = m_nBestEnd;
			return m_bFound;
		}

	private:
		enum { KIND_CODE = 0, KIND_COMMENT = 1, KIND_STRING = 2 };
		static const int SCAN_BUDGET = 16 * 1024 * 1024; // characters examined per expansion

		LRESULT Sci(UINT msg, WPARAM w = 0, LPARAM l = 0) { return m_Editor.DoCommand(msg, w, l); }

		int CharAt(int pos)
		{
			if (pos < 0 || pos >= m_nLength) return 0;
			--m_nBudget;
			return static_cast<int>(static_cast<unsigned char>(Sci(SCI_GETCHARAT, pos)));
		}
		bool BudgetLeft() const { return m_nBudget > 0; }
		int StyleAt(int pos)
		{
			if (pos >= m_nEndStyled && m_nEndStyled < m_nLength)
			{
				Sci(SCI_COLOURISE, m_nEndStyled, (std::min)(m_nLength, pos + 65536));
				const int nEndStyled = static_cast<int>(Sci(SCI_GETENDSTYLED));
				m_nEndStyled = (nEndStyled > pos) ? nEndStyled : m_nLength; // lexer did not progress: stop trying
			}
			return static_cast<int>(Sci(SCI_GETSTYLEAT, pos)) & 0xFF;
		}
		int Kind(int pos) { return m_bHasStyleInfo ? m_StyleKind[StyleAt(pos)] : KIND_CODE; }
		bool IsCode(int pos) { return Kind(pos) == KIND_CODE; }

		void Consider(int a, int b)
		{
			if (a < 0 || b > m_nLength || a > m_nCurStart || b < m_nCurEnd) return;
			const int len = b - a;
			if (len <= m_nCurEnd - m_nCurStart) return;
			if (len < m_nBestEnd - m_nBestStart)
			{
				m_nBestStart = a;
				m_nBestEnd = b;
				m_bFound = true;
			}
		}

		int SkipSpaces(int p, int limit) { while (p < limit && IsSpaceChar(CharAt(p))) ++p; return p; }
		int SkipSpacesAndComments(int p, int limit)
		{
			while (p < limit && (IsSpaceChar(CharAt(p)) || !IsCode(p)) && BudgetLeft()) ++p;
			return p;
		}
		int TrimEnd(int s, int e) { while (e > s && IsSpaceChar(CharAt(e - 1))) --e; return e; }

		// Scan forward from 'from' for the closer of 'open' at depth 0 (before 'limit').
		int FindCloser(int from, int open, int limit = -1)
		{
			const int end = (limit < 0) ? m_nLength : limit;
			std::vector<char> stack;
			for (int p = from; p < end && BudgetLeft(); ++p)
			{
				const int ch = CharAt(p);
				if (!IsOpenBracket(ch) && !IsCloseBracket(ch)) continue;
				if (!IsCode(p)) continue;
				if (IsOpenBracket(ch))
				{
					stack.push_back(static_cast<char>(ch));
				}
				else if (stack.empty())
				{
					return (ch == MatchingBracket(open)) ? p : -1;
				}
				else
				{
					stack.pop_back();
				}
			}
			return -1;
		}

		// Scan backward from 'from' - 1 for the opener of 'close' at depth 0.
		int FindOpener(int from, int close)
		{
			std::vector<char> stack;
			for (int p = from - 1; p >= 0 && BudgetLeft(); --p)
			{
				const int ch = CharAt(p);
				if (!IsOpenBracket(ch) && !IsCloseBracket(ch)) continue;
				if (!IsCode(p)) continue;
				if (IsCloseBracket(ch))
				{
					stack.push_back(static_cast<char>(ch));
				}
				else if (stack.empty())
				{
					return (ch == MatchingBracket(close)) ? p : -1;
				}
				else
				{
					stack.pop_back();
				}
			}
			return -1;
		}

		// Innermost bracket pair (o, c) with o < s and c >= e.
		bool FindEnclosing(int s, int e, int& o, int& c)
		{
			std::vector<char> stack;
			for (int p = s - 1; p >= 0 && BudgetLeft(); --p)
			{
				const int ch = CharAt(p);
				if (!IsOpenBracket(ch) && !IsCloseBracket(ch)) continue;
				if (!IsCode(p)) continue;
				if (IsCloseBracket(ch))
				{
					stack.push_back(static_cast<char>(ch));
					continue;
				}
				if (!stack.empty())
				{
					stack.pop_back();
					continue;
				}
				const int closer = FindCloser((std::max)(e, p + 1), ch);
				if (closer >= 0)
				{
					o = p;
					c = closer;
					return true;
				}
			}
			return false;
		}

		// Start of an identifier chain ending right before position 'p' (a.b, a::b, a->b), or -1.
		int IdentifierChainStart(int p)
		{
			int k = p;
			while (k > 0 && (CharAt(k - 1) == ' ' || CharAt(k - 1) == '\t')) --k;
			if (k <= 0 || !IsAsciiWordChar(CharAt(k - 1))) return -1;
			int start = static_cast<int>(Sci(SCI_WORDSTARTPOSITION, k, TRUE));
			if (start >= k) return -1;
			for (;;)
			{
				int q = -1;
				if (start >= 2 && CharAt(start - 1) == ':' && CharAt(start - 2) == ':') q = start - 2;
				else if (start >= 2 && CharAt(start - 1) == '>' && CharAt(start - 2) == '-') q = start - 2;
				else if (start >= 1 && CharAt(start - 1) == '.') q = start - 1;
				if (q <= 0 || !IsAsciiWordChar(CharAt(q - 1))) break;
				const int w = static_cast<int>(Sci(SCI_WORDSTARTPOSITION, q, TRUE));
				if (w >= q) break;
				start = w;
			}
			return start;
		}

		void AddWordCandidates()
		{
			const int s = m_nCurStart, e = m_nCurEnd;
			const int ws = static_cast<int>(Sci(SCI_WORDSTARTPOSITION, s, TRUE));
			const int we = static_cast<int>(Sci(SCI_WORDENDPOSITION, (std::max)(s, e), TRUE));
			if (we <= ws) return;
			// the word must not contain line breaks or spaces between s and e
			Consider(ws, we);
			// qualified identifier: a.b.c / a::b / a->b
			int qs = ws, qe = we;
			for (;;)
			{
				int q = -1;
				if (qs >= 2 && CharAt(qs - 1) == ':' && CharAt(qs - 2) == ':') q = qs - 2;
				else if (qs >= 2 && CharAt(qs - 1) == '>' && CharAt(qs - 2) == '-') q = qs - 2;
				else if (qs >= 1 && CharAt(qs - 1) == '.') q = qs - 1;
				if (q <= 0 || !IsAsciiWordChar(CharAt(q - 1))) break;
				const int w = static_cast<int>(Sci(SCI_WORDSTARTPOSITION, q, TRUE));
				if (w >= q) break;
				qs = w;
			}
			for (;;)
			{
				int q = -1;
				if (CharAt(qe) == ':' && CharAt(qe + 1) == ':') q = qe + 2;
				else if (CharAt(qe) == '-' && CharAt(qe + 1) == '>') q = qe + 2;
				else if (CharAt(qe) == '.') q = qe + 1;
				if (q < 0 || q >= m_nLength || !IsAsciiWordChar(CharAt(q))) break;
				const int w = static_cast<int>(Sci(SCI_WORDENDPOSITION, q, TRUE));
				if (w <= q) break;
				qe = w;
			}
			Consider(qs, qe);
		}

		void AddStringCandidates()
		{
			const int s = m_nCurStart, e = m_nCurEnd;
			if (m_bHasStyleInfo)
			{
				int probe = s;
				if (probe >= m_nLength || (Kind(probe) == KIND_CODE && s > 0 && Kind(s - 1) != KIND_CODE)) probe = s - 1;
				if (probe < 0 || probe >= m_nLength) return;
				const int kind = Kind(probe);
				if (kind == KIND_CODE) return;
				const int style = StyleAt(probe);
				int rs = probe, re = probe + 1;
				while (rs > 0 && StyleAt(rs - 1) == style && BudgetLeft()) { --rs; --m_nBudget; }
				while (re < m_nLength && StyleAt(re) == style && BudgetLeft()) { ++re; --m_nBudget; }
				if (rs > s || re < e) return;
				if (kind == KIND_STRING)
				{
					int qs = rs;
					while (qs < re && !IsQuoteChar(CharAt(qs))) ++qs; // skip prefixes like L, u8, R
					if (qs < re - 1 && CharAt(re - 1) == CharAt(qs))
					{
						Consider(qs + 1, re - 1); // string content
					}
				}
				Consider(rs, TrimEnd(rs, re)); // whole literal / comment
				return;
			}
			// fallback: lexical quote scan on the current line
			const int line = static_cast<int>(Sci(SCI_LINEFROMPOSITION, s));
			if (static_cast<int>(Sci(SCI_LINEFROMPOSITION, e)) != line) return;
			const int ls = static_cast<int>(Sci(SCI_POSITIONFROMLINE, line));
			const int le = static_cast<int>(Sci(SCI_GETLINEENDPOSITION, line));
			int p = ls;
			while (p < le && BudgetLeft())
			{
				const int ch = CharAt(p);
				if (IsQuoteChar(ch))
				{
					int q = p + 1;
					while (q < le && CharAt(q) != ch)
					{
						if (CharAt(q) == '\\') ++q;
						++q;
					}
					if (q >= le) break; // unterminated literal
					Consider(p + 1, q);
					Consider(p, q + 1);
					p = q + 1;
					continue;
				}
				if (ch == '/' && CharAt(p + 1) == '/') break;
				++p;
			}
		}

		void AddLineCandidate()
		{
			const int l1 = static_cast<int>(Sci(SCI_LINEFROMPOSITION, m_nCurStart));
			const int l2 = static_cast<int>(Sci(SCI_LINEFROMPOSITION, m_nCurEnd));
			const int ls = static_cast<int>(Sci(SCI_POSITIONFROMLINE, l1));
			const int le = static_cast<int>(Sci(SCI_GETLINEENDPOSITION, l2));
			const int ts = SkipSpaces(ls, le);
			const int te = TrimEnd(ts, le);
			Consider((std::min)(ts, m_nCurStart), (std::max)(te, m_nCurEnd));
		}

		// statement containing [s, e) inside the block content [blockStart, blockEnd)
		void AddStatementCandidates(int blockStart, int blockEnd)
		{
			const int s = m_nCurStart, e = m_nCurEnd;
			int stmtStart = blockStart;
			int stmtEnd = -1;
			int p = blockStart;
			while (p < blockEnd && BudgetLeft())
			{
				const int ch = CharAt(p);
				if (!IsCode(p)) { ++p; continue; }
				if (IsOpenBracket(ch))
				{
					const int cl = FindCloser(p + 1, ch, blockEnd);
					if (cl < 0) return;
					if (ch == '{')
					{
						const int next = SkipSpacesAndComments(cl + 1, blockEnd);
						const int nextCh = CharAt(next);
						if (next < blockEnd && (nextCh == ';' || nextCh == ',' || nextCh == ')'))
						{
							p = cl + 1; // initializer list / class body: still inside the statement
							continue;
						}
						if (cl + 1 >= e) { stmtEnd = cl + 1; break; }
						stmtStart = cl + 1;
					}
					p = cl + 1;
					continue;
				}
				if (ch == ';')
				{
					if (p + 1 >= e) { stmtEnd = p + 1; break; }
					stmtStart = p + 1;
				}
				++p;
			}
			if (stmtEnd < 0) stmtEnd = blockEnd;
			if (stmtStart > s) return; // selection spans several statements
			int rs = SkipSpacesAndComments(stmtStart, stmtEnd);
			int re = TrimEnd(rs, stmtEnd);
			rs = (std::min)(rs, s);
			re = (std::max)(re, e);
			Consider(rs, re);
			// right hand side of a top level assignment (expression level)
			int body = re;
			if (body > rs && CharAt(body - 1) == ';') body = TrimEnd(rs, body - 1);
			for (int q = rs; q < body && BudgetLeft(); ++q)
			{
				const int ch = CharAt(q);
				if (!IsCode(q)) continue;
				if (IsOpenBracket(ch))
				{
					const int cl = FindCloser(q + 1, ch, body);
					if (cl < 0) break;
					q = cl;
					continue;
				}
				if (ch == '=')
				{
					const int prev = CharAt(q - 1), next = CharAt(q + 1);
					if (next == '=' || next == '>' || prev == '=' || prev == '!' || prev == '<' || prev == '>') { ++q; continue; }
					Consider(SkipSpaces(q + 1, body), body);
					break;
				}
			}
		}

		int HeaderStart(int o)
		{
			int p = o - 1;
			while (p >= 0 && BudgetLeft())
			{
				const int ch = CharAt(p);
				if (!IsCode(p)) { --p; continue; }
				if (ch == ';' || ch == '{' || ch == '}' || ch == '(' || ch == '[') break;
				if (ch == ')' || ch == ']')
				{
					const int op = FindOpener(p, ch);
					if (op < 0) break;
					p = op - 1;
					continue;
				}
				--p;
			}
			int hs = SkipSpacesAndComments(p + 1, o);
			// do not include preprocessor lines (#include, #define, ...) in the header
			for (;;)
			{
				if (hs >= o || CharAt(hs) != '#') break;
				const int line = static_cast<int>(Sci(SCI_LINEFROMPOSITION, hs));
				hs = SkipSpacesAndComments(static_cast<int>(Sci(SCI_POSITIONFROMLINE, line + 1)), o);
			}
			return hs;
		}

		void AddBracketCandidates()
		{
			int a = m_nCurStart, b = m_nCurEnd;
			int o = 0, c = 0;
			bool bStatementDone = false;
			int nLevel = 0;
			while (nLevel++ < 512 && FindEnclosing(a, b, o, c))
			{
				const int open = CharAt(o);
				const int is = SkipSpaces(o + 1, c);
				const int ie = TrimEnd(is, c);
				Consider(is, ie); // content
				if (open != '{')
				{
					AddArgumentCandidate(o, c);
					const int idStart = IdentifierChainStart(o);
					if (idStart >= 0)
						Consider(idStart, c + 1); // call / subscript expression
					else
						Consider(o, c + 1);       // parenthesized / bracket expression
				}
				else
				{
					if (!bStatementDone)
					{
						AddStatementCandidates(o + 1, c);
						bStatementDone = true;
					}
					Consider(o, c + 1); // block
					const int hs = HeaderStart(o);
					int he = c + 1;
					const int next = SkipSpaces(he, m_nLength);
					if (CharAt(next) == ';') he = next + 1; // class/struct definition
					if (hs < o) Consider(hs, he); // function, class, namespace, control statement
				}
				// candidates of outer levels all contain [o, c], they cannot be smaller
				if (m_bFound && (m_nBestEnd - m_nBestStart) <= (c + 1 - o)) return;
				a = o;
				b = c + 1;
			}
			if (!bStatementDone && BudgetLeft())
			{
				AddStatementCandidates(0, m_nLength);
			}
		}

		void AddArgumentCandidate(int o, int c)
		{
			const int s = m_nCurStart, e = m_nCurEnd;
			int argStart = o + 1;
			int p = o + 1;
			while (p < c && BudgetLeft())
			{
				const int ch = CharAt(p);
				if (!IsCode(p)) { ++p; continue; }
				if (IsOpenBracket(ch))
				{
					const int cl = FindCloser(p + 1, ch, c);
					if (cl < 0) return;
					p = cl + 1;
					continue;
				}
				if (ch == ',')
				{
					if (p >= e) break;
					argStart = p + 1;
				}
				++p;
			}
			if (argStart > s) return;
			const int argEnd = (p < c) ? p : c;
			const int rs = SkipSpaces(argStart, argEnd);
			const int re = TrimEnd(rs, argEnd);
			Consider((std::min)(rs, s), (std::max)(re, e));
		}

		CEditorCtrl& m_Editor;
		std::vector<int> m_StyleKind;
		bool m_bHasStyleInfo = false;
		int m_nLength = 0;
		int m_nEndStyled = 0;
		int m_nBudget = SCAN_BUDGET;
		int m_nCurStart = 0;
		int m_nCurEnd = 0;
		int m_nBestStart = 0;
		int m_nBestEnd = 0;
		bool m_bFound = false;
	};
}

//////////////////////////////////////////////////////////////////////////////////////////
// selection snapshot helpers

EditorSelectionSnapshot CEditorView::GetSelectionSnapshot()
{
	EditorSelectionSnapshot snapshot;
	const int nSelections = static_cast<int>(Sci(SCI_GETSELECTIONS));
	snapshot.reserve(nSelections);
	for (int i = 0; i < nSelections; ++i)
	{
		EditorSelectionRange range;
		range.caret = static_cast<int>(Sci(SCI_GETSELECTIONNCARET, i));
		range.anchor = static_cast<int>(Sci(SCI_GETSELECTIONNANCHOR, i));
		range.caretVS = static_cast<int>(Sci(SCI_GETSELECTIONNCARETVIRTUALSPACE, i));
		range.anchorVS = static_cast<int>(Sci(SCI_GETSELECTIONNANCHORVIRTUALSPACE, i));
		snapshot.push_back(range);
	}
	return snapshot;
}

void CEditorView::ApplySelectionSnapshot(const EditorSelectionSnapshot& snapshot, int nMainSelection)
{
	if (snapshot.empty()) return;
	Sci(SCI_SETSELECTION, snapshot[0].caret, snapshot[0].anchor);
	for (size_t i = 1; i < snapshot.size(); ++i)
	{
		Sci(SCI_ADDSELECTION, snapshot[i].caret, snapshot[i].anchor);
	}
	const int nSelections = static_cast<int>(Sci(SCI_GETSELECTIONS));
	if (nSelections == static_cast<int>(snapshot.size()))
	{
		for (int i = 0; i < nSelections; ++i)
		{
			if (snapshot[i].anchorVS) Sci(SCI_SETSELECTIONNANCHORVIRTUALSPACE, i, snapshot[i].anchorVS);
			if (snapshot[i].caretVS) Sci(SCI_SETSELECTIONNCARETVIRTUALSPACE, i, snapshot[i].caretVS);
		}
	}
	if (nMainSelection >= 0 && nMainSelection < nSelections)
	{
		Sci(SCI_SETMAINSELECTION, nMainSelection);
	}
}

// Update existing selections index by index: O(n), keeps the selection order and the main selection.
void CEditorView::SetSelectionsInPlace(const EditorSelectionSnapshot& snapshot, int nMainSelection)
{
	if (static_cast<int>(Sci(SCI_GETSELECTIONS)) != static_cast<int>(snapshot.size()) || Sci(SCI_SELECTIONISRECTANGLE))
	{
		ApplySelectionSnapshot(snapshot, nMainSelection);
		return;
	}
	for (int i = 0; i < static_cast<int>(snapshot.size()); ++i)
	{
		Sci(SCI_SETSELECTIONNANCHOR, i, snapshot[i].anchor);
		Sci(SCI_SETSELECTIONNCARET, i, snapshot[i].caret);
		if (snapshot[i].anchorVS) Sci(SCI_SETSELECTIONNANCHORVIRTUALSPACE, i, snapshot[i].anchorVS);
		if (snapshot[i].caretVS) Sci(SCI_SETSELECTIONNCARETVIRTUALSPACE, i, snapshot[i].caretVS);
	}
	if (nMainSelection >= 0 && nMainSelection < static_cast<int>(snapshot.size()))
	{
		Sci(SCI_SETMAINSELECTION, nMainSelection);
	}
}

// Column selection -> independent stream selections (same ranges), needed before adding cursors.
void CEditorView::ConvertRectangularToMultipleSelection()
{
	if (!Sci(SCI_SELECTIONISRECTANGLE)) return;
	EditorSelectionSnapshot snapshot = GetSelectionSnapshot();
	const int nMain = static_cast<int>(Sci(SCI_GETMAINSELECTION));
	for (auto& range : snapshot)
	{
		range.caretVS = range.anchorVS = 0; // virtual space only exists in rectangular mode
	}
	ApplySelectionSnapshot(snapshot, nMain);
}

std::string CEditorView::GetTextBytes(int nStart, int nEnd)
{
	std::string text;
	if (nEnd <= nStart) return text;
	text.resize(static_cast<size_t>(nEnd - nStart) + 1);
	Sci_TextRange tr;
	tr.chrg.cpMin = nStart;
	tr.chrg.cpMax = nEnd;
	tr.lpstrText = &text[0];
	Sci(SCI_GETTEXTRANGE, 0, reinterpret_cast<LPARAM>(&tr));
	text.resize(static_cast<size_t>(nEnd - nStart));
	return text;
}

std::string CEditorView::GetDocumentEOL()
{
	switch (Sci(SCI_GETEOLMODE))
	{
	case SC_EOL_CRLF: return "\r\n";
	case SC_EOL_CR: return "\r";
	default: return "\n";
	}
}

//////////////////////////////////////////////////////////////////////////////////////////
// Line manipulation

// Move the lines of every selection one line up (nDirection < 0) or down (nDirection > 0).
// Each block swaps with its neighbour line, so the region length never changes and blocks
// are independent: one pass, one undo action, selections keep their offsets in the block.
BOOL CEditorView::MoveSelectedLines(int nDirection)
{
	if (m_EditorCtrl.IsReadOnlyEditor()) return FALSE;
	ScintillaTargetGuard targetGuard(m_EditorCtrl);
	EditorSelectionSnapshot snapshot = GetSelectionSnapshot();
	const int nMain = static_cast<int>(Sci(SCI_GETMAINSELECTION));
	const std::vector<LineBlock> blocks = GetLineBlocks(m_EditorCtrl, snapshot, true);
	if (blocks.empty()) return FALSE;
	const int nLastLine = static_cast<int>(Sci(SCI_GETLINECOUNT)) - 1;
	if (nDirection < 0 && blocks.front().first == 0) return FALSE;
	if (nDirection > 0 && blocks.back().last >= nLastLine) return FALSE;

	auto LineStart = [&](int line) { return static_cast<int>(Sci(SCI_POSITIONFROMLINE, line)); };
	auto LineEnd = [&](int line) { return static_cast<int>(Sci(SCI_GETLINEENDPOSITION, line)); };
	const int nDocLength = static_cast<int>(Sci(SCI_GETLENGTH));

	// compute every region from the original text first, then modify
	struct Region { int start; int end; std::string text; };
	std::vector<Region> regions(blocks.size());
	std::vector<int> blockDelta(blocks.size(), 0);
	for (size_t b = 0; b < blocks.size(); ++b)
	{
		const LineBlock& block = blocks[b];
		const int blockStart = LineStart(block.first);
		if (nDirection < 0)
		{
			const int above = block.first - 1;
			const int regionStart = LineStart(above);
			const int regionEnd = (block.last < nLastLine) ? LineStart(block.last + 1) : nDocLength;
			const std::string lineAbove = GetTextBytes(regionStart, blockStart);
			const std::string blockText = GetTextBytes(blockStart, regionEnd);
			std::string newText;
			if (block.last < nLastLine)
			{
				newText = blockText + lineAbove;
			}
			else // block is at the end of a file without trailing EOL: the EOL moves between them
			{
				const size_t eolLen = static_cast<size_t>(blockStart - LineEnd(above));
				newText = blockText + lineAbove.substr(lineAbove.size() - eolLen) + lineAbove.substr(0, lineAbove.size() - eolLen);
			}
			regions[b] = { regionStart, regionEnd, std::move(newText) };
			blockDelta[b] = regionStart - blockStart;
		}
		else
		{
			const int below = block.last + 1;
			const int belowStart = LineStart(below);
			const int regionEnd = (below < nLastLine) ? LineStart(below + 1) : nDocLength;
			const std::string blockText = GetTextBytes(blockStart, belowStart);
			const std::string lineBelow = GetTextBytes(belowStart, regionEnd);
			std::string newText;
			if (below < nLastLine)
			{
				newText = lineBelow + blockText;
				blockDelta[b] = static_cast<int>(lineBelow.size());
			}
			else
			{
				const size_t eolLen = static_cast<size_t>(belowStart - LineEnd(block.last));
				newText = lineBelow + blockText.substr(blockText.size() - eolLen) + blockText.substr(0, blockText.size() - eolLen);
				blockDelta[b] = static_cast<int>(lineBelow.size() + eolLen);
			}
			regions[b] = { blockStart, regionEnd, std::move(newText) };
		}
	}
	Sci(SCI_BEGINUNDOACTION);
	if (regions.size() <= BULK_EDIT_BLOCKS)
	{
		for (const auto& region : regions) ReplaceRange(m_EditorCtrl, region.start, region.end, region.text); // lengths are kept
	}
	else // many blocks: one replacement instead of one modification (and selection update) per block
	{
		std::string span;
		int cursor = regions.front().start;
		for (const auto& region : regions)
		{
			span += GetTextBytes(cursor, region.start);
			span += region.text;
			cursor = region.end;
		}
		ReplaceRange(m_EditorCtrl, regions.front().start, regions.back().end, span);
	}
	for (auto& range : snapshot)
	{
		const int b = FindBlockOfLine(blocks, static_cast<int>(Sci(SCI_LINEFROMPOSITION, range.Start())));
		if (b < 0) continue;
		range.caret += blockDelta[b];
		range.anchor += blockDelta[b];
	}
	SetSelectionsInPlace(snapshot, nMain);
	Sci(SCI_ENDUNDOACTION);
	Sci(SCI_SCROLLCARET);
	return TRUE;
}

// Copy the lines of every selection above (bDown = FALSE) or below (bDown = TRUE) the original.
BOOL CEditorView::CopySelectedLines(BOOL bDown)
{
	if (m_EditorCtrl.IsReadOnlyEditor()) return FALSE;
	EditorSelectionSnapshot snapshot = GetSelectionSnapshot();
	const int nMain = static_cast<int>(Sci(SCI_GETMAINSELECTION));
	const std::vector<LineBlock> blocks = GetLineBlocks(m_EditorCtrl, snapshot, false);
	if (blocks.empty()) return FALSE;
	const int nLastLine = static_cast<int>(Sci(SCI_GETLINECOUNT)) - 1;
	const int nDocLength = static_cast<int>(Sci(SCI_GETLENGTH));
	const std::string eol = GetDocumentEOL();

	struct Insertion { int pos; std::string text; };
	std::vector<Insertion> insertions(blocks.size());
	for (size_t b = 0; b < blocks.size(); ++b)
	{
		const int blockStart = static_cast<int>(Sci(SCI_POSITIONFROMLINE, blocks[b].first));
		const bool bIsLast = blocks[b].last >= nLastLine;
		const int blockEnd = bIsLast ? nDocLength : static_cast<int>(Sci(SCI_POSITIONFROMLINE, blocks[b].last + 1));
		const std::string text = GetTextBytes(blockStart, blockEnd);
		if (!bIsLast)
		{
			insertions[b] = { bDown ? blockEnd : blockStart, text };
		}
		else
		{
			insertions[b] = bDown ? Insertion{ nDocLength, eol + text } : Insertion{ blockStart, text + eol };
		}
	}

	Sci(SCI_BEGINUNDOACTION);
	if (insertions.size() <= BULK_EDIT_BLOCKS)
	{
		for (size_t b = blocks.size(); b-- > 0;)
		{
			Sci(SCI_INSERTTEXT, insertions[b].pos, reinterpret_cast<LPARAM>(insertions[b].text.c_str()));
		}
	}
	else // many blocks: rebuild the affected span once
	{
		ScintillaTargetGuard targetGuard(m_EditorCtrl);
		std::string span;
		int cursor = insertions.front().pos;
		for (const auto& insertion : insertions)
		{
			span += GetTextBytes(cursor, insertion.pos);
			span += insertion.text;
			cursor = insertion.pos;
		}
		ReplaceRange(m_EditorCtrl, insertions.front().pos, insertions.back().pos, span);
	}
	std::vector<int> cumulative(blocks.size() + 1, 0);
	for (size_t b = 0; b < blocks.size(); ++b)
	{
		cumulative[b + 1] = cumulative[b] + static_cast<int>(insertions[b].text.size());
	}
	for (auto& range : snapshot)
	{
		const int b = FindBlockOfLine(blocks, static_cast<int>(Sci(SCI_LINEFROMPOSITION, range.Start())));
		if (b < 0) continue;
		const int delta = cumulative[b] + (bDown ? static_cast<int>(insertions[b].text.size()) : 0);
		range.caret += delta;
		range.anchor += delta;
	}
	SetSelectionsInPlace(snapshot, nMain);
	Sci(SCI_ENDUNDOACTION);
	Sci(SCI_SCROLLCARET);
	return TRUE;
}

void CEditorView::OnOptionsMoveSelectedLineUp()
{
	MoveSelectedLines(-1);
	m_EditorCtrl.SetFocus();
}

void CEditorView::OnOptionsMoveSelectedLineDown()
{
	MoveSelectedLines(1);
	m_EditorCtrl.SetFocus();
}

void CEditorView::OnSelectionCopyLineUp()
{
	CopySelectedLines(FALSE);
	m_EditorCtrl.SetFocus();
}

void CEditorView::OnSelectionCopyLineDown()
{
	CopySelectedLines(TRUE);
	m_EditorCtrl.SetFocus();
}

void CEditorView::OnOptionsDuplicateSelection()
{
	if (m_EditorCtrl.IsReadOnlyEditor()) return;
	// any non empty selection: native duplication of every selection (rectangular included, one undo action)
	if (!Sci(SCI_GETSELECTIONEMPTY))
	{
		Sci(SCI_SELECTIONDUPLICATE);
	}
	else // only carets: duplicate their lines, each line once
	{
		CopySelectedLines(TRUE);
	}
	m_EditorCtrl.SetFocus();
}

//////////////////////////////////////////////////////////////////////////////////////////
// Multi-cursor

// Add a caret on the visual line above/below the top-most/bottom-most caret, at the same x.
// Works by display lines: handles word wrap, folded lines, tabs and proportional fonts.
void CEditorView::AddCursorVertical(int nDirection)
{
	if (!AppSettingMgr.m_bEnableMultipleCursor) return;
	ConvertRectangularToMultipleSelection();
	EditorSelectionSnapshot snapshot = GetSelectionSnapshot();
	if (snapshot.empty()) return;
	if (static_cast<int>(snapshot.size()) >= AppSettingMgr.m_nMaxMultipleSelections) return;

	// display line (including wrap sub-line) of each caret
	auto DisplayLine = [&](int pos) -> int
	{
		const int line = static_cast<int>(Sci(SCI_LINEFROMPOSITION, pos));
		int displayLine = static_cast<int>(Sci(SCI_VISIBLEFROMDOCLINE, line));
		const int lineStart = static_cast<int>(Sci(SCI_POSITIONFROMLINE, line));
		const int lineHeight = static_cast<int>(Sci(SCI_TEXTHEIGHT, line));
		if (lineHeight > 0)
		{
			const int yDiff = static_cast<int>(Sci(SCI_POINTYFROMPOSITION, 0, pos) - Sci(SCI_POINTYFROMPOSITION, 0, lineStart));
			displayLine += yDiff / lineHeight;
		}
		return displayLine;
	};
	// display order follows document order: the top/bottom caret is the one with the min/max position
	size_t nSource = 0;
	for (size_t i = 1; i < snapshot.size(); ++i)
	{
		if ((nDirection < 0 && snapshot[i].caret < snapshot[nSource].caret) || (nDirection > 0 && snapshot[i].caret > snapshot[nSource].caret))
		{
			nSource = i;
		}
	}
	const int nSourceDisplay = DisplayLine(snapshot[nSource].caret);
	const int nTargetDisplay = nSourceDisplay + nDirection;
	const int nLastDocLine = static_cast<int>(Sci(SCI_GETLINECOUNT)) - 1;
	const int nLastDisplay = static_cast<int>(Sci(SCI_VISIBLEFROMDOCLINE, nLastDocLine)) + static_cast<int>(Sci(SCI_WRAPCOUNT, nLastDocLine)) - 1;
	if (nTargetDisplay < 0 || nTargetDisplay > nLastDisplay) return;

	const int xOffset = static_cast<int>(Sci(SCI_GETXOFFSET));
	const BOOL bChained = (m_nAddCursorDesiredX >= 0 && m_AddCursorLastSelections == snapshot && m_nAddCursorDocVersion == m_nDocModificationCounter);
	int nDocX = m_nAddCursorDesiredX;
	if (!bChained)
	{
		const int spaceWidth = static_cast<int>(Sci(SCI_TEXTWIDTH, STYLE_DEFAULT, reinterpret_cast<LPARAM>(" ")));
		nDocX = static_cast<int>(Sci(SCI_POINTXFROMPOSITION, 0, snapshot[nSource].caret)) + snapshot[nSource].caretVS * spaceWidth + xOffset;
	}

	// make the target display line visible so that SCI_POSITIONFROMPOINT can resolve it
	const int nFirstVisible = static_cast<int>(Sci(SCI_GETFIRSTVISIBLELINE));
	const int nLinesOnScreen = (std::max)(1, static_cast<int>(Sci(SCI_LINESONSCREEN)));
	if (nTargetDisplay < nFirstVisible)
		Sci(SCI_SETFIRSTVISIBLELINE, nTargetDisplay);
	else if (nTargetDisplay >= nFirstVisible + nLinesOnScreen)
		Sci(SCI_SETFIRSTVISIBLELINE, nTargetDisplay - nLinesOnScreen + 1);
	const int nLineHeight = static_cast<int>(Sci(SCI_TEXTHEIGHT, 0));
	const int y = (nTargetDisplay - static_cast<int>(Sci(SCI_GETFIRSTVISIBLELINE))) * nLineHeight + nLineHeight / 2;
	const int nNewPos = static_cast<int>(Sci(SCI_POSITIONFROMPOINT, nDocX - xOffset, y));

	Sci(SCI_ADDSELECTION, nNewPos, nNewPos);
	Sci(SCI_SCROLLCARET);
	m_AddCursorLastSelections = GetSelectionSnapshot();
	m_nAddCursorDesiredX = nDocX;
	m_nAddCursorDocVersion = m_nDocModificationCounter;
}

void CEditorView::OnOptionsSelectionAddPreviousLine()
{
	AddCursorVertical(-1);
	m_EditorCtrl.SetFocus();
}

void CEditorView::OnOptionsSelectionAddNextLine()
{
	AddCursorVertical(1);
	m_EditorCtrl.SetFocus();
}

void CEditorView::OnSelectionAddCursorsToLineEnds()
{
	if (!AppSettingMgr.m_bEnableMultipleCursor) return;
	const EditorSelectionSnapshot snapshot = GetSelectionSnapshot();
	std::set<int> positions;
	const size_t nLimit = static_cast<size_t>(AppSettingMgr.m_nMaxMultipleSelections);
	BOOL bLimited = FALSE;
	for (const auto& range : snapshot)
	{
		const int s = range.Start(), e = range.End();
		const int l1 = static_cast<int>(Sci(SCI_LINEFROMPOSITION, s));
		const int l2 = static_cast<int>(Sci(SCI_LINEFROMPOSITION, e));
		for (int line = l1; line <= l2; ++line)
		{
			if (positions.size() >= nLimit) { bLimited = TRUE; break; }
			if (line == l2 && l2 > l1)
			{
				if (e == static_cast<int>(Sci(SCI_POSITIONFROMLINE, l2))) break; // selection ends at column 0
				positions.insert(e);
			}
			else if (line == l2 && s != e)
			{
				positions.insert(e);
			}
			else
			{
				positions.insert(static_cast<int>(Sci(SCI_GETLINEENDPOSITION, line)));
			}
		}
	}
	if (positions.empty()) return;
	EditorSelectionSnapshot cursors;
	cursors.reserve(positions.size());
	for (int pos : positions)
	{
		EditorSelectionRange range;
		range.caret = range.anchor = pos;
		cursors.push_back(range);
	}
	ApplySelectionSnapshot(cursors, static_cast<int>(cursors.size()) - 1);
	Sci(SCI_SCROLLCARET);
	if (bLimited)
	{
		Log::Writef(Log::Level::Info, Log::Component::Editor, _T("Cursor limit reached (%d), increase \"MaxMultipleSelections\" in the settings file to allow more"), AppSettingMgr.m_nMaxMultipleSelections);
	}
	m_EditorCtrl.SetFocus();
}

//////////////////////////////////////////////////////////////////////////////////////////
// Occurrence selection

// Word selected from an empty caret: whole word + match case (VS Code behavior).
// Text selected by the user: AppSettingMgr.m_bOccurrenceSelectionMatchCase, no whole word.
int CEditorView::GetOccurrenceSearchFlags(const std::string& strText)
{
	if (!m_strOccurrenceWordSession.empty() && m_strOccurrenceWordSession == strText)
	{
		return SCFIND_MATCHCASE | SCFIND_WHOLEWORD;
	}
	m_strOccurrenceWordSession.clear();
	return AppSettingMgr.m_bOccurrenceSelectionMatchCase ? SCFIND_MATCHCASE : 0;
}

void CEditorView::AddOccurrence(BOOL bForward)
{
	if (!AppSettingMgr.m_bEnableMultipleCursor) return;
	ConvertRectangularToMultipleSelection();
	EditorSelectionSnapshot snapshot = GetSelectionSnapshot();
	if (snapshot.empty()) return;
	const int nMain = static_cast<int>(Sci(SCI_GETMAINSELECTION));
	const int ms = snapshot[nMain].Start(), me = snapshot[nMain].End();

	if (ms == me)
	{
		// select the word under every empty caret
		BOOL bChanged = FALSE;
		for (auto& range : snapshot)
		{
			if (range.caret != range.anchor) continue;
			const int ws = static_cast<int>(Sci(SCI_WORDSTARTPOSITION, range.caret, TRUE));
			const int we = static_cast<int>(Sci(SCI_WORDENDPOSITION, range.caret, TRUE));
			if (we > ws)
			{
				range.anchor = ws;
				range.caret = we;
				bChanged = TRUE;
			}
		}
		if (bChanged)
		{
			SetSelectionsInPlace(snapshot, nMain);
			const EditorSelectionRange& main = snapshot[nMain];
			m_strOccurrenceWordSession = GetTextBytes(main.Start(), main.End());
		}
		return;
	}

	if (static_cast<int>(snapshot.size()) >= AppSettingMgr.m_nMaxMultipleSelections) return;
	const std::string strText = GetTextBytes(ms, me);
	const int nFlags = GetOccurrenceSearchFlags(strText);
	const int nLength = static_cast<int>(Sci(SCI_GETLENGTH));

	std::vector<std::pair<int, int>> sorted;
	sorted.reserve(snapshot.size());
	for (const auto& range : snapshot) sorted.emplace_back(range.Start(), range.End());
	std::sort(sorted.begin(), sorted.end());
	auto Overlaps = [&](int fs, int fe) -> bool
	{
		auto it = std::lower_bound(sorted.begin(), sorted.end(), std::make_pair(fs, INT_MIN),
			[](const std::pair<int, int>& a, const std::pair<int, int>& b) { return a.first < b.first; });
		if (it != sorted.end() && it->first < fe) return true;
		if (it != sorted.begin() && std::prev(it)->second > fs) return true;
		return false;
	};

	ScintillaTargetGuard targetGuard(m_EditorCtrl);
	int fs = 0, fe = 0;
	BOOL bFound = FALSE;
	// two passes: after the main selection then wrap around
	const int ranges[2][2] = { { bForward ? me : ms, bForward ? nLength : 0 }, { bForward ? 0 : nLength, bForward ? ms : me } };
	for (int pass = 0; pass < 2 && !bFound; ++pass)
	{
		int from = ranges[pass][0];
		const int to = ranges[pass][1];
		while ((bForward ? from < to : from > to) && FindInTarget(m_EditorCtrl, strText, from, to, nFlags, fs, fe))
		{
			if (fe > fs && !Overlaps(fs, fe))
			{
				bFound = TRUE;
				break;
			}
			from = bForward ? (fe > fs ? fe : fs + 1) : fs; // skip already selected occurrences
			if (!bForward && from <= to) break;
		}
	}
	if (!bFound)
	{
		Log::Write(Log::Level::Info, Log::Component::Editor, _T("No more occurrences."));
		return;
	}
	Sci(SCI_ADDSELECTION, fe, fs);
	Sci(SCI_SCROLLRANGE, fs, fe);
}

void CEditorView::OnSelectionAddNextOccurrence()
{
	AddOccurrence(TRUE);
	m_EditorCtrl.SetFocus();
}

void CEditorView::OnSelectionAddPreviousOccurrence()
{
	AddOccurrence(FALSE);
	m_EditorCtrl.SetFocus();
}

int CEditorView::SelectAllOccurrencesOfSelection()
{
	if (!AppSettingMgr.m_bEnableMultipleCursor) return 0;
	ConvertRectangularToMultipleSelection();
	const int nMain = static_cast<int>(Sci(SCI_GETMAINSELECTION));
	int ms = static_cast<int>(Sci(SCI_GETSELECTIONNSTART, nMain));
	int me = static_cast<int>(Sci(SCI_GETSELECTIONNEND, nMain));
	if (ms == me)
	{
		const int caret = static_cast<int>(Sci(SCI_GETSELECTIONNCARET, nMain));
		ms = static_cast<int>(Sci(SCI_WORDSTARTPOSITION, caret, TRUE));
		me = static_cast<int>(Sci(SCI_WORDENDPOSITION, caret, TRUE));
		if (me <= ms) return 0;
		m_strOccurrenceWordSession = GetTextBytes(ms, me);
	}
	const std::string strText = GetTextBytes(ms, me);
	const int nFlags = GetOccurrenceSearchFlags(strText);
	const int nLength = static_cast<int>(Sci(SCI_GETLENGTH));
	const size_t nLimit = static_cast<size_t>(AppSettingMgr.m_nMaxMultipleSelections);

	EditorSelectionSnapshot matches;
	int nMainMatch = 0;
	BOOL bLimited = FALSE;
	{
		ScintillaTargetGuard targetGuard(m_EditorCtrl);
		int from = 0, fs = 0, fe = 0;
		while (from < nLength && FindInTarget(m_EditorCtrl, strText, from, nLength, nFlags, fs, fe))
		{
			if (fe <= fs) { from = fs + 1; continue; } // never create empty selections
			if (matches.size() >= nLimit) { bLimited = TRUE; break; }
			if (fs <= ms && fe >= me) nMainMatch = static_cast<int>(matches.size());
			EditorSelectionRange range;
			range.anchor = fs;
			range.caret = fe;
			matches.push_back(range);
			from = fe;
		}
	}
	if (matches.empty()) return 0;
	ApplySelectionSnapshot(matches, nMainMatch);
	Sci(SCI_SCROLLRANGE, matches[nMainMatch].anchor, matches[nMainMatch].caret);
	if (bLimited)
	{
		Log::Writef(Log::Level::Info, Log::Component::Editor, _T("Only the first %d occurrences were selected, increase \"MaxMultipleSelections\" in the settings file to allow more"), AppSettingMgr.m_nMaxMultipleSelections);
	}
	return static_cast<int>(matches.size());
}

void CEditorView::OnSelectionSelectAllOccurrences()
{
	SelectAllOccurrencesOfSelection();
	m_EditorCtrl.SetFocus();
}

//////////////////////////////////////////////////////////////////////////////////////////
// Smart selection expand / shrink (selection only: never modifies text or undo history)

void CEditorView::OnSelectionExpand()
{
	EditorSelectionSnapshot current = GetSelectionSnapshot();
	if (current.empty()) return;
	const int nMain = static_cast<int>(Sci(SCI_GETMAINSELECTION));
	if (!(m_SmartSelectLastApplied == current && m_nSmartSelectDocVersion == m_nDocModificationCounter))
	{
		m_SmartSelectHistory.clear(); // selection or text changed since the last expansion
	}
	const size_t MAX_SMART_SELECTIONS = 2000;
	if (current.size() > MAX_SMART_SELECTIONS)
	{
		Log::Writef(Log::Level::Info, Log::Component::Editor, _T("Expand Selection supports up to %d selections"), static_cast<int>(MAX_SMART_SELECTIONS));
		return;
	}
	SmartSelectionScanner scanner(m_EditorCtrl);
	EditorSelectionSnapshot next;
	next.reserve(current.size());
	BOOL bChanged = FALSE;
	for (const auto& range : current)
	{
		int ns = range.Start(), ne = range.End();
		if (scanner.NextExpansion(range.Start(), range.End(), ns, ne)) bChanged = TRUE;
		EditorSelectionRange expanded;
		expanded.anchor = ns;
		expanded.caret = ne;
		next.push_back(expanded);
	}
	if (!bChanged) return;
	const size_t MAX_HISTORY = 256;
	if (m_SmartSelectHistory.size() >= MAX_HISTORY) m_SmartSelectHistory.erase(m_SmartSelectHistory.begin());
	m_SmartSelectHistory.push_back(current);
	ApplySelectionSnapshot(next, nMain);
	Sci(SCI_SCROLLCARET);
	m_SmartSelectLastApplied = GetSelectionSnapshot();
	m_nSmartSelectDocVersion = m_nDocModificationCounter;
	m_EditorCtrl.SetFocus();
}

void CEditorView::OnSelectionShrink()
{
	EditorSelectionSnapshot current = GetSelectionSnapshot();
	if (m_SmartSelectHistory.empty() || !(m_SmartSelectLastApplied == current && m_nSmartSelectDocVersion == m_nDocModificationCounter))
	{
		m_SmartSelectHistory.clear();
		return;
	}
	const EditorSelectionSnapshot previous = m_SmartSelectHistory.back();
	m_SmartSelectHistory.pop_back();
	ApplySelectionSnapshot(previous, (std::min)(static_cast<int>(Sci(SCI_GETMAINSELECTION)), static_cast<int>(previous.size()) - 1));
	Sci(SCI_SCROLLCARET);
	m_SmartSelectLastApplied = GetSelectionSnapshot();
	m_nSmartSelectDocVersion = m_nDocModificationCounter;
	m_EditorCtrl.SetFocus();
}

//////////////////////////////////////////////////////////////////////////////////////////
// Selection modes

void CEditorView::OnSelectionToggleCtrlClickMultiCursor()
{
	AppSettingMgr.m_bMultiCursorCtrlClick = !AppSettingMgr.m_bMultiCursorCtrlClick;
	if (AppSettingMgr.m_bMultiCursorCtrlClick)
		Log::Write(Log::Level::Info, Log::Component::Editor, _T("Ctrl+Click adds/removes cursors, Alt+Drag makes a column selection"));
	else
		Log::Write(Log::Level::Info, Log::Component::Editor, _T("Alt+Click adds/removes cursors, Ctrl+Click opens links, Shift+Alt+Drag makes a column selection"));
}

void CEditorView::ApplyColumnSelectionKeymap()
{
	if (!m_EditorCtrl.GetSafeHwnd()) return;
	static const int keys[] = { SCK_UP, SCK_DOWN, SCK_LEFT, SCK_RIGHT, SCK_HOME, SCK_END, SCK_PRIOR, SCK_NEXT };
	static const int rectCommands[] = { SCI_LINEUPRECTEXTEND, SCI_LINEDOWNRECTEXTEND, SCI_CHARLEFTRECTEXTEND, SCI_CHARRIGHTRECTEXTEND,
		SCI_VCHOMERECTEXTEND, SCI_LINEENDRECTEXTEND, SCI_PAGEUPRECTEXTEND, SCI_PAGEDOWNRECTEXTEND };
	static const int streamCommands[] = { SCI_LINEUPEXTEND, SCI_LINEDOWNEXTEND, SCI_CHARLEFTEXTEND, SCI_CHARRIGHTEXTEND,
		SCI_VCHOMEEXTEND, SCI_LINEENDEXTEND, SCI_PAGEUPEXTEND, SCI_PAGEDOWNEXTEND };
	for (int i = 0; i < _countof(keys); ++i)
	{
		// Shift + navigation: rectangular in Column Selection Mode, stream otherwise
		Sci(SCI_ASSIGNCMDKEY, keys[i] + (SCMOD_SHIFT << 16), AppSettingMgr.m_bColumnSelectionMode ? rectCommands[i] : streamCommands[i]);
		// Ctrl + Shift + Alt + navigation: always rectangular (VS Code column select keys)
		Sci(SCI_ASSIGNCMDKEY, keys[i] + ((SCMOD_SHIFT | SCMOD_CTRL | SCMOD_ALT) << 16), rectCommands[i]);
	}
}

void CEditorView::OnOptionsSelectionColumnMode()
{
	AppSettingMgr.m_bColumnSelectionMode = !AppSettingMgr.m_bColumnSelectionMode;
	// keymap is per Scintilla window: update every editor view, selections are not touched
	for (auto pDoc : AppUtils::GetAllDocumentTypes(DOCUMENT_TYPE::DOC_EDITOR))
	{
		POSITION pos = pDoc->GetFirstViewPosition();
		while (pos)
		{
			CEditorView* pView = dynamic_cast<CEditorView*>(pDoc->GetNextView(pos));
			if (pView) pView->ApplyColumnSelectionKeymap();
		}
	}
	if (AppSettingMgr.m_bColumnSelectionMode)
		Log::Write(Log::Level::Info, Log::Component::Editor, _T("Column selection mode is on: dragging and Shift+arrow keys make column selections."));
	else
		Log::Write(Log::Level::Info, Log::Component::Editor, _T("Column selection mode is off."));
	m_bSelectionInfoDirty = TRUE;
	m_EditorCtrl.SetFocus();
}

//////////////////////////////////////////////////////////////////////////////////////////
// Mouse: Alt/Ctrl+Click cursors, Shift+Alt+Drag and Column Selection Mode drag

BOOL CEditorView::IsPointInEditorMargin(CPoint pt)
{
	int nMarginWidth = 0;
	const int nMargins = static_cast<int>(Sci(SCI_GETMARGINS));
	for (int i = 0; i < nMargins; ++i) nMarginWidth += static_cast<int>(Sci(SCI_GETMARGINWIDTHN, i));
	return pt.x < nMarginWidth + static_cast<int>(Sci(SCI_GETMARGINLEFT));
}

BOOL CEditorView::GetPositionWithVirtualSpace(CPoint pt, int& nPos, int& nVirtualSpace)
{
	nPos = static_cast<int>(Sci(SCI_POSITIONFROMPOINT, pt.x, pt.y));
	nVirtualSpace = 0;
	const int line = static_cast<int>(Sci(SCI_LINEFROMPOSITION, nPos));
	if (nPos == static_cast<int>(Sci(SCI_GETLINEENDPOSITION, line)))
	{
		const int xEnd = static_cast<int>(Sci(SCI_POINTXFROMPOSITION, 0, nPos));
		const int spaceWidth = (std::max)(1, static_cast<int>(Sci(SCI_TEXTWIDTH, STYLE_DEFAULT, reinterpret_cast<LPARAM>(" "))));
		if (pt.x > xEnd + spaceWidth / 2)
		{
			nVirtualSpace = (pt.x - xEnd + spaceWidth / 2) / spaceWidth;
		}
	}
	return TRUE;
}

void CEditorView::UpdateColumnDrag(CPoint pt)
{
	int nPos = 0, nVS = 0;
	GetPositionWithVirtualSpace(pt, nPos, nVS);
	if (nPos == m_nColumnDragAnchor && nVS == m_nColumnDragAnchorVS && !Sci(SCI_SELECTIONISRECTANGLE))
	{
		return;
	}
	Sci(SCI_SETRECTANGULARSELECTIONANCHOR, m_nColumnDragAnchor);
	Sci(SCI_SETRECTANGULARSELECTIONANCHORVIRTUALSPACE, m_nColumnDragAnchorVS);
	Sci(SCI_SETRECTANGULARSELECTIONCARET, nPos);
	Sci(SCI_SETRECTANGULARSELECTIONCARETVIRTUALSPACE, nVS);
	Sci(SCI_SCROLLCARET);
}

BOOL CEditorView::HandleSelectionMouseMessage(MSG* pMsg)
{
	if (pMsg->hwnd != m_EditorCtrl.GetSafeHwnd()) return FALSE;
	const CPoint pt(GET_X_LPARAM(pMsg->lParam), GET_Y_LPARAM(pMsg->lParam));
	switch (pMsg->message)
	{
	case WM_LBUTTONDOWN:
	{
		const bool bAlt = (GetKeyState(VK_MENU) & 0x8000) != 0;
		const bool bCtrl = (pMsg->wParam & MK_CONTROL) != 0;
		const bool bShift = (pMsg->wParam & MK_SHIFT) != 0;
		if (bAlt) m_bAltComboUsed = TRUE;
		if (IsPointInEditorMargin(pt)) return FALSE;
		const BOOL bMultiCursor = AppSettingMgr.m_bEnableMultipleCursor;

		// Shift+Alt+Drag: column selection from the click point (Scintilla rectangular drag uses Alt)
		if (bAlt && bShift && !bCtrl)
		{
			pMsg->wParam &= ~MK_SHIFT;
			return FALSE;
		}
		const bool bAddCursorClick = AppSettingMgr.m_bMultiCursorCtrlClick ? (bCtrl && !bAlt && !bShift) : (bAlt && !bCtrl && !bShift);
		if (bMultiCursor && bAddCursorClick)
		{
			m_EditorCtrl.SetFocus();
			ConvertRectangularToMultipleSelection();
			const int nPos = static_cast<int>(Sci(SCI_POSITIONFROMPOINT, pt.x, pt.y));
			const int nSelections = static_cast<int>(Sci(SCI_GETSELECTIONS));
			// click on an existing cursor removes it
			for (int i = 0; i < nSelections && nSelections > 1; ++i)
			{
				if (Sci(SCI_GETSELECTIONNCARET, i) == nPos && Sci(SCI_GETSELECTIONNANCHOR, i) == nPos)
				{
					Sci(SCI_DROPSELECTIONN, i);
					return TRUE;
				}
			}
			if (nSelections >= AppSettingMgr.m_nMaxMultipleSelections) return TRUE;
			Sci(SCI_ADDSELECTION, nPos, nPos);
			m_nMouseTrackSelection = static_cast<int>(Sci(SCI_GETMAINSELECTION));
			m_MouseTracking = SelectionMouseTracking::AltAddCursor;
			::SetCapture(m_EditorCtrl.GetSafeHwnd());
			return TRUE;
		}
		if (!AppSettingMgr.m_bMultiCursorCtrlClick && bCtrl && !bAlt)
		{
			// Alt+Click mode: Ctrl+Click is for links (SCN_INDICATORCLICK reads the real Ctrl key), not for cursors
			pMsg->wParam &= ~MK_CONTROL;
			return FALSE;
		}
		if (AppSettingMgr.m_bColumnSelectionMode && !bAlt && !bCtrl)
		{
			m_EditorCtrl.SetFocus();
			int nPos = 0, nVS = 0;
			GetPositionWithVirtualSpace(pt, nPos, nVS);
			// double click keeps selecting the word
			const DWORD dwTime = static_cast<DWORD>(GetMessageTime());
			if (dwTime - m_dwLastColumnClickTime <= GetDoubleClickTime()
				&& abs(pt.x - m_ptLastColumnClick.x) <= GetSystemMetrics(SM_CXDOUBLECLK)
				&& abs(pt.y - m_ptLastColumnClick.y) <= GetSystemMetrics(SM_CYDOUBLECLK))
			{
				m_dwLastColumnClickTime = 0;
				const int ws = static_cast<int>(Sci(SCI_WORDSTARTPOSITION, nPos, TRUE));
				const int we = static_cast<int>(Sci(SCI_WORDENDPOSITION, nPos, TRUE));
				Sci(SCI_SETSELECTION, we, ws);
				return TRUE;
			}
			m_dwLastColumnClickTime = dwTime;
			m_ptLastColumnClick = pt;
			if (bShift)
			{
				// extend from the existing anchor
				if (Sci(SCI_SELECTIONISRECTANGLE))
				{
					m_nColumnDragAnchor = static_cast<int>(Sci(SCI_GETRECTANGULARSELECTIONANCHOR));
					m_nColumnDragAnchorVS = static_cast<int>(Sci(SCI_GETRECTANGULARSELECTIONANCHORVIRTUALSPACE));
				}
				else
				{
					const int nMain = static_cast<int>(Sci(SCI_GETMAINSELECTION));
					m_nColumnDragAnchor = static_cast<int>(Sci(SCI_GETSELECTIONNANCHOR, nMain));
					m_nColumnDragAnchorVS = 0;
				}
				UpdateColumnDrag(pt);
			}
			else
			{
				m_nColumnDragAnchor = nPos;
				m_nColumnDragAnchorVS = nVS;
				Sci(SCI_SETEMPTYSELECTION, nPos);
			}
			m_MouseTracking = SelectionMouseTracking::ColumnDrag;
			::SetCapture(m_EditorCtrl.GetSafeHwnd());
			return TRUE;
		}
		return FALSE;
	}
	case WM_MOUSEMOVE:
	{
		if (m_MouseTracking == SelectionMouseTracking::None) return FALSE;
		if (!(pMsg->wParam & MK_LBUTTON))
		{
			m_MouseTracking = SelectionMouseTracking::None;
			::ReleaseCapture();
			return FALSE;
		}
		if (m_MouseTracking == SelectionMouseTracking::ColumnDrag)
		{
			UpdateColumnDrag(pt);
		}
		else if (m_nMouseTrackSelection >= 0 && m_nMouseTrackSelection < static_cast<int>(Sci(SCI_GETSELECTIONS)))
		{
			// Alt+Drag after Alt+Click: the new cursor gets a selection
			const int nPos = static_cast<int>(Sci(SCI_POSITIONFROMPOINT, pt.x, pt.y));
			Sci(SCI_SETSELECTIONNCARET, m_nMouseTrackSelection, nPos);
		}
		return TRUE;
	}
	case WM_LBUTTONUP:
	{
		if (m_MouseTracking == SelectionMouseTracking::None) return FALSE;
		if (m_MouseTracking == SelectionMouseTracking::AltAddCursor)
		{
			// merge selections that became overlapping while dragging
			const EditorSelectionSnapshot snapshot = GetSelectionSnapshot();
			ApplySelectionSnapshot(snapshot, static_cast<int>(Sci(SCI_GETMAINSELECTION)));
		}
		m_MouseTracking = SelectionMouseTracking::None;
		m_nMouseTrackSelection = -1;
		::ReleaseCapture();
		return TRUE;
	}
	}
	return FALSE;
}

//////////////////////////////////////////////////////////////////////////////////////////
// Keyboard shortcuts of the Selection menu and multi-caret editing keys

BOOL CEditorView::HandleSelectionKeyMessage(MSG* pMsg)
{
	if (pMsg->message != WM_KEYDOWN && pMsg->message != WM_SYSKEYDOWN) return FALSE;
	const bool bCtrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
	const bool bShift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
	const bool bAlt = (GetKeyState(VK_MENU) & 0x8000) != 0;
	if (bAlt && pMsg->wParam != VK_MENU) m_bAltComboUsed = TRUE;

	switch (pMsg->wParam)
	{
	case 'A':
		if (bCtrl && !bShift && !bAlt) { OnOptionsEditSelectAll(); return TRUE; }
		break;
	case 'D':
		if (bCtrl && !bShift && !bAlt) { OnSelectionAddNextOccurrence(); return TRUE; }
		if (bCtrl && bShift && !bAlt) { OnOptionsDuplicateSelection(); return TRUE; }
		break;
	case 'L':
		if (bCtrl && bShift && !bAlt) { OnSelectionSelectAllOccurrences(); return TRUE; }
		break;
	case 'I':
		if (bShift && bAlt && !bCtrl) { OnSelectionAddCursorsToLineEnds(); return TRUE; }
		break;
	case VK_RIGHT:
		if (bShift && bAlt && !bCtrl) { OnSelectionExpand(); return TRUE; }
		break;
	case VK_LEFT:
		if (bShift && bAlt && !bCtrl) { OnSelectionShrink(); return TRUE; }
		break;
	case VK_UP:
	case VK_DOWN:
	{
		const BOOL bUp = (pMsg->wParam == VK_UP);
		if (bCtrl && bShift && bAlt) return FALSE; // column select (Scintilla keymap)
		if (bShift && bAlt) { bUp ? OnSelectionCopyLineUp() : OnSelectionCopyLineDown(); return TRUE; }
		if (bCtrl && bAlt) { bUp ? OnOptionsSelectionAddPreviousLine() : OnOptionsSelectionAddNextLine(); return TRUE; }
		if ((bAlt && !bCtrl && !bShift) || (bCtrl && bShift && !bAlt)) // Alt+Up/Down, legacy Ctrl+Shift+Up/Down
		{
			bUp ? OnOptionsMoveSelectedLineUp() : OnOptionsMoveSelectedLineDown();
			return TRUE;
		}
		break;
	}
	case VK_ESCAPE:
		if (!bCtrl && !bShift && !bAlt && (Sci(SCI_GETSELECTIONS) > 1 || Sci(SCI_SELECTIONISRECTANGLE))
			&& !Sci(SCI_AUTOCACTIVE) && !Sci(SCI_CALLTIPACTIVE))
		{
			// keep only the primary selection
			const int nMain = static_cast<int>(Sci(SCI_GETMAINSELECTION));
			const LRESULT caret = Sci(SCI_GETSELECTIONNCARET, nMain);
			const LRESULT anchor = Sci(SCI_GETSELECTIONNANCHOR, nMain);
			Sci(SCI_SETSELECTION, caret, anchor);
			return TRUE;
		}
		break;
	case VK_DELETE:
		if (!bCtrl && !bShift && !bAlt)
		{
			// native delete: every caret/selection, UTF-8 aware, virtual space aware
			Sci(SCI_CLEAR);
			return TRUE;
		}
		break;
	case VK_BACK:
		if (!bCtrl && !bShift && !bAlt && Sci(SCI_GETSELECTIONS) > 1)
		{
			return ProcessMultiCaretBackspace();
		}
		break;
	case VK_RETURN:
		if (!bCtrl && !bShift && !bAlt && Sci(SCI_GETSELECTIONS) > 1 && !Sci(SCI_SELECTIONISRECTANGLE) && !Sci(SCI_AUTOCACTIVE))
		{
			return ProcessMultiCaretEnter();
		}
		break;
	}
	return FALSE;
}

// Backspace with several empty carets: also remove the closing half of (), [], {}, "", ''.
BOOL CEditorView::ProcessMultiCaretBackspace()
{
	if (m_EditorCtrl.IsReadOnlyEditor() || Sci(SCI_SELECTIONISRECTANGLE) || !Sci(SCI_GETSELECTIONEMPTY)) return FALSE;
	EditorSelectionSnapshot snapshot = GetSelectionSnapshot();
	std::vector<int> pairs;
	for (const auto& range : snapshot)
	{
		const int c = range.caret;
		if (c <= 0 || range.caretVS) continue;
		const int prev = static_cast<int>(static_cast<unsigned char>(Sci(SCI_GETCHARAT, c - 1)));
		const int next = static_cast<int>(static_cast<unsigned char>(Sci(SCI_GETCHARAT, c)));
		if ((prev == '(' && next == ')') || (prev == '[' && next == ']') || (prev == '{' && next == '}') || (prev == '"' && next == '"') || (prev == '\'' && next == '\''))
		{
			pairs.push_back(c);
		}
	}
	if (pairs.empty()) return FALSE; // plain native backspace
	std::sort(pairs.begin(), pairs.end());
	pairs.erase(std::unique(pairs.begin(), pairs.end()), pairs.end());
	Sci(SCI_BEGINUNDOACTION);
	for (size_t i = pairs.size(); i-- > 0;)
	{
		Sci(SCI_DELETERANGE, pairs[i], 1); // after the caret: carets do not move
	}
	Sci(SCI_DELETEBACK);
	Sci(SCI_ENDUNDOACTION);
	return TRUE;
}

// Enter with several carets: one undo action, every new line gets the indentation of its previous line.
BOOL CEditorView::ProcessMultiCaretEnter()
{
	if (m_EditorCtrl.IsReadOnlyEditor()) return FALSE;
	Sci(SCI_BEGINUNDOACTION);
	Sci(SCI_NEWLINE);
	if (AppSettingMgr.m_bEnableProcessIndentationTab && !m_bEnableLargeFileEditMode)
	{
		EditorSelectionSnapshot snapshot = GetSelectionSnapshot();
		const int nMain = static_cast<int>(Sci(SCI_GETMAINSELECTION));
		std::string unit;
		if (Sci(SCI_GETUSETABS))
			unit = "\t";
		else
			unit.assign(static_cast<size_t>((std::max)(1, static_cast<int>(Sci(SCI_GETINDENT)))), ' ');
		const BOOL bPython = m_CurrentDocLanguage == VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_PYTHON;
		std::vector<std::pair<int, std::string>> inserts(snapshot.size());
		for (size_t i = 0; i < snapshot.size(); ++i)
		{
			const int c = snapshot[i].caret;
			const int line = static_cast<int>(Sci(SCI_LINEFROMPOSITION, c));
			std::string indent;
			if (line > 0 && c == static_cast<int>(Sci(SCI_POSITIONFROMLINE, line)))
			{
				const int prevStart = static_cast<int>(Sci(SCI_POSITIONFROMLINE, line - 1));
				const int prevEnd = static_cast<int>(Sci(SCI_GETLINEENDPOSITION, line - 1));
				const std::string prevLine = GetTextBytes(prevStart, prevEnd);
				const size_t nIndent = prevLine.find_first_not_of(" \t");
				indent = prevLine.substr(0, nIndent == std::string::npos ? prevLine.size() : nIndent);
				const size_t nLast = prevLine.find_last_not_of(" \t");
				if (nLast != std::string::npos)
				{
					const char last = prevLine[nLast];
					if (last == '{' || last == '(' || last == '[' || (bPython && last == ':')) indent += unit;
				}
			}
			inserts[i] = { c, indent };
		}
		std::vector<size_t> order(snapshot.size());
		for (size_t i = 0; i < order.size(); ++i) order[i] = i;
		std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return inserts[a].first < inserts[b].first; });
		for (size_t k = order.size(); k-- > 0;)
		{
			const auto& insert = inserts[order[k]];
			if (!insert.second.empty()) Sci(SCI_INSERTTEXT, insert.first, reinterpret_cast<LPARAM>(insert.second.c_str()));
		}
		int nCumulative = 0;
		for (size_t k = 0; k < order.size(); ++k)
		{
			const size_t i = order[k];
			nCumulative += static_cast<int>(inserts[i].second.size());
			snapshot[i].caret = snapshot[i].anchor = inserts[i].first + nCumulative;
			snapshot[i].caretVS = snapshot[i].anchorVS = 0;
		}
		SetSelectionsInPlace(snapshot, nMain);
	}
	Sci(SCI_ENDUNDOACTION);
	Sci(SCI_SCROLLCARET);
	return TRUE;
}

// SCN_CHARADDED with several carets: auto-close brackets, auto-close/over-type quotes at every caret.
void CEditorView::ProcessMultiCaretCharAdded(int ch)
{
	int closer = 0;
	if (!GetAutoClosingPair(ch, closer)) return; // language configuration, not inside comments/strings
	const BOOL bQuote = (closer == ch);
	if (bQuote && !AppUtils::IsLanguageSupportLexer(m_CurrentDocLanguage)) return; // no auto quotes in plain text
	if (m_EditorCtrl.IsReadOnlyEditor() || Sci(SCI_SELECTIONISRECTANGLE) || !Sci(SCI_GETSELECTIONEMPTY)) return;

	EditorSelectionSnapshot snapshot = GetSelectionSnapshot();
	const int nMain = static_cast<int>(Sci(SCI_GETMAINSELECTION));
	const int nLength = static_cast<int>(Sci(SCI_GETLENGTH));
	auto CharAt = [&](int pos) -> int { return (pos < 0 || pos >= nLength) ? 0 : static_cast<int>(static_cast<unsigned char>(Sci(SCI_GETCHARAT, pos))); };
	// operation per caret: +1 insert closer at caret, -1 over-type (delete the next quote)
	std::vector<std::pair<int, int>> ops;
	for (const auto& range : snapshot)
	{
		const int c = range.caret;
		if (CharAt(c - 1) != ch) continue;
		const int next = CharAt(c);
		const bool bNextFree = (c >= nLength || IsSpaceChar(next) || next == ')' || next == ']' || next == '}' || next == ',' || next == ';');
		if (bQuote)
		{
			const int before = CharAt(c - 2);
			if (next == ch && before != '\\') ops.emplace_back(c, -1);
			else if (bNextFree && !IsAsciiWordChar(before) && before != ch && before != '\\') ops.emplace_back(c, 1);
		}
		else if (bNextFree)
		{
			ops.emplace_back(c, 1);
		}
	}
	if (ops.empty()) return;
	std::sort(ops.begin(), ops.end());
	ops.erase(std::unique(ops.begin(), ops.end()), ops.end());
	const char closerText[2] = { static_cast<char>(closer), '\0' };
	OnUndoSelectionCommit(0, 0); // the typed character is its own undo step: give the closers their own cursor state
	Sci(SCI_BEGINUNDOACTION);
	for (size_t i = ops.size(); i-- > 0;)
	{
		if (ops[i].second > 0)
			Sci(SCI_INSERTTEXT, ops[i].first, reinterpret_cast<LPARAM>(closerText));
		else
			Sci(SCI_DELETERANGE, ops[i].first, 1);
	}
	// carets stay between the brackets / after the over-typed quote
	for (auto& range : snapshot)
	{
		int delta = 0;
		for (const auto& op : ops)
		{
			if (op.first < range.caret) delta += op.second;
			else break;
		}
		range.caret += delta;
		range.anchor = range.caret;
	}
	SetSelectionsInPlace(snapshot, nMain);
	Sci(SCI_ENDUNDOACTION);
}

//////////////////////////////////////////////////////////////////////////////////////////
// Clipboard with multiple selections

// Copy every selection in document order, one per line (VS Code). Carets only: their lines.
BOOL CEditorView::CopyMultipleSelectionsToClipboard(BOOL bCut)
{
	EditorSelectionSnapshot snapshot = GetSelectionSnapshot();
	if (snapshot.size() < 2 || Sci(SCI_SELECTIONISRECTANGLE)) return FALSE;
	std::sort(snapshot.begin(), snapshot.end(), [](const EditorSelectionRange& a, const EditorSelectionRange& b) { return a.Start() < b.Start(); });
	const std::string eol = GetDocumentEOL();
	const BOOL bAllEmpty = Sci(SCI_GETSELECTIONEMPTY) != 0;
	std::string text;
	std::vector<LineBlock> blocks;
	if (bAllEmpty)
	{
		blocks = GetLineBlocks(m_EditorCtrl, snapshot, false);
		for (const auto& block : blocks)
		{
			for (int line = block.first; line <= block.last; ++line)
			{
				text += GetTextBytes(static_cast<int>(Sci(SCI_POSITIONFROMLINE, line)), static_cast<int>(Sci(SCI_GETLINEENDPOSITION, line)));
				text += eol;
			}
		}
	}
	else
	{
		bool bFirst = true;
		for (const auto& range : snapshot)
		{
			if (range.Start() == range.End()) continue;
			if (!bFirst) text += eol;
			text += GetTextBytes(range.Start(), range.End());
			bFirst = false;
		}
	}
	AppSettingMgr.m_MultipleClipboardBuffer.clear();
	PushTextToClipBoard(FromUtf8(text));
	if (!bCut || m_EditorCtrl.IsReadOnlyEditor()) return TRUE;

	Sci(SCI_BEGINUNDOACTION);
	if (bAllEmpty)
	{
		const int nLastLine = static_cast<int>(Sci(SCI_GETLINECOUNT)) - 1;
		for (size_t b = blocks.size(); b-- > 0;)
		{
			int start = static_cast<int>(Sci(SCI_POSITIONFROMLINE, blocks[b].first));
			int end = (blocks[b].last < nLastLine) ? static_cast<int>(Sci(SCI_POSITIONFROMLINE, blocks[b].last + 1)) : static_cast<int>(Sci(SCI_GETLENGTH));
			if (blocks[b].last >= nLastLine && blocks[b].first > 0)
			{
				start = static_cast<int>(Sci(SCI_GETLINEENDPOSITION, blocks[b].first - 1)); // remove the EOL before the last line
			}
			Sci(SCI_DELETERANGE, start, end - start);
		}
	}
	else
	{
		// Scintilla moves the other selections automatically; deleting a selection collapses it
		for (size_t i = snapshot.size(); i-- > 0;)
		{
			const int length = snapshot[i].End() - snapshot[i].Start();
			if (length > 0) Sci(SCI_DELETERANGE, snapshot[i].Start(), length);
		}
	}
	Sci(SCI_ENDUNDOACTION);
	return TRUE;
}

// Paste N clipboard lines into N cursors (document order). Returns FALSE to use the native paste
// (the whole clipboard at every cursor), e.g. when the line count differs from the cursor count.
BOOL CEditorView::PasteDistributedToCursors()
{
	if (!AppSettingMgr.m_bMultiCursorPasteSpread || m_EditorCtrl.IsReadOnlyEditor()) return FALSE;
	if (Sci(SCI_SELECTIONISRECTANGLE)) return FALSE;
	static const UINT cfColumnSelect = ::RegisterClipboardFormat(_T("MSDEVColumnSelect"));
	if (::IsClipboardFormatAvailable(cfColumnSelect)) return FALSE; // rectangular clipboard data: native block paste
	EditorSelectionSnapshot snapshot = GetSelectionSnapshot();
	if (snapshot.size() < 2) return FALSE;
	const CString strClipboard = GetClipboardPlainText();
	if (strClipboard.IsEmpty()) return FALSE;

	std::vector<std::string> pieces;
	{
		const std::string text = ToUtf8(strClipboard);
		size_t start = 0;
		for (size_t i = 0; i < text.size(); ++i)
		{
			if (text[i] == '\r' || text[i] == '\n')
			{
				pieces.push_back(text.substr(start, i - start));
				if (text[i] == '\r' && i + 1 < text.size() && text[i + 1] == '\n') ++i;
				start = i + 1;
			}
		}
		pieces.push_back(text.substr(start));
		if (pieces.size() > 1 && pieces.back().empty()) pieces.pop_back();
	}
	if (pieces.size() != snapshot.size()) return FALSE;

	const int nMain = static_cast<int>(Sci(SCI_GETMAINSELECTION));
	std::vector<size_t> order(snapshot.size());
	for (size_t i = 0; i < order.size(); ++i) order[i] = i;
	std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return snapshot[a].Start() < snapshot[b].Start(); });

	ScintillaTargetGuard targetGuard(m_EditorCtrl);
	Sci(SCI_BEGINUNDOACTION);
	for (size_t k = order.size(); k-- > 0;)
	{
		const EditorSelectionRange& range = snapshot[order[k]];
		ReplaceRange(m_EditorCtrl, range.Start(), range.End(), pieces[k]);
	}
	int nCumulative = 0;
	EditorSelectionSnapshot result(snapshot.size());
	for (size_t k = 0; k < order.size(); ++k)
	{
		const EditorSelectionRange& range = snapshot[order[k]];
		const int nNew = range.Start() + nCumulative + static_cast<int>(pieces[k].size());
		nCumulative += static_cast<int>(pieces[k].size()) - (range.End() - range.Start());
		result[order[k]].caret = result[order[k]].anchor = nNew;
	}
	SetSelectionsInPlace(result, nMain);
	Sci(SCI_ENDUNDOACTION);
	Sci(SCI_SCROLLCARET);
	return TRUE;
}

//////////////////////////////////////////////////////////////////////////////////////////
// Status bar and menu states

CString CEditorView::GetSelectionStatusText()
{
	const int nSelections = static_cast<int>(Sci(SCI_GETSELECTIONS));
	const int nMain = static_cast<int>(Sci(SCI_GETMAINSELECTION));
	const int nCaret = static_cast<int>(Sci(SCI_GETSELECTIONNCARET, nMain));
	const int nLine = static_cast<int>(Sci(SCI_LINEFROMPOSITION, nCaret)) + 1;
	const int nColumn = static_cast<int>(Sci(SCI_GETCOLUMN, nCaret)) + static_cast<int>(Sci(SCI_GETSELECTIONNCARETVIRTUALSPACE, nMain)) + 1;
	CString strCaret;
	strCaret = Loc::F("editor.ln_col", L"Ln {1}, Col {2}", nLine, nColumn);

	// count characters (not bytes); very large selections are reported in bytes to stay responsive
	const int MAX_COUNT_BYTES = 32 * 1024 * 1024;
	long long nChars = 0;
	int nCountedBytes = 0;
	BOOL bApproximate = FALSE;
	for (int i = 0; i < nSelections; ++i)
	{
		const int s = static_cast<int>(Sci(SCI_GETSELECTIONNSTART, i));
		const int e = static_cast<int>(Sci(SCI_GETSELECTIONNEND, i));
		if (e <= s) continue;
		if (nCountedBytes + (e - s) > MAX_COUNT_BYTES)
		{
			nChars += e - s;
			bApproximate = TRUE;
		}
		else
		{
			nChars += Sci(SCI_COUNTCHARACTERS, s, e);
			nCountedBytes += e - s;
		}
	}

	CString strInfo;
	if (Sci(SCI_SELECTIONISRECTANGLE))
	{
		strInfo = Loc::F("editor.column_selection_lines_characters", L"{1} | Column Selection: {2} lines, {3} characters", strCaret.GetString(), nSelections, nChars);
	}
	else if (nSelections == 1)
	{
		if (nChars == 0)
		{
			strInfo = Loc::F("editor.pos", L"{1} | Pos {2}", strCaret.GetString(), nCaret);
		}
		else
		{
			const int s = static_cast<int>(Sci(SCI_GETSELECTIONNSTART, 0));
			const int e = static_cast<int>(Sci(SCI_GETSELECTIONNEND, 0));
			const int nLines = static_cast<int>(Sci(SCI_LINEFROMPOSITION, e) - Sci(SCI_LINEFROMPOSITION, s)) + 1;
			if (nLines > 1)
				strInfo = Loc::F("editor.characters_lines_selected", L"{1} | {2} characters, {3} lines selected", strCaret.GetString(), nChars, nLines);
			else
				strInfo = Loc::F("editor.characters_selected", L"{1} | {2} characters selected", strCaret.GetString(), nChars);
		}
	}
	else if (nChars == 0)
	{
		strInfo = Loc::F("editor.cursors", L"{1} | {2} cursors", strCaret.GetString(), nSelections);
	}
	else
	{
		strInfo = Loc::F("editor.selections_characters_selected", L"{1} | {2} selections, {3} characters selected", strCaret.GetString(), nSelections, nChars);
	}
	if (bApproximate) strInfo += _T(" ~");
	return strInfo;
}

void CEditorView::OnUpdateSelectionReadCommand(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(m_EditorCtrl.GetSafeHwnd() != NULL);
}

void CEditorView::OnUpdateSelectionEditCommand(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(!m_EditorCtrl.IsReadOnlyEditor());
}

void CEditorView::OnUpdateSelectionMultiCursorCommand(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(AppSettingMgr.m_bEnableMultipleCursor);
}

void CEditorView::OnUpdateSelectionShrink(CCmdUI* pCmdUI)
{
	BOOL bEnable = !m_SmartSelectHistory.empty() && m_nSmartSelectDocVersion == m_nDocModificationCounter;
	if (bEnable)
	{
		const int nSelections = static_cast<int>(Sci(SCI_GETSELECTIONS));
		bEnable = nSelections == static_cast<int>(m_SmartSelectLastApplied.size())
			&& Sci(SCI_GETSELECTIONNCARET, 0) == m_SmartSelectLastApplied[0].caret
			&& Sci(SCI_GETSELECTIONNANCHOR, 0) == m_SmartSelectLastApplied[0].anchor;
	}
	pCmdUI->Enable(bEnable);
}

void CEditorView::OnUpdateSelectionMoveLineUp(CCmdUI* pCmdUI)
{
	if (m_EditorCtrl.IsReadOnlyEditor()) { pCmdUI->Enable(FALSE); return; }
	const int nSelections = static_cast<int>(Sci(SCI_GETSELECTIONS));
	BOOL bEnable = TRUE;
	if (nSelections <= 1000) // cheap enough for idle-time updates
	{
		int nMinLine = INT_MAX;
		for (int i = 0; i < nSelections; ++i)
			nMinLine = (std::min)(nMinLine, static_cast<int>(Sci(SCI_LINEFROMPOSITION, Sci(SCI_GETSELECTIONNSTART, i))));
		bEnable = nMinLine > 0;
	}
	pCmdUI->Enable(bEnable);
}

void CEditorView::OnUpdateSelectionMoveLineDown(CCmdUI* pCmdUI)
{
	if (m_EditorCtrl.IsReadOnlyEditor()) { pCmdUI->Enable(FALSE); return; }
	const int nSelections = static_cast<int>(Sci(SCI_GETSELECTIONS));
	BOOL bEnable = TRUE;
	if (nSelections <= 1000)
	{
		const EditorSelectionSnapshot snapshot = GetSelectionSnapshot();
		const std::vector<LineBlock> blocks = GetLineBlocks(m_EditorCtrl, snapshot, true);
		bEnable = !blocks.empty() && blocks.back().last < static_cast<int>(Sci(SCI_GETLINECOUNT)) - 1;
	}
	pCmdUI->Enable(bEnable);
}

void CEditorView::OnUpdateSelectionCtrlClickMultiCursor(CCmdUI* pCmdUI)
{
	pCmdUI->SetText(AppSettingMgr.m_bMultiCursorCtrlClick
		? Loc::T("editor.switch_to_alt_click_for_multi_cursor", L"Switch to Alt+Click for Multi-Cursor")
		: Loc::T("editor.switch_to_ctrl_click_for_multi_cursor", L"Switch to Ctrl+Click for Multi-Cursor"));
	pCmdUI->Enable(AppSettingMgr.m_bEnableMultipleCursor);
}

void CEditorView::OnUpdateSelectionColumnMode(CCmdUI* pCmdUI)
{
	pCmdUI->SetCheck(AppSettingMgr.m_bColumnSelectionMode ? 1 : 0);
	pCmdUI->Enable(TRUE);
}

//////////////////////////////////////////////////////////////////////////////////////////
// Undo / redo keep every cursor of a multi-selection edit.
// Scintilla 5.0 has no selection undo history: after SCI_UNDO/SCI_REDO it leaves one caret.
// Before the first change of an edit made with several selections, the selections are saved and
// a container action (SCI_ADDUNDOACTION) is recorded inside the same undo step. When undo/redo
// reaches that action Scintilla notifies SC_MOD_CONTAINER with the token; once the undo/redo is
// finished the "before" (undo) or "after" (redo) selections are applied again.

void CEditorView::CaptureUndoSelectionState(EditorUndoSelectionState& state)
{
	state.bRectangular = Sci(SCI_SELECTIONISRECTANGLE) != 0;
	state.nMain = static_cast<int>(Sci(SCI_GETMAINSELECTION));
	if (state.bRectangular)
	{
		state.selections.clear();
		state.rectangular.anchor = static_cast<int>(Sci(SCI_GETRECTANGULARSELECTIONANCHOR));
		state.rectangular.caret = static_cast<int>(Sci(SCI_GETRECTANGULARSELECTIONCARET));
		state.rectangular.anchorVS = static_cast<int>(Sci(SCI_GETRECTANGULARSELECTIONANCHORVIRTUALSPACE));
		state.rectangular.caretVS = static_cast<int>(Sci(SCI_GETRECTANGULARSELECTIONCARETVIRTUALSPACE));
	}
	else
	{
		state.selections = GetSelectionSnapshot();
	}
}

void CEditorView::RestoreUndoSelectionState(const EditorUndoSelectionState& state)
{
	const int nLength = static_cast<int>(Sci(SCI_GETLENGTH));
	auto IsValid = [nLength](const EditorSelectionRange& range)
	{
		return range.caret >= 0 && range.anchor >= 0 && range.caret <= nLength && range.anchor <= nLength;
	};
	if (state.bRectangular)
	{
		if (!IsValid(state.rectangular)) return;
		Sci(SCI_SETRECTANGULARSELECTIONANCHOR, state.rectangular.anchor);
		Sci(SCI_SETRECTANGULARSELECTIONANCHORVIRTUALSPACE, state.rectangular.anchorVS);
		Sci(SCI_SETRECTANGULARSELECTIONCARET, state.rectangular.caret);
		Sci(SCI_SETRECTANGULARSELECTIONCARETVIRTUALSPACE, state.rectangular.caretVS);
	}
	else
	{
		if (state.selections.empty()) return;
		for (const auto& range : state.selections)
		{
			if (!IsValid(range)) return; // document changed in an unexpected way: keep Scintilla's caret
		}
		ApplySelectionSnapshot(state.selections, state.nMain);
	}
	Sci(SCI_SCROLLCARET);
}

void CEditorView::OnUndoSelectionBeforeModify(int nModificationType)
{
	if (nModificationType & (SC_PERFORMED_UNDO | SC_PERFORMED_REDO)) return;
	if (m_nUndoSelectionOpenToken >= 0) return; // already saved for this edit (one entry per edit, not per caret)
	if (!Sci(SCI_GETUNDOCOLLECTION)) return;
	if (Sci(SCI_GETSELECTIONS) < 2 && !Sci(SCI_SELECTIONISRECTANGLE)) return; // single caret: native behavior

	EditorUndoSelectionEntry entry;
	CaptureUndoSelectionState(entry.before);
	const int nToken = m_nUndoSelectionNextToken;
	m_nUndoSelectionNextToken = (m_nUndoSelectionNextToken == INT_MAX) ? 0x40000000 : m_nUndoSelectionNextToken + 1;
	m_nUndoSelectionStoredRanges += entry.before.selections.size() + 1;
	m_UndoSelections[nToken] = std::move(entry);
	Sci(SCI_ADDUNDOACTION, nToken, UNDO_MAY_COALESCE); // same undo step as the edit (typing still coalesces)
	m_nUndoSelectionOpenToken = nToken;
	PostMessage(UMW_UNDO_SELECTION_COMMIT); // runs after the whole edit (all carets) is done

	// bounded memory: forget the oldest entries (their undo restores a single caret again)
	const size_t MAX_STORED_RANGES = 2 * 1000 * 1000;
	while (m_nUndoSelectionStoredRanges > MAX_STORED_RANGES && m_UndoSelections.size() > 1)
	{
		auto it = m_UndoSelections.begin();
		if (it->first == nToken) break;
		const size_t nRanges = it->second.before.selections.size() + it->second.after.selections.size() + 2;
		m_nUndoSelectionStoredRanges -= (std::min)(nRanges, m_nUndoSelectionStoredRanges);
		m_UndoSelections.erase(it);
	}
}

LRESULT CEditorView::OnUndoSelectionCommit(WPARAM, LPARAM)
{
	if (m_nUndoSelectionOpenToken < 0) return 0;
	auto it = m_UndoSelections.find(m_nUndoSelectionOpenToken);
	m_nUndoSelectionOpenToken = -1;
	if (it != m_UndoSelections.end())
	{
		CaptureUndoSelectionState(it->second.after);
		it->second.bHasAfter = true;
		m_nUndoSelectionStoredRanges += it->second.after.selections.size() + 1;
	}
	return 0;
}

void CEditorView::OnUndoSelectionContainerAction(int nModificationType, int nToken)
{
	if (!(nModificationType & (SC_PERFORMED_UNDO | SC_PERFORMED_REDO))) return;
	if (m_UndoSelections.find(nToken) == m_UndoSelections.end()) return; // other container actions (replace all...)
	m_nUndoSelectionOpenToken = -1;
	// undo walks the step backwards (last notified = oldest edit), redo forwards (last = newest edit)
	m_nUndoSelectionRestoreToken = nToken;
	m_bUndoSelectionRestoreUndo = (nModificationType & SC_PERFORMED_UNDO) != 0;
	// Scintilla sets a single caret when SCI_UNDO/SCI_REDO returns: restore afterwards.
	// OnOptionsEditUndo/Redo do it synchronously, the posted message covers other undo paths.
	PostMessage(UMW_UNDO_SELECTION_RESTORE);
}

void CEditorView::ApplyPendingUndoSelection()
{
	if (m_nUndoSelectionRestoreToken < 0) return;
	auto it = m_UndoSelections.find(m_nUndoSelectionRestoreToken);
	m_nUndoSelectionRestoreToken = -1;
	if (it == m_UndoSelections.end()) return;
	if (m_bUndoSelectionRestoreUndo)
		RestoreUndoSelectionState(it->second.before);
	else if (it->second.bHasAfter)
		RestoreUndoSelectionState(it->second.after);
}

LRESULT CEditorView::OnUndoSelectionRestore(WPARAM, LPARAM)
{
	ApplyPendingUndoSelection();
	return 0;
}
