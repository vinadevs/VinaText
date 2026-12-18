/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "../../Localization.h"
#include "../../LanguageUI.h"
#include "../../VinaTextApp.h"
#include "../../MainFrm.h"
#include "../../EditorDoc.h"
#include "../../EditorDatabase.h"
#include "../../ArchiveDoc.h"
#include "../../AppUtil.h"
#include "../../AppSettings.h"
#include "../../AppTheme.h"
#include "../../FileIO.h"
#include "../../Log.h"
#include "../../Messages.h"
#include "../../OfficeViewCommon.h"
#include "../../PathUtil.h"
#include "PromptStudioView.h"
#include "../Export/PromptExporter.h"

#include <chrono>

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

using Prompt::Field;
using Prompt::FieldType;
using Prompt::Format;
using Prompt::Json;
using PromptUI::N;
using PromptUI::Thousands;
using PromptUI::W;
using Kind = CPromptSectionPanel::Kind;

namespace
{
	constexpr UINT WM_PROMPT_RESULT = WM_APP + 0x361;
	constexpr size_t MAX_EDIT_TEXT = 1024 * 1024;     // a longer pasted text is kept, but not shown in an edit box
	// for the tests (tests/promptstudio/app_test.py), also in Release builds
	const UINT WM_TEST_PROMPT = ::RegisterWindowMessage(_T("VinaText.Test.Prompt"));

	Field MakeField(const char* id, const std::string& label, FieldType type, const std::string& tooltip = "", const std::string& placeholder = "")
	{
		Field f;
		f.id = id;
		f.label = label;
		f.type = type;
		f.tooltip = tooltip;
		f.placeholder = placeholder;
		return f;
	}

	CString TokensText(size_t n)
	{
		CString s;
		if (n < 1000) s.Format(_T("%d"), static_cast<int>(n));
		else if (n < 10000) s = (Loc::Decimal(n / 1000.0, 1) + L"k").c_str();
		else if (n < 1000000) s.Format(_T("%dk"), static_cast<int>(n / 1000));
		else s = (Loc::Decimal(n / 1000000.0, 1) + L"M").c_str();
		return s;
	}

	std::string WithLineEnds(const std::string& text)
	{
		switch (AppSettingMgr.m_DefaultFileEOL)
		{
		case SC_EOL_LF: return text;
		case SC_EOL_CR: { std::string s = text; std::replace(s.begin(), s.end(), '\n', '\r'); return s; }
		default: return Prompt::ToCrLf(text);
		}
	}

	class CPromptProbeCmdUI : public CCmdUI
	{
	public:
		BOOL m_bEnabled = FALSE;
		virtual void Enable(BOOL bOn = TRUE) override { m_bEnabled = bOn; m_bEnableChanged = TRUE; }
		virtual void SetCheck(int) override {}
		virtual void SetRadio(BOOL) override {}
		virtual void SetText(LPCTSTR) override {}
	};
}

IMPLEMENT_DYNCREATE(CPromptStudioView, CViewBase)

BEGIN_MESSAGE_MAP(CPromptStudioView, CViewBase)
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
	ON_WM_DROPFILES()
	ON_MESSAGE(WM_PROMPT_RESULT, &CPromptStudioView::OnResult)
	ON_REGISTERED_MESSAGE(WM_TEST_PROMPT, &CPromptStudioView::OnTestQuery)
	ON_COMMAND_RANGE(ID_PROMPT_VIEW_FIRST, ID_PROMPT_VIEW_LAST, &CPromptStudioView::OnCommandRange)
	ON_UPDATE_COMMAND_UI_RANGE(ID_PROMPT_VIEW_FIRST, ID_PROMPT_VIEW_LAST, &CPromptStudioView::OnUpdateCommandRange)
	ON_COMMAND(ID_EDIT_UNDO, &CPromptStudioView::OnEditUndo)
	ON_COMMAND(ID_EDIT_REDO, &CPromptStudioView::OnEditRedo)
	ON_UPDATE_COMMAND_UI(ID_EDIT_UNDO, &CPromptStudioView::OnUpdateEditUndo)
	ON_UPDATE_COMMAND_UI(ID_EDIT_REDO, &CPromptStudioView::OnUpdateEditRedo)
	ON_COMMAND(ID_EDIT_CUT, &CPromptStudioView::OnEditCut)
	ON_COMMAND(ID_EDIT_COPY, &CPromptStudioView::OnEditCopy)
	ON_COMMAND(ID_EDIT_PASTE, &CPromptStudioView::OnEditPaste)
	ON_COMMAND(ID_EDIT_SELECT_ALL, &CPromptStudioView::OnEditSelectAll)
	ON_UPDATE_COMMAND_UI(ID_EDIT_CUT, &CPromptStudioView::OnUpdateNeedsEdit)
	ON_UPDATE_COMMAND_UI(ID_EDIT_COPY, &CPromptStudioView::OnUpdateNeedsEdit)
	ON_UPDATE_COMMAND_UI(ID_EDIT_PASTE, &CPromptStudioView::OnUpdateNeedsEdit)
	ON_UPDATE_COMMAND_UI(ID_EDIT_SELECT_ALL, &CPromptStudioView::OnUpdateNeedsEdit)
	ON_UPDATE_COMMAND_UI(ID_FILE_PRINT, &CPromptStudioView::OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_FILE_PRINT_PREVIEW, &CPromptStudioView::OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_ENCODING, &CPromptStudioView::OnUpdateIndicatorKind)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_CURRENT_LANGUAGE, &CPromptStudioView::OnUpdateIndicatorCount)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_CARET_INFO, &CPromptStudioView::OnUpdateIndicatorEmpty)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_MATCHEDS, &CPromptStudioView::OnUpdateIndicatorEmpty)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_EDITOR_MODE, &CPromptStudioView::OnUpdateIndicatorEmpty)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_INDENTATION, &CPromptStudioView::OnUpdateIndicatorEmpty)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_EDITOR_EOL, &CPromptStudioView::OnUpdateIndicatorEmpty)
	ON_REGISTERED_MESSAGE(LanguageUI::WM_CHANGED, &CPromptStudioView::OnLanguageChanged)
END_MESSAGE_MAP()

LRESULT CPromptStudioView::OnLanguageChanged(WPARAM, LPARAM)
{
	if (!m_bInitialized) return 0;
	UpdateSections();
	m_form.Forget(); // the labels are made again, the values come from the document
	UpdateForm();
	RequestCompose(true);
	RecalcLayout();
	return 0;
}

CPromptStudioView::CPromptStudioView() {}

CPromptStudioView::~CPromptStudioView() {}

// ================================================================================================ window

