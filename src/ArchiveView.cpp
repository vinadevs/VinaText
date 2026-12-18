/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// The archive tab: window, loading, entries, commands, keyboard. Navigation, list, search and information are in
// ArchiveViewList.cpp, the bars, the preview pane and the layout in ArchiveViewParts.cpp.

#include "stdafx.h"
#include "LanguageUI.h"
#include "Messages.h"
#include "Log.h"
#include "VinaTextApp.h"
#include "MainFrm.h"
#include "ArchiveDoc.h"
#include "ArchiveView.h"
#include "OfficeViewCommon.h"
#include "AppUtil.h"
#include "AppSettings.h"
#include "PathUtil.h"
#include "TemporarySettings.h"
#include "IconManager.h"
#include "AppTheme.h"
#include "DialogBase.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

using namespace OfficeViewCommon;
using Archive::Row;
using Archive::Column;
using ArchiveViewer::Job;
using ArchiveViewer::JobPtr;

namespace
{
	constexpr uint64_t AUTO_PREVIEW_BYTES = 16ull * 1024 * 1024;        // selecting an entry decompresses up to this
	constexpr uint64_t AUTO_PREVIEW_SOLID = 64ull * 1024 * 1024;        // a solid archive: all of it may be needed
	inline LPCTSTR LoadingText() { return Loc::T("common.loading", L"Loading..."); }

	// the folder that was shown when an archive was closed, while VinaText runs (never written to the disk)
	std::map<std::wstring, std::wstring>& LastFolders()
	{
		static std::map<std::wstring, std::wstring> folders;
		return folders;
	}

	// masked prompt; the text goes into an Archive::Secret and is cleared everywhere else
	class CArchivePasswordDlg : public CDlgBase
	{
	public:
		CArchivePasswordDlg(CWnd* pParent, const CString& strText) : CDlgBase(IDD_PDF_PASSWORD, pParent), m_strText(strText) {}
		Archive::SecretPtr m_password;
	protected:
		virtual BOOL OnInitDialog()
		{
			CDlgBase::OnInitDialog();
			SetDlgItemText(IDC_PDF_PASSWORD_LABEL, m_strText);
			SendDlgItemMessage(IDC_PDF_PASSWORD_EDIT, EM_LIMITTEXT, 1023, 0);
			GetDlgItem(IDC_PDF_PASSWORD_EDIT)->SetFocus();
			return FALSE;
		}
		virtual void OnOK()
		{
			wchar_t text[1024] = {};
			const UINT n = ::GetDlgItemTextW(m_hWnd, IDC_PDF_PASSWORD_EDIT, text, _countof(text));
			m_password = std::make_shared<Archive::Secret>(text, n);
			::SecureZeroMemory(text, sizeof(text));
			SetDlgItemText(IDC_PDF_PASSWORD_EDIT, _T(""));
			CDlgBase::OnOK();
		}
		CString m_strText;
	};

	class CArchiveProbeCmdUI : public CCmdUI
	{
	public:
		BOOL m_bEnabled = FALSE;
		virtual void Enable(BOOL bOn = TRUE) override { m_bEnabled = bOn; m_bEnableChanged = TRUE; }
		virtual void SetCheck(int) override {}
		virtual void SetRadio(BOOL) override {}
		virtual void SetText(LPCTSTR) override {}
	};
}

// for the tests (tests/archive/app_test.py), also in Release builds: the state of the tab and the viewer's own commands
static const UINT WM_TEST_ARCHIVE = ::RegisterWindowMessage(_T("VinaText.Test.Archive"));

void ArchiveViewer::Sink::Post(std::function<void(CArchiveView&)> f)
{
	std::lock_guard<std::mutex> lock(mutex);
	if (closed) return;
	results.push_back(std::move(f));
	if (!posted)
	{
		posted = true;
		::PostMessage(hWnd, WM_ARCHIVE_RESULTS, 0, 0);
	}
}

IMPLEMENT_DYNCREATE(CArchiveView, CViewBase)

BEGIN_MESSAGE_MAP(CArchiveView, CViewBase)
	ON_WM_CREATE()
	ON_WM_DESTROY()
	ON_WM_SIZE()
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_SETFOCUS()
	ON_WM_TIMER()
	ON_WM_LBUTTONDOWN()
	ON_WM_LBUTTONUP()
	ON_WM_MOUSEMOVE()
	ON_WM_SETCURSOR()
	ON_WM_CONTEXTMENU()
	ON_MESSAGE(ArchiveViewer::WM_ARCHIVE_RESULTS, &CArchiveView::OnResults)
	ON_REGISTERED_MESSAGE(WM_TEST_ARCHIVE, &CArchiveView::OnTestQuery)
	ON_BN_CLICKED(ArchiveViewer::ID_BUTTON1, &CArchiveView::OnButton)
	ON_BN_CLICKED(ArchiveViewer::ID_BUTTON2, &CArchiveView::OnButton2)
	ON_NOTIFY(LVN_GETDISPINFO, ArchiveViewer::ID_LIST, &CArchiveView::OnGetDispInfo)
	ON_NOTIFY(LVN_ODFINDITEM, ArchiveViewer::ID_LIST, &CArchiveView::OnFindItem)
	ON_NOTIFY(LVN_ITEMCHANGED, ArchiveViewer::ID_LIST, &CArchiveView::OnItemChanged)
	ON_NOTIFY(LVN_ODSTATECHANGED, ArchiveViewer::ID_LIST, &CArchiveView::OnItemChanged)
	ON_NOTIFY(LVN_ITEMACTIVATE, ArchiveViewer::ID_LIST, &CArchiveView::OnItemActivate)
	ON_NOTIFY(LVN_COLUMNCLICK, ArchiveViewer::ID_LIST, &CArchiveView::OnColumnClick)
	ON_NOTIFY(TVN_ITEMEXPANDING, ArchiveViewer::ID_TREE, &CArchiveView::OnTreeExpanding)
	ON_NOTIFY(TVN_SELCHANGED, ArchiveViewer::ID_TREE, &CArchiveView::OnTreeSelChanged)
	ON_COMMAND_RANGE(ID_ARCHIVE_FIRST_COMMAND, ID_ARCHIVE_LAST_COMMAND, &CArchiveView::OnCommandRange)
	ON_UPDATE_COMMAND_UI_RANGE(ID_ARCHIVE_FIRST_COMMAND, ID_ARCHIVE_LAST_COMMAND, &CArchiveView::OnUpdateCommandRange)
	ON_COMMAND(ID_EDIT_COPY, &CArchiveView::OnEditCopy)
	ON_UPDATE_COMMAND_UI(ID_EDIT_COPY, &CArchiveView::OnUpdateEditCopy)
	ON_COMMAND(ID_EDIT_SELECT_ALL, &CArchiveView::OnEditSelectAll)
	ON_UPDATE_COMMAND_UI(ID_EDIT_SELECT_ALL, &CArchiveView::OnUpdateEnabled)
	ON_COMMAND(ID_QUICK_SEARCH, &CArchiveView::OnFind)
	ON_UPDATE_COMMAND_UI(ID_QUICK_SEARCH, &CArchiveView::OnUpdateEnabled)
	ON_UPDATE_COMMAND_UI(ID_FILE_PRINT, &CArchiveView::OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_FILE_PRINT_PREVIEW, &CArchiveView::OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_ENCODING, &CArchiveView::OnUpdateIndicatorKind)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_CURRENT_LANGUAGE, &CArchiveView::OnUpdateIndicatorCount)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_CARET_INFO, &CArchiveView::OnUpdateIndicatorEmpty)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_MATCHEDS, &CArchiveView::OnUpdateIndicatorEmpty)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_EDITOR_MODE, &CArchiveView::OnUpdateIndicatorEmpty)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_INDENTATION, &CArchiveView::OnUpdateIndicatorEmpty)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_EDITOR_EOL, &CArchiveView::OnUpdateIndicatorEmpty)
	ON_REGISTERED_MESSAGE(LanguageUI::WM_CHANGED, &CArchiveView::OnLanguageChanged)
