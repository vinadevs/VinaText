/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "DynamicFormPanel.h"
#include "../../IconManager.h"
#include "../../PathUtil.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

using namespace Prompt;
using PromptUI::N;
using PromptUI::W;

namespace
{
	constexpr UINT WM_FORM_RELAYOUT = WM_APP + 0x360;
	constexpr int MIN_LINES = 4, MAX_LINES = 18;

	bool IsClass(HWND h, LPCTSTR name)
	{
		TCHAR cls[64] = {};
		::GetClassName(h, cls, _countof(cls));
		return _tcsicmp(cls, name) == 0;
	}
	bool IsMulti(const Field& f) { return f.type == FieldType::Multiline || f.type == FieldType::Code; }
	bool HasEdit(const Field& f) { return IsMulti(f) || f.type == FieldType::Text || f.type == FieldType::Number || f.type == FieldType::File || f.type == FieldType::Folder; }
	CString Crlf(const std::string& s) { return W(ToCrLf(s)); }
	CString Escape(CString s) { s.Replace(_T("&"), _T("&&")); return s; }

	double SliderStep(const Field& f)
	{
		// at most 10,000 steps
		return (std::max)(f.step > 0 ? f.step : 1, (f.max - f.min) / 10000);
	}
}

BEGIN_MESSAGE_MAP(CDynamicForm, CWnd)
	ON_WM_CREATE()
	ON_WM_SIZE()
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_CTLCOLOR()
	ON_WM_VSCROLL()
	ON_WM_HSCROLL()
	ON_WM_MOUSEWHEEL()
	ON_MESSAGE(WM_FORM_RELAYOUT, OnRelayout)
END_MESSAGE_MAP()

BOOL CDynamicForm::Create(CWnd* pParent, UINT nID)
{
	return CWnd::CreateEx(WS_EX_CONTROLPARENT, AfxRegisterWndClass(CS_DBLCLKS, ::LoadCursor(nullptr, IDC_ARROW)), _T(""), WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS | WS_VSCROLL, CRect(0, 0, 0, 0), pParent, nID);
}

int CDynamicForm::OnCreate(LPCREATESTRUCT lpCreateStruct)
{
	if (CWnd::OnCreate(lpCreateStruct) == -1) return -1;
	m_k = PromptUI::DpiScale(this);
	auto font = [](CFont& f, int size, int weight, LPCTSTR face)
	{
		LOGFONT lf = {};
		lf.lfHeight = size;
		lf.lfWeight = weight;
		lf.lfCharSet = DEFAULT_CHARSET;
		_tcscpy_s(lf.lfFaceName, face);
		f.CreatePointFontIndirect(&lf);
	};
	font(m_font, 90, FW_NORMAL, _T("Segoe UI"));
	font(m_fontBold, 90, FW_SEMIBOLD, _T("Segoe UI"));
	font(m_fontTitle, 130, FW_SEMIBOLD, _T("Segoe UI"));
	font(m_fontSmall, 85, FW_NORMAL, _T("Segoe UI"));
	font(m_fontCode, 95, FW_NORMAL, _T("Consolas"));
	m_tips.Create(this, TTS_ALWAYSTIP | TTS_NOPREFIX);
	m_tips.SetMaxTipWidth(Px(420));
	ApplyTheme();
	return 0;
}

void CDynamicForm::ApplyTheme()
{
	m_palette = DialogPalette::Current();
	if (m_bDocument && !m_palette.highContrast) m_palette.back = m_palette.card;
	m_brushes.Clear();
	if (!GetSafeHwnd()) return;
	DialogTheme::ApplyToChildren(this, m_palette);
	DialogTheme::ThemeControl(m_hWnd, m_palette.dark, L"DarkMode_Explorer");
	for (auto& r : m_rows) if (r->grid) r->grid->SetPalette(&m_palette, &m_font);
	RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_FRAME);
}

// ================================================================================================= the rows

void CDynamicForm::AddFields(std::vector<Item>& items, const Prompt::Section& section, const std::vector<Field>& fields, const std::set<std::string>& visible,
	const std::map<std::string, bool>& groups, const std::string& prefix, int indent)
{
	for (const Field& f : fields)
	{
		if (!visible.count(f.id)) continue;
		Item item;
		item.field = f;
		item.value = section.Value(f);
		item.indent = indent;
		auto g = groups.find(prefix + f.id);
		item.open = g == groups.end() ? !f.collapsed : g->second;
		items.push_back(item);
		if (f.type == FieldType::Group && item.open) AddFields(items, section, f.fields, visible, groups, prefix, indent + 1);
	}
}

