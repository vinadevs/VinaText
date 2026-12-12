/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// no precompiled header: tests/textdiff builds this file alone
#include <windows.h>
#include "TextDiff.h"

#include <algorithm>
#include <cstring>
#include <unordered_map>

#undef min
#undef max

namespace TextDiff
{
	// ============================================================================================ text

	Text::Text(std::string utf8) : m_text(std::move(utf8))
	{
		const size_t n = m_text.size();
		const char* p = m_text.data();
		size_t start = 0;
		// a rough reserve: one line per 40 bytes
		m_starts.reserve(n / 40 + 1);
		m_ends.reserve(n / 40 + 1);
		for (size_t i = 0; i < n; ++i)
		{
			const char c = p[i];
			if (c != '\n' && c != '\r') continue;
			m_starts.push_back(start);
			m_ends.push_back(i);
			if (c == '\r' && i + 1 < n && p[i + 1] == '\n') { ++i; ++m_crlf; }
			else if (c == '\r') ++m_cr;
			else ++m_lf;
			start = i + 1;
		}
		if (start < n)
		{
			m_starts.push_back(start);
			m_ends.push_back(n);
		}
	}

	Span Text::LineEnding(size_t i) const
	{
		const size_t end = m_ends[i];
		const size_t next = i + 1 < m_starts.size() ? m_starts[i + 1] : m_text.size();
		return { m_text.data() + end, next - end };
	}

	// ======================================================================================== helpers

	namespace
	{
		inline bool IsSpace(unsigned char c) { return c == ' ' || c == '\t' || c == '\f' || c == '\v'; }

		struct Clock
		{
			LARGE_INTEGER f, t0;
			Clock() { ::QueryPerformanceFrequency(&f); ::QueryPerformanceCounter(&t0); }
			double Ms() const { LARGE_INTEGER t; ::QueryPerformanceCounter(&t); return (t.QuadPart - t0.QuadPart) * 1000.0 / f.QuadPart; }
		};

		uint64_t Hash(const char* p, size_t n)
		{
			// FNV-1a, 64 bits; equal hashes are always confirmed by comparing the bytes
			uint64_t h = 1469598103934665603ull;
			for (size_t i = 0; i < n; ++i) { h ^= static_cast<unsigned char>(p[i]); h *= 1099511628211ull; }
			return h;
		}

		struct Key
		{
			const char* p;
			size_t n;
			uint64_t h;
		};
		struct KeyHash { size_t operator()(const Key& k) const { return static_cast<size_t>(k.h); } };
		struct KeyEq { bool operator()(const Key& x, const Key& y) const { return x.n == y.n && (x.n == 0 || memcmp(x.p, y.p, x.n) == 0); } };

