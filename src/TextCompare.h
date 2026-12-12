/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// Text Compare: read-only comparison tabs ("main.cpp <-> main_new.cpp").
// A comparison works on snapshots: the text of each side copied when it was made (or refreshed). It never writes a
// file, never changes a document and never saves. Sources are files on disk or open text documents (their text in
// memory, unsaved changes included).

#include "TextDiff.h"

class CEditorDoc;
class CTextCompareDoc;

namespace TextCompare
{
	// where a side comes from
	struct Source
	{
		enum class Kind { File, Document };
		Kind kind = Kind::File;
		CString strPath;              // file (File), or the file of the document (empty for an unsaved document)
		CString strTitle;             // tab title of a document
		CString strLabel;             // suffix shown after the name: "(saved)", "(unsaved changes)"
		CEditorDoc* pDoc = nullptr;   // Document: the open document, nullptr once it is closed
		bool bSavedVersion = false;   // File side of Compare with Saved Version

		CString DisplayName() const;  // file name, or the document title
		CString Identity() const;     // to find a comparison of the same two sources
		bool IsOpenDocument() const { return kind == Kind::Document && pDoc != nullptr; }
	};

	// a side as compared: the text and what it was read from
	struct Snapshot
	{
		std::shared_ptr<const TextDiff::Text> text;
		CString strEncoding;          // "UTF-8", "UTF-16 LE BOM", "Windows-1252"...
		CString strLexer;             // language of the syntax highlighting
		bool bUserLexer = false;      // the language was chosen by the user (document)
		ULONGLONG nFileSize = 0;      // file when read (change detection)
		FILETIME ftWrite = {};
		bool bFileStamp = false;
		unsigned nDocVersion = 0;     // document modification counter when copied
		CString strError;             // could not be read: why
	};

	// comparison options of the settings (Settings > Text Compare)
	TextDiff::Options DefaultOptions();
	TextDiff::Limits CurrentLimits();
	TextDiff::Algorithm CurrentAlgorithm();
	TextDiff::InlineMode CurrentInlineMode();
	ULONGLONG MaxFileBytes();

	// entry points (menus, File Explorer, tab menu); they show what went wrong
	void ShowCompareDialog(CEditorDoc* pFirst = nullptr, CEditorDoc* pSecond = nullptr);
	CTextCompareDoc* CompareFiles(const CString& strOriginal, const CString& strModified);
	CTextCompareDoc* CompareSources(const Source& original, const Source& modified, const TextDiff::Options* pOptions = nullptr);
	CTextCompareDoc* CompareWithSavedVersion(CEditorDoc* pDoc);
	void CompareWithFile(CEditorDoc* pDoc);       // asks for the other file
	bool CanCompareWithSaved(CEditorDoc* pDoc);
	Source FromDocument(CEditorDoc* pDoc);
	Source FromFile(const CString& strPath);

	// "Select for Compare", then "Compare with Selected"
	void SelectForCompare(const Source& source);
	bool HasSelection();
	CString SelectionName();
	bool IsSelected(const Source& source);
	void CompareWithSelected(const Source& source);

	// checks a file before comparing it (exists, readable, text, size); empty when fine
	CString CheckFile(const CString& strPath);

	// snapshot of an open document: its text now (unsaved changes included)
	Snapshot TakeDocumentSnapshot(CEditorDoc* pDoc);
	unsigned DocumentVersion(CEditorDoc* pDoc);

	// notifications from the editor documents
	void OnDocumentModified(CEditorDoc* pDoc);
	void OnDocumentClosing(CEditorDoc* pDoc);
	void OnDocumentPathChanged(CEditorDoc* pDoc);
	void OnSettingsChanged();
	bool IsAliveEditorDocument(CEditorDoc* pDoc);
	std::vector<CEditorDoc*> OpenTextDocuments();
	std::vector<CTextCompareDoc*> AllComparisons();

	// Copy: the clipboard, or the test file that stands in for it (tests never touch the clipboard)
	void CopyToClipboard(HWND hOwner, const CString& strText);
	void SetTestClipboardFile(const CString& strPath);

	// tests: one command line ("compare<TAB>a<TAB>b", "state", "exec<TAB>id", ...), the answer as text
	CString TestCommand(const CString& strLine);

	constexpr UINT WM_COMPARE_DONE = WM_APP + 0x340;
	constexpr UINT WM_COMPARE_READONLY = WM_APP + 0x341;   // an attempt to edit a pane: wParam = the pane
}
