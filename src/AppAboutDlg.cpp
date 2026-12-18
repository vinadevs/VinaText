/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "Resource.h"
#include "AppAboutDlg.h"
#include "OSUtil.h"
#include "IconManager.h"
#include "LanguageUI.h"

#pragma comment(lib, "version.lib")

namespace
{
	const LPCTSTR URL_WEBSITE = _T("https://www.vinatext.dev");
	const LPCTSTR URL_SOURCE = _T("https://github.com/vinadevs/VinaText");
	const LPCTSTR URL_RELEASES = _T("https://github.com/vinadevs/VinaText/releases");
	const LPCTSTR URL_ISSUE = _T("https://github.com/vinadevs/VinaText/issues/new");

	// the release name ("2.0", the ProductVersion text of the program) and the build number ("2.0.0.0")
	void ReadVersion(CString& release, CString& build)
	{
		TCHAR exe[MAX_PATH] = {};
		::GetModuleFileName(nullptr, exe, MAX_PATH);
		DWORD dummy = 0;
		const DWORD size = ::GetFileVersionInfoSize(exe, &dummy);
		if (!size) return;
		std::vector<BYTE> data(size);
		if (!::GetFileVersionInfo(exe, 0, size, data.data())) return;
		VS_FIXEDFILEINFO* info = nullptr;
		UINT len = 0;
		if (::VerQueryValue(data.data(), _T("\\"), reinterpret_cast<void**>(&info), &len) && info)
			build.Format(_T("%u.%u.%u.%u"), HIWORD(info->dwFileVersionMS), LOWORD(info->dwFileVersionMS),
				HIWORD(info->dwFileVersionLS), LOWORD(info->dwFileVersionLS));
		LPTSTR text = nullptr;
		if (::VerQueryValue(data.data(), _T("\\StringFileInfo\\040904B0\\ProductVersion"), reinterpret_cast<void**>(&text), &len) && text && len)
			release = text;
		if (release.IsEmpty()) release = build;
	}

	// the date the program was built (the link time in its header); empty when it is not a real date
	CString BuildDate()
	{
		const BYTE* base = reinterpret_cast<const BYTE*>(::GetModuleHandle(nullptr));
		const IMAGE_DOS_HEADER* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
		const IMAGE_NT_HEADERS* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
		const ULONGLONG seconds = nt->FileHeader.TimeDateStamp;
		// 2015-01-01 .. 2100-01-01: reproducible builds put a hash here instead of a time
		if (seconds < 1420070400ULL || seconds > 4102444800ULL) return CString();
		ULARGE_INTEGER t;
		t.QuadPart = (seconds + 11644473600ULL) * 10000000ULL;
		FILETIME ft = { t.LowPart, t.HighPart };
		SYSTEMTIME st = {};
		::FileTimeToSystemTime(&ft, &st);
		TCHAR date[80] = {};
		::GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &st, L"d MMMM yyyy", date, _countof(date), nullptr); // no weekday
		return date;
	}

	// "Windows 11, version 10.0.26300" (RtlGetVersion reports the real version; GetVersionEx is capped)
	CString WindowsVersion()
	{
		typedef LONG(WINAPI* RtlGetVersionFn)(OSVERSIONINFOW*);
		OSVERSIONINFOW v = { sizeof(v) };
		if (HMODULE ntdll = ::GetModuleHandleW(L"ntdll.dll"))
			if (auto fn = reinterpret_cast<RtlGetVersionFn>(::GetProcAddress(ntdll, "RtlGetVersion"))) fn(&v);
		CString name;
		if (v.dwMajorVersion == 10) name = v.dwBuildNumber >= 22000 ? _T("Windows 11") : _T("Windows 10");
		else name.Format(_T("Windows %lu.%lu"), v.dwMajorVersion, v.dwMinorVersion);
		CString s;
		s = Loc::F("about.version", L"{1}, version {2}.{3}.{4}", name.GetString(), v.dwMajorVersion, v.dwMinorVersion, v.dwBuildNumber);
		return s;
	}

	void OpenLink(LPCTSTR url)
	{
		OSUtils::CreateProcessAsynchronous(TEXT("open"), url, _T(""), _T(""), SW_SHOWNORMAL);
	}

	const int CARD_IDS[] = { IDC_ABOUT_LABEL1, IDC_ABOUT_VALUE1, IDC_ABOUT_LABEL2, IDC_ABOUT_VALUE2,
		IDC_ABOUT_LABEL3, IDC_ABOUT_VALUE3, IDC_ABOUT_LABEL4, IDC_ABOUT_VALUE4 };
}