void CDynamicForm::Show(const CString& strTitle, const CString& strInfo, std::vector<Item>&& items, const CString& strKey)
{
	const bool bOther = strKey != m_strKey;
	m_strKey = strKey;
	m_strTitle = strTitle;
	m_strInfo = strInfo;
	SetRedraw(FALSE);
	m_bUpdating = true;
	std::vector<std::unique_ptr<Row>> old;
	old.swap(m_rows);
	bool bNew = old.size() != items.size();
	for (Item& item : items)
	{
		const std::string definition = PrettyJson(ToJson(item.field)) + std::to_string(item.indent);
		std::unique_ptr<Row> row;
		if (!bOther)
			for (auto& o : old) if (o && o->item.field.id == item.field.id && o->definition == definition) { row = std::move(o); break; }
		if (row)
		{
			const bool bOpen = row->item.open;
			row->item.open = item.open;
			if (bOpen != item.open && item.field.type == FieldType::Group) row->controls[0]->SetWindowText((item.open ? _T("\x25BE  ") : _T("\x25B8  ")) + W(item.field.label));
			SetValue(*row, item.value);
		}
		else
		{
			row = std::make_unique<Row>();
			row->item = std::move(item);
			row->definition = definition;
			CreateRow(*row);
			SetValue(*row, row->item.value);
			bNew = true;
		}
		m_rows.push_back(std::move(row));
	}
	if (m_hLastEdit) for (auto& o : old) if (o) for (auto& c : o->controls) if (c->m_hWnd == m_hLastEdit) m_hLastEdit = nullptr;
	// a control that goes away takes the focus with it: keep it in the form
	const HWND hFocus = ::GetFocus();
	bool bLost = false;
	for (auto& o : old) if (o) { for (auto& c : o->controls) bLost |= c->m_hWnd == hFocus; if (o->grid) bLost |= o->grid->m_hWnd == hFocus || ::IsChild(o->grid->m_hWnd, hFocus); }
	if (bLost && GetParent()) GetParent()->SetFocus();
	old.clear();
	if (bNew)
	{
		// the order of the Tab key is the order of the windows
		HWND hAfter = HWND_TOP;
		for (auto& r : m_rows)
		{
			auto place = [&](CWnd* p) { if (p && p->GetSafeHwnd()) { ::SetWindowPos(p->m_hWnd, hAfter, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); hAfter = p->m_hWnd; } };
			place(r->label.get());
			for (auto& c : r->controls) place(c.get());
			place(r->grid.get());
		}
		DialogTheme::ApplyToChildren(this, m_palette);
		for (auto& r : m_rows) if (r->grid) r->grid->SetPalette(&m_palette, &m_font);
	}
	if (bOther) m_nScroll = 0;
	m_bUpdating = false;
	SetRedraw(TRUE);
	Relayout();
	RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_FRAME);
}

