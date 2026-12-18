/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "../../Localization.h"
#include "../../resource.h"
#include "../../Messages.h"
#include "../../OfficeViewCommon.h"
#include "TemplateBrowser.h"
#include "PromptControls.h"
#include "PromptStudioDoc.h"
#include "../Core/PromptComposer.h"
#include "../Export/PromptExporter.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

using Prompt::Field;
using Prompt::FieldType;
using PromptUI::N;
using PromptUI::W;
using Group = Prompt::LibraryFilter::Group;

namespace
{
	const UINT WM_TEST_LIBRARY = ::RegisterWindowMessage(_T("VinaText.Test.PromptLibrary"));   // tests/promptstudio/app_test.py
	constexpr UINT WM_SHOW_PREVIEW = WM_APP + 0x362;
	inline LPCTSTR TemplateFilter() { return Loc::T("prompt.vinatext_prompt_templates_vtemplate_vtemplate", L"VinaText Prompt Templates (*.vtemplate)|*.vtemplate|All Files (*.*)|*.*||"); }

	void Outline(const std::vector<Field>& fields, const std::string& indent, std::string& out)
	{
		for (const Field& f : fields)
		{
			out += indent + "- " + f.label + "  (" + Prompt::TypeLabel(f.type) + (f.required ? ", " + Loc::U("prompt.required_field", L"required") : "") + (f.visibleIf.empty() ? "" : ", " + Loc::U("prompt.conditional", L"conditional")) + ")\n";
			Outline(f.fields, indent + "    ", out);
		}
	}
}

CTemplateBrowser::CTemplateBrowser(CWnd* pParent) : CDlgBase(IDD_PROMPT_LIBRARY, pParent) {}

BEGIN_MESSAGE_MAP(CTemplateBrowser, CDlgBase)
	ON_NOTIFY(LVN_ITEMCHANGED, IDC_PROMPT_LIB_GROUPS, &CTemplateBrowser::OnGroupChanged)
	ON_NOTIFY(LVN_ITEMCHANGED, IDC_PROMPT_LIB_LIST, &CTemplateBrowser::OnListChanged)
	ON_NOTIFY(NM_DBLCLK, IDC_PROMPT_LIB_LIST, &CTemplateBrowser::OnListDblClk)
	ON_EN_CHANGE(IDC_PROMPT_LIB_SEARCH, &CTemplateBrowser::OnSearch)
	ON_CBN_SELCHANGE(IDC_PROMPT_LIB_TAG, &CTemplateBrowser::OnSearch)
	ON_BN_CLICKED(IDC_PROMPT_LIB_BLANK, &CTemplateBrowser::OnBlank)
	ON_BN_CLICKED(IDC_PROMPT_LIB_FAVORITE, &CTemplateBrowser::OnFavorite)
	ON_BN_CLICKED(IDC_PROMPT_LIB_IMPORT, &CTemplateBrowser::OnImport)
	ON_BN_CLICKED(IDC_PROMPT_LIB_EXPORT, &CTemplateBrowser::OnExport)
	ON_BN_CLICKED(IDC_PROMPT_LIB_NEW, &CTemplateBrowser::OnNew)
	ON_BN_CLICKED(IDC_PROMPT_LIB_EDIT, &CTemplateBrowser::OnEdit)
	ON_BN_CLICKED(IDC_PROMPT_LIB_COPY, &CTemplateBrowser::OnCopy)
	ON_BN_CLICKED(IDC_PROMPT_LIB_DELETE, &CTemplateBrowser::OnDelete)
	ON_MESSAGE(WM_SHOW_PREVIEW, &CTemplateBrowser::OnShowPreview)
	ON_REGISTERED_MESSAGE(WM_TEST_LIBRARY, &CTemplateBrowser::OnTestQuery)
END_MESSAGE_MAP()

