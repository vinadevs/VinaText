/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "../../VinaTextApp.h"
#include "../../MainFrm.h"
#include "../../EditorDoc.h"
#include "../../EditorView.h"
#include "../../AppUtil.h"
#include "../../AppSettings.h"
#include "../../FileIO.h"
#include "../../Log.h"
#include "../../Messages.h"
#include "../../PathUtil.h"
#include "../../TemporarySettings.h"
#include "afxdatarecovery.h"
#include "PromptStudioDoc.h"
#include "PromptStudioView.h"
#include "PromptControls.h"
#include "TemplateBrowser.h"
#include "TemplateDesigner.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

using PromptUI::N;
using PromptUI::W;

namespace
{
	constexpr size_t MAX_STEPS = 500, MAX_HISTORY_BYTES = 128u * 1024 * 1024;
	constexpr ULONGLONG TYPING_PAUSE_MS = 1500;

	// what the next new document starts with (OpenNewDocument has no parameter for it)
	std::unique_ptr<Prompt::Document>& Pending()
	{
		static std::unique_ptr<Prompt::Document> p;
		return p;
	}
	bool g_bOpenAsText = false;

	// MFC autosave writes "<autosave folder>\<32 hex digits>.<document file name>" (same rule as the other documents)
	bool IsMfcAutosaveTarget(const CString& strPath)
	{
		CDataRecoveryHandler* pHandler = AfxGetApp()->GetDataRecoveryHandler();
		if (!pHandler) return false;
		CString strFolder = pHandler->GetAutosavePath();
		strFolder.TrimRight(_T("\\/"));
		const int nSlash = strPath.ReverseFind(_T('\\'));
		if (strFolder.IsEmpty() || nSlash <= 0 || strPath.Left(nSlash).CompareNoCase(strFolder) != 0) return false;
		const CString strName = strPath.Mid(nSlash + 1);
		if (strName.GetLength() < 34 || strName[32] != _T('.')) return false;
		for (int i = 0; i < 32; ++i) if (!_istxdigit(strName[i])) return false;
		return true;
	}

	size_t Bytes(const Prompt::Document& d)
	{
		size_t n = 4096;
		for (const auto& c : d.context) n += c.text.size() + 256;
		for (const auto& s : d.sections) { n += s.body.size() + s.fields.size() * 400 + 256; for (const auto& v : s.values) n += 64 + (v.second.is<std::string>() ? v.second.get<std::string>().size() : v.second.is<picojson::array>() ? v.second.get<picojson::array>().size() * 100 : 0); }
		for (const auto& v : d.variables) n += v.value.size() + 128;
		return n;
	}
}

IMPLEMENT_DYNCREATE(CPromptStudioDoc, CBaseDoc)

BEGIN_MESSAGE_MAP(CPromptStudioDoc, CBaseDoc)
	ON_COMMAND(ID_FILE_SAVE, &CPromptStudioDoc::OnFileSave)
	ON_COMMAND(ID_FILE_SAVE_AS, &CPromptStudioDoc::OnFileSaveAs)
	ON_COMMAND(ID_FILE_SAVE_A_COPY_AS, &CPromptStudioDoc::OnFileSaveCopyAs)
	ON_UPDATE_COMMAND_UI(ID_FILE_SAVE, &CPromptStudioDoc::OnUpdateFileSave)
	ON_UPDATE_COMMAND_UI(ID_FILE_SAVE_AS, &CPromptStudioDoc::OnUpdateAlways)
	ON_UPDATE_COMMAND_UI(ID_FILE_SAVE_A_COPY_AS, &CPromptStudioDoc::OnUpdateAlways)
END_MESSAGE_MAP()

CPromptStudioDoc::CPromptStudioDoc() { ResetHistory(Prompt::BlankDocument()); }

CPromptStudioDoc::~CPromptStudioDoc() {}

CPromptStudioView* CPromptStudioDoc::GetPromptView() const
{
	POSITION pos = GetFirstViewPosition();
	return pos ? dynamic_cast<CPromptStudioView*>(GetNextView(pos)) : nullptr;
}

