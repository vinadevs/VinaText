/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// no precompiled header: tests/office builds this file alone

#include "OfficeSlides.h"
#include "Localization.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstring>
#include <set>

namespace Office
{
	namespace Slides
	{
		struct Presentation::Cache
		{
			std::mutex mutex;
			std::map<std::string, std::shared_ptr<XmlDocument>> docs;
			std::map<std::string, std::shared_ptr<Theme>> themes;
		};

		std::wstring Paragraph::Text() const
		{
			std::wstring s;
			for (const Run& r : runs) s += r.text;
			return s;
		}

		bool TextBody::Empty() const
		{
			for (const Paragraph& p : paragraphs) for (const Run& r : p.runs) if (!r.text.empty()) return false;
			return true;
		}

		std::wstring Slide::Text() const
		{
			std::wstring s;
			auto body = [&](const TextBody& t)
			{
				for (const Paragraph& p : t.paragraphs)
				{
					const std::wstring line = p.Text();
					if (!line.empty()) { s += line; s += L"\r\n"; }
				}
			};
			for (const Shape& sh : shapes)
			{
				if (sh.hasText) body(sh.text);
				if (sh.table) for (const auto& row : sh.table->cells) for (const TableCell& c : row) if (!c.merged) body(c.text);
			}
			return s;
		}

		namespace
		{
			const double PI = 3.14159265358979323846;
			const double NaN = std::nan("");

			// ---------------------------------------------------------------------------------- paths
			void MoveTo(Path& p, double x, double y) { PathCommand c{ 'M', { { x, y }, { 0, 0 }, { 0, 0 } } }; p.commands.push_back(c); }
			void LineTo(Path& p, double x, double y) { PathCommand c{ 'L', { { x, y }, { 0, 0 }, { 0, 0 } } }; p.commands.push_back(c); }
			void CubicTo(Path& p, double x1, double y1, double x2, double y2, double x, double y) { PathCommand c{ 'C', { { x1, y1 }, { x2, y2 }, { x, y } } }; p.commands.push_back(c); }
			void QuadTo(Path& p, double x1, double y1, double x, double y) { PathCommand c{ 'Q', { { x1, y1 }, { x, y }, { 0, 0 } } }; p.commands.push_back(c); }
			void Close(Path& p) { PathCommand c{ 'Z', { { 0, 0 }, { 0, 0 }, { 0, 0 } } }; p.commands.push_back(c); }

			// an elliptic arc (degrees, clockwise with y down) as cubic curves; the current point must be its start
			void ArcTo(Path& p, double cx, double cy, double rx, double ry, double startDeg, double sweepDeg)
			{
				if (sweepDeg == 0) return;
				const int segments = (std::max)(1, static_cast<int>(std::ceil(std::fabs(sweepDeg) / 90.0 - 1e-9)));
				const double step = sweepDeg / segments * PI / 180.0;
				double a0 = startDeg * PI / 180.0;
				const double k = 4.0 / 3.0 * std::tan(step / 4);
				for (int i = 0; i < segments; ++i)
				{
					const double a1 = a0 + step;
					const double x0 = std::cos(a0), y0 = std::sin(a0), x3 = std::cos(a1), y3 = std::sin(a1);
					CubicTo(p, cx + rx * (x0 - k * y0), cy + ry * (y0 + k * x0), cx + rx * (x3 + k * y3), cy + ry * (y3 - k * x3), cx + rx * x3, cy + ry * y3);
					a0 = a1;
				}
			}

			void Ellipse(Path& p, double x, double y, double w, double h)
			{
				MoveTo(p, x + w, y + h / 2);
				ArcTo(p, x + w / 2, y + h / 2, w / 2, h / 2, 0, 360);
				Close(p);
			}

			void Polygon(Path& p, std::initializer_list<Point> pts)
			{
				bool first = true;
				for (const Point& pt : pts) { if (first) MoveTo(p, pt.x, pt.y); else LineTo(p, pt.x, pt.y); first = false; }
				Close(p);
			}

			void RoundRect(Path& p, double w, double h, double r, bool tl = true, bool tr = true, bool br = true, bool bl = true)
			{
				r = (std::max)(0.0, (std::min)(r, (std::min)(w, h) / 2));
				MoveTo(p, tl ? r : 0, 0);
				if (tr) { LineTo(p, w - r, 0); ArcTo(p, w - r, r, r, r, -90, 90); } else LineTo(p, w, 0);
				if (br) { LineTo(p, w, h - r); ArcTo(p, w - r, h - r, r, r, 0, 90); } else LineTo(p, w, h);
				if (bl) { LineTo(p, r, h); ArcTo(p, r, h - r, r, r, 90, 90); } else LineTo(p, 0, h);
				if (tl) { LineTo(p, 0, r); ArcTo(p, r, r, r, r, 180, 90); } else LineTo(p, 0, 0);
				Close(p);
			}

			void Star(Path& p, int n, double w, double h, double innerRatio)
			{
				const double cx = w / 2, cy = h / 2;
				for (int i = 0; i < n * 2; ++i)
				{
					const double a = -PI / 2 + i * PI / n;
					const double r = (i % 2 == 0) ? 1.0 : innerRatio;
					const double x = cx + std::cos(a) * w / 2 * r, y = cy + std::sin(a) * h / 2 * r;
					if (i == 0) MoveTo(p, x, y); else LineTo(p, x, y);
				}
				Close(p);
			}

			void RegularPolygon(Path& p, int n, double w, double h)
			{
				for (int i = 0; i < n; ++i)
				{
					const double a = -PI / 2 + i * 2 * PI / n;
					const double x = w / 2 + std::cos(a) * w / 2, y = h / 2 + std::sin(a) * h / 2;
					if (i == 0) MoveTo(p, x, y); else LineTo(p, x, y);
				}
				Close(p);
			}

			// ---------------------------------------------------------------------------------- properties
			struct RunProps
			{
				double size = -1;                       // points
				int bold = -1, italic = -1, underline = -1, strike = -1;
				int baseline = INT_MIN;
				bool hasColor = false;
				Rgba color;
				std::wstring font;
				bool link = false;
			};

			struct ParaProps
			{
				int align = -1;
				double marL = NaN, indent = NaN;
				int bullet = -1;                        // 0 none, 1 character, 2 number
				std::wstring buChar, buAutoType, buFont;
				int startAt = 1;
				bool hasBuClr = false;
				Rgba buClr;
				double buSzPct = -1, buSzPts = -1;
				double lnSpcPct = -1, lnSpcPts = -1, spcBefPct = -1, spcBefPts = -1, spcAftPct = -1, spcAftPts = -1;
				RunProps def;
			};

			using ListStyle = std::array<ParaProps, 9>;

			struct BodyProps
			{
				double l = 91440, t = 45720, r = 91440, b = 45720;
				int anchor = 0;
				bool wrap = true, vertical = false;
				double fontScale = 1, spacingReduction = 0;
			};

			struct Placeholder { std::wstring type; int idx = -1; bool hasIdx = false; const XmlNode* node = nullptr; };

			struct Level   // a layout or a master
			{
				std::string part;
				std::shared_ptr<XmlDocument> doc;
				const XmlNode* root = nullptr;
				const XmlNode* tree = nullptr;
				std::vector<Placeholder> placeholders;
			};

			struct Ctx
			{
				const Presentation* pres = nullptr;
				Package* package = nullptr;
				std::map<std::wstring, std::wstring> clrMap;
				std::shared_ptr<Theme> theme;
				const XmlNode* themeRoot = nullptr;
				std::shared_ptr<XmlDocument> themeDoc, presDoc;
				Level layout, master;
				Slide* slide = nullptr;
				std::set<std::wstring> warned;
				CancelFlag cancel;
				int shapeCount = 0;
				void Warn(const std::wstring& w) { if (warned.insert(w).second) slide->warnings.push_back(w); }
			};

			std::shared_ptr<XmlDocument> CachedDoc(const Presentation& pres, const std::string& part, const CancelFlag& cancel)
			{
				if (part.empty()) return nullptr;
				{
					std::lock_guard<std::mutex> lock(pres.cache->mutex);
					auto it = pres.cache->docs.find(part);
					if (it != pres.cache->docs.end()) return it->second;
				}
				auto doc = std::make_shared<XmlDocument>();
				Status st;
				if (!pres.package->ReadXml(part, *doc, st, cancel) || !doc->Root()) return nullptr;
				std::lock_guard<std::mutex> lock(pres.cache->mutex);
				if (pres.cache->docs.size() < 512) pres.cache->docs[part] = doc;
				return doc;
			}

			std::shared_ptr<Theme> CachedTheme(const Presentation& pres, const std::string& part)
			{
				{
					std::lock_guard<std::mutex> lock(pres.cache->mutex);
					auto it = pres.cache->themes.find(part);
					if (it != pres.cache->themes.end()) return it->second;
				}
				auto t = std::make_shared<Theme>(ReadTheme(*pres.package, part));
				std::lock_guard<std::mutex> lock(pres.cache->mutex);
				pres.cache->themes[part] = t;
				return t;
			}

			Rgba ThemeColor(const Ctx& ctx, const wchar_t* name)
			{
				auto it = ctx.theme->colors.find(name);
				if (it != ctx.theme->colors.end()) return it->second;
				Rgba c;
				ParseHexColor(wcscmp(name, L"lt1") == 0 ? L"FFFFFF" : L"000000", c);
				return c;
			}

			double Emu(const XmlNode* n, const wchar_t* a, double def = 0)
			{
				if (!n || !n->Attr(a)) return def;
				const double v = n->AttrDouble(a, def);
				return std::isfinite(v) ? (std::max)(-5.0e9, (std::min)(5.0e9, v)) : def;
			}

			// ---------------------------------------------------------------------------------- colors
			const XmlNode* ColorChild(const XmlNode* parent)
			{
				if (!parent) return nullptr;
				for (const XmlNode* c : parent->children)
					if (c->name == L"srgbClr" || c->name == L"schemeClr" || c->name == L"sysClr" || c->name == L"prstClr" || c->name == L"scrgbClr" || c->name == L"hslClr")
						return c;
				return nullptr;
			}

