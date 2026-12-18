/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "MessageWindow.h"
#include "Resource.h"
#include "VinaTextApp.h"
#include "MainFrm.h"
#include "AppUtil.h"
#include "AppSettings.h"
#include "AppTheme.h"
#include "Messages.h"
#include "IconManager.h"
#include "DialogTheme.h"
#include <regex>

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

namespace
{
	constexpr UINT WM_LOG_RECORDS = WM_APP + 0x340;
	constexpr UINT TIMER_BATCH = 1;
	constexpr UINT BATCH_MS = 150;   // new records are shown in batches (no repaint per record)

	COLORREF LevelColor(Log::Level l, bool bDark)
	{
		switch (l)
		{
		case Log::Level::Trace: case Log::Level::Debug: return bDark ? RGB(150, 150, 150) : RGB(110, 110, 110);
		case Log::Level::Warning: return bDark ? RGB(240, 180, 60) : RGB(160, 100, 0);
		case Log::Level::Error: return bDark ? RGB(255, 110, 100) : RGB(196, 30, 20);
		case Log::Level::Critical: return bDark ? RGB(255, 80, 80) : RGB(160, 0, 0);
		default: return CLR_DEFAULT;
		}
	}

	bool ContainsText(const std::wstring& hay, const CString& needle, bool bMatchCase)
	{
		if (needle.IsEmpty()) return true;
		if (bMatchCase) return hay.find(static_cast<LPCWSTR>(needle)) != std::wstring::npos;
		return ::StrStrIW(hay.c_str(), needle) != nullptr;
	}
}

// ============================================================================================== output panel

BEGIN_MESSAGE_MAP(COutputPanel, CWnd)
	ON_WM_SIZE()
	ON_WM_TIMER()
	ON_WM_DESTROY()
	ON_WM_CONTEXTMENU()
	ON_WM_CTLCOLOR()
	ON_WM_ERASEBKGND()
	ON_MESSAGE(WM_LOG_RECORDS, &COutputPanel::OnLogRecords)
END_MESSAGE_MAP()

