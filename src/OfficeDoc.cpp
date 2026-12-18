/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "VirtualFile.h"
#include "Messages.h"
#include "Log.h"
#include "VinaTextApp.h"
#include "OfficeCore.h"
#include "OfficeDoc.h"
#include "OfficeView.h"
#include "AppSettings.h"
#include "TemporarySettings.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

IMPLEMENT_DYNCREATE(COfficeDoc, CBaseDoc)

BEGIN_MESSAGE_MAP(COfficeDoc, CBaseDoc)
END_MESSAGE_MAP()

COfficeDoc::COfficeDoc() {}

COfficeDoc::~COfficeDoc() {}

Office::Limits COfficeDoc::CurrentLimits()
{
	Office::Limits limits;
	const int mb = (std::max)(1, (std::min)(512, AppSettingMgr.m_nOfficeMaxFileSizeMB));
	limits.maxFileBytes = static_cast<uint64_t>(mb) * 1024 * 1024;
	return limits;
}

Office::Kind COfficeDoc::GetKind() const
{
	return m_package ? m_package->MainKind() : Office::Kind::Unknown;
}

bool COfficeDoc::ShouldOpen(const CString& strPath)
{
	return AppSettingMgr.m_bOfficeOpenInViewer && Office::IsSupportedPath(std::wstring(strPath));
}

bool COfficeDoc::IsLegacyOffice(const CString& strPath)
{
	return AppSettingMgr.m_bOfficeOpenInViewer && Office::LegacyKindFromPath(std::wstring(strPath)) != Office::Kind::Unknown;
}

BOOL COfficeDoc::OnOpenDocument(LPCTSTR lpszPathName)
{
	// checked before the tab exists: a file that cannot be opened (missing, locked, encrypted, damaged, an older
	// binary format) leaves no empty tab behind. The content itself is converted in the background by the view.
	TemporarySettings.m_bIsReloadByPreviewMode = FALSE;
	DeleteContents();
	if (!Load(lpszPathName, TRUE)) return FALSE;
	CBaseDoc::SetModifiedFlag(FALSE);
	return TRUE;
}

BOOL COfficeDoc::Load(const CString& strPath, BOOL bInteractive)
{
	Office::Status st;
	FILETIME writeTime = {};
	uint64_t size = 0;
	std::shared_ptr<Office::Package> package;
	{
		CWaitCursor wait;
		const VirtualFile::FilePtr entry = VirtualFile::Find(strPath);
		if (entry && entry->bytes)
		{
			// an entry of an archive: in memory already
			size = entry->bytes->size();
			writeTime = entry->modified;
			if (size > CurrentLimits().maxFileBytes) st.Set(Office::Error::FileTooLarge, Loc::T("office.the_document_is_larger_than_the_limit_of_the", L"The document is larger than the limit of the Office viewer (Settings > Viewers and Tools)."));
			else package = Office::OpenDocumentBytes(std::string(reinterpret_cast<const char*>(entry->bytes->data()), entry->bytes->size()), std::wstring(strPath), CurrentLimits(), st);
		}
		else package = Office::OpenDocumentFile(std::wstring(strPath), CurrentLimits(), st, &writeTime, &size);
	}
	if (package && package->MainKind() != Office::KindFromPath(std::wstring(strPath)) && Office::KindFromPath(std::wstring(strPath)) != Office::Kind::Unknown)
	{
		// e.g. a workbook named .docx: shown as what it is, the file name is only a name
		Log::Writef(Log::Level::Info, Log::Component::Office, _T("A %s with the extension of another kind was opened."), Office::KindName(package->MainKind()));
	}
	if (!package)
	{
		// the dialog names the file (its name only: messages are logged, and the log keeps no document paths)
		const CString strShown = VirtualFile::Is(strPath) ? CString(strPath) : CString(::PathFindFileName(strPath));   // an archive entry: with its archive
		if (bInteractive && st.error == Office::Error::LegacyFormat) Msg::Show("Office.Open.Legacy", { { L"file", strShown } });
		else if (bInteractive) Msg::Show("Office.Open.Failed", { { L"file", strShown }, { L"reason", CString(st.detail.c_str()) } });
		else Log::Writef(Log::Level::Warning, Log::Component::Office, _T("An Office document could not be read again (error %d)."), static_cast<int>(st.error));
		return FALSE;
	}
	m_package = package;
	m_nFileSize = size;
	m_writeTime = writeTime;
	++m_nLoadCount;
	return TRUE;
}

void COfficeDoc::OnCloseDocument()
{
	m_package.reset();   // workers holding the package finish with their own reference
	CBaseDoc::OnCloseDocument();
}

COfficeView* COfficeDoc::GetOfficeView() const
{
	POSITION pos = GetFirstViewPosition();
	return pos ? dynamic_cast<COfficeView*>(GetNextView(pos)) : nullptr;
}

void COfficeDoc::ReloadPreviewDocument(const CString& strFilePath)
{
	if (PathFileExists(strFilePath) && Load(strFilePath, TRUE))
	{
		SetPathName(strFilePath);
		TemporarySettings.m_bIsReloadByPreviewMode = TRUE;
		if (COfficeView* pView = GetOfficeView()) pView->UpdatePreviewFileContent();
		TemporarySettings.m_bIsReloadByPreviewMode = FALSE;
	}
}

#ifdef _DEBUG
void COfficeDoc::AssertValid() const
{
	CBaseDoc::AssertValid();
}

void COfficeDoc::Dump(CDumpContext& dc) const
{
	CBaseDoc::Dump(dc);
}
#endif //_DEBUG