		// lower case of UTF-8 text (Unicode simple case mapping of Windows); invalid UTF-8: ASCII letters only
		void FoldCase(std::string& s)
		{
			bool ascii = true;
			for (char& c : s)
			{
				if (static_cast<unsigned char>(c) >= 0x80) ascii = false;
				else if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
			}
			if (ascii || s.size() > 0x7FFFFFF) return;
			const int nw = ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), static_cast<int>(s.size()), nullptr, 0);
			if (nw <= 0) return;
			std::wstring w(static_cast<size_t>(nw), L'\0');
			::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), static_cast<int>(s.size()), &w[0], nw);
			::LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_LOWERCASE, w.data(), nw, &w[0], nw, nullptr, nullptr, 0);
			const int nb = ::WideCharToMultiByte(CP_UTF8, 0, w.data(), nw, nullptr, 0, nullptr, nullptr);
			if (nb <= 0) return;
			s.resize(static_cast<size_t>(nb));
			::WideCharToMultiByte(CP_UTF8, 0, w.data(), nw, &s[0], nb, nullptr, nullptr);
		}

		// ------------------------------------------------------------------- longest common subsequence
		// Linear space Myers ("An O(ND) Difference Algorithm", middle snake), with a work limit. Marks the elements
		// that are not in the common subsequence. Regions are kept on an explicit stack (no deep recursion).
		class Lcs
		{
		public:
			Lcs(const uint32_t* a, const uint32_t* b, uint8_t* changedA, uint8_t* changedB, const std::atomic<bool>* cancel)
				: A(a), B(b), chA(changedA), chB(changedB), m_cancel(cancel) {}

			// false: the work limit was reached; the regions not finished are marked as changed (simplifiedLines)
			bool Run(int a0, int a1, int b0, int b1, size_t budget)
			{
				m_budget = budget;
				m_steps = 0;
				std::vector<Region> stack;
				stack.push_back({ a0, a1, b0, b1 });
				bool complete = true;
				while (!stack.empty())
				{
					Region r = stack.back();
					stack.pop_back();
					while (r.a0 < r.a1 && r.b0 < r.b1 && A[r.a0] == B[r.b0]) { ++r.a0; ++r.b0; }
					while (r.a0 < r.a1 && r.b0 < r.b1 && A[r.a1 - 1] == B[r.b1 - 1]) { --r.a1; --r.b1; }
					if (r.a0 == r.a1 || r.b0 == r.b1)
					{
						MarkAll(r);
						continue;
					}
					Snake s;
					if (!complete || !MiddleSnake(r, s))
					{
						// over the limit (or cancelled): this region and the others left are shown as replaced
						complete = false;
						simplifiedLines += static_cast<size_t>(r.a1 - r.a0 + r.b1 - r.b0);
						MarkAll(r);
						continue;
					}
					const Region first = { r.a0, s.x0, r.b0, s.y0 };
					const Region second = { s.x1, r.a1, s.y1, r.b1 };
					if ((first.a0 == r.a0 && first.a1 == r.a1 && first.b0 == r.b0 && first.b1 == r.b1) ||
						(second.a0 == r.a0 && second.a1 == r.a1 && second.b0 == r.b0 && second.b1 == r.b1))
					{
						MarkAll(r);   // no progress: cannot happen with a correct snake, but never loop
						continue;
					}
					stack.push_back(second);
					stack.push_back(first);
				}
				return complete;
			}

			size_t simplifiedLines = 0;
			bool cancelled = false;

		private:
			struct Region { int a0, a1, b0, b1; };
			struct Snake { int x0, y0, x1, y1; };

			void MarkAll(const Region& r)
			{
				for (int i = r.a0; i < r.a1; ++i) chA[i] = 1;
				for (int j = r.b0; j < r.b1; ++j) chB[j] = 1;
			}

			bool Charge(size_t n)
			{
				m_steps += n;
				if ((m_steps & 0xFFF) < n && m_cancel && m_cancel->load(std::memory_order_relaxed)) { cancelled = true; return false; }
				return m_steps <= m_budget;
			}

			bool MiddleSnake(const Region& r, Snake& s)
			{
				const int N = r.a1 - r.a0, M = r.b1 - r.b0, delta = N - M;
				const bool odd = (delta & 1) != 0;
				const int maxD = (N + M + 1) / 2;
				const int off = maxD + 1;
				const size_t need = static_cast<size_t>(2 * off + 2);
				if (vf.size() < need) { vf.resize(need); vb.resize(need); }
				vf[off + 1] = 0;
				vb[off + 1] = 0;
				for (int d = 0; d <= maxD; ++d)
				{
					for (int k = -d; k <= d; k += 2)
					{
						int x = (k == -d || (k != d && vf[off + k - 1] < vf[off + k + 1])) ? vf[off + k + 1] : vf[off + k - 1] + 1;
						int y = x - k;
						const int x0 = x, y0 = y;
						while (x < N && y < M && A[r.a0 + x] == B[r.b0 + y]) { ++x; ++y; }
						vf[off + k] = x;
						if (odd)
						{
							const int kb = delta - k;
							if (kb >= -(d - 1) && kb <= d - 1 && vf[off + k] + vb[off + kb] >= N)
							{
								s = { r.a0 + x0, r.b0 + y0, r.a0 + x, r.b0 + y };
								return true;
							}
						}
						if (!Charge(1 + static_cast<size_t>(x - x0))) return false;
					}
					for (int kb = -d; kb <= d; kb += 2)
					{
						int u = (kb == -d || (kb != d && vb[off + kb - 1] < vb[off + kb + 1])) ? vb[off + kb + 1] : vb[off + kb - 1] + 1;
						int v = u - kb;
						const int u0 = u, v0 = v;
						while (u < N && v < M && A[r.a1 - 1 - u] == B[r.b1 - 1 - v]) { ++u; ++v; }
						vb[off + kb] = u;
						if (!odd)
						{
							const int k = delta - kb;
							if (k >= -d && k <= d && vf[off + k] + vb[off + kb] >= N)
							{
								s = { r.a1 - u, r.b1 - v, r.a1 - u0, r.b1 - v0 };
								return true;
							}
						}
						if (!Charge(1 + static_cast<size_t>(u - u0))) return false;
					}
				}
				return false;
			}

			const uint32_t* A;
			const uint32_t* B;
			uint8_t* chA;
			uint8_t* chB;
			const std::atomic<bool>* m_cancel;
			std::vector<int> vf, vb;
			size_t m_budget = 0, m_steps = 0;
		};

		// ------------------------------------------------------------------- patience anchoring
		// Lines that occur once in each side of a region and keep their order (longest increasing subsequence)
		// are matched first; the regions between them are compared with Myers. Repeated lines ("}", blank lines)
		// then no longer pull unrelated blocks together, and large files split into small regions.
		class Aligner
		{
		public:
			Aligner(const std::vector<uint32_t>& a, const std::vector<uint32_t>& b, uint32_t ids, std::vector<uint8_t>& changedA, std::vector<uint8_t>& changedB,
				const Limits& limits, Algorithm algorithm, const std::atomic<bool>* cancel)
				: A(a), B(b), chA(changedA), chB(changedB), m_limits(limits), m_algorithm(algorithm), m_cancel(cancel),
				  m_cntA(ids, 0), m_cntB(ids, 0), m_posA(ids, 0), m_posB(ids, 0) {}

			void Run()
			{
				std::vector<Region> stack;
				stack.push_back({ 0, static_cast<int>(A.size()), 0, static_cast<int>(B.size()) });
				while (!stack.empty() && !cancelled)
				{
					Region r = stack.back();
					stack.pop_back();
					while (r.a0 < r.a1 && r.b0 < r.b1 && A[r.a0] == B[r.b0]) { ++r.a0; ++r.b0; }
					while (r.a0 < r.a1 && r.b0 < r.b1 && A[r.a1 - 1] == B[r.b1 - 1]) { --r.a1; --r.b1; }
					if (r.a0 == r.a1 || r.b0 == r.b1)
					{
						for (int i = r.a0; i < r.a1; ++i) chA[i] = 1;
						for (int j = r.b0; j < r.b1; ++j) chB[j] = 1;
						continue;
					}
					if (m_cancel && m_cancel->load(std::memory_order_relaxed)) { cancelled = true; break; }
					std::vector<std::pair<int, int>> anchors;
					if (m_algorithm == Algorithm::Patience) Anchors(r, anchors);
					if (anchors.empty())
					{
						Myers(r);
						continue;
					}
					// the regions between the anchors, last first (the stack pops them in order)
					int pa = r.a1, pb = r.b1;
					for (size_t i = anchors.size(); i-- > 0;)
					{
						stack.push_back({ anchors[i].first + 1, pa, anchors[i].second + 1, pb });
						pa = anchors[i].first;
						pb = anchors[i].second;
					}
					stack.push_back({ r.a0, pa, r.b0, pb });
				}
			}

			size_t simplifiedRegions = 0, simplifiedLines = 0;
			bool cancelled = false;

		private:
			struct Region { int a0, a1, b0, b1; };

			void Myers(const Region& r)
			{
				// a line that does not occur on the other side cannot be matched: it is changed, and Myers works only on
				// the others (as GNU diff does). The result stays minimal; completely different texts cost nothing.
				for (int i = r.a0; i < r.a1; ++i) m_cntA[A[i]] = 1;
				for (int j = r.b0; j < r.b1; ++j) m_cntB[B[j]] = 1;
				std::vector<uint32_t> ca, cb;
				std::vector<int> mapA, mapB;
				for (int i = r.a0; i < r.a1; ++i) { if (m_cntB[A[i]]) { ca.push_back(A[i]); mapA.push_back(i); } else chA[i] = 1; }
				for (int j = r.b0; j < r.b1; ++j) { if (m_cntA[B[j]]) { cb.push_back(B[j]); mapB.push_back(j); } else chB[j] = 1; }
				for (int i = r.a0; i < r.a1; ++i) m_cntA[A[i]] = 0;
				for (int j = r.b0; j < r.b1; ++j) m_cntB[B[j]] = 0;
				std::vector<uint8_t> markA(ca.size() + 1, 0), markB(cb.size() + 1, 0);
				Lcs lcs(ca.data(), cb.data(), markA.data(), markB.data(), m_cancel);
				const size_t lines = ca.size() + cb.size();
				const size_t budget = (std::max)(m_limits.minCost, m_limits.costPerLine * lines);
				if (!lcs.Run(0, static_cast<int>(ca.size()), 0, static_cast<int>(cb.size()), budget))
				{
					if (lcs.cancelled) { cancelled = true; return; }
					++simplifiedRegions;
					simplifiedLines += lcs.simplifiedLines;
				}
				for (size_t i = 0; i < ca.size(); ++i) if (markA[i]) chA[mapA[i]] = 1;
				for (size_t j = 0; j < cb.size(); ++j) if (markB[j]) chB[mapB[j]] = 1;
			}

			void Anchors(const Region& r, std::vector<std::pair<int, int>>& out)
			{
				for (int i = r.a0; i < r.a1; ++i) { const uint32_t id = A[i]; if (m_cntA[id] < 2) ++m_cntA[id]; m_posA[id] = static_cast<uint32_t>(i); }
				for (int j = r.b0; j < r.b1; ++j) { const uint32_t id = B[j]; if (m_cntB[id] < 2) ++m_cntB[id]; m_posB[id] = static_cast<uint32_t>(j); }
				std::vector<std::pair<int, int>> unique;   // (position in A, position in B), in A order
				for (int i = r.a0; i < r.a1; ++i)
				{
					const uint32_t id = A[i];
					if (m_cntA[id] == 1 && m_cntB[id] == 1) unique.push_back({ i, static_cast<int>(m_posB[id]) });
				}
				for (int i = r.a0; i < r.a1; ++i) m_cntA[A[i]] = 0;
				for (int j = r.b0; j < r.b1; ++j) m_cntB[B[j]] = 0;
				if (unique.empty()) return;
				// longest increasing subsequence of the B positions (patience sorting)
				std::vector<int> tails;                       // index in unique of the smallest tail of each length
				std::vector<int> prev(unique.size(), -1);
				for (size_t i = 0; i < unique.size(); ++i)
				{
					const int value = unique[i].second;
					size_t lo = 0, hi = tails.size();
					while (lo < hi)
					{
						const size_t mid = (lo + hi) / 2;
						if (unique[static_cast<size_t>(tails[mid])].second < value) lo = mid + 1; else hi = mid;
					}
					if (lo > 0) prev[i] = tails[lo - 1];
					if (lo == tails.size()) tails.push_back(static_cast<int>(i)); else tails[lo] = static_cast<int>(i);
				}
				for (int i = tails.empty() ? -1 : tails.back(); i >= 0; i = prev[static_cast<size_t>(i)]) out.push_back(unique[static_cast<size_t>(i)]);
				std::reverse(out.begin(), out.end());
			}

			const std::vector<uint32_t>& A;
			const std::vector<uint32_t>& B;
			std::vector<uint8_t>& chA;
			std::vector<uint8_t>& chB;
			const Limits& m_limits;
			Algorithm m_algorithm;
			const std::atomic<bool>* m_cancel;
			std::vector<uint8_t> m_cntA, m_cntB;
			std::vector<uint32_t> m_posA, m_posB;
		};

		// ------------------------------------------------------------------- inline tokens
		// A token is a grapheme cluster (approximation: a code point and the combining marks, joiners, variation
		// selectors and emoji modifiers that follow it), or in word mode a run of letters and digits. CJK
		// characters are tokens of their own. Invalid UTF-8 bytes are single tokens.

		uint32_t Decode(const unsigned char* p, size_t n, size_t& len)
		{
			const unsigned char c = p[0];
			len = 1;
			if (c < 0x80) return c;
			int extra;
			uint32_t cp;
			if ((c & 0xE0) == 0xC0) { extra = 1; cp = c & 0x1F; }
			else if ((c & 0xF0) == 0xE0) { extra = 2; cp = c & 0x0F; }
			else if ((c & 0xF8) == 0xF0) { extra = 3; cp = c & 0x07; }
			else return NONE;
			if (n < static_cast<size_t>(extra) + 1) return NONE;
			for (int i = 1; i <= extra; ++i)
			{
				if ((p[i] & 0xC0) != 0x80) return NONE;
				cp = (cp << 6) | (p[i] & 0x3F);
			}
			if ((extra == 1 && cp < 0x80) || (extra == 2 && cp < 0x800) || (extra == 3 && (cp < 0x10000 || cp > 0x10FFFF)) || (cp >= 0xD800 && cp <= 0xDFFF)) return NONE;
			len = static_cast<size_t>(extra) + 1;
			return cp;
		}

		bool IsExtend(uint32_t cp)
		{
			if (cp == 0x200D || cp == 0x200C) return true;                           // joiners
			if ((cp >= 0xFE00 && cp <= 0xFE0F) || (cp >= 0xE0100 && cp <= 0xE01EF)) return true;   // variation selectors
			if (cp >= 0x1F3FB && cp <= 0x1F3FF) return true;                          // emoji skin tones
			if (cp >= 0xE0020 && cp <= 0xE007F) return true;                          // emoji tags
			if (cp >= 0x1160 && cp <= 0x11FF) return true;                            // Hangul jamo vowels and finals
			if (cp < 0x300 || cp > 0xFFFF) return false;
			if ((cp >= 0x0300 && cp <= 0x036F) || (cp >= 0x1AB0 && cp <= 0x1AFF) || (cp >= 0x1DC0 && cp <= 0x1DFF) || (cp >= 0x20D0 && cp <= 0x20FF) || (cp >= 0xFE20 && cp <= 0xFE2F)) return true;
			const wchar_t w = static_cast<wchar_t>(cp);
			WORD type = 0;
			if (::GetStringTypeW(CT_CTYPE3, &w, 1, &type) && (type & C3_NONSPACING)) return true;
			// spacing marks of Indic and South East Asian scripts (vowel signs)
			WORD type1 = 0;
			if (cp >= 0x0900 && cp <= 0x0DFF && ::GetStringTypeW(CT_CTYPE1, &w, 1, &type1) && !(type1 & (C1_ALPHA | C1_DIGIT | C1_PUNCT | C1_SPACE))) return true;
			return false;
		}

		bool IsRegionalIndicator(uint32_t cp) { return cp >= 0x1F1E6 && cp <= 0x1F1FF; }

		bool IsCjk(uint32_t cp)
		{
			return (cp >= 0x2E80 && cp <= 0x9FFF) || (cp >= 0xF900 && cp <= 0xFAFF) || (cp >= 0xFF00 && cp <= 0xFFEF) || (cp >= 0x20000 && cp <= 0x3FFFF);
		}

		bool IsWordChar(uint32_t cp)
		{
			if (cp < 0x80) return (cp >= '0' && cp <= '9') || (cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z') || cp == '_';
			if (cp == NONE || IsCjk(cp)) return false;
			if (cp > 0xFFFF) return true;
			return ::IsCharAlphaNumericW(static_cast<wchar_t>(cp)) != FALSE;
		}

		enum class TokenKind : uint8_t { Space, Word, Other };
		struct Token { uint32_t start, end; TokenKind kind; };

		void Tokenize(Span s, InlineMode mode, std::vector<Token>& out)
		{
			const unsigned char* p = reinterpret_cast<const unsigned char*>(s.p);
			const size_t n = s.n;
			size_t i = 0;
			while (i < n)
			{
				// one grapheme cluster
				size_t len;
				const uint32_t cp = Decode(p + i, n - i, len);
				size_t end = i + len;
				if (cp != NONE)
				{
					bool ri = IsRegionalIndicator(cp);
					while (end < n)
					{
						size_t l2;
						const uint32_t next = Decode(p + end, n - end, l2);
						if (next == NONE) break;
						if (ri && IsRegionalIndicator(next)) { end += l2; ri = false; continue; }   // a flag: two indicators
						if (!IsExtend(next)) break;
						end += l2;
						if (next == 0x200D && end < n)   // zero width joiner: the next character belongs to the cluster
						{
							size_t l3;
							if (Decode(p + end, n - end, l3) != NONE) end += l3;
						}
					}
				}
				const TokenKind kind = (cp < 0x80 && IsSpace(static_cast<unsigned char>(cp))) ? TokenKind::Space : IsWordChar(cp) ? TokenKind::Word : TokenKind::Other;
				if (mode == InlineMode::Words && !out.empty() && kind != TokenKind::Other && out.back().kind == kind && out.back().end == i)
					out.back().end = static_cast<uint32_t>(end);   // words: runs of letters and digits, runs of whitespace
				else
					out.push_back({ static_cast<uint32_t>(i), static_cast<uint32_t>(end), kind });
				i = end;
			}
		}

		void MarksToRanges(const std::vector<Token>& tokens, const std::vector<uint8_t>& changed, std::vector<Range>& out)
		{
			for (size_t i = 0; i < tokens.size(); ++i)
			{
				if (!changed[i]) continue;
				if (!out.empty() && out.back().end == tokens[i].start) out.back().end = tokens[i].end;
				else out.push_back({ tokens[i].start, tokens[i].end });
			}
		}
	}

	// =================================================================================== line keys

	std::string LineKey(Span line, Span ending, bool bLastLine, const Options& o)
	{
		(void)bLastLine;
		std::string s;
		const unsigned char* p = reinterpret_cast<const unsigned char*>(line.p);
		size_t b = 0, e = line.n;
		if (o.ignoreAllWhitespace)
		{
			s.reserve(line.n);
			for (size_t i = 0; i < line.n; ++i) if (!IsSpace(p[i])) s += static_cast<char>(p[i]);
		}
		else
		{
			if (o.ignoreLeadingWhitespace) while (b < e && IsSpace(p[b])) ++b;
			if (o.ignoreTrailingWhitespace || o.ignoreWhitespaceChanges) while (e > b && IsSpace(p[e - 1])) --e;
			if (o.ignoreWhitespaceChanges)
			{
				s.reserve(e - b);
				for (size_t i = b; i < e; ++i)
				{
					if (IsSpace(p[i]))
					{
						while (i + 1 < e && IsSpace(p[i + 1])) ++i;
						s += ' ';
					}
					else s += static_cast<char>(p[i]);
				}
			}
			else s.assign(line.p + b, e - b);
		}
		if (o.ignoreCase) FoldCase(s);
		if (!o.ignoreLineEndings) s.append(ending.p, ending.n);   // contents never hold CR or LF: no ambiguity
		return s;
	}

	// ================================================================================== inline diff

	bool InlineDiff(Span a, Span b, InlineMode mode, const Options& options, size_t maxBytes, std::vector<Range>& outA, std::vector<Range>& outB)
	{
		outA.clear();
		outB.clear();
		if (mode == InlineMode::None || a.n > maxBytes || b.n > maxBytes) return false;
		std::vector<Token> ta, tb;
		Tokenize(a, mode, ta);
		Tokenize(b, mode, tb);
		// what is compared: whitespace and case follow the options
		const bool dropSpace = options.ignoreAllWhitespace;
		const bool anySpaceEqual = options.ignoreWhitespaceChanges;
		auto trimSpace = [&](std::vector<Token>& t, std::vector<uint8_t>& skip)
		{
			skip.assign(t.size(), 0);
			if (dropSpace) { for (size_t i = 0; i < t.size(); ++i) if (t[i].kind == TokenKind::Space) skip[i] = 1; }
			if (options.ignoreLeadingWhitespace) for (size_t i = 0; i < t.size() && t[i].kind == TokenKind::Space; ++i) skip[i] = 1;
			if (options.ignoreTrailingWhitespace || options.ignoreWhitespaceChanges) for (size_t i = t.size(); i-- > 0 && t[i].kind == TokenKind::Space;) skip[i] = 1;
		};
		std::vector<uint8_t> skipA, skipB;
		trimSpace(ta, skipA);
		trimSpace(tb, skipB);
		std::unordered_map<Key, uint32_t, KeyHash, KeyEq> ids;
		std::vector<std::string> storage;   // folded tokens (ignore case)
		storage.reserve(ta.size() + tb.size());
		auto idOf = [&](Span s, const Token& t) -> uint32_t
		{
			const char* p = s.p + t.start;
			size_t n = t.end - t.start;
			if (t.kind == TokenKind::Space && anySpaceEqual) { p = " "; n = 1; }
			else if (options.ignoreCase)
			{
				storage.emplace_back(p, n);
				FoldCase(storage.back());
				p = storage.back().data();
				n = storage.back().size();
			}
			const Key k = { p, n, Hash(p, n) };
			auto it = ids.find(k);
			if (it != ids.end()) return it->second;
			const uint32_t id = static_cast<uint32_t>(ids.size());
			ids.emplace(k, id);
			return id;
		};
		std::vector<uint32_t> ia, ib;
		std::vector<size_t> mapA, mapB;   // compared token -> token
		for (size_t i = 0; i < ta.size(); ++i) if (!skipA[i]) { ia.push_back(idOf(a, ta[i])); mapA.push_back(i); }
		for (size_t i = 0; i < tb.size(); ++i) if (!skipB[i]) { ib.push_back(idOf(b, tb[i])); mapB.push_back(i); }
		std::vector<uint8_t> chA(ia.size() + 1, 0), chB(ib.size() + 1, 0);
		Lcs lcs(ia.data(), ib.data(), chA.data(), chB.data(), nullptr);
		if (!lcs.Run(0, static_cast<int>(ia.size()), 0, static_cast<int>(ib.size()), 4000000)) return false;
		std::vector<uint8_t> markA(ta.size(), 0), markB(tb.size(), 0);
		for (size_t i = 0; i < ia.size(); ++i) markA[mapA[i]] = chA[i];
		for (size_t i = 0; i < ib.size(); ++i) markB[mapB[i]] = chB[i];
		// readability: a short unchanged piece between two changed pieces (a space, one or two characters) joins them
		auto join = [&](const std::vector<Token>& t, std::vector<uint8_t>& mark, const std::vector<uint8_t>& skip)
		{
			size_t i = 0;
			while (i < t.size())
			{
				if (mark[i] || skip[i]) { ++i; continue; }
				size_t j = i;
				size_t bytes = 0;
				bool spaceOnly = true;
				while (j < t.size() && !mark[j]) { bytes += t[j].end - t[j].start; if (t[j].kind != TokenKind::Space) spaceOnly = false; ++j; }
				const bool between = i > 0 && mark[i - 1] && j < t.size() && mark[j];
				const bool bShort = mode == InlineMode::Words ? spaceOnly : bytes <= 2;
				if (between && bShort) for (size_t k = i; k < j; ++k) mark[k] = 1;
				i = j;
			}
		};
		join(ta, markA, skipA);
		join(tb, markB, skipB);
		// lines with little in common are marked as whole lines (word marks everywhere would only add noise)
		size_t sameA = 0, sameB = 0;
		for (size_t i = 0; i < ta.size(); ++i) if (!markA[i]) sameA += ta[i].end - ta[i].start;
		for (size_t i = 0; i < tb.size(); ++i) if (!markB[i]) sameB += tb[i].end - tb[i].start;
		const size_t longest = (std::max)(a.n, b.n);
		if (longest > 0 && (std::min)(sameA, sameB) * 4 < longest) return false;
		for (size_t i = 0; i < ta.size(); ++i) if (skipA[i]) markA[i] = 0;
		for (size_t i = 0; i < tb.size(); ++i) if (skipB[i]) markB[i] = 0;
		MarksToRanges(ta, markA, outA);
		MarksToRanges(tb, markB, outB);
		return true;
	}

	// ===================================================================================== compare

	std::unique_ptr<Result> Compare(const Text& a, const Text& b, const Options& o, Algorithm algorithm, InlineMode inlineMode,
		const Limits& limits, const std::atomic<bool>* cancel)
	{
		const Clock clock;
		std::unique_ptr<Result> result(new Result());
		Result& r = *result;
		const size_t NA = a.LineCount(), NB = b.LineCount();
		r.stats.linesA = NA;
		r.stats.linesB = NB;
		r.stats.identicalText = a.Utf8() == b.Utf8();

		// lines taking part (Ignore blank lines leaves out the empty and whitespace-only lines)
		auto isBlank = [](Span s) { for (size_t i = 0; i < s.n; ++i) if (!IsSpace(static_cast<unsigned char>(s.p[i]))) return false; return true; };
		std::vector<uint32_t> fa, fb;
		if (o.ignoreBlankLines)
		{
			for (size_t i = 0; i < NA; ++i) if (!isBlank(a.Line(i))) fa.push_back(static_cast<uint32_t>(i));
			for (size_t i = 0; i < NB; ++i) if (!isBlank(b.Line(i))) fb.push_back(static_cast<uint32_t>(i));
		}
		else
		{
			fa.resize(NA);
			fb.resize(NB);
			for (size_t i = 0; i < NA; ++i) fa[i] = static_cast<uint32_t>(i);
			for (size_t i = 0; i < NB; ++i) fb[i] = static_cast<uint32_t>(i);
		}

		// line -> number: equal numbers for lines equal under the options (bytes compared, never the hash alone)
		const bool exact = !o.ignoreLeadingWhitespace && !o.ignoreTrailingWhitespace && !o.ignoreWhitespaceChanges && !o.ignoreAllWhitespace && !o.ignoreCase;
		std::unordered_map<Key, uint32_t, KeyHash, KeyEq> ids;
		ids.reserve(fa.size() + fb.size());
		std::vector<std::string> keysA, keysB;   // normalized keys (options other than exact)
		if (!exact) { keysA.reserve(fa.size()); keysB.reserve(fb.size()); }
		auto number = [&](const Text& t, const std::vector<uint32_t>& lines, std::vector<std::string>& keys, std::vector<uint32_t>& out) -> bool
		{
			out.resize(lines.size());
			for (size_t k = 0; k < lines.size(); ++k)
			{
				if ((k & 0x3FFF) == 0 && cancel && cancel->load(std::memory_order_relaxed)) return false;
				const size_t i = lines[k];
				const Span line = t.Line(i);
				const Span ending = t.LineEnding(i);
				Key key;
				if (exact)
				{
					key.p = line.p;
					key.n = line.n + (o.ignoreLineEndings ? 0 : ending.n);   // content and line ending are contiguous
				}
				else
				{
					keys.push_back(LineKey(line, ending, i + 1 == t.LineCount(), o));
					key.p = keys.back().data();
					key.n = keys.back().size();
				}
				key.h = Hash(key.p, key.n);
				auto it = ids.find(key);
				if (it != ids.end()) out[k] = it->second;
				else
				{
					const uint32_t id = static_cast<uint32_t>(ids.size());
					ids.emplace(key, id);
					out[k] = id;
				}
			}
			return true;
		};
		// keysA / keysB were reserved for every line: they never reallocate while the table points at them
		std::vector<uint32_t> ia, ib;
		if (!number(a, fa, keysA, ia) || !number(b, fb, keysB, ib)) { r.cancelled = true; return result; }

		std::vector<uint8_t> chA(ia.size(), 0), chB(ib.size(), 0);
		Aligner aligner(ia, ib, static_cast<uint32_t>(ids.size()), chA, chB, limits, algorithm, cancel);
		aligner.Run();
		if (aligner.cancelled) { r.cancelled = true; return result; }
		r.stats.simplifiedRegions = aligner.simplifiedRegions;
		r.stats.simplifiedLines = aligner.simplifiedLines;

		// ---- operations: walk both sides; blank lines left out are placed where they are in each file
		std::vector<Op>& ops = r.ops;
		auto push = [&ops](Kind kind, uint32_t pa, uint32_t pb)
		{
			if (!ops.empty())
			{
				Op& last = ops.back();
				const bool sameKind = last.kind == kind;
				const bool follows = (kind == Kind::Equal && last.a + last.count == pa && last.b + last.count == pb) ||
					((kind == Kind::Delete || kind == Kind::IgnoredA) && last.a + last.count == pa && last.b == pb) ||
					((kind == Kind::Insert || kind == Kind::IgnoredB) && last.b + last.count == pb && last.a == pa);
				if (sameKind && follows) { ++last.count; return; }
			}
			ops.push_back({ kind, pa, pb, 1 });
		};
		uint32_t posA = 0, posB = 0;   // next line of each side not placed yet
		size_t fi = 0, fj = 0;
		const size_t FA = fa.size(), FB = fb.size();
		auto flushA = [&](uint32_t upTo) { while (posA < upTo) { push(Kind::IgnoredA, posA, posB); ++posA; } };
		auto flushB = [&](uint32_t upTo) { while (posB < upTo) { push(Kind::IgnoredB, posA, posB); ++posB; } };
		auto flushBoth = [&](uint32_t upToA, uint32_t upToB)
		{
			// blank lines on both sides before the next compared lines: side by side, as unchanged
			while (posA < upToA && posB < upToB) { push(Kind::Equal, posA, posB); ++posA; ++posB; }
			flushA(upToA);
			flushB(upToB);
		};
		while (true)
		{
			const uint32_t nextA = fi < FA ? fa[fi] : static_cast<uint32_t>(NA);
			const uint32_t nextB = fj < FB ? fb[fj] : static_cast<uint32_t>(NB);
			const bool changedA = fi < FA && chA[fi];
			const bool changedB = fj < FB && chB[fj];
			if (!changedA && !changedB)
			{
				flushBoth(nextA, nextB);
				if (fi == FA && fj == FB) break;
				if (fi < FA && fj < FB) { push(Kind::Equal, posA, posB); ++posA; ++posB; ++fi; ++fj; continue; }
				// cannot happen: unmarked lines come in pairs
				break;
			}
			while (fi < FA && chA[fi]) { flushA(fa[fi]); push(Kind::Delete, posA, posB); ++posA; ++fi; }
			while (fj < FB && chB[fj]) { flushB(fb[fj]); push(Kind::Insert, posA, posB); ++posB; ++fj; }
		}

		// ---- differences: deleted and inserted lines between unchanged lines (blank lines left out inside them belong to them)
		for (size_t i = 0; i < ops.size();)
		{
			const Kind k = ops[i].kind;
			if (k != Kind::Delete && k != Kind::Insert) { ++i; continue; }
			size_t j = i;
			size_t last = i;
			while (j < ops.size() && ops[j].kind != Kind::Equal)
			{
				if (ops[j].kind == Kind::Delete || ops[j].kind == Kind::Insert) last = j;
				++j;
			}
			Change c = {};
			c.firstOp = static_cast<uint32_t>(i);
			c.lastOp = static_cast<uint32_t>(last);
			c.a0 = ops[i].a;
			c.b0 = ops[i].b;
			c.a1 = c.a0;
			c.b1 = c.b0;
			for (size_t m = i; m <= last; ++m)
			{
				const Op& op = ops[m];
				if (op.kind == Kind::Delete || op.kind == Kind::IgnoredA) c.a1 = op.a + op.count;
				if (op.kind == Kind::Insert || op.kind == Kind::IgnoredB) c.b1 = op.b + op.count;
				if (op.kind == Kind::Delete) c.deleted += op.count;
				if (op.kind == Kind::Insert) c.inserted += op.count;
			}
			r.changes.push_back(c);
			i = last + 1;
		}

		// ---- statistics
		for (const Op& op : ops)
		{
			switch (op.kind)
			{
			case Kind::Equal: r.stats.unchanged += op.count; break;
			case Kind::Delete: r.stats.deleted += op.count; break;
			case Kind::Insert: r.stats.inserted += op.count; break;
			case Kind::IgnoredA: r.stats.ignoredA += op.count; break;
			case Kind::IgnoredB: r.stats.ignoredB += op.count; break;
			}
		}
		r.stats.changes = r.changes.size();
		if (!r.changes.empty() && !o.ignoreLineEndings && NA == NB)
		{
			bool same = true;
			for (size_t i = 0; i < NA && same; ++i)
			{
				const Span x = a.Line(i), y = b.Line(i);
				same = x.n == y.n && (x.n == 0 || memcmp(x.p, y.p, x.n) == 0);
			}
			r.stats.onlyLineEndings = same;
		}

		// ---- pairs: the deleted lines of a difference beside its inserted lines, in order
		r.pairOfA.assign(NA, NONE);
		r.pairOfB.assign(NB, NONE);
		std::vector<Range> ra, rb;
		size_t inlineDone = 0;
		// lines of a difference that are equal once whitespace and line endings are ignored stand beside each other
		Options relaxed;
		relaxed.ignoreAllWhitespace = true;
		relaxed.ignoreLineEndings = true;
		relaxed.ignoreCase = o.ignoreCase;
		std::vector<std::pair<uint32_t, Kind>> del, ins;
		std::vector<std::pair<size_t, size_t>> matches;   // (index in del, index in ins)
		std::unordered_map<std::string, std::vector<uint32_t>> where;
		for (Change& c : r.changes)
		{
			del.clear();
			ins.clear();
			for (uint32_t m = c.firstOp; m <= c.lastOp; ++m)
			{
				const Op& op = ops[m];
				if (op.kind == Kind::Delete || op.kind == Kind::IgnoredA) for (uint32_t t = 0; t < op.count; ++t) del.push_back({ op.a + t, op.kind });
				if (op.kind == Kind::Insert || op.kind == Kind::IgnoredB) for (uint32_t t = 0; t < op.count; ++t) ins.push_back({ op.b + t, op.kind });
			}
			// greedy monotone matching of relaxed keys (only lines with some text: blank lines would match anything)
			matches.clear();
			if (!del.empty() && !ins.empty() && del.size() + ins.size() <= 200000)
			{
				where.clear();
				for (size_t j = 0; j < ins.size(); ++j)
				{
					if (ins[j].second != Kind::Insert) continue;
					std::string key = LineKey(b.Line(ins[j].first), Span(), false, relaxed);
					if (key.empty()) continue;
					where[std::move(key)].push_back(static_cast<uint32_t>(j));
				}
				size_t next = 0;   // the next free position of ins
				for (size_t i = 0; i < del.size() && next < ins.size(); ++i)
				{
					if (del[i].second != Kind::Delete) continue;
					const std::string key = LineKey(a.Line(del[i].first), Span(), false, relaxed);
					if (key.empty()) continue;
					auto w = where.find(key);
					if (w == where.end()) continue;
					auto it = std::lower_bound(w->second.begin(), w->second.end(), static_cast<uint32_t>(next));
					if (it == w->second.end()) continue;
					// a match far ahead would push many lines apart: only when it does not skip more than it keeps
					if (*it - next > 64 && *it - next > (ins.size() - next) / 2) continue;
					matches.push_back({ i, *it });
					next = *it + 1;
				}
			}
			matches.push_back({ del.size(), ins.size() });   // the end
			c.alignFirst = static_cast<uint32_t>(r.align.size());
			size_t pi = 0, pj = 0;
			for (const auto& mt : matches)
			{
				// the lines before the match: in order, side by side
				const size_t n = (std::max)(mt.first - pi, mt.second - pj);
				for (size_t t = 0; t < n; ++t)
				{
					Align row = { NONE, NONE, Kind::Equal, Kind::Equal };
					if (pi + t < mt.first) { row.a = del[pi + t].first; row.ka = del[pi + t].second; }
					if (pj + t < mt.second) { row.b = ins[pj + t].first; row.kb = ins[pj + t].second; }
					r.align.push_back(row);
				}
				if (mt.first < del.size()) r.align.push_back({ del[mt.first].first, ins[mt.second].first, Kind::Delete, Kind::Insert });
				pi = mt.first + 1;
				pj = mt.second + 1;
			}
			c.alignCount = static_cast<uint32_t>(r.align.size() - c.alignFirst);
			for (uint32_t k = c.alignFirst; k < c.alignFirst + c.alignCount; ++k)
			{
				const Align& row = r.align[k];
				if (row.ka != Kind::Delete || row.kb != Kind::Insert) continue;
				if ((r.pairs.size() & 0xFFF) == 0 && cancel && cancel->load(std::memory_order_relaxed)) { r.cancelled = true; return result; }
				Pair p;
				p.a = row.a;
				p.b = row.b;
				if (inlineMode != InlineMode::None)
				{
					if (inlineDone < limits.maxInlinePairs)
					{
						++inlineDone;
						if (InlineDiff(a.Line(p.a), b.Line(p.b), inlineMode, o, limits.maxInlineLineBytes, ra, rb))
						{
							p.inlineDone = true;
							p.aFirst = static_cast<uint32_t>(r.ranges.size());
							p.aCount = static_cast<uint32_t>(ra.size());
							r.ranges.insert(r.ranges.end(), ra.begin(), ra.end());
							p.bFirst = static_cast<uint32_t>(r.ranges.size());
							p.bCount = static_cast<uint32_t>(rb.size());
							r.ranges.insert(r.ranges.end(), rb.begin(), rb.end());
						}
						else if (a.Line(p.a).n > limits.maxInlineLineBytes || b.Line(p.b).n > limits.maxInlineLineBytes) r.stats.inlineLimited = true;
					}
					else r.stats.inlineLimited = true;
				}
				r.pairOfA[p.a] = static_cast<uint32_t>(r.pairs.size());
				r.pairOfB[p.b] = static_cast<uint32_t>(r.pairs.size());
				r.pairs.push_back(p);
			}
		}
		r.stats.modifiedPairs = r.pairs.size();
		r.milliseconds = clock.Ms();
		return result;
	}

	// ======================================================================================== rows

	namespace
	{
		// the A side and B side lines of a difference, in order (NONE for none)
		void ChangeSides(const Result& r, const Change& c, std::vector<std::pair<uint32_t, Kind>>& sa, std::vector<std::pair<uint32_t, Kind>>& sb)
		{
			sa.clear();
			sb.clear();
			for (uint32_t m = c.firstOp; m <= c.lastOp; ++m)
			{
				const Op& op = r.ops[m];
				if (op.kind == Kind::Delete || op.kind == Kind::IgnoredA) for (uint32_t t = 0; t < op.count; ++t) sa.push_back({ op.a + t, op.kind });
				if (op.kind == Kind::Insert || op.kind == Kind::IgnoredB) for (uint32_t t = 0; t < op.count; ++t) sb.push_back({ op.b + t, op.kind });
			}
		}

		template <class F>
		void ForEachOpRow(const Result& r, F&& emitOp, bool unified)
		{
			(void)unified;
			size_t ci = 0;
			for (size_t m = 0; m < r.ops.size();)
			{
				if (ci < r.changes.size() && r.changes[ci].firstOp == m)
				{
					emitOp(static_cast<uint32_t>(ci), m);
					m = r.changes[ci].lastOp + 1;
					++ci;
				}
				else
				{
					emitOp(NONE, m);
					++m;
				}
			}
		}
	}

	static std::vector<Row> MakeRows(const Result& r, bool unified)
	{
		std::vector<Row> rows;
		size_t total = 0;
		for (const Op& op : r.ops) total += op.count;
		rows.reserve(total);
		std::vector<std::pair<uint32_t, Kind>> sa, sb;
		ForEachOpRow(r, [&](uint32_t change, size_t m)
		{
			if (change == NONE)
			{
				const Op& op = r.ops[m];
				for (uint32_t t = 0; t < op.count; ++t)
				{
					Row row;
					row.posA = op.a + ((op.kind == Kind::Equal || op.kind == Kind::Delete || op.kind == Kind::IgnoredA) ? t : 0);
					row.posB = op.b + ((op.kind == Kind::Equal || op.kind == Kind::Insert || op.kind == Kind::IgnoredB) ? t : 0);
					if (op.kind == Kind::Equal) { row.a = op.a + t; row.b = op.b + t; row.ka = row.kb = Kind::Equal; }
					else if (op.kind == Kind::Delete || op.kind == Kind::IgnoredA) { row.a = op.a + t; row.ka = op.kind; }
					else { row.b = op.b + t; row.kb = op.kind; }
					rows.push_back(row);
				}
				return;
			}
			const Change& c = r.changes[change];
			ChangeSides(r, c, sa, sb);
			if (unified)
			{
				for (size_t t = 0; t < sa.size(); ++t)
				{
					Row row;
					row.a = sa[t].first; row.ka = sa[t].second; row.posA = sa[t].first; row.posB = c.b0; row.change = change;
					if (sa[t].second == Kind::Delete) row.pair = r.pairOfA[sa[t].first];
					rows.push_back(row);
				}
				for (size_t t = 0; t < sb.size(); ++t)
				{
					Row row;
					row.b = sb[t].first; row.kb = sb[t].second; row.posB = sb[t].first; row.posA = c.a1; row.change = change;
					if (sb[t].second == Kind::Insert) row.pair = r.pairOfB[sb[t].first];
					rows.push_back(row);
				}
			}
			else
			{
				// the alignment of the difference (lines that are nearly equal beside each other)
				uint32_t nextA = c.a0, nextB = c.b0;
				for (uint32_t k = c.alignFirst; k < c.alignFirst + c.alignCount; ++k)
				{
					const Align& al = r.align[k];
					Row row;
					row.change = change;
					if (al.a != NONE) { row.a = al.a; row.ka = al.ka; nextA = al.a + 1; }
					row.posA = al.a != NONE ? al.a : nextA;
					if (al.b != NONE) { row.b = al.b; row.kb = al.kb; nextB = al.b + 1; }
					row.posB = al.b != NONE ? al.b : nextB;
					if (row.a != NONE && row.ka == Kind::Delete && r.pairOfA[row.a] != NONE && row.b != NONE && r.pairOfB[row.b] == r.pairOfA[row.a]) row.pair = r.pairOfA[row.a];
					rows.push_back(row);
				}
			}
		}, unified);
		return rows;
	}

	std::vector<Row> SideBySideRows(const Result& result) { return MakeRows(result, false); }
	std::vector<Row> UnifiedRows(const Result& result) { return MakeRows(result, true); }

	std::vector<std::pair<size_t, size_t>> ContextRanges(const std::vector<Row>& rows, size_t context)
	{
		std::vector<std::pair<size_t, size_t>> out;
		size_t i = 0;
		while (i < rows.size())
		{
			if (rows[i].change == NONE) { ++i; continue; }
			size_t j = i;
			while (j < rows.size() && rows[j].change == rows[i].change) ++j;
			const size_t s = i >= context ? i - context : 0;
			const size_t e = (std::min)(rows.size(), j + context);
			if (!out.empty() && s <= out.back().second) out.back().second = (std::max)(out.back().second, e);
			else out.push_back({ s, e });
			i = j;
		}
		return out;
	}

	std::string HunkHeader(const std::vector<Row>& rows, size_t start, size_t end)
	{
		uint32_t a0 = NONE, b0 = NONE, na = 0, nb = 0;
		for (size_t i = start; i < end && i < rows.size(); ++i)
		{
			if (rows[i].a != NONE) { if (a0 == NONE) a0 = rows[i].a; ++na; }
			if (rows[i].b != NONE) { if (b0 == NONE) b0 = rows[i].b; ++nb; }
		}
		// git: the first line (1-based); with no line, the line before the hunk (0 at the start of the file)
		if (a0 == NONE) a0 = start < rows.size() ? rows[start].posA : 0;
		if (b0 == NONE) b0 = start < rows.size() ? rows[start].posB : 0;
		auto part = [](char sign, uint32_t first, uint32_t count)
		{
			std::string s(1, sign);
			s += std::to_string(count == 0 ? first : first + 1);
			if (count != 1) { s += ','; s += std::to_string(count); }
			return s;
		};
		return "@@ " + part('-', a0, na) + " " + part('+', b0, nb) + " @@";
	}

	std::string UnifiedDiffText(const Text& a, const Text& b, const Result& result, size_t context, const std::string& nameA, const std::string& nameB,
		size_t firstChange, size_t lastChange)
	{
		const std::vector<Row> rows = UnifiedRows(result);
		std::vector<std::pair<size_t, size_t>> ranges = ContextRanges(rows, context);
		std::string out = "--- " + nameA + "\n+++ " + nameB + "\n";
		auto lineOut = [&out](char sign, const Text& t, uint32_t line)
		{
			const Span s = t.Line(line);
			out += sign;
			out.append(s.p, s.n);
			out += '\n';
			if (line + 1 == t.LineCount() && !t.HasFinalLineEnding()) out += "\\ No newline at end of file\n";
		};
		for (const auto& range : ranges)
		{
			// only the hunks holding the differences asked for
			bool wanted = false;
			for (size_t i = range.first; i < range.second && !wanted; ++i)
				if (rows[i].change != NONE && rows[i].change >= firstChange && rows[i].change <= lastChange) wanted = true;
			if (!wanted) continue;
			out += HunkHeader(rows, range.first, range.second);
			out += '\n';
			for (size_t i = range.first; i < range.second; ++i)
			{
				const Row& row = rows[i];
				if (row.a != NONE && row.b != NONE) lineOut(' ', a, row.a);
				else if (row.a != NONE) lineOut('-', a, row.a);
				else lineOut('+', b, row.b);
			}
		}
		return out;
	}
}
