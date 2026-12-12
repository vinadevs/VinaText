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
// SHARED_HANDLERS can be defined in an ATL project implementing preview, thumbnail
// and search filter handlers and allows sharing of document code with that project.
#ifndef SHARED_HANDLERS
#include "VinaTextApp.h"
#endif

#include <propkey.h>
#include "MainFrm.h"
#include "EditorDoc.h"
#include "EditorView.h"
#include "afxdatarecovery.h"
#include "EditorDatabase.h"
#include "AppUtil.h"
#include "Editor.h"
#include "AppSettings.h"
#include "CodePageMFCDlg.h"
#include "RecentCloseFileManager.h"
#include "FileBrowser.h"
#include "TemporarySettings.h"
#include "FileIO.h"
#include "OSUtil.h"
#include "MarkdownPreview.h"
#include "TextCompare.h"
#include "SessionSnapshot.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

#define SUCCESS_SHELL_EXEC_RET 32

// CEditorDoc

IMPLEMENT_DYNCREATE(CEditorDoc, CBaseDoc)

BEGIN_MESSAGE_MAP(CEditorDoc, CBaseDoc)
	ON_COMMAND(ID_FILE_SAVE_A_COPY_AS, OnFileSaveCopyAs)
	ON_UPDATE_COMMAND_UI(ID_FILE_SAVE_A_COPY_AS, OnUpdateFileSaveCopyAs)
	ON_COMMAND(ID_FILE_SAVE, OnFileSave)
	ON_COMMAND(ID_FILE_SAVE_AS, OnFileSaveAs)
END_MESSAGE_MAP()

// CEditorDoc construction/destruction

CEditorDoc::CEditorDoc()
{
	if (m_pLangDatabase == NULL)
	{
		m_pLangDatabase = std::make_unique<CLanguageDatabase>();
	}
}

CEditorDoc::~CEditorDoc()
{
	ReleaseUntitledNumber();
}

void CEditorDoc::AssignUntitledTitle()
{
	if (m_nUntitledNumber == 0) m_nUntitledNumber = AppSettingMgr.AcquireUntitledNumber();
	// the view can be initialized again after the text changed (restored unsaved changes): the "*" stays
	SetTitle(CAppSettings::UntitledTitle(m_nUntitledNumber) + (IsModified() ? _T("*") : _T("")));
}

void CEditorDoc::SetUntitledNumber(int nNumber)
{
	ReleaseUntitledNumber();
	m_nUntitledNumber = AppSettingMgr.AcquireUntitledNumber(nNumber);
	SetTitle(CAppSettings::UntitledTitle(m_nUntitledNumber) + (IsModified() ? _T("*") : _T("")));
}

void CEditorDoc::ReleaseUntitledNumber()
{
	if (m_nUntitledNumber != 0)
	{
		AppSettingMgr.ReleaseUntitledNumber(m_nUntitledNumber);
		m_nUntitledNumber = 0;
	}
}

void CEditorDoc::SetPathName(LPCTSTR lpszPathName, BOOL bAddToMRU)
{
	// saved to a file (Save As, backup): the untitled number is free again
	if (lpszPathName && *lpszPathName) ReleaseUntitledNumber();
	CBaseDoc::SetPathName(lpszPathName, bAddToMRU);
	MarkdownPreview::OnSourcePathChanged(this);
	TextCompare::OnDocumentPathChanged(this);
}

CLanguageDatabase* CEditorDoc::GetDocLanguageDatabase() const
{
	return m_pLangDatabase.get();
}

BOOL CEditorDoc::OnOpenDocument(LPCTSTR lpszPathName)
{
	// positions are 32-bit in the editor: refuse before a tab is created (nothing half-initialized)
	WIN32_FILE_ATTRIBUTE_DATA attributes;
	if (lpszPathName && ::GetFileAttributesExW(lpszPathName, GetFileExInfoStandard, &attributes))
	{
		const ULONGLONG nSize = (static_cast<ULONGLONG>(attributes.nFileSizeHigh) << 32) | attributes.nFileSizeLow;
		const ULONGLONG MAX_EDITABLE = 2000ull * 1000 * 1000;
		if (nSize > MAX_EDITABLE)
		{
			Msg::Show("File.Open.TooLarge", { { L"file", lpszPathName }, { L"size", AfxCStringFormat(_T("%.1f"), nSize / 1e9) } });
			return FALSE;
		}
	}
	if (!CBaseDoc::OnOpenDocument(lpszPathName))
		return FALSE;
	CEditorView* pView = GetEditorView();
	ASSERT(pView); if (!pView) return FALSE;
	CEditorCtrl* pEditor = pView->GetEditorCtrl();
	if (pEditor)
	{
		// disable modification notifications to editor while OnOpenDocument is being called
		pEditor->SetModEventMask(SC_MOD_NONE);
	}
	return TRUE;
}

