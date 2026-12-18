/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "ExplorerHoverCard.h"
#include "AppTheme.h"
#include "AppUtil.h"
#include "IconManager.h"
#include "BaseDoc.h"
#include <dwmapi.h>
#include <shlwapi.h>

namespace
{
	const int ICON_SIZE = 32, PAD = 12, VALUE_MAX = 380, CARD_MIN = 260;
	const DWORD COUNT_LIMIT = 10000, COUNT_MS = 120;   // counting what a folder contains stops there

	COLORREF Blend(COLORREF a, COLORREF b, double t)
	{
		return RGB(GetRValue(a) + (GetRValue(b) - GetRValue(a)) * t, GetGValue(a) + (GetGValue(b) - GetGValue(a)) * t,
			GetBValue(a) + (GetBValue(b) - GetBValue(a)) * t);
	}

	// 1234567 -> "1,234,567" (the digit grouping of the user's locale)
	CString Grouped(ULONGLONG n)
	{
		TCHAR sep[8] = _T(",");
		::GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_STHOUSAND, sep, _countof(sep));
		CString digits;
		digits.Format(_T("%I64u"), n);
		CString out;
		for (int i = 0; i < digits.GetLength(); ++i)
		{
			if (i > 0 && (digits.GetLength() - i) % 3 == 0) out += sep;
			out += digits[i];
		}
		return out;
	}

	// "1.17 MB (1,234,567 bytes)"
	CString SizeText(ULONGLONG bytes)
	{
		if (bytes < 1024) return Loc::F("common.bytes", L"{1} {1|byte|bytes}", Loc::Arg(bytes, Grouped(bytes).GetString()));
		WCHAR s[64] = {};
		::StrFormatByteSizeEx(bytes, SFBS_FLAGS_TRUNCATE_UNDISPLAYED_DECIMAL_DIGITS, s, _countof(s));
		return Loc::F("common.size_bytes", L"{1} ({2} {2|byte|bytes})", s, Loc::Arg(bytes, Grouped(bytes).GetString()));
	}

	// "5 December 2026, 10:42 (2 hours ago)"
	CString TimeText(const FILETIME& ft)
	{
		SYSTEMTIME utc = {}, local = {};
		if (!::FileTimeToSystemTime(&ft, &utc) || !::SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local)) return CString();
		TCHAR date[64] = {}, time[32] = {};
		::GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &local, L"d MMMM yyyy", date, _countof(date), nullptr);
		::GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &local, nullptr, time, _countof(time));
		CString s;
		s.Format(_T("%s, %s"), date, time);
		FILETIME now;
		::GetSystemTimeAsFileTime(&now);
		ULARGE_INTEGER a, b;
		a.LowPart = ft.dwLowDateTime; a.HighPart = ft.dwHighDateTime;
		b.LowPart = now.dwLowDateTime; b.HighPart = now.dwHighDateTime;
		if (b.QuadPart >= a.QuadPart)
		{
			const ULONGLONG minutes = (b.QuadPart - a.QuadPart) / (10000000ULL * 60);
			CString ago;
			if (minutes < 1) ago = Loc::T("explorer.just_now", L"just now");
			else if (minutes < 60) ago = Loc::F("explorer.minutes_ago", L"{1} {1|minute|minutes} ago", minutes);
			else if (minutes < 60 * 24) ago = Loc::F("explorer.hours_ago", L"{1} {1|hour|hours} ago", minutes / 60);
			else if (minutes < 60 * 24 * 31) ago = minutes / (60 * 24) == 1 ? CString(_T("yesterday")) : CString(Loc::F("explorer.days_ago", L"{1} {1|day|days} ago", minutes / (60 * 24)));
			if (!ago.IsEmpty()) s += _T("  (") + ago + _T(")");
		}
		return s;
	}

	// the attributes worth telling (not "archive", which nearly every file has)
	CString AttributeText(DWORD a)
	{
		const std::pair<DWORD, LPCTSTR> names[] = {
			{ FILE_ATTRIBUTE_READONLY, Loc::T("common.read_only", L"Read-only") }, { FILE_ATTRIBUTE_HIDDEN, Loc::T("explorer.hidden", L"Hidden") },
			{ FILE_ATTRIBUTE_SYSTEM, Loc::T("explorer.system", L"System") }, { FILE_ATTRIBUTE_COMPRESSED, Loc::T("explorer.compressed", L"Compressed") },
			{ FILE_ATTRIBUTE_ENCRYPTED, Loc::T("common.encrypted", L"Encrypted") }, { FILE_ATTRIBUTE_REPARSE_POINT, Loc::T("explorer.link", L"Link") },
			{ FILE_ATTRIBUTE_OFFLINE, Loc::T("explorer.offline", L"Offline") }, { FILE_ATTRIBUTE_TEMPORARY, Loc::T("explorer.temporary", L"Temporary") },
			{ FILE_ATTRIBUTE_SPARSE_FILE, Loc::T("explorer.sparse", L"Sparse") } };
		CString s;
		for (const auto& n : names)
			if (a & n.first) s += (s.IsEmpty() ? _T("") : _T(", ")) + CString(n.second);
		return s;
	}

	// the type name Windows gives (as File Explorer shows it); VinaText's own list of formats only when Windows has none
	CString TypeName(const CString& strPath, DWORD attributes)
	{
		SHFILEINFO info = {};
		if (::SHGetFileInfo(strPath, attributes, &info, sizeof(info), SHGFI_TYPENAME | SHGFI_USEFILEATTRIBUTES) && info.szTypeName[0])
			return info.szTypeName;
		if (!(attributes & FILE_ATTRIBUTE_DIRECTORY))
		{
			const CString ext = ::PathFindExtension(strPath);
			const CString known = ext.IsEmpty() ? CString() : AppUtils::GetFileFormatDescription(ext.Mid(1));
			if (!known.IsEmpty() && known != Loc::T("explorer.normal_file", L"Normal File")) return known;
		}
		return (attributes & FILE_ATTRIBUTE_DIRECTORY) ? Loc::T("common.folder", L"Folder") : Loc::T("common.file", L"File");
	}

	// "12 files, 3 folders"; stops after COUNT_LIMIT items or COUNT_MS milliseconds
	CString ContentsText(const CString& strFolder)
	{
		CString pattern = strFolder;
		if (pattern.Right(1) != _T("\\")) pattern += _T("\\");
		pattern += _T("*");
		WIN32_FIND_DATA fd = {};
		HANDLE h = ::FindFirstFileEx(pattern, FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
		if (h == INVALID_HANDLE_VALUE) return ::GetLastError() == ERROR_ACCESS_DENIED ? Loc::T("explorer.no_access", L"No access") : Loc::T("explorer.empty", L"Empty");
		const ULONGLONG start = ::GetTickCount64();
		DWORD files = 0, folders = 0;
		bool complete = true;
		do
		{
			if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
			{
				if (_tcscmp(fd.cFileName, _T(".")) && _tcscmp(fd.cFileName, _T(".."))) ++folders;
			}
			else ++files;
			if (files + folders >= COUNT_LIMIT || ::GetTickCount64() - start > COUNT_MS) { complete = false; break; }
		} while (::FindNextFile(h, &fd));
		::FindClose(h);
		if (!files && !folders) return Loc::T("explorer.empty", L"Empty");
		CString s;
		if (files) s = Loc::F("explorer.file_count", L"{1} {1|file|files}", Loc::Arg(files, Grouped(files).GetString()));
		if (folders) s += (files ? _T(", ") : _T("")) + Loc::F("common.folder_count", L"{1} {1|folder|folders}", Loc::Arg(folders, Grouped(folders).GetString()));
		return complete ? s : CString(Loc::F("explorer.more_than", L"More than {1}", s));
	}

	bool IsNetworkPath(const CString& strPath)
	{
		if (::PathIsUNC(strPath)) return true;
		if (strPath.GetLength() >= 2 && strPath[1] == _T(':'))
			return ::GetDriveType(strPath.Left(2) + _T("\\")) == DRIVE_REMOTE;
		return false;
	}
}

