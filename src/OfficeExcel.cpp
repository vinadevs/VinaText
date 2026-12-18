/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// no precompiled header: tests/office builds this file alone

#include "OfficeExcel.h"
#include "Localization.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cwctype>

namespace Office
{
	namespace Excel
	{
		namespace
		{
			const uint32_t LOCAL_STRING = 0x80000000u;

			const char* const INDEXED[66] = {
				"000000", "FFFFFF", "FF0000", "00FF00", "0000FF", "FFFF00", "FF00FF", "00FFFF",
				"000000", "FFFFFF", "FF0000", "00FF00", "0000FF", "FFFF00", "FF00FF", "00FFFF",
				"800000", "008000", "000080", "808000", "800080", "008080", "C0C0C0", "808080",
				"9999FF", "993366", "FFFFCC", "CCFFFF", "660066", "FF8080", "0066CC", "CCCCFF",
				"000080", "FF00FF", "FFFF00", "00FFFF", "800080", "800000", "008080", "0000FF",
				"00CCFF", "CCFFFF", "CCFFCC", "FFFF99", "99CCFF", "FF99CC", "CC99FF", "FFCC99",
				"3366FF", "33CCCC", "99CC00", "FFCC00", "FF9900", "FF6600", "666699", "969696",
				"003366", "339966", "003300", "333300", "993300", "993366", "333399", "333333",
				"000000", "FFFFFF" };

			const wchar_t* BuiltinFormat(uint32_t id)
			{
				switch (id)
				{
				case 0: return L"General";
				case 1: return L"0";
				case 2: return L"0.00";
				case 3: return L"#,##0";
				case 4: return L"#,##0.00";
				case 5: return L"$#,##0_);($#,##0)";
				case 6: return L"$#,##0_);[Red]($#,##0)";
				case 7: return L"$#,##0.00_);($#,##0.00)";
				case 8: return L"$#,##0.00_);[Red]($#,##0.00)";
				case 9: return L"0%";
				case 10: return L"0.00%";
				case 11: return L"0.00E+00";
				case 12: return L"# ?/?";
				case 13: return L"# ??/??";
				case 14: return L"m/d/yyyy";
				case 15: return L"d-mmm-yy";
				case 16: return L"d-mmm";
				case 17: return L"mmm-yy";
				case 18: return L"h:mm AM/PM";
				case 19: return L"h:mm:ss AM/PM";
				case 20: return L"h:mm";
				case 21: return L"h:mm:ss";
				case 22: return L"m/d/yyyy h:mm";
				case 37: return L"#,##0 ;(#,##0)";
				case 38: return L"#,##0 ;[Red](#,##0)";
				case 39: return L"#,##0.00;(#,##0.00)";
				case 40: return L"#,##0.00;[Red](#,##0.00)";
				case 41: return L"_(* #,##0_);_(* (#,##0);_(* \"-\"_);_(@_)";
				case 42: return L"_($* #,##0_);_($* (#,##0);_($* \"-\"_);_(@_)";
				case 43: return L"_(* #,##0.00_);_(* (#,##0.00);_(* \"-\"??_);_(@_)";
				case 44: return L"_($* #,##0.00_);_($* (#,##0.00);_($* \"-\"??_);_(@_)";
				case 45: return L"mm:ss";
				case 46: return L"[h]:mm:ss";
				case 47: return L"mm:ss.0";
				case 48: return L"##0.0E+0";
				case 49: return L"@";
				default:
					if ((id >= 27 && id <= 36) || (id >= 50 && id <= 58)) return L"m/d/yyyy";   // East Asian date formats
					return L"General";
				}
			}

			Rgba ReadColor(const XmlNode* c, const Workbook& book, bool& has)
			{
				Rgba out;
				has = false;
				if (!c) return out;
				if (c->AttrBool(L"auto", false)) return out;
				if (const wchar_t* rgb = c->Attr(L"rgb")) { has = ParseHexColor(rgb, out); }
				else if (c->Attr(L"theme"))
				{
					static const wchar_t* const order[] = { L"lt1", L"dk1", L"lt2", L"dk2", L"accent1", L"accent2", L"accent3", L"accent4", L"accent5", L"accent6", L"hlink", L"folHlink" };
					const int t = c->AttrInt(L"theme", -1);
					if (t >= 0 && t < 12) { auto it = book.theme.colors.find(order[t]); if (it != book.theme.colors.end()) { out = it->second; has = true; } }
				}
				else if (c->Attr(L"indexed"))
				{
					const int i = c->AttrInt(L"indexed", -1);
					if (i >= 0 && i < static_cast<int>(book.indexedColors.size())) { out = book.indexedColors[i]; has = true; }
				}
				if (has && c->Attr(L"tint")) out = ApplyTint(out, (std::max)(-1.0, (std::min)(1.0, c->AttrDouble(L"tint", 0))));
				return out;
			}

			int BorderStyle(const std::wstring& s)
			{
				if (s.empty() || s == L"none") return 0;
				if (s == L"thin") return 1;
				if (s == L"medium" || s == L"mediumDashDot" || s == L"mediumDashDotDot" || s == L"slantDashDot") return 2;
				if (s == L"thick") return 3;
				if (s == L"dashed" || s == L"dashDot" || s == L"dashDotDot" || s == L"mediumDashed") return 4;
				if (s == L"dotted") return 5;
				if (s == L"double") return 6;
				if (s == L"hair") return 7;
				return 1;
			}

			bool ParseUInt(const wchar_t* s, uint32_t& out)
			{
				if (!s || !*s) return false;
				uint64_t v = 0;
				for (; *s; ++s)
				{
					if (*s < L'0' || *s > L'9') return false;
					v = v * 10 + (*s - L'0');
					if (v > 0xFFFFFFFFull) return false;
				}
				out = static_cast<uint32_t>(v);
				return true;
			}

			bool ParseRange(const std::wstring& text, Range& out)
			{
				const size_t colon = text.find(L':');
				uint32_t r1 = 0, c1 = 0, r2 = 0, c2 = 0;
				if (colon == std::wstring::npos)
				{
					if (!ParseAddress(text, r1, c1)) return false;
					out = { r1, c1, r1, c1 };
					return true;
				}
				if (!ParseAddress(text.substr(0, colon), r1, c1) || !ParseAddress(text.substr(colon + 1), r2, c2)) return false;
				out = { (std::min)(r1, r2), (std::min)(c1, c2), (std::max)(r1, r2), (std::max)(c1, c2) };
				return true;
			}

			// ---------------------------------------------------------------------------------- dates
			void CivilFromDays(long long z, int& y, int& m, int& d)
			{
				// days since 1970-01-01 -> date (proleptic Gregorian), H. Hinnant
				z += 719468;
				const long long era = (z >= 0 ? z : z - 146096) / 146097;
				const unsigned doe = static_cast<unsigned>(z - era * 146097);
				const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
				const long long yy = static_cast<long long>(yoe) + era * 400;
				const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
				const unsigned mp = (5 * doy + 2) / 153;
				d = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
				m = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
				y = static_cast<int>(yy + (m <= 2 ? 1 : 0));
			}

			struct DateParts { int year = 1900, month = 1, day = 1, weekday = 0, hour = 0, minute = 0, second = 0; double fraction = 0; double serial = 0; };

			bool SerialToDate(double serial, bool date1904, DateParts& p)
			{
				if (!std::isfinite(serial) || serial < 0 || serial > 2958465.99999) return false;   // up to 9999-12-31
				p.serial = serial;
				long long days = static_cast<long long>(std::floor(serial));
				double frac = serial - static_cast<double>(days);
				long long totalMs = static_cast<long long>(std::floor(frac * 86400000.0 + 0.5));
				if (totalMs >= 86400000) { totalMs -= 86400000; ++days; }
				const long long totalSeconds = totalMs / 1000;
				p.fraction = (totalMs % 1000) / 1000.0;
				p.hour = static_cast<int>(totalSeconds / 3600);
				p.minute = static_cast<int>((totalSeconds / 60) % 60);
				p.second = static_cast<int>(totalSeconds % 60);
				if (date1904)
				{
					CivilFromDays(days - 24107, p.year, p.month, p.day);              // serial 0 = 1904-01-01
					p.weekday = static_cast<int>(((days + 5) % 7 + 7) % 7);           // 1904-01-01 was a Friday
					return true;
				}
				if (days == 60) { p.year = 1900; p.month = 2; p.day = 29; p.weekday = 3; return true; }   // Excel's 1900 leap day
				if (days == 0) { p.year = 1900; p.month = 1; p.day = 0; p.weekday = 6; return true; }
				const long long civil = (days < 60 ? days : days - 1) - 25568;      // serial 1 = 1900-01-01
				CivilFromDays(civil, p.year, p.month, p.day);
				p.weekday = days < 60 ? static_cast<int>((days + 6) % 7) : static_cast<int>(((civil + 4) % 7 + 7) % 7);   // as Excel (Sunday = 0)
				return true;
			}

