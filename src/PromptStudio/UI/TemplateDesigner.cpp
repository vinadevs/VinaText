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
#include "TemplateDesigner.h"
#include "PromptStudioDoc.h"
#include "../Core/PromptComposer.h"
#include "../Core/VariableResolver.h"
#include "../Export/PromptExporter.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

using Prompt::Field;
using Prompt::FieldType;
using Prompt::Json;
using Prompt::Section;
using PromptUI::N;
using PromptUI::W;

namespace
{
	const UINT WM_TEST_DESIGNER = ::RegisterWindowMessage(_T("VinaText.Test.PromptDesigner"));   // tests/promptstudio/app_test.py
	constexpr size_t MAX_UNDO = 200;

	Field Make(const std::string& id, const std::string& label, FieldType type, const std::string& tooltip = "", const std::string& placeholder = "")
	{
		Field f;
		f.id = id;
		f.label = label;
		f.type = type;
		f.tooltip = tooltip;
		f.placeholder = placeholder;
		return f;
	}

	Json Row(std::initializer_list<std::string> cells)
	{
		picojson::array a;
		for (const std::string& c : cells) a.push_back(Json(c));
		return Json(a);
	}

	void ReplaceName(std::string& text, const std::string& from, const std::string& to)
	{
		const std::string a = "{{" + from + "}}", b = "{{" + to + "}}";
		for (size_t p = 0; (p = text.find(a, p)) != std::string::npos; p += b.size()) text.replace(p, a.size(), b);
	}

	void RenameIn(std::vector<Field>& fields, const std::string& from, const std::string& to)
	{
		for (Field& f : fields)
		{
			for (Prompt::Condition& c : f.visibleIf) if (c.field == from) c.field = to;
			RenameIn(f.fields, from, to);
		}
	}

	std::vector<Prompt::Option> TwoOptions() { return { { "Option 1", "Option 1" }, { "Option 2", "Option 2" } }; }
}

CTemplateDesigner::CTemplateDesigner(const Prompt::Template& t, bool bNew, CWnd* pParent) : CDlgBase(IDD_PROMPT_DESIGNER, pParent), m_template(t), m_bNew(bNew)
{
	m_saved = Prompt::TemplateToText(t);
}

BEGIN_MESSAGE_MAP(CTemplateDesigner, CDlgBase)
	ON_NOTIFY(TVN_SELCHANGED, IDC_PROMPT_DSN_TREE, &CTemplateDesigner::OnTreeChanged)
	ON_BN_CLICKED(IDC_PROMPT_DSN_ADD_SECTION, &CTemplateDesigner::OnAddSection)
	ON_BN_CLICKED(IDC_PROMPT_DSN_ADD_FIELD, &CTemplateDesigner::OnAddField)
	ON_BN_CLICKED(IDC_PROMPT_DSN_DUPLICATE, &CTemplateDesigner::OnDuplicate)
	ON_BN_CLICKED(IDC_PROMPT_DSN_DELETE, &CTemplateDesigner::OnDeletePart)
	ON_BN_CLICKED(IDC_PROMPT_DSN_UP, &CTemplateDesigner::OnUp)
	ON_BN_CLICKED(IDC_PROMPT_DSN_DOWN, &CTemplateDesigner::OnDown)
	ON_BN_CLICKED(IDC_PROMPT_DSN_UNDO, &CTemplateDesigner::OnUndoPart)
	ON_BN_CLICKED(IDC_PROMPT_DSN_SHOW_FORM, &CTemplateDesigner::OnPreviewKind)
	ON_BN_CLICKED(IDC_PROMPT_DSN_SHOW_PROMPT, &CTemplateDesigner::OnPreviewKind)
	ON_BN_CLICKED(IDC_PROMPT_DSN_SAVE, &CTemplateDesigner::OnSaveTemplate)
	ON_BN_CLICKED(IDC_PROMPT_DSN_EXPORT, &CTemplateDesigner::OnExport)
	ON_REGISTERED_MESSAGE(WM_TEST_DESIGNER, &CTemplateDesigner::OnTestQuery)
END_MESSAGE_MAP()

void CTemplateDesigner::DoDataExchange(CDataExchange* pDX)
{
	CDlgBase::DoDataExchange(pDX);
	DDX_Control(pDX, IDC_PROMPT_DSN_TREE, m_tree);
	DDX_Control(pDX, IDC_PROMPT_DSN_OUTPUT, m_output);
	DDX_Control(pDX, IDC_PROMPT_DSN_PROBLEMS, m_problems);
}

