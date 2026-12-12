/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "Log.h"
#include "SpellChecker.h"
#include "Editor.h"
#include "AppUtil.h"
#include "SyntaxEngine.h"

std::set<std::wstring> CSpellChecker::s_Ignored;
unsigned CSpellChecker::s_nGeneration = 1;

namespace
{
	const Sci_Position MAX_CHECK_BYTES = 256 * 1024; // lines on screen: more is never needed

	CComPtr<ISpellCheckerFactory> CreateFactory()
	{
		CComPtr<ISpellCheckerFactory> pFactory;
		if (FAILED(pFactory.CoCreateInstance(__uuidof(SpellCheckerFactory), nullptr, CLSCTX_INPROC_SERVER))) return nullptr;
		return pFactory;
	}

	std::vector<std::wstring> SupportedTags(ISpellCheckerFactory* pFactory)
	{
		std::vector<std::wstring> tags;
		CComPtr<IEnumString> pEnum;
		if (!pFactory || FAILED(pFactory->get_SupportedLanguages(&pEnum)) || !pEnum) return tags;
		LPOLESTR s = nullptr;
		while (pEnum->Next(1, &s, nullptr) == S_OK)
		{
			tags.push_back(s);
			CoTaskMemFree(s);
		}
		return tags;
	}

	bool Supported(ISpellCheckerFactory* pFactory, const std::wstring& tag)
	{
		BOOL b = FALSE;
		return !tag.empty() && SUCCEEDED(pFactory->IsSupported(tag.c_str(), &b)) && b;
	}

	bool IsLetter(wchar_t c) { return c != 0 && ::IsCharAlphaW(c); }
	bool IsApostrophe(wchar_t c) { return c == L'\'' || c == 0x2019; }

	std::wstring Lower(std::wstring s)
	{
		if (!s.empty()) ::CharLowerBuffW(&s[0], static_cast<DWORD>(s.size()));
		return s;
	}

	// text documents: every word is checked; in code only comments and strings are checked
	bool IsProseLexer(const std::string& lexer)
	{
		static const std::set<std::string> prose = { "", "null", "text", "markdown", "txt2tags", "asciidoc", "latex", "tex", "props" };
		return prose.count(lexer) != 0;
	}
}

CSpellChecker::~CSpellChecker()
{
	Finalize();
}

BOOL CSpellChecker::Initialize(CEditorCtrl* pEditorCtrl, const std::wstring& language, const LangKeywordDataset& keywords)
{
	Finalize();
	if (!pEditorCtrl) return FALSE;
	m_pEditorCtrl = pEditorCtrl;
	SetKeywords(keywords);
	m_pFactory = CreateFactory();
	if (!m_pFactory)
	{
		Log::Write(Log::Level::Error, Log::Component::Editor, _T("The Windows spell checker is not available."));
		return FALSE;
	}
	// the language asked for, else the Windows display language, else English, else any installed language
	std::vector<std::wstring> candidates = { language };
	wchar_t szLocale[LOCALE_NAME_MAX_LENGTH] = {};
	if (::GetUserDefaultLocaleName(szLocale, LOCALE_NAME_MAX_LENGTH)) candidates.push_back(szLocale);
	candidates.push_back(L"en-US");
	for (const auto& tag : SupportedTags(m_pFactory)) candidates.push_back(tag);
	for (const auto& tag : candidates)
	{
		if (!Supported(m_pFactory, tag)) continue;
		if (FAILED(m_pFactory->CreateSpellChecker(tag.c_str(), &m_pSpellChecker)) || !m_pSpellChecker) continue;
		m_strLanguage = tag;
		if (_wcsicmp(tag.c_str(), language.c_str()) != 0)
		{
			Log::Writef(Log::Level::Warning, Log::Component::Editor, _T("The spelling language %s is not installed in Windows. %s is used instead."),
				language.c_str(), tag.c_str());
		}
		return TRUE;
	}
	Log::Write(Log::Level::Error, Log::Component::Editor, _T("Windows has no spell checking language installed."));
	Finalize();
	return FALSE;
}

void CSpellChecker::Finalize()
{
	m_pSpellChecker.Release(); // the checker before its factory
	m_pFactory.Release();
	m_Cache.clear();
	m_strLanguage.clear();
	m_strStyleLexer.clear();
}

