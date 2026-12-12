/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

#include "BaseDoc.h"

class CEditorDoc;
class CMarkdownView;

// The preview tab of a Markdown editor document ("README.md - Preview"). It has no file of its own: it is never
// modified, saved or written, and closing it leaves the source open. When the source closes, the preview keeps the
// path of its file (Refresh reads the saved file; Open Source opens it again); an unsaved source closes its preview.
class CMarkdownDoc : public CBaseDoc
{
protected:
	CMarkdownDoc() {}
	DECLARE_DYNCREATE(CMarkdownDoc)

public:
	static CEditorDoc* s_pPendingSource;   // set by MarkdownPreview::OpenPreview around the creation of the tab

	virtual BOOL OnNewDocument();
	virtual BOOL IsModified() { return FALSE; }
	virtual BOOL SaveModified() { return TRUE; }   // nothing to save: never asks
	virtual void SetTitle(LPCTSTR lpszTitle);

	CEditorDoc* GetSource() const { return m_pSource; }      // nullptr when the source was closed
	CString GetSourcePath() const { return m_strSourcePath; } // empty for an unsaved source
	CString GetSourceName() const;                            // file name, or the title of an unsaved document
	CString GetSourceFolder() const;
	void AttachSource(CEditorDoc* pSource);
	void DetachSource();
	void UpdateFromSource();                                  // path and title of the source (Save As, rename)
	CMarkdownView* GetPreviewView() const;

#ifdef _DEBUG
	virtual void AssertValid() const;
	virtual void Dump(CDumpContext& dc) const;
#endif
protected:
	CEditorDoc* m_pSource = nullptr;
	CString m_strSourcePath;
	CString m_strSourceTitle;
	bool m_bSettingTitle = false;
	DECLARE_MESSAGE_MAP()
};