namespace
{
	// MFC autosave (restart manager / interval) writes "<autosave folder>\<32 hex digits>.<document file name>".
	// Only that exact target is an autosave: the folder itself (%LOCALAPPDATA%) contains ordinary user files.
	bool IsMfcAutosaveTarget(CDocument* pDoc, const CString& strPath)
	{
		CDataRecoveryHandler* pHandler = AfxGetApp()->GetDataRecoveryHandler();
		if (!pHandler) return false;
		CString strFolder = pHandler->GetAutosavePath();
		strFolder.TrimRight(_T("\\/"));
		const int nSlash = strPath.ReverseFind(_T('\\'));
		if (strFolder.IsEmpty() || nSlash <= 0) return false;
		if (strPath.Left(nSlash).CompareNoCase(strFolder) != 0) return false;
		const CString strName = strPath.Mid(nSlash + 1);
		if (strName.GetLength() < 34 || strName[32] != _T('.')) return false;
		for (int i = 0; i < 32; ++i)
		{
			if (!_istxdigit(strName[i])) return false;
		}
		const CString strDocName = pHandler->GetDocumentListName(pDoc);
		const int n = strDocName.ReverseFind(_T('\\'));
		return strName.Mid(33).CompareNoCase(n >= 0 ? strDocName.Mid(n + 1) : strDocName) == 0;
	}
}

BOOL CEditorDoc::OnSaveDocument(LPCTSTR lpszPathName)
{
	const CString strPath(lpszPathName);
	m_bSaveCancelled = FALSE;
	CEditorView *pEditorView = GetEditorView();
	CEditorCtrl* pEditor = pEditorView ? pEditorView->GetEditorCtrl() : nullptr;
	if (!pEditor) return FALSE;

	if (IsMfcAutosaveTarget(this, strPath))
	{
		// autosave copy: the document keeps its path, save point and encoding
		CString strError;
		DWORD dwError = ERROR_SUCCESS;
		const BOOL bOk = pEditor->WriteDocumentToFile(strPath, strError, dwError);
		if (!bOk) Log::Writef(Log::Level::Error, Log::Component::FileIO, _T("%s - %s"), (LPCTSTR)strPath, (LPCTSTR)strError);
		return bOk;
	}

	// the file changed on disk since it was loaded or saved: ask before replacing the other version
	if (strPath.CompareNoCase(GetPathName()) == 0 && pEditorView->IsFileChangedOnDisk(strPath))
	{
		if (IDYES != Msg::Show("File.Save.OverwriteChanged", { { L"file", strPath } }))
		{
			m_bSaveCancelled = TRUE;
			return FALSE;
		}
	}

	pEditor->SetEditorInitiationState(TRUE);
	if (AppSettingMgr.m_bAutoAddNewLineAtTheEOF)
	{
		if (pEditor->CanAddNewLineAtEOF())
		{
			pEditor->AppendText(pEditor->GetEOLCString(), pEditor->GetEOLCString().GetLength());
		}
	}
	const CString strTitleBefore = GetTitle();
	PreprocessSaveFile(lpszPathName);
	BOOL bRet = pEditorView->SaveFileAndInitilizeEditor(lpszPathName);
	if (bRet)
	{
		SetModifiedFlag(FALSE);
		MarkdownPreview::OnSourceSaved(this);
		SessionSnapshot::Forget(this); // the changes are in the file now
	}
	else
	{
		SetTitle(strTitleBefore); // the document still belongs to its previous file
	}
	return bRet;
}

BOOL CEditorDoc::IsModified()
{
	if (CBaseDoc::IsModified()) return TRUE;
	CEditorView* pView = GetEditorView();
	return pView && pView->GetEditorCtrl() && pView->GetEditorCtrl()->HasPendingEncodingChange();
}

