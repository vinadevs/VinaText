/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// no precompiled header: the crash reporter and tests/localization build this file alone
#include <windows.h>
#include "Localization.h"
#include <algorithm>
#include <atomic>
#include <memory>
#include <mutex>
#include <set>
#include <unordered_map>

namespace Loc
{
	namespace
	{
		const size_t MAX_FILE = 4 * 1024 * 1024, MAX_KEYS = 20000, MAX_KEY = 120, MAX_TEXT = 8000;

		struct KeyHash { size_t operator()(const char* s) const { size_t h = 1469598103934665603ull; for (; *s; ++s) h = (h ^ static_cast<unsigned char>(*s)) * 1099511628211ull; return h; } };
		struct KeyEqual { bool operator()(const char* a, const char* b) const { return strcmp(a, b) == 0; } };

		// a loaded language: never changed and never freed, so its texts can be used by any thread at any time
		struct Loaded
		{
			Pack pack;
			std::unordered_map<const char*, const wchar_t*, KeyHash, KeyEqual> index;
		};

		std::mutex g_mutex;                              // the members below, not the lookup
		std::map<std::string, std::unique_ptr<Loaded>> g_loaded;
		std::wstring g_folder;
		std::set<std::string> g_reported;
		std::atomic<Reporter> g_reporter{ nullptr };
		std::atomic<const Loaded*> g_current{ nullptr }; // null: English

		void Report(const char* key, const wchar_t* what)
		{
			const Reporter reporter = g_reporter.load();
			if (!reporter) return;
			{
				std::lock_guard<std::mutex> lock(g_mutex);
				if (g_reported.size() > 5000 || !g_reported.insert(key).second) return;
			}
			std::wstring s = L"Translation ";
			for (const char* p = key; *p; ++p) s += static_cast<wchar_t>(static_cast<unsigned char>(*p));
			reporter(s + what);
		}

		bool ReadFileBytes(const std::wstring& path, std::string& bytes, std::wstring& error)
		{
			HANDLE h = ::CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (h == INVALID_HANDLE_VALUE) { error = L"The language file cannot be opened."; return false; }
			LARGE_INTEGER size = {};
			bool ok = ::GetFileSizeEx(h, &size) && size.QuadPart > 0 && size.QuadPart <= static_cast<LONGLONG>(MAX_FILE);
			if (ok)
			{
				bytes.resize(static_cast<size_t>(size.QuadPart));
				DWORD read = 0;
				ok = ::ReadFile(h, &bytes[0], static_cast<DWORD>(bytes.size()), &read, nullptr) && read == bytes.size();
			}
			::CloseHandle(h);
			if (!ok) error = L"The language file cannot be read, or its size is not valid.";
			return ok;
		}