void CDynamicForm::CreateRow(Row& row)
{
	const Field& f = row.item.field;
	const CString strLabel = W(f.label);
	const CRect none(0, 0, 10, 10);
	auto add = [&](std::unique_ptr<CWnd> p, CFont* pFont) -> CWnd*
	{
		p->SetFont(pFont);
		if (!f.tooltip.empty()) m_tips.AddTool(p.get(), W(f.tooltip));
		row.controls.push_back(std::move(p));
		return row.controls.back().get();
	};
	auto button = [&](const CString& text, DWORD style) { auto p = std::make_unique<CButton>(); p->Create(text, WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | style, none, this, m_nNextId++); return add(std::move(p), &m_font); };
	auto edit = [&](DWORD style, CFont* pFont)
	{
		auto p = std::make_unique<CEdit>();
		p->Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_CLIPSIBLINGS | style, none, this, m_nNextId++);
		p->SetLimitText(0);
		if (!f.placeholder.empty() && !(style & ES_MULTILINE)) p->SetCueBanner(W(f.placeholder), TRUE);
		return add(std::move(p), pFont);
	};
	if (m_nNextId > 60000) m_nNextId = 1000;
	if (f.type != FieldType::Group && f.type != FieldType::Checkbox)
	{
		row.label = std::make_unique<CStatic>();
		row.label->Create(Escape(strLabel) + (f.required ? _T(" *") : _T("")), WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | SS_LEFT | SS_NOTIFY, none, this, m_nNextId++);
		row.label->SetFont(&m_fontBold);
		if (!f.tooltip.empty()) m_tips.AddTool(row.label.get(), W(f.tooltip));
	}
	switch (f.type)
	{
	case FieldType::Text: edit(ES_AUTOHSCROLL, &m_font); break;
	case FieldType::Number: edit(ES_AUTOHSCROLL, &m_font); break;
	case FieldType::Multiline: edit(ES_MULTILINE | ES_WANTRETURN | ES_AUTOVSCROLL | WS_VSCROLL, &m_font); break;
	case FieldType::Code: edit(ES_MULTILINE | ES_WANTRETURN | ES_AUTOVSCROLL | ES_AUTOHSCROLL | WS_VSCROLL | WS_HSCROLL, &m_fontCode); static_cast<CEdit*>(row.controls[0].get())->SetTabStops(16); break;
	case FieldType::File: case FieldType::Folder: edit(ES_AUTOHSCROLL, &m_font); button(Loc::T("prompt.browse", L"Browse..."), WS_TABSTOP | BS_PUSHBUTTON); break;
	case FieldType::Dropdown:
	{
		auto p = std::make_unique<CComboBox>();
		p->Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | WS_CLIPSIBLINGS | CBS_DROPDOWNLIST, CRect(0, 0, 10, Px(320)), this, m_nNextId++);
		CComboBox* pCombo = static_cast<CComboBox*>(add(std::move(p), &m_font));
		pCombo->AddString(Loc::T("prompt.not_chosen", L"(not chosen)"));
		for (const Option& o : f.options) pCombo->AddString(W(o.label));
		break;
	}
	case FieldType::Radio:
		for (size_t i = 0; i < f.options.size(); ++i) button(Escape(W(f.options[i].label)), BS_AUTORADIOBUTTON | (i == 0 ? WS_GROUP | WS_TABSTOP : 0));
		break;
	case FieldType::MultiSelect:
		for (size_t i = 0; i < f.options.size(); ++i) button(Escape(W(f.options[i].label)), BS_AUTOCHECKBOX | WS_TABSTOP | (i == 0 ? WS_GROUP : 0));
		break;
	case FieldType::Checkbox: button(Escape(strLabel), BS_AUTOCHECKBOX | BS_MULTILINE | WS_TABSTOP | WS_GROUP); break;
	case FieldType::Slider:
	{
		auto p = std::make_unique<CSliderCtrl>();
		p->Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_CLIPSIBLINGS | TBS_HORZ | TBS_NOTICKS, none, this, m_nNextId++);
		CSliderCtrl* pSlider = static_cast<CSliderCtrl*>(add(std::move(p), &m_font));
		const int steps = static_cast<int>((f.max - f.min) / SliderStep(f) + 0.5);
		pSlider->SetRange(0, steps);
		pSlider->SetPageSize((std::max)(1, steps / 10));
		auto v = std::make_unique<CStatic>();
		v->Create(_T(""), WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | SS_LEFT | SS_CENTERIMAGE, none, this, m_nNextId++);
		add(std::move(v), &m_fontBold);
		break;
	}
	case FieldType::Date:
	{
		auto p = std::make_unique<CDateTimeCtrl>();
		p->Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_CLIPSIBLINGS | DTS_SHOWNONE | DTS_SHORTDATECENTURYFORMAT, none, this, m_nNextId++);
		add(std::move(p), &m_font);
		break;
	}
	case FieldType::List: case FieldType::Table:
	{
		row.grid = std::make_unique<CPromptGrid>();
		std::vector<CString> columns;
		for (const std::string& c : f.columns) columns.push_back(W(c));
		row.grid->Create(this, m_nNextId++, columns, f.type == FieldType::List);
		row.grid->SetPalette(&m_palette, &m_font);
		Row* pRow = &row;
		row.grid->onChange = [this, pRow](bool typing) { if (!m_bUpdating) Report(*pRow, typing); };
		row.grid->onHeight = [this] { PostMessage(WM_FORM_RELAYOUT); };
		break;
	}
	case FieldType::Group: button((row.item.open ? _T("\x25BE  ") : _T("\x25B8  ")) + Escape(strLabel), BS_PUSHBUTTON | BS_LEFT | WS_TABSTOP); row.controls[0]->SetFont(&m_fontBold); break;
	}
	// what is accepted, below the control
	CString help = (f.type == FieldType::Multiline || f.type == FieldType::Code || f.type == FieldType::List || f.type == FieldType::Table) && !f.placeholder.empty() ? Loc::F("prompt.for_example", L"For example: {1}", W(f.placeholder)) : CString();
	auto more = [&help](const CString& s) { help += (help.IsEmpty() ? _T("") : _T("  \x00B7  ")) + s; };
	if (f.type == FieldType::Number)
	{
		if (f.hasMin && f.hasMax) more(Loc::F("prompt.range", L"{1} to {2}", W(Prompt::Number(f.min)), W(Prompt::Number(f.max))));
		else if (f.hasMin && f.min != 0) more(Loc::F("prompt.at_least", L"At least {1}", W(Prompt::Number(f.min))));
		else if (f.hasMax) more(Loc::F("prompt.at_most", L"At most {1}", W(Prompt::Number(f.max))));
	}
	if (f.minItems && f.maxItems) more(Loc::F("prompt.range_of_items", L"{1} to {2} {2|item|items}", f.minItems, f.maxItems));
	else if (f.minItems > 1) more(Loc::F("prompt.at_least_items", L"At least {1} {1|item|items}", f.minItems));
	else if (f.maxItems) more(Loc::F("prompt.at_most_items", L"At most {1} {1|item|items}", f.maxItems));
	if (f.minLength > 1) more(Loc::F("prompt.at_least_characters", L"At least {1} {1|character|characters}", f.minLength));
	if (f.maxLength) more(Loc::F("prompt.at_most_characters", L"At most {1} {1|character|characters}", f.maxLength));
	row.helpText = help;
}