void CSpellChecker::SetKeywords(const LangKeywordDataset& keywords)
{
	m_Keywords.clear();
	for (const auto& k : keywords)
		if (!k.IsEmpty()) m_Keywords.insert(Lower(std::wstring(k)));
}

std::vector<std::pair<std::wstring, std::wstring>> CSpellChecker::InstalledLanguages()
{
	std::vector<std::pair<std::wstring, std::wstring>> out;
	CComPtr<ISpellCheckerFactory> pFactory = CreateFactory();
	for (const auto& tag : SupportedTags(pFactory))
	{
		wchar_t szName[256] = {};
		if (!::GetLocaleInfoEx(tag.c_str(), LOCALE_SLOCALIZEDDISPLAYNAME, szName, 256)) wcscpy_s(szName, tag.c_str());
		out.push_back({ tag, std::wstring(szName) + L" (" + tag + L")" });
	}
	return out;
}

// which styles of the current lexer hold text to check
void CSpellChecker::LoadStyleRules()
{
	char szLexer[128] = {};
	if (m_pEditorCtrl->DoCommand(SCI_GETLEXERLANGUAGE) < static_cast<sptr_t>(sizeof(szLexer)))
		m_pEditorCtrl->DoCommand(SCI_GETLEXERLANGUAGE, 0, reinterpret_cast<sptr_t>(szLexer));
	const std::string lexer = szLexer;
	if (lexer == m_strStyleLexer && !lexer.empty()) return;
	m_strStyleLexer = lexer.empty() ? "null" : lexer;
	m_bCodeLexer = !IsProseLexer(lexer);
	for (int& r : m_StyleRule) r = m_bCodeLexer ? 2 : 1;
	if (!m_bCodeLexer) return;
	const Syntax::LexerInfo& info = SyntaxEngineMgr.GetLexerInfo(lexer);
	if (info.styles.empty())
	{
		for (int& r : m_StyleRule) r = 1; // unknown styles: every word, code-like words are still skipped
		return;
	}
	for (const auto& s : info.styles)
	{
		if (s.id < 0 || s.id > 255) continue;
		const std::string& c = s.category;
		const bool bComment = c.compare(0, 7, "comment") == 0 && c != "comment.doc.tag";
		const bool bString = c == "string" || c == "string.interpolated";
		const bool bMarkupText = (lexer == "hypertext" || lexer == "xml") && s.id == 0; // text between the tags
		m_StyleRule[s.id] = (bComment || bString || bMarkupText) ? 1 : 2;
	}
}

bool CSpellChecker::ShouldCheckStyle(int style)
{
	return m_StyleRule[style & 0xFF] == 1;
}

// words of the text: letters with inner apostrophes (don't, l'eau). Positions are in bytes of the document.
std::vector<CSpellChecker::Word> CSpellChecker::SplitWords(const std::string& text, Sci_Position offset) const
{
	std::vector<Word> words;
	const UINT cp = static_cast<UINT>(m_pEditorCtrl->DoCommand(SCI_GETCODEPAGE));
	// one entry per character: its first byte and its UTF-16 text
	struct Ch { size_t byte; wchar_t c; };
	std::vector<Ch> chars;
	chars.reserve(text.size());
	for (size_t i = 0; i < text.size();)
	{
		const unsigned char b = static_cast<unsigned char>(text[i]);
		size_t n = 1;
		if (cp == CP_UTF8) n = b < 0x80 ? 1 : (b >> 5) == 0x6 ? 2 : (b >> 4) == 0xE ? 3 : (b >> 3) == 0x1E ? 4 : 1;
		else if (cp != 0 && ::IsDBCSLeadByteEx(cp, b)) n = 2;
		if (i + n > text.size()) n = 1;
		wchar_t w[2] = {};
		const int nw = ::MultiByteToWideChar(cp ? cp : CP_ACP, 0, text.data() + i, static_cast<int>(n), w, 2);
		chars.push_back({ i, nw == 1 ? w[0] : wchar_t(0) }); // characters outside the BMP end a word
		i += n;
	}
	chars.push_back({ text.size(), 0 });
	size_t k = 0;
	while (k + 1 < chars.size())
	{
		const wchar_t c = chars[k].c;
		if (!(IsLetter(c) || iswdigit(c) || c == L'_'))
		{
			++k;
			continue;
		}
		const size_t first = k;
		while (k + 1 < chars.size())
		{
			const wchar_t d = chars[k].c;
			if (IsLetter(d) || iswdigit(d) || d == L'_') { ++k; continue; }
			if (IsApostrophe(d) && k > first && IsLetter(chars[k - 1].c) && IsLetter(chars[k + 1].c)) { ++k; continue; }
			break;
		}
		Word w;
		w.start = offset + static_cast<Sci_Position>(chars[first].byte);
		w.end = offset + static_cast<Sci_Position>(chars[k].byte);
		for (size_t j = first; j < k; ++j) w.text += chars[j].c;
		words.push_back(std::move(w));
	}
	return words;
}