CAppAboutDlg::CAppAboutDlg() : CDlgBase(IDD_ABOUTBOX)
{
}

void CAppAboutDlg::DoDataExchange(CDataExchange* pDX)
{
	CDlgBase::DoDataExchange(pDX);
}

BEGIN_MESSAGE_MAP(CAppAboutDlg, CDlgBase)
	ON_WM_CTLCOLOR()
	ON_WM_ERASEBKGND()
	ON_WM_DESTROY()
	ON_BN_CLICKED(IDC_ABOUT_WEBSITE, &CAppAboutDlg::OnWebsite)
	ON_BN_CLICKED(IDC_ABOUT_SOURCE, &CAppAboutDlg::OnSourceCode)
	ON_BN_CLICKED(IDC_ABOUT_RELEASES, &CAppAboutDlg::OnReleaseNotes)
	ON_BN_CLICKED(IDC_ABOUT_ISSUE, &CAppAboutDlg::OnReportIssue)
	ON_BN_CLICKED(IDC_ABOUT_COPY, &CAppAboutDlg::OnCopyDetails)
END_MESSAGE_MAP()

BOOL CAppAboutDlg::OnInitDialog()
{
	CDlgBase::OnInitDialog();

	// the name in a large semibold version of the dialog font
	LOGFONT lf = {};
	GetFont()->GetLogFont(&lf);
	lf.lfHeight = -::MulDiv(20, IconMgr.SystemDpi(), 72);
	lf.lfWeight = FW_SEMIBOLD;
	m_titleFont.CreateFontIndirect(&lf);
	GetDlgItem(IDC_ABOUT_TITLE)->SetFont(&m_titleFont);

	m_hIcon = static_cast<HICON>(::LoadImage(AfxGetResourceHandle(), MAKEINTRESOURCE(IDR_MAINFRAME), IMAGE_ICON, Scale(64), Scale(64), LR_DEFAULTCOLOR));
	FillDetails();
	Layout();
	GotoDlgCtrl(GetDlgItem(IDOK)); // the focus on Close
	return FALSE;
}

void CAppAboutDlg::FillDetails()
{
	CString release, build;
	ReadVersion(release, build);
#ifdef _WIN64
	const CString bits = _T("64-bit");
#else
	const CString bits = _T("32-bit");
#endif
#ifdef _DEBUG
	const CString config = Loc::T("about.debug_build", L"Debug build");
#else
	const CString config = Loc::T("about.release_build", L"Release build");
#endif
	const CString date = BuildDate();
	const CString windows = WindowsVersion();

	CString version = release;
	if (!build.IsEmpty() && build != release) version += _T("  ") + Loc::F("about.build_number", L"(build {1})", build);
	CString buildText = bits + _T(", ") + config;
	if (!date.IsEmpty()) buildText += _T(", ") + date;

	SetDlgItemText(IDC_ABOUT_TAGLINE, Loc::T("about.free_open_source_file_editor_and_viewer_for", L"Free, open-source file editor and viewer for Windows"));
	SetDlgItemText(IDC_ABOUT_SUMMARY, Loc::F("about.version_2", L"Version {1}", release));
	SetDlgItemText(IDC_ABOUT_VALUE1, version);
	SetDlgItemText(IDC_ABOUT_VALUE2, buildText);
	SetDlgItemText(IDC_ABOUT_VALUE3, windows);
	SetDlgItemText(IDC_ABOUT_VALUE4, Loc::T("about.mit_free_and_open_source", L"MIT (free and open source)"));
	SetDlgItemText(IDC_ABOUT_COPYRIGHT, Loc::T("about.2021_2026_vinadevs", L"\x00A9 2021-2026 Vinadevs"));

	m_strDetails = Loc::F("about.vinatext", L"VinaText {1}  {2}\r\n{3}\r\n{4}\r\n", release, build, buildText, windows);
}

