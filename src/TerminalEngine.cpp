/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "TerminalEngine.h"

#include <algorithm>

namespace Terminal
{
	// ================================================================ UTF-8
	void Utf8Decoder::Decode(const char* data, size_t size, std::u32string& out)
	{
		for (size_t i = 0; i < size; ++i)
		{
			const unsigned char b = static_cast<unsigned char>(data[i]);
			if (m_nNeed)
			{
				if ((b & 0xC0) == 0x80)
				{
					m_cp = (m_cp << 6) | (b & 0x3F);
					if (++m_nHave == m_nNeed)
					{
						// overlong forms, surrogates and values above U+10FFFF are not characters
						if (m_cp < m_min || m_cp > 0x10FFFF || (m_cp >= 0xD800 && m_cp <= 0xDFFF)) out.push_back(0xFFFD);
						else out.push_back(m_cp);
						m_nNeed = 0;
					}
					continue;
				}
				out.push_back(0xFFFD); // the character stopped early: this byte starts something new
				m_nNeed = 0;
			}
			if (b < 0x80) out.push_back(b);
			else if ((b & 0xE0) == 0xC0) { m_cp = b & 0x1F; m_nNeed = 1; m_nHave = 0; m_min = 0x80; }
			else if ((b & 0xF0) == 0xE0) { m_cp = b & 0x0F; m_nNeed = 2; m_nHave = 0; m_min = 0x800; }
			else if ((b & 0xF8) == 0xF0) { m_cp = b & 0x07; m_nNeed = 3; m_nHave = 0; m_min = 0x10000; }
			else out.push_back(0xFFFD);
		}
	}

	void AppendUtf16(char32_t cp, std::wstring& out)
	{
		if (cp >= 0x10000 && cp <= 0x10FFFF)
		{
			cp -= 0x10000;
			out.push_back(static_cast<wchar_t>(0xD800 + (cp >> 10)));
			out.push_back(static_cast<wchar_t>(0xDC00 + (cp & 0x3FF)));
		}
		else out.push_back(static_cast<wchar_t>(cp));
	}

	static void AppendUtf8(char32_t cp, std::string& out)
	{
		if (cp < 0x80) out.push_back(static_cast<char>(cp));
		else if (cp < 0x800) { out.push_back(static_cast<char>(0xC0 | (cp >> 6))); out.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
		else if (cp < 0x10000)
		{
			out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
			out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
			out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
		}
		else
		{
			out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
			out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
			out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
			out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
		}
	}

	template <typename F>
	static void ForEachCodePoint(const std::wstring& text, F f)
	{
		for (size_t i = 0; i < text.size(); ++i)
		{
			char32_t cp = text[i];
			if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < text.size() && text[i + 1] >= 0xDC00 && text[i + 1] <= 0xDFFF)
			{
				cp = 0x10000 + ((cp - 0xD800) << 10) + (text[i + 1] - 0xDC00);
				++i;
			}
			else if (cp >= 0xD800 && cp <= 0xDFFF) cp = 0xFFFD;
			f(cp);
		}
	}

	std::string ToUtf8(const std::wstring& text)
	{
		std::string out;
		out.reserve(text.size());
		ForEachCodePoint(text, [&](char32_t cp) { AppendUtf8(cp, out); });
		return out;
	}

	// ================================================================ widths
	namespace
	{
		struct Range { char32_t first, last; };

