/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

#include "BaseDoc.h"

class CLanguageDatabase;
class CEditorView;
class CEditorCtrl;

class CEditorDoc : public CBaseDoc
{
protected: // create from serialization only
	CEditorDoc();
	virtual ~CEditorDoc();
	DECLARE_DYNCREATE(CEditorDoc)

// Operations
public:
	CEditorView * GetEditorView() const;
	CEditorCtrl *GetEditorCtrl() const;
	CLanguageDatabase* GetDocLanguageDatabase() const;

	void SetSaveDocumentPath(const CString& strSaveDocumentPath);
	void ReloadPreviewDocument(const CString& strFilePath);

// OverrEditors
public:
	virtual BOOL OnOpenDocument(LPCTSTR lpszPathName);
	virtual BOOL OnSaveDocument(LPCTSTR lpszPathName);
	virtual void OnCloseDocument();

	// custom save as dialog...
	afx_msg void OnFileSave();
	afx_msg void OnFileSaveAs();
	afx_msg void OnFileSaveAll();

	// encoding...
	afx_msg void OnUpdateFileOSaveUTFASCII(CCmdUI * pCmdUI);
	afx_msg void OnUpdateFileSaveUTF8(CCmdUI * pCmdUI);
	afx_msg void OnUpdateFileOSaveUTF16LE(CCmdUI * pCmdUI);
	afx_msg void OnUpdateFileSaveUTF16BE(CCmdUI * pCmdUI);
	afx_msg void OnUpdateFileSaveUTF32LE(CCmdUI * pCmdUI);
	afx_msg void OnUpdateFileSaveUTF32BE(CCmdUI * pCmdUI);

// Implementation
public:
#ifdef _DEBUG
	virtual void AssertValid() const;
	virtual void Dump(CDumpContext& dc) const;
#endif

public:
	void DoSaveDocument();
	// untitled documents: number kept by the document, given back when closed or saved to a file
	void AssignUntitledTitle();
	void ReleaseUntitledNumber();
	void SetUntitledNumber(int nNumber); // a restored untitled document gets its number back when it is free
	virtual void SetPathName(LPCTSTR lpszPathName, BOOL bAddToMRU = TRUE) override;
	int m_nUntitledNumber = 0;
	virtual BOOL IsModified() override; // also a pending encoding conversion

	// session snapshot (SessionSnapshot.cpp): unsaved changes kept outside the file
	CString m_strSnapshotFile;               // file name in the backup folder, empty when there is none
	bool m_bSnapshotWritten = false;         // the snapshot file holds this document's changes
	unsigned int m_nSnapshotGeneration = 0;  // CEditorView::GetModificationCounter() when it was written
	ULONGLONG m_nSnapshotTick = 0;           // GetTickCount64() when it was written
	ULONGLONG m_nSnapshotDiskTime = 0;       // last write time of the file on disk when it was written
	afx_msg void OnFileSaveCopyAs();
	afx_msg void OnUpdateFileSaveCopyAs(CCmdUI* pCmdUI);
protected:
	void ReportSaveFailure(const CString& strPath);
	CDocument* FindOtherDocumentForFile(const CString& strPath) const;
	BOOL m_bSaveCancelled = FALSE; // the last OnSaveDocument stopped because the user said no

	std::unique_ptr<CLanguageDatabase> m_pLangDatabase = NULL;
	CString m_strSaveDocumentPath;

// Generated message map functions
protected:
	DECLARE_MESSAGE_MAP()
};