void CDynamicForm::SetValue(Row& row, const Json& value)
{
	const Field& f = row.item.field;
	const bool bBefore = m_bUpdating;
	m_bUpdating = true;
	row.item.value = value;
	auto text = [](CWnd* p, const CString& s)
	{
		CString now;
		p->GetWindowText(now);
		if (now == s) return;
		// the caret goes to where the text changed
		int same = 0;
		const int n = (std::min)(now.GetLength(), s.GetLength());
		while (same < n && now[same] == s[same]) ++same;
		int tail = 0;
		while (tail < n - same && now[now.GetLength() - 1 - tail] == s[s.GetLength() - 1 - tail]) ++tail;
		p->SetWindowText(s);
		const int caret = ::GetFocus() == p->m_hWnd ? s.GetLength() - tail : 0;
		static_cast<CEdit*>(p)->SetSel(caret, caret);
	};
	switch (f.type)
	{
	case FieldType::Multiline: case FieldType::Code: text(row.controls[0].get(), Crlf(PlainText(value))); break;
	case FieldType::Text: case FieldType::File: case FieldType::Folder: text(row.controls[0].get(), W(PlainText(value))); break;
	case FieldType::Number:
	{
		// "2." and "2" are the same number: what is being typed stays
		CString now;
		row.controls[0]->GetWindowText(now);
		Json typed;
		if (!now.IsEmpty() && Coerce(f, Json(N(now)), typed) && PlainText(typed) == PlainText(value)) break;
		text(row.controls[0].get(), W(PlainText(value)));
		break;
	}
	case FieldType::Dropdown: case FieldType::Radio:
	{
		const std::string v = PlainText(value);
		int n = -1;
		for (size_t i = 0; i < f.options.size(); ++i) if (f.options[i].value == v) n = static_cast<int>(i);
		if (f.type == FieldType::Dropdown) { CComboBox* p = static_cast<CComboBox*>(row.controls[0].get()); if (p->GetCurSel() != n + 1) p->SetCurSel(n + 1); }
		else for (size_t i = 0; i < row.controls.size(); ++i)
		{
			static_cast<CButton*>(row.controls[i].get())->SetCheck(static_cast<int>(i) == n ? BST_CHECKED : BST_UNCHECKED);
			row.controls[i]->ModifyStyle(WS_TABSTOP, static_cast<int>(i) == (n < 0 ? 0 : n) ? WS_TABSTOP : 0);
		}
		break;
	}
	case FieldType::MultiSelect:
	{
		const std::vector<std::string> on = ListItems(value);
		for (size_t i = 0; i < row.controls.size(); ++i) static_cast<CButton*>(row.controls[i].get())->SetCheck(std::find(on.begin(), on.end(), f.options[i].value) != on.end() ? BST_CHECKED : BST_UNCHECKED);
		break;
	}
	case FieldType::Checkbox: static_cast<CButton*>(row.controls[0].get())->SetCheck(value.is<bool>() && value.get<bool>() ? BST_CHECKED : BST_UNCHECKED); break;
	case FieldType::Slider:
	{
		const double d = value.is<double>() ? value.get<double>() : f.min;
		static_cast<CSliderCtrl*>(row.controls[0].get())->SetPos(static_cast<int>((d - f.min) / SliderStep(f) + 0.5));
		row.controls[1]->SetWindowText(W(Prompt::Number(d)));
		break;
	}
	case FieldType::Date:
	{
		CDateTimeCtrl* p = static_cast<CDateTimeCtrl*>(row.controls[0].get());
		const std::string v = PlainText(value);
		SYSTEMTIME t = {};
		if (IsDate(v))
		{
			t.wYear = static_cast<WORD>(atoi(v.c_str())); t.wMonth = static_cast<WORD>(atoi(v.c_str() + 5)); t.wDay = static_cast<WORD>(atoi(v.c_str() + 8));
			p->SendMessage(DTM_SETSYSTEMTIME, GDT_VALID, reinterpret_cast<LPARAM>(&t));
		}
		else p->SendMessage(DTM_SETSYSTEMTIME, GDT_NONE, 0);
		break;
	}
	case FieldType::List: case FieldType::Table:
	{
		CPromptGrid::Rows rows;
		if (value.is<picojson::array>())
			for (const Json& r : value.get<picojson::array>())
			{
				std::vector<CString> cells;
				if (r.is<picojson::array>()) for (const Json& c : r.get<picojson::array>()) cells.push_back(Crlf(PlainText(c)));
				else cells.push_back(Crlf(PlainText(r)));
				cells.resize((std::max)(static_cast<size_t>(1), f.columns.size()));
				rows.push_back(cells);
			}
		row.grid->SetRows(rows);
		break;
	}
	case FieldType::Group: break;
	}
	m_bUpdating = bBefore;
}

Json CDynamicForm::ReadValue(const Row& row) const
{
	const Field& f = row.item.field;
	auto text = [&row] { CString s; row.controls[0]->GetWindowText(s); return ToLf(N(s)); };
	switch (f.type)
	{
	case FieldType::Text: case FieldType::Multiline: case FieldType::Code: case FieldType::File: case FieldType::Folder: return Json(text());
	case FieldType::Number: { Json v; Coerce(f, Json(text()), v); return v; }
	case FieldType::Dropdown: { const int n = static_cast<CComboBox*>(row.controls[0].get())->GetCurSel() - 1; return Json(n >= 0 && n < static_cast<int>(f.options.size()) ? f.options[n].value : std::string()); }
	case FieldType::Radio: for (size_t i = 0; i < row.controls.size(); ++i) if (static_cast<CButton*>(row.controls[i].get())->GetCheck() == BST_CHECKED) return Json(f.options[i].value); return Json(std::string());
	case FieldType::MultiSelect: { picojson::array a; for (size_t i = 0; i < row.controls.size(); ++i) if (static_cast<CButton*>(row.controls[i].get())->GetCheck() == BST_CHECKED) a.push_back(Json(f.options[i].value)); return Json(a); }
	case FieldType::Checkbox: return Json(static_cast<CButton*>(row.controls[0].get())->GetCheck() == BST_CHECKED);
	case FieldType::Slider: return Json((std::min)(f.max, f.min + static_cast<CSliderCtrl*>(row.controls[0].get())->GetPos() * SliderStep(f)));
	case FieldType::Date:
	{
		SYSTEMTIME t = {};
		if (row.controls[0]->SendMessage(DTM_GETSYSTEMTIME, 0, reinterpret_cast<LPARAM>(&t)) != GDT_VALID) return Json(std::string());
		char s[16];
		sprintf_s(s, "%04d-%02d-%02d", t.wYear, t.wMonth, t.wDay);
		return Json(std::string(s));
	}
	case FieldType::List: { picojson::array a; for (const auto& r : row.grid->GetRows()) a.push_back(Json(ToLf(N(r[0])))); return Json(a); }
	case FieldType::Table: { picojson::array a; for (const auto& r : row.grid->GetRows()) { picojson::array c; for (const CString& s : r) c.push_back(Json(ToLf(N(s)))); a.push_back(Json(c)); } return Json(a); }
	case FieldType::Group: break;
	}
	return Json();
}