			const wchar_t* const MONTHS[12] = { L"January", L"February", L"March", L"April", L"May", L"June", L"July", L"August", L"September", L"October", L"November", L"December" };
			const wchar_t* const DAYS[7] = { L"Sunday", L"Monday", L"Tuesday", L"Wednesday", L"Thursday", L"Friday", L"Saturday" };

			// ---------------------------------------------------------------------------------- number formats
			enum TokenKind { T_LIT, T_DIGIT, T_DOT, T_COMMA, T_PERCENT, T_EXP, T_SLASH, T_TEXT, T_DATE, T_AMPM, T_GENERAL, T_ELAPSED };

			struct Token { TokenKind kind; std::wstring text; };

			struct Section
			{
				std::vector<Token> tokens;
				bool hasColor = false;
				Rgba color;
				bool hasCondition = false;
				std::wstring op;
				double operand = 0;
				bool isDate = false, isNumber = false, isText = false, isGeneral = false;
			};

			bool ColorName(const std::wstring& name, Rgba& c)
			{
				static const struct { const wchar_t* n; const char* hex; } colors[] = {
					{ L"black", "000000" }, { L"blue", "0000FF" }, { L"cyan", "00FFFF" }, { L"green", "00FF00" },
					{ L"magenta", "FF00FF" }, { L"red", "FF0000" }, { L"white", "FFFFFF" }, { L"yellow", "FFFF00" } };
				const std::wstring l = Lower(name);
				for (const auto& k : colors) if (l == k.n) { ParseHexColor(FromUtf8(k.hex), c); return true; }
				if (l.compare(0, 5, L"color") == 0)
				{
					const int i = _wtoi(l.c_str() + 5);
					if (i >= 1 && i <= 56) { ParseHexColor(FromUtf8(INDEXED[i + 7]), c); return true; }
				}
				return false;
			}

			Section ParseSection(const std::wstring& s)
			{
				Section sec;
				for (size_t i = 0; i < s.size(); ++i)
				{
					const wchar_t c = s[i];
					const wchar_t lc = static_cast<wchar_t>(towlower(c));
					if (c == L'"')
					{
						const size_t end = s.find(L'"', i + 1);
						sec.tokens.push_back({ T_LIT, s.substr(i + 1, (end == std::wstring::npos ? s.size() : end) - i - 1) });
						i = end == std::wstring::npos ? s.size() : end;
					}
					else if (c == L'\\') { if (i + 1 < s.size()) sec.tokens.push_back({ T_LIT, std::wstring(1, s[++i]) }); }
					else if (c == L'_') { if (i + 1 < s.size()) ++i; sec.tokens.push_back({ T_LIT, L" " }); }
					else if (c == L'*') { if (i + 1 < s.size()) ++i; }
					else if (c == L'[')
					{
						const size_t end = s.find(L']', i);
						if (end == std::wstring::npos) break;
						const std::wstring inner = s.substr(i + 1, end - i - 1);
						i = end;
						const std::wstring li = Lower(inner);
						Rgba color;
						if (!inner.empty() && inner[0] == L'$')
						{
							const size_t dash = inner.find(L'-');
							const std::wstring sym = inner.substr(1, dash == std::wstring::npos ? std::wstring::npos : dash - 1);
							if (!sym.empty()) sec.tokens.push_back({ T_LIT, sym });
						}
						else if (!li.empty() && (li[0] == L'h' || li[0] == L'm' || li[0] == L's') && li.find_first_not_of(li[0]) == std::wstring::npos)
						{
							sec.tokens.push_back({ T_ELAPSED, li });
							sec.isDate = true;
						}
						else if (!li.empty() && (li[0] == L'<' || li[0] == L'>' || li[0] == L'='))
						{
							size_t k = 0;
							while (k < li.size() && (li[k] == L'<' || li[k] == L'>' || li[k] == L'=')) ++k;
							sec.hasCondition = true;
							sec.op = li.substr(0, k);
							sec.operand = _wtof(li.c_str() + k);
						}
						else if (ColorName(inner, color)) { sec.hasColor = true; sec.color = color; }
					}
					else if (c == L'0' || c == L'#' || c == L'?') { sec.tokens.push_back({ T_DIGIT, std::wstring(1, c) }); sec.isNumber = true; }
					else if (c == L'.')
					{
						// .0 after seconds: fractions of a second
						if (!sec.tokens.empty() && sec.tokens.back().kind == T_DATE && towlower(sec.tokens.back().text[0]) == L's' && i + 1 < s.size() && s[i + 1] == L'0')
						{
							size_t k = i + 1;
							while (k < s.size() && s[k] == L'0') ++k;
							sec.tokens.push_back({ T_DATE, L"." + s.substr(i + 1, k - i - 1) });
							i = k - 1;
						}
						else sec.tokens.push_back({ T_DOT, L"." });
					}
					else if (c == L',') sec.tokens.push_back({ T_COMMA, L"," });
					else if (c == L'%') sec.tokens.push_back({ T_PERCENT, L"%" });
					else if ((c == L'E' || c == L'e') && i + 1 < s.size() && (s[i + 1] == L'+' || s[i + 1] == L'-'))
					{
						sec.tokens.push_back({ T_EXP, std::wstring(1, s[i + 1]) });
						++i;
					}
					else if (c == L'/' && sec.isNumber) sec.tokens.push_back({ T_SLASH, L"/" });
					else if (c == L'@') { sec.tokens.push_back({ T_TEXT, L"@" }); sec.isText = true; }
					else if (lc == L'g' && Lower(s.substr(i, 7)) == L"general") { sec.tokens.push_back({ T_GENERAL, L"" }); sec.isGeneral = true; i += 6; }
					else if ((lc == L'a') && (Lower(s.substr(i, 5)) == L"am/pm" || Lower(s.substr(i, 3)) == L"a/p"))
					{
						const bool full = Lower(s.substr(i, 5)) == L"am/pm";
						sec.tokens.push_back({ T_AMPM, full ? std::wstring(s.substr(i, 5)) : std::wstring(s.substr(i, 3)) });
						i += full ? 4 : 2;
						sec.isDate = true;
					}
					else if (lc == L'y' || lc == L'm' || lc == L'd' || lc == L'h' || lc == L's')
					{
						size_t k = i;
						while (k < s.size() && towlower(s[k]) == lc) ++k;
						sec.tokens.push_back({ T_DATE, std::wstring(k - i, lc) });
						i = k - 1;
						sec.isDate = true;
					}
					else sec.tokens.push_back({ T_LIT, std::wstring(1, c) });
				}
				if (sec.isDate) sec.isNumber = false;
				// m after h or before s is minutes
				for (size_t i = 0; i < sec.tokens.size(); ++i)
				{
					Token& t = sec.tokens[i];
					if (t.kind != T_DATE || t.text[0] != L'm' || t.text.size() > 2) continue;
					bool minute = false;
					for (size_t k = i; k-- > 0;)
					{
						if (sec.tokens[k].kind == T_DATE || sec.tokens[k].kind == T_ELAPSED) { minute = sec.tokens[k].text[0] == L'h' || sec.tokens[k].text[0] == L'[' || sec.tokens[k].text == L"h" || towlower(sec.tokens[k].text[0]) == L'h'; break; }
					}
					for (size_t k = i + 1; !minute && k < sec.tokens.size(); ++k)
					{
						if (sec.tokens[k].kind == T_DATE || sec.tokens[k].kind == T_ELAPSED) { minute = sec.tokens[k].text[0] == L's'; break; }
					}
					if (minute) t.text = t.text.size() == 1 ? L"M" : L"MM";   // upper case: minutes
				}
				return sec;
			}

			std::vector<std::wstring> SplitSections(const std::wstring& code)
			{
				std::vector<std::wstring> out;
				std::wstring cur;
				bool quote = false, bracket = false;
				for (size_t i = 0; i < code.size(); ++i)
				{
					const wchar_t c = code[i];
					if (c == L'"' && !bracket) quote = !quote;
					else if (c == L'[' && !quote) bracket = true;
					else if (c == L']' && !quote) bracket = false;
					else if (c == L'\\' && !quote && i + 1 < code.size()) { cur += c; cur += code[++i]; continue; }
					if (c == L';' && !quote && !bracket) { out.push_back(cur); cur.clear(); continue; }
					cur += c;
				}
				out.push_back(cur);
				return out;
			}