END_MESSAGE_MAP()

LRESULT CArchiveView::OnLanguageChanged(WPARAM, LPARAM)
{
	if (!m_list.GetSafeHwnd()) return 0;
	UpdateBars();
	UpdateAddress();
	UpdateMessage();
	UpdatePreview();
	RecalcLayout();
	return 0;
}

CArchiveView::CArchiveView() {}

CArchiveView::~CArchiveView() {}

// ================================================================================================ window

int CArchiveView::OnCreate(LPCREATESTRUCT lpCreateStruct)
{
	if (CViewBase::OnCreate(lpCreateStruct) == -1) return -1;
	m_sink = std::make_shared<ArchiveViewer::Sink>();
	m_sink->hWnd = m_hWnd;
	m_bTree = AppSettingMgr.m_bArchiveShowTree != FALSE;
	m_bPreview = AppSettingMgr.m_bArchiveShowPreview != FALSE;
	m_sort.column = static_cast<Column>((std::max)(0, (std::min)(static_cast<int>(Column::Crc), AppSettingMgr.m_nArchiveSortColumn)));
	m_sort.descending = AppSettingMgr.m_bArchiveSortDescending != FALSE;
	if (!CreateParts()) return -1;
	SetTimer(ArchiveViewer::TIMER_FILE, 3000, nullptr);
	return 0;
}

void CArchiveView::OnDestroy()
{
	for (JobPtr* p : { &m_loadJob, &m_listJob, &m_previewJob, &m_openJob }) CancelJob(*p);
	{
		std::lock_guard<std::mutex> lock(m_sink->mutex);
		m_sink->closed = true;
		m_sink->results.clear();
	}
	RememberFolder();
	if (m_tree.GetSafeHwnd()) m_tree.SetImageList(nullptr, TVSIL_NORMAL);   // the icons belong to the icon manager
	m_password.reset();
	m_reader.reset();   // a task that still uses it keeps its own reference until it stops
	CViewBase::OnDestroy();
}

void CArchiveView::OnInitialUpdate()
{
	if (m_bInitialized)
	{
		StartLoad(m_password);   // the main window calls this for "Reload"
		return;
	}
	m_bInitialized = true;
	CViewBase::OnInitialUpdate();
	ArchiveViewer::ApplyCacheLimits();
	StartLoad(nullptr);
}

LRESULT CArchiveView::OnResults(WPARAM, LPARAM)
{
	std::vector<std::function<void(CArchiveView&)>> results;
	{
		std::lock_guard<std::mutex> lock(m_sink->mutex);
		results.swap(m_sink->results);
		m_sink->posted = false;
	}
	const std::shared_ptr<ArchiveViewer::Sink> sink = m_sink;
	for (auto& f : results)
	{
		f(*this);
		if (sink->closed) return 0;   // a question was asked, and the tab was closed while it was open
	}
	return 0;
}

void CArchiveView::CancelJob(JobPtr& job)
{
	if (job) job->cancel->store(true);
	job.reset();
}

void CArchiveView::RememberFolder()
{
	if (!m_index || m_state != State::Ready || !GetArchiveDocument()) return;
	if (LastFolders().size() > 1000) LastFolders().clear();
	LastFolders()[GetArchiveDocument()->ArchivePath()] = m_index->FolderPath(m_folder);
}

// ================================================================================================ loading

void CArchiveView::StartLoad(const Archive::SecretPtr& password)
{
	CArchiveDoc* pDoc = GetArchiveDocument();
	if (!pDoc) return;
	for (JobPtr* p : { &m_loadJob, &m_listJob, &m_previewJob, &m_openJob }) CancelJob(*p);
	RememberFolder();
	if (m_generation) VirtualFile::Cache::Instance().RemoveArchive(pDoc->ArchivePath());
	m_generation = ArchiveViewer::NextGeneration();
	m_state = State::Loading;
	m_failure = Archive::Status();
	m_bChanged = false;
	m_bMessageClosed = false;
	m_verified.clear();
	const JobPtr job = std::make_shared<Job>();
	m_loadJob = job;
	SetTimer(ArchiveViewer::TIMER_PROGRESS, 150, nullptr);

	Archive::Input input;
	const VirtualFile::FilePtr entry = pDoc->GetVirtualFile() ? pDoc->GetVirtualFile() : VirtualFile::Find(pDoc->GetPathName());
	if (entry) { input.path = entry->name; input.memory = entry->bytes; }
	else input.path = pDoc->ArchivePath();
	Archive::OpenOptions options;
	options.limits = ArchiveViewer::CurrentLimits();
	options.cancel = job->cancel;
	options.password = password;
	options.progress = [job](uint64_t done, uint64_t total) { job->done = done; job->total = total; };
	const uint32_t generation = m_generation;
	const std::shared_ptr<ArchiveViewer::Sink> sink = m_sink;
	ArchiveViewer::Submit([sink, input, options, generation, password]()
	{
		const auto t0 = std::chrono::steady_clock::now();
		Archive::Status st;
		std::shared_ptr<Archive::Reader> reader;
		try { reader = Archive::Reader::Open(input, options, st); }
		catch (const std::bad_alloc&) { reader.reset(); st.Set(Archive::Error::OutOfMemory, Archive::ErrorText(Archive::Error::OutOfMemory)); }
		const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
		sink->Post([generation, reader, st, password, ms](CArchiveView& v) { v.OnOpened(generation, reader, st, password, ms); });
	});
	UpdateMessage();
	UpdateBars();
	UpdateStatus();
	Invalidate(FALSE);
}

