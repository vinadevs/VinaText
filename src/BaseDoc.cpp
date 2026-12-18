/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "Messages.h"
#include "BaseDoc.h"
#include "AppUtil.h"
#include "MainFrm.h"
#include "RecentCloseFileManager.h"
#include "TemporarySettings.h"
#include "VirtualFile.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

// CBaseDoc

IMPLEMENT_DYNCREATE(CBaseDoc, CDocument)

BEGIN_MESSAGE_MAP(CBaseDoc, CDocument)
END_MESSAGE_MAP()

// CBaseDoc construction/destruction

CBaseDoc::CBaseDoc() {}

CBaseDoc::~CBaseDoc() {}

BOOL CBaseDoc::OnOpenDocument(LPCTSTR lpszPathName)
{
	TemporarySettings.m_bIsReloadByPreviewMode = FALSE;
	// CDocument::OnOpenDocument only opens the file (shareDenyWrite) for an empty Serialize: that fails for a file
	// another program keeps open for writing (a log file). The views read the file themselves with full sharing,
	// so here it is only checked that the file can be read; a file that cannot is reported by the framework as before.
	if (VirtualFile::Is(lpszPathName))
	{
		if (!VirtualFile::Find(lpszPathName)) return FALSE;
		DeleteContents();
		SetModifiedFlag(FALSE);
		return TRUE;
	}
	if (lpszPathName)
	{
		HANDLE hFile = ::CreateFile(lpszPathName, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
			OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (hFile != INVALID_HANDLE_VALUE)
		{
			::CloseHandle(hFile);
			DeleteContents();
			SetModifiedFlag(FALSE);
			return TRUE;
		}
	}
	return CDocument::OnOpenDocument(lpszPathName);
}

void CBaseDoc::OnCloseDocument() // not for CEditorDoc 
{
	// save recent data
	CString strPathName = GetPathName();
	if (PathFileExists(strPathName))
	{
		RecentCloseMDITabManager.PushTab(strPathName);
	}

	// every data get from document must be done before this...
	CDocument::OnCloseDocument();
	AppUtils::CheckLastOpenDocument();
}

BOOL CBaseDoc::OnNewDocument()
{
	if (!CDocument::OnNewDocument()) return FALSE;
	return TRUE;
}

// an archive entry: no full path is made of it, nothing is added to the recent files, and the title says where it is from
void CBaseDoc::SetPathName(LPCTSTR lpszPathName, BOOL bAddToMRU)
{
	if (VirtualFile::Is(lpszPathName))
	{
		m_virtual = VirtualFile::Find(lpszPathName);
		m_strPathName = lpszPathName;
		m_bEmbedded = FALSE;
		SetTitle(CString(m_virtual ? m_virtual->name.c_str() : ::PathFindFileName(lpszPathName)) + _T(" [Archive]"));
		return;
	}
	m_virtual.reset();
	CDocument::SetPathName(lpszPathName, bAddToMRU);
}

// the last line of defence: whatever command gets here, an archive entry is never saved
BOOL CBaseDoc::DoSave(LPCTSTR lpszPathName, BOOL bReplace)
{
	return IsVirtual() ? FALSE : CDocument::DoSave(lpszPathName, bReplace);
}

BOOL CBaseDoc::DoFileSave()
{
	return IsVirtual() ? FALSE : CDocument::DoFileSave();
}

BOOL CBaseDoc::OnSaveDocument(LPCTSTR lpszPathName)
{
	return IsVirtual() || VirtualFile::Is(lpszPathName) ? FALSE : CDocument::OnSaveDocument(lpszPathName);
}

void CBaseDoc::SetModifiedFlag(BOOL bModified)
{
	CDocument::SetModifiedFlag(bModified && !IsVirtual());
}

// the recovery of MFC would write the names of archive entries to the registry and try to open them after a crash
void CBaseDoc::OnDocumentEvent(DocumentEvent deEvent)
{
	if (!IsVirtual() && !VirtualFile::Is(m_strPathName)) CDocument::OnDocumentEvent(deEvent);
}

BOOL CBaseDoc::IsPreviewMode() const
{
	return m_bIsPreviewMode;
}

void CBaseDoc::SetPreviewMode(BOOL bFlag)
{
	m_bIsPreviewMode = bFlag;
}

void CBaseDoc::PreprocessSaveFile(LPCTSTR lpszPathName)
{
	CString strFilePath(lpszPathName);
	if (strFilePath.IsEmpty()) return;
	int nPos = strFilePath.ReverseFind('\\');
	if (nPos == -1) return;
	CString strFileTitle = strFilePath.Mid(nPos + 1);
	SetTitle(strFileTitle.GetBuffer());
	strFileTitle.ReleaseBuffer();
	TemporarySettings.m_bIsSaveDocument = TRUE;
}

// CBaseDoc diagnostics

#ifdef _DEBUG
void CBaseDoc::AssertValid() const
{
	CDocument::AssertValid();
}

void CBaseDoc::Dump(CDumpContext& dc) const
{
	CDocument::Dump(dc);
}
#endif //_DEBUG