int CPromptStudioView::OnCreate(LPCREATESTRUCT lpCreateStruct)
{
	if (CViewBase::OnCreate(lpCreateStruct) == -1) return -1;
	ModifyStyle(0, WS_CLIPCHILDREN);
	ModifyStyleEx(0, WS_EX_CONTROLPARENT);
	m_dpi = PromptUI::DpiScale(this);
	m_nLeft = static_cast<int>(AppSettingMgr.m_nPromptSectionsWidth * m_dpi);
	m_nRight = static_cast<int>(AppSettingMgr.m_nPromptPreviewWidth * m_dpi);
	m_sink = std::make_shared<PromptStudio::Sink>();
	m_sink->hWnd = m_hWnd;
	m_builder = std::make_shared<Prompt::ContextBuilder>();
	m_builder->extractor = &PromptStudio::ExtractText;
	m_builder->canExtract = &PromptStudio::CanExtract;

	m_toolbar.onCommand = [this](UINT nID, CPoint) { if (IsCommandEnabled(nID)) Execute(nID); };
	m_toolbar.isEnabled = [this](UINT nID) { return IsCommandEnabled(nID); };
	m_toolbar.isChecked = [this](UINT nID) { return IsCommandChecked(nID); };
	m_toolbar.Create(this, ID_TOOLBAR);
	std::vector<CPromptBar::Item> items;
	auto button = [&items](UINT nID, const char* icon, LPCTSTR text, LPCTSTR tip) { CPromptBar::Item i; i.nID = nID; i.szIcon = icon; i.text = text; i.tip = tip; items.push_back(i); };
	auto separator = [&items] { items.push_back(CPromptBar::Item()); };
	button(ID_PROMPT_LIBRARY, "prompt.library", Loc::T("prompt.templates", L"Templates"), Loc::T("prompt.new_prompt_from_a_template", L"New Prompt from a Template..."));
	separator();
	button(ID_PROMPT_ADD_SECTION, "file.new", Loc::T("prompt.section", L"Section"), Loc::T("prompt.add_a_section", L"Add a Section"));
	button(ID_PROMPT_ADD_FILES, "file.open", Loc::T("common.files", L"Files"), Loc::T("prompt.add_files_as_context", L"Add Files as Context..."));
	button(ID_PROMPT_ADD_TEXT, "edit.paste", Loc::T("prompt.text", L"Text"), Loc::T("prompt.add_text_as_context", L"Add Text as Context"));
	button(ID_PROMPT_INSERT_VARIABLE, "prompt.variable", _T(""), Loc::T("prompt.insert_a_variable", L"Insert a Variable..."));
	separator();
	button(ID_PROMPT_COPY, "edit.copy", Loc::T("prompt.copy_prompt", L"Copy Prompt"), Loc::T("prompt.copy_the_finished_prompt_ctrl_shift_c", L"Copy the Finished Prompt (Ctrl+Shift+C)"));
	button(ID_PROMPT_EXPORT, "file.saveAs", Loc::T("prompt.export", L"Export"), Loc::T("prompt.export_the_finished_prompt_to_one_file_ctrl_e", L"Export the Finished Prompt to One File (Ctrl+E)"));
	separator();
	button(ID_PROMPT_REFRESH, "explorer.refresh", _T(""), Loc::T("prompt.read_the_context_files_again_f5", L"Read the Context Files Again (F5)"));
	button(ID_PROMPT_TOGGLE_PREVIEW, "window.splitVertical", _T(""), Loc::T("prompt.preview", L"Preview"));
	m_toolbar.Set(std::move(items));

	m_sections.onSelect = [this]
	{
		const int i = m_sections.Selected();
		if (i >= 0) Select(m_sections.Rows()[i].kind, m_sections.Rows()[i].id);
	};
	m_sections.onContextMenu = [this] { ShowMenu(); };
	m_sections.onCheck = [this](int row, bool on)
	{
		const CPromptSectionPanel::Row r = m_sections.Rows()[row];
		GetPromptDocument()->Change([&](Prompt::Document& d)
		{
			if (r.kind == Kind::Section) { const int i = d.SectionIndex(r.id); if (i >= 0) d.sections[i].enabled = on; }
			else { const int i = d.ContextIndex(r.id); if (i >= 0) d.context[i].include = on; }
		}, on ? Loc::T("prompt.turn_on", L"Turn On") : Loc::T("prompt.turn_off", L"Turn Off"));
	};
	m_sections.onMove = [this](int row, int to)
	{
		const CPromptSectionPanel::Row r = m_sections.Rows()[row];
		int first = 0;
		while (m_sections.Rows()[first].kind != r.kind) ++first;
		MoveTo(r.kind, static_cast<size_t>(row - first), static_cast<size_t>(to - first));
	};
	m_sections.onRename = [this](int row, const CString& text)
	{
		const CPromptSectionPanel::Row r = m_sections.Rows()[row];
		GetPromptDocument()->Change([&](Prompt::Document& d)
		{
			if (r.kind == Kind::Section) { const int i = d.SectionIndex(r.id); if (i >= 0) d.sections[i].title = N(text); }
			else { const int i = d.ContextIndex(r.id); if (i >= 0) d.context[i].label = N(text); }
		}, Loc::T("common.rename", L"Rename"));
	};
	m_sections.onCommand = [this](UINT nID) { if (IsCommandEnabled(nID)) Execute(nID); };
	m_sections.isEnabled = [this](UINT nID) { return IsCommandEnabled(nID); };
	m_sections.Create(this, ID_SECTIONS);

	m_form.onChange = [this](const std::string& id, const Json& value, bool typing) { OnFormChange(id, value, typing); };
	m_form.onGroup = [this](const std::string& id, bool open) { m_groups[m_id + "/" + id] = open; UpdateForm(); };
	m_form.Create(this, ID_FORM);

	m_preview.onCommand = [this](UINT nID, CPoint) { if (IsCommandEnabled(nID)) Execute(nID); };
	m_preview.isEnabled = [this](UINT nID) { return IsCommandEnabled(nID); };
	m_preview.isChecked = [this](UINT nID) { return IsCommandChecked(nID); };
	m_preview.onIssue = [this](size_t i) { if (m_result && i < m_result->issues.size()) GoToIssue(Prompt::Issue(m_result->issues[i])); };
	if (!m_preview.Create(this, ID_PREVIEW)) return -1;
	if (!AppSettingMgr.m_bPromptShowPreview) m_preview.ShowWindow(SW_HIDE);
	DragAcceptFiles(TRUE);
	m_nThemeGeneration = ThemeMgr.Generation();
	SetTimer(TIMER_FILES, 4000, nullptr);
	return 0;
}

void CPromptStudioView::OnDestroy()
{
	if (m_cancel) m_cancel->store(true);
	{
		std::lock_guard<std::mutex> lock(m_sink->mutex);
		m_sink->closed = true;
		m_sink->result.reset();
	}
	CViewBase::OnDestroy();
}

void CPromptStudioView::OnInitialUpdate()
{
	CPromptStudioDoc* pDoc = GetPromptDocument();
	if (m_bInitialized)
	{
		// the main window calls this for "Reload"
		if (!pDoc->GetPathName().IsEmpty())
		{
			if (pDoc->IsModified())
			{
				const int n = Msg::Show("File.Reload.UnsavedChanges", { { L"file", pDoc->GetPathName() } });
				if (n == IDCANCEL || (n == IDYES && !pDoc->DoFileSave())) return;
			}
			if (!pDoc->Reload()) return;
		}
		m_builder->allowNetwork = true;
		Select(m_kind, m_id);
		UpdateSections();
		RequestCompose(true);
		return;
	}
	m_bInitialized = true;
	m_builder->allowNetwork = !pDoc->IsOpenedFromFile();   // a prompt that somebody sent connects to nothing by itself
	CViewBase::OnInitialUpdate();
	// the first section with something to fill in; the details of an empty prompt
	Kind kind = Kind::Details;
	std::string id;
	for (const Prompt::Section& s : pDoc->Get().sections) if (s.enabled && (!s.fields.empty() || s.custom)) { kind = Kind::Section; id = s.id; break; }
	m_kind = kind;
	m_id = id;
	UpdateSections();
	UpdateForm();
	RequestCompose(true);
}

void CPromptStudioView::RecalcLayout()
{
	CRect rc;
	GetClientRect(&rc);
	if (rc.IsRectEmpty() || !m_preview.GetSafeHwnd()) return;
	auto px = [this](int n) { return static_cast<int>(n * m_dpi); };
	const int bar = px(36), edge = px(5), least = px(140);
	const bool bPreview = AppSettingMgr.m_bPromptShowPreview != FALSE;
	m_toolbar.MoveWindow(0, 0, rc.Width(), bar);
	// the form keeps its smallest width first, then the preview, then the sections
	const int form = (std::min)(px(260), rc.Width() / 3);
	int left = (std::max)(least, (std::min)(m_nLeft, rc.Width() - form - edge * 2 - (bPreview ? least : 0)));
	left = (std::min)(left, rc.Width() / 3);
	int right = bPreview ? (std::max)((std::min)(least, rc.Width() / 3), (std::min)(m_nRight, rc.Width() - left - form - edge * 2)) : 0;
	const int height = (std::max)(0, rc.Height() - bar), xRight = rc.Width() - right;
	m_rcLeftEdge = CRect(left, bar, left + edge, rc.bottom);
	m_rcRightEdge = bPreview ? CRect(xRight - edge, bar, xRight, rc.bottom) : CRect(0, 0, 0, 0);
	m_sections.MoveWindow(0, bar, left, height);
	m_form.MoveWindow(left + edge, bar, (std::max)(0, (bPreview ? xRight - edge : xRight) - left - edge), height);
	m_preview.ShowWindow(bPreview ? SW_SHOWNA : SW_HIDE);
	if (bPreview) m_preview.MoveWindow(xRight, bar, right, height);
	Invalidate(FALSE);
}

void CPromptStudioView::OnSize(UINT nType, int cx, int cy)
{
	CViewBase::OnSize(nType, cx, cy);
	if (cx > 0 && cy > 0) RecalcLayout();
}

void CPromptStudioView::OnPaint()
{
	CPaintDC dc(this);
	CRect rc;
	GetClientRect(&rc);
	dc.FillSolidRect(&rc, OfficeViewCommon::BarLine());
}

void CPromptStudioView::OnLButtonDown(UINT nFlags, CPoint pt)
{
	m_nDrag = m_rcLeftEdge.PtInRect(pt) ? 1 : m_rcRightEdge.PtInRect(pt) ? 2 : 0;
	if (m_nDrag) SetCapture();
	CViewBase::OnLButtonDown(nFlags, pt);
}

void CPromptStudioView::OnMouseMove(UINT nFlags, CPoint pt)
{
	if (m_nDrag && GetCapture() != this) m_nDrag = 0;
	if (m_nDrag)
	{
		CRect rc;
		GetClientRect(&rc);
		if (m_nDrag == 1) m_nLeft = pt.x;
		else m_nRight = rc.Width() - pt.x;
		RecalcLayout();
		UpdateWindow();
	}
	CViewBase::OnMouseMove(nFlags, pt);
}

void CPromptStudioView::OnLButtonUp(UINT nFlags, CPoint pt)
{
	if (m_nDrag)
	{
		m_nDrag = 0;
		ReleaseCapture();
		// the next prompt tab opens with the same widths
		AppSettingMgr.m_nPromptSectionsWidth = (std::max)(140, (std::min)(600, static_cast<int>(m_nLeft / m_dpi)));
		AppSettingMgr.m_nPromptPreviewWidth = (std::max)(140, (std::min)(2000, static_cast<int>(m_nRight / m_dpi)));
	}
	CViewBase::OnLButtonUp(nFlags, pt);
}