		// combining marks, format characters and other characters drawn over the one before (no cell of their own)
		const Range kZeroWidth[] = {
			{0x0300,0x036F},{0x0483,0x0489},{0x0591,0x05BD},{0x05BF,0x05BF},{0x05C1,0x05C2},{0x05C4,0x05C5},{0x05C7,0x05C7},
			{0x0610,0x061A},{0x061C,0x061C},{0x064B,0x065F},{0x0670,0x0670},{0x06D6,0x06DC},{0x06DF,0x06E4},{0x06E7,0x06E8},
			{0x06EA,0x06ED},{0x0711,0x0711},{0x0730,0x074A},{0x07A6,0x07B0},{0x07EB,0x07F3},{0x0816,0x0819},{0x081B,0x0823},
			{0x0825,0x0827},{0x0829,0x082D},{0x0859,0x085B},{0x08D3,0x08E1},{0x08E3,0x0902},{0x093A,0x093A},{0x093C,0x093C},
			{0x0941,0x0948},{0x094D,0x094D},{0x0951,0x0957},{0x0962,0x0963},{0x0981,0x0981},{0x09BC,0x09BC},{0x09C1,0x09C4},
			{0x09CD,0x09CD},{0x09E2,0x09E3},{0x0A01,0x0A02},{0x0A3C,0x0A3C},{0x0A41,0x0A51},{0x0A70,0x0A71},{0x0A75,0x0A75},
			{0x0A81,0x0A82},{0x0ABC,0x0ABC},{0x0AC1,0x0AC8},{0x0ACD,0x0ACD},{0x0AE2,0x0AE3},{0x0B01,0x0B01},{0x0B3C,0x0B3C},
			{0x0B3F,0x0B3F},{0x0B41,0x0B44},{0x0B4D,0x0B4D},{0x0B56,0x0B56},{0x0B62,0x0B63},{0x0B82,0x0B82},{0x0BC0,0x0BC0},
			{0x0BCD,0x0BCD},{0x0C00,0x0C00},{0x0C3E,0x0C40},{0x0C46,0x0C56},{0x0C62,0x0C63},{0x0C81,0x0C81},{0x0CBC,0x0CBC},
			{0x0CCC,0x0CCD},{0x0CE2,0x0CE3},{0x0D00,0x0D01},{0x0D41,0x0D44},{0x0D4D,0x0D4D},{0x0D62,0x0D63},{0x0DCA,0x0DCA},
			{0x0DD2,0x0DD6},{0x0E31,0x0E31},{0x0E34,0x0E3A},{0x0E47,0x0E4E},{0x0EB1,0x0EB1},{0x0EB4,0x0EBC},{0x0EC8,0x0ECD},
			{0x0F18,0x0F19},{0x0F35,0x0F35},{0x0F37,0x0F37},{0x0F39,0x0F39},{0x0F71,0x0F7E},{0x0F80,0x0F84},{0x0F86,0x0F87},
			{0x0F8D,0x0FBC},{0x0FC6,0x0FC6},{0x102D,0x1030},{0x1032,0x1037},{0x1039,0x103A},{0x103D,0x103E},{0x1058,0x1059},
			{0x105E,0x1060},{0x1071,0x1074},{0x1082,0x1082},{0x1085,0x1086},{0x108D,0x108D},{0x109D,0x109D},{0x1160,0x11FF},
			{0x135D,0x135F},{0x1712,0x1714},{0x1732,0x1734},{0x1752,0x1753},{0x1772,0x1773},{0x17B4,0x17B5},{0x17B7,0x17BD},
			{0x17C6,0x17C6},{0x17C9,0x17D3},{0x17DD,0x17DD},{0x180B,0x180E},{0x1885,0x1886},{0x18A9,0x18A9},{0x1920,0x1922},
			{0x1927,0x1928},{0x1932,0x1932},{0x1939,0x193B},{0x1A17,0x1A18},{0x1A1B,0x1A1B},{0x1A56,0x1A56},{0x1A58,0x1A60},
			{0x1A62,0x1A62},{0x1A65,0x1A6C},{0x1A73,0x1A7F},{0x1AB0,0x1AFF},{0x1B00,0x1B03},{0x1B34,0x1B34},{0x1B36,0x1B3A},
			{0x1B3C,0x1B3C},{0x1B42,0x1B42},{0x1B6B,0x1B73},{0x1B80,0x1B81},{0x1BA2,0x1BA5},{0x1BA8,0x1BA9},{0x1BAB,0x1BAD},
			{0x1BE6,0x1BE6},{0x1BE8,0x1BE9},{0x1BED,0x1BED},{0x1BEF,0x1BF1},{0x1C2C,0x1C33},{0x1C36,0x1C37},{0x1CD0,0x1CD2},
			{0x1CD4,0x1CE0},{0x1CE2,0x1CE8},{0x1CED,0x1CED},{0x1CF4,0x1CF4},{0x1CF8,0x1CF9},{0x1DC0,0x1DFF},{0x200B,0x200F},
			{0x202A,0x202E},{0x2060,0x2064},{0x2066,0x206F},{0x20D0,0x20F0},{0x2CEF,0x2CF1},{0x2D7F,0x2D7F},{0x2DE0,0x2DFF},
			{0x302A,0x302D},{0x3099,0x309A},{0xA66F,0xA672},{0xA674,0xA67D},{0xA69E,0xA69F},{0xA6F0,0xA6F1},{0xA802,0xA802},
			{0xA806,0xA806},{0xA80B,0xA80B},{0xA825,0xA826},{0xA8C4,0xA8C5},{0xA8E0,0xA8F1},{0xA8FF,0xA8FF},{0xA926,0xA92D},
			{0xA947,0xA951},{0xA980,0xA982},{0xA9B3,0xA9B3},{0xA9B6,0xA9B9},{0xA9BC,0xA9BD},{0xA9E5,0xA9E5},{0xAA29,0xAA2E},
			{0xAA31,0xAA32},{0xAA35,0xAA36},{0xAA43,0xAA43},{0xAA4C,0xAA4C},{0xAA7C,0xAA7C},{0xAAB0,0xAAB0},{0xAAB2,0xAAB4},
			{0xAAB7,0xAAB8},{0xAABE,0xAABF},{0xAAC1,0xAAC1},{0xAAEC,0xAAED},{0xAAF6,0xAAF6},{0xABE5,0xABE5},{0xABE8,0xABE8},
			{0xABED,0xABED},{0xD7B0,0xD7FF},{0xFB1E,0xFB1E},{0xFE00,0xFE0F},{0xFE20,0xFE2F},{0xFEFF,0xFEFF},{0xFFF9,0xFFFB},
			{0x101FD,0x101FD},{0x102E0,0x102E0},{0x10376,0x1037A},{0x10A01,0x10A0F},{0x10A38,0x10A3F},{0x10AE5,0x10AE6},
			{0x10D24,0x10D27},{0x10F46,0x10F50},{0x11001,0x11001},{0x11038,0x11046},{0x1107F,0x11081},{0x110B3,0x110B6},
			{0x110B9,0x110BA},{0x110BD,0x110BD},{0x11100,0x11102},{0x11127,0x1112B},{0x1112D,0x11134},{0x11173,0x11173},
			{0x11180,0x11181},{0x111B6,0x111BE},{0x16AF0,0x16AF4},{0x16B30,0x16B36},{0x16F8F,0x16F92},{0x1BC9D,0x1BC9E},
			{0x1BCA0,0x1BCA3},{0x1D167,0x1D169},{0x1D173,0x1D182},{0x1D185,0x1D18B},{0x1D1AA,0x1D1AD},{0x1D242,0x1D244},
			{0x1E000,0x1E02A},{0x1E130,0x1E136},{0x1E2EC,0x1E2EF},{0x1E8D0,0x1E8D6},{0x1E944,0x1E94A},{0x1F3FB,0x1F3FF},
			{0xE0001,0xE0001},{0xE0020,0xE007F},{0xE0100,0xE01EF},
		};