		// strict reader for the one shape a language file has
		class Reader
		{
		public:
			Reader(const std::string& s, std::wstring& error) : m_s(s), m_error(error) {}
			bool Fail(const wchar_t* text) { if (m_error.empty()) m_error = std::wstring(text) + L" (position " + std::to_wstring(m_i) + L")"; return false; }
			void Space() { while (m_i < m_s.size() && (m_s[m_i] == ' ' || m_s[m_i] == '\t' || m_s[m_i] == '\r' || m_s[m_i] == '\n')) ++m_i; }
			bool Take(char c) { Space(); if (m_i < m_s.size() && m_s[m_i] == c) { ++m_i; return true; } return false; }
			bool Expect(char c) { return Take(c) || Fail(L"The language file is not valid JSON"); }
			bool AtEnd() { Space(); return m_i == m_s.size(); }
			bool Integer(int& v)
			{
				Space();
				const size_t start = m_i;
				for (v = 0; m_i < m_s.size() && m_s[m_i] >= '0' && m_s[m_i] <= '9' && m_i - start < 6; ++m_i) v = v * 10 + (m_s[m_i] - '0');
				return m_i > start || Fail(L"A number was expected");
			}
			bool String(std::wstring& out, size_t max)
			{
				out.clear();
				if (!Expect('"')) return false;
				std::string run; // UTF-8 bytes
				auto flush = [&]()
				{
					if (run.empty()) return true;
					const int n = ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, run.data(), static_cast<int>(run.size()), nullptr, 0);
					if (n <= 0) return Fail(L"The language file is not valid UTF-8");
					const size_t at = out.size();
					out.resize(at + n);
					::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, run.data(), static_cast<int>(run.size()), &out[at], n);
					run.clear();
					return true;
				};
				for (;;)
				{
					if (m_i >= m_s.size()) return Fail(L"A text does not end");
					if (out.size() + run.size() > max * 4) return Fail(L"A text is too long");
					const unsigned char c = static_cast<unsigned char>(m_s[m_i++]);
					if (c == '"') break;
					if (c < 0x20) return Fail(L"A text contains a control character");
					if (c != '\\') { run += static_cast<char>(c); continue; }
					if (!flush() || m_i >= m_s.size()) return Fail(L"A text does not end");
					switch (m_s[m_i++])
					{
					case '"': out += L'"'; break;
					case '\\': out += L'\\'; break;
					case '/': out += L'/'; break;
					case 'n': out += L'\n'; break;
					case 'r': out += L'\r'; break;
					case 't': out += L'\t'; break;
					case 'u':
					{
						unsigned v = 0;
						for (int k = 0; k < 4; ++k)
						{
							const char h = m_i < m_s.size() ? m_s[m_i++] : 'x';
							const int d = h >= '0' && h <= '9' ? h - '0' : h >= 'a' && h <= 'f' ? h - 'a' + 10 : h >= 'A' && h <= 'F' ? h - 'A' + 10 : -1;
							if (d < 0) return Fail(L"An escape is not valid");
							v = v * 16 + d;
						}
						if (v < 0x20 && v != '\n' && v != '\t' && v != '\r') return Fail(L"A text contains a control character");
						out += static_cast<wchar_t>(v);
						break;
					}
					default: return Fail(L"An escape is not valid");
					}
				}
				if (!flush()) return false;
				if (out.size() > max) return Fail(L"A text is too long");
				for (size_t i = 0; i < out.size(); ++i)
				{
					if (IS_HIGH_SURROGATE(out[i]) && i + 1 < out.size() && IS_LOW_SURROGATE(out[i + 1])) { ++i; continue; }
					if (IS_SURROGATE_PAIR(out[i], 0xDC00) || (out[i] >= 0xD800 && out[i] <= 0xDFFF)) return Fail(L"A text contains half a character");
				}
				return true;
			}
		private:
			const std::string& m_s;
			std::wstring& m_error;
			size_t m_i = 0;
		};

		bool ValidKey(const std::wstring& key, std::string& out)
		{
			out.clear();
			if (key.empty() || key.size() > MAX_KEY) return false;
			for (const wchar_t c : key)
			{
				if (!((c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') || c == L'_' || c == L'.' || c == L'-')) return false;
				out += static_cast<char>(c);
			}
			return true;
		}

		// "{1}", "{name}", "{1|file|files}" at i: its end (after the brace), name and forms
		bool Token(const wchar_t* text, size_t length, size_t i, size_t& end, std::wstring& name, std::vector<std::wstring>& forms)
		{
			size_t k = i + 1;
			while (k < length && (iswalnum(text[k]) || text[k] == L'_')) ++k;
			if (k == i + 1 || k >= length || (text[k] != L'}' && text[k] != L'|')) return false;
			name.assign(text + i + 1, k - i - 1);
			forms.clear();
			while (k < length && text[k] == L'|')
			{
				const size_t start = ++k;
				while (k < length && text[k] != L'|' && text[k] != L'}') ++k;
				forms.emplace_back(text + start, k - start);
			}
			if (k >= length) return false;
			end = k + 1;
			return true;
		}
	}

	const std::vector<Language>& Languages()
	{
		static const std::vector<Language> list = {
			{ "en-US", L"English", "English" },
			{ "vi-VN", L"Ti\x1EBFng Vi\x1EC7t", "Vietnamese" },
			{ "zh-CN", L"\x7B80\x4F53\x4E2D\x6587", "Chinese (Simplified)" },
			{ "ja-JP", L"\x65E5\x672C\x8A9E", "Japanese" },
			{ "ko-KR", L"\xD55C\xAD6D\xC5B4", "Korean" },
			{ "es-ES", L"Espa\x00F1ol", "Spanish" },
			{ "fr-FR", L"Fran\x00E7" L"ais", "French" },
			{ "de-DE", L"Deutsch", "German" },
			{ "ru-RU", L"\x0420\x0443\x0441\x0441\x043A\x0438\x0439", "Russian" },
		};
		return list;
	}

	const Language* FindLanguage(const std::string& tag)
	{
		for (const Language& l : Languages()) if (tag == l.tag) return &l;
		return nullptr;
	}

	void SetFolder(const std::wstring& folder)
	{
		std::lock_guard<std::mutex> lock(g_mutex);
		g_folder = folder;
		if (!g_folder.empty() && g_folder.back() != L'\\') g_folder += L'\\';
	}

	// g_mutex is held
	static const Loaded* Load(const std::string& tag, std::wstring& error)
	{
		auto it = g_loaded.find(tag);
		if (it == g_loaded.end())
		{
			auto loaded = std::make_unique<Loaded>();
			std::string bytes;
			if (!ReadFileBytes(g_folder + std::wstring(tag.begin(), tag.end()) + L".json", bytes, error) || !ParsePack(bytes, loaded->pack, error)) return nullptr;
			if (loaded->pack.locale != tag) { error = L"The language file is for another language."; return nullptr; }
			loaded->index.reserve(loaded->pack.strings.size());
			for (const auto& s : loaded->pack.strings)
				if (!s.second.empty()) loaded->index.emplace(s.first.c_str(), s.second.c_str()); // an empty label is never shown
			it = g_loaded.emplace(tag, std::move(loaded)).first;
		}
		return it->second.get();
	}

	std::string Slug(const wchar_t* english)
	{
		std::string s;
		bool gap = false;
		for (const wchar_t* p = english; *p && s.size() < 60; ++p)
		{
			const wchar_t c = *p >= L'A' && *p <= L'Z' ? static_cast<wchar_t>(*p + 32) : *p;
			if ((c >= L'a' && c <= L'z') || (c >= L'0' && c <= L'9')) { if (gap && !s.empty()) s += '_'; s += static_cast<char>(c); gap = false; }
			else gap = true;
		}
		const size_t n = wcslen(english);
		if (n > 3 && wcscmp(english + n - 3, L"...") == 0) s += "_dots"; // "Save As" and "Save As..." are two texts
		return s;
	}

	void SetReporter(Reporter reporter) { g_reporter = reporter; }

	bool ParsePack(const std::string& bytes, Pack& pack, std::wstring& error)
	{
		error.clear();
		pack = Pack();
		if (bytes.size() > MAX_FILE) { error = L"The language file is too large."; return false; }
		const std::string body = bytes.compare(0, 3, "\xEF\xBB\xBF") == 0 ? bytes.substr(3) : bytes;
		Reader r(body, error);
		std::set<std::wstring> members;
		int schema = 0;
		if (!r.Expect('{')) return false;
		do
		{
			std::wstring name, text;
			if (!r.String(name, MAX_KEY) || !r.Expect(':')) return false;
			if (!members.insert(name).second) return r.Fail(L"A member is there twice");
			if (name == L"schemaVersion") { if (!r.Integer(schema)) return false; }
			else if (name == L"locale")
			{
				if (!r.String(text, 20) || !ValidKey(text, pack.locale)) return r.Fail(L"The locale is not valid");
			}
			else if (name == L"nativeName") { if (!r.String(pack.nativeName, 100)) return false; }
			else if (name == L"notes") { if (!r.String(text, MAX_TEXT)) return false; } // for translators
			else if (name == L"strings")
			{
				if (!r.Expect('{')) return false;
				if (r.Take('}')) continue;
				do
				{
					std::string key;
					if (!r.String(name, MAX_KEY)) return false;
					if (!ValidKey(name, key)) return r.Fail(L"A key is not valid");
					if (!r.Expect(':') || !r.String(text, MAX_TEXT)) return false;
					if (!pack.strings.emplace(key, text).second) return r.Fail(L"A key is there twice");
					if (pack.strings.size() > MAX_KEYS) return r.Fail(L"There are too many keys");
				} while (r.Take(','));
				if (!r.Expect('}')) return false;
			}
			else return r.Fail(L"There is an unknown member");
		} while (r.Take(','));
		if (!r.Expect('}') || !r.AtEnd()) return r.Fail(L"The language file is not valid JSON");
		if (schema != 1) { error = L"The language file has another schema version."; return false; }
		if (pack.locale.empty() || pack.strings.empty()) { error = L"The language file has no locale or no texts."; return false; }
		return true;
	}

	bool SetLanguage(const std::string& tag, std::wstring* problem)
	{
		std::wstring error;
		if (tag == "en-US" || tag.empty()) { g_current = nullptr; return true; }
		// only the listed names reach the file system
		if (!FindLanguage(tag)) { if (problem) *problem = L"The language is not supported."; g_current = nullptr; return false; }
		std::lock_guard<std::mutex> lock(g_mutex);
		const Loaded* loaded = Load(tag, error);
		if (!loaded)
		{
			if (problem) *problem = error;
			g_current = nullptr;
			return false;
		}
		g_current = loaded;
		return true;
	}

	const char* CurrentLanguage()
	{
		const Loaded* p = g_current.load();
		return p ? p->pack.locale.c_str() : "en-US";
	}

	const wchar_t* T(const char* key, const wchar_t* english)
	{
		const Loaded* p = g_current.load(std::memory_order_acquire);
		if (!p) return english;
		const auto it = p->index.find(key);
		if (it != p->index.end()) return it->second;
		Report(key, L" is missing.");
		return english;
	}

	const wchar_t* Lookup(const char* tag, const char* key)
	{
		std::lock_guard<std::mutex> lock(g_mutex);
		const auto p = g_loaded.find(tag);
		if (p == g_loaded.end()) return nullptr;
		const auto it = p->second->index.find(key);
		return it == p->second->index.end() ? nullptr : it->second;
	}

	std::unordered_map<std::wstring, const wchar_t*> Changes(const std::string& oldTag)
	{
		std::unordered_map<std::wstring, const wchar_t*> changes;
		std::lock_guard<std::mutex> lock(g_mutex);
		std::wstring error;
		const Loaded* from = Load(oldTag, error);                          // English: the list of the built-in texts
		const Loaded* to = g_current.load();
		const Loaded* english = to ? to : Load("en-US", error);
		if (!from || !english) return changes;
		std::map<std::wstring, std::map<std::wstring, std::pair<int, const wchar_t*>>> votes;
		for (const auto& s : from->pack.strings)
		{
			const auto it = english->index.find(s.first.c_str());
			if (it == english->index.end() || s.second.empty() || s.second == it->second) continue;
			auto& vote = votes[s.second][it->second];
			++vote.first;
			vote.second = it->second;
		}
		for (const auto& v : votes)
		{
			const std::pair<int, const wchar_t*>* best = nullptr;
			for (const auto& t : v.second) if (!best || t.second.first > best->first) best = &t.second;
			changes.emplace(v.first, best->second);
		}
		return changes;
	}

	std::wstring Decimal(double v, int digits)
	{
		wchar_t plain[64], shown[96];
		swprintf_s(plain, L"%.*f", (std::min)((std::max)(digits, 0), 9), v);
		wchar_t decimal[8] = L".", group[8] = L",";
		::GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_SDECIMAL, decimal, _countof(decimal));
		::GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_STHOUSAND, group, _countof(group));
		NUMBERFMTW f = { static_cast<UINT>(digits), 1, 3, decimal, group, 1 };
		return ::GetNumberFormatEx(LOCALE_NAME_USER_DEFAULT, 0, plain, &f, shown, _countof(shown)) ? shown : plain;
	}

	// Unicode CLDR plural rules for whole numbers
	size_t PluralIndex(const std::string& tag, long long n)
	{
		const std::string language = tag.substr(0, 2);
		if (n < 0) n = -n;
		if (language == "vi" || language == "zh" || language == "ja" || language == "ko") return 0;
		if (language == "fr") return n <= 1 ? 0 : 1;
		if (language == "ru")
		{
			const long long d = n % 10, h = n % 100;
			if (d == 1 && h != 11) return 0;
			return d >= 2 && d <= 4 && (h < 12 || h > 14) ? 1 : 2;
		}
		return n == 1 ? 0 : 1;
	}

	std::wstring Format(const wchar_t* text, const Arg* args, size_t count, const char* tag)
	{
		std::wstring out, name;
		std::vector<std::wstring> forms;
		const size_t length = wcslen(text);
		for (size_t i = 0; i < length;)
		{
			size_t end = 0;
			if (text[i] != L'{' || !Token(text, length, i, end, name, forms)) { out += text[i++]; continue; }
			const Arg* arg = nullptr;
			const size_t n = iswdigit(name[0]) ? static_cast<size_t>(_wtoi(name.c_str())) : 0;
			if (n >= 1 && n <= count) arg = &args[n - 1];
			else for (size_t k = 0; k < count; ++k) if (!args[k].name.empty() && args[k].name == name) { arg = &args[k]; break; }
			if (!arg) out.append(text + i, end - i); // shown as it is: never an empty place
			else if (forms.empty()) out += arg->value;
			else
			{
				const long long number = arg->hasNumber ? arg->number : _wtoi64(arg->value.c_str());
				out += forms[(std::min)(PluralIndex(tag ? tag : CurrentLanguage(), number), forms.size() - 1)];
			}
			i = end;
		}
		return out;
	}

	std::wstring Placeholders(const wchar_t* text)
	{
		std::set<std::wstring> names;
		std::wstring name, out;
		std::vector<std::wstring> forms;
		const size_t length = wcslen(text);
		for (size_t i = 0; i < length;)
		{
			size_t end = 0;
			// the plural form alone is not required: a language without plurals can write it as plain text
			if (text[i] == L'{' && Token(text, length, i, end, name, forms)) { if (forms.empty()) names.insert(name); i = end; }
			else ++i;
		}
		for (const std::wstring& n : names) out += n + L" ";
		return out;
	}

	std::string Utf8(const std::wstring& s)
	{
		const int n = ::WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
		std::string r(static_cast<size_t>(n), '\0');
		if (n > 0) ::WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &r[0], n, nullptr, nullptr);
		return r;
	}

	std::wstring Wide(const std::string& s)
	{
		const int n = ::MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
		std::wstring r(static_cast<size_t>(n), L'\0');
		if (n > 0) ::MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &r[0], n);
		return r;
	}

	std::wstring FormatKey(const char* key, const wchar_t* english, const Arg* args, size_t count)
	{
		const wchar_t* text = T(key, english);
		if (text != english && Placeholders(text) != Placeholders(english))
		{
			Report(key, L" has other placeholders than the English text.");
			return Format(english, args, count, "en-US");
		}
		return Format(text, args, count, text == english ? "en-US" : nullptr);
	}
}
