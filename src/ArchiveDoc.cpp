/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "Messages.h"
#include "Log.h"
#include "VinaTextApp.h"
#include "ArchiveDoc.h"
#include "ArchiveView.h"
#include "OfficeDoc.h"
#include "PdfDoc.h"
#include "OfficeViewCommon.h"
#include "AppUtil.h"
#include "AppSettings.h"
#include "PathUtil.h"
#include "TemporarySettings.h"
#include "DialogBase.h"

#include <condition_variable>
#include <thread>

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

IMPLEMENT_DYNCREATE(CArchiveDoc, CBaseDoc)

BEGIN_MESSAGE_MAP(CArchiveDoc, CBaseDoc)
END_MESSAGE_MAP()

CArchiveDoc::CArchiveDoc() {}

CArchiveDoc::~CArchiveDoc() {}

BOOL CArchiveDoc::OnOpenDocument(LPCTSTR lpszPathName)
{
	// only that there is something to read is checked here; the view lists the archive in the background and shows
	// progress, a password question or the reason why it cannot be opened
	TemporarySettings.m_bIsReloadByPreviewMode = FALSE;
	if (!CBaseDoc::OnOpenDocument(lpszPathName)) return FALSE;
	CBaseDoc::SetModifiedFlag(FALSE);
	return TRUE;
}

void CArchiveDoc::OnCloseDocument()
{
	// tabs opened from this archive keep their content; only the recently used entries are dropped
	VirtualFile::Cache::Instance().RemoveArchive(ArchivePath());
	CBaseDoc::OnCloseDocument();
}

CArchiveView* CArchiveDoc::GetArchiveView() const
{
	POSITION pos = GetFirstViewPosition();
	return pos ? dynamic_cast<CArchiveView*>(GetNextView(pos)) : nullptr;
}

const VirtualFile::BudgetPtr& CArchiveDoc::Budget()
{
	if (m_virtual && m_virtual->budget) return m_virtual->budget;   // shared with the archive it is in
	if (!m_budget)
	{
		m_budget = std::make_shared<VirtualFile::Budget>();
		m_budget->limit = ArchiveViewer::CurrentLimits().maxNestedTotalBytes;
	}
	return m_budget;
}

namespace ArchiveViewer
{
	namespace
	{
		constexpr uint64_t MB = 1024ull * 1024;

		struct Tasks
		{
			std::mutex mutex;
			std::condition_variable idle;
			int running = 0;
			std::atomic<bool> stopping{ false };
		};
		Tasks& TheTasks()
		{
			static Tasks* t = new Tasks();   // kept until the process ends: a task may still be finishing
			return *t;
		}

		uint64_t Megabytes(int value, uint64_t lowest, uint64_t highest)
		{
			const uint64_t bytes = static_cast<uint64_t>((std::max)(0, value)) * MB;
			return (std::max)(lowest, (std::min)(highest, bytes));
		}
	}

	bool ShouldOpen(const CString& strPath)
	{
		return AppSettingMgr.m_bArchiveOpenInViewer && Archive::KindFromPath(std::wstring(strPath)) != Archive::Kind::Unknown;
	}

	Archive::Limits CurrentLimits()
	{
		Archive::Limits limits;
		limits.maxEntryBytes = Megabytes(AppSettingMgr.m_nArchiveMaxPreviewMB, MB, Archive::Hard::EntryBytes);
		limits.maxTempBytes = Megabytes(AppSettingMgr.m_nArchiveMaxMediaMB, MB, Archive::Hard::TempBytes);
		limits.maxNestedDepth = static_cast<uint32_t>((std::max)(0, (std::min)(static_cast<int>(Archive::Hard::NestedDepth), AppSettingMgr.m_nArchiveNestedDepth)));
		return limits;
	}

	void ApplyCacheLimits()
	{
		VirtualFile::Cache::Instance().SetLimits(Megabytes(AppSettingMgr.m_nArchiveMemoryCacheMB, 0, Archive::Hard::MemoryCacheBytes),
			Megabytes(AppSettingMgr.m_nArchiveDiskCacheMB, 0, Archive::Hard::DiskCacheBytes));
	}

	void OnSettingsChanged()
	{
		ApplyCacheLimits();
		if (!theApp.m_pArchiveDocTemplate) return;
		POSITION pos = theApp.m_pArchiveDocTemplate->GetFirstDocPosition();
		while (pos)
		{
			CArchiveDoc* pDoc = dynamic_cast<CArchiveDoc*>(theApp.m_pArchiveDocTemplate->GetNextDoc(pos));
			if (CArchiveView* pView = pDoc ? pDoc->GetArchiveView() : nullptr) pView->OnSettingsChanged();
		}
	}