BOOL COutputPanel::CreatePanel(CWnd* pParent)
{
	if (!CWnd::CreateEx(0, AfxRegisterWndClass(0, ::LoadCursor(nullptr, IDC_ARROW)), Loc::T("output.output", L"Output"), WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, CRect(0, 0, 10, 10), pParent, 1)) return FALSE;
	LOGFONT lf = {};
	_tcscpy_s(lf.lfFaceName, AppSettingMgr.m_AppGuiFontSetting._font);
	lf.lfHeight = AppSettingMgr.m_AppGuiFontSetting._lfHeight;
	lf.lfWeight = AppSettingMgr.m_AppGuiFontSetting._lfWeight;
	m_font.CreateFontIndirect(&lf);
	const DWORD comboStyle = WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST;
	m_level.Create(comboStyle, CRect(0, 0, 10, 300), this, IDC_OUT_LEVEL);
	for (LPCTSTR s : { Loc::T("output.all_levels", L"All levels"), Loc::T("output.debug_and_above", L"Debug and above"), Loc::T("output.information_and_above", L"Information and above"), Loc::T("output.warnings_and_errors", L"Warnings and errors"), Loc::T("output.errors_only", L"Errors only"), Loc::T("output.critical_only", L"Critical only") })
		m_level.AddString(s);
	m_component.Create(comboStyle | CBS_SORT, CRect(0, 0, 10, 300), this, IDC_OUT_COMPONENT);
	m_component.AddString(Loc::T("output.all_components", L"All components"));
	m_component.SetCurSel(0);
	m_search.CreateEx(WS_EX_CLIENTEDGE, _T("EDIT"), _T(""), WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, CRect(0, 0, 10, 10), this, IDC_OUT_SEARCH);
	m_search.SetCueBanner(Loc::T("output.search_output_ctrl_f", L"Search output (Ctrl+F)"));
	m_case.Create(_T("Aa"), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX | BS_PUSHLIKE, CRect(0, 0, 10, 10), this, IDC_OUT_CASE);
	m_clear.Create(Loc::T("output.clear", L"Clear"), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, CRect(0, 0, 10, 10), this, IDC_OUT_CLEAR);
	m_copy.Create(Loc::T("common.copy", L"Copy"), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, CRect(0, 0, 10, 10), this, IDC_OUT_COPY);
	m_save.Create(Loc::T("output.save_as_2", L"Save As"), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, CRect(0, 0, 10, 10), this, IDC_OUT_SAVE);
	m_pause.Create(Loc::T("output.pause", L"Pause"), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX | BS_PUSHLIKE, CRect(0, 0, 10, 10), this, IDC_OUT_PAUSE);
	m_scroll.Create(Loc::T("output.auto_scroll", L"Auto-scroll"), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX | BS_PUSHLIKE, CRect(0, 0, 10, 10), this, IDC_OUT_SCROLL);
	m_folder.Create(Loc::T("output.log_folder", L"Log Folder"), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, CRect(0, 0, 10, 10), this, IDC_OUT_FOLDER);
	m_list.CreateEx(0, WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_OWNERDATA | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER, CRect(0, 0, 10, 10), this, IDC_OUT_LIST);
	m_list.SetExtendedStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_INFOTIP | LVS_EX_HEADERDRAGDROP);
	const LPCTSTR columns[COL_COUNT] = { Loc::T("output.time", L"Time"), Loc::T("output.level", L"Level"), Loc::T("output.component", L"Component"), Loc::T("output.message", L"Message"), Loc::T("output.event", L"Event"), Loc::T("output.thread", L"Thread") };
	for (int i = 0; i < COL_COUNT; ++i) m_list.InsertColumn(i, columns[i]);
	m_status.Create(_T(""), WS_CHILD | WS_VISIBLE | SS_LEFT | SS_ENDELLIPSIS | SS_NOPREFIX, CRect(0, 0, 10, 10), this, IDC_OUT_STATUS);
	for (CWnd* w : { static_cast<CWnd*>(&m_level), static_cast<CWnd*>(&m_component), static_cast<CWnd*>(&m_search), static_cast<CWnd*>(&m_case), static_cast<CWnd*>(&m_clear),
		static_cast<CWnd*>(&m_copy), static_cast<CWnd*>(&m_save), static_cast<CWnd*>(&m_pause), static_cast<CWnd*>(&m_scroll), static_cast<CWnd*>(&m_folder), static_cast<CWnd*>(&m_list), static_cast<CWnd*>(&m_status) })
		w->SetFont(&m_font);
	m_tips.Create(this, TTS_ALWAYSTIP);
	m_tips.AddTool(&m_case, Loc::T("output.match_case", L"Match case"));
	m_tips.AddTool(&m_clear, Loc::T("output.clear_the_messages_shown_the_log_files_are", L"Clear the messages shown (the log files are kept)"));
	m_tips.AddTool(&m_copy, Loc::T("output.copy_the_selected_messages_ctrl_c_or_all", L"Copy the selected messages (Ctrl+C), or all shown messages when nothing is selected"));
	m_tips.AddTool(&m_pause, Loc::T("output.pause_the_display_messages_are_still", L"Pause the display (messages are still collected)"));
	m_tips.AddTool(&m_folder, Loc::T("output.open_the_folder_of_the_log_files", L"Open the folder of the log files"));
	ApplySettings();
	// everything logged before the panel existed (start-up) is shown, then new records as they come
	Log::SetListener(m_hWnd, WM_LOG_RECORDS);
	ReadNewRecords();
	return TRUE;
}

void COutputPanel::ApplySettings()
{
	m_nLevelFilter = (std::max)(0, (std::min)(5, AppSettingMgr.m_nOutputLevelFilter));
	m_level.SetCurSel(m_nLevelFilter);
	m_bAutoScroll = AppSettingMgr.m_bOutputAutoScroll != FALSE;
	m_scroll.SetCheck(m_bAutoScroll ? BST_CHECKED : BST_UNCHECKED);
	CClientDC dc(this);
	const float k = dc.GetDeviceCaps(LOGPIXELSX) / 96.0f;
	m_list.SetColumnWidth(COL_TIME, AppSettingMgr.m_bOutputShowTime ? static_cast<int>(92 * k) : 0);
	m_list.SetColumnWidth(COL_LEVEL, static_cast<int>(84 * k));
	m_list.SetColumnWidth(COL_COMPONENT, AppSettingMgr.m_bOutputShowComponent ? static_cast<int>(120 * k) : 0);
	m_list.SetColumnWidth(COL_MESSAGE, static_cast<int>(900 * k));
	m_list.SetColumnWidth(COL_EVENT, static_cast<int>(150 * k));
	m_list.SetColumnWidth(COL_THREAD, AppSettingMgr.m_bOutputShowThread ? static_cast<int>(60 * k) : 0);
	// colors of the editor theme (the previous message window used them too)
	m_back = THEME_COLOR(PanelBackground);
	m_text = THEME_COLOR(PanelForeground);
	m_list.SetBkColor(m_back);
	m_list.SetTextBkColor(m_back);
	m_list.SetTextColor(m_text);
	if (m_backBrush.GetSafeHandle()) m_backBrush.DeleteObject();
	m_backBrush.CreateSolidBrush(m_back);
	ThemeControls();
	Rebuild();
}