void CDynamicForm::Report(Row& row, bool typing)
{
	row.item.value = ReadValue(row);
	if (row.item.field.type == FieldType::Slider) row.controls[1]->SetWindowText(W(Prompt::Number(row.item.value.get<double>())));
	const std::string id = row.item.field.id;
	const Json value = row.item.value;
	if (onChange) onChange(id, value, typing);   // may show other rows: row is not used after this
}

CDynamicForm::Row* CDynamicForm::RowOf(HWND hControl)
{
	for (auto& r : m_rows)
	{
		for (auto& c : r->controls) if (c->m_hWnd == hControl) return r.get();
		if (r->grid && (r->grid->m_hWnd == hControl || ::IsChild(r->grid->m_hWnd, hControl))) return r.get();
	}
	return nullptr;
}

CWnd* CDynamicForm::ControlOf(const std::string& id) const
{
	for (auto& r : m_rows) if (r->item.field.id == id) return r->grid ? static_cast<CWnd*>(r->grid.get()) : r->controls.empty() ? nullptr : r->controls[0].get();
	return nullptr;
}

void CDynamicForm::SetErrors(const std::map<std::string, CString>& errors)
{
	bool bChanged = false;
	for (auto& r : m_rows)
	{
		auto i = errors.find(r->item.field.id);
		const CString s = i == errors.end() ? CString() : i->second;
		if (s != r->errorText) { r->errorText = s; bChanged = true; }
	}
	if (bChanged) { Relayout(); Invalidate(FALSE); }
}

// =================================================================================================== layout

void CDynamicForm::Relayout()
{
	if (!GetSafeHwnd()) return;
	CRect rc;
	GetClientRect(&rc);
	if (rc.Width() < Px(40)) return;
	CClientDC dc(this);
	const int margin = Px(16), right = (std::min)(rc.Width() - margin, margin + Px(900)), lineH = Px(20), boxH = Px(28);
	auto measure = [&](CFont& font, const CString& s, int left) -> int
	{
		if (s.IsEmpty()) return 0;
		CFont* pOld = dc.SelectObject(&font);
		CRect r(0, 0, (std::max)(Px(40), right - left), 0);
		dc.DrawText(s, &r, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX | DT_EXPANDTABS);
		dc.SelectObject(pOld);
		return r.Height();
	};
	auto width = [&](CWnd* p) { CString s; p->GetWindowText(s); s.Replace(_T("&&"), _T("&")); CFont* pOld = dc.SelectObject(p->GetFont()); const int w = dc.GetTextExtent(s).cx; dc.SelectObject(pOld); return w; };
	for (int pass = 0; pass < 2; ++pass)
	{
		std::vector<std::pair<HWND, CRect>> moves;
		auto move = [&](CWnd* p, int l, int t, int w, int h) { moves.push_back({ p->m_hWnd, CRect(l, t - m_nScroll, l + w, t - m_nScroll + h) }); };
		int y = margin;
		int h = measure(m_fontTitle, m_strTitle, margin);
		m_rcTitle = CRect(margin, y, right, y + h);
		y += h + Px(4);
		h = measure(m_font, m_strInfo, margin);
		m_rcInfo = CRect(margin, y, right, y + h);
		y += h + Px(12);
		for (auto& r : m_rows)
		{
			const Field& f = r->item.field;
			const int left = margin + r->item.indent * Px(18), w = right - left;
			r->box.SetRectEmpty();
			if (r->label)
			{
				CString strLabel;
				r->label->GetWindowText(strLabel);
				strLabel.Replace(_T("&&"), _T("&"));
				const int labelH = (std::max)(lineH, measure(m_fontBold, strLabel, left));
				move(r->label.get(), left, y, w, labelH);
				y += labelH + Px(3);
			}
			if (HasEdit(f))
			{
				int lines = 1;
				if (IsMulti(f))
				{
					// the number of lines depends on the width: the box gets it before they are counted (a new box has none)
					CRect now;
					r->controls[0]->GetWindowRect(&now);
					const int wanted = w - Px(8);
					if (now.Width() != wanted) r->controls[0]->SetWindowPos(nullptr, 0, 0, wanted, (std::max<int>)(now.Height(), Px(40)), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW);
				}
				if (IsMulti(f)) lines = r->lines = (std::max)(MIN_LINES, (std::min)(MAX_LINES, static_cast<CEdit*>(r->controls[0].get())->GetLineCount() + 1));
				if (IsMulti(f))
				{
					const bool bScroll = lines == MAX_LINES;   // not before the box is at its largest
					if (bScroll != ((r->controls[0]->GetStyle() & WS_VSCROLL) != 0)) r->controls[0]->ShowScrollBar(SB_VERT, bScroll);
				}
				const int height = IsMulti(f) ? lines * Px(f.type == FieldType::Code ? 17 : 16) + Px(12) + (f.type == FieldType::Code ? ::GetSystemMetrics(SM_CYHSCROLL) : 0) : boxH;
				const bool bBrowse = r->controls.size() > 1;
				const int boxW = f.type == FieldType::Number ? (std::min)(w, Px(180)) : w - (bBrowse ? Px(96) : 0);
				r->box = CRect(left, y, left + boxW, y + height);
				if (IsMulti(f)) move(r->controls[0].get(), left + Px(7), y + Px(5), boxW - Px(8), height - Px(8));
				else move(r->controls[0].get(), left + Px(8), y + Px(6), boxW - Px(16), height - Px(9));
				if (bBrowse) move(r->controls[1].get(), left + boxW + Px(6), y, Px(90), boxH);
				y += height;
			}
			else switch (f.type)
			{
			case FieldType::Dropdown: move(r->controls[0].get(), left, y, (std::min)(w, Px(380)), Px(320)); y += boxH; break;
			case FieldType::Date: move(r->controls[0].get(), left, y, (std::min)(w, Px(180)), Px(26)); y += boxH; break;
			case FieldType::Slider: move(r->controls[0].get(), left, y, (std::min)(w - Px(90), Px(380)), boxH); move(r->controls[1].get(), left + (std::min)(w - Px(90), Px(380)) + Px(8), y, Px(80), boxH); y += boxH; break;
			case FieldType::Checkbox:
			{
				CString s;
				r->controls[0]->GetWindowText(s);
				s.Replace(_T("&&"), _T("&"));
				const int boxW = (std::min)(w, width(r->controls[0].get()) + Px(30));
				const int boxT = boxW < w ? Px(24) : (std::max)(Px(24), measure(m_font, s, left + Px(26)) + Px(4));
				move(r->controls[0].get(), left, y, boxW, boxT);
				y += boxT;
				break;
			}
			case FieldType::Radio: case FieldType::MultiSelect:
			{
				int x = left;
				for (auto& c : r->controls)
				{
					const int cw = (std::min)(w, width(c.get()) + Px(30));
					if (x > left && x + cw > right) { x = left; y += Px(26); }
					move(c.get(), x, y, cw, Px(24));
					x += cw + Px(12);
				}
				y += Px(24);
				break;
			}
			case FieldType::List: case FieldType::Table:
			{
				const int height = r->grid->WantedHeight() + 2;
				r->box = CRect(left, y, right, y + height);
				move(r->grid.get(), left + 1, y + 1, w - 2, height - 2);
				y += height;
				break;
			}
			case FieldType::Group: y += Px(4); move(r->controls[0].get(), left, y, w, Px(28)); y += Px(28); break;
			default: break;
			}
			h = measure(m_fontSmall, r->errorText, left);
			r->error = CRect(left, y + (h ? Px(3) : 0), right, y + (h ? Px(3) : 0) + h);
			if (h) y = r->error.bottom;
			h = measure(m_fontSmall, r->helpText, left);
			r->help = CRect(left, y + (h ? Px(3) : 0), right, y + (h ? Px(3) : 0) + h);
			if (h) y = r->help.bottom;
			y += Px(f.type == FieldType::Group ? 10 : 14);
		}
		m_nHeight = y + margin;
		const int nMost = (std::max)(0, m_nHeight - static_cast<int>(rc.Height()));
		if (pass == 0 && m_nScroll > nMost) { m_nScroll = nMost; continue; }   // it became shorter: once more from there
		HDWP h2 = ::BeginDeferWindowPos(static_cast<int>(moves.size()));
		for (const auto& m : moves) if (h2) h2 = ::DeferWindowPos(h2, m.first, nullptr, m.second.left, m.second.top, m.second.Width(), m.second.Height(), SWP_NOZORDER | SWP_NOACTIVATE);
		if (h2) ::EndDeferWindowPos(h2);
		break;
	}
	SCROLLINFO si = { sizeof(si), SIF_ALL | SIF_DISABLENOSCROLL, 0, (std::max)(0, m_nHeight - 1), static_cast<UINT>(rc.Height()), m_nScroll, 0 };
	SetScrollInfo(SB_VERT, &si);
	Invalidate(FALSE);
}

