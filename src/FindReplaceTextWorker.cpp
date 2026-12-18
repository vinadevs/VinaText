/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "Messages.h"
#include "Log.h"
#include "FindReplaceTextWorker.h"
#include "AppUtil.h"
#include "PathUtil.h"
#include "OSUtil.h"
#include "EditorDoc.h"
#include "Editor.h"

BOOL CFindTextWorker::SearchForwardOnEditor(CEditorCtrl* pEditor, const CString& strSearchWhat, unsigned int nSearchOptions, BOOL bHideMessageBox)
{
	pEditor->SetSearchflags(nSearchOptions);
	if (!pEditor->SearchForward(strSearchWhat))
	{
		int nVisualLine = pEditor->GetFirstVisibleLine();
		int nCurPos = pEditor->GetCurrentPosition();
		pEditor->GotoPosition(0);
		if (!pEditor->SearchForward(strSearchWhat))
		{
			pEditor->SetFirstVisibleLine(nVisualLine);
			pEditor->GotoPosition(nCurPos);
			if (!bHideMessageBox)
			{
				Msg::Show("Search.NoResults", { { L"text", strSearchWhat } });
				return FALSE;
			}
		}
	}
	return TRUE;
}

BOOL CFindTextWorker::SearchBackwardOnEditor(CEditorCtrl* pEditor, const CString& strSearchWhat, unsigned int nSearchOptions, BOOL bHideMessageBox)
{
	pEditor->SetSearchflags(nSearchOptions);
	if (!pEditor->SearchBackward(strSearchWhat))
	{
		int nVisualLine = pEditor->GetFirstVisibleLine();
		int nCurPos = pEditor->GetCurrentPosition();
		int nLines = pEditor->GetLineCount();
		int nLineEndPos = pEditor->GetLineEndPosition(nLines);
		pEditor->GotoPosition(nLineEndPos);
		if (!pEditor->SearchBackward(strSearchWhat))
		{
			pEditor->SetFirstVisibleLine(nVisualLine);
			pEditor->GotoPosition(nCurPos);
			if (!bHideMessageBox)
			{
				Msg::Show("Search.NoResults", { { L"text", strSearchWhat } });
				return FALSE;
			}
		}
	}
	return TRUE;
}

// ---------------------------------------------------------------------------------------------------------
// shared by the folder workers

CString CFolderTextWorker::GetCurrentPath() const
{
	CSingleLock lock(&m_csPath, TRUE);
	return CString(m_strCurrentPath.GetString()); // deep copy: never share the buffer across threads
}

void CFolderTextWorker::SetCurrentPath(const CString& strPath)
{
	CSingleLock lock(&m_csPath, TRUE);
	m_strCurrentPath = CString(strPath.GetString());
}

void CFolderTextWorker::SetProgress(size_t nDone, size_t nTotal)
{
	m_nProgress = nTotal == 0 ? 100 : static_cast<int>((std::min<size_t>)(100, nDone * 100 / nTotal));
}

std::unique_ptr<CEditorCtrl> CFolderTextWorker::CreateHiddenEditor()
{
	std::unique_ptr<CEditorCtrl> pEditor = std::make_unique<CEditorCtrl>();
	CRect rectEditor;
	rectEditor.SetRectEmpty();
	if (!pEditor->Create(_T("Search Editor"), WS_CHILD, rectEditor, CWnd::FromHandle(HWND_MESSAGE), ID_EDITOR_CTRL_SEARCH)
		|| !::IsWindow(pEditor->GetSafeHwnd()))
	{
		return nullptr;
	}
	pEditor->DoCommand(SCI_SETCODEPAGE, SC_CP_UTF8);
	pEditor->DoCommand(SCI_SETUNDOCOLLECTION, 0);
	// nobody sees this editor: without scroll bars and change notifications a new file costs a fraction of the time
	pEditor->DoCommand(SCI_SETMODEVENTMASK, SC_MOD_NONE);
	pEditor->DoCommand(SCI_SETCOMMANDEVENTS, 0);
	pEditor->DoCommand(SCI_SETVSCROLLBAR, 0);
	pEditor->DoCommand(SCI_SETHSCROLLBAR, 0);
	return pEditor;
}

void CFolderTextWorker::SetEditorText(CEditorCtrl* pEditor, const std::string& utf8)
{
	pEditor->DoCommand(SCI_CLEARALL);
	if (!utf8.empty()) pEditor->DoCommand(SCI_APPENDTEXT, utf8.size(), reinterpret_cast<LPARAM>(utf8.data()));
}