void CArchiveView::OnOpened(uint32_t generation, const std::shared_ptr<Archive::Reader>& reader, const Archive::Status& st, const Archive::SecretPtr& password, double ms)
{
	if (generation != m_generation || m_state != State::Loading) return;   // loaded again, or cancelled
	m_loadJob.reset();
	KillTimer(ArchiveViewer::TIMER_PROGRESS);
	// the rows belong to the previous index
	m_list.SetItemCountEx(0);
	m_rows.clear();
	m_folder = 0;
	m_history.clear();
	m_nHistory = 0;
	if (!reader)
	{
		m_failure = st;
		const bool bPassword = st.error == Archive::Error::PasswordRequired || st.error == Archive::Error::WrongPassword;
		m_state = bPassword ? State::NeedsPassword : State::Failed;
		m_index.reset();
		m_reader.reset();
		m_password.reset();
		FillTree();
		UpdateMessage();
		UpdateBars();
		UpdateStatus();
		Invalidate(FALSE);
		Log::Writef(Log::Level::Info, Log::Component::Archive, _T("An archive was not opened (reason %d)."), static_cast<int>(st.error));
		// asked at once in the tab the user looks at; another tab shows its button
		CMDIFrameWnd* pMain = DYNAMIC_DOWNCAST(CMDIFrameWnd, AfxGetMainWnd());
		if (bPassword && pMain && pMain->MDIGetActive() == GetParentFrame() && pMain->IsWindowEnabled()) OnButton2();
		return;
	}
	m_reader = reader;
	m_index = reader->GetIndex();
	m_password = password;
	m_dLoadMs = ms;
	++m_nLoads;
	m_state = State::Ready;
	Log::Writef(Log::Level::Info, Log::Component::Archive, _T("%s opened: %u files, %u folders, %.0f ms."), Archive::KindName(m_index->props.kind), m_index->FileCount(), m_index->FolderCount(), ms);
	// the folder shown before (reload), or the last time this archive was open
	uint32_t folder = 0;
	auto last = LastFolders().find(GetArchiveDocument()->ArchivePath());
	if (last != LastFolders().end() && (m_nLoads > 1 || AppSettingMgr.m_bArchiveRestoreFolder))
	{
		const uint32_t found = m_index->FindFolder(last->second);
		if (found != Archive::None32) folder = found;
	}
	const bool bSearch = m_bSearch;
	const Archive::Query query = m_query;
	CString strSearch;
	m_search.GetWindowText(strSearch);
	FillTree();
	UpdateMessage();
	Navigate(folder, true);
	if (bSearch)
	{
		// reloaded while results were shown: the same search again
		m_query = query;
		m_search.SetWindowText(strSearch);
		ApplySearch();
	}
	Invalidate(FALSE);
	if (::GetFocus() == m_hWnd || ::GetFocus() == m_button.m_hWnd) m_list.SetFocus();
}

Archive::SecretPtr CArchiveView::AskPassword(bool bRetry, bool bEntry, const CString& strName)
{
	if (m_bAsking) return nullptr;
	m_bAsking = true;
	const CString strArchive(::PathFindFileName(GetArchiveDocument()->DisplayPath().c_str()));
	CString s = bRetry ? Loc::T("archive.the_password_is_wrong_2", L"The password is wrong. ") : _T("");
	if (bEntry) s += Loc::F("archive.enter_the_password_of_in_it_is_kept_in", L"Enter the password of \"{1}\" in {2}. It is kept in memory until the tab is closed.", (LPCTSTR)strName, (LPCTSTR)strArchive);
	else s += Loc::F("archive.enter_the_password_to_open", L"Enter the password to open\n{1}", (LPCTSTR)strArchive);
	const std::shared_ptr<ArchiveViewer::Sink> sink = m_sink;
	CArchivePasswordDlg dlg(AfxGetMainWnd(), s);
	const INT_PTR answer = dlg.DoModal();
	if (sink->closed) return nullptr;   // the tab was closed meanwhile: nothing of this view may be used
	m_bAsking = false;
	return answer == IDOK ? dlg.m_password : nullptr;
}

void CArchiveView::OnButton()
{
	if (m_state != State::Loading) { StartLoad(nullptr); return; }
	CancelJob(m_loadJob);
	KillTimer(ArchiveViewer::TIMER_PROGRESS);
	m_state = State::Failed;
	m_failure = Archive::Status();
	m_failure.Set(Archive::Error::Cancelled, Archive::ErrorText(Archive::Error::Cancelled));
	RecalcLayout();
	UpdateBars();
	UpdateStatus();
	Invalidate(FALSE);
}

void CArchiveView::OnButton2()
{
	if (m_state != State::NeedsPassword) return;
	const std::shared_ptr<ArchiveViewer::Sink> sink = m_sink;
	const uint32_t generation = m_generation;
	const Archive::SecretPtr answer = AskPassword(m_failure.error == Archive::Error::WrongPassword, false, CString());
	if (sink->closed || !answer || generation != m_generation) return;
	StartLoad(answer);
}

int CArchiveView::WatchFileSystemState()
{
	CheckFile();
	return 0;
}

// the file is looked at on another thread: a network drive that does not answer must not stop the window
void CArchiveView::CheckFile()
{
	CArchiveDoc* pDoc = GetArchiveDocument();
	if (!pDoc || pDoc->IsVirtual() || !m_reader || m_state != State::Ready || m_bChanged || m_bCheckingFile) return;
	m_bCheckingFile = true;
	const std::shared_ptr<Archive::Reader> reader = m_reader;
	const std::shared_ptr<ArchiveViewer::Sink> sink = m_sink;
	const uint32_t generation = m_generation;
	ArchiveViewer::Submit([reader, sink, generation]()
	{
		const bool bSame = reader->IsUnchanged();
		sink->Post([bSame, generation](CArchiveView& v)
		{
			v.m_bCheckingFile = false;
			if (!bSame && generation == v.m_generation) v.MarkChanged();
		});
	});
}

void CArchiveView::MarkChanged()
{
	if (m_bChanged) return;
	m_bChanged = true;
	m_bMessageClosed = false;
	CancelJob(m_previewJob);
	CancelJob(m_openJob);
	VirtualFile::Cache::Instance().RemoveArchive(GetArchiveDocument()->ArchivePath());
	Log::Write(Log::Level::Info, Log::Component::Archive, L"An open archive was changed by another program.");
	UpdateMessage();
	UpdateStatus();
}

// ================================================================================================ entries

void CArchiveView::OpenRow(const Row& row)
{
	if (!m_index) return;
	if (row.folder) { Navigate(row.id, true); return; }
	RequestEntry(row.id, Purpose::Tab, true);
}