BOOL CPromptStudioDoc::OnNewDocument()
{
	if (!CBaseDoc::OnNewDocument()) return FALSE;
	ResetHistory(Pending() ? std::move(*Pending()) : PromptStudio::WithDefaults(Prompt::BlankDocument()));
	Pending().reset();
	// new prompts are told apart by the tab; the name stays until the prompt is saved
	const CString strName = SuggestedName();
	CString strTitle = strName;
	for (int n = 2; AppUtils::GetDocumentFromTitle(strTitle); ++n) strTitle.Format(_T("%s %d"), static_cast<LPCTSTR>(strName), n);
	SetTitle(strTitle);
	return TRUE;
}

bool CPromptStudioDoc::Read(LPCTSTR lpszPathName, CString& strError)
{
	std::string text, error;
	Prompt::Document d;
	if (!Prompt::ReadFileBytes(lpszPathName, text, error, Prompt::MAX_DOCUMENT_BYTES) || !Prompt::DocumentFromText(text, d, error))
	{
		strError = W(error);
		return false;
	}
	ResetHistory(std::move(d));
	m_bFromFile = true;
	return true;
}

BOOL CPromptStudioDoc::OnOpenDocument(LPCTSTR lpszPathName)
{
	// read before the tab exists: a damaged file leaves no empty tab
	TemporarySettings.m_bIsReloadByPreviewMode = FALSE;
	CString strError;
	CWaitCursor wait;
	if (!Read(lpszPathName, strError))
	{
		g_bOpenAsText = IDYES == Msg::Show("Prompt.Open.Failed", { { L"file", lpszPathName }, { L"reason", strError } });
		return FALSE;
	}
	m_strPathName = lpszPathName;
	UpdateFileStamp();
	SetModifiedFlag(FALSE);
	return TRUE;
}

bool CPromptStudioDoc::Reload()
{
	const CString strPath = GetPathName();
	CString strError;
	if (!Read(strPath, strError))
	{
		Msg::Show("Prompt.Reload.Failed", { { L"file", strPath }, { L"reason", strError } });
		return false;
	}
	UpdateFileStamp();
	UpdateTitleMarker();
	return true;
}

std::wstring CPromptStudioDoc::Folder() const
{
	const CString s = GetPathName();
	const int n = s.ReverseFind(_T('\\'));
	return n > 0 ? std::wstring(s.Left(n)) : std::wstring();
}

void CPromptStudioDoc::UpdateFileStamp()
{
	WIN32_FILE_ATTRIBUTE_DATA a;
	if (!::GetFileAttributesEx(m_strPathName, GetFileExInfoStandard, &a)) return;
	m_ftFile = a.ftLastWriteTime;
	m_nFileSize = (static_cast<ULONGLONG>(a.nFileSizeHigh) << 32) | a.nFileSizeLow;
}

bool CPromptStudioDoc::IsChangedOnDisk() const
{
	WIN32_FILE_ATTRIBUTE_DATA a;
	if (m_strPathName.IsEmpty() || !::GetFileAttributesEx(m_strPathName, GetFileExInfoStandard, &a)) return false;
	return ::CompareFileTime(&a.ftLastWriteTime, &m_ftFile) != 0 || ((static_cast<ULONGLONG>(a.nFileSizeHigh) << 32) | a.nFileSizeLow) != m_nFileSize;
}

// =============================================================================================== changes, undo

void CPromptStudioDoc::ResetHistory(Prompt::Document&& d)
{
	m_history.clear();
	Step s;
	s.revision = m_nNextRevision++;
	s.bytes = Bytes(d);
	s.doc = std::make_shared<const Prompt::Document>(std::move(d));
	m_history.push_back(s);
	m_nCurrent = 0;
	m_nSavedRevision = s.revision;
	m_typing.clear();
}

void CPromptStudioDoc::Change(const std::function<void(Prompt::Document&)>& edit, LPCTSTR szAction, const std::string& typing)
{
	auto d = std::make_shared<Prompt::Document>(Get());
	edit(*d);
	const ULONGLONG now = ::GetTickCount64();
	const bool bSameStep = !typing.empty() && typing == m_typing && now - m_nLastTyping < TYPING_PAUSE_MS && m_nCurrent > 0 && m_nCurrent + 1 == m_history.size()
		&& m_history[m_nCurrent].revision != m_nSavedRevision;
	m_typing = typing;
	m_nLastTyping = now;
	if (!bSameStep)
	{
		m_history.resize(m_nCurrent + 1);   // what was undone is gone
		m_history.push_back(Step());
		++m_nCurrent;
	}
	Step& s = m_history[m_nCurrent];
	s.bytes = Bytes(*d);
	s.doc = std::move(d);
	s.revision = m_nNextRevision++;
	s.action = szAction;
	TrimHistory();
	if (IsPreviewMode()) SetPreviewMode(FALSE);
	UpdateTitleMarker();
	if (CPromptStudioView* pView = GetPromptView()) pView->OnDocumentChanged(!typing.empty());
}

