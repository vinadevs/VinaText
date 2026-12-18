/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "ResourceText.h"
#include "resource.h"
#include "ThemeManagerDlg.h"
#include "AppSettings.h"
#include "SyntaxEngine.h"
#include "Messages.h"
#include "Log.h"
#include "AppUtil.h"
#include <algorithm>

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

using AppTheme::Role;
using AppTheme::Mix;

namespace
{
	CString W(const std::string& s) { return Syntax::FromUtf8(s); }
	std::string U(const CString& s) { return Syntax::ToUtf8(s); }

	// "#RRGGBB", "RRGGBB", "#RGB" or "r, g, b"
	bool ParseColorText(CString text, COLORREF& out)
	{
		text.Trim();
		if (text.IsEmpty()) return false;
		if (text.Find(_T(',')) >= 0)
		{
			int v[3], n = 0;
			CString t = text;
			t.Replace(_T("rgb"), _T("")); t.Replace(_T("RGB"), _T("")); t.Remove(_T('(')); t.Remove(_T(')'));
			int pos = 0;
			for (CString part = t.Tokenize(_T(","), pos); !part.IsEmpty() && n < 4; part = t.Tokenize(_T(","), pos))
			{
				part.Trim();
				if (part.IsEmpty() || part.SpanIncluding(_T("0123456789")) != part || part.GetLength() > 3) return false;
				if (n == 3) return false;
				v[n++] = _ttoi(part);
			}
			if (n != 3 || v[0] > 255 || v[1] > 255 || v[2] > 255) return false;
			out = RGB(v[0], v[1], v[2]);
			return true;
		}
		if (text[0] != _T('#')) text = _T("#") + text;
		if (text.GetLength() == 4) // #RGB
		{
			CString t = _T("#");
			for (int i = 1; i < 4; ++i) { t += text[i]; t += text[i]; }
			text = t;
		}
		return AppTheme::ParseHexColor(U(text.MakeUpper()), out);
	}

	CString TypeText(const AppTheme::Definition& d)
	{
		CString s = d.highContrast ? Loc::T("theme.high_contrast", L"High contrast") : d.dark ? Loc::T("theme.dark", L"Dark") : Loc::T("theme.light", L"Light");
		return d.builtIn ? Loc::F("theme.type_built_in", L"{1}, built-in", s) : Loc::F("theme.type_mine", L"{1}, mine", s);
	}
}

BEGIN_MESSAGE_MAP(CThemeManagerDlg, CDlgBase)
	ON_WM_DRAWITEM()
	ON_NOTIFY(LVN_ITEMCHANGED, IDC_THEME_LIST, &CThemeManagerDlg::OnThemeSelChanged)
	ON_NOTIFY(LVN_ITEMCHANGED, IDC_THEME_COLORS, &CThemeManagerDlg::OnColorSelChanged)
	ON_NOTIFY(NM_DBLCLK, IDC_THEME_COLORS, &CThemeManagerDlg::OnColorDblClk)
	ON_EN_CHANGE(IDC_THEME_SEARCH, &CThemeManagerDlg::OnSearchChanged)
	ON_EN_CHANGE(IDC_THEME_NAME, &CThemeManagerDlg::OnNameChanged)
	ON_BN_CLICKED(IDC_THEME_SET, &CThemeManagerDlg::OnSet)
	ON_BN_CLICKED(IDC_THEME_PICK, &CThemeManagerDlg::OnPick)
	ON_BN_CLICKED(IDC_THEME_RESET, &CThemeManagerDlg::OnReset)
	ON_BN_CLICKED(IDC_THEME_DUPLICATE, &CThemeManagerDlg::OnDuplicate)
	ON_BN_CLICKED(IDC_THEME_DELETE, &CThemeManagerDlg::OnDelete)
	ON_BN_CLICKED(IDC_THEME_IMPORT, &CThemeManagerDlg::OnImport)
	ON_BN_CLICKED(IDC_THEME_EXPORT, &CThemeManagerDlg::OnExport)
	ON_BN_CLICKED(IDC_THEME_LIVE, &CThemeManagerDlg::OnLive)
	ON_BN_CLICKED(IDC_THEME_USE, &CThemeManagerDlg::OnUse)
	ON_BN_CLICKED(IDC_THEME_SAVE, &CThemeManagerDlg::OnSave)
END_MESSAGE_MAP()

CThemeManagerDlg::CThemeManagerDlg(CWnd* pParent) : CDlgBase(IDD, pParent)
{
}