	void Submit(std::function<void()> task)
	{
		Tasks& t = TheTasks();
		{
			std::lock_guard<std::mutex> lock(t.mutex);
			if (t.stopping) return;
			++t.running;
		}
		try
		{
			std::thread([&t, task]()
			{
				// COM for the image decoder (WIC)
				const HRESULT hr = ::CoInitializeEx(nullptr, COINIT_MULTITHREADED);
				try { task(); }
				catch (const std::exception&) {}   // every task reports its own failures; out of memory here means nothing is shown
				if (SUCCEEDED(hr)) ::CoUninitialize();
				std::lock_guard<std::mutex> lock(t.mutex);
				if (--t.running == 0) t.idle.notify_all();
			}).detach();
		}
		catch (const std::system_error&)
		{
			std::lock_guard<std::mutex> lock(t.mutex);
			--t.running;
		}
	}

	int RunningTasks()
	{
		Tasks& t = TheTasks();
		std::lock_guard<std::mutex> lock(t.mutex);
		return t.running;
	}

	void Shutdown()
	{
		Tasks& t = TheTasks();
		{
			// the views are gone and have cancelled their tasks: the decoders stop at the next block
			std::unique_lock<std::mutex> lock(t.mutex);
			t.stopping = true;
			t.idle.wait_for(lock, std::chrono::seconds(10), [&t] { return t.running == 0; });
		}
		VirtualFile::Cache::Instance().Clear();
		VirtualFile::Temp::Shutdown();
	}

	uint32_t NextGeneration()
	{
		static std::atomic<uint32_t> n{ 0 };
		return ++n;
	}

	CDocument* OpenEntry(const VirtualFile::FilePtr& file)
	{
		if (!file) return nullptr;
		const CString strPath(file->docPath.c_str()), strName(file->name.c_str());
		if (CDocument* pOpen = AppUtils::GetExistedDocument(strPath))
		{
			AppUtils::SetActiveDocument(pOpen);
			return pOpen;
		}
		// the same choice of viewer as for a file on the disk (CVinaTextApp::OnOpenDocument)
		CMultiDocTemplateEx* pTemplate = nullptr;
		if (PathUtils::IsImageFile(strPath)) pTemplate = theApp.m_pImageDocTemplate;
		else if (strPath.Right(4).CompareNoCase(_T(".pdf")) == 0) pTemplate = theApp.m_pPdfDocTemplate;   // (PathUtils::IsPdfFile wants a file on the disk)
		else if (COfficeDoc::ShouldOpen(strPath) || COfficeDoc::IsLegacyOffice(strPath)) pTemplate = theApp.m_pOfficeDocTemplate;
		else if (file->temp) pTemplate = theApp.m_pMediaDocTemplate;
		else if (Archive::KindFromPath(file->name) != Archive::Kind::Unknown) pTemplate = theApp.m_pArchiveDocTemplate;
		else if (file->bytes && !Archive::LooksBinary(file->bytes->data(), file->bytes->size())) pTemplate = theApp.m_pEditorDocTemplate;
		if (!pTemplate)
		{
			Msg::Show("Archive.Preview.Unsupported", { { L"file", strName } });
			return nullptr;
		}
		VirtualFile::Register(file);
		// the document keeps its own reference (CBaseDoc::SetPathName)
		return pTemplate->OpenNewDocument(strPath, FALSE, TRUE);
	}

	bool IsReadOnlyDocument(CDocument* pDoc)
	{
		if (!pDoc) return false;
		return pDoc->IsKindOf(RUNTIME_CLASS(CArchiveDoc)) || VirtualFile::Is(pDoc->GetPathName());
	}