// the positions of everything, in pixels scaled for the display
void CAppAboutDlg::Layout()
{
	int longest = 0;
	for (int id : { IDC_ABOUT_WEBSITE, IDC_ABOUT_SOURCE, IDC_ABOUT_RELEASES, IDC_ABOUT_ISSUE }) longest = (std::max)(longest, LanguageUI::ButtonWidth(*GetDlgItem(id)));
	const int pad = Scale(24), width = (std::max)(Scale(520), longest * 4 + 3 * Scale(8) + 2 * pad), inner = width - 2 * pad;
	const int iconSize = Scale(64), gap = Scale(16);

	CClientDC dc(this);
	CFont* pOld = dc.SelectObject(&m_titleFont);
	const int titleH = dc.GetTextExtent(_T("Vg")).cy;
	dc.SelectObject(GetFont());
	const int lineH = dc.GetTextExtent(_T("Vg")).cy;
	dc.SelectObject(pOld);

	auto place = [this](int id, int x, int y, int w, int h)
	{
		if (CWnd* p = GetDlgItem(id)) p->SetWindowPos(nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
	};

	// the header: the icon, the name, the description and the version
	m_icon.SetRect(pad, pad, pad + iconSize, pad + iconSize);
	const int textX = pad + iconSize + gap, textW = width - pad - textX;
	const int headerTextH = titleH + Scale(2) + lineH + Scale(2) + lineH;
	int y = pad + (std::max)(0, (iconSize - headerTextH) / 2);
	place(IDC_ABOUT_TITLE, textX, y, textW, titleH); y += titleH + Scale(2);
	place(IDC_ABOUT_TAGLINE, textX, y, textW, lineH); y += lineH + Scale(2);
	place(IDC_ABOUT_SUMMARY, textX, y, textW, lineH);

	// the details card: a label and a value on each row
	const int cardPad = Scale(16), rowH = lineH + Scale(10), labelW = Scale(96);
	m_card.SetRect(pad, pad + iconSize + Scale(20), pad + inner, 0);
	y = m_card.top + cardPad - Scale(5);
	for (int row = 0; row < 4; ++row)
	{
		const int ty = y + (rowH - lineH) / 2;
		place(CARD_IDS[row * 2], m_card.left + cardPad, ty, labelW, lineH);
		place(CARD_IDS[row * 2 + 1], m_card.left + cardPad + labelW, ty, m_card.Width() - 2 * cardPad - labelW, lineH);
		y += rowH;
	}
	m_card.bottom = y + cardPad - Scale(5);

	// the links: four buttons of the same width across the dialog
	const int buttonH = Scale(30), spacing = Scale(8);
	y = m_card.bottom + Scale(16);
	const int linkW = (inner - 3 * spacing) / 4; // the width of the dialog follows its longest button, see above
	const int links[] = { IDC_ABOUT_WEBSITE, IDC_ABOUT_SOURCE, IDC_ABOUT_RELEASES, IDC_ABOUT_ISSUE };
	for (int i = 0; i < 4; ++i) place(links[i], pad + i * (linkW + spacing), y, linkW, buttonH);
	y += buttonH + Scale(20);

	// the bottom row: the copyright on the left, Copy Details and Close on the right
	const int closeW = Scale(96), copyW = (std::max)(Scale(120), LanguageUI::ButtonWidth(*GetDlgItem(IDC_ABOUT_COPY)));
	place(IDOK, pad + inner - closeW, y, closeW, buttonH);
	place(IDC_ABOUT_COPY, pad + inner - closeW - spacing - copyW, y, copyW, buttonH);
	place(IDC_ABOUT_COPYRIGHT, pad, y + (buttonH - lineH) / 2, inner - closeW - copyW - 2 * spacing, lineH);
	const int height = y + buttonH + pad;

	// the window around that client size, centered on the main window
	CRect rc(0, 0, width, height);
	::AdjustWindowRectExForDpi(rc, GetStyle(), FALSE, GetExStyle(), IconMgr.SystemDpi());
	SetWindowPos(nullptr, 0, 0, rc.Width(), rc.Height(), SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOMOVE);
	CenterWindow();
}

bool CAppAboutDlg::InCard(int id) const
{
	for (int cardId : CARD_IDS) if (cardId == id) return true;
	return false;
}

void CAppAboutDlg::ApplyTheme()
{
	CDlgBase::ApplyTheme(); // the palette, the controls, and a repaint
	if (m_cardBrush.GetSafeHandle()) m_cardBrush.DeleteObject();
	m_cardBrush.CreateSolidBrush(m_Palette.card);
}

HBRUSH CAppAboutDlg::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor)
{
	HBRUSH hBrush = CDlgBase::OnCtlColor(pDC, pWnd, nCtlColor);
	if (m_Palette.highContrast || nCtlColor != CTLCOLOR_STATIC || !pWnd) return hBrush;
	const int id = pWnd->GetDlgCtrlID();
	const bool secondary = id == IDC_ABOUT_TAGLINE || id == IDC_ABOUT_SUMMARY || id == IDC_ABOUT_COPYRIGHT
		|| id == IDC_ABOUT_LABEL1 || id == IDC_ABOUT_LABEL2 || id == IDC_ABOUT_LABEL3 || id == IDC_ABOUT_LABEL4;
	if (secondary) pDC->SetTextColor(m_Palette.secondary);
	if (InCard(id) && m_cardBrush.GetSafeHandle())
	{
		pDC->SetBkColor(m_Palette.card);
		return static_cast<HBRUSH>(m_cardBrush.GetSafeHandle());
	}
	return hBrush;
}

