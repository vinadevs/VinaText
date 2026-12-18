/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "ContextBuilder.h"
#include "../../Localization.h"
#include "TokenEstimator.h"
#include <algorithm>

namespace Prompt
{
	namespace
	{
		struct Language { const char *extensions, *name; };
		const Language LANGUAGES[] = {
			{ "c h", "c" }, { "cpp cc cxx hpp hxx inl", "cpp" }, { "cs", "csharp" }, { "java", "java" }, { "js mjs cjs jsx", "javascript" }, { "ts tsx", "typescript" }, { "py pyw", "python" },
			{ "rb", "ruby" }, { "go", "go" }, { "rs", "rust" }, { "php", "php" }, { "swift", "swift" }, { "kt kts", "kotlin" }, { "sql", "sql" }, { "sh bash", "bash" }, { "ps1 psm1", "powershell" },
			{ "bat cmd", "batch" }, { "json vprompt vtemplate", "json" }, { "xml xsd xsl xaml vcxproj csproj", "xml" }, { "html htm", "html" }, { "css scss less", "css" }, { "yml yaml", "yaml" }, { "toml", "toml" },
			{ "ini cfg conf properties", "ini" }, { "md markdown", "markdown" }, { "csv", "csv" }, { "tsv", "tsv" }, { "log", "log" }, { "r", "r" }, { "m", "matlab" }, { "lua", "lua" }, { "tex", "latex" }, { "diff patch", "diff" }, { "cmake", "cmake" } };
		std::wstring Extension(const std::wstring& path)
		{
			const size_t dot = path.rfind(L'.'), slash = path.find_last_of(L"\\/");
			return dot == std::wstring::npos || (slash != std::wstring::npos && dot < slash) ? std::wstring() : path.substr(dot + 1);
		}
		std::string NetworkText() { return Loc::U("prompt.the_file_is_on_the_network", L"The file is on the network. Use Reload to read it."); }
		bool Exists(const std::wstring& path) { return !path.empty() && ::GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }
	}

	std::string ContextBuilder::FileName(const std::string& path)
	{
		const size_t p = path.find_last_of("\\/");
		return p == std::string::npos ? path : path.substr(p + 1);
	}

	std::string ContextBuilder::LanguageOf(const std::string& fileName)
	{
		const std::string e = Lower(Narrow(Extension(Widen(fileName))));
		if (e.empty()) return std::string();
		for (const Language& l : LANGUAGES) for (const std::string& i : Split(l.extensions, ' ')) if (i == e) return l.name;
		return std::string();
	}

	bool ContextBuilder::IsNetworkPath(const std::wstring& path)
	{
		return path.size() > 1 && (path[0] == L'\\' || path[0] == L'/') && (path[1] == L'\\' || path[1] == L'/');
	}

	std::wstring ContextBuilder::ResolvePath(const ContextItem& item, const std::wstring& baseFolder)
	{
		const std::wstring path = Widen(item.path);
		if (Exists(path) || item.relativePath.empty() || baseFolder.empty()) return path;
		// the prompt and its files were moved together
		const std::wstring relative = Widen(item.relativePath);
		if (relative.find(L':') != std::wstring::npos || relative[0] == L'\\' || relative[0] == L'/') return path;
		std::wstring moved = baseFolder;
		if (moved.back() != L'\\') moved += L'\\';
		moved += relative;
		return Exists(moved) ? moved : path;
	}

	bool ContextBuilder::DecodeText(const std::string& b, std::string& text, std::string& error)
	{
		text.clear();
		auto wide = [&](size_t from, bool bigEndian)
		{
			std::wstring w;
			w.reserve((b.size() - from) / 2);
			for (size_t i = from; i + 1 < b.size(); i += 2)
			{
				const unsigned char x = static_cast<unsigned char>(b[i]), y = static_cast<unsigned char>(b[i + 1]);
				w += static_cast<wchar_t>(bigEndian ? (x << 8) | y : (y << 8) | x);
			}
			text = Narrow(w);
		};
		if (b.compare(0, 3, "\xEF\xBB\xBF") == 0) text = b.substr(3);
		else if (b.compare(0, 2, "\xFF\xFE") == 0) wide(2, false);
		else if (b.compare(0, 2, "\xFE\xFF") == 0) wide(2, true);
		else if (b.find('\0') != std::string::npos) { error = Loc::U("prompt.this_is_not_a_text_file", L"This is not a text file."); return false; }
		else text = b;
		if (!IsValidUtf8(text))
		{
			// an older Windows encoding
			const int n = ::MultiByteToWideChar(CP_ACP, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
			std::wstring w(static_cast<size_t>((std::max)(0, n)), L'\0');
			if (n > 0) ::MultiByteToWideChar(CP_ACP, 0, text.data(), static_cast<int>(text.size()), &w[0], n);
			text = Narrow(w);
		}
		if (text.find('\0') != std::string::npos) { text.clear(); error = Loc::U("prompt.this_is_not_a_text_file", L"This is not a text file."); return false; }
		text = ToLf(text);
		return true;
	}

	bool ContextBuilder::ReadText(const std::wstring& path, Cached& out, bool& missing)
	{
		WIN32_FILE_ATTRIBUTE_DATA a = {};
		missing = false;
		if (path.empty() || !::GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a)) { missing = true; out.error = path.empty() ? "No file was chosen." : "The file was not found."; return false; }
		const uint64_t time = (static_cast<uint64_t>(a.ftLastWriteTime.dwHighDateTime) << 32) | a.ftLastWriteTime.dwLowDateTime;
		const uint64_t size = (static_cast<uint64_t>(a.nFileSizeHigh) << 32) | a.nFileSizeLow;
		{
			std::lock_guard<std::mutex> lock(m_mutex);
			auto i = m_cache.find(path);
			if (i != m_cache.end() && i->second.time == time && i->second.size == size) { i->second.use = m_nUse; out = i->second; return out.error.empty(); }
		}
		out = Cached();
		out.time = time;
		out.size = size;
		if (a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) out.error = Loc::U("prompt.this_is_a_folder_not_a_file", L"This is a folder, not a file.");
		else if (size > maxFileBytes) out.error = Loc::U("prompt.the_file_is_larger_than_mb", L"The file is larger than {1} MB.", std::to_string(maxFileBytes / (1024 * 1024)));
		else if (canExtract && canExtract(path))
		{
			if (!extractor || !extractor(path, out.text, out.error)) { if (out.error.empty()) out.error = Loc::U("prompt.the_text_of_this_document_could_not_be_read", L"The text of this document could not be read."); out.text.clear(); }
			out.text = ToLf(out.text);
		}
		else
		{
			std::string bytes;
			if (ReadFileBytes(path, bytes, out.error, maxFileBytes)) DecodeText(bytes, out.text, out.error);
		}
		out.lines = static_cast<size_t>(std::count(out.text.begin(), out.text.end(), '\n')) + (!out.text.empty() && out.text.back() != '\n' ? 1 : 0);
		std::lock_guard<std::mutex> lock(m_mutex);
		out.use = m_nUse;
		m_cache[path] = out;
		return out.error.empty();
	}