// Decompresses one entry for the pane or a tab. bExplicit: the user asked for it (a question may be shown); without it
// only small entries are decompressed, because they were selected.
void CArchiveView::RequestEntry(uint32_t position, Purpose purpose, bool bExplicit, bool bRetryPassword)
{
	CArchiveDoc* pDoc = GetArchiveDocument();
	if (!pDoc || !m_index || !m_reader || m_state != State::Ready || position >= m_index->Entries().size()) return;
	const Archive::Entry& e = m_index->At(position);
	const CString strName(e.name.c_str());
	const Archive::Content content = Archive::ContentFromName(e.name);
	const bool bTab = purpose == Purpose::Tab;
	const Archive::Limits limits = ArchiveViewer::CurrentLimits();
	auto note = [&](const CString& strNote)
	{
		CancelJob(m_previewJob);
		m_preview.Show(strName, ShortInformation(Row{ position, false }), strNote);
	};
	auto refuse = [&](const char* id, const CString& strNote)
	{
		if (bTab) Msg::Show(id, { { L"file", strName } });
		else note(strNote);
	};
	if (m_bChanged)
	{
		if (bTab) Msg::Show("Archive.File.Changed", { { L"file", CString(::PathFindFileName(pDoc->GetPathName())) } });
		else note(Loc::T("archive.the_archive_was_changed_press_f5_to_read_it", L"The archive was changed. Press F5 to read it again."));
		return;
	}
	if (e.Has(Archive::Link) || e.Has(Archive::Special)) { refuse("Archive.Preview.Link", Loc::T("archive.a_link_or_special_entry_it_is_shown_never", L"A link or special entry: it is shown, never followed.")); return; }
	// programs, installers and shortcuts: what they are is shown, they are not opened and never run
	if (content == Archive::Content::Executable) { refuse("Archive.Preview.Program", Loc::T("archive.programs_and_installers_are_not_opened", L"Programs and installers are not opened. VinaText never runs anything from an archive.")); return; }
	const bool bMedia = PathUtils::IsMediaFile(strName) != FALSE;
	const bool bNested = Archive::KindFromPath(e.name) != Archive::Kind::Unknown;
	if (bNested && pDoc->Depth() >= limits.maxNestedDepth) { refuse("Archive.Nested.TooDeep", Loc::T("archive.archives_inside_archives_are_not_opened_any", L"Archives inside archives are not opened any deeper (Settings > Archive Viewer).")); return; }
	const bool bLight = content == Archive::Content::Text || content == Archive::Content::Markdown || content == Archive::Content::Image || content == Archive::Content::Other;
	if (!bTab && (bMedia || bNested || !bLight)) { note(Loc::T("archive.press_enter_or_double_click_to_open_it_in", L"Press Enter or double-click to open it in a read-only tab.")); return; }
	const uint64_t limit = bMedia ? limits.maxTempBytes : limits.maxEntryBytes;
	if (e.Has(Archive::HasSize) && e.size > limit)
	{
		if (bTab) Msg::Show("Archive.Preview.TooLarge", { { L"file", strName }, { L"size", CString(Archive::FormatSize(e.size).c_str()) }, { L"limit", CString(Archive::FormatSize(limit).c_str()) } });
		else note(Loc::T("archive.larger_than_the_limit_for_previews_settings", L"Larger than the limit for previews (Settings > Archive Viewer)."));
		return;
	}
	const std::wstring docPath = VirtualFile::MakeDocPath(pDoc->ArchivePath(), m_generation, e.index, e.name);
	VirtualFile::FilePtr ready = VirtualFile::Cache::Instance().Get(docPath);
	if (!ready) ready = VirtualFile::Find(docPath.c_str());   // an open tab has it
	if (ready)
	{
		CancelJob(bTab ? m_openJob : m_previewJob);
		if (bTab) ArchiveViewer::OpenEntry(ready);
		else ShowInPane(position, ready);
		return;
	}
	if (!bExplicit)
	{
		const bool bSolid = e.Has(Archive::Solid) || m_index->props.solid;
		if (!e.Has(Archive::HasSize) || e.size > AUTO_PREVIEW_BYTES || (bSolid && m_index->TotalSize() > AUTO_PREVIEW_SOLID))
		{
			note(Loc::T("archive.press_space_to_load_the_preview", L"Press Space to load the preview."));
			return;
		}
	}
	if (e.Has(Archive::Encrypted))
	{
		const std::shared_ptr<ArchiveViewer::Sink> sink = m_sink;
		const uint32_t generation = m_generation;
		if (!m_password || bRetryPassword)
		{
			if (!bExplicit) { note(Loc::T("archive.this_entry_is_encrypted_press_space_to_enter", L"This entry is encrypted. Press Space to enter the password.")); return; }
			const Archive::SecretPtr answer = AskPassword(bRetryPassword, true, strName);
			if (sink->closed || !answer || generation != m_generation) return;
			m_password = answer;
		}
		if (bMedia && IDYES != Msg::Show("Archive.Encrypted.TempFile", { { L"file", strName } })) return;
		if (sink->closed || generation != m_generation) return;
	}

	CancelJob(m_previewJob);   // the newest request counts
	if (bTab) CancelJob(m_openJob);
	const JobPtr job = std::make_shared<Job>();
	job->what = Loc::F("archive.decompressing", L"Decompressing {1}", strName);
	job->total = e.Has(Archive::HasSize) ? e.size : 0;
	(bTab ? m_openJob : m_previewJob) = job;
	SetTimer(ArchiveViewer::TIMER_PROGRESS, 150, nullptr);
	if (!bTab) m_preview.Show(strName, ShortInformation(Row{ position, false }), LoadingText());

	auto file = std::make_shared<VirtualFile::File>();
	file->docPath = docPath;
	file->name = e.name;
	file->innerPath = m_index->PathOf(e);
	file->archivePath = pDoc->ArchivePath();
	file->archiveDisplay = pDoc->DisplayPath();
	file->modified = e.modified;
	file->archiveIndex = e.index;
	file->depth = pDoc->Depth() + 1;
	file->encrypted = e.Has(Archive::Encrypted) || m_index->props.headersEncrypted || (pDoc->IsVirtual() && pDoc->GetVirtualFile()->encrypted);
	file->budget = pDoc->Budget();
	// archives inside archives draw on one budget, however deep they are
	const VirtualFile::BudgetPtr budget = pDoc->IsVirtual() || bNested ? file->budget : nullptr;
	const uint64_t expected = e.Has(Archive::HasSize) ? e.size : 0;
	const std::wstring extension = Archive::ExtensionOf(e.name);
	Archive::ExtractOptions options;
	options.maxBytes = limit;
	options.cancel = job->cancel;
	options.password = m_password;
	options.progress = [job](uint64_t done, uint64_t total) { job->done = done; if (total) job->total = total; };
	const std::shared_ptr<Archive::Reader> reader = m_reader;
	const std::shared_ptr<ArchiveViewer::Sink> sink = m_sink;
	const uint32_t generation = m_generation;
	ArchiveViewer::Submit([=]()
	{
		const wchar_t* const overBudget = Loc::T("archive.the_archives_inside_this_archive_are_larger", L"The archives inside this archive are larger than the safety limit together.");
		Archive::Status st;
		VirtualFile::FilePtr result;
		try
		{
			if (budget && expected && budget->used + expected > budget->limit) st.Set(Archive::Error::LimitExceeded, overBudget);
			else if (bMedia)
			{
				const std::shared_ptr<VirtualFile::TempFile> temp = VirtualFile::TempFile::Create(extension, expected, st);
				if (temp && reader->Extract(file->archiveIndex, [&temp](const void* data, size_t size) { return temp->Write(data, size); }, options, st))
				{
					if (temp->Finish()) { file->size = temp->Size(); file->temp = temp; result = file; }
					else st.Set(Archive::Error::TempFailed, Archive::ErrorText(Archive::Error::TempFailed));
				}
			}
			else
			{
				Archive::Bytes bytes;
				const bool bOk = reader->ExtractToMemory(file->archiveIndex, options, bytes, st);
				file->size = bytes.size();
				file->bytes = VirtualFile::MakeBytes(std::move(bytes), file->encrypted);
				if (bOk) result = file;
			}
			if (result && budget && !budget->Take(file->size)) { result.reset(); st.Set(Archive::Error::LimitExceeded, overBudget); }
		}
		catch (const std::bad_alloc&) { result.reset(); st.Set(Archive::Error::OutOfMemory, Archive::ErrorText(Archive::Error::OutOfMemory)); }
		sink->Post([generation, position, purpose, job, result, st](CArchiveView& v) { v.OnExtracted(generation, position, purpose, job, result, st); });
	});
	UpdateBars();
	UpdateStatus();
}

