/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "DialogBase.h"
#include "Messages.h"
// SHARED_HANDLERS can be defined in an ATL project implementing preview, thumbnail
// and search filter handlers and allows sharing of document code with that project.
#ifndef SHARED_HANDLERS
#include "VinaTextApp.h"
#endif
#include "MainFrm.h"
#include "PdfDoc.h"
#include "PdfView.h"
#include "PdfEngine.h"
#include "AppUtil.h"
#include "TemporarySettings.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

namespace
{
	// password prompt: masked, never stored or logged
	class CPdfPasswordDlg : public CDlgBase
	{
	public:
		CPdfPasswordDlg(const CString& strFile, BOOL bRetry) : CDlgBase(IDD_PDF_PASSWORD), m_strFile(strFile), m_bRetry(bRetry) {}
		~CPdfPasswordDlg() { if (!m_strPassword.IsEmpty()) ::SecureZeroMemory(m_strPassword.GetBuffer(), m_strPassword.GetLength() * sizeof(TCHAR)), m_strPassword.ReleaseBuffer(0); }
		CString m_strPassword;
	protected:
		virtual BOOL OnInitDialog()
		{
			CDlgBase::OnInitDialog();
			CString s;
			s = m_bRetry ? Loc::F("pdf.password_wrong", L"The password is wrong. Enter the password to open\n{1}", m_strFile) : Loc::F("pdf.password_enter", L"This document is protected. Enter the password to open\n{1}", m_strFile);
			SetDlgItemText(IDC_PDF_PASSWORD_LABEL, s);
			GetDlgItem(IDC_PDF_PASSWORD_EDIT)->SetFocus();
			return FALSE;
		}
		virtual void OnOK()
		{
			GetDlgItemText(IDC_PDF_PASSWORD_EDIT, m_strPassword);
			CDlgBase::OnOK();
		}
		CString m_strFile;
		BOOL m_bRetry;
	};

	std::string ToBytes(const CString& s, UINT codePage)
	{
		const int n = ::WideCharToMultiByte(codePage, 0, s, s.GetLength(), nullptr, 0, nullptr, nullptr);
		std::string out(n > 0 ? n : 0, '\0');
		if (n > 0) ::WideCharToMultiByte(codePage, 0, s, s.GetLength(), &out[0], n, nullptr, nullptr);
		return out;
	}
}

IMPLEMENT_DYNCREATE(CPdfDoc, CBaseDoc)

BEGIN_MESSAGE_MAP(CPdfDoc, CBaseDoc)
END_MESSAGE_MAP()

CPdfDoc::CPdfDoc() {}

CPdfDoc::~CPdfDoc() {}

BOOL CPdfDoc::OnOpenDocument(LPCTSTR lpszPathName)
{
	// loaded before the tab exists: a file that can not be opened leaves no empty tab behind.
	// (CDocument::OnOpenDocument is not used: it opens the file denying writes and serializes nothing here)
	TemporarySettings.m_bIsReloadByPreviewMode = FALSE;
	DeleteContents();
	if (!Load(lpszPathName, TRUE)) return FALSE;
	SetModifiedFlag(FALSE);
	return TRUE;
}

BOOL CPdfDoc::Load(const CString& strPath, BOOL bInteractive)
{
	unsigned long nError = 0;
	std::shared_ptr<Pdf::Document> pdf;
	{
		CWaitCursor wait;
		pdf = Pdf::Document::Open(strPath, std::string(), nError);
	}
	BOOL bRetry = FALSE;
	while (!pdf && nError == 4 /* FPDF_ERR_PASSWORD */ && bInteractive)
	{
		CPdfPasswordDlg dlg(PathFindFileName(strPath), bRetry);
		if (dlg.DoModal() != IDOK) return FALSE;   // cancelled: nothing opened
		CWaitCursor wait;
		// AES-256 documents use UTF-8 passwords, older ones Latin-1 (PDFDocEncoding)
		for (UINT codePage : { static_cast<UINT>(CP_UTF8), 1252u })
		{
			std::string bytes = ToBytes(dlg.m_strPassword, codePage);
			pdf = Pdf::Document::Open(strPath, bytes, nError);
			::SecureZeroMemory(&bytes[0], bytes.size());
			if (pdf || nError != 4) break;
		}
		bRetry = TRUE;
	}
	if (!pdf)
	{
		if (bInteractive) Msg::Show("Pdf.Open.Failed", { { L"file", strPath }, { L"reason", Pdf::ErrorMessage(nError) } });
		return FALSE;
	}
	m_pdf = pdf;
	return TRUE;
}

CPdfView* CPdfDoc::GetPdfView() const
{
	POSITION pos = GetFirstViewPosition();
	return dynamic_cast<CPdfView*>(GetNextView(pos));
}

void CPdfDoc::ReloadPreviewDocument(const CString & strFilePath)
{
	if (PathFileExists(strFilePath) && Load(strFilePath, TRUE))
	{
		SetPathName(strFilePath);
		TemporarySettings.m_bIsReloadByPreviewMode = TRUE;
		if (CPdfView* pView = GetPdfView()) pView->UpdatePreviewFileContent();
		TemporarySettings.m_bIsReloadByPreviewMode = FALSE;
	}
}

#ifdef _DEBUG
void CPdfDoc::AssertValid() const
{
	CBaseDoc::AssertValid();
}

void CPdfDoc::Dump(CDumpContext& dc) const
{
	CBaseDoc::Dump(dc);
}
#endif //_DEBUG