BEGIN_MESSAGE_MAP(CExplorerHoverCard, CWnd)
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_NCHITTEST()
	ON_WM_MOUSEACTIVATE()
END_MESSAGE_MAP()

CExplorerHoverCard::~CExplorerHoverCard()
{
	ReleaseIcon();
	if (m_hWnd) DestroyWindow();
}

void CExplorerHoverCard::ReleaseIcon()
{
	if (m_hIcon) ::DestroyIcon(m_hIcon);
	m_hIcon = nullptr;
}

void CExplorerHoverCard::Hide()
{
	if (m_hWnd && ::IsWindowVisible(m_hWnd)) ShowWindow(SW_HIDE);
}

void CExplorerHoverCard::CollectDrive(const CString& strRoot)
{
	const UINT type = ::GetDriveType(strRoot);
	const CString letter = strRoot.Left(2);
	switch (type)
	{
	case DRIVE_REMOVABLE: m_subtitle = Loc::T("explorer.removable_drive", L"Removable drive"); break;
	case DRIVE_REMOTE: m_subtitle = Loc::T("explorer.network_drive", L"Network drive"); break;
	case DRIVE_CDROM: m_subtitle = Loc::T("explorer.cd_dvd_drive", L"CD/DVD drive"); break;
	case DRIVE_RAMDISK: m_subtitle = Loc::T("explorer.ram_disk", L"RAM disk"); break;
	default: m_subtitle = Loc::T("explorer.local_disk", L"Local disk"); break;
	}
	m_title = m_subtitle + _T(" (") + letter + _T(")");
	if (type == DRIVE_REMOTE) return; // a disconnected network drive can take seconds to answer
	TCHAR label[MAX_PATH + 1] = {}, fileSystem[MAX_PATH + 1] = {};
	if (!::GetVolumeInformation(strRoot, label, _countof(label), nullptr, nullptr, nullptr, fileSystem, _countof(fileSystem)))
	{
		m_rows.push_back({ Loc::T("explorer.status", L"Status"), type == DRIVE_CDROM || type == DRIVE_REMOVABLE ? Loc::T("explorer.no_disc_or_media", L"No disc or media") : Loc::T("explorer.not_ready", L"Not ready"), false });
		return;
	}
	if (label[0]) m_title.Format(_T("%s (%s)"), label, letter.GetString());
	m_rows.push_back({ Loc::T("explorer.file_system", L"File system"), fileSystem, false });
	ULARGE_INTEGER freeToCaller = {}, total = {}, free = {};
	if (::GetDiskFreeSpaceEx(strRoot, &freeToCaller, &total, &free) && total.QuadPart)
	{
		WCHAR f[64] = {}, t[64] = {};
		::StrFormatByteSizeEx(free.QuadPart, SFBS_FLAGS_TRUNCATE_UNDISPLAYED_DECIMAL_DIGITS, f, _countof(f));
		::StrFormatByteSizeEx(total.QuadPart, SFBS_FLAGS_TRUNCATE_UNDISPLAYED_DECIMAL_DIGITS, t, _countof(t));
		m_rows.push_back({ Loc::T("explorer.free_space", L"Free space"), Loc::F("explorer.free_of", L"{1} free of {2}", CString(f), t), false });
		m_usage = 1.0 - static_cast<double>(free.QuadPart) / static_cast<double>(total.QuadPart);
	}
}

