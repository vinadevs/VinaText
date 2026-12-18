/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "../../resource.h"
#include "PromptPreviewPanel.h"
#include "../../EditorDatabase.h"
#include "../../AppSettings.h"
#include "../../AppTheme.h"
#include "../../OfficeViewCommon.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

using PromptUI::Thousands;
using PromptUI::W;

BEGIN_MESSAGE_MAP(CPromptPreviewPanel, CWnd)
	ON_WM_CREATE()
	ON_WM_SIZE()
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_NOTIFY(LVN_ITEMACTIVATE, 3, &CPromptPreviewPanel::OnItemActivate)
	ON_NOTIFY(NM_CLICK, 3, &CPromptPreviewPanel::OnItemActivate)
	ON_NOTIFY(NM_CUSTOMDRAW, 3, &CPromptPreviewPanel::OnCustomDraw)
END_MESSAGE_MAP()

BOOL CPromptPreviewPanel::Create(CWnd* pParent, UINT nID)
{
	return CWnd::CreateEx(WS_EX_CONTROLPARENT, AfxRegisterWndClass(0, ::LoadCursor(nullptr, IDC_ARROW)), _T(""), WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, CRect(0, 0, 0, 0), pParent, nID);
}

int CPromptPreviewPanel::OnCreate(LPCREATESTRUCT lpCreateStruct)
{
	if (CWnd::OnCreate(lpCreateStruct) == -1) return -1;
	m_font.CreatePointFont(90, _T("Segoe UI"));
	m_bar.Create(this, 1);
	m_bar.onCommand = [this](UINT nID, CPoint below) { if (onCommand) onCommand(nID, below); };
	m_bar.isEnabled = [this](UINT nID) { return !isEnabled || isEnabled(nID); };
	m_bar.isChecked = [this](UINT nID) { return isChecked && isChecked(nID); };
	std::vector<CPromptBar::Item> items;
	auto button = [&items](UINT nID, const char* icon, LPCTSTR text, LPCTSTR tip) { CPromptBar::Item i; i.nID = nID; i.szIcon = icon; i.text = text; i.tip = tip; items.push_back(i); };
	button(ID_PROMPT_FORMAT_MARKDOWN, nullptr, _T("Markdown"), Loc::T("prompt.show_and_export_the_prompt_as_markdown_md", L"Show and export the prompt as Markdown (.md)"));
	button(ID_PROMPT_FORMAT_JSON, nullptr, _T("JSON"), Loc::T("prompt.show_and_export_the_prompt_as_json_json", L"Show and export the prompt as JSON (.json)"));
	button(ID_PROMPT_FORMAT_TEXT, nullptr, Loc::T("prompt.plain_text", L"Plain Text"), Loc::T("prompt.show_and_export_the_prompt_as_plain_text_txt", L"Show and export the prompt as plain text (.txt)"));
	items.push_back(CPromptBar::Item());
	button(ID_PROMPT_COPY, "edit.copy", _T(""), Loc::T("prompt.copy_the_prompt", L"Copy the Prompt"));
	button(ID_PROMPT_EXPORT, "file.saveAs", _T(""), Loc::T("prompt.export_to_a_file", L"Export to a File..."));
	button(ID_PROMPT_OPEN_IN_EDITOR, "file.info", _T(""), Loc::T("prompt.open_in_a_text_editor_tab", L"Open in a Text Editor Tab"));
	m_bar.Set(std::move(items));
	m_status.m_bTopLine = true;
	m_status.Create(this, 4);
	if (!m_editor.Create(_T("Prompt"), WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_CLIPSIBLINGS, CRect(0, 0, 0, 0), this, 2)) return -1;
	m_editor.ModifyStyleEx(WS_EX_CLIENTEDGE, 0, SWP_FRAMECHANGED);
	m_list.Create(WS_CHILD | WS_TABSTOP | WS_CLIPSIBLINGS | LVS_REPORT | LVS_NOCOLUMNHEADER | LVS_SINGLESEL | LVS_SHOWSELALWAYS, CRect(0, 0, 10, 10), this, 3);
	m_list.SetFont(&m_font);
	m_list.SetExtendedStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_INFOTIP | LVS_EX_LABELTIP);
	m_list.InsertColumn(0, Loc::T("prompt.kind", L"Kind"), LVCFMT_LEFT, 70);
	m_list.InsertColumn(1, Loc::T("prompt.problem", L"Problem"), LVCFMT_LEFT, 400);
	ApplyTheme();
	return 0;
}