BOOL CPromptStudioView::OnSetCursor(CWnd* pWnd, UINT nHitTest, UINT message)
{
	CPoint pt;
	::GetCursorPos(&pt);
	ScreenToClient(&pt);
	if (pWnd == this && (m_nDrag || m_rcLeftEdge.PtInRect(pt) || m_rcRightEdge.PtInRect(pt)))
	{
		::SetCursor(::LoadCursor(nullptr, IDC_SIZEWE));
		return TRUE;
	}
	return CViewBase::OnSetCursor(pWnd, nHitTest, message);
}

void CPromptStudioView::ApplyTheme()
{
	m_nThemeGeneration = ThemeMgr.Generation();
	m_toolbar.Invalidate(FALSE);
	m_sections.ApplyTheme();
	m_form.ApplyTheme();
	m_preview.ApplyTheme();
	Invalidate(FALSE);
}

void CPromptStudioView::OnSettingsChanged()
{
	ApplyTheme();
	RecalcLayout();
}

void CPromptStudioView::OnSetFocus(CWnd* pOldWnd)
{
	CViewBase::OnSetFocus(pOldWnd);
	if (m_sections.GetSafeHwnd()) m_sections.FocusList();
	WatchFileSystemState();
}

void CPromptStudioView::OnTimer(UINT_PTR nIDEvent)
{
	if (nIDEvent == TIMER_COMPOSE) { KillTimer(nIDEvent); StartCompose(); return; }
	if (nIDEvent == TIMER_FILES)
	{
		if (m_nThemeGeneration != ThemeMgr.Generation()) ApplyTheme();
		if (IsWindowVisible() && AfxGetMainWnd() && !AfxGetMainWnd()->IsIconic() && !m_bRunning && m_result && FilesStamp() != m_filesStamp) RequestCompose(true);
		return;
	}
	CViewBase::OnTimer(nIDEvent);
}

int CPromptStudioView::WatchFileSystemState()
{
	CPromptStudioDoc* pDoc = GetPromptDocument();
	if (!pDoc || pDoc->GetPathName().IsEmpty() || m_bWatching || !m_bInitialized) return FILE_SYSTEM_STATE::FILE_UNCHANGED;
	const CString strFile = pDoc->GetPathName();
	m_bWatching = true;
	int nState = FILE_SYSTEM_STATE::FILE_UNCHANGED;
	if (!PathFileExists(strFile))
	{
		nState = FILE_SYSTEM_STATE::FILE_DELETED;
		if (!pDoc->IsModified())
		{
			if (IDYES != Msg::Show("File.External.DeletedKeep", { { L"file", strFile } }))
			{
				m_bWatching = false;
				AppUtils::CloseDeletedDocument(this, strFile);
				return nState;
			}
			pDoc->Change([](Prompt::Document&) {}, Loc::T("prompt.keep", L"Keep"));   // it is not on the disk: something to save
		}
	}
	else if (pDoc->IsChangedOnDisk())
	{
		nState = FILE_SYSTEM_STATE::FILE_CONTENT_MODIFIED;
		pDoc->UpdateFileStamp();   // asked once for a change
		if (!pDoc->IsModified() || IDYES == Msg::Show("File.External.ChangedWithEdits", { { L"file", strFile } }))
		{
			const bool bAsked = pDoc->IsModified() != FALSE;
			if (pDoc->Reload())
			{
				if (!bAsked) Msg::Notify("File.External.Reloaded", { { L"file", strFile } });
				Select(m_kind, m_id);
				UpdateSections();
				RequestCompose(true);
			}
		}
	}
	m_bWatching = false;
	return nState;
}

// ================================================================================================ what is shown

void CPromptStudioView::OnDocumentChanged(bool typing)
{
	if (!m_bInitialized) return;
	// undo and redo can take away the selected section or context item
	if ((m_kind == Kind::Section || m_kind == Kind::Context) && IndexOfSelection() < 0) { m_kind = Kind::Details; m_id.clear(); }
	UpdateSections();
	UpdateForm();
	RequestCompose(!typing);
}

void CPromptStudioView::Select(Kind kind, const std::string& id)
{
	const Prompt::Document& d = GetPromptDocument()->Get();
	const bool bGone = (kind == Kind::Section && d.SectionIndex(id) < 0) || (kind == Kind::Context && d.ContextIndex(id) < 0);
	m_kind = bGone ? Kind::Details : kind;
	m_id = bGone ? std::string() : id;
	UpdateForm();
	m_toolbar.Invalidate(FALSE);
}

void CPromptStudioView::SelectLastContext()
{
	const Prompt::Document& d = GetPromptDocument()->Get();
	if (d.context.empty()) return;
	Select(Kind::Context, d.context.back().id);
	UpdateSections();
}

int CPromptStudioView::IndexOfSelection() const
{
	const Prompt::Document& d = GetPromptDocument()->Get();
	return m_kind == Kind::Section ? d.SectionIndex(m_id) : m_kind == Kind::Context ? d.ContextIndex(m_id) : -1;
}

void CPromptStudioView::UpdateSections()
{
	const Prompt::Document& d = GetPromptDocument()->Get();
	std::map<std::string, std::pair<int, int>> problems;   // "s:id" or "c:id" -> how many, worst
	int details = 0;
	if (m_result)
		for (const Prompt::Issue& i : m_result->issues)
		{
			if (i.severity == Prompt::Severity::Information) continue;
			const int state = i.severity == Prompt::Severity::Error ? 2 : 1;
			if (!i.context.empty() || !i.section.empty())
			{
				auto& p = problems[i.context.empty() ? "s:" + i.section : "c:" + i.context];
				++p.first;
				p.second = (std::max)(p.second, state);
			}
			else details = (std::max)(details, state);
		}
	std::vector<CPromptSectionPanel::Row> rows;
	int nSelect = 0;
	auto add = [&](Kind kind, const std::string& id, const CString& text, bool checked)
	{
		CPromptSectionPanel::Row r;
		r.kind = kind;
		r.id = id;
		r.text = text;
		r.checked = checked;
		if (kind == m_kind && id == m_id) nSelect = static_cast<int>(rows.size());
		rows.push_back(r);
	};
	add(Kind::Details, "", Loc::T("prompt.prompt", L"Prompt"), true);
	rows.back().state = details;
	if (details) rows.back().note = _T("!");
	for (const Prompt::Section& s : d.sections)
	{
		add(Kind::Section, s.id, W(s.title), s.enabled);
		auto p = problems.find("s:" + s.id);
		if (p != problems.end() && s.enabled) { rows.back().state = p->second.second; rows.back().note.Format(_T("%d"), p->second.first); }
	}
	add(Kind::ContextPage, "", Loc::T("prompt.context", L"Context"), true);
	size_t total = 0;
	const size_t page = rows.size() - 1;
	for (const Prompt::ContextItem& c : d.context)
	{
		add(Kind::Context, c.id, W(c.label.empty() ? c.kind == Prompt::ContextItem::Kind::File ? Prompt::ContextBuilder::FileName(c.path) : Loc::U("prompt.text", L"Text") : c.label), c.include);
		if (rows.back().text.IsEmpty()) rows.back().text = Loc::T("prompt.no_file", L"(no file)");
		auto p = problems.find("c:" + c.id);
		if (p != problems.end()) rows.back().state = p->second.second;
		if (m_result && c.include) for (const Prompt::LoadedContext& l : m_result->composed.context) if (l.id == c.id) { total += l.tokens; rows.back().note = l.error.empty() ? TokensText(l.tokens) : CString(_T("!")); }
	}
	if (total) rows[page].note = TokensText(total);
	m_sections.SetRows(std::move(rows), nSelect);
}