			std::wstring General(double v)
			{
				if (v == 0) return L"0";
				const double a = std::fabs(v);
				wchar_t buffer[64];
				if (a >= 1e11 || a < 1e-9)
				{
					swprintf_s(buffer, L"%.5E", v);
					std::wstring s = buffer;
					const size_t e = s.find(L'E');
					std::wstring mant = s.substr(0, e), exp = s.substr(e + 1);
					while (!mant.empty() && mant.back() == L'0') mant.pop_back();
					if (!mant.empty() && mant.back() == L'.') mant.pop_back();
					const wchar_t sign = exp[0];
					int n = _wtoi(exp.c_str() + 1);
					wchar_t eb[16];
					swprintf_s(eb, L"E%c%02d", sign, n);
					return mant + eb;
				}
				for (int precision = 10; precision >= 1; --precision)
				{
					swprintf_s(buffer, L"%.*f", (std::max)(0, precision - 1 - static_cast<int>(std::floor(std::log10(a)))), v);
					std::wstring s = buffer;
					if (s.find(L'.') != std::wstring::npos)
					{
						while (!s.empty() && s.back() == L'0') s.pop_back();
						if (!s.empty() && s.back() == L'.') s.pop_back();
					}
					if (s.size() <= 11 || precision == 1) return s;
				}
				return buffer;
			}

			std::wstring Group(const std::wstring& digits)
			{
				std::wstring out;
				const int n = static_cast<int>(digits.size());
				for (int i = 0; i < n; ++i)
				{
					out += digits[i];
					const int left = n - 1 - i;
					if (left > 0 && left % 3 == 0) out += L',';
				}
				return out;
			}

			std::wstring FormatDate(const Section& sec, double value, bool date1904)
			{
				DateParts p;
				if (!SerialToDate(value, date1904, p)) return std::wstring(static_cast<size_t>(11), L'#');
				bool hasAmPm = false;
				for (const Token& t : sec.tokens) if (t.kind == T_AMPM) hasAmPm = true;
				std::wstring out;
				wchar_t b[32];
				for (const Token& t : sec.tokens)
				{
					switch (t.kind)
					{
					case T_LIT: out += t.text; break;
					case T_COMMA: out += L','; break;
					case T_DOT: out += L'.'; break;
					case T_PERCENT: out += L'%'; break;
					case T_SLASH: out += L'/'; break;
					case T_DIGIT: out += t.text == L"#" ? L"" : L"0"; break;
					case T_AMPM:
					{
						const bool pm = p.hour >= 12;
						if (t.text.size() == 5) out += pm ? (iswupper(t.text[0]) ? L"PM" : L"pm") : (iswupper(t.text[0]) ? L"AM" : L"am");
						else out += pm ? (iswupper(t.text[0]) ? L"P" : L"p") : (iswupper(t.text[0]) ? L"A" : L"a");
						break;
					}
					case T_ELAPSED:
					{
						const double total = value;
						long long n = 0;
						if (t.text[0] == L'h') n = static_cast<long long>(std::floor(total * 24 + 1e-9));
						else if (t.text[0] == L'm') n = static_cast<long long>(std::floor(total * 1440 + 1e-9));
						else n = static_cast<long long>(std::floor(total * 86400 + 0.5));
						swprintf_s(b, L"%0*lld", static_cast<int>(t.text.size()), n);
						out += b;
						break;
					}
					case T_DATE:
					{
						const std::wstring& c = t.text;
						if (c[0] == L'.') { swprintf_s(b, L"%.*f", static_cast<int>(c.size() - 1), p.fraction); out += b + 1; break; }
						switch (c[0])
						{
						case L'y': swprintf_s(b, c.size() <= 2 ? L"%02d" : L"%04d", c.size() <= 2 ? p.year % 100 : p.year); out += b; break;
						case L'm':
							if (c.size() == 1) out += std::to_wstring(p.month);
							else if (c.size() == 2) { swprintf_s(b, L"%02d", p.month); out += b; }
							else if (c.size() == 3) out += std::wstring(MONTHS[p.month - 1]).substr(0, 3);
							else if (c.size() == 5) out += std::wstring(MONTHS[p.month - 1]).substr(0, 1);
							else out += MONTHS[p.month - 1];
							break;
						case L'd':
							if (c.size() == 1) out += std::to_wstring(p.day);
							else if (c.size() == 2) { swprintf_s(b, L"%02d", p.day); out += b; }
							else if (c.size() == 3) out += std::wstring(DAYS[p.weekday]).substr(0, 3);
							else out += DAYS[p.weekday];
							break;
						case L'h':
						{
							int h = p.hour;
							if (hasAmPm) { h %= 12; if (h == 0) h = 12; }
							swprintf_s(b, c.size() == 1 ? L"%d" : L"%02d", h);
							out += b;
							break;
						}
						case L'M': swprintf_s(b, c.size() == 1 ? L"%d" : L"%02d", p.minute); out += b; break;
						case L's': swprintf_s(b, c.size() == 1 ? L"%d" : L"%02d", p.second); out += b; break;
						}
						break;
					}
					default: break;
					}
				}
				return out;
			}

			std::wstring FormatNumberSection(const Section& sec, double value, bool bSign)
			{
				const std::vector<Token>& tk = sec.tokens;
				int percent = 0;
				bool exponent = false, fraction = false;
				size_t firstDigit = tk.size(), lastDigit = 0, dot = tk.size();
				for (size_t i = 0; i < tk.size(); ++i)
				{
					if (tk[i].kind == T_PERCENT) ++percent;
					else if (tk[i].kind == T_EXP) exponent = true;
					else if (tk[i].kind == T_SLASH) fraction = true;
					else if (tk[i].kind == T_DOT && dot == tk.size() && firstDigit != tk.size()) dot = i;
					else if (tk[i].kind == T_DOT && dot == tk.size()) dot = i;
					if (tk[i].kind == T_DIGIT) { if (firstDigit == tk.size()) firstDigit = i; lastDigit = i; }
				}
				double v = std::fabs(value) * std::pow(100.0, percent);
				// commas right after the last digit placeholder divide by 1000
				int scale = 0;
				for (size_t i = lastDigit + 1; i < tk.size() && tk[i].kind == T_COMMA; ++i) ++scale;
				if (dot != tk.size() && dot > lastDigit) scale = 0;
				v /= std::pow(1000.0, scale);
				bool grouping = false;
				for (size_t i = firstDigit; i < lastDigit && i < tk.size(); ++i) if (tk[i].kind == T_COMMA && (dot == tk.size() || i < dot)) grouping = true;

				std::wstring out;
				if (bSign && value < 0) out += L'-';
				if (fraction)
				{
					// "# ?/?": whole part, numerator / denominator (best approximation)
					size_t slash = 0;
					for (size_t i = 0; i < tk.size(); ++i) if (tk[i].kind == T_SLASH) { slash = i; break; }
					int denDigits = 0;
					std::wstring fixedDen;
					for (size_t i = slash + 1; i < tk.size(); ++i)
					{
						if (tk[i].kind == T_DIGIT) ++denDigits;
						else if (tk[i].kind == T_LIT && iswdigit(tk[i].text[0])) fixedDen += tk[i].text;
						else break;
					}
					bool hasWhole = false;
					for (size_t i = 0; i < slash; ++i) if (tk[i].kind == T_LIT && tk[i].text == L" ") { hasWhole = true; break; }
					double whole = hasWhole ? std::floor(v) : 0;
					double rest = v - whole;
					long long bestN = 0, bestD = 1;
					if (!fixedDen.empty()) { bestD = (std::max)(1LL, _wtoll(fixedDen.c_str())); bestN = static_cast<long long>(std::floor(rest * bestD + 0.5)); }
					else
					{
						const long long maxD = static_cast<long long>(std::pow(10.0, (std::max)(1, (std::min)(denDigits, 4)))) - 1;
						double bestErr = 2;
						for (long long d = 1; d <= maxD; ++d)
						{
							const long long n = static_cast<long long>(std::floor(rest * d + 0.5));
							const double err = std::fabs(rest - static_cast<double>(n) / d);
							if (err < bestErr - 1e-12) { bestErr = err; bestN = n; bestD = d; }
						}
					}
					if (bestN == bestD && hasWhole) { whole += 1; bestN = 0; }
					std::wstring w = hasWhole && whole > 0 ? std::to_wstring(static_cast<long long>(whole)) : std::wstring();
					if (bestN == 0) return out + (w.empty() ? L"0" : w);
					return out + w + (w.empty() ? L"" : L" ") + std::to_wstring(bestN) + L"/" + std::to_wstring(bestD);
				}
				int intZeros = 0, intPlaces = 0, decZeros = 0, decPlaces = 0, expPlaces = 0;
				std::vector<wchar_t> decPattern;
				bool afterExp = false;
				for (size_t i = 0; i < tk.size(); ++i)
				{
					if (tk[i].kind == T_EXP) { afterExp = true; continue; }
					if (tk[i].kind != T_DIGIT) continue;
					if (afterExp) { ++expPlaces; continue; }
					if (dot != tk.size() && i > dot) { ++decPlaces; decPattern.push_back(tk[i].text[0]); if (tk[i].text[0] == L'0') decZeros = decPlaces; }
					else { ++intPlaces; if (tk[i].text[0] == L'0' || tk[i].text[0] == L'?') ++intZeros; }
				}
				int exp10 = 0;
				if (exponent && v != 0)
				{
					exp10 = static_cast<int>(std::floor(std::log10(v)));
					if (intPlaces > 1) exp10 -= ((exp10 % intPlaces) + intPlaces) % intPlaces;   // engineering formats (##0.0E+0)
					else exp10 -= (intPlaces > 0 ? intPlaces - 1 : 0);
					v /= std::pow(10.0, exp10);
				}
				// half away from zero, as Excel (printf rounds exact halves to even)
				auto roundTo = [](double x, int places) -> double
				{
					if (places > 15) return x;
					const double m = std::pow(10.0, places), y = x * m;
					if (!(y < 1e15)) return x;
					double f = std::floor(y);
					if (y - f >= 0.5 - 1e-9 * (std::max)(1.0, y)) f += 1;
					return f / m;
				};
				v = roundTo(v, decPlaces);
				wchar_t buffer[400];
				swprintf_s(buffer, L"%.*f", (std::min)(decPlaces, 30), v);
				std::wstring num = buffer;
				if (exponent && v >= 10 && intPlaces <= 1)
				{
					v = roundTo(v / 10, decPlaces); ++exp10;
					swprintf_s(buffer, L"%.*f", (std::min)(decPlaces, 30), v);
					num = buffer;
				}
				const size_t p = num.find(L'.');
				std::wstring ip = p == std::wstring::npos ? num : num.substr(0, p);
				std::wstring fp = p == std::wstring::npos ? std::wstring() : num.substr(p + 1);
				if (ip == L"0" && intZeros == 0) ip.clear();
				while (static_cast<int>(ip.size()) < intZeros) ip.insert(ip.begin(), L'0');
				// optional decimals: trailing zeros beyond the required ones are removed ('?' becomes a space)
				std::wstring dec;
				for (int i = 0; i < decPlaces && i < static_cast<int>(fp.size()); ++i) dec += fp[i];
				for (int i = decPlaces - 1; i >= decZeros && i >= 0 && i < static_cast<int>(dec.size()); --i)
				{
					if (dec[i] != L'0') break;
					if (decPattern[i] == L'?') dec[i] = L' ';
					else dec.erase(i, 1);
				}
				if (grouping) ip = Group(ip);
				// literals around the number are kept where they are
				bool intDone = false, decDone = false, expDone = false;
				afterExp = false;
				for (size_t i = 0; i < tk.size(); ++i)
				{
					const Token& t = tk[i];
					switch (t.kind)
					{
					case T_LIT: out += t.text; break;
					case T_PERCENT: out += L'%'; break;
					case T_DOT: if (i == dot && (!dec.empty() || decZeros > 0 || decPlaces == 0)) out += L'.'; else if (i == dot && decPlaces > 0 && dec.empty()) out += L'.'; break;
					case T_COMMA: break;
					case T_EXP:
					{
						afterExp = true;
						wchar_t eb[32];
						const wchar_t sign = exp10 < 0 ? L'-' : (t.text == L"+" ? L'+' : 0);
						swprintf_s(eb, L"%0*d", (std::max)(1, expPlaces), std::abs(exp10));
						out += L'E';
						if (sign) out += sign;
						out += eb;
						expDone = true;
						break;
					}
					case T_DIGIT:
						if (afterExp) break;
						if (dot != tk.size() && i > dot) { if (!decDone) { out += dec; decDone = true; } }
						else if (!intDone) { out += ip; intDone = true; }
						break;
					default: break;
					}
				}
				(void)expDone;
				return out;
			}
		}