void COutputPanel::ThemeControls()
{
	// combo boxes, search box and buttons in the theme's colors (they stayed white in dark themes)
	m_pal = DialogPalette::ForPane();
	m_brushes.Clear();
	const bool dark = m_pal.dark && !m_pal.highContrast;
	for (CComboBox* c : { &m_level, &m_component })
	{
		DialogTheme::ThemeControl(c->GetSafeHwnd(), dark, L"DarkMode_CFD");
		COMBOBOXINFO info = { sizeof(info) };
		if (c->GetComboBoxInfo(&info) && info.hwndList) DialogTheme::ThemeControl(info.hwndList, dark, L"DarkMode_Explorer");
	}
	DialogTheme::ThemeControl(m_search.GetSafeHwnd(), dark, L"DarkMode_CFD");
	RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_FRAME);
}

void COutputPanel::Layout()
{
	if (!m_list.GetSafeHwnd()) return;
	CRect rc;
	GetClientRect(&rc);
	CClientDC dc(this);
	CFont* old = dc.SelectObject(&m_font);
	const int lineH = dc.GetTextExtent(_T("Ag")).cy;
	const float k = dc.GetDeviceCaps(LOGPIXELSX) / 96.0f;
	const int h = lineH + static_cast<int>(10 * k), gap = static_cast<int>(4 * k);
	int x = gap, y = gap;
	auto place = [&](CWnd& w, int width) { w.MoveWindow(x, y, width, w.IsKindOf(RUNTIME_CLASS(CComboBox)) ? h * 10 : h); x += width + gap; };
	auto textW = [&](CWnd& w) { CString s; w.GetWindowText(s); return dc.GetTextExtent(s).cx + static_cast<int>(20 * k); };
	place(m_level, static_cast<int>(160 * k));
	place(m_component, static_cast<int>(140 * k));
	const int fixed = textW(m_case) + textW(m_clear) + textW(m_copy) + textW(m_save) + textW(m_pause) + textW(m_scroll) + textW(m_folder) + 8 * gap;
	place(m_search, (std::max)(static_cast<int>(120 * k), rc.Width() - x - fixed));
	for (CButton* b : { &m_case, &m_clear, &m_copy, &m_save, &m_pause, &m_scroll, &m_folder }) place(*b, textW(*b));
	dc.SelectObject(old);
	const int top = y + h + gap, statusH = lineH + static_cast<int>(6 * k);
	m_list.MoveWindow(0, top, rc.Width(), (std::max)(0, rc.Height() - top - statusH));
	m_status.MoveWindow(gap, rc.Height() - statusH + static_cast<int>(2 * k), rc.Width() - 2 * gap, statusH - static_cast<int>(2 * k));
}

void COutputPanel::OnSize(UINT nType, int cx, int cy)
{
	CWnd::OnSize(nType, cx, cy);
	Layout();
}

BOOL COutputPanel::OnEraseBkgnd(CDC* pDC)
{
	CRect rc;
	GetClientRect(&rc);
	// the colors of the panels in the current theme (the Windows system colors stayed light in dark themes)
	pDC->FillSolidRect(&rc, DialogPalette::ForPane().back);
	return TRUE;
}

HBRUSH COutputPanel::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor)
{
	if (pWnd == &m_status)
	{
		const DialogPalette pal = DialogPalette::ForPane();
		if (m_statusBack != pal.back || !m_statusBrush.GetSafeHandle())
		{
			if (m_statusBrush.GetSafeHandle()) m_statusBrush.DeleteObject();
			m_statusBrush.CreateSolidBrush(pal.back);
			m_statusBack = pal.back;
		}
		pDC->SetBkColor(pal.back);
		pDC->SetTextColor(pal.secondary);
		return static_cast<HBRUSH>(m_statusBrush.GetSafeHandle());
	}
	if (HBRUSH hBrush = DialogTheme::CtlColor(m_pal, m_brushes, pDC, pWnd, nCtlColor)) return hBrush;
	return CWnd::OnCtlColor(pDC, pWnd, nCtlColor);
}

LRESULT COutputPanel::OnLogRecords(WPARAM, LPARAM)
{
	// a burst of records gives one message: they are read together a moment later
	if (!m_bPending)
	{
		m_bPending = true;
		SetTimer(TIMER_BATCH, BATCH_MS, nullptr);
	}
	return 0;
}

void COutputPanel::OnTimer(UINT_PTR nIDEvent)
{
	if (nIDEvent == TIMER_BATCH)
	{
		KillTimer(TIMER_BATCH);
		m_bPending = false;
		ReadNewRecords();
		return;
	}
	CWnd::OnTimer(nIDEvent);
}