			bool ResolveColor(const XmlNode* parent, const Ctx& ctx, const Rgba* phClr, Rgba& out)
			{
				const XmlNode* c = ColorChild(parent);
				if (!c) return false;
				Rgba base;
				bool ok = false;
				if (c->name == L"srgbClr") ok = ParseHexColor(c->AttrOr(L"val"), base);
				else if (c->name == L"sysClr") { ok = ParseHexColor(c->AttrOr(L"lastClr"), base); if (!ok) { const std::wstring v = c->AttrOr(L"val"); ok = ParseHexColor(v == L"window" ? L"FFFFFF" : L"000000", base); } }
				else if (c->name == L"scrgbClr")
				{
					auto lin = [](double v) { v = (std::max)(0.0, (std::min)(1.0, v / 100000.0)); const double s = v <= 0.0031308 ? v * 12.92 : 1.055 * std::pow(v, 1 / 2.4) - 0.055; return static_cast<uint8_t>(s * 255 + 0.5); };
					base.r = lin(c->AttrDouble(L"r", 0)); base.g = lin(c->AttrDouble(L"g", 0)); base.b = lin(c->AttrDouble(L"b", 0));
					ok = true;
				}
				else if (c->name == L"prstClr")
				{
					static const struct { const wchar_t* n; const wchar_t* hex; } named[] = {
						{ L"black", L"000000" }, { L"white", L"FFFFFF" }, { L"red", L"FF0000" }, { L"green", L"008000" }, { L"blue", L"0000FF" },
						{ L"yellow", L"FFFF00" }, { L"gray", L"808080" }, { L"grey", L"808080" }, { L"orange", L"FFA500" }, { L"purple", L"800080" },
						{ L"ltGray", L"D3D3D3" }, { L"dkGray", L"A9A9A9" }, { L"cyan", L"00FFFF" }, { L"magenta", L"FF00FF" }, { L"navy", L"000080" } };
					const std::wstring v = c->AttrOr(L"val");
					for (const auto& n : named) if (v == n.n) { ok = ParseHexColor(n.hex, base); break; }
					if (!ok) ok = ParseHexColor(L"000000", base);
				}
				else if (c->name == L"hslClr")
				{
					// hue 60000ths of a degree, saturation and luminance 1/100000
					const double h = std::fmod(c->AttrDouble(L"hue", 0) / 60000.0, 360.0) / 360.0, s = c->AttrDouble(L"sat", 0) / 100000.0, l = c->AttrDouble(L"lum", 0) / 100000.0;
					auto f = [&](double t) { if (t < 0) t += 1; if (t > 1) t -= 1; const double q = l < 0.5 ? l * (1 + s) : l + s - l * s, p = 2 * l - q;
						const double v = t < 1.0 / 6 ? p + (q - p) * 6 * t : t < 0.5 ? q : t < 2.0 / 3 ? p + (q - p) * (2.0 / 3 - t) * 6 : p;
						return static_cast<uint8_t>((std::max)(0.0, (std::min)(1.0, v)) * 255 + 0.5); };
					base.r = f(h + 1.0 / 3); base.g = f(h); base.b = f(h - 1.0 / 3);
					ok = true;
				}
				else   // schemeClr
				{
					std::wstring v = c->AttrOr(L"val");
					if (v == L"phClr") { if (phClr) { base = *phClr; ok = true; } else { v = L"tx1"; } }
					if (!ok)
					{
						auto m = ctx.clrMap.find(v);
						if (m != ctx.clrMap.end()) v = m->second;
						else if (v == L"tx1") v = L"dk1"; else if (v == L"bg1") v = L"lt1"; else if (v == L"tx2") v = L"dk2"; else if (v == L"bg2") v = L"lt2";
						auto it = ctx.theme->colors.find(v);
						if (it != ctx.theme->colors.end()) { base = it->second; ok = true; }
					}
				}
				if (!ok) return false;
				out = ApplyColorTransforms(base, c);
				return true;
			}

			// ---------------------------------------------------------------------------------- fills and lines
			Fill ReadFill(const XmlNode* parent, const Ctx& ctx, const std::string& part, const Rgba* phClr, const Fill* groupFill)
			{
				Fill f;
				if (!parent) return f;
				for (const XmlNode* c : parent->children)
				{
					if (c->name == L"noFill") { f.kind = Fill::None; return f; }
					if (c->name == L"solidFill") { if (ResolveColor(c, ctx, phClr, f.color)) f.kind = Fill::Solid; else f.kind = Fill::None; return f; }
					if (c->name == L"pattFill")
					{
						if (ResolveColor(c->Child(L"fgClr"), ctx, phClr, f.color)) { f.kind = Fill::Solid; return f; }
						if (ResolveColor(c->Child(L"bgClr"), ctx, phClr, f.color)) { f.kind = Fill::Solid; return f; }
						f.kind = Fill::None;
						return f;
					}
					if (c->name == L"gradFill")
					{
						std::vector<std::pair<double, Rgba>> stops;
						if (const XmlNode* gs = c->Child(L"gsLst"))
							for (const XmlNode* s : gs->children) { Rgba col; if (ResolveColor(s, ctx, phClr, col)) stops.push_back({ s->AttrDouble(L"pos", 0), col }); }
						if (stops.empty()) { f.kind = Fill::None; return f; }
						std::sort(stops.begin(), stops.end(), [](const std::pair<double, Rgba>& a, const std::pair<double, Rgba>& b) { return a.first < b.first; });
						f.kind = Fill::Gradient;
						f.color = stops.front().second;
						f.color2 = stops.back().second;
						if (const XmlNode* lin = c->Child(L"lin")) f.angle = lin->AttrDouble(L"ang", 0) / 60000.0;
						else if (c->Child(L"path")) f.angle = 90;
						return f;
					}
					if (c->name == L"blipFill")
					{
						const XmlNode* blip = c->Child(L"blip");
						Relationship rel;
						if (blip && ctx.package->FindRelationship(part, ToUtf8(blip->AttrOr(L"r:embed")), rel) && !rel.external) { f.kind = Fill::Picture; f.imagePart = rel.target; }
						else f.kind = Fill::None;
						return f;
					}
					if (c->name == L"grpFill") { if (groupFill) return *groupFill; f.kind = Fill::None; return f; }
				}
				return f;
			}

			Line ReadLine(const XmlNode* ln, const Ctx& ctx, const Rgba* phClr)
			{
				Line l;
				if (!ln) return l;
				if (ln->Attr(L"w")) l.widthEmu = (std::max)(0.0, (std::min)(2000000.0, ln->AttrDouble(L"w", 9525)));
				for (const XmlNode* c : ln->children)
				{
					if (c->name == L"noFill") l.kind = Line::None;
					else if (c->name == L"solidFill") { if (ResolveColor(c, ctx, phClr, l.color)) l.kind = Line::Solid; }
					else if (c->name == L"gradFill")
					{
						if (const XmlNode* gs = c->Child(L"gsLst")) if (!gs->children.empty() && ResolveColor(gs->children[0], ctx, phClr, l.color)) l.kind = Line::Solid;
					}
					else if (c->name == L"prstDash")
					{
						const std::wstring v = c->AttrOr(L"val", L"solid");
						l.dash = v == L"solid" ? 0 : (v == L"dot" || v == L"sysDot") ? 2 : (v.find(L"Dot") != std::wstring::npos) ? 3 : 1;
					}
					else if (c->name == L"headEnd") l.headArrow = c->AttrOr(L"type", L"none") != L"none";
					else if (c->name == L"tailEnd") l.tailArrow = c->AttrOr(L"type", L"none") != L"none";
				}
				return l;
			}

			void MergeLine(Line& dst, const Line& src)
			{
				if (src.kind != Line::Unset) { dst.kind = src.kind; dst.color = src.color; }
				if (src.widthEmu != 9525) dst.widthEmu = src.widthEmu;
				if (src.dash) dst.dash = src.dash;
				dst.headArrow |= src.headArrow;
				dst.tailArrow |= src.tailArrow;
			}

			// theme style matrix (p:style fillRef / lnRef)
			const XmlNode* ThemeStyle(const Ctx& ctx, const wchar_t* list, int index)
			{
				if (!ctx.themeRoot || index <= 0) return nullptr;
				const XmlNode* fmt = ctx.themeRoot->Path({ L"themeElements", L"fmtScheme" });
				if (!fmt) return nullptr;
				const XmlNode* l = fmt->Child(list);
				if (!l || index > static_cast<int>(l->children.size())) return nullptr;
				return l->children[index - 1];
			}

			Fill StyleFill(const XmlNode* style, const Ctx& ctx, const std::string& part)
			{
				Fill f;
				const XmlNode* ref = style ? style->Child(L"fillRef") : nullptr;
				if (!ref) return f;
				const int idx = ref->AttrInt(L"idx", 0);
				Rgba ph;
				const bool hasPh = ResolveColor(ref, ctx, nullptr, ph);
				if (idx == 0) { f.kind = Fill::None; return f; }
				const XmlNode* entry = idx >= 1001 ? ThemeStyle(ctx, L"bgFillStyleLst", idx - 1000) : ThemeStyle(ctx, L"fillStyleLst", idx);
				if (entry)
				{
					XmlNode wrapper;   // ReadFill looks at the children of a node
					wrapper.children.push_back(const_cast<XmlNode*>(entry));
					f = ReadFill(&wrapper, ctx, part, hasPh ? &ph : nullptr, nullptr);
				}
				else if (hasPh) { f.kind = Fill::Solid; f.color = ph; }
				return f;
			}

			Line StyleLine(const XmlNode* style, const Ctx& ctx)
			{
				Line l;
				const XmlNode* ref = style ? style->Child(L"lnRef") : nullptr;
				if (!ref) return l;
				const int idx = ref->AttrInt(L"idx", 0);
				if (idx == 0) { l.kind = Line::None; return l; }
				Rgba ph;
				const bool hasPh = ResolveColor(ref, ctx, nullptr, ph);
				if (const XmlNode* entry = ThemeStyle(ctx, L"lnStyleLst", idx)) l = ReadLine(entry, ctx, hasPh ? &ph : nullptr);
				else if (hasPh) { l.kind = Line::Solid; l.color = ph; }
				return l;
			}

			// ---------------------------------------------------------------------------------- text properties
			std::wstring ResolveFont(const std::wstring& face, const Ctx& ctx)
			{
				if (face == L"+mj-lt") return ctx.theme->majorLatin;
				if (face == L"+mn-lt") return ctx.theme->minorLatin;
				if (face == L"+mj-ea") return ctx.theme->majorEastAsia.empty() ? ctx.theme->majorLatin : ctx.theme->majorEastAsia;
				if (face == L"+mn-ea") return ctx.theme->minorEastAsia.empty() ? ctx.theme->minorLatin : ctx.theme->minorEastAsia;
				if (!face.empty() && face[0] == L'+') return ctx.theme->minorLatin;
				return face;
			}

			void MergeRun(RunProps& r, const XmlNode* n, const Ctx& ctx)
			{
				if (!n) return;
				if (n->Attr(L"sz")) r.size = (std::max)(1.0, (std::min)(4000.0, n->AttrDouble(L"sz", 1800) / 100.0));
				if (n->Attr(L"b")) r.bold = n->AttrBool(L"b", false) ? 1 : 0;
				if (n->Attr(L"i")) r.italic = n->AttrBool(L"i", false) ? 1 : 0;
				if (n->Attr(L"u")) r.underline = n->AttrOr(L"u") != L"none" ? 1 : 0;
				if (n->Attr(L"strike")) r.strike = n->AttrOr(L"strike") != L"noStrike" ? 1 : 0;
				if (n->Attr(L"baseline")) r.baseline = n->AttrInt(L"baseline", 0);
				for (const XmlNode* c : n->children)
				{
					if (c->name == L"solidFill") { Rgba col; if (ResolveColor(c, ctx, nullptr, col)) { r.color = col; r.hasColor = true; } }
					else if (c->name == L"gradFill") { if (const XmlNode* gs = c->Child(L"gsLst")) if (!gs->children.empty()) { Rgba col; if (ResolveColor(gs->children[0], ctx, nullptr, col)) { r.color = col; r.hasColor = true; } } }
					else if (c->name == L"latin") { const std::wstring f = c->AttrOr(L"typeface"); if (!f.empty()) r.font = ResolveFont(f, ctx); }
					else if (c->name == L"ea" && r.font.empty()) { const std::wstring f = c->AttrOr(L"typeface"); if (!f.empty()) r.font = ResolveFont(f, ctx); }
					else if (c->name == L"hlinkClick") r.link = true;
				}
			}

