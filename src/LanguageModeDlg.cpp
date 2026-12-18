/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "Messages.h"
#include "resource.h"
#include "LanguageModeDlg.h"
#include "SyntaxEngine.h"
#include "AppSettings.h"
#include "LanguageUI.h"
#include "IconManager.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

namespace
{
	enum { IDC_LM_SEARCH = 2001, IDC_LM_LIST, IDC_LM_ASSOCIATE, IDC_LM_CONFIGURE, IDC_LM_HINT };
	const TCHAR* AUTO_ID = _T("*auto*");
}

BEGIN_MESSAGE_MAP(CLanguageModeDlg, CDlgBase)
	ON_WM_SIZE()
	ON_WM_GETMINMAXINFO()
	ON_EN_CHANGE(IDC_LM_SEARCH, OnSearchChanged)
	ON_LBN_DBLCLK(IDC_LM_LIST, OnListDoubleClick)
	ON_BN_CLICKED(IDC_LM_ASSOCIATE, OnConfigureAssociation)
	ON_BN_CLICKED(IDC_LM_CONFIGURE, OnOpenConfiguration)
END_MESSAGE_MAP()

CLanguageModeDlg::CLanguageModeDlg(const CString& strCurrentLanguageId, const CString& strFileName, CWnd* pParent)
	: CDlgBase(IDD_LANGUAGE_MODE, pParent), m_strCurrentId(strCurrentLanguageId), m_strFileName(strFileName)
{
}

BOOL CLanguageModeDlg::OnInitDialog()
{
	CDlgBase::OnInitDialog();
	NONCLIENTMETRICS ncm = { sizeof(ncm) };
	::SystemParametersInfo(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0);
	m_Font.CreateFontIndirect(&ncm.lfMessageFont);
	const DWORD child = WS_CHILD | WS_VISIBLE | WS_TABSTOP;
	m_Search.CreateEx(WS_EX_CLIENTEDGE, _T("EDIT"), _T(""), child | ES_AUTOHSCROLL, CRect(0, 0, 10, 10), this, IDC_LM_SEARCH);
	m_Search.SetCueBanner(Loc::T("syntax.search_languages_name_id_extension", L"Search languages (name, id, extension)..."));
	m_List.CreateEx(WS_EX_CLIENTEDGE, _T("LISTBOX"), _T(""), child | WS_VSCROLL | LBS_NOTIFY | LBS_HASSTRINGS | LBS_NOINTEGRALHEIGHT, CRect(0, 0, 10, 10), this, IDC_LM_LIST);
	CString strAssociate = Loc::T("syntax.configure_file_association", L"Configure File Association...");
	const int dot = m_strFileName.ReverseFind(_T('.'));
	if (dot > 0) strAssociate = Loc::F("syntax.associate_with", L"Associate '{1}' With...", m_strFileName.Mid(dot).GetString());
	m_BtnAssociate.Create(strAssociate, child | BS_PUSHBUTTON, CRect(0, 0, 10, 10), this, IDC_LM_ASSOCIATE);
	m_BtnConfigure.Create(Loc::T("syntax.language_configuration", L"Language Configuration..."), child | BS_PUSHBUTTON, CRect(0, 0, 10, 10), this, IDC_LM_CONFIGURE);
	m_BtnOK.Create(Loc::T("common.ok", L"OK"), child | BS_DEFPUSHBUTTON, CRect(0, 0, 10, 10), this, IDOK);
	m_BtnCancel.Create(Loc::T("common.cancel", L"Cancel"), child | BS_PUSHBUTTON, CRect(0, 0, 10, 10), this, IDCANCEL);
	m_Hint.Create(Loc::T("syntax.changing_the_language_mode_never_modifies_the", L"Changing the language mode never modifies the document."), WS_CHILD | WS_VISIBLE, CRect(0, 0, 10, 10), this, IDC_LM_HINT);
	for (CWnd* pWnd : std::initializer_list<CWnd*>{ &m_Search, &m_List, &m_BtnAssociate, &m_BtnConfigure, &m_BtnOK, &m_BtnCancel, &m_Hint })
		pWnd->SetFont(&m_Font);
	FillList();
	Layout();
	ApplyTheme(); // the controls are created here, after CDlgBase::OnInitDialog themed the (empty) template
	m_Search.SetFocus();
	return FALSE;
}

