/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// Spell checking of a text editor with the Windows spell checker (ISpellChecker).
// Only the lines on screen are checked (again after each edit or scroll). In code, only comments and strings are checked.

#include <spellcheck.h>
#include <scintilla/Scintilla.h>
#include <atlbase.h>
#include <set>
#include <unordered_map>
#include <unordered_set>

class CEditorCtrl;

class CSpellChecker
{
public:
	CSpellChecker() = default;
	~CSpellChecker();
	CSpellChecker(const CSpellChecker&) = delete;
	CSpellChecker& operator=(const CSpellChecker&) = delete;

	typedef std::vector<CString> LangKeywordDataset;

	// starts the checker for the language (a language tag such as "en-US"). When that language is not installed, the
	// Windows display language is used, then English, then the first installed language. Returns FALSE when Windows
	// has no spell checker for any language.
	BOOL Initialize(CEditorCtrl* pEditorCtrl, const std::wstring& language, const LangKeywordDataset& keywords);
	void Finalize();
	BOOL IsReady() const { return m_pSpellChecker != nullptr; }
	const std::wstring& Language() const { return m_strLanguage; }
	void SetKeywords(const LangKeywordDataset& keywords);

	// marks the misspelled words of the lines on screen
	void CheckVisibleText();
	// the misspelled word at a position (marked by CheckVisibleText)
	BOOL GetMisspelledWordAt(Sci_Position pos, Sci_Position& start, Sci_Position& end, CString& word) const;
	std::vector<CString> GetSuggestions(const CString& word, size_t nMax = 0) const;
	void AddToDictionary(const CString& word);  // the user dictionary of Windows (all programs)
	void IgnoreAll(const CString& word);        // until VinaText is closed, in every file

	// language tag and display name of each language installed in Windows
	static std::vector<std::pair<std::wstring, std::wstring>> InstalledLanguages();

private:
	struct Word { Sci_Position start, end; std::wstring text; };
	bool IsMisspelled(const std::wstring& word);
	bool ShouldCheckStyle(int style);
	void LoadStyleRules();
	std::vector<Word> SplitWords(const std::string& text, Sci_Position offset) const;

	CEditorCtrl*                    m_pEditorCtrl = nullptr;
	CComPtr<ISpellCheckerFactory>   m_pFactory;
	CComPtr<ISpellChecker>          m_pSpellChecker;
	std::wstring                    m_strLanguage;
	std::unordered_set<std::wstring> m_Keywords;          // lower case
	std::unordered_map<std::wstring, bool> m_Cache;       // word -> misspelled
	unsigned                        m_nCacheGeneration = 0;
	std::string                     m_strStyleLexer;      // lexer of m_StyleRule
	int                             m_StyleRule[256] = {}; // 0 unknown, 1 check, 2 skip
	bool                            m_bCodeLexer = false;

	static std::set<std::wstring>   s_Ignored;            // Ignore All
	static unsigned                 s_nGeneration;        // changes when a word is added or ignored
};