			void MergePara(ParaProps& p, const XmlNode* n, const Ctx& ctx)
			{
				if (!n) return;
				if (const wchar_t* a = n->Attr(L"algn"))
					p.align = !wcscmp(a, L"ctr") ? 1 : !wcscmp(a, L"r") ? 2 : (!wcscmp(a, L"just") || !wcscmp(a, L"dist") || !wcscmp(a, L"justLow") || !wcscmp(a, L"thaiDist")) ? 3 : 0;
				if (n->Attr(L"marL")) p.marL = Emu(n, L"marL");
				if (n->Attr(L"indent")) p.indent = Emu(n, L"indent");
				auto spacing = [](const XmlNode* s, double& pct, double& pts)
				{
					if (!s) return;
					if (const XmlNode* v = s->Child(L"spcPct")) { pct = v->AttrDouble(L"val", 100000) / 100000.0; pts = -1; }
					else if (const XmlNode* v2 = s->Child(L"spcPts")) { pts = v2->AttrDouble(L"val", 0) / 100.0; pct = -1; }
				};
				for (const XmlNode* c : n->children)
				{
					if (c->name == L"lnSpc") spacing(c, p.lnSpcPct, p.lnSpcPts);
					else if (c->name == L"spcBef") spacing(c, p.spcBefPct, p.spcBefPts);
					else if (c->name == L"spcAft") spacing(c, p.spcAftPct, p.spcAftPts);
					else if (c->name == L"buNone") p.bullet = 0;
					else if (c->name == L"buChar") { p.bullet = 1; p.buChar = c->AttrOr(L"char", L"\x2022"); }
					else if (c->name == L"buAutoNum") { p.bullet = 2; p.buAutoType = c->AttrOr(L"type", L"arabicPeriod"); p.startAt = (std::max)(1, (std::min)(32767, c->AttrInt(L"startAt", 1))); }
					else if (c->name == L"buBlip") { p.bullet = 1; p.buChar = L"\x25A0"; }
					else if (c->name == L"buClrTx") p.hasBuClr = false;
					else if (c->name == L"buClr") { Rgba col; if (ResolveColor(c, ctx, nullptr, col)) { p.buClr = col; p.hasBuClr = true; } }
					else if (c->name == L"buSzTx") { p.buSzPct = -1; p.buSzPts = -1; }
					else if (c->name == L"buSzPct") { p.buSzPct = c->AttrDouble(L"val", 100000) / 100000.0; p.buSzPts = -1; }
					else if (c->name == L"buSzPts") { p.buSzPts = c->AttrDouble(L"val", 1800) / 100.0; p.buSzPct = -1; }
					else if (c->name == L"buFontTx") p.buFont.clear();
					else if (c->name == L"buFont") p.buFont = ResolveFont(c->AttrOr(L"typeface"), ctx);
					else if (c->name == L"defRPr") MergeRun(p.def, c, ctx);
				}
			}

			void MergeListStyle(ListStyle& ls, const XmlNode* n, const Ctx& ctx)
			{
				if (!n) return;
				if (const XmlNode* d = n->Child(L"defPPr")) for (ParaProps& p : ls) MergePara(p, d, ctx);
				for (int i = 0; i < 9; ++i)
				{
					const std::wstring name = L"lvl" + std::to_wstring(i + 1) + L"pPr";
					if (const XmlNode* l = n->Child(name.c_str())) MergePara(ls[i], l, ctx);
				}
			}

			void MergeBody(BodyProps& b, const XmlNode* n)
			{
				if (!n) return;
				if (n->Attr(L"lIns")) b.l = (std::max)(0.0, Emu(n, L"lIns"));
				if (n->Attr(L"tIns")) b.t = (std::max)(0.0, Emu(n, L"tIns"));
				if (n->Attr(L"rIns")) b.r = (std::max)(0.0, Emu(n, L"rIns"));
				if (n->Attr(L"bIns")) b.b = (std::max)(0.0, Emu(n, L"bIns"));
				if (const wchar_t* a = n->Attr(L"anchor")) b.anchor = !wcscmp(a, L"ctr") ? 1 : !wcscmp(a, L"b") ? 2 : 0;
				if (const wchar_t* w = n->Attr(L"wrap")) b.wrap = wcscmp(w, L"none") != 0;
				if (const wchar_t* v = n->Attr(L"vert")) b.vertical = wcscmp(v, L"horz") != 0;
				if (const XmlNode* fit = n->Child(L"normAutofit"))
				{
					b.fontScale = (std::max)(0.1, (std::min)(1.0, fit->AttrDouble(L"fontScale", 100000) / 100000.0));
					b.spacingReduction = (std::max)(0.0, (std::min)(0.9, fit->AttrDouble(L"lnSpcReduction", 0) / 100000.0));
				}
				else if (n->Child(L"noAutofit") || n->Child(L"spAutoFit")) { b.fontScale = 1; b.spacingReduction = 0; }
			}

			// ---------------------------------------------------------------------------------- numbering
			std::wstring Roman(int n, bool upper)
			{
				static const struct { int v; const wchar_t* s; } table[] = { { 1000, L"m" }, { 900, L"cm" }, { 500, L"d" }, { 400, L"cd" }, { 100, L"c" }, { 90, L"xc" },
					{ 50, L"l" }, { 40, L"xl" }, { 10, L"x" }, { 9, L"ix" }, { 5, L"v" }, { 4, L"iv" }, { 1, L"i" } };
				std::wstring s;
				n = (std::max)(1, (std::min)(n, 3999));
				for (const auto& t : table) while (n >= t.v) { s += t.s; n -= t.v; }
				if (upper) for (wchar_t& c : s) c = static_cast<wchar_t>(towupper(c));
				return s;
			}

			std::wstring AutoNumber(const std::wstring& type, int n)
			{
				std::wstring num;
				if (type.compare(0, 5, L"roman") == 0) num = Roman(n, type.compare(5, 2, L"Uc") == 0);
				else if (type.compare(0, 5, L"alpha") == 0)
				{
					const wchar_t base = type.compare(5, 2, L"Uc") == 0 ? L'A' : L'a';
					int k = n - 1;
					num = std::wstring(static_cast<size_t>(k / 26 + 1), static_cast<wchar_t>(base + k % 26));
				}
				else if (type.compare(0, 6, L"circle") == 0 && n >= 1 && n <= 20) num = std::wstring(1, static_cast<wchar_t>(0x2460 + n - 1));
				else num = std::to_wstring(n);
				if (type.find(L"ParenBoth") != std::wstring::npos) return L"(" + num + L")";
				if (type.find(L"ParenR") != std::wstring::npos) return num + L")";
				if (type.find(L"Period") != std::wstring::npos) return num + L".";
				if (type.find(L"Minus") != std::wstring::npos) return L"- " + num;
				return num;
			}

			// symbol fonts: private-use characters of Wingdings and Symbol bullets
			std::wstring BulletChar(std::wstring ch, const std::wstring& font)
			{
				if (ch.empty()) return L"\x2022";
				const std::wstring f = Lower(font);
				const wchar_t c = ch[0] >= 0xF000 && ch[0] <= 0xF0FF ? static_cast<wchar_t>(ch[0] - 0xF000) : ch[0];
				if (f.find(L"wingdings") != std::wstring::npos)
				{
					switch (c)
					{
					case 0x6C: return L"\x25CF";   // l: filled circle
					case 0x6E: return L"\x25A0";   // n: filled square
					case 0x71: return L"\x2751";   // q
					case 0x76: return L"\x2756";   // v
					case 0xA7: return L"\x25AA";   // small square
					case 0xD8: return L"\x27A2";   // arrow
					case 0xFC: return L"\x2714";   // check mark
					case 0xE0: return L"\x2192";
					default: return L"\x2022";
					}
				}
				if (f == L"symbol") { if (c == 0xB7) return L"\x2022"; return L"\x2022"; }
				if (ch[0] >= 0xF000 && ch[0] <= 0xF0FF) return L"\x2022";
				return ch;
			}

			// ---------------------------------------------------------------------------------- text bodies
			struct TextChain
			{
				ListStyle base;                         // resolved levels before the shape's own paragraphs
				BodyProps body;
				RunProps styleFont;                     // p:style fontRef (color, font)
			};