void CPromptStudioDoc::TrimHistory()
{
	size_t n = 0;
	for (const Step& s : m_history) n += s.bytes;
	while (m_nCurrent > 0 && (m_history.size() > MAX_STEPS || n > MAX_HISTORY_BYTES))
	{
		n -= m_history.front().bytes;
		m_history.erase(m_history.begin());
		--m_nCurrent;
	}
}

void CPromptStudioDoc::Undo()
{
	if (!CanUndo()) return;
	--m_nCurrent;
	m_typing.clear();
	UpdateTitleMarker();
	if (CPromptStudioView* pView = GetPromptView()) pView->OnDocumentChanged(false);
}

void CPromptStudioDoc::Redo()
{
	if (!CanRedo()) return;
	++m_nCurrent;
	m_typing.clear();
	UpdateTitleMarker();
	if (CPromptStudioView* pView = GetPromptView()) pView->OnDocumentChanged(false);
}

BOOL CPromptStudioDoc::IsModified() { return m_history[m_nCurrent].revision != m_nSavedRevision; }

void CPromptStudioDoc::UpdateTitleMarker()
{
	const BOOL bModified = IsModified();
	if ((GetTitle().Right(1) == _T("*")) != (bModified != FALSE)) AppUtils::UpdateModifiedDocumentTitle(this, bModified);
	SetModifiedFlag(bModified);
}

// ====================================================================================================== saving

BOOL CPromptStudioDoc::Write(const CString& strPath, bool bCopy, CString& strError)
{
	const bool bSame = !GetPathName().IsEmpty() && FileIO::IsSameFile(strPath, GetPathName());
	if (!bCopy && bSame && IsChangedOnDisk() && IDYES != Msg::Show("File.Save.OverwriteChanged", { { L"file", strPath } })) return FALSE;
	CWaitCursor wait;
	Prompt::Document d = Get();
	const int nSlash = strPath.ReverseFind(_T('\\'));
	Prompt::UpdateRelativePaths(d, nSlash > 0 ? std::wstring(strPath.Left(nSlash)) : std::wstring());
	const std::string text = Prompt::DocumentToText(d);
	const FileIO::WriteResult result = FileIO::WriteFileSafely(strPath, { { text.data(), text.size() } });
	if (!result.bOk) { strError = result.strError; return FALSE; }
	return TRUE;
}

BOOL CPromptStudioDoc::OnSaveDocument(LPCTSTR lpszPathName)
{
	const CString strPath(lpszPathName);
	CString strError;
	if (IsMfcAutosaveTarget(strPath))
	{
		// a copy for the recovery: the document keeps its path and its save point
		const BOOL bOk = Write(strPath, true, strError);
		if (!bOk) Log::Writef(Log::Level::Error, Log::Component::Prompt, _T("The autosave copy was not written: %s"), (LPCTSTR)strError);
		return bOk;
	}
	if (!Write(strPath, false, strError))
	{
		if (!strError.IsEmpty()) Msg::Show("File.Save.Failed", { { L"file", strPath }, { L"reason", strError } });
		return FALSE;
	}
	if (GetPathName().IsEmpty() || GetPathName().CompareNoCase(strPath) != 0) SetPathName(strPath, TRUE);
	m_nSavedRevision = m_history[m_nCurrent].revision;
	m_typing.clear();
	UpdateFileStamp();
	UpdateTitleMarker();
	if (CPromptStudioView* pView = GetPromptView()) pView->OnDocumentSaved();
	Log::Write(Log::Level::Info, Log::Component::Prompt, _T("Prompt saved."));
	return TRUE;
}

// the framework's own "save changes?" arrives here
BOOL CPromptStudioDoc::DoSave(LPCTSTR lpszPathName, BOOL)
{
	if (!lpszPathName || !*lpszPathName) return SaveAsDialog(false);
	return OnSaveDocument(lpszPathName);
}