		// ================================================================================================ formats

		std::wstring Styles::FormatCode(uint32_t numFmt) const
		{
			auto it = numFmts.find(numFmt);
			if (it != numFmts.end()) return it->second;
			return BuiltinFormat(numFmt);
		}

		std::wstring FormatValue(double value, const std::wstring& code, bool date1904, Rgba* pColor, bool* pHasColor)
		{
			if (pHasColor) *pHasColor = false;
			if (!std::isfinite(value)) return L"#NUM!";
			if (code.empty() || Lower(code) == L"general") return General(value);
			std::vector<std::wstring> parts = SplitSections(code);
			std::vector<Section> secs;
			for (size_t i = 0; i < parts.size() && i < 4; ++i) secs.push_back(ParseSection(parts[i]));
			size_t index = 0;
			bool bSign = true;
			bool anyCondition = false;
			for (const Section& s : secs) anyCondition |= s.hasCondition;
			if (anyCondition)
			{
				auto test = [&](const Section& s) -> bool
				{
					if (s.op == L"<") return value < s.operand;
					if (s.op == L"<=") return value <= s.operand;
					if (s.op == L">") return value > s.operand;
					if (s.op == L">=") return value >= s.operand;
					if (s.op == L"=") return value == s.operand;
					if (s.op == L"<>") return value != s.operand;
					return false;
				};
				index = secs.size() > 2 ? 2 : (secs.size() - 1);
				for (size_t i = 0; i < secs.size() && i < 2; ++i) if (secs[i].hasCondition && test(secs[i])) { index = i; break; }
				bSign = value < 0 && !secs[index].hasCondition;
			}
			else if (value < 0 && secs.size() >= 2) { index = 1; bSign = false; }
			else if (value == 0 && secs.size() >= 3) index = 2;
			const Section& sec = secs[index];
			if (sec.isText && !sec.isNumber && !sec.isDate) return FormatText(General(value), parts[index]);
			if (pColor && sec.hasColor) { *pColor = sec.color; if (pHasColor) *pHasColor = true; }
			if (sec.isGeneral)
			{
				std::wstring out;
				for (const Token& t : sec.tokens) out += t.kind == T_LIT ? t.text : (t.kind == T_GENERAL ? General(bSign ? value : std::fabs(value)) : std::wstring());
				return out;
			}
			if (sec.isDate) return FormatDate(sec, value, date1904);
			if (!sec.isNumber)
			{
				std::wstring out;
				if (bSign && value < 0) out += L'-';
				for (const Token& t : sec.tokens) if (t.kind == T_LIT) out += t.text;
				return out;
			}
			return FormatNumberSection(sec, value, bSign);
		}

		std::wstring FormatText(const std::wstring& text, const std::wstring& code)
		{
			std::vector<std::wstring> parts = SplitSections(code);
			const std::wstring* textSection = nullptr;
			if (parts.size() >= 4) textSection = &parts[3];
			else if (parts.size() == 1 && parts[0].find(L'@') != std::wstring::npos) textSection = &parts[0];
			if (!textSection) return text;
			const Section sec = ParseSection(*textSection);
			std::wstring out;
			for (const Token& t : sec.tokens)
			{
				if (t.kind == T_LIT) out += t.text;
				else if (t.kind == T_TEXT) out += text;
			}
			return out;
		}

		// ================================================================================================ addresses

		std::wstring ColumnName(uint32_t col)
		{
			std::wstring s;
			uint64_t n = static_cast<uint64_t>(col) + 1;
			while (n > 0) { const uint64_t r = (n - 1) % 26; s.insert(s.begin(), static_cast<wchar_t>(L'A' + r)); n = (n - 1) / 26; }
			return s;
		}

		std::wstring Address(uint32_t row, uint32_t col) { return ColumnName(col) + std::to_wstring(static_cast<uint64_t>(row) + 1); }

		bool ParseAddress(const std::wstring& text, uint32_t& row, uint32_t& col)
		{
			size_t i = 0;
			const std::wstring t = Trim(text);
			if (i < t.size() && t[i] == L'$') ++i;
			uint64_t c = 0;
			size_t letters = 0;
			while (i < t.size() && iswalpha(t[i]) && t[i] < 128) { c = c * 26 + (towupper(t[i]) - L'A' + 1); ++i; if (++letters > 3) return false; }
			if (letters == 0) return false;
			if (i < t.size() && t[i] == L'$') ++i;
			uint64_t r = 0;
			size_t digits = 0;
			while (i < t.size() && iswdigit(t[i])) { r = r * 10 + (t[i] - L'0'); ++i; if (++digits > 7) return false; }
			if (digits == 0 || i != t.size() || r == 0 || c == 0 || c > 16384 || r > 1048576) return false;
			row = static_cast<uint32_t>(r - 1);
			col = static_cast<uint32_t>(c - 1);
			return true;
		}