			void ReadParagraphs(const XmlNode* txBody, const TextChain& chain, Ctx& ctx, TextBody& out)
			{
				ListStyle levels = chain.base;
				MergeListStyle(levels, txBody->Child(L"lstStyle"), ctx);
				std::array<int, 9> counters{};
				std::array<std::wstring, 9> counterTypes;
				const double scale = chain.body.fontScale;
				for (const XmlNode* p : txBody->children)
				{
					if (p->name != L"p") continue;
					const XmlNode* pPr = p->Child(L"pPr");
					const int lvl = pPr ? (std::max)(0, (std::min)(8, pPr->AttrInt(L"lvl", 0))) : 0;
					ParaProps pp = levels[lvl];
					MergePara(pp, pPr, ctx);
					Paragraph para;
					para.align = pp.align < 0 ? 0 : pp.align;
					para.marginLeftEmu = std::isnan(pp.marL) ? 0 : pp.marL;
					para.indentEmu = std::isnan(pp.indent) ? 0 : pp.indent;
					RunProps paraDefault = chain.styleFont;
					{
						RunProps d = pp.def;
						if (d.size > 0) paraDefault.size = d.size;
						if (d.bold >= 0) paraDefault.bold = d.bold;
						if (d.italic >= 0) paraDefault.italic = d.italic;
						if (d.underline >= 0) paraDefault.underline = d.underline;
						if (d.strike >= 0) paraDefault.strike = d.strike;
						if (d.baseline != INT_MIN) paraDefault.baseline = d.baseline;
						if (d.hasColor) { paraDefault.hasColor = true; paraDefault.color = d.color; }
						if (!d.font.empty()) paraDefault.font = d.font;
					}
					auto makeRun = [&](const XmlNode* rPr, const std::wstring& text) -> Run
					{
						RunProps rp = paraDefault;
						MergeRun(rp, rPr, ctx);
						Run run;
						run.text = text;
						run.sizePt = (rp.size > 0 ? rp.size : 18.0) * scale;
						run.bold = rp.bold == 1;
						run.italic = rp.italic == 1;
						run.underline = rp.underline == 1 || rp.link;
						run.strike = rp.strike == 1;
						run.baseline = rp.baseline == INT_MIN ? 0 : rp.baseline;
						if (rp.link && !(rPr && rPr->Child(L"solidFill")))
						{
							auto it = ctx.theme->colors.find(L"hlink");
							if (it != ctx.theme->colors.end()) { rp.color = it->second; rp.hasColor = true; }
						}
						if (rp.hasColor) run.color = rp.color;
						else run.color = ThemeColor(ctx, ctx.clrMap.count(L"tx1") ? ctx.clrMap.at(L"tx1").c_str() : L"dk1");
						run.font = rp.font.empty() ? ctx.theme->minorLatin : rp.font;
						return run;
					};
					bool equation = false;
					for (const XmlNode* r : p->children)
					{
						if (r->name == L"r")
						{
							const XmlNode* t = r->Child(L"t");
							Run run = makeRun(r->Child(L"rPr"), t ? t->text : std::wstring());
							if (!run.text.empty()) para.runs.push_back(run);
						}
						else if (r->name == L"br") para.runs.push_back(makeRun(r->Child(L"rPr"), L"\n"));
						else if (r->name == L"fld")
						{
							const XmlNode* t = r->Child(L"t");
							std::wstring text = t ? t->text : std::wstring();
							if (r->AttrOr(L"type") == L"slidenum") text = std::to_wstring(ctx.slide->number);
							Run run = makeRun(r->Child(L"rPr"), text);
							if (!run.text.empty()) para.runs.push_back(run);
						}
						else if (r->name == L"m" || r->name == L"oMath" || r->name == L"oMathPara") equation = true;
					}
					if (equation) ctx.Warn(Loc::T("office.equations_are_not_shown", L"Equations are not shown."));
					const Run endRun = makeRun(p->Child(L"endParaRPr"), std::wstring());
					para.endSizePt = endRun.sizePt;
					const double size = para.runs.empty() ? para.endSizePt : para.runs[0].sizePt;
					// bullets: only for paragraphs with text
					if (pp.bullet > 0 && !para.runs.empty())
					{
						if (pp.bullet == 2)
						{
							if (counterTypes[lvl] != pp.buAutoType || counters[lvl] == 0) { counters[lvl] = pp.startAt; counterTypes[lvl] = pp.buAutoType; }
							else ++counters[lvl];
							para.bullet = AutoNumber(pp.buAutoType, counters[lvl]);
						}
						else para.bullet = BulletChar(pp.buChar, pp.buFont);
						para.bulletColor = pp.hasBuClr ? pp.buClr : para.runs[0].color;
						para.bulletSizePt = pp.buSzPts > 0 ? pp.buSzPts * scale : size * (pp.buSzPct > 0 ? pp.buSzPct : 1.0);
						para.bulletFont = pp.bullet == 2 ? para.runs[0].font : (pp.buFont.empty() || Lower(pp.buFont).find(L"wingdings") != std::wstring::npos || Lower(pp.buFont) == L"symbol" ? para.runs[0].font : pp.buFont);
					}
					// a paragraph without numbering resets the deeper levels
					for (int k = lvl + 1; k < 9; ++k) counters[k] = 0;
					if (pp.bullet != 2 && !para.runs.empty()) counters[lvl] = 0;
					if (pp.lnSpcPct > 0) para.lineSpacing = pp.lnSpcPct * (1 - chain.body.spacingReduction);
					else if (pp.lnSpcPts > 0) para.lineSpacing = pp.lnSpcPts / (std::max)(1.0, size * 1.2);
					para.spaceBeforePt = pp.spcBefPts >= 0 ? pp.spcBefPts : (pp.spcBefPct >= 0 ? pp.spcBefPct * size : 0);
					para.spaceAfterPt = pp.spcAftPts >= 0 ? pp.spcAftPts : (pp.spcAftPct >= 0 ? pp.spcAftPct * size : 0);
					para.spaceBeforePt *= (1 - chain.body.spacingReduction);
					out.paragraphs.push_back(std::move(para));
				}
				out.leftEmu = chain.body.l;
				out.topEmu = chain.body.t;
				out.rightEmu = chain.body.r;
				out.bottomEmu = chain.body.b;
				out.anchor = chain.body.anchor;
				out.wrap = chain.body.wrap;
				out.vertical = chain.body.vertical;
			}

			// ---------------------------------------------------------------------------------- placeholders
			std::wstring MasterType(const std::wstring& type)
			{
				if (type == L"ctrTitle") return L"title";
				if (type == L"subTitle" || type == L"obj" || type.empty()) return L"body";
				return type;
			}

			void IndexPlaceholders(Level& level)
			{
				if (!level.tree) return;
				for (const XmlNode* sp : level.tree->children)
				{
					const XmlNode* nv = nullptr;
					for (const XmlNode* c : sp->children) if (c->name.size() > 4 && c->name.compare(0, 2, L"nv") == 0 && c->name.compare(c->name.size() - 2, 2, L"Pr") == 0) { nv = c; break; }
					const XmlNode* ph = nv ? nv->Path({ L"nvPr", L"ph" }) : nullptr;
					if (!ph) continue;
					Placeholder p;
					p.type = ph->AttrOr(L"type", L"obj");
					p.hasIdx = ph->Attr(L"idx") != nullptr;
					p.idx = ph->AttrInt(L"idx", 0);
					p.node = sp;
					level.placeholders.push_back(p);
				}
			}

			const XmlNode* FindPlaceholder(const Level& level, const std::wstring& type, bool hasIdx, int idx, bool master)
			{
				if (master)
				{
					const std::wstring want = MasterType(type);
					for (const Placeholder& p : level.placeholders) if (MasterType(p.type) == want) return p.node;
					return nullptr;
				}
				if (hasIdx) for (const Placeholder& p : level.placeholders) if (p.hasIdx && p.idx == idx) return p.node;
				for (const Placeholder& p : level.placeholders) if (p.type == type) return p.node;
				const std::wstring want = MasterType(type);
				if (type == L"title" || type == L"ctrTitle") for (const Placeholder& p : level.placeholders) if (MasterType(p.type) == want) return p.node;
				return nullptr;
			}

			const XmlNode* SpPr(const XmlNode* sp) { return sp ? sp->Child(L"spPr") : nullptr; }

			// ---------------------------------------------------------------------------------- group transforms
			struct GroupXf { double offX, offY, extX, extY, chOffX, chOffY, chExtX, chExtY, rot; };

			void ApplyGroups(Shape& s, const std::vector<GroupXf>& groups)
			{
				for (auto it = groups.rbegin(); it != groups.rend(); ++it)
				{
					const GroupXf& g = *it;
					const double sx = g.chExtX != 0 ? g.extX / g.chExtX : 1, sy = g.chExtY != 0 ? g.extY / g.chExtY : 1;
					s.x = g.offX + (s.x - g.chOffX) * sx;
					s.y = g.offY + (s.y - g.chOffY) * sy;
					s.cx *= sx;
					s.cy *= sy;
					if (g.rot != 0)
					{
						const double gcx = g.offX + g.extX / 2, gcy = g.offY + g.extY / 2;
						const double cx = s.x + s.cx / 2 - gcx, cy = s.y + s.cy / 2 - gcy;
						const double a = g.rot * PI / 180;
						const double nx = cx * std::cos(a) - cy * std::sin(a), ny = cx * std::sin(a) + cy * std::cos(a);
						s.x = gcx + nx - s.cx / 2;
						s.y = gcy + ny - s.cy / 2;
						s.rotation += g.rot;
					}
				}
			}

			bool ReadXfrm(const XmlNode* xfrm, Shape& s)
			{
				if (!xfrm) return false;
				const XmlNode* off = xfrm->Child(L"off");
				const XmlNode* ext = xfrm->Child(L"ext");
				if (!off && !ext) return false;
				s.x = Emu(off, L"x");
				s.y = Emu(off, L"y");
				s.cx = (std::max)(0.0, Emu(ext, L"cx"));
				s.cy = (std::max)(0.0, Emu(ext, L"cy"));
				s.rotation = xfrm->AttrDouble(L"rot", 0) / 60000.0;
				s.flipH = xfrm->AttrBool(L"flipH", false);
				s.flipV = xfrm->AttrBool(L"flipV", false);
				return true;
			}

			// ---------------------------------------------------------------------------------- geometry
			void ReadGeometry(const XmlNode* spPr, Shape& s, Ctx& ctx)
			{
				if (!spPr) return;
				if (const XmlNode* prst = spPr->Child(L"prstGeom"))
				{
					s.geometry = prst->AttrOr(L"prst", L"rect");
					if (const XmlNode* av = prst->Child(L"avLst"))
						for (const XmlNode* gd : av->children)
						{
							const std::wstring f = gd->AttrOr(L"fmla");
							if (f.compare(0, 4, L"val ") == 0) s.adjust.push_back(_wtof(f.c_str() + 4)); else s.adjust.push_back(NaN);
						}
				}
				else if (const XmlNode* cust = spPr->Child(L"custGeom"))
				{
					s.geometry = L"custom";
					std::map<std::wstring, double> guides;
					for (const wchar_t* list : { L"avLst", L"gdLst" })
						if (const XmlNode* l = cust->Child(list))
							for (const XmlNode* gd : l->children)
							{
								const std::wstring f = gd->AttrOr(L"fmla");
								if (f.compare(0, 4, L"val ") == 0) guides[gd->AttrOr(L"name")] = _wtof(f.c_str() + 4);
							}
					bool unknownGuide = false;
					auto value = [&](const XmlNode* n, const wchar_t* a) -> double
					{
						const std::wstring v = n ? n->AttrOr(a) : std::wstring();
						if (v.empty()) return 0;
						if (iswdigit(v[0]) || v[0] == L'-') return _wtof(v.c_str());
						auto it = guides.find(v);
						if (it != guides.end()) return it->second;
						if (v == L"w" || v == L"r") return -1;   // the path's width (filled in below)
						if (v == L"h" || v == L"b") return -2;
						unknownGuide = true;
						return 0;
					};
					if (const XmlNode* paths = cust->Child(L"pathLst"))
						for (const XmlNode* pn : paths->children)
						{
							if (pn->name != L"path" || s.paths.size() >= 256) continue;
							Path path;
							path.w = pn->AttrDouble(L"w", 0);
							path.h = pn->AttrDouble(L"h", 0);
							if (path.w <= 0) path.w = s.cx > 0 ? s.cx : 1;
							if (path.h <= 0) path.h = s.cy > 0 ? s.cy : 1;
							path.fill = pn->AttrOr(L"fill", L"norm") != L"none";
							path.stroke = pn->AttrBool(L"stroke", true);
							auto pt = [&](const XmlNode* n, Point& p) { double x = value(n, L"x"), y = value(n, L"y"); if (x == -1) x = path.w; if (x == -2) x = path.h; if (y == -1) y = path.w; if (y == -2) y = path.h; p.x = x; p.y = y; };
							Point cur{ 0, 0 };
							for (const XmlNode* c : pn->children)
							{
								if (path.commands.size() > 20000) break;
								if (c->name == L"moveTo" || c->name == L"lnTo")
								{
									Point p{ 0, 0 };
									pt(c->Child(L"pt"), p);
									if (c->name == L"moveTo") MoveTo(path, p.x, p.y); else LineTo(path, p.x, p.y);
									cur = p;
								}
								else if (c->name == L"cubicBezTo" && c->children.size() >= 3)
								{
									Point a{ 0, 0 }, b{ 0, 0 }, e{ 0, 0 };
									pt(c->children[0], a); pt(c->children[1], b); pt(c->children[2], e);
									CubicTo(path, a.x, a.y, b.x, b.y, e.x, e.y);
									cur = e;
								}
								else if (c->name == L"quadBezTo" && c->children.size() >= 2)
								{
									Point a{ 0, 0 }, e{ 0, 0 };
									pt(c->children[0], a); pt(c->children[1], e);
									QuadTo(path, a.x, a.y, e.x, e.y);
									cur = e;
								}
								else if (c->name == L"arcTo")
								{
									double wr = value(c, L"wR"), hr = value(c, L"hR");
									if (wr == -1) wr = path.w; if (wr == -2) wr = path.h; if (hr == -1) hr = path.w; if (hr == -2) hr = path.h;
									const double st = value(c, L"stAng") / 60000.0, sw = value(c, L"swAng") / 60000.0;
									const double a = st * PI / 180;
									const double cx = cur.x - wr * std::cos(a), cy = cur.y - hr * std::sin(a);
									ArcTo(path, cx, cy, wr, hr, st, sw);
									const double e = (st + sw) * PI / 180;
									cur = { cx + wr * std::cos(e), cy + hr * std::sin(e) };
								}
								else if (c->name == L"close") Close(path);
							}
							s.paths.push_back(std::move(path));
						}
					if (unknownGuide) ctx.Warn(Loc::T("office.some_custom_shapes_use_formulas_and_may_be", L"Some custom shapes use formulas and may be drawn inaccurately."));
				}
			}