BOOL CTemplateDesigner::OnInitDialog()
{
	// the two forms take the places (and the order of the Tab key) of two empty texts of the dialog
	auto place = [this](CDynamicForm& form, UINT nID)
	{
		CWnd* pHolder = GetDlgItem(nID);
		CRect rc;
		pHolder->GetWindowRect(&rc);
		ScreenToClient(&rc);
		form.SetDocumentColors(false);
		form.Create(this, nID + 1000);
		form.SetWindowPos(pHolder, rc.left, rc.top, rc.Width(), rc.Height(), SWP_NOACTIVATE);
		pHolder->DestroyWindow();
		form.SetDlgCtrlID(nID);
	};
	m_form.onChange = [this](const std::string& id, const Json& value, bool typing) { OnProperty(id, value, typing); };
	m_preview.onChange = [this](const std::string& id, const Json& value, bool typing)
	{
		for (Section& s : m_sample.sections) if (Prompt::FindField(s.fields, id)) s.values[id] = value;
		if (!typing) UpdatePreview();
	};
	m_preview.onGroup = [this](const std::string& id, bool open) { m_groups["/" + id] = open; UpdatePreview(); };
	place(m_form, IDC_PROMPT_DSN_FORM);
	place(m_preview, IDC_PROMPT_DSN_PREVIEW);
	CDlgBase::OnInitDialog();
	SetWindowText(m_bNew ? Loc::T("prompt.new_template", L"New Template") : Loc::T("prompt.edit_template", L"Edit Template"));
	m_output.SetLimitText(0);
	CheckRadioButton(IDC_PROMPT_DSN_SHOW_FORM, IDC_PROMPT_DSN_SHOW_PROMPT, IDC_PROMPT_DSN_SHOW_FORM);
	m_output.ShowWindow(SW_HIDE);
	EnableResize({
		{ IDC_PROMPT_DSN_TREE, 0, 0, 20, 100 }, { IDC_PROMPT_DSN_FORM, 20, 0, 40, 100 }, { IDC_PROMPT_DSN_PREVIEW, 60, 0, 40, 100 }, { IDC_PROMPT_DSN_OUTPUT, 60, 0, 40, 100 },
		{ IDC_PROMPT_DSN_SHOW_FORM, 60, 0, 0, 0 }, { IDC_PROMPT_DSN_SHOW_PROMPT, 60, 0, 0, 0 }, { IDC_PROMPT_DSN_PREVIEW_LABEL, 60, 0, 0, 0 }, { IDC_PROMPT_DSN_FORM_LABEL, 20, 0, 0, 0 },
		{ IDC_PROMPT_DSN_ADD_SECTION, 0, 100, 0, 0 }, { IDC_PROMPT_DSN_ADD_FIELD, 0, 100, 0, 0 }, { IDC_PROMPT_DSN_DUPLICATE, 0, 100, 0, 0 }, { IDC_PROMPT_DSN_DELETE, 0, 100, 0, 0 },
		{ IDC_PROMPT_DSN_UP, 0, 100, 0, 0 }, { IDC_PROMPT_DSN_DOWN, 0, 100, 0, 0 }, { IDC_PROMPT_DSN_UNDO, 0, 100, 0, 0 }, { IDC_PROMPT_DSN_PROBLEMS, 0, 100, 100, 0 },
		{ IDC_PROMPT_DSN_EXPORT, 100, 100, 0, 0 }, { IDC_PROMPT_DSN_SAVE, 100, 100, 0, 0 }, { IDCANCEL, 100, 100, 0, 0 } }, _T("PromptDesigner"));
	Structure({});
	m_form.FocusField("name");
	return FALSE;
}

void CTemplateDesigner::ApplyTheme()
{
	CDlgBase::ApplyTheme();
	if (m_form.GetSafeHwnd()) m_form.ApplyTheme();
	if (m_preview.GetSafeHwnd()) m_preview.ApplyTheme();
}

// ================================================================================================ the parts

Section* CTemplateDesigner::SectionAt(const Path& path)
{
	return !path.empty() && path[0] < static_cast<int>(m_template.sections.size()) ? &m_template.sections[path[0]] : nullptr;
}

std::vector<Field>* CTemplateDesigner::ListAt(const Path& path)
{
	Section* s = SectionAt(path);
	if (!s || path.size() < 2) return nullptr;
	std::vector<Field>* list = &s->fields;
	for (size_t i = 1; i + 1 < path.size(); ++i)
	{
		if (path[i] >= static_cast<int>(list->size())) return nullptr;
		list = &(*list)[path[i]].fields;
	}
	return list;
}

Field* CTemplateDesigner::FieldAt(const Path& path)
{
	std::vector<Field>* list = ListAt(path);
	return list && path.back() < static_cast<int>(list->size()) ? &(*list)[path.back()] : nullptr;
}

std::set<std::string> CTemplateDesigner::Names() const { return Prompt::NewDocument(m_template).AllNames(); }

std::string CTemplateDesigner::NewFieldId(const std::string& wish) const
{
	const std::set<std::string> used = Names();
	std::string id = wish;
	for (int n = 2; used.count(id) || Prompt::VariableResolver::IsBuiltIn(id); ++n) id = wish + "_" + std::to_string(n);
	return id;
}

void CTemplateDesigner::Remember(const std::string& typing)
{
	if (!typing.empty() && typing == m_typing) return;
	m_typing = typing;
	m_undo.push_back({ m_template, m_path });
	if (m_undo.size() > MAX_UNDO) m_undo.erase(m_undo.begin());
}

void CTemplateDesigner::OnUndoPart()
{
	if (m_undo.empty()) return;
	const State s = m_undo.back();
	m_undo.pop_back();
	m_template = s.t;
	Structure(s.path);
}