void COutputPanel::OnDestroy()
{
	Log::SetListener(nullptr, 0);
	CWnd::OnDestroy();
}

bool COutputPanel::Matches(const Log::Record& r) const
{
	if (r.seq <= m_clearedSeq) return false;
	if (static_cast<int>(r.level) < m_nLevelFilter) return false;
	if (!m_strComponent.IsEmpty() && m_strComponent != r.component.c_str()) return false;
	if (m_strSearch.IsEmpty()) return true;
	if (ContainsText(r.message, m_strSearch, m_bMatchCase) || ContainsText(r.component, m_strSearch, m_bMatchCase) || ContainsText(r.event, m_strSearch, m_bMatchCase)) return true;
	if (r.code && ContainsText(std::to_wstring(r.code), m_strSearch, true)) return true;
	return ContainsText(Log::FormatLocalTime(r.utc, true), m_strSearch, true);
}

void COutputPanel::AddComponent(const std::wstring& c)
{
	for (const CString& s : m_components) if (s == c.c_str()) return;
	m_components.push_back(c.c_str());
	m_component.AddString(c.c_str());
}

void COutputPanel::ReadNewRecords()
{
	Log::ListenerDone();   // records written from now on post again
	std::vector<Log::Record> fresh;
	Log::Read(m_lastSeq, fresh);
	if (fresh.empty()) { UpdateStatus(); return; }
	m_lastSeq = fresh.back().seq;
	const size_t limit = (std::max)(static_cast<size_t>(1000), static_cast<size_t>(AppSettingMgr.m_nLogHistoryRecords));
	const int oldCount = static_cast<int>(m_view.size());
	const bool bAtEnd = oldCount == 0 || m_list.GetTopIndex() + m_list.GetCountPerPage() >= oldCount - 1;
	size_t droppedShown = 0;
	for (Log::Record& r : fresh)
	{
		++m_counts[static_cast<int>(r.level)];
		AddComponent(r.component);
		m_records.push_back(std::move(r));
		if (Matches(m_records.back())) m_view.push_back(&m_records.back());
	}
	while (m_records.size() > limit)
	{
		// the oldest record goes; it is the first one shown when it is shown
		if (!m_view.empty() && m_view.front() == &m_records.front()) { m_view.erase(m_view.begin()); ++droppedShown; }
		--m_counts[static_cast<int>(m_records.front().level)];
		m_records.pop_front();
	}
	if (!m_bPaused)
	{
		m_list.SetItemCountEx(static_cast<int>(m_view.size()), droppedShown ? 0 : (LVSICF_NOINVALIDATEALL | LVSICF_NOSCROLL));
		// auto-scroll follows new records unless the user scrolled up to read older ones
		if (m_bAutoScroll && bAtEnd && !m_view.empty()) m_list.EnsureVisible(static_cast<int>(m_view.size()) - 1, FALSE);
	}
	UpdateStatus();
}

void COutputPanel::Rebuild()
{
	m_view.clear();
	m_view.reserve(m_records.size());
	for (const Log::Record& r : m_records) if (Matches(r)) m_view.push_back(&r);
	m_list.SetItemState(-1, 0, LVIS_SELECTED | LVIS_FOCUSED);
	m_list.SetItemCountEx(static_cast<int>(m_view.size()), 0);
	if (m_bAutoScroll && !m_view.empty()) m_list.EnsureVisible(static_cast<int>(m_view.size()) - 1, FALSE);
	m_list.Invalidate(FALSE);
	UpdateStatus();
}

void COutputPanel::UpdateStatus()
{
	const Log::Stats st = Log::GetStats();
	CString s;
	s = Loc::F("output.counts", L"{1} {1|message|messages}, {2} shown   |   {3} {3|warning|warnings}, {4} {4|error|errors}, {5} critical", m_records.size(), m_view.size(), m_counts[3], m_counts[4], m_counts[5]);
	if (m_bPaused) s += CString(_T("   |   ")) + Loc::T("output.display_paused", L"Display paused");
	if (st.dropped) s += _T("   |   ") + Loc::F("output.not_written", L"{1} {1|record|records} not written to the log file", st.dropped);
	if (st.fileFailing) s += CString(_T("   |   ")) + Loc::T("output.log_file_failing", L"The log file cannot be written");
	m_status.SetWindowText(s);
}

void COutputPanel::ClearDisplay()
{
	m_clearedSeq = m_lastSeq;
	Rebuild();
}

void COutputPanel::FocusSearch()
{
	m_search.SetFocus();
	m_search.SetSel(0, -1);
}