BOOL CThemeManagerDlg::OnInitDialog()
{
	CDlgBase::OnInitDialog();
	m_Themes.SubclassDlgItem(IDC_THEME_LIST, this);
	m_Colors.SubclassDlgItem(IDC_THEME_COLORS, this);
	m_Themes.SetExtendedStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
	m_Colors.SetExtendedStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
	m_Themes.InsertColumn(0, Loc::T("theme.theme", L"Theme"), LVCFMT_LEFT, Scale(130));
	m_Themes.InsertColumn(1, Loc::T("common.type", L"Type"), LVCFMT_LEFT, Scale(100));
	m_Colors.InsertColumn(0, Loc::T("theme.color", L"Color"), LVCFMT_LEFT, Scale(190));
	m_Colors.InsertColumn(1, Loc::T("theme.group", L"Group"), LVCFMT_LEFT, Scale(110));
	m_Colors.InsertColumn(2, Loc::T("common.value", L"Value"), LVCFMT_LEFT, Scale(150));
	SendDlgItemMessage(IDC_THEME_SEARCH, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(Loc::T("theme.search_colors_name_group_or_value", L"Search colors (name, group or #value)")));
	SendDlgItemMessage(IDC_THEME_HEX, EM_SETLIMITTEXT, 20);

	EnableResize({
		{ IDC_THEME_LIST, 0, 0, 0, 100 },
		{ IDC_THEME_DUPLICATE, 0, 100, 0, 0 }, { IDC_THEME_DELETE, 0, 100, 0, 0 },
		{ IDC_THEME_IMPORT, 0, 100, 0, 0 }, { IDC_THEME_EXPORT, 0, 100, 0, 0 },
		{ IDC_THEME_PREVIEW, 0, 0, 100, 0 }, { IDC_THEME_NAME, 0, 0, 100, 0 }, { IDC_THEME_SEARCH, 0, 0, 100, 0 },
		{ IDC_THEME_COLORS, 0, 0, 100, 100 },
		{ IDC_THEME_HEX_LABEL, 0, 100, 0, 0 }, { IDC_THEME_HEX, 0, 100, 0, 0 }, { IDC_THEME_SET, 0, 100, 0, 0 },
		{ IDC_THEME_PICK, 0, 100, 0, 0 }, { IDC_THEME_RESET, 0, 100, 0, 0 }, { IDC_THEME_NOTE, 0, 100, 100, 0 },
		{ IDC_THEME_LIVE, 0, 100, 0, 0 }, { IDC_THEME_USE, 100, 100, 0, 0 }, { IDC_THEME_SAVE, 100, 100, 0, 0 },
		{ IDCANCEL, 100, 100, 0, 0 } }, _T("ThemeManager"));
	SetFillColumn(IDC_THEME_LIST, 0);
	SetFillColumn(IDC_THEME_COLORS, 0);

	FillThemes(ThemeMgr.ActiveId());
	GotoDlgCtrl(&m_Themes);
	return FALSE;
}

// the list of themes ------------------------------------------------------------------------------------------------