void CTemplateDesigner::FillTree()
{
	m_bUpdating = true;
	m_tree.SetRedraw(FALSE);
	m_tree.DeleteAllItems();
	m_nodes.clear();
	HTREEITEM hSelect = nullptr;
	auto add = [&](const Path& path, const std::string& text, HTREEITEM hParent)
	{
		const HTREEITEM h = m_tree.InsertItem(W(text), hParent);
		m_tree.SetItemData(h, m_nodes.size());
		m_nodes.push_back(path);
		if (path == m_path) hSelect = h;
		return h;
	};
	const HTREEITEM hRoot = add({}, m_template.name, TVI_ROOT);
	const std::function<void(const std::vector<Field>&, const Path&, HTREEITEM)> fields = [&](const std::vector<Field>& list, const Path& parent, HTREEITEM hParent)
	{
		for (size_t i = 0; i < list.size(); ++i)
		{
			Path p = parent;
			p.push_back(static_cast<int>(i));
			const HTREEITEM h = add(p, list[i].label, hParent);
			fields(list[i].fields, p, h);
			m_tree.Expand(h, TVE_EXPAND);
		}
	};
	for (size_t i = 0; i < m_template.sections.size(); ++i)
	{
		const Path p = { static_cast<int>(i) };
		const HTREEITEM h = add(p, m_template.sections[i].title, hRoot);
		fields(m_template.sections[i].fields, p, h);
		m_tree.Expand(h, TVE_EXPAND);
	}
	m_tree.Expand(hRoot, TVE_EXPAND);
	if (!hSelect) { hSelect = hRoot; m_path.clear(); }
	m_tree.SelectItem(hSelect);
	m_tree.EnsureVisible(hSelect);
	m_tree.SetRedraw(TRUE);
	m_bUpdating = false;
}

void CTemplateDesigner::UpdateLabels()
{
	const HTREEITEM h = m_tree.GetSelectedItem();
	if (!h) return;
	const Field* f = FieldAt(m_path);
	const Section* s = SectionAt(m_path);
	m_tree.SetItemText(h, W(f ? f->label : s ? s->title : m_template.name));
}

void CTemplateDesigner::Structure(const Path& select)
{
	m_path = select;
	m_typing.clear();
	m_errors.clear();
	FillTree();
	ShowProperties();
	UpdatePreview();
}

void CTemplateDesigner::OnTreeChanged(NMHDR* pNMHDR, LRESULT* pResult)
{
	*pResult = 0;
	if (m_bUpdating) return;
	const size_t i = static_cast<size_t>(reinterpret_cast<const NMTREEVIEW*>(pNMHDR)->itemNew.lParam);
	if (i >= m_nodes.size()) return;
	m_path = m_nodes[i];
	m_typing.clear();
	m_errors.clear();
	ShowProperties();
	UpdatePreview();
}

void CTemplateDesigner::OnAddSection()
{
	Remember();
	const size_t at = m_path.empty() ? m_template.sections.size() : static_cast<size_t>(m_path[0]) + 1;
	Section s;
	s.title = "New section";
	for (int n = 1;; ++n)
	{
		s.id = "section_" + std::to_string(n);
		if (std::none_of(m_template.sections.begin(), m_template.sections.end(), [&](const Section& x) { return x.id == s.id; })) break;
	}
	m_template.sections.insert(m_template.sections.begin() + at, s);
	Structure({ static_cast<int>(at) });
	m_form.FocusField("title");
}

void CTemplateDesigner::OnAddField()
{
	if (m_template.sections.empty()) { OnAddSection(); return; }
	CMenu menu;
	menu.CreatePopupMenu();
	for (int i = 0; i < Prompt::FIELD_TYPES; ++i)
	{
		const FieldType t = static_cast<FieldType>(i);
		if (t == FieldType::Group) menu.AppendMenu(MF_SEPARATOR);
		menu.AppendMenu(MF_STRING, static_cast<UINT_PTR>(i) + 1, W(Prompt::TypeLabel(t)));
	}
	CRect rc;
	GetDlgItem(IDC_PROMPT_DSN_ADD_FIELD)->GetWindowRect(&rc);
	const int n = menu.TrackPopupMenu(TPM_RETURNCMD | TPM_BOTTOMALIGN, rc.left, rc.top, this);
	if (n > 0) AddField(static_cast<FieldType>(n - 1));
}

void CTemplateDesigner::AddField(FieldType type)
{
	if (m_template.sections.empty()) return;
	Remember();
	Path path = m_path.empty() ? Path{ 0 } : m_path;
	const Field* selected = FieldAt(path);
	// into the section or group that is selected, or after the field that is
	if (!selected) path.push_back(static_cast<int>(SectionAt(path)->fields.size()));
	else if (type == FieldType::Group) { path.resize(2); ++path.back(); }   // groups are not put into groups here
	else if (selected->type == FieldType::Group) path.push_back(static_cast<int>(selected->fields.size()));
	else ++path.back();
	Field f;
	f.type = type;
	f.label = type == FieldType::Group ? "New group" : "New field";
	f.id = NewFieldId(type == FieldType::Group ? "group" : "field");
	if (f.HasOptions()) f.options = TwoOptions();
	if (type == FieldType::Table) f.columns = { "Column 1", "Column 2" };
	if (type == FieldType::Slider) { f.hasMin = f.hasMax = true; f.min = 0; f.max = 10; }
	std::vector<Field>* list = ListAt(path);
	list->insert(list->begin() + path.back(), f);
	Structure(path);
	m_form.FocusField("label");
}

void CTemplateDesigner::OnDuplicate()
{
	if (m_path.empty()) return;
	Remember();
	Path path = m_path;
	++path.back();
	if (path.size() == 1)
	{
		Prompt::Document d = Prompt::NewDocument(m_template);
		d.DuplicateSection(static_cast<size_t>(m_path[0]));   // gives its fields their own names
		d.sections[path[0]].custom = false;
		m_template.sections = d.sections;
	}
	else
	{
		std::vector<Field>* list = ListAt(m_path);
		Field f = (*list)[m_path.back()];
		std::set<std::string> used = Names();
		const std::function<void(Field&)> rename = [&](Field& x)
		{
			const std::string from = x.id;
			for (int n = 2; used.count(x.id); ++n) x.id = from + "_" + std::to_string(n);
			used.insert(x.id);
			for (Field& c : x.fields) rename(c);
			RenameIn(x.fields, from, x.id);
		};
		rename(f);
		f.label += " (copy)";
		list->insert(list->begin() + path.back(), f);
	}
	Structure(path);
}