void CDynamicForm::OnSize(UINT nType, int cx, int cy)
{
	CWnd::OnSize(nType, cx, cy);
	if (cx > 0 && cy > 0) Relayout();
}

LRESULT CDynamicForm::OnRelayout(WPARAM, LPARAM)
{
	Relayout();
	return 0;
}

void CDynamicForm::ScrollTo(int y)
{
	CRect rc;
	GetClientRect(&rc);
	y = (std::max)(0, (std::min)(y, m_nHeight - static_cast<int>(rc.Height())));
	if (y == m_nScroll) return;
	m_nScroll = y;
	Relayout();
	RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
}

void CDynamicForm::OnVScroll(UINT nSBCode, UINT, CScrollBar*)
{
	SCROLLINFO si = { sizeof(si), SIF_ALL };
	GetScrollInfo(SB_VERT, &si);
	int y = m_nScroll;
	switch (nSBCode)
	{
	case SB_LINEUP: y -= Px(40); break;
	case SB_LINEDOWN: y += Px(40); break;
	case SB_PAGEUP: y -= si.nPage; break;
	case SB_PAGEDOWN: y += si.nPage; break;
	case SB_THUMBTRACK: case SB_THUMBPOSITION: y = si.nTrackPos; break;
	case SB_TOP: y = 0; break;
	case SB_BOTTOM: y = m_nHeight; break;
	}
	ScrollTo(y);
}

BOOL CDynamicForm::OnMouseWheel(UINT, short zDelta, CPoint)
{
	ScrollTo(m_nScroll - zDelta * Px(60) / WHEEL_DELTA);
	return TRUE;
}

