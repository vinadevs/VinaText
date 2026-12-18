/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// Read-only Office document (.docx .xlsx .pptx and their templates): the file is read once, never written, never
// locked; the document is never modified, so nothing asks to save it and no command can save it.

#include "BaseDoc.h"
#include <memory>

namespace Office { class Package; struct Limits; enum class Kind; }
class COfficeView;

class COfficeDoc : public CBaseDoc
{
protected: // create from serialization only
	COfficeDoc();
	DECLARE_DYNCREATE(COfficeDoc)

public:
	virtual BOOL OnOpenDocument(LPCTSTR lpszPathName);
	virtual BOOL OnSaveDocument(LPCTSTR) { return FALSE; }   // never writes
	virtual BOOL DoSave(LPCTSTR, BOOL = TRUE) { return FALSE; }
	virtual BOOL DoFileSave() { return FALSE; }
	virtual BOOL IsModified() { return FALSE; }
	virtual BOOL SaveModified() { return TRUE; }               // nothing to save: never asks
	virtual void SetModifiedFlag(BOOL = TRUE) { CBaseDoc::SetModifiedFlag(FALSE); }
	virtual void OnCloseDocument();

	COfficeView* GetOfficeView() const;
	// reads the file again (Reload, file changed by another program); FALSE: the previous content stays
	BOOL Load(const CString& strPath, BOOL bInteractive);
	void ReloadPreviewDocument(const CString& strFilePath);

	std::shared_ptr<Office::Package> GetPackage() const { return m_package; }
	Office::Kind GetKind() const;
	unsigned long long FileSize() const { return m_nFileSize; }
	FILETIME FileWriteTime() const { return m_writeTime; }
	unsigned LoadCount() const { return m_nLoadCount; }
	static Office::Limits CurrentLimits();
	// File Explorer, Open dialog: open this file in the Office viewer (supported kind and the setting is on)
	static bool ShouldOpen(const CString& strPath);
	// legacy and other Office kinds the viewer recognizes and explains instead of showing them as text
	static bool IsLegacyOffice(const CString& strPath);

public:
	virtual ~COfficeDoc();
#ifdef _DEBUG
#ifdef _DEBUG
	virtual void AssertValid() const;
	virtual void Dump(CDumpContext& dc) const;
#endif
#endif
protected:
	std::shared_ptr<Office::Package> m_package;
	unsigned long long m_nFileSize = 0;
	FILETIME m_writeTime = {};
	unsigned m_nLoadCount = 0;
	DECLARE_MESSAGE_MAP()
};