void CTemplateDesigner::OnDeletePart()
{
	if (m_path.empty()) return;
	Remember();
	Path path = m_path;
	int left = 0;
	if (path.size() == 1)
	{
		m_template.sections.erase(m_template.sections.begin() + path[0]);
		left = static_cast<int>(m_template.sections.size());
	}
	else
	{
		std::vector<Field>* list = ListAt(path);
		list->erase(list->begin() + path.back());
		left = static_cast<int>(list->size());
	}
	if (!left) path.pop_back();
	else path.back() = (std::min)(path.back(), left - 1);
	Structure(path);
	m_tree.SetFocus();
}

void CTemplateDesigner::Move(int nBy)
{
	if (m_path.empty()) return;
	const int from = m_path.back(), to = from + nBy;
	const int count = static_cast<int>(m_path.size() == 1 ? m_template.sections.size() : ListAt(m_path)->size());
	Path path = m_path;
	if (to >= 0 && to < count)
	{
		Remember();
		if (path.size() == 1) std::swap(m_template.sections[from], m_template.sections[to]);
		else { std::vector<Field>* list = ListAt(path); std::swap((*list)[from], (*list)[to]); }
		path.back() = to;
	}
	else if (path.size() == 2 && path[0] + nBy >= 0 && path[0] + nBy < static_cast<int>(m_template.sections.size()))
	{
		// past the end of its section: into the next one
		Remember();
		const Field f = *FieldAt(path);
		ListAt(path)->erase(ListAt(path)->begin() + from);
		path[0] += nBy;
		std::vector<Field>& list = m_template.sections[path[0]].fields;
		path[1] = nBy < 0 ? static_cast<int>(list.size()) : 0;
		list.insert(list.begin() + path[1], f);
	}
	else return;
	Structure(path);
}

// ================================================================================================ properties

