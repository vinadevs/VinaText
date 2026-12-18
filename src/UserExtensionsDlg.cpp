/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "resource.h"
#include "UserExtensionsDlg.h"
#include "Messages.h"

using UserExtensions::Extension;

namespace
{
	const UINT DETAIL_IDS[] = { IDC_EXT_NAME_LABEL, IDC_EXT_NAME, IDC_EXT_COMMAND_LABEL, IDC_EXT_COMMAND, IDC_EXT_BROWSE,
		IDC_EXT_VARIABLES, IDC_EXT_FOLDER_LABEL, IDC_EXT_FOLDER, IDC_EXT_KEEP_CONSOLE, IDC_EXT_SAVE_FIRST,
		IDC_EXT_PREVIEW_LABEL, IDC_EXT_PREVIEW, IDC_EXT_TEST };

	// the program of a command line: "C:\a b\x.exe" -a  ->  "C:\a b\x.exe"   (its length in the command)
	int ProgramLength(const CString& command)
	{
		const CString s = command;
		if (s.IsEmpty()) return 0;
		if (s[0] == _T('"'))
		{
			const int end = s.Find(_T('"'), 1);
			return end == -1 ? s.GetLength() : end + 1;
		}
		// without quotes, as Windows reads it: the longest start that is a file ("C:\\a b\\x.exe -a"), else the first word
		for (int at = s.GetLength(); at > 0; at = s.Left(at).ReverseFind(_T(' ')))
			if (::PathFileExists(s.Left(at)) && !::PathIsDirectory(s.Left(at))) return at;
		const int space = s.Find(_T(' '));
		return space == -1 ? s.GetLength() : space;
	}
}

BEGIN_MESSAGE_MAP(CUserExtensionsDlg, CDlgBase)
	ON_BN_CLICKED(IDC_EXT_ADD, &CUserExtensionsDlg::OnAdd)
	ON_BN_CLICKED(IDC_EXT_DUPLICATE, &CUserExtensionsDlg::OnDuplicate)
	ON_BN_CLICKED(IDC_EXT_REMOVE, &CUserExtensionsDlg::OnRemove)
	ON_BN_CLICKED(IDC_EXT_UP, &CUserExtensionsDlg::OnMoveUp)
	ON_BN_CLICKED(IDC_EXT_DOWN, &CUserExtensionsDlg::OnMoveDown)
	ON_BN_CLICKED(IDC_EXT_BROWSE, &CUserExtensionsDlg::OnBrowseProgram)
	ON_BN_CLICKED(IDC_EXT_VARIABLES, &CUserExtensionsDlg::OnInsertVariable)
	ON_BN_CLICKED(IDC_EXT_TEST, &CUserExtensionsDlg::OnTestRun)
	ON_BN_CLICKED(IDC_EXT_KEEP_CONSOLE, &CUserExtensionsDlg::OnFieldChanged)
	ON_BN_CLICKED(IDC_EXT_SAVE_FIRST, &CUserExtensionsDlg::OnFieldChanged)
	ON_EN_CHANGE(IDC_EXT_NAME, &CUserExtensionsDlg::OnFieldChanged)
	ON_EN_CHANGE(IDC_EXT_COMMAND, &CUserExtensionsDlg::OnFieldChanged)
	ON_EN_CHANGE(IDC_EXT_FOLDER, &CUserExtensionsDlg::OnFieldChanged)
	ON_CONTROL_RANGE(EN_SETFOCUS, IDC_EXT_COMMAND, IDC_EXT_COMMAND, &CUserExtensionsDlg::OnFieldFocus)
	ON_CONTROL_RANGE(EN_SETFOCUS, IDC_EXT_FOLDER, IDC_EXT_FOLDER, &CUserExtensionsDlg::OnFieldFocus)
	ON_NOTIFY(LVN_ITEMCHANGED, IDC_EXT_LIST, &CUserExtensionsDlg::OnListItemChanged)
	ON_NOTIFY(LVN_GETEMPTYMARKUP, IDC_EXT_LIST, &CUserExtensionsDlg::OnListEmptyMarkup)
	ON_WM_CTLCOLOR()
END_MESSAGE_MAP()