void CTemplateBrowser::DoDataExchange(CDataExchange* pDX)
{
	CDlgBase::DoDataExchange(pDX);
	DDX_Control(pDX, IDC_PROMPT_LIB_GROUPS, m_groups);
	DDX_Control(pDX, IDC_PROMPT_LIB_LIST, m_list);
	DDX_Control(pDX, IDC_PROMPT_LIB_SEARCH, m_search);
	DDX_Control(pDX, IDC_PROMPT_LIB_TAG, m_tag);
	DDX_Control(pDX, IDC_PROMPT_LIB_PREVIEW, m_preview);
	DDX_Control(pDX, IDC_PROMPT_LIB_STATUS, m_status);
}

BOOL CTemplateBrowser::OnInitDialog()
{
	CWaitCursor wait;
	CDlgBase::OnInitDialog();
	PromptStudio::Library().Refresh();   // files may have been put into the folders
	m_search.SetCueBanner(Loc::T("prompt.search_templates_name_description_tag", L"Search templates: name, description, tag"), TRUE);
	m_preview.SetLimitText(0);
	m_groups.SetExtendedStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
	m_groups.InsertColumn(0, Loc::T("prompt.category", L"Category"), LVCFMT_LEFT, Scale(150));
	m_groups.InsertColumn(1, Loc::T("prompt.count", L"Count"), LVCFMT_RIGHT, Scale(40));
	m_list.SetExtendedStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_INFOTIP);
	m_list.InsertColumn(0, Loc::T("prompt.template", L"Template"), LVCFMT_LEFT, Scale(200));
	m_list.InsertColumn(1, Loc::T("prompt.category", L"Category"), LVCFMT_LEFT, Scale(130));
	SetFillColumn(IDC_PROMPT_LIB_GROUPS, 0);
	SetFillColumn(IDC_PROMPT_LIB_LIST, 0);
	FillGroups();
	EnableResize({
		{ IDC_PROMPT_LIB_GROUPS, 0, 0, 0, 100 }, { IDC_PROMPT_LIB_LIST, 0, 0, 40, 100 }, { IDC_PROMPT_LIB_TAG, 40, 0, 0, 0 }, { IDC_PROMPT_LIB_SEARCH, 0, 0, 40, 0 },
		{ IDC_PROMPT_LIB_PREVIEW, 40, 0, 60, 100 }, { IDC_PROMPT_LIB_FAVORITE, 40, 0, 0, 0 }, { IDC_PROMPT_LIB_EDIT, 40, 0, 0, 0 }, { IDC_PROMPT_LIB_COPY, 40, 0, 0, 0 },
		{ IDC_PROMPT_LIB_EXPORT, 40, 0, 0, 0 }, { IDC_PROMPT_LIB_DELETE, 40, 0, 0, 0 }, { IDC_PROMPT_LIB_STATUS, 0, 100, 100, 0 }, { IDC_PROMPT_LIB_NEW, 0, 100, 0, 0 },
		{ IDC_PROMPT_LIB_IMPORT, 0, 100, 0, 0 }, { IDC_PROMPT_LIB_BLANK, 100, 100, 0, 0 }, { IDOK, 100, 100, 0, 0 }, { IDCANCEL, 100, 100, 0, 0 } }, _T("PromptLibrary"));
	FitFillColumns();
	m_search.SetFocus();
	return FALSE;
}

