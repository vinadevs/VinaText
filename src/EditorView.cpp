/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "MenuUtils.h"
#include "Messages.h"
#include "Log.h"
#include "IconManager.h"
// SHARED_HANDLERS can be defined in an ATL project implementing preview, thumbnail
// and search filter handlers and allows sharing of document code with that project.
#ifndef SHARED_HANDLERS
#include "VinaTextApp.h"
#endif

#include "MainFrm.h"
#include "EditorDoc.h"
#include "EditorView.h"
#include "EncodingCatalog.h"
#include <unordered_set>
#include "CodePageMFCDlg.h"

#include "GuiUtils.h"
#include "AppUtil.h"
#include "RAIIUtils.h"
#include "EditorDatabase.h"
#include "AppSettings.h"
#include "TemporarySettings.h"
#include "SearchEngine.h"
#include "TextFormatConverter.h"
#include <bitset>
#include <random>
#include "Textfile.h"
#include "StringHelper.h"

#include "MisspelledReplaceWithDlg.h"
#include "EditWithXDlg.h"
#include "SetBookmarkPathDlg.h"
#include "RemoveFromXToYDlg.h"
#include "RemoveAfterBeforeWordDlg.h"
#include "InsertAfterWordInLineDlg.h"
#include "InsertFromPositionXDlg.h"
#include "InsertBetweenLines.h"
#include "BookMarkPathDlg.h"
#include "QuickGotoLine.h"

#include "LanguageModeDlg.h"
#include "SyntaxConfigDlg.h"
#include "MarkdownPreview.h"
#include "TextCompare.h"


#pragma warning(disable:4996 4127)

// debug
#ifdef _DEBUG
#define new DEBUG_NEW
#endif

// timmer for moniter file changes
#define START_MONITER_FILE_TIMER (WM_APP + 313)
#define MONITER_FILE_INTERVAL 500

// timmer for spell checker
#define START_SPELL_CHECKER_TIMER (WM_APP + 314)
#define SPELL_CHECKER_INTERVAL 500

// a new document: the keyboard goes to its editor once the creation is over (see RequestEditorFocus)
#define EDITOR_FOCUS_TIMER (WM_APP + 315)
#define EDITOR_FOCUS_INTERVAL 120
#define EDITOR_FOCUS_RETRIES 4


// keep current view
#define BACKUP_VISIBLE_EDITOR_STATE \
	int nVisualLine = m_EditorCtrl.GetFirstVisibleLine(); \
	int nCurPos = m_EditorCtrl.GetCurrentPosition();

#define RESTORE_VISIBLE_EDITOR_STATE \
	m_EditorCtrl.SetFirstVisibleLine(nVisualLine); \
	m_EditorCtrl.GotoPosition(nCurPos);

// keep current view for edit operation
#define BACKUP_VISIBLE_EDITOR_STATE_EDIT \
	int nVisualLine = m_EditorCtrl.GetFirstVisibleLine(); \
	m_EditorCtrl.BeginUndoTransactions();

#define RESTORE_VISIBLE_EDITOR_STATE_EDIT \
	m_EditorCtrl.SetFirstVisibleLine(nVisualLine); \
	m_EditorCtrl.EndUndoTransactions();

// sync view actions
#define IMPLEMENT_SYNC_ACTION_VIEW(action) \
	auto fSycnAction = [](CEditorDoc* pDoc) -> void { \
		if (pDoc) { \
			auto pView = pDoc->GetEditorView(); \
			if (pView) { \
				auto pEditor = pView->GetEditorCtrl(); \
				if (pEditor) pEditor->DoCommand(action); \
			} \
		} \
	}; \
	AppUtils::SyncActionAllEditorDocuments(fSycnAction);

// verify sync view actions
#define VERIFY_SYNC_ACTION_VIEW \
if (AppUtils::GetDocumentTypeCount(DOCUMENT_TYPE::DOC_EDITOR) == 1) { \
	Msg::Show("Editor.Sync.NeedTwoDocuments"); \
	return; \
}

// Edit > Remove: drops the words of line already in seen (words are split at spaces and tabs).
// The indentation and the spacing between the kept words stay as they were.
static CString RemoveDuplicateWords(const CString& line, std::unordered_set<std::wstring>& seen, bool bIgnoreCase)
{
	CString out;
	int i = 0;
	const int n = line.GetLength();
	auto isGap = [](TCHAR c) { return c == _T(' ') || c == _T('\t'); };
	while (i < n && isGap(line[i])) ++i;
	out = line.Left(i); // the indentation
	bool bAnyWord = false;
	CString gap;
	while (i < n)
	{
		int w = i;
		while (i < n && !isGap(line[i])) ++i;
		CString word = line.Mid(w, i - w);
		CString key = word;
		if (bIgnoreCase) key.MakeLower();
		if (seen.insert(std::wstring(key)).second)
		{
			if (bAnyWord) out += gap;
			out += word;
			bAnyWord = true;
		}
		w = i;
		while (i < n && isGap(line[i])) ++i;
		gap = line.Mid(w, i - w);
	}
	if (bAnyWord) out += gap; // the trailing spaces
	else out.Empty();          // every word was a duplicate: the line is left empty
	return out;
}

// Edit > Convert Case: upper or lower case in the user's language (every alphabet, not only A to Z)
static CString MapLetterCase(const CString& s, DWORD flags)
{
	if (s.IsEmpty()) return s;
	flags |= LCMAP_LINGUISTIC_CASING;
	const int n = LCMapStringEx(LOCALE_NAME_USER_DEFAULT, flags, s, s.GetLength(), NULL, 0, NULL, NULL, 0);
	if (n <= 0) return s;
	CString out;
	LCMapStringEx(LOCALE_NAME_USER_DEFAULT, flags, s, s.GetLength(), out.GetBuffer(n), n, NULL, NULL, 0);
	out.ReleaseBuffer(n);
	return out;
}

// a new word starts at s[i]: helloWorld (lower to upper), XMLParser (the last capital before lower case)
static bool IsCaseBoundary(const CString& s, int i)
{
	if (i <= 0 || !IsCharUpper(s[i])) return false;
	if (IsCharLower(s[i - 1]) || (s[i - 1] >= _T('0') && s[i - 1] <= _T('9'))) return true;
	return IsCharUpper(s[i - 1]) && i + 1 < s.GetLength() && IsCharLower(s[i + 1]);
}

enum class IdentifierCase { Lower, Upper, Title, Camel };

// Edit > Convert Case > camelCase, snake_case, kebab-case...: in each line, the words (split at spaces, _ - .
// and at case changes) joined with separator. The indentation and the spaces at the end of a line stay.
static CString ToIdentifierStyle(const CString& s, const CString& separator, IdentifierCase style)
{
	auto isSep = [](TCHAR c) { return c == _T(' ') || c == _T('\t') || c == _T('_') || c == _T('-') || c == _T('.'); };
	CString out;
	int i = 0;
	const int n = s.GetLength();
	while (i < n)
	{
		// one line
		int lineEnd = i;
		while (lineEnd < n && s[lineEnd] != _T('\r') && s[lineEnd] != _T('\n')) ++lineEnd;
		int a = i, b = lineEnd;
		while (a < b && (s[a] == _T(' ') || s[a] == _T('\t'))) ++a;
		while (b > a && (s[b - 1] == _T(' ') || s[b - 1] == _T('\t'))) --b;
		std::vector<CString> words;
		CString word;
		for (int j = a; j < b; ++j)
		{
			if (isSep(s[j]) || IsCaseBoundary(s, j))
			{
				if (!word.IsEmpty()) words.push_back(word);
				word.Empty();
				if (isSep(s[j])) continue;
			}
			word += s[j];
		}
		if (!word.IsEmpty()) words.push_back(word);
		out += s.Mid(i, a - i);
		for (size_t w = 0; w < words.size(); ++w)
		{
			CString x = MapLetterCase(words[w], style == IdentifierCase::Upper ? LCMAP_UPPERCASE : LCMAP_LOWERCASE);
			if (style == IdentifierCase::Title || (style == IdentifierCase::Camel && w > 0))
				x = MapLetterCase(x.Left(1), LCMAP_UPPERCASE) + x.Mid(1);
			if (w) out += separator;
			out += x;
		}
		out += s.Mid(b, lineEnd - b);
		// the line break
		i = lineEnd;
		while (i < n && (s[i] == _T('\r') || s[i] == _T('\n'))) out += s[i++];
	}
	return out;
}

// pasted text: its line breaks (CR LF, CR or LF) made the file's
static CString ToEditorLineBreaks(const CString& text, const CString& eol)
{
	CString out;
	for (int i = 0; i < text.GetLength(); ++i)
	{
		if (text[i] == _T('\r')) { out += eol; if (i + 1 < text.GetLength() && text[i + 1] == _T('\n')) ++i; }
		else if (text[i] == _T('\n')) out += eol;
		else out += text[i];
	}
	return out;
}

// Edit > Convert Text: the format's name for messages
static CString TextFormatName(CONVERT_TEXT_FORMAT format)
{
	switch (format)
	{
	case CONVERT_TEXT_FORMAT::BASE64_TYPE: return _T("Base64");
	case CONVERT_TEXT_FORMAT::HEXA_TYPE: return _T("hexadecimal");
	case CONVERT_TEXT_FORMAT::DECIMAL_TYPE: return _T("decimal");
	case CONVERT_TEXT_FORMAT::BINARY_TYPE: return _T("binary");
	case CONVERT_TEXT_FORMAT::OCTA_TYPE: return _T("octal");
	default: return _T("encoded");
	}
}

// Edit > Convert Text > To ...: the bytes written as Base64, hexadecimal (32 bytes a line),
// or decimal, binary or octal numbers separated by spaces
static std::string EncodeTextBytes(CONVERT_TEXT_FORMAT format, const std::string& bytes, const std::string& eol)
{
	if (format == CONVERT_TEXT_FORMAT::BASE64_TYPE) return base64_encode(bytes);
	std::string out;
	char buf[16];
	for (size_t i = 0; i < bytes.size(); ++i)
	{
		const unsigned char b = static_cast<unsigned char>(bytes[i]);
		switch (format)
		{
		case CONVERT_TEXT_FORMAT::HEXA_TYPE:
			if (i && i % 32 == 0) out += eol;
			sprintf_s(buf, "%02X", b);
			break;
		case CONVERT_TEXT_FORMAT::DECIMAL_TYPE: sprintf_s(buf, i ? " %u" : "%u", b); break;
		case CONVERT_TEXT_FORMAT::OCTA_TYPE: sprintf_s(buf, i ? " %o" : "%o", b); break;
		case CONVERT_TEXT_FORMAT::BINARY_TYPE: sprintf_s(buf, "%s%s", i ? " " : "", std::bitset<8>(b).to_string().c_str()); break;
		default: return bytes;
		}
		out += buf;
	}
	return out;
}

// Edit > Convert Text > From ...: FALSE (and no change) when the text is not valid data of that format.
// Spaces and line breaks between the values are allowed.
static BOOL DecodeTextBytes(CONVERT_TEXT_FORMAT format, const std::string& text, std::string& bytes)
{
	bytes.clear();
	auto isSpace = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
	std::string packed; // the text without spaces and line breaks
	for (char c : text) if (!isSpace(c)) packed += c;
	if (packed.empty()) return FALSE;
	switch (format)
	{
	case CONVERT_TEXT_FORMAT::BASE64_TYPE:
	{
		// A-Z a-z 0-9 + / (or the URL forms - _), then at most two '='
		size_t n = packed.size();
		size_t pad = 0;
		while (n > 0 && packed[n - 1] == '=') { --n; ++pad; }
		if (pad > 2) return FALSE;
		for (size_t i = 0; i < n; ++i)
		{
			const char c = packed[i];
			if (!isalnum(static_cast<unsigned char>(c)) && c != '+' && c != '/' && c != '-' && c != '_') return FALSE;
		}
		if (n % 4 == 1 || (pad && (n + pad) % 4 != 0)) return FALSE;
		std::string data = packed.substr(0, n);
		while (data.size() % 4) data += '='; // the padding may be left out
		bytes = base64_decode(data);
		return TRUE;
	}
	case CONVERT_TEXT_FORMAT::HEXA_TYPE:
	{
		if (packed.size() % 2) return FALSE;
		for (size_t i = 0; i < packed.size(); i += 2)
		{
			if (!isxdigit(static_cast<unsigned char>(packed[i])) || !isxdigit(static_cast<unsigned char>(packed[i + 1]))) return FALSE;
			bytes += static_cast<char>(std::stoi(packed.substr(i, 2), nullptr, 16));
		}
		return TRUE;
	}
	case CONVERT_TEXT_FORMAT::BINARY_TYPE:
	{
		// groups of 8 bits, with or without spaces between them
		if (packed.size() % 8) return FALSE;
		for (size_t i = 0; i < packed.size(); i += 8)
		{
			unsigned v = 0;
			for (size_t j = i; j < i + 8; ++j)
			{
				if (packed[j] != '0' && packed[j] != '1') return FALSE;
				v = v * 2 + (packed[j] - '0');
			}
			bytes += static_cast<char>(v);
		}
		return TRUE;
	}
	case CONVERT_TEXT_FORMAT::DECIMAL_TYPE:
	case CONVERT_TEXT_FORMAT::OCTA_TYPE:
	{
		// numbers from 0 to 255 separated by spaces
		const int base = format == CONVERT_TEXT_FORMAT::DECIMAL_TYPE ? 10 : 8;
		std::string token;
		auto flush = [&]() -> BOOL
		{
			if (token.empty()) return TRUE;
			if (token.size() > 3) return FALSE;
			unsigned v = 0;
			for (char c : token)
			{
				if (c < '0' || c >= '0' + base) return FALSE;
				v = v * base + (c - '0');
			}
			if (v > 255) return FALSE;
			bytes += static_cast<char>(v);
			token.clear();
			return TRUE;
		};
		for (char c : text)
		{
			if (isSpace(c)) { if (!flush()) return FALSE; }
			else token += c;
		}
		return flush();
	}
	default:
		return FALSE;
	}
}

// lines containing every comma separated word of strWords
static bool LineContainsAll(const CString& line, const std::vector<CString>& words)
{
	for (const auto& w : words) if (!w.IsEmpty() && line.Find(w) < 0) return false;
	return true;
}

// A..Z, then AA, AB, ... (like spreadsheet columns); a lower case start letter gives lower case labels
static CString AlphabeticLabel(int n, bool bLower)
{
	CString s;
	for (++n; n > 0; n = (n - 1) / 26) s.Insert(0, static_cast<TCHAR>((bLower ? _T('a') : _T('A')) + (n - 1) % 26));
	return s;
}

// CEditorView

IMPLEMENT_DYNCREATE(CEditorView, CViewBase)

BEGIN_MESSAGE_MAP(CEditorView, CViewBase)
	// win api
	ON_WM_CONTEXTMENU()
	ON_WM_CREATE()
	ON_WM_SIZE()
	ON_WM_TIMER()
	ON_WM_SETFOCUS()

	// from edit menu
	ON_COMMAND(ID_EDIT_COPY, OnOptionsEditCopy)
	ON_COMMAND(ID_OPTIONS_COPY_WITH_QUOTE, OnOptionsEditCopyWithQuote)
	ON_COMMAND(ID_EDIT_COPY_VISIBLE_LINE, OnOptionsEditVisibleCopy)
	ON_COMMAND(ID_EDIT_COPY_HISTORY, OnOptionsEditShowCopyHistory)
	ON_COMMAND(ID_EDIT_CUT, OnOptionsEditCut)
	ON_UPDATE_COMMAND_UI(ID_EDIT_CUT, OnUpdateOptionsEditCut)
	ON_COMMAND(ID_SHOW_COMPLETIONS, OnShowCompletions)
	ON_UPDATE_COMMAND_UI(ID_SHOW_COMPLETIONS, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_TOOL_TO_BASE64, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_TOOLS_CONVERT_TEXT_TO_HEXA, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_TOOLS_CONVERT_TEXT_TO_DECIMAL, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_TOOLS_CONVERT_TEXT_TO_BINARY, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_TOOLS_CONVERT_TEXT_TO_OCTA, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_TOOL_FROM_BASE64, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_TOOLS_CONVERT_TEXT_FROM_HEXA, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_TOOLS_CONVERT_TEXT_FROM_DECIMAL, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_TOOLS_CONVERT_TEXT_FROM_BINARY, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_TOOLS_CONVERT_TEXT_FROM_OCTA, OnUpdateEditableCommand)
	// commands that change the text: not available in a read-only document
	ON_UPDATE_COMMAND_UI(ID_DECREASE_TAB_INDENTATION, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_INCREASE_TAB_INDENTATION, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_DELETE_LEFT_WORD, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_DELETE_RIGHT_WORD, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_DELETE_TO_BEGIN_LINE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_DELETE_TO_END_LINE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_DOCUMENT_PASCAL_CASE_TO_SPLIT_CASE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_DOCUMENT_SNAKE_CASE_TO_SPLIT_CASE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_DOCUMENT_TO_DOT_CASE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_DOCUMENT_TO_INVERT_CASE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_DOCUMENT_TO_LOWER_CASE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_DOCUMENT_TO_LOWER_CASE_SNAKE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_DOCUMENT_TO_LOWER_KEBAB_CASE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_DOCUMENT_TO_PASCAL_CASE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_DOCUMENT_TO_PASCAL_KEBAB_CASE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_DOCUMENT_TO_PASCAL_SNAKE_CASE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_DOCUMENT_TO_RANDOM_CASE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_DOCUMENT_TO_REVERSE_TEXT, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_DOCUMENT_TO_SENTENCE_CASE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_DOCUMENT_TO_TIILE_UPPER, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_DOCUMENT_TO_UPPER_CASE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_DOCUMENT_TO_UPPER_CASE_CAMEL, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_DOCUMENT_TO_UPPER_CASE_SNAKE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_DOCUMENT_TO_UPPER_KEBAB_CASE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_ALIGN_CENTER, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_ALIGN_CENTER_MOT_KEEP_LINE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_ALIGN_JUSTIFY, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_ALIGN_JUSTIFY_MOT_KEEP_LINE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_ALIGN_LEFT, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_ALIGN_LEFT_MOT_KEEP_LINE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_ALIGN_RIGHT, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_ALIGN_RIGHT_MOT_KEEP_LINE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_CONVERT_BACKSLASH_TO_DOUBLESLASH, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_CONVERT_BACKSLASH_TO_FOWARDSLASH, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_CONVERT_FOWARDSLASH_TO_BACKSLASH, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_DELETE_LINE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_DELETE_LINE_CONTAIN, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_DELETE_LINE_NOT_CONTAIN, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_END_INDEXING_NUMBER_LINE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_INDEXING_ALPHABET_LINE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_INDEXING_NUMBER_LINE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_INDEXING_ROMAN_LINE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_INSERT_LINE_ABOVE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_INSERT_LINE_BELOW, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_INSERT_X_AFTER_WORD_LINE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_INSERT_X_AT_BEGIN_LINE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_INSERT_X_AT_END_LINE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_INSERT_X_AT_POSITION_LINE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_INSERT_X_BEFORE_WORD_LINE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_JOIN_LINE_WITH_DEMILITER, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_REMOVE_AFTER_LINE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_REMOVE_BEFORE_LINE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_REMOVE_DUPLICATE_LINE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_REMOVE_DUPLICATE_LINE_NOT_KEEP, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_REMOVE_DUPLICATE_MACTCH_CASE_WORD, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_REMOVE_DUPLICATE_WORD, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_REMOVE_DUPLICATE_WORD_IN_LINE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_REMOVE_EMPTY_LINE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_REMOVE_FROM_CHAR_X_Y_LINE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_REMOVE_FROM_X_Y_LINE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_REMOVE_HEADING_SPACE_LINE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_REMOVE_SPACE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_REMOVE_TRAILING_SPACE_LINE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_SELECTION_TO_DOUBLE_QUOTE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_SORT_LINE_ASCENDING, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_SORT_LINE_AZ, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_SORT_LINE_DECENDING, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_SORT_LINE_ZA, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_SPLIT_LINE_WITH_DEMILITER, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_TRIM_SPACE_LINE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_INSERT_FILE_AS_TEXT, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_LINE_TRANSPOSE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_OPTIONS_REPLACE_SPACE_BY_TAB, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_OPTIONS_REPLACE_TAB_BY_SPACE, OnUpdateEditableCommand)
	ON_UPDATE_COMMAND_UI(ID_VIEW_INSERT_BETWEEN_LINE, OnUpdateEditableCommand)
	ON_COMMAND(ID_EDIT_PASTE, OnOptionsEditPaste)
	ON_UPDATE_COMMAND_UI(ID_EDIT_PASTE, OnUpdateOptionsEditPaste)
	ON_COMMAND(ID_EDIT_PASTE_HTML, OnOptionsEditPasteHTML)
	ON_UPDATE_COMMAND_UI(ID_EDIT_PASTE_HTML, OnUpdateOptionsEditPasteHTML)
	ON_COMMAND(ID_EDIT_PASTE_RFT, OnOptionsEditPasteRFT)
	ON_UPDATE_COMMAND_UI(ID_EDIT_PASTE_RFT, OnUpdateOptionsEditPasteRFT)
	ON_COMMAND(ID_EDIT_PATSE_DOUBLE_QUOTE, OnPasteWithDoubleQuote)
	ON_UPDATE_COMMAND_UI(ID_EDIT_PATSE_DOUBLE_QUOTE, OnUpdateOptionsPasteWithDoubleQuote)
	ON_COMMAND(ID_EDIT_PATSE_FORWARD_SLASH, OnPasteWithForwardSlash)
	ON_UPDATE_COMMAND_UI(ID_EDIT_PATSE_FORWARD_SLASH, OnUpdateOptionsPasteWithForwardSlash)
	ON_COMMAND(ID_EDIT_PATSE_BEGIN_ALL_FILE, OnPasteAtBeginAllFile)
	ON_UPDATE_COMMAND_UI(ID_EDIT_PATSE_BEGIN_ALL_FILE, OnUpdatePasteInAllFiles)
	ON_UPDATE_COMMAND_UI(ID_EDIT_PATSE_END_ALL_FILE, OnUpdatePasteInAllFiles)
	ON_COMMAND(ID_EDIT_PATSE_END_ALL_FILE, OnPasteAtEndAllFile)
	ON_COMMAND(ID_EDIT_SELECTION_TO_DOUBLE_QUOTE, OnOptionsEditSelectionToDoubleQuote)
	ON_COMMAND(ID_SELECTION_TO_NEXT_PARAGRAPH, OnOptionsEditSelectionToNextParagraph)
	ON_COMMAND(ID_SELECTION_TO_PREV_PARAGRAPH, OnOptionsEditSelectionToPrevParagraph)
	ON_COMMAND(ID_OPTIONS_GOTO_NEXT_PARAGRAPH, OnOptionsEditGotoNextParagraph)
	ON_COMMAND(ID_OPTIONS_GOTO_PREV_PARAGRAPH, OnOptionsEditGotoPrevParagraph)
	ON_COMMAND(ID_EDIT_UNDO, OnOptionsEditUndo)
	ON_UPDATE_COMMAND_UI(ID_EDIT_UNDO, OnUpdateOptionsEditUndo)
	ON_COMMAND(ID_EDIT_UNDO_ALL, OnOptionsEditUndoAll)
	ON_UPDATE_COMMAND_UI(ID_EDIT_UNDO_ALL, OnUpdateOptionsEditUndoAll)
	ON_COMMAND(ID_EDIT_REDO_ALL, OnOptionsEditRedoAll)
	ON_UPDATE_COMMAND_UI(ID_EDIT_REDO_ALL, OnUpdateOptionsEditRedoAll)
	ON_COMMAND(ID_EDIT_UNDO_ALL_FILE, OnOptionsEditUndoAllFile)
	ON_UPDATE_COMMAND_UI(ID_EDIT_UNDO_ALL_FILE, OnUpdateOptionsEditUndoAllFile)
	ON_COMMAND(ID_EDIT_REDO_ALL_FILE, OnOptionsEditRedoAllFile)
	ON_UPDATE_COMMAND_UI(ID_EDIT_REDO_ALL_FILE, OnUpdateOptionsEditRedoAllFile)
	ON_COMMAND(ID_OPTIONS_VIEW_LINENUMBERS, OnOptionsViewLinenumbers)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_EDITOR_EOL, OnUpdateOptionsEOLInfo)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_CARET_INFO, OnUpdateOptionsCaretInfo)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_MATCHEDS, OnUpdateOptionsLength)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_INDENTATION, OnUpdateIndicatorIndentation)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_CURRENT_LANGUAGE, OnUpdateOptionsFileType)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_ENCODING, OnUpdateOptionsEncoding)
	ON_UPDATE_COMMAND_UI(ID_OPTIONS_VIEW_LINENUMBERS, OnUpdateOptionsViewLinenumbers)
	ON_COMMAND(ID_EDIT_REDO, OnOptionsEditRedo)
	ON_UPDATE_COMMAND_UI(ID_EDIT_REDO, OnUpdateOptionsEditRedo)
	ON_COMMAND(ID_EDIT_SELECT_ALL, OnOptionsEditSelectAll)
	ON_COMMAND(ID_EDIT_SELECT_ALL_SELECTION, OnOptionsEditSelectAllOccurrences)
	ON_COMMAND(ID_EDIT_SELECT_ALL_SELECTION_NOT_MC_MW, OnOptionsEditSelectAllOccurrencesNotMCMW)
	ON_COMMAND(ID_EDITOR_TOGGLE_COMMENT, OnToggleComment)
	ON_COMMAND(ID_EDITOR_BLOCK_COMMENT, OnBlockComment)
	ON_COMMAND(ID_EDITOR_BLOCK_UNCOMMENT, OnBlockUnComment)
	ON_UPDATE_COMMAND_UI(ID_EDITOR_TOGGLE_COMMENT, OnUpdateEditToggleComment)
	ON_UPDATE_COMMAND_UI(ID_EDITOR_BLOCK_COMMENT, OnUpdateEditBlockComment)
	ON_UPDATE_COMMAND_UI(ID_EDITOR_BLOCK_UNCOMMENT, OnUpdateEditBlockUnComment)
	ON_COMMAND(ID_EDITOR_COMMENT, OnEditComment)
	ON_UPDATE_COMMAND_UI(ID_EDITOR_COMMENT, OnUpdateEditComment)
	ON_COMMAND(ID_EDITOR_UNCOMMENT, OnEditUnComment)
	ON_UPDATE_COMMAND_UI(ID_EDITOR_UNCOMMENT, OnUpdateEditUnComment)
	ON_COMMAND(ID_OPTIONS_GOTOLINE, OnOptionGotoline)
	ON_COMMAND(ID_TOGGLE_AUTO_COMPLETE, OnOptionsToggleAutoComplete)
	ON_UPDATE_COMMAND_UI(ID_TOGGLE_AUTO_COMPLETE, OnUpdateOptionsToggleAutoComplete)
	ON_COMMAND(ID_EDIT_FIND, OnOptionSearch)
	ON_COMMAND(ID_EDIT_REPLACE, OnOptionReplace)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_EDITOR_MODE, OnUpdateIndicatorMode)
	ON_COMMAND(ID_TOGGLE_INSERT, OnOptionsToggleInsert)
	ON_COMMAND(ID_OPTIONS_FOLD_MARGIN, OnOptionsFoldMargin)
	ON_UPDATE_COMMAND_UI(ID_OPTIONS_FOLD_MARGIN, OnUpdateOptionsFoldMargin)
	ON_COMMAND(ID_OPTIONS_SELECTION_MARGIN, OnOptionsSelectionMargin)
	ON_UPDATE_COMMAND_UI(ID_OPTIONS_SELECTION_MARGIN, OnUpdateOptionsSelectionMargin)
	ON_COMMAND(ID_OPTIONS_ADD_BOOKMARK, OnOptionsAddBookmark)
	ON_UPDATE_COMMAND_UI(ID_OPTIONS_ADD_BOOKMARK, OnUpdateOptionsAddBookmark)
	ON_COMMAND(ID_OPTIONS_DELETE_BOOKMARK, OnOptionsDeleteBookmark)
	ON_COMMAND(ID_OPTIONS_DELETE_ALL_BOOKMARK, OnOptionsDeleteAllBookmark)
	ON_COMMAND(ID_OPTIONS_FIND_NEXT_BOOKMARK, OnOptionsFindNextBookmark)
	ON_COMMAND(ID_OPTIONS_FIND_PREV_BOOKMARK, OnOptionsFindPrevBookmark)
	ON_COMMAND(ID_OPTIONS_WRAPLINE, OnOptionsWrapLine)
	ON_UPDATE_COMMAND_UI(ID_OPTIONS_WRAPLINE, OnUpdateOptionsWrapLine)
	ON_COMMAND(ID_DISPLAY_LONG_LINE_CHECKER, OnOptionsLongLineChecker)
	ON_UPDATE_COMMAND_UI(ID_DISPLAY_LONG_LINE_CHECKER, OnUpdateOptionsLongLineChecker)
	ON_COMMAND(ID_DOCUMENT_DISPLAY_WHITE_SPACE, OnDocumentDisplayWhiteSpace)
	ON_UPDATE_COMMAND_UI(ID_DOCUMENT_DISPLAY_WHITE_SPACE, OnUpdateDocumentDisplayWhiteSpace)
	ON_COMMAND(ID_OPTIONS_REPLACE_SPACE_BY_TAB, OnReplace4SpacesByTab)
	ON_COMMAND(ID_OPTIONS_REPLACE_TAB_BY_SPACE, OnReplaceTabBy4Spaces)
	ON_COMMAND(ID_DECREASE_TAB_INDENTATION, OnOptionsDecreaseTabIndentation)
	ON_COMMAND(ID_INCREASE_TAB_INDENTATION, OnOptionsIncreaseTabIndentation)
	ON_COMMAND(ID_SELECTION_TO_END_FILE, OnOptionsSelectToEnd)
	ON_COMMAND(ID_SELECTION_TO_BEGIN_FILE, OnOptionsSelectToBegin)
	ON_COMMAND(ID_SELECTION_TO_WORD_LEFT, OnOptionsSelectToWordLeft)
	ON_COMMAND(ID_SELECTION_TO_WORD_RIGHT, OnOptionsSelectToWordRight)
	ON_COMMAND(ID_SELECTION_TO_PART_LEFT, OnOptionsSelectToPartLeft)
	ON_COMMAND(ID_SELECTION_TO_PART_RIGHT, OnOptionsSelectToPartRight)
	ON_COMMAND(ID_EDIT_REMOVE_DUPLICATE_LINE, OnOptionsRemoveDuplicateLine)
	ON_COMMAND(ID_EDIT_REMOVE_DUPLICATE_LINE_NOT_KEEP, OnOptionsRemoveDuplicateLineNotKeep)
	ON_COMMAND(ID_EDIT_REMOVE_DUPLICATE_WORD_IN_LINE, OnOptionsRemoveDuplicateWordInLine)
	ON_COMMAND(ID_EDIT_REMOVE_DUPLICATE_WORD, OnOptionsRemoveDuplicateWord)
	ON_COMMAND(ID_EDIT_REMOVE_DUPLICATE_MACTCH_CASE_WORD, OnOptionsRemoveDuplicateMatchCaseWord)
	ON_COMMAND(ID_EDIT_REMOVE_EMPTY_LINE, OnOptionsRemoveEmptyLine)
	ON_COMMAND(ID_EDIT_DELETE_LINE_CONTAIN, OnOptionsRemoveLineContainX)
	ON_COMMAND(ID_EDIT_DELETE_LINE_NOT_CONTAIN, OnOptionsRemoveLineNotContainX)
	ON_COMMAND(ID_EDIT_TRIM_SPACE_LINE, OnOptionsTrimLine)
	ON_COMMAND(ID_EDIT_REMOVE_TRAILING_SPACE_LINE, OnOptionsTrimTrailingLine)
	ON_COMMAND(ID_EDIT_REMOVE_HEADING_SPACE_LINE, OnOptionsTrimHeadingLine)
	ON_COMMAND(ID_INSERT_FILE_AS_TEXT, OnOptionsInsertFileAsText)
	ON_COMMAND(ID_EDIT_INSERT_LINE_ABOVE, OnOptionsInsertLineAbove)
	ON_COMMAND(ID_EDIT_INSERT_LINE_BELOW, OnOptionsInsertLineBelow)
	ON_COMMAND(ID_EDIT_DUPLICATE_SELECTION, OnOptionsDuplicateSelection)
	ON_COMMAND(ID_EDIT_INSERT_X_AT_BEGIN_LINE, OnOptionsInsertXAtBeginLine)
	ON_COMMAND(ID_EDIT_INSERT_X_AT_END_LINE, OnOptionsInsertXAtEndLine)
	ON_COMMAND(ID_EDIT_INDEXING_NUMBER_LINE, OnOptionsInsertLineNumberIndex)
	ON_COMMAND(ID_EDIT_END_INDEXING_NUMBER_LINE, OnOptionsInsertEndLineNumberIndex)
	ON_COMMAND(ID_EDIT_INDEXING_ALPHABET_LINE, OnOptionsInsertLineAlphabetIndex)
	ON_COMMAND(ID_EDIT_INDEXING_ROMAN_LINE, OnOptionsInsertLineRomanIndex)
	ON_COMMAND(ID_EDIT_SPLIT_LINE_WITH_DEMILITER, OnOptionsSplitLineWithDelimiter)
	ON_COMMAND(ID_EDIT_JOIN_LINE_WITH_DEMILITER, OnOptionsJoinLineWithDelimiter)
	ON_COMMAND(ID_EDIT_SORT_LINE_ASCENDING, OnOptionsSortLineAscending)
	ON_COMMAND(ID_EDIT_SORT_LINE_DECENDING, OnOptionsSortLineDescending)
	ON_COMMAND(ID_EDIT_SORT_LINE_AZ, OnOptionsSortLineAZ)
	ON_COMMAND(ID_EDIT_SORT_LINE_ZA, OnOptionsSortLineZA)
	ON_COMMAND(ID_EDIT_MOVE_SELECTED_LINE_UP, OnOptionsMoveSelectedLineUp)
	ON_COMMAND(ID_EDIT_MOVE_SELECTED_LINE_DOWN, OnOptionsMoveSelectedLineDown)
	ON_COMMAND(ID_DOCUMENT_TO_UPPER_CASE, OnOptionsToUpperCase)
	ON_COMMAND(ID_DOCUMENT_TO_LOWER_CASE, OnOptionsToLowerCase)
	ON_COMMAND(ID_DOCUMENT_TO_REVERSE_TEXT, OnOptionsToReverseText)
	ON_COMMAND(ID_DOCUMENT_TO_UPPER_CASE_CAMEL, OnOptionsToCamelCase)
	ON_COMMAND(ID_DOCUMENT_TO_PASCAL_CASE, OnOptionsToPascalCase)
	ON_COMMAND(ID_DOCUMENT_TO_LOWER_CASE_SNAKE, OnOptionsToLowerSnakeCase)
	ON_COMMAND(ID_DOCUMENT_TO_UPPER_CASE_SNAKE, OnOptionsToUpperSnakeCase)
	ON_COMMAND(ID_DOCUMENT_TO_PASCAL_SNAKE_CASE, OnOptionsToPascalSnakeCase)
	ON_COMMAND(ID_DOCUMENT_TO_PASCAL_KEBAB_CASE, OnOptionsToPascalKebabCase)
	ON_COMMAND(ID_DOCUMENT_TO_LOWER_KEBAB_CASE, OnOptionsToLowerKebabCase)
	ON_COMMAND(ID_DOCUMENT_TO_UPPER_KEBAB_CASE, OnOptionsToUpperKebabCase)
	ON_COMMAND(ID_DOCUMENT_TO_TIILE_UPPER, OnOptionsToTitleUpperCase)
	ON_COMMAND(ID_DOCUMENT_TO_DOT_CASE, OnOptionsToDotCase)
	ON_COMMAND(ID_DOCUMENT_TO_SENTENCE_CASE, OnOptionsToSentenceCase)
	ON_COMMAND(ID_DOCUMENT_PASCAL_CASE_TO_SPLIT_CASE, OnOptionsPascalCaseToSplitCase)
	ON_COMMAND(ID_DOCUMENT_SNAKE_CASE_TO_SPLIT_CASE, OnOptionsSnakeCaseToSplitCase)
	ON_COMMAND(ID_DOCUMENT_DISPLAY_EOL, OnDocumentDisplayEOL)
	ON_UPDATE_COMMAND_UI(ID_DOCUMENT_DISPLAY_EOL, OnUpdateDocumentDisplayEOL)
	ON_COMMAND(ID_EOL_WINDOW_CRLF, OnOptionsEOLToCRLF)
	ON_COMMAND_RANGE(ID_ENCODING_RELOAD_ANSI, ID_ENCODING_RELOAD_UTF32BE, OnEncodingReloadUnicode)
	ON_UPDATE_COMMAND_UI_RANGE(ID_ENCODING_RELOAD_ANSI, ID_ENCODING_RELOAD_UTF32BE, OnUpdateEncodingReloadUnicode)
	ON_COMMAND_RANGE(ID_ENCODING_CONVERT_ANSI, ID_ENCODING_CONVERT_UTF32BE_BOM, OnEncodingConvertUnicode)
	ON_UPDATE_COMMAND_UI_RANGE(ID_ENCODING_CONVERT_ANSI, ID_ENCODING_CONVERT_UTF32BE_BOM, OnUpdateEncodingConvertUnicode)
	ON_COMMAND_RANGE(EncodingCatalog::ID_RELOAD_FIRST, EncodingCatalog::ID_RELOAD_FIRST + 99, OnEncodingReloadCharset)
	ON_UPDATE_COMMAND_UI_RANGE(EncodingCatalog::ID_RELOAD_FIRST, EncodingCatalog::ID_RELOAD_FIRST + 99, OnUpdateEncodingReloadCharset)
	ON_COMMAND_RANGE(EncodingCatalog::ID_CONVERT_FIRST, EncodingCatalog::ID_CONVERT_FIRST + 99, OnEncodingConvertCharset)
	ON_UPDATE_COMMAND_UI_RANGE(EncodingCatalog::ID_CONVERT_FIRST, EncodingCatalog::ID_CONVERT_FIRST + 99, OnUpdateEncodingConvertCharset)
	ON_COMMAND(ID_FILE_OPEN_AS_ENCODING, OnEncodingReloadOther)
	ON_UPDATE_COMMAND_UI(ID_FILE_OPEN_AS_ENCODING, OnUpdateEncodingReloadOther)
	ON_COMMAND(ID_FILE_SAVE_AS_ENCODING, OnEncodingConvertOther)
	ON_UPDATE_COMMAND_UI(ID_FILE_SAVE_AS_ENCODING, OnUpdateEncodingConvertOther)
	ON_UPDATE_COMMAND_UI(ID_ENCODING_RELOAD_CHARSET, OnUpdateEncodingPlaceholder)
	ON_UPDATE_COMMAND_UI(ID_ENCODING_CONVERT_CHARSET, OnUpdateEncodingPlaceholder)
	ON_COMMAND(ID_EOL_LINUX_LF, OnOptionsEOLToLF)
	ON_COMMAND(ID_EOL_MACOS_CR, OnOptionsEOLToCR)
	ON_UPDATE_COMMAND_UI(ID_EOL_WINDOW_CRLF, OnUpdateOptionsEOLToCRLF)
	ON_UPDATE_COMMAND_UI(ID_EOL_LINUX_LF, OnUpdateOptionsEOLToLF)
	ON_UPDATE_COMMAND_UI(ID_EOL_MACOS_CR, OnUpdateOptionsEOLToCR)
	ON_COMMAND(ID_EDIT_COUNT_WORD, OnEditCountWords)
	ON_COMMAND(ID_EDIT_COUNT_DUPLICATE_WORD, OnEditCountDuplicateWords)
	ON_COMMAND(ID_EDIT_COUNT_DUPLICATE_LINE, OnEditCountDuplicateLines)
	ON_COMMAND(ID_EDIT_SHOW_ALL_CHARACTOR, OnEditShowAllCharacter)
	ON_COMMAND(ID_EDIT_REMOVE_FROM_X_Y_LINE, OnEditRemoveFromXToYLine)
	ON_COMMAND(ID_EDIT_REMOVE_AFTER_LINE, OnEditRemoveAfterWordLine)
	ON_COMMAND(ID_EDIT_REMOVE_BEFORE_LINE, OnEditRemoveBeforWordLine)
	ON_COMMAND(ID_EDIT_INSERT_X_BEFORE_WORD_LINE, OnEditInsertBeforeWordLine)
	ON_COMMAND(ID_EDIT_INSERT_X_AFTER_WORD_LINE, OnEditInsertAfterWordLine)
	ON_COMMAND(ID_VIEW_INSERT_BETWEEN_LINE, OnEditInsertBetweenLines)
	ON_COMMAND(ID_EDIT_REMOVE_SPACE, OnEditRemoveSpace)
	ON_COMMAND(ID_EDIT_INSERT_X_AT_POSITION_LINE, OnEditInsertAtPositionLine)
	ON_COMMAND(ID_DOCUMENT_TO_INVERT_CASE, OnEditConvertToInvertCase)
	ON_COMMAND(ID_DOCUMENT_TO_RANDOM_CASE, OnEditConvertToRandomCase)
	ON_COMMAND(ID_EDIT_OPEN_FROM_SELECTION, OnEditOpenFromSelection)
	ON_COMMAND(ID_EDIT_REVEAL_PATH_FROM_SELECTION, OnEditRevealFromSelection)
	ON_COMMAND(ID_MARKDOWN_OPEN_PREVIEW, OnMarkdownOpenPreview)
	ON_UPDATE_COMMAND_UI(ID_MARKDOWN_OPEN_PREVIEW, OnUpdateMarkdownOpenPreview)
	ON_UPDATE_COMMAND_UI(ID_EDIT_SHOW_ALL_CHARACTOR, OnUpdateEditShowAllCharacter)
	ON_COMMAND(ID_CHANGE_TEXT_BIDIRECTIONAL, OnEditChangeBidirectional)
	ON_UPDATE_COMMAND_UI(ID_CHANGE_TEXT_BIDIRECTIONAL, OnUpdateEditChangeBidirectional)
	ON_COMMAND(ID_START_MONITER_FILE, OnOptionsStartMoniterFile)
	ON_UPDATE_COMMAND_UI(ID_START_MONITER_FILE, OnUpdateStartMoniterFile)
	ON_COMMAND(ID_EDIT_ALIGN_LEFT, OnOptionAlignLeft)
	ON_COMMAND(ID_EDIT_ALIGN_RIGHT, OnOptionAlignRight)
	ON_COMMAND(ID_EDIT_ALIGN_CENTER, OnOptionAlignCenter)
	ON_COMMAND(ID_EDIT_ALIGN_JUSTIFY, OnOptionAlignJustify)
	ON_COMMAND(ID_EDIT_ALIGN_LEFT_MOT_KEEP_LINE, OnOptionAlignLeftNotKeepLine)
	ON_COMMAND(ID_EDIT_ALIGN_RIGHT_MOT_KEEP_LINE, OnOptionAlignRightNotKeepLine)
	ON_COMMAND(ID_EDIT_ALIGN_CENTER_MOT_KEEP_LINE, OnOptionAlignCenterNotKeepLine)
	ON_COMMAND(ID_EDIT_ALIGN_JUSTIFY_MOT_KEEP_LINE, OnOptionAlignJustifyNotKeepLine)
	ON_COMMAND(ID_EDIT_SWAP_TWO_SELECTIONS, OnOptionsSwapTwoSelections)
	ON_COMMAND(ID_EDIT_CONVERT_BACKSLASH_TO_FOWARDSLASH, OnOptionsConvertBackSlashToForwardSlash)
	ON_COMMAND(ID_EDIT_CONVERT_FOWARDSLASH_TO_BACKSLASH, OnOptionsConvertForwardSlashToBackSlash)
	ON_COMMAND(ID_EDIT_CONVERT_BACKSLASH_TO_DOUBLESLASH, OnOptionsConvertBackSlashToDoubleSlash)
	ON_COMMAND(ID_VIEW_ZOOM_IN, OnOptionsSyncZoomInView)
	ON_COMMAND(ID_VIEW_ZOOM_OUT, OnOptionsSyncZoomOutView)
	ON_COMMAND(ID_VIEW_ZOOM_RESET, OnOptionsZoomResetView)
	ON_COMMAND(ID_EDIT_SYNC_SCROLL_VIEW, OnOptionsEnableSyncScrolling)
	ON_UPDATE_COMMAND_UI(ID_EDIT_SYNC_SCROLL_VIEW, OnUpdateOptionsSyncVerticalScrolling)
	ON_COMMAND(ID_TOOL_TO_BASE64, OnOptionsEncodeToBase64)
	ON_COMMAND(ID_TOOLS_CONVERT_TEXT_TO_HEXA, OnOptionsEncodeToHexa)
	ON_COMMAND(ID_TOOLS_CONVERT_TEXT_TO_DECIMAL, OnOptionsEncodeToDecimal)
	ON_COMMAND(ID_TOOLS_CONVERT_TEXT_TO_BINARY, OnOptionsEncodeToBinary)
	ON_COMMAND(ID_TOOLS_CONVERT_TEXT_TO_OCTA, OnOptionsEncodeToOcta)
	ON_COMMAND(ID_TOOL_FROM_BASE64, OnOptionsDecodeFromBase64)
	ON_COMMAND(ID_TOOLS_CONVERT_TEXT_FROM_HEXA, OnOptionsDecodeFromHexa)
	ON_COMMAND(ID_TOOLS_CONVERT_TEXT_FROM_DECIMAL, OnOptionsDecodeFromDecimal)
	ON_COMMAND(ID_TOOLS_CONVERT_TEXT_FROM_BINARY, OnOptionsDecodeFromBinary)
	ON_COMMAND(ID_TOOLS_CONVERT_TEXT_FROM_OCTA, OnOptionsDecodeFromOcta)
	ON_COMMAND(ID_EDIT_SCROLL_TO_CARET, OnOptionsScrollToCaret)

	// from debug menu

	// from terminal...
	ON_COMMAND(ID_RUN_SELECTED_TEXT, OnTerminalRunSelectedText)
	ON_UPDATE_COMMAND_UI(ID_RUN_SELECTED_TEXT, OnUpdateTerminalRunSelectedText)
	ON_COMMAND(ID_RUN_ACTIVE_FILE, OnTerminalRunActiveFile)
	ON_UPDATE_COMMAND_UI(ID_RUN_ACTIVE_FILE, OnUpdateTerminalRunActiveFile)
	ON_COMMAND(ID_RUN_ACTIVE_FILE_AS_ADMIN, OnTerminalRunActiveFileAsAdmin)
	ON_UPDATE_COMMAND_UI(ID_RUN_ACTIVE_FILE_AS_ADMIN, OnUpdateTerminalRunActiveFileAsAdmin)

	// from worker messages
	ON_MESSAGE(UMW_EDITOR_TEXT_MODIFIED, OnEditorTextModified)
	ON_MESSAGE(UMW_EDITOR_TAKE_FOCUS, OnEditorTakeFocus)
	ON_MESSAGE(UMW_UNDO_SELECTION_COMMIT, OnUndoSelectionCommit)
	ON_MESSAGE(UMW_UNDO_SELECTION_RESTORE, OnUndoSelectionRestore)

	// from Editor menu
	ON_COMMAND(ID_DOCUMENT_SHOW_MENU_SYSTEM, OnDocumentShowSystemMenu)
	ON_COMMAND(ID_DOCUMENT_COMPARE_SYNC, OnDocumentSelectToSync)
	ON_COMMAND(ID_DOCUMENT_EXPAND_BRACKETS, OnDocumentExpandAllBrackets)
	ON_COMMAND(ID_DOCUMENT_COLLAPSE_BRACKETS, OnDocumentCollapseAllBrackets)
	ON_COMMAND(ID_DOCUMENT_TOGGLE_CURRENT_BRACKET, OnDocumentToggleCurrentBracket)
	ON_COMMAND(ID_DOCUMENT_TOGGLE_ALL_BRACKETS, OnDocumentToggleAllBrackets)
	ON_COMMAND(ID_DOCUMENT_TOGGLE_BRACKETS_LEVEL_1, OnDocumentToggleBracketlevel1)
	ON_COMMAND(ID_DOCUMENT_TOGGLE_BRACKETS_LEVEL_2, OnDocumentToggleBracketlevel2)
	ON_COMMAND(ID_DOCUMENT_TOGGLE_BRACKETS_LEVEL_3, OnDocumentToggleBracketlevel3)
	ON_COMMAND(ID_DOCUMENT_TOGGLE_BRACKETS_LEVEL_4, OnDocumentToggleBracketlevel4)
	ON_COMMAND(ID_DOCUMENT_TOGGLE_BRACKETS_LEVEL_5, OnDocumentToggleBracketlevel5)
	ON_COMMAND(ID_DOCUMENT_TOGGLE_BRACKETS_LEVEL_6, OnDocumentToggleBracketlevel6)
	ON_COMMAND(ID_DOCUMENT_TOGGLE_BRACKETS_LEVEL_7, OnDocumentToggleBracketlevel7)
	ON_COMMAND(ID_DOCUMENT_TOGGLE_BRACKETS_LEVEL_8, OnDocumentToggleBracketlevel8)
	ON_COMMAND(ID_DOCUMENT_TOGGLE_BRACKETS_LEVEL_9, OnDocumentToggleBracketlevel9)
	ON_COMMAND(ID_DOCUMENT_SET_READ_ONLY, OnDocumentSetReadOnly)
	ON_UPDATE_COMMAND_UI(ID_DOCUMENT_SET_READ_ONLY, OnUpdateDocumentSetReadOnly)
	ON_COMMAND(ID_DOCUMENT_SET_EDIT_LARGE_FILE, OnDocumentSetLargeFileEditMode)
	ON_UPDATE_COMMAND_UI(ID_DOCUMENT_SET_EDIT_LARGE_FILE, OnUpdateDocumentSetLargeFileEditMode)
	ON_COMMAND(ID_DOCUMENT_HIDE_LINES, OnDocumentHideLines)
	ON_COMMAND(ID_DISPLAY_TAB_INDENT, OnViewDisplayTabIndentation)
	ON_UPDATE_COMMAND_UI(ID_DISPLAY_TAB_INDENT, OnUpdateDisplayTabIndentation)
	ON_COMMAND(ID_EDIT_EMPTY_CLIPBOARD, OnEmptyClipboard)
	ON_COMMAND(ID_SELECTION_TO_WORD, OnSelectionAddNextOccurrence)
	ON_COMMAND(ID_SELECTION_TO_QUOTE, OnOptionsIncreaseSelectionToQuote)
	ON_COMMAND(ID_SELECTION_TO_LINE, OnOptionsIncreaseSelectionToLine)
	ON_COMMAND(ID_EDIT_DELETE_LINE, OnOptionsDeleteLine)
	ON_COMMAND(ID_SELECTION_WITH_COLUMN_MODE, OnOptionsSelectionColumnMode)
	ON_COMMAND(ID_DELETE_LEFT_WORD, OnOptionsDeleteLeftWord)
	ON_COMMAND(ID_DELETE_RIGHT_WORD, OnOptionsDeleteRightWord)
	ON_COMMAND(ID_DELETE_TO_BEGIN_LINE, OnOptionsDeleteToBeginLine)
	ON_COMMAND(ID_DELETE_TO_END_LINE, OnOptionsDeleteToEndLine)
	ON_COMMAND(ID_EDIT_REMOVE_FROM_CHAR_X_Y_LINE, OnOptionsRemoveFromCharXToYInLine)
	ON_COMMAND(ID_LINE_TRANSPOSE, OnOptionsLineTranspose)
	ON_COMMAND(ID_SPLIT_SELECTION_INTO_LINES, OnOptionsSplitSelectionIntoLines)
	ON_COMMAND(ID_ADD_PREIVOUS_LINE_SELECTION, OnOptionsSelectionAddPreviousLine)
	ON_COMMAND(ID_ADD_NEXT_LINE_SELECTION, OnOptionsSelectionAddNextLine)
	ON_COMMAND(ID_INVERT_SELECTION, OnOptionsSelectionInvert)
	// VS Code style Selection menu (EditorViewSelection.cpp)
	ON_COMMAND(ID_SELECTION_EXPAND, OnSelectionExpand)
	ON_COMMAND(ID_SELECTION_SHRINK, OnSelectionShrink)
	ON_COMMAND(ID_SELECTION_COPY_LINE_UP, OnSelectionCopyLineUp)
	ON_COMMAND(ID_SELECTION_COPY_LINE_DOWN, OnSelectionCopyLineDown)
	ON_COMMAND(ID_SELECTION_ADD_CURSORS_TO_LINE_ENDS, OnSelectionAddCursorsToLineEnds)
	ON_COMMAND(ID_SELECTION_ADD_NEXT_OCCURRENCE, OnSelectionAddNextOccurrence)
	ON_COMMAND(ID_SELECTION_ADD_PREVIOUS_OCCURRENCE, OnSelectionAddPreviousOccurrence)
	ON_COMMAND(ID_SELECTION_SELECT_ALL_OCCURRENCES, OnSelectionSelectAllOccurrences)
	ON_COMMAND(ID_SELECTION_CTRL_CLICK_MULTI_CURSOR, OnSelectionToggleCtrlClickMultiCursor)
	ON_COMMAND(ID_LANGUAGE_MODE_SELECT, OnLanguageModeSelect)
	ON_UPDATE_COMMAND_UI(ID_EDIT_SELECT_ALL, OnUpdateSelectionReadCommand)
	ON_UPDATE_COMMAND_UI(ID_SELECTION_EXPAND, OnUpdateSelectionReadCommand)
	ON_UPDATE_COMMAND_UI(ID_SELECTION_SHRINK, OnUpdateSelectionShrink)
	ON_UPDATE_COMMAND_UI(ID_SELECTION_COPY_LINE_UP, OnUpdateSelectionEditCommand)
	ON_UPDATE_COMMAND_UI(ID_SELECTION_COPY_LINE_DOWN, OnUpdateSelectionEditCommand)
	ON_UPDATE_COMMAND_UI(ID_EDIT_MOVE_SELECTED_LINE_UP, OnUpdateSelectionMoveLineUp)
	ON_UPDATE_COMMAND_UI(ID_EDIT_MOVE_SELECTED_LINE_DOWN, OnUpdateSelectionMoveLineDown)
	ON_UPDATE_COMMAND_UI(ID_EDIT_DUPLICATE_SELECTION, OnUpdateSelectionEditCommand)
	ON_UPDATE_COMMAND_UI(ID_ADD_PREIVOUS_LINE_SELECTION, OnUpdateSelectionMultiCursorCommand)
	ON_UPDATE_COMMAND_UI(ID_ADD_NEXT_LINE_SELECTION, OnUpdateSelectionMultiCursorCommand)
	ON_UPDATE_COMMAND_UI(ID_SELECTION_ADD_CURSORS_TO_LINE_ENDS, OnUpdateSelectionMultiCursorCommand)
	ON_UPDATE_COMMAND_UI(ID_SELECTION_ADD_NEXT_OCCURRENCE, OnUpdateSelectionMultiCursorCommand)
	ON_UPDATE_COMMAND_UI(ID_SELECTION_ADD_PREVIOUS_OCCURRENCE, OnUpdateSelectionMultiCursorCommand)
	ON_UPDATE_COMMAND_UI(ID_SELECTION_SELECT_ALL_OCCURRENCES, OnUpdateSelectionMultiCursorCommand)
	ON_UPDATE_COMMAND_UI(ID_SELECTION_TO_WORD, OnUpdateSelectionMultiCursorCommand)
	ON_UPDATE_COMMAND_UI(ID_SELECTION_CTRL_CLICK_MULTI_CURSOR, OnUpdateSelectionCtrlClickMultiCursor)
	ON_UPDATE_COMMAND_UI(ID_SELECTION_WITH_COLUMN_MODE, OnUpdateSelectionColumnMode)

	// load auto complete data set from external resource
	ON_COMMAND(ID_DOCUMENT_ADD_AC_DATASET_FROM_FILE, OnAddAutoCompleteFromFile)
	ON_COMMAND(ID_DOCUMENT_ADD_AC_DATASET_FROM_FOLDER, OnAddAutoCompleteFromFolder)
	ON_COMMAND(ID_DOCUMENT_ADD_AC_DATASET_ENGLISH, OnAddAutoCompleteEnglishDataset)
	ON_COMMAND(ID_DOCUMENT_CLEAR_AC_DATASET, OnClearAutoCompleteDataset)

	ON_COMMAND(ID_EDIT_SPELL_CHECK, OnOptionsEditSpellChecker)
	ON_COMMAND(ID_EDIT_SPELL_CHECK_REPLACE, OnOptionsEditMisspelledReplaceWith)
	ON_UPDATE_COMMAND_UI(ID_EDIT_SPELL_CHECK, OnOptionsUpdateEditSpellChecker)
	ON_UPDATE_COMMAND_UI(ID_EDIT_SPELL_CHECK_REPLACE, OnUpdateSpellReplace)
	ON_COMMAND_RANGE(ID_SPELL_SUGGESTION_FIRST, ID_SPELL_SUGGESTION_LAST, OnSpellSuggestion)
	ON_COMMAND(ID_SPELL_ADD_TO_DICTIONARY, OnSpellAddToDictionary)
	ON_COMMAND(ID_SPELL_IGNORE_ALL, OnSpellIgnoreAll)
	ON_COMMAND(ID_EDIT_SPELL_LANGUAGE, OnSpellLanguage)

	// from Tools menu
	ON_COMMAND(ID_TOOL_CREATE_GUID, OnToolCreateGUID)
	ON_COMMAND(ID_TOOL_CREATE_MD5, OnToolCreateMd5)
	ON_COMMAND(ID_TOOL_CREATE_CRC, OnToolCreateCRC)
	ON_COMMAND(ID_TOOL_CREATE_SHA256, OnToolCreateSha256)
	ON_COMMAND(ID_TOOL_CREATE_SHA1, OnToolCreateSha1)
	ON_COMMAND(ID_TOOL_CREATE_TIMEDATE, OnOptionsGenerateTimeDate)


END_MESSAGE_MAP()

// CEditorView construction/destruction

CEditorView::~CEditorView()
{
}

BOOL CEditorView::PreCreateWindow(CREATESTRUCT& cs)
{
	return CViewBase::PreCreateWindow(cs);
}

// CEditorView drawing

int CEditorView::OnCreate(LPCREATESTRUCT lpCreateStruct)
{
	if (CViewBase::OnCreate(lpCreateStruct) == -1) return -1;
	CRect rectEditor;
	rectEditor.SetRectEmpty();
	m_EditorCtrl.Create(_T("VinaText Editor"), WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_EX_RTLREADING, rectEditor, this, ID_EDITOR_EDIT_CTRL);
	if (::IsWindow(m_EditorCtrl.GetSafeHwnd()) == NULL)
	{
		TRACE(_T("[Error] The VinaText editor not created."));
		return -1;
	}
	ApplyColumnSelectionKeymap(); // Shift+Arrow column selection mode and Ctrl+Shift+Alt+Arrow column keys
	m_Minimap.Create(this, &m_EditorCtrl);
	return 0;
}

void CEditorView::OnDraw(CDC* /*pDC*/)
{
	// the editor and the minimap cover the whole view
}

BOOL CEditorView::PreTranslateMessage(MSG * pMsg)
{
	// a new input message starts a new edit: record the cursors left by the previous multi-selection edit
	// (keeps one undo cursor state per edit even for bursts of posted WM_CHAR, e.g. from an IME)
	if (m_nUndoSelectionOpenToken >= 0)
	{
		OnUndoSelectionCommit(0, 0);
	}
	if (pMsg->message >= WM_MOUSEFIRST && pMsg->message <= WM_MOUSELAST && HandleSelectionMouseMessage(pMsg))
	{
		return TRUE;
	}
	switch (pMsg->message)
	{
		case WM_RBUTTONDOWN:
		{
			if ((GetKeyState(VK_CONTROL) & 0x8000))
			{
				// return TRUE to keep multiple carets when open context menu
				return TRUE;
			}
			else if ((GetKeyState(VK_SHIFT) & 0x8000))
			{
				OnDocumentShowSystemMenu();
				return TRUE;
			}
			break;
		}
		case WM_MOUSEWHEEL:
		{
			short sDelta = GET_WHEEL_DELTA_WPARAM(pMsg->wParam);
			if ((GetKeyState(VK_CONTROL) & 0x8000))
			{
				if (sDelta > 0) // wheel mouse up
				{
					OnOptionsSyncZoomInView();
				}
				else
				{
					OnOptionsSyncZoomOutView();
				}
				return TRUE;
			}
			else if ((GetKeyState(VK_SHIFT) & 0x8000))
			{
				if (sDelta > 0) // wheel mouse up
				{
					OnOptionsScrollLeftView();
				}
				else
				{
					OnOptionsScrollRightView();
				}
				return TRUE;
			}
			break; // Scintilla scrolls; with Synchronize Scrolling on, the other views follow (SCN_UPDATEUI)
		}
		case WM_MBUTTONDOWN:
		{
			OnOptionsScrollToCaret();
			return TRUE;
		}
		case WM_SYSKEYUP:
		case WM_KEYUP:
		{
			switch (pMsg->wParam)
			{
				case VK_MENU:
					// Alt was used for a shortcut or Alt+Click: do not activate the menu bar on release
					if (m_bAltComboUsed || m_EditorCtrl.IsMultiOrRectangleSelection())
					{
						m_bAltComboUsed = FALSE;
						m_EditorCtrl.SetFocus();
						return TRUE;
					}
					break;
			}
			break;
		}
		case WM_SYSKEYDOWN:
		case WM_KEYDOWN:
		{
			if (pMsg->hwnd == m_EditorCtrl.GetSafeHwnd() && HandleSelectionKeyMessage(pMsg))
			{
				return TRUE;
			}
			if (AfxGetMainWnd()->PreTranslateMessage(pMsg))
			{
				return TRUE;
			}
			else
			{
				switch (pMsg->wParam)
				{
				case 'R':
					if ((GetKeyState(VK_CONTROL) & 0x8000) && (GetKeyState(VK_SHIFT) & 0x8000))
					{
						OnEditChangeBidirectional();
						return TRUE;
					}
					else if (GetKeyState(VK_CONTROL) & 0x8000)
					{
						OnOptionsToReverseText();
						return TRUE;
					}
					break;
				case 'C':
					if ((GetKeyState(VK_CONTROL) & 0x8000) && (GetKeyState(VK_SHIFT) & 0x8000))
					{
						OnEditComment();
						return TRUE;
					}
					break;
				case 'V':
					if ((GetKeyState(VK_CONTROL) & 0x8000) && (GetKeyState(VK_SHIFT) & 0x8000))
					{
						OnPasteWithDoubleQuote();
						return TRUE;
					}
					break;
				case 'X':
					if ((GetKeyState(VK_CONTROL) & 0x8000) && (GetKeyState(VK_SHIFT) & 0x8000))
					{
						OnEditUnComment();
						return TRUE;
					}
					break;
				case 'M':
					if ((GetKeyState(VK_CONTROL) & 0x8000) && (GetKeyState(VK_SHIFT) & 0x8000))
					{
						OnDocumentToggleAllBrackets();
						return TRUE;
					}
					else if ((GetKeyState(VK_CONTROL) & 0x8000))
					{
						OnDocumentToggleCurrentBracket();
						return TRUE;
					}
					break;
				case 'I':
					if ((GetKeyState(VK_CONTROL) & 0x8000) && (GetKeyState(VK_SHIFT) & 0x8000))
					{
						OnOptionsSelectionInvert();
						return TRUE;
					}
					else if ((GetKeyState(VK_CONTROL) & 0x8000))
					{
						OnEditConvertToInvertCase();
						return TRUE;
					}
					break;
				case 'J':
					// Ctrl+Shift+J was Format Document (removed): swallow it, otherwise it toggles read-only below
					// or is translated to a line feed control character that Scintilla inserts
					if ((GetKeyState(VK_CONTROL) & 0x8000) && (GetKeyState(VK_SHIFT) & 0x8000))
					{
						return TRUE;
					}
					if ((GetKeyState(VK_CONTROL) & 0x8000))
					{
						OnDocumentSetReadOnly();
						return TRUE;
					}
					break;
				case 'S':
					if ((GetKeyState(VK_CONTROL) & 0x8000) && (GetKeyState(VK_SHIFT) & 0x8000))
					{
						DoFileSaveAs();
						return TRUE;
					}
					break;
				case 'L':
					if ((GetKeyState(VK_CONTROL) & 0x8000))
					{
						OnOptionsIncreaseSelectionToLine();
						return TRUE;
					}
					else if ((GetKeyState(VK_MENU) & 0x8000))
					{
						OnOptionsSplitSelectionIntoLines();
						return TRUE;
					}
					break;
				case 'K':
					if ((GetKeyState(VK_CONTROL) & 0x8000) && (GetKeyState(VK_SHIFT) & 0x8000))
					{
						OnBlockUnComment();
						return TRUE;
					}
					else if ((GetKeyState(VK_CONTROL) & 0x8000))
					{
						OnBlockComment();
						return TRUE;
					}
					else if ((GetKeyState(VK_MENU) & 0x8000))
					{
						OnToggleComment();
						return TRUE;
					}
					break;
				case 'G':
					if (GetKeyState(VK_CONTROL) & 0x8000)
					{
						OnOptionGotoline();
						return TRUE;
					}
					break;
				case 'Q':
					if ((GetKeyState(VK_CONTROL) & 0x8000))
					{
						OnEditShowAllCharacter();
						return TRUE;
					}
					break;
				case 'A':
					if ((GetKeyState(VK_CONTROL) & 0x8000) && (GetKeyState(VK_SHIFT) & 0x8000))
					{
						CString strSelectedWord = m_EditorCtrl.GetSelectedText();
						if (strSelectedWord.IsEmpty())
						{
							OnOptionsIncreaseSelectionToQuote();
						}
						else if (strSelectedWord.GetLength() < m_EditorCtrl.GetTextLength())
						{
							SelectAllOccurrences(strSelectedWord, SCFIND_NONE);
						}
						return TRUE;
					}
					else if ((GetKeyState(VK_MENU) & 0x8000))
					{
						OnOptionsToggleAutoComplete();
						return TRUE;
					}
					break;
				case VK_OEM_102:
					if ((GetKeyState(VK_CONTROL) & 0x8000))
					{
						OnOptionsIncreaseSelectionToPartRight();
						return TRUE;
					}
					break;
				case VK_RETURN:
					if (AppSettingMgr.m_bEnableProcessIndentationTab && AppUtils::IsLanguageSupportLexer(m_CurrentDocLanguage) && !m_bEnableLargeFileEditMode && m_EditorCtrl.GetSelectionNumber() == SINGLE_SELECTION)
					{
						AutoIndentationText();
					}
					break;
				case VK_SPACE:
					if (GetKeyState(VK_CONTROL) & 0x8000)
					{
						OnShowCompletions();
						return TRUE;
					}
					break;
				case VK_BACK:
					m_bBackSpaceKeyDown = TRUE;
					break;
				}
			}
		}
		break;
	}
	return CViewBase::PreTranslateMessage(pMsg);
}

void CEditorView::OnInitialUpdate()
{
	CViewBase::OnInitialUpdate();
	CMainFrame* pFrame = AppUtils::GetMainFrame();
	if (!pFrame) return;
	CEditorDoc *pDoc = GetEditorDocument();
	if (!pDoc) return;
	// view will create an empty editor when path file does not exist, so do not need to check path exist
	CString strEditorPathName = pDoc->GetPathName();

	if (strEditorPathName.IsEmpty())
	{
		pDoc->AssignUntitledTitle(); // keeps the number when the view is initialized again
		// set default new file eol
		m_EditorCtrl.DoCommand(SCI_SETEOLMODE, AppSettingMgr.m_DefaultFileEOL);
		// however the document was made (Ctrl+N, menus, a double click on the tab bar, a new tab group, the last tab
		// closed, start-up), typing and Ctrl+V go into its editor
		RequestEditorFocus();
	}
	else
	{
		// load file content to editor
		const bool bWasLargeFileMode = m_EditorCtrl.IsLargeFileMode();
		m_EditorCtrl.LoadFile(strEditorPathName, m_encodingUser);
		pDoc->SetModifiedFlag(FALSE); // disable save file when file path exist
		m_bEnableLargeFileEditMode = m_EditorCtrl.IsLargeFileMode();
		if (m_bEnableLargeFileEditMode && !bWasLargeFileMode)
		{
			Log::Write(Log::Level::Info, Log::Component::Editor, AfxCStringFormat(_T("%s is %d MB or more: opened in large file mode (no syntax highlighting, folding, word wrap, autocomplete, automatic indentation or word highlighting). Edit > Large File Edit Mode turns it off."),
				(LPCTSTR)strEditorPathName, AppSettingMgr.m_nLargeFileThresholdMB));
		}
	}

	// set the modification notifications
	m_EditorCtrl.SetModEventMask(SCI_MODEVENTMASK_FULL);

	// init editor style
	CLanguageDatabase* pDatabase = pDoc->GetDocLanguageDatabase();
	if (!pDatabase) return;
	m_EditorCtrl.InitilizeSetting(pDatabase);
	m_EditorCtrl.ResetUndoSavePoint();
	m_EditorCtrl.ResetMapUndoRedoSelection();
	m_Minimap.OnDocumentLoaded(); // loaded or reloaded: no changed lines
	m_LangKeywordDataset = AppUtils::SplitterCString(pDatabase->GetLanguageKeyWords(), " ");

	// update MDI tab Icon
	if (m_EditorCtrl.IsReadOnlyEditor())
	{
		m_bDocumentReadOnly = TRUE;
		pFrame->PostMessage(WM_COMMAND, (WPARAM)UMW_SET_READ_ONLY_TAB_MDI);
		pFrame->PostMessage(WM_COMMAND, (WPARAM)UMW_SET_COLOR_ACTIVE_TAB_MDI);
	}

	// check last write time point
	UpdateFileLastWriteTime(strEditorPathName);

	// return previous state
	if (AppSettingMgr.m_bKeepPreviousEditorState && PathFileExists(strEditorPathName))
	{
		RecentEditorInfo info = AppSettingMgr.GetRecentEditorCaretInfo(strEditorPathName);
		if (!info._nWrapMode)
		{
			m_EditorCtrl.SetFirstVisibleLine(info._nFirstVisibleLine);
			m_EditorCtrl.SetCurrentAnchor(info._nCurrentPosition);
			m_EditorCtrl.SetCurrentPosition(info._nCurrentPosition);
			m_bAlreadyRestoreState = TRUE;
		}
	}
}

void CEditorView::OnActivateView(BOOL bActivate, CView * pActivateView, CView * pDeactiveView)
{
	CMainFrame* pFrame = AppUtils::GetMainFrame();
	if (!pFrame) return;
	CView::OnActivateView(bActivate, pActivateView, pDeactiveView);
	DetectCurrentDocLanguage();
	if (AppSettingMgr.m_bRevealExplorerWhenSwitchFile)
	{
		pFrame->OnOpenFileExplorer();
	}
	if (AppUtils::GetMainFrame()->GetQuickSearchDialog())
		pFrame->QuickSearchDialogChangedActiveTab();
	pFrame->PostMessage(WM_COMMAND, (WPARAM)UMW_SET_READ_ONLY_TAB_MDI);
	pFrame->PostMessage(WM_COMMAND, (WPARAM)UMW_SET_COLOR_ACTIVE_TAB_MDI);
}

CString CEditorView::DetectCurrentDocLanguage()
{
	if (m_czLexerFromFile != m_EditorCtrl.GetLexerName())
	{
		m_strCurrentDocLanguageName.Empty();
		m_czLexerFromFile = m_EditorCtrl.GetLexerName();
		m_bChangedExtensionFile = TRUE;
	}
	else
	{
		m_bChangedExtensionFile = FALSE; return m_strCurrentDocLanguageName;
	}
	if (m_czLexerFromFile == "c")
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_C;
		m_strCurrentDocLanguageName = _T("C");
	}
	else if (m_czLexerFromFile == "cpp")
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_CPP;
		m_strCurrentDocLanguageName = _T("C++");
	}
	else if (m_czLexerFromFile == "python")
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_PYTHON;
		m_strCurrentDocLanguageName = _T("Python");
	}
	else if (m_czLexerFromFile == "cs")
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_CSHAPE;
		m_strCurrentDocLanguageName = _T("C#");
	}
	else if (m_czLexerFromFile == "batch")
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_BATCH;
		m_strCurrentDocLanguageName = _T("Batch Script");
	}
	else if (m_czLexerFromFile == "pascal")
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_PASCAL;
		m_strCurrentDocLanguageName = _T("Pascal");
	}
	else if (m_czLexerFromFile == "java")
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_JAVA;
		m_strCurrentDocLanguageName = _T("Java");
	}
	else if (m_czLexerFromFile == "javascript")
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_JAVASCRIPT;
		m_strCurrentDocLanguageName = _T("Javascript");
	}
	else if (m_czLexerFromFile == "phpscript")
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_PHP;
		m_strCurrentDocLanguageName = _T("PHP");
	}
	else if (m_czLexerFromFile == "sql")
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_SQL;
		m_strCurrentDocLanguageName = _T("SQL");
	}
	else if (m_czLexerFromFile == "vb")
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_VISUALBASIC;
		m_strCurrentDocLanguageName = _T("Visual Basic");
	}
	else if (m_czLexerFromFile == "asm")
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_ASSEMBLY;
		m_strCurrentDocLanguageName = _T("Asm");
	}
	else if (m_czLexerFromFile == "inno")
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_INNOSETTUP;
		m_strCurrentDocLanguageName = _T("Innosetup Script");
	}
	else if (m_czLexerFromFile == "perl")
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_PERL;
		m_strCurrentDocLanguageName = _T("Perl");
	}
	else if (m_czLexerFromFile == "golang")
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_GOLANG;
		m_strCurrentDocLanguageName = _T("GoLang");
	}
	else if (m_czLexerFromFile == "rust")
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_RUST;
		m_strCurrentDocLanguageName = _T("Rust");
	}
	else if (m_czLexerFromFile == "ruby")
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_RUBY;
		m_strCurrentDocLanguageName = _T("Ruby");
	}
	else if (m_czLexerFromFile == "matlab")
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_MATLAB;
		m_strCurrentDocLanguageName = _T("Matlab");
	}
	else if (m_czLexerFromFile == "tcl")
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_TCL;
		m_strCurrentDocLanguageName = _T("TCL Script");
	}
	else if (m_czLexerFromFile == "autoit")
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_AUTOIT;
		m_strCurrentDocLanguageName = _T("AutoIT Script");
	}
	else if (m_czLexerFromFile == "verilog")
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_VERILOG;
		m_strCurrentDocLanguageName = _T("Verilog");
	}
	else if (m_czLexerFromFile == "r")
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_R;
		m_strCurrentDocLanguageName = _T("R Language");
	}
	else if (m_czLexerFromFile == "powershell")
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_POWERSHELL;
		m_strCurrentDocLanguageName = _T("PowerShell");
	}
	else if (m_czLexerFromFile == "hypertext")
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_HTML;
		m_strCurrentDocLanguageName = _T("HTML");
	}
	else if (m_czLexerFromFile == "xml")
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_XML;
		m_strCurrentDocLanguageName = _T("XML");
	}
	else if (m_czLexerFromFile == "kix")
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_JSON;
		m_strCurrentDocLanguageName = _T("JSON");
	}
	else if (m_czLexerFromFile == "markdown")
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_MARKDOWN;
		m_strCurrentDocLanguageName = _T("Markdown Script");
	}
	else if (m_czLexerFromFile == "typescript")
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_TYPESCRIPT;
		m_strCurrentDocLanguageName = _T("Typescript");
	}
	else if (m_czLexerFromFile == "protobuf")
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_PROTOBUF;
		m_strCurrentDocLanguageName = _T("Google Protobuf");
	}
	else if (m_czLexerFromFile == "css")
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_CSS;
		m_strCurrentDocLanguageName = _T("CSS");
	}
	else if (m_czLexerFromFile == "FLEXlm")
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_FLEXLM;
		m_strCurrentDocLanguageName = _T("FLEXlm Script");
	}
	else if (m_czLexerFromFile == "freebasic")
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_FREEBASIC;
		m_strCurrentDocLanguageName = _T("FreeBASIC");
	}
	else if (m_czLexerFromFile == "makefile")
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_MAKEFILE;
		m_strCurrentDocLanguageName = _T("Makefile Script");
	}
	else if (m_czLexerFromFile == "cmake")
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_CMAKE;
		m_strCurrentDocLanguageName = _T("CMake Script");
	}
	else if (m_czLexerFromFile == "vcxproj")
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_VCXPROJECT;
		m_strCurrentDocLanguageName = _T("Visual Studio Project");
	}
	else
	{
		m_CurrentDocLanguage = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_TEXT;
		m_strCurrentDocLanguageName = AppUtils::GetFileTypeByExtension(m_EditorCtrl.GetFileExtension());
	}
	// display name of the language definition
	if (const Syntax::LanguageDefinition* pLanguage = m_EditorCtrl.GetSyntaxLanguage())
	{
		m_strCurrentDocLanguageName = Syntax::FromUtf8(pLanguage->displayName);
	}
	return m_strCurrentDocLanguageName;
}

BOOL CEditorView::CHAR_ADDED_PROCESSOR(SCNotification * pScinNotification)
{
	int nCloser = 0;
	if ((pScinNotification->ch == '{' || pScinNotification->ch == '[' || pScinNotification->ch == '(') && !GetAutoClosingPair(pScinNotification->ch, nCloser))
	{
		return TRUE; // not an auto-closing pair of this language (or inside a comment/string)
	}
	if (m_EditorCtrl.GetSelectionNumber() == SINGLE_SELECTION)
	{
		if (pScinNotification->ch == '{')
		{
			int lcurPos = m_EditorCtrl.GetCurrentPosition();
			int nChar = m_EditorCtrl.GetCharacterAtPosition(lcurPos);
			if (nChar == '\t' || nChar == '\n' || nChar == '\r' || nChar == ' ' || nChar == ')' || nChar == '}' || nChar == ']' || lcurPos == m_EditorCtrl.GetTextLength())
			{
				m_EditorCtrl.InsertText(_T("}"), lcurPos);
				return FALSE;
			}
		}
		else if (pScinNotification->ch == '[')
		{
			int lcurPos = m_EditorCtrl.GetCurrentPosition();
			int nChar = m_EditorCtrl.GetCharacterAtPosition(lcurPos);
			if (nChar == '\t' || nChar == '\n' || nChar == '\r' || nChar == ' ' || nChar == ')' || nChar == '}' || nChar == ']' || lcurPos == m_EditorCtrl.GetTextLength())
			{
				m_EditorCtrl.InsertText(_T("]"), lcurPos);
				return FALSE;
			}
		}
		else if (pScinNotification->ch == '(')
		{
			int lcurPos = m_EditorCtrl.GetCurrentPosition();
			int nChar = m_EditorCtrl.GetCharacterAtPosition(lcurPos);
			if (nChar == '\t' || nChar == '\n' || nChar == '\r' || nChar == ' ' || nChar == ')' || nChar == '}' || nChar == ']' || lcurPos == m_EditorCtrl.GetTextLength())
			{
				m_EditorCtrl.InsertText(_T(")"), lcurPos);
				return FALSE;
			}
		}
	}
	return TRUE;
}

void CEditorView::OnTimer(UINT_PTR nIDEvent)
{
	if (nIDEvent == EDITOR_FOCUS_TIMER)
	{
		if (!TakeEditorFocusIfFree() || --m_nFocusRetries <= 0)
		{
			KillTimer(EDITOR_FOCUS_TIMER);
			m_nFocusRetries = 0;
		}
		return;
	}
	if (nIDEvent == START_MONITER_FILE_TIMER)
	{
		if (!m_bIsWatchFileProcessing)
		{
			WatchFileSystemState();
		}
	}
	else if (nIDEvent == START_SPELL_CHECKER_TIMER)
	{
		if (m_bEnableSpellChecker)
		{
			KillTimer(START_SPELL_CHECKER_TIMER);
			if (!m_bEnableLargeFileEditMode) StartSpellChecker();
		}
	}
	CViewBase::OnTimer(nIDEvent);
}

void CEditorView::OnContextMenu(CWnd* /* pWnd */, CPoint point)
{
	CEditorDoc *pDoc = GetEditorDocument();
	ASSERT(pDoc);
	if (!pDoc) return;

	CMenu menu;
	if (menu.LoadMenu(IDR_EDITOR_POPUP))
	{
		CMenu* pSubMenu = menu.GetSubMenu(0);
#pragma warning(suppress: 26496)
		AFXASSUME(pSubMenu != NULL);
		if (!pSubMenu) return;

		CString stSelectedScript = m_EditorCtrl.GetSelectedText().Trim();

		CLanguageDatabase* pDatabase = GetLanguageDatabase();
		if (pDatabase && (pDatabase->GetLanguageCommentEnd().IsEmpty() &&
			pDatabase->GetLanguageCommentStart().IsEmpty() &&
			pDatabase->GetLanguageCommentSymbol().IsEmpty())
			|| m_EditorCtrl.IsReadOnlyEditor())
		{
			pSubMenu->DeleteMenu(ID_EDITOR_COMMENT, MF_BYCOMMAND);
			pSubMenu->DeleteMenu(ID_EDITOR_UNCOMMENT, MF_BYCOMMAND);
		}

		if (!PathFileExists(stSelectedScript))
		{
			pSubMenu->DeleteMenu(ID_EDIT_OPEN_FROM_SELECTION, MF_BYCOMMAND);
			pSubMenu->DeleteMenu(ID_EDIT_REVEAL_PATH_FROM_SELECTION, MF_BYCOMMAND);
		}
		if (!MarkdownPreview::IsMarkdownDocument(pDoc))
		{
			pSubMenu->DeleteMenu(ID_MARKDOWN_OPEN_PREVIEW, MF_BYCOMMAND);
		}
		if (pSubMenu->GetMenuItemCount() > 0 && pSubMenu->GetMenuItemID(0) == 0)
		{
			pSubMenu->DeleteMenu(0, MF_BYPOSITION); // no separator at the top
		}

		if (!PathFileExists(pDoc->GetPathName()))
		{
			pSubMenu->DeleteMenu(ID_DOCUMENT_SHOW_MENU_SYSTEM, MF_BYCOMMAND);
			pSubMenu->DeleteMenu(ID_DOCUMENT_FILE_SUMMARY, MF_BYCOMMAND);
		}

		if (!m_bEnableSpellChecker)
		{
			pSubMenu->DeleteMenu(ID_EDIT_SPELL_CHECK_REPLACE, MF_BYCOMMAND);
		}
		AddSpellingSuggestionsToMenu(pSubMenu, point);
		MenuUtils::Tidy(pSubMenu);

		m_EditorCtrl.SetContextMenuPopupFlag(TRUE);
		// system menu style
		IconMgr.ApplyToMenu(pSubMenu->GetSafeHmenu()); // icons of the active icon theme
		// the main frame owns the menu: it updates the enabled/checked states and routes the commands to this view
		if (point.x == -1 && point.y == -1)
		{
			const sptr_t pos = m_EditorCtrl.DoCommand(SCI_GETCURRENTPOS);
			point.x = static_cast<int>(m_EditorCtrl.DoCommand(SCI_POINTXFROMPOSITION, 0, pos));
			point.y = static_cast<int>(m_EditorCtrl.DoCommand(SCI_POINTYFROMPOSITION, 0, pos));
			m_EditorCtrl.ClientToScreen(&point);
		}
		pSubMenu->TrackPopupMenu(TPM_LEFTALIGN | TPM_RIGHTBUTTON, point.x, point.y, AppUtils::GetMainFrame());
		m_EditorCtrl.SetContextMenuPopupFlag(FALSE);
	}
	SetFocus();
}

BOOL CEditorView::SaveFileAndInitilizeEditor(const CString& szPath)
{
	BOOL bSaveResult = m_EditorCtrl.SaveFile(szPath);
	if (bSaveResult && !TemporarySettings.m_bIsClosingMainFrame)
	{
		DetectCurrentDocLanguage();
		CLanguageDatabase* pDatabase = GetLanguageDatabase();
		if (pDatabase)
		{
			m_EditorCtrl.InitilizeSetting(pDatabase);
			if (m_bChangedExtensionFile)
			{
				m_LangKeywordDataset = AppUtils::SplitterCString(pDatabase->GetLanguageKeyWords(), " ");
				if (m_czLexerFromFile.IsEmpty())
				{
					m_LangKeywordDataset.clear();
				}
				m_SpellChecker.SetKeywords(m_LangKeywordDataset);
			}
		}
		// update modified time
		UpdateFileLastWriteTime(szPath);
		m_bExternalChangeKept = FALSE;
		m_bFileMissingKept = FALSE;
	}
	return bSaveResult;
}

void CEditorView::Replace4SpacesByTab(BOOL bTabToSpace)
{
	// the selected lines, else every line
	EditCommandLines([bTabToSpace](std::vector<CString>& lines)
	{
		for (CString& line : lines)
		{
			if (bTabToSpace) line.Replace(_T("\t"), _T("    "));
			else line.Replace(_T("    "), _T("\t"));
		}
	});
}

void CEditorView::OnEditComment()
{
	CommentEachSelection([this]() { return BlockComment(BLOCK_COMMENT_OPERATION::COMMENT_ACTION); }, TRUE);
}

void CEditorView::OnEditUnComment()
{
	CommentEachSelection([this]() { return BlockComment(BLOCK_COMMENT_OPERATION::UNCOMMENT_ACTION); }, TRUE);
}

void CEditorView::OnUpdateEditUnComment(CCmdUI * pCmdUI)
{
	UpdateEditCommandComment(pCmdUI);
}

void CEditorView::OnUpdateEditComment(CCmdUI * pCmdUI)
{
	UpdateEditCommandComment(pCmdUI);
}

void CEditorView::OnToggleComment()
{
	CommentEachSelection([this]() { return BlockComment(BLOCK_COMMENT_OPERATION::TOGGLE_ACTION); }, TRUE);
}

void CEditorView::OnBlockComment()
{
	CommentEachSelection([this]() { return Comment(); }, FALSE);
}

void CEditorView::OnBlockUnComment()
{
	CommentEachSelection([this]() { return UnComment(); }, FALSE);
}

// Runs a comment operation written for one selection on every selection of a multiple selection.
// Selections are processed from the bottom of the document to the top, so an edit never moves a selection that is
// still to be processed; selections already processed are moved by the length change of each later edit.
// Line based operations handle each line once (selections sharing lines are handled with the lower one).
BOOL CEditorView::CommentEachSelection(const std::function<BOOL()>& operation, BOOL bLineBased)
{
	const int nSelections = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETSELECTIONS));
	if (nSelections <= 1 || m_EditorCtrl.DoCommand(SCI_SELECTIONISRECTANGLE) || m_EditorCtrl.IsReadOnlyEditor())
	{
		return operation();
	}
	struct Range { Sci_Position anchor; Sci_Position caret; bool main; };
	std::vector<Range> ranges;
	const int nMain = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETMAINSELECTION));
	for (int i = 0; i < nSelections; ++i)
	{
		ranges.push_back({ static_cast<Sci_Position>(m_EditorCtrl.DoCommand(SCI_GETSELECTIONNANCHOR, i)),
			static_cast<Sci_Position>(m_EditorCtrl.DoCommand(SCI_GETSELECTIONNCARET, i)), i == nMain });
	}
	std::sort(ranges.begin(), ranges.end(), [](const Range& a, const Range& b)
		{ return (std::min)(a.anchor, a.caret) > (std::min)(b.anchor, b.caret); });

	BOOL bResult = FALSE;
	std::vector<Range> done;
	Sci_Position lastFirstLine = -1;
	m_EditorCtrl.BeginUndoTransactions();
	for (const Range& range : ranges)
	{
		const Sci_Position start = (std::min)(range.anchor, range.caret);
		const Sci_Position end = (std::max)(range.anchor, range.caret);
		const Sci_Position firstLine = static_cast<Sci_Position>(m_EditorCtrl.DoCommand(SCI_LINEFROMPOSITION, start));
		Sci_Position endLine = static_cast<Sci_Position>(m_EditorCtrl.DoCommand(SCI_LINEFROMPOSITION, end));
		if (endLine > firstLine && end == static_cast<Sci_Position>(m_EditorCtrl.DoCommand(SCI_POSITIONFROMLINE, endLine)))
		{
			--endLine;
		}
		if (bLineBased && lastFirstLine >= 0 && endLine >= lastFirstLine)
		{
			continue; // its lines were handled together with a selection below
		}
		const Sci_Position lengthBefore = static_cast<Sci_Position>(m_EditorCtrl.DoCommand(SCI_GETLENGTH));
		m_EditorCtrl.DoCommand(SCI_SETSEL, range.anchor, range.caret);
		if (operation()) bResult = TRUE;
		const Sci_Position delta = static_cast<Sci_Position>(m_EditorCtrl.DoCommand(SCI_GETLENGTH)) - lengthBefore;
		for (Range& previous : done)
		{
			previous.anchor += delta;
			previous.caret += delta;
		}
		done.push_back({ static_cast<Sci_Position>(m_EditorCtrl.DoCommand(SCI_GETANCHOR)),
			static_cast<Sci_Position>(m_EditorCtrl.DoCommand(SCI_GETCURRENTPOS)), range.main });
		lastFirstLine = firstLine;
	}
	m_EditorCtrl.EndUndoTransactions();

	// restore every selection; the main selection stays the main one
	for (size_t i = 0; i < done.size(); ++i)
	{
		if (i == 0) m_EditorCtrl.DoCommand(SCI_SETSELECTION, done[i].caret, done[i].anchor);
		else m_EditorCtrl.DoCommand(SCI_ADDSELECTION, done[i].caret, done[i].anchor);
	}
	for (size_t i = 0; i < done.size(); ++i)
	{
		if (done[i].main) m_EditorCtrl.DoCommand(SCI_SETMAINSELECTION, i);
	}
	return bResult;
}

void CEditorView::UpdateEditCommandComment(CCmdUI * pCmdUI)
{
	CLanguageDatabase* pDatabase = GetLanguageDatabase();
	if (pDatabase && (pDatabase->GetLanguageCommentEnd().IsEmpty() &&
		pDatabase->GetLanguageCommentStart().IsEmpty() &&
		pDatabase->GetLanguageCommentSymbol().IsEmpty())
		|| m_EditorCtrl.IsReadOnlyEditor())
	{
		pCmdUI->Enable(FALSE);
	}
	else
	{
		pCmdUI->Enable(TRUE);
	}
}

void CEditorView::OnUpdateEditToggleComment(CCmdUI * pCmdUI)
{
	UpdateEditCommandComment(pCmdUI);
}

void CEditorView::OnUpdateEditBlockComment(CCmdUI * pCmdUI)
{
	UpdateEditCommandComment(pCmdUI);
}

void CEditorView::OnUpdateEditBlockUnComment(CCmdUI * pCmdUI)
{
	UpdateEditCommandComment(pCmdUI);
}

BOOL CEditorView::BlockComment(BLOCK_COMMENT_OPERATION blockCommentOperation)
{
#if 0
	auto pLangDatabase = GetLanguageDatabase();
	if (!pLangDatabase) return;
	CString strCommentSymbol = pLangDatabase->GetLanguageCommentSymbol().Trim();
	if (strCommentSymbol.IsEmpty()) return;

	m_EditorCtrl.BeginUndoTransactions();

	CString strInput = m_EditorCtrl.GetSelectedText();
	if (strInput.IsEmpty())
	{
		int nCurrentLine = m_EditorCtrl.GetCurrentLine();
		m_EditorCtrl.GetTextFromLine(nCurrentLine, strInput);
		CString strTemp = strInput;
		if (strTemp.Trim().IsEmpty()) return;
		int pos0 = m_EditorCtrl.GetLineStartPosition(nCurrentLine - 1);
		int pos1 = AppUtils::FindFirstCharacterNotOf(strInput, _T(" \t"));
		m_EditorCtrl.InsertText(strCommentSymbol, pos0 + pos1);
	}
	else
	{
		int lStartPos = m_EditorCtrl.GetSelectionStartPosition();
		int lEndPos = m_EditorCtrl.GetSelectionEndPosition();
		int lLineStart = m_EditorCtrl.GetLineFromPosition(lStartPos);
		int lLineEnd = m_EditorCtrl.GetLineFromPosition(lEndPos);

		for (int i = lLineStart; i <= lLineEnd; ++i)
		{
			CString strCurLineText;
			m_EditorCtrl.GetTextFromLine(i + 1, strCurLineText);
			CString strTemp = strCurLineText;
			if (strTemp.Trim().IsEmpty()) continue;
			int pos0 = m_EditorCtrl.GetLineStartPosition(i);
			int pos1 = AppUtils::FindFirstCharacterNotOf(strCurLineText, _T(" \t"));
			m_EditorCtrl.InsertText(strCommentSymbol, pos0 + pos1);
		}
	}
	m_EditorCtrl.EndUndoTransactions();
#endif

	if (m_EditorCtrl.IsReadOnlyEditor()) return FALSE;

	auto pLangDatabase = GetLanguageDatabase();
	if (!pLangDatabase) return FALSE;

	const TCHAR *commentStart;
	const TCHAR *commentEnd;
	CString symbolStart;
	CString symbolEnd;

	const TCHAR *commentLineSymbol;
	CString symbol;

	bool isSingleLineAdvancedMode = false;

	commentLineSymbol = pLangDatabase->GetLanguageCommentSymbol();
	commentStart = pLangDatabase->GetLanguageCommentStart();
	commentEnd = pLangDatabase->GetLanguageCommentEnd();

	if ((!commentLineSymbol) || (!commentLineSymbol[0]) || (commentLineSymbol == NULL))
	{
		if (!(!commentStart || !commentStart[0] || commentStart == NULL || !commentEnd || !commentEnd[0] || commentEnd == NULL))
		{
			if (blockCommentOperation == BLOCK_COMMENT_OPERATION::COMMENT_ACTION)
			{
				isSingleLineAdvancedMode = true;
			}
			else if (blockCommentOperation == BLOCK_COMMENT_OPERATION::UNCOMMENT_ACTION)
			{
				// languages without a line comment: remove "/* line */" per line like Add Comment adds it;
				// when no line was commented that way, the stream uncomment below (UnComment) is tried
				isSingleLineAdvancedMode = true;
			}
			else if (blockCommentOperation == BLOCK_COMMENT_OPERATION::TOGGLE_ACTION)
			{
				isSingleLineAdvancedMode = true;
			}
			else
				return FALSE;
		}
		else
			return FALSE;
	}

#if 0
	auto pLangDatabase = GetLanguageDatabase();
	if (!pLangDatabase) return;
	CString strCommentBlockStart = pLangDatabase->GetLanguageCommentStart().Trim();
	CString strCommentBlockEnd = pLangDatabase->GetLanguageCommentEnd().Trim();
	if (strCommentBlockStart.IsEmpty() || strCommentBlockEnd.IsEmpty()) return;

	m_EditorCtrl.BeginUndoTransactions();

	CString strInput = m_EditorCtrl.GetSelectedText();
	if (strInput.IsEmpty())
	{
		int nCurrentLine = m_EditorCtrl.GetCurrentLine();
		m_EditorCtrl.GetTextFromLine(nCurrentLine, strInput);
		CString strTemp = strInput;
		if (strTemp.Trim().IsEmpty()) return;
		int pos0 = m_EditorCtrl.GetLineStartPosition(nCurrentLine - 1);
		int pos1 = AppUtils::FindFirstCharacterNotOf(strInput, _T(" \t"));
		int pos2 = m_EditorCtrl.GetLineEndPosition(nCurrentLine - 1);
		m_EditorCtrl.InsertText(strCommentBlockStart, pos0 + pos1);
		m_EditorCtrl.InsertText(strCommentBlockEnd, pos2 + 2);
	}
	else
	{
		int lStartPos = m_EditorCtrl.GetSelectionStartPosition();
		int lEndPos = m_EditorCtrl.GetSelectionEndPosition();
		m_EditorCtrl.InsertText(strCommentBlockStart, lStartPos);
		m_EditorCtrl.InsertText(strCommentBlockEnd, lEndPos + 2);
	}

	m_EditorCtrl.EndUndoTransactions();
#endif

	CString comment;
	unsigned int comment_length = 0;

	CString advCommentStart;
	CString advCommentEnd;
	unsigned int advCommentStart_length = 0;
	unsigned int advCommentEnd_length = 0;

	const TCHAR aSpace[]{ TEXT(" ") };

	if (!isSingleLineAdvancedMode)
	{
		comment = commentLineSymbol;
		comment += aSpace;
		comment_length = comment.GetLength();
	}
	else 
	{
		advCommentStart = commentStart;
		advCommentStart += aSpace;
		advCommentEnd = aSpace;
		advCommentEnd += commentEnd;

		advCommentStart_length = advCommentStart.GetLength();
		advCommentEnd_length = advCommentEnd.GetLength();
	}

	int selectionStart = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETSELECTIONSTART));
	int selectionEnd = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETSELECTIONEND));
	int caretPosition = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETCURRENTPOS));
	bool move_caret = caretPosition < selectionEnd;
	int selStartLine = static_cast<int>(m_EditorCtrl.DoCommand(SCI_LINEFROMPOSITION, selectionStart));
	int selEndLine = static_cast<int>(m_EditorCtrl.DoCommand(SCI_LINEFROMPOSITION, selectionEnd));
	int lines = selEndLine - selStartLine;
	if ((lines > 0) && (selectionEnd == static_cast<unsigned int>(m_EditorCtrl.DoCommand(SCI_POSITIONFROMLINE, selEndLine))))
		selEndLine--;
	int nUncomments = 0;
	const bool avoidIndent = false;
	const bool commentEmptyLines = false;

	m_EditorCtrl.BeginUndoTransactions();

	for (int i = selStartLine; i <= selEndLine; ++i)
	{
		int lineStart = static_cast<int>(m_EditorCtrl.DoCommand(SCI_POSITIONFROMLINE, i));
		int lineIndent = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETLINEINDENTPOSITION, i));
		int lineEnd = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETLINEENDPOSITION, i));

		if (lineIndent == lineEnd && !commentEmptyLines)
			continue;

		if (avoidIndent)
			lineIndent = lineStart;

		CString linebufStr;
		m_EditorCtrl.GetTextRange(linebufStr, lineIndent, lineEnd);

		if (blockCommentOperation != BLOCK_COMMENT_OPERATION::COMMENT_ACTION) 
		{
			if (!isSingleLineAdvancedMode)
			{
				if (wcsnicmp(linebufStr, comment, comment_length - 1) == 0)
				{
					int len = linebufStr[comment_length - 1] == aSpace[0] ? comment_length : comment_length - 1;

					m_EditorCtrl.DoCommand(SCI_SETSEL, lineIndent, lineIndent + len);
					m_EditorCtrl.ReplaceSelectionWithText(_T(""));

					if (i == selStartLine)
					{
						if (selectionStart > lineIndent + len)
							selectionStart -= len;
						else if (selectionStart > lineIndent)
							selectionStart = lineIndent;
					}
					if (i == selEndLine)
					{
						if (selectionEnd > lineIndent + len)
							selectionEnd -= len;
						else if (selectionEnd > lineIndent)
						{
							selectionEnd = lineIndent;
							if (lineIndent == lineStart && i != selStartLine)
								++selectionEnd;
						}
					}
					else 
						selectionEnd -= len;

					++nUncomments;
					continue;
				}
			}
			else 
			{
				if ((wcsnicmp(linebufStr, advCommentStart, advCommentStart_length - 1) == 0) &&
					(wcsnicmp(linebufStr.Mid(linebufStr.GetLength() - advCommentEnd_length + 1, advCommentEnd_length - 1), advCommentEnd.Mid(1, advCommentEnd_length - 1), advCommentEnd_length - 1) == 0))
				{
					int startLen = linebufStr[advCommentStart_length - 1] == aSpace[0] ? advCommentStart_length : advCommentStart_length - 1;
					int endLen = linebufStr[linebufStr.GetLength() - advCommentEnd_length] == aSpace[0] ? advCommentEnd_length : advCommentEnd_length - 1;

					m_EditorCtrl.DoCommand(SCI_SETSEL, lineIndent, lineIndent + startLen);
					m_EditorCtrl.ReplaceSelectionWithText(_T(""));
					m_EditorCtrl.DoCommand(SCI_SETSEL, lineEnd - startLen - endLen, lineEnd - startLen);
					m_EditorCtrl.ReplaceSelectionWithText(_T(""));

					if (i == selStartLine)
					{
						if (selectionStart > lineEnd - endLen)
							selectionStart = lineEnd - startLen - endLen;
						else if (selectionStart > lineIndent + startLen)
							selectionStart -= startLen;
						else if (selectionStart > lineIndent)
							selectionStart = lineIndent;
					}
					if (i == selEndLine)
					{
						if (selectionEnd > lineEnd)
							selectionEnd -= (startLen + endLen);
						else if (selectionEnd > lineEnd - endLen)
							selectionEnd = lineEnd - startLen - endLen;
						else if (selectionEnd > lineIndent + startLen)
							selectionEnd -= startLen;
						else if (selectionEnd > lineIndent)
						{
							selectionEnd = lineIndent;
							if (lineIndent == lineStart && i != selStartLine)
								++selectionEnd;
						}
					} 
					else 
						selectionEnd -= (startLen + endLen);

					++nUncomments;
					continue;
				}
			}
		}

		if (blockCommentOperation != BLOCK_COMMENT_OPERATION::UNCOMMENT_ACTION)
		{
			if (!isSingleLineAdvancedMode)
			{
				m_EditorCtrl.InsertText(comment, lineIndent);

				if (i == selStartLine)
				{
					if (selectionStart >= lineIndent)
						selectionStart += comment_length;
				}
				if (i == selEndLine)
				{
					if (selectionEnd >= lineIndent)
						selectionEnd += comment_length;
				}
				else
					selectionEnd += comment_length;
			}
			else
			{
				m_EditorCtrl.InsertText(advCommentStart, lineIndent);
				m_EditorCtrl.InsertText(advCommentEnd, lineEnd + advCommentStart_length);

				if (i == selStartLine)
				{
					if (selectionStart >= lineIndent)
						selectionStart += advCommentStart_length;
				}
				if (i == selEndLine)
				{
					if (selectionEnd > lineEnd)
						selectionEnd += (advCommentStart_length + advCommentEnd_length);
					else if (selectionEnd >= lineIndent)
						selectionEnd += advCommentStart_length;
				}
				else
					selectionEnd += (advCommentStart_length + advCommentEnd_length);
			}
		} 
	} 

	if (move_caret)
	{
		m_EditorCtrl.DoCommand(SCI_GOTOPOS, selectionEnd);
		m_EditorCtrl.DoCommand(SCI_SETCURRENTPOS, selectionStart);
	}
	else
	{
		m_EditorCtrl.DoCommand(SCI_SETSEL, selectionStart, selectionEnd);
	}
	m_EditorCtrl.EndUndoTransactions();

	if ((blockCommentOperation == BLOCK_COMMENT_OPERATION::UNCOMMENT_ACTION) && (nUncomments == 0))
	{
		return UnComment(FALSE);
	}
	return TRUE;
}

BOOL CEditorView::Comment()
{
#if 0
	auto pLangDatabase = GetLanguageDatabase();
	if (!pLangDatabase) return;
	CString strCommentSymbol = pLangDatabase->GetLanguageCommentSymbol().Trim();
	if (strCommentSymbol.IsEmpty()) return;

	m_EditorCtrl.BeginUndoTransactions();

	CString strInput = m_EditorCtrl.GetSelectedText();
	CString strInputNew;
	CStringArray arrLine;
	AppUtils::SplitCString(strInput, m_EditorCtrl.GetEOLCString(), arrLine);
	for (int i = 0; i < arrLine.GetSize(); ++i)
	{
		if (arrLine[i] == m_EditorCtrl.GetEOLCString()) continue;
		int pos = AppUtils::FindFirstCharacterNotOf(arrLine[i], _T(" \t,.;"));
		if (pos == -1) return;
		CString strCmp = arrLine[i].Mid(pos, 1);
		if (strCommentSymbol.GetLength() == 2)
		{
			strCmp = arrLine[i].Mid(pos, 2);
		}
		if (strCmp == strCommentSymbol)
		{
			CString str = arrLine[i].Mid(0, pos) + arrLine[i].Mid(pos + 1);
			if (strCommentSymbol.GetLength() == 2)
			{
				str = arrLine[i].Mid(0, pos) + arrLine[i].Mid(pos + 2);
			}
			strInputNew.Append(str);
			if (i != arrLine.GetSize() - 1)
			{
				strInputNew.Append(m_EditorCtrl.GetEOLCString());
			}
		}
		else
		{
			CString str = strCommentSymbol + arrLine[i];
			strInputNew.Append(str);
			if (i != arrLine.GetSize() - 1)
			{
				strInputNew.Append(m_EditorCtrl.GetEOLCString());
			}
		}
	}

	int lselected_startpos = (int)m_EditorCtrl.GetSelectionStartPosition();
	int lselected_endpos = (int)m_EditorCtrl.GetSelectionEndPosition();
	m_EditorCtrl.DoCommand(SCI_SETTARGETRANGE, lselected_startpos, lselected_endpos);

	char* bufUtf8 = NULL;
	CREATE_BUFFER_FROM_CSTRING(bufUtf8, strInputNew)
		m_EditorCtrl.DoCommand(SCI_REPLACETARGET, strInputNew.GetLength(), (LPARAM)bufUtf8);
	DELETE_POINTER_CPP_ARRAY(bufUtf8);
	m_EditorCtrl.DoCommand(SCI_SETSEL, lselected_startpos, lselected_startpos + strInputNew.GetLength());

	m_EditorCtrl.EndUndoTransactions();
#endif

	const TCHAR *commentStart;
	const TCHAR *commentEnd;
	CString symbolStart;
	CString symbolEnd;
	const TCHAR *commentLineSymbol;
	CString symbol;

	if (m_EditorCtrl.IsReadOnlyEditor()) return FALSE;

	auto pLangDatabase = GetLanguageDatabase();
	if (!pLangDatabase) return FALSE;

	commentLineSymbol = pLangDatabase->GetLanguageCommentSymbol();
	commentStart = pLangDatabase->GetLanguageCommentStart();
	commentEnd = pLangDatabase->GetLanguageCommentEnd();

	if ((!commentStart) || (!commentStart[0]) || (commentStart == NULL) || (!commentEnd) || (!commentEnd[0]) || (commentEnd == NULL))
	{
		if (!(!commentLineSymbol || !commentLineSymbol[0] || commentLineSymbol == NULL))
			return BlockComment(BLOCK_COMMENT_OPERATION::COMMENT_ACTION);
		else
			return FALSE;
	}

	CString start_comment(commentStart);
	CString end_comment(commentEnd);
	CString white_space(TEXT(" "));
	start_comment += white_space;
	white_space += end_comment;
	end_comment = white_space;
	int start_comment_length = start_comment.GetLength();
	int selectionStart = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETSELECTIONSTART));
	int selectionEnd = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETSELECTIONEND));
	int caretPosition = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETCURRENTPOS));

	bool move_caret = caretPosition < selectionEnd;

	if (selectionEnd - selectionStart <= 0)
	{
		int selLine = static_cast<int>(m_EditorCtrl.DoCommand(SCI_LINEFROMPOSITION, selectionStart));
		selectionStart = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETLINEINDENTPOSITION, selLine));
		selectionEnd = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETLINEENDPOSITION, selLine));
	}
	m_EditorCtrl.BeginUndoTransactions();
	m_EditorCtrl.InsertText(start_comment, selectionStart);
	selectionEnd += start_comment_length;
	selectionStart += start_comment_length;
	m_EditorCtrl.InsertText(end_comment, selectionEnd);
	if (move_caret)
	{
		m_EditorCtrl.DoCommand(SCI_GOTOPOS, selectionEnd);
		m_EditorCtrl.DoCommand(SCI_SETCURRENTPOS, selectionStart);
	}
	else
	{
		m_EditorCtrl.DoCommand(SCI_SETSEL, selectionStart, selectionEnd);
	}
	m_EditorCtrl.EndUndoTransactions();
	return TRUE;
}

BOOL CEditorView::UnComment(BOOL bBlockComment)
{
#if 0
	auto pLangDatabase = GetLanguageDatabase();
	if (!pLangDatabase) return;
	CString strCommentSymbol = pLangDatabase->GetLanguageCommentSymbol().Trim();
	if (strCommentSymbol.IsEmpty()) return;

	CString strInput = m_EditorCtrl.GetSelectedText();
	if (strInput.IsEmpty())
	{
		int nCurrentLine = m_EditorCtrl.GetCurrentLine();
		m_EditorCtrl.GetTextFromLine(nCurrentLine, strInput);

		CString strTemp = strInput;
		if (strTemp.Trim().Left(2) == pLangDatabase->GetLanguageCommentStart()
			&& strTemp.Trim().Right(2) == pLangDatabase->GetLanguageCommentEnd())
		{
			int pos = AppUtils::FindFirstCharacterNotOf(strInput, _T(" \t,."));
			if (pos == -1) return;
			strInput = strInput.Mid(0, pos) + strTemp.Mid(2, strTemp.GetLength() - 4);
		}
		else
		{
			if (strInput == m_EditorCtrl.GetEOLCString()) return;
			int pos = AppUtils::FindFirstCharacterNotOf(strInput, _T(" \t,."));
			if (pos == -1) return;
			CString strCmp = strInput.Mid(pos, 1);
			if (strCommentSymbol.GetLength() == 2)
			{
				strCmp = strInput.Mid(pos, 2);
			}
			if (strCmp == strCommentSymbol)
			{
				CString str = strInput.Mid(0, pos) + strInput.Mid(pos + 1);
				if (strCommentSymbol.GetLength() == 2)
				{
					str = strInput.Mid(0, pos) + strInput.Mid(pos + 2);
				}
				strInput = str;
			}
		}
		int lselected_startpos = (int)m_EditorCtrl.DoCommand(SCI_POSITIONFROMLINE, nCurrentLine - 1, 0);
		int lselected_endpos = (int)m_EditorCtrl.DoCommand(SCI_GETLINEENDPOSITION, nCurrentLine - 1, 0);
		m_EditorCtrl.DoCommand(SCI_SETTARGETRANGE, lselected_startpos, lselected_endpos);

		char* bufUtf8 = NULL;
		CREATE_BUFFER_FROM_CSTRING(bufUtf8, strInput)
			m_EditorCtrl.DoCommand(SCI_REPLACETARGET, strInput.GetLength(), (LPARAM)bufUtf8);
		DELETE_POINTER_CPP_ARRAY(bufUtf8);

		m_EditorCtrl.DoCommand(SCI_SETSEL, lselected_startpos, lselected_startpos + strInput.GetLength());
	}
	else
	{
		CString strInputNew;
		CString strTemp = strInput;
		if (strTemp.Trim().Left(2) == pLangDatabase->GetLanguageCommentStart()
			&& strTemp.Trim().Right(2) == pLangDatabase->GetLanguageCommentEnd())
		{
			int pos = AppUtils::FindFirstCharacterNotOf(strInput, _T(" \t,."));
			if (pos == -1)
			{
				return;
			}
			strInputNew = strInput.Mid(0, pos) + strTemp.Mid(2, strTemp.GetLength() - 4);
		}
		else
		{
			CStringArray arrLine;
			AppUtils::SplitCString(strInput, m_EditorCtrl.GetEOLCString(), arrLine);
			for (int i = 0; i < arrLine.GetSize(); ++i)
			{
				if (arrLine[i] == m_EditorCtrl.GetEOLCString() || arrLine[i].IsEmpty()) continue;
				int pos = AppUtils::FindFirstCharacterNotOf(arrLine[i], _T(" \t,."));
				if (pos == -1)
				{
					return;
				}
				CString strCmp = arrLine[i].Mid(pos, 1);
				if (strCommentSymbol.GetLength() == 2)
				{
					strCmp = arrLine[i].Mid(pos, 2);
				}
				if (strCmp == strCommentSymbol)
				{
					CString str = arrLine[i].Mid(0, pos) + arrLine[i].Mid(pos + 1);
					if (strCommentSymbol.GetLength() == 2)
					{
						str = arrLine[i].Mid(0, pos) + arrLine[i].Mid(pos + 2);
					}
					strInputNew.Append(str);
					if (i != arrLine.GetSize() - 1)
					{
						strInputNew.Append(m_EditorCtrl.GetEOLCString());
					}
				}
				else
				{
					CString str = +arrLine[i];
					strInputNew.Append(str);
					if (i != arrLine.GetSize() - 1)
					{
						strInputNew.Append(m_EditorCtrl.GetEOLCString());
					}
				}
			}
		}
		int lselected_startpos = (int)m_EditorCtrl.GetSelectionStartPosition();
		int lselected_endpos = (int)m_EditorCtrl.GetSelectionEndPosition();
		m_EditorCtrl.DoCommand(SCI_SETTARGETRANGE, lselected_startpos, lselected_endpos);

		char* bufUtf8 = NULL;
		CREATE_BUFFER_FROM_CSTRING(bufUtf8, strInputNew)
			m_EditorCtrl.DoCommand(SCI_REPLACETARGET, strInputNew.GetLength(), (LPARAM)bufUtf8);
		DELETE_POINTER_CPP_ARRAY(bufUtf8);
		m_EditorCtrl.DoCommand(SCI_SETSEL, lselected_startpos, lselected_startpos + strInputNew.GetLength());
	}
#endif
	const TCHAR *commentStart;
	const TCHAR *commentEnd;
	const TCHAR *commentLineSymbol;
	CString symbolStart;
	CString symbolEnd;
	CString symbol;
	BOOL retVal = FALSE;

	if (m_EditorCtrl.IsReadOnlyEditor()) return FALSE;

	auto pLangDatabase = GetLanguageDatabase();
	if (!pLangDatabase) return FALSE;

	commentLineSymbol = pLangDatabase->GetLanguageCommentSymbol();
	commentStart = pLangDatabase->GetLanguageCommentStart();
	commentEnd = pLangDatabase->GetLanguageCommentEnd();

	if ((!commentStart) || (!commentStart[0]) || (commentStart == NULL) || (!commentEnd) || (!commentEnd[0]) || (commentEnd == NULL))
	{
		if (!(!commentLineSymbol || !commentLineSymbol[0] || commentLineSymbol == NULL) && bBlockComment)
			return BlockComment(BLOCK_COMMENT_OPERATION::UNCOMMENT_ACTION);
		else
			return FALSE;
	}

	CString start_comment(commentStart);
	CString end_comment(commentEnd);
	CString white_space(TEXT(" "));
	unsigned int start_comment_length = start_comment.GetLength();
	unsigned int end_comment_length = end_comment.GetLength();

#if 0
	auto pLangDatabase = GetLanguageDatabase();
	if (!pLangDatabase) return;
	CString strCommentBlockStart = pLangDatabase->GetLanguageCommentStart().Trim();
	CString strCommentBlockEnd = pLangDatabase->GetLanguageCommentEnd().Trim();
	if (strCommentBlockStart.IsEmpty() || strCommentBlockEnd.IsEmpty()) return;

	m_EditorCtrl.BeginUndoTransactions();

	CString strInput = m_EditorCtrl.GetSelectedText();
	if (strInput.IsEmpty())
	{
		int nCurrentLine = m_EditorCtrl.GetCurrentLine();
		m_EditorCtrl.GetTextFromLine(nCurrentLine, strInput);
		CString strTemp = strInput;
		if (strTemp.Trim().IsEmpty()) return;
		int pos0 = m_EditorCtrl.GetLineStartPosition(nCurrentLine - 1);
		int pos1 = AppUtils::FindFirstCharacterNotOf(strInput, _T(" \t"));
		int pos2 = m_EditorCtrl.GetLineEndPosition(nCurrentLine - 1);
		m_EditorCtrl.InsertText(strCommentBlockStart, pos0 + pos1);
		m_EditorCtrl.InsertText(strCommentBlockEnd, pos2 + 2);
	}
	else
	{
		int lStartPos = m_EditorCtrl.GetSelectionStartPosition();
		int lEndPos = m_EditorCtrl.GetSelectionEndPosition();
		m_EditorCtrl.InsertText(strCommentBlockStart, lStartPos);
		m_EditorCtrl.InsertText(strCommentBlockEnd, lEndPos + 2);
	}

	m_EditorCtrl.EndUndoTransactions();
#endif
	// every comment removed by the loop below belongs to one undo step (SCI_BEGINUNDOACTION nests)
	struct UndoGroup
	{
		CEditorCtrl& editor;
		explicit UndoGroup(CEditorCtrl& e) : editor(e) { editor.BeginUndoTransactions(); }
		~UndoGroup() { editor.EndUndoTransactions(); }
	} undoGroup(m_EditorCtrl);
	do
	{
		int selectionStart = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETSELECTIONSTART));
		int selectionEnd = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETSELECTIONEND));
		int caretPosition = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETCURRENTPOS));
		int docLength = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETLENGTH));

		bool move_caret = caretPosition < selectionEnd;

		const int iSelStart = 0, iSelEnd = 1;
		const unsigned int N_CMNT = 2;
		int posStartCommentBefore[N_CMNT], posEndCommentBefore[N_CMNT], posStartCommentAfter[N_CMNT], posEndCommentAfter[N_CMNT];
		bool blnStartCommentBefore[N_CMNT], blnEndCommentBefore[N_CMNT], blnStartCommentAfter[N_CMNT], blnEndCommentAfter[N_CMNT];
		int posStartComment, posEndComment;
		int selectionStartMove, selectionEndMove;
		int flags;

		flags = SCFIND_WORDSTART;
		m_EditorCtrl.DoCommand(SCI_SETSEARCHFLAGS, flags);

		posStartCommentBefore[iSelStart] = m_EditorCtrl.SearchTextInRange(start_comment, selectionStart, 0);
		(posStartCommentBefore[iSelStart] == -1 ? blnStartCommentBefore[iSelStart] = false : blnStartCommentBefore[iSelStart] = true);
		posEndCommentBefore[iSelStart] = m_EditorCtrl.SearchTextInRange(end_comment, selectionStart, 0);
		(posEndCommentBefore[iSelStart] == -1 ? blnEndCommentBefore[iSelStart] = false : blnEndCommentBefore[iSelStart] = true);

		posStartCommentAfter[iSelStart] = m_EditorCtrl.SearchTextInRange(start_comment, selectionStart, docLength);
		(posStartCommentAfter[iSelStart] == -1 ? blnStartCommentAfter[iSelStart] = false : blnStartCommentAfter[iSelStart] = true);
		posEndCommentAfter[iSelStart] = m_EditorCtrl.SearchTextInRange(end_comment, selectionStart, docLength);
		(posEndCommentAfter[iSelStart] == -1 ? blnEndCommentAfter[iSelStart] = false : blnEndCommentAfter[iSelStart] = true);

		if ((blnStartCommentBefore[iSelStart] && blnEndCommentAfter[iSelStart])
			&& (!blnEndCommentBefore[iSelStart] || (posStartCommentBefore[iSelStart] >= posEndCommentBefore[iSelStart]))
			&& (!blnStartCommentAfter[iSelStart] || (posEndCommentAfter[iSelStart] <= posStartCommentAfter[iSelStart])))
		{
			posStartComment = posStartCommentBefore[iSelStart];
			posEndComment = posEndCommentAfter[iSelStart];
		}
		else
		{
			posStartCommentBefore[iSelEnd] = m_EditorCtrl.SearchTextInRange(start_comment, selectionEnd, 0);
			(posStartCommentBefore[iSelEnd] == -1 ? blnStartCommentBefore[iSelEnd] = false : blnStartCommentBefore[iSelEnd] = true);
			posEndCommentBefore[iSelEnd] = m_EditorCtrl.SearchTextInRange(end_comment, selectionEnd, 0);
			(posEndCommentBefore[iSelEnd] == -1 ? blnEndCommentBefore[iSelEnd] = false : blnEndCommentBefore[iSelEnd] = true);
			posStartCommentAfter[iSelEnd] = m_EditorCtrl.SearchTextInRange(start_comment, selectionEnd, docLength);
			(posStartCommentAfter[iSelEnd] == -1 ? blnStartCommentAfter[iSelEnd] = false : blnStartCommentAfter[iSelEnd] = true);
			posEndCommentAfter[iSelEnd] = m_EditorCtrl.SearchTextInRange(end_comment, selectionEnd, docLength);
			(posEndCommentAfter[iSelEnd] == -1 ? blnEndCommentAfter[iSelEnd] = false : blnEndCommentAfter[iSelEnd] = true);

			if ((blnStartCommentBefore[iSelEnd] && blnEndCommentAfter[iSelEnd])
				&& (!blnEndCommentBefore[iSelEnd] || (posStartCommentBefore[iSelEnd] >= posEndCommentBefore[iSelEnd]))
				&& (!blnStartCommentAfter[iSelEnd] || (posEndCommentAfter[iSelEnd] <= posStartCommentAfter[iSelEnd])))
			{
				posStartComment = posStartCommentBefore[iSelEnd];
				posEndComment = posEndCommentAfter[iSelEnd];
			}
			else if ((blnStartCommentAfter[iSelStart] && (posStartCommentAfter[iSelStart] < selectionEnd))
				&& (blnEndCommentBefore[iSelEnd] && (posEndCommentBefore[iSelEnd] >  selectionStart)))
			{
				// the selection contains a whole comment: remove the first comment that starts inside it
				// (the start position was never set here before, so the removal hit an undefined position)
				posStartComment = posStartCommentAfter[iSelStart];
				posEndComment = posEndCommentAfter[iSelStart];
				if (posEndComment <= posStartComment)
					return retVal;
			}
			else
				return retVal;
		}

		retVal = TRUE;
		int startCommentLength = static_cast<int32_t>(start_comment_length);
		int endCommentLength = static_cast<int32_t>(end_comment_length);

		CString charbuf;
		m_EditorCtrl.GetTextRange(charbuf, posEndComment - 1, posEndComment);

		if (wcsnicmp(charbuf, white_space, white_space.GetLength()) == 0)
		{
			endCommentLength += 1;
			posEndComment -= 1;
		}

		m_EditorCtrl.BeginUndoTransactions();
		m_EditorCtrl.DoCommand(SCI_SETSEL, posEndComment, posEndComment + endCommentLength);
		m_EditorCtrl.DoCommand(SCI_REPLACESEL, 0, reinterpret_cast<LPARAM>(""));

		m_EditorCtrl.GetTextRange(charbuf, posStartComment + startCommentLength, posStartComment + startCommentLength + 1);
		if (wcsnicmp(charbuf, white_space, white_space.GetLength()) == 0)
			startCommentLength += 1;

		m_EditorCtrl.DoCommand(SCI_SETSEL, posStartComment, posStartComment + startCommentLength);
		m_EditorCtrl.DoCommand(SCI_REPLACESEL, 0, reinterpret_cast<LPARAM>(""));
		m_EditorCtrl.EndUndoTransactions();

		if (selectionStart > posStartComment)
		{
			if (selectionStart >= posStartComment + startCommentLength)
				selectionStartMove = -static_cast<int>(startCommentLength);
			else
				selectionStartMove = -static_cast<int>(selectionStart - posStartComment);
		}
		else
			selectionStartMove = 0;

		if (selectionEnd >= posEndComment + endCommentLength)
			selectionEndMove = -static_cast<int>(startCommentLength + endCommentLength);
		else if (selectionEnd <= posEndComment)
			selectionEndMove = -static_cast<int>(startCommentLength);
		else
			selectionEndMove = -static_cast<int>(startCommentLength + (selectionEnd - posEndComment));

		if (move_caret)
		{
			m_EditorCtrl.DoCommand(SCI_GOTOPOS, selectionEnd + selectionEndMove);
			m_EditorCtrl.DoCommand(SCI_SETCURRENTPOS, selectionStart + selectionStartMove);
		}
		else
		{
			m_EditorCtrl.DoCommand(SCI_SETSEL, selectionStart + selectionStartMove, selectionEnd + selectionEndMove);
		}
	} while (1); 
}

BOOL CEditorView::CanResetHightlight()
{
	CMainFrame* pFrame = AppUtils::GetMainFrame();
	if (pFrame)
	{
		CString strSearchWhat = pFrame->GetQuickSearchWhat();
		if (strSearchWhat.IsEmpty()) return TRUE;
		unsigned int uiSearchOption = pFrame->GetQuickSearchOption();
		m_EditorCtrl.DoCommand(SCI_SETSEARCHFLAGS, uiSearchOption);
		int targetMatched = m_EditorCtrl.SearchTextInEditor(strSearchWhat);
		if (targetMatched == -1)
		{
			return TRUE;
		}
		else
		{
			RenderIndicatorWordsAndCount(strSearchWhat, uiSearchOption);
			return FALSE;
		}
	}
	return FALSE;
}

void CEditorView::DoFileSaveAs()
{
	CEditorDoc *pDoc = GetEditorDocument();
	ASSERT(pDoc);
	if (!pDoc) return;
	pDoc->OnFileSaveAs();
}

BOOL CEditorView::IsFileChangedOnDisk(const CString& strFilePath) const
{
	if (m_bExternalChangeKept) return TRUE;
	WIN32_FILE_ATTRIBUTE_DATA attributes;
	if (strFilePath.IsEmpty() || !GetFileAttributesEx(strFilePath, GetFileExInfoStandard, &attributes)) return FALSE;
	const FILETIME zero = {};
	if (CompareFileTime(&m_FileSystemTime, &zero) == 0) return FALSE; // never loaded from this path
	return CompareFileTime(&m_FileSystemTime, &attributes.ftLastWriteTime) != 0;
}

void CEditorView::UpdateFileLastWriteTime(const CString& strFilePath)
{
	if (strFilePath.IsEmpty() || !PathFileExists(strFilePath)) return;
	FILETIME timeStamp = {};
	WIN32_FILE_ATTRIBUTE_DATA attributes;
	if (GetFileAttributesEx(strFilePath, GetFileExInfoStandard, &attributes) != 0)
	{
		timeStamp = attributes.ftLastWriteTime;
	}
	if (CompareFileTime(&m_FileSystemTime, &timeStamp) != 0)
	{
		m_FileSystemTime = timeStamp;
	}
}

int CEditorView::WatchFileSystemState()
{
	m_bIsWatchFileProcessing = TRUE;
	int nFileState = 0;

	CEditorDoc *pDoc = GetEditorDocument();
	ASSERT(pDoc);
	if (!pDoc)
	{
		m_bIsWatchFileProcessing = FALSE;
		return nFileState | FILE_SYSTEM_STATE::FILE_UNCHANGED;
	}

	WIN32_FILE_ATTRIBUTE_DATA attributes;
	CString strFile = pDoc->GetPathName();
	if (strFile.IsEmpty() || (pDoc->IsPreviewMode() && PathFileExists(strFile)))
	{
		m_bIsWatchFileProcessing = FALSE;
		return nFileState | FILE_SYSTEM_STATE::FILE_UNCHANGED;
	}

	if (!PathFileExists(strFile))
	{
		if (m_bFileMissingKept)
		{
			m_bIsWatchFileProcessing = FALSE; // already asked: the document stays open until it is saved or closed
			return nFileState | FILE_SYSTEM_STATE::FILE_UNCHANGED;
		}
		nFileState |= FILE_SYSTEM_STATE::FILE_DELETED;
	}
	else if (GetFileAttributesEx(strFile, GetFileExInfoStandard, &attributes) != 0)
	{
		BOOL bReadOnly = attributes.dwFileAttributes & FILE_ATTRIBUTE_READONLY;

		if (bReadOnly != m_bDocumentReadOnly)
		{
			m_bDocumentReadOnly = bReadOnly;
			nFileState |= FILE_SYSTEM_STATE::FILE_CHANGED_READONLY;
		}

		if (CompareFileTime(&m_FileSystemTime, &attributes.ftLastWriteTime) != 0)
		{
			m_FileSystemTime = attributes.ftLastWriteTime;
			nFileState |= FILE_SYSTEM_STATE::FILE_CONTENT_MODIFIED;
		}
	}

	if (nFileState != 0) // reload file...
	{
		if (nFileState & FILE_SYSTEM_STATE::FILE_DELETED)
		{
			if (IDYES == Msg::Show("File.External.DeletedKeep", { { L"file", strFile } }))
			{
				// keep the text; nothing is written until the user saves
				m_bFileMissingKept = TRUE;
				pDoc->SetModifiedFlag(TRUE);
				AppUtils::UpdateModifiedDocumentTitle(pDoc, TRUE);
				m_bIsWatchFileProcessing = FALSE;
				return nFileState;
			}
			else 
			{
				AppUtils::CloseDeletedDocument(this, strFile);
				return nFileState;
			}
		}
		else
		{
			if (nFileState & FILE_SYSTEM_STATE::FILE_CHANGED_READONLY)
			{
				// the editor follows the attribute; "Allow Editing" (which removes the attribute) is not asked here
				m_EditorCtrl.SyncReadOnlyWithFile(m_bDocumentReadOnly);
				if (CMainFrame* pFrame = AppUtils::GetMainFrame())
				{
					pFrame->PostMessage(WM_COMMAND, (WPARAM)UMW_SET_READ_ONLY_TAB_MDI);
					pFrame->PostMessage(WM_COMMAND, (WPARAM)UMW_SET_COLOR_ACTIVE_TAB_MDI);
				}
				if (m_bDocumentReadOnly)
				{
					if (AppSettingMgr.m_bDisplayMessageBoxForFileChange)
					{
						Msg::Show("File.External.ReadOnly", { { L"file", strFile } });
					}
					else
					{
						Log::Write(Log::Level::Warning, Log::Component::FileIO, strFile + _T(" became read-only."));
					}
				}
				else
				{
					if (AppSettingMgr.m_bDisplayMessageBoxForFileChange)
					{
						Msg::Show("File.External.Writable", { { L"file", strFile } });
					}
					else
					{
						Log::Write(Log::Level::Warning, Log::Component::FileIO, strFile + _T(" is no longer read-only."));
					}
				}
			}
			if ((nFileState & FILE_SYSTEM_STATE::FILE_CONTENT_MODIFIED) && m_bFileMissingKept)
			{
				// the file was created again by another program: its content is not this document's
				m_bFileMissingKept = FALSE;
				m_bExternalChangeKept = TRUE;
				nFileState &= ~FILE_SYSTEM_STATE::FILE_CONTENT_MODIFIED;
			}
			if ((nFileState & FILE_SYSTEM_STATE::FILE_CONTENT_MODIFIED) && pDoc->IsModified())
			{
				// never replace unsaved edits without asking
				if (IDYES == Msg::Show("File.External.ChangedWithEdits", { { L"file", strFile } }))
				{
					m_bExternalChangeKept = FALSE;
				}
				else
				{
					m_bExternalChangeKept = TRUE;
					nFileState &= ~FILE_SYSTEM_STATE::FILE_CONTENT_MODIFIED;
				}
			}
			if (nFileState & FILE_SYSTEM_STATE::FILE_CONTENT_MODIFIED)
			{
				BACKUP_VISIBLE_EDITOR_STATE
				if (m_EditorCtrl.LoadFile(strFile, m_encodingUser))
				{
					m_EditorCtrl.InitilizeSetting(pDoc->GetDocLanguageDatabase());
					m_EditorCtrl.ResetUndoSavePoint();
					m_EditorCtrl.ResetMapUndoRedoSelection();

					UpdateFileLastWriteTime(strFile);
					if (AppSettingMgr.m_bDisplayMessageBoxForFileChange)
					{
						Msg::Show("File.External.Reloaded", { { L"file", strFile } });
					}
					else
					{
						Log::Write(Log::Level::Warning, Log::Component::FileIO, strFile + _T(" was changed by another program and reloaded."));
					}
					AppUtils::UpdateModifiedDocumentTitle(m_pDocument, FALSE);
				}
				RESTORE_VISIBLE_EDITOR_STATE
			}
		}
	}
	m_bIsWatchFileProcessing = FALSE;
	return nFileState;
}

void CEditorView::ToggleAddBookmark()
{
	if (!m_EditorCtrl.IsLineHasBookMark(m_EditorCtrl.GetCurrentLine()))
	{
		OnOptionsAddBookmark();
	}
	else
	{
		OnOptionsDeleteBookmark();
	}
}

BOOL CEditorView::IsCommentLineCode(const CString & strLine)
{
	auto pLangDatabase = GetLanguageDatabase();
	if (pLangDatabase)
	{
		CString strTemp = strLine;
		strTemp.Trim();
		if (m_CurrentDocLanguage == VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_PYTHON
			|| m_CurrentDocLanguage == VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_ASSEMBLY)
		{
			strTemp = strTemp.Mid(0, 1);
		}
		else
		{
			strTemp = strTemp.Mid(0, 2);
		}
		if (strTemp == pLangDatabase->GetLanguageCommentSymbol()
			|| strTemp == pLangDatabase->GetLanguageCommentEnd()
			|| strTemp == pLangDatabase->GetLanguageCommentStart())
		{
			return TRUE;
		}
	}
	return FALSE;
}

void CEditorView::OnOptionsEditCopy()
{
	// several stream selections: one selection per line in document order (rectangular: native column copy)
	if (m_EditorCtrl.GetSelectionNumber() > SINGLE_SELECTION && !m_EditorCtrl.IsRectangleSelection())
	{
		CopyMultipleSelectionsToClipboard(FALSE);
		return;
	}
	AppSettingMgr.m_MultipleClipboardBuffer.clear();
	if (m_EditorCtrl.IsRectangleSelection() || !m_EditorCtrl.IsSelectionEmpty())
	{
		m_EditorCtrl.Copy();
	}
	else
	{
		m_EditorCtrl.CopyLine();
	}
}

void CEditorView::OnOptionsEditCopyWithQuote()
{
	AppSettingMgr.m_MultipleClipboardBuffer.clear();
	int nSels = m_EditorCtrl.GetSelectionNumber();
	if (nSels > 1)
	{
		AppSettingMgr.m_MultipleClipboardBuffer.reserve(nSels);
		for (int i = 0; i < nSels; ++i)
		{
			CString strSelectedTextI = m_EditorCtrl.GetSelectedTextAtSelection(i);
			if (!strSelectedTextI.IsEmpty())
			{
				AppSettingMgr.m_MultipleClipboardBuffer.push_back(strSelectedTextI);
			}
		}
		CString strClipBoardNewText;
		for (int i = 0; i < AppSettingMgr.m_MultipleClipboardBuffer.size(); ++i)
		{
			if (i != AppSettingMgr.m_MultipleClipboardBuffer.size() - 1)
			{
				strClipBoardNewText += _T("\"") + AppSettingMgr.m_MultipleClipboardBuffer[i] + _T("\"") + m_EditorCtrl.GetEOLCString();
			}
			else
			{
				strClipBoardNewText += _T("\"") + AppSettingMgr.m_MultipleClipboardBuffer[i] + _T("\"");
			}
		}
		PushTextToClipBoard(strClipBoardNewText);
	}
	else
	{
		CString strSelectedText = m_EditorCtrl.GetSelectedText();
		if (strSelectedText.IsEmpty())
		{
			m_EditorCtrl.GetTextFromLine(m_EditorCtrl.GetCurrentLine(), strSelectedText);
			CString strSelectedTextQuote = _T("\"") + strSelectedText + _T("\"");
			PushTextToClipBoard(strSelectedTextQuote);
		}
		else
		{
			CString strSelectedTextQuote = _T("\"") + strSelectedText + _T("\"");
			PushTextToClipBoard(strSelectedTextQuote);
		}
	}
}

void CEditorView::OnOptionsEditVisibleCopy()
{
	// the document lines shown in the window (folded lines are not shown); the selection is not changed
	const Sci_Position firstDisplayLine = m_EditorCtrl.DoCommand(SCI_GETFIRSTVISIBLELINE);
	const Sci_Position nOnScreen = m_EditorCtrl.DoCommand(SCI_LINESONSCREEN);
	const Sci_Position firstLine = m_EditorCtrl.DoCommand(SCI_DOCLINEFROMVISIBLE, firstDisplayLine);
	const Sci_Position lastLine = m_EditorCtrl.DoCommand(SCI_DOCLINEFROMVISIBLE, firstDisplayLine + (std::max)(nOnScreen, static_cast<Sci_Position>(1)) - 1);
	const CString eol = m_EditorCtrl.GetEOLCString();
	CString strText;
	bool bFirst = true;
	for (Sci_Position line = firstLine; line <= lastLine; ++line)
	{
		if (!m_EditorCtrl.DoCommand(SCI_GETLINEVISIBLE, line)) continue;
		CString strLine;
		const Sci_Position a = m_EditorCtrl.DoCommand(SCI_POSITIONFROMLINE, line), b = m_EditorCtrl.DoCommand(SCI_GETLINEENDPOSITION, line);
		if (b > a) m_EditorCtrl.GetTextRange(strLine, static_cast<size_t>(a), static_cast<size_t>(b));
		if (!bFirst) strText += eol;
		strText += strLine;
		bFirst = false;
	}
	CT2A utf8(strText, CP_UTF8);
	m_EditorCtrl.DoCommand(SCI_COPYTEXT, strlen(utf8.m_psz), reinterpret_cast<LPARAM>(utf8.m_psz));
}

void CEditorView::OnOptionsEditShowCopyHistory()
{
	// Create a generic keyboard event structure
	INPUT ip;
	ip.type = INPUT_KEYBOARD;
	ip.ki.wScan = 0;
	ip.ki.time = 0;
	ip.ki.dwExtraInfo = 0;

	// Press the "Window" key
	ip.ki.wVk = VK_LWIN;
	ip.ki.dwFlags = 0; // 0 for key press
	SendInput(1, &ip, sizeof(INPUT));

	// Press the "V" key
	ip.ki.wVk = 'V';
	ip.ki.dwFlags = 0; // 0 for key press
	SendInput(1, &ip, sizeof(INPUT));

	// Release the "V" key
	ip.ki.wVk = 'V';
	ip.ki.dwFlags = KEYEVENTF_KEYUP;
	SendInput(1, &ip, sizeof(INPUT));

	// Release the "Window" key
	ip.ki.wVk = VK_LWIN;
	ip.ki.dwFlags = KEYEVENTF_KEYUP;
	SendInput(1, &ip, sizeof(INPUT));

	m_EditorCtrl.SetFocus();
}

void CEditorView::OnEmptyClipboard()
{
	if (OpenClipboard())
	{
		EmptyClipboard();
		CloseClipboard();
		Msg::Show("Editor.Clipboard.Cleared");
	}
}

void CEditorView::OnOptionsEditCut()
{
	AppSettingMgr.m_MultipleClipboardBuffer.clear();
	if (m_EditorCtrl.IsReadOnlyEditor()) return;
	if (m_EditorCtrl.GetSelectionNumber() > SINGLE_SELECTION && !m_EditorCtrl.IsRectangleSelection())
	{
		CopyMultipleSelectionsToClipboard(TRUE); // one undo action, other cursors are kept
		return;
	}
	if (m_EditorCtrl.IsRectangleSelection() || !m_EditorCtrl.IsSelectionEmpty())
	{
		m_EditorCtrl.Cut(); // native: keeps the column clipboard format for rectangular selections
	}
	else
	{
		m_EditorCtrl.CutLine();
	}
}

void CEditorView::OnUpdateEditableCommand(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(!m_EditorCtrl.IsReadOnlyEditor());
}

void CEditorView::OnShowCompletions()
{
	const CString strWord = m_EditorCtrl.GetRecentAddedText();
	if (!strWord.IsEmpty()) ShowAutoCompleteByAddedWord(strWord);
}

void CEditorView::OnUpdateOptionsEditCut(CCmdUI * pCmdUI)
{
	CEditorDoc *pDoc = GetEditorDocument();
	ASSERT(pDoc);
	if (!pDoc) return;
	if (m_EditorCtrl.IsReadOnlyEditor())
	{
		pCmdUI->Enable(FALSE);
	}
	else
	{
		pCmdUI->Enable(TRUE);
	}
}

#ifdef _DEBUG
int CEditorView::s_nTestPasteProbe = -1;
#endif

void CEditorView::OnOptionsEditPaste()
{
#ifdef _DEBUG
	if (s_nTestPasteProbe >= 0) { ++s_nTestPasteProbe; return; }
#endif
	if (!m_EditorCtrl.CanPaste()) return;
	// N clipboard lines into N cursors, otherwise native paste:
	// the whole clipboard at every cursor (SC_MULTIPASTE_EACH) and column paste for rectangular clipboard data
	if (m_EditorCtrl.GetSelectionNumber() > SINGLE_SELECTION && PasteDistributedToCursors())
	{
		return;
	}
	// right after a copy, clipboard history or a clipboard manager may still be reading the clipboard; Scintilla
	// gives up after a few milliseconds, silently, so wait until it is free (the first Ctrl+V did nothing before)
	if (!AppUtils::WaitForClipboard(m_EditorCtrl.GetSafeHwnd()))
	{
		Msg::Status("Editor.Clipboard.Busy");
		return;
	}
	m_EditorCtrl.Paste();
}

void CEditorView::OnUpdateOptionsEditPaste(CCmdUI * pCmdUI)
{
#ifdef _DEBUG
	if (s_nTestPasteProbe >= 0) { pCmdUI->Enable(m_EditorCtrl.CanPaste()); return; }
#endif
	pCmdUI->Enable(m_EditorCtrl.CanPaste() && ::CountClipboardFormats() > 0);
}

void CEditorView::OnOptionsEditPasteHTML()
{
	// the HTML markup of what was copied (from a browser or an Office app), not its plain text
	InsertTextAtSelections(GetClipboardAsFormatID(::RegisterClipboardFormat(_T("HTML Format"))));
}

void CEditorView::OnUpdateOptionsEditPasteHTML(CCmdUI * pCmdUI)
{
	pCmdUI->Enable(!m_EditorCtrl.IsReadOnlyEditor() && ::IsClipboardFormatAvailable(::RegisterClipboardFormat(_T("HTML Format"))));
}

void CEditorView::OnOptionsEditPasteRFT()
{
	// the RTF code of what was copied (from Word, WordPad...), not its plain text
	InsertTextAtSelections(GetClipboardAsFormatID(::RegisterClipboardFormat(_T("Rich Text Format"))));
}

void CEditorView::OnUpdateOptionsEditPasteRFT(CCmdUI * pCmdUI)
{
	pCmdUI->Enable(!m_EditorCtrl.IsReadOnlyEditor() && ::IsClipboardFormatAvailable(::RegisterClipboardFormat(_T("Rich Text Format"))));
}

// Inserts text in place of each selection (or at each caret), as one undo step; line breaks become the file's
void CEditorView::InsertTextAtSelections(const CString& text)
{
	if (m_EditorCtrl.IsReadOnlyEditor() || text.IsEmpty()) return;
	const CString strText = ToEditorLineBreaks(text, m_EditorCtrl.GetEOLCString());
	CT2A utf8(strText, CP_UTF8);
	const Sci_Position nBytes = static_cast<Sci_Position>(strlen(utf8.m_psz));
	std::vector<std::pair<Sci_Position, Sci_Position>> ranges;
	const int nSel = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETSELECTIONS));
	for (int i = 0; i < nSel; ++i)
		ranges.emplace_back(m_EditorCtrl.DoCommand(SCI_GETSELECTIONNSTART, i), m_EditorCtrl.DoCommand(SCI_GETSELECTIONNEND, i));
	std::sort(ranges.begin(), ranges.end(), [](const auto& x, const auto& y) { return x.first > y.first; });
	m_EditorCtrl.DoCommand(SCI_BEGINUNDOACTION);
	for (const auto& r : ranges)
	{
		m_EditorCtrl.DoCommand(SCI_SETTARGETRANGE, r.first, r.second);
		m_EditorCtrl.DoCommand(SCI_REPLACETARGET, nBytes, reinterpret_cast<LPARAM>(utf8.m_psz));
	}
	m_EditorCtrl.DoCommand(SCI_ENDUNDOACTION);
	if (ranges.size() == 1) m_EditorCtrl.DoCommand(SCI_GOTOPOS, ranges[0].first + nBytes);
	m_EditorCtrl.DoCommand(SCI_SCROLLCARET);
}

CString CEditorView::GetClipboardPlainText()
{
	CString strText;
	if (!::IsClipboardFormatAvailable(CF_UNICODETEXT) || !AppUtils::OpenClipboardPatiently(m_hWnd)) return strText;
	HANDLE hData = ::GetClipboardData(CF_UNICODETEXT);
	if (hData)
	{
		const wchar_t* p = static_cast<const wchar_t*>(::GlobalLock(hData));
		if (p)
		{
			// at most the size of the data: the text may lack its closing zero
			const size_t nMax = ::GlobalSize(hData) / sizeof(wchar_t);
			strText = CString(p, static_cast<int>(wcsnlen(p, nMax)));
			::GlobalUnlock(hData);
		}
	}
	CloseClipboard();
	return strText;
}

CString CEditorView::GetClipboardAsFormatID(UINT idFormatID)
{
	// a text format kept as bytes: HTML Format (UTF-8, its fragment only) or Rich Text Format (ASCII)
	std::string bytes;
	if (!::IsClipboardFormatAvailable(idFormatID) || !AppUtils::OpenClipboardPatiently(m_hWnd)) return CString();
	HANDLE hData = ::GetClipboardData(idFormatID);
	if (hData)
	{
		const char* p = static_cast<const char*>(::GlobalLock(hData));
		if (p)
		{
			bytes.assign(p, strnlen(p, ::GlobalSize(hData)));
			::GlobalUnlock(hData);
		}
	}
	CloseClipboard();
	if (idFormatID != ::RegisterClipboardFormat(_T("HTML Format"))) return CString(CA2W(bytes.c_str(), CP_ACP));
	// CF_HTML: a header gives the byte offsets of the copied part (StartFragment, EndFragment)
	auto offset = [&](const char* key) -> long long
	{
		const size_t k = bytes.find(key);
		return k == std::string::npos ? -1 : _atoi64(bytes.c_str() + k + strlen(key));
	};
	long long a = offset("StartFragment:"), b = offset("EndFragment:");
	if (a < 0 || b < a || b > static_cast<long long>(bytes.size()))
	{
		a = offset("StartHTML:");
		b = offset("EndHTML:");
	}
	std::string html = (a >= 0 && b >= a && b <= static_cast<long long>(bytes.size())) ? bytes.substr(static_cast<size_t>(a), static_cast<size_t>(b - a)) : bytes;
	return CString(CA2W(html.c_str(), CP_UTF8));
}

void CEditorView::OnPasteWithDoubleQuote()
{
	// the clipboard text in double quotes; the clipboard itself is not changed
	const CString strText = GetClipboardPlainText();
	if (!strText.IsEmpty()) InsertTextAtSelections(_T("\"") + strText + _T("\""));
}

void CEditorView::OnUpdateOptionsPasteWithDoubleQuote(CCmdUI * pCmdUI)
{
	pCmdUI->Enable(m_EditorCtrl.CanPaste());
}

void CEditorView::OnPasteAtBeginAllFile()
{
	PasteInAllFiles(TRUE);
}

void CEditorView::OnPasteAtEndAllFile()
{
	PasteInAllFiles(FALSE);
}

void CEditorView::OnPasteWithForwardSlash()
{
	// the clipboard text with \ turned into /; the clipboard itself is not changed
	CString strText = GetClipboardPlainText();
	strText.Replace(_T('\\'), _T('/'));
	InsertTextAtSelections(strText);
}

void CEditorView::OnUpdateOptionsPasteWithForwardSlash(CCmdUI * pCmdUI)
{
	pCmdUI->Enable(m_EditorCtrl.CanPaste());
}

void CEditorView::OnOptionsEditSelectionToDoubleQuote()
{
	TransformSelections([](const CString& s) { return _T("\"") + s + _T("\""); });
}

void CEditorView::OnOptionsEditSelectionToNextParagraph()
{
	m_EditorCtrl.DoCommand(SCI_PARADOWNEXTEND);
}

void CEditorView::OnOptionsEditSelectionToPrevParagraph()
{
	m_EditorCtrl.DoCommand(SCI_PARAUPEXTEND);
}

void CEditorView::OnOptionsEditGotoNextParagraph()
{
	m_EditorCtrl.DoCommand(SCI_PARADOWN);
}

void CEditorView::OnOptionsEditGotoPrevParagraph()
{
	m_EditorCtrl.DoCommand(SCI_PARAUP);
}

void CEditorView::OnOptionsEditUndo()
{
	if (m_EditorCtrl.IsAllowUndo())
	{
		m_EditorCtrl.Undo();
		ApplyPendingUndoSelection(); // put back every cursor of a multi-selection edit
	}
	if (!m_EditorCtrl.IsAllowUndo() && !m_pDocument->IsModified())
	{
		AppUtils::UpdateModifiedDocumentTitle(m_pDocument, FALSE);
	}
}

void CEditorView::OnUpdateOptionsEditUndo(CCmdUI * pCmdUI)
{
	BOOL bIsAllowUndo = m_EditorCtrl.IsAllowUndo();
	pCmdUI->Enable(bIsAllowUndo);
	if (!bIsAllowUndo && !m_pDocument->IsModified())
	{
		AppUtils::UpdateModifiedDocumentTitle(m_pDocument, FALSE);
	}
}

void CEditorView::OnOptionsEditUndoAll()
{
	if (m_EditorCtrl.GetSelectionNumber() == SINGLE_SELECTION)
	{
		int nActionCount = 0;
		while (m_EditorCtrl.IsAllowUndo())
		{
			nActionCount++;
			OnOptionsEditUndo();
		}
		Log::Writef(Log::Level::Info, Log::Component::Editor, _T("Undid all %d actions."), nActionCount);
	}
}

void CEditorView::OnUpdateOptionsEditUndoAll(CCmdUI * pCmdUI)
{
	pCmdUI->Enable(m_EditorCtrl.IsAllowUndo() && m_EditorCtrl.GetSelectionNumber() == SINGLE_SELECTION);
}

void CEditorView::OnOptionsEditRedoAll()
{
	if (m_EditorCtrl.GetSelectionNumber() == SINGLE_SELECTION)
	{
		int nActionCount = 0;
		while (m_EditorCtrl.IsAllowRedo())
		{
			nActionCount++;
			OnOptionsEditRedo();
		}
		Log::Writef(Log::Level::Info, Log::Component::Editor, _T("Redid all %d actions."), nActionCount);
	}
}

void CEditorView::OnUpdateOptionsEditRedoAll(CCmdUI * pCmdUI)
{
	pCmdUI->Enable(m_EditorCtrl.IsAllowRedo() && m_EditorCtrl.GetSelectionNumber() == SINGLE_SELECTION);
}

void CEditorView::OnOptionsEditUndoAllFile()
{
	auto fSycnAction = [](CEditorDoc* pDoc) -> void {
		if (pDoc) {
			auto pView = pDoc->GetEditorView();
			if (pView)
			{
				auto pEditor = pView->GetEditorCtrl();
				if (pEditor->IsAllowUndo())
				{
					pEditor->Undo();
				}
				if (!pEditor->IsAllowUndo() && !pDoc->IsModified())
				{
					AppUtils::UpdateModifiedDocumentTitle(pDoc, FALSE);
				}			
			}
		}
	};
	AppUtils::SyncActionAllEditorDocuments(fSycnAction);
}

void CEditorView::OnUpdateOptionsEditUndoAllFile(CCmdUI * pCmdUI)
{
	pCmdUI->Enable(m_EditorCtrl.IsAllowUndo());
}

void CEditorView::OnOptionsEditRedoAllFile()
{
	auto fSycnAction = [](CEditorDoc* pDoc) -> void {
		if (pDoc) {
			auto pView = pDoc->GetEditorView();
			if (pView)
			{
				auto pEditor = pView->GetEditorCtrl();
				if (pEditor->IsAllowRedo())
				{
					pEditor->Redo();
				}
			}
		}
	};
	AppUtils::SyncActionAllEditorDocuments(fSycnAction);
}

void CEditorView::OnUpdateOptionsEditRedoAllFile(CCmdUI * pCmdUI)
{
	pCmdUI->Enable(m_EditorCtrl.IsAllowRedo());
}

void CEditorView::OnUpdateOptionsEOLInfo(CCmdUI* pCmdUI)
{
	pCmdUI->SetText(GetEOLStatusText());
	pCmdUI->Enable(TRUE);
}

void CEditorView::OnUpdateOptionsCaretInfo(CCmdUI * pCmdUI)
{
	// recomputed only when the selection or the text changed (SCN_UPDATEUI / SCN_MODIFIED)
	if (m_bSelectionInfoDirty || m_strSelectionInfoCache.IsEmpty())
	{
		m_strSelectionInfoCache = GetSelectionStatusText();
		m_bSelectionInfoDirty = FALSE;
	}
	pCmdUI->SetText(m_strSelectionInfoCache);
	pCmdUI->Enable(TRUE);
}

void CEditorView::OnUpdateOptionsLength(CCmdUI * pCmdUI)
{
	// shown only while the selected word has occurrences (an empty pane takes no room)
	CString strLine;
	if (m_nIndicatorCount > 0) strLine.Format(IDS_LENGTH_INDICATOR, m_nIndicatorCount);
	pCmdUI->SetText(strLine);
	pCmdUI->Enable(TRUE);
}

void CEditorView::OnUpdateIndicatorIndentation(CCmdUI* pCmdUI)
{
	// the indentation of this document: what Tab inserts (SCI_GETINDENT 0: the tab width)
	const bool bTabs = m_EditorCtrl.DoCommand(SCI_GETUSETABS) != 0;
	int nSize = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETINDENT));
	if (nSize <= 0 || bTabs) nSize = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETTABWIDTH));
	CString strLine;
	strLine.Format(bTabs ? _T("Tab Size: %d") : _T("Spaces: %d"), nSize);
	pCmdUI->SetText(strLine);
	pCmdUI->Enable(TRUE);
}

void CEditorView::OnUpdateOptionsFileType(CCmdUI * pCmdUI)
{
	CString strLine = DetectCurrentDocLanguage();
	if (m_bEnableLargeFileEditMode) strLine += _T("  (large file mode)");
	strLine.Format(IDS_CURRENT_LANGUAGE_INDICATOR, (LPCTSTR)strLine);
	pCmdUI->SetText(strLine);
	pCmdUI->Enable(TRUE);
}

void CEditorView::OnUpdateOptionsEncoding(CCmdUI * pCmdUI)
{
	CString strLine;
	strLine.Format(IDS_ENCODING_INDICATOR, (LPCTSTR)m_EditorCtrl.GetEncodingName());
	pCmdUI->SetText(strLine);
	pCmdUI->Enable(TRUE);
}

void CEditorView::OnOptionsEditRedo()
{
	if (m_EditorCtrl.IsAllowRedo())
	{
		m_EditorCtrl.Redo();
		ApplyPendingUndoSelection();
	}
}

void CEditorView::OnUpdateOptionsEditRedo(CCmdUI * pCmdUI)
{
	pCmdUI->Enable(m_EditorCtrl.IsAllowRedo());
}

void CEditorView::OnOptionsEditSelectAll()
{
	m_EditorCtrl.SelectAll(); // one selection covering the whole document (replaces multiple selections)
	m_EditorCtrl.SetFocus();
}

void CEditorView::OnOptionsEditSelectAllOccurrences()
{
	SelectAllOccurrences(m_EditorCtrl.GetSelectedText());
}

void CEditorView::OnOptionsEditSelectAllOccurrencesNotMCMW()
{
	SelectAllOccurrences(m_EditorCtrl.GetSelectedText(), SCFIND_NONE);
}

void CEditorView::OnOptionsViewLinenumbers()
{
	m_EditorCtrl.SetDisplayLinenumbers(!m_EditorCtrl.GetDisplayLinenumbers());
}

void CEditorView::UpdateDockPaneBookmark(int nLineNumber, BOOL bDeleteFromList, const CString& strPathName)
{
	// update dock pane
	CMainFrame* pFrame = AppUtils::GetMainFrame();
	if (!pFrame) return;

	CString strTextLine;
	m_EditorCtrl.GetTextFromLine(nLineNumber, strTextLine);

	BOOKMARK_LINE_DATA data;
	data._bDeleteFromList = bDeleteFromList;
	data._nLineNumber = nLineNumber;
	data._strLine = strTextLine;
	data._strTargetFile = strPathName;
	pFrame->AddBookmarkLineDataToPane(data);
}

void CEditorView::OnOptionsAddBookmark()
{
	CEditorDoc *pDoc = GetEditorDocument();
	if (!pDoc) return;
	CString strPathName = pDoc->GetPathName();
	if (!PathFileExists(strPathName)) return;
	int nBookmarkLine = m_EditorCtrl.GetCurrentLine();
	if (!m_EditorCtrl.IsLineHasBookMark(nBookmarkLine)
		&& m_EditorCtrl.AddBookMark(nBookmarkLine, strPathName))
	{
		UpdateDockPaneBookmark(nBookmarkLine, FALSE, strPathName);
	}
}

void CEditorView::OnUpdateOptionsAddBookmark(CCmdUI * pCmdUI)
{
	pCmdUI->Enable(!m_EditorCtrl.IsLineHasBookMark(m_EditorCtrl.GetCurrentLine()));
}

void CEditorView::OnOptionsDeleteBookmark()
{
	CEditorDoc *pDoc = GetEditorDocument();
	if (!pDoc) return;
	CString strPathName = pDoc->GetPathName();
	if (!PathFileExists(strPathName)) return;
	int nBookmarkLine = m_EditorCtrl.GetCurrentLine();
	if (m_EditorCtrl.IsLineHasBookMark(nBookmarkLine) 
		&& m_EditorCtrl.DeleteBookMark(nBookmarkLine, strPathName))
	{
		UpdateDockPaneBookmark(nBookmarkLine, TRUE, strPathName);
	}
}

void CEditorView::OnUpdateOptionsDeleteBookmark(CCmdUI * pCmdUI)
{
	pCmdUI->Enable(m_EditorCtrl.IsLineHasBookMark(m_EditorCtrl.GetCurrentLine()));
}

void CEditorView::OnOptionsDeleteAllBookmark()
{
	m_EditorCtrl.DeleteAllBookMark();
}

void CEditorView::OnUpdateOptionsDeleteAllBookmark(CCmdUI * pCmdUI)
{
	pCmdUI->Enable(m_EditorCtrl.HasBookmarks());
}

void CEditorView::OnOptionsToggleAutoComplete()
{
	TOGGLE_FLAG(AppSettingMgr.m_bEnableAutoComplete);
	if (!AppSettingMgr.m_bEnableAutoComplete)
	{
		Log::Write(Log::Level::Info, Log::Component::Editor, _T("Automatic completion lists are turned off. Press Ctrl+Space to show the list."));
	}
}

void CEditorView::OnUpdateOptionsToggleAutoComplete(CCmdUI * pCmdUI)
{
	pCmdUI->SetCheck(AppSettingMgr.m_bEnableAutoComplete);
}

void CEditorView::OnOptionsFindNextBookmark()
{
	m_EditorCtrl.FindNextBookmark();
}

void CEditorView::OnOptionsFindPrevBookmark()
{
	m_EditorCtrl.FindPreviousBookmark();
}

void CEditorView::OnOptionGotoline()
{
	QuickGotoLine dlg;
	dlg.DoModal();
}

void CEditorView::OnOptionSearch()
{
	CMainFrame* pFrame = AppUtils::GetMainFrame();
	if (!pFrame) return;
	pFrame->InitSearchReplaceFromEditor(m_EditorCtrl.GetSelectedText(), SEARCH_REPLACE_GOTO_DLG_TYPE::SEARCH);
}

void CEditorView::OnOptionReplace()
{
	CMainFrame* pFrame = AppUtils::GetMainFrame();
	if (!pFrame) return;
	pFrame->InitSearchReplaceFromEditor(m_EditorCtrl.GetSelectedText(), SEARCH_REPLACE_GOTO_DLG_TYPE::REPLACE);
}

void CEditorView::OnOptionsWrapLine()
{
	m_EditorCtrl.EnableTextWrappingMode(!m_EditorCtrl.IsEditorInWrapMode());
}

void CEditorView::OnUpdateOptionsWrapLine(CCmdUI * pCmdUI)
{
	pCmdUI->SetCheck(m_EditorCtrl.IsEditorInWrapMode());
}

void CEditorView::OnOptionsLongLineChecker()
{
	m_EditorCtrl.EnableLongLineChecker(!m_EditorCtrl.IsEditorLongLineCheckerEnable());
}

void CEditorView::OnUpdateOptionsLongLineChecker(CCmdUI * pCmdUI)
{
	pCmdUI->SetCheck(m_EditorCtrl.IsEditorLongLineCheckerEnable());
}

void CEditorView::OnUpdateIndicatorMode(CCmdUI* pCmdUI)
{
	// the modes that change what typing does; nothing in the usual case (the pane then takes no room)
	CString strText;
	auto add = [&strText](LPCTSTR s) { if (!strText.IsEmpty()) strText += _T("  |  "); strText += s; };
	if (m_EditorCtrl.GetOverstrike()) add(_T("Overtype"));
	if (AppSettingMgr.m_bColumnSelectionMode) add(_T("Column Selection"));
	if (m_EditorCtrl.IsReadOnlyEditor()) add(_T("Read Only"));
	pCmdUI->SetText(strText);
	pCmdUI->Enable(TRUE);
}

void CEditorView::OnOptionsToggleInsert()
{
	m_EditorCtrl.SetOverstrike(!m_EditorCtrl.GetOverstrike());
}

void CEditorView::OnOptionsFoldMargin()
{
	m_EditorCtrl.SetDisplayFolding(!m_EditorCtrl.GetDisplayFolding());
}

void CEditorView::OnUpdateOptionsFoldMargin(CCmdUI * pCmdUI)
{
	pCmdUI->SetCheck(m_EditorCtrl.GetDisplayFolding());
}

void CEditorView::OnOptionsSelectionMargin()
{
	m_EditorCtrl.SetDisplaySelection(!m_EditorCtrl.GetDisplaySelection());
}

void CEditorView::OnUpdateOptionsSelectionMargin(CCmdUI * pCmdUI)
{
	pCmdUI->SetCheck(m_EditorCtrl.GetDisplaySelection());
}

void CEditorView::OnUpdateOptionsViewLinenumbers(CCmdUI * pCmdUI)
{
	pCmdUI->SetCheck(m_EditorCtrl.GetDisplayLinenumbers());
}

void CEditorView::OnOptionsSelectToEnd()
{
	m_EditorCtrl.SetStartSelection(m_EditorCtrl.GetCurrentPosition());
	m_EditorCtrl.SetEndSelection(m_EditorCtrl.GetTextLength());
	m_EditorCtrl.SetFocus();
}

void CEditorView::OnOptionsSelectToBegin()
{
	m_EditorCtrl.SetStartSelection(0);
	m_EditorCtrl.SetEndSelection(m_EditorCtrl.GetCurrentPosition());
	m_EditorCtrl.SetFocus();
}

void CEditorView::OnOptionsSelectToWordLeft()
{
	m_EditorCtrl.DoCommand(SCI_WORDLEFTENDEXTEND);
}

void CEditorView::OnOptionsSelectToWordRight()
{
	m_EditorCtrl.DoCommand(SCI_WORDRIGHTENDEXTEND);
}

void CEditorView::OnOptionsSelectToPartLeft()
{
	m_EditorCtrl.DoCommand(SCI_WORDPARTLEFTEXTEND);
}

void CEditorView::OnOptionsSelectToPartRight()
{
	m_EditorCtrl.DoCommand(SCI_WORDPARTRIGHTEXTEND);
}

void CEditorView::OnOptionsRemoveDuplicateLineNotKeep()
{
	// lines that occur more than once all go
	EditCommandLines([](std::vector<CString>& lines)
	{
		std::unordered_map<std::wstring, int> count;
		for (const CString& line : lines) ++count[std::wstring(line)];
		lines.erase(std::remove_if(lines.begin(), lines.end(), [&](const CString& l) { return count[std::wstring(l)] > 1; }), lines.end());
	});
}

void CEditorView::OnOptionsRemoveDuplicateLine()
{
	// the first of equal lines stays
	EditCommandLines([](std::vector<CString>& lines)
	{
		std::unordered_set<std::wstring> seen;
		std::vector<CString> out;
		for (const CString& line : lines) if (seen.insert(std::wstring(line)).second) out.push_back(line);
		lines.swap(out);
	});
}

void CEditorView::OnOptionsRemoveDuplicateWordInLine()
{
	// in each line on its own, case matched
	EditCommandLines([](std::vector<CString>& lines)
	{
		for (CString& line : lines)
		{
			std::unordered_set<std::wstring> seen;
			line = RemoveDuplicateWords(line, seen, false);
		}
	});
}

void CEditorView::OnOptionsRemoveDuplicateWord()
{
	// across all the lines, case ignored
	EditCommandLines([](std::vector<CString>& lines)
	{
		std::unordered_set<std::wstring> seen;
		for (CString& line : lines) line = RemoveDuplicateWords(line, seen, true);
	});
}

void CEditorView::OnOptionsRemoveDuplicateMatchCaseWord()
{
	// across all the lines, case matched
	EditCommandLines([](std::vector<CString>& lines)
	{
		std::unordered_set<std::wstring> seen;
		for (CString& line : lines) line = RemoveDuplicateWords(line, seen, false);
	});
}

void CEditorView::OnOptionsRemoveEmptyLine()
{
	// empty lines and lines of only spaces or tabs
	EditCommandLines([](std::vector<CString>& lines)
	{
		lines.erase(std::remove_if(lines.begin(), lines.end(), [](const CString& l) { CString t(l); return t.Trim().IsEmpty(); }), lines.end());
	});
}

void CEditorView::OnOptionsRemoveLineContainX()
{
	if (m_EditorCtrl.IsReadOnlyEditor()) return;
	CEditWithXDlg dlg;
	dlg.m_strDlgCaption = _T("Delete Lines Containing Word (several words: separate them with commas)");
	if (dlg.DoModal() != IDOK) return;
	std::vector<CString> words = AppUtils::SplitterCString(dlg.m_sXInput, ",");
	words.erase(std::remove_if(words.begin(), words.end(), [](const CString& w) { return w.IsEmpty(); }), words.end());
	if (words.empty())
	{
		Msg::Show("Editor.Input.Empty");
		return;
	}
	EditCommandLines([&](std::vector<CString>& lines)
	{
		lines.erase(std::remove_if(lines.begin(), lines.end(), [&](const CString& l) { return LineContainsAll(l, words); }), lines.end());
	});
}

void CEditorView::OnOptionsRemoveLineNotContainX()
{
	if (m_EditorCtrl.IsReadOnlyEditor()) return;
	CEditWithXDlg dlg;
	dlg.m_strDlgCaption = _T("Delete Lines Not Containing Word (several words: separate them with commas)");
	if (dlg.DoModal() != IDOK) return;
	std::vector<CString> words = AppUtils::SplitterCString(dlg.m_sXInput, ",");
	words.erase(std::remove_if(words.begin(), words.end(), [](const CString& w) { return w.IsEmpty(); }), words.end());
	if (words.empty())
	{
		Msg::Show("Editor.Input.Empty");
		return;
	}
	EditCommandLines([&](std::vector<CString>& lines)
	{
		lines.erase(std::remove_if(lines.begin(), lines.end(), [&](const CString& l) { return !LineContainsAll(l, words); }), lines.end());
	});
}

void CEditorView::OnOptionsTrimLine()
{
	TrimLine(1);
}

void CEditorView::OnOptionsTrimTrailingLine()
{
	TrimLine(3);
}

void CEditorView::OnOptionsTrimHeadingLine()
{
	TrimLine(2);
}

void CEditorView::OnOptionsInsertFileAsText()
{
	// the text of a file in place of the selection (at the caret)
	if (m_EditorCtrl.IsReadOnlyEditor()) return;
	CFileDialog fileDlg(TRUE, NULL, NULL, OFN_FILEMUSTEXIST | OFN_HIDEREADONLY, _T("All Files (*.*)|*.*||"), this);
	fileDlg.m_ofn.lpstrTitle = _T("Insert Text from File");
	if (fileDlg.DoModal() != IDOK) return;
	CString stScript;
	if (PathUtils::OpenFile(fileDlg.GetPathName(), stScript)) InsertTextAtSelections(stScript);
	m_EditorCtrl.SetFocus();
}

void CEditorView::OnOptionsInsertLineAbove()
{
	// an empty line above the caret line; the caret goes to it
	if (m_EditorCtrl.IsReadOnlyEditor()) return;
	const Sci_Position line = m_EditorCtrl.DoCommand(SCI_LINEFROMPOSITION, m_EditorCtrl.DoCommand(SCI_GETCURRENTPOS));
	const Sci_Position start = m_EditorCtrl.DoCommand(SCI_POSITIONFROMLINE, line);
	CT2A eol(m_EditorCtrl.GetEOLCString(), CP_UTF8);
	m_EditorCtrl.DoCommand(SCI_INSERTTEXT, start, reinterpret_cast<LPARAM>(eol.m_psz));
	m_EditorCtrl.DoCommand(SCI_GOTOPOS, start);
	m_EditorCtrl.SetFocus();
}

void CEditorView::OnOptionsInsertLineBelow()
{
	// an empty line below the caret line; the caret goes to it
	if (m_EditorCtrl.IsReadOnlyEditor()) return;
	const Sci_Position line = m_EditorCtrl.DoCommand(SCI_LINEFROMPOSITION, m_EditorCtrl.DoCommand(SCI_GETCURRENTPOS));
	const Sci_Position end = m_EditorCtrl.DoCommand(SCI_GETLINEENDPOSITION, line);
	CT2A eol(m_EditorCtrl.GetEOLCString(), CP_UTF8);
	m_EditorCtrl.DoCommand(SCI_INSERTTEXT, end, reinterpret_cast<LPARAM>(eol.m_psz));
	m_EditorCtrl.DoCommand(SCI_GOTOPOS, end + static_cast<Sci_Position>(strlen(eol.m_psz)));
	m_EditorCtrl.SetFocus();
}

void CEditorView::OnOptionsIncreaseSelectionToWordLeft()
{
	m_EditorCtrl.DoCommand(SCI_WORDLEFTEXTEND);
	m_EditorCtrl.SetFocus();
}

void CEditorView::OnOptionsIncreaseSelectionToWordRight()
{
	m_EditorCtrl.DoCommand(SCI_WORDRIGHTEXTEND);
	m_EditorCtrl.SetFocus();
}

void CEditorView::OnOptionsIncreaseSelectionToPartLeft()
{
	m_EditorCtrl.DoCommand(SCI_WORDPARTLEFTEXTEND);
	m_EditorCtrl.SetFocus();
}

void CEditorView::OnOptionsIncreaseSelectionToPartRight()
{
	m_EditorCtrl.DoCommand(SCI_WORDPARTRIGHTEXTEND);
	m_EditorCtrl.SetFocus();
}

void CEditorView::OnOptionsIncreaseSelectionToQuote()
{
	int nSels = m_EditorCtrl.GetSelectionNumber();
	if (nSels > 1)
	{
		std::vector<int> beforeSelectCarets;
		beforeSelectCarets.reserve(nSels);
		for (int i = 0; i < nSels; ++i)
		{
			beforeSelectCarets.push_back(m_EditorCtrl.GetSelectionNumberCaret(i));
		}
		for (int i = 0; i < beforeSelectCarets.size(); ++i)
		{
			int current = beforeSelectCarets[i];
			int targetNextDoubleQuote = m_EditorCtrl.FindNextMatchWordPostion(_T("\""), current, 0);
			int targetPreviousDoubleQuote = m_EditorCtrl.FindPreviousMatchWordPostion(_T("\""), current, current, 0);
			int targetNextSingleQuote = m_EditorCtrl.FindNextMatchWordPostion(_T("'"), current, 0);
			int targetPreviousSingleQuote = m_EditorCtrl.FindPreviousMatchWordPostion(_T("'"), current, current, 0);

			if ((targetPreviousDoubleQuote != -1 && targetNextDoubleQuote != -1) || (targetPreviousSingleQuote != -1 && targetNextSingleQuote != -1))
			{
				if (targetPreviousDoubleQuote >= targetPreviousSingleQuote)
				{
					m_EditorCtrl.DoCommand(SCI_ADDSELECTION, targetNextDoubleQuote, targetPreviousDoubleQuote + 1);
				}
				else
				{
					m_EditorCtrl.DoCommand(SCI_ADDSELECTION, targetNextSingleQuote, targetPreviousSingleQuote + 1);
				}
			}
			else
			{
				int wordStart = m_EditorCtrl.GetWordStartPosition(current, TRUE);
				int wordEnd = m_EditorCtrl.GetWordEndPosition(current, TRUE);
				m_EditorCtrl.DoCommand(SCI_ADDSELECTION, wordEnd, wordStart);
			}
		}
	}
	else
	{
		int current = m_EditorCtrl.GetCurrentPosition();
		int targetNextDoubleQuote = m_EditorCtrl.FindNextMatchWordPostion(_T("\""), current, 0);
		int targetPreviousDoubleQuote = m_EditorCtrl.FindPreviousMatchWordPostion(_T("\""), current, m_EditorCtrl.GetSelectionStartPosition(), 0);
		int targetNextSingleQuote = m_EditorCtrl.FindNextMatchWordPostion(_T("'"), current, 0);
		int targetPreviousSingleQuote = m_EditorCtrl.FindPreviousMatchWordPostion(_T("'"), current, m_EditorCtrl.GetSelectionStartPosition(), 0);

		if ((targetPreviousDoubleQuote != -1 && targetNextDoubleQuote != -1) || (targetPreviousSingleQuote != -1 && targetNextSingleQuote != -1))
		{
			if (targetPreviousDoubleQuote >= targetPreviousSingleQuote)
			{
				m_EditorCtrl.SetSelectionRange(targetPreviousDoubleQuote + 1, targetNextDoubleQuote);
			}
			else
			{
				m_EditorCtrl.SetSelectionRange(targetPreviousSingleQuote + 1, targetNextSingleQuote);
			}
		}
		else
		{
			int wordStart = m_EditorCtrl.GetWordStartPosition(current, TRUE);
			int wordEnd = m_EditorCtrl.GetWordEndPosition(current, TRUE);
			m_EditorCtrl.SetSelectionRange(wordStart, wordEnd);
		}
	}
	m_EditorCtrl.SetFocus();
}

void CEditorView::OnOptionsIncreaseSelectionToLine()
{
	m_EditorCtrl.DoCommand(SCI_HOME);
	m_EditorCtrl.DoCommand(SCI_LINEENDEXTEND);
	m_EditorCtrl.SetFocus();
}

void CEditorView::OnOptionsDeleteLine()
{
	m_EditorCtrl.DoCommand(SCI_LINEDELETE);
	m_EditorCtrl.SetFocus();
}

void CEditorView::OnOptionsInsertXAtBeginLine()
{
	if (m_EditorCtrl.IsReadOnlyEditor()) return;
	CEditWithXDlg dlg;
	dlg.m_strDlgCaption = _T("Insert at Start of Lines");
	if (dlg.DoModal() != IDOK) return;
	if (dlg.m_sXInput.IsEmpty())
	{
		Msg::Show("Editor.Input.Empty");
		return;
	}
	const CString what = dlg.m_sXInput;
	EditCommandLines([&](std::vector<CString>& lines) { for (CString& line : lines) line = what + line; });
}

void CEditorView::OnOptionsInsertXAtEndLine()
{
	if (m_EditorCtrl.IsReadOnlyEditor()) return;
	CEditWithXDlg dlg;
	dlg.m_strDlgCaption = _T("Insert at End of Lines");
	if (dlg.DoModal() != IDOK) return;
	if (dlg.m_sXInput.IsEmpty())
	{
		Msg::Show("Editor.Input.Empty");
		return;
	}
	const CString what = dlg.m_sXInput;
	EditCommandLines([&](std::vector<CString>& lines) { for (CString& line : lines) line += what; });
}

void CEditorView::OnOptionsInsertEndLineNumberIndex()
{
	if (m_EditorCtrl.IsReadOnlyEditor()) return;
	CEditWithXDlg dlg;
	dlg.m_sXInput = _T("1");
	dlg.m_strDlgCaption = _T("Line Number Suffix: first number");
	if (dlg.DoModal() != IDOK) return;
	if (dlg.m_sXInput.Trim().IsEmpty())
	{
		Msg::Show("Editor.Input.Empty");
		return;
	}
	int n = AppUtils::CStringToInt(dlg.m_sXInput);
	EditCommandLines([&](std::vector<CString>& lines) { for (CString& line : lines) line += _T(" - ") + AppUtils::IntToCString(n++); });
}

void CEditorView::OnOptionsInsertLineNumberIndex()
{
	if (m_EditorCtrl.IsReadOnlyEditor()) return;
	CEditWithXDlg dlg;
	dlg.m_sXInput = _T("1");
	dlg.m_strDlgCaption = _T("Line Number Prefix: first number");
	if (dlg.DoModal() != IDOK) return;
	if (dlg.m_sXInput.Trim().IsEmpty())
	{
		Msg::Show("Editor.Input.Empty");
		return;
	}
	int n = AppUtils::CStringToInt(dlg.m_sXInput);
	EditCommandLines([&](std::vector<CString>& lines) { for (CString& line : lines) line = AppUtils::IntToCString(n++) + _T(" - ") + line; });
}

void CEditorView::OnOptionsInsertLineAlphabetIndex()
{
	if (m_EditorCtrl.IsReadOnlyEditor()) return;
	CEditWithXDlg dlg;
	dlg.m_sXInput = _T("A");
	dlg.m_strDlgCaption = _T("Alphabetic Prefix: first letter");
	if (dlg.DoModal() != IDOK) return;
	const CString start = dlg.m_sXInput.Trim();
	if (start.IsEmpty())
	{
		Msg::Show("Editor.Input.Empty");
		return;
	}
	const TCHAR c = start[0];
	if (start.GetLength() != 1 || !((c >= _T('A') && c <= _T('Z')) || (c >= _T('a') && c <= _T('z'))))
	{
		Msg::Show("Editor.Input.SingleLetter");
		return;
	}
	const bool bLower = c >= _T('a');
	int n = c - (bLower ? _T('a') : _T('A'));
	EditCommandLines([&](std::vector<CString>& lines) { for (CString& line : lines) line = AlphabeticLabel(n++, bLower) + _T(" - ") + line; });
}

void CEditorView::OnOptionsInsertLineRomanIndex()
{
	if (m_EditorCtrl.IsReadOnlyEditor()) return;
	CEditWithXDlg dlg;
	dlg.m_sXInput = _T("1");
	dlg.m_strDlgCaption = _T("Roman Numeral Prefix: first number");
	if (dlg.DoModal() != IDOK) return;
	if (dlg.m_sXInput.Trim().IsEmpty())
	{
		Msg::Show("Editor.Input.Empty");
		return;
	}
	int n = AppUtils::CStringToInt(dlg.m_sXInput);
	int first = 0, last = 0;
	GetCommandLineRange(first, last, TRUE);
	if (n < 1 || n + (last - first) > 3999) // every line needs a number from 1 to 3999
	{
		Msg::Show("Editor.Input.Range", { { L"min", 1 }, { L"max", 3999 - (last - first) } });
		return;
	}
	EditCommandLines([&](std::vector<CString>& lines) { for (CString& line : lines) line = AppUtils::DecimalToRomanNumerals(n++) + _T(" - ") + line; });
}

// The lines a line command works on: the lines of the selection (a selection ending at the start of a line
// does not take that line), else every line (the empty line after a final line break is not taken),
// else only the caret line when bAllLinesWhenNoSelection is false.
void CEditorView::GetCommandLineRange(int& firstLine, int& lastLine, BOOL bAllLinesWhenNoSelection)
{
	const int lineCount = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETLINECOUNT));
	if (!m_EditorCtrl.IsSelectionEmpty())
	{
		const Sci_Position selStart = m_EditorCtrl.DoCommand(SCI_GETSELECTIONSTART);
		const Sci_Position selEnd = m_EditorCtrl.DoCommand(SCI_GETSELECTIONEND);
		firstLine = static_cast<int>(m_EditorCtrl.DoCommand(SCI_LINEFROMPOSITION, selStart));
		lastLine = static_cast<int>(m_EditorCtrl.DoCommand(SCI_LINEFROMPOSITION, selEnd));
		if (lastLine > firstLine && m_EditorCtrl.DoCommand(SCI_POSITIONFROMLINE, lastLine) == selEnd) --lastLine;
		return;
	}
	if (!bAllLinesWhenNoSelection)
	{
		firstLine = lastLine = static_cast<int>(m_EditorCtrl.DoCommand(SCI_LINEFROMPOSITION, m_EditorCtrl.DoCommand(SCI_GETCURRENTPOS)));
		return;
	}
	firstLine = 0;
	lastLine = lineCount - 1;
	if (lastLine > 0 && m_EditorCtrl.DoCommand(SCI_POSITIONFROMLINE, lastLine) == m_EditorCtrl.DoCommand(SCI_GETLINEENDPOSITION, lastLine)) --lastLine;
}

// Replaces the lines of a line command (GetCommandLineRange) with fn(lines), as one undo step.
// fn may change, add or remove lines. The line break after the last line stays as it was.
// When the number of lines stays the same, only the changed lines are replaced, so bookmarks and folds stay put. Returns FALSE when nothing changed.
BOOL CEditorView::EditCommandLines(const std::function<void(std::vector<CString>&)>& fn, BOOL bAllLinesWhenNoSelection)
{
	if (m_EditorCtrl.IsReadOnlyEditor()) return FALSE;
	const BOOL bHadSelection = !m_EditorCtrl.IsSelectionEmpty();
	int firstLine = 0, lastLine = 0;
	GetCommandLineRange(firstLine, lastLine, bAllLinesWhenNoSelection);
	const int lineCount = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETLINECOUNT));
	Sci_Position start = m_EditorCtrl.DoCommand(SCI_POSITIONFROMLINE, firstLine);
	Sci_Position end = m_EditorCtrl.DoCommand(SCI_GETLINEENDPOSITION, lastLine);
	CString strText;
	if (end > start) m_EditorCtrl.GetTextRange(strText, static_cast<size_t>(start), static_cast<size_t>(end));
	// the lines, split at any line break
	std::vector<CString> lines;
	{
		int from = 0;
		for (int i = 0; i < strText.GetLength(); ++i)
		{
			if (strText[i] != _T('\r') && strText[i] != _T('\n')) continue;
			lines.push_back(strText.Mid(from, i - from));
			if (strText[i] == _T('\r') && i + 1 < strText.GetLength() && strText[i + 1] == _T('\n')) ++i;
			from = i + 1;
		}
		lines.push_back(strText.Mid(from));
	}
	const std::vector<CString> before = lines;
	fn(lines);
	if (lines == before) return FALSE;
	const CString eol = m_EditorCtrl.GetEOLCString();
	CString strNew;
	for (size_t i = 0; i < lines.size(); ++i)
	{
		if (i) strNew += eol;
		strNew += lines[i];
	}
	if (lines.empty())
	{
		// every line removed: its line break goes too (the one after it, else the one before it)
		if (lastLine + 1 < lineCount) end = m_EditorCtrl.DoCommand(SCI_POSITIONFROMLINE, lastLine + 1);
		else if (firstLine > 0) start = m_EditorCtrl.DoCommand(SCI_GETLINEENDPOSITION, firstLine - 1);
	}
	const int nFirstVisible = m_EditorCtrl.GetFirstVisibleLine();
	const Sci_Position caretLine = m_EditorCtrl.DoCommand(SCI_LINEFROMPOSITION, m_EditorCtrl.DoCommand(SCI_GETCURRENTPOS));
	CT2A utf8(strNew, TF_UTF8);
	const Sci_Position nBytes = static_cast<Sci_Position>(strlen(utf8.m_psz));
	m_EditorCtrl.DoCommand(SCI_BEGINUNDOACTION);
	if (lines.size() == before.size())
	{
		// as many lines as before: only the changed lines are replaced (bookmarks, markers and folds stay on their lines)
		for (int i = static_cast<int>(lines.size()) - 1; i >= 0; --i)
		{
			if (lines[i] == before[i]) continue;
			CT2A lineUtf8(lines[i], TF_UTF8);
			m_EditorCtrl.DoCommand(SCI_SETTARGETRANGE, m_EditorCtrl.DoCommand(SCI_POSITIONFROMLINE, firstLine + i), m_EditorCtrl.DoCommand(SCI_GETLINEENDPOSITION, firstLine + i));
			m_EditorCtrl.DoCommand(SCI_REPLACETARGET, strlen(lineUtf8.m_psz), reinterpret_cast<LPARAM>(lineUtf8.m_psz));
		}
	}
	else
	{
		m_EditorCtrl.DoCommand(SCI_SETTARGETRANGE, start, end);
		m_EditorCtrl.DoCommand(SCI_REPLACETARGET, nBytes, reinterpret_cast<LPARAM>(utf8.m_psz));
	}
	m_EditorCtrl.DoCommand(SCI_ENDUNDOACTION);
	if (bHadSelection && nBytes > 0)
	{
		m_EditorCtrl.DoCommand(SCI_SETSEL, start, start + nBytes); // the new lines stay selected
	}
	else
	{
		const Sci_Position newLineCount = m_EditorCtrl.DoCommand(SCI_GETLINECOUNT);
		const Sci_Position line = (std::min)(caretLine, newLineCount - 1);
		m_EditorCtrl.DoCommand(SCI_GOTOPOS, m_EditorCtrl.DoCommand(SCI_POSITIONFROMLINE, line));
	}
	m_EditorCtrl.SetFirstVisibleLine(nFirstVisible);
	m_EditorCtrl.SetFocus();
	return TRUE;
}

void CEditorView::OnOptionsSplitLineWithDelimiter()
{
	if (m_EditorCtrl.IsReadOnlyEditor()) return;
	CEditWithXDlg dlg;
	dlg.m_sXInput = _T(",");
	dlg.m_strDlgCaption = _T("Split Line by Delimiter");
	if (dlg.DoModal() != IDOK) return;
	if (dlg.m_sXInput.IsEmpty())
	{
		Msg::Show("Editor.Input.Empty");
		return;
	}
	const CString delimiter = dlg.m_sXInput;
	EditCommandLines([&](std::vector<CString>& lines)
	{
		std::vector<CString> out;
		for (const CString& line : lines)
		{
			int from = 0;
			for (int p = line.Find(delimiter); p >= 0; p = line.Find(delimiter, from))
			{
				out.push_back(line.Mid(from, p - from));
				from = p + delimiter.GetLength();
			}
			out.push_back(line.Mid(from));
		}
		lines.swap(out);
	}, FALSE); // without a selection: the caret line
}

void CEditorView::OnOptionsJoinLineWithDelimiter()
{
	if (m_EditorCtrl.IsReadOnlyEditor()) return;
	CEditWithXDlg dlg;
	dlg.m_sXInput = _T(", ");
	dlg.m_strDlgCaption = _T("Join Lines with Delimiter");
	if (dlg.DoModal() != IDOK) return;
	const CString delimiter = dlg.m_sXInput; // may be empty: the lines are joined without anything between them
	EditCommandLines([&](std::vector<CString>& lines)
	{
		CString joined;
		bool bFirst = true;
		for (const CString& line : lines)
		{
			CString t(line);
			if (t.Trim().IsEmpty()) continue; // blank lines are left out
			if (!bFirst) joined += delimiter;
			joined += line;
			bFirst = false;
		}
		lines.assign(1, joined);
	});
}

void CEditorView::SortLineByOptions(SORT_LINE_OPT sortOptions)
{
	// the selected lines, else every line; equal lines keep their order
	EditCommandLines([&](std::vector<CString>& lines)
	{
		switch (sortOptions)
		{
		case SORT_LINE_OPT::ASCENDING:
			std::stable_sort(lines.begin(), lines.end(), [](const CString& a, const CString& b) { return a.GetLength() < b.GetLength(); });
			break;
		case SORT_LINE_OPT::DESCENDING:
			std::stable_sort(lines.begin(), lines.end(), [](const CString& a, const CString& b) { return a.GetLength() > b.GetLength(); });
			break;
		case SORT_LINE_OPT::FROMATOZ: // the order of Windows File Explorer: case ignored, numbers by value (2 before 10)
			std::stable_sort(lines.begin(), lines.end(), [](const CString& a, const CString& b) { return StrCmpLogicalW(a, b) < 0; });
			break;
		case SORT_LINE_OPT::FROMZTOA:
			std::stable_sort(lines.begin(), lines.end(), [](const CString& a, const CString& b) { return StrCmpLogicalW(a, b) > 0; });
			break;
		}
	});
}

void CEditorView::OnOptionsSortLineAscending()
{
	SortLineByOptions(SORT_LINE_OPT::ASCENDING);
}

void CEditorView::OnOptionsSortLineDescending()
{
	SortLineByOptions(SORT_LINE_OPT::DESCENDING);
}

void CEditorView::OnOptionsSortLineAZ()
{
	SortLineByOptions(SORT_LINE_OPT::FROMATOZ);
}

void CEditorView::OnOptionsSortLineZA()
{
	SortLineByOptions(SORT_LINE_OPT::FROMZTOA);
}

// Replaces each selection with fn(its text), as one undo step. Without a selection: the word at the caret.
// A single selection stays selected over the new text. Returns FALSE when nothing changed.
BOOL CEditorView::TransformSelections(const std::function<CString(const CString&)>& fn)
{
	if (m_EditorCtrl.IsReadOnlyEditor()) return FALSE;
	std::vector<std::pair<Sci_Position, Sci_Position>> ranges;
	const int nSel = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETSELECTIONS));
	for (int i = 0; i < nSel; ++i)
	{
		const Sci_Position a = m_EditorCtrl.DoCommand(SCI_GETSELECTIONNSTART, i);
		const Sci_Position b = m_EditorCtrl.DoCommand(SCI_GETSELECTIONNEND, i);
		if (b > a) ranges.emplace_back(a, b);
	}
	const BOOL bWordAtCaret = ranges.empty();
	if (bWordAtCaret)
	{
		const Sci_Position caret = m_EditorCtrl.DoCommand(SCI_GETCURRENTPOS);
		const Sci_Position a = m_EditorCtrl.DoCommand(SCI_WORDSTARTPOSITION, caret, TRUE);
		const Sci_Position b = m_EditorCtrl.DoCommand(SCI_WORDENDPOSITION, caret, TRUE);
		if (b <= a) return FALSE;
		ranges.emplace_back(a, b);
	}
	// from the end of the file back, so the earlier positions stay valid
	std::sort(ranges.begin(), ranges.end(), [](const auto& x, const auto& y) { return x.first > y.first; });
	const int nFirstVisible = m_EditorCtrl.GetFirstVisibleLine();
	BOOL bChanged = FALSE;
	Sci_Position newEnd = 0;
	for (const auto& r : ranges)
	{
		CString strText;
		m_EditorCtrl.GetTextRange(strText, static_cast<size_t>(r.first), static_cast<size_t>(r.second));
		const CString strNew = fn(strText);
		CT2A utf8(strNew, CP_UTF8);
		newEnd = r.first + static_cast<Sci_Position>(strlen(utf8.m_psz));
		if (strNew == strText) continue;
		if (!bChanged) m_EditorCtrl.DoCommand(SCI_BEGINUNDOACTION);
		bChanged = TRUE;
		m_EditorCtrl.DoCommand(SCI_SETTARGETRANGE, r.first, r.second);
		m_EditorCtrl.DoCommand(SCI_REPLACETARGET, strlen(utf8.m_psz), reinterpret_cast<LPARAM>(utf8.m_psz));
	}
	if (!bChanged) return FALSE;
	m_EditorCtrl.DoCommand(SCI_ENDUNDOACTION);
	if (ranges.size() == 1)
	{
		if (bWordAtCaret) m_EditorCtrl.DoCommand(SCI_GOTOPOS, newEnd);
		else m_EditorCtrl.DoCommand(SCI_SETSEL, ranges[0].first, newEnd);
	}
	m_EditorCtrl.SetFirstVisibleLine(nFirstVisible);
	return TRUE;
}

void CEditorView::OnOptionsToUpperCase()
{
	TransformSelections([](const CString& s) { return MapLetterCase(s, LCMAP_UPPERCASE); });
}

void CEditorView::OnOptionsToLowerCase()
{
	TransformSelections([](const CString& s) { return MapLetterCase(s, LCMAP_LOWERCASE); });
}

void CEditorView::OnOptionsToReverseText()
{
	// the characters in reverse order; a CR LF line break and a character outside the BMP stay whole
	TransformSelections([](const CString& s)
	{
		std::vector<CString> units;
		for (int i = 0; i < s.GetLength(); ++i)
		{
			const bool bPair = i + 1 < s.GetLength() &&
				((s[i] == _T('\r') && s[i + 1] == _T('\n')) || (IS_HIGH_SURROGATE(s[i]) && IS_LOW_SURROGATE(s[i + 1])));
			units.push_back(s.Mid(i, bPair ? 2 : 1));
			if (bPair) ++i;
		}
		CString out;
		for (auto it = units.rbegin(); it != units.rend(); ++it) out += *it;
		return out;
	});
}

void CEditorView::OnOptionsToCamelCase()
{
	TransformSelections([](const CString& s) { return ToIdentifierStyle(s, _T(""), IdentifierCase::Camel); });
}

void CEditorView::OnOptionsToPascalCase()
{
	TransformSelections([](const CString& s) { return ToIdentifierStyle(s, _T(""), IdentifierCase::Title); });
}

void CEditorView::OnOptionsToLowerSnakeCase()
{
	TransformSelections([](const CString& s) { return ToIdentifierStyle(s, _T("_"), IdentifierCase::Lower); });
}

void CEditorView::OnOptionsToUpperSnakeCase()
{
	TransformSelections([](const CString& s) { return ToIdentifierStyle(s, _T("_"), IdentifierCase::Upper); });
}

void CEditorView::OnOptionsToPascalSnakeCase()
{
	TransformSelections([](const CString& s) { return ToIdentifierStyle(s, _T("_"), IdentifierCase::Title); });
}

void CEditorView::OnOptionsToPascalKebabCase()
{
	TransformSelections([](const CString& s) { return ToIdentifierStyle(s, _T("-"), IdentifierCase::Title); });
}

void CEditorView::OnOptionsToLowerKebabCase()
{
	TransformSelections([](const CString& s) { return ToIdentifierStyle(s, _T("-"), IdentifierCase::Lower); });
}

void CEditorView::OnOptionsToUpperKebabCase()
{
	TransformSelections([](const CString& s) { return ToIdentifierStyle(s, _T("-"), IdentifierCase::Upper); });
}

void CEditorView::OnOptionsToTitleUpperCase()
{
	// the first letter of each word upper case, the others lower case
	TransformSelections([](const CString& s)
	{
		CString out = MapLetterCase(s, LCMAP_LOWERCASE);
		bool bWordStart = true;
		for (int i = 0; i < out.GetLength(); ++i)
		{
			const TCHAR c = out[i];
			if (IsCharAlphaNumeric(c))
			{
				if (bWordStart) out.SetAt(i, MapLetterCase(CString(c), LCMAP_UPPERCASE)[0]);
				bWordStart = false;
			}
			else if (c != _T('\'') && c != 0x2019) bWordStart = true; // don't, it's: one word
		}
		return out;
	});
}

void CEditorView::OnOptionsToDotCase()
{
	TransformSelections([](const CString& s) { return ToIdentifierStyle(s, _T("."), IdentifierCase::Lower); });
}

void CEditorView::OnOptionsToSentenceCase()
{
	// lower case, then the first letter of each sentence upper case (a sentence ends with . ! or ? and a space)
	TransformSelections([](const CString& s)
	{
		CString out = MapLetterCase(s, LCMAP_LOWERCASE);
		bool bSentenceStart = true, bAfterEnd = false;
		for (int i = 0; i < out.GetLength(); ++i)
		{
			const TCHAR c = out[i];
			if (IsCharAlpha(c))
			{
				if (bSentenceStart) out.SetAt(i, MapLetterCase(CString(c), LCMAP_UPPERCASE)[0]);
				bSentenceStart = bAfterEnd = false;
			}
			else if (c == _T('.') || c == _T('!') || c == _T('?')) bAfterEnd = true;
			else if (c == _T(' ') || c == _T('\t') || c == _T('\r') || c == _T('\n')) { if (bAfterEnd) bSentenceStart = true; }
			else if (!bSentenceStart) bAfterEnd = false;
		}
		return out;
	});
}

void CEditorView::OnOptionsPascalCaseToSplitCase()
{
	// HelloWorld, helloWorld, XMLParser -> Hello World, hello World, XML Parser
	TransformSelections([](const CString& s)
	{
		CString out;
		for (int i = 0; i < s.GetLength(); ++i)
		{
			if (i > 0 && IsCaseBoundary(s, i)) out += _T(' ');
			out += s[i];
		}
		return out;
	});
}

// ---------------------------------------------------------------------------------------------------------
// Encoding menu, reload, line endings (status bar)
//
// Reload with an encoding reads the bytes of the file again with that encoding (the text shown can change,
// the file is not written). Convert keeps the text and changes the encoding the next save writes.

BOOL CEditorView::ConfirmDiscardForReload()
{
	CEditorDoc* pDoc = GetEditorDocument();
	if (!pDoc || !pDoc->IsModified()) return TRUE;
	const int nAnswer = Msg::Show("File.Reload.UnsavedChanges", { { L"file", pDoc->GetPathName() } });
	if (nAnswer == IDCANCEL) return FALSE;
	if (nAnswer == IDYES)
	{
		pDoc->DoSaveDocument();
		return !pDoc->IsModified(); // save failed or cancelled: do not reload
	}
	return TRUE;
}

BOOL CEditorView::ReloadFromDisk(int nEncoding)
{
	CEditorDoc* pDoc = GetEditorDocument();
	if (!pDoc || !PathFileExists(pDoc->GetPathName())) return FALSE;
	if (!ConfirmDiscardForReload()) return FALSE;
	if (nEncoding != RELOAD_KEEP_ENCODING) m_encodingUser = nEncoding;
	const int nVisualLine = m_EditorCtrl.GetFirstVisibleLine();
	const int nCurPos = m_EditorCtrl.GetCurrentPosition();
	TemporarySettings.m_bIsReloadDocument = TRUE;
	OnInitialUpdate();
	TemporarySettings.m_bIsReloadDocument = FALSE;
	m_bExternalChangeKept = FALSE;
	m_bFileMissingKept = FALSE;
	pDoc->SetModifiedFlag(FALSE);
	AppUtils::UpdateModifiedDocumentTitle(pDoc, FALSE);
	// undo history starts again with the reloaded text; caret and scroll position are kept where possible
	m_EditorCtrl.SetFirstVisibleLine(nVisualLine);
	m_EditorCtrl.GotoPosition((std::min)(nCurPos, m_EditorCtrl.GetTextLength()));
	m_strEolStatusCache.Empty();
	Log::Write(Log::Level::Info, Log::Component::Editor, AfxCStringFormat(_T("Reloading %s as %s."), (LPCTSTR)pDoc->GetPathName(), (LPCTSTR)m_EditorCtrl.GetEncodingName()));
	return TRUE;
}

void CEditorView::ConvertToEncoding(int nEncoding, bool bBOM)
{
	CEditorDoc* pDoc = GetEditorDocument();
	if (!pDoc) return;
	if (m_EditorCtrl.IsReadOnlyEditor())
	{
		Msg::Show("Editor.ReadOnly.CannotConvert");
		return;
	}
	CString strError;
	if (!m_EditorCtrl.CanEncodeAs(nEncoding, bBOM, strError))
	{
		if (IDYES != Msg::Show("Encoding.Convert.Unencodable", { { L"details", strError } })) return;
		if (!m_EditorCtrl.ReplaceUnencodableCharacters(nEncoding))
		{
			Msg::Show("Encoding.Convert.Failed");
			return;
		}
	}
	m_EditorCtrl.SetPendingEncoding(nEncoding, bBOM);
	const BOOL bModified = m_EditorCtrl.DoCommand(SCI_GETMODIFY) != 0 || m_EditorCtrl.HasPendingEncodingChange();
	pDoc->SetModifiedFlag(bModified);
	AppUtils::UpdateModifiedDocumentTitle(pDoc, bModified);
	Log::Write(Log::Level::Info, Log::Component::Editor, AfxCStringFormat(_T("Converted %s to %s (applied when the file is saved)."), (LPCTSTR)pDoc->GetTitle(), (LPCTSTR)m_EditorCtrl.GetEncodingName()));
}

namespace
{
	bool SameEncoding(int a, int b)
	{
		return EncodingCatalog::ResolveAnsi(a == -1 ? CP_UTF8 : a) == EncodingCatalog::ResolveAnsi(b == -1 ? CP_UTF8 : b);
	}
}

void CEditorView::UpdateReloadCommand(CCmdUI* pCmdUI, int nEncoding)
{
	CEditorDoc* pDoc = GetEditorDocument();
	pCmdUI->Enable(pDoc && PathFileExists(pDoc->GetPathName()) && EncodingCatalog::IsAvailable(nEncoding));
	pCmdUI->SetCheck(SameEncoding(m_EditorCtrl.GetLoadedEncoding(), nEncoding));
}

void CEditorView::UpdateConvertCommand(CCmdUI* pCmdUI, int nEncoding, bool bBOM)
{
	pCmdUI->Enable(!m_EditorCtrl.IsReadOnlyEditor() && EncodingCatalog::IsAvailable(nEncoding));
	bool bCurrentBOM = false;
	const int nCurrent = m_EditorCtrl.GetEffectiveSaveEncoding(bCurrentBOM);
	pCmdUI->SetCheck(SameEncoding(nCurrent, nEncoding) && (bCurrentBOM == bBOM || !EncodingCatalog::IsUnicode(nEncoding)));
}

void CEditorView::OnEncodingReloadUnicode(UINT nID)
{
	ReloadFromDisk(EncodingCatalog::UnicodeReload()[nID - ID_ENCODING_RELOAD_ANSI].nCodePage);
}

void CEditorView::OnUpdateEncodingReloadUnicode(CCmdUI* pCmdUI)
{
	UpdateReloadCommand(pCmdUI, EncodingCatalog::UnicodeReload()[pCmdUI->m_nID - ID_ENCODING_RELOAD_ANSI].nCodePage);
}

void CEditorView::OnEncodingConvertUnicode(UINT nID)
{
	const auto& e = EncodingCatalog::UnicodeConvert()[nID - ID_ENCODING_CONVERT_ANSI];
	ConvertToEncoding(e.nCodePage, e.bBOM);
}

void CEditorView::OnUpdateEncodingConvertUnicode(CCmdUI* pCmdUI)
{
	const auto& e = EncodingCatalog::UnicodeConvert()[pCmdUI->m_nID - ID_ENCODING_CONVERT_ANSI];
	UpdateConvertCommand(pCmdUI, e.nCodePage, e.bBOM);
}

void CEditorView::OnEncodingReloadCharset(UINT nID)
{
	const size_t i = nID - EncodingCatalog::ID_RELOAD_FIRST;
	if (i < EncodingCatalog::CharacterSets().size()) ReloadFromDisk(EncodingCatalog::CharacterSets()[i].nCodePage);
}

void CEditorView::OnUpdateEncodingReloadCharset(CCmdUI* pCmdUI)
{
	const size_t i = pCmdUI->m_nID - EncodingCatalog::ID_RELOAD_FIRST;
	if (i < EncodingCatalog::CharacterSets().size()) UpdateReloadCommand(pCmdUI, EncodingCatalog::CharacterSets()[i].nCodePage);
}

void CEditorView::OnEncodingConvertCharset(UINT nID)
{
	const size_t i = nID - EncodingCatalog::ID_CONVERT_FIRST;
	if (i < EncodingCatalog::CharacterSets().size()) ConvertToEncoding(EncodingCatalog::CharacterSets()[i].nCodePage, false);
}

void CEditorView::OnUpdateEncodingConvertCharset(CCmdUI* pCmdUI)
{
	const size_t i = pCmdUI->m_nID - EncodingCatalog::ID_CONVERT_FIRST;
	if (i < EncodingCatalog::CharacterSets().size()) UpdateConvertCommand(pCmdUI, EncodingCatalog::CharacterSets()[i].nCodePage, false);
}

void CEditorView::OnEncodingReloadOther()
{
	CEditorDoc* pDoc = GetEditorDocument();
	if (!pDoc || !PathFileExists(pDoc->GetPathName())) return;
	CCodePageMFCDlg dlg;
	dlg.SetDlgModeReopen(TRUE);
	dlg.SetSelectOnly(TRUE);
	if (IDOK == dlg.DoModal() && dlg.GetSelectedCodePage() >= 0) ReloadFromDisk(dlg.GetSelectedCodePage());
}

void CEditorView::OnUpdateEncodingReloadOther(CCmdUI* pCmdUI)
{
	CEditorDoc* pDoc = GetEditorDocument();
	pCmdUI->Enable(pDoc && PathFileExists(pDoc->GetPathName()));
}

void CEditorView::OnEncodingConvertOther()
{
	CCodePageMFCDlg dlg;
	dlg.SetDlgModeReopen(FALSE);
	dlg.SetSelectOnly(TRUE);
	if (IDOK == dlg.DoModal() && dlg.GetSelectedCodePage() >= 0) ConvertToEncoding(dlg.GetSelectedCodePage(), false);
}

void CEditorView::OnUpdateEncodingConvertOther(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(!m_EditorCtrl.IsReadOnlyEditor());
}

void CEditorView::OnUpdateEncodingPlaceholder(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(FALSE);
}

CString CEditorView::GetEOLStatusText()
{
	const int nMode = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETEOLMODE));
	if (m_strEolStatusCache.IsEmpty() || m_nEolStatusCounter != m_nDocModificationCounter || m_nEolStatusMode != nMode)
	{
		// counting is linear: very large documents keep the state counted when they were loaded
		const size_t nLength = static_cast<size_t>(m_EditorCtrl.DoCommand(SCI_GETLENGTH));
		if (m_strEolStatusCache.IsEmpty() || nLength <= 16u * 1024 * 1024)
		{
			const auto counts = m_EditorCtrl.CountLineEndings();
			const int nKinds = (counts.crlf > 0) + (counts.lf > 0) + (counts.cr > 0);
			m_bEolMixed = nKinds > 1;
		}
		CString strName;
		switch (nMode)
		{
		case SC_EOL_CR: strName = _T("Macintosh (CR)"); break;
		case SC_EOL_LF: strName = _T("Unix (LF)"); break;
		default: strName = _T("Windows (CR LF)"); break;
		}
		if (m_bEolMixed) strName += _T("  Mixed");
		m_strEolStatusCache = strName;
		m_nEolStatusCounter = m_nDocModificationCounter;
		m_nEolStatusMode = nMode;
	}
	return m_strEolStatusCache;
}

void CEditorView::OnOptionsEOLToCRLF()
{
	m_EditorCtrl.ConvertEOL(SC_EOL_CRLF);
}

void CEditorView::OnOptionsEOLToLF()
{
	m_EditorCtrl.ConvertEOL(SC_EOL_LF);
}

void CEditorView::OnOptionsEOLToCR()
{
	m_EditorCtrl.ConvertEOL(SC_EOL_CR);
}

void CEditorView::OnUpdateOptionsEOLToCRLF(CCmdUI* pCmdUI)
{
	pCmdUI->SetCheck(m_EditorCtrl.DoCommand(SCI_GETEOLMODE) == SC_EOL_CRLF);
	pCmdUI->Enable(!m_EditorCtrl.IsReadOnlyEditor()); // changing the line endings changes the text
}

void CEditorView::OnUpdateOptionsEOLToLF(CCmdUI* pCmdUI)
{
	pCmdUI->SetCheck(m_EditorCtrl.DoCommand(SCI_GETEOLMODE) == SC_EOL_LF);
	pCmdUI->Enable(!m_EditorCtrl.IsReadOnlyEditor()); // changing the line endings changes the text
}

void CEditorView::OnUpdateOptionsEOLToCR(CCmdUI* pCmdUI)
{
	pCmdUI->SetCheck(m_EditorCtrl.DoCommand(SCI_GETEOLMODE) == SC_EOL_CR);
	pCmdUI->Enable(!m_EditorCtrl.IsReadOnlyEditor()); // changing the line endings changes the text
}

void CEditorView::OnOptionsSnakeCaseToSplitCase()
{
	TransformSelections([](const CString& s) { CString out(s); out.Replace(_T('_'), _T(' ')); return out; });
}

void CEditorView::TrimLine(int trimOption)
{
	// 1 both ends, 2 leading, 3 trailing spaces and tabs
	EditCommandLines([trimOption](std::vector<CString>& lines)
	{
		for (CString& line : lines)
		{
			if (trimOption != 3) line.TrimLeft(_T(" \t"));
			if (trimOption != 2) line.TrimRight(_T(" \t"));
		}
	});
}

void CEditorView::OnDocumentDisplayEOL()
{
	m_EditorCtrl.EnableShowEOL(!m_EditorCtrl.GetShowEOL());
}

void CEditorView::OnUpdateDocumentDisplayEOL(CCmdUI * pCmdUI)
{
	pCmdUI->SetCheck(m_EditorCtrl.GetShowEOL());
}

void CEditorView::OnEditCountWords()
{
	int lCountWord = 0;
	CString stScript;
	m_EditorCtrl.GetText(stScript);
	CString strMsg;
	Log::Write(Log::Level::Info, Log::Component::Editor, _T("Counter information:"));
	if (!stScript.IsEmpty())
	{
		CString stSelectedScript = m_EditorCtrl.GetSelectedText();
		if (stSelectedScript.IsEmpty())
		{
			CStringArray arrLine;
			stSelectedScript.Replace(_T("\r"),CSTRING_SPACE);
			AppUtils::SplitCString(stScript,CSTRING_SPACE, arrLine);
			for (int i = 0; i < arrLine.GetSize(); ++i)
			{
				if (arrLine[i].Trim().IsEmpty()) continue;
				lCountWord++;
			}
			strMsg.Format(_T("Words in the file (separated by spaces): %d"), lCountWord);
			Log::Write(Log::Level::Info, Log::Component::Editor, strMsg);
		}
		else
		{
			CStringArray arrLine;
			stSelectedScript.Replace(_T("\r"),CSTRING_SPACE);
			AppUtils::SplitCString(stSelectedScript,CSTRING_SPACE, arrLine);
			for (int i = 0; i < arrLine.GetSize(); ++i)
			{
				if (arrLine[i].Trim().IsEmpty()) continue;
				lCountWord++;
			}
			strMsg.Format(_T("Words in the selection (separated by spaces): %d"), lCountWord);
			Log::Write(Log::Level::Info, Log::Component::Editor, strMsg);
		}
	}
	if (strMsg.IsEmpty())
	{
		strMsg.Format(_T("Words in the file (separated by spaces): 0"));
		Log::Write(Log::Level::Info, Log::Component::Editor, strMsg);
	}
	ActiveDockWindow(DOCKABLE_PANE_TYPE::LOG_MESSAGE_PANE);
	m_EditorCtrl.SetFocus();
}

void CEditorView::OnEditCountDuplicateWords()
{
	int lCountWord = 0;
	CString strMsg;
	CString stScript;
	m_EditorCtrl.GetText(stScript);
	Log::Write(Log::Level::Info, Log::Component::Editor, _T("Counter information:"));
	if (!stScript.IsEmpty())
	{
		CString stSelectedScript = m_EditorCtrl.GetSelectedText();
		if (stSelectedScript.IsEmpty())
		{
			std::wstringstream input(AppUtils::CStringToWStd(stScript));
			std::map<std::wstring, unsigned int> word_data;
			std::wstring word;
			while (input >> word)
			{
				if (word_data.find(word) != word_data.end())
				{
					word_data[word]++;
				}
				else
				{
					word_data[word] = 1;
				}
			}
			std::map<std::wstring, unsigned int>::iterator iter;
			for (iter = word_data.begin(); iter != word_data.end(); ++iter)
			{
				std::wstring strLine = iter->first + L" (" + std::to_wstring(iter->second) +  L")\n";
				strMsg += AppUtils::WStdToCString(strLine);
			}
			CString strStatistics;
			strStatistics.Format(_T("Unique words in the file (separated by spaces): %d\n"), static_cast<int>(word_data.size()));
			strMsg += strStatistics;
			Log::Write(Log::Level::Info, Log::Component::Editor, strMsg);

		}
		else
		{
			std::wstringstream input(AppUtils::CStringToWStd(stSelectedScript));
			std::map<std::wstring, unsigned int> word_data;
			std::wstring word;
			while (input >> word)
			{
				if (word_data.find(word) != word_data.end())
				{
					word_data[word]++;
				}
				else
				{
					word_data[word] = 1;
				}
			}
			std::map<std::wstring, unsigned int>::iterator iter;
			for (iter = word_data.begin(); iter != word_data.end(); ++iter)
			{
				std::wstring strLine = iter->first + L" (" + std::to_wstring(iter->second) + L")\n";
				strMsg += AppUtils::WStdToCString(strLine);
			}
			CString strStatistics;
			strStatistics.Format(_T("Unique words in the selection (separated by spaces): %d\n"), static_cast<int>(word_data.size()));
			strMsg += strStatistics;
			Log::Write(Log::Level::Info, Log::Component::Editor, strMsg);
		}
	}
	if (strMsg.IsEmpty())
	{
		strMsg.Format(_T("Unique words in the file (separated by spaces): 0"));
		Log::Write(Log::Level::Info, Log::Component::Editor, strMsg);
	}
	ActiveDockWindow(DOCKABLE_PANE_TYPE::LOG_MESSAGE_PANE);
	m_EditorCtrl.SetFocus();
}

void CEditorView::OnEditCountDuplicateLines()
{
	int lCountWord = 0;
	CString strMsg;
	CString stScript;
	m_EditorCtrl.GetText(stScript);
	Log::Write(Log::Level::Info, Log::Component::Editor, _T("Counter information:"));
	if (!stScript.IsEmpty())
	{
		CString stSelectedScript = m_EditorCtrl.GetSelectedText();
		if (stSelectedScript.IsEmpty())
		{
			std::wstringstream input(AppUtils::CStringToWStd(stScript));
			std::wstring line;
			typedef std::multimap<std::wstring, unsigned int> line_record;
			line_record lines;
			line_record duplicatelines;
			unsigned int line_number = 1;
			while (std::getline(input, line))
			{
				AppUtils::ReplaceAllInWStdString(line, L"\n", L"");
				AppUtils::ReplaceAllInWStdString(line, L"\r", L"");
				line_record::iterator existing = lines.find(line);
				if (existing == lines.end()) // if it was already in the map
				{
					lines.insert(std::make_pair(line, line_number)); // otherwise, add it to map
				}
				else
				{
					boost::algorithm::trim(line);
					if (!line.empty())
					{
						duplicatelines.insert(std::make_pair(line, line_number));
					}
				}
				++line_number;
			}
			std::map<std::wstring, unsigned int>::iterator iter;
			for (iter = duplicatelines.begin(); iter != duplicatelines.end(); ++iter)
			{
				std::wstring strLine = iter->first + L" , Line : " + std::to_wstring(iter->second) + L"\n";
				strMsg += AppUtils::WStdToCString(strLine);
			}
			CString strStatistics;
			strStatistics.Format(_T("Duplicate lines in the file: %d\n"), static_cast<int>(duplicatelines.size()));
			strMsg += strStatistics;
			Log::Write(Log::Level::Info, Log::Component::Editor, strMsg);

		}
		else
		{
			std::wstringstream input(AppUtils::CStringToWStd(stSelectedScript));
			std::wstring line;
			typedef std::multimap<std::wstring, unsigned int> line_record;
			line_record lines;
			line_record duplicatelines;
			unsigned int line_number = 1;
			while (std::getline(input, line))
			{
				AppUtils::ReplaceAllInWStdString(line, L"\n", L"");
				AppUtils::ReplaceAllInWStdString(line, L"\r", L"");
				line_record::iterator existing = lines.find(line);
				if (existing == lines.end()) // if it was already in the map
				{
					lines.insert(std::make_pair(line, line_number)); // otherwise, add it to map
				}
				else
				{
					boost::algorithm::trim(line);
					if (!line.empty())
					{
						duplicatelines.insert(std::make_pair(line, line_number));
					}
				}
				++line_number;
			}
			std::map<std::wstring, unsigned int>::iterator iter;
			for (iter = duplicatelines.begin(); iter != duplicatelines.end(); ++iter)
			{
				std::wstring strLine = iter->first + L" , Line : " + std::to_wstring(iter->second) + L"\n";
				strMsg += AppUtils::WStdToCString(strLine);
			}
			CString strStatistics;
			strStatistics.Format(_T("Duplicate lines in the file: %d\n"), static_cast<int>(duplicatelines.size()));
			strMsg += strStatistics;
			Log::Write(Log::Level::Info, Log::Component::Editor, strMsg);
		}
	}
	if (strMsg.IsEmpty())
	{
		strMsg.Format(_T("Duplicate lines in the file: 0"));
		Log::Write(Log::Level::Info, Log::Component::Editor, strMsg);
	}
	ActiveDockWindow(DOCKABLE_PANE_TYPE::LOG_MESSAGE_PANE);
	m_EditorCtrl.SetFocus();
}

void CEditorView::GetMatchedWordsOnFile(std::vector<CString>& listWord, const CString& inputChars)
{
	// words already listed (keywords, user words): a hash set instead of a linear search per found word
	std::unordered_set<std::wstring> seen;
	for (const auto& word : listWord) seen.insert(std::wstring(word.GetString()));
	const size_t MAX_WORDS = 1000;

	if (AppSettingMgr.m_bAutoCompleteIgnoreNumbers && AppUtils::IsCStringAllDigits(inputChars)) return;

	CString strReExpress(TEXT("\\<"));
	strReExpress += inputChars;
	strReExpress += TEXT(EDITOR_REGEX_AUTO_COMPLETE_PATTERN);

	// words around the caret only: scanning the whole document cost a full pass per typed character
	const int docLength = m_EditorCtrl.GetTextLength();
	const int WINDOW = 512 * 1024;
	const int nCaret = m_EditorCtrl.GetCurrentPosition();
	int rangeStart = (std::max)(0, nCaret - WINDOW);
	int rangeEnd = (std::min)(docLength, nCaret + WINDOW);
	rangeStart = static_cast<int>(m_EditorCtrl.DoCommand(SCI_POSITIONFROMLINE, m_EditorCtrl.DoCommand(SCI_LINEFROMPOSITION, rangeStart)));
	rangeEnd = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETLINEENDPOSITION, m_EditorCtrl.DoCommand(SCI_LINEFROMPOSITION, rangeEnd)));

	int searchFlags = SCFIND_WORDSTART | SCFIND_MATCHCASE | SCFIND_REGEXP | SCFIND_POSIX;

	if (AppSettingMgr.m_bAutoCompleteIgnoreCase)
	{
		searchFlags = SCFIND_WORDSTART | SCFIND_REGEXP | SCFIND_POSIX;
	}

	m_EditorCtrl.DoCommand(SCI_SETSEARCHFLAGS, searchFlags);
	int nPosFound = m_EditorCtrl.SearchTextInRange(strReExpress, rangeStart, rangeEnd);

	const size_t bufSize = 256;
	while (nPosFound != -1 && nPosFound != -2)
	{
		int wordStart = (int)m_EditorCtrl.DoCommand(SCI_GETTARGETSTART);
		int wordEnd = (int)m_EditorCtrl.DoCommand(SCI_GETTARGETEND);

		size_t foundTextLen = wordEnd - wordStart;
		if (foundTextLen < bufSize)
		{
			CString strTargetWord;
			m_EditorCtrl.GetTextRange(strTargetWord, wordStart, wordEnd);

			if (seen.insert(std::wstring(strTargetWord.GetString())).second)
			{
				listWord.emplace_back(strTargetWord);
				if (listWord.size() >= MAX_WORDS) break;
			}
		}
		nPosFound = m_EditorCtrl.SearchTextInRange(strReExpress, wordEnd, rangeEnd);
	}
}

void CEditorView::GetAutoCompleteList(const CString& strWord, std::vector<CString>& listWord)
{
	if (strWord.IsEmpty()) return;
	for (auto const& onedataset : m_AutoCompelteDataset)
	{
		CString strCmp = onedataset.Mid(0, strWord.GetLength());
		if (strCmp.CompareNoCase(strWord) == 0)
		{
			listWord.emplace_back(onedataset);
		}
	}
	for (int i = 0; i < m_LangKeywordDataset.size(); ++i)
	{
		CString strCmp = m_LangKeywordDataset[i].Mid(0, strWord.GetLength());
		if (strCmp.CompareNoCase(strWord) == 0)
		{
			listWord.emplace_back(m_LangKeywordDataset[i]);
		}
	}
	GetMatchedWordsOnFile(listWord, strWord);
}

void CEditorView::RenderIndicatorWordsAndCount(const CString & strWord, int nSearchOption /*= SCFIND_WHOLEWORD | SCFIND_MATCHCASE*/, BOOL bClearSelection/*= TRUE*/)
{
	int nCurPosition = m_EditorCtrl.GetCurrentPosition();
	m_nIndicatorCount = 0;
	m_EditorCtrl.RemoveIndicatorHightLightRenders();
	if (strWord.IsEmpty())
	{
		if (bClearSelection)
		{
			m_EditorCtrl.ClearSelection(nCurPosition);
		}
		return;
	}
	m_EditorCtrl.SetIndicatorForHighlightWord();
	int startRange = 0;
	int endRange = m_EditorCtrl.GetTextLength();
	int targetStart = 0;
	int targetEnd = 0;
	m_EditorCtrl.DoCommand(SCI_SETSEARCHFLAGS, nSearchOption);
	while (targetStart != -1 && targetStart != -2)
	{
		targetStart = m_EditorCtrl.SearchTextInRange(strWord, startRange, endRange);

		if (targetStart == -1 || targetStart == -2)
		{
			break;
		}
		targetEnd = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETTARGETEND));

		if (targetEnd > endRange)
		{
			break;
		}

		int indicatorLength = targetEnd - targetStart;

		if (indicatorLength > 0)
		{
			m_nIndicatorCount++;
			if (targetEnd != nCurPosition)
				m_EditorCtrl.DoCommand(SCI_INDICATORFILLRANGE, targetStart, indicatorLength);
		}
		else
		{
			// zero-length match (regex ^, $, x*): nothing to highlight, go on one character later
			if (targetStart >= endRange) break;
			startRange = static_cast<int>(m_EditorCtrl.DoCommand(SCI_POSITIONAFTER, targetStart));
			continue;
		}
		if (targetStart + indicatorLength == endRange)
		{
			break;
		}
		startRange = targetStart + indicatorLength;
	}
}

int CEditorView::SelectAllOccurrences(const CString & strWord, int nSearchOption /*= SCFIND_WHOLEWORD | SCFIND_MATCHCASE*/)
{
	m_nIndicatorCount = 0;
	if (strWord.IsEmpty() || !m_EditorCtrl.GetMultiSelectionModeState()) return 0;
	int startRange = 0;
	int endRange = m_EditorCtrl.GetTextLength();
	int targetStart = 0;
	int targetEnd = 0;
	int targetCaretFirstFound = 0;
	int targetAnchorFirstFound = 0;
	int curCaret = m_EditorCtrl.GetCurrentPosition();
	int firstVisibleLine = m_EditorCtrl.GetFirstVisibleLine();
	m_EditorCtrl.DoCommand(SCI_SETSEARCHFLAGS, nSearchOption);
	while (targetStart != -1 && targetStart != -2)
	{
		targetStart = m_EditorCtrl.SearchTextInRange(strWord, startRange, endRange);

		if (targetStart == -1 || targetStart == -2)
		{
			break;
		}
		targetEnd = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETTARGETEND));

		if (targetEnd > endRange)
		{
			break;
		}

		int indicatorLength = targetEnd - targetStart;

		if (indicatorLength > 0)
		{
			m_nIndicatorCount++;
			if (curCaret == targetEnd)
			{
				targetCaretFirstFound = targetStart + indicatorLength;
				targetAnchorFirstFound = targetStart;
			}
			else
			{
				m_EditorCtrl.DoCommand(SCI_ADDSELECTION, targetStart + indicatorLength, targetStart);
				m_EditorCtrl.RemoveEachIndicatorHightLight(targetStart, targetStart + indicatorLength);
			}
		}
		else
		{
			break;
		}
		if (targetStart + indicatorLength == endRange)
		{
			break;
		}
		startRange = targetStart + indicatorLength;
	}
	if (targetAnchorFirstFound > 0)
	{
		m_EditorCtrl.DoCommand(SCI_ADDSELECTION, targetCaretFirstFound, targetAnchorFirstFound);
		m_EditorCtrl.RemoveEachIndicatorHightLight(targetAnchorFirstFound, targetCaretFirstFound);
	}
	else if (m_EditorCtrl.GetSelectionNumber() > m_nIndicatorCount)
	{
		m_EditorCtrl.DoCommand(SCI_DROPSELECTIONN, 0, 0);
	}
	return m_nIndicatorCount;
}

int CEditorView::BookmarkAllOccurrences(const CString& strWord, int nSearchOption)
{
	int nCurPosition = m_EditorCtrl.GetCurrentPosition();
	int startRange = 0;
	int endRange = m_EditorCtrl.GetTextLength();
	int targetStart = 0;
	int targetEnd = 0;
	int bookmarkCount = 0;
	m_EditorCtrl.DoCommand(SCI_SETSEARCHFLAGS, nSearchOption);
	while (targetStart != -1 && targetStart != -2)
	{
		targetStart = m_EditorCtrl.SearchTextInRange(strWord, startRange, endRange);
		if (targetStart == -1 || targetStart == -2)
		{
			break;
		}
		targetEnd = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETTARGETEND));
		if (targetEnd > endRange)
		{
			break;
		}
		int indicatorLength = targetEnd - targetStart;
		if (indicatorLength > 0)
		{
			CString strPathName = m_pDocument->GetPathName();
			if (PathFileExists(strPathName))
			{
				const int line = m_EditorCtrl.GetLineFromPosition(targetStart) + 1;
				if (m_EditorCtrl.AddBookMark(line, strPathName))
				{
					UpdateDockPaneBookmark(line, FALSE, strPathName);
				}
				bookmarkCount++;
			}
		}
		else
		{
			break;
		}
		if (targetStart + indicatorLength == endRange)
		{
			break;
		}
		startRange = targetStart + indicatorLength;
	}
	return bookmarkCount;
}

// CEditorView diagnostics

#ifdef _DEBUG
void CEditorView::AssertValid() const
{
	CViewBase::AssertValid();
}

void CEditorView::Dump(CDumpContext& dc) const
{
	CViewBase::Dump(dc);
}

CEditorDoc* CEditorView::GetEditorDocument() const // non-debug version is inline
{
	ASSERT(m_pDocument->IsKindOf(RUNTIME_CLASS(CEditorDoc)));
	return (CEditorDoc*)m_pDocument;
}
#endif //_DEBUG

CEditorView::CEditorView() {}

CLanguageDatabase * CEditorView::GetLanguageDatabase() const
{
	CEditorDoc *pDoc = GetEditorDocument();
	if (!pDoc) return NULL;
	CLanguageDatabase* pDatabase = pDoc->GetDocLanguageDatabase();
	if (!pDatabase) return NULL;
	return pDatabase;
}

void CEditorView::OnSize(UINT nType, int cx, int cy)
{
	CViewBase::OnSize(nType, cx, cy);
	if (m_EditorCtrl.GetSafeHwnd())
	{
		AdjustEditorPosition(cx, cy);
	}
	if (AppUtils::GetMainFrame()->GetQuickSearchDialog())
		AppUtils::GetMainFrame()->ResizeQuickSearchDialog();
}

void CEditorView::OnSetFocus(CWnd * pOldWnd)
{
	CViewBase::OnSetFocus(pOldWnd);
	m_EditorCtrl.SetFocus(); // get focus from view to editor...
	if (!m_bIsWatchFileProcessing && AppSettingMgr.m_bDetectFileChangeFromOutSide)
	{
		WatchFileSystemState(); // when view is actived, check file status also...
	}
}

void CEditorView::RequestEditorFocus()
{
	// creating a tab moves the focus between windows (the previous tab, the MDI client, the tab bar); what remains of
	// that (the release of a double click on the tab bar, the move to a new tab group) may come after a posted message,
	// so the editor takes the keyboard once the creation is over and again for a short while after it
	if (!GetSafeHwnd()) return;
	PostMessage(UMW_EDITOR_TAKE_FOCUS);
	m_nFocusRetries = EDITOR_FOCUS_RETRIES;
	SetTimer(EDITOR_FOCUS_TIMER, EDITOR_FOCUS_INTERVAL, NULL);
}

bool CEditorView::TakeEditorFocusIfFree()
{
	// only while this document is still the active tab and nothing else (a dialog, a menu, a panel, another program)
	// took the keyboard; false: the user went elsewhere, stop trying
	CFrameWnd* pFrame = GetParentFrame();
	CMDIFrameWnd* pMain = DYNAMIC_DOWNCAST(CMDIFrameWnd, AfxGetMainWnd());
	if (!pMain || pMain->MDIGetActive() != pFrame || !m_EditorCtrl.GetSafeHwnd()) return false;
	HWND hFocus = ::GetFocus();
	if (hFocus == m_EditorCtrl.GetSafeHwnd()) return true;
	if (hFocus && !::IsChild(pMain->GetSafeHwnd(), hFocus) && hFocus != pMain->GetSafeHwnd()) return false;
	if (hFocus && ::IsChild(pMain->GetSafeHwnd(), hFocus) && !::IsChild(pMain->m_hWndMDIClient, hFocus)) return false; // a docking window
	if (!hFocus && ::GetForegroundWindow() != pMain->GetSafeHwnd()) return false; // another program is in front
	m_EditorCtrl.SetFocus();
	return true;
}

LRESULT CEditorView::OnEditorTakeFocus(WPARAM, LPARAM)
{
	TakeEditorFocusIfFree();
	return 0;
}

LRESULT CEditorView::OnEditorTextModified(WPARAM, LPARAM)
{
	m_bTextModifiedNotifyPending = FALSE;
	CEditorDoc *pDoc = GetEditorDocument();
	if (!pDoc) return 0;
	if (pDoc->IsPreviewMode())
	{
		pDoc->SetPreviewMode(FALSE);
	}
	// the "*" follows the real state: undoing back to the saved text (or to the empty text of a new
	// document) removes it, unless the document differs from its file for another reason
	const BOOL bUnsaved = m_EditorCtrl.DoCommand(SCI_GETMODIFY) != 0 || m_EditorCtrl.HasPendingEncodingChange()
		|| m_bFileMissingKept || m_bExternalChangeKept;
	AppUtils::UpdateModifiedDocumentTitle(m_pDocument, bUnsaved);
	if (m_bEnableSpellChecker)
	{
		KillTimer(START_SPELL_CHECKER_TIMER);
		SetTimer(START_SPELL_CHECKER_TIMER, SPELL_CHECKER_INTERVAL, NULL);
	}
	MarkdownPreview::OnSourceModified(pDoc);   // its preview (if any) updates after a short pause
	TextCompare::OnDocumentModified(pDoc);     // its comparisons (if any) are marked outdated
	return 0;
}

BOOL CEditorView::OnNotify(WPARAM wParam, LPARAM lParam, LRESULT * pResult)
{
	NMHDR *phDR;
	phDR = (NMHDR*)lParam;
	if (phDR != NULL && phDR->hwndFrom == m_EditorCtrl.m_hWnd)
	{
		SCNotification *pScinNotification = (SCNotification*)lParam;
		m_Minimap.OnEditorNotify(pScinNotification);

		switch (phDR->code)
		{
		case SCN_PAINTED:
		{
			// update dynamic line number width
			m_EditorCtrl.SetDisplayLinenumbers(TRUE);
			// return previous state
			if (!m_bAlreadyRestoreState)
			{
				CString strEditorPathName = m_pDocument->GetPathName();
				if (AppSettingMgr.m_bKeepPreviousEditorState && PathFileExists(strEditorPathName))
				{
					RecentEditorInfo info = AppSettingMgr.GetRecentEditorCaretInfo(strEditorPathName);
					if (info._nWrapMode && !m_EditorCtrl.IsEditorInWrapMode())
					{
						m_EditorCtrl.EnableTextWrappingMode(TRUE);
					}
					if (m_bAlreadyRepainted)
					{
						m_EditorCtrl.SetFirstVisibleLine(info._nFirstVisibleLine);
						m_EditorCtrl.SetCurrentAnchor(info._nCurrentPosition);
						m_EditorCtrl.SetCurrentPosition(info._nCurrentPosition);
						m_bAlreadyRestoreState = TRUE;
					}
					m_bAlreadyRepainted = TRUE;
				}
			}
			break;
		}
		// this feature is for a future release because it affects mouse moving
		/*case SCN_DWELLSTART:
		{
			m_EditorCtrl.ShowHideFoldingMargin(pScinNotification->x);
			break;
		}
		case SCN_DWELLEND:
		{
			m_EditorCtrl.ShowHideFoldingMargin(pScinNotification->x);
			break;
		}*/
		case SCN_INDICATORCLICK:
			{
				LRESULT IndicatorBmp = m_EditorCtrl.DoCommand(SCI_INDICATORALLONFOR, pScinNotification->position);
				if (!(IndicatorBmp & (1 << INDIC_URL_HOTSPOT))) break; // only process url click...
				LRESULT startPos = m_EditorCtrl.DoCommand(SCI_INDICATORSTART, INDIC_URL_HOTSPOT, pScinNotification->position);
				LRESULT endPos = m_EditorCtrl.DoCommand(SCI_INDICATOREND, INDIC_URL_HOTSPOT, pScinNotification->position);
				if ((pScinNotification->position < startPos) || (pScinNotification->position > endPos)) break;
				::PostMessage(this->GetSafeHwnd(), WM_LBUTTONUP, 0, 0);
				m_EditorCtrl.DoCommand(SCI_SETSEL, pScinNotification->position, pScinNotification->position);
				CString strUrlLink;
				m_EditorCtrl.GetTextRange(strUrlLink, startPos, endPos);
				if (!strUrlLink.IsEmpty() && GetKeyState(VK_CONTROL) & 0x8000)
				{
					OSUtils::CreateProcessAsynchronous(TEXT("open"), strUrlLink, _T(""), _T(""), SW_MAXIMIZE);
				}
				else
				{
					Log::Write(Log::Level::Info, Log::Component::Editor, _T("To open a link in your browser, hold Ctrl and click it."));
				}
			}
			break;
		case SCN_SAVEPOINTLEFT:
		{
			m_pDocument->SetModifiedFlag(TRUE);
		}
		break;
		case SCN_SAVEPOINTREACHED:
		{
			m_pDocument->SetModifiedFlag(FALSE);
		}
		break;
		case SCN_CHARADDED:
		{
			//auto typingProfiler = OSUtils::StartBenchmark();
			if (m_EditorCtrl.IsReadOnlyEditor()) break;
			if (m_EditorCtrl.GetSelectionNumber() > SINGLE_SELECTION)
			{
				// auto-close brackets/quotes at every caret (indentation of Enter is done in ProcessMultiCaretEnter)
				ProcessMultiCaretCharAdded(pScinNotification->ch);
			}
			else if (pScinNotification->ch == '"' || pScinNotification->ch == '\'')
			{
				ProcessMultiCaretCharAdded(pScinNotification->ch); // quotes for the single caret too
			}
			if (CHAR_ADDED_PROCESSOR(pScinNotification))
			{
				if (AppSettingMgr.m_bEnableAutoComplete && !m_bEnableLargeFileEditMode && (isalpha(pScinNotification->ch) || '_' == pScinNotification->ch))
				{
					CString strWord = m_EditorCtrl.GetRecentAddedText();
					if (!strWord.IsEmpty())
					{
						ShowAutoCompleteByAddedWord(strWord);
					}
				}
				// last character of the EOL: LF and CRLF documents end with LF, CR documents with CR
				const int nEOLLastChar = (m_EditorCtrl.DoCommand(SCI_GETEOLMODE) == SC_EOL_CR) ? '\r' : '\n';
				if (AppSettingMgr.m_bEnableProcessIndentationTab && nEOLLastChar == pScinNotification->ch && AppUtils::IsLanguageSupportLexer(m_CurrentDocLanguage) && !m_bEnableLargeFileEditMode
					&& m_EditorCtrl.GetSelectionNumber() == SINGLE_SELECTION)
				{
					ProcessIndentationTab();
				}
			}
			//OSUtils::LogStopBenchmark(Log::Component::Performance, typingProfiler, _T("Character added"));
		}
		break;
		case SCN_UPDATEUI: // the speed is most important for this event, so avoid wrapping function as much as possible...
		{
			m_bSelectionInfoDirty = TRUE;
			if (pScinNotification->updated & SC_UPDATE_V_SCROLL)
			{
				const auto nVisible = m_EditorCtrl.DoCommand(SCI_GETFIRSTVISIBLELINE);
				MarkdownPreview::OnSourceScrolled(GetEditorDocument(), static_cast<int>(m_EditorCtrl.DoCommand(SCI_DOCLINEFROMVISIBLE, nVisible)) + 1);
			}
			if (AppSettingMgr.m_bEnableUrlHighlight && (pScinNotification->updated & (SC_UPDATE_V_SCROLL | SC_UPDATE_CONTENT)))
			{
				const int nFirstLine = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETFIRSTVISIBLELINE));
				const int nLines = static_cast<int>(m_EditorCtrl.DoCommand(SCI_LINESONSCREEN));
				if (nFirstLine != m_nUrlRenderFirstLine || nLines != m_nUrlRenderLines || m_nDocModificationCounter != m_nUrlRenderCounter)
				{
					m_nUrlRenderFirstLine = nFirstLine;
					m_nUrlRenderLines = nLines;
					m_nUrlRenderCounter = m_nDocModificationCounter;
					m_EditorCtrl.RenderVisibleUrlLinks();
				}
			}
			//auto selectionProfiler = OSUtils::StartBenchmark();
			m_EditorCtrl.UpdateCaretLineVisible();
			m_EditorCtrl.DoBraceMatchHighlight();
			if (m_CurrentDocLanguage == VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_XML ||
				m_CurrentDocLanguage == VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_HTML ||
				m_CurrentDocLanguage == VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_PHP)
			{
				if (m_EditorCtrl.DoCommand(SCI_GETSELECTIONEMPTY, 0, 0))
				{
					m_EditorCtrl.DoXMLHTMLTagsHightlight();
				}
			}
			if (pScinNotification->updated == SC_UPDATE_SELECTION)
			{
				if (m_EditorCtrl.DoCommand(SCI_GETSELECTIONS) == SINGLE_SELECTION)
				{
					if (CanResetHightlight())
					{
						// reset matched word highlights
						m_nIndicatorCount = 0;
						m_EditorCtrl.RemoveIndicatorHightLightRenders();

						// re-render matched words by single dragging selection if any
						if (!m_bEnableLargeFileEditMode)
						{
							if (AppSettingMgr.m_RenderIndicatorAction == RENDER_INDICATOR_ACTION::SINGLE_CLICK_ACTION)
							{
								CString strWordAroundCaret = m_EditorCtrl.GetWordFromPosition(m_EditorCtrl.GetCurrentPosition());
								if (!strWordAroundCaret.IsEmpty() && !m_EditorCtrl.IsTextSelected())
								{
									RenderIndicatorWordsAndCount(strWordAroundCaret);
								}
							}
							else
							{
								int nCurPosition = m_EditorCtrl.GetCurrentPosition();
								int nWordStart = static_cast<int>(m_EditorCtrl.DoCommand(SCI_WORDSTARTPOSITION, nCurPosition, true));
								int nWordEnd = static_cast<int>(m_EditorCtrl.DoCommand(SCI_WORDENDPOSITION, nWordStart, true));
								if (nWordStart != nWordEnd && nWordStart == m_EditorCtrl.GetSelectionStartPosition() && nWordEnd == m_EditorCtrl.GetSelectionEndPosition()) {
									CString strSelectedWord = m_EditorCtrl.GetSelectedText();
									RenderIndicatorWordsAndCount(strSelectedWord);
								}
							}
						}
					}
				}
			}
			if ((pScinNotification->updated & (SC_UPDATE_V_SCROLL | SC_UPDATE_H_SCROLL)) != 0)
			{
				SyncScrollOtherViews();
				if (m_bEnableSpellChecker)
				{
					KillTimer(START_SPELL_CHECKER_TIMER);
					SetTimer(START_SPELL_CHECKER_TIMER, SPELL_CHECKER_INTERVAL, NULL);
				}
				if (m_EditorCtrl.GetSelectionNumber() > SINGLE_SELECTION)
				{
					m_EditorCtrl.UpdateMainSelectionInCurrentView();
				}
			}
			//OSUtils::LogStopBenchmark(Log::Component::Performance, selectionProfiler, _T("Selection updated"));
		}
		break;
		case SCN_MODIFIED:
		{
			//static int nModInsdelToken = -1;
			int const iModType = pScinNotification->modificationType;
			if (iModType & (SC_MOD_INSERTTEXT | SC_MOD_DELETETEXT))
			{
				++m_nDocModificationCounter; // invalidates smart selection history and cursor column memory
				m_bSelectionInfoDirty = TRUE;
			}
			if (iModType & SC_MOD_CONTAINER)
			{
				OnUndoSelectionContainerAction(iModType, static_cast<int>(pScinNotification->token));
			}
			else if (iModType & (SC_MOD_BEFOREINSERT | SC_MOD_BEFOREDELETE))
			{
				OnUndoSelectionBeforeModify(iModType);
			}
			if ((iModType & SC_MULTISTEPUNDOREDO) && !(iModType & SC_LASTSTEPINUNDOREDO))
			{
				return TRUE;
			}
			if (iModType & (SC_MOD_BEFOREINSERT | SC_MOD_BEFOREDELETE))
			{
				/*if (!(iModType & (SC_PERFORMED_UNDO | SC_PERFORMED_REDO)))
				{
					if (!m_EditorCtrl.InUndoRedoTransaction() && (nModInsdelToken < 0))
					{
						BOOL const bIsSelEmpty = !m_EditorCtrl.IsSelectionEmpty();
						BOOL const bIsMultiRectSel = m_EditorCtrl.IsMultiOrRectangleSelection();
						if (bIsSelEmpty || bIsMultiRectSel)
						{
							int const token = m_EditorCtrl.SaveUndoMultiSelection();
							nModInsdelToken = (token >= 0) ? token : nModInsdelToken;
						}
						if (bIsSelEmpty && bIsMultiRectSel)
						{
							BOOL const bAddSelTyping = static_cast<BOOL>(m_EditorCtrl.DoCommand(SCI_GETADDITIONALSELECTIONTYPING));
							m_EditorCtrl.DoCommand(SCI_SETADDITIONALSELECTIONTYPING, bAddSelTyping);
						}
					}
				}*/
				if ((iModType & SC_MOD_BEFOREDELETE) && m_EditorCtrl.GetSelectionNumber() == SINGLE_SELECTION) // multi carets: ProcessMultiCaretBackspace
				{
					int lcurPos = m_EditorCtrl.GetCurrentPosition();
					int nCurChar = m_EditorCtrl.GetCharacterAtPosition(lcurPos - 1);
					int nCharNext = m_EditorCtrl.GetCharacterAtPosition(lcurPos);
					if (nCurChar == '\"' && nCharNext == '\"' || nCurChar == '(' && nCharNext == ')' || nCurChar == '{' && nCharNext == '}' || nCurChar == '[' && nCharNext == ']')
					{
						if (m_bBackSpaceKeyDown)
						{
							m_bBackSpaceKeyDown = FALSE;
							m_EditorCtrl.PostMessageW(SCI_DELETERANGE, lcurPos - 1, 1);
						}
					}
				}
			}
			else if (iModType & (SC_MOD_INSERTTEXT | SC_MOD_DELETETEXT) && !TemporarySettings.m_bIsReloadByPreviewMode)
			{
				/*if (!(iModType & (SC_PERFORMED_UNDO | SC_PERFORMED_REDO)))
				{
					if (!m_EditorCtrl.InUndoRedoTransaction() && (nModInsdelToken >= 0))
					{
						m_EditorCtrl.SaveRedoMultiSelection(nModInsdelToken);
						nModInsdelToken = -1;
					}
				}*/
				// one multi-caret edit sends one notification per caret: run the document level
				// side effects (title, breakpoints, file system check, spell checker) once per batch
				if (!m_bTextModifiedNotifyPending)
				{
					m_bTextModifiedNotifyPending = TRUE;
					PostMessage(UMW_EDITOR_TEXT_MODIFIED);
				}
			}
			// performance issue, will be improved soon...
			/*if (iModType & SC_MOD_CONTAINER) 
			{
				if (iModType & SC_PERFORMED_UNDO) 
				{
					m_EditorCtrl.RestoreMultiSelection(pScinNotification->token, TRUE);
				}
				else if (iModType & SC_PERFORMED_REDO)
				{
					m_EditorCtrl.RestoreMultiSelection(pScinNotification->token, FALSE);
				}
				AppUtils::UpdateModifiedDocumentTitle(m_pDocument);
			}*/
		}
		break;
		case SCN_MARGINCLICK:
		{
			if (pScinNotification->margin == SC_SETMARGINTYPE_FOLDING)
			{
				m_EditorCtrl.DoToggleFolding(static_cast<int>(pScinNotification->position));
			}
			else if (pScinNotification->margin == SC_SETMARGINTYPE_MAKER)
			{
				int lLine = m_EditorCtrl.GetLineFromPosition(static_cast<int>(pScinNotification->position)) + 1;
				if (m_EditorCtrl.IsLineHasBookMark(lLine))
				{
					CString strPathName = m_pDocument->GetPathName();
					if (PathFileExists(strPathName))
					{
						if (m_EditorCtrl.DeleteBookMark(lLine, strPathName))
						{
							UpdateDockPaneBookmark(lLine, TRUE, strPathName);
						}
					}
				}
				else
				{
					CString strPathName = m_pDocument->GetPathName();
					if (PathFileExists(strPathName))
					{
						if (m_EditorCtrl.AddBookMark(lLine, strPathName))
						{
							UpdateDockPaneBookmark(lLine, FALSE, strPathName);
						}
					}
				}
			}
		}
		break;
		case SCN_DOUBLECLICK:
		{
			// clear annotations
			m_EditorCtrl.ClearAllAnnotationText();
			m_EditorCtrl.UpdateCaretLineVisible();
			if (CanResetHightlight() && m_EditorCtrl.DoCommand(SCI_GETSELECTIONS) == SINGLE_SELECTION)
			{
				if (AppSettingMgr.m_RenderIndicatorAction == RENDER_INDICATOR_ACTION::DOUBLE_CLICK_ACTION && !m_bEnableLargeFileEditMode)
				{
					RenderIndicatorWordsAndCount(m_EditorCtrl.GetSelectedText());
				}
			}
			// expand a folded line
			m_EditorCtrl.ExpandFoldedLine(m_EditorCtrl.GetCurrentPosition());
		}
		break;
		case SCN_AUTOCSELECTION:
		{
			int pos = (int)m_EditorCtrl.GetCurrentPosition();
			int startpos = (int)m_EditorCtrl.DoCommand(SCI_WORDSTARTPOSITION, pos - 1);
			int endpos = (int)m_EditorCtrl.DoCommand(SCI_WORDENDPOSITION, pos - 1);
			m_EditorCtrl.DoCommand(SCI_SETTARGETRANGE, startpos, endpos);
		}
		break;
		case SCN_ZOOM:
		{
			m_EditorCtrl.SetDisplayLinenumbers(TRUE);
		}
		break;
		}
		return TRUE;
	}
	return CViewBase::OnNotify(wParam, lParam, pResult);
}

void CEditorView::OnUpdate(CView* pSender, LPARAM lHint, CObject* pHint)
{
	WORD wMsgTarget = LOWORD(lHint);
	WORD wMsgHint = HIWORD(lHint);

	if (wMsgTarget == MSG_TARGET_UPDATE_ALL_VIEW)
	{
		switch (wMsgHint)
		{
			case VIEW_UPDATE_HINT::VIEW_UPDATE_HINT_SETTING_CHANGED:
				break;
			case VIEW_UPDATE_HINT::VIEW_UPDATE_HINT_EDITOR_DATABASE_CHANGED:
				break;
		}
	}
}

void CEditorView::AutoIndentationText() // IMPORTANT FUNCTION!!!
{
	m_nSpaceDelta = 0;
	m_nIndicatorPos = 0;
	m_bIsIndicatorChar = FALSE;
	m_bIsDeltaSpaceEnable = FALSE;

	CString stScript;
	m_EditorCtrl.GetText(stScript);
	if (stScript.IsEmpty()) return;
	int lcurLine = m_EditorCtrl.GetCurrentLine();
	int lendLinePos = m_EditorCtrl.GetLineEndPosition(lcurLine - 1);
	int lcurPos = m_EditorCtrl.GetCurrentPosition();
	int lStartLinePos = m_EditorCtrl.GetLineStartPosition(lcurLine - 1);
	int deltaSpace = lcurPos - lStartLinePos;

	CString strCurrentLine;
	m_EditorCtrl.GetTextFromLine(lcurLine, strCurrentLine);
	m_nIndicatorPos = AppUtils::FindFirstCharacterNotOf(strCurrentLine, _T(" \t"));
	if (strCurrentLine.GetAt(0) == _T('\t'))
	{
		m_nIndicatorPos = strCurrentLine.Replace(_T("\t"), _T("\t")) * 4; // change to tab!
	}
	CString strNextLine;
	m_EditorCtrl.GetTextFromLine(lcurLine + 1, strNextLine);
	int nNextIndicatorPos = AppUtils::FindFirstCharacterNotOf(strNextLine, _T(" \t"));

	if (nNextIndicatorPos == 0 && m_nIndicatorPos == -1)
	{
		m_strTab.Empty();
		return;
	}
	if (deltaSpace != m_nIndicatorPos)
	{
		m_nSpaceDelta = m_nIndicatorPos - deltaSpace;
		m_bIsDeltaSpaceEnable = TRUE;
	}
	else
	{
		m_bIsDeltaSpaceEnable = FALSE;
	}

	if (m_CurrentDocLanguage == VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_PYTHON)
	{
		int ncount1 = strCurrentLine.Replace(_T("def "), _T("def "));
		int ncount2 = strCurrentLine.Replace(_T("if "), _T("if "));
		int ncount3 = strCurrentLine.Replace(_T("for "), _T("for "));
		int ncount4 = strCurrentLine.Replace(_T("while "), _T("while "));
		int ncount5 = strCurrentLine.Replace(_T("class "), _T("class "));
		int ncount6 = strCurrentLine.Replace(_T(":"), _T(":"));
		int ncount7 = strCurrentLine.Replace(_T("()"), _T("()"));
		int ncount9 = strCurrentLine.Replace(_T("{}"), _T("{}"));
		int ncount11 = strCurrentLine.Replace(_T("[]"), _T("[]"));
		int ncount13 = strCurrentLine.Replace(_T("else "), _T("else "));
		int ncount14 = strCurrentLine.Replace(_T("elseif "), _T("elseif "));
		int ncount15 = strCurrentLine.Replace(_T("finally "), _T("finally "));
		int ncount16 = strCurrentLine.Replace(_T("try "), _T("try "));
		int ncount17 = strCurrentLine.Replace(_T("except "), _T("except "));

		int find1 = strCurrentLine.Find(_T("def "));
		int find2 = strCurrentLine.Find(_T("if "));
		int find3 = strCurrentLine.Find(_T("for "));
		int find4 = strCurrentLine.Find(_T("while "));
		int find5 = strCurrentLine.Find(_T("class "));
		int find6 = strCurrentLine.Find(_T(":"));
		int find13 = strCurrentLine.Find(_T("else "));
		int find14 = strCurrentLine.Find(_T("elseif "));
		int find15 = strCurrentLine.Find(_T("finally "));
		int find16 = strCurrentLine.Find(_T("try "));
		int find17 = strCurrentLine.Find(_T("except "));

		m_bIsIndicatorChar = FALSE;

		if ((ncount1 == 1 || ncount2 == 1 || ncount3 == 1 || ncount4 == 1 || ncount5 == 1
			|| ncount13 == 1 || ncount14 == 1 || ncount9 == 1 || ncount15 == 1 || ncount16 == 1 || ncount17 == 1)
			&& ncount6 == 1)
		{
			m_bIsIndicatorChar = TRUE;
		}

		if (find6 < deltaSpace && find6 != -1 && (find1 >= 0
			|| find2 >= 0 || find3 >= 0 || find4 >= 0 || find5 >= 0 || find13 >= 0 
			|| find14 >= 0 || find15 >= 0 || find16 >= 0 || find17 >= 0))
		{
			m_bIsIndicatorChar = TRUE;
		}
		else
		{
			m_bIsIndicatorChar = FALSE;
		}
	}
	else
	{
		int ncount1 = strCurrentLine.Replace(_T("()"), _T("()"));
		int ncount2 = strCurrentLine.Replace(_T("{}"), _T("{}"));
		int ncount3 = strCurrentLine.Replace(_T("[]"), _T("[]"));

		int find11 = strCurrentLine.Find(_T("("));
		int find12 = strCurrentLine.Find(_T(")"));
		int find21 = strCurrentLine.Find(_T("{"));
		int find22 = strCurrentLine.Find(_T("}"));
		int find31 = strCurrentLine.Find(_T("["));
		int find32 = strCurrentLine.Find(_T("]"));

		m_bIsIndicatorChar = FALSE;

		if (ncount1 == 1 || ncount2 == 1 || ncount3 == 1)
		{
			m_bIsIndicatorChar = TRUE;
		}

		if ((find11 < deltaSpace && deltaSpace <= find12)
			|| (find21 < deltaSpace && deltaSpace <= find22)
			|| (find31 < deltaSpace && deltaSpace <= find32))
		{
			m_bIsIndicatorChar = TRUE;
		}
		else
		{
			m_bIsIndicatorChar = FALSE;
		}
	}

	if (m_bIsIndicatorChar)
	{
		int pos = AppUtils::FindFirstCharacterNotOf(strCurrentLine, _T(" \t"));
		if (pos == -1) return;
		m_strTab = strCurrentLine.Mid(0, pos);
		if (m_EditorCtrl.GetTabSpace() == TabSpace::Tabs)
		{
			m_strTab += EDITOR_TAB;
		}
		else
		{
			if (AppSettingMgr.m_bUseUserIndentationSettings)
			{
				for (int i = 0; i < AppSettingMgr.m_nEditorIndentationWidth; ++i) {
					m_strTab += CSTRING_SPACE;
				}
			}
			else
			{
				m_strTab += EDITOR_TAB_4SPACE;
			}
		}
	}
	else
	{
		int pos1 = AppUtils::FindFirstCharacterNotOf(strCurrentLine, _T(" \t"));
		if (pos1 != -1)
		{
			m_strTab = strCurrentLine.Mid(0, pos1);
		}
	}
}

void CEditorView::ProcessIndentationTab()
{
	int lcurPos = m_EditorCtrl.GetCurrentPosition();
	if (m_bIsIndicatorChar)
	{
		CString strInicatorTab;
		for (int i = 0; i < m_nIndicatorPos; ++i)
		{
			strInicatorTab += CSTRING_SPACE;
		}
		if (m_EditorCtrl.GetTabSpace() == TabSpace::Tabs)
		{
			strInicatorTab.Replace(EDITOR_TAB_4SPACE, EDITOR_TAB);
		}
		if (m_CurrentDocLanguage == VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_PYTHON)
		{
			m_EditorCtrl.InsertText(m_strTab + strInicatorTab, lcurPos);
		}
		else
		{
			m_EditorCtrl.InsertText(m_strTab + m_EditorCtrl.GetEOLCString() + strInicatorTab, lcurPos);
		}
	}
	else
	{
		if (!m_bIsDeltaSpaceEnable)
		{
			m_EditorCtrl.InsertText(m_strTab, lcurPos);
		}
		else
		{
			for (int i = 0; i < m_nSpaceDelta; ++i)
			{
				AppUtils::ReplaceFirstOf(m_strTab, CSTRING_SPACE, _T(""));
			}
			m_EditorCtrl.InsertText(m_strTab, lcurPos);
		}
	}
	if (m_EditorCtrl.GetSelectionNumber() == SINGLE_SELECTION)
	{
		m_EditorCtrl.GotoPosition(lcurPos + m_strTab.GetLength());
	}
}

void CEditorView::ActiveDockWindow(DOCKABLE_PANE_TYPE type)
{
	AppUtils::GetMainFrame()->ActiveDockPane(type);
}

void CEditorView::ShowAutoCompleteByAddedWord(const CString& strWord)
{
	std::vector<CString> vecListword;
	GetAutoCompleteList(strWord, vecListword);
	if (vecListword.size() > 0)
	{
		CString strCompleteWords;
		strCompleteWords.Empty();
		for (int i = 0; i < vecListword.size(); ++i)
		{
			if (i != vecListword.size() - 1)
			{
				strCompleteWords.Append(vecListword[i] + _T("?0$"));
			}
			else
			{
				strCompleteWords.Append(vecListword[i] + _T("?0"));
			}
		}
		if (!strCompleteWords.IsEmpty())
		{
			char* bufUtf8 = NULL;
			int curPos = m_EditorCtrl.GetCurrentPosition();
			int startPos = m_EditorCtrl.GetWordStartPosition(curPos, true);
			CREATE_BUFFER_FROM_CSTRING(bufUtf8, strCompleteWords)
				m_EditorCtrl.DoCommand(SCI_AUTOCSHOW, curPos - startPos, sptr_t(bufUtf8));
			DELETE_POINTER_CPP_ARRAY(bufUtf8);
		}
	}
}

///// document menu //////////////////////////////////////////////////////////

void CEditorView::OnViewDisplayTabIndentation()
{
	m_EditorCtrl.EnableDisplayTabIndentation(!m_EditorCtrl.GetDisplayTabIndentation());
}

void CEditorView::OnUpdateDisplayTabIndentation(CCmdUI * pCmdUI)
{
	pCmdUI->SetCheck(m_EditorCtrl.GetDisplayTabIndentation());
}

void CEditorView::OnDocumentShowSystemMenu()
{
	CString strPathName = m_pDocument->GetPathName();
	if (!PathFileExists(strPathName)) return;
	CMainFrame* pFrame = AppUtils::GetMainFrame();
	if (!pFrame) return;
	pFrame->GetFileExplorerCtrl().ShowExplorerShellContextMenu(strPathName);
}

void CEditorView::OnDocumentSelectToSync()
{
	CEditorDoc *pDoc = GetEditorDocument();
	ASSERT(pDoc);
	if (!pDoc) return;
	//pDoc->AddView(this);
}

void CEditorView::OnDocumentExpandAllBrackets()
{
	m_EditorCtrl.ExpandAllFoldings();
}

void CEditorView::OnDocumentCollapseAllBrackets()
{
	m_EditorCtrl.CollapseAllFoldings();
}

void CEditorView::OnDocumentToggleAllBrackets()
{
	m_EditorCtrl.ToggleAllFoldings();
}

void CEditorView::OnDocumentToggleCurrentBracket()
{
	m_EditorCtrl.ToggleCurrentFolding();
}

void CEditorView::ToggleBracketAslevel(int level)
{
	m_EditorCtrl.FoldingWithLevel(level);
}

void CEditorView::UpdatePreviewFileContent()
{
	CMainFrame* pFrame = AppUtils::GetMainFrame();
	if (!pFrame) return;
	if (pFrame->GetQuickSearchDialog())
	{
		pFrame->CloseQuickSearchDialog();
	}
	OnInitialUpdate();
}

void CEditorView::OnDocumentToggleBracketlevel1()
{
	ToggleBracketAslevel(1);
}

void CEditorView::OnDocumentToggleBracketlevel2()
{
	ToggleBracketAslevel(2);
}

void CEditorView::OnDocumentToggleBracketlevel3()
{
	ToggleBracketAslevel(3);
}

void CEditorView::OnDocumentToggleBracketlevel4()
{
	ToggleBracketAslevel(4);
}

void CEditorView::OnDocumentToggleBracketlevel5()
{
	ToggleBracketAslevel(5);
}

void CEditorView::OnDocumentToggleBracketlevel6()
{
	ToggleBracketAslevel(6);
}

void CEditorView::OnDocumentToggleBracketlevel7()
{
	ToggleBracketAslevel(7);
}

void CEditorView::OnDocumentToggleBracketlevel8()
{
	ToggleBracketAslevel(8);
}

void CEditorView::OnDocumentToggleBracketlevel9()
{
	ToggleBracketAslevel(9);
}

void CEditorView::AdjustEditorPosition(int cx, int cy)
{
	// the minimap takes its width at one side (0 when it is off or the view is too narrow)
	const int w = m_Minimap.GetSafeHwnd() ? m_Minimap.WidthFor(cx) : 0;
	if (w > 0)
	{
		const bool left = m_Minimap.OnLeftSide();
		m_EditorCtrl.MoveWindow(left ? w : 0, 0, cx - w, cy);
		m_Minimap.MoveWindow(left ? 0 : cx - w, 0, w, cy);
		if (!m_Minimap.IsWindowVisible()) m_Minimap.ShowWindow(SW_SHOWNA);
	}
	else
	{
		if (m_Minimap.GetSafeHwnd() && m_Minimap.IsWindowVisible())
		{
			m_Minimap.ShowWindow(SW_HIDE);
			m_Minimap.MoveWindow(0, 0, 0, 0);
		}
		m_EditorCtrl.MoveWindow(0, 0, cx, cy);
	}
}

void CEditorView::RelayoutEditor()
{
	if (!m_EditorCtrl.GetSafeHwnd()) return;
	CRect rect;
	GetClientRect(&rect);
	AdjustEditorPosition(rect.Width(), rect.Height());
	m_Minimap.Refresh();
	if (AppUtils::GetMainFrame()->GetQuickSearchDialog())
		AppUtils::GetMainFrame()->ResizeQuickSearchDialog();
}

void CEditorView::OnDocumentSetReadOnly()
{
	m_EditorCtrl.SetReadOnlyEditor(!m_EditorCtrl.IsReadOnlyEditor());
	CMainFrame* pFrame = AppUtils::GetMainFrame();
	if (!pFrame) return;
	pFrame->PostMessage(WM_COMMAND, (WPARAM)UMW_SET_READ_ONLY_TAB_MDI);
	pFrame->PostMessage(WM_COMMAND, (WPARAM)UMW_SET_COLOR_ACTIVE_TAB_MDI);
}

void CEditorView::OnUpdateDocumentSetReadOnly(CCmdUI * pCmdUI)
{
	CEditorDoc *pDoc = GetEditorDocument();
	ASSERT(pDoc);
	if (!pDoc) return;
	BOOL bReadOnly = m_EditorCtrl.IsReadOnlyEditor();
	pCmdUI->SetCheck(bReadOnly);
}

void CEditorView::OnDocumentSetLargeFileEditMode()
{
	TOGGLE_FLAG(m_bEnableLargeFileEditMode);
	m_EditorCtrl.SetLargeFileMode(m_bEnableLargeFileEditMode != FALSE);
	CLanguageDatabase* pDatabase = GetLanguageDatabase();
	if (pDatabase) m_EditorCtrl.InitilizeSetting(pDatabase); // applies or removes the restrictions (syntax highlighting, folding, wrap)
	if (m_bEnableLargeFileEditMode)
	{
		Log::Write(Log::Level::Info, Log::Component::Editor, _T("Syntax highlighting, folding, word wrap, autocomplete, automatic indentation and word highlighting are off"));
	}
	else if (m_EditorCtrl.IsStyleBufferDisabled())
	{
		Log::Write(Log::Level::Info, Log::Component::Editor, _T("Normal mode; syntax highlighting comes back when the file is opened again (it was loaded without style data)"));
	}
	else
	{
		Log::Write(Log::Level::Info, Log::Component::Editor, _T("Returned to normal mode."));
	}
}

void CEditorView::OnUpdateDocumentSetLargeFileEditMode(CCmdUI * pCmdUI)
{
	pCmdUI->SetCheck(m_bEnableLargeFileEditMode);
	pCmdUI->Enable(PathFileExists(m_pDocument->GetPathName()));
}

void CEditorView::OnDocumentHideLines()
{
	int lStartPos = m_EditorCtrl.GetSelectionStartPosition();
	int lEndPos = m_EditorCtrl.GetSelectionEndPosition();
	int lLineStart = m_EditorCtrl.GetLineFromPosition(lStartPos);
	int lLineEnd = m_EditorCtrl.GetLineFromPosition(lEndPos);
	m_EditorCtrl.HideLines(lLineStart, lLineEnd);
}

void CEditorView::OnDocumentDisplayWhiteSpace()
{
	m_EditorCtrl.EnableDisplayWhiteSpace(!m_EditorCtrl.GetDisplayWhiteSpace());
}

void CEditorView::OnUpdateDocumentDisplayWhiteSpace(CCmdUI * pCmdUI)
{
	pCmdUI->SetCheck(m_EditorCtrl.GetDisplayWhiteSpace());
}

void CEditorView::PushTextToClipBoard(const CString& str)
{
	if (OpenClipboard())
	{
		GLOBALHANDLE hGlobal;
		TCHAR* pGlobal;
		EmptyClipboard();
		hGlobal = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT | GMEM_SHARE, (str.GetLength() + 1) * sizeof(TCHAR));
		pGlobal = (TCHAR*)GlobalLock(hGlobal);
		_tcscpy(pGlobal, (LPTSTR)(LPCTSTR)str);
		GlobalUnlock(hGlobal);
		SetClipboardData(CF_UNICODETEXT, hGlobal);
		CloseClipboard();
	}
}

namespace
{
	BOOL IsOneDatasetValid(const CString& strOneDataset)
	{
		if (strOneDataset.IsEmpty()) return FALSE;
		if (strOneDataset.SpanIncluding(_T("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ01234567890_")) == strOneDataset)
		{
			return TRUE;
		}
		return FALSE;
	}
}

void CEditorView::AddAutoCompleteFromFile(const CString& strFilePath)
{
	if (PathUtils::IsBinaryFile(strFilePath, FILE_BINNARY | FILE_MEDIA | FILE_IMAGE | FILE_PDF))
	{
		Msg::Show("Editor.AutoComplete.BinaryFile");
		return;
	}
	CString strFileContent;
	PathUtils::OpenFile(strFilePath, strFileContent);
	std::wstring strTarget = AppUtils::CStringToWStd(strFileContent);
	strFileContent = AppUtils::RemoveJunkFromCString(strFileContent);
	std::wstring const strDelimiters{ EDITOR_SPECIAL_STRINGS };
	size_t beg, pos = 0;
	while ((beg = strTarget.find_first_not_of(strDelimiters, pos)) != std::wstring::npos)
	{
		pos = strTarget.find_first_of(strDelimiters, beg + 1);
		CString strFound = AppUtils::WStdToCString(strTarget.substr(beg, pos - beg));
		if (IsOneDatasetValid(strFound))
		{
			m_AutoCompelteDataset.insert(strFound.Trim());
		}
	}
	Msg::Show("Editor.AutoComplete.LoadedFile");
}

void CEditorView::OnAddAutoCompleteFromFile()
{
	CString strDefaultFilter = PathUtils::GetDataBaseFileFilter();
	CFileDialog fileDlg(TRUE, _T(""), _T("*.*"), OFN_FILEMUSTEXIST, strDefaultFilter);
	fileDlg.m_ofn.lpstrTitle = _T("Select an Autocomplete Dataset File");
	if (fileDlg.DoModal() != IDOK)
	{
		return;
	}
	CString stFilePath = fileDlg.GetPathName();
	AddAutoCompleteFromFile(stFilePath);
}

void CEditorView::AddAutoCompleteFromFolder(const CString& strFolderPath)
{
	if (!PathFileExists(strFolderPath)) return;
	auto startMeasureTime = OSUtils::StartBenchmark();
	std::vector<CString> vecFileName;
	PathUtils::GetAllFilesFromFolder(strFolderPath, vecFileName);
	for (auto const& stFilePath : vecFileName)
	{
		if (PathUtils::IsBinaryFile(stFilePath, FILE_BINNARY | FILE_MEDIA | FILE_IMAGE | FILE_PDF)) continue;
		CString strFileContent;
		PathUtils::OpenFile(stFilePath, strFileContent);
		std::wstring strTarget = AppUtils::CStringToWStd(strFileContent);
		strFileContent = AppUtils::RemoveJunkFromCString(strFileContent);
		std::wstring const strDelimiters{ EDITOR_SPECIAL_STRINGS };
		size_t beg, pos = 0;
		while ((beg = strTarget.find_first_not_of(strDelimiters, pos)) != std::wstring::npos)
		{
			pos = strTarget.find_first_of(strDelimiters, beg + 1);
			CString strFound = AppUtils::WStdToCString(strTarget.substr(beg, pos - beg));
			if (IsOneDatasetValid(strFound))
			{
				m_AutoCompelteDataset.insert(strFound.Trim());
			}
		}
	}
	CString strMsg;
	strMsg.Format(_T("Loaded the auto-complete dataset from %s"), (LPCTSTR)strFolderPath);
	OSUtils::LogStopBenchmark(Log::Component::Editor, startMeasureTime, strMsg);
	Msg::Show("Editor.AutoComplete.LoadedFolder");
}

void CEditorView::OnAddAutoCompleteFromFolder()
{
	CFolderPickerDialog dlg;
	dlg.m_ofn.lpstrTitle = _T("Select an Autocomplete Dataset Folder");
	if (dlg.DoModal() != IDOK)
	{
		return;
	}
	CString strFolderDataset = dlg.GetPathName();
	AddAutoCompleteFromFolder(strFolderDataset);
}

void CEditorView::OnAddAutoCompleteEnglishDataset()
{
	CString strDataSetPath = PathUtils::GetVinaTextPackagePath() + _T("\\translator-packages\\english-words.ee-package");
	if (PathFileExists(strDataSetPath))
	{
		m_AutoCompelteDataset.clear();
		CStringArray arrLine;
		PathUtils::OpenFile(strDataSetPath, arrLine);
		for (int i = 0; i < arrLine.GetSize(); ++i)
		{
			m_AutoCompelteDataset.insert(arrLine[i].Trim());
		}
		Msg::Show("Editor.AutoComplete.LoadedEnglish", { { L"count", static_cast<int>(m_AutoCompelteDataset.size()) } });
	}
	else
	{
		Msg::Show("Editor.AutoComplete.ListNotFound", { { L"path", strDataSetPath } });
	}
}

void CEditorView::OnClearAutoCompleteDataset()
{
	m_AutoCompelteDataset.clear();
	Msg::Show("Editor.AutoComplete.Cleared");
}

// Replace Misspelled Word: the misspelled word at the caret (else the word at the caret)
void CEditorView::OnOptionsEditMisspelledReplaceWith()
{
	if (!m_SpellChecker.IsReady() || m_EditorCtrl.IsReadOnlyEditor()) return;
	const Sci_Position caret = m_EditorCtrl.DoCommand(SCI_GETCURRENTPOS);
	Sci_Position start = 0, end = 0;
	CString strWord;
	if (!m_SpellChecker.GetMisspelledWordAt(caret, start, end, strWord))
	{
		start = m_EditorCtrl.DoCommand(SCI_WORDSTARTPOSITION, caret, TRUE);
		end = m_EditorCtrl.DoCommand(SCI_WORDENDPOSITION, caret, TRUE);
		if (end > start) m_EditorCtrl.GetTextRange(strWord, static_cast<size_t>(start), static_cast<size_t>(end));
	}
	strWord.Trim();
	if (strWord.IsEmpty())
	{
		Msg::Show("Editor.Spelling.NoWord");
		return;
	}
	MisspelledReplaceWithDlg dlg;
	dlg.SetTargetWord(strWord);
	dlg.SetSuggestionList(m_SpellChecker.GetSuggestions(strWord));
	if (dlg.DoModal() != IDOK || dlg.GetReplacement().IsEmpty() || dlg.GetReplacement() == strWord) return;
	ReplaceSpellingRange(start, end, dlg.GetReplacement());
}

void CEditorView::OnOptionsEditSpellChecker()
{
	if (!m_bEnableSpellChecker)
	{
		if (!m_SpellChecker.Initialize(&m_EditorCtrl, AppUtils::CStringToWStd(AppSettingMgr.m_strLanguageSpellCheck), m_LangKeywordDataset))
		{
			Msg::Show("Editor.Spelling.Unavailable");
			return;
		}
		Log::Writef(Log::Level::Info, Log::Component::Editor, _T("Started the spell checker for %s."), m_SpellChecker.Language().c_str());
		m_bEnableSpellChecker = TRUE;
		StartSpellChecker(); // the lines on screen at once
	}
	else
	{
		Log::Writef(Log::Level::Info, Log::Component::Editor, _T("Stopped the spell checker for %s."), m_SpellChecker.Language().c_str());
		m_bEnableSpellChecker = FALSE;
		m_SpellChecker.Finalize();
		KillTimer(START_SPELL_CHECKER_TIMER);
		m_EditorCtrl.RemoveIndicatorSpellCheck();
	}
}

void CEditorView::OnOptionsUpdateEditSpellChecker(CCmdUI * pCmdUI)
{
	pCmdUI->Enable(!m_bEnableLargeFileEditMode || m_bEnableSpellChecker); // very large files are not checked
	pCmdUI->SetCheck(m_bEnableSpellChecker);
}

void CEditorView::OnUpdateSpellReplace(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(m_bEnableSpellChecker && m_SpellChecker.IsReady() && !m_EditorCtrl.IsReadOnlyEditor());
}

// the Settings Center changed the spelling language: the checker of this file follows it
void CEditorView::UpdateSpellCheckerSettings()
{
	if (!m_bEnableSpellChecker) return;
	if (_wcsicmp(m_SpellChecker.Language().c_str(), AppSettingMgr.m_strLanguageSpellCheck) == 0) return;
	m_EditorCtrl.RemoveIndicatorSpellCheck();
	if (!m_SpellChecker.Initialize(&m_EditorCtrl, AppUtils::CStringToWStd(AppSettingMgr.m_strLanguageSpellCheck), m_LangKeywordDataset))
	{
		m_bEnableSpellChecker = FALSE;
		return;
	}
	StartSpellChecker();
}

// right-click on a misspelled word: suggestions, Add to Dictionary and Ignore All at the top of the menu
void CEditorView::AddSpellingSuggestionsToMenu(CMenu* pMenu, CPoint point)
{
	m_SpellMenuWord.Empty();
	m_SpellMenuSuggestions.clear();
	if (!pMenu || !m_bEnableSpellChecker || !m_SpellChecker.IsReady()) return;
	Sci_Position pos = m_EditorCtrl.DoCommand(SCI_GETCURRENTPOS);
	if (point.x != -1 || point.y != -1)
	{
		CPoint pt(point);
		m_EditorCtrl.ScreenToClient(&pt);
		const Sci_Position atPoint = m_EditorCtrl.DoCommand(SCI_POSITIONFROMPOINTCLOSE, pt.x, pt.y);
		if (atPoint >= 0) pos = atPoint;
	}
	if (!m_SpellChecker.GetMisspelledWordAt(pos, m_SpellMenuStart, m_SpellMenuEnd, m_SpellMenuWord)) return;
	m_SpellMenuSuggestions = m_SpellChecker.GetSuggestions(m_SpellMenuWord, ID_SPELL_SUGGESTION_LAST - ID_SPELL_SUGGESTION_FIRST + 1);
	const BOOL bEditable = !m_EditorCtrl.IsReadOnlyEditor();
	UINT nPos = 0;
	for (size_t i = 0; i < m_SpellMenuSuggestions.size(); ++i)
	{
		CString strText = m_SpellMenuSuggestions[i];
		strText.Replace(_T("&"), _T("&&"));
		pMenu->InsertMenu(nPos++, MF_BYPOSITION | MF_STRING | (bEditable ? 0 : MF_GRAYED), ID_SPELL_SUGGESTION_FIRST + static_cast<UINT>(i), strText);
	}
	if (m_SpellMenuSuggestions.empty())
		pMenu->InsertMenu(nPos++, MF_BYPOSITION | MF_STRING | MF_GRAYED, ID_SPELL_SUGGESTION_FIRST, _T("(No Spelling Suggestions)"));
	else
		pMenu->SetDefaultItem(ID_SPELL_SUGGESTION_FIRST); // the best suggestion in bold
	pMenu->InsertMenu(nPos++, MF_BYPOSITION | MF_STRING, ID_SPELL_ADD_TO_DICTIONARY, _T("Add to &Dictionary"));
	pMenu->InsertMenu(nPos++, MF_BYPOSITION | MF_STRING, ID_SPELL_IGNORE_ALL, _T("I&gnore All"));
	pMenu->InsertMenu(nPos++, MF_BYPOSITION | MF_SEPARATOR);
}

void CEditorView::OnSpellSuggestion(UINT nID)
{
	const size_t i = nID - ID_SPELL_SUGGESTION_FIRST;
	if (i >= m_SpellMenuSuggestions.size() || m_EditorCtrl.IsReadOnlyEditor()) return;
	ReplaceSpellingRange(m_SpellMenuStart, m_SpellMenuEnd, m_SpellMenuSuggestions[i]);
}

void CEditorView::OnSpellAddToDictionary()
{
	m_SpellChecker.AddToDictionary(m_SpellMenuWord);
	StartSpellChecker();
}

void CEditorView::OnSpellIgnoreAll()
{
	m_SpellChecker.IgnoreAll(m_SpellMenuWord);
	StartSpellChecker();
}

void CEditorView::OnSpellLanguage()
{
	if (CMainFrame* pFrame = AppUtils::GetMainFrame()) pFrame->ShowSettingsCenter(L"Text Editor");
}

// replaces a word found by the spell checker (one undo step), if the text there did not change
void CEditorView::ReplaceSpellingRange(Sci_Position start, Sci_Position end, const CString& strNew)
{
	if (end <= start || end > m_EditorCtrl.DoCommand(SCI_GETLENGTH)) return;
	m_EditorCtrl.SetSelectionRange(static_cast<int>(start), static_cast<int>(end));
	m_EditorCtrl.ReplaceSelectionWithText(strNew);
	StartSpellChecker();
}

void CEditorView::StartSpellChecker()
{
	if (m_bEnableSpellChecker && !m_bEnableLargeFileEditMode) m_SpellChecker.CheckVisibleText();
}

void CEditorView::OnReplace4SpacesByTab()
{
	Replace4SpacesByTab(FALSE);
}

void CEditorView::OnReplaceTabBy4Spaces()
{
	Replace4SpacesByTab(TRUE);
}

void CEditorView::OnOptionsDecreaseTabIndentation()
{
	m_EditorCtrl.DoCommand(SCI_BACKTAB);
}

void CEditorView::OnOptionsIncreaseTabIndentation()
{
	m_EditorCtrl.DoCommand(SCI_TAB);
}

void CEditorView::OnOptionsScrollRightView()
{
	for (int i = 0 ; i < 2; ++i) m_EditorCtrl.DoCommand(WM_HSCROLL, SB_LINERIGHT, NULL);
}

void CEditorView::OnOptionsScrollLeftView()
{
	for (int i = 0; i < 2; ++i) m_EditorCtrl.DoCommand(WM_HSCROLL, SB_LINELEFT, NULL);
}

namespace
{
	// an editor the user can see: the front tab of its tab group (MFC keeps the other tabs of a group
	// visible behind it, so IsWindowVisible alone is not enough)
	bool IsOnScreen(CView* pView)
	{
		if (!pView || !pView->GetSafeHwnd() || !pView->IsWindowVisible()) return false;
		CFrameWnd* pChild = pView->GetParentFrame();
		CMainFrame* pFrame = AppUtils::GetMainFrame();
		if (!pChild || !pFrame || pChild->IsIconic()) return false;
		const CObList& tabGroups = pFrame->GetMDIClientAreaWnd().GetMDITabGroups();
		if (tabGroups.IsEmpty()) return pFrame->MDIGetActive() == pChild; // not tabbed: only the active window
		for (POSITION pos = tabGroups.GetHeadPosition(); pos;)
		{
			CMFCTabCtrl* pTabs = DYNAMIC_DOWNCAST(CMFCTabCtrl, tabGroups.GetNext(pos));
			const int nActive = pTabs ? pTabs->GetActiveTab() : -1;
			if (nActive >= 0 && pTabs->GetTabWndNoWrapper(nActive) == pChild) return true;
		}
		return false;
	}
}

void CEditorView::SyncScrollOtherViews()
{
	// every scroll of this view (wheel, scroll bar, keys, find, go to...) moves the other visible editors
	// by the same number of lines and pixels, so the views keep their offsets to each other
	const int nFirstLine = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETFIRSTVISIBLELINE));
	const int nXOffset = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETXOFFSET));
	const int nLines = nFirstLine - m_nSyncFirstLine;
	const int nPixels = nXOffset - m_nSyncXOffset;
	const bool bHadPosition = m_bSyncPositionKnown;
	m_nSyncFirstLine = nFirstLine;
	m_nSyncXOffset = nXOffset;
	m_bSyncPositionKnown = true;
	if (!bHadPosition || !AppSettingMgr.m_bEnableSynchronizeScrolling || (nLines == 0 && nPixels == 0) || !IsOnScreen(this)) return;
	AppUtils::SyncActionAllEditorDocuments([this, nLines, nPixels](CEditorDoc* pDoc) {
		CEditorView* pView = pDoc ? pDoc->GetEditorView() : nullptr;
		// only the editors on screen (the active tab of each tab group), never hidden tabs
		if (pView && pView != this && IsOnScreen(pView)) pView->FollowSyncScroll(nLines, nPixels);
	});
}

void CEditorView::FollowSyncScroll(int nLines, int nPixels)
{
	if (nLines != 0) m_EditorCtrl.DoCommand(SCI_LINESCROLL, 0, nLines);
	if (nPixels != 0) m_EditorCtrl.DoCommand(SCI_SETXOFFSET, (std::max)(0, static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETXOFFSET)) + nPixels));
	// this view's own SCN_UPDATEUI for the scroll comes later: it must not move the others back
	m_nSyncFirstLine = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETFIRSTVISIBLELINE));
	m_nSyncXOffset = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETXOFFSET));
	m_bSyncPositionKnown = true;
}

void CEditorView::OnOptionsSyncZoomInView()
{
	IMPLEMENT_SYNC_ACTION_VIEW(SCI_ZOOMIN);
	AppSettingMgr.m_nEditorZoomFactor = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETZOOM));
}

void CEditorView::OnOptionsSyncZoomOutView()
{
	IMPLEMENT_SYNC_ACTION_VIEW(SCI_ZOOMOUT);
	AppSettingMgr.m_nEditorZoomFactor = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETZOOM));
}

void CEditorView::OnOptionsZoomResetView()
{
	IMPLEMENT_SYNC_ACTION_VIEW(SCI_SETZOOM);
	AppSettingMgr.m_nEditorZoomFactor = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETZOOM));
}

void CEditorView::OnOptionsEnableSyncScrolling()
{
	TOGGLE_FLAG(AppSettingMgr.m_bEnableSynchronizeScrolling);
	if (AppSettingMgr.m_bEnableSynchronizeScrolling)
		Msg::Show("Editor.SyncScroll.Enabled");
	else 
		Msg::Show("Editor.SyncScroll.Disabled");
}

void CEditorView::OnOptionsScrollToCaret()
{
	m_EditorCtrl.SetLineCenterDisplay(m_EditorCtrl.GetCurrentLine());
}

void CEditorView::OnUpdateOptionsSyncVerticalScrolling(CCmdUI * pCmdUI)
{
	pCmdUI->SetCheck(AppSettingMgr.m_bEnableSynchronizeScrolling);
}

void CEditorView::OnEditShowAllCharacter()
{
	TOGGLE_FLAG(m_bToggleShowAllCharater);
	m_EditorCtrl.EnableDisplayTabIndentation(m_bToggleShowAllCharater);
	m_EditorCtrl.EnableDisplayWhiteSpace(m_bToggleShowAllCharater);
	m_EditorCtrl.EnableShowEOL(m_bToggleShowAllCharater);
}

void CEditorView::OnEditRemoveFromXToYLine()
{
	if (m_EditorCtrl.IsReadOnlyEditor()) return;
	CRemoveFromXToYDlg dlg;
	dlg.m_strFromX = AppUtils::IntToCString(m_EditorCtrl.GetCurrentColumn());
	dlg.m_strDlgCaption = _T("Delete Position Range in Lines");
	if (dlg.DoModal() != IDOK) return;
	if (dlg.m_strFromX.IsEmpty() || dlg.m_strToY.IsEmpty())
	{
		Msg::Show("Editor.Input.Empty");
		return;
	}
	const int posX = AppUtils::CStringToInt(dlg.m_strFromX);
	const int posY = AppUtils::CStringToInt(dlg.m_strToY);
	if (posX < 0 || posY < 0 || posY < posX)
	{
		Msg::Show("Editor.Input.PositionOrder");
		return;
	}
	const BOOL bFromEnd = dlg.m_bRemoveFromEndLine;
	EditCommandLines([&](std::vector<CString>& lines)
	{
		for (CString& line : lines)
		{
			const int n = line.GetLength();
			// the characters at positions [X, Y), counted from the start (or from the end) of the line
			const int a = bFromEnd ? (std::max)(0, n - posY) : (std::min)(posX, n);
			const int b = bFromEnd ? (std::max)(0, n - posX) : (std::min)(posY, n);
			if (b > a) line = line.Left(a) + line.Mid(b);
		}
	});
}

void CEditorView::OnOptionsRemoveFromCharXToYInLine()
{
	if (m_EditorCtrl.IsReadOnlyEditor()) return;
	CRemoveFromXToYDlg dlg;
	dlg.m_bCharacters = TRUE;
	dlg.m_strDlgCaption = _T("Delete Character Range in Lines");
	if (dlg.DoModal() != IDOK) return;
	if (dlg.m_strFromX.IsEmpty() || dlg.m_strToY.IsEmpty())
	{
		Msg::Show("Editor.Input.Empty");
		return;
	}
	if (dlg.m_strFromX.GetLength() != 1 || dlg.m_strToY.GetLength() != 1)
	{
		Msg::Show("Editor.Input.SingleCharacters");
		return;
	}
	const TCHAR x = dlg.m_strFromX[0], y = dlg.m_strToY[0];
	const BOOL bFromEnd = dlg.m_bRemoveFromEndLine;
	EditCommandLines([&](std::vector<CString>& lines)
	{
		for (CString& line : lines)
		{
			// the text between character X and the next character Y (both kept);
			// from the end: between the last Y and the last X before it
			int px = -1, py = -1;
			if (!bFromEnd)
			{
				px = line.Find(x);
				if (px >= 0) py = line.Find(y, px + 1);
			}
			else
			{
				py = line.ReverseFind(y);
				for (int i = py - 1; i >= 0 && px < 0; --i) if (line[i] == x) px = i;
			}
			if (px >= 0 && py > px + 1) line = line.Left(px + 1) + line.Mid(py);
		}
	});
}

void CEditorView::OnEditRemoveBeforWordLine()
{
	if (m_EditorCtrl.IsReadOnlyEditor()) return;
	CRemoveAfterBeforeWordDlg dlg;
	dlg.m_strDlgCaption = _T("Delete Before Word in Lines");
	dlg.m_strDlgStatic = _T("Before word:");
	if (dlg.DoModal() != IDOK) return;
	if (dlg.m_strWord.IsEmpty())
	{
		Msg::Show("Editor.Input.Empty");
		return;
	}
	const CString word = dlg.m_strWord;
	EditCommandLines([&](std::vector<CString>& lines)
	{
		for (CString& line : lines)
		{
			const int p = line.Find(word);
			if (p > 0) line = line.Mid(p); // the word itself is kept
		}
	});
}

void CEditorView::OnEditRemoveAfterWordLine()
{
	if (m_EditorCtrl.IsReadOnlyEditor()) return;
	CRemoveAfterBeforeWordDlg dlg;
	dlg.m_strDlgCaption = _T("Delete After Word in Lines");
	dlg.m_strDlgStatic = _T("After word:");
	if (dlg.DoModal() != IDOK) return;
	if (dlg.m_strWord.IsEmpty())
	{
		Msg::Show("Editor.Input.Empty");
		return;
	}
	const CString word = dlg.m_strWord;
	EditCommandLines([&](std::vector<CString>& lines)
	{
		for (CString& line : lines)
		{
			const int p = line.Find(word);
			if (p >= 0) line = line.Left(p + word.GetLength()); // the word itself is kept
		}
	});
}

void CEditorView::OnEditInsertAfterWordLine()
{
	if (m_EditorCtrl.IsReadOnlyEditor()) return;
	CInsertAfterWordInLineDlg dlg;
	dlg.m_strDlgCaption = _T("Insert After Word in Lines");
	dlg.m_strDlgStatic = _T("After word:");
	if (dlg.DoModal() != IDOK) return;
	if (dlg.m_strWord.IsEmpty() || dlg.m_strInsertWhat.IsEmpty())
	{
		Msg::Show("Editor.Input.Empty");
		return;
	}
	const CString word = dlg.m_strWord, what = dlg.m_strInsertWhat;
	EditCommandLines([&](std::vector<CString>& lines)
	{
		for (CString& line : lines)
		{
			const int p = line.Find(word);
			if (p >= 0) line.Insert(p + word.GetLength(), what);
		}
	});
}

void CEditorView::OnEditInsertBetweenLines()
{
	if (m_EditorCtrl.IsReadOnlyEditor()) return;
	CInsertBetweenLines dlg;
	if (dlg.DoModal() != IDOK) return;
	if (dlg.m_strInsertWhat.IsEmpty())
	{
		Msg::Show("Editor.Input.Empty");
		return;
	}
	const CString what = dlg.m_strInsertWhat;
	const BOOL bTop = dlg.m_bInsertTopMost, bBottom = dlg.m_bInsertBottomMost;
	EditCommandLines([&](std::vector<CString>& lines)
	{
		std::vector<CString> out;
		if (bTop) out.push_back(what);
		for (size_t i = 0; i < lines.size(); ++i)
		{
			if (i) out.push_back(what);
			out.push_back(lines[i]);
		}
		if (bBottom) out.push_back(what);
		lines.swap(out);
	});
}

void CEditorView::OnEditRemoveSpace()
{
	EditCommandLines([](std::vector<CString>& lines) { for (CString& line : lines) line.Remove(_T(' ')); });
}

void CEditorView::OnEditInsertBeforeWordLine()
{
	if (m_EditorCtrl.IsReadOnlyEditor()) return;
	CInsertAfterWordInLineDlg dlg;
	dlg.m_strDlgCaption = _T("Insert Before Word in Lines");
	dlg.m_strDlgStatic = _T("Before word:");
	if (dlg.DoModal() != IDOK) return;
	if (dlg.m_strInsertWhat.IsEmpty() || dlg.m_strWord.IsEmpty())
	{
		Msg::Show("Editor.Input.Empty");
		return;
	}
	const CString word = dlg.m_strWord, what = dlg.m_strInsertWhat;
	EditCommandLines([&](std::vector<CString>& lines)
	{
		for (CString& line : lines)
		{
			const int p = line.Find(word);
			if (p >= 0) line.Insert(p, what);
		}
	});
}

void CEditorView::OnEditInsertAtPositionLine()
{
	if (m_EditorCtrl.IsReadOnlyEditor()) return;
	CInsertFromPositionXDlg dlg;
	dlg.m_strPositionX = AppUtils::IntToCString(m_EditorCtrl.GetCurrentColumn());
	if (dlg.DoModal() != IDOK) return;
	if (dlg.m_strPositionX.IsEmpty() || dlg.m_strInsertWhat.IsEmpty())
	{
		Msg::Show("Editor.Input.Empty");
		return;
	}
	const int posX = AppUtils::CStringToInt(dlg.m_strPositionX);
	if (posX < 0)
	{
		Msg::Show("Editor.Input.PositionNegative");
		return;
	}
	const CString what = dlg.m_strInsertWhat;
	const BOOL bFromEnd = dlg.m_bInsertFromLineEnd;
	EditCommandLines([&](std::vector<CString>& lines)
	{
		for (CString& line : lines)
		{
			const int n = line.GetLength();
			const int p = bFromEnd ? (std::max)(0, n - posX) : (std::min)(posX, n); // a short line gets it at its end (start)
			line.Insert(p, what);
		}
	});
}

void CEditorView::OnEditConvertToInvertCase()
{
	TransformSelections([](const CString& s)
	{
		CString out(s);
		for (int i = 0; i < out.GetLength(); ++i)
		{
			const TCHAR c = out[i];
			if (IsCharUpper(c)) out.SetAt(i, MapLetterCase(CString(c), LCMAP_LOWERCASE)[0]);
			else if (IsCharLower(c)) out.SetAt(i, MapLetterCase(CString(c), LCMAP_UPPERCASE)[0]);
		}
		return out;
	});
}

void CEditorView::OnEditConvertToRandomCase()
{
	TransformSelections([](const CString& s)
	{
		static std::mt19937 rng{ std::random_device{}() };
		CString out(s);
		for (int i = 0; i < out.GetLength(); ++i)
		{
			if (!IsCharAlpha(out[i])) continue;
			out.SetAt(i, MapLetterCase(CString(out[i]), (rng() & 1) ? LCMAP_UPPERCASE : LCMAP_LOWERCASE)[0]);
		}
		return out;
	});
}

void CEditorView::OnEditOpenFromSelection()
{
	CString stSelectedScript = m_EditorCtrl.GetSelectedText().Trim();
	if (PathFileExists(stSelectedScript))
	{
		if (PathUtils::IsDirectory(stSelectedScript))
		{
			PathUtils::OpenFileSystem(stSelectedScript);
		}
		else
		{
			AppUtils::CreateDocumentFromFile(stSelectedScript);
		}
	}
}

void CEditorView::OnMarkdownOpenPreview()
{
	CEditorDoc* pDoc = GetEditorDocument();
	if (!MarkdownPreview::IsMarkdownDocument(pDoc))
	{
		Msg::Status("Markdown.Preview.NotMarkdown");
		return;
	}
	MarkdownPreview::OpenPreview(pDoc);
}

void CEditorView::OnUpdateMarkdownOpenPreview(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(MarkdownPreview::IsMarkdownDocument(GetEditorDocument()));
}

void CEditorView::OnEditRevealFromSelection()
{
	CString stSelectedScript = m_EditorCtrl.GetSelectedText().Trim();
	stSelectedScript.Replace(_T("\""), _T(""));
	if (PathFileExists(stSelectedScript))
	{
		CMainFrame* pFrame = AppUtils::GetMainFrame();
		if (!pFrame) return;
		pFrame->RevealInExplorerWindow(stSelectedScript);
	}
}

void CEditorView::OnUpdateEditShowAllCharacter(CCmdUI * pCmdUI)
{
	pCmdUI->SetCheck(m_bToggleShowAllCharater);
}

void CEditorView::OnEditChangeBidirectional()
{
	m_EditorCtrl.EnableBidirectionalRightToLeft(!m_EditorCtrl.GetBidirectionalRightToLeft());
}

void CEditorView::OnUpdateEditChangeBidirectional(CCmdUI * pCmdUI)
{
	pCmdUI->SetCheck(m_EditorCtrl.GetBidirectionalRightToLeft());
}

void CEditorView::OnOptionsStartMoniterFile()
{
	if (!m_bToggleMoniterFileRealTime)
	{
		m_bToggleMoniterFileRealTime = TRUE;
		KillTimer(START_MONITER_FILE_TIMER);
		SetTimer(START_MONITER_FILE_TIMER, MONITER_FILE_INTERVAL, NULL);
	}
	else
	{
		m_bToggleMoniterFileRealTime = FALSE;
		KillTimer(START_MONITER_FILE_TIMER);
	}
}

void CEditorView::OnUpdateStartMoniterFile(CCmdUI * pCmdUI)
{
	pCmdUI->SetCheck(m_bToggleMoniterFileRealTime);
}

void CEditorView::SetLanguageMode(const CString& strLanguageId)
{
	if (strLanguageId.IsEmpty())
	{
		m_EditorCtrl.DisableUserLexer();
		m_EditorCtrl.DetectFileLexer(m_pDocument ? m_pDocument->GetPathName() : CString());
	}
	else
	{
		m_EditorCtrl.EnableUserLexer(strLanguageId);
		// recently used languages (most recent first, 8 entries)
		CString recent = strLanguageId;
		int pos = 0, count = 1;
		CString old = AppSettingMgr.m_strRecentLanguages;
		for (CString token = old.Tokenize(_T(";"), pos); !token.IsEmpty() && count < 8; token = old.Tokenize(_T(";"), pos))
			if (token.CompareNoCase(strLanguageId) != 0) { recent += _T(";") + token; ++count; }
		AppSettingMgr.m_strRecentLanguages = recent;
	}
	m_EditorCtrl.InitilizeSetting(GetLanguageDatabase()); // styles only: the text and the undo history are not modified
	m_czLexerFromFile.Empty();
	DetectCurrentDocLanguage();
}

void CEditorView::RefreshAllEditorSyntax()
{
	MarkdownPreview::OnSettingsChanged(); // code blocks of Markdown previews use the syntax colors
	TextCompare::OnSettingsChanged();     // comparisons use the syntax colors
	for (auto pDoc : AppUtils::GetAllDocumentTypes(DOCUMENT_TYPE::DOC_EDITOR))
	{
		POSITION pos = pDoc->GetFirstViewPosition();
		while (pos)
		{
			CEditorView* pView = dynamic_cast<CEditorView*>(pDoc->GetNextView(pos));
			if (!pView) continue;
			// file associations may have changed: re-detect documents without a manual language mode
			if (!pView->m_EditorCtrl.IsUserLanguageMode() && pDoc->GetPathName().GetLength())
			{
				pView->m_EditorCtrl.DetectFileLexer(pDoc->GetPathName());
			}
			pView->m_EditorCtrl.InitilizeSetting(pView->GetLanguageDatabase());
			pView->m_czLexerFromFile.Empty();
			pView->DetectCurrentDocLanguage();
		}
	}
}

BOOL CEditorView::GetAutoClosingPair(int ch, int& closer)
{
	const Syntax::LanguageDefinition* pLanguage = m_EditorCtrl.GetSyntaxLanguage();
	if (!pLanguage)
	{
		closer = ch == '(' ? ')' : ch == '[' ? ']' : ch == '{' ? '}' : (ch == '"' || ch == '\'') ? ch : 0;
		return closer != 0;
	}
	closer = 0;
	for (const auto& pair : pLanguage->autoClosingPairs)
		if (pair.first.size() == 1 && pair.second.size() == 1 && static_cast<unsigned char>(pair.first[0]) == ch)
			closer = static_cast<unsigned char>(pair.second[0]);
	if (!closer) return FALSE;
	// no auto-closing inside comments and strings (the typed character is at caret - 1)
	if (!pLanguage->lexer.empty())
	{
		const int nPos = m_EditorCtrl.GetCurrentPosition() - 1;
		if (nPos > 0)
		{
			const int nStyle = static_cast<int>(m_EditorCtrl.DoCommand(SCI_GETSTYLEAT, nPos - 1)) & 0xFF;
			const std::string category = SyntaxEngineMgr.CategoryOfStyle(SyntaxEngineMgr.GetLexerInfo(pLanguage->lexer), nStyle);
			if (category.compare(0, 7, "comment") == 0 || (category.compare(0, 6, "string") == 0 && closer != ch)) return FALSE;
		}
	}
	return TRUE;
}

void CEditorView::OnLanguageModeSelect()
{
	if (!SyntaxEngineMgr.IsReady())
	{
		Msg::Show("Syntax.Config.Missing");
		return;
	}
	const CString strPath = m_pDocument ? m_pDocument->GetPathName() : CString();
	CLanguageModeDlg dlg(m_EditorCtrl.GetLanguageId(), PathUtils::GetFilenameFromPath(strPath), this);
	if (dlg.DoModal() != IDOK) return;
	switch (dlg.m_Action)
	{
	case CLanguageModeDlg::Action::SelectLanguage:
		SetLanguageMode(dlg.m_strSelectedId);
		break;
	case CLanguageModeDlg::Action::AutoDetect:
		SetLanguageMode(CString());
		break;
	case CLanguageModeDlg::Action::ConfigureAssociation:
	{
		// permanent internal association: extension (or exact file name when there is no extension)
		CString name = PathUtils::GetFilenameFromPath(strPath);
		const int dot = name.ReverseFind(_T('.'));
		const CString key = dot > 0 ? name.Mid(dot).MakeLower() : name;
		if (key.IsEmpty()) { Msg::Show("Syntax.Association.Unsaved"); return; }
		auto associations = SyntaxEngineMgr.UserAssociations();
		associations[Syntax::ToUtf8(key)] = Syntax::ToUtf8(dlg.m_strSelectedId);
		if (!SyntaxEngineMgr.SaveUserAssociations(associations)) { Msg::Show("Syntax.Association.SaveFailed"); return; }
		SetLanguageMode(CString()); // re-detect with the new association
		Log::Writef(Log::Level::Info, Log::Component::Syntax, _T("\"%s\" files are now opened as %s"), key.GetString(), dlg.m_strSelectedId.GetString());
		break;
	}
	case CLanguageModeDlg::Action::OpenConfiguration:
	{
		CSyntaxConfigDlg config(dlg.m_strSelectedId.IsEmpty() ? m_EditorCtrl.GetLanguageId() : dlg.m_strSelectedId, this);
		config.DoModal();
		break;
	}
	default:
		break;
	}
}

void CEditorView::OnToolCreateGUID()
{
	CString strID = OSUtils::GetGUIDGlobal();
	CString strResultText = AfxCStringFormat(_T("Generated GUID: %s"), strID);
	Log::Write(Log::Level::Info, Log::Component::Editor, strResultText);
}

void CEditorView::OnToolCreateMd5()
{
	CString strSelectedText = m_EditorCtrl.GetSelectedText();
	if (strSelectedText.IsEmpty())
	{
		Msg::Show("Tools.Generator.NoSelection");
		return;
	}
	CString strConvertedText = AppUtils::WStdToCString(md5_digest(AppUtils::CStringToStd(strSelectedText)));
	CString strResultText = AfxCStringFormat(_T("MD5: %s"), strConvertedText);
	Log::Write(Log::Level::Info, Log::Component::Editor, strResultText);
}

void CEditorView::OnToolCreateCRC()
{
	CString strSelectedText = m_EditorCtrl.GetSelectedText();
	if (strSelectedText.IsEmpty())
	{
		Msg::Show("Tools.Generator.NoSelection");
		return;
	}
	CString strConvertedText = AppUtils::IntToCString(crc32_generate(AppUtils::CStringToStd(strSelectedText)));
	CString strResultText = AfxCStringFormat(_T("CRC32: %s"), strConvertedText);
	Log::Write(Log::Level::Info, Log::Component::Editor, strResultText);
}

void CEditorView::OnToolCreateSha256()
{
	CString strSelectedText = m_EditorCtrl.GetSelectedText();
	if (strSelectedText.IsEmpty())
	{
		Msg::Show("Tools.Generator.NoSelection");
		return;
	}
	CString strConvertedText = AppUtils::WStdToCString(sha256_hash(AppUtils::CStringToStd(strSelectedText)));
	CString strResultText = AfxCStringFormat(_T("SHA-256: %s"), strConvertedText);
	Log::Write(Log::Level::Info, Log::Component::Editor, strResultText);
}

void CEditorView::OnToolCreateSha1()
{
	CString strSelectedText = m_EditorCtrl.GetSelectedText();
	if (strSelectedText.IsEmpty())
	{
		Msg::Show("Tools.Generator.NoSelection");
		return;
	}
	CString strConvertedText = AppUtils::StdToCString(sha1_hash(AppUtils::CStringToStd(strSelectedText)));
	CString strResultText = AfxCStringFormat(_T("SHA-1: %s"), strConvertedText);
	Log::Write(Log::Level::Info, Log::Component::Editor, strResultText);
}

void CEditorView::OnOptionsGenerateTimeDate()
{
	CString strCurrentTime = OSUtils::DateToCStringABDHMSY(OSUtils::GetCurrentTimeEx());
	CString strResultText = AfxCStringFormat(_T("Inserted date and time: %s"), strCurrentTime);
	Log::Write(Log::Level::Info, Log::Component::Editor, strResultText);
}

void CEditorView::ConvertSlash(int option)
{
	// 0 \ to /, 1 / to \, 2 \ to \\; in the selection, else in the whole file
	auto convert = [option](CString& s)
	{
		if (option == 0) s.Replace(_T("\\"), _T("/"));
		else if (option == 1) s.Replace(_T("/"), _T("\\"));
		else if (option == 2) s.Replace(_T("\\"), _T("\\\\"));
	};
	if (!m_EditorCtrl.IsSelectionEmpty())
		TransformSelections([&](const CString& s) { CString out(s); convert(out); return out; });
	else
		EditCommandLines([&](std::vector<CString>& lines) { for (CString& line : lines) convert(line); });
}

void CEditorView::OnOptionsConvertBackSlashToForwardSlash()
{
	ConvertSlash(0);
}

void CEditorView::OnOptionsConvertForwardSlashToBackSlash()
{
	ConvertSlash(1);
}

void CEditorView::OnOptionsConvertBackSlashToDoubleSlash()
{
	ConvertSlash(2);
}

void CEditorView::DoConvertTextFormat(CONVERT_TEXT_FORMAT formatText, BOOL bEncode)
{
	if (m_EditorCtrl.IsReadOnlyEditor()) return;
	// the selection, else the whole file
	const BOOL bSelection = !m_EditorCtrl.IsSelectionEmpty();
	const Sci_Position start = bSelection ? m_EditorCtrl.DoCommand(SCI_GETSELECTIONSTART) : 0;
	const Sci_Position end = bSelection ? m_EditorCtrl.DoCommand(SCI_GETSELECTIONEND) : m_EditorCtrl.DoCommand(SCI_GETLENGTH);
	if (end <= start) return;
	CString strText;
	m_EditorCtrl.GetTextRange(strText, static_cast<size_t>(start), static_cast<size_t>(end));
	CString strResult;
	if (bEncode)
	{
		// the text as UTF-8 bytes
		const std::string bytes = CT2A(strText, CP_UTF8).m_psz;
		strResult = AppUtils::StdToCString(EncodeTextBytes(formatText, bytes, CT2A(m_EditorCtrl.GetEOLCString()).m_psz));
	}
	else
	{
		std::string bytes;
		if (!DecodeTextBytes(formatText, std::string(CT2A(strText, CP_UTF8).m_psz), bytes))
		{
			Msg::Show("Editor.Convert.Invalid", { { L"format", TextFormatName(formatText) } });
			return;
		}
		if (bytes.find('\0') != std::string::npos)
		{
			Msg::Show("Editor.Convert.NotText");
			return;
		}
		// UTF-8 when the bytes are valid UTF-8, else the Windows code page
		const UINT codePage = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.c_str(), static_cast<int>(bytes.size()), NULL, 0) > 0 || bytes.empty() ? CP_UTF8 : CP_ACP;
		strResult = CString(CA2W(bytes.c_str(), codePage));
	}
	if (strResult == strText) return;
	const int nFirstVisible = m_EditorCtrl.GetFirstVisibleLine();
	CT2A utf8(strResult, CP_UTF8);
	const Sci_Position nBytes = static_cast<Sci_Position>(strlen(utf8.m_psz));
	m_EditorCtrl.DoCommand(SCI_BEGINUNDOACTION);
	m_EditorCtrl.DoCommand(SCI_SETTARGETRANGE, start, end);
	m_EditorCtrl.DoCommand(SCI_REPLACETARGET, nBytes, reinterpret_cast<LPARAM>(utf8.m_psz));
	m_EditorCtrl.DoCommand(SCI_ENDUNDOACTION);
	if (bSelection) m_EditorCtrl.DoCommand(SCI_SETSEL, start, start + nBytes);
	else m_EditorCtrl.DoCommand(SCI_GOTOPOS, 0);
	m_EditorCtrl.SetFirstVisibleLine(nFirstVisible);
}

void CEditorView::OnOptionsEncodeToBase64()
{
	DoConvertTextFormat(CONVERT_TEXT_FORMAT::BASE64_TYPE, TRUE);
}

void CEditorView::OnOptionsDecodeFromBase64()
{
	DoConvertTextFormat(CONVERT_TEXT_FORMAT::BASE64_TYPE, FALSE);
}

void CEditorView::OnOptionsEncodeToHexa()
{
	DoConvertTextFormat(CONVERT_TEXT_FORMAT::HEXA_TYPE, TRUE);
}

void CEditorView::OnOptionsDecodeFromHexa()
{
	DoConvertTextFormat(CONVERT_TEXT_FORMAT::HEXA_TYPE, FALSE);
}

void CEditorView::OnOptionsEncodeToDecimal()
{
	DoConvertTextFormat(CONVERT_TEXT_FORMAT::DECIMAL_TYPE, TRUE);
}

void CEditorView::OnOptionsDecodeFromDecimal()
{
	DoConvertTextFormat(CONVERT_TEXT_FORMAT::DECIMAL_TYPE, FALSE);
}

void CEditorView::OnOptionsEncodeToBinary()
{
	DoConvertTextFormat(CONVERT_TEXT_FORMAT::BINARY_TYPE, TRUE);
}

void CEditorView::OnOptionsDecodeFromBinary()
{
	DoConvertTextFormat(CONVERT_TEXT_FORMAT::BINARY_TYPE, FALSE);
}

void CEditorView::OnOptionsEncodeToOcta()
{
	DoConvertTextFormat(CONVERT_TEXT_FORMAT::OCTA_TYPE, TRUE);
}

void CEditorView::OnOptionsDecodeFromOcta()
{
	DoConvertTextFormat(CONVERT_TEXT_FORMAT::OCTA_TYPE, FALSE);
}

void CEditorView::OnOptionsDeleteLeftWord()
{
	m_EditorCtrl.DoCommand(SCI_DELWORDLEFT);
	m_EditorCtrl.SetFocus();
}

void CEditorView::OnOptionsDeleteRightWord()
{
	m_EditorCtrl.DoCommand(SCI_DELWORDRIGHT);
	m_EditorCtrl.SetFocus();
}

void CEditorView::OnOptionsDeleteToBeginLine()
{
	m_EditorCtrl.DoCommand(SCI_DELLINELEFT);
	m_EditorCtrl.SetFocus();
}

void CEditorView::OnOptionsDeleteToEndLine()
{
	m_EditorCtrl.DoCommand(SCI_DELLINERIGHT);
	m_EditorCtrl.SetFocus();
}

void CEditorView::OnOptionsLineTranspose()
{
	m_EditorCtrl.DoCommand(SCI_LINETRANSPOSE);
	m_EditorCtrl.SetFocus();
}

void CEditorView::OnOptionsSplitSelectionIntoLines()
{
	if (m_EditorCtrl.GetSelectionNumber() == SINGLE_SELECTION)
	{
		int lStartSelectionPos = m_EditorCtrl.GetSelectionStartPosition();
		int lEndSelectionPos = m_EditorCtrl.GetSelectionEndPosition();
		int lLineStart = m_EditorCtrl.GetLineFromPosition(lStartSelectionPos);
		int lLineEnd = m_EditorCtrl.GetLineFromPosition(lEndSelectionPos);
		int nLines = lLineEnd - lLineStart + 1;
		if (nLines == 1) return;
		for (int nLine = lLineStart; nLine <= lLineEnd; ++nLine)
		{
			int lEndLinePos = m_EditorCtrl.GetLineEndPosition(nLine);
			int lStartLinePos = m_EditorCtrl.GetLineStartPosition(nLine);
			m_EditorCtrl.DoCommand(SCI_ADDSELECTION, lEndLinePos, lStartLinePos);
		}
		if (nLines != m_EditorCtrl.GetSelectionNumber())
		{
			m_EditorCtrl.DoCommand(SCI_DROPSELECTIONN, 0, 0);
		}
		m_EditorCtrl.UpdateMainSelectionInCurrentView();
		m_EditorCtrl.SetFocus();
	}
}

void CEditorView::OnOptionsSelectionInvert()
{
	int nSelNumber = m_EditorCtrl.GetSelectionNumber();
	if (nSelNumber == 1)
	{
		int lCurPos = m_EditorCtrl.GetCurrentPosition();
		int lCurAnchor = m_EditorCtrl.GetCurrentAnchor();
		if (lCurPos >= lCurAnchor)
		{
			m_EditorCtrl.DoCommand(SCI_ADDSELECTION, lCurAnchor, 0);
			m_EditorCtrl.DoCommand(SCI_ADDSELECTION, m_EditorCtrl.GetTextLength(), lCurPos);
		}
		else
		{
			m_EditorCtrl.DoCommand(SCI_ADDSELECTION, lCurPos, 0);
			m_EditorCtrl.DoCommand(SCI_ADDSELECTION, m_EditorCtrl.GetTextLength(), lCurAnchor);
		}
		m_EditorCtrl.DoCommand(SCI_DROPSELECTIONN, 0, 0);
	}
	else if (nSelNumber > 1)
	{
		Msg::Show("Editor.Selection.InvertSingle");
	}
	m_EditorCtrl.SetFocus();
}

void CEditorView::TextAlignment(CTextAlignment::Alignment option)
{
	// each line on its own (a line longer than the page width is wrapped); the selected lines, else every line
	CTextAlignment textAlignment;
	if (EditCommandLines([&](std::vector<CString>& lines)
	{
		std::vector<CString> out;
		for (const CString& line : lines)
		{
			const CString aligned = AppUtils::WStdToCString(textAlignment.AlignText(AppUtils::CStringToWStd(line), option, L"\n"));
			for (const CString& l : AppUtils::SplitterCString(aligned, "\n")) out.push_back(l);
			if (aligned.IsEmpty()) out.push_back(CString());
		}
		lines.swap(out);
	}))
	{
		Log::Writef(Log::Level::Info, Log::Component::Editor, _T("Aligned the lines to a maximum length of %d."), AppSettingMgr.m_nPageAlignmentWidth);
	}
}

void CEditorView::TextAlignmentNotKeepLine(CTextAlignment::Alignment option)
{
	// each paragraph (lines between blank lines) refilled to the page width; blank lines stay
	CTextAlignment textAlignment;
	if (EditCommandLines([&](std::vector<CString>& lines)
	{
		std::vector<CString> out;
		CString paragraph;
		auto flush = [&]()
		{
			if (paragraph.IsEmpty()) return;
			const CString aligned = AppUtils::WStdToCString(textAlignment.AlignText(AppUtils::CStringToWStd(paragraph), option, L"\n"));
			for (const CString& l : AppUtils::SplitterCString(aligned, "\n")) out.push_back(l);
			paragraph.Empty();
		};
		for (const CString& line : lines)
		{
			CString t(line);
			if (t.Trim().IsEmpty())
			{
				flush();
				out.push_back(CString());
			}
			else paragraph += _T(' ') + line;
		}
		flush();
		lines.swap(out);
	}))
	{
		Log::Writef(Log::Level::Info, Log::Component::Editor, _T("Aligned the lines to a maximum length of %d."), AppSettingMgr.m_nPageAlignmentWidth);
	}
}

void CEditorView::OnOptionAlignLeft()
{
	TextAlignment(CTextAlignment::Alignment::Left);
}

void CEditorView::OnOptionAlignRight()
{
	TextAlignment(CTextAlignment::Alignment::Right);
}

void CEditorView::OnOptionAlignCenter()
{
	TextAlignment(CTextAlignment::Alignment::Center);
}

void CEditorView::OnOptionAlignJustify()
{
	TextAlignment(CTextAlignment::Alignment::Justify);
}

void CEditorView::OnOptionAlignLeftNotKeepLine()
{
	TextAlignmentNotKeepLine(CTextAlignment::Alignment::Left);
}

void CEditorView::OnOptionAlignRightNotKeepLine()
{
	TextAlignmentNotKeepLine(CTextAlignment::Alignment::Right);
}

void CEditorView::OnOptionAlignCenterNotKeepLine()
{
	TextAlignmentNotKeepLine(CTextAlignment::Alignment::Center);
}

void CEditorView::OnOptionAlignJustifyNotKeepLine()
{
	TextAlignmentNotKeepLine(CTextAlignment::Alignment::Justify);
}

void CEditorView::OnOptionsSwapTwoSelections()
{
	int nSelections = m_EditorCtrl.GetSelectionNumber();

	if (nSelections == 2) // only support swap 2 selections
	{
		int nSelectionStart1 = m_EditorCtrl.GetMultiSelectionStart(0);
		int nSelectionStart2 = m_EditorCtrl.GetMultiSelectionStart(1);
		int nSelectionEnd1 = m_EditorCtrl.GetMultiSelectionEnd(0);
		int nSelectionEnd2 = m_EditorCtrl.GetMultiSelectionEnd(1);

		m_EditorCtrl.BeginUndoTransactions();

		CString strSelectedText1;
		m_EditorCtrl.GetTextRange(strSelectedText1, nSelectionStart1, nSelectionEnd1);
		CString strSelectedText2;
		m_EditorCtrl.GetTextRange(strSelectedText2, nSelectionStart2, nSelectionEnd2);

		m_EditorCtrl.RemoveTextRange(nSelectionStart1, nSelectionEnd1 - nSelectionStart1);
		m_EditorCtrl.RemoveTextRange(nSelectionStart2 - (nSelectionEnd1 - nSelectionStart1), nSelectionEnd2 - nSelectionStart2);

		int lSelectionCaretPosN1 = m_EditorCtrl.GetSelectionNumberCaret(0);
		m_EditorCtrl.InsertTextAtSelectionNumber(strSelectedText2, lSelectionCaretPosN1);

		int lSelectionCaretPosN2 = m_EditorCtrl.GetSelectionNumberCaret(1);
		m_EditorCtrl.InsertTextAtSelectionNumber(strSelectedText1, lSelectionCaretPosN2);

		m_EditorCtrl.DoCommand(SCI_ADDSELECTION, lSelectionCaretPosN1 + strSelectedText2.GetLength(), lSelectionCaretPosN1);
		m_EditorCtrl.DoCommand(SCI_ADDSELECTION, lSelectionCaretPosN2 + strSelectedText1.GetLength(), lSelectionCaretPosN2);

		m_EditorCtrl.EndUndoTransactions();
	}
	else
	{
		Msg::Show("Editor.Selection.NeedTwo");
	}
}

void CEditorView::OnTerminalRunActiveFile()
{
	if (PathFileExists(m_pDocument->GetPathName()))
	{
		CString strFullCmd = _T("start \"\" \"CMD \" /c \"") + m_pDocument->GetPathName() + _T("\" ^& pause");
		OSUtils::RunSystemCMD(strFullCmd);
	}
}

void CEditorView::OnUpdateTerminalRunActiveFile(CCmdUI * pCmdUI)
{
	pCmdUI->Enable(PathFileExists(m_pDocument->GetPathName()));
}

void CEditorView::OnTerminalRunActiveFileAsAdmin()
{
	if (PathFileExists(m_pDocument->GetPathName()))
	{
		CString strFullCmd = _T("start \"\" \"CMD \" /c \"") + m_pDocument->GetPathName() + _T("\"");
		OSUtils::RunSystemCMD(strFullCmd);
	}
}

void CEditorView::OnUpdateTerminalRunActiveFileAsAdmin(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(PathFileExists(m_pDocument->GetPathName()));
}

void CEditorView::OnTerminalRunSelectedText()
{
	CString strSelectedText = m_EditorCtrl.GetSelectedText();
	strSelectedText.Replace(_T("\r"), _T(""));
	strSelectedText.Replace(_T("\n"), _T(""));
	if (!strSelectedText.IsEmpty())
	{
		OSUtils::CreateWin32Process(strSelectedText);
	}
}

void CEditorView::OnUpdateTerminalRunSelectedText(CCmdUI * pCmdUI)
{
	if (m_EditorCtrl.GetSelectedText().IsEmpty())
	{
		pCmdUI->Enable(FALSE);
	}
	else
	{
		pCmdUI->Enable(TRUE);
	}
}

void CEditorView::PasteInAllFiles(BOOL bAtStart)
{
	// the clipboard text at the start (end) of every open file, this one too; read-only files are skipped.
	// Each file's caret and selection stay where they were; one undo step per file.
	const CString strText = GetClipboardPlainText();
	if (strText.IsEmpty()) return;
	AppUtils::SyncActionAllEditorDocuments([&](CEditorDoc* pDoc)
	{
		CEditorView* pView = pDoc ? pDoc->GetEditorView() : nullptr;
		if (!pView) return;
		CEditorCtrl* pEditor = pView->GetEditorCtrl();
		if (!pEditor || pEditor->IsReadOnlyEditor()) return;
		CT2A utf8(ToEditorLineBreaks(strText, pEditor->GetEOLCString()), CP_UTF8);
		pEditor->DoCommand(SCI_INSERTTEXT, bAtStart ? 0 : pEditor->DoCommand(SCI_GETLENGTH), reinterpret_cast<LPARAM>(utf8.m_psz));
	}, nullptr);
}

void CEditorView::OnUpdatePasteInAllFiles(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(::IsClipboardFormatAvailable(CF_UNICODETEXT));
}
