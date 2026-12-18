/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// The one definition of every application setting: identifier (the key of the settings file), type, default, range,
// choices, category and texts. Loading, saving, resetting, validating, importing, searching and the Settings Center
// all use this table. No MFC and no user interface here: tests/settings builds this file alone.
// CAppSettings (AppSettings.cpp) connects each identifier to its variable.

#include <map>
#include <string>
#include <vector>

namespace Settings
{
	enum class Type { Bool, Int, Enum, Double, Color, ColorInt, Text, Folder, File, Font };

	enum Flags
	{
		Hidden = 1,    // kept in the settings file, not shown (no effect in this version)
		Runtime = 2,   // state the application writes itself: not shown, not exported, not reset
		Restart = 4,   // takes effect after a restart
		Slider = 8,
		Machine = 16,  // belongs to this computer: not exported
		Dynamic = 32,  // the choices are known at run time (themes)
	};

	struct Choice { std::wstring value, label; };

	struct Def
	{
		const char* id;
		Type type;
		const wchar_t* def;
		const wchar_t* category;
		const wchar_t* section;
		const wchar_t* name;
		const wchar_t* description;
		const wchar_t* keywords;
		double min, max;
		const wchar_t* choices;   // "value=label|value=label"
		int flags;
		double scale;             // shown number = stored number * scale (Double)
		const char* parent;       // Bool setting that must be on for this one to matter
		std::vector<Choice> Choices() const;      // with the labels of the current language
		// the texts of the current language (the members above are English: identifiers of the code and of the search)
		const wchar_t* Name() const;
		const wchar_t* Description() const;
		const wchar_t* Section() const;
		const wchar_t* CategoryName() const;
		bool Is(int flag) const { return (flags & flag) != 0; }
		bool Visible() const { return !Is(Hidden) && !Is(Runtime); }
	};

	struct Category
	{
		const wchar_t* name;
		const wchar_t* description;
		const char* icon;
		const wchar_t* Name() const;
		const wchar_t* Description() const;
	};
	const wchar_t* CategoryText(const std::wstring& name);   // English name -> current language
	const wchar_t* SectionText(const wchar_t* section);

	using Values = std::map<std::string, std::wstring>;

	extern const int FILE_VERSION;
	extern const char* const FILE_ROOT;      // root of the settings file
	extern const char* const EXPORT_ROOT;    // root of an exported file

	const std::vector<Def>& Schema();
	const Def* Find(const std::string& id);
	const std::vector<Category>& Categories();
	Values Defaults();

	// input (as typed or read) -> canonical text; false and a message when it is not valid
	bool Validate(const Def& def, const std::wstring& input, std::wstring& canonical, std::wstring& error);
	std::wstring DisplayValue(const Def& def, const std::wstring& value);   // for summaries
	bool ParseColor(const std::wstring& text, unsigned long& color);        // "RGB(r,g,b)" or a number (COLORREF)
	std::wstring FormatColor(Type type, unsigned long color);
	std::wstring ToShown(const Def& def, const std::wstring& stored);       // Double: stored -> shown number
	std::wstring FromShown(const Def& def, const std::wstring& shown);      // the reverse; bad text is returned unchanged

	struct Issue { std::string id; std::wstring text; };
	struct Document
	{
		Values values;                              // known settings found in the file, valid
		std::map<std::string, std::string> unknown; // settings of other versions, kept as they are (UTF-8)
		std::vector<Issue> issues;                  // known settings with an invalid value
		int version = 0;                            // 0: written before the settings were versioned
	};
	enum class ParseResult { Ok, Malformed, WrongFile, NewerVersion };
	ParseResult Parse(const std::string& text, Document& out, std::wstring& error, bool bImport = false);
	std::string Serialize(const Values& values, const std::map<std::string, std::string>& unknown, const char* root = FILE_ROOT);
	std::string SerializeExport(const Values& values);
	Values MergeWithDefaults(const Values& values);
	std::vector<std::string> Changed(const Values& from, const Values& to);

	// files: written to a temporary file and then swapped; the previous version is kept as <file>.bak
	bool ReadTextFile(const std::wstring& path, std::string& text, unsigned long& error);
	bool WriteTextFile(const std::wstring& path, const std::string& text, bool bKeepBackup, unsigned long& error);

	// every word of the query must appear in the text
	bool Matches(const std::wstring& query, const std::wstring& text);
	std::wstring SearchText(const Def& def);
}