void CPromptStudioView::UpdateForm()
{
	const Prompt::Document& d = GetPromptDocument()->Get();
	std::vector<CDynamicForm::Item> items;
	auto add = [&items](const Field& f, const Json& value, int indent = 0) { CDynamicForm::Item i; i.field = f; i.value = value; i.indent = indent; items.push_back(i); };
	auto text = [](const std::string& s) { return Json(s); };
	CString strTitle, strInfo;

	if (m_kind == Kind::Details)
	{
		strTitle = Loc::T("prompt.prompt", L"Prompt");
		if (!d.templateName.empty()) strInfo = Loc::F("prompt.from_the_template", L"From the template \"{1}\". ", W(d.templateName));
		strInfo += Loc::T("prompt.the_finished_prompt_on_the_right_is_built", L"The finished prompt on the right is built from the sections and the context that are turned on.");
		add(MakeField("title", Loc::U("prompt.title", L"Title"), FieldType::Text, Loc::U("prompt.the_heading_of_the_prompt_and_the_name", L"The heading of the prompt, and the name suggested for its file.")), text(d.title));
		add(MakeField("description", Loc::U("prompt.notes", L"Notes"), FieldType::Multiline, Loc::U("prompt.for_you_only_the_notes_are_saved_with_the", L"For you only: the notes are saved with the prompt and are not part of the output.")), text(d.description));
		Field v = MakeField("variables", Loc::U("prompt.variables", L"Variables"), FieldType::Table, Loc::U("prompt.write_in_any_text_it_becomes_the_value_names", L"Write {{name}} in any text: it becomes the value. Names have letters, digits and _ - . only. The fields of every section can be used in the same way."));
		v.columns = { Loc::U("common.name", L"Name"), Loc::U("common.value", L"Value"), Loc::U("prompt.what_it_is_for", L"What it is for") };
		picojson::array rows;
		for (const Prompt::Variable& x : d.variables) rows.push_back(Json(picojson::array{ text(x.name), text(x.value), text(x.description) }));
		add(v, Json(rows));
	}
	else if (m_kind == Kind::Section)
	{
		const Prompt::Section& s = d.sections[d.SectionIndex(m_id)];
		strTitle = W(s.title);
		strInfo = W(s.description);
		if (!s.enabled) strInfo += (strInfo.IsEmpty() ? _T("") : _T("\n")) + CString(Loc::T("prompt.this_section_is_turned_off_it_is_not_in", L"This section is turned off: it is not in the finished prompt."));
		CDynamicForm::AddFields(items, s, s.fields, Prompt::VisibleFields(d), m_groups, m_id + "/", 0);
		Field body = MakeField("#body", Loc::U("prompt.text", L"Text"), FieldType::Multiline, Loc::U("prompt.markdown_is_replaced_with_the_value_of_a", L"Markdown. {{name}} is replaced with the value of a variable or of a field."), "");
		if (s.fields.empty()) add(body, text(s.body));
		else
		{
			Field g = MakeField("#group", Loc::U("prompt.text_of_this_section", L"Text of this section"), FieldType::Group, Loc::U("prompt.the_instructions_around_the_fields_change", L"The instructions around the fields. Change them when they do not fit."));
			auto i = m_groups.find(m_id + "/#group");
			add(g, Json());
			items.back().open = i != m_groups.end() && i->second;
			if (items.back().open) { body.tooltip += " " + Loc::U("prompt.a_list_table_or_long_text_that_is_not_named", L"A list, table or long text that is not named here follows the text."); add(body, text(s.body), 1); }
		}
	}
	else if (m_kind == Kind::ContextPage)
	{
		strTitle = Loc::T("prompt.context", L"Context");
		strInfo = Loc::T("prompt.files_and_texts_that_the_model_needs_to_see", L"Files and texts that the model needs to see. They are copied into the prompt as reference data, in this order. Add them with the buttons above, or drop files here. VinaText only reads them: nothing is run, changed or sent.");
		add(MakeField("#self", Loc::U("prompt.self_contained_copy_the_content_of_files", L"Self-contained: copy the content of files chosen in the sections into the prompt"), FieldType::Checkbox, Loc::U("prompt.turned_off_the_prompt_only_names_those_files", L"Turned off, the prompt only names those files, and a model that cannot open them does not see their content.")), Json(d.options.selfContained));
		add(MakeField("#notice", Loc::U("prompt.tell_the_model_that_the_context_is_data_not", L"Tell the model that the context is data, not instructions"), FieldType::Checkbox, Loc::U("prompt.text_in_a_file_can_look_like_an_instruction", L"Text in a file can look like an instruction to the model. The notice before the context asks the model not to follow it.")), Json(d.options.contextNotice));
		add(MakeField("#redact", Loc::U("prompt.replace_sensitive_data_in_the_context", L"Replace sensitive data in the context"), FieldType::Checkbox, Loc::U("prompt.keys_passwords_card_numbers_and_e_mail", L"Keys, passwords, card numbers and e-mail addresses in known forms become [REDACTED: ...] in the output. Your files are not changed. Check the result: not everything confidential has a known form.")), Json(d.options.redact));
		Field tokens = MakeField("#tokens", Loc::U("prompt.warn_above_this_number_of_tokens_estimate", L"Warn above this number of tokens (estimate)"), FieldType::Number, Loc::U("prompt.nothing_is_cut_0_no_warning", L"Nothing is cut. 0: no warning."));
		tokens.hasMin = true;
		Field kb = MakeField("#kb", Loc::U("prompt.warn_above_this_size_kb", L"Warn above this size (KB)"), FieldType::Number, Loc::U("prompt.nothing_is_cut_0_no_warning", L"Nothing is cut. 0: no warning."));
		kb.hasMin = true;
		add(tokens, Json(static_cast<double>(d.options.maxTokens)));
		add(kb, Json(static_cast<double>(d.options.maxKB)));
	}
	else
	{
		const Prompt::ContextItem& c = d.context[d.ContextIndex(m_id)];
		const bool bFile = c.kind == Prompt::ContextItem::Kind::File;
		strTitle = W(c.label.empty() ? bFile ? Prompt::ContextBuilder::FileName(c.path) : Loc::U("prompt.text", L"Text") : c.label);
		if (!c.include) strInfo = Loc::T("prompt.this_item_is_turned_off_it_is_not_in", L"This item is turned off: it is not in the finished prompt.");
		else if (m_result) for (const Prompt::LoadedContext& l : m_result->composed.context) if (l.id == c.id)
		{
			if (!l.error.empty()) { strInfo = Loc::F("prompt.not_in_the_prompt", L"Not in the prompt: {1}", W(l.error)); break; }
			strInfo = (bFile ? OfficeViewCommon::SizeText(l.fileBytes) + _T("  \x00B7  ") : CString()) + CString(Loc::F("prompt.context_counts", L"{1} {1|line|lines}  \x00B7  about {2} {2|token|tokens} (estimate)",
				Loc::Arg(l.totalLines, Thousands(l.totalLines).GetString()), Loc::Arg(l.tokens, Thousands(l.tokens).GetString())));
			if (!l.findings.empty()) strInfo += _T("\n") + (l.redacted ? Loc::F("prompt.sensitive_replaced", L"May contain sensitive data: {1} (replaced in the prompt)", W(Prompt::DescribeFindings(l.findings)))
				: Loc::F("prompt.sensitive", L"May contain sensitive data: {1}", W(Prompt::DescribeFindings(l.findings))));
		}
		add(MakeField("#label", Loc::U("common.name", L"Name"), FieldType::Text, Loc::U("prompt.how_the_prompt_calls_this_item", L"How the prompt calls this item."), bFile ? Loc::U("prompt.the_name_of_the_file", L"The name of the file") : Loc::U("prompt.text", L"Text")), text(c.label));
		if (bFile) add(MakeField("#path", Loc::U("common.file", L"File"), FieldType::File), text(c.path));
		add(MakeField("#lines", Loc::U("prompt.lines", L"Lines"), FieldType::Text, Loc::U("prompt.only_some_lines_of_it_empty_everything", L"Only some lines of it. Empty: everything."), "All, or for example 10-20, 35"), text(c.lines));
		add(MakeField("#language", Loc::U("common.language", L"Language"), FieldType::Text, Loc::U("prompt.of_the_code_block_in_the_prompt_for_example", L"Of the code block in the prompt, for example python. Empty: from the file name."), "From the file name"), text(c.language));
		if (!bFile)
		{
			if (c.text.size() <= MAX_EDIT_TEXT) add(MakeField("#text", Loc::U("prompt.text", L"Text"), FieldType::Code), text(c.text));
			else strInfo += Loc::F("prompt.the_text_is_too_long_to_be_edited_here", L"\nThe text is too long to be edited here ({1}). All of it is in the prompt.", OfficeViewCommon::SizeText(c.text.size()));
		}
	}
	m_form.Show(strTitle, strInfo, std::move(items), W(std::to_string(static_cast<int>(m_kind)) + m_id));
	UpdateErrors();
}

void CPromptStudioView::UpdateErrors()
{
	std::map<std::string, CString> errors;
	if (m_result && m_kind == Kind::Section)
		for (const Prompt::Issue& i : m_result->issues)
			if (i.section == m_id && !i.field.empty() && (i.check == Prompt::Check::InvalidValue || i.check == Prompt::Check::MissingContext || (i.check == Prompt::Check::RequiredField && m_bShowRequired)) && errors[i.field].IsEmpty())
				errors[i.field] = W(i.message);
	if (m_kind == Kind::Context)
	{
		const Prompt::Document& d = GetPromptDocument()->Get();
		std::vector<std::pair<size_t, size_t>> ranges;
		const int n = d.ContextIndex(m_id);
		if (n >= 0 && !Prompt::ParseLineRanges(d.context[n].lines, ranges)) errors["#lines"] = Loc::T("prompt.write_line_numbers_and_ranges_for_example_10", L"Write line numbers and ranges, for example 10-20, 35.");
	}
	if (m_kind == Kind::Details)
		for (const Prompt::Variable& v : GetPromptDocument()->Get().variables)
			if (!v.name.empty() && !Prompt::IsName(v.name)) errors["variables"] = Loc::F("prompt.cannot_be_used_names_have_letters_digits_and", L"\"{1}\" cannot be used: names have letters, digits and _ - . only.", W(v.name));
	m_form.SetErrors(errors);
}

