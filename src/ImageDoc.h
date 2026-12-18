/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// Image document: the file, the decoded image (32 bpp premultiplied, orientation applied), the edit history
// (snapshots, bounded memory) and saving (encode, verify, safe replace). The view decodes in the background and
// hands the result over with SetDecoded().

#include "BaseDoc.h"
#include "ImageEngine.h"

class CImageView;

class CImageDoc : public CBaseDoc
{
protected: // create from serialization only
	CImageDoc();
	DECLARE_DYNCREATE(CImageDoc)

public:
	virtual BOOL OnOpenDocument(LPCTSTR lpszPathName);
	virtual BOOL OnSaveDocument(LPCTSTR lpszPathName);
	virtual BOOL IsModified();
	virtual BOOL SaveModified();   // asks about edits not applied yet, then the usual save question
	CImageView* GetImageView() const;
	void ReloadPreviewDocument(const CString& strFilePath);
	void SetSaveDocumentPath(const CString& strSaveDocumentPath);

	// ---- image state
	const Img::ImageInfo& Info() const { return m_info; }
	Img::PixelsPtr Pixels() const { return m_history.empty() ? nullptr : m_history[m_nCurrent].pixels; }
	bool HasPixels() const { return !m_history.empty() && m_history[m_nCurrent].pixels != nullptr; }
	bool CanEdit() const { return !IsVirtual() && HasPixels() && !m_info.reduced && !m_info.animated; }
	bool Probe(const CString& strPath, CString& strError);   // header check (fast)
	void SetDecoded(const Img::DecodeResult& result);           // first decode of the file, or a reload
	ULONGLONG FileSize() const { return m_nFileSize; }
	FILETIME FileTime() const { return m_ftFile; }
	bool IsChangedOnDisk() const;
	void UpdateFileStamp();

	// ---- navigation in the folder: asks to save changes first; false when cancelled or the file can not be opened
	bool Navigate(const CString& strPath);

	// ---- edit history
	void Commit(Img::PixelsPtr pixels, LPCTSTR szAction);
	bool CanUndo() const { return m_nCurrent > 0; }
	bool CanRedo() const { return m_nCurrent + 1 < m_history.size(); }
	void Undo();
	void Redo();
	CString UndoAction() const { return CanUndo() ? m_history[m_nCurrent].action : CString(); }
	CString RedoAction() const { return CanRedo() ? m_history[m_nCurrent + 1].action : CString(); }
	size_t HistoryBytes() const;

	// ---- saving
	enum SaveMode { SAVE_OVERWRITE, SAVE_AS, SAVE_COPY };
	BOOL SaveImage(const CString& strPath, SaveMode mode, float quality, bool bKeepMetadata, CString& strError);
	BOOL DoSaveAsDialog(SaveMode mode);

	virtual ~CImageDoc();
#ifdef _DEBUG
	virtual void AssertValid() const;
	virtual void Dump(CDumpContext& dc) const;
#endif
	afx_msg void OnFileSave();
	afx_msg void OnFileSaveAs();
	afx_msg void OnFileSaveAll();
	afx_msg void OnFileSaveCopyAs();
	afx_msg void OnUpdateFileSave(CCmdUI* pCmdUI);
	afx_msg void OnUpdateFileSaveAs(CCmdUI* pCmdUI);

protected:
	struct Snapshot
	{
		Img::PixelsPtr pixels;
		unsigned revision = 0;
		CString action;
	};
	void ResetHistory(Img::PixelsPtr pixels);
	void TrimHistory();
	void UpdateTitleMarker();
	bool m_bSaveCancelled = false;

	Img::ImageInfo m_info;
	std::vector<Snapshot> m_history;
	size_t m_nCurrent = 0;
	unsigned m_nSavedRevision = 0;
	unsigned m_nNextRevision = 1;
	ULONGLONG m_nFileSize = 0;
	FILETIME m_ftFile = {};
	CString m_strSaveDocumentPath;

	DECLARE_MESSAGE_MAP()
};