void CArchiveView::OnExtracted(uint32_t generation, uint32_t position, Purpose purpose, const JobPtr& job, const VirtualFile::FilePtr& file, const Archive::Status& st)
{
	JobPtr& slot = purpose == Purpose::Tab ? m_openJob : m_previewJob;
	if (generation != m_generation || slot != job || !m_index) return;   // an older request: dropped with its data
	slot.reset();
	if (!m_openJob && !m_previewJob && !m_loadJob) KillTimer(ArchiveViewer::TIMER_PROGRESS);
	UpdateBars();
	UpdateStatus();
	const Archive::Entry& e = m_index->At(position);
	const CString strName(e.name.c_str());
	if (file)
	{
		if (e.Has(Archive::HasCrc)) m_verified.insert(e.index);
		VirtualFile::Register(file);
		VirtualFile::Cache::Instance().Put(file);
		if (purpose == Purpose::Tab) ArchiveViewer::OpenEntry(file);
		else ShowInPane(position, file);
		return;
	}
	if (st.error == Archive::Error::Cancelled) return;
	if (st.error == Archive::Error::Changed) { MarkChanged(); return; }
	Log::Writef(Log::Level::Info, Log::Component::Archive, _T("An entry was not decompressed (reason %d)."), static_cast<int>(st.error));
	if (st.error == Archive::Error::WrongPassword || st.error == Archive::Error::PasswordRequired)
	{
		m_password.reset();
		if (purpose == Purpose::Tab) { RequestEntry(position, purpose, true, true); return; }
	}
	if (purpose == Purpose::Tab) Msg::Show("Archive.Entry.Failed", { { L"file", strName }, { L"reason", CString(st.detail.c_str()) } });
	else m_preview.Show(strName, ShortInformation(Row{ position, false }), st.detail.c_str());
}

// the selected entry, after a short pause
void CArchiveView::UpdatePreview()
{
	UpdateStatus();
	if (!m_bPreview || m_state != State::Ready || !m_index) return;
	const UINT n = m_list.GetSelectedCount();
	const Row* pRow = n == 1 ? CurrentRow() : nullptr;
	if (!pRow)
	{
		CancelJob(m_previewJob);
		CString s = Loc::T("archive.preview", L"Preview");
		if (n > 1) s = Loc::F("archive.items_selected", L"{1} items selected", n);
		m_preview.Show(s, _T(""), n > 1 ? _T("") : Loc::T("archive.select_an_entry_to_see_what_is_in_it", L"Select an entry to see what is in it."));
		return;
	}
	if (pRow->folder)
	{
		CancelJob(m_previewJob);
		m_preview.Show(m_index->Folders()[pRow->id].name.c_str(), ShortInformation(*pRow), _T(""));
		return;
	}
	RequestEntry(pRow->id, Purpose::Pane, false);
}

void CArchiveView::ShowInPane(uint32_t position, const VirtualFile::FilePtr& file)
{
	const Archive::Entry& e = m_index->At(position);
	const CString strName(e.name.c_str()), strInfo = ShortInformation(Row{ position, false });
	if (!file->bytes) { m_preview.Show(strName, strInfo, _T("")); return; }
	if (Archive::ContentFromName(e.name) == Archive::Content::Image)
	{
		m_preview.Show(strName, strInfo, LoadingText());
		const JobPtr job = std::make_shared<Job>();
		m_previewJob = job;
		const std::shared_ptr<ArchiveViewer::Sink> sink = m_sink;
		const uint32_t generation = m_generation;
		ArchiveViewer::Submit([sink, job, file, position, generation]()
		{
			const UINT side = 1200;
			// "file" keeps the memory the decoder reads
			const Img::DecodeResult r = Img::Decode(file->docPath, UINT_MAX, 256ull * 1024 * 1024);
			Img::PixelsPtr pixels = r.pixels;
			if (pixels && (pixels->width > side || pixels->height > side))
			{
				const double k = (std::min)(static_cast<double>(side) / pixels->width, static_cast<double>(side) / pixels->height);
				pixels = Img::Resize(*pixels, (std::max)(1u, static_cast<UINT>(pixels->width * k)), (std::max)(1u, static_cast<UINT>(pixels->height * k)), 1);
			}
			const std::wstring error = r.error;
			sink->Post([job, pixels, error, position, generation](CArchiveView& v)
			{
				if (v.m_previewJob != job || generation != v.m_generation) return;
				v.m_previewJob.reset();
				if (pixels) v.m_preview.ShowImage(pixels);
				else v.m_preview.Show(v.m_index->At(position).name.c_str(), v.ShortInformation(Row{ position, false }), error.c_str());
				v.UpdateBars();
			});
		});
		return;
	}
	if (Archive::LooksBinary(file->bytes->data(), file->bytes->size())) { m_preview.Show(strName, strInfo, Loc::T("archive.there_is_no_preview_for_this_type_of_file", L"There is no preview for this type of file.")); return; }
	m_preview.Show(strName, strInfo, _T(""));
	m_preview.ShowText(CString(Archive::DecodeText(file->bytes->data(), file->bytes->size(), 256 * 1024).c_str()));
}