void CPromptPreviewPanel::SetupEditor()
{
	const long long firstLine = m_editor.DoCommand(SCI_GETFIRSTVISIBLELINE);
	m_editor.SetLargeFileMode(m_bLarge);
	m_editor.DisableUserLexer();
	m_editor.DetectFileLexer(m_format == Prompt::Format::Json ? _T("prompt.json") : m_format == Prompt::Format::PlainText ? _T("prompt.txt") : _T("prompt.md"));
	CLanguageDatabase database;
	m_editor.InitilizeSetting(&database);
	m_editor.DoCommand(SCI_SETCODEPAGE, SC_CP_UTF8);
	m_editor.DoCommand(SCI_SETUNDOCOLLECTION, 0);
	m_editor.DoCommand(SCI_USEPOPUP, SC_POPUP_NEVER);
	m_editor.DoCommand(SCI_SETMODEVENTMASK, 0);
	m_editor.DoCommand(SCI_SETWRAPMODE, m_bLarge ? SC_WRAP_NONE : SC_WRAP_WORD);
	for (int m = 1; m < 5; ++m) m_editor.DoCommand(SCI_SETMARGINWIDTHN, m, 0);
	m_editor.DoCommand(SCI_SETCARETLINEVISIBLE, 0);
	m_editor.DoCommand(SCI_SETINDENTATIONGUIDES, SC_IV_NONE);
	m_editor.DoCommand(SCI_SETREADONLY, 1);
	m_editor.DoCommand(SCI_SETFIRSTVISIBLELINE, static_cast<WPARAM>(firstLine));
	m_bStyled = true;
}

void CPromptPreviewPanel::ApplyTheme()
{
	if (!m_list.GetSafeHwnd()) return;
	const DialogPalette p = DialogPalette::Current();
	const COLORREF back = p.highContrast ? p.back : THEME_COLOR(PanelBackground), text = p.highContrast ? p.text : THEME_COLOR(PanelForeground);
	::SetWindowTheme(m_list.m_hWnd, p.dark && !p.highContrast ? L"DarkMode_Explorer" : L"Explorer", nullptr);
	m_list.SetBkColor(back);
	m_list.SetTextBkColor(back);
	m_list.SetTextColor(text);
	SetupEditor();
	RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
}

void CPromptPreviewPanel::Show(const std::string& output, Prompt::Format format, const Prompt::TextCounts& counts, const std::vector<Prompt::Issue>& issues)
{
	const bool bLarge = output.size() > static_cast<size_t>((std::max)(1, AppSettingMgr.m_nLargeFileThresholdMB)) * 1024 * 1024;
	const bool bFormat = format != m_format;
	const LRESULT line = bFormat ? 0 : m_editor.DoCommand(SCI_GETFIRSTVISIBLELINE);
	if (bFormat || bLarge != m_bLarge || !m_bStyled) { m_format = format; m_bLarge = bLarge; SetupEditor(); }
	m_editor.SetRedraw(FALSE);
	m_editor.DoCommand(SCI_SETREADONLY, 0);
	m_editor.DoCommand(SCI_CLEARALL);
	if (!output.empty()) m_editor.DoCommand(SCI_APPENDTEXT, output.size(), reinterpret_cast<LPARAM>(output.data()));
	m_editor.DoCommand(SCI_SETREADONLY, 1);
	m_editor.DoCommand(SCI_SETFIRSTVISIBLELINE, static_cast<WPARAM>(line));   // what is being read stays where it is
	m_editor.SetRedraw(TRUE);
	m_editor.Invalidate();
	m_nBytes = output.size();
	m_strCounts = Loc::F("prompt.counts", L"{1} {1|character|characters}  \x00B7  {2} {2|word|words}  \x00B7  about {3} {3|token|tokens} (estimate)  \x00B7  {4}",
		Loc::Arg(counts.characters, Thousands(counts.characters).GetString()), Loc::Arg(counts.words, Thousands(counts.words).GetString()),
		Loc::Arg(counts.tokens, Thousands(counts.tokens).GetString()), OfficeViewCommon::SizeText(counts.bytes));
	m_issues = issues;
	m_list.SetRedraw(FALSE);
	m_list.DeleteAllItems();
	for (size_t i = 0; i < issues.size(); ++i)
	{
		const int n = m_list.InsertItem(static_cast<int>(i), issues[i].severity == Prompt::Severity::Error ? Loc::T("common.error", L"Error") : issues[i].severity == Prompt::Severity::Warning ? Loc::T("common.warning", L"Warning") : Loc::T("prompt.note", L"Note"));
		CString s = W(issues[i].message);
		s.Replace(_T('\n'), _T(' '));
		m_list.SetItemText(n, 1, s);
	}
	m_list.SetRedraw(TRUE);
	m_bBusy = false;
	UpdateStatus();
	Relayout();
	UpdateBar();
}

void CPromptPreviewPanel::SetBusy(bool bBusy)
{
	if (bBusy == m_bBusy) return;
	m_bBusy = bBusy;
	UpdateStatus();
}

