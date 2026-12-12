/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// spellcheck.exe: reads one word per line (UTF-8) on stdin, writes "word<TAB>suggestion" for each word the Windows
// spell checker (en-US, local dictionaries; nothing leaves the computer) does not accept.
// Build: cl /nologo /EHsc /O2 spellcheck.cpp ole32.lib   (used by check_messages.py)
#include <windows.h>
#include <spellcheck.h>
#include <cstdio>
#include <iostream>
#include <string>

static std::wstring Widen(const std::string& s)
{
	const int n = ::MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
	std::wstring w(n, L'\0');
	if (n > 0) ::MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), &w[0], n);
	return w;
}

static std::string Narrow(const wchar_t* w)
{
	const int n = ::WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
	std::string s(n > 0 ? n - 1 : 0, '\0');
	if (n > 1) ::WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
	return s;
}

int main()
{
	if (FAILED(::CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return 2;
	ISpellCheckerFactory* factory = nullptr;
	ISpellChecker* checker = nullptr;
	BOOL supported = FALSE;
	if (FAILED(::CoCreateInstance(__uuidof(SpellCheckerFactory), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)))
		|| FAILED(factory->IsSupported(L"en-US", &supported)) || !supported || FAILED(factory->CreateSpellChecker(L"en-US", &checker)))
	{
		std::fprintf(stderr, "the en-US spell checker is not available\n");
		return 2;
	}
	std::string line;
	while (std::getline(std::cin, line))
	{
		if (!line.empty() && line.back() == '\r') line.pop_back();
		if (line.empty()) continue;
		const std::wstring word = Widen(line);
		IEnumSpellingError* errors = nullptr;
		if (FAILED(checker->Check(word.c_str(), &errors)) || !errors) continue;
		ISpellingError* error = nullptr;
		if (errors->Next(&error) == S_OK && error)
		{
			std::string suggestion;
			IEnumString* suggestions = nullptr;
			if (SUCCEEDED(checker->Suggest(word.c_str(), &suggestions)) && suggestions)
			{
				LPOLESTR s = nullptr;
				if (suggestions->Next(1, &s, nullptr) == S_OK && s) { suggestion = Narrow(s); ::CoTaskMemFree(s); }
				suggestions->Release();
			}
			std::cout << line << '\t' << suggestion << '\n';
			error->Release();
		}
		errors->Release();
	}
	checker->Release();
	factory->Release();
	::CoUninitialize();
	return 0;
}