std::string CFolderTextWorker::GetEditorText(CEditorCtrl* pEditor)
{
	const size_t nLength = static_cast<size_t>(pEditor->DoCommand(SCI_GETLENGTH));
	const char* pText = reinterpret_cast<const char*>(pEditor->DoCommand(SCI_GETCHARACTERPOINTER));
	return (pText && nLength) ? std::string(pText, nLength) : std::string();
}

// ---------------------------------------------------------------------------------------------------------
// Search in Files

BOOL CFindTextWorker::SearchAllInEditor(const CString& strFilePath,
	CEditorCtrl* pEditor,
	TEXT_RESULT_SEARCH_REPLACE_DATA& ResultSearchData,
	const CString& strSearchWhat,
	unsigned int nSearchOptions)
{
	unsigned int uiMatchedWords = 0;
	int startRange = 0;
	const int endRange = pEditor->GetTextLength();
	int nSearchedLine = -1;
	pEditor->DoCommand(SCI_SETSEARCHFLAGS, nSearchOptions);
	while (startRange <= endRange)
	{
		const int targetStart = pEditor->SearchTextInRange(strSearchWhat, startRange, endRange);
		if (targetStart < 0) break; // -1: no more matches, -2: invalid regular expression
		const int targetEnd = static_cast<int>(pEditor->DoCommand(SCI_GETTARGETEND));
		if (targetEnd > endRange) break;
		if (targetEnd == targetStart)
		{
			// zero-length match (regex ^, $, x*): nothing to show, go on one character later
			if (targetStart >= endRange) break;
			startRange = static_cast<int>(pEditor->DoCommand(SCI_POSITIONAFTER, targetStart));
			continue;
		}
		uiMatchedWords++;
		const int nCurSearchLine = pEditor->GetLineFromPosition(targetStart) + 1;
		if (nSearchedLine != nCurSearchLine)
		{
			nSearchedLine = nCurSearchLine;
			SEARCH_DATA_LINE dataLine;
			dataLine._nLineNumber = nCurSearchLine;
			dataLine._nColumnNumber = pEditor->GetColumnAtPosition(targetStart);
			dataLine._nPositionNumber = targetStart;
			CString strTextLine;
			pEditor->GetTextFromLine(nCurSearchLine, strTextLine);
			dataLine._strLine = strTextLine;
			dataLine._strTargetFile = strFilePath;
			ResultSearchData._vecSearchDataLine.push_back(dataLine);
		}
		startRange = targetEnd;
	}
	ResultSearchData._nMatchedWords += uiMatchedWords;
	ResultSearchData._nLineCounts += pEditor->GetLineCount();
	ResultSearchData._nSearchOptions = nSearchOptions;
	return uiMatchedWords > 0 ? TRUE : FALSE;
}

void CFindTextWorker::SearchFile(CEditorCtrl* pEditor, const CString& strFilePath)
{
	m_ResultSearchData._nTotalSearchFile++;
	SetCurrentPath(strFilePath);
	const auto itOpen = m_OpenDocumentTexts.find(SearchFileText::PathKey(strFilePath));
	if (itOpen != m_OpenDocumentTexts.end())
	{
		SetEditorText(pEditor, itOpen->second); // the editor content, with its unsaved changes
	}
	else
	{
		SearchFileText::FileText file;
		const auto status = SearchFileText::Load(strFilePath, file, SearchFileText::DEFAULT_MAX_FILE_BYTES, true);
		if (status != SearchFileText::LoadStatus::Ok)
		{
			if (status != SearchFileText::LoadStatus::Binary) // binary files are skipped silently, like other editors
			{
				m_listSkippedFiles.push_back({ strFilePath, SearchFileText::Describe(status) + (file.strDetectedCharset.IsEmpty() ? CString() : Loc::F("search.detected", L" (detected: {1})", file.strDetectedCharset)) });
			}
			return;
		}
		SetEditorText(pEditor, file.utf8);
	}
	m_ResultSearchData._vecSearchDataLine.reserve(m_ResultSearchData._vecSearchDataLine.size() + 16);
	if (SearchAllInEditor(strFilePath, pEditor, m_ResultSearchData, m_strSearchWhat, m_nSearchOptions))
	{
		m_ResultSearchData._nMatchedFiles++;
	}
}