		std::wstring ShiftFormula(const std::wstring& f, int rows, int cols)
		{
			if (rows == 0 && cols == 0) return f;
			std::wstring out;
			size_t i = 0;
			auto isNameChar = [](wchar_t c) { return iswalnum(c) || c == L'_' || c == L'.' || c == L'\\'; };
			while (i < f.size())
			{
				const wchar_t c = f[i];
				if (c == L'"')   // string literal
				{
					size_t j = i + 1;
					while (j < f.size()) { if (f[j] == L'"') { if (j + 1 < f.size() && f[j + 1] == L'"') { j += 2; continue; } break; } ++j; }
					out.append(f, i, (std::min)(f.size(), j + 1) - i);
					i = j + 1;
					continue;
				}
				if (c == L'\'')  // quoted sheet name
				{
					size_t j = i + 1;
					while (j < f.size()) { if (f[j] == L'\'') { if (j + 1 < f.size() && f[j + 1] == L'\'') { j += 2; continue; } break; } ++j; }
					out.append(f, i, (std::min)(f.size(), j + 1) - i);
					i = j + 1;
					continue;
				}
				if (c == L'$' || iswalpha(c))
				{
					// a possible reference: [$]letters[$]digits, not part of a longer name, not a function
					const bool prevName = i > 0 && isNameChar(f[i - 1]);
					size_t j = i;
					bool colAbs = false, rowAbs = false;
					if (f[j] == L'$') { colAbs = true; ++j; }
					const size_t ls = j;
					while (j < f.size() && iswalpha(f[j]) && f[j] < 128) ++j;
					const size_t le = j;
					if (j < f.size() && f[j] == L'$') { rowAbs = true; ++j; }
					const size_t ds = j;
					while (j < f.size() && iswdigit(f[j])) ++j;
					const size_t de = j;
					const bool nextName = j < f.size() && (isNameChar(f[j]) || f[j] == L'(');
					if (!prevName && le > ls && le - ls <= 3 && de > ds && !nextName)
					{
						uint32_t r = 0, cc = 0;
						if (ParseAddress(f.substr(i, de - i), r, cc))
						{
							long long nr = static_cast<long long>(r) + (rowAbs ? 0 : rows);
							long long nc = static_cast<long long>(cc) + (colAbs ? 0 : cols);
							if (nr < 0 || nc < 0 || nr >= 1048576 || nc >= 16384) out += L"#REF!";
							else out += (colAbs ? L"$" : L"") + ColumnName(static_cast<uint32_t>(nc)) + (rowAbs ? L"$" : L"") + std::to_wstring(nr + 1);
							i = de;
							continue;
						}
					}
					// not a reference: copy the name
					size_t k = i;
					if (f[k] == L'$') ++k;
					while (k < f.size() && isNameChar(f[k])) ++k;
					out.append(f, i, (std::max)(k, i + 1) - i);
					i = (std::max)(k, i + 1);
					continue;
				}
				out += c;
				++i;
			}
			return out;
		}

		double ColumnWidthPixels(double width)
		{
			if (width <= 0) return 0;
			const double mdw = 7.0;
			return std::floor(((256.0 * width + std::floor(128.0 / mdw)) / 256.0) * mdw);
		}

		// ================================================================================================ sheet access

		const Row* Sheet::FindRow(uint32_t r) const
		{
			auto it = std::lower_bound(rows.begin(), rows.end(), r, [](const Row& a, uint32_t v) { return a.index < v; });
			return (it != rows.end() && it->index == r) ? &*it : nullptr;
		}

		const Cell* Sheet::FindCell(uint32_t r, uint32_t c) const
		{
			const Row* row = FindRow(r);
			if (!row) return nullptr;
			auto it = std::lower_bound(row->cells.begin(), row->cells.end(), c, [](const Cell& a, uint32_t v) { return a.col < v; });
			return (it != row->cells.end() && it->col == c) ? &*it : nullptr;
		}

		const Column* Sheet::FindColumn(uint32_t c) const
		{
			auto it = std::upper_bound(columns.begin(), columns.end(), c, [](uint32_t v, const Column& a) { return v < a.min; });
			if (it == columns.begin()) return nullptr;
			--it;
			return (c >= it->min && c <= it->max) ? &*it : nullptr;
		}

		const Range* Sheet::MergeAt(uint32_t r, uint32_t c) const
		{
			for (const Range& m : merges) if (r >= m.r1 && r <= m.r2 && c >= m.c1 && c <= m.c2) return &m;
			return nullptr;
		}

		std::wstring Sheet::Comment(uint32_t r, uint32_t c) const
		{
			auto it = comments.find((static_cast<uint64_t>(r) << 32) | c);
			return it == comments.end() ? std::wstring() : it->second;
		}

		const Link* Sheet::LinkAt(uint32_t r, uint32_t c) const
		{
			for (const Link& l : links) if (l.row == r && l.col == c) return &l;
			return nullptr;
		}

		std::wstring CellText(const Workbook& book, const Sheet& sheet, const Cell& cell)
		{
			switch (cell.type)
			{
			case CellType::Text:
			case CellType::DateText:
				if (cell.text & LOCAL_STRING) { const uint32_t i = cell.text & ~LOCAL_STRING; return i < sheet.strings.size() ? sheet.strings[i] : std::wstring(); }
				return cell.text < book.sharedStrings.size() ? book.sharedStrings[cell.text] : std::wstring();
			case CellType::Number: return General(cell.number);
			case CellType::Boolean: return cell.number != 0 ? L"TRUE" : L"FALSE";
			case CellType::Error: { const size_t i = static_cast<size_t>(cell.number); return i < sheet.strings.size() ? sheet.strings[i] : std::wstring(L"#VALUE!"); }
			default: return std::wstring();
			}
		}

		Display FormatCell(const Workbook& book, const Sheet& sheet, const Cell& cell)
		{
			Display d;
			const Xf& xf = book.styles.GetXf(cell.xf);
			const std::wstring code = book.styles.FormatCode(xf.numFmt);
			switch (cell.type)
			{
			case CellType::Number:
				d.text = FormatValue(cell.number, code, book.date1904, &d.color, &d.hasColor);
				d.align = H_RIGHT;
				break;
			case CellType::Text:
				d.text = FormatText(CellText(book, sheet, cell), code);
				d.align = H_LEFT;
				break;
			case CellType::DateText:
				d.text = CellText(book, sheet, cell);
				d.align = H_RIGHT;
				break;
			case CellType::Boolean:
			case CellType::Error:
				d.text = CellText(book, sheet, cell);
				d.align = H_CENTER;
				break;
			default: break;
			}
			if (xf.h != H_GENERAL) d.align = xf.h;
			return d;
		}

		std::wstring FormulaText(const Sheet& sheet, uint32_t row, const Cell& cell)
		{
			if (!cell.formula || cell.formula > sheet.formulas.size()) return std::wstring();
			const Formula& f = sheet.formulas[cell.formula - 1];
			std::wstring text = (cell.flags & FLAG_SHARED) ? ShiftFormula(f.text, static_cast<int>(row) - static_cast<int>(f.row), static_cast<int>(cell.col) - static_cast<int>(f.col)) : f.text;
			return (cell.flags & FLAG_ARRAY) ? L"{=" + text + L"}" : L"=" + text;
		}

		// ================================================================================================ loading