		// East Asian wide and fullwidth characters, and emoji shown as pictures (two cells)
		const Range kWide[] = {
			{0x1100,0x115F},{0x231A,0x231B},{0x2329,0x232A},{0x23E9,0x23EC},{0x23F0,0x23F0},{0x23F3,0x23F3},{0x25FD,0x25FE},
			{0x2614,0x2615},{0x2648,0x2653},{0x267F,0x267F},{0x2693,0x2693},{0x26A1,0x26A1},{0x26AA,0x26AB},{0x26BD,0x26BE},
			{0x26C4,0x26C5},{0x26CE,0x26CE},{0x26D4,0x26D4},{0x26EA,0x26EA},{0x26F2,0x26F3},{0x26F5,0x26F5},{0x26FA,0x26FA},
			{0x26FD,0x26FD},{0x2705,0x2705},{0x270A,0x270B},{0x2728,0x2728},{0x274C,0x274C},{0x274E,0x274E},{0x2753,0x2755},
			{0x2757,0x2757},{0x2795,0x2797},{0x27B0,0x27B0},{0x27BF,0x27BF},{0x2B1B,0x2B1C},{0x2B50,0x2B50},{0x2B55,0x2B55},
			{0x2E80,0x303E},{0x3041,0x33FF},{0x3400,0x4DBF},{0x4E00,0x9FFF},{0xA000,0xA4CF},{0xA960,0xA97F},{0xAC00,0xD7A3},
			{0xF900,0xFAFF},{0xFE10,0xFE19},{0xFE30,0xFE6F},{0xFF00,0xFF60},{0xFFE0,0xFFE6},{0x16FE0,0x16FE4},{0x16FF0,0x16FF1},
			{0x17000,0x187F7},{0x18800,0x18CD5},{0x18D00,0x18D08},{0x1B000,0x1B2FB},{0x1F004,0x1F004},{0x1F0CF,0x1F0CF},
			{0x1F18E,0x1F18E},{0x1F191,0x1F19A},{0x1F200,0x1F202},{0x1F210,0x1F23B},{0x1F240,0x1F248},{0x1F250,0x1F251},
			{0x1F260,0x1F265},{0x1F300,0x1F320},{0x1F32D,0x1F335},{0x1F337,0x1F37C},{0x1F37E,0x1F393},{0x1F3A0,0x1F3CA},
			{0x1F3CF,0x1F3D3},{0x1F3E0,0x1F3F0},{0x1F3F4,0x1F3F4},{0x1F3F8,0x1F3FA},{0x1F400,0x1F43E},{0x1F440,0x1F440},
			{0x1F442,0x1F4FC},{0x1F4FF,0x1F53D},{0x1F54B,0x1F54E},{0x1F550,0x1F567},{0x1F57A,0x1F57A},{0x1F595,0x1F596},
			{0x1F5A4,0x1F5A4},{0x1F5FB,0x1F64F},{0x1F680,0x1F6C5},{0x1F6CC,0x1F6CC},{0x1F6D0,0x1F6D2},{0x1F6D5,0x1F6D7},
			{0x1F6DC,0x1F6DF},{0x1F6EB,0x1F6EC},{0x1F6F4,0x1F6FC},{0x1F7E0,0x1F7EB},{0x1F7F0,0x1F7F0},{0x1F90C,0x1F93A},
			{0x1F93C,0x1F945},{0x1F947,0x1F9FF},{0x1FA70,0x1FAFF},{0x20000,0x2FFFD},{0x30000,0x3FFFD},
		};