			// ---------------------------------------------------------------------------------- tables
			void ReadTable(const XmlNode* tbl, Shape& shape, Ctx& ctx, const std::string& part)
			{
				auto table = std::make_shared<Table>();
				if (const XmlNode* grid = tbl->Child(L"tblGrid")) for (const XmlNode* g : grid->children) if (table->columns.size() < 1000) table->columns.push_back((std::max)(0.0, Emu(g, L"w")));
				const XmlNode* pr = tbl->Child(L"tblPr");
				const bool firstRow = pr && pr->AttrBool(L"firstRow", false);
				const bool bandRow = pr && pr->AttrBool(L"bandRow", false);
				const bool styled = pr && (pr->Child(L"tableStyleId") || firstRow || bandRow) && !(pr->Child(L"noFill"));
				// the table style is approximated with the default one (header in accent 1, light bands)
				const Rgba accent = ThemeColor(ctx, L"accent1"), light = ThemeColor(ctx, L"lt1");
				auto mix = [](Rgba a, Rgba b, double t) { Rgba c; c.r = static_cast<uint8_t>(a.r + (b.r - a.r) * t); c.g = static_cast<uint8_t>(a.g + (b.g - a.g) * t); c.b = static_cast<uint8_t>(a.b + (b.b - a.b) * t); return c; };
				size_t r = 0;
				for (const XmlNode* tr : tbl->children)
				{
					if (tr->name != L"tr" || table->rows.size() >= 1000) continue;
					table->rows.push_back((std::max)(0.0, Emu(tr, L"h")));
					std::vector<TableCell> row;
					for (const XmlNode* tc : tr->children)
					{
						if (tc->name != L"tc" || row.size() >= 1000) continue;
						TableCell cell;
						cell.colSpan = (std::max)(1, (std::min)(1000, tc->AttrInt(L"gridSpan", 1)));
						cell.rowSpan = (std::max)(1, (std::min)(1000, tc->AttrInt(L"rowSpan", 1)));
						cell.merged = tc->AttrBool(L"hMerge", false) || tc->AttrBool(L"vMerge", false);
						const XmlNode* tcPr = tc->Child(L"tcPr");
						TextChain chain;
						chain.body.l = tcPr && tcPr->Attr(L"marL") ? Emu(tcPr, L"marL") : 91440;
						chain.body.r = tcPr && tcPr->Attr(L"marR") ? Emu(tcPr, L"marR") : 91440;
						chain.body.t = tcPr && tcPr->Attr(L"marT") ? Emu(tcPr, L"marT") : 45720;
						chain.body.b = tcPr && tcPr->Attr(L"marB") ? Emu(tcPr, L"marB") : 45720;
						if (tcPr) { const std::wstring a = tcPr->AttrOr(L"anchor", L"t"); chain.body.anchor = a == L"ctr" ? 1 : a == L"b" ? 2 : 0; }
						const bool header = styled && firstRow && r == 0;
						if (header) { chain.styleFont.hasColor = true; chain.styleFont.color = light; chain.styleFont.bold = 1; }
						for (ParaProps& p : chain.base) p.def.size = 18;
						if (ctx.presDoc) if (const XmlNode* d = ctx.presDoc->Root()->Child(L"defaultTextStyle")) MergeListStyle(chain.base, d, ctx);
						if (const XmlNode* body = tc->Child(L"txBody")) ReadParagraphs(body, chain, ctx, cell.text);
						cell.fill = ReadFill(tcPr, ctx, part, nullptr, nullptr);
						if (cell.fill.kind == Fill::Unset && styled)
						{
							cell.fill.kind = Fill::Solid;
							cell.fill.color = header ? accent : (bandRow && ((r - (firstRow ? 1 : 0)) % 2 == 0) ? mix(accent, light, 0.6) : mix(accent, light, 0.8));
						}
						if (tcPr)
						{
							cell.left = ReadLine(tcPr->Child(L"lnL"), ctx, nullptr);
							cell.right = ReadLine(tcPr->Child(L"lnR"), ctx, nullptr);
							cell.top = ReadLine(tcPr->Child(L"lnT"), ctx, nullptr);
							cell.bottom = ReadLine(tcPr->Child(L"lnB"), ctx, nullptr);
						}
						if (styled)
						{
							for (Line* l : { &cell.left, &cell.right, &cell.top, &cell.bottom })
								if (l->kind == Line::Unset) { l->kind = Line::Solid; l->color = light; l->widthEmu = 12700; }
						}
						row.push_back(std::move(cell));
					}
					table->cells.push_back(std::move(row));
					++r;
				}
				shape.kind = Shape::TableFrame;
				shape.table = table;
			}

			// ---------------------------------------------------------------------------------- shape trees
			enum class Origin { Slide, Layout, Master };

			void ReadTree(const XmlNode* tree, Origin origin, const std::string& part, Ctx& ctx, std::vector<GroupXf>& groups, const Fill* groupFill, int depth);

			void ReadShape(const XmlNode* sp, Origin origin, const std::string& part, Ctx& ctx, const std::vector<GroupXf>& groups, const Fill* groupFill)
			{
				Shape s;
				s.fromMaster = origin != Origin::Slide;
				const XmlNode* nv = sp->Child(sp->name == L"sp" ? L"nvSpPr" : sp->name == L"pic" ? L"nvPicPr" : L"nvCxnSpPr");
				if (nv) if (const XmlNode* c = nv->Child(L"cNvPr")) { s.name = c->AttrOr(L"name"); if (c->AttrBool(L"hidden", false)) return; }
				const XmlNode* ph = nv ? nv->Path({ L"nvPr", L"ph" }) : nullptr;
				if (ph && origin != Origin::Slide) return;   // layout and master placeholders are prompts, not content
				const XmlNode* spPr = SpPr(sp);
				const XmlNode* layoutPh = nullptr;
				const XmlNode* masterPh = nullptr;
				std::wstring phType;
				if (ph)
				{
					phType = ph->AttrOr(L"type", L"obj");
					layoutPh = FindPlaceholder(ctx.layout, phType, ph->Attr(L"idx") != nullptr, ph->AttrInt(L"idx", 0), false);
					std::wstring masterLookup = phType;
					if (layoutPh) if (const XmlNode* lph = layoutPh->Path({ L"nvSpPr", L"nvPr", L"ph" })) masterLookup = lph->AttrOr(L"type", L"obj");
					masterPh = FindPlaceholder(ctx.master, masterLookup, false, 0, true);
				}
				// position
				const XmlNode* xfrmSources[] = { spPr ? spPr->Child(L"xfrm") : nullptr, layoutPh ? SpPr(layoutPh) ? SpPr(layoutPh)->Child(L"xfrm") : nullptr : nullptr, masterPh ? SpPr(masterPh) ? SpPr(masterPh)->Child(L"xfrm") : nullptr : nullptr };
				bool placed = false;
				for (const XmlNode* x : xfrmSources) if (!placed && x) placed = ReadXfrm(x, s);
				if (!placed) return;
				// geometry
				ReadGeometry(spPr, s, ctx);
				if (s.geometry == L"rect" && !(spPr && (spPr->Child(L"prstGeom") || spPr->Child(L"custGeom"))))
				{
					if (layoutPh && SpPr(layoutPh) && SpPr(layoutPh)->Child(L"prstGeom")) ReadGeometry(SpPr(layoutPh), s, ctx);
					else if (masterPh && SpPr(masterPh) && SpPr(masterPh)->Child(L"prstGeom")) ReadGeometry(SpPr(masterPh), s, ctx);
				}
				const XmlNode* style = sp->Child(L"style");
				if (!style && layoutPh) style = layoutPh->Child(L"style");
				if (!style && masterPh) style = masterPh->Child(L"style");
				// fill and line: own, placeholder chain, style
				s.fill = ReadFill(spPr, ctx, part, nullptr, groupFill);
				if (s.fill.kind == Fill::Unset && layoutPh) s.fill = ReadFill(SpPr(layoutPh), ctx, ctx.layout.part, nullptr, groupFill);
				if (s.fill.kind == Fill::Unset && masterPh) s.fill = ReadFill(SpPr(masterPh), ctx, ctx.master.part, nullptr, groupFill);
				if (s.fill.kind == Fill::Unset) s.fill = StyleFill(style, ctx, part);
				Line line = StyleLine(style, ctx);
				if (masterPh && SpPr(masterPh)) MergeLine(line, ReadLine(SpPr(masterPh)->Child(L"ln"), ctx, nullptr));
				if (layoutPh && SpPr(layoutPh)) MergeLine(line, ReadLine(SpPr(layoutPh)->Child(L"ln"), ctx, nullptr));
				if (spPr) MergeLine(line, ReadLine(spPr->Child(L"ln"), ctx, nullptr));
				s.line = line;

				if (sp->name == L"pic")
				{
					s.kind = Shape::Picture;
					const XmlNode* blipFill = sp->Child(L"blipFill");
					const XmlNode* blip = blipFill ? blipFill->Child(L"blip") : nullptr;
					Relationship rel;
					if (blip && ctx.package->FindRelationship(part, ToUtf8(blip->AttrOr(L"r:embed")), rel) && !rel.external) s.imagePart = rel.target;
					else if (blip && blip->Attr(L"r:link")) ctx.Warn(Loc::T("office.linked_pictures_stored_outside_the_file_are", L"Linked pictures (stored outside the file) are not loaded."));
					if (const XmlNode* src = blipFill ? blipFill->Child(L"srcRect") : nullptr)
					{
						s.cropL = (std::max)(-1.0, (std::min)(1.0, src->AttrDouble(L"l", 0) / 100000.0));
						s.cropT = (std::max)(-1.0, (std::min)(1.0, src->AttrDouble(L"t", 0) / 100000.0));
						s.cropR = (std::max)(-1.0, (std::min)(1.0, src->AttrDouble(L"r", 0) / 100000.0));
						s.cropB = (std::max)(-1.0, (std::min)(1.0, src->AttrDouble(L"b", 0) / 100000.0));
					}
					if (nv)
					{
						const XmlNode* nvPr = nv->Child(L"nvPr");
						if (nvPr && (nvPr->Child(L"videoFile") || nvPr->Child(L"audioFile") || nvPr->Child(L"quickTimeFile") || nvPr->Path({ L"extLst", L"ext", L"media" })))
							ctx.Warn(Loc::T("office.video_and_audio_are_not_played_the_poster", L"Video and audio are not played (the poster picture is shown)."));
					}
					if (s.fill.kind == Fill::Unset) s.fill.kind = Fill::None;
				}
				else if (sp->name == L"cxnSp")
				{
					s.kind = Shape::Connector;
					if (s.line.kind == Line::Unset) { s.line.kind = Line::Solid; s.line.color = ThemeColor(ctx, L"accent1"); }
					s.fill.kind = Fill::None;
				}
				// text
				if (const XmlNode* txBody = sp->Child(L"txBody"))
				{
					TextChain chain;
					const bool title = phType == L"title" || phType == L"ctrTitle";
					const XmlNode* txStyles = ctx.master.root ? ctx.master.root->Child(L"txStyles") : nullptr;
					if (!ph)
					{
						if (ctx.presDoc) if (const XmlNode* d = ctx.presDoc->Root()->Child(L"defaultTextStyle")) MergeListStyle(chain.base, d, ctx);
						if (origin != Origin::Slide && txStyles) MergeListStyle(chain.base, txStyles->Child(L"otherStyle"), ctx);
					}
					else if (txStyles)
					{
						const wchar_t* which = title ? L"titleStyle" : (phType == L"dt" || phType == L"ftr" || phType == L"sldNum" || phType == L"hdr") ? L"otherStyle" : L"bodyStyle";
						MergeListStyle(chain.base, txStyles->Child(which), ctx);
					}
					if (masterPh) if (const XmlNode* b = masterPh->Child(L"txBody")) { MergeListStyle(chain.base, b->Child(L"lstStyle"), ctx); MergeBody(chain.body, b->Child(L"bodyPr")); }
					if (layoutPh) if (const XmlNode* b = layoutPh->Child(L"txBody")) { MergeListStyle(chain.base, b->Child(L"lstStyle"), ctx); MergeBody(chain.body, b->Child(L"bodyPr")); }
					MergeBody(chain.body, txBody->Child(L"bodyPr"));
					if (style)
						if (const XmlNode* fr = style->Child(L"fontRef"))
						{
							Rgba c;
							if (ResolveColor(fr, ctx, nullptr, c)) { chain.styleFont.hasColor = true; chain.styleFont.color = c; }
							const std::wstring idx = fr->AttrOr(L"idx", L"minor");
							chain.styleFont.font = idx == L"major" ? ctx.theme->majorLatin : idx == L"minor" ? ctx.theme->minorLatin : std::wstring();
						}
					ReadParagraphs(txBody, chain, ctx, s.text);
					s.hasText = !s.text.Empty();
				}
				if (s.fill.kind == Fill::Unset) s.fill.kind = Fill::None;
				if (s.line.kind == Line::Unset) s.line.kind = Line::None;
				ApplyGroups(s, groups);
				ctx.slide->shapes.push_back(std::move(s));
			}