		bool LoadWorkbook(const std::shared_ptr<Package>& package, const CancelFlag& cancel, Workbook& out, Status& st)
		{
			if (!package || package->MainKind() != Kind::Excel) { st.Set(Error::WrongKind, Loc::T("office.the_file_is_not_an_excel_workbook", L"The file is not an Excel workbook.")); return false; }
			try
			{
				out.package = package;
				const std::string main = package->MainPart();
				XmlDocument doc;
				if (!package->ReadXml(main, doc, st, cancel)) return false;
				const XmlNode* root = doc.Root();
				if (const XmlNode* pr = root->Child(L"workbookPr")) out.date1904 = pr->AttrBool(L"date1904", false);
				if (const XmlNode* views = root->Child(L"bookViews")) if (const XmlNode* v = views->Child(L"workbookView")) out.activeSheet = (std::max)(0, v->AttrInt(L"activeTab", 0));
				const XmlNode* sheets = root->Child(L"sheets");
				if (!sheets) { st.Set(Error::Corrupt, Loc::T("office.the_workbook_has_no_sheets", L"The workbook has no sheets.")); return false; }
				for (const XmlNode* s : sheets->children)
				{
					if (s->name != L"sheet") continue;
					if (out.sheets.size() >= package->GetLimits().maxSheets) { out.warnings.push_back(Loc::W("office.only_the_first_sheets_are_shown", L"Only the first {1} {1|sheet|sheets} are shown.", out.sheets.size())); break; }
					SheetInfo info;
					info.name = s->AttrOr(L"name", L"Sheet");
					const std::wstring state = s->AttrOr(L"state", L"visible");
					info.state = state == L"hidden" ? 1 : (state == L"veryHidden" ? 2 : 0);
					Relationship rel;
					if (package->FindRelationship(main, ToUtf8(s->AttrOr(L"r:id")), rel) && !rel.external)
					{
						info.part = rel.target;
						info.chartsheet = rel.type == "chartsheet";
						if (rel.type == "macrosheet" || rel.type == "dialogsheet") out.warnings.push_back(Loc::T("office.excel_4_0_macro_and_dialog_sheets_are_not", L"Excel 4.0 macro and dialog sheets are not shown (and never run)."));
					}
					out.sheets.push_back(info);
				}
				if (out.sheets.empty()) { st.Set(Error::Corrupt, Loc::T("office.the_workbook_has_no_sheets", L"The workbook has no sheets.")); return false; }
				if (out.activeSheet >= static_cast<int>(out.sheets.size())) out.activeSheet = 0;
				// theme and the standard palette
				{
					auto t = package->RelationshipsOfType(main, "theme");
					out.theme = ReadTheme(*package, t.empty() ? std::string() : t[0].target);
				}
				for (const char* hex : INDEXED) { Rgba c; ParseHexColor(FromUtf8(hex), c); out.indexedColors.push_back(c); }
				// shared strings (streamed: the part can be large)
				for (const Relationship& r : package->RelationshipsOfType(main, "sharedStrings"))
				{
					std::string bytes;
					if (!package->Read(r.target, bytes, st)) return false;
					XmlStream x(bytes, package->GetLimits());
					std::wstring cur;
					int phonetic = 0;
					bool inSi = false, inT = false;
					unsigned long long n = 0;
					for (XmlStream::Event e = x.Next(); e != XmlStream::Done; e = x.Next())
					{
						if (e == XmlStream::Failed) { st.Set(Error::Corrupt, x.ErrorText()); return false; }
						if ((++n & 0xFFFF) == 0 && IsCancelled(cancel)) { st.Set(Error::Cancelled, Loc::T("common.cancelled", L"Cancelled.")); return false; }
						if (e == XmlStream::Start)
						{
							if (x.Name() == L"si") { inSi = true; cur.clear(); }
							else if (x.Name() == L"rPh") ++phonetic;
							else if (x.Name() == L"t") inT = true;
						}
						else if (e == XmlStream::End)
						{
							if (x.Name() == L"si")
							{
								inSi = false;
								if (out.sharedStrings.size() >= package->GetLimits().maxSharedStrings) { st.Set(Error::LimitExceeded, Loc::T("office.the_workbook_has_too_many_different_texts", L"The workbook has too many different texts.")); return false; }
								out.sharedStrings.push_back(cur);
							}
							else if (x.Name() == L"rPh") --phonetic;
							else if (x.Name() == L"t") inT = false;
						}
						else if (e == XmlStream::Text && inSi && inT && phonetic == 0) cur += x.Value();
					}
					break;
				}
				// styles
				for (const Relationship& r : package->RelationshipsOfType(main, "styles"))
				{
					XmlDocument sd;
					Status sst;
					if (!package->ReadXml(r.target, sd, sst, cancel)) { out.warnings.push_back(Loc::T("office.the_cell_formats_could_not_be_read_values_are", L"The cell formats could not be read: values are shown without formatting.")); break; }
					const XmlNode* s = sd.Root();
					if (const XmlNode* colors = s->Child(L"colors"))
						if (const XmlNode* idx = colors->Child(L"indexedColors"))
						{
							out.indexedColors.clear();
							for (const XmlNode* c : idx->children) { Rgba col; if (ParseHexColor(c->AttrOr(L"rgb"), col)) out.indexedColors.push_back(col); }
							while (out.indexedColors.size() < 66) { Rgba c; ParseHexColor(FromUtf8(INDEXED[out.indexedColors.size()]), c); out.indexedColors.push_back(c); }
						}
					if (const XmlNode* nf = s->Child(L"numFmts"))
						for (const XmlNode* f : nf->children) out.styles.numFmts[static_cast<uint32_t>(f->AttrInt(L"numFmtId", 0))] = f->AttrOr(L"formatCode", L"General");
					if (const XmlNode* fonts = s->Child(L"fonts"))
						for (const XmlNode* f : fonts->children)
						{
							Font font;
							for (const XmlNode* c : f->children)
							{
								if (c->name == L"b") font.bold = c->AttrBool(L"val", true);
								else if (c->name == L"i") font.italic = c->AttrBool(L"val", true);
								else if (c->name == L"strike") font.strike = c->AttrBool(L"val", true);
								else if (c->name == L"u") font.underline = c->AttrOr(L"val", L"single") == L"double" ? 2 : (c->AttrOr(L"val", L"single") == L"none" ? 0 : 1);
								else if (c->name == L"sz") font.size = (std::max)(1.0, (std::min)(409.0, c->AttrDouble(L"val", 11)));
								else if (c->name == L"name") font.name = c->AttrOr(L"val", L"Calibri");
								else if (c->name == L"color") font.color = ReadColor(c, out, font.hasColor);
							}
							out.styles.fonts.push_back(font);
						}
					if (const XmlNode* fills = s->Child(L"fills"))
						for (const XmlNode* f : fills->children)
						{
							Fill fill;
							if (const XmlNode* p = f->Child(L"patternFill"))
							{
								const std::wstring type = p->AttrOr(L"patternType", L"none");
								if (type != L"none" && type != L"gray125" && type != L"gray0625")
								{
									bool has = false;
									Rgba c = ReadColor(p->Child(type == L"solid" ? L"fgColor" : L"fgColor"), out, has);
									if (!has) c = ReadColor(p->Child(L"bgColor"), out, has);
									fill.solid = has;
									fill.color = c;
								}
							}
							else if (const XmlNode* g = f->Child(L"gradientFill"))
							{
								if (const XmlNode* stop = g->Child(L"stop")) { bool has = false; fill.color = ReadColor(stop->Child(L"color"), out, has); fill.solid = has; }
							}
							out.styles.fills.push_back(fill);
						}
					if (const XmlNode* borders = s->Child(L"borders"))
						for (const XmlNode* b : borders->children)
						{
							Borders bd;
							auto side = [&](const wchar_t* a, const wchar_t* alt) -> BorderSide
							{
								BorderSide sd2;
								const XmlNode* n = b->Child(a);
								if (!n && alt) n = b->Child(alt);
								if (!n) return sd2;
								sd2.style = BorderStyle(n->AttrOr(L"style"));
								bool has = false;
								sd2.color = ReadColor(n->Child(L"color"), out, has);
								return sd2;
							};
							bd.left = side(L"left", L"start");
							bd.right = side(L"right", L"end");
							bd.top = side(L"top", nullptr);
							bd.bottom = side(L"bottom", nullptr);
							out.styles.borders.push_back(bd);
						}
					if (const XmlNode* xfs = s->Child(L"cellXfs"))
						for (const XmlNode* x : xfs->children)
						{
							Xf xf;
							xf.numFmt = static_cast<uint32_t>((std::max)(0, x->AttrInt(L"numFmtId", 0)));
							xf.font = static_cast<uint32_t>((std::max)(0, x->AttrInt(L"fontId", 0)));
							xf.fill = static_cast<uint32_t>((std::max)(0, x->AttrInt(L"fillId", 0)));
							xf.border = static_cast<uint32_t>((std::max)(0, x->AttrInt(L"borderId", 0)));
							if (const XmlNode* a = x->Child(L"alignment"))
							{
								const std::wstring h = a->AttrOr(L"horizontal", L"general");
								xf.h = h == L"left" ? H_LEFT : h == L"center" ? H_CENTER : h == L"right" ? H_RIGHT : h == L"fill" ? H_FILL : h == L"justify" ? H_JUSTIFY
									: h == L"centerContinuous" ? H_CENTER_ACROSS : h == L"distributed" ? H_DISTRIBUTED : H_GENERAL;
								const std::wstring v = a->AttrOr(L"vertical", L"bottom");
								xf.v = v == L"top" ? V_TOP : (v == L"center" || v == L"justify" || v == L"distributed") ? V_CENTER : V_BOTTOM;
								xf.wrap = a->AttrBool(L"wrapText", false);
								xf.indent = (std::max)(0, (std::min)(250, a->AttrInt(L"indent", 0)));
								xf.rotation = a->AttrInt(L"textRotation", 0);
							}
							out.styles.xfs.push_back(xf);
						}
					break;
				}
				if (package->HasMacros()) out.warnings.push_back(Loc::T("office.the_workbook_contains_macros_they_are_never", L"The workbook contains macros. They are never run."));
				for (const Relationship& r : package->Relationships(main))
				{
					if (r.type == "externalLink") { out.warnings.push_back(Loc::T("office.the_workbook_refers_to_other_workbooks_those", L"The workbook refers to other workbooks: those links are not updated (the stored values are shown).")); break; }
				}
				for (const Relationship& r : package->Relationships(main))
				{
					if (r.type == "connections") { out.warnings.push_back(Loc::T("office.the_workbook_has_data_connections_they_are", L"The workbook has data connections. They are never refreshed.")); break; }
				}
				return true;
			}
			catch (const std::bad_alloc&)
			{
				st.Set(Error::OutOfMemory, Loc::T("office.there_is_not_enough_memory_to_open_the_2", L"There is not enough memory to open the workbook."));
				return false;
			}
		}

