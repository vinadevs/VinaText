/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "SyntaxEngine.h"
#include "Editor.h"
#include "AppSettings.h"
#include <shlobj.h>
#include <regex>

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

namespace Syntax
{
	namespace
	{
		const size_t MAX_CONFIG_FILE_BYTES = 4 * 1024 * 1024;  // untrusted configuration size limit
		const int MAX_THEME_INHERITANCE = 8;
		const int MAX_THEME_INCLUDE_DEPTH = 4;
		const size_t MAX_FIRST_LINE = 512;

		std::string Lower(std::string s) { std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(tolower(c)); }); return s; }
		std::string Upper(std::string s) { std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(toupper(c)); }); return s; }
		bool Contains(const std::string& s, const char* sub) { return s.find(sub) != std::string::npos; }

		const picojson::value* Member(const picojson::object& o, const char* key)
		{
			auto it = o.find(key);
			return it == o.end() ? nullptr : &it->second;
		}
		std::string Str(const picojson::object& o, const char* key, const std::string& def = std::string())
		{
			const picojson::value* v = Member(o, key);
			return (v && v->is<std::string>()) ? v->get<std::string>() : def;
		}
		int Int(const picojson::object& o, const char* key, int def)
		{
			const picojson::value* v = Member(o, key);
			return (v && v->is<double>()) ? static_cast<int>(v->get<double>()) : def;
		}
		bool Bool(const picojson::object& o, const char* key, bool def)
		{
			const picojson::value* v = Member(o, key);
			return (v && v->is<bool>()) ? v->get<bool>() : def;
		}
		const picojson::object* Obj(const picojson::object& o, const char* key)
		{
			const picojson::value* v = Member(o, key);
			return (v && v->is<picojson::object>()) ? &v->get<picojson::object>() : nullptr;
		}
		std::vector<std::string> StrArray(const picojson::object& o, const char* key)
		{
			std::vector<std::string> r;
			const picojson::value* v = Member(o, key);
			if (v && v->is<picojson::array>())
				for (const auto& e : v->get<picojson::array>())
					if (e.is<std::string>()) r.push_back(e.get<std::string>());
			if (v && v->is<std::string>()) r.push_back(v->get<std::string>()); // a single value instead of a list
			return r;
		}
		std::vector<std::pair<std::string, std::string>> PairArray(const picojson::object& o, const char* key)
		{
			std::vector<std::pair<std::string, std::string>> r;
			const picojson::value* v = Member(o, key);
			if (v && v->is<picojson::array>())
				for (const auto& e : v->get<picojson::array>())
					if (e.is<picojson::array>() && e.get<picojson::array>().size() == 2
						&& e.get<picojson::array>()[0].is<std::string>() && e.get<picojson::array>()[1].is<std::string>())
						r.emplace_back(e.get<picojson::array>()[0].get<std::string>(), e.get<picojson::array>()[1].get<std::string>());
			return r;
		}
		std::map<int, std::string> IntKeyStrings(const picojson::object& o, const char* key)
		{
			std::map<int, std::string> r;
			if (const picojson::object* m = Obj(o, key))
				for (const auto& kv : *m)
					if (kv.second.is<std::string>() && !kv.first.empty() && isdigit(static_cast<unsigned char>(kv.first[0])))
					{
						const int n = atoi(kv.first.c_str());
						if (n >= 0 && n < 9) r[n] = kv.second.get<std::string>(); // Scintilla supports keyword sets 0..8
					}
			return r;
		}
		std::vector<std::string> SplitWords(const std::string& s)
		{
			std::vector<std::string> r;
			std::string cur;
			for (char c : s)
			{
				if (c == ' ' || c == '\t' || c == '\r' || c == '\n') { if (!cur.empty()) { r.push_back(cur); cur.clear(); } }
				else cur += c;
			}
			if (!cur.empty()) r.push_back(cur);
			return r;
		}
		std::vector<std::string> SplitLines(const char* s)
		{
			std::vector<std::string> r;
			if (!s) return r;
			std::string cur;
			for (const char* p = s; *p; ++p)
			{
				if (*p == '\n') { if (!cur.empty()) r.push_back(cur); cur.clear(); }
				else if (*p != '\r') cur += *p;
			}
			if (!cur.empty()) r.push_back(cur);
			return r;
		}
		std::vector<std::string> CategoryChain(const std::string& category)
		{
			std::vector<std::string> chain;
			size_t pos = 0;
			while (true)
			{
				pos = category.find('.', pos);
				chain.push_back(category.substr(0, pos));
				if (pos == std::string::npos) break;
				++pos;
			}
			return chain;
		}
		StyleMap StyleMapFromJson(const picojson::object& o)
		{
			StyleMap m;
			for (const auto& kv : o)
				if (!kv.first.empty() && isdigit(static_cast<unsigned char>(kv.first[0])))
				{
					const int id = atoi(kv.first.c_str());
					if (id >= 0 && id < 256) m[id] = StyleSpec::FromJson(kv.second);
				}
			return m;
		}
		picojson::value StyleMapToJson(const StyleMap& m)
		{
			picojson::object o;
			for (const auto& kv : m) if (!kv.second.IsEmpty()) o[std::to_string(kv.first)] = kv.second.ToJson();
			return picojson::value(o);
		}
		CString JoinPath(const CString& dir, const CString& name)
		{
			CString p = dir;
			if (!p.IsEmpty() && p.Right(1) != _T("\\")) p += _T("\\");
			return p + name;
		}
		std::vector<CString> ListFiles(const CString& dir, const CString& pattern)
		{
			std::vector<CString> files;
			WIN32_FIND_DATA fd;
			HANDLE h = ::FindFirstFile(JoinPath(dir, pattern), &fd);
			if (h == INVALID_HANDLE_VALUE) return files;
			do
			{
				if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) files.push_back(JoinPath(dir, fd.cFileName));
			} while (::FindNextFile(h, &fd));
			::FindClose(h);
			std::sort(files.begin(), files.end(), [](const CString& a, const CString& b) { return a.CompareNoCase(b) < 0; });
			return files;
		}
		bool ValidId(const std::string& id)
		{
			if (id.empty() || id.size() > 64) return false;
			for (char c : id) if (!(isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' || c == '.' || c == '+')) return false;
			return true;
		}
		bool MatchSpec(const std::string& name, const std::string& pattern)
		{
			return ::PathMatchSpecW(FromUtf8(name), FromUtf8(pattern)) != FALSE;
		}
	}

	//////////////////////////////////////////////////////////////////////////////////////
	// text / json helpers

	std::string ToUtf8(const CString& str)
	{
		if (str.IsEmpty()) return std::string();
		const int n = ::WideCharToMultiByte(CP_UTF8, 0, str, str.GetLength(), NULL, 0, NULL, NULL);
		std::string r(n, '\0');
		::WideCharToMultiByte(CP_UTF8, 0, str, str.GetLength(), &r[0], n, NULL, NULL);
		return r;
	}

	CString FromUtf8(const std::string& str)
	{
		if (str.empty()) return CString();
		const int n = ::MultiByteToWideChar(CP_UTF8, 0, str.c_str(), static_cast<int>(str.size()), NULL, 0);
		CString r;
		::MultiByteToWideChar(CP_UTF8, 0, str.c_str(), static_cast<int>(str.size()), r.GetBuffer(n), n);
		r.ReleaseBuffer(n);
		return r;
	}

	bool ReadTextFile(const CString& strPath, size_t nMaxBytes, std::string& out)
	{
		out.clear();
		HANDLE h = ::CreateFile(strPath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
		if (h == INVALID_HANDLE_VALUE) return false;
		LARGE_INTEGER size = {};
		bool ok = ::GetFileSizeEx(h, &size) && size.QuadPart >= 0 && static_cast<unsigned long long>(size.QuadPart) <= nMaxBytes;
		if (ok)
		{
			out.resize(static_cast<size_t>(size.QuadPart));
			DWORD read = 0;
			ok = out.empty() || (::ReadFile(h, &out[0], static_cast<DWORD>(out.size()), &read, NULL) && read == out.size());
		}
		::CloseHandle(h);
		if (ok && out.size() >= 3 && static_cast<unsigned char>(out[0]) == 0xEF && static_cast<unsigned char>(out[1]) == 0xBB && static_cast<unsigned char>(out[2]) == 0xBF)
			out.erase(0, 3);
		return ok;
	}

	bool WriteTextFileAtomic(const CString& strPath, const std::string& content)
	{
		const int slash = strPath.ReverseFind(_T('\\'));
		if (slash > 0) ::SHCreateDirectoryExW(NULL, strPath.Left(slash), NULL);
		const CString strTemp = strPath + _T(".tmp");
		HANDLE h = ::CreateFile(strTemp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
		if (h == INVALID_HANDLE_VALUE) return false;
		DWORD written = 0;
		const bool ok = (content.empty() || ::WriteFile(h, content.data(), static_cast<DWORD>(content.size()), &written, NULL)) && written == content.size() && ::FlushFileBuffers(h);
		::CloseHandle(h);
		if (!ok) { ::DeleteFile(strTemp); return false; }
		if (::PathFileExists(strPath)) ::CopyFile(strPath, strPath + _T(".bak"), FALSE); // backup of the previous version
		return ::MoveFileEx(strTemp, strPath, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
	}

	// JSON with comments (VS Code files): remove comments and trailing commas outside strings
	static std::string StripJsonComments(const std::string& in)
	{
		std::string out;
		out.reserve(in.size());
		bool inString = false;
		for (size_t i = 0; i < in.size(); ++i)
		{
			const char c = in[i];
			if (inString)
			{
				out += c;
				if (c == '\\' && i + 1 < in.size()) { out += in[++i]; }
				else if (c == '"') inString = false;
				continue;
			}
			if (c == '"') { inString = true; out += c; continue; }
			if (c == '/' && i + 1 < in.size() && in[i + 1] == '/') { while (i < in.size() && in[i] != '\n') ++i; out += '\n'; continue; }
			if (c == '/' && i + 1 < in.size() && in[i + 1] == '*')
			{
				i += 2;
				while (i + 1 < in.size() && !(in[i] == '*' && in[i + 1] == '/')) ++i;
				++i;
				continue;
			}
			if (c == ']' || c == '}')
			{
				size_t k = out.size();
				while (k > 0 && isspace(static_cast<unsigned char>(out[k - 1]))) --k;
				if (k > 0 && out[k - 1] == ',') out.erase(k - 1, 1);
			}
			out += c;
		}
		return out;
	}

	bool ParseJson(const std::string& text, picojson::value& out, std::string& error, bool bAllowComments)
	{
		error.clear();
		try
		{
			const std::string src = bAllowComments ? StripJsonComments(text) : text;
			error = picojson::parse(out, src);
		}
		catch (const std::exception& e)
		{
			error = e.what();
		}
		return error.empty();
	}

	std::string JsonPretty(const picojson::value& v)
	{
		return v.serialize(true);
	}

	//////////////////////////////////////////////////////////////////////////////////////
	// token categories

	const std::vector<std::string>& TokenCategories()
	{
		static const std::vector<std::string> categories = {
			"default", "whitespace", "identifier", "keyword", "keyword.control", "keyword.declaration", "keyword.modifier",
			"operator", "punctuation", "type", "type.primitive", "type.builtin", "type.class", "namespace",
			"function", "function.method", "variable", "variable.parameter", "property", "constant", "macro", "label",
			"string", "string.character", "string.escape", "string.regex", "string.raw", "string.interpolated",
			"number", "constant.boolean", "constant.null",
			"comment", "comment.line", "comment.block", "comment.doc", "comment.doc.tag", "comment.todo",
			"preprocessor", "tag", "attribute", "attribute.value", "css.selector", "css.property", "css.value",
			"json.property", "markup.heading", "markup.link", "markup.code", "markup.bold", "markup.italic",
			"sql.keyword", "sql.function", "diff.added", "diff.deleted", "diff.changed", "invalid" };
		return categories;
	}

	std::string InferTokenCategory(const std::string& styleName, const std::string& tagsIn)
	{
		const std::string tags = Lower(tagsIn);
		std::string name = Upper(styleName);
		// "SCE_C_COMMENTLINE" -> prefix "SCE_C_", suffix "COMMENTLINE"
		std::string prefix, suffix = name;
		if (name.compare(0, 4, "SCE_") == 0)
		{
			const size_t p = name.find('_', 4);
			if (p != std::string::npos) { prefix = name.substr(0, p + 1); suffix = name.substr(p + 1); }
		}
		auto Has = [&](const char* s) { return suffix.find(s) != std::string::npos; };

		if (!tags.empty())
		{
			if (Contains(tags, "comment"))
			{
				if (Contains(tags, "documentation") || Contains(tags, "doc"))
					return (Contains(tags, "keyword") || Contains(tags, "tag")) ? "comment.doc.tag" : "comment.doc";
				if (Contains(tags, "task")) return "comment.todo";
				return Contains(tags, "line") ? "comment.line" : "comment";
			}
			if (Contains(tags, "string") || Contains(tags, "literal string"))
			{
				if (Contains(tags, "regex")) return "string.regex";
				if (Contains(tags, "character")) return "string.character";
				if (Contains(tags, "raw")) return "string.raw";
				if (Contains(tags, "interpolated")) return "string.interpolated";
				if (Contains(tags, "escape")) return "string.escape";
				if (Contains(tags, "error") || Contains(tags, "unclosed")) return "invalid";
				return "string";
			}
			if (Contains(tags, "regex")) return "string.regex";
			if (Contains(tags, "numeric") || Contains(tags, "number")) return "number";
			if (Contains(tags, "preprocessor")) return "preprocessor";
			if (Contains(tags, "error") || Contains(tags, "invalid")) return "invalid";
			if (Contains(tags, "keyword")) return Contains(tags, "secondary") || Contains(tags, "type") ? "type" : "keyword";
			if (Contains(tags, "operator")) return "operator";
			if (Contains(tags, "identifier")) return Contains(tags, "global") ? "type" : "identifier";
			if (Contains(tags, "default")) return "default";
		}
		// lexer specific names
		if (prefix == "SCE_CSS_")
		{
			if (Has("TAG") || Has("CLASS") || Has("PSEUDO") || suffix == "ID" || Has("ATTRIBUTE")) return "css.selector";
			if (Has("IDENTIFIER") || Has("PROPERTY")) return "css.property";
			if (Has("VALUE")) return "css.value";
			if (Has("DIRECTIVE") || Has("MEDIA")) return "keyword";
			if (Has("IMPORTANT")) return "keyword.modifier";
		}
		if (prefix == "SCE_JSON_" && (Has("PROPERTYNAME"))) return "json.property";
		if (prefix == "SCE_DIFF_")
		{
			if (Has("ADDED")) return "diff.added";
			if (Has("DELETED")) return "diff.deleted";
			if (Has("CHANGED")) return "diff.changed";
			if (Has("HEADER") || Has("POSITION")) return "markup.heading";
		}
		if (suffix == "DEFAULT" || Has("WHITESPACE") || suffix == "SPACE") return "default";
		if (Has("COMMENTDOCKEYWORD") || Has("DOCKEYWORD") || Has("COMMENTKEYWORD")) return "comment.doc.tag";
		if (Has("COMMENTDOC") || Has("COMMENTLINEDOC") || Has("DOCCOMMENT") || Has("DOCSTRING")) return "comment.doc";
		if (Has("TASKMARKER")) return "comment.todo";
		if (Has("COMMENTLINE")) return "comment.line";
		if (Has("COMMENT")) return "comment";
		if (Has("STRINGEOL") || Has("BADCHAR") || Has("ERROR") || Has("INVALID") || Has("ILLEGAL") || Has("UNCLOSED") || Has("UNKNOWN")) return "invalid";
		if (Has("REGEX")) return "string.regex";
		if (Has("ESCAPE")) return "string.escape";
		if (suffix == "CHAR" || Has("CHARACTER")) return "string.character";
		if (Has("RAW") || Has("VERBATIM") || Has("HEREDOC") || Has("TRIPLE")) return "string.raw";
		if (Has("INTERP")) return "string.interpolated";
		if (Has("STRING") || Has("QUOTE") || Has("SINGLESTRING") || Has("DOUBLESTRING") || Has("BACKTICKS") || Has("CDATA")) return "string";
		if (Has("NUMBER") || Has("NUMERIC") || suffix == "HEXNUMBER" || suffix == "FLOAT" || suffix == "INTEGER") return "number";
		if (Has("PREPROC") || Has("DIRECTIVE") || Has("PRAGMA")) return "preprocessor";
		if (Has("MACRO") || suffix == "DEFINE") return "macro";
		if (Has("ATTRIBUTE")) return "attribute";
		if (prefix == "SCE_H_" && suffix == "VALUE") return "attribute.value";
		if (Has("TAG") || Has("ELEMENT")) return "tag";
		if (Has("HEADER") || Has("HEADING") || suffix == "TITLE" || suffix == "SECTION" || (suffix.size() == 2 && suffix[0] == 'H' && isdigit(static_cast<unsigned char>(suffix[1])))) return "markup.heading";
		if (Has("LINK") || Has("URL")) return "markup.link";
		if (Has("CODE")) return "markup.code";
		if (Has("STRONG") || suffix == "BOLD") return "markup.bold";
		if (Has("EM1") || Has("EM2") || suffix == "ITALIC" || suffix == "EMPHASIS") return "markup.italic";
		if (Has("WORD2") || Has("TYPE") || Has("CLASS") || Has("STRUCT") || Has("INTERFACE") || Has("ENUM")) return "type";
		if (Has("FUNCTION") || Has("FUNC") || Has("METHOD") || Has("PROCEDURE")) return "function";
		if (Has("VARIABLE") || suffix == "VAR" || Has("PARAM") || Has("SCALAR") || Has("ARRAY") || Has("HASH")) return "variable";
		if (Has("CONSTANT") || suffix == "CONST" || Has("ENUMERATOR")) return "constant";
		if (Has("LABEL")) return "label";
		if (Has("KEYWORD") || Has("WORD") || Has("INSTRUCTION") || Has("STATEMENT") || Has("COMMAND") || Has("RESERVED") || Has("CPUINSTRUCTION") || Has("REGISTER")) return "keyword";
		if (Has("OPERATOR") || suffix == "OPER" || Has("DELIMITER") || Has("PUNCT")) return "operator";
		if (Has("IDENTIFIER") || suffix == "IDENT" || suffix == "NAME" || suffix == "PROPERTY") return "identifier";
		return "default";
	}

	//////////////////////////////////////////////////////////////////////////////////////
	// styles

	std::string ColorToHex(int color)
	{
		if (color < 0) return std::string();
		char buf[8];
		sprintf_s(buf, "#%02X%02X%02X", GetRValue(color), GetGValue(color), GetBValue(color));
		return buf;
	}

	int HexToColor(const std::string& hexIn)
	{
		std::string hex = hexIn;
		if (!hex.empty() && hex[0] == '#') hex.erase(0, 1);
		for (char c : hex) if (!isxdigit(static_cast<unsigned char>(c))) return -1;
		if (hex.size() == 3 || hex.size() == 4) hex = std::string{ hex[0], hex[0], hex[1], hex[1], hex[2], hex[2] };
		else if (hex.size() == 8) hex.resize(6); // alpha is not supported by Scintilla styles: ignored
		if (hex.size() != 6) return -1;
		const unsigned long v = strtoul(hex.c_str(), nullptr, 16);
		return static_cast<int>(RGB((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF));
	}

	void StyleSpec::Merge(const StyleSpec& o)
	{
		if (o.fore >= 0) fore = o.fore;
		if (o.back >= 0) back = o.back;
		if (o.bold >= 0) bold = o.bold;
		if (o.italic >= 0) italic = o.italic;
		if (o.underline >= 0) underline = o.underline;
		if (!o.font.empty()) font = o.font;
		if (o.size > 0) size = o.size;
	}

	picojson::value StyleSpec::ToJson() const
	{
		picojson::object o;
		if (fore >= 0) o["foreground"] = picojson::value(ColorToHex(fore));
		if (back >= 0) o["background"] = picojson::value(ColorToHex(back));
		if (bold >= 0) o["bold"] = picojson::value(bold != 0);
		if (italic >= 0) o["italic"] = picojson::value(italic != 0);
		if (underline >= 0) o["underline"] = picojson::value(underline != 0);
		if (!font.empty()) o["font"] = picojson::value(font);
		if (size > 0) o["size"] = picojson::value(static_cast<double>(size));
		return picojson::value(o);
	}

	StyleSpec StyleSpec::FromJson(const picojson::value& v)
	{
		StyleSpec s;
		if (!v.is<picojson::object>()) return s;
		const picojson::object& o = v.get<picojson::object>();
		s.fore = HexToColor(Str(o, "foreground"));
		s.back = HexToColor(Str(o, "background"));
		if (const picojson::value* b = Member(o, "bold")) if (b->is<bool>()) s.bold = b->get<bool>() ? 1 : 0;
		if (const picojson::value* b = Member(o, "italic")) if (b->is<bool>()) s.italic = b->get<bool>() ? 1 : 0;
		if (const picojson::value* b = Member(o, "underline")) if (b->is<bool>()) s.underline = b->get<bool>() ? 1 : 0;
		s.font = Str(o, "font");
		s.size = Int(o, "size", 0);
		if (s.size < 0 || s.size > 200) s.size = 0;
		return s;
	}

	picojson::value Theme::ToJson() const
	{
		picojson::object o;
		o["schemaVersion"] = picojson::value(1.0);
		o["id"] = picojson::value(id);
		o["name"] = picojson::value(name);
		o["type"] = picojson::value(type);
		if (!extends.empty()) o["extends"] = picojson::value(extends);
		if (!description.empty()) o["description"] = picojson::value(description);
		if (languageStylesComplete) o["languageStylesComplete"] = picojson::value(true);
		if (useApplicationEditorColors) o["editorColors"] = picojson::value(std::string("application"));
		picojson::object ed;
		if (editor.back >= 0) ed["background"] = picojson::value(ColorToHex(editor.back));
		if (editor.fore >= 0) ed["foreground"] = picojson::value(ColorToHex(editor.fore));
		o["editor"] = picojson::value(ed);
		picojson::object t;
		for (const auto& kv : tokens) if (!kv.second.IsEmpty()) t[kv.first] = kv.second.ToJson();
		o["tokens"] = picojson::value(t);
		picojson::object l;
		for (const auto& kv : languages) l[kv.first] = StyleMapToJson(kv.second);
		if (!l.empty()) o["languages"] = picojson::value(l);
		picojson::object x;
		for (const auto& kv : lexers) x[kv.first] = StyleMapToJson(kv.second);
		if (!x.empty()) o["lexers"] = picojson::value(x);
		return picojson::value(o);
	}

	bool Theme::FromJson(const picojson::value& v, Theme& t, std::string& error)
	{
		if (!v.is<picojson::object>()) { error = "theme root must be an object"; return false; }
		const picojson::object& o = v.get<picojson::object>();
		if (Int(o, "schemaVersion", 1) > 1) { error = "unsupported schemaVersion (newer VinaText required)"; return false; }
		t.id = Str(o, "id");
		if (!ValidId(t.id)) { error = "invalid or missing \"id\""; return false; }
		t.name = Str(o, "name", t.id);
		t.type = Str(o, "type", "dark");
		t.extends = Str(o, "extends");
		t.description = Str(o, "description");
		t.languageStylesComplete = Bool(o, "languageStylesComplete", false);
		t.useApplicationEditorColors = Str(o, "editorColors") == "application";
		if (const picojson::object* ed = Obj(o, "editor"))
		{
			t.editor.back = HexToColor(Str(*ed, "background"));
			t.editor.fore = HexToColor(Str(*ed, "foreground"));
		}
		if (const picojson::object* tk = Obj(o, "tokens"))
			for (const auto& kv : *tk) t.tokens[kv.first] = StyleSpec::FromJson(kv.second);
		if (const picojson::object* l = Obj(o, "languages"))
			for (const auto& kv : *l) if (kv.second.is<picojson::object>()) t.languages[kv.first] = StyleMapFromJson(kv.second.get<picojson::object>());
		if (const picojson::object* x = Obj(o, "lexers"))
			for (const auto& kv : *x) if (kv.second.is<picojson::object>()) t.lexers[kv.first] = StyleMapFromJson(kv.second.get<picojson::object>());
		return true;
	}

	picojson::value UserOverrides::ToJson() const
	{
		picojson::object o;
		o["schemaVersion"] = picojson::value(1.0);
		picojson::object t;
		for (const auto& kv : tokens) if (!kv.second.IsEmpty()) t[kv.first] = kv.second.ToJson();
		o["tokens"] = picojson::value(t);
		picojson::object l;
		for (const auto& kv : languages) if (!kv.second.empty()) l[kv.first] = StyleMapToJson(kv.second);
		o["languages"] = picojson::value(l);
		picojson::object x;
		for (const auto& kv : lexers) if (!kv.second.empty()) x[kv.first] = StyleMapToJson(kv.second);
		o["lexers"] = picojson::value(x);
		return picojson::value(o);
	}

	UserOverrides UserOverrides::FromJson(const picojson::value& v)
	{
		UserOverrides u;
		if (!v.is<picojson::object>()) return u;
		const picojson::object& o = v.get<picojson::object>();
		if (const picojson::object* tk = Obj(o, "tokens")) for (const auto& kv : *tk) u.tokens[kv.first] = StyleSpec::FromJson(kv.second);
		if (const picojson::object* l = Obj(o, "languages")) for (const auto& kv : *l) if (kv.second.is<picojson::object>()) u.languages[kv.first] = StyleMapFromJson(kv.second.get<picojson::object>());
		if (const picojson::object* x = Obj(o, "lexers")) for (const auto& kv : *x) if (kv.second.is<picojson::object>()) u.lexers[kv.first] = StyleMapFromJson(kv.second.get<picojson::object>());
		return u;
	}

	//////////////////////////////////////////////////////////////////////////////////////
	// language definitions

	std::string LanguageDefinition::EffectiveKeywords(int set) const
	{
		std::vector<std::string> words;
		std::set<std::string> seen;
		auto it = keywords.find(set);
		if (it != keywords.end()) for (const auto& w : SplitWords(it->second)) if (seen.insert(w).second) words.push_back(w);
		auto add = keywordsAdd.find(set);
		if (add != keywordsAdd.end()) for (const auto& w : SplitWords(add->second)) if (seen.insert(w).second) words.push_back(w);
		std::set<std::string> removed;
		auto rem = keywordsRemove.find(set);
		if (rem != keywordsRemove.end()) for (const auto& w : SplitWords(rem->second)) removed.insert(w);
		std::string result;
		for (const auto& w : words)
		{
			if (removed.count(w)) continue;
			if (!result.empty()) result += ' ';
			result += w;
		}
		return result;
	}

	bool Engine::BuildLanguage(const picojson::object& builtin, const picojson::object& user, const std::string& source, LanguageDefinition& d, std::string& error)
	{
		picojson::object m = builtin;
		for (const auto& kv : user) m[kv.first] = kv.second; // user override: per top level key
		if (Int(m, "schemaVersion", 1) > 1) { error = "unsupported schemaVersion (newer VinaText required)"; return false; }
		d = LanguageDefinition();
		d.builtinJson = builtin;
		d.userJson = user;
		d.source = source;
		d.id = Str(m, "id");
		if (!ValidId(d.id)) { error = "invalid or missing \"id\" (letters, digits, - _ . + only)"; return false; }
		d.displayName = Str(m, "displayName", d.id);
		d.aliases = StrArray(m, "aliases");
		d.category = Str(m, "category", "Other");
		d.description = Str(m, "description");
		d.legacyKey = Str(m, "legacyKey");
		if (const picojson::object* lx = Obj(m, "lexer"))
		{
			d.provider = Str(*lx, "provider", "none");
			d.configuredLexer = Str(*lx, "name");
			if (d.configuredLexer == "null") d.configuredLexer.clear();
		}
		else if (const picojson::value* lxv = Member(m, "lexer"))
		{
			// shorthand: "lexer": "<Lexilla lexer name>"
			if (!lxv->is<std::string>()) { error = "\"lexer\" must be an object {\"provider\", \"name\"} or a Lexilla lexer name"; return false; }
			d.provider = "lexilla";
			d.configuredLexer = lxv->get<std::string>();
			if (d.configuredLexer == "null") d.configuredLexer.clear();
		}
		if (d.provider != "lexilla" && d.provider != "none" && d.provider != "textmate")
		{
			error = "unknown lexer provider \"" + d.provider + "\"";
			return false;
		}
		d.supportLevel = Str(m, "supportLevel", d.provider == "lexilla" ? "native" : "plain");
		d.supportNote = Str(m, "supportNote");
		d.extensions = StrArray(m, "extensions");
		for (auto& e : d.extensions) { e = Lower(e); if (!e.empty() && e[0] != '.') e = "." + e; }
		d.filenames = StrArray(m, "filenames");
		d.filenamePatterns = StrArray(m, "filenamePatterns");
		d.firstLine = StrArray(m, "firstLine");
		d.priority = Int(m, "priority", 50);
		d.keywords = IntKeyStrings(m, "keywords");
		d.keywordsAdd = IntKeyStrings(m, "keywordsAdd");
		d.keywordsRemove = IntKeyStrings(m, "keywordsRemove");
		if (const picojson::object* p = Obj(m, "properties"))
			for (const auto& kv : *p)
			{
				if (kv.second.is<std::string>()) d.properties[kv.first] = kv.second.get<std::string>();
				else if (kv.second.is<double>()) d.properties[kv.first] = std::to_string(static_cast<long long>(kv.second.get<double>()));
				else if (kv.second.is<bool>()) d.properties[kv.first] = kv.second.get<bool>() ? "1" : "0";
			}
		if (const picojson::object* c = Obj(m, "comments"))
		{
			d.lineComment = Str(*c, "lineComment");
			const std::vector<std::string> block = StrArray(*c, "blockComment");
			if (block.size() == 2) { d.blockCommentStart = block[0]; d.blockCommentEnd = block[1]; }
		}
		d.brackets = PairArray(m, "brackets");
		d.autoClosingPairs = PairArray(m, "autoClosingPairs");
		d.surroundingPairs = PairArray(m, "surroundingPairs");
		d.wordChars = Str(m, "wordChars");
		if (const picojson::object* e = Obj(m, "editor"))
		{
			d.tabSize = Int(*e, "tabSize", 0);
			if (d.tabSize < 0 || d.tabSize > 16) d.tabSize = 0;
			if (const picojson::value* s = Member(*e, "insertSpaces")) if (s->is<bool>()) d.insertSpaces = s->get<bool>() ? 1 : 0;
		}
		d.highlightingEnabled = Bool(m, "highlightingEnabled", true);
		if (const picojson::object* f = Obj(m, "folding"))
		{
			d.foldingEnabled = Bool(*f, "enabled", true);
			d.foldingMethod = Str(*f, "method", "lexer");
		}
		d.previewFile = Str(m, "previewFile");
		return true;
	}

	//////////////////////////////////////////////////////////////////////////////////////
	// engine

	Engine& Engine::Instance()
	{
		static Engine engine;
		return engine;
	}

	void Engine::AddDiagnostic(const CString& file, const std::string& message)
	{
		const size_t MAX_DIAGNOSTICS = 500;
		if (m_Diagnostics.size() < MAX_DIAGNOSTICS) m_Diagnostics.push_back({ ToUtf8(file), message });
	}

	bool Engine::Initialize(HMODULE hLexilla, const CString& strBuiltinDir, const CString& strUserDir)
	{
		m_hLexilla = hLexilla;
		m_strBuiltinDir = strBuiltinDir;
		m_strUserDir = strUserDir;
		m_pCreateLexer = hLexilla ? reinterpret_cast<void*>(::GetProcAddress(hLexilla, LEXILLA_CREATELEXER)) : nullptr;
		const ULONGLONG start = ::GetTickCount64();
		DiscoverLexers();
		ReloadConfiguration();
		m_bReady = m_pCreateLexer != nullptr && !m_Languages.empty();
		m_strStartupInfo = "Syntax engine started in " + std::to_string(::GetTickCount64() - start) + " ms: " + std::to_string(m_LexerNames.size()) + " Lexilla lexers, "
			+ std::to_string(m_Languages.size()) + " languages, " + std::to_string(m_Themes.size()) + " themes";
		return m_bReady;
	}

	void Engine::ReloadConfiguration()
	{
		m_Diagnostics.clear();
		m_LexerInfoCache.clear();
		m_ResolvedThemeCache.clear();
		LoadLexerStyleNames();
		LoadLanguages();
		LoadThemes();
		LoadUserFiles();
	}

	void Engine::DiscoverLexers()
	{
		m_LexerNames.clear();
		if (!m_hLexilla) return;
		auto pCount = reinterpret_cast<Lexilla::GetLexerCountFn>(::GetProcAddress(m_hLexilla, LEXILLA_GETLEXERCOUNT));
		auto pName = reinterpret_cast<Lexilla::GetLexerNameFn>(::GetProcAddress(m_hLexilla, LEXILLA_GETLEXERNAME));
		if (!pCount || !pName) return;
		const int n = pCount();
		for (int i = 0; i < n && i < 1000; ++i)
		{
			char name[128] = {};
			pName(static_cast<unsigned int>(i), name, sizeof(name) - 1);
			if (name[0]) m_LexerNames.push_back(name);
		}
		std::sort(m_LexerNames.begin(), m_LexerNames.end(), [](const std::string& a, const std::string& b) { return Lower(a) < Lower(b); });
	}

	bool Engine::IsLexerAvailable(const std::string& name) const
	{
		return !name.empty() && std::find(m_LexerNames.begin(), m_LexerNames.end(), name) != m_LexerNames.end();
	}

	void* Engine::CreateLexer(const std::string& name) const
	{
		if (!m_pCreateLexer || !IsLexerAvailable(name)) return nullptr;
		return reinterpret_cast<Lexilla::CreateLexerFn>(m_pCreateLexer)(name.c_str());
	}

	void Engine::LoadLexerStyleNames()
	{
		m_LexerStyleNames.clear();
		const CString path = JoinPath(m_strBuiltinDir, _T("lexer-styles.json"));
		std::string text, error;
		picojson::value v;
		if (!ReadTextFile(path, MAX_CONFIG_FILE_BYTES, text) || !ParseJson(text, v, error, false) || !v.is<picojson::object>())
		{
			AddDiagnostic(path, error.empty() ? "missing lexer style names (styles of lexers without metadata will use the default category)" : error);
			return;
		}
		if (const picojson::object* lexers = Obj(v.get<picojson::object>(), "lexers"))
			for (const auto& kv : *lexers)
				if (kv.second.is<picojson::object>())
					for (const auto& s : kv.second.get<picojson::object>())
						if (s.second.is<std::string>()) m_LexerStyleNames[kv.first][atoi(s.first.c_str())] = s.second.get<std::string>();
	}

	const LexerInfo& Engine::GetLexerInfo(const std::string& name)
	{
		auto it = m_LexerInfoCache.find(name);
		if (it != m_LexerInfoCache.end()) return it->second;
		LexerInfo& info = m_LexerInfoCache[name];
		info.name = name;
		Scintilla::ILexer5* pLexer = static_cast<Scintilla::ILexer5*>(CreateLexer(name));
		if (!pLexer) return info;
		info.available = true;
		for (const auto& p : SplitLines(pLexer->PropertyNames()))
		{
			LexerPropertyInfo pi;
			pi.name = p;
			pi.type = pLexer->PropertyType(p.c_str());
			const char* desc = pLexer->DescribeProperty(p.c_str());
			pi.description = desc ? desc : "";
			info.properties.push_back(pi);
		}
		info.keywordSets = SplitLines(pLexer->DescribeWordListSets());
		const int nNamed = pLexer->NamedStyles();
		if (nNamed > 0)
		{
			for (int i = 0; i < nNamed && i < 256; ++i)
			{
				const char* n = pLexer->NameOfStyle(i);
				if (!n || !*n) continue;
				LexerStyleInfo si;
				si.id = i;
				si.name = n;
				const char* tags = pLexer->TagsOfStyle(i);
				const char* desc = pLexer->DescriptionOfStyle(i);
				si.tags = tags ? tags : "";
				si.description = desc ? desc : "";
				si.category = InferTokenCategory(si.name, si.tags);
				info.styles.push_back(si);
			}
			info.hasNamedStyles = !info.styles.empty();
		}
		pLexer->Release();
		if (!info.hasNamedStyles)
		{
			auto names = m_LexerStyleNames.find(name);
			if (names != m_LexerStyleNames.end())
				for (const auto& kv : names->second)
				{
					if (kv.first >= STYLE_DEFAULT && kv.first <= STYLE_LASTPREDEFINED) continue;
					LexerStyleInfo si;
					si.id = kv.first;
					si.name = kv.second;
					si.category = InferTokenCategory(si.name, "");
					info.styles.push_back(si);
				}
		}
		return info;
	}

	std::string Engine::CategoryOfStyle(const LexerInfo& info, int style) const
	{
		for (const auto& s : info.styles) if (s.id == style) return s.category;
		return style == 0 ? "default" : "default";
	}

	void Engine::LoadLanguages()
	{
		m_Languages.clear();
		m_Aliases.clear();
		std::map<std::string, std::pair<picojson::object, CString>> builtin, user;
		auto LoadDir = [&](const CString& dir, std::map<std::string, std::pair<picojson::object, CString>>& target)
		{
			for (const CString& file : ListFiles(dir, _T("*.json")))
			{
				std::string text, error;
				picojson::value v;
				if (!ReadTextFile(file, MAX_CONFIG_FILE_BYTES, text)) { AddDiagnostic(file, "cannot read the file (missing, locked or larger than 4 MB)"); continue; }
				if (!ParseJson(text, v, error, true)) { AddDiagnostic(file, "invalid JSON: " + error); continue; }
				if (!v.is<picojson::object>()) { AddDiagnostic(file, "the root of a language definition must be an object"); continue; }
				const std::string id = Str(v.get<picojson::object>(), "id");
				if (!ValidId(id)) { AddDiagnostic(file, "invalid or missing \"id\""); continue; }
				target[id] = { v.get<picojson::object>(), file };
			}
		};
		LoadDir(JoinPath(m_strBuiltinDir, _T("languages")), builtin);
		LoadDir(JoinPath(m_strUserDir, _T("languages")), user);

		auto Add = [&](const picojson::object& b, const picojson::object& u, const std::string& source, const CString& file)
		{
			LanguageDefinition d;
			std::string error;
			if (!BuildLanguage(b, u, source, d, error)) { AddDiagnostic(file, error); return; }
			d.definitionFile = file;
			m_Languages[d.id] = d;
		};
		for (const auto& kv : builtin)
		{
			auto u = user.find(kv.first);
			Add(kv.second.first, u != user.end() ? u->second.first : picojson::object(), u != user.end() ? "user-override" : "built-in", u != user.end() ? u->second.second : kv.second.second);
		}
		for (const auto& kv : user)
			if (!builtin.count(kv.first)) Add(picojson::object(), kv.second.first, "user", kv.second.second);

		// effective lexer and honest support level
		std::set<std::string> usedLexers;
		for (auto& kv : m_Languages)
		{
			FinalizeLanguage(kv.second);
			if (!kv.second.lexer.empty()) usedLexers.insert(kv.second.lexer);
			if (kv.second.source != "built-in" && kv.second.provider == "lexilla" && !kv.second.configuredLexer.empty() && kv.second.lexer != kv.second.configuredLexer)
				AddDiagnostic(kv.second.definitionFile, "language \"" + kv.first + "\": " + kv.second.supportNote);
			if (kv.second.source != "built-in")
				for (const auto& pattern : kv.second.firstLine)
				{
					try { std::regex test(pattern, std::regex::ECMAScript); }
					catch (const std::exception&)
					{
						AddDiagnostic(kv.second.definitionFile, "language \"" + kv.first + "\": invalid firstLine regular expression \"" + pattern + "\" (ignored)");
					}
				}
		}
		// every Lexilla lexer is selectable, also when no curated definition uses it
		for (const std::string& lexer : m_LexerNames)
		{
			if (usedLexers.count(lexer) || lexer == "null") continue;
			const std::string id = "lexilla-" + Lower(lexer);
			if (m_Languages.count(id)) continue;
			LanguageDefinition d;
			d.id = id;
			d.displayName = lexer + " (Lexilla lexer)";
			d.category = "Lexilla";
			d.description = "Generic definition for the Lexilla \"" + lexer + "\" lexer (no keywords or file associations configured)";
			d.provider = "lexilla";
			d.configuredLexer = d.lexer = lexer;
			d.supportLevel = "native-generic";
			d.source = "lexilla-auto";
			d.brackets = { {"{", "}"}, {"[", "]"}, {"(", ")"} };
			m_Languages[id] = d;
		}
		for (const auto& kv : m_Languages)
		{
			m_Aliases[Lower(kv.first)] = kv.first;
			for (const auto& a : kv.second.aliases) m_Aliases.emplace(Lower(a), kv.first);
			if (!kv.second.legacyKey.empty()) m_Aliases.emplace(Lower(kv.second.legacyKey), kv.first);
		}
	}

	void Engine::FinalizeLanguage(LanguageDefinition& d) const
	{
		d.lexer.clear();
		if (d.provider == "lexilla")
		{
			const std::string fallback = Str(d.userJson.count("fallbackLexer") ? d.userJson : d.builtinJson, "fallbackLexer");
			if (IsLexerAvailable(d.configuredLexer))
				d.lexer = d.configuredLexer;
			else if (IsLexerAvailable(fallback))
			{
				d.lexer = fallback;
				d.supportLevel = "approximate";
				d.supportNote = "Lexer \"" + d.configuredLexer + "\" is not in the bundled Lexilla, using \"" + fallback + "\"";
			}
			else
			{
				d.supportLevel = "plain";
				d.supportNote = d.configuredLexer.empty() ? "No lexer configured" : "Lexer \"" + d.configuredLexer + "\" is not in the bundled Lexilla: plain text";
			}
		}
		else if (d.provider == "textmate")
		{
			d.supportLevel = "plain";
			d.supportNote = "TextMate grammar provider is not implemented yet: plain text";
		}
		else if (d.provider == "none")
		{
			if (d.supportLevel != "plain") d.supportLevel = "plain";
		}
	}

	picojson::object Engine::SynthesizeBuiltinJson(const LanguageDefinition& d)
	{
		picojson::object o;
		o["schemaVersion"] = picojson::value(1.0);
		o["id"] = picojson::value(d.id);
		o["displayName"] = picojson::value(d.displayName);
		o["category"] = picojson::value(d.category);
		o["description"] = picojson::value(d.description);
		picojson::object lexer;
		lexer["provider"] = picojson::value(d.provider);
		lexer["name"] = picojson::value(d.configuredLexer);
		o["lexer"] = picojson::value(lexer);
		o["supportLevel"] = picojson::value(d.supportLevel);
		picojson::array brackets;
		for (const auto& b : d.brackets) { picojson::array pair{ picojson::value(b.first), picojson::value(b.second) }; brackets.push_back(picojson::value(pair)); }
		o["brackets"] = picojson::value(brackets);
		return o;
	}

	std::vector<const LanguageDefinition*> Engine::Languages() const
	{
		std::vector<const LanguageDefinition*> r;
		for (const auto& kv : m_Languages) r.push_back(&kv.second);
		std::sort(r.begin(), r.end(), [](const LanguageDefinition* a, const LanguageDefinition* b) { return Lower(a->displayName) < Lower(b->displayName); });
		return r;
	}

	const LanguageDefinition* Engine::FindLanguage(const std::string& idOrAlias) const
	{
		auto a = m_Aliases.find(Lower(idOrAlias));
		if (a == m_Aliases.end()) return nullptr;
		auto it = m_Languages.find(a->second);
		return it == m_Languages.end() ? nullptr : &it->second;
	}

	const LanguageDefinition* Engine::FindLanguage(const CString& idOrAlias) const
	{
		return FindLanguage(ToUtf8(idOrAlias));
	}

	std::string Engine::Detect(const CString& strPath, const std::string& firstLine, std::string* pReason) const
	{
		return DetectWith(strPath, firstLine, m_UserAssociations, nullptr, pReason);
	}

	// priority: user association > exact file name > file name pattern > extension > first line (shebang) > plain text
	std::string Engine::DetectWith(const CString& strPath, const std::string& firstLineIn, const std::map<std::string, std::string>& userAssociations,
		const std::map<std::string, LanguageDefinition>* pWorking, std::string* pReason) const
	{
		const std::map<std::string, LanguageDefinition>& langs = pWorking ? *pWorking : m_Languages;
		CString strName = strPath;
		const int slash = (std::max)(strName.ReverseFind(_T('\\')), strName.ReverseFind(_T('/')));
		if (slash >= 0) strName = strName.Mid(slash + 1);
		const std::string name = ToUtf8(strName);
		const std::string lname = Lower(name);
		const std::string fullPath = ToUtf8(strPath);
		const size_t dot = lname.rfind('.');
		const std::string ext = (dot != std::string::npos && dot > 0) ? lname.substr(dot) : (dot == 0 ? lname : std::string());
		auto Reason = [&](const std::string& r) { if (pReason) *pReason = r; };
		auto Known = [&](const std::string& id) { return langs.count(id) > 0; };

		// user associations: exact names first, then patterns, then extensions
		for (const auto& kv : userAssociations)
			if (Lower(kv.first) == lname && Known(kv.second)) { Reason("user association \"" + kv.first + "\""); return kv.second; }
		for (const auto& kv : userAssociations)
			if ((kv.first.find_first_of("*?") != std::string::npos) && (MatchSpec(name, kv.first) || MatchSpec(fullPath, kv.first)) && Known(kv.second)) { Reason("user association \"" + kv.first + "\""); return kv.second; }
		for (const auto& kv : userAssociations)
			if (!ext.empty() && Lower(kv.first) == ext && Known(kv.second)) { Reason("user association \"" + kv.first + "\""); return kv.second; }

		auto Best = [&](auto predicate, const char* what) -> std::string
		{
			const LanguageDefinition* best = nullptr;
			for (const auto& kv : langs)
				if (predicate(kv.second) && (!best || kv.second.priority > best->priority || (kv.second.priority == best->priority && kv.second.id < best->id)))
					best = &kv.second;
			if (best) Reason(std::string(what) + " (priority " + std::to_string(best->priority) + ")");
			return best ? best->id : std::string();
		};
		std::string id = Best([&](const LanguageDefinition& d) { for (const auto& f : d.filenames) if (Lower(f) == lname) return true; return false; }, "exact file name");
		if (!id.empty()) return id;
		id = Best([&](const LanguageDefinition& d) { for (const auto& p : d.filenamePatterns) if (MatchSpec(name, p) || MatchSpec(fullPath, p)) return true; return false; }, "file name pattern");
		if (!id.empty()) return id;
		if (!ext.empty())
		{
			id = Best([&](const LanguageDefinition& d) { return std::find(d.extensions.begin(), d.extensions.end(), ext) != d.extensions.end(); }, ("extension " + ext).c_str());
			if (!id.empty()) return id;
		}
		if (!firstLineIn.empty())
		{
			const std::string firstLine = firstLineIn.substr(0, MAX_FIRST_LINE);
			id = Best([&](const LanguageDefinition& d)
			{
				for (const auto& pattern : d.firstLine)
				{
					try
					{
						if (std::regex_search(firstLine, std::regex(pattern, std::regex::ECMAScript | std::regex::optimize))) return true;
					}
					catch (const std::exception&) {} // invalid pattern: reported by the configuration dialog
				}
				return false;
			}, "first line");
			if (!id.empty()) return id;
		}
		Reason("no rule matched: plain text");
		return Known("plaintext") ? "plaintext" : std::string();
	}

	bool Engine::SaveUserLanguage(const std::string& id, const picojson::object& userJson, std::string& error)
	{
		if (!ValidId(id)) { error = "invalid language id"; return false; }
		picojson::object o = userJson;
		o["id"] = picojson::value(id);
		o["schemaVersion"] = picojson::value(1.0);
		auto it = m_Languages.find(id);
		LanguageDefinition test;
		if (!BuildLanguage(it != m_Languages.end() ? it->second.builtinJson : picojson::object(), o, "user", test, error)) return false;
		if (!WriteTextFileAtomic(JoinPath(JoinPath(m_strUserDir, _T("languages")), FromUtf8(id) + _T(".json")), JsonPretty(picojson::value(o))))
		{
			error = "cannot write the user language file";
			return false;
		}
		LoadLanguages();
		return true;
	}

	bool Engine::RemoveUserLanguage(const std::string& id)
	{
		if (!ValidId(id)) return false;
		const CString path = JoinPath(JoinPath(m_strUserDir, _T("languages")), FromUtf8(id) + _T(".json"));
		if (::PathFileExists(path))
		{
			::CopyFile(path, path + _T(".bak"), FALSE);
			::DeleteFile(path);
		}
		LoadLanguages();
		return true;
	}

	bool Engine::SaveUserAssociations(const std::map<std::string, std::string>& associations)
	{
		picojson::object o, a;
		o["schemaVersion"] = picojson::value(1.0);
		for (const auto& kv : associations) a[kv.first] = picojson::value(kv.second);
		o["associations"] = picojson::value(a);
		if (!WriteTextFileAtomic(JoinPath(m_strUserDir, _T("file-associations.json")), JsonPretty(picojson::value(o)))) return false;
		m_UserAssociations = associations;
		return true;
	}

	//////////////////////////////////////////////////////////////////////////////////////
	// themes

	void Engine::LoadThemes()
	{
		m_Themes.clear();
		m_ResolvedThemeCache.clear();
		auto LoadDir = [&](const CString& dir, const char* source)
		{
			for (const CString& file : ListFiles(dir, _T("*.json")))
			{
				std::string text, error;
				picojson::value v;
				Theme t;
				if (!ReadTextFile(file, MAX_CONFIG_FILE_BYTES, text)) { AddDiagnostic(file, "cannot read the theme file"); continue; }
				if (!ParseJson(text, v, error, true)) { AddDiagnostic(file, "invalid JSON: " + error); continue; }
				if (!Theme::FromJson(v, t, error)) { AddDiagnostic(file, error); continue; }
				t.source = source;
				t.path = ToUtf8(file);
				m_Themes[t.id] = t; // user themes replace built-in themes with the same id
			}
		};
		LoadDir(JoinPath(m_strBuiltinDir, _T("themes")), "built-in");
		LoadDir(JoinPath(m_strUserDir, _T("themes")), "user");
		// inheritance problems are reported here; ResolveThemeIn stops safely on them
		for (const auto& kv : m_Themes)
		{
			std::set<std::string> visited;
			std::string cur = kv.first;
			size_t depth = 0;
			while (!cur.empty())
			{
				if (!visited.insert(cur).second) { AddDiagnostic(FromUtf8(kv.second.path), "theme \"" + kv.first + "\": \"extends\" forms a cycle, the cycle is ignored"); break; }
				if (++depth > MAX_THEME_INHERITANCE) { AddDiagnostic(FromUtf8(kv.second.path), "theme \"" + kv.first + "\": inheritance is deeper than " + std::to_string(MAX_THEME_INHERITANCE) + " levels"); break; }
				auto found = m_Themes.find(cur);
				if (found == m_Themes.end()) { AddDiagnostic(FromUtf8(kv.second.path), "theme \"" + kv.first + "\": base theme \"" + cur + "\" does not exist"); break; }
				cur = found->second.extends;
			}
		}
	}

	std::vector<const Theme*> Engine::Themes() const
	{
		std::vector<const Theme*> r;
		for (const auto& kv : m_Themes) r.push_back(&kv.second);
		std::sort(r.begin(), r.end(), [](const Theme* a, const Theme* b) { return Lower(a->name) < Lower(b->name); });
		return r;
	}

	const Theme* Engine::FindTheme(const std::string& id) const
	{
		auto it = m_Themes.find(id);
		return it == m_Themes.end() ? nullptr : &it->second;
	}

	std::string Engine::ActiveThemeId() const
	{
		if (!m_strActiveTheme.empty() && m_Themes.count(m_strActiveTheme)) return m_strActiveTheme;
		return IS_LIGHT_THEME ? "vinatext-classic-light" : "vinatext-classic-dark";
	}

	void Engine::SetActiveThemeId(const std::string& id)
	{
		m_strActiveTheme = id;
	}

	Theme Engine::ResolveTheme(const std::string& id) const
	{
		return ResolveThemeIn(m_Themes, id);
	}

	std::string Engine::AutomaticThemeId() const
	{
		return IS_LIGHT_THEME ? "vinatext-classic-light" : "vinatext-classic-dark";
	}

	Theme Engine::ResolveThemeIn(const std::map<std::string, Theme>& themes, const std::string& id)
	{
		std::vector<const Theme*> chain;
		std::set<std::string> visited;
		std::string cur = id;
		while (!cur.empty() && chain.size() < MAX_THEME_INHERITANCE && visited.insert(cur).second)
		{
			auto found = themes.find(cur);
			const Theme* t = found == themes.end() ? nullptr : &found->second;
			if (!t) break;
			chain.push_back(t);
			cur = t->extends;
		}
		Theme r;
		if (chain.empty()) return r;
		for (auto it = chain.rbegin(); it != chain.rend(); ++it) // base first
		{
			const Theme& t = **it;
			r.editor.Merge(t.editor);
			for (const auto& kv : t.tokens) r.tokens[kv.first].Merge(kv.second);
			for (const auto& kv : t.languages) for (const auto& s : kv.second) r.languages[kv.first][s.first].Merge(s.second);
			for (const auto& kv : t.lexers) for (const auto& s : kv.second) r.lexers[kv.first][s.first].Merge(s.second);
		}
		const Theme& top = *chain.front();
		r.id = top.id; r.name = top.name; r.type = top.type; r.extends = top.extends; r.source = top.source; r.path = top.path;
		r.description = top.description;
		r.languageStylesComplete = top.languageStylesComplete;
		r.useApplicationEditorColors = top.useApplicationEditorColors;
		if (r.useApplicationEditorColors) r.editor = StyleSpec(); // not inherited from the base theme
		return r;
	}

	bool Engine::SaveUserTheme(const Theme& theme, std::string& error)
	{
		if (!ValidId(theme.id)) { error = "invalid theme id"; return false; }
		Theme t = theme;
		t.source = "user";
		if (!WriteTextFileAtomic(JoinPath(JoinPath(m_strUserDir, _T("themes")), FromUtf8(t.id) + _T(".json")), JsonPretty(t.ToJson())))
		{
			error = "cannot write the theme file";
			return false;
		}
		LoadThemes();
		return true;
	}

	bool Engine::DeleteUserTheme(const std::string& id)
	{
		if (!ValidId(id)) return false;
		const CString path = JoinPath(JoinPath(m_strUserDir, _T("themes")), FromUtf8(id) + _T(".json"));
		if (!::PathFileExists(path)) return false;
		::CopyFile(path, path + _T(".bak"), FALSE);
		::DeleteFile(path);
		LoadThemes();
		return true;
	}

	bool Engine::ExportTheme(const Theme& theme, const CString& strPath) const
	{
		return WriteTextFileAtomic(strPath, JsonPretty(theme.ToJson()));
	}

	// VS Code color theme: "colors" (editor.background/foreground), "tokenColors" (TextMate scopes),
	// "semanticTokenColors" (used as fallback, no semantic provider exists), "include" (relative file).
	bool Engine::ImportVSCodeTheme(const CString& strPath, Theme& out, std::string& report) const
	{
		struct ScopeRule { const char* scope; const char* category; };
		static const ScopeRule rules[] = {
			{ "comment.block.documentation", "comment.doc" }, { "comment.line.documentation", "comment.doc" }, { "comment.line", "comment.line" },
			{ "comment.block", "comment.block" }, { "comment", "comment" },
			{ "string.regexp", "string.regex" }, { "constant.character.escape", "string.escape" }, { "string.quoted.single", "string.character" },
			{ "string.template", "string.interpolated" }, { "string", "string" },
			{ "constant.numeric", "number" }, { "constant.language.boolean", "constant.boolean" }, { "constant.language.null", "constant.null" },
			{ "constant.language", "constant" }, { "constant.other", "constant" }, { "constant", "constant" }, { "variable.other.constant", "constant" },
			{ "keyword.control.directive", "preprocessor" }, { "meta.preprocessor", "preprocessor" }, { "keyword.control", "keyword.control" },
			{ "keyword.operator", "operator" }, { "keyword.other.unit", "number" }, { "keyword", "keyword" },
			{ "storage.modifier", "keyword.modifier" }, { "storage.type", "keyword.declaration" }, { "storage", "keyword" },
			{ "support.type.property-name", "json.property" }, { "support.type.primitive", "type.primitive" }, { "support.type", "type" },
			{ "support.class", "type.class" }, { "entity.name.type", "type" }, { "entity.name.class", "type.class" }, { "entity.name.namespace", "namespace" },
			{ "entity.other.inherited-class", "type.class" }, { "entity.name.function.preprocessor", "macro" }, { "entity.name.function.macro", "macro" },
			{ "entity.name.function", "function" }, { "support.function", "function" }, { "meta.function-call", "function" },
			{ "variable.parameter", "variable.parameter" }, { "variable.other.property", "property" }, { "variable.language", "keyword" }, { "variable", "variable" },
			{ "entity.name.tag.css", "css.selector" }, { "entity.other.attribute-name.class.css", "css.selector" }, { "entity.other.attribute-name.id.css", "css.selector" },
			{ "support.constant.property-value", "css.value" }, { "entity.name.tag", "tag" }, { "entity.other.attribute-name", "attribute" },
			{ "entity.name.label", "label" }, { "markup.heading", "markup.heading" }, { "markup.underline.link", "markup.link" },
			{ "markup.inline.raw", "markup.code" }, { "markup.fenced_code", "markup.code" }, { "markup.bold", "markup.bold" }, { "markup.italic", "markup.italic" },
			{ "markup.inserted", "diff.added" }, { "markup.deleted", "diff.deleted" }, { "markup.changed", "diff.changed" },
			{ "invalid", "invalid" }, { "punctuation", "punctuation" },
		};
		static const std::pair<const char*, const char*> semantic[] = {
			{ "namespace", "namespace" }, { "class", "type.class" }, { "type", "type" }, { "enum", "type" }, { "interface", "type" }, { "struct", "type" },
			{ "function", "function" }, { "method", "function.method" }, { "macro", "macro" }, { "variable", "variable" }, { "parameter", "variable.parameter" },
			{ "property", "property" }, { "enumMember", "constant" }, { "keyword", "keyword" }, { "comment", "comment" }, { "string", "string" },
			{ "number", "number" }, { "regexp", "string.regex" }, { "operator", "operator" }, { "label", "label" } };

		out = Theme();
		std::map<std::string, size_t> matchLength; // category -> length of the selector that set it (more specific wins)
		int nScopes = 0, nUnmapped = 0, nWorkbench = 0, nSemantic = 0;
		std::function<bool(const CString&, int)> LoadFile = [&](const CString& path, int depth) -> bool
		{
			if (depth > MAX_THEME_INCLUDE_DEPTH) { report += "include depth limit reached\n"; return false; }
			std::string text, error;
			picojson::value v;
			if (!ReadTextFile(path, MAX_CONFIG_FILE_BYTES, text)) { report += "cannot read " + ToUtf8(path) + "\n"; return false; }
			if (!ParseJson(text, v, error, true) || !v.is<picojson::object>()) { report += "invalid JSON in " + ToUtf8(path) + ": " + error + "\n"; return false; }
			const picojson::object& o = v.get<picojson::object>();
			const std::string include = Str(o, "include");
			if (!include.empty())
			{
				// only files next to the theme (no absolute paths, no parent directories)
				if (include.find("..") != std::string::npos || include.find(':') != std::string::npos || (!include.empty() && (include[0] == '/' || include[0] == '\\')))
					report += "include \"" + include + "\" ignored (only files in the same folder are allowed)\n";
				else
				{
					CString dir = path.Left(path.ReverseFind(_T('\\')) + 1);
					CString inc = FromUtf8(include);
					inc.Replace(_T('/'), _T('\\'));
					if (inc.Left(2) == _T(".\\")) inc = inc.Mid(2);
					LoadFile(dir + inc, depth + 1);
				}
			}
			if (out.name.empty()) out.name = Str(o, "name");
			const std::string type = Str(o, "type");
			if (!type.empty()) out.type = (type == "light" || type == "hcLight") ? "light" : "dark";
			if (const picojson::object* colors = Obj(o, "colors"))
				for (const auto& kv : *colors)
				{
					if (!kv.second.is<std::string>()) continue;
					if (kv.first == "editor.background") out.editor.back = HexToColor(kv.second.get<std::string>());
					else if (kv.first == "editor.foreground") out.editor.fore = HexToColor(kv.second.get<std::string>());
					else ++nWorkbench;
				}
			if (const picojson::value* tc = Member(o, "tokenColors"))
			{
				if (tc->is<std::string>()) report += "tokenColors file reference \"" + tc->get<std::string>() + "\" is not supported (inline tokenColors only)\n";
				else if (tc->is<picojson::array>())
				{
					size_t n = 0;
					for (const auto& rule : tc->get<picojson::array>())
					{
						if (++n > 10000) { report += "tokenColors truncated at 10000 rules\n"; break; }
						if (!rule.is<picojson::object>()) continue;
						const picojson::object& r = rule.get<picojson::object>();
						const picojson::object* settings = Obj(r, "settings");
						if (!settings) continue;
						StyleSpec spec;
						spec.fore = HexToColor(Str(*settings, "foreground"));
						const std::string fontStyle = Str(*settings, "fontStyle");
						if (settings->count("fontStyle"))
						{
							spec.bold = Contains(fontStyle, "bold") ? 1 : 0;
							spec.italic = Contains(fontStyle, "italic") ? 1 : 0;
							spec.underline = Contains(fontStyle, "underline") ? 1 : 0;
						}
						std::vector<std::string> scopes;
						if (const picojson::value* sc = Member(r, "scope"))
						{
							if (sc->is<std::string>())
							{
								std::string s = sc->get<std::string>(), cur;
								for (char c : s + ",") { if (c == ',') { scopes.push_back(cur); cur.clear(); } else cur += c; }
							}
							else if (sc->is<picojson::array>())
								for (const auto& e : sc->get<picojson::array>()) if (e.is<std::string>()) scopes.push_back(e.get<std::string>());
						}
						else
						{
							// rule without scope: global editor settings
							if (spec.fore >= 0 && out.editor.fore < 0) out.editor.fore = spec.fore;
							const int bg = HexToColor(Str(*settings, "background"));
							if (bg >= 0 && out.editor.back < 0) out.editor.back = bg;
							continue;
						}
						for (std::string scope : scopes)
						{
							// trim, use the last part of descendant selectors ("source.cpp keyword" -> "keyword")
							scope.erase(0, scope.find_first_not_of(" \t"));
							scope.erase(scope.find_last_not_of(" \t") + 1);
							const size_t space = scope.find_last_of(' ');
							if (space != std::string::npos) scope = scope.substr(space + 1);
							if (scope.empty()) continue;
							++nScopes;
							bool mapped = false;
							for (const auto& rr : rules)
							{
								const size_t len = strlen(rr.scope);
								if (scope.compare(0, len, rr.scope) == 0 && (scope.size() == len || scope[len] == '.'))
								{
									// the selector closest to the category scope represents the category best
									// ("string" beats "string.quoted.double.cpp"); equal specificity: later rules win (VS Code)
									const size_t extra = scope.size() - len;
									auto best = matchLength.find(rr.category);
									if (best == matchLength.end() || extra < best->second)
									{
										matchLength[rr.category] = extra;
										out.tokens[rr.category] = spec;
									}
									else if (extra == best->second)
									{
										out.tokens[rr.category].Merge(spec);
									}
									mapped = true;
									break;
								}
							}
							if (!mapped) ++nUnmapped;
						}
					}
				}
			}
			if (const picojson::object* sem = Obj(o, "semanticTokenColors"))
				for (const auto& kv : *sem)
					for (const auto& m : semantic)
						if (kv.first == m.first && !out.tokens.count(m.second))
						{
							StyleSpec spec;
							if (kv.second.is<std::string>()) spec.fore = HexToColor(kv.second.get<std::string>());
							else spec = StyleSpec::FromJson(kv.second);
							out.tokens[m.second] = spec;
							++nSemantic;
						}
			return true;
		};
		if (!LoadFile(strPath, 0)) return false;
		if (out.name.empty()) out.name = ToUtf8(strPath.Mid(strPath.ReverseFind(_T('\\')) + 1));
		if (out.type.empty()) out.type = "dark";
		std::string id;
		for (char c : Lower(out.name)) id += isalnum(static_cast<unsigned char>(c)) ? c : '-';
		out.id = "imported-" + id.substr(0, 48);
		out.extends = out.type == "light" ? "light-modern" : "dark-modern"; // categories the theme does not define
		if (out.editor.fore >= 0) out.tokens["default"].fore = out.editor.fore;
		report += "Imported " + std::to_string(out.tokens.size()) + " token categories from " + std::to_string(nScopes) + " TextMate scopes.\n";
		if (nUnmapped) report += std::to_string(nUnmapped) + " scopes have no VinaText token category and were ignored.\n";
		if (nSemantic) report += std::to_string(nSemantic) + " semantic token colors were used as fallback colors (VinaText has no semantic token provider).\n";
		if (nWorkbench) report += std::to_string(nWorkbench) + " workbench colors were ignored (only editor.background and editor.foreground are applied).\n";
		return true;
	}

	//////////////////////////////////////////////////////////////////////////////////////
	// user files

	void Engine::LoadUserFiles()
	{
		m_UserAssociations.clear();
		m_Overrides = UserOverrides();
		std::string text, error;
		picojson::value v;
		const CString assoc = JoinPath(m_strUserDir, _T("file-associations.json"));
		if (::PathFileExists(assoc))
		{
			if (ReadTextFile(assoc, MAX_CONFIG_FILE_BYTES, text) && ParseJson(text, v, error, true) && v.is<picojson::object>())
			{
				if (const picojson::object* a = Obj(v.get<picojson::object>(), "associations"))
					for (const auto& kv : *a) if (kv.second.is<std::string>()) m_UserAssociations[kv.first] = kv.second.get<std::string>();
			}
			else AddDiagnostic(assoc, "invalid file associations: " + error);
		}
		const CString over = JoinPath(m_strUserDir, _T("syntax-overrides.json"));
		if (::PathFileExists(over))
		{
			if (ReadTextFile(over, MAX_CONFIG_FILE_BYTES, text) && ParseJson(text, v, error, true))
			{
				m_Overrides = UserOverrides::FromJson(v);
				if (!v.is<picojson::object>()) AddDiagnostic(over, "the root must be an object: overrides ignored");
				else
					for (const char* key : { "tokens", "languages", "lexers" })
					{
						const picojson::value* member = Member(v.get<picojson::object>(), key);
						if (member && !member->is<picojson::object>()) AddDiagnostic(over, std::string("\"") + key + "\" must be an object: ignored");
					}
			}
			else AddDiagnostic(over, "invalid style overrides: " + error);
		}
	}

	bool Engine::SaveOverrides(const UserOverrides& overrides)
	{
		if (!WriteTextFileAtomic(JoinPath(m_strUserDir, _T("syntax-overrides.json")), JsonPretty(overrides.ToJson()))) return false;
		m_Overrides = overrides;
		return true;
	}

	//////////////////////////////////////////////////////////////////////////////////////
	// styling

	ApplyContext Engine::CommittedContext()
	{
		const std::string id = ActiveThemeId();
		auto it = m_ResolvedThemeCache.find(id);
		if (it == m_ResolvedThemeCache.end()) it = m_ResolvedThemeCache.emplace(id, ResolveTheme(id)).first;
		ApplyContext ctx;
		ctx.theme = &it->second;
		ctx.overrides = &m_Overrides;
		return ctx;
	}

	// lowest -> highest: editor default < theme token < theme language < theme lexer < user token < user language < user lexer
	StyleSpec Engine::ResolveStyle(const LanguageDefinition& def, int style, const std::string& category, const ApplyContext& ctx, std::string* pSource) const
	{
		StyleSpec r;
		std::string source = "editor default";
		const Theme* theme = ctx.theme;
		if (theme)
		{
			const bool complete = theme->languageStylesComplete && theme->languages.count(def.id);
			if (!complete)
				for (const auto& c : CategoryChain(category))
				{
					auto t = theme->tokens.find(c);
					if (t != theme->tokens.end() && !t->second.IsEmpty()) { r.Merge(t->second); source = "theme token \"" + c + "\""; }
				}
			auto l = theme->languages.find(def.id);
			if (l != theme->languages.end()) { auto s = l->second.find(style); if (s != l->second.end()) { r.Merge(s->second); source = "theme language style"; } }
			auto x = theme->lexers.find(def.lexer);
			if (x != theme->lexers.end()) { auto s = x->second.find(style); if (s != x->second.end()) { r.Merge(s->second); source = "theme lexer style"; } }
		}
		if (const UserOverrides* u = ctx.overrides)
		{
			for (const auto& c : CategoryChain(category))
			{
				auto t = u->tokens.find(c);
				if (t != u->tokens.end() && !t->second.IsEmpty()) { r.Merge(t->second); source = "user token \"" + c + "\""; }
			}
			auto l = u->languages.find(def.id);
			if (l != u->languages.end()) { auto s = l->second.find(style); if (s != l->second.end() && !s->second.IsEmpty()) { r.Merge(s->second); source = "user language style"; } }
			auto x = u->lexers.find(def.lexer);
			if (x != u->lexers.end()) { auto s = x->second.find(style); if (s != x->second.end() && !s->second.IsEmpty()) { r.Merge(s->second); source = "user lexer style"; } }
		}
		if (pSource) *pSource = source;
		return r;
	}

	StyleSpec Engine::ResolveEditorStyle(const ApplyContext& ctx) const
	{
		StyleSpec r;
		if (ctx.theme) r.Merge(ctx.theme->editor);
		return r;
	}

	void Engine::ApplyLanguageProperties(CEditorCtrl& editor, const LanguageDefinition& def)
	{
		if (def.IsPlainText()) return;
		for (const auto& kv : def.properties)
			editor.DoCommand(SCI_SETPROPERTY, reinterpret_cast<WPARAM>(kv.first.c_str()), reinterpret_cast<LPARAM>(kv.second.c_str()));
		if (!def.foldingEnabled) editor.DoCommand(SCI_SETPROPERTY, reinterpret_cast<WPARAM>("fold"), reinterpret_cast<LPARAM>("0"));
	}

	void Engine::ApplyLanguage(CEditorCtrl& editor, const LanguageDefinition& def, const ApplyContext& ctx)
	{
		void* pLexer = def.IsPlainText() ? nullptr : CreateLexer(def.lexer);
		editor.DoCommand(SCI_SETILEXER, 0, reinterpret_cast<LPARAM>(pLexer));

		// editor default colors of the theme (the font comes from the application settings)
		const StyleSpec editorStyle = ResolveEditorStyle(ctx);
		if (editorStyle.fore >= 0) editor.DoCommand(SCI_STYLESETFORE, STYLE_DEFAULT, editorStyle.fore);
		if (editorStyle.back >= 0) editor.DoCommand(SCI_STYLESETBACK, STYLE_DEFAULT, editorStyle.back);
		editor.DoCommand(SCI_STYLECLEARALL);
		if (!pLexer) return;

		for (int set = 0; set < 9; ++set)
		{
			const std::string words = def.EffectiveKeywords(set);
			if (!words.empty() || def.keywords.count(set))
				editor.DoCommand(SCI_SETKEYWORDS, set, reinterpret_cast<LPARAM>(words.c_str()));
		}
		ApplyLanguageProperties(editor, def);
		if (!def.wordChars.empty())
			editor.DoCommand(SCI_SETWORDCHARS, 0, reinterpret_cast<LPARAM>(def.wordChars.c_str()));

		const LexerInfo& info = GetLexerInfo(def.lexer);
		std::set<int> styleIds;
		for (const auto& s : info.styles) styleIds.insert(s.id);
		if (ctx.theme)
		{
			auto l = ctx.theme->languages.find(def.id);
			if (l != ctx.theme->languages.end()) for (const auto& s : l->second) styleIds.insert(s.first);
			auto x = ctx.theme->lexers.find(def.lexer);
			if (x != ctx.theme->lexers.end()) for (const auto& s : x->second) styleIds.insert(s.first);
		}
		if (ctx.overrides)
		{
			auto l = ctx.overrides->languages.find(def.id);
			if (l != ctx.overrides->languages.end()) for (const auto& s : l->second) styleIds.insert(s.first);
			auto x = ctx.overrides->lexers.find(def.lexer);
			if (x != ctx.overrides->lexers.end()) for (const auto& s : x->second) styleIds.insert(s.first);
		}
		for (int id : styleIds)
		{
			if (id < 0 || id > 255 || (id >= STYLE_DEFAULT && id <= STYLE_LASTPREDEFINED)) continue;
			const StyleSpec s = ResolveStyle(def, id, CategoryOfStyle(info, id), ctx);
			if (s.fore >= 0) editor.DoCommand(SCI_STYLESETFORE, id, s.fore);
			if (s.back >= 0) editor.DoCommand(SCI_STYLESETBACK, id, s.back);
			if (s.bold >= 0) editor.DoCommand(SCI_STYLESETBOLD, id, s.bold);
			if (s.italic >= 0) editor.DoCommand(SCI_STYLESETITALIC, id, s.italic);
			if (s.underline >= 0) editor.DoCommand(SCI_STYLESETUNDERLINE, id, s.underline);
			if (!s.font.empty()) editor.DoCommand(SCI_STYLESETFONT, id, reinterpret_cast<LPARAM>(s.font.c_str()));
			if (s.size > 0) editor.DoCommand(SCI_STYLESETSIZE, id, s.size);
		}
	}

	std::string Engine::ReadSample(const LanguageDefinition& def) const
	{
		std::string text;
		if (!def.previewFile.empty() && def.previewFile.find("..") == std::string::npos)
		{
			CString rel = FromUtf8(def.previewFile);
			rel.Replace(_T('/'), _T('\\'));
			if (ReadTextFile(JoinPath(m_strBuiltinDir, rel), 256 * 1024, text)) return text;
		}
		// generated sample: some keywords of every keyword set, a comment, a string and a number
		text = (def.lineComment.empty() ? std::string("# ") : def.lineComment + " ") + def.displayName + " sample\n";
		for (int set = 0; set < 9; ++set)
		{
			const std::vector<std::string> words = SplitWords(def.EffectiveKeywords(set));
			if (words.empty()) continue;
			for (size_t i = 0; i < words.size() && i < 8; ++i) text += words[i] + " ";
			text += "\n";
		}
		text += "identifier = \"string value\" + 'c' + 12345 + 3.14;\n";
		if (!def.blockCommentStart.empty()) text += def.blockCommentStart + " block comment " + def.blockCommentEnd + "\n";
		text += "( [ { nested } ] )\n";
		return text;
	}
}