CUserExtensionsDlg::CUserExtensionsDlg(CUserExtension& store, CWnd* pParent)
	: CDlgBase(IDD_USER_EXTENSIONS, pParent), m_Store(store), m_Items(store.Items()), m_nVariableTarget(IDC_EXT_COMMAND)
{
}

void CUserExtensionsDlg::DoDataExchange(CDataExchange* pDX)
{
	CDlgBase::DoDataExchange(pDX);
	DDX_Control(pDX, IDC_EXT_LIST, m_List);
	DDX_Control(pDX, IDC_EXT_FOLDER, m_Folder);
}

BOOL CUserExtensionsDlg::OnInitDialog()
{
	CDlgBase::OnInitDialog();
	m_List.SetExtendedStyle(m_List.GetExtendedStyle() | LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
	m_List.InsertColumn(0, Loc::T("common.name", L"Name"), LVCFMT_LEFT, Scale(170));
	m_List.InsertColumn(1, Loc::T("extensions.command", L"Command"), LVCFMT_LEFT, Scale(300));
	m_Folder.EnableFolderBrowse(Loc::T("extensions.start_in", L"Start in"));
	GetDlgItem(IDC_EXT_FOLDER)->SendMessage(EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(Loc::T("extensions.folder_of_the_active_file", L"Folder of the active file")));
	GetDlgItem(IDC_EXT_COMMAND)->SendMessage(EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(Loc::T("extensions.for_example_python_exe_var_file_path", L"For example: python.exe $(VAR_FILE_PATH)")));
	static_cast<CEdit*>(GetDlgItem(IDC_EXT_NAME))->SetLimitText(80);

	EnableResize({
		{ IDC_EXT_LIST, 0, 0, 100, 100 },
		{ IDC_EXT_ADD, 100, 0, 0, 0 }, { IDC_EXT_DUPLICATE, 100, 0, 0, 0 }, { IDC_EXT_REMOVE, 100, 0, 0, 0 },
		{ IDC_EXT_UP, 100, 0, 0, 0 }, { IDC_EXT_DOWN, 100, 0, 0, 0 },
		{ IDC_EXT_NAME_LABEL, 0, 100, 0, 0 }, { IDC_EXT_NAME, 0, 100, 100, 0 },
		{ IDC_EXT_COMMAND_LABEL, 0, 100, 0, 0 }, { IDC_EXT_COMMAND, 0, 100, 100, 0 },
		{ IDC_EXT_BROWSE, 100, 100, 0, 0 }, { IDC_EXT_VARIABLES, 100, 100, 0, 0 },
		{ IDC_EXT_FOLDER_LABEL, 0, 100, 0, 0 }, { IDC_EXT_FOLDER, 0, 100, 100, 0 },
		{ IDC_EXT_KEEP_CONSOLE, 0, 100, 100, 0 }, { IDC_EXT_SAVE_FIRST, 0, 100, 100, 0 },
		{ IDC_EXT_PREVIEW_LABEL, 0, 100, 0, 0 }, { IDC_EXT_PREVIEW, 0, 100, 100, 0 },
		{ IDC_EXT_TEST, 0, 100, 0, 0 }, { IDOK, 100, 100, 0, 0 }, { IDCANCEL, 100, 100, 0, 0 } }, _T("UserExtensions"));
	SetFillColumn(IDC_EXT_LIST, 1);

	FillList();
	Select(m_Items.empty() ? -1 : 0);
	return TRUE;
}

Extension* CUserExtensionsDlg::Current()
{
	return m_nCurrent >= 0 && m_nCurrent < static_cast<int>(m_Items.size()) ? &m_Items[m_nCurrent] : nullptr;
}

void CUserExtensionsDlg::FillList()
{
	m_bLoading = true;
	m_List.SetRedraw(FALSE);
	m_List.DeleteAllItems();
	for (int i = 0; i < static_cast<int>(m_Items.size()); ++i)
	{
		m_List.InsertItem(i, m_Items[i].name);
		m_List.SetItemText(i, 1, m_Items[i].command);
	}
	m_List.SetRedraw(TRUE);
	m_List.Invalidate();
	m_bLoading = false;
}

void CUserExtensionsDlg::Select(int index)
{
	m_nCurrent = index;
	if (index >= 0)
	{
		m_bLoading = true;
		m_List.SetItemState(index, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
		m_List.EnsureVisible(index, FALSE);
		m_bLoading = false;
	}
	ShowCurrent();
}

void CUserExtensionsDlg::ShowCurrent()
{
	const Extension* ext = Current();
	m_bLoading = true;
	SetDlgItemText(IDC_EXT_NAME, ext ? ext->name : CString());
	SetDlgItemText(IDC_EXT_COMMAND, ext ? ext->command : CString());
	SetDlgItemText(IDC_EXT_FOLDER, ext ? ext->startIn : CString());
	CheckDlgButton(IDC_EXT_KEEP_CONSOLE, ext && ext->keepConsole ? BST_CHECKED : BST_UNCHECKED);
	CheckDlgButton(IDC_EXT_SAVE_FIRST, ext && ext->saveFirst ? BST_CHECKED : BST_UNCHECKED);
	m_bLoading = false;
	for (UINT id : DETAIL_IDS) GetDlgItem(id)->EnableWindow(ext != nullptr);
	UpdatePreview();
	UpdateButtons();
}

void CUserExtensionsDlg::UpdatePreview()
{
	const Extension* ext = Current();
	CString text;
	m_bPreviewHint = !ext || ext->command.IsEmpty();
	if (!ext) text = Loc::T("extensions.choose_or_add_an_extension_to_see_the_command", L"Choose or add an extension to see the command it runs");
	else if (ext->command.IsEmpty()) text = Loc::T("extensions.type_a_command_to_see_it_here_with_its", L"Type a command to see it here, with its variables filled in for the active file");
	else
	{
		CString command, folder;
		const bool complete = UserExtensions::Expand(*ext, command, folder);
		text = command.GetLength() <= 2000 ? command : command.Left(2000) + _T("...");
		if (!complete) text += Loc::T("extensions.open_a_saved_file_to_fill_in_the_variables", L"    (open a saved file to fill in the variables)");
	}
	SetDlgItemText(IDC_EXT_PREVIEW, text);
	GetDlgItem(IDC_EXT_TEST)->EnableWindow(ext && !ext->command.IsEmpty());
}

void CUserExtensionsDlg::UpdateButtons()
{
	const int n = static_cast<int>(m_Items.size());
	GetDlgItem(IDC_EXT_ADD)->EnableWindow(n < static_cast<int>(USER_EXTENSIONS_MAX));
	GetDlgItem(IDC_EXT_DUPLICATE)->EnableWindow(m_nCurrent >= 0 && n < static_cast<int>(USER_EXTENSIONS_MAX));
	GetDlgItem(IDC_EXT_REMOVE)->EnableWindow(m_nCurrent >= 0);
	GetDlgItem(IDC_EXT_UP)->EnableWindow(m_nCurrent > 0);
	GetDlgItem(IDC_EXT_DOWN)->EnableWindow(m_nCurrent >= 0 && m_nCurrent < n - 1);
}

void CUserExtensionsDlg::OnListItemChanged(NMHDR* pNMHDR, LRESULT* pResult)
{
	*pResult = 0;
	auto* p = reinterpret_cast<NMLISTVIEW*>(pNMHDR);
	if (m_bLoading || !(p->uChanged & LVIF_STATE)) return;
	if ((p->uNewState & LVIS_SELECTED) && !(p->uOldState & LVIS_SELECTED))
	{
		m_nCurrent = p->iItem;
		ShowCurrent();
	}
	else if (!(p->uNewState & LVIS_SELECTED) && (p->uOldState & LVIS_SELECTED) && m_List.GetSelectedCount() == 0)
	{
		m_nCurrent = -1;
		ShowCurrent();
	}
}

void CUserExtensionsDlg::OnListEmptyMarkup(NMHDR* pNMHDR, LRESULT* pResult)
{
	auto* p = reinterpret_cast<NMLVEMPTYMARKUP*>(pNMHDR);
	p->dwFlags = EMF_CENTERED;
	wcscpy_s(p->szMarkup, Loc::T("extensions.no_extensions_yet_choose_add_to_make_one", L"No extensions yet. Choose Add to make one."));
	*pResult = TRUE;
}

void CUserExtensionsDlg::OnFieldChanged()
{
	Extension* ext = Current();
	if (m_bLoading || !ext) return;
	GetDlgItemText(IDC_EXT_NAME, ext->name);
	GetDlgItemText(IDC_EXT_COMMAND, ext->command);
	GetDlgItemText(IDC_EXT_FOLDER, ext->startIn);
	ext->name.Trim();
	ext->startIn.Trim();
	ext->keepConsole = IsDlgButtonChecked(IDC_EXT_KEEP_CONSOLE) == BST_CHECKED;
	ext->saveFirst = IsDlgButtonChecked(IDC_EXT_SAVE_FIRST) == BST_CHECKED;
	m_List.SetItemText(m_nCurrent, 0, ext->name);
	m_List.SetItemText(m_nCurrent, 1, ext->command);
	UpdatePreview();
}

void CUserExtensionsDlg::OnFieldFocus(UINT id)
{
	m_nVariableTarget = id;
}

void CUserExtensionsDlg::OnAdd()
{
	if (m_Items.size() >= USER_EXTENSIONS_MAX) return;
	Extension ext;
	for (int n = 1;; ++n)
	{
		ext.name = n == 1 ? CString(Loc::T("extensions.new_extension", L"New Extension")) : CString();
		if (n > 1) ext.name = Loc::F("extensions.new_extension_2", L"New Extension {1}", n);
		bool used = false;
		for (const Extension& e : m_Items) used = used || e.name.CompareNoCase(ext.name) == 0;
		if (!used) break;
	}
	m_Items.push_back(ext);
	FillList();
	Select(static_cast<int>(m_Items.size()) - 1);
	GetDlgItem(IDC_EXT_NAME)->SetFocus();
	static_cast<CEdit*>(GetDlgItem(IDC_EXT_NAME))->SetSel(0, -1);
}

void CUserExtensionsDlg::OnDuplicate()
{
	const Extension* ext = Current();
	if (!ext || m_Items.size() >= USER_EXTENSIONS_MAX) return;
	Extension copy = *ext;
	copy.name += Loc::T("extensions.copy", L" (copy)");
	m_Items.insert(m_Items.begin() + m_nCurrent + 1, copy);
	FillList();
	Select(m_nCurrent + 1);
	GetDlgItem(IDC_EXT_NAME)->SetFocus();
	static_cast<CEdit*>(GetDlgItem(IDC_EXT_NAME))->SetSel(0, -1);
}

void CUserExtensionsDlg::OnRemove()
{
	if (!Current()) return;
	m_Items.erase(m_Items.begin() + m_nCurrent);
	const int next = m_Items.empty() ? -1 : (std::min)(m_nCurrent, static_cast<int>(m_Items.size()) - 1);
	FillList();
	Select(next);
	m_List.SetFocus();
}

void CUserExtensionsDlg::Move(int delta)
{
	const int to = m_nCurrent + delta;
	if (!Current() || to < 0 || to >= static_cast<int>(m_Items.size())) return;
	std::swap(m_Items[m_nCurrent], m_Items[to]);
	FillList();
	Select(to);
}

void CUserExtensionsDlg::OnMoveUp() { Move(-1); }
void CUserExtensionsDlg::OnMoveDown() { Move(1); }

// the program part of the command becomes the chosen file; the arguments stay
void CUserExtensionsDlg::OnBrowseProgram()
{
	Extension* ext = Current();
	if (!ext) return;
	CFileDialog dlg(TRUE, nullptr, nullptr, OFN_FILEMUSTEXIST | OFN_HIDEREADONLY,
		Loc::T("extensions.programs_and_scripts_exe_bat_cmd_com_ps1_py", L"Programs and scripts (*.exe;*.bat;*.cmd;*.com;*.ps1;*.py)|*.exe;*.bat;*.cmd;*.com;*.ps1;*.py|All files (*.*)|*.*||"), this);
	dlg.m_ofn.lpstrTitle = Loc::T("extensions.choose_the_program", L"Choose the Program");
	if (dlg.DoModal() != IDOK) return;
	CString program = dlg.GetPathName();
	if (program.FindOneOf(_T(" &()^,;=")) != -1) program = _T("\"") + program + _T("\"");
	CString command;
	GetDlgItemText(IDC_EXT_COMMAND, command);
	command = program + command.Mid(ProgramLength(command));
	SetDlgItemText(IDC_EXT_COMMAND, command);
	CEdit* pEdit = static_cast<CEdit*>(GetDlgItem(IDC_EXT_COMMAND));
	pEdit->SetFocus();
	pEdit->SetSel(command.GetLength(), command.GetLength());
}

void CUserExtensionsDlg::OnInsertVariable()
{
	if (!Current()) return;
	CMenu menu;
	menu.CreatePopupMenu();
	bool editorGroup = false;
	const auto& variables = UserExtensions::Variables();
	for (size_t i = 0; i < variables.size(); ++i)
	{
		if (variables[i].editor && !editorGroup) { menu.AppendMenu(MF_SEPARATOR); editorGroup = true; }
		menu.AppendMenu(MF_STRING, i + 1, CString(variables[i].label.Get()) + _T("\t") + variables[i].token);
	}
	CRect rc;
	GetDlgItem(IDC_EXT_VARIABLES)->GetWindowRect(&rc);
	const UINT chosen = menu.TrackPopupMenu(TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD | TPM_NONOTIFY, rc.left, rc.bottom, this);
	if (!chosen || chosen > variables.size()) return;
	CEdit* pEdit = static_cast<CEdit*>(GetDlgItem(m_nVariableTarget));
	pEdit->SetFocus();
	pEdit->ReplaceSel(variables[chosen - 1].token, TRUE);
}

void CUserExtensionsDlg::OnTestRun()
{
	if (const Extension* ext = Current()) UserExtensions::Run(*ext);
}

HBRUSH CUserExtensionsDlg::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor)
{
	HBRUSH hbr = CDlgBase::OnCtlColor(pDC, pWnd, nCtlColor);
	if (pWnd && pWnd->GetDlgCtrlID() == IDC_EXT_PREVIEW && !m_Palette.highContrast)
		pDC->SetTextColor(m_bPreviewHint ? m_Palette.secondary : m_Palette.text); // the hint is dimmed like a cue banner
	return hbr;
}

BOOL CUserExtensionsDlg::PreTranslateMessage(MSG* pMsg)
{
	if (pMsg->message == WM_KEYDOWN && pMsg->hwnd == m_List.GetSafeHwnd())
	{
		const bool alt = (::GetKeyState(VK_MENU) & 0x8000) != 0;
		if (pMsg->wParam == VK_DELETE) { OnRemove(); return TRUE; }
		if (alt && pMsg->wParam == VK_UP) { OnMoveUp(); return TRUE; }
		if (alt && pMsg->wParam == VK_DOWN) { OnMoveDown(); return TRUE; }
	}
	else if (pMsg->message == WM_SYSKEYDOWN && pMsg->hwnd == m_List.GetSafeHwnd() && (pMsg->wParam == VK_UP || pMsg->wParam == VK_DOWN))
	{
		Move(pMsg->wParam == VK_UP ? -1 : 1);
		return TRUE;
	}
	return CDlgBase::PreTranslateMessage(pMsg);
}

void CUserExtensionsDlg::OnOK()
{
	for (int i = 0; i < static_cast<int>(m_Items.size()); ++i)
	{
		Extension& ext = m_Items[i];
		ext.name.Trim();
		if (ext.name.IsEmpty() || ext.command.Trim().IsEmpty())
		{
			Select(i);
			Msg::Show("Extension.Incomplete", { { L"number", i + 1 } });
			GetDlgItem(ext.name.IsEmpty() ? IDC_EXT_NAME : IDC_EXT_COMMAND)->SetFocus();
			return;
		}
	}
	if (!m_Store.Save(m_Items))
	{
		Msg::Show("Extension.Save.Failed", { { L"path", CUserExtension::FilePath() } });
		return;
	}
	CDlgBase::OnOK();
}