BOOL CAppAboutDlg::OnEraseBkgnd(CDC* pDC)
{
	const BOOL result = CDlgBase::OnEraseBkgnd(pDC);
	// the details card: a rounded panel with a thin border (in high contrast: the border only)
	if (!m_card.IsRectEmpty())
	{
		CPen pen(PS_SOLID, 1, m_Palette.highContrast ? ::GetSysColor(COLOR_WINDOWTEXT) : m_Palette.border);
		CBrush fill(m_Palette.highContrast ? ::GetSysColor(COLOR_BTNFACE) : m_Palette.card);
		CPen* pOldPen = pDC->SelectObject(&pen);
		CBrush* pOldBrush = pDC->SelectObject(&fill);
		pDC->RoundRect(m_card, CPoint(Scale(8), Scale(8)));
		pDC->SelectObject(pOldBrush);
		pDC->SelectObject(pOldPen);
	}
	if (m_hIcon) ::DrawIconEx(pDC->GetSafeHdc(), m_icon.left, m_icon.top, m_hIcon, m_icon.Width(), m_icon.Height(), 0, nullptr, DI_NORMAL);
	return result;
}

void CAppAboutDlg::OnDestroy()
{
	if (m_hIcon) ::DestroyIcon(m_hIcon);
	m_hIcon = nullptr;
	CDlgBase::OnDestroy();
}

void CAppAboutDlg::OnWebsite() { OpenLink(URL_WEBSITE); }
void CAppAboutDlg::OnSourceCode() { OpenLink(URL_SOURCE); }
void CAppAboutDlg::OnReleaseNotes() { OpenLink(URL_RELEASES); }
void CAppAboutDlg::OnReportIssue() { OpenLink(URL_ISSUE); }

// the details as text, for a bug report
void CAppAboutDlg::OnCopyDetails()
{
	if (!OpenClipboard()) return;
	::EmptyClipboard();
	const size_t bytes = (static_cast<size_t>(m_strDetails.GetLength()) + 1) * sizeof(TCHAR);
	if (HGLOBAL hData = ::GlobalAlloc(GMEM_MOVEABLE, bytes))
	{
		if (void* p = ::GlobalLock(hData))
		{
			memcpy(p, m_strDetails.GetString(), bytes);
			::GlobalUnlock(hData);
			if (!::SetClipboardData(CF_UNICODETEXT, hData)) ::GlobalFree(hData);
		}
		else ::GlobalFree(hData);
	}
	::CloseClipboard();
	SetDlgItemText(IDC_ABOUT_COPY, Loc::T("about.copied", L"Copied"));
}