		template <size_t N>
		bool InRanges(const Range (&ranges)[N], char32_t cp)
		{
			if (cp < ranges[0].first || cp > ranges[N - 1].last) return false;
			size_t lo = 0, hi = N;
			while (lo < hi)
			{
				const size_t mid = (lo + hi) / 2;
				if (cp > ranges[mid].last) lo = mid + 1;
				else if (cp < ranges[mid].first) hi = mid;
				else return true;
			}
			return false;
		}
	}

	int CharWidth(char32_t cp)
	{
		if (cp < 0x0300) return 1;  // ASCII and Latin (also Vietnamese precomposed letters up to U+01B0 and U+1EA0..)
		if (InRanges(kZeroWidth, cp)) return 0;
		if (InRanges(kWide, cp)) return 2;
		return 1;
	}

	// ================================================================ parser
	void VtParser::Reset()
	{
		m_state = State::Ground;
		Clear();
		m_osc.clear();
		m_bOscOverflow = false;
	}

	void VtParser::Clear()
	{
		m_params.count = 0;
		m_bParamStarted = false;
		m_bNextSub = false;
		m_privateMarker = 0;
		m_nIntermediates = 0;
		m_intermediates[0] = m_intermediates[1] = m_intermediates[2] = 0;
	}

	void VtParser::Feed(const char32_t* cps, size_t count)
	{
		for (size_t i = 0; i < count; ++i)
		{
			const char32_t cp = cps[i];
			if (m_state == State::Ground && cp >= 0x20 && cp != 0x7F && (cp < 0x80 || cp > 0x9F))
			{
				m_handler.Print(cp);  // the fast path: plain text
				continue;
			}
			Dispatch(cp);
		}
	}