// Writes the document to another file; the document keeps its own file, modified state and encoding.
void CEditorDoc::OnFileSaveCopyAs()
{
	CEditorCtrl* pEditor = GetEditorCtrl();
	if (!pEditor) return;
	CString strTitle = GetTitle();
	strTitle.Replace(_T("*"), _T(""));
	CEditSaveDialog dlg(FALSE, NULL, strTitle.Trim(), OFN_OVERWRITEPROMPT, PathUtils::GetDataBaseFileFilter());
	const CString strFolder = PathFileExists(GetPathName()) ? PathUtils::GetContainerPath(GetPathName()) : CString();
	if (!strFolder.IsEmpty()) dlg.m_ofn.lpstrInitialDir = strFolder;
	dlg.m_ofn.lpstrTitle = _T("Save a Copy As");
	if (dlg.DoModal() != IDOK) return;
	const CString strPath = dlg.GetPathName();
	if (strPath.IsEmpty()) return;
	if (!GetPathName().IsEmpty() && FileIO::IsSameFile(strPath, GetPathName()))
	{
		Msg::Show("File.SaveCopy.SameFile");
		return;
	}
	if (FindOtherDocumentForFile(strPath))
	{
		Msg::Show("File.SaveCopy.OpenElsewhere", { { L"file", strPath } });
		return;
	}
	CString strError;
	DWORD dwError = ERROR_SUCCESS;
	if (pEditor->WriteDocumentToFile(strPath, strError, dwError))
	{
		Log::Writef(Log::Level::Info, Log::Component::FileIO, _T("%s"), (LPCTSTR)strPath);
	}
	else
	{
		Msg::Show("File.SaveCopy.Failed", { { L"file", strPath }, { L"reason", strError } });
	}
}

void CEditorDoc::OnUpdateFileSaveCopyAs(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(GetEditorCtrl() != nullptr);
}

void CEditorDoc::ReportSaveFailure(const CString& strPath)
{
	if (m_bSaveCancelled) return; // the user chose not to save
	CEditorCtrl* pEditor = GetEditorCtrl();
	const DWORD dwError = pEditor ? pEditor->GetLastSaveWinError() : ERROR_SUCCESS;
	if (dwError == ERROR_ACCESS_DENIED || dwError == ERROR_PRIVILEGE_NOT_HELD)
	{
		OSUtils::UseAdministrationHandler();
		return;
	}
	const CString strError = pEditor ? pEditor->GetLastSaveError() : CString();
	Msg::Show("File.Save.Failed", { { L"file", strPath }, { L"reason", strError } });
}

CDocument* CEditorDoc::FindOtherDocumentForFile(const CString& strPath) const
{
	for (CDocument* pDoc : AppUtils::GetAllDocuments())
	{
		if (pDoc == this || pDoc == nullptr || pDoc->GetPathName().IsEmpty()) continue;
		if (FileIO::IsSameFile(pDoc->GetPathName(), strPath)) return pDoc;
	}
	return nullptr;
}

CEditorView* CEditorDoc::GetEditorView() const
{
	POSITION pos = GetFirstViewPosition();
	return dynamic_cast<CEditorView*>(GetNextView(pos));
}

CEditorCtrl* CEditorDoc::GetEditorCtrl() const
{
	return GetEditorView()->GetEditorCtrl();
}

void CEditorDoc::SetSaveDocumentPath(const CString& strSaveDocumentPath)
{
	m_strSaveDocumentPath = strSaveDocumentPath;
}

void CEditorDoc::ReloadPreviewDocument(const CString & strFilePath)
{
	if (PathFileExists(strFilePath))
	{
		AppSettingMgr.SaveRecentEditorCaretInfo(GetPathName()); // save old editor state
		SetPathName(strFilePath);
		TemporarySettings.m_bIsReloadByPreviewMode = TRUE;
		GetEditorView()->UpdatePreviewFileContent();
		TemporarySettings.m_bIsReloadByPreviewMode = FALSE;
	}
}

void CEditorDoc::OnCloseDocument()
{
	CString strPathName = GetPathName();
	TextCompare::OnDocumentClosing(this);      // comparisons keep its last text (and its file, if any)
	SessionSnapshot::Forget(this);            // closed without saving (kept when VinaText itself is closing)
	MarkdownPreview::OnSourceClosing(this);   // its preview keeps the file (or closes with an unsaved document)
	if (AppUtils::GetDocumentTypeCount(DOCUMENT_TYPE::DOC_ALL) == 1 && strPathName.IsEmpty() && !IsModified())
	{
		// the last tab stays open as an empty document: smallest free number
		ReleaseUntitledNumber();
		AssignUntitledTitle();
		return;
	}
	// clean up from mainframe
	CMainFrame* pFrame = DYNAMIC_DOWNCAST(CMainFrame, AfxGetMainWnd());
	ASSERT(pFrame);
	if (pFrame)
	{
		if (pFrame->GetQuickSearchDialog())
		{
			pFrame->CloseQuickSearchDialog();
		}
		if (PathFileExists(strPathName))
		{
			if (!TemporarySettings.m_bIsClosingMainFrame)
			{
				// save recent data
				RecentCloseMDITabManager.PushTab(strPathName);
			}
			AppSettingMgr.SaveRecentEditorCaretInfo(strPathName);
		}
	}
	// this must be called so the reference count of the document is decreased and the memory can be released
	if (GetEditorView()) GetEditorCtrl()->ReleaseDocument();
	// every data get from document must be done before this...
	CDocument::OnCloseDocument();
	AppUtils::CheckLastOpenDocument();
}