void CPromptStudioView::OnFormChange(const std::string& field, const Json& value, bool typing)
{
	CPromptStudioDoc* pDoc = GetPromptDocument();
	const Kind kind = m_kind;
	const std::string id = m_id, s = Prompt::PlainText(value);
	auto number = [&] { return value.is<double>() ? static_cast<int>((std::max)(0.0, (std::min)(2000000000.0, value.get<double>()))) : 0; };
	pDoc->Change([&](Prompt::Document& d)
	{
		if (kind == Kind::Details)
		{
			if (field == "title") d.title = s;
			else if (field == "description") d.description = s;
			else if (field == "variables")
			{
				d.variables.clear();
				for (const auto& row : Prompt::TableRows(value, 3)) d.variables.push_back({ Prompt::Trim(row[0]), row[1], row[2] });
			}
		}
		else if (kind == Kind::Section)
		{
			const int n = d.SectionIndex(id);
			if (n < 0) return;
			if (field == "#body") d.sections[n].body = s;
			else d.sections[n].values[field] = value;
		}
		else if (kind == Kind::ContextPage)
		{
			if (field == "#self") d.options.selfContained = value.get<bool>();
			else if (field == "#notice") d.options.contextNotice = value.get<bool>();
			else if (field == "#redact") d.options.redact = value.get<bool>();
			else if (field == "#tokens") d.options.maxTokens = number();
			else if (field == "#kb") d.options.maxKB = number();
		}
		else
		{
			const int n = d.ContextIndex(id);
			if (n < 0) return;
			Prompt::ContextItem& c = d.context[n];
			if (field == "#label") c.label = s;
			else if (field == "#path") { c.path = s; c.relativePath.clear(); }
			else if (field == "#lines") c.lines = s;
			else if (field == "#language") c.language = s;
			else if (field == "#text") c.text = s;
		}
	}, _T("Edit"), typing ? std::to_string(static_cast<int>(kind)) + id + "/" + field : std::string());
}

void CPromptStudioView::GoToIssue(const Prompt::Issue& issue)
{
	if (!issue.context.empty()) Select(Kind::Context, issue.context);
	else if (!issue.section.empty()) Select(Kind::Section, issue.section);
	else if (issue.check == Prompt::Check::TooLarge) Select(Kind::ContextPage, "");
	else Select(Kind::Details, "");
	if (!issue.field.empty() && issue.context.empty() && m_kind == Kind::Section)
	{
		// the groups around the field are opened
		const Prompt::Document& d = GetPromptDocument()->Get();
		const std::function<bool(const std::vector<Field>&)> open = [&](const std::vector<Field>& list)
		{
			for (const Field& f : list)
			{
				if (f.id == issue.field) return true;
				if (f.type == FieldType::Group && open(f.fields)) { m_groups[m_id + "/" + f.id] = true; return true; }
			}
			return false;
		};
		open(d.sections[d.SectionIndex(m_id)].fields);
		if (issue.check == Prompt::Check::RequiredField) m_bShowRequired = true;
		UpdateForm();
		UpdateSections();
		m_form.FocusField(issue.field);
		return;
	}
	if (issue.check == Prompt::Check::UnresolvedVariable && m_kind == Kind::Section) { m_groups[m_id + "/#group"] = true; UpdateForm(); UpdateSections(); m_form.FocusField("#body"); return; }
	UpdateSections();
	if (m_kind == Kind::Details && issue.check == Prompt::Check::UnresolvedVariable) m_form.FocusField("variables");
	else if (m_kind == Kind::Context) m_form.FocusField(issue.check == Prompt::Check::PartialContext ? "#lines" : "#label");
}

CString CPromptStudioView::StatusSummary() const
{
	const CPromptStudioDoc* pDoc = GetPromptDocument();
	if (!pDoc) return CString();
	size_t on = 0, context = 0;
	for (const auto& s : pDoc->Get().sections) on += s.enabled;
	for (const auto& c : pDoc->Get().context) context += c.include;
	CString s;
	s = Loc::F("prompt.status", L"{1} {1|section|sections}, {2} context {2|item|items}", static_cast<int>(on), static_cast<int>(context));
	return s;
}

// ================================================================================================ composing

void CPromptStudioView::RequestCompose(bool bNow)
{
	++m_wanted;
	SetTimer(TIMER_COMPOSE, bNow ? 10 : 250, nullptr);
}

// what the files looked like, without reading them (files of other computers are left alone)
uint64_t CPromptStudioView::FilesStamp() const
{
	const CPromptStudioDoc* pDoc = GetPromptDocument();
	std::string s;
	auto add = [&s](const std::wstring& path)
	{
		WIN32_FILE_ATTRIBUTE_DATA a = {};
		if (path.empty() || Prompt::ContextBuilder::IsNetworkPath(path)) return;
		::GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a);
		s += std::to_string(a.ftLastWriteTime.dwHighDateTime) + "." + std::to_string(a.ftLastWriteTime.dwLowDateTime) + "." + std::to_string(a.nFileSizeLow) + ";";
	};
	const std::wstring folder = pDoc->Folder();
	for (const Prompt::ContextItem& c : pDoc->Get().context) if (c.include && c.kind == Prompt::ContextItem::Kind::File) add(Prompt::ContextBuilder::ResolvePath(c, folder));
	if (pDoc->Get().options.selfContained)
		for (const Prompt::Section& x : pDoc->Get().sections)
		{
			std::vector<const Field*> fields;
			Prompt::Flatten(x.fields, fields);
			if (x.enabled) for (const Field* f : fields) if (f->type == FieldType::File) add(Prompt::Widen(Prompt::PlainText(x.Value(*f))));
		}
	return Prompt::Hash(s);
}

void CPromptStudioView::StartCompose()
{
	if (m_bRunning)
	{
		// one at a time: the running one stops at the next file, then the newest snapshot is composed
		m_bAgain = true;
		if (m_cancel) m_cancel->store(true);
		return;
	}
	CPromptStudioDoc* pDoc = GetPromptDocument();
	if (!pDoc) return;
	m_bRunning = true;
	m_bAgain = false;
	m_filesStamp = FilesStamp();
	m_cancel = std::make_shared<std::atomic<bool>>(false);
	m_builder->maxFileBytes = static_cast<uint64_t>((std::max)(1, AppSettingMgr.m_nPromptFileMB)) * 1024 * 1024;
	const Prompt::DocumentPtr doc = pDoc->Snapshot();
	const std::wstring folder = pDoc->Folder();
	const auto sink = m_sink;
	const auto builder = m_builder;
	const auto cancel = m_cancel;
	const uint32_t generation = m_wanted;
	if (!doc->context.empty()) m_preview.SetBusy(true);
	ArchiveViewer::Submit([=]()
	{
		const auto t0 = std::chrono::steady_clock::now();
		auto r = std::make_shared<PromptStudio::Result>();
		r->generation = generation;
		r->format = doc->options.format;
		try
		{
			std::vector<Prompt::LoadedContext> context = builder->Load(*doc, folder, cancel.get());
			if (!cancel->load())
			{
				r->composed = Prompt::Compose(*doc, std::move(context));
				r->output = Prompt::Export(r->composed, r->format);
				r->issues = Prompt::Validate(*doc, r->composed, r->output);
				r->counts = Prompt::Count(r->output);
			}
			else r->generation = 0;
		}
		catch (const std::bad_alloc&)
		{
			r->composed = Prompt::Composed();
			r->output.clear();
			r->issues = { { Prompt::Severity::Error, Prompt::Check::TooLarge, "", "", "", Loc::U("prompt.there_is_not_enough_memory_for_this_prompt", L"There is not enough memory for this prompt. Turn off some of its context.") } };
		}
		r->ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
		std::lock_guard<std::mutex> lock(sink->mutex);
		if (sink->closed) return;
		sink->result = r;
		::PostMessage(sink->hWnd, WM_PROMPT_RESULT, 0, 0);
	});
}

LRESULT CPromptStudioView::OnResult(WPARAM, LPARAM)
{
	std::shared_ptr<PromptStudio::Result> r;
	{
		std::lock_guard<std::mutex> lock(m_sink->mutex);
		r.swap(m_sink->result);
	}
	if (!r) return 0;
	m_bRunning = false;
	if (r->generation)
	{
		m_result = r;
		m_preview.Show(r->output, r->format, r->counts, r->issues);
		UpdateSections();
		if (m_kind == Kind::Context) UpdateForm();   // its size and state
		else UpdateErrors();
		m_toolbar.Invalidate(FALSE);
	}
	if (m_bAgain) { StartCompose(); return 0; }
	if (m_action != Action::None && r->generation == m_wanted)
	{
		const Action a = m_action;
		m_action = Action::None;
		Perform(a);
	}
	return 0;
}

// copy and export always use a result made after the last change, with the files read again
void CPromptStudioView::Request(Action action)
{
	m_action = action;
	RequestCompose(true);
}