// the wheel scrolls the form, except over a box that has more text than it shows
bool CDynamicForm::UsesOwnWheel(HWND hWnd)
{
	SCROLLINFO si = { sizeof(si), SIF_PAGE | SIF_RANGE };
	return (::GetWindowLong(hWnd, GWL_STYLE) & WS_VSCROLL) && IsClass(hWnd, _T("Edit")) && ::GetScrollInfo(hWnd, SB_VERT, &si) && si.nMax >= static_cast<int>(si.nPage) && si.nPage > 0;
}

BOOL CDynamicForm::PreTranslateMessage(MSG* pMsg)
{
	if (m_tips.GetSafeHwnd()) m_tips.RelayEvent(pMsg);
	if (pMsg->message == WM_MOUSEWHEEL && pMsg->hwnd != m_hWnd)
	{
		const bool bDropped = IsClass(pMsg->hwnd, _T("ComboBox")) && ::SendMessage(pMsg->hwnd, CB_GETDROPPEDSTATE, 0, 0);
		if (!bDropped && !UsesOwnWheel(pMsg->hwnd)) { SendMessage(WM_MOUSEWHEEL, pMsg->wParam, pMsg->lParam); return TRUE; }
	}
	if (PromptUI::DispatchEditKey(pMsg)) return TRUE;
	if (pMsg->message == WM_KEYDOWN && pMsg->wParam >= VK_LEFT && pMsg->wParam <= VK_DOWN && ::GetKeyState(VK_CONTROL) >= 0)
	{
		// the arrow keys choose among radio buttons, as in a dialog
		const Row* p = RowOf(pMsg->hwnd);
		if (p && p->item.field.type == FieldType::Radio)
		{
			size_t i = 0;
			while (p->controls[i]->m_hWnd != pMsg->hwnd) ++i;
			const size_t n = p->controls.size(), next = (i + (pMsg->wParam == VK_LEFT || pMsg->wParam == VK_UP ? n - 1 : 1)) % n;
			p->controls[next]->SetFocus();
			p->controls[next]->SendMessage(BM_CLICK);
			return TRUE;
		}
	}
	return CWnd::PreTranslateMessage(pMsg);
}

void CDynamicForm::MakeVisible(const Row& row)
{
	CRect rc, r;
	GetClientRect(&rc);
	CWnd* p = row.label ? static_cast<CWnd*>(row.label.get()) : row.controls.empty() ? nullptr : row.controls[0].get();
	if (!p) return;
	p->GetWindowRect(&r);
	ScreenToClient(&r);
	const int bottom = (std::max)(static_cast<int>(r.bottom), row.box.IsRectEmpty() ? static_cast<int>(r.bottom) + Px(34) : static_cast<int>(row.box.bottom) - m_nScroll);
	if (r.top < Px(4)) ScrollTo(m_nScroll + r.top - Px(8));
	else if (bottom > rc.bottom) ScrollTo(m_nScroll + (std::min<int>)(bottom - rc.bottom + Px(12), static_cast<int>(r.top) - Px(8)));
}

bool CDynamicForm::FocusField(const std::string& id)
{
	for (auto& r : m_rows)
	{
		if (r->item.field.id != id) continue;
		MakeVisible(*r);
		CWnd* p = r->grid ? static_cast<CWnd*>(r->grid.get()) : r->controls.empty() ? nullptr : r->controls[0].get();
		if (r->item.field.type == FieldType::Radio) for (auto& c : r->controls) if (static_cast<CButton*>(c.get())->GetCheck() == BST_CHECKED) p = c.get();
		if (p) p->SetFocus();
		return p != nullptr;
	}
	return false;
}

bool CDynamicForm::InsertText(const CString& s)
{
	Row* p = m_hLastEdit && ::IsWindow(m_hLastEdit) ? RowOf(m_hLastEdit) : nullptr;
	if (!p || p->grid || p->item.field.type == FieldType::Number || p->item.field.type == FieldType::Code) return false;
	CEdit* pEdit = static_cast<CEdit*>(p->controls[0].get());
	pEdit->SetFocus();
	pEdit->ReplaceSel(s, TRUE);
	return true;
}

// ============================================================================================ notifications

BOOL CDynamicForm::OnCommand(WPARAM wParam, LPARAM lParam)
{
	const HWND h = reinterpret_cast<HWND>(lParam);
	Row* p = h ? RowOf(h) : nullptr;
	if (!p) return CWnd::OnCommand(wParam, lParam);
	const UINT code = HIWORD(wParam);
	const FieldType type = p->item.field.type;
	if (HasEdit(p->item.field) && h == p->controls[0]->m_hWnd)
	{
		if (code == EN_SETFOCUS || code == EN_KILLFOCUS)
		{
			if (code == EN_SETFOCUS) { m_hLastEdit = h; if (!m_bUpdating) MakeVisible(*p); if (onFocus) onFocus(p->item.field.id); }
			CRect box(p->box);
			box.OffsetRect(0, -m_nScroll);
			box.InflateRect(2, 2);
			InvalidateRect(&box, FALSE);
		}
		else if (code == EN_CHANGE && !m_bUpdating)
		{
			if (IsMulti(p->item.field))
			{
				const int lines = (std::max)(MIN_LINES, (std::min)(MAX_LINES, static_cast<CEdit*>(p->controls[0].get())->GetLineCount() + 1));
				if (lines != p->lines) PostMessage(WM_FORM_RELAYOUT);
			}
			Report(*p, true);
		}
		return TRUE;
	}
	if (type == FieldType::Dropdown) { if (code == CBN_SELCHANGE && !m_bUpdating) Report(*p, false); return TRUE; }
	if (code == BN_CLICKED && !m_bUpdating)
	{
		if (type == FieldType::Group)
		{
			const std::string id = p->item.field.id;
			const bool bOpen = !p->item.open;
			if (onGroup) onGroup(id, bOpen);
		}
		else if (type == FieldType::File || type == FieldType::Folder) Browse(*p);
		else Report(*p, false);
		return TRUE;
	}
	return CWnd::OnCommand(wParam, lParam);
}