void CFindTextWorker::FindInFolder()
{
	std::unique_ptr<CEditorCtrl> pEditor = CreateHiddenEditor();
	if (!pEditor) return;
	std::vector<CString> files;
	SearchFileText::EnumerateFiles(m_strTargetSearchPath, m_bIncludeSubFolder != FALSE, m_Filter, m_bCancel, files);
	SetProgress(0, files.size());
	for (size_t i = 0; i < files.size() && !m_bCancel; ++i)
	{
		SearchFile(pEditor.get(), files[i]);
		SetProgress(i + 1, files.size());
	}
}

BOOL CFindTextWorker::FindInFile(const CString& strFilePath)
{
	if (!CheckFileFilter(strFilePath)) return FALSE;
	std::unique_ptr<CEditorCtrl> pEditor = CreateHiddenEditor();
	if (!pEditor) return FALSE;
	const unsigned int nMatchedBefore = m_ResultSearchData._nMatchedFiles;
	SearchFile(pEditor.get(), strFilePath);
	return m_ResultSearchData._nMatchedFiles > nMatchedBefore ? TRUE : FALSE;
}

////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Replace in Files

BOOL CReplaceTextWorker::ReplaceForwardOnEditor(CEditorCtrl* pEditor, const CString& strSearchWhat, const CString& strReplaceWith, unsigned int nSearchOptions, BOOL bHideMessageBox)
{
	pEditor->SetSearchflags(nSearchOptions);
	if (pEditor->ReplaceNext(strSearchWhat, strReplaceWith) == -1)
	{
		if (!bHideMessageBox)
		{
			Msg::Show("Search.NoResults", { { L"text", strSearchWhat } });
			return FALSE;
		}
	}
	return TRUE;
}

BOOL CReplaceTextWorker::ReplaceAllInEditor(const CString& strFilePath, CEditorCtrl* pEditor, TEXT_RESULT_SEARCH_REPLACE_DATA& ResultSearchData, const CString& strSearchWhat, const CString& strReplaceWith, unsigned int nSearchOptions)
{
	pEditor->SetSearchflags(nSearchOptions);
	ResultSearchData._nSearchOptions = nSearchOptions;
	pEditor->BeginUndoTransactions();
	BOOL bMatchedFile = pEditor->ReplaceAll(strFilePath, strSearchWhat, strReplaceWith, ResultSearchData);
	pEditor->EndUndoTransactions();
	return bMatchedFile;
}

BOOL CReplaceTextWorker::ReplaceAllInSelection(CEditorCtrl* pEditor, const CString& strSearchWhat, const CString& strReplaceWith, unsigned int nSearchOptions)
{
	pEditor->SetSearchflags(nSearchOptions);
	pEditor->BeginUndoTransactions();
	BOOL bMatchedFile = pEditor->ReplaceAllInSelection(strSearchWhat, strReplaceWith);
	pEditor->EndUndoTransactions();
	return bMatchedFile;
}


void CReplaceTextWorker::ReplaceFile(CEditorCtrl* pEditor, const CString& strFilePath)
{
	m_ResultReplaceData._nTotalSearchFile++;
	SetCurrentPath(strFilePath);
	if (m_OpenDocumentKeys.count(SearchFileText::PathKey(strFilePath)))
	{
		m_listOpenDocumentFiles.push_back(strFilePath); // replaced in its editor by the UI thread
		return;
	}
	if (PathUtils::IsFileReadOnly(strFilePath))
	{
		m_listSkippedFiles.push_back({ strFilePath, SearchFileText::Describe(SearchFileText::SaveStatus::ReadOnly) });
		return;
	}
	SearchFileText::FileText file;
	const auto loadStatus = SearchFileText::Load(strFilePath, file);
	if (loadStatus != SearchFileText::LoadStatus::Ok)
	{
		if (loadStatus != SearchFileText::LoadStatus::Binary) // never write binary files; skipped silently
		{
			m_listSkippedFiles.push_back({ strFilePath, SearchFileText::Describe(loadStatus) + (file.strDetectedCharset.IsEmpty() ? CString() : Loc::F("search.detected", L" (detected: {1})", file.strDetectedCharset)) });
		}
		return;
	}
	SetEditorText(pEditor, file.utf8);
	TEXT_RESULT_SEARCH_REPLACE_DATA fileResult; // kept only when the file is written
	if (!ReplaceAllInEditor(strFilePath, pEditor, fileResult, m_strSearchWhat, m_strReplaceWith, m_nSearchOptions)) return;
	const auto saveStatus = SearchFileText::Save(strFilePath, file, GetEditorText(pEditor));
	if (saveStatus != SearchFileText::SaveStatus::Ok)
	{
		m_listSkippedFiles.push_back({ strFilePath, SearchFileText::Describe(saveStatus) });
		return;
	}
	m_ResultReplaceData._nMatchedFiles++;
	m_ResultReplaceData._nMatchedWords += fileResult._nMatchedWords;
	m_ResultReplaceData._nLineCounts += fileResult._nLineCounts;
	m_ResultReplaceData._nSearchOptions = fileResult._nSearchOptions;
	m_ResultReplaceData._vecSearchDataLine.insert(m_ResultReplaceData._vecSearchDataLine.end(),
		fileResult._vecSearchDataLine.begin(), fileResult._vecSearchDataLine.end());
}