			void ReadGraphicFrame(const XmlNode* gf, Origin origin, const std::string& part, Ctx& ctx, const std::vector<GroupXf>& groups)
			{
				Shape s;
				s.fromMaster = origin != Origin::Slide;
				if (const XmlNode* nv = gf->Path({ L"nvGraphicFramePr", L"cNvPr" })) { s.name = nv->AttrOr(L"name"); if (nv->AttrBool(L"hidden", false)) return; }
				if (!ReadXfrm(gf->Child(L"xfrm"), s)) return;
				const XmlNode* data = gf->Path({ L"graphic", L"graphicData" });
				const std::wstring uri = data ? data->AttrOr(L"uri") : std::wstring();
				s.fill.kind = Fill::None;
				s.line.kind = Line::None;
				if (data && data->Child(L"tbl")) ReadTable(data->Child(L"tbl"), s, ctx, part);
				else
				{
					s.kind = Shape::Unsupported;
					if (uri.find(L"/chart") != std::wstring::npos) { s.label = Loc::T("office.chart", L"Chart"); ctx.Warn(Loc::T("office.charts_are_not_drawn_a_placeholder_shows", L"Charts are not drawn (a placeholder shows where they are).")); }
					else if (uri.find(L"/diagram") != std::wstring::npos) { s.label = Loc::T("office.smartart_graphic", L"SmartArt graphic"); ctx.Warn(Loc::T("office.smartart_graphics_are_not_drawn_a_placeholder", L"SmartArt graphics are not drawn (a placeholder shows where they are).")); }
					else if (uri.find(L"/ole") != std::wstring::npos)
					{
						s.label = Loc::T("office.embedded_object", L"Embedded object");
						ctx.Warn(Loc::T("office.embedded_objects_are_not_shown_and_never_run", L"Embedded objects are not shown and never run."));
						// the object's preview picture, when the file has one
						if (const XmlNode* ole = data->Child(L"oleObj"))
						{
							const XmlNode* pic = ole->Child(L"pic");
							const XmlNode* blip = pic ? pic->Path({ L"blipFill", L"blip" }) : nullptr;
							Relationship rel;
							if (blip && ctx.package->FindRelationship(part, ToUtf8(blip->AttrOr(L"r:embed")), rel) && !rel.external) { s.kind = Shape::Picture; s.imagePart = rel.target; s.label.clear(); }
						}
					}
					else { s.label = Loc::T("office.unsupported_content", L"Unsupported content"); ctx.Warn(Loc::T("office.some_content_is_not_supported_by_the_viewer_a", L"Some content is not supported by the viewer (a placeholder shows where it is).")); }
				}
				ApplyGroups(s, groups);
				ctx.slide->shapes.push_back(std::move(s));
			}

			void ReadTree(const XmlNode* tree, Origin origin, const std::string& part, Ctx& ctx, std::vector<GroupXf>& groups, const Fill* groupFill, int depth)
			{
				if (!tree || depth > 32) return;
				for (const XmlNode* n : tree->children)
				{
					if (ctx.slide->shapes.size() >= 20000) { ctx.Warn(Loc::T("office.the_slide_has_too_many_shapes_only_the_first", L"The slide has too many shapes: only the first ones are drawn.")); return; }
					if (IsCancelled(ctx.cancel)) return;
					if (n->name == L"sp" || n->name == L"pic" || n->name == L"cxnSp") ReadShape(n, origin, part, ctx, groups, groupFill);
					else if (n->name == L"graphicFrame") ReadGraphicFrame(n, origin, part, ctx, groups);
					else if (n->name == L"grpSp")
					{
						const XmlNode* pr = n->Child(L"grpSpPr");
						const XmlNode* x = pr ? pr->Child(L"xfrm") : nullptr;
						GroupXf g{ 0, 0, 1, 1, 0, 0, 1, 1, 0 };
						if (x)
						{
							g.offX = Emu(x->Child(L"off"), L"x"); g.offY = Emu(x->Child(L"off"), L"y");
							g.extX = Emu(x->Child(L"ext"), L"cx"); g.extY = Emu(x->Child(L"ext"), L"cy");
							g.chOffX = Emu(x->Child(L"chOff"), L"x", g.offX); g.chOffY = Emu(x->Child(L"chOff"), L"y", g.offY);
							g.chExtX = Emu(x->Child(L"chExt"), L"cx", g.extX); g.chExtY = Emu(x->Child(L"chExt"), L"cy", g.extY);
							g.rot = x->AttrDouble(L"rot", 0) / 60000.0;
						}
						const Fill fill = ReadFill(pr, ctx, part, nullptr, groupFill);
						groups.push_back(g);
						ReadTree(n, origin, part, ctx, groups, fill.kind != Fill::Unset ? &fill : groupFill, depth + 1);
						groups.pop_back();
					}
					else if (n->name == L"contentPart") ctx.Warn(Loc::T("office.ink_drawings_are_not_shown", L"Ink drawings are not shown."));
				}
			}

			// background of a slide, layout or master (cSld/bg)
			bool ReadBackground(const XmlNode* root, const std::string& part, Ctx& ctx, Fill& out)
			{
				const XmlNode* bg = root ? root->Path({ L"cSld", L"bg" }) : nullptr;
				if (!bg) return false;
				if (const XmlNode* pr = bg->Child(L"bgPr")) { out = ReadFill(pr, ctx, part, nullptr, nullptr); return out.kind != Fill::Unset; }
				if (const XmlNode* ref = bg->Child(L"bgRef"))
				{
					XmlNode style;
					XmlNode fillRef = *ref;
					fillRef.name = L"fillRef";
					style.children.push_back(&fillRef);
					out = StyleFill(&style, ctx, part);
					return out.kind != Fill::Unset;
				}
				return false;
			}

			void ReadClrMap(const XmlNode* n, std::map<std::wstring, std::wstring>& map)
			{
				if (!n) return;
				for (const auto& a : n->attrs) map[a.first] = a.second;
			}
		}

		// ================================================================================================ presets