void CDynamicForm::Browse(Row& row)
{
	CString strNow, strPath;
	row.controls[0]->GetWindowText(strNow);
	const std::string id = row.item.field.id;
	if (row.item.field.type == FieldType::Folder)
	{
		CFolderPickerDialog dlg(::PathFileExists(strNow) ? (LPCTSTR)strNow : nullptr, OFN_PATHMUSTEXIST, this);
		if (dlg.DoModal() == IDOK) strPath = dlg.GetPathName();
	}
	else
	{
		CFileDialog dlg(TRUE, nullptr, ::PathFileExists(strNow) ? (LPCTSTR)strNow : nullptr, OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR, Loc::T("prompt.all_files", L"All Files (*.*)|*.*||"), this);
		if (dlg.DoModal() == IDOK) strPath = dlg.GetPathName();
	}
	if (strPath.IsEmpty()) return;
	for (auto& r : m_rows) if (r->item.field.id == id) { r->controls[0]->SetWindowText(strPath); return; }   // EN_CHANGE reports it
}

void CDynamicForm::OnHScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar)
{
	Row* p = pScrollBar ? RowOf(pScrollBar->GetSafeHwnd()) : nullptr;
	if (p && p->item.field.type == FieldType::Slider) { if (!m_bUpdating) Report(*p, true); return; }
	CWnd::OnHScroll(nSBCode, nPos, pScrollBar);
}

BOOL CDynamicForm::OnNotify(WPARAM wParam, LPARAM lParam, LRESULT* pResult)
{
	NMHDR* pHdr = reinterpret_cast<NMHDR*>(lParam);
	if (pHdr->code == NM_CUSTOMDRAW && IsClass(pHdr->hwndFrom, _T("Button")))
	{
		NMCUSTOMDRAW* p = reinterpret_cast<NMCUSTOMDRAW*>(lParam);
		if (p->dwDrawStage == CDDS_PREPAINT && DialogTheme::DrawButton(m_palette, p, m_palette.back, false, static_cast<int>(96 * m_k))) { *pResult = CDRF_SKIPDEFAULT; return TRUE; }
	}
	else if (pHdr->code == DTN_DATETIMECHANGE && !m_bUpdating)
	{
		Row* p = RowOf(pHdr->hwndFrom);
		// Windows sends it twice for one change
		if (p && PrettyJson(ReadValue(*p)) != PrettyJson(p->item.value)) Report(*p, false);
		*pResult = 0;
		return TRUE;
	}
	return CWnd::OnNotify(wParam, lParam, pResult);
}

HBRUSH CDynamicForm::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor)
{
	if (HBRUSH h = DialogTheme::CtlColor(m_palette, m_brushes, pDC, pWnd, nCtlColor)) return h;
	return CWnd::OnCtlColor(pDC, pWnd, nCtlColor);
}

void CDynamicForm::OnPaint()
{
	CPaintDC paint(this);
	CRect rc;
	GetClientRect(&rc);
	if (rc.IsRectEmpty()) return;
	CDC dc;
	dc.CreateCompatibleDC(&paint);
	CBitmap bmp;
	bmp.CreateCompatibleBitmap(&paint, rc.Width(), rc.Height());
	CBitmap* pOldBmp = dc.SelectObject(&bmp);
	dc.FillSolidRect(&rc, m_palette.back);
	dc.SetBkMode(TRANSPARENT);
	auto text = [&](CFont& font, COLORREF color, const CString& s, CRect r)
	{
		if (s.IsEmpty()) return;
		r.OffsetRect(0, -m_nScroll);
		CRect hit;
		if (!hit.IntersectRect(&r, &rc)) return;
		CFont* pOld = dc.SelectObject(&font);
		dc.SetTextColor(color);
		dc.DrawText(s, &r, DT_WORDBREAK | DT_NOPREFIX | DT_EXPANDTABS);
		dc.SelectObject(pOld);
	};
	text(m_fontTitle, m_palette.text, m_strTitle, m_rcTitle);
	text(m_font, m_palette.secondary, m_strInfo, m_rcInfo);
	const HWND hFocus = ::GetFocus();
	for (const auto& r : m_rows)
	{
		if (!r->box.IsRectEmpty())
		{
			CRect b(r->box);
			b.OffsetRect(0, -m_nScroll);
			const bool bFocus = r->grid ? r->grid->m_hWnd == hFocus || ::IsChild(r->grid->m_hWnd, hFocus) : r->controls[0]->m_hWnd == hFocus;
			DialogTheme::FillRound(dc, b, r->grid ? 1 : Px(6), m_palette.field, bFocus ? m_palette.accent : r->errorText.IsEmpty() ? m_palette.border : m_palette.error);
		}
		text(m_fontSmall, m_palette.error, r->errorText, r->error);
		text(m_fontSmall, m_palette.secondary, r->helpText, r->help);
	}
	paint.BitBlt(0, 0, rc.Width(), rc.Height(), &dc, 0, 0, SRCCOPY);
	dc.SelectObject(pOldBmp);
}
