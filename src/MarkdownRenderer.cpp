/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// no precompiled header: tests/markdown builds this file alone

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <set>

#include "MarkdownRenderer.h"
#include "scintilla/ILexer.h"
#include "md4c/md4c.h"
extern "C" {
#include "md4c/entity.h"
}

namespace Markdown
{
	namespace
	{
		bool IsAsciiAlpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
		bool IsAsciiDigit(char c) { return c >= '0' && c <= '9'; }
		char AsciiLower(char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }
		std::string Lower(std::string s) { for (char& c : s) c = AsciiLower(c); return s; }

		void AppendUtf8(std::string& out, unsigned cp)
		{
			if (cp == 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
			if (cp < 0x80) out += static_cast<char>(cp);
			else if (cp < 0x800) { out += static_cast<char>(0xC0 | (cp >> 6)); out += static_cast<char>(0x80 | (cp & 0x3F)); }
			else if (cp < 0x10000) { out += static_cast<char>(0xE0 | (cp >> 12)); out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); out += static_cast<char>(0x80 | (cp & 0x3F)); }
			else { out += static_cast<char>(0xF0 | (cp >> 18)); out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F)); out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); out += static_cast<char>(0x80 | (cp & 0x3F)); }
		}

		// &name; &#123; &#x1F; -> UTF-8; false when it is not a known entity
		bool DecodeEntity(const char* text, size_t size, std::string& out)
		{
			if (size < 3 || text[0] != '&' || text[size - 1] != ';') return false;
			if (text[1] == '#')
			{
				unsigned cp = 0;
				size_t i = 2;
				const bool hex = (size > 3 && (text[2] == 'x' || text[2] == 'X'));
				if (hex) ++i;
				if (i >= size - 1) return false;
				for (; i < size - 1; ++i)
				{
					const char c = text[i];
					unsigned d;
					if (IsAsciiDigit(c)) d = static_cast<unsigned>(c - '0');
					else if (hex && c >= 'a' && c <= 'f') d = static_cast<unsigned>(c - 'a' + 10);
					else if (hex && c >= 'A' && c <= 'F') d = static_cast<unsigned>(c - 'A' + 10);
					else return false;
					cp = cp * (hex ? 16 : 10) + d;
					if (cp > 0x10FFFF) cp = 0x110000;
				}
				AppendUtf8(out, cp);
				return true;
			}
			const ENTITY* e = entity_lookup(text, size);
			if (!e) return false;
			AppendUtf8(out, e->codepoints[0]);
			if (e->codepoints[1]) AppendUtf8(out, e->codepoints[1]);
			return true;
		}

		// the value of an MD4C attribute (entities decoded)
		std::string AttributeText(const MD_ATTRIBUTE& a)
		{
			std::string s;
			if (!a.text) return s;
			for (int i = 0; a.substr_offsets[i] < a.size; ++i)
			{
				const MD_OFFSET off = a.substr_offsets[i];
				const MD_SIZE size = a.substr_offsets[i + 1] - off;
				switch (a.substr_types[i])
				{
				case MD_TEXT_NULLCHAR: AppendUtf8(s, 0xFFFD); break;
				case MD_TEXT_ENTITY: if (!DecodeEntity(a.text + off, size, s)) s.append(a.text + off, size); break;
				default: s.append(a.text + off, size); break;
				}
			}
			return s;
		}

		void AppendEscaped(std::string& out, const char* p, size_t n)
		{
			for (size_t i = 0; i < n; ++i)
			{
				switch (p[i])
				{
				case '&': out += "&amp;"; break;
				case '<': out += "&lt;"; break;
				case '>': out += "&gt;"; break;
				case '"': out += "&quot;"; break;
				default: out += p[i]; break;
				}
			}
		}

		// an address in an attribute: like md4c-html, characters outside the URL set are percent encoded
		std::string UrlAttribute(const std::string& url)
		{
			static const char* hex = "0123456789ABCDEF";
			std::string out;
			for (unsigned char c : url)
			{
				if (std::isalnum(c) && c < 0x80) { out += static_cast<char>(c); continue; }
				if (c == '&') { out += "&amp;"; continue; }
				if (c < 0x80 && std::strchr("~-_.+!*(),%#@?=;:/,$", c) && c != 0) { out += static_cast<char>(c); continue; }
				out += '%'; out += hex[c >> 4]; out += hex[c & 15];
			}
			return out;
		}

		std::string Trim(const std::string& s)
		{
			size_t a = 0, b = s.size();
			while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\n' || s[a] == '\r' || s[a] == '\f')) ++a;
			while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\n' || s[b - 1] == '\r' || s[b - 1] == '\f')) --b;
			return s.substr(a, b - a);
		}

		// address of a link; false: no link (the address is not allowed)
		bool RewriteLink(const std::string& raw, const Options& o, std::string& href, UrlKind* pKind = nullptr)
		{
			const std::string url = Trim(raw);
			const UrlKind kind = ClassifyUrl(url);
			if (pKind) *pKind = kind;
			switch (kind)
			{
			case UrlKind::Anchor:
			case UrlKind::Web:
			case UrlKind::Mail:
				href = url;
				return true;
			case UrlKind::Relative:
				// an empty destination links to the document itself: "#" in the preview (no navigation)
				href = o.imageMode == ImageMode::Export ? url : (url.empty() ? std::string("#") : o.linkPrefix + PercentEncodePath(url));
				return true;
			case UrlKind::LocalAbsolute:
				if (o.imageMode == ImageMode::Export) return false;   // no private paths in exported files
				href = o.linkPrefix + PercentEncodePath(url);
				return true;
			default:
				return false;
			}
		}

		enum class ImageAction { Load, Remote, Blocked };
		std::string RewriteImage(const std::string& raw, const Options& o, ImageAction& action)
		{
			const std::string url = Trim(raw);
			switch (ClassifyUrl(url))
			{
			case UrlKind::Data:
				action = IsSafeDataImage(url) ? ImageAction::Load : ImageAction::Blocked;
				return action == ImageAction::Load ? url : std::string();
			case UrlKind::Web:
				action = o.allowRemoteImages ? ImageAction::Load : ImageAction::Remote;
				return url;
			case UrlKind::Relative:
				action = ImageAction::Load;
				return o.imageMode == ImageMode::Export ? url : o.resourcePrefix + PercentEncodePath(url);
			case UrlKind::LocalAbsolute:
				if (o.imageMode == ImageMode::Export) { action = ImageAction::Blocked; return std::string(); }
				action = ImageAction::Load;
				return o.resourcePrefix + PercentEncodePath(url);
			default:
				action = ImageAction::Blocked;
				return std::string();
			}
		}
	}

	// ======================================================================================== addresses

	UrlKind ClassifyUrl(const std::string& raw)
	{
		const std::string url = Trim(raw);
		for (unsigned char c : url) if (c < 0x20 || c == 0x7F) return UrlKind::Unsafe;
		if (url.empty()) return UrlKind::Relative;
		if (url[0] == '#') return UrlKind::Anchor;
		if (url.size() >= 2 && (url[0] == '\\' || url[0] == '/') && (url[1] == '\\' || url[1] == '/'))
		{
			// //host/... resolves to the web; \\server\share is a network path
			return (url[0] == '/' && url[1] == '/') ? UrlKind::Web : UrlKind::LocalAbsolute;
		}
		// scheme: letters, digits, + - . before the first ':' (and before any / ? #)
		size_t colon = std::string::npos;
		for (size_t i = 0; i < url.size(); ++i)
		{
			const char c = url[i];
			if (c == ':') { colon = i; break; }
			if (c == '/' || c == '?' || c == '#' || c == '\\') break;
		}
		if (colon == std::string::npos) return UrlKind::Relative;
		if (colon == 0) return UrlKind::Unsafe;
		if (!IsAsciiAlpha(url[0])) return UrlKind::Relative;
		for (size_t i = 1; i < colon; ++i)
		{
			const char c = url[i];
			if (!IsAsciiAlpha(c) && !IsAsciiDigit(c) && c != '+' && c != '-' && c != '.') return UrlKind::Relative;
		}
		const std::string scheme = Lower(url.substr(0, colon));
		if (scheme.size() == 1) return UrlKind::LocalAbsolute;   // C:\ or C:/
		if (scheme == "http" || scheme == "https") return UrlKind::Web;
		if (scheme == "mailto") return UrlKind::Mail;
		if (scheme == "file") return UrlKind::LocalAbsolute;
		if (scheme == "data") return UrlKind::Data;
		return UrlKind::Unsafe;
	}

	bool IsSafeDataImage(const std::string& raw)
	{
		const std::string url = Lower(Trim(raw).substr(0, 40));
		for (const char* prefix : { "data:image/png", "data:image/jpeg", "data:image/jpg", "data:image/gif", "data:image/webp",
			"data:image/bmp", "data:image/svg+xml", "data:image/x-icon", "data:image/avif" })
		{
			const size_t n = std::strlen(prefix);
			if (url.compare(0, n, prefix) == 0 && (url.size() == n || url[n] == ';' || url[n] == ',')) return true;
		}
		return false;
	}

	std::string PercentEncodePath(const std::string& s)
	{
		static const char* hex = "0123456789ABCDEF";
		std::string out;
		for (unsigned char c : s)
		{
			if ((std::isalnum(c) && c < 0x80) || c == '-' || c == '_' || c == '.' || c == '~') out += static_cast<char>(c);
			else { out += '%'; out += hex[c >> 4]; out += hex[c & 15]; }
		}
		return out;
	}

	std::string PercentDecode(const std::string& s)
	{
		std::string out;
		for (size_t i = 0; i < s.size(); ++i)
		{
			if (s[i] == '%' && i + 2 < s.size() && std::isxdigit(static_cast<unsigned char>(s[i + 1])) && std::isxdigit(static_cast<unsigned char>(s[i + 2])))
			{
				out += static_cast<char>(std::stoi(s.substr(i + 1, 2), nullptr, 16));
				i += 2;
			}
			else out += s[i];
		}
		return out;
	}

	std::string EscapeHtml(const std::string& text)
	{
		std::string out;
		out.reserve(text.size() + 16);
		AppendEscaped(out, text.data(), text.size());
		return out;
	}

	std::string JsonString(const std::string& s)
	{
		static const char* hex = "0123456789abcdef";
		std::string out = "\"";
		out.reserve(s.size() + 16);
		for (size_t i = 0; i < s.size(); ++i)
		{
			const unsigned char c = static_cast<unsigned char>(s[i]);
			switch (c)
			{
			case '"': out += "\\\""; break;
			case '\\': out += "\\\\"; break;
			case '\n': out += "\\n"; break;
			case '\r': out += "\\r"; break;
			case '\t': out += "\\t"; break;
			case '<': out += "\\u003c"; break;   // never closes a script element if the text ends up in one
			default:
				if (c < 0x20) { out += "\\u00"; out += hex[c >> 4]; out += hex[c & 15]; }
				// U+2028 / U+2029 end a line in older JavaScript
				else if (c == 0xE2 && i + 2 < s.size() && static_cast<unsigned char>(s[i + 1]) == 0x80 && (static_cast<unsigned char>(s[i + 2]) == 0xA8 || static_cast<unsigned char>(s[i + 2]) == 0xA9))
				{
					out += static_cast<unsigned char>(s[i + 2]) == 0xA8 ? "\\u2028" : "\\u2029";
					i += 2;
				}
				else out += static_cast<char>(c);
			}
		}
		out += '"';
		return out;
	}

	// ======================================================================================== anchors

	std::string Slugify(const std::string& text, std::map<std::string, int>& used)
	{
		std::string slug;
		const int n = ::MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
		if (n > 0)
		{
			std::wstring w(static_cast<size_t>(n), L'\0');
			::MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), &w[0], n);
			std::wstring lower(w.size(), L'\0');
			if (::LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_LOWERCASE, w.c_str(), static_cast<int>(w.size()), &lower[0], static_cast<int>(lower.size()), nullptr, nullptr, 0) <= 0) lower = w;
			std::vector<WORD> type1(lower.size()), type3(lower.size());
			::GetStringTypeW(CT_CTYPE1, lower.c_str(), static_cast<int>(lower.size()), type1.data());
			::GetStringTypeW(CT_CTYPE3, lower.c_str(), static_cast<int>(lower.size()), type3.data());
			std::wstring kept;
			for (size_t i = 0; i < lower.size(); ++i)
			{
				const wchar_t c = lower[i];
				if (c == L' ') kept += L'-';
				else if (c == L'-' || c == L'_') kept += c;
				else if (c >= 0xD800 && c <= 0xDFFF) continue;   // emoji and other supplementary characters are removed
				else if ((type1[i] & (C1_ALPHA | C1_DIGIT)) || (type3[i] & C3_NONSPACING)) kept += c;
			}
			const int m = ::WideCharToMultiByte(CP_UTF8, 0, kept.c_str(), static_cast<int>(kept.size()), nullptr, 0, nullptr, nullptr);
			if (m > 0)
			{
				slug.assign(static_cast<size_t>(m), '\0');
				::WideCharToMultiByte(CP_UTF8, 0, kept.c_str(), static_cast<int>(kept.size()), &slug[0], m, nullptr, nullptr);
			}
		}
		if (slug.empty()) slug = "section";
		auto it = used.find(slug);
		if (it == used.end()) { used[slug] = 0; return slug; }
		for (;;)
		{
			const std::string candidate = slug + "-" + std::to_string(++it->second);
			if (!used.count(candidate)) { used[candidate] = 0; return candidate; }
		}
	}

	// ======================================================================================== raw HTML

	namespace
	{
		const std::set<std::string>& AllowedTags()
		{
			static const std::set<std::string> tags = {
				"a", "abbr", "b", "bdi", "bdo", "blockquote", "br", "caption", "center", "cite", "code", "col", "colgroup",
				"dd", "del", "details", "dfn", "div", "dl", "dt", "em", "figcaption", "figure", "h1", "h2", "h3", "h4", "h5", "h6",
				"hr", "i", "img", "ins", "kbd", "li", "mark", "ol", "p", "pre", "q", "rp", "rt", "ruby", "s", "samp", "small",
				"span", "strike", "strong", "sub", "summary", "sup", "table", "tbody", "td", "tfoot", "th", "thead", "time",
				"tr", "tt", "u", "ul", "var", "wbr" };
			return tags;
		}
		// removed together with everything up to their end tag
		const std::set<std::string>& DroppedWithContent()
		{
			static const std::set<std::string> tags = { "script", "style", "iframe", "object", "noscript", "template", "textarea",
				"title", "xmp", "noembed", "noframes", "frameset", "applet", "svg", "math", "select", "button", "canvas", "audio", "video", "plaintext" };
			return tags;
		}
		const std::set<std::string>& VoidTags()
		{
			static const std::set<std::string> tags = { "area", "base", "br", "col", "embed", "hr", "img", "input", "link", "meta", "param", "source", "track", "wbr", "frame", "keygen" };
			return tags;
		}
		const std::set<std::string>& AllowedAttributes()
		{
			static const std::set<std::string> attrs = { "title", "align", "valign", "width", "height", "colspan", "rowspan", "alt",
				"open", "start", "type", "dir", "lang", "datetime", "abbr", "scope", "reversed", "span" };
			return attrs;
		}

		std::string DecodeAttributeValue(const std::string& v)
		{
			std::string out;
			for (size_t i = 0; i < v.size(); ++i)
			{
				if (v[i] == '&')
				{
					const size_t semi = v.find(';', i);
					if (semi != std::string::npos && semi - i < 40 && DecodeEntity(v.data() + i, semi - i + 1, out)) { i = semi; continue; }
				}
				out += v[i];
			}
			return out;
		}

		void AppendTextKeepingEntities(std::string& out, const char* p, size_t n)
		{
			for (size_t i = 0; i < n; ++i)
			{
				const char c = p[i];
				if (c == '<') out += "&lt;";
				else if (c == '>') out += "&gt;";
				else if (c == '"') out += "&quot;";
				else if (c == '&')
				{
					size_t j = i + 1;
					if (j < n && p[j] == '#') ++j;
					size_t k = j;
					while (k < n && k - j < 32 && (IsAsciiAlpha(p[k]) || IsAsciiDigit(p[k]))) ++k;
					if (k > j && k < n && p[k] == ';') out += '&'; else out += "&amp;";
				}
				else out += c;
			}
		}
	}

	std::string SanitizeHtml(const std::string& html, const Options& o)
	{
		std::string out;
		const size_t n = html.size();
		size_t i = 0;
		while (i < n)
		{
			const size_t lt = html.find('<', i);
			if (lt == std::string::npos) { AppendTextKeepingEntities(out, html.data() + i, n - i); break; }
			AppendTextKeepingEntities(out, html.data() + i, lt - i);
			i = lt;
			// comments, declarations, processing instructions, CDATA: removed
			if (html.compare(i, 4, "<!--") == 0)
			{
				const size_t end = html.find("-->", i + 4);
				i = (end == std::string::npos) ? n : end + 3;
				continue;
			}
			if (i + 1 < n && (html[i + 1] == '!' || html[i + 1] == '?'))
			{
				const size_t end = html.find('>', i + 2);
				i = (end == std::string::npos) ? n : end + 1;
				continue;
			}
			size_t p = i + 1;
			const bool closing = (p < n && html[p] == '/');
			if (closing) ++p;
			const size_t nameStart = p;
			while (p < n && (IsAsciiAlpha(html[p]) || (p > nameStart && (IsAsciiDigit(html[p]) || html[p] == '-')))) ++p;
			if (p == nameStart) { out += "&lt;"; ++i; continue; }   // not a tag: a lonely '<'
			const std::string name = Lower(html.substr(nameStart, p - nameStart));
			// attributes up to the closing '>' (quotes respected)
			std::vector<std::pair<std::string, std::string>> attrs;
			bool selfClosing = false, terminated = false;
			while (p < n)
			{
				while (p < n && std::isspace(static_cast<unsigned char>(html[p]))) ++p;
				if (p >= n) break;
				if (html[p] == '>') { terminated = true; ++p; break; }
				if (html[p] == '/') { selfClosing = true; ++p; continue; }
				const size_t an = p;
				while (p < n && !std::isspace(static_cast<unsigned char>(html[p])) && html[p] != '=' && html[p] != '>' && html[p] != '/') ++p;
				if (p == an) { ++p; continue; }
				std::string aname = Lower(html.substr(an, p - an));
				std::string value;
				while (p < n && std::isspace(static_cast<unsigned char>(html[p]))) ++p;
				if (p < n && html[p] == '=')
				{
					++p;
					while (p < n && std::isspace(static_cast<unsigned char>(html[p]))) ++p;
					if (p < n && (html[p] == '"' || html[p] == '\''))
					{
						const char q = html[p++];
						const size_t end = html.find(q, p);
						const size_t stop = (end == std::string::npos) ? n : end;
						value = html.substr(p, stop - p);
						p = (end == std::string::npos) ? n : end + 1;
					}
					else
					{
						const size_t vs = p;
						while (p < n && !std::isspace(static_cast<unsigned char>(html[p])) && html[p] != '>') ++p;
						value = html.substr(vs, p - vs);
					}
				}
				attrs.emplace_back(aname, DecodeAttributeValue(value));
			}
			if (!terminated) { out += "&lt;"; ++i; continue; }   // an unterminated tag is text
			i = p;

			if (!closing && DroppedWithContent().count(name))
			{
				// skip to the end tag (case-insensitive); without one, the rest is dropped
				const std::string lowerRest = Lower(html.substr(i));
				const size_t end = lowerRest.find("</" + name);
				if (end == std::string::npos) { i = n; continue; }
				const size_t gt = html.find('>', i + end);
				i = (gt == std::string::npos) ? n : gt + 1;
				continue;
			}
			if (!AllowedTags().count(name)) continue;   // tag removed, its content kept
			if (closing)
			{
				if (!VoidTags().count(name)) out += "</" + name + ">";
				continue;
			}
			std::string tag = "<" + name;
			bool imageBlocked = false;
			std::string imageAlt;
			for (const auto& a : attrs)
			{
				if (name == "a" && a.first == "href")
				{
					std::string href;
					if (RewriteLink(a.second, o, href)) tag += " href=\"" + UrlAttribute(href) + "\"";
				}
				else if (name == "img" && a.first == "src")
				{
					ImageAction action;
					const std::string src = RewriteImage(a.second, o, action);
					if (action == ImageAction::Load) tag += " src=\"" + UrlAttribute(src) + "\"";
					else imageBlocked = true;
				}
				else if (AllowedAttributes().count(a.first))
				{
					if (a.first == "alt") imageAlt = a.second;
					tag += " " + a.first + "=\"" + EscapeHtml(a.second) + "\"";
				}
			}
			if (name == "img")
			{
				if (imageBlocked) { out += "<span class=\"md-image-blocked\">" + EscapeHtml(imageAlt.empty() ? std::string("image") : imageAlt) + "</span>"; continue; }
				tag += " loading=\"lazy\"";
			}
			out += tag + ">";
		}
		return out;
	}

	// ======================================================================================== highlighting

	namespace
	{
		// the text of one code block for a Lexilla lexer (no window, no Scintilla document)
		class LexDocument : public Scintilla::IDocument
		{
		public:
			explicit LexDocument(const std::string& text) : m_text(text), m_styles(text.size(), 0)
			{
				m_lineStarts.push_back(0);
				for (size_t i = 0; i < text.size(); ++i)
				{
					if (text[i] == '\n' || (text[i] == '\r' && (i + 1 >= text.size() || text[i + 1] != '\n'))) m_lineStarts.push_back(static_cast<Sci_Position>(i + 1));
				}
				m_levels.assign(m_lineStarts.size() + 1, 0x400);
				m_lineStates.assign(m_lineStarts.size() + 1, 0);
			}
			const std::vector<char>& Styles() const { return m_styles; }

			int SCI_METHOD Version() const override { return Scintilla::dvRelease4; }
			void SCI_METHOD SetErrorStatus(int) override {}
			Sci_Position SCI_METHOD Length() const override { return static_cast<Sci_Position>(m_text.size()); }
			void SCI_METHOD GetCharRange(char* buffer, Sci_Position position, Sci_Position length) const override
			{
				for (Sci_Position i = 0; i < length; ++i)
				{
					const Sci_Position p = position + i;
					buffer[i] = (p >= 0 && p < Length()) ? m_text[static_cast<size_t>(p)] : '\0';
				}
			}
			char SCI_METHOD StyleAt(Sci_Position position) const override
			{
				return (position >= 0 && position < Length()) ? m_styles[static_cast<size_t>(position)] : 0;
			}
			Sci_Position SCI_METHOD LineFromPosition(Sci_Position position) const override
			{
				auto it = std::upper_bound(m_lineStarts.begin(), m_lineStarts.end(), position);
				return static_cast<Sci_Position>((it - m_lineStarts.begin()) - 1);
			}
			Sci_Position SCI_METHOD LineStart(Sci_Position line) const override
			{
				if (line < 0) return 0;
				if (line >= static_cast<Sci_Position>(m_lineStarts.size())) return Length();
				return m_lineStarts[static_cast<size_t>(line)];
			}
			int SCI_METHOD GetLevel(Sci_Position line) const override { return (line >= 0 && line < static_cast<Sci_Position>(m_levels.size())) ? m_levels[static_cast<size_t>(line)] : 0x400; }
			int SCI_METHOD SetLevel(Sci_Position line, int level) override
			{
				if (line < 0 || line >= static_cast<Sci_Position>(m_levels.size())) return 0;
				const int old = m_levels[static_cast<size_t>(line)];
				m_levels[static_cast<size_t>(line)] = level;
				return old;
			}
			int SCI_METHOD GetLineState(Sci_Position line) const override { return (line >= 0 && line < static_cast<Sci_Position>(m_lineStates.size())) ? m_lineStates[static_cast<size_t>(line)] : 0; }
			int SCI_METHOD SetLineState(Sci_Position line, int state) override
			{
				if (line < 0 || line >= static_cast<Sci_Position>(m_lineStates.size())) return 0;
				const int old = m_lineStates[static_cast<size_t>(line)];
				m_lineStates[static_cast<size_t>(line)] = state;
				return old;
			}
			void SCI_METHOD StartStyling(Sci_Position position) override { m_stylingPos = position; }
			bool SCI_METHOD SetStyleFor(Sci_Position length, char style) override
			{
				for (Sci_Position i = 0; i < length && m_stylingPos < Length(); ++i) m_styles[static_cast<size_t>(m_stylingPos++)] = style;
				return true;
			}
			bool SCI_METHOD SetStyles(Sci_Position length, const char* styles) override
			{
				for (Sci_Position i = 0; i < length && m_stylingPos < Length(); ++i) m_styles[static_cast<size_t>(m_stylingPos++)] = styles[i];
				return true;
			}
			void SCI_METHOD DecorationSetCurrentIndicator(int) override {}
			void SCI_METHOD DecorationFillRange(Sci_Position, int, Sci_Position) override {}
			void SCI_METHOD ChangeLexerState(Sci_Position, Sci_Position) override {}
			int SCI_METHOD CodePage() const override { return 65001; }
			bool SCI_METHOD IsDBCSLeadByte(char) const override { return false; }
			const char* SCI_METHOD BufferPointer() override { return m_text.c_str(); }
			int SCI_METHOD GetLineIndentation(Sci_Position line) override
			{
				int indent = 0;
				for (Sci_Position p = LineStart(line); p < Length(); ++p)
				{
					const char c = m_text[static_cast<size_t>(p)];
					if (c == ' ') ++indent;
					else if (c == '\t') indent = (indent / 4 + 1) * 4;
					else break;
				}
				return indent;
			}
			Sci_Position SCI_METHOD LineEnd(Sci_Position line) const override
			{
				Sci_Position end = LineStart(line + 1);
				if (end > LineStart(line) && end <= Length() && end > 0 && m_text[static_cast<size_t>(end - 1)] == '\n') --end;
				if (end > LineStart(line) && end > 0 && m_text[static_cast<size_t>(end - 1)] == '\r') --end;
				return end;
			}
			Sci_Position SCI_METHOD GetRelativePosition(Sci_Position start, Sci_Position offset) const override
			{
				Sci_Position p = start;
				while (offset > 0 && p < Length()) { ++p; while (p < Length() && (static_cast<unsigned char>(m_text[static_cast<size_t>(p)]) & 0xC0) == 0x80) ++p; --offset; }
				while (offset < 0 && p > 0) { --p; while (p > 0 && (static_cast<unsigned char>(m_text[static_cast<size_t>(p)]) & 0xC0) == 0x80) --p; ++offset; }
				return (offset == 0) ? p : -1;
			}
			int SCI_METHOD GetCharacterAndWidth(Sci_Position position, Sci_Position* pWidth) const override
			{
				if (position < 0 || position >= Length()) { if (pWidth) *pWidth = 1; return 0; }
				const unsigned char c = static_cast<unsigned char>(m_text[static_cast<size_t>(position)]);
				int len = (c < 0x80) ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 1;
				if (position + len > Length()) len = 1;
				unsigned cp = (len == 1) ? c : (len == 2) ? (c & 0x1F) : (len == 3) ? (c & 0x0F) : (c & 0x07);
				for (int k = 1; k < len; ++k) cp = (cp << 6) | (static_cast<unsigned char>(m_text[static_cast<size_t>(position + k)]) & 0x3F);
				if (pWidth) *pWidth = len;
				return static_cast<int>(cp);
			}
		private:
			const std::string& m_text;
			std::vector<char> m_styles;
			std::vector<Sci_Position> m_lineStarts;
			std::vector<int> m_levels, m_lineStates;
			Sci_Position m_stylingPos = 0;
		};

		bool StyleHasLook(const HighlightSet& set, const HighlightStyle& s)
		{
			return (s.fore >= 0 && s.fore != set.editorFore) || (s.back >= 0 && s.back != set.editorBack) || s.bold == 1 || s.italic == 1 || s.underline == 1;
		}
	}

	std::string FenceLanguage(const std::string& info)
	{
		// "python", "{.python}", "python title=x", "c++": the first word, lower case, braces and a leading dot removed
		std::string key = Lower(Trim(info));
		const size_t first = key.find_first_not_of(" \t{.");
		if (first == std::string::npos) return std::string();
		key.erase(0, first);
		const size_t end = key.find_first_of(" \t{},");
		if (end != std::string::npos) key.resize(end);
		return key;
	}

	const HighlightLanguage* HighlightSet::Find(const std::string& fence, int* pIndex) const
	{
		auto it = lookup.find(FenceLanguage(fence));
		if (it == lookup.end() || it->second < 0 || it->second >= static_cast<int>(languages.size())) return nullptr;
		if (pIndex) *pIndex = it->second;
		return &languages[static_cast<size_t>(it->second)];
	}

	bool HighlightCode(const HighlightSet& set, int index, const std::string& code, std::string& html, std::map<int, std::vector<int>>& usedStyles)
	{
		if (!set.createLexer || index < 0 || index >= static_cast<int>(set.languages.size())) return false;
		const HighlightLanguage& lang = set.languages[static_cast<size_t>(index)];
		if (lang.lexer.empty() || code.empty()) return false;
		Scintilla::ILexer5* lexer = set.createLexer(lang.lexer.c_str());
		if (!lexer) return false;
		LexDocument doc(code);
		for (const auto& kv : lang.properties) lexer->PropertySet(kv.first.c_str(), kv.second.c_str());
		for (const auto& kv : lang.keywords) if (kv.first >= 0 && kv.first < 9) lexer->WordListSet(kv.first, kv.second.c_str());
		lexer->Lex(0, static_cast<Sci_Position>(code.size()), 0, &doc);
		lexer->Release();

		const std::vector<char>& styles = doc.Styles();
		std::vector<int>& used = usedStyles[index];
		size_t runStart = 0;
		while (runStart < code.size())
		{
			const int style = static_cast<unsigned char>(styles[runStart]);
			size_t runEnd = runStart + 1;
			while (runEnd < code.size() && static_cast<unsigned char>(styles[runEnd]) == style) ++runEnd;
			auto s = lang.styles.find(style);
			const bool look = (s != lang.styles.end()) && StyleHasLook(set, s->second);
			if (look)
			{
				html += "<span class=\"hl" + std::to_string(index) + "-" + std::to_string(style) + "\">";
				if (std::find(used.begin(), used.end(), style) == used.end()) used.push_back(style);
			}
			AppendEscaped(html, code.data() + runStart, runEnd - runStart);
			if (look) html += "</span>";
			runStart = runEnd;
		}
		return true;
	}

	std::string HighlightCss(const HighlightSet& set, const std::map<int, std::vector<int>>& usedStyles)
	{
		std::string css;
		if (usedStyles.empty()) return css;
		css += "pre.code-block.highlighted{";
		if (set.editorBack >= 0) css += "background-color:" + ColorCss(set.editorBack) + ";";
		if (set.editorFore >= 0) css += "color:" + ColorCss(set.editorFore) + ";";
		css += "}\n";
		for (const auto& kv : usedStyles)
		{
			if (kv.first < 0 || kv.first >= static_cast<int>(set.languages.size())) continue;
			const HighlightLanguage& lang = set.languages[static_cast<size_t>(kv.first)];
			for (int style : kv.second)
			{
				auto s = lang.styles.find(style);
				if (s == lang.styles.end()) continue;
				css += ".hl" + std::to_string(kv.first) + "-" + std::to_string(style) + "{";
				if (s->second.fore >= 0) css += "color:" + ColorCss(s->second.fore) + ";";
				if (s->second.back >= 0 && s->second.back != set.editorBack) css += "background-color:" + ColorCss(s->second.back) + ";";
				if (s->second.bold == 1) css += "font-weight:bold;";
				if (s->second.italic == 1) css += "font-style:italic;";
				if (s->second.underline == 1) css += "text-decoration:underline;";
				css += "}\n";
			}
		}
		return css;
	}

	// ======================================================================================== rendering

	namespace
	{
		constexpr size_t LINE_FIELD = 10;    // width of the data-line placeholder
		const char* const LINE_ATTR = " data-line=\"";

		struct PendingLine { std::string* buf; size_t pos; int line; };
		struct SpanState { int kind; std::string src, title; ImageAction action; std::string alt; };   // kind: 0 link, 1 blocked link, 2 image

		struct Renderer
		{
			const char* input = nullptr;
			size_t inputSize = 0;
			std::vector<size_t> lineStarts;
			const Options* o = nullptr;
			const HighlightSet* hs = nullptr;
			Result* r = nullptr;

			std::string out;
			std::string* w = &out;                 // current output (the heading buffer while in a heading)
			std::vector<PendingLine> pending;      // open blocks waiting for their source line
			std::vector<SpanState> spans;
			int imageNesting = 0;
			std::map<std::string, int> slugs;

			bool inHeading = false; int headingLevel = 1; int headingLine = 0;
			std::string headingHtml, headingText;
			bool inCode = false; std::string code, codeLang; int codeLine = 0; bool codeFenced = false;
			bool inHtmlBlock = false; std::string htmlBlock;
			struct Quote { size_t tagPos; size_t contentPos; size_t pendingIndex; };
			std::vector<Quote> quotes;
			std::map<int, std::vector<int>> usedStyles;

			int LineOf(const char* p) const
			{
				if (!p || p < input || p >= input + inputSize) return 0;
				const size_t off = static_cast<size_t>(p - input);
				auto it = std::upper_bound(lineStarts.begin(), lineStarts.end(), off);
				return static_cast<int>(it - lineStarts.begin());   // 1-based
			}
			void SeeLine(int line)
			{
				if (line <= 0) return;
				for (size_t i = pending.size(); i-- > 0;)
				{
					PendingLine& pl = pending[i];
					if (pl.line > 0) break;
					pl.line = line;
					if (pl.buf)
					{
						const std::string digits = std::to_string(line);
						if (digits.size() <= LINE_FIELD) pl.buf->replace(pl.pos, digits.size(), digits);
					}
				}
				if (inHeading && headingLine == 0) headingLine = line;
				if (inCode && codeLine == 0) codeLine = line;
			}
			// "<tag" + placeholder; the caller adds the rest and the '>'
			void OpenBlock(const char* tagStart)
			{
				*w += tagStart;
				if (o->sourceLines)
				{
					*w += LINE_ATTR;
					pending.push_back({ w, w->size(), 0 });
					w->append(LINE_FIELD, ' ');
					*w += '"';
				}
				else pending.push_back({ nullptr, 0, 0 });
			}
			void CloseBlock() { if (!pending.empty()) pending.pop_back(); }
			std::string LineAttr(int line) const
			{
				if (!o->sourceLines || line <= 0) return std::string();
				return std::string(LINE_ATTR) + std::to_string(line) + "\"";
			}

			void Text(const char* p, size_t n)
			{
				if (imageNesting > 0 && !spans.empty()) AppendEscaped(spans.back().alt, p, n);
				else AppendEscaped(*w, p, n);
				if (inHeading) headingText.append(p, n);
			}
		};

		const char* AlignClass(MD_ALIGN a)
		{
			switch (a) { case MD_ALIGN_LEFT: return " class=\"al-l\""; case MD_ALIGN_CENTER: return " class=\"al-c\""; case MD_ALIGN_RIGHT: return " class=\"al-r\""; default: return ""; }
		}

		// > [!NOTE] ... : the blockquote becomes an alert box
		bool RewriteAlert(Renderer& R, const Renderer::Quote& q, int line)
		{
			std::string& out = R.out;
			if (q.contentPos > out.size()) return false;
			size_t p = q.contentPos;
			if (out.compare(p, 2, "<p") != 0) return false;
			const size_t gt = out.find('>', p);
			if (gt == std::string::npos) return false;
			const size_t markerPos = gt + 1;
			if (out.compare(markerPos, 2, "[!") != 0) return false;
			const size_t close = out.find(']', markerPos);
			if (close == std::string::npos || close - markerPos > 12) return false;
			const std::string type = Lower(out.substr(markerPos + 2, close - markerPos - 2));
			static const std::map<std::string, std::string> titles = { { "note", "Note" }, { "tip", "Tip" }, { "important", "Important" }, { "warning", "Warning" }, { "caution", "Caution" } };
			auto t = titles.find(type);
			if (t == titles.end()) return false;
			size_t after = close + 1;
			std::string content;
			if (out.compare(after, 5, "</p>\n") == 0) content = out.substr(after + 5);                 // the marker was alone: paragraph removed
			else if (after < out.size() && out[after] == '\n') content = out.substr(p, markerPos - p) + out.substr(after + 1);
			else return false;   // text on the marker line: not an alert (as on GitHub)
			std::string box = "<div class=\"markdown-alert markdown-alert-" + type + "\"" + R.LineAttr(line) + ">\n<p class=\"markdown-alert-title\">" + t->second + "</p>\n" + content;
			out.resize(q.tagPos);
			out += box;
			return true;
		}

		int EnterBlock(MD_BLOCKTYPE type, void* detail, void* userdata)
		{
			Renderer& R = *static_cast<Renderer*>(userdata);
			std::string& w = *R.w;
			switch (type)
			{
			case MD_BLOCK_DOC: break;
			case MD_BLOCK_QUOTE:
			{
				Renderer::Quote q;
				q.tagPos = w.size();
				R.OpenBlock("<blockquote");
				w += ">\n";
				q.contentPos = w.size();
				q.pendingIndex = R.pending.size() - 1;
				R.quotes.push_back(q);
				break;
			}
			case MD_BLOCK_UL: R.OpenBlock("<ul"); w += ">\n"; break;
			case MD_BLOCK_OL:
			{
				const auto* d = static_cast<const MD_BLOCK_OL_DETAIL*>(detail);
				R.OpenBlock("<ol");
				if (d->start != 1) w += " start=\"" + std::to_string(d->start) + "\"";
				w += ">\n";
				break;
			}
			case MD_BLOCK_LI:
			{
				const auto* d = static_cast<const MD_BLOCK_LI_DETAIL*>(detail);
				if (d->is_task)
				{
					R.OpenBlock("<li class=\"task-list-item\"");
					w += "><input type=\"checkbox\" class=\"task-list-item-checkbox\" disabled";
					if (d->task_mark == 'x' || d->task_mark == 'X') w += " checked";
					w += ">";
					R.SeeLine(R.LineOf(R.input + d->task_mark_offset));
				}
				else { R.OpenBlock("<li"); w += ">"; }
				break;
			}
			case MD_BLOCK_HR: w += "<hr>\n"; break;
			case MD_BLOCK_H:
				R.inHeading = true;
				R.headingLevel = static_cast<int>(static_cast<const MD_BLOCK_H_DETAIL*>(detail)->level);
				R.headingLine = 0;
				R.headingHtml.clear();
				R.headingText.clear();
				R.w = &R.headingHtml;
				break;
			case MD_BLOCK_CODE:
			{
				const auto* d = static_cast<const MD_BLOCK_CODE_DETAIL*>(detail);
				R.inCode = true;
				R.code.clear();
				R.codeLine = 0;
				R.codeFenced = d->fence_char != 0;
				R.codeLang = AttributeText(d->lang);
				break;
			}
			case MD_BLOCK_HTML: R.inHtmlBlock = true; R.htmlBlock.clear(); break;
			case MD_BLOCK_P: R.OpenBlock("<p"); w += ">"; break;
			case MD_BLOCK_TABLE: w += "<div class=\"table-wrap\">"; R.OpenBlock("<table"); w += ">\n"; break;
			case MD_BLOCK_THEAD: w += "<thead>\n"; break;
			case MD_BLOCK_TBODY: w += "<tbody>\n"; break;
			case MD_BLOCK_TR: R.OpenBlock("<tr"); w += ">\n"; break;
			case MD_BLOCK_TH: w += "<th"; w += AlignClass(static_cast<const MD_BLOCK_TD_DETAIL*>(detail)->align); w += ">"; break;
			case MD_BLOCK_TD: w += "<td"; w += AlignClass(static_cast<const MD_BLOCK_TD_DETAIL*>(detail)->align); w += ">"; break;
			}
			return 0;
		}

		int LeaveBlock(MD_BLOCKTYPE type, void* detail, void* userdata)
		{
			Renderer& R = *static_cast<Renderer*>(userdata);
			switch (type)
			{
			case MD_BLOCK_DOC: break;
			case MD_BLOCK_QUOTE:
			{
				const Renderer::Quote q = R.quotes.back();
				R.quotes.pop_back();
				const int line = (q.pendingIndex < R.pending.size()) ? R.pending[q.pendingIndex].line : 0;
				R.CloseBlock();
				if (R.o->alerts && RewriteAlert(R, q, line)) R.out += "</div>\n";
				else R.out += "</blockquote>\n";
				break;
			}
			case MD_BLOCK_UL: *R.w += "</ul>\n"; R.CloseBlock(); break;
			case MD_BLOCK_OL: *R.w += "</ol>\n"; R.CloseBlock(); break;
			case MD_BLOCK_LI: *R.w += "</li>\n"; R.CloseBlock(); break;
			case MD_BLOCK_HR: break;
			case MD_BLOCK_H:
			{
				R.inHeading = false;
				R.w = &R.out;
				Heading h;
				h.level = R.headingLevel;
				h.text = Trim(R.headingText);
				h.line = R.headingLine;
				if (R.o->headingAnchors) h.id = Slugify(h.text, R.slugs);
				const std::string level = std::to_string(h.level);
				R.out += "<h" + level;
				if (!h.id.empty()) R.out += " id=\"" + EscapeHtml(h.id) + "\"";
				R.out += R.LineAttr(h.line) + ">" + R.headingHtml + "</h" + level + ">\n";
				R.r->outline.push_back(h);
				break;
			}
			case MD_BLOCK_CODE:
			{
				R.inCode = false;
				++R.r->codeBlocks;
				const int line = (R.codeLine > 0 && R.codeFenced) ? R.codeLine - 1 : R.codeLine;
				std::string body;
				bool highlighted = false;
				int index = -1;
				if (R.o->highlight && R.hs && !R.codeLang.empty() && R.code.size() <= R.o->maxHighlightBytes && R.hs->Find(R.codeLang, &index))
					highlighted = HighlightCode(*R.hs, index, R.code, body, R.usedStyles);
				if (!highlighted) { body.clear(); AppendEscaped(body, R.code.data(), R.code.size()); }
				else ++R.r->highlightedBlocks;
				std::string& w = *R.w;
				w += highlighted ? "<pre class=\"code-block highlighted\"" : "<pre class=\"code-block\"";
				w += R.LineAttr(line);
				w += "><code";
				const std::string language = FenceLanguage(R.codeLang);
				if (!language.empty()) w += " class=\"language-" + EscapeHtml(language) + "\"";
				w += ">" + body + "</code></pre>\n";
				break;
			}
			case MD_BLOCK_HTML:
				R.inHtmlBlock = false;
				*R.w += SanitizeHtml(R.htmlBlock, *R.o);
				*R.w += "\n";
				break;
			case MD_BLOCK_P: *R.w += "</p>\n"; R.CloseBlock(); break;
			case MD_BLOCK_TABLE: *R.w += "</table></div>\n"; R.CloseBlock(); break;
			case MD_BLOCK_THEAD: *R.w += "</thead>\n"; break;
			case MD_BLOCK_TBODY: *R.w += "</tbody>\n"; break;
			case MD_BLOCK_TR: *R.w += "</tr>\n"; R.CloseBlock(); break;
			case MD_BLOCK_TH: *R.w += "</th>\n"; break;
			case MD_BLOCK_TD: *R.w += "</td>\n"; break;
			}
			(void)detail;
			return 0;
		}

		int EnterSpan(MD_SPANTYPE type, void* detail, void* userdata)
		{
			Renderer& R = *static_cast<Renderer*>(userdata);
			if (R.imageNesting > 0)
			{
				if (type == MD_SPAN_IMG) ++R.imageNesting;   // nested image: only its text goes into the alt text
				return 0;
			}
			std::string& w = *R.w;
			switch (type)
			{
			case MD_SPAN_EM: w += "<em>"; break;
			case MD_SPAN_STRONG: w += "<strong>"; break;
			case MD_SPAN_DEL: w += "<del>"; break;
			case MD_SPAN_CODE: w += "<code>"; break;
			case MD_SPAN_U: w += "<u>"; break;
			case MD_SPAN_A:
			{
				const auto* d = static_cast<const MD_SPAN_A_DETAIL*>(detail);
				UrlKind kind;
				std::string href;
				SpanState s{};
				if (!RewriteLink(AttributeText(d->href), *R.o, href, &kind))
				{
					s.kind = 1;
					++R.r->blockedLinks;
					w += "<span class=\"md-link-blocked\" title=\"Link not allowed\">";
				}
				else
				{
					s.kind = 0;
					w += "<a href=\"" + UrlAttribute(href) + "\"";
					if (d->title.text) w += " title=\"" + EscapeHtml(AttributeText(d->title)) + "\"";
					if (kind == UrlKind::Web || kind == UrlKind::Mail) w += " class=\"external\"";
					w += ">";
				}
				R.spans.push_back(s);
				break;
			}
			case MD_SPAN_IMG:
			{
				const auto* d = static_cast<const MD_SPAN_IMG_DETAIL*>(detail);
				SpanState s{};
				s.kind = 2;
				s.src = RewriteImage(AttributeText(d->src), *R.o, s.action);
				if (d->title.text) s.title = AttributeText(d->title);
				R.spans.push_back(s);
				R.imageNesting = 1;
				break;
			}
			default: break;
			}
			return 0;
		}

		int LeaveSpan(MD_SPANTYPE type, void* detail, void* userdata)
		{
			Renderer& R = *static_cast<Renderer*>(userdata);
			(void)detail;
			if (R.imageNesting > 0)
			{
				// inside an image only its own end matters: nested spans wrote nothing
				if (type != MD_SPAN_IMG) return 0;
				if (R.imageNesting > 1) { --R.imageNesting; return 0; }
			}
			std::string& w = *R.w;
			switch (type)
			{
			case MD_SPAN_EM: w += "</em>"; break;
			case MD_SPAN_STRONG: w += "</strong>"; break;
			case MD_SPAN_DEL: w += "</del>"; break;
			case MD_SPAN_CODE: w += "</code>"; break;
			case MD_SPAN_U: w += "</u>"; break;
			case MD_SPAN_A:
				if (!R.spans.empty()) { w += R.spans.back().kind == 0 ? "</a>" : "</span>"; R.spans.pop_back(); }
				break;
			case MD_SPAN_IMG:
			{
				if (R.spans.empty()) break;
				const SpanState s = R.spans.back();
				R.spans.pop_back();
				R.imageNesting = 0;
				if (s.action == ImageAction::Load)
				{
					w += "<img src=\"" + UrlAttribute(s.src) + "\" alt=\"" + s.alt + "\"";
					if (!s.title.empty()) w += " title=\"" + EscapeHtml(s.title) + "\"";
					w += " loading=\"lazy\">";
				}
				else if (s.action == ImageAction::Remote)
				{
					// not loaded: a link the user can click to open the image in the browser
					++R.r->blockedImages;
					w += "<a class=\"md-image-blocked external\" href=\"" + UrlAttribute(s.src) + "\" title=\"Image from the internet, not loaded (Settings: Markdown, Load images from the internet)\">" + (s.alt.empty() ? std::string("image") : s.alt) + "</a>";
				}
				else
				{
					++R.r->blockedImages;
					w += "<span class=\"md-image-blocked\" title=\"Image not allowed\">" + (s.alt.empty() ? std::string("image") : s.alt) + "</span>";
				}
				break;
			}
			default: break;
			}
			return 0;
		}

		int TextCallback(MD_TEXTTYPE type, const MD_CHAR* text, MD_SIZE size, void* userdata)
		{
			Renderer& R = *static_cast<Renderer*>(userdata);
			if (type == MD_TEXT_NORMAL || type == MD_TEXT_CODE || type == MD_TEXT_HTML || type == MD_TEXT_ENTITY) R.SeeLine(R.LineOf(text));
			if (R.inCode)
			{
				if (type == MD_TEXT_NULLCHAR) AppendUtf8(R.code, 0xFFFD); else R.code.append(text, size);
				return 0;
			}
			if (R.inHtmlBlock) { R.htmlBlock.append(text, size); return 0; }
			switch (type)
			{
			case MD_TEXT_NULLCHAR: { std::string s; AppendUtf8(s, 0xFFFD); R.Text(s.data(), s.size()); break; }
			case MD_TEXT_BR: if (R.imageNesting > 0 && !R.spans.empty()) R.spans.back().alt += ' '; else *R.w += "<br>\n"; break;
			case MD_TEXT_SOFTBR: if (R.imageNesting > 0 && !R.spans.empty()) R.spans.back().alt += ' '; else *R.w += "\n"; if (R.inHeading) R.headingText += ' '; break;
			case MD_TEXT_HTML: if (R.imageNesting == 0) *R.w += SanitizeHtml(std::string(text, size), *R.o); break;
			case MD_TEXT_ENTITY:
			{
				std::string s;
				if (!DecodeEntity(text, size, s)) s.assign(text, size);
				R.Text(s.data(), s.size());
				break;
			}
			default: R.Text(text, size); break;
			}
			return 0;
		}

		// data-line placeholders: padding removed, unfilled ones dropped
		void CompactLineAttributes(std::string& html)
		{
			std::string out;
			out.reserve(html.size());
			const std::string attr = LINE_ATTR;
			size_t i = 0;
			for (;;)
			{
				const size_t a = html.find(attr, i);
				if (a == std::string::npos) { out.append(html, i, std::string::npos); break; }
				const size_t v = a + attr.size();
				const size_t close = html.find('"', v);
				if (close == std::string::npos) { out.append(html, i, std::string::npos); break; }
				out.append(html, i, a - i);
				std::string value = html.substr(v, close - v);
				const size_t last = value.find_last_not_of(' ');
				if (last != std::string::npos) { value.resize(last + 1); out += attr + value + "\""; }
				i = close + 1;
			}
			html.swap(out);
		}
	}

	Result Render(const std::string& markdown, const Options& options, const HighlightSet* highlight)
	{
		Result result;
		Renderer R;
		R.o = &options;
		R.hs = highlight;
		R.r = &result;
		size_t skip = 0;
		if (markdown.size() >= 3 && static_cast<unsigned char>(markdown[0]) == 0xEF && static_cast<unsigned char>(markdown[1]) == 0xBB && static_cast<unsigned char>(markdown[2]) == 0xBF) skip = 3;
		R.input = markdown.data() + skip;
		R.inputSize = markdown.size() - skip;
		R.lineStarts.push_back(0);
		for (size_t i = 0; i < R.inputSize; ++i)
		{
			const char c = R.input[i];
			if (c == '\n' || (c == '\r' && (i + 1 >= R.inputSize || R.input[i + 1] != '\n'))) R.lineStarts.push_back(i + 1);
		}
		R.out.reserve(R.inputSize + R.inputSize / 2 + 256);

		unsigned flags = 0;
		if (options.tables) flags |= MD_FLAG_TABLES;
		if (options.strikethrough) flags |= MD_FLAG_STRIKETHROUGH;
		if (options.taskLists) flags |= MD_FLAG_TASKLISTS;
		if (options.autolinks) flags |= MD_FLAG_PERMISSIVEAUTOLINKS;
		if (!options.allowRawHtml) flags |= MD_FLAG_NOHTML;

		MD_PARSER parser = {};
		parser.abi_version = 0;
		parser.flags = flags;
		parser.enter_block = EnterBlock;
		parser.leave_block = LeaveBlock;
		parser.enter_span = EnterSpan;
		parser.leave_span = LeaveSpan;
		parser.text = TextCallback;
		const int rc = md_parse(R.input, static_cast<MD_SIZE>(R.inputSize), &parser, &R);
		result.ok = (rc == 0);
		if (options.sourceLines) CompactLineAttributes(R.out);
		result.body.swap(R.out);
		if (highlight) result.codeCss = HighlightCss(*highlight, R.usedStyles);
		return result;
	}

	// ======================================================================================== page

	std::string ColorCss(int bgr)
	{
		char buf[16];
		std::snprintf(buf, sizeof(buf), "#%02x%02x%02x", bgr & 0xFF, (bgr >> 8) & 0xFF, (bgr >> 16) & 0xFF);
		return buf;
	}

	namespace
	{
		std::string FontList(const std::string& families, const char* fallback)
		{
			// every family quoted (a family name cannot break out of the declaration), then the generic fallback
			std::string out;
			size_t start = 0;
			while (start <= families.size())
			{
				size_t comma = families.find(',', start);
				if (comma == std::string::npos) comma = families.size();
				std::string name = Trim(families.substr(start, comma - start));
				std::string clean;
				for (char c : name) if (c != '"' && c != '\'' && c != ';' && c != '{' && c != '}' && c != '<' && c != '>' && c != '\\') clean += c;
				if (!clean.empty()) { if (!out.empty()) out += ","; out += "\"" + clean + "\""; }
				start = comma + 1;
			}
			if (!out.empty()) out += ",";
			return out + fallback;
		}
	}

	std::string BuildCss(const ThemeColors& t, const Appearance& a)
	{
		const std::string bg = ColorCss(t.background), fg = ColorCss(t.text), fg2 = ColorCss(t.secondaryText), border = ColorCss(t.border);
		const int fontPx = (std::max)(8, (std::min)(a.fontSizePx, 48));
		const int codePx = (std::max)(8, (std::min)(a.codeFontSizePx, 48));
		const int lh = (std::max)(100, (std::min)(a.lineHeightPercent, 300));
		std::string css;
		css.reserve(8192);
		css += ":root{color-scheme:" + std::string(t.dark ? "dark" : "light") + ";}\n";
		css += "html,body{margin:0;padding:0;background:" + bg + ";color:" + fg + ";}\n";
		css += "body{font-family:" + FontList(a.fontFamily, "system-ui,sans-serif") + ";font-size:" + std::to_string(fontPx) + "px;line-height:" + std::to_string(lh / 100) + "." + (lh % 100 < 10 ? "0" : "") + std::to_string(lh % 100) + ";word-wrap:break-word;}\n";
		css += ".markdown-body{box-sizing:border-box;padding:32px 40px 64px;margin:0 auto;" + (a.maxWidthPx > 0 ? "max-width:" + std::to_string(a.maxWidthPx) + "px;" : std::string()) + "}\n";
		css += ".markdown-body>*:first-child{margin-top:0!important;}\n";
		css += "h1,h2,h3,h4,h5,h6{margin:24px 0 16px;font-weight:600;line-height:1.25;color:" + ColorCss(t.heading) + ";}\n";
		css += "h1{font-size:2em;padding-bottom:.3em;border-bottom:1px solid " + border + ";}\n";
		css += "h2{font-size:1.5em;padding-bottom:.3em;border-bottom:1px solid " + border + ";}\n";
		css += "h3{font-size:1.25em;}h4{font-size:1em;}h5{font-size:.875em;}h6{font-size:.85em;color:" + fg2 + ";}\n";
		css += "p,blockquote,ul,ol,dl,pre,details,.table-wrap,.markdown-alert{margin:0 0 16px;}\n";
		css += "a{color:" + ColorCss(t.link) + ";text-decoration:none;}a:hover{text-decoration:underline;}\n";
		css += "strong,b{font-weight:600;}\n";
		css += "hr{height:.25em;padding:0;margin:24px 0;background:" + ColorCss(t.rule) + ";border:0;}\n";
		css += "blockquote{padding:0 1em;color:" + ColorCss(t.quoteText) + ";border-left:.25em solid " + ColorCss(t.quoteBorder) + ";}\n";
		css += "blockquote>:last-child{margin-bottom:0;}\n";
		css += "ul,ol{padding-left:2em;}li+li{margin-top:.25em;}li>p{margin-top:16px;}ul ul,ul ol,ol ol,ol ul{margin-bottom:0;}\n";
		css += "li.task-list-item{list-style-type:none;}\n";
		css += ".task-list-item-checkbox{margin:0 .2em .25em -1.4em;vertical-align:middle;accent-color:" + ColorCss(t.taskAccent) + ";}\n";
		css += "code,kbd,pre,samp,tt{font-family:" + FontList(a.codeFontFamily, "ui-monospace,monospace") + ";}\n";
		css += "code,tt{padding:.2em .4em;margin:0;font-size:85%;white-space:break-spaces;background:" + ColorCss(t.inlineCodeBack) + ";color:" + ColorCss(t.inlineCodeText) + ";border-radius:6px;}\n";
		css += "pre{padding:16px;overflow:auto;font-size:" + std::to_string(codePx) + "px;line-height:1.45;background:" + ColorCss(t.codeBack) + ";color:" + ColorCss(t.codeText) + ";border-radius:6px;}\n";
		css += "pre code{padding:0;margin:0;font-size:100%;white-space:pre;background:transparent;color:inherit;border:0;word-wrap:normal;}\n";
		css += "kbd{display:inline-block;padding:3px 5px;font-size:11px;line-height:10px;vertical-align:middle;background:" + ColorCss(t.inlineCodeBack) + ";border:1px solid " + border + ";border-bottom-width:2px;border-radius:6px;}\n";
		css += ".table-wrap{overflow:auto;}\n";
		css += "table{border-spacing:0;border-collapse:collapse;}\n";
		css += "th,td{padding:6px 13px;border:1px solid " + border + ";}\n";
		css += "th{font-weight:600;background:" + ColorCss(t.tableHeader) + ";}\n";
		css += "tr:nth-child(2n) td{background:" + ColorCss(t.tableStripe) + ";}\n";
		css += ".al-l{text-align:left;}.al-c{text-align:center;}.al-r{text-align:right;}\n";
		css += "img{max-width:100%;box-sizing:content-box;}\n";
		css += "del{color:" + fg2 + ";}\n";
		css += ".md-image-blocked{display:inline-block;padding:1px 6px;font-size:85%;color:" + fg2 + ";border:1px dashed " + border + ";border-radius:4px;}\n";
		css += ".md-link-blocked{color:" + fg2 + ";}\n";
		struct AlertColor { const char* type; int light; int dark; };
		static const AlertColor alerts[] = { { "note", 0xDA6909, 0xF89344 }, { "tip", 0x377F1A, 0x50B93F }, { "important", 0xDF5082, 0xF87DAB }, { "warning", 0x00679A, 0x2299D2 }, { "caution", 0x2F24D1, 0x4951F8 } };
		css += ".markdown-alert{padding:.5em 1em;border-left:.25em solid " + border + ";}\n";
		css += ".markdown-alert>:last-child{margin-bottom:0;}\n";
		css += ".markdown-alert-title{font-weight:600;margin-bottom:4px!important;}\n";
		for (const AlertColor& c : alerts)
		{
			const std::string color = ColorCss(t.dark ? c.dark : c.light);
			css += std::string(".markdown-alert-") + c.type + "{border-left-color:" + color + ";}.markdown-alert-" + c.type + " .markdown-alert-title{color:" + color + ";}\n";
		}
		css += "mark.vt-find{background:" + ColorCss(t.findBack) + ";color:" + ColorCss(t.findText) + ";border-radius:2px;}\n";
		css += "mark.vt-find.vt-current{background:" + ColorCss(t.findCurrentBack) + ";}\n";
		css += "::selection{background:" + ColorCss(t.selection) + ";}\n";
		css += "::-webkit-scrollbar{width:14px;height:14px;background:" + ColorCss(t.scrollbarTrack) + ";}\n";
		css += "::-webkit-scrollbar-thumb{background:" + ColorCss(t.scrollbarThumb) + ";border:3px solid " + ColorCss(t.scrollbarTrack) + ";border-radius:7px;}\n";
		css += "::-webkit-scrollbar-corner{background:" + ColorCss(t.scrollbarTrack) + ";}\n";
		// printing: readable dark text on white, whatever the theme
		css += "@media print{html,body{background:#fff!important;color:#1f2328!important;}"
			".markdown-body{max-width:none;padding:0;}"
			"h1,h2,h3,h4,h5,h6{color:#1f2328!important;}h1,h2,th,td{border-color:#d1d9e0!important;}"
			"a{color:#0969da!important;}"
			"code,tt,kbd{background:#eff1f3!important;color:#1f2328!important;}"
			"pre,pre.code-block.highlighted{background:#f6f8fa!important;color:#1f2328!important;white-space:pre-wrap;word-wrap:break-word;}"
			"pre code{white-space:pre-wrap!important;}"
			"th{background:#f6f8fa!important;}tr:nth-child(2n) td{background:#fff!important;}"
			"blockquote{color:#59636e!important;border-left-color:#d1d9e0!important;}"
			"hr{background:#d1d9e0!important;}"
			"pre,blockquote,table,img,.markdown-alert{page-break-inside:avoid;}h1,h2,h3,h4,h5,h6{page-break-after:avoid;}"
			"mark.vt-find{background:none!important;color:inherit!important;}";
		if (t.dark) css += "[class^=\"hl\"],[class*=\" hl\"]{color:inherit!important;background:none!important;}";   // dark syntax colors are unreadable on paper
		css += "}\n";
		return css;
	}

	std::string BuildCsp(const Options& o)
	{
		std::string img = "data:";
		if (o.imageMode == ImageMode::Preview)
		{
			// the origin of the resource address
			const size_t scheme = o.resourcePrefix.find("://");
			const size_t slash = (scheme == std::string::npos) ? std::string::npos : o.resourcePrefix.find('/', scheme + 3);
			if (slash != std::string::npos) img = o.resourcePrefix.substr(0, slash) + " " + img;
		}
		else img = "'self' " + img + " file:";
		if (o.allowRemoteImages) img += " https: http:";
		return "default-src 'none'; img-src " + img + "; style-src 'unsafe-inline'; script-src 'none'; object-src 'none'; frame-src 'none'; "
			"child-src 'none'; form-action 'none'; base-uri 'none'; connect-src 'none'; font-src 'none'; media-src 'none'; manifest-src 'none'";
	}

	std::string BuildPage(const std::string& title, const std::string& css, const std::string& codeCss, const std::string& body, const std::string& csp)
	{
		std::string page;
		page.reserve(body.size() + css.size() + 1024);
		page += "<!DOCTYPE html>\n<html>\n<head>\n<meta charset=\"utf-8\">\n";
		page += "<meta http-equiv=\"Content-Security-Policy\" content=\"" + EscapeHtml(csp) + "\">\n";
		page += "<meta name=\"referrer\" content=\"no-referrer\">\n";
		page += "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n";
		page += "<title>" + EscapeHtml(title) + "</title>\n";
		page += "<style id=\"vt-style\">\n" + css + "</style>\n";
		page += "<style id=\"vt-code\">\n" + codeCss + "</style>\n";
		page += "</head>\n<body>\n<article class=\"markdown-body\" id=\"vt-content\">\n" + body + "</article>\n</body>\n</html>\n";
		return page;
	}
}