void CTemplateDesigner::ShowProperties()
{
	std::vector<CDynamicForm::Item> items;
	auto add = [&items](const Field& f, const Json& value) { CDynamicForm::Item i; i.field = f; i.value = value; items.push_back(i); };
	auto text = [](const std::string& s) { return Json(s); };
	auto number = [](double n) { return n ? Json(n) : Json(std::string()); };
	auto list = [](const std::vector<std::string>& v) { picojson::array a; for (const std::string& s : v) a.push_back(Json(s)); return Json(a); };
	CString strTitle, strInfo, strKey;
	for (int i : m_path) strKey.AppendFormat(_T("/%d"), i);
	const Field* f = FieldAt(m_path);
	const Section* s = SectionAt(m_path);
	picojson::array rows;
	if (f)
	{
		strTitle = Loc::T("prompt.field", L"Field");
		Field type = Make("type", Loc::U("common.type", L"Type"), FieldType::Dropdown);
		for (int i = 0; i < Prompt::FIELD_TYPES; ++i) type.options.push_back({ Prompt::TypeName(static_cast<FieldType>(i)), Prompt::TypeLabel(static_cast<FieldType>(i)) });
		add(Make("label", Loc::U("prompt.label", L"Label"), FieldType::Text), text(f->label));
		add(type, text(Prompt::TypeName(f->type)));
		add(Make("id", Loc::U("common.name", L"Name"), FieldType::Text, Loc::U("prompt.letters_digits_and_only_texts_use_the_field", L"Letters, digits and _ - . only. Texts use the field as {{name}}; they are changed with it.")), text(f->id));
		if (f->type != FieldType::Group) add(Make("required", Loc::U("prompt.required", L"Required"), FieldType::Checkbox), Json(f->required));
		else add(Make("collapsed", Loc::U("prompt.closed_at_first", L"Closed at first"), FieldType::Checkbox), Json(f->collapsed));
		add(Make("tooltip", Loc::U("prompt.help", L"Help"), FieldType::Multiline, Loc::U("prompt.shown_with_the_field_what_to_write_and_how", L"Shown with the field: what to write, and how.")), text(f->tooltip));
		if (f->type == FieldType::Text || f->type == FieldType::Multiline || f->type == FieldType::Code || f->type == FieldType::Number)
			add(Make("placeholder", Loc::U("prompt.example", L"Example"), FieldType::Text, Loc::U("prompt.shown_in_gray_while_the_field_is_empty_it", L"Shown in gray while the field is empty. It is not a value.")), text(f->placeholder));
		if (f->HasOptions())
		{
			Field o = Make("options", Loc::U("prompt.choices", L"Choices"), FieldType::Table, Loc::U("prompt.the_value_is_what_conditions_compare_the", L"The value is what conditions compare; the label is what the form and the prompt show. Leave the label empty to show the value."));
			o.columns = { Loc::U("common.value", L"Value"), Loc::U("prompt.label", L"Label") };
			for (const Prompt::Option& x : f->options) rows.push_back(Row({ x.value, x.label == x.value ? "" : x.label }));
			add(o, Json(rows));
		}
		if (f->type == FieldType::Table) add(Make("columns", Loc::U("prompt.columns", L"Columns"), FieldType::List), list(f->columns));
		if (f->type != FieldType::Group && f->type != FieldType::File && f->type != FieldType::Folder)
		{
			Field d = *f;
			d.id = "default";
			d.label = Loc::U("prompt.default_value", L"Default value");
			d.tooltip.clear();
			d.required = false;
			d.visibleIf.clear();
			add(d, Prompt::InitialValue(*f));
		}
		if (f->type == FieldType::Number || f->type == FieldType::Slider)
		{
			add(Make("min", Loc::U("prompt.smallest_value", L"Smallest value"), FieldType::Number), f->hasMin ? Json(f->min) : text(""));
			add(Make("max", Loc::U("prompt.largest_value", L"Largest value"), FieldType::Number), f->hasMax ? Json(f->max) : text(""));
			if (f->type == FieldType::Slider) add(Make("step", Loc::U("prompt.step", L"Step"), FieldType::Number), Json(f->step));
		}
		if (f->type == FieldType::Text || f->type == FieldType::Multiline || f->type == FieldType::Code)
		{
			add(Make("minLength", Loc::U("prompt.fewest_characters", L"Fewest characters"), FieldType::Number), number(f->minLength));
			add(Make("maxLength", Loc::U("prompt.most_characters", L"Most characters"), FieldType::Number), number(f->maxLength));
		}
		if (f->type == FieldType::Text)
		{
			add(Make("pattern", Loc::U("prompt.form_of_the_value_regular_expression", L"Form of the value (regular expression)"), FieldType::Text, Loc::U("prompt.the_whole_value_must_match_for_example_a_z", L"The whole value must match. For example [A-Z]{2}-[0-9]+ for AB-123.")), text(f->pattern));
			add(Make("patternMessage", Loc::U("prompt.message_when_it_does_not_match", L"Message when it does not match"), FieldType::Text), text(f->patternMessage));
		}
		if (f->type == FieldType::List || f->type == FieldType::Table || f->type == FieldType::MultiSelect)
		{
			add(Make("minItems", Loc::U("prompt.fewest_items", L"Fewest items"), FieldType::Number), number(f->minItems));
			add(Make("maxItems", Loc::U("prompt.most_items", L"Most items"), FieldType::Number), number(f->maxItems));
		}
		if (f->type == FieldType::Code) add(Make("language", Loc::U("prompt.language_of_the_code", L"Language of the code"), FieldType::Text, Loc::U("prompt.of_the_code_block_in_the_prompt_for_example_2", L"Of the code block in the prompt, for example python.")), text(f->language));
		Field c = Make("visibleIf", Loc::U("prompt.show_only_when_every_line_must_be_true", L"Show only when (every line must be true)"), FieldType::Table,
			Loc::U("prompt.field_the_name_of_another_field_rule_equals", L"Field: the name of another field. Rule: equals, notEquals, contains, empty or notEmpty. A hidden field is not in the prompt. No lines: always shown."));
		c.columns = { Loc::U("prompt.field", L"Field"), Loc::U("prompt.rule", L"Rule"), Loc::U("common.value", L"Value") };
		rows.clear();
		for (const Prompt::Condition& x : f->visibleIf) rows.push_back(Row({ x.field, x.op, x.value }));
		add(c, Json(rows));
	}
	else if (s)
	{
		strTitle = Loc::T("prompt.section", L"Section");
		add(Make("title", Loc::U("prompt.title", L"Title"), FieldType::Text, Loc::U("prompt.the_heading_in_the_prompt", L"The heading in the prompt.")), text(s->title));
		add(Make("body", Loc::U("prompt.text", L"Text"), FieldType::Code, Loc::U("prompt.markdown_is_replaced_with_the_value_of_a_2", L"Markdown. {{name}} is replaced with the value of a field or variable. Lists, tables and long texts that are not named here follow the text under their label.")), text(s->body));
		add(Make("description", Loc::U("prompt.help", L"Help"), FieldType::Multiline, Loc::U("prompt.shown_above_the_fields_in_the_form_it_is", L"Shown above the fields in the form. It is not part of the prompt.")), text(s->description));
		add(Make("required", Loc::U("prompt.required_a_warning_when_the_section_is_empty", L"Required: a warning when the section is empty or turned off"), FieldType::Checkbox), Json(s->required));
		add(Make("enabled", Loc::U("prompt.turned_on_at_first", L"Turned on at first"), FieldType::Checkbox), Json(s->enabled));
		add(Make("id", Loc::U("common.name", L"Name"), FieldType::Text, Loc::U("prompt.letters_digits_and_only_the_key_of_the", L"Letters, digits and _ - . only. The key of the section in a JSON prompt.")), text(s->id));
	}
	else
	{
		strTitle = Loc::T("prompt.template", L"Template");
		strInfo = Loc::T("prompt.choose_a_section_or_field_on_the_left_to", L"Choose a section or field on the left to change it. Add fields to a section, and name them in its text with {{name}}.");
		add(Make("name", Loc::U("common.name", L"Name"), FieldType::Text), text(m_template.name));
		add(Make("category", Loc::U("prompt.category", L"Category"), FieldType::Text, Loc::U("prompt.one_of_the_library_or_a_new_one", L"One of the library, or a new one.")), text(m_template.category));
		add(Make("description", Loc::U("common.description", L"Description"), FieldType::Multiline, Loc::U("prompt.what_the_template_is_for_the_search_of_the", L"What the template is for. The search of the library looks here too.")), text(m_template.description));
		add(Make("tags", Loc::U("prompt.tags", L"Tags"), FieldType::List), list(m_template.tags));
		Field v = Make("variables", Loc::U("prompt.variables", L"Variables"), FieldType::Table, Loc::U("prompt.values_used_in_several_places_as_the_person", L"Values used in several places, as {{name}}. The person who uses the template can change them."));
		v.columns = { Loc::U("common.name", L"Name"), Loc::U("prompt.default_value", L"Default value"), Loc::U("prompt.what_it_is_for", L"What it is for") };
		for (const Prompt::Variable& x : m_template.variables) rows.push_back(Row({ x.name, x.value, x.description }));
		add(v, Json(rows));
		Field format = Make("format", Loc::U("prompt.output_format_at_first", L"Output format at first"), FieldType::Radio);
		format.options = { { "markdown", "Markdown" }, { "json", "JSON" }, { "text", Loc::U("prompt.plain_text_2", L"Plain text") } };
		add(format, text(Prompt::FormatName(m_template.format)));
		add(Make("author", Loc::U("prompt.author", L"Author"), FieldType::Text, Loc::U("prompt.optional_it_is_written_into_the_file_also", L"Optional. It is written into the file, also when you share it.")), text(m_template.author));
		add(Make("version", Loc::U("common.version", L"Version"), FieldType::Text), text(m_template.version));
		add(Make("id", Loc::U("prompt.identifier", L"Identifier"), FieldType::Text, Loc::U("prompt.tells_templates_apart_importing_a_template", L"Tells templates apart. Importing a template with the identifier of another one asks before replacing it.")), text(m_template.id));
	}
	m_form.Show(strTitle, strInfo, std::move(items), strKey);
	m_form.SetErrors(m_errors);
	UpdateButtons();
}