BOOL CPromptStudioDoc::DoFileSave()
{
	const DWORD a = GetPathName().IsEmpty() ? INVALID_FILE_ATTRIBUTES : ::GetFileAttributes(GetPathName());
	if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_READONLY))
	{
		if (IDYES != Msg::Show("Prompt.Save.ReadOnly", { { L"file", GetPathName() } })) return FALSE;
		return SaveAsDialog(false);
	}
	return DoSave(GetPathName());
}

void CPromptStudioDoc::OnFileSave() { if (IsModified() || GetPathName().IsEmpty()) DoFileSave(); }

CString CPromptStudioDoc::SuggestedName() const
{
	CString s = W(Prompt::Trim(Get().title));
	for (int i = 0; i < s.GetLength(); ++i) if (s[i] < 32 || _tcschr(_T("\\/:*?\"<>|"), s[i])) s.SetAt(i, _T(' '));
	s.Trim(_T(" ."));
	if (s.GetLength() > 80) s = s.Left(80).TrimRight();
	return s.IsEmpty() ? CString(Loc::T("prompt.prompt", L"Prompt")) : s;
}

BOOL CPromptStudioDoc::SaveAsDialog(bool bCopy)
{
	CString strFolder = m_strSaveDocumentPath;
	m_strSaveDocumentPath.Empty();
	if (strFolder.IsEmpty()) strFolder = AppSettingMgr.m_bUseInitialFilePickerPath ? AppSettingMgr.m_strInitialFilePickerPath : CString(Folder().c_str());
	CString strName = GetPathName().IsEmpty() ? SuggestedName() + _T(".vprompt") : CString(::PathFindFileName(GetPathName()));
	CFileDialog dlg(FALSE, _T("vprompt"), strName, OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY, PromptStudio::FileFilter(), AfxGetMainWnd());
	if (!strFolder.IsEmpty()) dlg.m_ofn.lpstrInitialDir = strFolder;
	dlg.m_ofn.lpstrTitle = bCopy ? Loc::T("prompt.save_a_copy_as", L"Save a Copy As") : Loc::T("prompt.save_prompt_as", L"Save Prompt As");
	if (dlg.DoModal() != IDOK) return FALSE;
	const CString strPath = dlg.GetPathName();
	if (strPath.IsEmpty()) return FALSE;
	const bool bSame = !GetPathName().IsEmpty() && FileIO::IsSameFile(strPath, GetPathName());
	if (bCopy)
	{
		CString strError;
		if (bSame) { Msg::Show("File.SaveCopy.SameFile"); return FALSE; }
		if (AppUtils::GetExistedDocument(strPath)) { Msg::Show("File.SaveCopy.OpenElsewhere", { { L"file", strPath } }); return FALSE; }
		if (!Write(strPath, true, strError)) { Msg::Show("File.SaveCopy.Failed", { { L"file", strPath }, { L"reason", strError } }); return FALSE; }
		return TRUE;
	}
	if (!bSame) AppUtils::CloseDocumentByFilePath(strPath);   // a tab with that file would show old content
	if (!OnSaveDocument(strPath)) return FALSE;
	AppUtils::GetMainFrame()->RevealInExplorerWindow(strPath);
	return TRUE;
}

// =================================================================================================== the module

namespace PromptStudio
{
	LPCTSTR FileFilter() { return Loc::T("prompt.vinatext_prompts_vprompt_vprompt_all_files", L"VinaText Prompts (*.vprompt)|*.vprompt|All Files (*.*)|*.*||"); }

	Prompt::TemplateRepository& Library()
	{
		static Prompt::TemplateRepository* p = nullptr;
		if (!p)
		{
			p = new Prompt::TemplateRepository();   // until VinaText ends
			p->SetFolders(std::wstring(PathUtils::GetVinaTextPackagePath() + _T("prompt-templates")), std::wstring(PathUtils::GetVinaTextAppDataPath() + _T("prompt-templates")));
		}
		return *p;
	}

	bool IsPromptFile(LPCTSTR lpszPathName) { return lpszPathName && _tcsicmp(::PathFindExtension(lpszPathName), _T(".vprompt")) == 0; }