void CEditorDoc::OnFileSave()
{
	if (!IsModified())
	{
		AppUtils::UpdateModifiedDocumentTitle(this, FALSE);
		Log::Writef(Log::Level::Info, Log::Component::FileIO, _T("The file has no changes to save."));
		return;
	}
	CString strFileName = GetPathName();
	DoSaveDocument();
}

void CEditorDoc::OnFileSaveAs()
{
	CString strTitle = GetTitle();
	strTitle.Replace(_T("*"), _T(""));

	// Default File Filter
	CString strDefaultFilter = PathUtils::GetDataBaseFileFilter();

	if (m_strSaveDocumentPath.IsEmpty())
	{
		if (AppSettingMgr.m_bUseInitialFilePickerPath)
		{
			m_strSaveDocumentPath = AppSettingMgr.m_strInitialFilePickerPath;
		}
		else if (PathFileExists(GetPathName()))
		{
			CString strFolderParent = PathUtils::GetContainerPath(GetPathName());
			if (PathFileExists(strFolderParent))
			{
				m_strSaveDocumentPath = strFolderParent;
			}
		}
	}

	// Create a file save as dialog
	CEditSaveDialog fdSaveAs(FALSE, NULL, strTitle.Trim(), OFN_OVERWRITEPROMPT, strDefaultFilter);

	// Set current directory for file save as dialog
	fdSaveAs.m_ofn.lpstrInitialDir = m_strSaveDocumentPath;

	// Open dialog
	if (fdSaveAs.DoModal() == IDOK)
	{
		// Get file name
		CString strFileName = fdSaveAs.GetPathName();
		if (strFileName.IsEmpty()) return;

		// the destination is open in another tab: close that tab first (it asks to save its own changes)
		if (CDocument* pOther = FindOtherDocumentForFile(strFileName))
		{
			if (IDYES != Msg::Show("File.SaveAs.ReplaceOpen", { { L"file", strFileName } }))
			{
				m_strSaveDocumentPath.Empty();
				return;
			}
			AppUtils::CloseMDIDocument(pOther);
			if (FindOtherDocumentForFile(strFileName))
			{
				m_strSaveDocumentPath.Empty(); // the other tab was kept open (Cancel)
				return;
			}
		}

		// Save document
		if (OnSaveDocument(strFileName))
		{
			if (PathFileExists(strFileName))
			{
				// Set new file name
				SetPathName(strFileName);
			}
		}
		else
		{
			ReportSaveFailure(strFileName);
		}
	}
	m_strSaveDocumentPath.Empty();
}

void CEditorDoc::OnFileSaveAll()
{
	AppUtils::SaveAllModifiedDocuments();
}

void CEditorDoc::OnUpdateFileOSaveUTFASCII(CCmdUI * pCmdUI)
{
	pCmdUI->Enable(GetEditorCtrl()->IsReadOnlyEditor());
}

void CEditorDoc::OnUpdateFileSaveUTF8(CCmdUI * pCmdUI)
{
	pCmdUI->Enable(GetEditorCtrl()->IsReadOnlyEditor());
}

void CEditorDoc::OnUpdateFileOSaveUTF16LE(CCmdUI * pCmdUI)
{
	pCmdUI->Enable(GetEditorCtrl()->IsReadOnlyEditor());
}

void CEditorDoc::OnUpdateFileSaveUTF16BE(CCmdUI * pCmdUI)
{
	pCmdUI->Enable(GetEditorCtrl()->IsReadOnlyEditor());
}

void CEditorDoc::OnUpdateFileSaveUTF32LE(CCmdUI * pCmdUI)
{
	pCmdUI->Enable(GetEditorCtrl()->IsReadOnlyEditor());
}

void CEditorDoc::OnUpdateFileSaveUTF32BE(CCmdUI * pCmdUI)
{
	pCmdUI->Enable(GetEditorCtrl()->IsReadOnlyEditor());
}

void CEditorDoc::DoSaveDocument()
{
	CString strFileName = GetPathName();
	CEditorView* pView = GetEditorView();
	// a file deleted on disk but kept open is created again at its path
	if (PathFileExists(strFileName) || (!strFileName.IsEmpty() && pView && pView->m_bFileMissingKept))
	{
		// Save document
		if (!OnSaveDocument(strFileName))
		{
			ReportSaveFailure(strFileName);
		}
	}
	else
	{
		// Call file save as function
		OnFileSaveAs();
	}
}

// CEditorDoc diagnostics
#ifdef _DEBUG
void CEditorDoc::AssertValid() const
{
	CBaseDoc::AssertValid();
}

void CEditorDoc::Dump(CDumpContext& dc) const
{
	CBaseDoc::Dump(dc);
}
#endif //_DEBUG