void CTemplateDesigner::RenameName(const std::string& from, const std::string& to)
{
	for (Section& s : m_template.sections)
	{
		ReplaceName(s.body, from, to);
		RenameIn(s.fields, from, to);
	}
	for (Prompt::Variable& v : m_template.variables) ReplaceName(v.value, from, to);
}

bool CTemplateDesigner::TemplateProperty(const std::string& id, const Json& value)
{
	const std::string s = Prompt::PlainText(value);
	if (id == "name") m_template.name = s;
	else if (id == "category") m_template.category = s;
	else if (id == "description") m_template.description = s;
	else if (id == "tags") m_template.tags = Prompt::ListItems(value);
	else if (id == "author") m_template.author = s;
	else if (id == "version") m_template.version = s;
	else if (id == "id") m_template.id = s;
	else if (id == "format") Prompt::FormatFromName(s, m_template.format);
	else if (id == "variables")
	{
		std::vector<Prompt::Variable> now;
		for (const auto& r : Prompt::TableRows(value, 3)) now.push_back({ r[0], r[1], r[2] });
		// the same rows with another name: the texts that use it follow
		if (now.size() == m_template.variables.size())
			for (size_t i = 0; i < now.size(); ++i)
			{
				const std::string from = m_template.variables[i].name, to = now[i].name;
				if (from == to || !Prompt::IsName(from) || !Prompt::IsName(to)) continue;
				RenameName(from, to);
				ReplaceName(now[i].value, from, to);
			}
		m_template.variables = now;
	}
	return true;
}

bool CTemplateDesigner::SectionProperty(Section& s, const std::string& id, const Json& value)
{
	const std::string text = Prompt::PlainText(value);
	if (id == "title") s.title = text;
	else if (id == "body") s.body = text;
	else if (id == "description") s.description = text;
	else if (id == "required") s.required = value.is<bool>() && value.get<bool>();
	else if (id == "enabled") s.enabled = value.is<bool>() && value.get<bool>();
	else if (id == "id")
	{
		const std::string wish = Prompt::Trim(text);
		if (!Prompt::IsName(wish)) { m_errors["id"] = Loc::T("prompt.letters_digits_and_only", L"Letters, digits and _ - . only."); return false; }
		for (const Section& x : m_template.sections) if (&x != &s && x.id == wish) { m_errors["id"] = Loc::T("prompt.another_section_has_this_name", L"Another section has this name."); return false; }
		s.id = wish;
	}
	return true;
}