// ================================================================================================ commands

bool CArchiveView::IsCommandEnabled(UINT nID) const
{
	const bool bReady = m_state == State::Ready && m_index;
	const Row* pRow = bReady ? CurrentRow() : nullptr;
	switch (nID)
	{
	case ID_ARCHIVE_BACK: return bReady && (m_nHistory > 0 || m_bSearch);
	case ID_ARCHIVE_FORWARD: return bReady && m_nHistory + 1 < m_history.size();
	case ID_ARCHIVE_PARENT: case ID_ARCHIVE_ROOT: return bReady && (m_folder != 0 || m_bSearch);
	case ID_ARCHIVE_REFRESH: return m_state != State::Loading;
	case ID_ARCHIVE_CANCEL: return m_loadJob || m_openJob || m_previewJob || m_listJob;
	case ID_ARCHIVE_OPEN: case ID_ARCHIVE_COPY_NAME: case ID_ARCHIVE_COPY_PATH: case ID_ARCHIVE_COPY_INFO: return pRow != nullptr;
	case ID_ARCHIVE_PREVIEW: case ID_ARCHIVE_OPEN_TAB: return pRow && !pRow->folder;
	case ID_ARCHIVE_GO_TO_ENTRY: return pRow && m_bSearch;
	case ID_ARCHIVE_TOGGLE_TREE: case ID_ARCHIVE_TOGGLE_PREVIEW: case ID_ARCHIVE_CLOSE_MESSAGE: return true;
	case ID_ARCHIVE_EXPAND: case ID_ARCHIVE_COLLAPSE: return bReady && m_bTree;
	}
	return bReady;
}

bool CArchiveView::IsCommandChecked(UINT nID) const
{
	switch (nID)
	{
	case ID_ARCHIVE_TOGGLE_TREE: return m_bTree;
	case ID_ARCHIVE_TOGGLE_PREVIEW: return m_bPreview;
	case ID_ARCHIVE_SEARCH_CASE: return m_query.matchCase;
	case ID_ARCHIVE_SEARCH_HERE: return !m_query.wholeArchive;
	case ID_ARCHIVE_SEARCH_TYPE: return m_query.filter != Archive::TypeFilter::All;
	}
	return false;
}

void CArchiveView::OnUpdateCommandRange(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(IsCommandEnabled(pCmdUI->m_nID));
	pCmdUI->SetCheck(IsCommandChecked(pCmdUI->m_nID) ? 1 : 0);
}

void CArchiveView::Execute(UINT nID)
{
	if (nID & ArchiveViewer::CRUMB_FLAG) { Navigate(nID & ~ArchiveViewer::CRUMB_FLAG, true); return; }   // a part of the path
	if (!IsCommandEnabled(nID)) return;
	const Row* pRow = CurrentRow();
	switch (nID)
	{
	case ID_ARCHIVE_BACK: if (!m_bSearch) --m_nHistory; Navigate(m_history[m_nHistory], false); break;
	case ID_ARCHIVE_FORWARD: ++m_nHistory; Navigate(m_history[m_nHistory], false); break;
	case ID_ARCHIVE_PARENT:
	{
		if (m_bSearch || m_folder == 0) { Navigate(m_folder, false); break; }
		const Row from{ m_folder, true };   // the folder left is selected
		Navigate(m_index->Folders()[m_folder].parent, true, &from);
		break;
	}
	case ID_ARCHIVE_ROOT: Navigate(0, true); break;
	case ID_ARCHIVE_REFRESH: StartLoad(m_password); break;
	case ID_ARCHIVE_CANCEL:
		if (m_state == State::Loading) { OnButton(); break; }
		for (JobPtr* p : { &m_openJob, &m_previewJob, &m_listJob }) CancelJob(*p);
		KillTimer(ArchiveViewer::TIMER_PROGRESS);
		if (m_preview.Note() == LoadingText()) m_preview.Show(Loc::T("archive.preview", L"Preview"), _T(""), Loc::T("common.cancelled", L"Cancelled."));
		UpdateStatus();
		break;
	case ID_ARCHIVE_SEARCH: m_search.SetFocus(); m_search.SetSel(0, -1); break;
	case ID_ARCHIVE_SEARCH_CLOSE: EndSearch(); FillList(); m_list.SetFocus(); break;
	case ID_ARCHIVE_SEARCH_CASE: m_query.matchCase = !m_query.matchCase; ApplySearch(); break;
	case ID_ARCHIVE_SEARCH_HERE: m_query.wholeArchive = !m_query.wholeArchive; ApplySearch(); break;
	case ID_ARCHIVE_SEARCH_TYPE: ShowTypeMenu(); break;
	case ID_ARCHIVE_GO_TO_ENTRY:
	{
		const Row row = *pRow;
		Navigate(row.folder ? m_index->Folders()[row.id].parent : m_index->At(row.id).parent, true, &row);
		m_list.SetFocus();
		break;
	}
	case ID_ARCHIVE_TOGGLE_TREE: m_bTree = !m_bTree; AppSettingMgr.m_bArchiveShowTree = m_bTree; RecalcLayout(); break;
	case ID_ARCHIVE_TOGGLE_PREVIEW:
		m_bPreview = !m_bPreview;
		AppSettingMgr.m_bArchiveShowPreview = m_bPreview;
		if (!m_bPreview) CancelJob(m_previewJob);
		RecalcLayout();
		UpdatePreview();
		break;
	case ID_ARCHIVE_OPEN: case ID_ARCHIVE_OPEN_TAB: { const Row row = *pRow; OpenRow(row); return; }   // another tab may be active now
	case ID_ARCHIVE_PREVIEW:
	{
		const uint32_t id = pRow->id;
		if (!m_bPreview) { m_bPreview = true; RecalcLayout(); }
		const std::shared_ptr<ArchiveViewer::Sink> sink = m_sink;
		RequestEntry(id, Purpose::Pane, true);
		if (sink->closed) return;
		break;
	}
	case ID_ARCHIVE_COPY_NAME: CopyText(JoinRows(false, false)); break;
	case ID_ARCHIVE_COPY_PATH: CopyText(JoinRows(true, false)); break;
	case ID_ARCHIVE_COPY_INFO: CopyText(JoinRows(false, true)); break;
	case ID_ARCHIVE_PROPERTIES:
		if (pRow) ArchiveViewer::ShowInformation(AfxGetMainWnd(), Loc::T("common.properties", L"Properties"), RowInformation(*pRow));
		else ArchiveViewer::ShowInformation(AfxGetMainWnd(), Loc::T("archive.archive_properties", L"Archive Properties"), ArchiveInformation());
		return;
	case ID_ARCHIVE_PROPERTIES_ARCHIVE: ArchiveViewer::ShowInformation(AfxGetMainWnd(), Loc::T("archive.archive_properties", L"Archive Properties"), ArchiveInformation()); return;
	case ID_ARCHIVE_EXPAND: case ID_ARCHIVE_COLLAPSE:
	{
		if (HTREEITEM hItem = TreeItemOf(pRow && pRow->folder ? pRow->id : m_folder, true))
		{
			if (nID == ID_ARCHIVE_EXPAND) { ExpandTree(hItem); m_tree.Expand(hItem, TVE_EXPAND); m_tree.EnsureVisible(hItem); }
			else m_tree.Expand(hItem, TVE_COLLAPSE);
		}
		break;
	}
	case ID_ARCHIVE_CLOSE_MESSAGE: m_bMessageClosed = true; UpdateMessage(); break;
	}
	UpdateBars();
}