	CDocument* Open(LPCTSTR lpszPathName)
	{
		g_bOpenAsText = false;
		CDocument* pDoc = theApp.m_pPromptDocTemplate->OpenNewDocument(lpszPathName, TRUE, TRUE);
		if (!pDoc && g_bOpenAsText) { g_bOpenAsText = false; pDoc = theApp.m_pEditorDocTemplate->OpenNewDocument(lpszPathName, TRUE, TRUE); }
		return pDoc;
	}

	Prompt::Document WithDefaults(Prompt::Document&& d)
	{
		d.options.maxTokens = AppSettingMgr.m_nPromptMaxTokens;
		d.options.maxKB = AppSettingMgr.m_nPromptMaxKB;
		d.options.redact = AppSettingMgr.m_bPromptRedact != FALSE;
		if (d.templateId.empty()) d.options.format = static_cast<Prompt::Format>((std::max)(0, (std::min)(2, AppSettingMgr.m_nPromptFormat)));
		return std::move(d);
	}

	CPromptStudioDoc* NewPrompt(Prompt::Document&& d)
	{
		Pending() = std::make_unique<Prompt::Document>(WithDefaults(std::move(d)));
		CPromptStudioDoc* pDoc = dynamic_cast<CPromptStudioDoc*>(theApp.m_pPromptDocTemplate->OpenNewDocument(nullptr, FALSE, TRUE));
		Pending().reset();
		return pDoc;
	}

	CPromptStudioDoc* NewFromTemplate(const std::string& id)
	{
		const Prompt::EntryPtr p = Library().Find(id);
		if (!p) return nullptr;
		CPromptStudioDoc* pDoc = NewPrompt(Prompt::NewDocument(p->t));
		if (pDoc) Library().MarkUsed(id);
		return pDoc;
	}

	void NewBlank() { NewPrompt(Prompt::BlankDocument()); }

	void ShowLibrary()
	{
		CTemplateBrowser dlg(AfxGetMainWnd());
		const INT_PTR n = dlg.DoModal();
		if (n == IDOK) NewFromTemplate(dlg.m_strChosen);
		else if (n == ID_PROMPT_NEW) NewBlank();
	}

	void ShowOpenDialog()
	{
		CFileDialog dlg(TRUE, _T("vprompt"), nullptr, OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR | OFN_ALLOWMULTISELECT | OFN_EXPLORER, FileFilter(), AfxGetMainWnd());
		std::vector<TCHAR> buffer(64 * 1024);
		dlg.m_ofn.lpstrFile = buffer.data();
		dlg.m_ofn.nMaxFile = static_cast<DWORD>(buffer.size());
		dlg.m_ofn.lpstrTitle = Loc::T("prompt.open_prompt", L"Open Prompt");
		if (dlg.DoModal() != IDOK) return;
		std::vector<CString> paths;
		POSITION pos = dlg.GetStartPosition();
		while (pos) paths.push_back(dlg.GetNextPathName(pos));
		for (const CString& p : paths) AppUtils::CreateDocumentFromFile(p);
	}

	Prompt::Template BlankTemplate()
	{
		Prompt::Document d = Prompt::BlankDocument();
		d.title = "New template";
		return Prompt::TemplateFromDocument(d);
	}

	bool DesignTemplate(Prompt::Template& t, bool bNew, CWnd* pParent)
	{
		CTemplateDesigner dlg(t, bNew, pParent ? pParent : AfxGetMainWnd());
		if (dlg.DoModal() != IDOK) return false;
		t = dlg.m_template;
		return true;
	}

	bool CanAddSelection() { return dynamic_cast<CEditorDoc*>(AppUtils::GetMDIActiveDocument()) != nullptr; }

