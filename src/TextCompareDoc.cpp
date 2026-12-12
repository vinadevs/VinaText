/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "TextCompareDoc.h"
#include "TextCompareView.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

const CTextCompareDoc::Pending* CTextCompareDoc::s_pPending = nullptr;

IMPLEMENT_DYNCREATE(CTextCompareDoc, CBaseDoc)

BEGIN_MESSAGE_MAP(CTextCompareDoc, CBaseDoc)
END_MESSAGE_MAP()

BOOL CTextCompareDoc::OnNewDocument()
{
	if (!CBaseDoc::OnNewDocument()) return FALSE;
	if (s_pPending)
	{
		m_original = s_pPending->original;
		m_modified = s_pPending->modified;
		m_options = s_pPending->options;
	}
	UpdateTitle();
	return TRUE;
}

void CTextCompareDoc::SetTitle(LPCTSTR lpszTitle)
{
	// the framework names new documents "Untitled": a comparison is always named after its sources
	if (m_bSettingTitle || (m_original.strPath.IsEmpty() && m_original.strTitle.IsEmpty()))
	{
		CBaseDoc::SetTitle(lpszTitle);
		return;
	}
	UpdateTitle();
}

void CTextCompareDoc::UpdateTitle()
{
	if (m_original.strPath.IsEmpty() && m_original.strTitle.IsEmpty()) return;
	CString a = m_original.DisplayName(), b = m_modified.DisplayName();
	if (a.CompareNoCase(b) == 0)
	{
		// the same name on both sides: the labels tell them apart ("main.cpp (saved) <-> main.cpp")
		if (!m_original.strLabel.IsEmpty()) a += _T(" ") + m_original.strLabel;
		if (!m_modified.strLabel.IsEmpty()) b += _T(" ") + m_modified.strLabel;
	}
	m_bSettingTitle = true;
	CBaseDoc::SetTitle(a + _T(" \x2194 ") + b);
	m_bSettingTitle = false;
}

void CTextCompareDoc::Swap()
{
	std::swap(m_original, m_modified);
	UpdateTitle();
}

CTextCompareView* CTextCompareDoc::GetCompareView() const
{
	POSITION pos = GetFirstViewPosition();
	return pos ? dynamic_cast<CTextCompareView*>(GetNextView(pos)) : nullptr;
}

#ifdef _DEBUG
void CTextCompareDoc::AssertValid() const { CBaseDoc::AssertValid(); }
void CTextCompareDoc::Dump(CDumpContext& dc) const { CBaseDoc::Dump(dc); }
#endif