CString CArchiveView::JoinRows(bool bPath, bool bInfo) const
{
	CString s;
	for (const Row& r : SelectedRows())
	{
		if (!s.IsEmpty()) s += bInfo ? _T("\r\n\r\n") : _T("\r\n");
		if (bInfo) { CString info = RowInformation(r); info.TrimRight(); s += info; }
		else if (bPath) s += r.folder ? m_index->FolderPath(r.id).c_str() : m_index->PathOf(m_index->At(r.id)).c_str();
		else s += r.folder ? m_index->Folders()[r.id].name.c_str() : m_index->At(r.id).name.c_str();
		if (s.GetLength() > 32 * 1024 * 1024) break;
	}
	return s;
}

void CArchiveView::CopyText(const CString& strText)
{
	if (!strText.IsEmpty()) CopyToClipboard(m_hWnd, strText);   // text only: never a file object
}

void CArchiveView::OnUpdateEditCopy(CCmdUI* pCmdUI) { pCmdUI->Enable(IsCommandEnabled(ID_ARCHIVE_COPY_NAME)); }

void CArchiveView::OnEditSelectAll()
{
	if (m_state == State::Ready) m_list.SetItemState(-1, LVIS_SELECTED, LVIS_SELECTED);
}

// ================================================================================================ keyboard, timers

