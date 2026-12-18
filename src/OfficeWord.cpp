/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// no precompiled header: tests/office builds this file alone

#include "OfficeWord.h"
#include "Localization.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <set>

namespace Office
{
	namespace Word
	{
		const char* const HOST = "https://vinatext.office/";

		namespace
		{
			// ---------------------------------------------------------------------------------- properties
			struct RunProps
			{
				int bold = -1, italic = -1, strike = -1, caps = -1, smallCaps = -1, hidden = -1;
				std::wstring underline;     // "" unset, "none", "single", ...
				int halfPoints = 0;         // 0 unset
				std::wstring color;         // "RRGGBB", "auto", "" unset
				std::wstring highlight;     // name
				std::wstring shading;       // fill "RRGGBB"
				std::wstring font, fontEastAsia;
				std::wstring vertAlign;     // superscript, subscript
				void Merge(const RunProps& o)
				{
					if (o.bold >= 0) bold = o.bold;
					if (o.italic >= 0) italic = o.italic;
					if (o.strike >= 0) strike = o.strike;
					if (o.caps >= 0) caps = o.caps;
					if (o.smallCaps >= 0) smallCaps = o.smallCaps;
					if (o.hidden >= 0) hidden = o.hidden;
					if (!o.underline.empty()) underline = o.underline;
					if (o.halfPoints) halfPoints = o.halfPoints;
					if (!o.color.empty()) color = o.color;
					if (!o.highlight.empty()) highlight = o.highlight;
					if (!o.shading.empty()) shading = o.shading;
					if (!o.font.empty()) font = o.font;
					if (!o.fontEastAsia.empty()) fontEastAsia = o.fontEastAsia;
					if (!o.vertAlign.empty()) vertAlign = o.vertAlign;
				}
			};

			struct Border { bool set = false; bool none = true; double widthPt = 0.5; std::wstring color; };

			struct ParaProps
			{
				std::wstring jc;
				int before = -1, after = -1;           // twips
				int line = -1;                          // 240ths (auto) or twips (exact / atLeast)
				std::wstring lineRule;
				int left = INT_MIN, right = INT_MIN, firstLine = INT_MIN, hanging = INT_MIN;
				int numId = -1, ilvl = -1;
				int outlineLvl = -1;
				int pageBreakBefore = -1;
				std::wstring shading;
				Border top, bottom;
				void Merge(const ParaProps& o)
				{
					if (!o.jc.empty()) jc = o.jc;
					if (o.before >= 0) before = o.before;
					if (o.after >= 0) after = o.after;
					if (o.line >= 0) { line = o.line; lineRule = o.lineRule; }
					if (o.left != INT_MIN) left = o.left;
					if (o.right != INT_MIN) right = o.right;
					if (o.firstLine != INT_MIN) { firstLine = o.firstLine; hanging = INT_MIN; }
					if (o.hanging != INT_MIN) { hanging = o.hanging; firstLine = INT_MIN; }
					if (o.numId >= 0) numId = o.numId;
					if (o.ilvl >= 0) ilvl = o.ilvl;
					if (o.outlineLvl >= 0) outlineLvl = o.outlineLvl;
					if (o.pageBreakBefore >= 0) pageBreakBefore = o.pageBreakBefore;
					if (!o.shading.empty()) shading = o.shading;
					if (o.top.set) top = o.top;
					if (o.bottom.set) bottom = o.bottom;
				}
			};

			struct TableBorders { Border top, bottom, left, right, insideH, insideV; };

			struct Style
			{
				std::wstring id, type, basedOn, name;
				ParaProps para;
				RunProps run;
				TableBorders borders;
				bool hasBorders = false;
				std::wstring cellShading;
				// conditional formatting of table styles (header row, banded rows)
				std::wstring firstRowShading, band1Shading;
				RunProps firstRowRun;
				bool hasFirstRow = false;
			};

			struct Level
			{
				std::wstring format = L"decimal";
				std::wstring text = L"%1.";
				int start = 1;
				ParaProps para;
				RunProps run;
			};

			int Twips(const XmlNode* n, const wchar_t* key, int def)
			{
				return n ? n->AttrInt(key, def) : def;
			}

			int Toggle(const XmlNode* n)
			{
				if (!n) return -1;
				const wchar_t* v = n->Attr(L"val");
				if (!v) return 1;
				return n->AttrBool(L"val", true) ? 1 : 0;
			}

			Border ReadBorder(const XmlNode* b)
			{
				Border out;
				if (!b) return out;
				out.set = true;
				const std::wstring val = b->AttrOr(L"val", L"none");
				out.none = val == L"none" || val == L"nil";
				out.widthPt = (std::max)(0.25, b->AttrInt(L"sz", 4) / 8.0);
				out.color = b->AttrOr(L"color", L"auto");
				return out;
			}

			RunProps ReadRunProps(const XmlNode* r)
			{
				RunProps p;
				if (!r) return p;
				for (const XmlNode* c : r->children)
				{
					const std::wstring& n = c->name;
					if (n == L"b") p.bold = Toggle(c);
					else if (n == L"i") p.italic = Toggle(c);
					else if (n == L"strike" || n == L"dstrike") { const int t = Toggle(c); if (t >= 0) p.strike = (std::max)(p.strike, t); }
					else if (n == L"caps") p.caps = Toggle(c);
					else if (n == L"smallCaps") p.smallCaps = Toggle(c);
					else if (n == L"vanish") p.hidden = Toggle(c);
					else if (n == L"u") p.underline = c->AttrOr(L"val", L"single");
					else if (n == L"sz") p.halfPoints = c->AttrInt(L"val", 0);
					else if (n == L"color") p.color = c->AttrOr(L"val");
					else if (n == L"highlight") p.highlight = c->AttrOr(L"val");
					else if (n == L"shd") { const std::wstring f = c->AttrOr(L"fill"); if (!f.empty() && f != L"auto") p.shading = f; }
					else if (n == L"vertAlign") p.vertAlign = c->AttrOr(L"val");
					else if (n == L"rFonts")
					{
						std::wstring f = c->AttrOr(L"ascii");
						if (f.empty()) f = c->AttrOr(L"hAnsi");
						if (f.empty()) { const std::wstring t = c->AttrOr(L"asciiTheme"); if (!t.empty()) f = L"@" + t; }
						if (!f.empty()) p.font = f;
						std::wstring e = c->AttrOr(L"eastAsia");
						if (e.empty()) { const std::wstring t = c->AttrOr(L"eastAsiaTheme"); if (!t.empty()) e = L"@" + t; }
						if (!e.empty()) p.fontEastAsia = e;
					}
				}
				return p;
			}

			ParaProps ReadParaProps(const XmlNode* p)
			{
				ParaProps o;
				if (!p) return o;
				for (const XmlNode* c : p->children)
				{
					const std::wstring& n = c->name;
					if (n == L"jc") o.jc = c->AttrOr(L"val");
					else if (n == L"spacing")
					{
						if (c->Attr(L"before")) o.before = (std::max)(0, c->AttrInt(L"before", 0));
						if (c->Attr(L"after")) o.after = (std::max)(0, c->AttrInt(L"after", 0));
						if (c->Attr(L"line")) { o.line = (std::max)(0, c->AttrInt(L"line", 240)); o.lineRule = c->AttrOr(L"lineRule", L"auto"); }
					}
					else if (n == L"ind")
					{
						const wchar_t* l = c->Attr(L"left");
						if (!l) l = c->Attr(L"start");
						if (l) o.left = _wtoi(l);
						const wchar_t* r = c->Attr(L"right");
						if (!r) r = c->Attr(L"end");
						if (r) o.right = _wtoi(r);
						if (c->Attr(L"hanging")) o.hanging = c->AttrInt(L"hanging", 0);
						else if (c->Attr(L"firstLine")) o.firstLine = c->AttrInt(L"firstLine", 0);
					}
					else if (n == L"numPr")
					{
						if (const XmlNode* id = c->Child(L"numId")) o.numId = id->AttrInt(L"val", -1);
						if (const XmlNode* lv = c->Child(L"ilvl")) o.ilvl = (std::max)(0, (std::min)(8, lv->AttrInt(L"val", 0)));
					}
					else if (n == L"outlineLvl") o.outlineLvl = c->AttrInt(L"val", -1);
					else if (n == L"pageBreakBefore") o.pageBreakBefore = Toggle(c);
					else if (n == L"shd") { const std::wstring f = c->AttrOr(L"fill"); if (!f.empty() && f != L"auto") o.shading = f; }
					else if (n == L"pBdr") { o.top = ReadBorder(c->Child(L"top")); o.bottom = ReadBorder(c->Child(L"bottom")); }
				}
				return o;
			}

			TableBorders ReadTableBorders(const XmlNode* b)
			{
				TableBorders t;
				if (!b) return t;
				t.top = ReadBorder(b->Child(L"top"));
				t.bottom = ReadBorder(b->Child(L"bottom"));
				t.left = ReadBorder(b->Child(L"left") ? b->Child(L"left") : b->Child(L"start"));
				t.right = ReadBorder(b->Child(L"right") ? b->Child(L"right") : b->Child(L"end"));
				t.insideH = ReadBorder(b->Child(L"insideH"));
				t.insideV = ReadBorder(b->Child(L"insideV"));
				return t;
			}