bool CSpellChecker::IsMisspelled(const std::wstring& word)
{
	if (m_nCacheGeneration != s_nGeneration)
	{
		m_Cache.clear();
		m_nCacheGeneration = s_nGeneration;
	}
	if (s_Ignored.count(Lower(word))) return false;
	const auto it = m_Cache.find(word);
	if (it != m_Cache.end()) return it->second;
	bool bMisspelled = false;
	CComPtr<IEnumSpellingError> pErrors;
	if (SUCCEEDED(m_pSpellChecker->Check(word.c_str(), &pErrors)) && pErrors)
	{
		CComPtr<ISpellingError> pError;
		while (!bMisspelled && pErrors->Next(&pError) == S_OK && pError)
		{
			CORRECTIVE_ACTION action = CORRECTIVE_ACTION_NONE;
			if (SUCCEEDED(pError->get_CorrectiveAction(&action)) && action != CORRECTIVE_ACTION_NONE) bMisspelled = true;
			pError.Release();
		}
	}
	if (m_Cache.size() > 20000) m_Cache.clear();
	m_Cache[word] = bMisspelled;
	return bMisspelled;
}

void CSpellChecker::CheckVisibleText()
{
	if (!m_pEditorCtrl || !m_pSpellChecker || !::IsWindow(m_pEditorCtrl->GetSafeHwnd())) return;
	CEditorCtrl& ed = *m_pEditorCtrl;
	LoadStyleRules();
	// the document lines on screen (word wrap and folding included), one more line on each side
	const sptr_t firstVisible = ed.DoCommand(SCI_GETFIRSTVISIBLELINE);
	const sptr_t lineCount = ed.DoCommand(SCI_GETLINECOUNT);
	sptr_t firstLine = ed.DoCommand(SCI_DOCLINEFROMVISIBLE, firstVisible);
	sptr_t lastLine = ed.DoCommand(SCI_DOCLINEFROMVISIBLE, firstVisible + ed.DoCommand(SCI_LINESONSCREEN));
	firstLine = (std::max<sptr_t>)(0, firstLine - 1);
	lastLine = (std::min<sptr_t>)(lineCount - 1, lastLine + 1);
	const Sci_Position start = ed.DoCommand(SCI_POSITIONFROMLINE, firstLine);
	Sci_Position end = ed.DoCommand(SCI_GETLINEENDPOSITION, lastLine);
	if (end - start > MAX_CHECK_BYTES) end = start + MAX_CHECK_BYTES;
	if (end <= start)
	{
		ed.DoCommand(SCI_SETINDICATORCURRENT, INDIC_SPELL_CHECKER);
		ed.DoCommand(SCI_INDICATORCLEARRANGE, start, end - start);
		return;
	}
	ed.DoCommand(SCI_COLOURISE, start, end); // the styles of the range must be known

	std::string text(static_cast<size_t>(end - start), '\0');
	Sci_TextRange tr{};
	tr.chrg.cpMin = static_cast<Sci_PositionCR>(start);
	tr.chrg.cpMax = static_cast<Sci_PositionCR>(end);
	std::vector<char> buffer(text.size() + 1);
	tr.lpstrText = buffer.data();
	ed.DoCommand(SCI_GETTEXTRANGE, 0, reinterpret_cast<sptr_t>(&tr));
	text.assign(buffer.data(), text.size());

	ed.DoCommand(SCI_SETINDICATORCURRENT, INDIC_SPELL_CHECKER);
	ed.DoCommand(SCI_INDICATORCLEARRANGE, start, end - start);
	auto byteAt = [&](Sci_Position pos) -> char { return (pos >= start && pos < end) ? text[static_cast<size_t>(pos - start)] : '\0'; };
	for (const Word& w : SplitWords(text, start))
	{
		const std::wstring& s = w.text;
		if (s.size() < 2) continue;
		// names, numbers and codes: words with digits or '_', camelCase, ALL CAPS
		if (std::any_of(s.begin(), s.end(), [](wchar_t c) { return iswdigit(c) || c == L'_'; })) continue;
		if (std::any_of(s.begin() + 1, s.end(), [](wchar_t c) { return ::IsCharUpperW(c); })) continue;
		// paths, addresses and file names: a/b, a\b, a@b, file.txt, #tag, $var
		const char before = byteAt(w.start - 1), after = byteAt(w.end), after2 = byteAt(w.end + 1);
		if (strchr("/\\@#$%&.", before) && before) continue;
		if ((strchr("/\\@", after) && after) || (after == '.' && isalnum(static_cast<unsigned char>(after2)))) continue;
		if (ed.DoCommand(SCI_INDICATORVALUEAT, INDIC_URL_HOTSPOT, w.start)) continue;
		if (!ShouldCheckStyle(static_cast<int>(ed.DoCommand(SCI_GETSTYLEAT, w.start)))) continue;
		if (m_bCodeLexer && m_Keywords.count(Lower(s))) continue;
		if (!IsMisspelled(s)) continue;
		// each fill: a fill notifies the view, whose link detection makes another indicator current
		ed.DoCommand(SCI_SETINDICATORCURRENT, INDIC_SPELL_CHECKER);
		ed.DoCommand(SCI_SETINDICATORVALUE, 1);
		ed.DoCommand(SCI_INDICATORFILLRANGE, w.start, w.end - w.start);
	}
}