		bool LoadSheet(const Workbook& book, size_t index, const CancelFlag& cancel, Sheet& out, Status& st)
		{
			if (index >= book.sheets.size()) { st.Set(Error::MissingPart, Loc::T("office.the_sheet_does_not_exist", L"The sheet does not exist.")); return false; }
			const SheetInfo& info = book.sheets[index];
			if (info.part.empty()) { st.Set(Error::MissingPart, Loc::T("office.the_sheets_content_is_missing_from_the_file", L"The sheet's content is missing from the file.")); return false; }
			Package& package = *book.package;
			const Limits& limits = package.GetLimits();
			try
			{
				if (info.chartsheet) { out.hasCharts = true; return true; }
				std::string bytes;
				if (!package.Read(info.part, bytes, st)) return false;
				XmlStream x(bytes, limits);
				std::map<uint32_t, uint32_t> sharedMasters;   // si -> formula index
				Row row;
				bool inRow = false, inCell = false, inValue = false, inFormula = false, inInline = false, inT = false, inData = false;
				int phonetic = 0;
				Cell cell;
				std::wstring cellType, value, formula, inlineText;
				std::wstring fType, fRef;
				uint32_t fSi = 0;
				bool fHasSi = false;
				uint32_t nextRow = 0, nextCol = 0;
				uint32_t cellRow = 0;
				bool rowsSorted = true;
				bool cellSkip = false;
				unsigned long long events = 0;
				for (XmlStream::Event e = x.Next(); e != XmlStream::Done; e = x.Next())
				{
					if (e == XmlStream::Failed) { st.Set(Error::Corrupt, x.ErrorText()); return false; }
					if ((++events & 0xFFFF) == 0 && IsCancelled(cancel)) { st.Set(Error::Cancelled, Loc::T("common.cancelled", L"Cancelled.")); return false; }
					const std::wstring& name = x.Name();
					if (e == XmlStream::Start)
					{
						if (inCell)
						{
							if (name == L"v") { inValue = true; value.clear(); }
							else if (name == L"f")
							{
								inFormula = true;
								formula.clear();
								fType = x.Attr(L"t") ? x.Attr(L"t") : L"";
								fRef = x.Attr(L"ref") ? x.Attr(L"ref") : L"";
								fHasSi = ParseUInt(x.Attr(L"si"), fSi);
								cell.flags |= FLAG_FORMULA;
							}
							else if (name == L"is") { inInline = true; inlineText.clear(); }
							else if (name == L"rPh") ++phonetic;
							else if (name == L"t" && inInline) inT = true;
							continue;
						}
						if (name == L"sheetData") inData = true;
						else if (name == L"row" && inData)
						{
							inRow = true;
							row = Row();
							uint32_t r = 0;
							if (ParseUInt(x.Attr(L"r"), r) && r >= 1) row.index = r - 1;
							else row.index = nextRow;
							nextRow = row.index + 1;
							nextCol = 0;
							if (x.Attr(L"ht")) row.heightPt = static_cast<float>((std::max)(0.0, (std::min)(409.5, _wtof(x.Attr(L"ht")))));
							if (x.Attr(L"hidden")) row.hidden = !_wcsicmp(x.Attr(L"hidden"), L"1") || !_wcsicmp(x.Attr(L"hidden"), L"true");
							uint32_t s = 0;
							if (x.Attr(L"customFormat") && (!_wcsicmp(x.Attr(L"customFormat"), L"1") || !_wcsicmp(x.Attr(L"customFormat"), L"true")) && ParseUInt(x.Attr(L"s"), s)) { row.xf = s; row.hasXf = true; }
						}
						else if (name == L"c" && inRow)
						{
							inCell = true;
							cell = Cell();
							cellSkip = false;
							uint32_t r = row.index, c = nextCol;
							if (const wchar_t* ref = x.Attr(L"r")) { if (!ParseAddress(ref, r, c)) { cellSkip = true; ++out.outOfRange; } }
							if (r != row.index) { cellSkip = true; ++out.outOfRange; }
							cellRow = r;
							cell.col = c;
							nextCol = c + 1;
							uint32_t s = 0;
							if (ParseUInt(x.Attr(L"s"), s)) cell.xf = s;
							cellType = x.Attr(L"t") ? x.Attr(L"t") : L"n";
							value.clear();
							formula.clear();
							inlineText.clear();
							fType.clear();
						}
						else if (name == L"sheetView")
						{
							if (x.Attr(L"showGridLines")) out.showGridLines = !(!_wcsicmp(x.Attr(L"showGridLines"), L"0") || !_wcsicmp(x.Attr(L"showGridLines"), L"false"));
						}
						else if (name == L"pane")
						{
							const wchar_t* state = x.Attr(L"state");
							if (state && (!wcscmp(state, L"frozen") || !wcscmp(state, L"frozenSplit")))
							{
								out.frozenCols = static_cast<uint32_t>((std::max)(0.0, (std::min)(1000.0, x.Attr(L"xSplit") ? _wtof(x.Attr(L"xSplit")) : 0.0)));
								out.frozenRows = static_cast<uint32_t>((std::max)(0.0, (std::min)(10000.0, x.Attr(L"ySplit") ? _wtof(x.Attr(L"ySplit")) : 0.0)));
							}
						}
						else if (name == L"selection")
						{
							uint32_t r = 0, c = 0;
							if (x.Attr(L"activeCell") && ParseAddress(x.Attr(L"activeCell"), r, c)) { out.activeRow = r; out.activeCol = c; }
						}
						else if (name == L"sheetFormatPr")
						{
							if (x.Attr(L"defaultRowHeight")) out.defaultRowHeightPt = (std::max)(1.0, (std::min)(409.0, _wtof(x.Attr(L"defaultRowHeight"))));
							if (x.Attr(L"defaultColWidth")) out.defaultColumnWidth = (std::max)(0.5, (std::min)(255.0, _wtof(x.Attr(L"defaultColWidth"))));
							else if (x.Attr(L"baseColWidth")) out.defaultColumnWidth = (std::max)(0.5, (std::min)(255.0, _wtof(x.Attr(L"baseColWidth")))) + 0.71;
						}
						else if (name == L"col")
						{
							uint32_t mn = 0, mx = 0;
							if (ParseUInt(x.Attr(L"min"), mn) && ParseUInt(x.Attr(L"max"), mx) && mn >= 1 && mx >= mn)
							{
								Column col;
								col.min = mn - 1;
								col.max = (std::min)(mx, limits.maxColumn) - 1;
								col.width = x.Attr(L"width") ? (std::max)(0.0, (std::min)(255.0, _wtof(x.Attr(L"width")))) : out.defaultColumnWidth;
								col.hidden = x.Attr(L"hidden") && (!_wcsicmp(x.Attr(L"hidden"), L"1") || !_wcsicmp(x.Attr(L"hidden"), L"true"));
								uint32_t s = 0;
								if (ParseUInt(x.Attr(L"style"), s)) col.xf = s;
								if (col.min <= col.max && out.columns.size() < 20000) out.columns.push_back(col);
							}
						}
						else if (name == L"mergeCell")
						{
							Range r;
							if (x.Attr(L"ref") && ParseRange(x.Attr(L"ref"), r) && out.merges.size() < 100000) out.merges.push_back(r);
						}
						else if (name == L"hyperlink")
						{
							Range r;
							if (x.Attr(L"ref") && ParseRange(x.Attr(L"ref"), r) && out.links.size() < 100000)
							{
								Link link;
								link.row = r.r1;
								link.col = r.c1;
								if (x.Attr(L"location")) link.location = x.Attr(L"location");
								Relationship rel;
								if (x.Attr(L"r:id") && package.FindRelationship(info.part, ToUtf8(x.Attr(L"r:id")), rel) && rel.external) link.address = FromUtf8(rel.target);
								out.links.push_back(link);
							}
						}
						else if (name == L"conditionalFormatting") out.hasConditionalFormats = true;
						else if (name == L"tablePart") out.hasTables = true;
						else if (name == L"control" || name == L"oleObject") out.hasControls = true;
						else if (name == L"drawing")
						{
							Relationship rel;
							if (x.Attr(L"r:id") && package.FindRelationship(info.part, ToUtf8(x.Attr(L"r:id")), rel) && !rel.external)
							{
								for (const Relationship& d : package.Relationships(rel.target))
								{
									if (d.type == "chart") out.hasCharts = true;
									else if (d.type == "image") out.hasPictures = true;
									else if (d.type == "diagramData" || d.type == "diagramLayout") out.hasPictures = true;
								}
							}
						}
					}
					else if (e == XmlStream::End)
					{
						if (inCell)
						{
							if (name == L"v") { inValue = false; continue; }
							if (name == L"f") { inFormula = false; continue; }
							if (name == L"is") { inInline = false; continue; }
							if (name == L"rPh") { --phonetic; continue; }
							if (name == L"t") { inT = false; continue; }
							if (name != L"c") continue;
							inCell = false;
							if (cellSkip || cell.col >= limits.maxColumn || cellRow >= limits.maxRow) { if (!cellSkip) ++out.outOfRange; continue; }
							// formula
							if (cell.flags & FLAG_FORMULA)
							{
								if (fType == L"shared" && fHasSi)
								{
									// the first cell of a shared formula has its text; the others take it, moved
									auto m = sharedMasters.find(fSi);
									if (!formula.empty())
									{
										out.formulas.push_back({ formula, cellRow, cell.col });
										sharedMasters[fSi] = static_cast<uint32_t>(out.formulas.size());
										cell.formula = static_cast<uint32_t>(out.formulas.size());
									}
									else if (m != sharedMasters.end()) { cell.formula = m->second; cell.flags |= FLAG_SHARED; }
								}
								else if (!formula.empty())
								{
									out.formulas.push_back({ formula, cellRow, cell.col });
									cell.formula = static_cast<uint32_t>(out.formulas.size());
									if (fType == L"array") cell.flags |= FLAG_ARRAY;
								}
								if (!cell.formula) cell.flags &= static_cast<uint8_t>(~FLAG_FORMULA);
								else ++out.formulaCount;
							}
							// value
							const bool hasValue = !value.empty() || cellType == L"inlineStr" || (cellType == L"str" && !value.empty());
							if (cellType == L"s")
							{
								uint32_t i = 0;
								if (ParseUInt(Trim(value).c_str(), i) && i < book.sharedStrings.size()) { cell.type = CellType::Text; cell.text = i; }
							}
							else if (cellType == L"inlineStr" || cellType == L"str")
							{
								const std::wstring& s = cellType == L"inlineStr" ? inlineText : value;
								if (!(cellType == L"str" && value.empty()))
								{
									cell.type = CellType::Text;
									cell.text = static_cast<uint32_t>(out.strings.size()) | LOCAL_STRING;
									out.strings.push_back(s);
								}
							}
							else if (cellType == L"b") { if (!value.empty()) { cell.type = CellType::Boolean; cell.number = (Trim(value) == L"1" || Lower(Trim(value)) == L"true") ? 1 : 0; } }
							else if (cellType == L"e") { if (!value.empty()) { cell.type = CellType::Error; cell.number = static_cast<double>(out.strings.size()); out.strings.push_back(Trim(value)); } }
							else if (cellType == L"d") { if (!value.empty()) { cell.type = CellType::DateText; cell.text = static_cast<uint32_t>(out.strings.size()) | LOCAL_STRING; out.strings.push_back(Trim(value)); } }
							else if (!value.empty())
							{
								wchar_t* end = nullptr;
								const std::wstring v = Trim(value);
								const double d = wcstod(v.c_str(), &end);
								if (end && *end == 0 && std::isfinite(d)) { cell.type = CellType::Number; cell.number = d; }
								else { cell.type = CellType::Text; cell.text = static_cast<uint32_t>(out.strings.size()) | LOCAL_STRING; out.strings.push_back(v); }
							}
							if ((cell.flags & FLAG_FORMULA) && !hasValue) cell.flags |= FLAG_NO_VALUE;
							if (cell.type == CellType::Empty && !(cell.flags & FLAG_FORMULA) && cell.xf == 0) continue;   // nothing to show
							if (out.cellCount >= limits.maxCells) { out.truncated = true; continue; }
							if (!row.cells.empty() && row.cells.back().col >= cell.col)
							{
								auto it = std::lower_bound(row.cells.begin(), row.cells.end(), cell.col, [](const Cell& a, uint32_t v) { return a.col < v; });
								if (it != row.cells.end() && it->col == cell.col) *it = cell;
								else row.cells.insert(it, cell);
							}
							else row.cells.push_back(cell);
							++out.cellCount;
							continue;
						}
						if (name == L"row" && inRow)
						{
							inRow = false;
							if (row.index >= limits.maxRow) { ++out.outOfRange; continue; }
							if (row.cells.empty() && row.heightPt == 0 && !row.hidden && !row.hasXf) continue;
							if (!out.rows.empty() && out.rows.back().index >= row.index) rowsSorted = false;
							out.rows.push_back(std::move(row));
						}
						else if (name == L"sheetData") inData = false;
					}
					else if (e == XmlStream::Text)
					{
						if (inValue) value += x.Value();
						else if (inFormula) formula += x.Value();
						else if (inInline && inT && phonetic == 0) inlineText += x.Value();
					}
				}
				if (!rowsSorted)
				{
					std::stable_sort(out.rows.begin(), out.rows.end(), [](const Row& a, const Row& b) { return a.index < b.index; });
					// duplicate rows: the last one wins (like Excel's own reading)
					std::vector<Row> unique;
					for (Row& r : out.rows) { if (!unique.empty() && unique.back().index == r.index) unique.back() = std::move(r); else unique.push_back(std::move(r)); }
					out.rows.swap(unique);
				}
				std::sort(out.columns.begin(), out.columns.end(), [](const Column& a, const Column& b) { return a.min < b.min; });
				for (const Row& r : out.rows)
				{
					if (!r.cells.empty())
					{
						out.usedRows = (std::max)(out.usedRows, r.index + 1);
						out.usedCols = (std::max)(out.usedCols, r.cells.back().col + 1);
					}
				}
				for (const Range& m : out.merges) { out.usedRows = (std::max)(out.usedRows, m.r2 + 1); out.usedCols = (std::max)(out.usedCols, m.c2 + 1); }
				// comments (notes)
				for (const Relationship& r : package.RelationshipsOfType(info.part, "comments"))
				{
					XmlDocument cd;
					Status cst;
					if (!package.ReadXml(r.target, cd, cst, cancel)) break;
					const XmlNode* list = cd.Root()->Child(L"commentList");
					if (!list) break;
					for (const XmlNode* c : list->children)
					{
						uint32_t rr = 0, cc = 0;
						if (!ParseAddress(c->AttrOr(L"ref"), rr, cc)) continue;
						const XmlNode* text = c->Child(L"text");
						std::wstring t;
						if (text)
						{
							// runs without the phonetic guides
							for (const XmlNode* p : text->children)
							{
								if (p->name == L"t") t += p->text;
								else if (p->name == L"r") { if (const XmlNode* tt = p->Child(L"t")) t += tt->text; }
							}
						}
						out.comments[(static_cast<uint64_t>(rr) << 32) | cc] = Trim(t);
					}
					break;
				}
				// flags for cells with links and notes
				for (const Link& l : out.links)
				{
					const Cell* c = out.FindCell(l.row, l.col);
					if (c) const_cast<Cell*>(c)->flags |= FLAG_LINK;
				}
				for (const auto& c : out.comments)
				{
					const Cell* cell2 = out.FindCell(static_cast<uint32_t>(c.first >> 32), static_cast<uint32_t>(c.first & 0xFFFFFFFF));
					if (cell2) const_cast<Cell*>(cell2)->flags |= FLAG_COMMENT;
				}
				return true;
			}
			catch (const std::bad_alloc&)
			{
				st.Set(Error::OutOfMemory, Loc::T("office.there_is_not_enough_memory_to_show_this_sheet", L"There is not enough memory to show this sheet."));
				return false;
			}
		}