void CLanguageModeDlg::FillList()
{
	CString strFilter;
	m_Search.GetWindowText(strFilter);
	strFilter.Trim();
	strFilter.MakeLower();
	m_Entries.clear();
	auto Matches = [&](const Syntax::LanguageDefinition& d)
	{
		if (strFilter.IsEmpty()) return true;
		CString text = Syntax::FromUtf8(d.displayName + " " + d.id);
		for (const auto& a : d.aliases) text += _T(" ") + Syntax::FromUtf8(a);
		for (const auto& e : d.extensions) text += _T(" ") + Syntax::FromUtf8(e);
		text.MakeLower();
		return text.Find(strFilter) >= 0;
	};
	auto Label = [&](const Syntax::LanguageDefinition& d)
	{
		CString label;
		label.Format(_T("%s  (%s)"), Syntax::FromUtf8(d.displayName).GetString(), Syntax::FromUtf8(d.id).GetString());
		if (d.supportLevel == "plain") label += CString(_T("  - ")) + Loc::T("syntax.plain_text", L"plain text");
		else if (d.supportLevel == "approximate") label += CString(_T("  - ")) + Loc::T("syntax.approximate", L"approximate");
		if (Syntax::FromUtf8(d.id) == m_strCurrentId) label += _T("  [current]");
		return label;
	};
	if (strFilter.IsEmpty())
	{
		m_Entries.push_back({ Loc::T("syntax.auto_detect_from_the_file_name_and_first_line", L"Auto Detect (from the file name and first line)"), AUTO_ID });
		if (const Syntax::LanguageDefinition* plain = SyntaxEngineMgr.FindLanguage(std::string("plaintext")))
			m_Entries.push_back({ Label(*plain), Syntax::FromUtf8(plain->id) });
		// recently used
		CString recent = AppSettingMgr.m_strRecentLanguages;
		int pos = 0;
		bool bHeader = false;
		for (CString token = recent.Tokenize(_T(";"), pos); !token.IsEmpty(); token = recent.Tokenize(_T(";"), pos))
		{
			const Syntax::LanguageDefinition* d = SyntaxEngineMgr.FindLanguage(token);
			if (!d) continue;
			if (!bHeader) { m_Entries.push_back({ Loc::T("syntax.recently_used", L"---- Recently used ----"), _T("") }); bHeader = true; }
			m_Entries.push_back({ Label(*d), Syntax::FromUtf8(d->id) });
		}
		m_Entries.push_back({ Loc::T("syntax.all_languages", L"---- All languages ----"), _T("") });
	}
	for (const Syntax::LanguageDefinition* d : SyntaxEngineMgr.Languages())
		if (Matches(*d)) m_Entries.push_back({ Label(*d), Syntax::FromUtf8(d->id) });

	m_List.SetRedraw(FALSE);
	m_List.ResetContent();
	int nSelect = -1;
	for (size_t i = 0; i < m_Entries.size(); ++i)
	{
		m_List.AddString(m_Entries[i].label);
		if (nSelect < 0 && !m_Entries[i].id.IsEmpty() && (strFilter.IsEmpty() ? m_Entries[i].id == m_strCurrentId : true)) nSelect = static_cast<int>(i);
	}
	if (nSelect < 0)
		for (size_t i = 0; i < m_Entries.size(); ++i) if (!m_Entries[i].id.IsEmpty()) { nSelect = static_cast<int>(i); break; }
	m_List.SetCurSel(nSelect);
	m_List.SetRedraw(TRUE);
	m_List.Invalidate();
}