void CExplorerHoverCard::Collect(const CString& strPath)
{
	m_rows.clear();
	m_usage = -1;
	m_title = ::PathFindFileName(strPath);
	m_subtitle.Empty();
	CString path = strPath;
	if (path.GetLength() == 3 && path[1] == _T(':') && path[2] == _T('\\')) { CollectDrive(path); return; }
	if (path.GetLength() > 3 && path.Right(1) == _T("\\")) path.TrimRight(_T('\\'));
	CString parent = path;
	::PathRemoveFileSpec(parent.GetBuffer());
	parent.ReleaseBuffer();

	// a network location: no file system calls (an unreachable server would freeze the window)
	if (IsNetworkPath(path))
	{
		m_subtitle = Loc::T("explorer.network_location", L"Network location");
		m_rows.push_back({ Loc::T("common.location", L"Location"), parent, true });
		return;
	}
	WIN32_FILE_ATTRIBUTE_DATA data = {};
	if (!::GetFileAttributesEx(path, GetFileExInfoStandard, &data))
	{
		m_subtitle = Loc::T("explorer.not_found", L"Not found");
		m_rows.push_back({ Loc::T("common.location", L"Location"), parent, true });
		m_rows.push_back({ Loc::T("explorer.status", L"Status"), Loc::T("explorer.moved_or_deleted_refresh_the_tree_to_update", L"Moved or deleted. Refresh the tree to update it."), false });
		return;
	}
	const bool folder = (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
	m_subtitle = TypeName(path, data.dwFileAttributes);
	m_rows.push_back({ Loc::T("common.location", L"Location"), parent, true });
	if (folder) m_rows.push_back({ Loc::T("explorer.contains", L"Contains"), ContentsText(path), false });
	else
	{
		ULARGE_INTEGER size;
		size.LowPart = data.nFileSizeLow; size.HighPart = data.nFileSizeHigh;
		m_rows.push_back({ Loc::T("common.size", L"Size"), SizeText(size.QuadPart), false });
	}
	m_rows.push_back({ Loc::T("common.modified", L"Modified"), TimeText(data.ftLastWriteTime), false });
	m_rows.push_back({ Loc::T("common.created", L"Created"), TimeText(data.ftCreationTime), false });
	const CString attributes = AttributeText(data.dwFileAttributes);
	if (!attributes.IsEmpty()) m_rows.push_back({ Loc::T("common.attributes", L"Attributes"), attributes, false });
	if (!folder)
	{
		if (CDocument* pDoc = AppUtils::GetExistedDocument(path))
			m_rows.push_back({ Loc::T("explorer.in_vinatext", L"In VinaText"), pDoc->IsModified() ? Loc::T("explorer.open_with_unsaved_changes", L"Open, with unsaved changes") : Loc::T("explorer.open", L"Open"), false });
	}
}

void CExplorerHoverCard::Layout(CDC& dc)
{
	CFont* pOld = dc.SelectObject(&m_bold);
	const CSize title = dc.GetTextExtent(m_title.IsEmpty() ? CString(_T("X")) : m_title);
	dc.SelectObject(&m_font);
	m_lineHeight = dc.GetTextExtent(_T("Vg")).cy;
	m_titleHeight = title.cy;
	const CSize subtitle = dc.GetTextExtent(m_subtitle.IsEmpty() ? CString(_T("X")) : m_subtitle);
	int labelW = 0, valueW = 0;
	for (const Row& row : m_rows)
	{
		labelW = (std::max)(labelW, static_cast<int>(dc.GetTextExtent(row.label).cx));
		valueW = (std::max)(valueW, static_cast<int>(dc.GetTextExtent(row.value).cx));
	}
	dc.SelectObject(pOld);
	m_labelWidth = labelW + S(16);
	valueW = (std::min)(valueW, S(VALUE_MAX));
	const int headerTextW = (std::min)(static_cast<int>((std::max)(title.cx, subtitle.cx)), S(VALUE_MAX + 80));
	m_headerHeight = (std::max)(S(ICON_SIZE), m_titleHeight + S(2) + m_lineHeight);
	int width = (std::max)(S(ICON_SIZE) + S(10) + headerTextW, m_rows.empty() ? 0 : m_labelWidth + valueW);
	width = (std::max)(width + 2 * S(PAD), S(CARD_MIN));
	int height = S(PAD) + m_headerHeight + S(PAD);
	if (!m_rows.empty()) height += S(1) + S(10) + static_cast<int>(m_rows.size()) * (m_lineHeight + S(5)) - S(5) + S(2);
	if (m_usage >= 0) height += S(10) + S(6);
	if (!m_rows.empty()) height += S(PAD) - S(2);
	m_size = CSize(width, height);
}

void CExplorerHoverCard::ShowFor(CWnd* pTree, const CString& strPath, const CRect& rcItem)
{
	if (!pTree || strPath.IsEmpty()) return;
	m_dpi = static_cast<int>(IconMgr.SystemDpi());
	if (!m_hWnd)
	{
		const CString cls = ::AfxRegisterWndClass(CS_DROPSHADOW | CS_SAVEBITS, ::LoadCursor(nullptr, IDC_ARROW));
		if (!CreateEx(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, cls, _T(""), WS_POPUP, CRect(0, 0, 1, 1), pTree->GetTopLevelParent(), 0))
			return;
		const DWORD round = 3; // DWMWCP_ROUNDSMALL (Windows 11): small rounded corners
		::DwmSetWindowAttribute(m_hWnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &round, sizeof(round));
	}
	// the fonts of the tree: normal, and semibold for the name
	LOGFONT lf = {};
	if (CFont* pFont = pTree->GetFont()) pFont->GetLogFont(&lf);
	else ::GetObject(::GetStockObject(DEFAULT_GUI_FONT), sizeof(lf), &lf);
	if (m_font.GetSafeHandle()) m_font.DeleteObject();
	if (m_bold.GetSafeHandle()) m_bold.DeleteObject();
	m_font.CreateFontIndirect(&lf);
	lf.lfWeight = FW_SEMIBOLD;
	m_bold.CreateFontIndirect(&lf);

	Collect(strPath);

	// the icon of the item, in the colors of the card
	ReleaseIcon();
	const bool drive = strPath.GetLength() == 3 && strPath[1] == _T(':');
	const DWORD attributes = drive || IsNetworkPath(strPath) ? INVALID_FILE_ATTRIBUTES : ::GetFileAttributes(strPath);
	const bool folder = attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY);
	if (!drive && IconMgr.FileIcons() != Icons::FileIconMode::System)
	{
		const COLORREF back = ThemeMgr.IsHighContrast() ? ::GetSysColor(COLOR_INFOBK) : THEME_COLOR(TooltipBackground);
		if (const auto* image = IconMgr.GetFileIconImage(strPath, folder, S(ICON_SIZE), IconMgr.FileIcons(), back))
			if (HICON h = image->Icon()) m_hIcon = ::CopyIcon(h);
	}
	if (!m_hIcon)
	{
		SHFILEINFO info = {};
		const UINT flags = SHGFI_ICON | SHGFI_LARGEICON | (drive ? 0 : SHGFI_USEFILEATTRIBUTES);
		if (::SHGetFileInfo(strPath, folder ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL, &info, sizeof(info), flags))
			m_hIcon = info.hIcon;
	}

	CClientDC dc(this);
	Layout(dc);

	// below the item; above it when there is no room below; inside the screen
	MONITORINFO mi = { sizeof(mi) };
	::GetMonitorInfo(::MonitorFromRect(rcItem, MONITOR_DEFAULTTONEAREST), &mi);
	const CRect work(mi.rcWork);
	int x = rcItem.left, y = rcItem.bottom + S(6);
	if (y + m_size.cy > work.bottom) y = rcItem.top - S(6) - m_size.cy;
	x = (std::max)(static_cast<int>(work.left) + S(4), (std::min)(x, static_cast<int>(work.right - m_size.cx) - S(4)));
	y = (std::max)(static_cast<int>(work.top) + S(4), y);
	SetWindowPos(&wndTopMost, x, y, m_size.cx, m_size.cy, SWP_NOACTIVATE | SWP_SHOWWINDOW);
	Invalidate(FALSE);
	UpdateWindow();
}