		std::vector<std::wstring> SheetWarnings(const Sheet& sheet)
		{
			std::vector<std::wstring> w;
			if (sheet.hasCharts) w.push_back(Loc::T("office.charts_are_not_displayed", L"Charts are not displayed."));
			if (sheet.hasPictures) w.push_back(Loc::T("office.pictures_and_drawings_on_this_sheet_are_not", L"Pictures and drawings on this sheet are not displayed."));
			if (sheet.hasConditionalFormats) w.push_back(Loc::T("office.conditional_formatting_is_not_applied", L"Conditional formatting is not applied."));
			if (sheet.hasTables) w.push_back(Loc::T("office.table_styles_are_not_applied_the_cells_and", L"Table styles are not applied (the cells and their own formats are shown)."));
			if (sheet.hasControls) w.push_back(Loc::T("office.controls_and_embedded_objects_are_not_shown", L"Controls and embedded objects are not shown (and never run)."));
			if (sheet.truncated) w.push_back(Loc::T("office.the_sheet_has_more_cells_than_the_viewers", L"The sheet has more cells than the viewer's limit: only the first ones are shown."));
			if (sheet.outOfRange > 0) w.push_back(Loc::T("office.some_cells_are_outside_the_excel_grid_and_are", L"Some cells are outside the Excel grid and are ignored."));
			return w;
		}
	}
}
