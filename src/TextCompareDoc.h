/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

#include "BaseDoc.h"
#include "TextCompare.h"

class CTextCompareView;

// A comparison tab ("main.cpp <-> main_new.cpp"). It has no file: it is never modified, never saved, and closing it
// never asks anything. It knows its two sources and the options; the view owns the snapshots and the result.
class CTextCompareDoc : public CBaseDoc
{
protected:
	CTextCompareDoc() {}
	DECLARE_DYNCREATE(CTextCompareDoc)

public:
	struct Pending
	{
		TextCompare::Source original, modified;
		TextDiff::Options options;
	};
	static const Pending* s_pPending;   // set by TextCompare::CompareSources around the creation of the tab

	virtual BOOL OnNewDocument();
	virtual BOOL IsModified() { return FALSE; }
	virtual BOOL SaveModified() { return TRUE; }   // nothing to save: never asks
	virtual void SetModifiedFlag(BOOL) {}           // can never become modified
	virtual BOOL DoSave(LPCTSTR, BOOL = TRUE) { return FALSE; }
	virtual BOOL DoFileSave() { return FALSE; }
	virtual BOOL OnSaveDocument(LPCTSTR) { return FALSE; }   // nothing is ever written
	virtual void SetTitle(LPCTSTR lpszTitle);

	TextCompare::Source& Original() { return m_original; }
	TextCompare::Source& Modified() { return m_modified; }
	const TextCompare::Source& Original() const { return m_original; }
	const TextCompare::Source& Modified() const { return m_modified; }
	TextDiff::Options& Options() { return m_options; }
	void Swap();
	void UpdateTitle();
	bool UsesDocument(CEditorDoc* pDoc) const { return pDoc && (m_original.pDoc == pDoc || m_modified.pDoc == pDoc); }
	CTextCompareView* GetCompareView() const;

#ifdef _DEBUG
	virtual void AssertValid() const;
	virtual void Dump(CDumpContext& dc) const;
#endif
protected:
	TextCompare::Source m_original, m_modified;
	TextDiff::Options m_options;
	bool m_bSettingTitle = false;
	DECLARE_MESSAGE_MAP()
};
