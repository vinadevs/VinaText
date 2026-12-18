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
#include "PromptText.h"
#include "../../Localization.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace Prompt
{
	std::wstring Widen(const std::string& s)
	{
		if (s.empty()) return std::wstring();
		const int n = ::MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
		std::wstring w(static_cast<size_t>((std::max)(0, n)), L'\0');
		if (n > 0) ::MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &w[0], n);
		return w;
	}

	std::string Narrow(const std::wstring& w)
	{
		if (w.empty()) return std::string();
		const int n = ::WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
		std::string s(static_cast<size_t>((std::max)(0, n)), '\0');
		if (n > 0) ::WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), &s[0], n, nullptr, nullptr);
		return s;
	}

	bool IsValidUtf8(const std::string& s)
	{
		return s.empty() || ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), static_cast<int>(s.size()), nullptr, 0) > 0;
	}

	std::string Trim(const std::string& s)
	{
		const char* blank = " \t\r\n";
		const size_t a = s.find_first_not_of(blank);
		return a == std::string::npos ? std::string() : s.substr(a, s.find_last_not_of(blank) - a + 1);
	}

	std::string Lower(const std::string& s)
	{
		std::string r = s;
		for (char& c : r) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
		return r;
	}

	std::string ToLf(const std::string& s)
	{
		if (s.find('\r') == std::string::npos) return s;
		std::string r;
		r.reserve(s.size());
		for (size_t i = 0; i < s.size(); ++i)
		{
			if (s[i] != '\r') { r += s[i]; continue; }
			r += '\n';
			if (i + 1 < s.size() && s[i + 1] == '\n') ++i;
		}
		return r;
	}

	std::string ToCrLf(const std::string& s)
	{
		std::string r;
		r.reserve(s.size() + s.size() / 32);
		for (char c : ToLf(s)) { if (c == '\n') r += '\r'; r += c; }
		return r;
	}

	std::vector<std::string> Split(const std::string& s, char separator)
	{
		std::vector<std::string> r;
		size_t a = 0;
		for (;;)
		{
			const size_t b = s.find(separator, a);
			r.push_back(s.substr(a, b == std::string::npos ? b : b - a));
			if (b == std::string::npos) return r;
			a = b + 1;
		}
	}

	std::vector<std::string> Lines(const std::string& s)
	{
		if (s.empty()) return {};
		std::vector<std::string> r = Split(ToLf(s), '\n');
		if (r.back().empty()) r.pop_back();
		return r;
	}

	std::string Join(const std::vector<std::string>& v, const std::string& separator)
	{
		std::string r;
		for (size_t i = 0; i < v.size(); ++i) { if (i) r += separator; r += v[i]; }
		return r;
	}

	void ReplaceAll(std::string& s, const std::string& from, const std::string& to)
	{
		if (from.empty()) return;
		std::string r;
		size_t a = 0;
		for (size_t p; (p = s.find(from, a)) != std::string::npos; a = p + from.size()) { r.append(s, a, p - a); r += to; }
		if (a == 0) return;
		r.append(s, a, std::string::npos);
		s.swap(r);
	}

	bool IsName(const std::string& s)
	{
		return !s.empty() && s.size() <= 80 && std::all_of(s.begin(), s.end(), [](char c)
			{ return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.'; });
	}

	std::string MakeName(const std::string& title)
	{
		std::string r;
		for (char c : Lower(title))
		{
			if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) r += c;
			else if (!r.empty() && r.back() != '_') r += '_';
			if (r.size() >= 40) break;
		}
		while (!r.empty() && r.back() == '_') r.pop_back();
		return r.empty() ? "item" : r;
	}

	uint64_t Hash(const std::string& s)
	{
		uint64_t h = 14695981039346656037ull;
		for (unsigned char c : s) { h ^= c; h *= 1099511628211ull; }
		return h;
	}

	std::string Number(double d)
	{
		char b[64];
		if (std::floor(d) == d && std::fabs(d) < 1e15) std::snprintf(b, sizeof(b), "%.0f", d);
		else std::snprintf(b, sizeof(b), "%.10g", d);
		return b;
	}

	uint32_t NextCodePoint(const std::string& s, size_t& i)
	{
		const unsigned char c = static_cast<unsigned char>(s[i++]);
		int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
		uint32_t cp = more == 3 ? c & 7u : more == 2 ? c & 15u : more == 1 ? c & 31u : c;
		while (more-- > 0 && i < s.size() && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) cp = (cp << 6) | (static_cast<unsigned char>(s[i++]) & 63u);
		return cp;
	}

	size_t CountCharacters(const std::string& s)
	{
		return static_cast<size_t>(std::count_if(s.begin(), s.end(), [](char c) { return (static_cast<unsigned char>(c) & 0xC0) != 0x80; }));
	}

	// words are separated by blanks; Chinese and Japanese characters count one each, as word processors do
	size_t CountWords(const std::string& s)
	{
		size_t n = 0;
		bool in = false;
		for (size_t i = 0; i < s.size();)
		{
			const uint32_t c = NextCodePoint(s, i);
			if ((c >= 0x3041 && c <= 0x30FF) || (c >= 0x3400 && c <= 0x9FFF) || (c >= 0xF900 && c <= 0xFAFF) || (c >= 0x20000 && c <= 0x3FFFF)) { ++n; in = false; }
			else if (c <= 32 || c == 0xA0 || c == 0x3000) in = false;
			else if (!in) { in = true; ++n; }
		}
		return n;
	}

	std::string Today()
	{
		SYSTEMTIME t;
		::GetLocalTime(&t);
		char b[32];
		std::snprintf(b, sizeof(b), "%04u-%02u-%02u", t.wYear, t.wMonth, t.wDay);
		return b;
	}

	bool IsDate(const std::string& s)
	{
		if (s.size() != 10 || s[4] != '-' || s[7] != '-') return false;
		for (size_t i = 0; i < 10; ++i) if (i != 4 && i != 7 && (s[i] < '0' || s[i] > '9')) return false;
		SYSTEMTIME t = {};
		t.wYear = static_cast<WORD>(std::stoi(s.substr(0, 4)));
		t.wMonth = static_cast<WORD>(std::stoi(s.substr(5, 2)));
		t.wDay = static_cast<WORD>(std::stoi(s.substr(8, 2)));
		FILETIME f;
		return ::SystemTimeToFileTime(&t, &f) != FALSE;
	}

	std::wstring Fold(const std::string& s)
	{
		const std::wstring w = Widen(s);
		if (w.empty()) return w;
		std::wstring r(w.size(), L'\0');
		const int n = ::LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_LOWERCASE, w.data(), static_cast<int>(w.size()), &r[0], static_cast<int>(r.size()), nullptr, nullptr, 0);
		return n > 0 ? r : w;
	}

	bool ReadFileBytes(const std::wstring& path, std::string& bytes, std::string& error, uint64_t maxBytes)
	{
		bytes.clear();
		const DWORD attributes = ::GetFileAttributesW(path.c_str());
		if (attributes == INVALID_FILE_ATTRIBUTES) { error = Loc::U("prompt.the_file_was_not_found", L"The file was not found."); return false; }
		if (attributes & FILE_ATTRIBUTE_DIRECTORY) { error = Loc::U("prompt.this_is_a_folder_not_a_file", L"This is a folder, not a file."); return false; }
		HANDLE h = ::CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (h == INVALID_HANDLE_VALUE) { error = Loc::U("prompt.the_file_could_not_be_opened", L"The file could not be opened."); return false; }
		LARGE_INTEGER size = {};
		bool ok = ::GetFileType(h) == FILE_TYPE_DISK && ::GetFileSizeEx(h, &size);
		if (!ok) error = Loc::U("prompt.the_file_could_not_be_read", L"The file could not be read.");
		else if ((maxBytes && static_cast<uint64_t>(size.QuadPart) > maxBytes) || size.QuadPart > 0x7FFFFFF0) { error = Loc::U("prompt.the_file_is_too_large", L"The file is too large."); ok = false; }
		if (ok)
		{
			bytes.resize(static_cast<size_t>(size.QuadPart));
			size_t done = 0;
			while (done < bytes.size())
			{
				DWORD n = 0;
				const DWORD want = static_cast<DWORD>((std::min)(bytes.size() - done, static_cast<size_t>(16) << 20));
				if (!::ReadFile(h, &bytes[done], want, &n, nullptr)) { error = Loc::U("prompt.the_file_could_not_be_read", L"The file could not be read."); ok = false; break; }
				if (n == 0) break;   // it became shorter
				done += n;
			}
			bytes.resize(ok ? done : 0);
		}
		::CloseHandle(h);
		return ok;
	}
}