CString COutputPanel::RecordText(const Log::Record& r) const
{
	return Log::FormatRecord(r, false).c_str();
}

CString COutputPanel::SelectedText(bool bAllShown) const
{
	CString s;
	if (!bAllShown && m_list.GetSelectedCount() > 0)
	{
		int i = -1;
		while ((i = m_list.GetNextItem(i, LVNI_SELECTED)) >= 0) if (i < static_cast<int>(m_view.size())) s += RecordText(*m_view[i]) + _T("\r\n");
	}
	else for (const Log::Record* r : m_view) s += RecordText(*r) + _T("\r\n");
	return s;
}

CString COutputPanel::SelectedPath() const
{
	// a quoted path (or a whole message that is a path) of the selected record
	const int i = m_list.GetNextItem(-1, LVNI_SELECTED);
	if (i < 0 || i >= static_cast<int>(m_view.size())) return CString();
	const std::wstring& m = m_view[i]->message;
	std::wsmatch match;
	static const std::wregex quoted(L"\"([A-Za-z]:\\\\[^\"]+|\\\\\\\\[^\"]+)\"");
	if (std::regex_search(m, match, quoted) && PathFileExists(match[1].str().c_str())) return match[1].str().c_str();
	static const std::wregex bare(L"([A-Za-z]:\\\\[^:*?\"<>|\\r\\n]+?)(?=[\\s,;)]|$)");
	for (std::wsregex_iterator it(m.begin(), m.end(), bare), end; it != end; ++it)
	{
		CString p = (*it)[1].str().c_str();
		p.TrimRight(_T(". "));
		if (PathFileExists(p)) return p;
	}
	return CString();
}

void COutputPanel::CopyToClipboard(const CString& s)
{
	if (s.IsEmpty()) return;
	const size_t bytes = (s.GetLength() + 1) * sizeof(wchar_t);
	HGLOBAL h = ::GlobalAlloc(GMEM_MOVEABLE, bytes);
	if (!h) return;
	memcpy(::GlobalLock(h), static_cast<LPCWSTR>(s), bytes);
	::GlobalUnlock(h);
	if (!OpenClipboard()) { ::GlobalFree(h); Msg::Show("Clipboard.Unavailable"); return; }
	::EmptyClipboard();
	if (!::SetClipboardData(CF_UNICODETEXT, h)) ::GlobalFree(h);
	::CloseClipboard();
}

void COutputPanel::SaveAs()
{
	CFileDialog dlg(FALSE, _T("log"), _T("VinaText output.log"), OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR, Loc::T("output.log_files_log_log_text_files_txt_txt_all", L"Log files (*.log)|*.log|Text files (*.txt)|*.txt|All files (*.*)|*.*||"), this);
	if (dlg.DoModal() != IDOK) return;
	const CString path = dlg.GetPathName();
	CString text = SelectedText(m_list.GetSelectedCount() == 0);
	if (AppSettingMgr.m_bLogRedactPaths)
	{
		// privacy: folders of file paths are removed, the file names stay
		std::wstring t = static_cast<LPCWSTR>(text);
		static const std::wregex folders(L"([A-Za-z]:\\\\|\\\\\\\\)([^\\\\\"\\r\\n]+\\\\)+");
		t = std::regex_replace(t, folders, L"<folder>\\");
		text = t.c_str();
	}
	const int n = ::WideCharToMultiByte(CP_UTF8, 0, text, text.GetLength(), nullptr, 0, nullptr, nullptr);
	std::string utf8(n > 0 ? n : 0, '\0');
	if (n > 0) ::WideCharToMultiByte(CP_UTF8, 0, text, text.GetLength(), &utf8[0], n, nullptr, nullptr);
	HANDLE f = ::CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	DWORD written = 0;
	const bool bOk = f != INVALID_HANDLE_VALUE && ::WriteFile(f, utf8.data(), static_cast<DWORD>(utf8.size()), &written, nullptr) && written == utf8.size();
	const DWORD err = bOk ? 0 : ::GetLastError();
	if (f != INVALID_HANDLE_VALUE) ::CloseHandle(f);
	int lines = 0;
	for (int i = 0; i < text.GetLength(); ++i) if (text[i] == L'\n') ++lines;
	if (bOk) Msg::Notify("Output.Export.Done", { { L"count", lines }, { L"file", path } });
	else Msg::Show("Output.Export.Failed", { { L"file", path } }, Msg::Details::Win32(err));
}