	void VtParser::Dispatch(char32_t cp)
	{
		// controls that act in every state (inside strings only CAN, SUB and ESC matter)
		const bool inString = m_state == State::OscString || m_state == State::StringIgnore || m_state == State::StringEsc;
		if (cp == 0x18 || cp == 0x1A) // CAN, SUB: the sequence is cancelled
		{
			if (m_state != State::Ground) ++m_nDropped;
			m_state = State::Ground;
			if (cp == 0x1A) m_handler.Print(0xFFFD);
			return;
		}
		if (cp == 0x1B && m_state != State::StringEsc)
		{
			if (inString) { m_stringState = m_state; m_state = State::StringEsc; return; }
			m_state = State::Escape;
			Clear();
			return;
		}
		// 8-bit controls (as code points U+0080..U+009F)
		if (cp >= 0x80 && cp <= 0x9F && !inString)
		{
			Clear();
			switch (cp)
			{
			case 0x9B: m_state = State::CsiEntry; return;
			case 0x9D: m_state = State::OscString; m_osc.clear(); m_bOscOverflow = false; return;
			case 0x90: case 0x98: case 0x9E: case 0x9F: m_state = State::StringIgnore; return;
			case 0x9C: m_state = State::Ground; return;
			default: m_state = State::Ground; m_handler.Execute(cp); return;
			}
		}

		switch (m_state)
		{
		case State::Ground:
			if (cp < 0x20) m_handler.Execute(cp);
			// DEL is ignored; other code points reach Print through the fast path
			break;

		case State::Escape:
			if (cp < 0x20) { m_handler.Execute(cp); break; }
			if (cp >= 0x20 && cp <= 0x2F) { m_intermediates[m_nIntermediates++] = static_cast<char>(cp); m_state = State::EscapeIntermediate; break; }
			switch (cp)
			{
			case '[': m_state = State::CsiEntry; Clear(); break;
			case ']': m_state = State::OscString; m_osc.clear(); m_bOscOverflow = false; break;
			case 'P': case 'X': case '^': case '_': m_state = State::StringIgnore; break;  // DCS, SOS, PM, APC: not supported, skipped
			default:
				if (cp >= 0x30 && cp <= 0x7E) m_handler.EscDispatch(m_intermediates, cp);
				else ++m_nDropped;
				m_state = State::Ground;
				break;
			}
			break;

		case State::EscapeIntermediate:
			if (cp < 0x20) { m_handler.Execute(cp); break; }
			if (cp >= 0x20 && cp <= 0x2F)
			{
				if (m_nIntermediates < 2) m_intermediates[m_nIntermediates++] = static_cast<char>(cp);
				break;
			}
			if (cp >= 0x30 && cp <= 0x7E) m_handler.EscDispatch(m_intermediates, cp);
			else ++m_nDropped;
			m_state = State::Ground;
			break;

		case State::CsiEntry:
		case State::CsiParam:
			if (cp < 0x20) { m_handler.Execute(cp); break; }
			if (cp >= '0' && cp <= '9')
			{
				if (!m_bParamStarted && m_params.count < Params::Max)  // the first digit opens a parameter
				{
					m_params.value[m_params.count] = 0;
					m_params.sub[m_params.count] = m_bNextSub;
					++m_params.count;
					m_bParamStarted = true;
					m_bNextSub = false;
				}
				if (m_bParamStarted)  // beyond Params::Max parameters the digits are ignored
				{
					int& v = m_params.value[m_params.count - 1];
					v = (std::min)(v * 10 + static_cast<int>(cp - '0'), 65535); // bounded: no overflow
				}
				m_state = State::CsiParam;
				break;
			}
			if (cp == ';' || cp == ':')
			{
				if (!m_bParamStarted && m_params.count < Params::Max)  // a missing parameter (";5" or "5;;7")
				{
					m_params.value[m_params.count] = -1;
					m_params.sub[m_params.count] = m_bNextSub;
					++m_params.count;
				}
				m_bParamStarted = false;
				m_bNextSub = (cp == ':');  // the next parameter is a sub-parameter of this one (38:2:r:g:b)
				m_state = State::CsiParam;
				break;
			}
			if (cp >= 0x3C && cp <= 0x3F)
			{
				if (m_state == State::CsiEntry && m_privateMarker == 0) m_privateMarker = static_cast<char>(cp);
				else m_state = State::CsiIgnore;
				break;
			}
			if (cp >= 0x20 && cp <= 0x2F) { m_intermediates[m_nIntermediates++] = static_cast<char>(cp); m_state = State::CsiIntermediate; break; }
			if (cp >= 0x40 && cp <= 0x7E) { m_handler.CsiDispatch(m_privateMarker, m_params, m_intermediates, cp); m_state = State::Ground; break; }
			++m_nDropped;
			m_state = State::CsiIgnore;
			break;

		case State::CsiIntermediate:
			if (cp < 0x20) { m_handler.Execute(cp); break; }
			if (cp >= 0x20 && cp <= 0x2F)
			{
				if (m_nIntermediates < 2) m_intermediates[m_nIntermediates++] = static_cast<char>(cp);
				else m_state = State::CsiIgnore;
				break;
			}
			if (cp >= 0x40 && cp <= 0x7E) { m_handler.CsiDispatch(m_privateMarker, m_params, m_intermediates, cp); m_state = State::Ground; break; }
			++m_nDropped;
			m_state = State::CsiIgnore;
			break;

		case State::CsiIgnore:
			if (cp < 0x20) { m_handler.Execute(cp); break; }
			if (cp >= 0x40 && cp <= 0x7E) { ++m_nDropped; m_state = State::Ground; }
			break;

		case State::OscString:
			if (cp == 0x07 || cp == 0x9C) // BEL or ST ends it
			{
				if (!m_bOscOverflow) m_handler.OscDispatch(m_osc); else ++m_nDropped;
				m_osc.clear();
				m_state = State::Ground;
				break;
			}
			if (cp < 0x20) break; // other controls inside a string are ignored
			if (m_osc.size() < MaxOscLength) m_osc.push_back(cp);
			else m_bOscOverflow = true;  // too long: kept out of memory, dropped at the end
			break;

		case State::StringIgnore:
			if (cp == 0x9C) m_state = State::Ground;  // DCS, SOS, PM, APC end with ST (ESC \ goes through StringEsc)
			break;

		case State::StringEsc:
			// ESC inside a string: ESC \ is the string terminator; anything else ends the string and starts an escape
			if (m_stringState == State::OscString)
			{
				if (!m_bOscOverflow) m_handler.OscDispatch(m_osc); else ++m_nDropped;
				m_osc.clear();
			}
			m_state = State::Ground;
			if (cp != '\\')
			{
				m_state = State::Escape;
				Clear();
				Dispatch(cp);
			}
			break;
		}
	}
}
