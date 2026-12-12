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