void CExplorerHoverCard::OnPaint()
{
	CPaintDC paint(this);
	CRect rc;
	GetClientRect(&rc);
	CDC dc;
	dc.CreateCompatibleDC(&paint);
	CBitmap bmp;
	bmp.CreateCompatibleBitmap(&paint, rc.Width(), rc.Height());
	CBitmap* pOldBmp = dc.SelectObject(&bmp);

	const bool hc = ThemeMgr.IsHighContrast();
	const COLORREF back = hc ? ::GetSysColor(COLOR_INFOBK) : THEME_COLOR(TooltipBackground);
	const COLORREF text = hc ? ::GetSysColor(COLOR_INFOTEXT) : THEME_COLOR(TooltipForeground);
	const COLORREF border = hc ? ::GetSysColor(COLOR_WINDOWFRAME) : THEME_COLOR(TooltipBorder);
	const COLORREF secondary = hc ? text : Blend(text, back, 0.38);
	const COLORREF line = hc ? text : Blend(border, back, 0.35);

	dc.FillSolidRect(rc, back);
	CBrush frame(border);
	dc.FrameRect(rc, &frame);
	dc.SetBkMode(TRANSPARENT);

	// the header: the icon, the name and the type
	const int pad = S(PAD), iconSize = S(ICON_SIZE);
	int y = pad;
	if (m_hIcon) ::DrawIconEx(dc.GetSafeHdc(), pad, y + (m_headerHeight - iconSize) / 2, m_hIcon, iconSize, iconSize, 0, nullptr, DI_NORMAL);
	const int textX = pad + iconSize + S(10);
	const int textTop = y + (m_headerHeight - (m_titleHeight + S(2) + m_lineHeight)) / 2;
	CFont* pOldFont = dc.SelectObject(&m_bold);
	dc.SetTextColor(text);
	CRect r(textX, textTop, rc.right - pad, textTop + m_titleHeight);
	dc.DrawText(m_title, r, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
	dc.SelectObject(&m_font);
	dc.SetTextColor(secondary);
	r.SetRect(textX, r.bottom + S(2), rc.right - pad, r.bottom + S(2) + m_lineHeight);
	dc.DrawText(m_subtitle, r, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
	y += m_headerHeight + pad;

	// the details: a label column and a value column
	if (!m_rows.empty())
	{
		dc.FillSolidRect(pad, y, rc.Width() - 2 * pad, S(1), line);
		y += S(1) + S(10);
		for (const Row& row : m_rows)
		{
			dc.SetTextColor(secondary);
			CRect label(pad, y, pad + m_labelWidth, y + m_lineHeight);
			dc.DrawText(row.label, label, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
			dc.SetTextColor(text);
			CRect value(pad + m_labelWidth, y, rc.right - pad, y + m_lineHeight);
			dc.DrawText(row.value, value, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | (row.path ? DT_PATH_ELLIPSIS : DT_END_ELLIPSIS));
			y += m_lineHeight + S(5);
		}
		y += S(2) - S(5);
		// a drive: how full it is
		if (m_usage >= 0)
		{
			y += S(10);
			const CRect track(pad, y, rc.right - pad, y + S(6));
			const COLORREF fill = hc ? text : (m_usage >= 0.9 ? THEME_COLOR(Error) : THEME_COLOR(Accent));
			CBrush trackBrush(hc ? back : Blend(text, back, 0.82)), fillBrush(fill);
			CPen noPen(PS_NULL, 0, RGB(0, 0, 0));
			CPen* pOldPen = dc.SelectObject(&noPen);
			CBrush* pOldBrush = dc.SelectObject(&trackBrush);
			dc.RoundRect(track, CPoint(S(6), S(6)));
			CRect used(track);
			used.right = used.left + (std::max)(S(6), static_cast<int>(track.Width() * (std::min)(1.0, m_usage)));
			dc.SelectObject(&fillBrush);
			dc.RoundRect(used, CPoint(S(6), S(6)));
			if (hc) { CBrush b(text); dc.FrameRect(track, &b); }
			dc.SelectObject(pOldBrush);
			dc.SelectObject(pOldPen);
		}
	}
	dc.SelectObject(pOldFont);
	paint.BitBlt(0, 0, rc.Width(), rc.Height(), &dc, 0, 0, SRCCOPY);
	dc.SelectObject(pOldBmp);
}