	bool IsBlockedCommand(CDocument* pDoc, UINT nID)
	{
		switch (nID)
		{
		// saving
		case ID_FILE_SAVE: case ID_FILE_SAVE_AS: case ID_FILE_SAVE_A_COPY_AS: case ID_FILE_SAVE_AS_ENCODING:
		// changing
		case ID_EDIT_CUT: case ID_EDIT_PASTE: case ID_EDIT_PASTE_SPECIAL: case ID_EDIT_PASTE_HTML: case ID_EDIT_PASTE_RFT: case ID_EDIT_CLEAR: case ID_EDIT_CLEAR_ALL:
		case ID_EDIT_PATSE_DOUBLE_QUOTE: case ID_EDIT_PATSE_FORWARD_SLASH:
		case ID_EDIT_UNDO: case ID_EDIT_REDO: case ID_EDIT_UNDO_ALL: case ID_EDIT_REDO_ALL:
		case ID_EDIT_REPLACE: case ID_DOCUMENT_SET_READ_ONLY: case ID_DOCUMENT_SET_EDIT_LARGE_FILE: case ID_START_MONITER_FILE:
		case ID_EDIT_SPELL_CHECK_REPLACE: case ID_INSERT_FILE_AS_TEXT: case ID_OPTIONS_ADD_BOOKMARK:
		// the file itself
		case ID_MDI_TAB_RENAME: case ID_MDI_TAB_CLONE_FILE: case ID_MDI_TAB_DELETE_FILE: case ID_MDI_TAB_FILE_COPY: case ID_MDI_TAB_BOOKMARK_FILE:
		// running
		case ID_RUN_SELECTED_TEXT: case ID_RUN_ACTIVE_FILE: case ID_RUN_ACTIVE_FILE_AS_ADMIN:
		case ID_MDI_TAB_FILE_CHROME: case ID_MDI_TAB_FILE_EDGE: case ID_MDI_TAB_FILE_FIREFOX:
		// what an image viewer would change
		case ID_IMAGE_EDIT: case ID_IMAGE_CROP: case ID_IMAGE_ADJUST: case ID_IMAGE_MARKUP: case ID_IMAGE_RESIZE: case ID_IMAGE_DELETE: case ID_IMAGE_RENAME:
			return IsReadOnlyDocument(pDoc);
		// the list of an archive is not printed, and a PDF would be given to another program as a file
		case ID_EXPLORER_PRINT_FILE_NOW: case ID_EXPLORER_PRINT_SETUP_DLG:
			return pDoc && (pDoc->IsKindOf(RUNTIME_CLASS(CArchiveDoc)) || (VirtualFile::Is(pDoc->GetPathName()) && pDoc->IsKindOf(RUNTIME_CLASS(CPdfDoc))));
		}
		return false;
	}

	bool FilterCommand(CDocument* pDoc, UINT nID, int nCode, void* pExtra)
	{
		if ((nCode != CN_COMMAND && nCode != CN_UPDATE_COMMAND_UI) || !IsBlockedCommand(pDoc, nID)) return false;
		// the source archive on the disk is a file of the user: the tab commands for files (rename, delete, copy) are
		// theirs to use in the File Explorer, not from the viewer
		if (nCode == CN_UPDATE_COMMAND_UI && pExtra) static_cast<CCmdUI*>(pExtra)->Enable(FALSE);
		return true;
	}

	CString EntryInformation(const VirtualFile::File& file)
	{
		CString s;
		auto add = [&s](LPCTSTR label, const std::wstring& value) { if (!value.empty()) s.AppendFormat(_T("%s: %s\r\n"), label, value.c_str()); };
		add(Loc::T("common.name", L"Name"), file.name);
		add(Loc::T("archive.path_in_archive", L"Path in archive"), file.innerPath);
		add(Loc::T("archive.archive", L"Archive"), file.archiveDisplay);
		add(Loc::T("common.size", L"Size"), Loc::F("archive.bytes", L"{1} ({2} bytes)", Archive::FormatSize(file.size), Archive::FormatCount(file.size)));
		add(Loc::T("common.modified", L"Modified"), Archive::FormatTime(file.modified));
		if (file.encrypted) add(Loc::T("common.encrypted", L"Encrypted"), Loc::T("common.yes", L"Yes"));
		add(Loc::T("archive.access", L"Access"), Loc::T("common.read_only", L"Read-only"));
		add(Loc::T("archive.content", L"Content"), file.temp ? Loc::T("archive.decompressed_to_a_private_temporary_file", L"Decompressed to a private temporary file, deleted when the tab is closed") : Loc::T("archive.decompressed_to_memory", L"Decompressed to memory"));
		return s;
	}

	namespace
	{
		class CArchiveInfoDlg : public CDlgBase
		{
		public:
			CArchiveInfoDlg(CWnd* pParent, LPCTSTR szTitle, const CString& strText) : CDlgBase(IDD_OFFICE_INFO, pParent), m_strText(strText) { m_strDlgCaption = szTitle; }
		protected:
			virtual BOOL OnInitDialog()
			{
				CDlgBase::OnInitDialog();
				SetDlgItemText(IDC_OFFICE_INFO_TEXT, m_strText);
				GetDlgItem(IDOK)->SetFocus();
				return FALSE;
			}
			virtual BOOL OnCommand(WPARAM wParam, LPARAM lParam)
			{
				if (LOWORD(wParam) == IDC_OFFICE_INFO_COPY)
				{
					OfficeViewCommon::CopyToClipboard(m_hWnd, m_strText);
					return TRUE;
				}
				return CDlgBase::OnCommand(wParam, lParam);
			}
			CString m_strText;
		};
	}

	void ShowInformation(CWnd* pParent, LPCTSTR szTitle, const CString& strText)
	{
		CArchiveInfoDlg dlg(pParent, szTitle, strText);
		dlg.DoModal();
	}
}