		Path PresetPath(const std::wstring& name, double w, double h, const std::vector<double>& adjust, bool& known)
		{
			Path p;
			p.w = w;
			p.h = h;
			known = true;
			const double ss = (std::min)(w, h);
			auto adj = [&](size_t i, double def) { return i < adjust.size() && !std::isnan(adjust[i]) ? adjust[i] / 100000.0 : def / 100000.0; };
			auto arrowH = [&](bool right)   // horizontal arrow
			{
				const double a1 = (std::max)(0.0, (std::min)(1.0, adj(0, 50000))), a2 = (std::max)(0.0, adj(1, 50000));
				const double dx = (std::min)(w, ss * a2), y1 = h / 2 - h * a1 / 2, y2 = h / 2 + h * a1 / 2;
				if (right) Polygon(p, { { 0, y1 }, { w - dx, y1 }, { w - dx, 0 }, { w, h / 2 }, { w - dx, h }, { w - dx, y2 }, { 0, y2 } });
				else Polygon(p, { { w, y1 }, { dx, y1 }, { dx, 0 }, { 0, h / 2 }, { dx, h }, { dx, y2 }, { w, y2 } });
			};
			auto arrowV = [&](bool down)
			{
				const double a1 = (std::max)(0.0, (std::min)(1.0, adj(0, 50000))), a2 = (std::max)(0.0, adj(1, 50000));
				const double dy = (std::min)(h, ss * a2), x1 = w / 2 - w * a1 / 2, x2 = w / 2 + w * a1 / 2;
				if (down) Polygon(p, { { x1, 0 }, { x1, h - dy }, { 0, h - dy }, { w / 2, h }, { w, h - dy }, { x2, h - dy }, { x2, 0 } });
				else Polygon(p, { { x1, h }, { x1, dy }, { 0, dy }, { w / 2, 0 }, { w, dy }, { x2, dy }, { x2, h } });
			};
			if (name == L"rect" || name == L"flowChartProcess" || name == L"textBox") Polygon(p, { { 0, 0 }, { w, 0 }, { w, h }, { 0, h } });
			else if (name == L"roundRect" || name == L"flowChartAlternateProcess") RoundRect(p, w, h, ss * adj(0, 16667));
			else if (name == L"round2SameRect") RoundRect(p, w, h, ss * adj(0, 16667), true, true, false, false);
			else if (name == L"round1Rect") RoundRect(p, w, h, ss * adj(0, 16667), false, true, false, false);
			else if (name == L"flowChartTerminator") RoundRect(p, w, h, ss / 2);
			else if (name == L"ellipse" || name == L"flowChartConnector" || name == L"circle") Ellipse(p, 0, 0, w, h);
			else if (name == L"donut")
			{
				const double d = ss * adj(0, 25000);
				Ellipse(p, 0, 0, w, h);
				if (d * 2 < w && d * 2 < h) Ellipse(p, d, d, w - 2 * d, h - 2 * d);
			}
			else if (name == L"frame")
			{
				const double d = ss * adj(0, 12500);
				Polygon(p, { { 0, 0 }, { w, 0 }, { w, h }, { 0, h } });
				if (d * 2 < w && d * 2 < h) Polygon(p, { { d, d }, { d, h - d }, { w - d, h - d }, { w - d, d } });
			}
			else if (name == L"triangle" || name == L"flowChartExtract") { const double x = w * adj(0, 50000); Polygon(p, { { x, 0 }, { w, h }, { 0, h } }); }
			else if (name == L"flowChartMerge") Polygon(p, { { 0, 0 }, { w, 0 }, { w / 2, h } });
			else if (name == L"rtTriangle") Polygon(p, { { 0, 0 }, { w, h }, { 0, h } });
			else if (name == L"diamond" || name == L"flowChartDecision") Polygon(p, { { w / 2, 0 }, { w, h / 2 }, { w / 2, h }, { 0, h / 2 } });
			else if (name == L"parallelogram" || name == L"flowChartInputOutput")
			{
				const double d = name == L"parallelogram" ? (std::min)(w, ss * adj(0, 25000)) : w / 5;
				Polygon(p, { { d, 0 }, { w, 0 }, { w - d, h }, { 0, h } });
			}
			else if (name == L"trapezoid" || name == L"flowChartManualOperation")
			{
				const double d = name == L"trapezoid" ? (std::min)(w / 2, ss * adj(0, 25000)) : w / 5;
				if (name == L"trapezoid") Polygon(p, { { d, 0 }, { w - d, 0 }, { w, h }, { 0, h } });
				else Polygon(p, { { 0, 0 }, { w, 0 }, { w - d, h }, { d, h } });
			}
			else if (name == L"pentagon") RegularPolygon(p, 5, w, h);
			else if (name == L"heptagon") RegularPolygon(p, 7, w, h);
			else if (name == L"decagon") RegularPolygon(p, 10, w, h);
			else if (name == L"dodecagon") RegularPolygon(p, 12, w, h);
			else if (name == L"hexagon" || name == L"flowChartPreparation")
			{
				const double d = (std::min)(w / 2, ss * adj(0, 25000));
				Polygon(p, { { d, 0 }, { w - d, 0 }, { w, h / 2 }, { w - d, h }, { d, h }, { 0, h / 2 } });
			}
			else if (name == L"octagon")
			{
				const double d = (std::min)(ss / 2, ss * adj(0, 29289));
				Polygon(p, { { d, 0 }, { w - d, 0 }, { w, d }, { w, h - d }, { w - d, h }, { d, h }, { 0, h - d }, { 0, d } });
			}
			else if (name == L"homePlate")
			{
				const double d = (std::min)(w, ss * adj(0, 50000));
				Polygon(p, { { 0, 0 }, { w - d, 0 }, { w, h / 2 }, { w - d, h }, { 0, h } });
			}
			else if (name == L"chevron")
			{
				const double d = (std::min)(w, ss * adj(0, 50000));
				Polygon(p, { { 0, 0 }, { w - d, 0 }, { w, h / 2 }, { w - d, h }, { 0, h }, { d, h / 2 } });
			}
			else if (name == L"snip1Rect")
			{
				const double d = ss * adj(0, 16667);
				Polygon(p, { { 0, 0 }, { w - d, 0 }, { w, d }, { w, h }, { 0, h } });
			}
			else if (name == L"snip2SameRect")
			{
				const double d = ss * adj(0, 16667);
				Polygon(p, { { d, 0 }, { w - d, 0 }, { w, d }, { w, h }, { 0, h }, { 0, d } });
			}
			else if (name == L"plus" || name == L"mathPlus")
			{
				const double d = ss * adj(0, 25000);
				Polygon(p, { { d, 0 }, { w - d, 0 }, { w - d, d }, { w, d }, { w, h - d }, { w - d, h - d }, { w - d, h }, { d, h }, { d, h - d }, { 0, h - d }, { 0, d }, { d, d } });
			}
			else if (name == L"mathMinus") { const double d = h * adj(0, 23520) / 2; Polygon(p, { { 0, h / 2 - d }, { w, h / 2 - d }, { w, h / 2 + d }, { 0, h / 2 + d } }); }
			else if (name == L"rightArrow") arrowH(true);
			else if (name == L"leftArrow") arrowH(false);
			else if (name == L"downArrow") arrowV(true);
			else if (name == L"upArrow") arrowV(false);
			else if (name == L"leftRightArrow")
			{
				const double a1 = adj(0, 50000), d = (std::min)(w / 2, ss * adj(1, 50000));
				const double y1 = h / 2 - h * a1 / 2, y2 = h / 2 + h * a1 / 2;
				Polygon(p, { { 0, h / 2 }, { d, 0 }, { d, y1 }, { w - d, y1 }, { w - d, 0 }, { w, h / 2 }, { w - d, h }, { w - d, y2 }, { d, y2 }, { d, h } });
			}
			else if (name == L"star4") Star(p, 4, w, h, adj(0, 12500) * 2);
			else if (name == L"star5") Star(p, 5, w, h, adj(0, 19098) * 2);
			else if (name == L"star6") Star(p, 6, w, h, adj(0, 28868) * 2);
			else if (name == L"star8") Star(p, 8, w, h, adj(0, 38250) * 2);
			else if (name == L"star10") Star(p, 10, w, h, adj(0, 42533) * 2);
			else if (name == L"star12") Star(p, 12, w, h, adj(0, 37500) * 2);
			else if (name == L"wedgeRectCallout" || name == L"wedgeRoundRectCallout" || name == L"wedgeEllipseCallout")
			{
				const double tx = w / 2 + w * adj(0, -20833), ty = h / 2 + h * adj(1, 62500);
				if (name == L"wedgeEllipseCallout") Ellipse(p, 0, 0, w, h);
				else if (name == L"wedgeRoundRectCallout") RoundRect(p, w, h, ss * adj(2, 16667));
				else Polygon(p, { { 0, 0 }, { w, 0 }, { w, h }, { 0, h } });
				// the pointer
				if (ty > h) Polygon(p, { { w * 0.25, h - 1 }, { tx, ty }, { w * 0.42, h - 1 } });
				else if (ty < 0) Polygon(p, { { w * 0.25, 1 }, { tx, ty }, { w * 0.42, 1 } });
				else if (tx < 0) Polygon(p, { { 1, h * 0.25 }, { tx, ty }, { 1, h * 0.42 } });
				else if (tx > w) Polygon(p, { { w - 1, h * 0.25 }, { tx, ty }, { w - 1, h * 0.42 } });
			}
			else if (name == L"line" || name == L"straightConnector1" || name == L"lineInv")
			{
				p.fill = false;
				if (name == L"lineInv") { MoveTo(p, 0, h); LineTo(p, w, 0); }
				else { MoveTo(p, 0, 0); LineTo(p, w, h); }
			}
			else if (name == L"bentConnector2") { p.fill = false; MoveTo(p, 0, 0); LineTo(p, w, 0); LineTo(p, w, h); }
			else if (name == L"bentConnector3" || name == L"bentConnector4" || name == L"bentConnector5")
			{
				p.fill = false;
				const double x = w * adj(0, 50000);
				MoveTo(p, 0, 0); LineTo(p, x, 0); LineTo(p, x, h); LineTo(p, w, h);
			}
			else if (name.compare(0, 15, L"curvedConnector") == 0) { p.fill = false; MoveTo(p, 0, 0); CubicTo(p, w / 2, 0, w / 2, h, w, h); }
			else if (name == L"flowChartDocument")
			{
				MoveTo(p, 0, 0); LineTo(p, w, 0); LineTo(p, w, h * 0.83);
				CubicTo(p, w * 0.75, h * 0.66, w * 0.25, h * 1.05, 0, h * 0.9);
				Close(p);
			}
			else if (name == L"flowChartPredefinedProcess")
			{
				Polygon(p, { { 0, 0 }, { w, 0 }, { w, h }, { 0, h } });
				MoveTo(p, w / 8, 0); LineTo(p, w / 8, h);
				MoveTo(p, w * 7 / 8, 0); LineTo(p, w * 7 / 8, h);
			}
			else if (name == L"can" || name == L"flowChartMagneticDisk")
			{
				const double e = (std::min)(h / 2, ss * adj(0, 25000)) ;
				MoveTo(p, 0, e / 2);
				ArcTo(p, w / 2, e / 2, w / 2, e / 2, 180, 180);
				LineTo(p, w, h - e / 2);
				ArcTo(p, w / 2, h - e / 2, w / 2, e / 2, 0, 180);
				Close(p);
				MoveTo(p, 0, e / 2);
				ArcTo(p, w / 2, e / 2, w / 2, e / 2, 180, -180);
			}
			else if (name == L"heart")
			{
				MoveTo(p, w / 2, h / 4);
				CubicTo(p, w * 0.5, -h * 0.08, w * 1.1, h * 0.05, w * 0.92, h * 0.45);
				LineTo(p, w / 2, h);
				LineTo(p, w * 0.08, h * 0.45);
				CubicTo(p, -w * 0.1, h * 0.05, w * 0.5, -h * 0.08, w / 2, h / 4);
				Close(p);
			}
			else if (name == L"cloud" || name == L"cloudCallout")
			{
				// an approximation: overlapping bumps
				const double bumps[][4] = { { 0.05, 0.3, 0.35, 0.45 }, { 0.25, 0.08, 0.35, 0.4 }, { 0.5, 0.05, 0.35, 0.4 }, { 0.65, 0.2, 0.33, 0.45 }, { 0.5, 0.5, 0.4, 0.45 }, { 0.15, 0.5, 0.4, 0.45 } };
				for (const auto& b : bumps) Ellipse(p, w * b[0], h * b[1], w * b[2], h * b[3]);
			}
			else if (name == L"arc")
			{
				p.fill = false;
				const double st = adj(0, 16200000) * 100000 / 60000, en = adj(1, 0) * 100000 / 60000;
				double sw = en - st;
				if (sw <= 0) sw += 360;
				const double a = st * PI / 180;
				MoveTo(p, w / 2 + w / 2 * std::cos(a), h / 2 + h / 2 * std::sin(a));
				ArcTo(p, w / 2, h / 2, w / 2, h / 2, st, sw);
			}
			else if (name == L"pie" || name == L"chord")
			{
				const double st = adj(0, 0) * 100000 / 60000, en = adj(1, 16200000) * 100000 / 60000;
				double sw = en - st;
				if (sw <= 0) sw += 360;
				const double a = st * PI / 180;
				if (name == L"pie") { MoveTo(p, w / 2, h / 2); LineTo(p, w / 2 + w / 2 * std::cos(a), h / 2 + h / 2 * std::sin(a)); }
				else MoveTo(p, w / 2 + w / 2 * std::cos(a), h / 2 + h / 2 * std::sin(a));
				ArcTo(p, w / 2, h / 2, w / 2, h / 2, st, sw);
				Close(p);
			}
			else if (name == L"blockArc")
			{
				const double st = adj(0, 10800000) * 100000 / 60000, en = adj(1, 0) * 100000 / 60000, d = ss * adj(2, 25000);
				double sw = en - st;
				if (sw <= 0) sw += 360;
				const double a = st * PI / 180, b = (st + sw) * PI / 180;
				const double rx = w / 2, ry = h / 2, ix = (std::max)(0.0, rx - d), iy = (std::max)(0.0, ry - d);
				MoveTo(p, w / 2 + rx * std::cos(a), h / 2 + ry * std::sin(a));
				ArcTo(p, w / 2, h / 2, rx, ry, st, sw);
				LineTo(p, w / 2 + ix * std::cos(b), h / 2 + iy * std::sin(b));
				ArcTo(p, w / 2, h / 2, ix, iy, st + sw, -sw);
				Close(p);
			}
			else
			{
				known = false;
				Polygon(p, { { 0, 0 }, { w, 0 }, { w, h }, { 0, h } });
			}
			return p;
		}

