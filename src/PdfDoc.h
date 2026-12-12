/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

#include "BaseDoc.h"
#include <memory>

class CPdfView;
namespace Pdf { class Document; }

// Read-only PDF document: the file is never written, the document is never modified.
class CPdfDoc : public CBaseDoc
{
protected: // create from serialization only
	CPdfDoc();
	DECLARE_DYNCREATE(CPdfDoc)

public:
	virtual BOOL OnOpenDocument(LPCTSTR lpszPathName);
	virtual BOOL IsModified() { return FALSE; }
	virtual BOOL SaveModified() { return TRUE; }   // nothing to save: never asks
	CPdfView* GetPdfView() const;
	void ReloadPreviewDocument(const CString& strFilePath);
	// opens the PDF (asks for the password when needed); FALSE: not opened (the user was told why)
	BOOL Load(const CString& strPath, BOOL bInteractive);
	std::shared_ptr<Pdf::Document> GetPdf() const { return m_pdf; }

public:
	virtual ~CPdfDoc();
#ifdef _DEBUG
	virtual void AssertValid() const;
	virtual void Dump(CDumpContext& dc) const;
#endif
protected:
	std::shared_ptr<Pdf::Document> m_pdf;
	DECLARE_MESSAGE_MAP()
};