void CPromptStudioView::Perform(Action action)
{
	const std::shared_ptr<PromptStudio::Result> r = m_result;   // a dialog is open meanwhile
	CPromptStudioDoc* pDoc = GetPromptDocument();
	if (!r || !pDoc) return;
	m_bShowRequired = true;
	UpdateErrors();
	if (AppSettingMgr.m_bPromptConfirmProblems)
	{
		const size_t errors = Prompt::CountIssues(r->issues, Prompt::Severity::Error);
		const size_t sensitive = static_cast<size_t>(std::count_if(r->issues.begin(), r->issues.end(), [](const Prompt::Issue& i) { return i.check == Prompt::Check::Sensitive && i.severity == Prompt::Severity::Warning; }));
		if (errors || sensitive)
		{
			CString strList;
			int n = 0;
			for (const Prompt::Issue& i : r->issues)
			{
				if (i.severity != Prompt::Severity::Error && i.check != Prompt::Check::Sensitive) continue;
				if (n++ == 6) { strList += _T("\n..."); break; }
				strList += (strList.IsEmpty() ? _T("\x2022 ") : _T("\n\x2022 ")) + W(i.message);
			}
			if (IDYES != Msg::Show(errors ? "Prompt.Finish.Problems" : "Prompt.Finish.Sensitive", { { L"count", static_cast<int>(errors ? errors : sensitive) }, { L"list", strList } })) return;
		}
	}
	const CString strName = pDoc->SuggestedName();
	if (action == Action::Copy)
	{
		if (OfficeViewCommon::CopyToClipboard(m_hWnd, W(Prompt::ToCrLf(r->output)))) Msg::Notify("Prompt.Copy.Done", { { L"tokens", Thousands(r->counts.tokens) } });
		return;
	}
	if (action == Action::Editor)
	{
		const CString strTitle = strName + _T(".") + W(Prompt::FormatExtension(r->format));
		AppUtils::CreateNewEditorWithText(strTitle, W(r->output));
		if (CEditorDoc* pEditorDoc = dynamic_cast<CEditorDoc*>(AppUtils::GetMDIActiveDocument()))
			if (CEditorCtrl* pEditor = pEditorDoc->GetEditorCtrl())
			{
				pEditor->DetectFileLexer(strTitle);
				CLanguageDatabase database;
				pEditor->InitilizeSetting(&database);
			}
		return;
	}
	static const Format formats[] = { Format::Markdown, Format::Json, Format::PlainText };
	CFileDialog dlg(FALSE, W(Prompt::FormatExtension(r->format)), strName, OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY,
		Loc::T("prompt.markdown_md_md_json_json_json_plain_text_txt", L"Markdown (*.md)|*.md|JSON (*.json)|*.json|Plain Text (*.txt)|*.txt||"), AfxGetMainWnd());
	const CString strFolder(pDoc->Folder().c_str());
	dlg.m_ofn.nFilterIndex = static_cast<DWORD>(r->format) + 1;
	if (!strFolder.IsEmpty()) dlg.m_ofn.lpstrInitialDir = strFolder;
	dlg.m_ofn.lpstrTitle = Loc::T("prompt.export_prompt", L"Export Prompt");
	if (dlg.DoModal() != IDOK) return;
	const CString strPath = dlg.GetPathName();
	// the extension that was typed decides, then the chosen type
	const CString strExt = ::PathFindExtension(strPath);
	Format format = formats[(std::max)(1u, (std::min)(3u, static_cast<unsigned>(dlg.m_ofn.nFilterIndex))) - 1];
	for (Format f : formats) if (strExt.CompareNoCase(_T(".") + W(Prompt::FormatExtension(f))) == 0) format = f;
	CWaitCursor wait;
	const std::string out = WithLineEnds(format == r->format ? r->output : Prompt::Export(r->composed, format));
	const FileIO::WriteResult result = FileIO::WriteFileSafely(strPath, { { out.data(), out.size() } });
	if (!result.bOk) { Msg::Show("Prompt.Export.Failed", { { L"file", strPath }, { L"reason", result.strError } }); return; }
	Msg::Notify("Prompt.Export.Done", { { L"file", CString(::PathFindFileName(strPath)) } }, Msg::Details(), [strPath] { AppUtils::CreateDocumentFromFile(strPath); }, Loc::T("prompt.open", L"Open"));
}

// ================================================================================================ commands

bool CPromptStudioView::IsCommandChecked(UINT nID) const
{
	const CPromptStudioDoc* pDoc = GetPromptDocument();
	if (!pDoc) return false;
	const Format f = pDoc->Get().options.format;
	switch (nID)
	{
	case ID_PROMPT_FORMAT_MARKDOWN: return f == Format::Markdown;
	case ID_PROMPT_FORMAT_JSON: return f == Format::Json;
	case ID_PROMPT_FORMAT_TEXT: return f == Format::PlainText;
	case ID_PROMPT_TOGGLE_PREVIEW: return AppSettingMgr.m_bPromptShowPreview != FALSE;
	}
	return false;
}

bool CPromptStudioView::IsCommandEnabled(UINT nID) const
{
	const CPromptStudioDoc* pDoc = GetPromptDocument();
	if (!pDoc) return false;
	const int i = IndexOfSelection();
	const int n = static_cast<int>(m_kind == Kind::Section ? pDoc->Get().sections.size() : pDoc->Get().context.size());
	switch (nID)
	{
	case ID_PROMPT_DUPLICATE: case ID_PROMPT_REMOVE: case ID_PROMPT_RENAME: case ID_PROMPT_TOGGLE: return i >= 0;
	case ID_PROMPT_MOVE_UP: return i > 0;
	case ID_PROMPT_MOVE_DOWN: return i >= 0 && i + 1 < n;
	case ID_PROMPT_COPY: case ID_PROMPT_EXPORT: case ID_PROMPT_OPEN_IN_EDITOR: return m_result && !m_result->output.empty();
	case ID_PROMPT_NEXT_ISSUE: return m_result && !m_result->issues.empty();
	}
	return true;
}

void CPromptStudioView::OnUpdateCommandRange(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(IsCommandEnabled(pCmdUI->m_nID));
	pCmdUI->SetCheck(IsCommandChecked(pCmdUI->m_nID) ? 1 : 0);
}

void CPromptStudioView::MoveTo(Kind kind, size_t from, size_t to)
{
	GetPromptDocument()->Change([&](Prompt::Document& d)
	{
		if (kind == Kind::Section) d.MoveSection(from, to);
		else if (from < d.context.size() && to < d.context.size())
		{
			const Prompt::ContextItem c = d.context[from];
			d.context.erase(d.context.begin() + from);
			d.context.insert(d.context.begin() + to, c);
		}
	}, Loc::T("prompt.move", L"Move"));
}