void CThemeManagerDlg::FillThemes(const std::string& select)
{
	m_bFilling = true;
	m_Themes.SetRedraw(FALSE);
	m_Themes.DeleteAllItems();
	m_ThemeIds.clear();
	int selectRow = 0;
	for (const AppTheme::Definition* d : ThemeMgr.Themes())
	{
		const int row = m_Themes.InsertItem(static_cast<int>(m_ThemeIds.size()), W(d->name));
		m_Themes.SetItemText(row, 1, TypeText(*d));
		if (d->id == select) selectRow = row;
		m_ThemeIds.push_back(d->id);
	}
	m_Themes.SetRedraw(TRUE);
	m_bFilling = false;
	FitFillColumns();
	m_Edit = AppTheme::Definition(); // the selection below loads it again
	m_bDirty = false;
	if (!m_ThemeIds.empty())
	{
		m_Themes.SetItemState(selectRow, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
		m_Themes.EnsureVisible(selectRow, FALSE);
		Select(m_ThemeIds[selectRow]);
	}
}

void CThemeManagerDlg::OnThemeSelChanged(NMHDR* pNMHDR, LRESULT* pResult)
{
	*pResult = 0;
	const NMLISTVIEW* p = reinterpret_cast<NMLISTVIEW*>(pNMHDR);
	if (m_bFilling || !(p->uChanged & LVIF_STATE) || !(p->uNewState & LVIS_SELECTED)) return;
	if (p->iItem < 0 || p->iItem >= static_cast<int>(m_ThemeIds.size())) return;
	if (!Select(m_ThemeIds[p->iItem]))
	{
		// the user chose Cancel: the theme with the changes stays selected
		m_bFilling = true;
		for (int i = 0; i < static_cast<int>(m_ThemeIds.size()); ++i)
			m_Themes.SetItemState(i, m_ThemeIds[i] == m_Edit.id ? LVIS_SELECTED | LVIS_FOCUSED : 0, LVIS_SELECTED | LVIS_FOCUSED);
		m_bFilling = false;
	}
}

bool CThemeManagerDlg::Select(const std::string& id)
{
	if (id == m_Edit.id) return true;
	if (m_bDirty && !AskSave()) return false;
	const AppTheme::Definition* d = ThemeMgr.Find(id);
	if (!d) return false;
	m_Edit = *d;
	m_bDirty = false;
	ColorChanged();
	m_bDirty = false;
	m_bFilling = true;
	SetDlgItemText(IDC_THEME_NAME, W(m_Edit.name));
	m_bFilling = false;
	FillColors();
	UpdateControls();
	return true;
}

bool CThemeManagerDlg::AskSave()
{
	const int answer = Msg::Show("Theme.Unsaved", { { L"name", std::wstring(W(m_Edit.name)) } });
	if (answer == IDCANCEL) return false;
	if (answer == IDYES) return Save();
	m_bDirty = false; // discard
	return true;
}

bool CThemeManagerDlg::Save()
{
	if (!Editable()) return true;
	CString name;
	GetDlgItemText(IDC_THEME_NAME, name);
	name.Trim();
	if (name.IsEmpty())
	{
		Msg::Show("Theme.Failed", { { L"action", Loc::T("theme.saving_the_theme", L"Saving the theme") }, { L"reason", Loc::T("theme.the_theme_needs_a_name", L"The theme needs a name.") } });
		GotoDlgCtrl(GetDlgItem(IDC_THEME_NAME));
		return false;
	}
	m_Edit.name = U(name);
	std::wstring error;
	if (!ThemeMgr.SaveUserTheme(m_Edit, error))
	{
		Msg::Show("Theme.Failed", { { L"action", Loc::T("theme.saving_the_theme", L"Saving the theme") }, { L"reason", error } });
		return false;
	}
	Log::Writef(Log::Level::Info, Log::Component::Settings, _T("The theme \"%s\" was saved."), W(m_Edit.name).GetString());
	m_bDirty = false;
	// the theme in use takes the saved colors
	ThemeMgr.Apply(AppTheme::ChoiceFromSettings());
	return true;
}

// the colors --------------------------------------------------------------------------------------------------------

void CThemeManagerDlg::FillColors()
{
	CString filter;
	GetDlgItemText(IDC_THEME_SEARCH, filter);
	filter.Trim();
	filter.MakeLower();
	const int keep = SelectedRole();
	m_bFilling = true;
	m_Colors.SetRedraw(FALSE);
	m_Colors.DeleteAllItems();
	m_ColorRoles.clear();
	for (const AppTheme::RoleInfo& r : AppTheme::Roles())
	{
		const CString hex = W(AppTheme::HexColor(m_bResolved ? m_Palette2[r.role] : 0));
		CString haystack = CString(r.name) + _T(" ") + r.group + _T(" ") + W(r.key) + _T(" ") + hex + _T(" ") + r.description
			+ _T(" ") + AppTheme::RoleName(r.role) + _T(" ") + AppTheme::RoleGroup(r.role) + _T(" ") + AppTheme::RoleDescription(r.role);
		haystack.MakeLower();
		if (!filter.IsEmpty() && haystack.Find(filter) < 0) continue;
		const int row = m_Colors.InsertItem(static_cast<int>(m_ColorRoles.size()), AppTheme::RoleName(r.role));
		m_Colors.SetItemText(row, 1, AppTheme::RoleGroup(r.role));
		m_ColorRoles.push_back(static_cast<int>(r.role));
		if (static_cast<int>(r.role) == keep) m_Colors.SetItemState(row, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
	}
	m_Colors.SetRedraw(TRUE);
	m_bFilling = false;
	UpdateValues();
	FitFillColumns();
}

void CThemeManagerDlg::UpdateValues()
{
	for (int row = 0; row < static_cast<int>(m_ColorRoles.size()); ++row)
	{
		const AppTheme::RoleInfo& r = AppTheme::Roles()[m_ColorRoles[row]];
		CString text = _T("      ") + W(AppTheme::HexColor(m_bResolved ? m_Palette2[r.role] : 0)); // room for the swatch
		if (!m_Edit.colors.count(r.key)) text += Loc::T("theme.automatic", L"  (automatic)");
		if (m_Colors.GetItemText(row, 2) != text) m_Colors.SetItemText(row, 2, text);
	}
	const int role = SelectedRole();
	m_bFilling = true;
	SetDlgItemText(IDC_THEME_HEX, role >= 0 && m_bResolved ? W(AppTheme::HexColor(m_Palette2.colors[role])) : CString());
	m_bFilling = false;
}

int CThemeManagerDlg::SelectedRole() const
{
	const int row = m_Colors.GetSafeHwnd() ? m_Colors.GetNextItem(-1, LVNI_SELECTED) : -1;
	return row >= 0 && row < static_cast<int>(m_ColorRoles.size()) ? m_ColorRoles[row] : -1;
}

void CThemeManagerDlg::OnColorSelChanged(NMHDR* pNMHDR, LRESULT* pResult)
{
	*pResult = 0;
	const NMLISTVIEW* p = reinterpret_cast<NMLISTVIEW*>(pNMHDR);
	if (m_bFilling || !(p->uChanged & LVIF_STATE)) return;
	UpdateValues();
	UpdateControls();
}

void CThemeManagerDlg::OnColorDblClk(NMHDR* /*pNMHDR*/, LRESULT* pResult)
{
	*pResult = 0;
	if (SelectedRole() >= 0) OnPick();
}

void CThemeManagerDlg::OnSearchChanged()
{
	if (!m_bFilling) FillColors();
}

void CThemeManagerDlg::OnNameChanged()
{
	if (m_bFilling || !Editable()) return;
	CString name;
	GetDlgItemText(IDC_THEME_NAME, name);
	name.Trim();
	if (U(name) == m_Edit.name) return;
	m_Edit.name = U(name);
	m_bDirty = true;
	GetDlgItem(IDC_THEME_PREVIEW)->Invalidate(FALSE);
	UpdateControls();
}

void CThemeManagerDlg::SetRoleColor(int role, COLORREF color)
{
	if (!Editable()) { Msg::Show("Theme.BuiltIn"); return; }
	m_Edit.colors[AppTheme::Roles()[role].key] = color;
	m_bDirty = true;
	ColorChanged();
}

void CThemeManagerDlg::OnSet()
{
	const int role = SelectedRole();
	if (role < 0) return;
	CString text;
	GetDlgItemText(IDC_THEME_HEX, text);
	COLORREF color = 0;
	if (!ParseColorText(text, color))
	{
		Msg::Show("Theme.Color.Invalid", { { L"value", std::wstring(text.Left(40)) } });
		GotoDlgCtrl(GetDlgItem(IDC_THEME_HEX));
		return;
	}
	SetRoleColor(role, color);
}

void CThemeManagerDlg::OnPick()
{
	const int role = SelectedRole();
	if (role < 0) return;
	if (!Editable()) { Msg::Show("Theme.BuiltIn"); return; }
	CColorDialog dlg(m_bResolved ? m_Palette2.colors[role] : 0, CC_FULLOPEN | CC_RGBINIT | CC_ANYCOLOR, this);
	if (dlg.DoModal() == IDOK) SetRoleColor(role, dlg.GetColor());
}

void CThemeManagerDlg::OnReset()
{
	const int role = SelectedRole();
	if (role < 0 || !Editable()) return;
	if (m_Edit.colors.erase(AppTheme::Roles()[role].key) == 0) return;
	m_bDirty = true;
	ColorChanged();
}

void CThemeManagerDlg::ColorChanged()
{
	std::wstring error;
	m_bResolved = ThemeMgr.ResolveDefinition(m_Edit, m_Palette2, error);
	m_strResolveError = error.c_str();
	UpdateValues();
	UpdateControls();
	if (CWnd* pPreview = GetDlgItem(IDC_THEME_PREVIEW)) pPreview->Invalidate(FALSE);
	ShowLive();
}

CString CThemeManagerDlg::ContrastNote() const
{
	if (!m_bResolved) return m_strResolveError;
	CString list;
	int count = 0;
	for (const AppTheme::ContrastCheck& c : AppTheme::ContrastChecks())
	{
		const double ratio = AppTheme::ContrastRatio(m_Palette2[c.text], m_Palette2[c.back]);
		if (ratio >= c.minimum) continue;
		if (++count <= 2)
		{
			CString one;
			one = Loc::F("theme.contrast_item", L"{1} on {2} {3}:1 (needs {4}:1)", AppTheme::RoleName(c.text), AppTheme::RoleName(c.back), Loc::Decimal(ratio, 1), Loc::Decimal(c.minimum, 1));
			list += (list.IsEmpty() ? _T("") : _T("; ")) + one;
		}
	}
	if (count == 0) return Loc::T("theme.all_text_colors_are_easy_to_read_on_their", L"All text colors are easy to read on their backgrounds.");
	CString note;
	note = count > 2 ? Loc::F("theme.hard_to_read_more", L"Hard to read: {1} and {2} more.", list, count - 2) : Loc::F("theme.hard_to_read", L"Hard to read: {1}.", list);
	return note;
}

void CThemeManagerDlg::UpdateControls()
{
	const bool editable = Editable();
	const int role = SelectedRole();
	static_cast<CEdit*>(GetDlgItem(IDC_THEME_NAME))->SetReadOnly(!editable);
	static_cast<CEdit*>(GetDlgItem(IDC_THEME_HEX))->SetReadOnly(!editable);
	GetDlgItem(IDC_THEME_SET)->EnableWindow(editable && role >= 0);
	GetDlgItem(IDC_THEME_PICK)->EnableWindow(editable && role >= 0);
	GetDlgItem(IDC_THEME_RESET)->EnableWindow(editable && role >= 0 && m_Edit.colors.count(AppTheme::Roles()[role].key) > 0);
	GetDlgItem(IDC_THEME_DELETE)->EnableWindow(editable);
	GetDlgItem(IDC_THEME_SAVE)->EnableWindow(editable && m_bDirty);
	GetDlgItem(IDC_THEME_USE)->EnableWindow(m_bResolved);
	GetDlgItem(IDC_THEME_EXPORT)->EnableWindow(!m_Edit.id.empty());
	CString note = m_Edit.builtIn ? Loc::T("theme.built_in_theme_it_cannot_be_changed_choose", L"Built-in theme: it cannot be changed. Choose Duplicate to make your own copy.\n") : _T("");
	note += ContrastNote();
	CString old;
	GetDlgItemText(IDC_THEME_NOTE, old);
	if (old != note) SetDlgItemText(IDC_THEME_NOTE, note);
}

// preview -------------------------------------------------------------------------------------------------------------

void CThemeManagerDlg::OnLive()
{
	ShowLive();
}

void CThemeManagerDlg::ShowLive()
{
	if (!GetSafeHwnd()) return;
	if (IsDlgButtonChecked(IDC_THEME_LIVE) == BST_CHECKED && m_bResolved)
	{
		std::wstring error;
		ThemeMgr.Preview(m_Edit, &error);
	}
	else ThemeMgr.EndPreview();
}

void CThemeManagerDlg::OnDrawItem(int nIDCtl, LPDRAWITEMSTRUCT lpDrawItemStruct)
{
	if (nIDCtl != IDC_THEME_PREVIEW)
	{
		CDlgBase::OnDrawItem(nIDCtl, lpDrawItemStruct);
		return;
	}
	CDC* pDC = CDC::FromHandle(lpDrawItemStruct->hDC);
	const CRect rc = lpDrawItemStruct->rcItem;
	CDC mem;
	mem.CreateCompatibleDC(pDC);
	CBitmap bmp;
	bmp.CreateCompatibleBitmap(pDC, rc.Width(), rc.Height());
	CBitmap* pOld = mem.SelectObject(&bmp);
	if (m_bResolved) DrawPreview(mem, CRect(0, 0, rc.Width(), rc.Height()), m_Palette2, W(m_Edit.name));
	else
	{
		mem.FillSolidRect(0, 0, rc.Width(), rc.Height(), m_Palette.back);
		mem.SetTextColor(m_Palette.error);
		mem.SetBkMode(TRANSPARENT);
		CRect r(8, 8, rc.Width() - 8, rc.Height() - 8);
		mem.DrawText(m_strResolveError, r, DT_WORDBREAK | ResourceText::WrapFlag(m_strResolveError));
	}
	pDC->BitBlt(rc.left, rc.top, rc.Width(), rc.Height(), &mem, 0, 0, SRCCOPY);
	mem.SelectObject(pOld);
}

void CThemeManagerDlg::DrawPreview(CDC& dc, const CRect& rc, const AppTheme::Palette& p, const CString& strName)
{
	const int H = rc.Height();
	const int unit = (std::max)(10, H / 13);           // one line of the preview
	CFont font, bold;
	font.CreateFont(-(unit * 7 / 10), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, _T("Segoe UI"));
	bold.CreateFont(-(unit * 7 / 10), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, _T("Segoe UI"));
	CFont* pOldFont = dc.SelectObject(&font);
	dc.SetBkMode(TRANSPARENT);
	auto text = [&](int x, int y, int h, COLORREF c, LPCTSTR s, CFont* f = nullptr)
	{
		if (f) dc.SelectObject(f);
		dc.SetTextColor(c);
		CRect r(x, y, rc.right - 2, y + h);
		dc.DrawText(s, -1, r, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
		if (f) dc.SelectObject(&font);
		return dc.GetTextExtent(s).cx;
	};

	dc.FillSolidRect(rc, p[Role::FrameBackground]);
	int y = rc.top;
	// title bar
	dc.FillSolidRect(rc.left, y, rc.Width(), unit, p[Role::TitleBackground]);
	text(rc.left + unit / 2, y, unit, p[Role::TitleForeground], Loc::F("theme.vinatext", L"VinaText  \x2014  {1}", strName));
	y += unit;
	// menu bar with an open menu
	dc.FillSolidRect(rc.left, y, rc.Width(), unit, p[Role::MenuBarBackground]);
	int x = rc.left + unit / 2;
	const TCHAR* menus[] = { Loc::T("common.file", L"File"), _T("Edit"), Loc::T("theme.view", L"View"), Loc::T("theme.help", L"Help") };
	int editX = 0, editW = 0;
	for (int i = 0; i < 4; ++i)
	{
		const int w = dc.GetTextExtent(menus[i]).cx + unit;
		if (i == 1) { dc.FillSolidRect(x - unit / 4, y + 1, w - unit / 2, unit - 2, p[Role::MenuHoverBackground]); editX = x - unit / 4; editW = w; }
		text(x, y, unit, i == 1 ? p[Role::MenuHoverForeground] : p[Role::MenuForeground], menus[i]);
		x += w;
	}
	const int menuY = y + unit;
	y += unit;
	// toolbar
	dc.FillSolidRect(rc.left, y, rc.Width(), unit, p[Role::ToolbarBackground]);
	for (int i = 0; i < 7; ++i)
	{
		const int bx = rc.left + unit / 2 + i * unit;
		if (i == 3) dc.FillSolidRect(bx - 2, y + 2, unit - 2, unit - 4, p[Role::ToolbarChecked]);
		if (i == 5) { dc.FillSolidRect(bx + unit / 3, y + unit / 4, 1, unit / 2, p[Role::ToolbarSeparator]); continue; }
		dc.FillSolidRect(bx + 2, y + unit / 3, unit / 2 - 2, unit / 3, i == 6 ? p[Role::ForegroundDisabled] : p[Role::ForegroundSecondary]);
	}
	y += unit;
	const int statusY = rc.bottom - unit;
	// panel on the left
	const int panelW = rc.Width() * 30 / 100;
	dc.FillSolidRect(rc.left, y, panelW, statusY - y, p[Role::PanelBackground]);
	dc.FillSolidRect(rc.left, y, panelW, unit, p[Role::PanelHeaderActiveBackground]);
	text(rc.left + unit / 3, y, unit, p[Role::PanelHeaderActiveForeground], _T("Explorer"));
	const TCHAR* files[] = { _T("src"), _T("main.cpp"), _T("theme.json"), _T("README.md") };
	for (int i = 0; i < 4 && y + unit * (i + 2) <= statusY; ++i)
	{
		const int ry = y + unit * (i + 1);
		if (i == 1) dc.FillSolidRect(rc.left, ry, panelW, unit, p[Role::PanelSelection]);
		text(rc.left + unit / 2 + (i ? unit / 2 : 0), ry, unit, i == 1 ? p[Role::PanelSelectionForeground] : p[Role::PanelForeground], files[i]);
	}
	dc.FillSolidRect(rc.left + panelW, y, 1, statusY - y, p[Role::PanelBorder]);
	// document tabs
	const int ex = rc.left + panelW + 1;
	dc.FillSolidRect(ex, y, rc.right - ex, unit, p[Role::TabBarBackground]);
	const int tabW = (rc.right - ex) / 3;
	dc.FillSolidRect(ex, y, tabW, unit, p[Role::TabActiveBackground]);
	dc.FillSolidRect(ex, y, tabW, 2, p[Role::TabIndicator]);
	text(ex + unit / 2, y, unit, p[Role::TabActiveForeground], _T("main.cpp"), &bold);
	dc.FillSolidRect(ex + tabW, y, tabW, unit, p[Role::TabInactiveBackground]);
	text(ex + tabW + unit / 2, y, unit, p[Role::TabInactiveForeground], _T("theme.json"));
	dc.FillSolidRect(ex + tabW + tabW - unit / 2, y + unit / 2 - 2, 4, 4, p[Role::TabModified]);
	y += unit;
	// editor
	dc.FillSolidRect(ex, y, rc.right - ex, statusY - y, p[Role::Background]);
	struct Part { const TCHAR* s; Role r; };
	const std::vector<std::vector<Part>> lines = {
		{ { _T("// the colors of the theme"), Role::ForegroundSecondary } },
		{ { _T("int "), Role::Accent }, { _T("main()"), Role::Foreground } },
		{ { _T("{"), Role::Foreground } },
		{ { _T("    return "), Role::Accent }, { _T("\"ok\""), Role::Success }, { _T(";"), Role::Foreground } },
		{ { _T("}"), Role::Foreground } } };
	for (size_t i = 0; i < lines.size() && y + unit * static_cast<int>(i + 1) <= statusY; ++i)
	{
		const int ly = y + unit * static_cast<int>(i);
		if (i == 1) dc.FillSolidRect(ex + unit / 2 + dc.GetTextExtent(_T("int ")).cx, ly + 1, dc.GetTextExtent(_T("main")).cx, unit - 2, p[Role::SelectionBackground]);
		int lx = ex + unit / 2;
		for (const Part& part : lines[i]) lx += text(lx, ly, unit, p[part.r], part.s);
	}
	// the open menu over the editor
	const int menuW = unit * 7, menuH = unit * 3 + 4;
	const CRect menu(editX, menuY, editX + (std::max)(menuW, editW), menuY + menuH);
	dc.FillSolidRect(menu, p[Role::MenuBackground]);
	dc.Draw3dRect(menu, p[Role::MenuBorder], p[Role::MenuBorder]);
	dc.FillSolidRect(menu.left + 2, menu.top + 2 + unit, menu.Width() - 4, unit, p[Role::MenuHoverBackground]);
	text(menu.left + unit / 2, menu.top + 2, unit, p[Role::MenuForeground], Loc::T("theme.undo", L"Undo"));
	text(menu.left + unit / 2, menu.top + 2 + unit, unit, p[Role::MenuHoverForeground], Loc::T("common.copy", L"Copy"));
	text(menu.left + unit / 2, menu.top + 2 + unit * 2, unit, p[Role::MenuDisabledForeground], Loc::T("theme.paste", L"Paste"));
	// status bar
	dc.FillSolidRect(rc.left, statusY, rc.Width(), unit, p[Role::StatusBackground]);
	text(rc.left + unit / 2, statusY, unit, p[Role::StatusForeground], _T("Ln 2, Col 5    UTF-8    C++"));
	// a default button
	const CRect button(rc.right - unit * 4, statusY - unit - unit / 3, rc.right - unit / 2, statusY - unit / 3);
	dc.FillSolidRect(button, p[Role::ButtonPrimaryBackground]);
	CRect br = button;
	dc.SetTextColor(p[Role::ButtonPrimaryForeground]);
	dc.DrawText(Loc::T("common.ok", L"OK"), br, DT_SINGLELINE | DT_VCENTER | DT_CENTER | DT_NOPREFIX);
	dc.SelectObject(pOldFont);
}

// the swatch in the value column
BOOL CThemeManagerDlg::OnNotify(WPARAM wParam, LPARAM lParam, LRESULT* pResult)
{
	NMHDR* hdr = reinterpret_cast<NMHDR*>(lParam);
	if (hdr->hwndFrom == m_Colors.GetSafeHwnd() && hdr->code == NM_CUSTOMDRAW)
	{
		NMLVCUSTOMDRAW* cd = reinterpret_cast<NMLVCUSTOMDRAW*>(lParam);
		switch (cd->nmcd.dwDrawStage)
		{
		case CDDS_PREPAINT: *pResult = CDRF_NOTIFYITEMDRAW; return TRUE;
		case CDDS_ITEMPREPAINT: *pResult = CDRF_NOTIFYSUBITEMDRAW; return TRUE;
		case CDDS_ITEMPREPAINT | CDDS_SUBITEM: *pResult = cd->iSubItem == 2 ? CDRF_NOTIFYPOSTPAINT : CDRF_DODEFAULT; return TRUE;
		case CDDS_ITEMPOSTPAINT | CDDS_SUBITEM:
		{
			const int row = static_cast<int>(cd->nmcd.dwItemSpec);
			if (cd->iSubItem == 2 && row >= 0 && row < static_cast<int>(m_ColorRoles.size()) && m_bResolved)
			{
				CRect r;
				m_Colors.GetSubItemRect(row, 2, LVIR_BOUNDS, r);
				const int size = r.Height() - Scale(6);
				CRect sw(r.left + Scale(6), r.top + (r.Height() - size) / 2, r.left + Scale(6) + size * 3 / 2, r.top + (r.Height() - size) / 2 + size);
				CDC* pDC = CDC::FromHandle(cd->nmcd.hdc);
				pDC->FillSolidRect(sw, m_Palette2.colors[m_ColorRoles[row]]);
				pDC->Draw3dRect(sw, m_Palette.border, m_Palette.border);
			}
			*pResult = CDRF_DODEFAULT;
			return TRUE;
		}
		}
	}
	return CDlgBase::OnNotify(wParam, lParam, pResult);
}

// theme files ---------------------------------------------------------------------------------------------------------

void CThemeManagerDlg::OnDuplicate()
{
	if (m_Edit.id.empty()) return;
	if (m_bDirty && !AskSave()) return;
	AppTheme::Definition copy = m_Edit;
	copy.builtIn = false;
	copy.path.clear();
	copy.author.clear();
	copy.version = "1.0";
	copy.name = m_Edit.name + " Copy";
	copy.id = ThemeMgr.UniqueId(copy.name);
	if (m_Edit.highContrast && m_Edit.id == "windows-system") copy.highContrast = false; // a copy of the system colors is a normal theme
	std::wstring error;
	if (!ThemeMgr.SaveUserTheme(copy, error))
	{
		Msg::Show("Theme.Failed", { { L"action", Loc::T("theme.duplicating_the_theme", L"Duplicating the theme") }, { L"reason", error } });
		return;
	}
	FillThemes(copy.id);
	GotoDlgCtrl(GetDlgItem(IDC_THEME_NAME));
	static_cast<CEdit*>(GetDlgItem(IDC_THEME_NAME))->SetSel(0, -1);
}

void CThemeManagerDlg::OnDelete()
{
	if (!Editable()) return;
	if (Msg::Show("Theme.Delete.Confirm", { { L"name", std::wstring(W(m_Edit.name)) } }) != IDYES) return;
	const std::string id = m_Edit.id;
	ThemeMgr.EndPreview();
	std::wstring error;
	if (!ThemeMgr.DeleteUserTheme(id, error))
	{
		Msg::Show("Theme.Failed", { { L"action", Loc::T("theme.deleting_the_theme", L"Deleting the theme") }, { L"reason", error } });
		return;
	}
	// a mode that used the deleted theme goes back to the default theme of that mode
	bool settings = false;
	if (U(AppSettingMgr.m_strLightTheme) == id) { AppSettingMgr.m_strLightTheme = _T("vinatext-light"); settings = true; }
	if (U(AppSettingMgr.m_strDarkTheme) == id) { AppSettingMgr.m_strDarkTheme = _T("vinatext-dark"); settings = true; }
	if (settings)
	{
		DWORD dwError = 0;
		AppSettingMgr.SaveValues(AppSettingMgr.GetValues(), dwError);
		m_bSettingsChanged = true;
	}
	m_bDirty = false;
	m_Edit = AppTheme::Definition();
	ThemeMgr.Apply(AppTheme::ChoiceFromSettings());
	FillThemes(ThemeMgr.ActiveId());
	ShowLive();
}

void CThemeManagerDlg::OnImport()
{
	if (m_bDirty && !AskSave()) return;
	CFileDialog dlg(TRUE, _T("json"), nullptr, OFN_FILEMUSTEXIST | OFN_HIDEREADONLY, Loc::T("theme.vinatext_themes_json_json_all_files", L"VinaText themes (*.json)|*.json|All files (*.*)|*.*||"), this);
	if (dlg.DoModal() != IDOK) return;
	std::string id;
	std::wstring error;
	if (!ThemeMgr.ImportTheme(dlg.GetPathName(), id, error))
	{
		Msg::Show("Theme.Failed", { { L"action", Loc::T("theme.importing_the_theme", L"Importing the theme") }, { L"reason", std::wstring(dlg.GetPathName()) + L"\n\n" + error } });
		return;
	}
	const AppTheme::Definition* d = ThemeMgr.Find(id);
	Msg::Show("Theme.Imported", { { L"name", std::wstring(W(d ? d->name : id)) }, { L"notes", L"" } });
	Log::Writef(Log::Level::Info, Log::Component::Settings, _T("The theme \"%s\" was imported from %s."), W(id).GetString(), dlg.GetPathName().GetString());
	FillThemes(id);
}

void CThemeManagerDlg::OnExport()
{
	if (m_Edit.id.empty()) return;
	if (m_bDirty && !AskSave()) return;
	CFileDialog dlg(FALSE, _T("json"), W(m_Edit.id) + _T(".json"), OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY, Loc::T("theme.vinatext_themes_json_json", L"VinaText themes (*.json)|*.json||"), this);
	if (dlg.DoModal() != IDOK) return;
	std::wstring error;
	if (!ThemeMgr.ExportTheme(m_Edit.id, dlg.GetPathName(), error))
	{
		Msg::Show("Theme.Failed", { { L"action", Loc::T("theme.exporting_the_theme", L"Exporting the theme") }, { L"reason", error } });
		return;
	}
	Msg::Show("Theme.Exported", { { L"file", std::wstring(dlg.GetPathName()) } });
}

// use, save, close ---------------------------------------------------------------------------------------------------

void CThemeManagerDlg::OnUse()
{
	if (m_bDirty && !AskSave()) return;
	if (m_Edit.id.empty()) return;
	const CString id = W(m_Edit.id);
	if (m_Edit.dark)
	{
		AppSettingMgr.m_strDarkTheme = id;
		if (AppSettingMgr.m_nThemeMode == 0) AppSettingMgr.m_nThemeMode = 1;
	}
	else
	{
		AppSettingMgr.m_strLightTheme = id;
		if (AppSettingMgr.m_nThemeMode == 1) AppSettingMgr.m_nThemeMode = 0;
	}
	DWORD dwError = 0;
	if (!AppSettingMgr.SaveValues(AppSettingMgr.GetValues(), dwError))
	{
		Msg::Show("Settings.Save.Failed", { { L"reason", Msg::SystemErrorText(dwError) } });
		return;
	}
	m_bSettingsChanged = true;
	std::wstring error;
	ThemeMgr.Apply(AppTheme::ChoiceFromSettings(), &error);
	if (!error.empty()) Msg::Show("Theme.Fallback", { { L"reason", error } });
	CString note;
	if (AppSettingMgr.m_nThemeMode == 2)
		note = Loc::F("theme.is_used_when_windows_is_in_mode", L"\"{1}\" is used when Windows is in {2} mode.", id.GetString(), m_Edit.dark ? _T("dark") : _T("light"));
	if (!note.IsEmpty()) SetDlgItemText(IDC_THEME_NOTE, note);
	Log::Writef(Log::Level::Info, Log::Component::Settings, _T("The theme \"%s\" is used in %s mode."), id.GetString(), m_Edit.dark ? _T("dark") : _T("light"));
}

void CThemeManagerDlg::OnSave()
{
	if (m_bDirty && Save())
	{
		const std::string id = m_Edit.id;
		FillThemes(id);
	}
	UpdateControls();
}

void CThemeManagerDlg::OnOK()
{
	// Enter: in the value box it sets the color; it never closes the window
	CWnd* pFocus = GetFocus();
	if (pFocus && pFocus->GetDlgCtrlID() == IDC_THEME_HEX) OnSet();
}

void CThemeManagerDlg::OnCancel()
{
	if (m_bDirty && !AskSave()) return;
	ThemeMgr.EndPreview();
	CDlgBase::OnCancel();
}
