/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// Text helpers of Prompt Studio. The core (Core, Export, Storage) keeps every text as UTF-8 and has no MFC and no window
// in it: tests/promptstudio builds it alone.

#include <cstdint>
#include <string>
#include <vector>

namespace Prompt
{
	std::wstring Widen(const std::string& utf8);
	std::string Narrow(const std::wstring& s);
	bool IsValidUtf8(const std::string& s);

	std::string Trim(const std::string& s);
	std::string Lower(const std::string& s);                 // ASCII letters only
	std::string ToLf(const std::string& s);                  // CR LF and CR become LF
	std::string ToCrLf(const std::string& s);
	std::vector<std::string> Split(const std::string& s, char separator);
	std::vector<std::string> Lines(const std::string& s);    // without line ends; "a\n" is one line
	std::string Join(const std::vector<std::string>& v, const std::string& separator);
	void ReplaceAll(std::string& s, const std::string& from, const std::string& to);
	bool IsName(const std::string& s);                       // an identifier of a field or a variable: letters, digits, _ - .
	std::string MakeName(const std::string& title);          // "Target audience" -> "target_audience"
	uint64_t Hash(const std::string& s);                     // FNV-1a
	std::string Number(double d);                            // "3", "2.5"
	uint32_t NextCodePoint(const std::string& s, size_t& i); // i moves past it
	size_t CountCharacters(const std::string& utf8);
	size_t CountWords(const std::string& utf8);
	std::string Today();                                     // 2026-12-16
	bool IsDate(const std::string& s);                       // a real date in this form

	// for searching without regard to case, in any language
	std::wstring Fold(const std::string& utf8);

	// the whole file; false with a message. maxBytes 0: no limit
	bool ReadFileBytes(const std::wstring& path, std::string& bytes, std::string& error, uint64_t maxBytes = 0);
}