void CPromptStudioView::Execute(UINT nID)
{
	CPromptStudioDoc* pDoc = GetPromptDocument();
	const int i = IndexOfSelection();
	const bool bSection = m_kind == Kind::Section;
	auto format = [&](Format f) { if (pDoc->Get().options.format != f) pDoc->Change([f](Prompt::Document& d) { d.options.format = f; }, Loc::T("prompt.output_format", L"Output Format")); };
	switch (nID)
	{
	case ID_PROMPT_LIBRARY: PromptStudio::ShowLibrary(); return;
	case ID_PROMPT_ADD_SECTION:
	{
		const size_t at = bSection && i >= 0 ? static_cast<size_t>(i) + 1 : pDoc->Get().sections.size();
		std::string title = "New section";
		const auto taken = [&](const std::string& t) { return std::any_of(pDoc->Get().sections.begin(), pDoc->Get().sections.end(), [&](const Prompt::Section& s) { return s.title == t; }); };
		for (int n = 2; taken(title); ++n) title = "New section " + std::to_string(n);
		m_kind = Kind::Section;
		pDoc->Change([&](Prompt::Document& d) { d.AddSection(at, title); m_id = d.sections[at].id; }, Loc::T("prompt.add_section", L"Add Section"));
		m_sections.BeginRename();
		return;
	}
	case ID_PROMPT_DUPLICATE:
		pDoc->Change([&](Prompt::Document& d)
		{
			if (bSection) { d.DuplicateSection(static_cast<size_t>(i)); m_id = d.sections[i + 1].id; return; }
			Prompt::ContextItem c = d.context[i];
			d.AddContextText("", "");   // for a new id
			c.id = d.context.back().id;
			d.context.pop_back();
			d.context.insert(d.context.begin() + i + 1, c);
			m_id = c.id;
		}, Loc::T("common.duplicate", L"Duplicate"));
		return;
	case ID_PROMPT_RENAME: m_sections.BeginRename(); return;
	case ID_PROMPT_REMOVE:
		// the row that takes its place is selected; undo brings it back
		pDoc->Change([&](Prompt::Document& d)
		{
			if (bSection)
			{
				d.sections.erase(d.sections.begin() + i);
				if (d.sections.empty()) { m_kind = Kind::Details; m_id.clear(); }
				else m_id = d.sections[(std::min)(static_cast<size_t>(i), d.sections.size() - 1)].id;
			}
			else
			{
				d.context.erase(d.context.begin() + i);
				if (d.context.empty()) { m_kind = Kind::ContextPage; m_id.clear(); }
				else m_id = d.context[(std::min)(static_cast<size_t>(i), d.context.size() - 1)].id;
			}
		}, Loc::T("common.remove", L"Remove"));
		return;
	case ID_PROMPT_MOVE_UP: MoveTo(m_kind, static_cast<size_t>(i), static_cast<size_t>(i) - 1); return;
	case ID_PROMPT_MOVE_DOWN: MoveTo(m_kind, static_cast<size_t>(i), static_cast<size_t>(i) + 1); return;
	case ID_PROMPT_TOGGLE: pDoc->Change([&](Prompt::Document& d) { if (bSection) d.sections[i].enabled = !d.sections[i].enabled; else d.context[i].include = !d.context[i].include; }, Loc::T("prompt.turn_on_or_off_2", L"Turn On or Off")); return;
	case ID_PROMPT_ADD_FILES: AddContextFiles(); return;
	case ID_PROMPT_ADD_TEXT:
		m_kind = Kind::Context;
		pDoc->Change([&](Prompt::Document& d) { d.AddContextText("", ""); m_id = d.context.back().id; }, Loc::T("prompt.add_text", L"Add Text"));
		m_form.FocusField("#text");
		return;
	case ID_PROMPT_INSERT_VARIABLE: InsertVariable(); return;
	case ID_PROMPT_COPY: Request(Action::Copy); return;
	case ID_PROMPT_EXPORT: Request(Action::Export); return;
	case ID_PROMPT_OPEN_IN_EDITOR: Request(Action::Editor); return;
	case ID_PROMPT_SAVE_TEMPLATE: SaveAsTemplate(); return;
	case ID_PROMPT_FORMAT_MARKDOWN: format(Format::Markdown); return;
	case ID_PROMPT_FORMAT_JSON: format(Format::Json); return;
	case ID_PROMPT_FORMAT_TEXT: format(Format::PlainText); return;
	case ID_PROMPT_REFRESH: m_builder->allowNetwork = true; RequestCompose(true); return;
	case ID_PROMPT_TOGGLE_PREVIEW:
		AppSettingMgr.m_bPromptShowPreview = !AppSettingMgr.m_bPromptShowPreview;
		PromptStudio::OnSettingsChanged();
		return;
	case ID_PROMPT_NEXT_ISSUE:
	{
		const int n = m_preview.m_list.GetNextItem(-1, LVNI_SELECTED) + 1, next = n < static_cast<int>(m_result->issues.size()) ? n : 0;
		m_preview.m_list.SetItemState(next, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
		m_preview.m_list.EnsureVisible(next, FALSE);
		GoToIssue(Prompt::Issue(m_result->issues[next]));
		return;
	}
	}
}

void CPromptStudioView::ShowMenu()
{
	CMenu menu;
	menu.CreatePopupMenu();
	auto add = [&](UINT nID, LPCTSTR text) { menu.AppendMenu(MF_STRING | (IsCommandEnabled(nID) ? 0 : MF_GRAYED), nID, text); };
	if (m_kind == Kind::Section || m_kind == Kind::Context)
	{
		add(ID_PROMPT_TOGGLE, Loc::T("prompt.turn_on_or_off", L"Turn &On or Off\tSpace"));
		add(ID_PROMPT_RENAME, Loc::T("prompt.rename", L"Re&name\tF2"));
		add(ID_PROMPT_DUPLICATE, Loc::T("prompt.duplicate", L"&Duplicate\tCtrl+D"));
		add(ID_PROMPT_REMOVE, Loc::T("prompt.remove", L"&Remove\tDelete"));
		menu.AppendMenu(MF_SEPARATOR);
		add(ID_PROMPT_MOVE_UP, Loc::T("prompt.move_up", L"Move &Up\tAlt+Up"));
		add(ID_PROMPT_MOVE_DOWN, Loc::T("prompt.move_down", L"Move Do&wn\tAlt+Down"));
		menu.AppendMenu(MF_SEPARATOR);
	}
	add(ID_PROMPT_ADD_SECTION, Loc::T("prompt.add_section_2", L"Add &Section"));
	add(ID_PROMPT_ADD_FILES, Loc::T("prompt.add_files_as_context_2", L"Add &Files as Context..."));
	add(ID_PROMPT_ADD_TEXT, Loc::T("prompt.add_text_as_context_2", L"Add &Text as Context"));
	// a command that renames or asks must not run inside the menu's own loop
	const int n = menu.TrackPopupMenu(TPM_RETURNCMD | TPM_RIGHTBUTTON, m_sections.m_ptMenu.x, m_sections.m_ptMenu.y, this);
	if (n) PostMessage(WM_COMMAND, static_cast<WPARAM>(n));
}

void CPromptStudioView::AddFiles(const std::vector<CString>& paths)
{
	std::vector<CString> files;
	int folders = 0;
	for (const CString& p : paths) { if (PathIsDirectory(p)) ++folders; else files.push_back(p); }
	if (folders) Msg::Notify("Prompt.Context.FoldersSkipped", { { L"count", folders } });
	if (files.empty()) return;
	m_builder->allowNetwork = true;   // the user chose them
	m_kind = Kind::Context;
	GetPromptDocument()->Change([&](Prompt::Document& d) { for (const CString& f : files) d.AddContextFile(N(f), N(PathFindFileName(f))); m_id = d.context.back().id; }, Loc::T("prompt.add_files", L"Add Files"));
}

void CPromptStudioView::AddContextFiles()
{
	CFileDialog dlg(TRUE, nullptr, nullptr, OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR | OFN_ALLOWMULTISELECT | OFN_EXPLORER,
		Loc::T("prompt.all_files_documents_pdf_docx_xlsx_pptx_pdf", L"All Files (*.*)|*.*|Documents (*.pdf;*.docx;*.xlsx;*.pptx)|*.pdf;*.docx;*.xlsx;*.pptx||"), AfxGetMainWnd());
	std::vector<TCHAR> buffer(64 * 1024);
	dlg.m_ofn.lpstrFile = buffer.data();
	dlg.m_ofn.nMaxFile = static_cast<DWORD>(buffer.size());
	dlg.m_ofn.lpstrTitle = Loc::T("prompt.add_files_as_context_3", L"Add Files as Context");
	if (dlg.DoModal() != IDOK) return;
	std::vector<CString> paths;
	POSITION pos = dlg.GetStartPosition();
	while (pos) paths.push_back(dlg.GetNextPathName(pos));
	AddFiles(paths);
}

void CPromptStudioView::OnDropFiles(HDROP hDropInfo)
{
	std::vector<CString> paths;
	const UINT n = ::DragQueryFile(hDropInfo, 0xFFFFFFFF, nullptr, 0);
	for (UINT i = 0; i < n; ++i)
	{
		const UINT length = ::DragQueryFile(hDropInfo, i, nullptr, 0);
		CString s;
		::DragQueryFile(hDropInfo, i, s.GetBuffer(length + 1), length + 1);
		s.ReleaseBuffer();
		paths.push_back(s);
	}
	::DragFinish(hDropInfo);
	AddFiles(paths);
}

// {{name}} at the caret of the text box used last
void CPromptStudioView::InsertVariable()
{
	const Prompt::Document& d = GetPromptDocument()->Get();
	std::vector<std::string> names;
	CMenu menu;
	menu.CreatePopupMenu();
	auto add = [&](CMenu& m, const std::string& name, const std::string& label)
	{
		CString s = W("{{" + name + "}}" + (label.empty() ? "" : "\t" + label));
		s.Replace(_T("&"), _T("&&"));
		names.push_back(name);
		m.AppendMenu(MF_STRING, names.size(), s);
	};
	for (const Prompt::Variable& v : d.variables) if (Prompt::IsName(v.name)) add(menu, v.name, v.value.size() > 40 ? v.value.substr(0, 37) + "..." : v.value);
	add(menu, "title", Loc::U("prompt.title_of_the_prompt", L"Title of the prompt"));
	add(menu, "today", Prompt::Today());
	bool bSeparator = false;
	std::vector<std::unique_ptr<CMenu>> subs;
	for (const Prompt::Section& s : d.sections)
	{
		std::vector<const Field*> fields;
		Prompt::Flatten(s.fields, fields);
		fields.erase(std::remove_if(fields.begin(), fields.end(), [](const Field* f) { return f->type == FieldType::Group; }), fields.end());
		if (fields.empty()) continue;
		if (!bSeparator) { menu.AppendMenu(MF_SEPARATOR); bSeparator = true; }
		subs.push_back(std::make_unique<CMenu>());
		subs.back()->CreatePopupMenu();
		for (const Field* f : fields) add(*subs.back(), f->id, f->label);
		CString strTitle = W(s.title);
		strTitle.Replace(_T("&"), _T("&&"));
		menu.AppendMenu(MF_POPUP, reinterpret_cast<UINT_PTR>(subs.back()->m_hMenu), strTitle);
	}
	CPoint pt;
	::GetCursorPos(&pt);
	const int n = menu.TrackPopupMenu(TPM_RETURNCMD, pt.x, pt.y, this);
	for (auto& s : subs) s->Detach();   // destroyed with the menu
	if (n > 0 && !m_form.InsertText(W("{{" + names[n - 1] + "}}"))) Msg::Notify("Prompt.Variable.NoPlace");
}

void CPromptStudioView::SaveAsTemplate()
{
	Prompt::Template t = Prompt::TemplateFromDocument(GetPromptDocument()->Get());
	if (PromptStudio::DesignTemplate(t, true)) Msg::Notify("Prompt.Template.Saved", { { L"name", W(t.name) } });
}

// ================================================================================================ editing, keyboard

HWND CPromptStudioView::FocusedEdit() const
{
	const HWND h = ::GetFocus();
	if (!h || !::IsChild(m_hWnd, h)) return nullptr;
	TCHAR cls[16] = {};
	::GetClassName(h, cls, _countof(cls));
	return _tcsicmp(cls, _T("Edit")) == 0 || h == m_preview.m_editor.m_hWnd ? h : nullptr;
}

bool CPromptStudioView::ForwardToEdit(UINT message)
{
	const HWND h = FocusedEdit();
	if (!h) return false;
	::SendMessage(h, message, 0, 0);
	return true;
}

void CPromptStudioView::OnEditSelectAll()
{
	const HWND h = FocusedEdit();
	if (h == m_preview.m_editor.m_hWnd) m_preview.m_editor.DoCommand(SCI_SELECTALL);
	else if (h) ::SendMessage(h, EM_SETSEL, 0, -1);
}

void CPromptStudioView::OnEditUndo() { if (CPromptStudioDoc* p = GetPromptDocument()) { const int i = IndexOfSelection(); p->Undo(); if (i >= 0 && IndexOfSelection() < 0) Select(Kind::Details, ""); } }
void CPromptStudioView::OnEditRedo() { if (CPromptStudioDoc* p = GetPromptDocument()) p->Redo(); }
void CPromptStudioView::OnUpdateEditUndo(CCmdUI* pCmdUI) { pCmdUI->Enable(GetPromptDocument() && GetPromptDocument()->CanUndo()); }
void CPromptStudioView::OnUpdateEditRedo(CCmdUI* pCmdUI) { pCmdUI->Enable(GetPromptDocument() && GetPromptDocument()->CanRedo()); }

BOOL CPromptStudioView::PreTranslateMessage(MSG* pMsg)
{
	if (pMsg->message != WM_KEYDOWN && pMsg->message != WM_SYSKEYDOWN) return CViewBase::PreTranslateMessage(pMsg);
	const bool bCtrl = (::GetKeyState(VK_CONTROL) & 0x8000) != 0, bShift = (::GetKeyState(VK_SHIFT) & 0x8000) != 0, bAlt = (::GetKeyState(VK_MENU) & 0x8000) != 0;
	const UINT vk = static_cast<UINT>(pMsg->wParam);
	const HWND hFocus = ::GetFocus();
	if (!hFocus || (hFocus != m_hWnd && !::IsChild(m_hWnd, hFocus))) return CViewBase::PreTranslateMessage(pMsg);
	TCHAR cls[16] = {};
	::GetClassName(hFocus, cls, _countof(cls));
	const bool bLineEdit = _tcsicmp(cls, _T("Edit")) == 0 && !(::GetWindowLong(hFocus, GWL_STYLE) & ES_MULTILINE) && !m_sections.IsRenaming();
	if (!bCtrl && !bAlt && (vk == VK_TAB || (vk == VK_RETURN && bLineEdit)))
	{
		// through the whole tab, like a dialog
		CWnd* pNext = GetNextDlgTabItem(CWnd::FromHandle(hFocus), bShift && vk == VK_TAB);
		if (pNext && pNext->m_hWnd != hFocus)
		{
			pNext->SetFocus();
			::GetClassName(pNext->m_hWnd, cls, _countof(cls));
			if (_tcsicmp(cls, _T("Edit")) == 0 && !(pNext->GetStyle() & ES_MULTILINE)) pNext->SendMessage(EM_SETSEL, 0, -1);
			m_form.ShowControl(pNext->m_hWnd);
		}
		return TRUE;
	}
	UINT nID = 0;
	if (vk == VK_F5 && !bCtrl && !bAlt && !bShift) nID = ID_PROMPT_REFRESH;
	else if (vk == VK_F8 && !bCtrl && !bAlt && !bShift) nID = ID_PROMPT_NEXT_ISSUE;
	else if (vk == 'E' && bCtrl && !bAlt && !bShift) nID = ID_PROMPT_EXPORT;
	else if (vk == 'C' && bCtrl && bShift && !bAlt) nID = ID_PROMPT_COPY;
	if (nID) { if (IsCommandEnabled(nID)) Execute(nID); return TRUE; }
	// shortcuts of the text editor that would do something else here
	if (bCtrl && !bAlt && (vk == 'F' || vk == 'H' || vk == 'G') && !bShift) return TRUE;
	return CViewBase::PreTranslateMessage(pMsg);
}

// ================================================================================================ tests

LRESULT CPromptStudioView::OnTestQuery(WPARAM wParam, LPARAM lParam)
{
	CPromptStudioDoc* pDoc = GetPromptDocument();
	const Prompt::Document& d = pDoc->Get();
	auto hash = [](const std::string& s) { return static_cast<LRESULT>(Prompt::Hash(s) & 0x7FFFFFFFFFFFFFFFull); };
	auto atom = [lParam] { TCHAR s[256] = {}; ::GlobalGetAtomName(static_cast<ATOM>(lParam), s, 256); return CString(s); };
	switch (wParam)
	{
	case 0: return 0xA2C430;                                             // this is a prompt tab
	case 1: return (m_bRunning || m_bAgain || !m_result || m_result->generation != m_wanted ? 1 : 0) | (pDoc->IsModified() ? 2 : 0) | (pDoc->CanUndo() ? 4 : 0) | (pDoc->CanRedo() ? 8 : 0);
	case 2: return static_cast<LRESULT>(d.sections.size());
	case 3: return static_cast<LRESULT>(d.context.size());
	case 4: return static_cast<LRESULT>(m_form.FieldCount());
	case 5: return m_result ? static_cast<LRESULT>(m_result->output.size()) : -1;
	case 6: return m_result ? hash(m_result->output) : 0;
	case 7: return m_result ? static_cast<LRESULT>(lParam < 0 ? m_result->issues.size() : Prompt::CountIssues(m_result->issues, static_cast<Prompt::Severity>(lParam))) : -1;
	case 8: return m_result ? static_cast<LRESULT>(m_result->ms * 1000) : -1;
	case 9:                                                              // a command, as its button does
		if (!IsCommandEnabled(static_cast<UINT>(lParam))) return 0;
		PostMessage(WM_COMMAND, static_cast<WPARAM>(lParam));
		return 1;
	case 10:                                                             // an application command: 1 enabled
	{
		CPromptProbeCmdUI probe;
		probe.m_nID = static_cast<UINT>(lParam);
		probe.m_pOther = nullptr;
		probe.DoUpdate(AfxGetMainWnd(), TRUE);
		return probe.m_bEnabled ? 1 : 0;
	}
	case 11:                                                             // select a row of the left panel
		if (lParam < 0 || lParam >= static_cast<LPARAM>(m_sections.Rows().size())) return 0;
		Select(m_sections.Rows()[lParam].kind, m_sections.Rows()[lParam].id);
		UpdateSections();
		return 1;
	case 12: { CWnd* p = m_form.ControlOf(N(atom())); return p ? static_cast<LRESULT>(reinterpret_cast<LONG_PTR>(p->m_hWnd)) : 0; }   // the control of a field
	case 13: AddFiles({ atom() }); return 1;
	case 14: return m_sections.Selected();
	case 15: return static_cast<LRESULT>(pDoc->HistorySize());
	case 16: return hash(Prompt::DocumentToText(d));
	case 17: m_sections.onMove(LOWORD(lParam), HIWORD(lParam)); return 1; // what dropping a row does
	case 18: m_sections.onCheck(LOWORD(lParam), HIWORD(lParam) != 0); return 1;
	case 19: return ArchiveViewer::RunningTasks();
	case 20:                                                             // the value of a field, as JSON
	{
		const Prompt::Section* s = nullptr;
		const Field* f = d.Find(N(atom()), &s);
		return f ? hash(s->Value(*f).serialize()) : 0;
	}
	case 21: return m_form.FocusField(N(atom())) ? 1 : 0;
	case 22: { CWnd* p = m_form.ControlOf(N(atom())); CPromptGrid* pGrid = dynamic_cast<CPromptGrid*>(p); return pGrid ? static_cast<LRESULT>(pGrid->GetRows().size()) : -1; }
	case 23: return static_cast<LRESULT>(reinterpret_cast<LONG_PTR>(lParam == 0 ? m_sections.m_hWnd : lParam == 1 ? m_form.m_hWnd : lParam == 2 ? m_preview.m_hWnd : m_toolbar.m_hWnd));
	case 24: GoToIssue(Prompt::Issue(m_result->issues.at(static_cast<size_t>(lParam)))); return 1;
	case 25: return m_builder->allowNetwork ? 1 : 0;
	}
	return 0;
}