void COutputPanel::SelectNextMatch(bool bForward)
{
	const int n = static_cast<int>(m_view.size());
	if (n == 0) return;
	int i = m_list.GetNextItem(-1, LVNI_FOCUSED);
	i = bForward ? (i + 1) % n : (i <= 0 ? n - 1 : i - 1);
	m_list.SetItemState(-1, 0, LVIS_SELECTED);
	m_list.SetItemState(i, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
	m_list.EnsureVisible(i, FALSE);
}

void COutputPanel::ShowContextMenu(CPoint pt)
{
	CMenu menu;
	menu.CreatePopupMenu();
	const bool bSel = m_list.GetSelectedCount() > 0;
	const CString path = SelectedPath();
	auto L = [](LPCTSTR s) { return CString(s); };
	menu.AppendMenu(MF_STRING | (bSel ? 0 : MF_GRAYED), ID_EDIT_COPY, L(Loc::T("output.copy", L"Copy\tCtrl+C")));
	menu.AppendMenu(MF_STRING | (m_view.empty() ? MF_GRAYED : 0), IDC_OUT_COPY, L(Loc::T("output.copy_all_shown_messages", L"Copy All Shown Messages")));
	menu.AppendMenu(MF_STRING | (m_view.empty() ? MF_GRAYED : 0), ID_EDIT_SELECT_ALL, L(Loc::T("output.select_all", L"Select All\tCtrl+A")));
	menu.AppendMenu(MF_SEPARATOR);
	if (!path.IsEmpty())
	{
		menu.AppendMenu(MF_STRING, ID_EDIT_MESSAGE_WINDOWN_OPENPATH, L(Loc::T("output.open_file", L"Open File")));
		menu.AppendMenu(MF_STRING, ID_EDIT_MESSAGE_WINDOWN_REVEALPATH, L(Loc::T("output.reveal_in_file_explorer", L"Reveal in File Explorer")));
		menu.AppendMenu(MF_SEPARATOR);
	}
	menu.AppendMenu(MF_STRING | (m_view.empty() ? MF_GRAYED : 0), ID_EDIT_LOG_TO_EDITOR, L(_T("View in Text Editor")));
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING, IDC_OUT_SAVE, L(Loc::T("output.save_as", L"Save As...")));
	menu.AppendMenu(MF_STRING, IDC_OUT_FOLDER, L(Loc::T("output.open_log_folder", L"Open Log Folder")));
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING, IDC_OUT_CLEAR, L(Loc::T("output.clear_output", L"Clear Output")));
	IconMgr.ApplyToMenu(menu.GetSafeHmenu());
	menu.TrackPopupMenu(TPM_LEFTALIGN | TPM_RIGHTBUTTON, pt.x, pt.y, this);
}

void COutputPanel::OnContextMenu(CWnd*, CPoint pt)
{
	if (pt.x == -1 && pt.y == -1) { CRect rc; m_list.GetWindowRect(&rc); pt = rc.TopLeft(); }
	ShowContextMenu(pt);
}