			std::string HighlightCss(const std::wstring& name)
			{
				static const struct { const wchar_t* n; const char* c; } colors[] = {
					{ L"yellow", "#ffff00" }, { L"green", "#00ff00" }, { L"cyan", "#00ffff" }, { L"magenta", "#ff00ff" }, { L"blue", "#0000ff" },
					{ L"red", "#ff0000" }, { L"darkBlue", "#000080" }, { L"darkCyan", "#008080" }, { L"darkGreen", "#008000" },
					{ L"darkMagenta", "#800080" }, { L"darkRed", "#800000" }, { L"darkYellow", "#808000" }, { L"darkGray", "#808080" },
					{ L"lightGray", "#c0c0c0" }, { L"black", "#000000" }, { L"white", "#ffffff" } };
				for (const auto& c : colors) if (name == c.n) return c.c;
				return std::string();
			}

			std::string HexCss(const std::wstring& hex)
			{
				Rgba c;
				return ParseHexColor(hex, c) ? CssColor(c) : std::string();
			}

			std::string Num(double v)
			{
				char buffer[32];
				sprintf_s(buffer, "%.2f", v);
				std::string s = buffer;
				while (!s.empty() && s.back() == '0') s.pop_back();
				if (!s.empty() && s.back() == '.') s.pop_back();
				return s.empty() ? "0" : s;
			}

			// a font name is put in CSS as a quoted string: only letters, digits, spaces and a few signs are kept
			std::string FontCss(const std::wstring& name)
			{
				std::wstring clean;
				for (wchar_t c : name) if (iswalnum(c) || c == L' ' || c == L'-' || c == L'_' || c > 0x7F) clean += c;
				clean = Trim(clean);
				return clean.empty() ? std::string() : "'" + ToUtf8(clean) + "'";
			}

			std::string BorderCss(const Border& b)
			{
				if (!b.set || b.none) return "none";
				Rgba c;
				const std::string color = (b.color != L"auto" && ParseHexColor(b.color, c)) ? CssColor(c) : "#000";
				return Num((std::max)(1.0, b.widthPt * 96 / 72)) + "px solid " + color;
			}

			std::wstring Roman(int n, bool upper)
			{
				if (n <= 0 || n >= 4000) return std::to_wstring(n);
				static const struct { int v; const wchar_t* s; } table[] = { { 1000, L"m" }, { 900, L"cm" }, { 500, L"d" }, { 400, L"cd" }, { 100, L"c" }, { 90, L"xc" },
					{ 50, L"l" }, { 40, L"xl" }, { 10, L"x" }, { 9, L"ix" }, { 5, L"v" }, { 4, L"iv" }, { 1, L"i" } };
				std::wstring s;
				for (const auto& t : table) while (n >= t.v) { s += t.s; n -= t.v; }
				if (upper) for (wchar_t& c : s) c = static_cast<wchar_t>(towupper(c));
				return s;
			}

			std::wstring Letters(int n, bool upper)
			{
				if (n <= 0) return std::to_wstring(n);
				const wchar_t base = upper ? L'A' : L'a';
				const int repeat = (n - 1) / 26 + 1;   // Word: a..z, aa..zz, ...
				return std::wstring(static_cast<size_t>((std::min)(repeat, 20)), static_cast<wchar_t>(base + (n - 1) % 26));
			}

			std::wstring FormatNumber(int n, const std::wstring& format)
			{
				if (format == L"lowerLetter") return Letters(n, false);
				if (format == L"upperLetter") return Letters(n, true);
				if (format == L"lowerRoman") return Roman(n, false);
				if (format == L"upperRoman") return Roman(n, true);
				if (format == L"decimalZero") return (n < 10 ? L"0" : L"") + std::to_wstring(n);
				if (format == L"none") return L"";
				return std::to_wstring(n);
			}

			// bullets of symbol fonts are in the private use area: shown with ordinary characters
			std::wstring BulletText(const std::wstring& text)
			{
				std::wstring out;
				for (wchar_t c : text)
				{
					if (c >= 0xF000 && c <= 0xF0FF)
					{
						switch (c)
						{
						case 0xF0A7: case 0xF06E: out += L'\x25AA'; break;   // square
						case 0xF0D8: case 0xF0E0: out += L'\x27A2'; break;   // arrow
						case 0xF0FC: out += L'\x2713'; break;               // check
						case 0xF076: out += L'\x2756'; break;
						case 0xF0A8: out += L'\x25C6'; break;
						default: out += L'\x2022'; break;
						}
					}
					else out += c;
				}
				return out.empty() ? std::wstring(L"\x2022") : out;
			}

			bool IsWebAddress(const std::wstring& url)
			{
				const std::wstring l = Lower(url);
				return l.compare(0, 7, L"http://") == 0 || l.compare(0, 8, L"https://") == 0 || l.compare(0, 7, L"mailto:") == 0;
			}