void CPromptPreviewPanel::UpdateStatus()
{
	CPromptBar::Item i;
	i.text = m_bBusy ? CString(Loc::T("prompt.reading_the_context", L"Reading the context...")) : m_strCounts;
	i.tip = Loc::T("prompt.every_model_counts_tokens_in_its_own_way_the", L"Every model counts tokens in its own way: the number is an estimate and can differ by a quarter or more.");
	m_status.Set({ i });
}

void CPromptPreviewPanel::Relayout()
{
	if (!m_list.GetSafeHwnd()) return;
	CRect rc;
	GetClientRect(&rc);
	if (rc.IsRectEmpty()) return;
	const float k = PromptUI::DpiScale(this);
	const int bar = static_cast<int>(34 * k), status = static_cast<int>(26 * k);
	int list = 0;
	if (!m_issues.empty())
	{
		CRect row;
		m_list.GetItemRect(0, &row, LVIR_BOUNDS);
		list = (std::min)(static_cast<int>(m_issues.size()) * (std::max)(static_cast<int>(row.Height()), static_cast<int>(18 * k)) + static_cast<int>(6 * k), rc.Height() / 3);
	}
	const int y = rc.bottom - status - list;
	m_bar.MoveWindow(0, 0, rc.Width(), bar);
	m_editor.MoveWindow(0, bar, rc.Width(), (std::max)(0, y - bar));
	m_list.ShowWindow(list ? SW_SHOWNA : SW_HIDE);
	m_list.MoveWindow(0, y + 1, rc.Width(), (std::max)(0, list - 1));
	m_status.MoveWindow(0, rc.bottom - status, rc.Width(), status);
	int kind = static_cast<int>(64 * k);
	for (LPCTSTR word : { Loc::T("common.error", L"Error"), Loc::T("common.warning", L"Warning"), Loc::T("prompt.note", L"Note") })
		kind = (std::max)(kind, m_list.GetStringWidth(word) + static_cast<int>(16 * k));
	// never wider than the panel: a horizontal scroll bar would cover the rows; the tooltip has the whole text
	const int text = rc.Width() - kind - ::GetSystemMetrics(SM_CXVSCROLL) - 4;
	m_list.SetColumnWidth(0, kind);
	m_list.SetColumnWidth(1, (std::max)(50, text));
	Invalidate(FALSE);
}

void CPromptPreviewPanel::OnPaint()
{
	// the line above the list of problems
	CPaintDC dc(this);
	CRect rc;
	GetClientRect(&rc);
	dc.FillSolidRect(&rc, OfficeViewCommon::BarLine());
}

void CPromptPreviewPanel::OnSize(UINT nType, int cx, int cy)
{
	CWnd::OnSize(nType, cx, cy);
	Relayout();
}

CString CPromptPreviewPanel::SelectedText()
{
	const size_t from = static_cast<size_t>(m_editor.DoCommand(SCI_GETSELECTIONSTART)), to = static_cast<size_t>(m_editor.DoCommand(SCI_GETSELECTIONEND));
	if (to <= from) return CString();
	const char* p = reinterpret_cast<const char*>(m_editor.DoCommand(SCI_GETRANGEPOINTER, from, to - from));
	return p ? W(std::string(p, to - from)) : CString();
}

void CPromptPreviewPanel::OnItemActivate(NMHDR* pNMHDR, LRESULT* pResult)
{
	const int i = reinterpret_cast<NMITEMACTIVATE*>(pNMHDR)->iItem;
	*pResult = 0;
	if (i >= 0 && i < static_cast<int>(m_issues.size()) && onIssue) onIssue(static_cast<size_t>(i));
}

void CPromptPreviewPanel::OnCustomDraw(NMHDR* pNMHDR, LRESULT* pResult)
{
	NMLVCUSTOMDRAW* p = reinterpret_cast<NMLVCUSTOMDRAW*>(pNMHDR);
	*pResult = CDRF_DODEFAULT;
	if (DialogPalette::Current().highContrast) return;
	if (p->nmcd.dwDrawStage == CDDS_PREPAINT) *pResult = CDRF_NOTIFYITEMDRAW;
	else if (p->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) *pResult = CDRF_NOTIFYSUBITEMDRAW;
	else if (p->nmcd.dwDrawStage == (CDDS_ITEMPREPAINT | CDDS_SUBITEM) && p->nmcd.dwItemSpec < m_issues.size())
	{
		const Prompt::Severity s = m_issues[p->nmcd.dwItemSpec].severity;
		p->clrText = p->iSubItem == 1 ? THEME_COLOR(PanelForeground) : s == Prompt::Severity::Error ? THEME_COLOR(Error) : s == Prompt::Severity::Warning ? THEME_COLOR(Warning) : THEME_COLOR(Information);
	}
}