void CLanguageModeDlg::Layout()
{
	if (!m_List.GetSafeHwnd()) return;
	CRect rc;
	GetClientRect(&rc);
	rc.DeflateRect(8, 8);
	const int h = ::MulDiv(24, IconMgr.SystemDpi(), 96), gap = 6;
	const int bw = (std::max)(90, (std::max)(LanguageUI::ButtonWidth(m_BtnOK), LanguageUI::ButtonWidth(m_BtnCancel)));
	const int aw = (std::max)(170, LanguageUI::ButtonWidth(m_BtnAssociate)), cw = (std::max)(150, LanguageUI::ButtonWidth(m_BtnConfigure));
	const int need = aw + cw + bw * 2 + gap * 5;
	if (need > rc.Width())
	{
		// the names of the buttons are longer in some languages
		CRect window;
		GetWindowRect(&window);
		SetWindowPos(nullptr, 0, 0, window.Width() + need - rc.Width(), window.Height(), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
		GetClientRect(&rc);
		rc.DeflateRect(8, 8);
	}
	m_Search.MoveWindow(rc.left, rc.top, rc.Width(), h);
	const int buttonsTop = rc.bottom - h;
	m_Hint.MoveWindow(rc.left, buttonsTop - h - gap, rc.Width(), h);
	m_List.MoveWindow(rc.left, rc.top + h + gap, rc.Width(), buttonsTop - h - gap * 3 - (rc.top + h));
	m_BtnAssociate.MoveWindow(rc.left, buttonsTop, aw, h);
	m_BtnConfigure.MoveWindow(rc.left + aw + gap, buttonsTop, cw, h);
	m_BtnCancel.MoveWindow(rc.right - bw, buttonsTop, bw, h);
	m_BtnOK.MoveWindow(rc.right - bw * 2 - gap, buttonsTop, bw, h);
}

void CLanguageModeDlg::OnSize(UINT nType, int cx, int cy)
{
	CDlgBase::OnSize(nType, cx, cy);
	Layout();
}

void CLanguageModeDlg::OnGetMinMaxInfo(MINMAXINFO* lpMMI)
{
	lpMMI->ptMinTrackSize = CPoint(560, 360);
	CDlgBase::OnGetMinMaxInfo(lpMMI);
}

void CLanguageModeDlg::OnSearchChanged()
{
	FillList();
}

void CLanguageModeDlg::OnListDoubleClick()
{
	OnOK();
}

void CLanguageModeDlg::OnOK()
{
	const int sel = m_List.GetCurSel();
	if (sel < 0 || sel >= static_cast<int>(m_Entries.size()) || m_Entries[sel].id.IsEmpty()) return; // headers are not selectable
	if (m_Entries[sel].id == AUTO_ID)
		m_Action = Action::AutoDetect;
	else
	{
		m_Action = Action::SelectLanguage;
		m_strSelectedId = m_Entries[sel].id;
	}
	CDlgBase::OnOK();
}

void CLanguageModeDlg::OnConfigureAssociation()
{
	const int sel = m_List.GetCurSel();
	if (sel < 0 || sel >= static_cast<int>(m_Entries.size()) || m_Entries[sel].id.IsEmpty() || m_Entries[sel].id == AUTO_ID)
	{
		Msg::Show("Syntax.Association.SelectLanguage");
		return;
	}
	m_Action = Action::ConfigureAssociation;
	m_strSelectedId = m_Entries[sel].id;
	CDlgBase::OnOK();
}

void CLanguageModeDlg::OnOpenConfiguration()
{
	m_Action = Action::OpenConfiguration;
	const int sel = m_List.GetCurSel();
	if (sel >= 0 && sel < static_cast<int>(m_Entries.size()) && !m_Entries[sel].id.IsEmpty() && m_Entries[sel].id != AUTO_ID)
		m_strSelectedId = m_Entries[sel].id;
	CDlgBase::OnOK();
}