BOOL COutputPanel::OnCommand(WPARAM wParam, LPARAM lParam)
{
	const UINT id = LOWORD(wParam), code = HIWORD(wParam);
	switch (id)
	{
	case IDC_OUT_LEVEL:
		if (code == CBN_SELCHANGE) { m_nLevelFilter = (std::max)(0, m_level.GetCurSel()); AppSettingMgr.m_nOutputLevelFilter = m_nLevelFilter; Rebuild(); }
		return TRUE;
	case IDC_OUT_COMPONENT:
		if (code == CBN_SELCHANGE)
		{
			const int sel = m_component.GetCurSel();
			CString s;
			if (sel > 0) m_component.GetLBText(sel, s);
			if (s == Loc::T("output.all_components", L"All components")) s.Empty();
			m_strComponent = s;
			Rebuild();
		}
		return TRUE;
	case IDC_OUT_SEARCH:
		if (code == EN_CHANGE) { m_search.GetWindowText(m_strSearch); Rebuild(); }
		return TRUE;
	case IDC_OUT_CASE: m_bMatchCase = m_case.GetCheck() == BST_CHECKED; Rebuild(); return TRUE;
	case IDC_OUT_CLEAR: ClearDisplay(); return TRUE;
	case IDC_OUT_COPY: CopyToClipboard(SelectedText(lParam == 0 || m_list.GetSelectedCount() == 0)); return TRUE;
	case ID_EDIT_COPY: CopyToClipboard(SelectedText(false)); return TRUE;
	case ID_EDIT_SELECT_ALL: m_list.SetItemState(-1, LVIS_SELECTED, LVIS_SELECTED); return TRUE;
	case IDC_OUT_SAVE: SaveAs(); return TRUE;
	case IDC_OUT_PAUSE:
		m_bPaused = m_pause.GetCheck() == BST_CHECKED;
		if (!m_bPaused) { m_list.SetItemCountEx(static_cast<int>(m_view.size()), LVSICF_NOSCROLL); if (m_bAutoScroll && !m_view.empty()) m_list.EnsureVisible(static_cast<int>(m_view.size()) - 1, FALSE); }
		UpdateStatus();
		return TRUE;
	case IDC_OUT_SCROLL:
		m_bAutoScroll = m_scroll.GetCheck() == BST_CHECKED;
		AppSettingMgr.m_bOutputAutoScroll = m_bAutoScroll;
		if (m_bAutoScroll && !m_view.empty()) m_list.EnsureVisible(static_cast<int>(m_view.size()) - 1, FALSE);
		return TRUE;
	case IDC_OUT_FOLDER:
	{
		const std::wstring dir = Log::Directory();
		::SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);
		::ShellExecuteW(m_hWnd, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
		return TRUE;
	}
	case ID_EDIT_MESSAGE_WINDOWN_OPENPATH:
	{
		const CString p = SelectedPath();
		if (p.IsEmpty()) { Msg::Show("File.Path.SelectedNotFound"); return TRUE; }
		if (PathUtils::IsDirectory(p)) PathUtils::OpenFileSystem(p); else AppUtils::CreateDocumentFromFile(p);
		return TRUE;
	}
	case ID_EDIT_MESSAGE_WINDOWN_REVEALPATH:
	{
		const CString p = SelectedPath();
		if (p.IsEmpty()) { Msg::Show("File.Path.SelectedNotFound"); return TRUE; }
		if (CMainFrame* pFrame = DYNAMIC_DOWNCAST(CMainFrame, AfxGetMainWnd())) pFrame->RevealInExplorerWindow(p);
		return TRUE;
	}
	case ID_EDIT_LOG_TO_EDITOR:
		AppUtils::CreateNewEditorWithText(_T("Output"), SelectedText(true));
		return TRUE;
	}
	return CWnd::OnCommand(wParam, lParam);
}

BOOL COutputPanel::OnNotify(WPARAM wParam, LPARAM lParam, LRESULT* pResult)
{
	NMHDR* hdr = reinterpret_cast<NMHDR*>(lParam);
	if (hdr->code == NM_CUSTOMDRAW && hdr->idFrom != IDC_OUT_LIST && !m_pal.highContrast)
	{
		// the buttons (Aa, Clear, Copy, ...) drawn like the buttons of the themed dialogs
		TCHAR cls[16] = {};
		::GetClassName(hdr->hwndFrom, cls, _countof(cls));
		NMCUSTOMDRAW* p = reinterpret_cast<NMCUSTOMDRAW*>(lParam);
		if (!_tcsicmp(cls, _T("Button")) && p->dwDrawStage == CDDS_PREPAINT && DialogTheme::DrawButton(m_pal, p, m_pal.back, false, IconMgr.SystemDpi()))
		{
			*pResult = CDRF_SKIPDEFAULT;
			return TRUE;
		}
	}
	if (hdr->idFrom == IDC_OUT_LIST)
	{
		if (hdr->code == LVN_GETDISPINFO)
		{
			NMLVDISPINFO* di = reinterpret_cast<NMLVDISPINFO*>(lParam);
			const int i = di->item.iItem;
			if ((di->item.mask & LVIF_TEXT) && i >= 0 && i < static_cast<int>(m_view.size()))
			{
				const Log::Record& r = *m_view[i];
				std::wstring s;
				switch (di->item.iSubItem)
				{
				case COL_TIME: s = Log::FormatLocalTime(r.utc, false); break;
				case COL_LEVEL: s = Log::LevelName(r.level); break;
				case COL_COMPONENT: s = r.component; break;
				case COL_MESSAGE:
				{
					const size_t nl = r.message.find(L'\n');
					s = nl == std::wstring::npos ? r.message : r.message.substr(0, nl) + L"  \x2026";
					if (r.code) s += Loc::W("output.code", L"  (code {1})", std::to_wstring(r.code));
					break;
				}
				case COL_EVENT: s = r.event; break;
				case COL_THREAD: s = std::to_wstring(r.thread); break;
				}
				lstrcpynW(di->item.pszText, s.c_str(), di->item.cchTextMax);
			}
			*pResult = 0;
			return TRUE;
		}
		if (hdr->code == LVN_GETINFOTIP)
		{
			// the complete message (several lines) as a tooltip
			NMLVGETINFOTIP* tip = reinterpret_cast<NMLVGETINFOTIP*>(lParam);
			if (tip->iItem >= 0 && tip->iItem < static_cast<int>(m_view.size())) lstrcpynW(tip->pszText, m_view[tip->iItem]->message.c_str(), tip->cchTextMax);
			return TRUE;
		}
		if (hdr->code == NM_CUSTOMDRAW)
		{
			NMLVCUSTOMDRAW* cd = reinterpret_cast<NMLVCUSTOMDRAW*>(lParam);
			if (cd->nmcd.dwDrawStage == CDDS_PREPAINT) { *pResult = CDRF_NOTIFYITEMDRAW; return TRUE; }
			if (cd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT)
			{
				const int i = static_cast<int>(cd->nmcd.dwItemSpec);
				if (i >= 0 && i < static_cast<int>(m_view.size()))
				{
					const COLORREF c = LevelColor(m_view[i]->level, !(IS_LIGHT_THEME));
					cd->clrText = c == CLR_DEFAULT ? m_text : c;   // the Level column says it in words too
				}
				*pResult = CDRF_DODEFAULT;
				return TRUE;
			}
		}
		if (hdr->code == NM_DBLCLK)
		{
			const CString p = SelectedPath();
			if (!p.IsEmpty()) { if (PathUtils::IsDirectory(p)) PathUtils::OpenFileSystem(p); else AppUtils::CreateDocumentFromFile(p); }
			return TRUE;
		}
	}
	return CWnd::OnNotify(wParam, lParam, pResult);
}