			std::string SafeId(const std::wstring& name)
			{
				std::string out;
				for (wchar_t c : name)
				{
					if ((c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') || c == L'_' || c == L'-') out += static_cast<char>(c);
					else { char b[8]; sprintf_s(b, "~%04x", static_cast<unsigned>(c)); out += b; }
				}
				return out;
			}

			// ---------------------------------------------------------------------------------- converter
			class Converter
			{
			public:
				Converter(Package& package, const CancelFlag& cancel, Document& out) : m_package(package), m_cancel(cancel), m_out(out) {}
				bool Run(Status& st);

			private:
				Package& m_package;
				CancelFlag m_cancel;
				Document& m_out;
				std::string m_main;
				std::map<std::wstring, Style> m_styles;
				std::wstring m_defaultParaStyle, m_defaultTableStyle;
				RunProps m_docRun;
				ParaProps m_docPara;
				Theme m_theme;
				std::map<int, std::vector<Level>> m_abstract;          // abstractNumId -> levels
				std::map<int, int> m_numToAbstract;                     // numId -> abstractNumId
				std::map<int, std::map<int, int>> m_startOverride;      // numId -> level -> start
				std::map<int, std::vector<int>> m_counters;             // numId -> counters
				std::map<int, int> m_lastLevel;
				std::map<std::string, int> m_imageIndex;
				std::set<std::wstring> m_warnings;
				std::vector<std::pair<std::string, int>> m_noteRefs;   // footnotes/endnotes referenced: (kind, id)
				int m_depth = 0;
				bool m_bFirstSection = true;
				size_t m_nTextLimit = 4u * 1024 * 1024;
				// complex field state (HYPERLINK fields)
				int m_fieldState = 0;          // 0 none, 1 instruction, 2 result
				std::wstring m_fieldInstr;
				int m_fieldLink = -1;
				bool m_bInLink = false;

				struct Segment { std::string style; std::string html; };

				void Warn(const wchar_t* text) { m_warnings.insert(text); }
				bool Cancelled() const { return IsCancelled(m_cancel); }
				void LoadStyles();
				void LoadNumbering();
				const Style* FindStyle(const std::wstring& id) const;
				void StyleChain(const std::wstring& id, std::vector<const Style*>& chain) const;
				RunProps ParagraphStyleRun(const std::wstring& styleId) const;
				ParaProps ParagraphStyle(const std::wstring& styleId) const;
				RunProps CharacterStyle(const std::wstring& styleId) const;
				int HeadingLevel(const std::wstring& styleId, const ParaProps& p) const;
				std::string RunCss(const RunProps& r) const;
				std::string ParagraphCss(const ParaProps& p, int* pIndentPx) const;
				std::wstring ListLabel(int numId, int level, ParaProps& levelPara, RunProps& levelRun);
				void Blocks(const XmlNode* parent, std::string& html, const std::string& part, bool bInline);
				void Paragraph(const XmlNode* p, std::string& html, const std::string& part, bool bInline);
				void Inline(const XmlNode* node, const RunProps& paraRun, std::vector<Segment>& segs, const std::string& part, bool& pageBreak);
				void Run(const XmlNode* r, const RunProps& paraRun, std::vector<Segment>& segs, const std::string& part, bool& pageBreak);
				void Drawing(const XmlNode* d, std::vector<Segment>& segs, const std::string& part, bool bAnchor);
				void Vml(const XmlNode* pict, std::vector<Segment>& segs, const std::string& part);
				std::string Image(const std::string& part, const std::string& relId, double widthPx, double heightPx, const std::wstring& alt);
				void Table(const XmlNode* tbl, std::string& html, const std::string& part);
				void Section(const XmlNode* sectPr, bool bFirst);
				void HeaderFooter(const XmlNode* sectPr, const wchar_t* kind, std::string& html);
				void Notes(std::string& html);
				void AddText(const std::wstring& text);
				int AddLink(const std::wstring& url);
			};

			const Style* Converter::FindStyle(const std::wstring& id) const
			{
				auto it = m_styles.find(id);
				return it == m_styles.end() ? nullptr : &it->second;
			}

			void Converter::StyleChain(const std::wstring& id, std::vector<const Style*>& chain) const
			{
				chain.clear();
				std::wstring cur = id;
				for (int i = 0; i < 24 && !cur.empty(); ++i)   // a loop in basedOn stops here
				{
					const Style* s = FindStyle(cur);
					if (!s) break;
					chain.push_back(s);
					cur = s->basedOn;
				}
				std::reverse(chain.begin(), chain.end());   // base first
			}

			ParaProps Converter::ParagraphStyle(const std::wstring& styleId) const
			{
				ParaProps p = m_docPara;
				std::vector<const Style*> chain;
				StyleChain(styleId.empty() ? m_defaultParaStyle : styleId, chain);
				for (const Style* s : chain) p.Merge(s->para);
				return p;
			}

			RunProps Converter::ParagraphStyleRun(const std::wstring& styleId) const
			{
				RunProps r = m_docRun;
				std::vector<const Style*> chain;
				StyleChain(styleId.empty() ? m_defaultParaStyle : styleId, chain);
				for (const Style* s : chain) r.Merge(s->run);
				return r;
			}

			RunProps Converter::CharacterStyle(const std::wstring& styleId) const
			{
				RunProps r;
				std::vector<const Style*> chain;
				StyleChain(styleId, chain);
				for (const Style* s : chain) r.Merge(s->run);
				return r;
			}

			int Converter::HeadingLevel(const std::wstring& styleId, const ParaProps& p) const
			{
				std::vector<const Style*> chain;
				StyleChain(styleId, chain);
				for (auto it = chain.rbegin(); it != chain.rend(); ++it)
				{
					const std::wstring name = Lower((*it)->name);
					if (name == L"title") return 1;
					if (name.compare(0, 8, L"heading ") == 0) { const int n = _wtoi(name.c_str() + 8); if (n >= 1 && n <= 9) return (std::min)(n, 6); }
				}
				if (p.outlineLvl >= 0 && p.outlineLvl < 9) return (std::min)(p.outlineLvl + 1, 6);
				return 0;
			}

			void Converter::LoadStyles()
			{
				m_theme = ReadTheme(m_package, [&]() { auto t = m_package.RelationshipsOfType(m_main, "theme"); return t.empty() ? std::string() : t[0].target; }());
				auto rels = m_package.RelationshipsOfType(m_main, "styles");
				if (rels.empty()) return;
				XmlDocument doc;
				Status st;
				if (!m_package.ReadXml(rels[0].target, doc, st, m_cancel)) { Warn(Loc::T("office.the_styles_of_the_document_could_not_be_read", L"The styles of the document could not be read: default formatting is used.")); return; }
				const XmlNode* root = doc.Root();
				if (const XmlNode* defaults = root->Child(L"docDefaults"))
				{
					if (const XmlNode* r = defaults->Path({ L"rPrDefault", L"rPr" })) m_docRun = ReadRunProps(r);
					if (const XmlNode* p = defaults->Path({ L"pPrDefault", L"pPr" })) m_docPara = ReadParaProps(p);
				}
				for (const XmlNode* s : root->children)
				{
					if (s->name != L"style") continue;
					Style style;
					style.id = s->AttrOr(L"styleId");
					style.type = s->AttrOr(L"type", L"paragraph");
					if (const XmlNode* b = s->Child(L"basedOn")) style.basedOn = b->AttrOr(L"val");
					if (const XmlNode* n = s->Child(L"name")) style.name = n->AttrOr(L"val");
					style.para = ReadParaProps(s->Child(L"pPr"));
					style.run = ReadRunProps(s->Child(L"rPr"));
					if (const XmlNode* t = s->Child(L"tblPr"))
					{
						if (const XmlNode* b = t->Child(L"tblBorders")) { style.borders = ReadTableBorders(b); style.hasBorders = true; }
					}
					if (const XmlNode* tc = s->Child(L"tcPr")) if (const XmlNode* shd = tc->Child(L"shd")) { const std::wstring f = shd->AttrOr(L"fill"); if (f != L"auto") style.cellShading = f; }
					for (const XmlNode* c : s->children)
					{
						if (c->name != L"tblStylePr") continue;
						const std::wstring type = c->AttrOr(L"type");
						std::wstring fill;
						if (const XmlNode* shd = c->Path({ L"tcPr", L"shd" })) { fill = shd->AttrOr(L"fill"); if (fill == L"auto") fill.clear(); }
						if (type == L"firstRow") { style.hasFirstRow = true; style.firstRowShading = fill; style.firstRowRun = ReadRunProps(c->Child(L"rPr")); }
						else if (type == L"band1Horz") style.band1Shading = fill;
					}
					if (s->AttrBool(L"default", false))
					{
						if (style.type == L"paragraph") m_defaultParaStyle = style.id;
						else if (style.type == L"table") m_defaultTableStyle = style.id;
					}
					if (!style.id.empty()) m_styles[style.id] = style;
				}
			}

			void Converter::LoadNumbering()
			{
				auto rels = m_package.RelationshipsOfType(m_main, "numbering");
				if (rels.empty()) return;
				XmlDocument doc;
				Status st;
				if (!m_package.ReadXml(rels[0].target, doc, st, m_cancel)) return;
				for (const XmlNode* n : doc.Root()->children)
				{
					if (n->name == L"abstractNum")
					{
						std::vector<Level> levels(9);
						for (const XmlNode* l : n->children)
						{
							if (l->name != L"lvl") continue;
							const int i = l->AttrInt(L"ilvl", -1);
							if (i < 0 || i > 8) continue;
							Level& lv = levels[i];
							if (const XmlNode* f = l->Child(L"numFmt")) lv.format = f->AttrOr(L"val", L"decimal");
							if (const XmlNode* t = l->Child(L"lvlText")) lv.text = t->AttrOr(L"val");
							if (const XmlNode* s = l->Child(L"start")) lv.start = s->AttrInt(L"val", 1);
							lv.para = ReadParaProps(l->Child(L"pPr"));
							lv.run = ReadRunProps(l->Child(L"rPr"));
						}
						m_abstract[n->AttrInt(L"abstractNumId", -1)] = levels;
					}
					else if (n->name == L"num")
					{
						const int id = n->AttrInt(L"numId", -1);
						if (const XmlNode* a = n->Child(L"abstractNumId")) m_numToAbstract[id] = a->AttrInt(L"val", -1);
						for (const XmlNode* o : n->children)
						{
							if (o->name != L"lvlOverride") continue;
							if (const XmlNode* s = o->Child(L"startOverride")) m_startOverride[id][o->AttrInt(L"ilvl", 0)] = s->AttrInt(L"val", 1);
						}
					}
				}
			}

			std::wstring Converter::ListLabel(int numId, int level, ParaProps& levelPara, RunProps& levelRun)
			{
				auto a = m_numToAbstract.find(numId);
				if (a == m_numToAbstract.end()) return std::wstring();
				auto levels = m_abstract.find(a->second);
				if (levels == m_abstract.end()) return std::wstring();
				const std::vector<Level>& lv = levels->second;
				level = (std::max)(0, (std::min)(8, level));
				levelPara = lv[level].para;
				levelRun = lv[level].run;
				std::vector<int>& counters = m_counters[numId];
				if (counters.empty())
				{
					counters.resize(9);
					for (int i = 0; i < 9; ++i)
					{
						int start = lv[i].start;
						auto o = m_startOverride.find(numId);
						if (o != m_startOverride.end() && o->second.count(i)) start = o->second.at(i);
						counters[i] = start - 1;
					}
				}
				counters[level]++;
				for (int i = level + 1; i < 9; ++i)
				{
					int start = lv[i].start;
					auto o = m_startOverride.find(numId);
					if (o != m_startOverride.end() && o->second.count(i)) start = o->second.at(i);
					counters[i] = start - 1;
				}
				if (lv[level].format == L"bullet") return BulletText(lv[level].text);
				if (lv[level].format == L"none") return std::wstring();
				std::wstring out;
				const std::wstring& text = lv[level].text;
				for (size_t i = 0; i < text.size(); ++i)
				{
					if (text[i] == L'%' && i + 1 < text.size() && text[i + 1] >= L'1' && text[i + 1] <= L'9')
					{
						const int k = text[i + 1] - L'1';
						out += FormatNumber((std::max)(counters[k], lv[k].start), lv[k].format);
						++i;
					}
					else out += text[i];
				}
				return out;
			}

			std::string Converter::RunCss(const RunProps& r) const
			{
				std::string css;
				if (r.bold == 1) css += "font-weight:bold;";
				if (r.italic == 1) css += "font-style:italic;";
				const bool bUnderline = !r.underline.empty() && r.underline != L"none";
				if (bUnderline || r.strike == 1) css += std::string("text-decoration:") + (bUnderline ? "underline " : "") + (r.strike == 1 ? "line-through" : "") + ";";
				if (bUnderline && (r.underline == L"double")) css += "text-decoration-style:double;";
				if (r.halfPoints > 0) css += "font-size:" + Num((std::min)(r.halfPoints, 3276) / 2.0) + "pt;";
				if (!r.color.empty() && r.color != L"auto") { const std::string c = HexCss(r.color); if (!c.empty()) css += "color:" + c + ";"; }
				std::string back = HighlightCss(r.highlight);
				if (back.empty() && !r.shading.empty()) back = HexCss(r.shading);
				if (!back.empty()) css += "background:" + back + ";";
				auto themeFont = [&](const std::wstring& f) -> std::wstring
				{
					if (f.empty() || f[0] != L'@') return f;
					const std::wstring t = f.substr(1);
					if (t.find(L"major") == 0) return t.find(L"EastAsia") != std::wstring::npos && !m_theme.majorEastAsia.empty() ? m_theme.majorEastAsia : m_theme.majorLatin;
					return t.find(L"EastAsia") != std::wstring::npos && !m_theme.minorEastAsia.empty() ? m_theme.minorEastAsia : m_theme.minorLatin;
				};
				const std::string latin = FontCss(themeFont(r.font));
				const std::string ea = FontCss(themeFont(r.fontEastAsia));
				if (!latin.empty() || !ea.empty())
				{
					css += "font-family:" + latin + (!latin.empty() && !ea.empty() ? "," : "") + ea + ",'Segoe UI',sans-serif;";
				}
				if (r.vertAlign == L"superscript") css += "vertical-align:super;font-size:smaller;";
				else if (r.vertAlign == L"subscript") css += "vertical-align:sub;font-size:smaller;";
				if (r.caps == 1) css += "text-transform:uppercase;";
				if (r.smallCaps == 1) css += "font-variant:small-caps;";
				return css;
			}

			std::string Converter::ParagraphCss(const ParaProps& p, int* pIndentPx) const
			{
				std::string css;
				if (p.jc == L"center") css += "text-align:center;";
				else if (p.jc == L"right" || p.jc == L"end") css += "text-align:right;";
				else if (p.jc == L"both" || p.jc == L"distribute") css += "text-align:justify;";
				if (p.before > 0) css += "margin-top:" + Num(p.before / 20.0) + "pt;";
				if (p.after > 0) css += "margin-bottom:" + Num(p.after / 20.0) + "pt;";
				if (p.line > 0)
				{
					if (p.lineRule == L"exact" || p.lineRule == L"atLeast") css += "line-height:" + Num((std::max)(1.0, p.line / 20.0)) + "pt;";
					else css += "line-height:" + Num((std::max)(0.6, (std::min)(10.0, p.line / 240.0)) * 1.15) + ";";
				}
				const int left = p.left == INT_MIN ? 0 : p.left;
				if (left) css += "margin-left:" + Num(left / 20.0) + "pt;";
				if (p.right != INT_MIN && p.right) css += "margin-right:" + Num(p.right / 20.0) + "pt;";
				if (p.hanging != INT_MIN && p.hanging) css += "text-indent:-" + Num(p.hanging / 20.0) + "pt;";
				else if (p.firstLine != INT_MIN && p.firstLine) css += "text-indent:" + Num(p.firstLine / 20.0) + "pt;";
				if (!p.shading.empty()) { const std::string c = HexCss(p.shading); if (!c.empty()) css += "background:" + c + ";"; }
				if (p.top.set && !p.top.none) css += "border-top:" + BorderCss(p.top) + ";padding-top:2px;";
				if (p.bottom.set && !p.bottom.none) css += "border-bottom:" + BorderCss(p.bottom) + ";padding-bottom:2px;";
				if (pIndentPx) *pIndentPx = static_cast<int>(left / 15);
				return css;
			}

			void Converter::AddText(const std::wstring& text)
			{
				if (m_out.plainText.size() < m_nTextLimit) m_out.plainText += text;
				m_out.characters += static_cast<int>(text.size());
			}

			int Converter::AddLink(const std::wstring& url)
			{
				for (size_t i = 0; i < m_out.links.size(); ++i) if (m_out.links[i] == url) return static_cast<int>(i);
				m_out.links.push_back(url);
				return static_cast<int>(m_out.links.size() - 1);
			}

			std::string Converter::Image(const std::string& part, const std::string& relId, double widthPx, double heightPx, const std::wstring& alt)
			{
				Relationship rel;
				if (relId.empty() || !m_package.FindRelationship(part, relId, rel)) return std::string();
				if (rel.external)
				{
					Warn(Loc::T("office.linked_pictures_stored_outside_the_document", L"Linked pictures stored outside the document are not loaded."));
					return "<span class=\"ph\">" + Loc::U("office.linked_picture_not_loaded", L"Linked picture (not loaded)") + "</span>";
				}
				if (!m_package.Exists(rel.target)) return "<span class=\"ph\">" + Loc::U("office.missing_picture", L"Missing picture") + "</span>";
				int index;
				auto it = m_imageIndex.find(rel.target);
				if (it == m_imageIndex.end())
				{
					index = static_cast<int>(m_out.images.size());
					m_out.images.push_back(rel.target);
					m_imageIndex[rel.target] = index;
				}
				else index = it->second;
				++m_out.pictures;
				std::string style;
				if (widthPx > 0 && heightPx > 0 && widthPx < 20000 && heightPx < 20000)
					style = " width=\"" + Num(widthPx) + "\" height=\"" + Num(heightPx) + "\" style=\"aspect-ratio:" + Num(widthPx) + "/" + Num(heightPx) + "\"";
				return "<img src=\"" + std::string(HOST) + "media/" + std::to_string(index) + "\"" + style + " alt=\"" + HtmlEscape(alt) + "\" loading=\"lazy\">";
			}

			void Converter::Drawing(const XmlNode* d, std::vector<Segment>& segs, const std::string& part, bool bAnchor)
			{
				// wp:inline / wp:anchor
				const XmlNode* extent = d->Child(L"extent");
				const double w = extent ? extent->AttrInt64(L"cx", 0) / 9525.0 : 0;
				const double h = extent ? extent->AttrInt64(L"cy", 0) / 9525.0 : 0;
				std::wstring alt;
				if (const XmlNode* doc = d->Child(L"docPr")) alt = doc->AttrOr(L"descr", doc->AttrOr(L"title").c_str());
				const XmlNode* data = d->Path({ L"graphic", L"graphicData" });
				if (!data) return;
				const std::wstring uri = data->AttrOr(L"uri");
				if (bAnchor) Warn(Loc::T("office.floating_pictures_and_shapes_are_shown_in", L"Floating pictures and shapes are shown in line with the text."));
				// find pictures and text boxes anywhere below (pictures, groups, canvases, shapes)
				std::vector<const XmlNode*> stack(data->children.rbegin(), data->children.rend());
				bool bFound = false;
				while (!stack.empty())
				{
					const XmlNode* n = stack.back();
					stack.pop_back();
					if (n->name == L"blip")
					{
						const std::wstring id = n->AttrOr(L"r:embed", n->AttrOr(L"r:link").c_str());
						const std::string img = Image(part, ToUtf8(id), w, h, alt);
						if (!img.empty()) { segs.push_back({ std::string(), img }); bFound = true; }
						continue;
					}
					if (n->name == L"txbxContent")
					{
						Warn(Loc::T("office.text_boxes_are_shown_in_line_with_the_text", L"Text boxes are shown in line with the text."));
						std::string inner;
						Blocks(n, inner, part, true);
						segs.push_back({ std::string(), "<span class=\"tb\">" + inner + "</span>" });
						bFound = true;
						continue;
					}
					for (auto it = n->children.rbegin(); it != n->children.rend(); ++it) stack.push_back(*it);
				}
				if (bFound) return;
				if (uri.find(L"/chart") != std::wstring::npos) { Warn(Loc::T("office.charts_are_not_displayed", L"Charts are not displayed.")); segs.push_back({ std::string(), "<span class=\"ph\">Chart (not displayed)</span>" }); }
				else if (uri.find(L"/diagram") != std::wstring::npos) { Warn(Loc::T("office.smartart_graphics_are_not_displayed", L"SmartArt graphics are not displayed.")); segs.push_back({ std::string(), "<span class=\"ph\">SmartArt graphic (not displayed)</span>" }); }
				else if (uri.find(L"wordprocessingShape") != std::wstring::npos || uri.find(L"wordprocessingGroup") != std::wstring::npos || uri.find(L"wordprocessingCanvas") != std::wstring::npos)
				{
					Warn(Loc::T("office.drawn_shapes_are_not_displayed", L"Drawn shapes are not displayed."));
				}
				else { Warn(Loc::T("office.some_embedded_objects_are_not_displayed", L"Some embedded objects are not displayed.")); segs.push_back({ std::string(), "<span class=\"ph\">Object (not displayed)</span>" }); }
			}

			void Converter::Vml(const XmlNode* pict, std::vector<Segment>& segs, const std::string& part)
			{
				std::vector<const XmlNode*> stack(pict->children.rbegin(), pict->children.rend());
				double w = 0, h = 0;
				while (!stack.empty())
				{
					const XmlNode* n = stack.back();
					stack.pop_back();
					if (n->name == L"shape" || n->name == L"rect")
					{
						const std::wstring style = n->AttrOr(L"style");
						auto read = [&](const wchar_t* key) -> double
						{
							const size_t p = style.find(key);
							if (p == std::wstring::npos) return 0;
							const double v = _wtof(style.c_str() + p + wcslen(key));
							const size_t unit = style.find_first_not_of(L"0123456789.-", p + wcslen(key));
							const std::wstring u = unit == std::wstring::npos ? L"" : style.substr(unit, 2);
							return u == L"in" ? v * 96 : u == L"px" ? v : u == L"cm" ? v * 96 / 2.54 : v * 96 / 72;   // pt by default
						};
						w = read(L"width:");
						h = read(L"height:");
					}
					if (n->name == L"imagedata")
					{
						const std::string img = Image(part, ToUtf8(n->AttrOr(L"r:id", n->AttrOr(L"r:pict").c_str())), w, h, n->AttrOr(L"title"));
						if (!img.empty()) segs.push_back({ std::string(), img });
						continue;
					}
					if (n->name == L"txbxContent")
					{
						Warn(Loc::T("office.text_boxes_are_shown_in_line_with_the_text", L"Text boxes are shown in line with the text."));
						std::string inner;
						Blocks(n, inner, part, true);
						segs.push_back({ std::string(), "<span class=\"tb\">" + inner + "</span>" });
						continue;
					}
					for (auto it = n->children.rbegin(); it != n->children.rend(); ++it) stack.push_back(*it);
				}
			}

			void Converter::Run(const XmlNode* r, const RunProps& paraRun, std::vector<Segment>& segs, const std::string& part, bool& pageBreak)
			{
				RunProps props = paraRun;
				if (const XmlNode* rpr = r->Child(L"rPr"))
				{
					if (const XmlNode* rs = rpr->Child(L"rStyle")) props.Merge(CharacterStyle(rs->AttrOr(L"val")));
					props.Merge(ReadRunProps(rpr));
				}
				if (props.hidden == 1) return;
				const std::string css = RunCss(props);
				std::string html;
				auto flush = [&]() { if (!html.empty()) { segs.push_back({ css, html }); html.clear(); } };
				for (const XmlNode* c : r->children)
				{
					const std::wstring& n = c->name;
					if (n == L"t")
					{
						if (m_fieldState == 1) continue;
						html += HtmlEscape(c->text);
						AddText(c->text);
					}
					else if (n == L"instrText") { if (m_fieldState == 1) m_fieldInstr += c->text; }
					else if (n == L"delText") {}
					else if (n == L"tab" || n == L"ptab") { if (m_fieldState != 1) { html += "<span class=\"tab\">\t</span>"; AddText(L"\t"); } }
					else if (n == L"br" || n == L"cr")
					{
						if (m_fieldState == 1) continue;
						const std::wstring type = c->AttrOr(L"type");
						if (type == L"page") { pageBreak = true; ++m_out.pageBreaks; }
						else if (type == L"column") {}
						else html += "<br>";
						AddText(L"\n");
					}
					else if (n == L"noBreakHyphen") { html += "&#8209;"; AddText(L"-"); }
					else if (n == L"sym")
					{
						const wchar_t ch = static_cast<wchar_t>(wcstoul(c->AttrOr(L"char").c_str(), nullptr, 16));
						const std::wstring s = (ch >= 0xF000 && ch <= 0xF0FF) ? BulletText(std::wstring(1, ch)) : std::wstring(1, ch ? ch : L' ');
						html += HtmlEscape(s);
						AddText(s);
					}
					else if (n == L"fldChar")
					{
						const std::wstring t = c->AttrOr(L"fldCharType");
						if (t == L"begin") { flush(); m_fieldState = 1; m_fieldInstr.clear(); m_fieldLink = -1; }
						else if (t == L"separate")
						{
							m_fieldState = 2;
							const std::wstring instr = Trim(m_fieldInstr);
							if (instr.compare(0, 9, L"HYPERLINK") == 0)
							{
								const size_t q1 = instr.find(L'"');
								const size_t q2 = q1 == std::wstring::npos ? q1 : instr.find(L'"', q1 + 1);
								if (q2 != std::wstring::npos)
								{
									const std::wstring url = instr.substr(q1 + 1, q2 - q1 - 1);
									if (IsWebAddress(url)) m_fieldLink = AddLink(url);
								}
							}
							if (m_fieldLink >= 0 && !m_bInLink)
							{
								flush();
								segs.push_back({ std::string(), "<a href=\"" + std::string(HOST) + "link/" + std::to_string(m_fieldLink) + "\">" });
								m_bInLink = true;
								++m_out.hyperlinks;
							}
						}
						else if (t == L"end")
						{
							flush();
							if (m_bInLink && m_fieldLink >= 0) { segs.push_back({ std::string(), "</a>" }); m_bInLink = false; }
							m_fieldState = 0;
							m_fieldLink = -1;
						}
					}
					else if (n == L"drawing")
					{
						flush();
						for (const XmlNode* d : c->children) Drawing(d, segs, part, d->name == L"anchor");
					}
					else if (n == L"pict") { flush(); Vml(c, segs, part); }
					else if (n == L"object")
					{
						flush();
						Warn(Loc::T("office.embedded_objects_are_shown_as_pictures_and", L"Embedded objects are shown as pictures and are never opened."));
						const size_t before = segs.size();
						Vml(c, segs, part);
						if (segs.size() == before) segs.push_back({ std::string(), "<span class=\"ph\">" + Loc::U("office.embedded_object_not_opened", L"Embedded object (not opened)") + "</span>" });
					}
					else if (n == L"footnoteReference" || n == L"endnoteReference")
					{
						flush();
						const bool bFoot = n == L"footnoteReference";
						const int id = c->AttrInt(L"id", -1);
						m_noteRefs.push_back({ bFoot ? "fn" : "en", id });
						const std::string number = std::to_string(m_noteRefs.size());
						segs.push_back({ std::string(), "<sup class=\"note\"><a href=\"#note-" + number + "\" id=\"ref-" + number + "\">" + number + "</a></sup>" });
						++m_out.footnotes;
					}
					else if (n == L"commentReference") Warn(Loc::T("office.comments_are_not_shown", L"Comments are not shown."));
					else if (n == L"AlternateContent") {}
				}
				flush();
			}

			void Converter::Inline(const XmlNode* node, const RunProps& paraRun, std::vector<Segment>& segs, const std::string& part, bool& pageBreak)
			{
				for (const XmlNode* c : node->children)
				{
					const std::wstring& n = c->name;
					if (n == L"r") Run(c, paraRun, segs, part, pageBreak);
					else if (n == L"hyperlink")
					{
						std::string href;
						const std::wstring id = c->AttrOr(L"r:id");
						Relationship rel;
						if (!id.empty() && m_package.FindRelationship(part, ToUtf8(id), rel) && rel.external)
						{
							const std::wstring url = FromUtf8(rel.target) + (c->Attr(L"anchor") ? L"#" + c->AttrOr(L"anchor") : L"");
							if (IsWebAddress(url)) href = std::string(HOST) + "link/" + std::to_string(AddLink(url));
						}
						else if (c->Attr(L"anchor")) href = "#bm-" + SafeId(c->AttrOr(L"anchor"));
						if (!href.empty() && !m_bInLink) { segs.push_back({ std::string(), "<a href=\"" + href + "\">" }); ++m_out.hyperlinks; }
						const bool bWasInLink = m_bInLink;
						if (!href.empty()) m_bInLink = true;
						Inline(c, paraRun, segs, part, pageBreak);
						m_bInLink = bWasInLink;
						if (!href.empty() && !bWasInLink) segs.push_back({ std::string(), "</a>" });
					}
					else if (n == L"fldSimple")
					{
						const std::wstring instr = Trim(c->AttrOr(L"instr"));
						int link = -1;
						if (instr.compare(0, 9, L"HYPERLINK") == 0)
						{
							const size_t q1 = instr.find(L'"');
							const size_t q2 = q1 == std::wstring::npos ? q1 : instr.find(L'"', q1 + 1);
							if (q2 != std::wstring::npos && IsWebAddress(instr.substr(q1 + 1, q2 - q1 - 1))) link = AddLink(instr.substr(q1 + 1, q2 - q1 - 1));
						}
						if (link >= 0 && !m_bInLink) segs.push_back({ std::string(), "<a href=\"" + std::string(HOST) + "link/" + std::to_string(link) + "\">" });
						Inline(c, paraRun, segs, part, pageBreak);
						if (link >= 0 && !m_bInLink) segs.push_back({ std::string(), "</a>" });
					}
					else if (n == L"ins" || n == L"moveTo")
					{
						Warn(Loc::T("office.the_document_has_tracked_changes_it_is_shown", L"The document has tracked changes: it is shown with all changes accepted."));
						Inline(c, paraRun, segs, part, pageBreak);
					}
					else if (n == L"del" || n == L"moveFrom") Warn(Loc::T("office.the_document_has_tracked_changes_it_is_shown", L"The document has tracked changes: it is shown with all changes accepted."));
					else if (n == L"smartTag" || n == L"customXml" || n == L"dir" || n == L"bdo") Inline(c, paraRun, segs, part, pageBreak);
					else if (n == L"sdt") { if (const XmlNode* content = c->Child(L"sdtContent")) Inline(content, paraRun, segs, part, pageBreak); }
					else if (n == L"bookmarkStart")
					{
						const std::wstring name = c->AttrOr(L"name");
						if (!name.empty() && name != L"_GoBack") segs.push_back({ std::string(), "<a id=\"bm-" + SafeId(name) + "\"></a>" });
					}
					else if (n == L"oMath" || n == L"oMathPara")
					{
						Warn(Loc::T("office.equations_are_shown_as_plain_text", L"Equations are shown as plain text."));
						std::wstring text;
						std::vector<const XmlNode*> stack(1, c);
						while (!stack.empty())
						{
							const XmlNode* m = stack.back();
							stack.pop_back();
							if (m->name == L"t") text += m->text;
							for (auto it = m->children.rbegin(); it != m->children.rend(); ++it) stack.push_back(*it);
						}
						segs.push_back({ std::string(), "<span class=\"math\">" + HtmlEscape(text) + "</span>" });
						AddText(text);
					}
					else if (n == L"commentRangeStart") Warn(Loc::T("office.comments_are_not_shown", L"Comments are not shown."));
				}
			}

			void Converter::Paragraph(const XmlNode* p, std::string& html, const std::string& part, bool bInline)
			{
				const XmlNode* ppr = p->Child(L"pPr");
				std::wstring styleId;
				if (ppr) if (const XmlNode* s = ppr->Child(L"pStyle")) styleId = s->AttrOr(L"val");
				ParaProps props = ParagraphStyle(styleId);
				ParaProps direct = ReadParaProps(ppr);
				// numbering: the level's indentation, then the paragraph's own
				int numId = direct.numId >= 0 ? direct.numId : props.numId;
				int ilvl = direct.ilvl >= 0 ? direct.ilvl : (props.ilvl >= 0 ? props.ilvl : 0);
				std::wstring label;
				RunProps labelRun;
				if (numId > 0)
				{
					ParaProps levelPara;
					label = ListLabel(numId, ilvl, levelPara, labelRun);
					props.Merge(levelPara);
				}
				props.Merge(direct);
				RunProps paraRun = ParagraphStyleRun(styleId);
				if (ppr) if (const XmlNode* r = ppr->Child(L"rPr")) { (void)r; }   // the paragraph mark's format: not the text's
				const int level = bInline ? 0 : HeadingLevel(styleId.empty() ? m_defaultParaStyle : styleId, props);
				if (props.pageBreakBefore == 1 && !bInline) { html += "<div class=\"pb\"></div>"; ++m_out.pageBreaks; }

				std::vector<Segment> segs;
				bool pageBreak = false;
				Inline(p, paraRun, segs, part, pageBreak);
				if (m_bInLink && m_fieldState == 0) { segs.push_back({ std::string(), "</a>" }); m_bInLink = false; }

				std::string tag = bInline ? "span" : (level > 0 ? "h" + std::to_string(level) : "p");
				std::string css = ParagraphCss(props, nullptr);
				if (bInline) css = "display:block;" + css;
				html += "<" + tag + (level > 0 ? std::string(" class=\"h\"") : std::string()) + (css.empty() ? std::string() : " style=\"" + css + "\"") + ">";
				if (!label.empty())
				{
					RunProps lr = paraRun;
					lr.Merge(labelRun);
					html += "<span class=\"lbl\" style=\"" + RunCss(lr) + "\">" + HtmlEscape(label) + "</span>";
					AddText(label + L" ");
				}
				// neighbouring runs of the same format become one element
				bool bEmpty = true;
				for (size_t i = 0; i < segs.size(); )
				{
					if (segs[i].style.empty() && segs[i].html.compare(0, 1, "<") == 0 && segs[i].html.compare(0, 5, "<span") != 0)
					{
						html += segs[i].html;
						if (segs[i].html.compare(0, 4, "<img") == 0 || segs[i].html.compare(0, 4, "<sup") == 0) bEmpty = false;
						++i;
						continue;
					}
					std::string text = segs[i].html;
					size_t j = i + 1;
					while (j < segs.size() && segs[j].style == segs[i].style && !(segs[j].style.empty() && segs[j].html.compare(0, 1, "<") == 0)) text += segs[j++].html;
					if (!text.empty()) bEmpty = false;
					if (segs[i].style.empty()) html += text;
					else html += "<span style=\"" + segs[i].style + "\">" + text + "</span>";
					i = j;
				}
				if (bEmpty && label.empty()) html += "<br>";
				html += "</" + tag + ">";
				AddText(L"\n");
				++m_out.paragraphs;
				if (level > 0) ++m_out.headings;
				if (pageBreak && !bInline) html += "<div class=\"pb\"></div>";
				if (ppr && !bInline)
				{
					if (const XmlNode* sect = ppr->Child(L"sectPr"))
					{
						Section(sect, m_bFirstSection);
						m_bFirstSection = false;
						const XmlNode* type = sect->Child(L"type");
						const std::wstring t = type ? type->AttrOr(L"val", L"nextPage") : L"nextPage";
						html += t == L"continuous" ? "<div class=\"sb\"></div>" : "<div class=\"pb sb\"></div>";
						++m_out.sectionBreaks;
					}
				}
			}

			void Converter::Table(const XmlNode* tbl, std::string& html, const std::string& part)
			{
				if (m_depth > 16) { Warn(Loc::T("office.deeply_nested_tables_are_not_shown", L"Deeply nested tables are not shown.")); return; }
				++m_depth;
				++m_out.tables;
				const XmlNode* tblPr = tbl->Child(L"tblPr");
				std::wstring styleId = m_defaultTableStyle;
				if (tblPr) if (const XmlNode* s = tblPr->Child(L"tblStyle")) styleId = s->AttrOr(L"val");
				std::vector<const Style*> chain;
				StyleChain(styleId, chain);
				TableBorders borders;
				std::wstring styleCellShading, firstRowShading, band1Shading;
				RunProps firstRowRun;
				bool bFirstRowStyle = false;
				for (const Style* s : chain)
				{
					if (s->hasBorders) borders = s->borders;
					if (!s->cellShading.empty()) styleCellShading = s->cellShading;
					if (s->hasFirstRow) { bFirstRowStyle = true; if (!s->firstRowShading.empty()) firstRowShading = s->firstRowShading; firstRowRun.Merge(s->firstRowRun); }
					if (!s->band1Shading.empty()) band1Shading = s->band1Shading;
				}
				bool bLookFirstRow = true, bLookBands = true;
				std::string tableCss = "border-collapse:collapse;";
				if (tblPr)
				{
					if (const XmlNode* b = tblPr->Child(L"tblBorders"))
					{
						TableBorders d = ReadTableBorders(b);
						if (d.top.set) borders.top = d.top;
						if (d.bottom.set) borders.bottom = d.bottom;
						if (d.left.set) borders.left = d.left;
						if (d.right.set) borders.right = d.right;
						if (d.insideH.set) borders.insideH = d.insideH;
						if (d.insideV.set) borders.insideV = d.insideV;
					}
					if (const XmlNode* look = tblPr->Child(L"tblLook"))
					{
						if (look->Attr(L"firstRow")) bLookFirstRow = look->AttrBool(L"firstRow", true);
						else bLookFirstRow = (wcstoul(look->AttrOr(L"val", L"04A0").c_str(), nullptr, 16) & 0x20) != 0;
						if (look->Attr(L"noHBand")) bLookBands = !look->AttrBool(L"noHBand", false);
						else bLookBands = (wcstoul(look->AttrOr(L"val", L"04A0").c_str(), nullptr, 16) & 0x200) == 0;
					}
					if (const XmlNode* jc = tblPr->Child(L"jc"))
					{
						const std::wstring v = jc->AttrOr(L"val");
						if (v == L"center") tableCss += "margin-left:auto;margin-right:auto;";
						else if (v == L"right" || v == L"end") tableCss += "margin-left:auto;";
					}
					if (const XmlNode* w = tblPr->Child(L"tblW"))
					{
						const std::wstring type = w->AttrOr(L"type");
						const int v = w->AttrInt(L"w", 0);
						if (type == L"pct" && v > 0) tableCss += "width:" + Num((std::min)(100.0, v / 50.0)) + "%;";
						else if (type == L"dxa" && v > 0) tableCss += "width:" + Num(v / 20.0) + "pt;";
					}
				}
				// grid columns
				std::vector<int> grid;
				if (const XmlNode* g = tbl->Child(L"tblGrid")) for (const XmlNode* c : g->children) if (c->name == L"gridCol") grid.push_back((std::max)(0, c->AttrInt(L"w", 0)));
				// rows -> cells with their grid position; vertical merges become row spans
				struct Cell { const XmlNode* node; int col; int span; int rowSpan; bool skip; };
				std::vector<std::vector<Cell>> rows;
				std::vector<const XmlNode*> rowNodes;
				std::function<void(const XmlNode*)> collectRows = [&](const XmlNode* parent)
				{
					for (const XmlNode* r : parent->children)
					{
						if (r->name == L"tr") { rowNodes.push_back(r); continue; }
						if (r->name == L"sdt") { if (const XmlNode* c = r->Child(L"sdtContent")) collectRows(c); }
						else if (r->name == L"customXml") collectRows(r);
					}
				};
				collectRows(tbl);
				for (const XmlNode* r : rowNodes)
				{
					std::vector<Cell> cells;
					int col = 0;
					if (const XmlNode* trPr = r->Child(L"trPr")) if (const XmlNode* gb = trPr->Child(L"gridBefore")) col = (std::max)(0, gb->AttrInt(L"val", 0));
					std::function<void(const XmlNode*)> collectCells = [&](const XmlNode* parent)
					{
						for (const XmlNode* c : parent->children)
						{
							if (c->name == L"tc")
							{
								int span = 1;
								if (const XmlNode* tcPr = c->Child(L"tcPr")) if (const XmlNode* gs = tcPr->Child(L"gridSpan")) span = (std::max)(1, (std::min)(1000, gs->AttrInt(L"val", 1)));
								cells.push_back({ c, col, span, 1, false });
								col += span;
							}
							else if (c->name == L"sdt") { if (const XmlNode* s = c->Child(L"sdtContent")) collectCells(s); }
							else if (c->name == L"customXml") collectCells(c);
						}
					};
					collectCells(r);
					rows.push_back(cells);
				}
				auto vmerge = [](const XmlNode* tc) -> int   // 0 none, 1 restart, 2 continue
				{
					const XmlNode* tcPr = tc->Child(L"tcPr");
					const XmlNode* vm = tcPr ? tcPr->Child(L"vMerge") : nullptr;
					if (!vm) return 0;
					return vm->AttrOr(L"val") == L"restart" ? 1 : 2;
				};
				for (size_t r = 0; r < rows.size(); ++r)
				{
					for (Cell& c : rows[r])
					{
						const int m = vmerge(c.node);
						if (m == 2 && r > 0) { c.skip = true; continue; }
						if (m != 1) continue;
						for (size_t k = r + 1; k < rows.size(); ++k)
						{
							auto it = std::find_if(rows[k].begin(), rows[k].end(), [&](const Cell& o) { return o.col == c.col; });
							if (it == rows[k].end() || vmerge(it->node) != 2) break;
							c.rowSpan++;
						}
					}
				}
				const bool bBorders = (borders.insideH.set && !borders.insideH.none) || (borders.insideV.set && !borders.insideV.none)
					|| (borders.top.set && !borders.top.none) || (borders.left.set && !borders.left.none);
				html += "<table style=\"" + tableCss + "\">";
				if (!grid.empty())
				{
					html += "<colgroup>";
					for (int w : grid) html += "<col style=\"width:" + Num(w / 20.0) + "pt\">";
					html += "</colgroup>";
				}
				for (size_t r = 0; r < rows.size(); ++r)
				{
					if (Cancelled()) break;
					const XmlNode* trPr = rowNodes[r]->Child(L"trPr");
					std::string rowCss;
					if (trPr) if (const XmlNode* h = trPr->Child(L"trHeight")) { const int v = h->AttrInt(L"val", 0); if (v > 0) rowCss = " style=\"height:" + Num(v / 20.0) + "pt\""; }
					html += "<tr" + rowCss + ">";
					const bool bHeaderRow = r == 0 && bFirstRowStyle && bLookFirstRow;
					const size_t dataRow = r - ((bFirstRowStyle && bLookFirstRow) ? 1 : 0);   // the header row is not banded
					const bool bBand = bLookBands && !band1Shading.empty() && !bHeaderRow && dataRow % 2 == 0;
					for (const Cell& c : rows[r])
					{
						if (c.skip) continue;
						const XmlNode* tcPr = c.node->Child(L"tcPr");
						std::string css;
						std::wstring shade = styleCellShading;
						if (bHeaderRow && !firstRowShading.empty()) shade = firstRowShading;
						else if (bBand) shade = band1Shading;
						Border cellTop = r == 0 ? borders.top : borders.insideH, cellBottom = r + c.rowSpan >= rows.size() ? borders.bottom : borders.insideH;
						Border cellLeft = c.col == 0 ? borders.left : borders.insideV, cellRight = borders.insideV;
						if (tcPr)
						{
							if (const XmlNode* shd = tcPr->Child(L"shd")) { const std::wstring f = shd->AttrOr(L"fill"); if (!f.empty() && f != L"auto") shade = f; }
							if (const XmlNode* va = tcPr->Child(L"vAlign")) { const std::wstring v = va->AttrOr(L"val"); if (v == L"center") css += "vertical-align:middle;"; else if (v == L"bottom") css += "vertical-align:bottom;"; }
							if (const XmlNode* tb = tcPr->Child(L"tcBorders"))
							{
								TableBorders cb = ReadTableBorders(tb);
								if (cb.top.set) cellTop = cb.top;
								if (cb.bottom.set) cellBottom = cb.bottom;
								if (cb.left.set) cellLeft = cb.left;
								if (cb.right.set) cellRight = cb.right;
							}
						}
						if (!shade.empty()) { const std::string s = HexCss(shade); if (!s.empty()) css += "background:" + s + ";"; }
						if (bBorders || cellTop.set || cellLeft.set)
						{
							css += "border-top:" + BorderCss(cellTop) + ";border-bottom:" + BorderCss(cellBottom) + ";border-left:" + BorderCss(cellLeft) + ";border-right:" + BorderCss(cellRight) + ";";
						}
						html += "<td";
						if (c.span > 1) html += " colspan=\"" + std::to_string(c.span) + "\"";
						if (c.rowSpan > 1) html += " rowspan=\"" + std::to_string(c.rowSpan) + "\"";
						if (!css.empty()) html += " style=\"" + css + "\"";
						html += ">";
						std::string inner;
						if (bHeaderRow && (firstRowRun.bold >= 0 || !firstRowRun.color.empty()))
						{
							const std::string rc = RunCss(firstRowRun);
							Blocks(c.node, inner, part, false);
							html += "<div style=\"" + rc + "\">" + inner + "</div>";
						}
						else
						{
							Blocks(c.node, inner, part, false);
							html += inner;
						}
						html += "</td>";
						AddText(L"\t");
					}
					html += "</tr>";
				}
				html += "</table>";
				--m_depth;
			}

			void Converter::Blocks(const XmlNode* parent, std::string& html, const std::string& part, bool bInline)
			{
				for (const XmlNode* c : parent->children)
				{
					if (Cancelled()) return;
					const std::wstring& n = c->name;
					if (n == L"p") Paragraph(c, html, part, bInline);
					else if (n == L"tbl")
					{
						if (bInline) { std::string t; Table(c, t, part); html += "<span class=\"tbl\">" + t + "</span>"; }
						else Table(c, html, part);
					}
					else if (n == L"sdt") { if (const XmlNode* content = c->Child(L"sdtContent")) Blocks(content, html, part, bInline); }
					else if (n == L"customXml" || n == L"ins" || n == L"moveTo") Blocks(c, html, part, bInline);
					else if (n == L"altChunk") Warn(Loc::T("office.embedded_documents_alternative_format_content", L"Embedded documents (alternative format content) are not displayed."));
					else if (n == L"sectPr" && !bInline) { Section(c, m_bFirstSection); m_bFirstSection = false; }
					else if (n == L"oMathPara" || n == L"oMath")
					{
						std::vector<Segment> segs;
						bool pb = false;
						XmlNode wrapper;
						wrapper.children.push_back(const_cast<XmlNode*>(c));
						Inline(&wrapper, m_docRun, segs, part, pb);
						html += bInline ? "<span style=\"display:block\">" : "<p>";
						for (const Segment& s : segs) html += s.html;
						html += bInline ? "</span>" : "</p>";
					}
				}
			}

			void Converter::Section(const XmlNode* sectPr, bool bFirst)
			{
				if (const XmlNode* cols = sectPr->Child(L"cols")) if (cols->AttrInt(L"num", 1) > 1) Warn(Loc::T("office.multi_column_layout_is_shown_as_a_single", L"Multi-column layout is shown as a single column."));
				if (!bFirst) return;
				if (const XmlNode* sz = sectPr->Child(L"pgSz"))
				{
					const double w = sz->AttrInt(L"w", 12240) / 20.0, h = sz->AttrInt(L"h", 15840) / 20.0;
					if (w >= 72 && w <= 4000) m_out.pageWidthPt = w;
					if (h >= 72 && h <= 4000) m_out.pageHeightPt = h;
				}
				if (const XmlNode* m = sectPr->Child(L"pgMar"))
				{
					auto margin = [&](const wchar_t* key, double def) { const double v = m->AttrInt(key, static_cast<int>(def * 20)) / 20.0; return (v >= 0 && v < 1000) ? v : def; };
					m_out.marginTopPt = margin(L"top", 72);
					m_out.marginBottomPt = margin(L"bottom", 72);
					m_out.marginLeftPt = margin(L"left", 72);
					m_out.marginRightPt = margin(L"right", 72);
				}
			}

			void Converter::HeaderFooter(const XmlNode* sectPr, const wchar_t* kind, std::string& html)
			{
				if (!sectPr) return;
				const std::wstring refName = Loc::W("office.reference", L"{1}Reference", std::wstring(kind));
				const XmlNode* chosen = nullptr;
				for (const XmlNode* r : sectPr->children)
				{
					if (r->name != refName) continue;
					const std::wstring type = r->AttrOr(L"type", L"default");
					if (type == L"default" || !chosen) chosen = r;
				}
				if (!chosen) return;
				Relationship rel;
				if (!m_package.FindRelationship(m_main, ToUtf8(chosen->AttrOr(L"r:id")), rel) || rel.external) return;
				XmlDocument doc;
				Status st;
				if (!m_package.ReadXml(rel.target, doc, st, m_cancel)) return;
				std::string inner;
				Blocks(doc.Root(), inner, rel.target, false);
				if (inner.empty()) return;
				const bool bHeader = !wcscmp(kind, L"header");
				html += std::string("<div class=\"") + (bHeader ? "hdr" : "ftr") + "\">" + inner + "</div>";
				if (bHeader) m_out.hasHeader = true; else m_out.hasFooter = true;
			}

			void Converter::Notes(std::string& html)
			{
				if (m_noteRefs.empty()) return;
				std::map<std::string, XmlDocument> docs;
				std::map<std::string, std::string> parts;
				for (const char* kind : { "footnotes", "endnotes" })
				{
					auto rels = m_package.RelationshipsOfType(m_main, kind);
					if (rels.empty()) continue;
					Status st;
					if (m_package.ReadXml(rels[0].target, docs[kind], st, m_cancel)) parts[kind] = rels[0].target;
					else docs.erase(kind);
				}
				html += "<div class=\"notes\">";
				for (size_t i = 0; i < m_noteRefs.size(); ++i)
				{
					const std::string kind = m_noteRefs[i].first == "fn" ? "footnotes" : "endnotes";
					auto d = docs.find(kind);
					std::string inner;
					if (d != docs.end())
					{
						for (const XmlNode* n : d->second.Root()->children)
						{
							if (n->AttrInt(L"id", -9999) != m_noteRefs[i].second) continue;
							Blocks(n, inner, parts[kind], true);
							break;
						}
					}
					const std::string number = std::to_string(i + 1);
					html += "<div class=\"nt\" id=\"note-" + number + "\"><a href=\"#ref-" + number + "\">" + number + "</a> " + inner + "</div>";
				}
				html += "</div>";
			}

			bool Converter::Run(Status& st)
			{
				m_main = m_package.MainPart();
				XmlDocument doc;
				if (!m_package.ReadXml(m_main, doc, st, m_cancel)) return false;
				const XmlNode* body = doc.Root()->Child(L"body");
				if (!body) { st.Set(Error::Corrupt, Loc::T("office.the_document_has_no_body", L"The document has no body.")); return false; }
				LoadStyles();
				LoadNumbering();
				if (Cancelled()) { st.Set(Error::Cancelled, Loc::T("common.cancelled", L"Cancelled.")); return false; }
				if (m_package.HasMacros()) Warn(Loc::T("office.the_document_contains_macros_they_are_never", L"The document contains macros. They are never run."));
				// the first section's page: from the first paragraph that ends a section, else the body's own
				const XmlNode* firstSect = nullptr;
				for (const XmlNode* c : body->children)
				{
					const XmlNode* s = c->name == L"p" ? c->Path({ L"pPr", L"sectPr" }) : (c->name == L"sectPr" ? c : nullptr);
					if (s) { firstSect = s; break; }
				}
				// header and footer: from the first section that has one (a section without its own inherits the previous one)
				std::vector<const XmlNode*> sections;
				for (const XmlNode* c : body->children)
				{
					const XmlNode* s = c->name == L"p" ? c->Path({ L"pPr", L"sectPr" }) : (c->name == L"sectPr" ? c : nullptr);
					if (s) sections.push_back(s);
				}
				auto sectionWith = [&](const wchar_t* ref) -> const XmlNode*
				{
					for (const XmlNode* s : sections) if (s->Child(ref)) return s;
					return nullptr;
				};
				std::string content;
				HeaderFooter(sectionWith(L"headerReference"), L"header", content);
				Blocks(body, content, m_main, false);
				if (Cancelled()) { st.Set(Error::Cancelled, Loc::T("common.cancelled", L"Cancelled.")); return false; }
				Notes(content);
				HeaderFooter(sectionWith(L"footerReference"), L"footer", content);
				m_out.bodyHtml.swap(content);
				m_out.warnings.assign(m_warnings.begin(), m_warnings.end());
				// words: runs of letters or digits; each CJK character counts as one word (like Word)
				int words = 0;
				bool inWord = false;
				for (wchar_t c : m_out.plainText)
				{
					const bool cjk = (c >= 0x3040 && c <= 0x30FF) || (c >= 0x3400 && c <= 0x9FFF) || (c >= 0xAC00 && c <= 0xD7AF) || (c >= 0xF900 && c <= 0xFAFF);
					if (cjk) { ++words; inWord = false; continue; }
					const bool letter = !iswspace(c) && c != 0;
					if (letter && !inWord) ++words;
					inWord = letter;
				}
				m_out.words = words;
				return true;
			}
		}

		bool Convert(Package& package, const CancelFlag& cancel, Document& out, Status& st)
		{
			if (package.MainKind() != Kind::Word) { st.Set(Error::WrongKind, Loc::T("office.the_file_is_not_a_word_document", L"The file is not a Word document.")); return false; }
			try
			{
				Converter c(package, cancel, out);
				return c.Run(st);
			}
			catch (const std::bad_alloc&)
			{
				st.Set(Error::OutOfMemory, Loc::T("office.there_is_not_enough_memory_to_show_the", L"There is not enough memory to show the document."));
				return false;
			}
		}

		std::string PagePolicy()
		{
			return std::string("default-src 'none'; img-src ") + HOST + "media/; style-src 'unsafe-inline'; font-src 'none'; script-src 'none'; "
				"connect-src 'none'; frame-src 'none'; object-src 'none'; form-action 'none'; base-uri 'none'";
		}

		std::string BuildPage(const Document& doc, const PageColors& colors, const std::wstring& title)
		{
			const double px = 96.0 / 72.0;
			std::string page;
			page.reserve(doc.bodyHtml.size() + 4096);
			page += "<!DOCTYPE html><html><head><meta charset=\"utf-8\"><meta http-equiv=\"Content-Security-Policy\" content=\"" + PagePolicy() + "\"><title>" + HtmlEscape(title) + "</title><style>";
			page += "html{background:" + colors.background + ";}body{margin:0;padding:24px 16px;}";
			page += ".page{background:#fff;color:#000;box-sizing:border-box;margin:0 auto;box-shadow:0 1px 4px rgba(0,0,0,.35);overflow-wrap:break-word;"
				"font-family:Calibri,'Segoe UI',sans-serif;font-size:11pt;line-height:1.15;";
			page += "width:" + Num(doc.pageWidthPt * px) + "px;min-height:" + Num(doc.pageHeightPt * px) + "px;padding:" + Num(doc.marginTopPt * px) + "px " + Num(doc.marginRightPt * px) + "px "
				+ Num(doc.marginBottomPt * px) + "px " + Num(doc.marginLeftPt * px) + "px;}";
			page += "p,h1,h2,h3,h4,h5,h6{margin:0;font-weight:normal;font-size:inherit;}h1,h2,h3,h4,h5,h6{font-weight:bold;}";
			page += "table{border-collapse:collapse;margin:2px 0;}td{vertical-align:top;padding:0 5.4pt;}";
			page += "img{max-width:100%;height:auto;vertical-align:baseline;}a{color:#0563c1;}";
			page += ".tab{display:inline-block;min-width:2.5em;white-space:pre;}.lbl{display:inline-block;min-width:1.6em;padding-right:.4em;text-indent:0;}";
			page += ".pb{border-top:1px dashed #9a9a9a;margin:14px -8px;height:0;}.sb{border-top:1px dotted #c4c4c4;margin:10px 0;height:0;}";
			page += ".hdr{border-bottom:1px dotted #c8c8c8;margin-bottom:14px;padding-bottom:6px;color:#555;}.ftr{border-top:1px dotted #c8c8c8;margin-top:14px;padding-top:6px;color:#555;}";
			page += ".notes{border-top:1px solid #bbb;margin-top:18px;padding-top:6px;font-size:9pt;}.nt{margin:2px 0;}";
			page += ".tb{display:inline-block;border:1px solid #c8c8c8;padding:4px 6px;margin:2px;vertical-align:top;max-width:100%;}.tbl{display:block;}";
			page += ".ph{display:inline-block;border:1px dashed #9a9a9a;color:#5a5a5a;background:#f4f4f4;padding:6px 10px;margin:2px;font:12px 'Segoe UI',sans-serif;}";
			page += ".math{font-family:'Cambria Math',Cambria,serif;font-style:italic;}";
			page += "mark.vt-find{background:#ffe55c;color:inherit;}mark.vt-current{background:#ff9a3c;}";
			page += "::selection{background:#b4d5fe;}";
			page += "</style></head><body><div class=\"page\" id=\"vt-content\">";
			page += doc.bodyHtml;
			page += "</div></body></html>";
			return page;
		}
	}
}