BOOL CArchiveView::PreTranslateMessage(MSG* pMsg)
{
	if (pMsg->message != WM_KEYDOWN && pMsg->message != WM_SYSKEYDOWN) return CViewBase::PreTranslateMessage(pMsg);
	const bool bCtrl = (::GetKeyState(VK_CONTROL) & 0x8000) != 0, bShift = (::GetKeyState(VK_SHIFT) & 0x8000) != 0, bAlt = (::GetKeyState(VK_MENU) & 0x8000) != 0;
	const bool bPlain = !bCtrl && !bAlt, bCtrlOnly = bCtrl && !bAlt;
	const bool bInSearch = pMsg->hwnd == m_search.GetSafeHwnd(), bInText = pMsg->hwnd == m_preview.m_edit.GetSafeHwnd(), bInTree = pMsg->hwnd == m_tree.GetSafeHwnd();
	const UINT vk = static_cast<UINT>(pMsg->wParam);
	UINT nID = 0;
	bool bSwallow = false;
	if (bInSearch || bInText)
	{
		if (vk == VK_ESCAPE)
		{
			if (bInSearch && m_bSearch) Execute(ID_ARCHIVE_SEARCH_CLOSE);
			else m_list.SetFocus();
			return TRUE;
		}
		if (bInSearch && (vk == VK_RETURN || vk == VK_DOWN) && bPlain)
		{
			KillTimer(ArchiveViewer::TIMER_SEARCH);
			ApplySearch();
			if (!m_rows.empty() && FocusedRow() < 0) m_list.SetItemState(0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
			m_list.SetFocus();
			return TRUE;
		}
		// the boxes are not the archive: their own editing keys work there (the text of a preview is read-only)
		const bool bEditKey = (bCtrlOnly && (vk == 'V' || vk == 'X' || vk == 'Z' || vk == 'Y' || vk == 'A' || vk == 'C' || vk == VK_INSERT))
			|| (bPlain && (vk == VK_DELETE || vk == VK_BACK || vk == VK_SPACE || vk == VK_INSERT));
		if (bEditKey)
		{
			::TranslateMessage(pMsg);
			::DispatchMessage(pMsg);
			return TRUE;
		}
	}
	else if (bInTree && vk == VK_RETURN && !bAlt) { m_list.SetFocus(); return TRUE; }
	else switch (vk)
	{
	case VK_BACK: if (bPlain) nID = ID_ARCHIVE_PARENT; break;
	case VK_SPACE: if (bPlain && pMsg->hwnd == m_list.GetSafeHwnd()) nID = ID_ARCHIVE_PREVIEW; break;
	case VK_ESCAPE: nID = m_bSearch ? ID_ARCHIVE_SEARCH_CLOSE : ID_ARCHIVE_CANCEL; break;
	case 'C': if (bCtrlOnly) nID = bShift ? ID_ARCHIVE_COPY_PATH : ID_ARCHIVE_COPY_NAME; break;
	case VK_DELETE: case VK_INSERT: bSwallow = true; break;
	case 'X': case 'V': case 'Z': case 'Y': bSwallow = bCtrlOnly; break;
	}
	if (!nID && !bSwallow) switch (vk)
	{
	case 'F': if (bCtrlOnly && !bShift) nID = ID_ARCHIVE_SEARCH; break;
	case 'S': case 'H': bSwallow = bCtrlOnly; break;               // Save, Save As, Replace: nothing to change
	case VK_F2: bSwallow = bPlain && !bShift; break;               // Rename
	case VK_F3: case VK_F5:
		if (vk == VK_F5) { if (bPlain && !bShift) nID = ID_ARCHIVE_REFRESH; }
		else if (bPlain && m_bSearch && !m_rows.empty())
		{
			const int n = static_cast<int>(m_rows.size()), i = FocusedRow();
			const int next = i < 0 ? 0 : (i + (bShift ? n - 1 : 1)) % n;
			m_list.SetItemState(-1, 0, LVIS_SELECTED);
			m_list.SetItemState(next, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
			m_list.EnsureVisible(next, FALSE);
			return TRUE;
		}
		break;
	case VK_LEFT: if (bAlt) nID = ID_ARCHIVE_BACK; break;
	case VK_RIGHT: if (bAlt) nID = ID_ARCHIVE_FORWARD; break;
	case VK_UP: if (bAlt) nID = ID_ARCHIVE_PARENT; break;
	case VK_HOME: if (bAlt) nID = ID_ARCHIVE_ROOT; break;
	case VK_RETURN: if (bAlt) nID = ID_ARCHIVE_PROPERTIES; break;
	case VK_TAB:
		if (bPlain && m_state == State::Ready)
		{
			std::vector<CWnd*> order = { &m_list };
			if (m_bPreview && m_preview.HasText()) order.push_back(&m_preview.m_edit);
			order.push_back(&m_search);
			if (m_bTree) order.push_back(&m_tree);
			size_t i = 0;
			while (i < order.size() && order[i]->GetSafeHwnd() != pMsg->hwnd) ++i;
			order[i >= order.size() ? 0 : (i + (bShift ? order.size() - 1 : 1)) % order.size()]->SetFocus();
			return TRUE;
		}
		break;
	}
	if (nID) { Execute(nID); return TRUE; }
	return bSwallow ? TRUE : CViewBase::PreTranslateMessage(pMsg);
}

void CArchiveView::OnTimer(UINT_PTR nIDEvent)
{
	switch (nIDEvent)
	{
	case ArchiveViewer::TIMER_SEARCH: KillTimer(nIDEvent); if (m_state == State::Ready) ApplySearch(); return;
	case ArchiveViewer::TIMER_PREVIEW: KillTimer(nIDEvent); UpdatePreview(); UpdateBars(); return;
	case ArchiveViewer::TIMER_PROGRESS:
		if (!m_loadJob && !m_openJob && !m_previewJob) KillTimer(nIDEvent);
		UpdateStatus();
		return;
	case ArchiveViewer::TIMER_FILE:
		if (m_nThemeGeneration != ThemeMgr.Generation()) ApplyTheme();
		if (IsWindowVisible() && AfxGetMainWnd() && !AfxGetMainWnd()->IsIconic()) CheckFile();
		return;
	}
	CViewBase::OnTimer(nIDEvent);
}

void CArchiveView::OnSetFocus(CWnd* pOldWnd)
{
	CViewBase::OnSetFocus(pOldWnd);
	if (m_state == State::Ready && m_list.GetSafeHwnd()) m_list.SetFocus();
	CheckFile();
}

void CArchiveView::OnUpdateIndicatorKind(CCmdUI* pCmdUI)
{
	pCmdUI->SetText(Loc::F("office.read_only", L"{1} (read-only)", m_index ? Archive::KindName(m_index->props.kind) : Loc::T("archive.archive", L"Archive")));
	pCmdUI->Enable(TRUE);
}

void CArchiveView::OnUpdateIndicatorCount(CCmdUI* pCmdUI)
{
	pCmdUI->SetText(m_state == State::Ready ? StatusSummary() : CString());
	pCmdUI->Enable(TRUE);
}

// ================================================================================================ tests

LRESULT CArchiveView::OnTestQuery(WPARAM wParam, LPARAM lParam)
{
	auto hash = [](const CString& s) -> LRESULT
	{
		uint32_t h = 2166136261u;
		for (int i = 0; i < s.GetLength(); ++i) { h ^= static_cast<uint16_t>(s[i]); h *= 16777619u; }
		return h;
	};
	const Row* pRow = m_index && lParam >= 0 && lParam < static_cast<LPARAM>(m_rows.size()) ? &m_rows[lParam] : nullptr;
	switch (wParam)
	{
	case 0: return 0xA2C41E;                                             // this is an archive tab
	case 1: return static_cast<LRESULT>(m_state) | (m_bSearch ? 0x10 : 0) | (m_bChanged ? 0x20 : 0) | (m_bTree ? 0x40 : 0) | (m_bPreview ? 0x80 : 0)
		| (m_openJob ? 0x100 : 0) | (m_previewJob ? 0x200 : 0) | (m_listJob ? 0x400 : 0) | (m_message.IsWindowVisible() ? 0x800 : 0);
	case 2: return static_cast<LRESULT>(m_rows.size());
	case 3: return m_index ? static_cast<LRESULT>(m_index->FileCount()) : -1;
	case 4: return m_index ? static_cast<LRESULT>(m_index->FolderCount()) : -1;
	case 5: return static_cast<LRESULT>(m_failure.error);
	case 6: return m_index ? hash(m_index->FolderPath(m_folder).c_str()) : 0;
	case 7: return pRow ? hash(CellText(*pRow, Column::Name)) : 0;       // the name of a row
	case 8:                                                              // select a row
		if (!pRow) return 0;
		m_list.SetItemState(-1, 0, LVIS_SELECTED);
		m_list.SetItemState(static_cast<int>(lParam), LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
		return 1;
	case 9:                                                              // run a command of the viewer (as its toolbar does)
		if (lParam < ID_ARCHIVE_FIRST_COMMAND || lParam > ID_ARCHIVE_LAST_COMMAND || !IsCommandEnabled(static_cast<UINT>(lParam))) return 0;
		PostMessage(WM_COMMAND, lParam);
		return 1;
	case 10:                                                             // an application command: 1 enabled
	{
		CArchiveProbeCmdUI probe;
		probe.m_nID = static_cast<UINT>(lParam);
		probe.m_pOther = nullptr;
		probe.DoUpdate(AfxGetMainWnd(), TRUE);
		return probe.m_bEnabled ? 1 : 0;
	}
	case 11: return (m_preview.HasText() ? 1 : 0) | (m_preview.HasImage() ? 2 : 0) | (m_preview.Note().IsEmpty() ? 0 : 4);
	case 12: { CString s; m_preview.m_edit.GetWindowText(s); return hash(s); }
	case 13: return static_cast<LRESULT>(VirtualFile::Cache::Instance().MemoryBytes());
	case 14: return static_cast<LRESULT>(VirtualFile::Cache::Instance().DiskBytes());
	case 15: return static_cast<LRESULT>(VirtualFile::Temp::BytesOnDisk());
	case 16: return static_cast<LRESULT>(m_dLoadMs * 1000);              // microseconds
	case 17: return m_nLoads;
	case 18: m_sort = { static_cast<Column>(lParam & 0xFF), (lParam & 0x100) != 0 }; BuildColumns(); FillList(); return 1;
	case 19: return m_tree.GetCount();
	case 20: return ArchiveViewer::RunningTasks();
	case 21: return m_password ? 1 : 0;
	case 22: return pRow ? hash(CellText(*pRow, Column::Packed)) : 0;
	case 23: m_query.filter = static_cast<Archive::TypeFilter>((std::max)(static_cast<LPARAM>(0), (std::min)(static_cast<LPARAM>(7), lParam))); ApplySearch(); return 1;
	case 24: return pRow ? (pRow->folder ? 1 : 0) : -1;
	case 25: return Archive::Backend::IsLoaded() ? 1 : 0;
	case 26: return hash(m_preview.Note());
	case 27: return pRow ? IconOf(*pRow) : -1;
	}
	return 0;
}