BOOL COutputPanel::PreTranslateMessage(MSG* pMsg)
{
	if (m_tips.GetSafeHwnd()) m_tips.RelayEvent(pMsg);
	if (pMsg->message == WM_KEYDOWN)
	{
		const bool bCtrl = (::GetKeyState(VK_CONTROL) & 0x8000) != 0;
		const bool bShift = (::GetKeyState(VK_SHIFT) & 0x8000) != 0;
		const bool bInList = pMsg->hwnd == m_list.GetSafeHwnd();
		if (bCtrl && pMsg->wParam == 'F') { FocusSearch(); return TRUE; }
		if (pMsg->wParam == VK_F3) { SelectNextMatch(!bShift); return TRUE; }
		if (bInList && bCtrl && pMsg->wParam == 'C') { CopyToClipboard(SelectedText(false)); return TRUE; }
		if (bInList && bCtrl && pMsg->wParam == 'A') { m_list.SetItemState(-1, LVIS_SELECTED, LVIS_SELECTED); return TRUE; }
		if (pMsg->hwnd == m_search.GetSafeHwnd() && pMsg->wParam == VK_ESCAPE) { m_search.SetWindowText(_T("")); return TRUE; }
	}
	return CWnd::PreTranslateMessage(pMsg);
}

// ============================================================================================== dock pane

IMPLEMENT_DYNCREATE(CMessagePane, CDockPaneBase)

CMessagePane::CMessagePane() {}
CMessagePane::~CMessagePane() {}

BEGIN_MESSAGE_MAP(CMessagePane, CDockPaneBase)
	ON_WM_CREATE()
	ON_WM_SIZE()
	ON_WM_SETFOCUS()
	ON_MESSAGE(UMW_DOCK_PANE_UPDATE, &CMessagePane::OnDockPaneUpdate)
END_MESSAGE_MAP()

LRESULT CMessagePane::OnDockPaneUpdate(WPARAM wParam, LPARAM)
{
	if (LOWORD(wParam) == MAIN_FRAME_UPDATE_MSG::MAIN_FRAME_UPDATE_ALL_DOCKPANE && HIWORD(wParam) == MAIN_FRAME_UPDATE_HINT::MAIN_FRAME_UPDATE_HINT_SETTING_CHANGED)
		UpdateUIVisual();
	return 0L;
}

void CMessagePane::UpdateUIVisual()
{
	m_panel.ApplySettings();
}

int CMessagePane::OnCreate(LPCREATESTRUCT lpCreateStruct)
{
	if (CDockPaneBase::OnCreate(lpCreateStruct) == -1) return -1;
	if (!m_panel.CreatePanel(this)) return -1;
	AdjustLayout();
	return 0;
}

void CMessagePane::OnSize(UINT nType, int cx, int cy)
{
	CDockPaneBase::OnSize(nType, cx, cy);
	if (m_panel.GetSafeHwnd()) m_panel.SetWindowPos(nullptr, 0, 0, cx, cy, SWP_NOMOVE | SWP_NOACTIVATE | SWP_NOZORDER);
}

void CMessagePane::OnSetFocus(CWnd* pOldWnd)
{
	CDockPaneBase::OnSetFocus(pOldWnd);
	if (m_panel.GetSafeHwnd()) m_panel.SetFocus();
}