bool CTemplateDesigner::FieldProperty(Field& f, const std::string& id, const Json& value)
{
	const std::string text = Prompt::PlainText(value);
	auto whole = [&](int& n)
	{
		if (Prompt::Trim(text).empty()) { n = 0; return true; }
		if (!value.is<double>() || value.get<double>() < 0 || value.get<double>() > 1000000000) { m_errors[id] = Loc::T("prompt.enter_a_number_or_nothing_for_no_limit", L"Enter a number, or nothing for no limit."); return false; }
		n = static_cast<int>(value.get<double>());
		return true;
	};
	auto limit = [&](bool& has, double& n)
	{
		if (Prompt::Trim(text).empty())
		{
			if (f.type == FieldType::Slider) { m_errors[id] = Loc::T("prompt.a_slider_needs_this_number", L"A slider needs this number."); return false; }
			has = false;
			return true;
		}
		if (!value.is<double>()) { m_errors[id] = Loc::T("prompt.enter_a_number", L"Enter a number."); return false; }
		has = true;
		n = value.get<double>();
		return true;
	};
	if (id == "label") f.label = text;
	else if (id == "id")
	{
		const std::string wish = Prompt::Trim(text), from = f.id;
		if (!Prompt::IsName(wish)) { m_errors["id"] = Loc::T("prompt.letters_digits_and_only", L"Letters, digits and _ - . only."); return false; }
		if (wish == from) return true;
		if (Names().count(wish) || Prompt::VariableResolver::IsBuiltIn(wish)) { m_errors["id"] = Loc::T("prompt.this_name_is_already_used", L"This name is already used."); return false; }
		f.id = wish;
		RenameName(from, wish);
	}
	else if (id == "type")
	{
		FieldType t = f.type;
		if (!Prompt::TypeFromName(text, t) || t == f.type) return true;
		f.type = t;
		if (f.HasOptions() && f.options.empty()) f.options = TwoOptions();
		if (t == FieldType::Table && f.columns.empty()) f.columns = { "Column 1", "Column 2" };
		if (t == FieldType::Slider) { if (!f.hasMin) f.min = 0; if (!f.hasMax || f.max <= f.min) f.max = f.min + 10; f.hasMin = f.hasMax = true; }
		if (t != FieldType::Group) f.fields.clear();
		else f.required = false;
		const Json old = f.def;
		Json now;
		f.def = !old.is<picojson::null>() && Prompt::Coerce(f, old, now) && Prompt::CheckValue(f, now).empty() ? now : Json();
	}
	else if (id == "required") f.required = value.is<bool>() && value.get<bool>();
	else if (id == "collapsed") f.collapsed = value.is<bool>() && value.get<bool>();
	else if (id == "tooltip") f.tooltip = text;
	else if (id == "placeholder") f.placeholder = text;
	else if (id == "language") f.language = text;
	else if (id == "pattern") f.pattern = text;
	else if (id == "patternMessage") f.patternMessage = text;
	else if (id == "minLength") return whole(f.minLength);
	else if (id == "maxLength") return whole(f.maxLength);
	else if (id == "minItems") return whole(f.minItems);
	else if (id == "maxItems") return whole(f.maxItems);
	else if (id == "min") return limit(f.hasMin, f.min);
	else if (id == "max") return limit(f.hasMax, f.max);
	else if (id == "step")
	{
		if (!value.is<double>() || value.get<double>() <= 0) { m_errors[id] = Loc::T("prompt.enter_a_number_above_0", L"Enter a number above 0."); return false; }
		f.step = value.get<double>();
	}
	else if (id == "default")
	{
		const std::string error = Prompt::CheckValue(f, value);
		if (!error.empty()) { m_errors[id] = W(error); return false; }
		f.def = Prompt::IsEmpty(f, value) && f.type != FieldType::Slider ? Json() : value;
	}
	else if (id == "columns") f.columns = Prompt::ListItems(value);
	else if (id == "options")
	{
		f.options.clear();
		for (const auto& r : Prompt::TableRows(value, 2)) f.options.push_back({ r[0].empty() ? r[1] : r[0], r[1].empty() ? r[0] : r[1] });
		// a default that is no longer a choice
		if (!f.def.is<picojson::null>() && !Prompt::CheckValue(f, f.def).empty()) f.def = Json();
	}
	else if (id == "visibleIf")
	{
		static const char* const ops[] = { "equals", "notEquals", "contains", "empty", "notEmpty" };
		const std::set<std::string> names = Names();
		f.visibleIf.clear();
		for (const auto& r : Prompt::TableRows(value, 3))
		{
			Prompt::Condition c{ r[0], r[1].empty() ? "equals" : r[1], r[2] };
			bool bKnown = false;
			for (const char* op : ops) if (_stricmp(op, c.op.c_str()) == 0) { c.op = op; bKnown = true; }
			f.visibleIf.push_back(c);
			if (!bKnown) m_errors[id] = Loc::T("prompt.rules_equals_notequals_contains_empty", L"Rules: equals, notEquals, contains, empty, notEmpty.");
			else if (!names.count(c.field)) m_errors[id] = Loc::F("prompt.there_is_no_field_named", L"There is no field named \"{1}\".", W(c.field));
		}
	}
	return true;
}

void CTemplateDesigner::OnProperty(const std::string& id, const Json& value, bool typing)
{
	m_errors.erase(id);
	Remember(typing ? id : std::string());
	Field* f = FieldAt(m_path);
	Section* s = SectionAt(m_path);
	const bool bTaken = f ? FieldProperty(*f, id, value) : s ? SectionProperty(*s, id, value) : TemplateProperty(id, value);
	if (!bTaken && !typing) m_undo.pop_back();   // nothing changed
	if (id == "label" || id == "title" || id == "name") UpdateLabels();
	if (id == "type") FillTree();
	if (!typing && (id == "type" || id == "options" || id == "columns" || id == "min" || id == "max")) ShowProperties();   // other properties depend on it
	m_form.SetErrors(m_errors);
	UpdatePreview();
}

// ================================================================================================ preview