	// the prompt that gets what is added from an editor: the only open one, the one the user picks, or a new one
	static CPromptStudioDoc* ChooseTarget()
	{
		std::vector<CPromptStudioDoc*> docs;
		POSITION pos = theApp.m_pPromptDocTemplate->GetFirstDocPosition();
		while (pos) if (CPromptStudioDoc* p = dynamic_cast<CPromptStudioDoc*>(theApp.m_pPromptDocTemplate->GetNextDoc(pos))) docs.push_back(p);
		if (docs.empty()) return NewPrompt(Prompt::BlankDocument());
		CMenu menu;
		menu.CreatePopupMenu();
		for (size_t i = 0; i < docs.size() && i < 50; ++i)
		{
			CString s = docs[i]->GetTitle();
			s.TrimRight(_T('*'));
			s.Replace(_T("&"), _T("&&"));
			menu.AppendMenu(MF_STRING, i + 1, Loc::F("prompt.add_to", L"Add to {1}", s));
		}
		menu.AppendMenu(MF_SEPARATOR);
		menu.AppendMenu(MF_STRING, 1000, Loc::T("prompt.add_to_a_new_prompt", L"Add to a &New Prompt"));
		CPoint pt;
		::GetCursorPos(&pt);
		const int n = menu.TrackPopupMenu(TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, AfxGetMainWnd());
		return n == 1000 ? NewPrompt(Prompt::BlankDocument()) : n > 0 ? docs[n - 1] : nullptr;
	}

	void AddSelection()
	{
		CEditorDoc* pEditorDoc = dynamic_cast<CEditorDoc*>(AppUtils::GetMDIActiveDocument());
		CEditorCtrl* pEditor = pEditorDoc ? pEditorDoc->GetEditorCtrl() : nullptr;
		if (!pEditor) return;
		const CString strPath = pEditorDoc->GetPathName();
		CString strTitle = pEditorDoc->GetTitle();
		strTitle.TrimRight(_T('*'));
		const bool bSaved = !strPath.IsEmpty() && !pEditorDoc->IsVirtual() && ::PathFileExists(strPath) && !pEditorDoc->IsModified();
		const LRESULT from = pEditor->DoCommand(SCI_GETSELECTIONSTART), to = pEditor->DoCommand(SCI_GETSELECTIONEND);
		const bool bSelection = to > from;
		const LRESULT first = pEditor->DoCommand(SCI_LINEFROMPOSITION, from);
		LRESULT last = pEditor->DoCommand(SCI_LINEFROMPOSITION, to);
		const bool bAtStart = to == pEditor->DoCommand(SCI_POSITIONFROMLINE, last);
		const bool bWholeLines = from == pEditor->DoCommand(SCI_POSITIONFROMLINE, first) && (bAtStart || to == pEditor->DoCommand(SCI_GETLINEENDPOSITION, last));
		if (bAtStart && last > first) --last;
		CString strText, strLines;
		if (bSelection) strLines.Format(first == last ? _T("%d") : _T("%d-%d"), static_cast<int>(first + 1), static_cast<int>(last + 1));
		const bool bFile = bSaved && (!bSelection || bWholeLines);   // the file itself: the prompt follows its changes
		if (!bFile)
		{
			if (bSelection) strText = pEditor->GetSelectedText();
			else pEditor->GetText(strText);
			if (strText.IsEmpty()) { Msg::Notify("Prompt.Context.NothingSelected"); return; }
		}
		CPromptStudioDoc* pDoc = ChooseTarget();
		if (!pDoc) return;
		pDoc->Change([&](Prompt::Document& d)
		{
			if (bFile)
			{
				d.AddContextFile(N(strPath), N(strTitle));
				d.context.back().lines = N(strLines);
			}
			else
			{
				d.AddContextText(Prompt::ToLf(N(strText)), N(!bSelection ? strTitle : CString(first == last ? Loc::F("prompt.context_title_line", L"{1}, line {2}", strTitle, strLines) : Loc::F("prompt.context_title_lines", L"{1}, lines {2}", strTitle, strLines))));
				d.context.back().language = Prompt::ContextBuilder::LanguageOf(N(strTitle));
			}
		}, Loc::T("prompt.add_to_context", L"Add to Context"));
		AppUtils::SetActiveDocument(pDoc);
		if (CPromptStudioView* pView = pDoc->GetPromptView()) pView->SelectLastContext();
	}

	void OnSettingsChanged()
	{
		if (!theApp.m_pPromptDocTemplate) return;
		POSITION pos = theApp.m_pPromptDocTemplate->GetFirstDocPosition();
		while (pos)
		{
			CPromptStudioDoc* pDoc = dynamic_cast<CPromptStudioDoc*>(theApp.m_pPromptDocTemplate->GetNextDoc(pos));
			if (CPromptStudioView* pView = pDoc ? pDoc->GetPromptView() : nullptr) pView->OnSettingsChanged();
		}
	}
}
