/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

#include "SearchEngine.h"
#include "SearchFileText.h"
#include <atomic>
#include <map>

class CEditorDoc;
class CEditorCtrl;

#define ID_EDITOR_CTRL_SEARCH 103

// A file Search / Replace in Files did not process, and why.
struct SKIPPED_SEARCH_FILE
{
	CString _strPath;
	CString _strReason;
};

// Base of the folder workers: runs on a worker thread. The UI thread reads the progress and may request a stop;
// nothing else is shared while the thread runs.
class CFolderTextWorker
{
public:
	void SetSearchWhat(const CString& strSearchWhat) { m_strSearchWhat = strSearchWhat; }
	void SetSearchOptions(int nSearchOptions) { m_nSearchOptions = nSearchOptions; }
	void SetIncludeSubFolder(BOOL bIncludeSubFolder) { m_bIncludeSubFolder = bIncludeSubFolder; }
	void SetFileFilter(const CString& strFileFilter) { m_Filter = SearchFileText::FileFilter(strFileFilter); }
	BOOL CheckFileFilter(const CString& strFilePath) const { return m_Filter.MatchFile(strFilePath) ? TRUE : FALSE; }

	void RequestCancel() { m_bCancel = true; }
	bool IsCancelled() const { return m_bCancel; }
	int GetCurrentProgress() const { return m_nProgress; }   // 0..100; below 0 while the files are listed
	CString GetCurrentPath() const;

	std::vector<SKIPPED_SEARCH_FILE> m_listSkippedFiles;

protected:
	// Hidden Scintilla owned by the worker thread (message-only window: no parent window of the UI thread),
	// so that the search runs with exactly the same engine and options as in an editor.
	static std::unique_ptr<CEditorCtrl> CreateHiddenEditor();
	static void SetEditorText(CEditorCtrl* pEditor, const std::string& utf8);
	static std::string GetEditorText(CEditorCtrl* pEditor);
	void SetCurrentPath(const CString& strPath);
	void SetProgress(size_t nDone, size_t nTotal);

	CString m_strSearchWhat;
	int m_nSearchOptions = 0;
	BOOL m_bIncludeSubFolder = TRUE;
	SearchFileText::FileFilter m_Filter;
	std::atomic<bool> m_bCancel{ false };
	std::atomic<int> m_nProgress{ -1 };   // below 0: the files are still being listed
	mutable CCriticalSection m_csPath;
	CString m_strCurrentPath;
};

class CFindTextWorker : public CFolderTextWorker
{
public:
	void SetTargetSearchFolder(const CString& strPath) { m_strTargetSearchPath = strPath; }
	// Text of the open documents (key: SearchFileText::PathKey): searched instead of the file on disk, so that
	// unsaved changes are found. Taken on the UI thread before the worker starts.
	void SetOpenDocumentTexts(std::map<CString, std::string>&& texts) { m_OpenDocumentTexts = std::move(texts); }
	int GetCurrentFindProgress() const { return GetCurrentProgress(); }
	CString GetCurrentSearchPath() const { return GetCurrentPath(); }
	void FindInFolder();
	// one file (Specific Path = a file); runs on the calling thread
	BOOL FindInFile(const CString& strFilePath);

	static BOOL SearchAllInEditor(const CString& strFilePath, CEditorCtrl* pEditor, TEXT_RESULT_SEARCH_REPLACE_DATA& ResultSearchData, const CString& strSearchWhat, unsigned int nSearchOptions);
	static BOOL SearchForwardOnEditor(CEditorCtrl* pEditor, const CString& strSearchWhat, unsigned int nSearchOptions, BOOL bHideMessageBox = FALSE);
	static BOOL SearchBackwardOnEditor(CEditorCtrl* pEditor, const CString& strSearchWhat, unsigned int nSearchOptions, BOOL bHideMessageBox = FALSE);

	// return result data
	TEXT_RESULT_SEARCH_REPLACE_DATA m_ResultSearchData;
private:
	void SearchFile(CEditorCtrl* pEditor, const CString& strFilePath);
	CString m_strTargetSearchPath;
	std::map<CString, std::string> m_OpenDocumentTexts;
};

////////////////////////////////////////////////////////////////////////////////////////////////////////////

class CReplaceTextWorker : public CFolderTextWorker
{
public:
	void SetReplaceFolder(const CString& strFolder) { m_strReplaceFolder = strFolder; }
	void SetReplaceWith(const CString& strReplaceWith) { m_strReplaceWith = strReplaceWith; }
	// Files open in an editor (keys: SearchFileText::PathKey) are not written by the worker: they are listed in
	// m_listOpenDocumentFiles and replaced afterwards in their editor (undoable, saved by the user).
	void SetOpenDocumentKeys(std::set<CString>&& keys) { m_OpenDocumentKeys = std::move(keys); }
	int GetCurrentReplaceProgress() const { return GetCurrentProgress(); }
	CString GetCurrentReplacePath() const { return GetCurrentPath(); }
	void ReplaceInFolder();
	// one file (Specific Path = a file) that is not open; runs on the calling thread
	BOOL ReplaceInFile(const CString& strFilePath);
	void ReportFailedCases();

	static BOOL ReplaceForwardOnEditor(CEditorCtrl* pEditor, const CString& strSearchWhat, const CString& strReplaceWith, unsigned int nSearchOptions, BOOL bHideMessageBox = FALSE);
	static BOOL ReplaceAllInEditor(const CString& strFilePath, CEditorCtrl* pEditor, TEXT_RESULT_SEARCH_REPLACE_DATA& ResultSearchData, const CString& strSearchWhat, const CString& strReplaceWith, unsigned int nSearchOptions);
	static BOOL ReplaceAllInSelection(CEditorCtrl* pEditor, const CString& strSearchWhat, const CString& strReplaceWith, unsigned int nSearchOptions);

	// return result data
	TEXT_RESULT_SEARCH_REPLACE_DATA m_ResultReplaceData;
	// matching open documents, to replace in their editor on the UI thread
	std::vector<CString> m_listOpenDocumentFiles;

private:
	void ReplaceFile(CEditorCtrl* pEditor, const CString& strFilePath);
	CString m_strReplaceFolder;
	CString m_strReplaceWith;
	std::set<CString> m_OpenDocumentKeys;
};

// Open documents, collected on the UI thread before a folder worker starts.
namespace OpenDocuments
{
	// key (SearchFileText::PathKey) -> editor text as UTF-8, including unsaved changes
	std::map<CString, std::string> CollectTexts();
	// key (SearchFileText::PathKey) -> document
	std::map<CString, CDocument*> CollectDocuments();
}
