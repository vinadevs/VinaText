/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "MarkdownDoc.h"
#include "MarkdownView.h"
#include "EditorDoc.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

CEditorDoc* CMarkdownDoc::s_pPendingSource = nullptr;

IMPLEMENT_DYNCREATE(CMarkdownDoc, CBaseDoc)

BEGIN_MESSAGE_MAP(CMarkdownDoc, CBaseDoc)
END_MESSAGE_MAP()

BOOL CMarkdownDoc::OnNewDocument()
{
	if (!CBaseDoc::OnNewDocument()) return FALSE;
	if (s_pPendingSource) AttachSource(s_pPendingSource);
	return TRUE;
}

void CMarkdownDoc::SetTitle(LPCTSTR lpszTitle)
{
	// the framework gives new documents "Untitled": a preview is always named after its source
	if (m_bSettingTitle || (m_pSource == nullptr && m_strSourceTitle.IsEmpty() && m_strSourcePath.IsEmpty()))
	{
		CBaseDoc::SetTitle(lpszTitle);
		return;
	}
	m_bSettingTitle = true;
	CBaseDoc::SetTitle(Loc::F("markdown.preview", L"{1} \x2014 Preview", GetSourceName()));
	m_bSettingTitle = false;
}

CString CMarkdownDoc::GetSourceName() const
{
	if (!m_strSourcePath.IsEmpty()) return ::PathFindFileName(m_strSourcePath);
	CString strTitle = m_strSourceTitle;
	strTitle.TrimRight(_T(" *"));
	strTitle.Trim();
	return strTitle.IsEmpty() ? CString(_T("Markdown")) : strTitle;
}

CString CMarkdownDoc::GetSourceFolder() const
{
	if (m_strSourcePath.IsEmpty()) return CString();
	CString strFolder = m_strSourcePath;
	::PathRemoveFileSpec(strFolder.GetBuffer());
	strFolder.ReleaseBuffer();
	return strFolder;
}

void CMarkdownDoc::AttachSource(CEditorDoc* pSource)
{
	m_pSource = pSource;
	UpdateFromSource();
}

void CMarkdownDoc::DetachSource()
{
	m_pSource = nullptr;
}

void CMarkdownDoc::UpdateFromSource()
{
	if (!m_pSource) return;
	m_strSourcePath = m_pSource->GetPathName();
	m_strSourceTitle = m_pSource->GetTitle();
	SetTitle(nullptr);
}

CMarkdownView* CMarkdownDoc::GetPreviewView() const
{
	POSITION pos = GetFirstViewPosition();
	return pos ? dynamic_cast<CMarkdownView*>(GetNextView(pos)) : nullptr;
}

#ifdef _DEBUG
void CMarkdownDoc::AssertValid() const { CBaseDoc::AssertValid(); }
void CMarkdownDoc::Dump(CDumpContext& dc) const { CBaseDoc::Dump(dc); }
#endif