		// ================================================================================================ loading

		bool LoadPresentation(const std::shared_ptr<Package>& package, const CancelFlag& cancel, Presentation& out, Status& st)
		{
			if (!package || package->MainKind() != Kind::PowerPoint) { st.Set(Error::WrongKind, Loc::T("office.the_file_is_not_a_powerpoint_presentation", L"The file is not a PowerPoint presentation.")); return false; }
			try
			{
				out.package = package;
				out.cache = std::make_shared<Presentation::Cache>();
				out.presentationPart = package->MainPart();
				auto doc = CachedDoc(out, out.presentationPart, cancel);
				if (!doc) { st.Set(Error::Corrupt, Loc::T("office.the_presentations_main_part_cannot_be_read", L"The presentation's main part cannot be read.")); return false; }
				const XmlNode* root = doc->Root();
				if (const XmlNode* size = root->Child(L"sldSz"))
				{
					const double cx = size->AttrDouble(L"cx", 12192000), cy = size->AttrDouble(L"cy", 6858000);
					if (cx >= 914400 / 4 && cy >= 914400 / 4 && cx <= 51206400 && cy <= 51206400) { out.widthEmu = cx; out.heightEmu = cy; }
				}
				if (const XmlNode* list = root->Child(L"sldIdLst"))
					for (const XmlNode* s : list->children)
					{
						if (out.slides.size() >= package->GetLimits().maxSlides) { out.warnings.push_back(Loc::W("office.only_the_first_slides_are_shown", L"Only the first {1} slides are shown.", std::to_wstring(out.slides.size()))); break; }
						Relationship rel;
						if (package->FindRelationship(out.presentationPart, ToUtf8(s->AttrOr(L"r:id")), rel) && !rel.external && package->Exists(rel.target))
							out.slides.push_back({ rel.target });
					}
				// the first master's theme
				std::string master;
				if (const XmlNode* masters = root->Child(L"sldMasterIdLst"))
					if (!masters->children.empty())
					{
						Relationship rel;
						if (package->FindRelationship(out.presentationPart, ToUtf8(masters->children[0]->AttrOr(L"r:id")), rel)) master = rel.target;
					}
				std::string themePart;
				if (!master.empty()) { auto t = package->RelationshipsOfType(master, "theme"); if (!t.empty()) themePart = t[0].target; }
				if (themePart.empty()) { auto t = package->RelationshipsOfType(out.presentationPart, "theme"); if (!t.empty()) themePart = t[0].target; }
				out.theme = *CachedTheme(out, themePart);
				if (package->HasMacros()) out.warnings.push_back(Loc::T("office.the_presentation_contains_macros_they_are", L"The presentation contains macros. They are never run."));
				if (root->Child(L"custShowLst")) out.warnings.push_back(Loc::T("office.custom_shows_are_not_supported_all_slides_are", L"Custom shows are not supported: all slides are shown in order."));
				return true;
			}
			catch (const std::bad_alloc&)
			{
				st.Set(Error::OutOfMemory, Loc::T("office.there_is_not_enough_memory_to_open_the", L"There is not enough memory to open the presentation."));
				return false;
			}
		}

		bool LoadSlide(const Presentation& pres, size_t index, const CancelFlag& cancel, Slide& out, Status& st)
		{
			if (index >= pres.slides.size()) { st.Set(Error::MissingPart, Loc::T("office.the_slide_does_not_exist", L"The slide does not exist.")); return false; }
			try
			{
				Ctx ctx;
				ctx.pres = &pres;
				ctx.package = pres.package.get();
				ctx.slide = &out;
				ctx.cancel = cancel;
				out.number = static_cast<int>(index) + 1;
				const std::string part = pres.slides[index].part;
				XmlDocument slideDoc;
				if (!pres.package->ReadXml(part, slideDoc, st, cancel)) return false;
				const XmlNode* root = slideDoc.Root();
				out.hidden = !root->AttrBool(L"show", true);
				ctx.presDoc = CachedDoc(pres, pres.presentationPart, cancel);
				// layout, master, theme
				{
					auto l = pres.package->RelationshipsOfType(part, "slideLayout");
					if (!l.empty()) { ctx.layout.part = l[0].target; ctx.layout.doc = CachedDoc(pres, ctx.layout.part, cancel); }
					if (ctx.layout.doc) { ctx.layout.root = ctx.layout.doc->Root(); ctx.layout.tree = ctx.layout.root->Path({ L"cSld", L"spTree" }); }
					auto m = ctx.layout.part.empty() ? std::vector<Relationship>() : pres.package->RelationshipsOfType(ctx.layout.part, "slideMaster");
					if (!m.empty()) { ctx.master.part = m[0].target; ctx.master.doc = CachedDoc(pres, ctx.master.part, cancel); }
					if (ctx.master.doc) { ctx.master.root = ctx.master.doc->Root(); ctx.master.tree = ctx.master.root->Path({ L"cSld", L"spTree" }); }
					auto t = ctx.master.part.empty() ? std::vector<Relationship>() : pres.package->RelationshipsOfType(ctx.master.part, "theme");
					const std::string themePart = t.empty() ? std::string() : t[0].target;
					ctx.theme = CachedTheme(pres, themePart);
					ctx.themeDoc = CachedDoc(pres, themePart, cancel);
					ctx.themeRoot = ctx.themeDoc ? ctx.themeDoc->Root() : nullptr;
					IndexPlaceholders(ctx.layout);
					IndexPlaceholders(ctx.master);
				}
				// color map: the master's, overridden by the layout and the slide
				ReadClrMap(ctx.master.root ? ctx.master.root->Child(L"clrMap") : nullptr, ctx.clrMap);
				if (ctx.layout.root) if (const XmlNode* o = ctx.layout.root->Path({ L"clrMapOvr", L"overrideClrMapping" })) ReadClrMap(o, ctx.clrMap);
				if (const XmlNode* o = root->Path({ L"clrMapOvr", L"overrideClrMapping" })) ReadClrMap(o, ctx.clrMap);
				// background
				if (!ReadBackground(root, part, ctx, out.background) && !ReadBackground(ctx.layout.root, ctx.layout.part, ctx, out.background) && !ReadBackground(ctx.master.root, ctx.master.part, ctx, out.background))
				{
					out.background.kind = Fill::Solid;
					out.background.color = ThemeColor(ctx, ctx.clrMap.count(L"bg1") ? ctx.clrMap[L"bg1"].c_str() : L"lt1");
				}
				// shapes: master decoration, layout decoration, slide content
				std::vector<GroupXf> groups;
				const bool slideShowsMaster = root->AttrBool(L"showMasterSp", true);
				const bool layoutShowsMaster = ctx.layout.root ? ctx.layout.root->AttrBool(L"showMasterSp", true) : true;
				if (slideShowsMaster && layoutShowsMaster) ReadTree(ctx.master.tree, Origin::Master, ctx.master.part, ctx, groups, nullptr, 0);
				if (slideShowsMaster) ReadTree(ctx.layout.tree, Origin::Layout, ctx.layout.part, ctx, groups, nullptr, 0);
				ReadTree(root->Path({ L"cSld", L"spTree" }), Origin::Slide, part, ctx, groups, nullptr, 0);
				if (IsCancelled(cancel)) { st.Set(Error::Cancelled, Loc::T("common.cancelled", L"Cancelled.")); return false; }
				// shapes with presets the viewer does not know are drawn as rectangles
				for (const Shape& s : out.shapes)
				{
					if (s.kind != Shape::Geometry || s.geometry == L"custom") continue;
					bool known = true;
					PresetPath(s.geometry, 1, 1, s.adjust, known);
					if (!known) { ctx.Warn(Loc::T("office.some_shapes_are_drawn_as_rectangles_their", L"Some shapes are drawn as rectangles (their outline is not supported).")); break; }
				}
				// what is not played or shown
				if (const XmlNode* timing = root->Child(L"timing")) if (timing->Child(L"tnLst")) ctx.Warn(Loc::T("office.animations_are_not_played_the_slide_is_shown", L"Animations are not played (the slide is shown in its final state)."));
				// speaker notes
				for (const Relationship& r : pres.package->RelationshipsOfType(part, "notesSlide"))
				{
					XmlDocument nd;
					Status nst;
					if (!pres.package->ReadXml(r.target, nd, nst, cancel)) break;
					const XmlNode* tree = nd.Root()->Path({ L"cSld", L"spTree" });
					if (!tree) break;
					for (const XmlNode* sp : tree->children)
					{
						const XmlNode* ph = sp->Path({ L"nvSpPr", L"nvPr", L"ph" });
						if (!ph || ph->AttrOr(L"type") != L"body") continue;
						if (const XmlNode* body = sp->Child(L"txBody"))
							for (const XmlNode* p : body->children)
							{
								if (p->name != L"p") continue;
								std::wstring line;
								for (const XmlNode* run : p->children) { if (run->name == L"r" || run->name == L"fld") { if (const XmlNode* t = run->Child(L"t")) line += t->text; } else if (run->name == L"br") line += L"\n"; }
								if (!out.notes.empty()) out.notes += L"\r\n";
								out.notes += line;
							}
					}
					break;
				}
				return true;
			}
			catch (const std::bad_alloc&)
			{
				st.Set(Error::OutOfMemory, Loc::T("office.there_is_not_enough_memory_to_show_this_slide", L"There is not enough memory to show this slide."));
				return false;
			}
		}
	}
}