	std::vector<LoadedContext> ContextBuilder::Load(const Document& d, const std::wstring& baseFolder, const std::atomic<bool>* cancel)
	{
		{ std::lock_guard<std::mutex> lock(m_mutex); ++m_nUse; }
		std::vector<LoadedContext> r;
		auto finish = [&](LoadedContext& c, const std::string& all, size_t totalLines, const std::string& lines)
		{
			c.totalLines = totalLines;
			c.lines = Trim(lines);
			std::vector<std::pair<size_t, size_t>> ranges;
			if (!ParseLineRanges(lines, ranges)) { c.error = Loc::U("prompt.is_not_a_list_of_lines_use_for_example", L"\"{1}\" is not a list of lines. Use for example 10-20, 35.", Trim(lines)); return; }
			if (ranges.empty()) c.text = all;
			else
			{
				// where every line starts
				std::vector<size_t> starts(1, 0);
				for (size_t p = 0; (p = all.find('\n', p)) != std::string::npos;) starts.push_back(++p);
				bool first = true;
				for (const auto& g : ranges)
				{
					if (g.second > totalLines) c.partial = true;
					if (g.first > totalLines) continue;
					const size_t a = starts[g.first - 1], b = g.second < starts.size() ? starts[g.second] : all.size();
					if (!first) c.text += "[...]\n";   // lines are left out here
					first = false;
					c.text.append(all, a, b - a);
					if (!c.text.empty() && c.text.back() != '\n') c.text += '\n';
				}
				if (first) { c.error = Loc::U("prompt.the_file_has_only_lines", L"The file has only {1} {1|line|lines}.", totalLines); return; }
			}
			c.hash = Hash(c.text);
			c.findings = FindSensitive(c.text);
			if (d.options.redact && !c.findings.empty()) { c.text = Redact(c.text, c.findings); c.redacted = true; }
			c.tokens = EstimateTokens(c.text);
		};
		auto file = [&](LoadedContext& c, const std::wstring& path, const std::string& lines)
		{
			Cached f;
			const bool ok = ReadText(path, f, c.missing);
			c.fileBytes = f.size;
			if (ok) finish(c, f.text, f.lines, lines);
			else c.error = f.error;
		};
		for (const ContextItem& item : d.context)
		{
			if (cancel && *cancel) return r;
			if (!item.include) continue;
			LoadedContext c;
			c.id = item.id;
			c.label = Trim(item.label);
			if (item.kind == ContextItem::Kind::File)
			{
				c.source = FileName(item.path);
				if (c.label.empty()) c.label = c.source;
				c.language = item.language.empty() ? LanguageOf(c.source) : item.language;
				if (!allowNetwork && IsNetworkPath(Widen(item.path))) { c.error = NetworkText(); c.missing = true; }
				else file(c, ResolvePath(item, baseFolder), item.lines);
			}
			else
			{
				c.language = item.language;
				if (c.label.empty()) c.label = "Text";
				const std::string text = ToLf(item.text);
				c.fileBytes = text.size();
				if (Trim(text).empty()) c.error = Loc::U("prompt.the_text_is_empty", L"The text is empty.");
				else finish(c, text, Lines(text).size(), item.lines);
			}
			r.push_back(std::move(c));
		}
		if (d.options.selfContained)
		{
			const std::set<std::string> visible = VisibleFields(d);
			for (const Section& s : d.sections)
			{
				if (!s.enabled) continue;
				std::vector<const Field*> all;
				Flatten(s.fields, all);
				for (const Field* f : all)
				{
					if (cancel && *cancel) return r;
					if (f->type != FieldType::File || !visible.count(f->id)) continue;
					const std::string path = Trim(PlainText(s.Value(*f)));
					if (path.empty()) continue;
					LoadedContext c;
					c.id = "field:" + f->id;
					c.fieldId = f->id;
					c.source = FileName(path);
					c.label = f->label + ": " + c.source;
					c.language = LanguageOf(c.source);
					if (!allowNetwork && IsNetworkPath(Widen(path))) { c.error = NetworkText(); c.missing = true; }
					else file(c, Widen(path), std::string());
					r.push_back(std::move(c));
				}
			}
		}
		std::lock_guard<std::mutex> lock(m_mutex);
		for (auto i = m_cache.begin(); i != m_cache.end();) i = i->second.use + 1 < m_nUse ? m_cache.erase(i) : std::next(i);
		return r;
	}
}