void CTemplateDesigner::UpdatePreview()
{
	// what was typed into the preview stays while its fields do
	Prompt::Document d = Prompt::NewDocument(m_template);
	for (Section& s : d.sections)
		for (const Section& o : m_sample.sections)
			for (const auto& v : o.values)
			{
				const Field* f = Prompt::FindField(s.fields, v.first);
				Json now;
				if (f && Prompt::Coerce(*f, v.second, now)) s.values[v.first] = now;
			}
	m_sample = d;
	if (IsDlgButtonChecked(IDC_PROMPT_DSN_SHOW_PROMPT))
	{
		const std::string out = Prompt::Export(Prompt::Compose(d, {}), m_template.format);
		const int line = m_output.GetFirstVisibleLine();
		m_output.SetWindowText(W(Prompt::ToCrLf(out)));
		m_output.LineScroll(line);
	}
	else
	{
		std::vector<CDynamicForm::Item> items;
		const std::set<std::string> visible = Prompt::VisibleFields(d);
		for (size_t i = 0; i < d.sections.size(); ++i)
		{
			if (!m_path.empty() && m_path[0] != static_cast<int>(i)) continue;
			const Section& s = d.sections[i];
			CDynamicForm::Item title;
			title.field = Make("#" + s.id, s.title, FieldType::Group, s.description);
			const auto g = m_groups.find("/#" + s.id);
			title.open = g == m_groups.end() || g->second;
			items.push_back(title);
			if (title.open) CDynamicForm::AddFields(items, s, s.fields, visible, m_groups, "/", 1);
		}
		m_preview.Show(W(m_template.name), m_path.empty() ? W(m_template.description) : CString(), std::move(items), _T("preview"));
	}
	Prompt::Problems problems, warnings;
	Prompt::CheckTemplate(m_template, problems, &warnings);
	// what the file format does not accept (a pattern, limits, choices) is found by reading it back
	if (problems.empty()) { Prompt::Template again; Prompt::TemplateFromText(Prompt::TemplateToText(m_template), again, problems); }
	CString s;
	if (!problems.empty()) s = Loc::F("prompt.to_save", L"To save: {1}", W(Prompt::ProblemsText(problems, 2)));
	else if (!warnings.empty()) s = Loc::F("prompt.note_2", L"Note: {1}", W(Prompt::ProblemsText(warnings, 2)));
	m_problems.SetWindowText(s);
	GetDlgItem(IDC_PROMPT_DSN_SAVE)->EnableWindow(problems.empty());
	GetDlgItem(IDC_PROMPT_DSN_EXPORT)->EnableWindow(problems.empty());
	UpdateButtons();
}

void CTemplateDesigner::UpdateButtons()
{
	const HWND hFocus = ::GetFocus();
	for (UINT id : { IDC_PROMPT_DSN_DUPLICATE, IDC_PROMPT_DSN_DELETE, IDC_PROMPT_DSN_UP, IDC_PROMPT_DSN_DOWN }) GetDlgItem(id)->EnableWindow(!m_path.empty());
	GetDlgItem(IDC_PROMPT_DSN_UNDO)->EnableWindow(!m_undo.empty());
	if (hFocus && !::IsWindowEnabled(hFocus)) m_tree.SetFocus();
}

void CTemplateDesigner::OnPreviewKind()
{
	const bool bForm = IsDlgButtonChecked(IDC_PROMPT_DSN_SHOW_FORM) != 0;
	m_preview.ShowWindow(bForm ? SW_SHOW : SW_HIDE);
	m_output.ShowWindow(bForm ? SW_HIDE : SW_SHOW);
	UpdatePreview();
}

// ================================================================================================ saving

void CTemplateDesigner::OnSaveTemplate()
{
	Prompt::TemplateRepository& library = PromptStudio::Library();
	Prompt::Template t = m_template;
	if (m_bNew)
	{
		// a new template never replaces another one
		if (t.id == "custom/new_template") t.id = "custom/" + Prompt::MakeName(t.name);
		const std::string wish = t.id;
		for (int n = 2; library.Find(t.id); ++n) t.id = wish + "-" + std::to_string(n);
	}
	std::string error;
	if (!library.Save(t, error)) { Msg::Show("Prompt.Template.SaveFailed", { { L"reason", W(error) } }); return; }
	m_template = t;
	EndDialog(IDOK);
}

void CTemplateDesigner::OnExport()
{
	CFileDialog dlg(FALSE, _T("vtemplate"), W(Prompt::MakeName(m_template.name)), OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR,
		Loc::T("prompt.vinatext_prompt_templates_vtemplate_vtemplate", L"VinaText Prompt Templates (*.vtemplate)|*.vtemplate|All Files (*.*)|*.*||"), this);
	dlg.m_ofn.lpstrTitle = Loc::T("prompt.export_template", L"Export Template");
	if (dlg.DoModal() != IDOK) return;
	std::string error;
	if (!Prompt::TemplateRepository::WriteFile(std::wstring(dlg.GetPathName()), Prompt::TemplateToText(m_template), error))
		Msg::Show("Prompt.Export.Failed", { { L"file", dlg.GetPathName() }, { L"reason", W(error) } });
}

void CTemplateDesigner::OnCancel()
{
	if (Prompt::TemplateToText(m_template) != m_saved && IDYES != Msg::Show("Prompt.Template.Discard", { { L"name", W(m_template.name) } })) return;
	CDlgBase::OnCancel();
}

LRESULT CTemplateDesigner::OnTestQuery(WPARAM wParam, LPARAM lParam)
{
	auto atom = [lParam] { TCHAR s[256] = {}; ::GlobalGetAtomName(static_cast<ATOM>(lParam), s, 256); return N(s); };
	switch (wParam)
	{
	case 0: return static_cast<LRESULT>(m_nodes.size());
	case 1: { CWnd* p = m_form.ControlOf(atom()); return p ? static_cast<LRESULT>(reinterpret_cast<LONG_PTR>(p->m_hWnd)) : 0; }
	case 2: AddField(static_cast<FieldType>(lParam)); return 1;
	case 3: return static_cast<LRESULT>(m_preview.FieldCount());
	case 4: if (static_cast<size_t>(lParam) >= m_nodes.size()) return 0; Structure(Path(m_nodes[lParam])); return 1;
	case 5: return GetDlgItem(IDC_PROMPT_DSN_SAVE)->IsWindowEnabled();
	case 6: return static_cast<LRESULT>(m_undo.size());
	case 7: return static_cast<LRESULT>(m_form.FieldCount());
	}
	return 0;
}