BOOL CSpellChecker::GetMisspelledWordAt(Sci_Position pos, Sci_Position& start, Sci_Position& end, CString& word) const
{
	if (!m_pEditorCtrl || !m_pSpellChecker) return FALSE;
	CEditorCtrl& ed = *m_pEditorCtrl;
	// the caret may be just after the word
	if (!ed.DoCommand(SCI_INDICATORVALUEAT, INDIC_SPELL_CHECKER, pos))
	{
		if (pos == 0 || !ed.DoCommand(SCI_INDICATORVALUEAT, INDIC_SPELL_CHECKER, pos - 1)) return FALSE;
		--pos;
	}
	start = ed.DoCommand(SCI_INDICATORSTART, INDIC_SPELL_CHECKER, pos);
	end = ed.DoCommand(SCI_INDICATOREND, INDIC_SPELL_CHECKER, pos);
	if (end <= start) return FALSE;
	ed.GetTextRange(word, static_cast<size_t>(start), static_cast<size_t>(end));
	return !word.IsEmpty();
}

std::vector<CString> CSpellChecker::GetSuggestions(const CString& word, size_t nMax) const
{
	std::vector<CString> out;
	if (!m_pSpellChecker || word.IsEmpty()) return out;
	CComPtr<IEnumString> pEnum;
	const HRESULT hr = m_pSpellChecker->Suggest(word, &pEnum);
	if (FAILED(hr) || !pEnum)
	{
		if (FAILED(hr)) Log::Writef(Log::Level::Error, Log::Component::Editor, _T("The spell checker found no suggestions for \"%s\"."), static_cast<LPCTSTR>(word));
		return out;
	}
	LPOLESTR s = nullptr;
	while ((nMax == 0 || out.size() < nMax) && pEnum->Next(1, &s, nullptr) == S_OK)
	{
		out.push_back(s);
		CoTaskMemFree(s);
	}
	return out;
}

void CSpellChecker::AddToDictionary(const CString& word)
{
	if (!m_pSpellChecker || word.IsEmpty()) return;
	if (SUCCEEDED(m_pSpellChecker->Add(word)))
		Log::Writef(Log::Level::Info, Log::Component::Editor, _T("Added \"%s\" to the dictionary."), static_cast<LPCTSTR>(word));
	++s_nGeneration;
}

void CSpellChecker::IgnoreAll(const CString& word)
{
	if (word.IsEmpty()) return;
	s_Ignored.insert(Lower(std::wstring(word)));
	++s_nGeneration;
}