void CReplaceTextWorker::ReplaceInFolder()
{
	std::unique_ptr<CEditorCtrl> pEditor = CreateHiddenEditor();
	if (!pEditor) return;
	std::vector<CString> files;
	SearchFileText::EnumerateFiles(m_strReplaceFolder, m_bIncludeSubFolder != FALSE, m_Filter, m_bCancel, files);
	SetProgress(0, files.size());
	for (size_t i = 0; i < files.size() && !m_bCancel; ++i)
	{
		ReplaceFile(pEditor.get(), files[i]);
		SetProgress(i + 1, files.size());
	}
}

BOOL CReplaceTextWorker::ReplaceInFile(const CString& strFilePath)
{
	if (!CheckFileFilter(strFilePath)) return FALSE;
	std::unique_ptr<CEditorCtrl> pEditor = CreateHiddenEditor();
	if (!pEditor) return FALSE;
	const unsigned int nMatchedBefore = m_ResultReplaceData._nMatchedFiles;
	ReplaceFile(pEditor.get(), strFilePath);
	return m_ResultReplaceData._nMatchedFiles > nMatchedBefore ? TRUE : FALSE;
}

void CReplaceTextWorker::ReportFailedCases()
{
	if (m_listSkippedFiles.empty()) return;
	CString strLog;
	for (auto const& skipped : m_listSkippedFiles)
	{
		strLog += skipped._strPath + _T(" - ") + skipped._strReason + EDITOR_NEW_LINE_LF;
	}
	Log::Write(Log::Level::Info, Log::Component::Search, _T("Files not changed by Replace:"));
	Log::Write(Log::Level::Info, Log::Component::Search, strLog);
	Msg::Show("Replace.InFiles.Skipped", { { L"count", static_cast<int>(m_listSkippedFiles.size()) } });
}

////////////////////////////////////////////////////////////////////////////////////////////////////////////

namespace OpenDocuments
{
	std::map<CString, std::string> CollectTexts()
	{
		std::map<CString, std::string> texts;
		for (CDocument* pDoc : AppUtils::GetAllDocuments())
		{
			auto pEditorDoc = dynamic_cast<CEditorDoc*>(pDoc);
			if (!pEditorDoc || pEditorDoc->GetPathName().IsEmpty() || !pEditorDoc->GetEditorCtrl()) continue;
			CEditorCtrl* pEditor = pEditorDoc->GetEditorCtrl();
			const size_t nLength = static_cast<size_t>(pEditor->DoCommand(SCI_GETLENGTH));
			const char* pText = reinterpret_cast<const char*>(pEditor->DoCommand(SCI_GETCHARACTERPOINTER));
			texts[SearchFileText::PathKey(pEditorDoc->GetPathName())] = (pText && nLength) ? std::string(pText, nLength) : std::string();
		}
		return texts;
	}

	std::map<CString, CDocument*> CollectDocuments()
	{
		std::map<CString, CDocument*> docs;
		for (CDocument* pDoc : AppUtils::GetAllDocuments())
		{
			auto pEditorDoc = dynamic_cast<CEditorDoc*>(pDoc);
			if (!pEditorDoc || pEditorDoc->GetPathName().IsEmpty()) continue;
			docs[SearchFileText::PathKey(pEditorDoc->GetPathName())] = pDoc;
		}
		return docs;
	}
}
