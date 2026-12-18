/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// The one localization system of VinaText (doc/dev/localization.md). No MFC: the crash reporter and the tests build
// this file too.
//
//   Loc::T("archive.read_only", L"Read-only")                    the text of a key; the English text is built in
//   Loc::F("archive.files", L"{1} {1|file|files} in {2}", n, s)  a whole sentence with values (CString)
//   Loc::W(...)                                                  the same as std::wstring
//
// The English text in the code is the source of truth and the fallback. tools/localization/extract_strings.py collects
// every key into Packages/localization/en-US.json; the other languages are files next to it, with the same keys.
// Placeholders: {1}, {2}, ... or {name}; "{1|file|files}" chooses the plural form by the number of argument 1. A
// language has as many forms as its grammar needs (Russian: one|few|many; Vietnamese, Chinese, Japanese, Korean: one form).
// A translation whose placeholders differ from the English text is never used.

#include <initializer_list>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace Loc
{
	struct Language { const char* tag; const wchar_t* nativeName; const char* english; };
	const std::vector<Language>& Languages();              // en-US first
	const Language* FindLanguage(const std::string& tag);  // "de-DE"; null: not supported

	// folder: ...\Packages\localization. An unusable file leaves the language at English and says why.
	void SetFolder(const std::wstring& folder);
	bool SetLanguage(const std::string& tag, std::wstring* problem = nullptr);
	const char* CurrentLanguage();                         // "en-US" when the language could not be loaded

	// the pointer stays valid until the program ends, also after the language changes. Any thread.
	const wchar_t* T(const char* key, const wchar_t* english);
	const wchar_t* Lookup(const char* tag, const char* key); // a loaded language; null: not there
	// the texts of another language -> the texts of the current one (windows that are open when the language changes).
	// A text that has several translations is there with the most common one. The pointers stay valid.
	std::unordered_map<std::wstring, const wchar_t*> Changes(const std::string& oldTag);

	std::string Slug(const wchar_t* english);              // "Recent files" -> "recent_files": keys of tables

	struct Arg
	{
		std::wstring name, value;
		long long number = 0;
		bool hasNumber = false;
		Arg(const wchar_t* v) : value(v ? v : L"") {}
		Arg(const std::wstring& v) : value(v) {}
		Arg(wchar_t v) : value(1, v) {}
		Arg(int v) { Number(v); }
		Arg(long v) { Number(v); }
		Arg(long long v) { Number(v); }
		Arg(unsigned v) { Number(v); }
		Arg(unsigned long v) { Number(v); }
		Arg(unsigned long long v) { Number(static_cast<long long>(v)); }
		// a number shown in its own way ("12,345"): the number only chooses the plural form
		Arg(long long n, const std::wstring& shown) : value(shown), number(n), hasNumber(true) {}
		Arg(const wchar_t* argName, const std::wstring& v, bool bNumber, long long n) : name(argName), value(v), number(n), hasNumber(bNumber) {}
	private:
		void Number(long long n) { number = n; hasNumber = true; value = std::to_wstring(n); }
	};
	std::wstring Decimal(double v, int digits);            // in the regional format of Windows

	std::wstring Format(const wchar_t* text, const Arg* args, size_t count, const char* tag = nullptr);
	std::wstring FormatKey(const char* key, const wchar_t* english, const Arg* args, size_t count);
	// the placeholders of a text, sorted, without the plural forms: equal in every language
	std::wstring Placeholders(const wchar_t* text);
	size_t PluralIndex(const std::string& tag, long long n);

	template <typename... A> std::wstring W(const char* key, const wchar_t* english, const A&... a)
	{
		const Arg args[] = { Arg(a)..., Arg(L"") };
		return FormatKey(key, english, args, sizeof...(A));
	}

	// the same for code that keeps its texts as UTF-8 (Prompt Studio): the parameters are UTF-8 too
	std::string Utf8(const std::wstring& s);
	std::wstring Wide(const std::string& s);
	inline Arg NarrowArg(const std::string& v) { return Arg(Wide(v)); }
	inline Arg NarrowArg(const char* v) { return Arg(Wide(v)); }
	inline Arg NarrowArg(int v) { return Arg(v); }
	inline Arg NarrowArg(size_t v) { return Arg(static_cast<unsigned long long>(v)); }
	inline Arg NarrowArg(const Arg& v) { return v; }
	template <typename... A> std::string U(const char* key, const wchar_t* english, const A&... a)
	{
		const Arg args[] = { NarrowArg(a)..., Arg(L"") };
		return Utf8(FormatKey(key, english, args, sizeof...(A)));
	}

#ifdef __ATLSTR_H__
	// a CString that also goes where a std::wstring is expected
	struct Text : public CString
	{
		Text(const std::wstring& s) : CString(s.c_str()) {}
		const wchar_t* c_str() const { return GetString(); }
		operator std::wstring() const { return std::wstring(GetString()); }
	};
	template <typename T> inline Arg MakeArg(const T& v) { return Arg(v); }
	inline Arg MakeArg(const CString& v) { return Arg(v.GetString()); }
	inline Arg MakeArg(const Text& v) { return Arg(v.GetString()); }
	template <typename... A> Text F(const char* key, const wchar_t* english, const A&... a)
	{
		const Arg args[] = { MakeArg(a)..., Arg(L"") };
		return Text(FormatKey(key, english, args, sizeof...(A)));
	}
#endif

	// a text of a table that is built once: the key and the English text; the text of the current language when it is read
	struct Item
	{
		const char* key;
		const wchar_t* english;
		operator const wchar_t*() const { return T(key, english); }
		const wchar_t* Get() const { return T(key, english); }
	};

	// language files (untrusted data): strict JSON, sizes limited, UTF-8 checked, no double keys, no unknown members
	struct Pack
	{
		std::string locale;
		std::wstring nativeName;
		std::map<std::string, std::wstring> strings;
	};
	bool ParsePack(const std::string& bytes, Pack& pack, std::wstring& error);

	// developer diagnostics: keys a language does not have (each reported once) or whose placeholders are wrong
	using Reporter = void(*)(const std::wstring& message);
	void SetReporter(Reporter reporter);
}