void CTemplateBrowser::FillGroups()
{
	Prompt::TemplateRepository& library = PromptStudio::Library();
	const int nOld = m_groups.GetNextItem(-1, LVNI_SELECTED);
	const Prompt::LibraryFilter old = nOld >= 0 && nOld < static_cast<int>(m_filters.size()) ? m_filters[nOld] : Prompt::LibraryFilter();
	m_bUpdating = true;
	m_groups.SetRedraw(FALSE);
	m_groups.DeleteAllItems();
	m_filters.clear();
	int nSelect = 0;
	auto add = [&](Group group, const std::string& category, const CString& text)
	{
		Prompt::LibraryFilter f;
		f.group = group;
		f.category = category;
		const int row = static_cast<int>(m_filters.size());
		CString count;
		count.Format(_T("%d"), static_cast<int>(library.Search(f).size()));
		m_groups.InsertItem(row, text);
		m_groups.SetItemText(row, 1, count);
		if (group == old.group && category == old.category) nSelect = row;
		m_filters.push_back(f);
	};
	add(Group::All, "", Loc::T("prompt.all_templates", L"All Templates"));
	add(Group::Favorites, "", Loc::T("prompt.favorites", L"Favorites"));
	add(Group::Recent, "", Loc::T("prompt.recently_used", L"Recently Used"));
	add(Group::Custom, "", Loc::T("prompt.my_templates", L"My Templates"));
	for (const std::string& c : library.Categories()) add(Group::All, c, W(c));
	m_groups.SetItemState(nSelect, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
	m_groups.EnsureVisible(nSelect, FALSE);
	m_groups.SetRedraw(TRUE);
	m_bUpdating = false;
	FillTags();
	FillList();
}

void CTemplateBrowser::FillTags()
{
	const int n = m_groups.GetNextItem(-1, LVNI_SELECTED);
	if (n < 0) return;
	CString strOld;
	if (m_tag.GetCurSel() > 0) m_tag.GetLBText(m_tag.GetCurSel(), strOld);
	m_tag.ResetContent();
	m_tag.AddString(Loc::T("prompt.all_tags", L"All tags"));
	for (const std::string& t : PromptStudio::Library().Tags(m_filters[n].category)) m_tag.AddString(W(t));
	const int nSel = strOld.IsEmpty() ? 0 : m_tag.FindStringExact(0, strOld);
	m_tag.SetCurSel((std::max)(0, nSel));
}

void CTemplateBrowser::FillList()
{
	Prompt::TemplateRepository& library = PromptStudio::Library();
	const int n = m_groups.GetNextItem(-1, LVNI_SELECTED);
	if (n < 0) return;
	Prompt::LibraryFilter f = m_filters[n];
	CString s;
	m_search.GetWindowText(s);
	f.words = N(s);
	if (m_tag.GetCurSel() > 0) { m_tag.GetLBText(m_tag.GetCurSel(), s); f.tag = N(s); }
	m_found = library.Search(f);
	m_bUpdating = true;
	m_list.SetRedraw(FALSE);
	m_list.DeleteAllItems();
	int nSelect = 0;
	for (int i = 0; i < static_cast<int>(m_found.size()); ++i)
	{
		const Prompt::Template& t = m_found[i]->t;
		m_list.InsertItem(i, (library.IsFavorite(t.id) ? _T("\x2605 ") : _T("")) + W(t.name));
		m_list.SetItemText(i, 1, W(t.category));
		if (t.id == m_selected) nSelect = i;
	}
	if (!m_found.empty())
	{
		m_list.SetItemState(nSelect, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
		m_list.EnsureVisible(nSelect, FALSE);
	}
	m_list.SetRedraw(TRUE);
	m_list.Invalidate();
	m_bUpdating = false;
	FitFillColumns();
	CString strStatus;
	strStatus = Loc::F("prompt.template_count", L"{1} {1|template|templates}", static_cast<int>(m_found.size()));
	if (const size_t bad = library.LoadProblems().size())
	{
		strStatus += _T("   \x00B7   ") + Loc::F("prompt.templates_unreadable", L"{1} {1|file|files} in your template folder could not be read: {2}", static_cast<int>(bad),
			W(library.LoadProblems()[0].where + ": " + library.LoadProblems()[0].what));
	}
	m_status.SetWindowText(strStatus);
	ShowPreview();
}

const Prompt::Template* CTemplateBrowser::Selected() const
{
	const int n = m_list.GetNextItem(-1, LVNI_SELECTED);
	return n >= 0 && n < static_cast<int>(m_found.size()) ? &m_found[n]->t : nullptr;
}

bool CTemplateBrowser::IsCustom() const
{
	const int n = m_list.GetNextItem(-1, LVNI_SELECTED);
	return n >= 0 && n < static_cast<int>(m_found.size()) && m_found[n]->custom;
}

void CTemplateBrowser::ShowPreview()
{
	const Prompt::Template* t = Selected();
	std::string s;
	if (t)
	{
		m_selected = t->id;
		s = t->name + "\n" + t->category + (IsCustom() ? "  " + Loc::U("prompt.my_template", L"(my template)") : "") + "\n\n" + t->description + "\n";
		if (!t->tags.empty()) { s += "\n" + Loc::U("prompt.tags_are", L"Tags:") + " "; for (size_t i = 0; i < t->tags.size(); ++i) s += (i ? ", " : "") + t->tags[i]; s += "\n"; }
		s += "\n" + Loc::U("prompt.what_you_fill_in", L"WHAT YOU FILL IN") + "\n";
		for (const Prompt::Section& x : t->sections) { s += "\n" + x.title + (x.enabled ? "" : "  " + Loc::U("prompt.off_at_first", L"(off at first)")) + "\n"; Outline(x.fields, "    ", s); }
		const Prompt::Document d = Prompt::NewDocument(*t);
		s += "\n\n" + Loc::U("prompt.the_prompt_before_anything_is_filled_in", L"THE PROMPT BEFORE ANYTHING IS FILLED IN") + "\n\n" + Prompt::Export(Prompt::Compose(d, {}), Prompt::Format::Markdown);
	}
	else s = Loc::U("prompt.no_template_matches_try_fewer_words_another", L"No template matches.\n\nTry fewer words, another category or \"All tags\", or start with a blank prompt.");
	m_preview.SetWindowText(W(Prompt::ToCrLf(s)));
	const bool bCustom = IsCustom();
	for (UINT id : { IDOK, IDC_PROMPT_LIB_FAVORITE, IDC_PROMPT_LIB_COPY, IDC_PROMPT_LIB_EXPORT }) GetDlgItem(id)->EnableWindow(t != nullptr);
	for (UINT id : { IDC_PROMPT_LIB_EDIT, IDC_PROMPT_LIB_DELETE }) GetDlgItem(id)->EnableWindow(bCustom);
	SetDlgItemText(IDC_PROMPT_LIB_FAVORITE, t && PromptStudio::Library().IsFavorite(t->id) ? Loc::T("prompt.unfavorite", L"Un&favorite") : Loc::T("prompt.favorite", L"&Favorite"));
}

void CTemplateBrowser::OnGroupChanged(NMHDR* pNMHDR, LRESULT* pResult)
{
	*pResult = 0;
	const NMLISTVIEW* p = reinterpret_cast<const NMLISTVIEW*>(pNMHDR);
	if (m_bUpdating || !(p->uNewState & LVIS_SELECTED) || (p->uOldState & LVIS_SELECTED)) return;
	FillTags();
	FillList();
}

void CTemplateBrowser::OnListChanged(NMHDR* pNMHDR, LRESULT* pResult)
{
	*pResult = 0;
	const NMLISTVIEW* p = reinterpret_cast<const NMLISTVIEW*>(pNMHDR);
	// the old row is turned off before the new one is turned on: one preview for both
	if (!m_bUpdating && (p->uChanged & LVIF_STATE) && ((p->uNewState ^ p->uOldState) & LVIS_SELECTED) && !m_bPosted) { m_bPosted = true; PostMessage(WM_SHOW_PREVIEW); }
}

void CTemplateBrowser::OnListDblClk(NMHDR* pNMHDR, LRESULT* pResult)
{
	*pResult = 0;
	if (reinterpret_cast<const NMITEMACTIVATE*>(pNMHDR)->iItem >= 0) OnOK();
}

BOOL CTemplateBrowser::PreTranslateMessage(MSG* pMsg)
{
	// from the search box into the list without leaving the box
	if (pMsg->message == WM_KEYDOWN && pMsg->hwnd == m_search.m_hWnd && (pMsg->wParam == VK_DOWN || pMsg->wParam == VK_UP || pMsg->wParam == VK_NEXT || pMsg->wParam == VK_PRIOR))
	{
		m_list.SendMessage(WM_KEYDOWN, pMsg->wParam, pMsg->lParam);
		return TRUE;
	}
	if (pMsg->message == WM_KEYDOWN && pMsg->wParam == 'F' && ::GetKeyState(VK_CONTROL) < 0 && ::GetKeyState(VK_MENU) >= 0)
	{
		m_search.SetFocus();
		m_search.SetSel(0, -1);
		return TRUE;
	}
	return CDlgBase::PreTranslateMessage(pMsg);
}

void CTemplateBrowser::OnOK()
{
	const Prompt::Template* t = Selected();
	if (!t) return;
	m_strChosen = t->id;
	CDlgBase::OnOK();
}

void CTemplateBrowser::OnFavorite()
{
	const Prompt::Template* t = Selected();
	if (!t) return;
	Prompt::TemplateRepository& library = PromptStudio::Library();
	library.SetFavorite(std::string(t->id), !library.IsFavorite(t->id));
	FillGroups();
}

void CTemplateBrowser::Design(bool bNew)
{
	const Prompt::Template* p = Selected();
	if (!p || (!bNew && !IsCustom())) return;
	Prompt::Template t = *p;
	if (bNew) { t.name += " (copy)"; t.id = "custom/" + Prompt::MakeName(t.name); t.author.clear(); t.version = "1.0"; }
	if (!PromptStudio::DesignTemplate(t, bNew, this)) return;
	m_selected = t.id;
	FillGroups();
}

void CTemplateBrowser::OnNew()
{
	Prompt::Template t = PromptStudio::BlankTemplate();
	if (!PromptStudio::DesignTemplate(t, true, this)) return;
	m_selected = t.id;
	FillGroups();
}

void CTemplateBrowser::OnImport()
{
	CFileDialog dlg(TRUE, _T("vtemplate"), nullptr, OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR, TemplateFilter(), this);
	dlg.m_ofn.lpstrTitle = Loc::T("prompt.import_template", L"Import Template");
	if (dlg.DoModal() != IDOK) return;
	const CString strPath = dlg.GetPathName();
	Prompt::Template t;
	std::string error;
	bool bOk = PromptStudio::Library().Import(std::wstring(strPath), t, error, false);
	if (!bOk && error == "exists")
	{
		if (IDYES != Msg::Show("Prompt.Template.Exists", { { L"name", W(t.name) } })) return;
		bOk = PromptStudio::Library().Import(std::wstring(strPath), t, error, true);
	}
	if (!bOk) { Msg::Show("Prompt.Template.ImportFailed", { { L"file", strPath }, { L"reason", W(error) } }); return; }
	m_selected = t.id;
	m_search.SetWindowText(_T(""));
	m_groups.SetItemState(3, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);   // My Templates
	FillGroups();
}

void CTemplateBrowser::OnExport()
{
	const Prompt::Template* t = Selected();
	if (!t) return;
	CFileDialog dlg(FALSE, _T("vtemplate"), W(Prompt::MakeName(t->name)), OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR, TemplateFilter(), this);
	dlg.m_ofn.lpstrTitle = Loc::T("prompt.export_template", L"Export Template");
	if (dlg.DoModal() != IDOK) return;
	std::string error;
	if (!PromptStudio::Library().Export(t->id, std::wstring(dlg.GetPathName()), error)) Msg::Show("Prompt.Export.Failed", { { L"file", dlg.GetPathName() }, { L"reason", W(error) } });
}

void CTemplateBrowser::OnDelete()
{
	const Prompt::Template* t = Selected();
	if (!t || !IsCustom()) return;
	if (IDYES != Msg::Show("Prompt.Template.Delete", { { L"name", W(t->name) } })) return;
	std::string error;
	if (!PromptStudio::Library().Remove(std::string(t->id), error)) Msg::Show("Prompt.Template.SaveFailed", { { L"reason", W(error) } });
	FillGroups();
}

LRESULT CTemplateBrowser::OnTestQuery(WPARAM wParam, LPARAM lParam)
{
	switch (wParam)
	{
	case 0: return static_cast<LRESULT>(m_found.size());
	case 1: return static_cast<LRESULT>(m_filters.size());
	case 2: return m_preview.GetWindowTextLength();
	case 3: m_groups.SetItemState(static_cast<int>(lParam), LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED); return static_cast<LRESULT>(m_found.size());
	case 4: m_list.SetItemState(static_cast<int>(lParam), LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED); return Selected() != nullptr;
	case 5: return IsCustom();
	case 6: m_tag.SetCurSel(static_cast<int>(lParam)); FillList(); return m_tag.GetCount();
	}
	return 0;
}
