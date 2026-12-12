/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "resource.h"
#include "FileInfoDlg.h"
#include "EditorDoc.h"
#include "EditorView.h"
#include "ImageDoc.h"
#include "PdfDoc.h"
#include "PdfView.h"
#include "MediaDoc.h"
#include "AppUtil.h"
#include "Log.h"
#include <aclapi.h>
#include <bcrypt.h>
#include <wincodec.h>
#include <shlobj.h>

#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "windowscodecs.lib")

namespace
{
	const LPCTSTR kGroupNames[] = { _T("General"), _T("Size"), _T("Dates"), _T("Attributes"), _T("Content"), _T("Checksums") };

	CString Number(ULONGLONG n)
	{
		CString digits;
		digits.Format(_T("%I64u"), n);
		NUMBERFMTW fmt = {};
		WCHAR sep[8] = L",", dec[8] = L".";
		::GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_STHOUSAND, sep, 8);
		::GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_SDECIMAL, dec, 8);
		fmt.NumDigits = 0; fmt.Grouping = 3; fmt.lpThousandSep = sep; fmt.lpDecimalSep = dec;
		WCHAR out[64] = {};
		if (::GetNumberFormatEx(LOCALE_NAME_USER_DEFAULT, 0, digits, &fmt, out, 64) > 0) return out;
		return digits;
	}

	CString Bytes(ULONGLONG n)
	{
		WCHAR friendly[64] = {};
		::StrFormatByteSizeEx(n, SFBS_FLAGS_ROUND_TO_NEAREST_DISPLAYED_DIGIT, friendly, 64);
		CString s;
		if (n < 1024) s.Format(_T("%s bytes"), (LPCTSTR)Number(n));
		else s.Format(_T("%s (%s bytes)"), friendly, (LPCTSTR)Number(n));
		return s;
	}

	CString Time(const FILETIME& ft)
	{
		if (ft.dwLowDateTime == 0 && ft.dwHighDateTime == 0) return _T("(unknown)");
		SYSTEMTIME utc = {}, local = {};
		if (!::FileTimeToSystemTime(&ft, &utc) || !::SystemTimeToTzSpecificLocalTime(NULL, &utc, &local)) return _T("(unknown)");
		WCHAR date[128] = {}, time[64] = {};
		::GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_LONGDATE, &local, NULL, date, 128, NULL);
		::GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &local, NULL, time, 64);
		return CString(date) + _T(", ") + time;
	}

	CString OwnerOf(const CString& path)
	{
		PSID pOwner = NULL;
		PSECURITY_DESCRIPTOR pSD = NULL;
		if (::GetNamedSecurityInfoW(path, SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION, &pOwner, NULL, NULL, NULL, &pSD) != ERROR_SUCCESS) return _T("");
		WCHAR name[256] = {}, domain[256] = {};
		DWORD cchName = 256, cchDomain = 256;
		SID_NAME_USE use;
		CString owner;
		if (::LookupAccountSidW(NULL, pOwner, name, &cchName, domain, &cchDomain, &use))
			owner = domain[0] ? CString(domain) + _T("\\") + name : CString(name);
		::LocalFree(pSD);
		return owner;
	}

	// MD5, SHA-1 and SHA-256 of a file, read once
	bool HashFile(const CString& path, CString out[3])
	{
		const LPCWSTR algs[3] = { BCRYPT_MD5_ALGORITHM, BCRYPT_SHA1_ALGORITHM, BCRYPT_SHA256_ALGORITHM };
		BCRYPT_ALG_HANDLE hAlg[3] = {};
		BCRYPT_HASH_HANDLE hHash[3] = {};
		bool ok = true;
		for (int i = 0; i < 3 && ok; ++i)
			ok = BCRYPT_SUCCESS(::BCryptOpenAlgorithmProvider(&hAlg[i], algs[i], NULL, 0)) && BCRYPT_SUCCESS(::BCryptCreateHash(hAlg[i], &hHash[i], NULL, 0, NULL, 0, 0));
		HANDLE hFile = ok ? ::CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL) : INVALID_HANDLE_VALUE;
		ok = ok && hFile != INVALID_HANDLE_VALUE;
		std::vector<BYTE> buffer(1 << 20);
		DWORD nRead = 0;
		while (ok && ::ReadFile(hFile, buffer.data(), static_cast<DWORD>(buffer.size()), &nRead, NULL) && nRead > 0)
			for (int i = 0; i < 3; ++i) ok = ok && BCRYPT_SUCCESS(::BCryptHashData(hHash[i], buffer.data(), nRead, 0));
		if (hFile != INVALID_HANDLE_VALUE) ::CloseHandle(hFile);
		for (int i = 0; i < 3; ++i)
		{
			if (ok)
			{
				BYTE digest[32] = {};
				const ULONG len = i == 0 ? 16 : i == 1 ? 20 : 32;
				ok = BCRYPT_SUCCESS(::BCryptFinishHash(hHash[i], digest, len, 0));
				for (ULONG k = 0; k < len && ok; ++k) out[i].AppendFormat(_T("%02x"), digest[k]);
			}
			if (hHash[i]) ::BCryptDestroyHash(hHash[i]);
			if (hAlg[i]) ::BCryptCloseAlgorithmProvider(hAlg[i], 0);
		}
		return ok;
	}

	bool IsWordChar(wchar_t c) { return c == L'_' || ::IsCharAlphaNumericW(c); }

	void CopyText(HWND hOwner, const CString& text)
	{
		if (!::OpenClipboard(hOwner)) return;
		::EmptyClipboard();
		const size_t bytes = (static_cast<size_t>(text.GetLength()) + 1) * sizeof(WCHAR);
		HGLOBAL hMem = ::GlobalAlloc(GMEM_MOVEABLE, bytes);
		if (hMem)
		{
			memcpy(::GlobalLock(hMem), static_cast<LPCWSTR>(text), bytes);
			::GlobalUnlock(hMem);
			if (!::SetClipboardData(CF_UNICODETEXT, hMem)) ::GlobalFree(hMem);
		}
		::CloseClipboard();
	}
}

CFileInfoDlg::CFileInfoDlg(CDocument* pDoc, CWnd* pParent)
	: CDlgBase(IDD_FILE_INFO, pParent), m_pDoc(pDoc)
{
	if (m_pDoc) m_strPath = m_pDoc->GetPathName();
}

void CFileInfoDlg::DoDataExchange(CDataExchange* pDX)
{
	CDlgBase::DoDataExchange(pDX);
	DDX_Control(pDX, IDC_FILE_INFO_LIST, m_List);
}

BEGIN_MESSAGE_MAP(CFileInfoDlg, CDlgBase)
	ON_WM_SIZE()
	ON_WM_GETMINMAXINFO()
	ON_BN_CLICKED(IDC_FILE_INFO_COPY, &CFileInfoDlg::OnCopyAll)
	ON_BN_CLICKED(IDC_FILE_INFO_FOLDER, &CFileInfoDlg::OnOpenFolder)
	ON_BN_CLICKED(IDC_FILE_INFO_PROPERTIES, &CFileInfoDlg::OnWindowsProperties)
	ON_BN_CLICKED(IDC_FILE_INFO_HASH, &CFileInfoDlg::OnChecksums)
	ON_NOTIFY(LVN_KEYDOWN, IDC_FILE_INFO_LIST, &CFileInfoDlg::OnListKeyDown)
	ON_NOTIFY(NM_DBLCLK, IDC_FILE_INFO_LIST, &CFileInfoDlg::OnListDblClk)
END_MESSAGE_MAP()

BOOL CFileInfoDlg::OnInitDialog()
{
	CDlgBase::OnInitDialog();
	SetIcon(AfxGetApp()->LoadIcon(IDR_MAINFRAME), FALSE);
	SetWindowText(_T("File Information - ") + CString(::PathFindFileName(m_strPath)));
	CRect rc;
	GetWindowRect(rc);
	m_MinSize = rc.Size();

	m_List.SetExtendedStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_INFOTIP | LVS_EX_LABELTIP);
	::SetWindowTheme(m_List.m_hWnd, L"Explorer", NULL);
	m_List.InsertColumn(0, _T("Property"), LVCFMT_LEFT, ::MulDiv(150, ::GetDpiForWindow(m_hWnd), 96));
	m_List.InsertColumn(1, _T("Value"), LVCFMT_LEFT, 300);
	m_List.EnableGroupView(TRUE);

	CWaitCursor wait;
	Collect();
	FillList();
	Layout();
	ApplyTheme(); // the controls are created here, after CDlgBase::OnInitDialog themed the (empty) template
	return TRUE;
}

void CFileInfoDlg::Add(int group, LPCTSTR name, const CString& value)
{
	if (value.IsEmpty()) return;
	m_Rows.push_back({ group, name, value });
}

void CFileInfoDlg::Collect()
{
	m_Rows.clear();
	CollectFile();
	CollectContent();
}

void CFileInfoDlg::CollectFile()
{
	const CString& path = m_strPath;
	Add(GENERAL, _T("Name"), ::PathFindFileName(path));
	CString folder(path);
	::PathRemoveFileSpec(folder.GetBuffer());
	folder.ReleaseBuffer();
	Add(GENERAL, _T("Folder"), folder);
	Add(GENERAL, _T("Full path"), path);
	SHFILEINFO sfi = {};
	if (::SHGetFileInfo(path, 0, &sfi, sizeof(sfi), SHGFI_TYPENAME)) Add(GENERAL, _T("Type"), sfi.szTypeName);
	CString ext = ::PathFindExtension(path);
	Add(GENERAL, _T("Extension"), ext.IsEmpty() ? CString(_T("(none)")) : ext);
	CString tab;
	if (m_pDoc && m_pDoc->IsKindOf(RUNTIME_CLASS(CEditorDoc))) tab = _T("Text editor");
	else if (m_pDoc && m_pDoc->IsKindOf(RUNTIME_CLASS(CImageDoc))) tab = _T("Image viewer");
	else if (m_pDoc && m_pDoc->IsKindOf(RUNTIME_CLASS(CPdfDoc))) tab = _T("PDF viewer");
	else if (m_pDoc && m_pDoc->IsKindOf(RUNTIME_CLASS(CMediaDoc))) tab = _T("Media player");
	Add(GENERAL, _T("Opened in"), tab);
	WCHAR volume[MAX_PATH] = {}, fs[64] = {}, label[MAX_PATH] = {};
	if (::GetVolumePathNameW(path, volume, MAX_PATH))
	{
		CString strVolume(volume);
		if (::GetVolumeInformationW(volume, label, MAX_PATH, NULL, NULL, NULL, fs, 64))
			strVolume.AppendFormat(_T("  (%s%s%s)"), label, label[0] ? _T(", ") : _T(""), fs);
		Add(GENERAL, _T("Drive"), strVolume);
	}
	Add(GENERAL, _T("Owner"), OwnerOf(path));

	WIN32_FILE_ATTRIBUTE_DATA fad = {};
	if (!::GetFileAttributesEx(path, GetFileExInfoStandard, &fad))
	{
		Add(GENERAL, _T("Status"), _T("The file cannot be read."));
		return;
	}
	const ULONGLONG size = (static_cast<ULONGLONG>(fad.nFileSizeHigh) << 32) | fad.nFileSizeLow;
	Add(SIZE, _T("Size"), Bytes(size));
	DWORD high = 0;
	const DWORD low = ::GetCompressedFileSizeW(path, &high);
	if (low != INVALID_FILE_SIZE || ::GetLastError() == NO_ERROR)
	{
		ULONGLONG onDisk = (static_cast<ULONGLONG>(high) << 32) | low;
		DWORD sectorsPerCluster = 0, bytesPerSector = 0, freeClusters = 0, totalClusters = 0;
		if (volume[0] && ::GetDiskFreeSpaceW(volume, &sectorsPerCluster, &bytesPerSector, &freeClusters, &totalClusters))
		{
			const ULONGLONG cluster = static_cast<ULONGLONG>(sectorsPerCluster) * bytesPerSector;
			if (cluster) onDisk = (onDisk + cluster - 1) / cluster * cluster;
		}
		Add(SIZE, _T("Size on disk"), Bytes(onDisk));
	}

	Add(DATES, _T("Created"), Time(fad.ftCreationTime));
	Add(DATES, _T("Modified"), Time(fad.ftLastWriteTime));
	Add(DATES, _T("Accessed"), Time(fad.ftLastAccessTime));

	const DWORD a = fad.dwFileAttributes;
	Add(ATTRIBUTES, _T("Read-only"), (a & FILE_ATTRIBUTE_READONLY) ? _T("Yes") : _T("No"));
	Add(ATTRIBUTES, _T("Hidden"), (a & FILE_ATTRIBUTE_HIDDEN) ? _T("Yes") : _T("No"));
	Add(ATTRIBUTES, _T("System"), (a & FILE_ATTRIBUTE_SYSTEM) ? _T("Yes") : _T("No"));
	Add(ATTRIBUTES, _T("Ready for archiving"), (a & FILE_ATTRIBUTE_ARCHIVE) ? _T("Yes") : _T("No"));
	CString other;
	if (a & FILE_ATTRIBUTE_COMPRESSED) other += _T("Compressed, ");
	if (a & FILE_ATTRIBUTE_ENCRYPTED) other += _T("Encrypted, ");
	if (a & FILE_ATTRIBUTE_SPARSE_FILE) other += _T("Sparse, ");
	if (a & FILE_ATTRIBUTE_REPARSE_POINT) other += _T("Link (reparse point), ");
	if (a & (FILE_ATTRIBUTE_OFFLINE | FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS)) other += _T("Online only (cloud file), ");
	if (a & FILE_ATTRIBUTE_TEMPORARY) other += _T("Temporary, ");
	other.TrimRight(_T(", "));
	Add(ATTRIBUTES, _T("Other"), other);
	HANDLE h = ::CreateFileW(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
	if (h != INVALID_HANDLE_VALUE)
	{
		BY_HANDLE_FILE_INFORMATION info = {};
		if (::GetFileInformationByHandle(h, &info) && info.nNumberOfLinks > 1) Add(ATTRIBUTES, _T("Hard links"), Number(info.nNumberOfLinks));
		::CloseHandle(h);
	}
}

void CFileInfoDlg::CollectContent()
{
	if (!m_pDoc) return;
	if (m_pDoc->IsKindOf(RUNTIME_CLASS(CEditorDoc)))
	{
		CEditorDoc* pDoc = static_cast<CEditorDoc*>(m_pDoc);
		CEditorView* pView = pDoc->GetEditorView();
		CEditorCtrl* pEditor = pView ? pView->GetEditorCtrl() : NULL;
		if (!pEditor) return;
		Add(CONTENT, _T("Language"), pView->DetectCurrentDocLanguage());
		Add(CONTENT, _T("Encoding"), pEditor->GetEncodingName());
		Add(CONTENT, _T("Line endings"), pEditor->GetEOLName());
		CString text;
		pEditor->GetText(text);
		ULONGLONG chars = 0, nonSpace = 0, words = 0, blank = 0, longest = 0, longestLine = 1, lineLen = 0, line = 1;
		bool inWord = false, lineHasText = false;
		auto endLine = [&]()
		{
			if (!lineHasText) ++blank;
			if (lineLen > longest) { longest = lineLen; longestLine = line; }
			lineLen = 0; lineHasText = false; ++line;
		};
		const int n = text.GetLength();
		for (int i = 0; i < n; ++i)
		{
			const wchar_t c = text[i];
			if (c == L'\r' || c == L'\n')
			{
				if (c == L'\r' && i + 1 < n && text[i + 1] == L'\n') ++i;
				endLine();
				inWord = false;
				continue;
			}
			if (IS_LOW_SURROGATE(c)) continue; // one character with the high surrogate before it
			++chars; ++lineLen;
			if (!::iswspace(c)) { ++nonSpace; lineHasText = true; }
			const bool w = IsWordChar(c) || IS_HIGH_SURROGATE(c) || (inWord && c == L'\'' && i + 1 < n && IsWordChar(text[i + 1]));
			if (w && !inWord) ++words;
			inWord = w;
		}
		endLine();
		Add(CONTENT, _T("Lines"), Number(line - 1));
		Add(CONTENT, _T("Blank lines"), Number(blank));
		CString strLongest;
		strLongest.Format(_T("%s characters (line %s)"), (LPCTSTR)Number(longest), (LPCTSTR)Number(longestLine));
		Add(CONTENT, _T("Longest line"), strLongest);
		Add(CONTENT, _T("Words"), Number(words));
		Add(CONTENT, _T("Characters"), Number(chars));
		Add(CONTENT, _T("Characters (no spaces)"), Number(nonSpace));
		Add(CONTENT, _T("Unsaved changes"), pDoc->IsModified() ? _T("Yes") : _T("No"));
		Add(CONTENT, _T("Read-only in VinaText"), pEditor->IsReadOnlyEditor() ? _T("Yes") : _T("No"));
	}
	else if (m_pDoc->IsKindOf(RUNTIME_CLASS(CImageDoc)))
	{
		CComPtr<IWICImagingFactory> wic;
		CComPtr<IWICBitmapDecoder> decoder;
		CComPtr<IWICBitmapFrameDecode> frame;
		UINT w = 0, h = 0, frames = 0;
		if (SUCCEEDED(wic.CoCreateInstance(CLSID_WICImagingFactory)) &&
			SUCCEEDED(wic->CreateDecoderFromFilename(m_strPath, NULL, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder)) &&
			SUCCEEDED(decoder->GetFrame(0, &frame)) && SUCCEEDED(frame->GetSize(&w, &h)))
		{
			CString s;
			s.Format(_T("%u x %u pixels"), w, h);
			Add(CONTENT, _T("Dimensions"), s);
			double dpiX = 0, dpiY = 0;
			if (SUCCEEDED(frame->GetResolution(&dpiX, &dpiY)) && dpiX > 0)
			{
				s.Format(_T("%.0f x %.0f dpi"), dpiX, dpiY);
				Add(CONTENT, _T("Resolution"), s);
			}
			if (SUCCEEDED(decoder->GetFrameCount(&frames)) && frames > 1) Add(CONTENT, _T("Frames"), Number(frames));
			CComPtr<IWICBitmapDecoderInfo> info;
			WCHAR name[128] = {};
			UINT cch = 0;
			if (SUCCEEDED(decoder->GetDecoderInfo(&info)) && SUCCEEDED(info->GetFriendlyName(128, name, &cch))) Add(CONTENT, _T("Format"), name);
		}
	}
	else if (m_pDoc->IsKindOf(RUNTIME_CLASS(CPdfDoc)))
	{
		CPdfView* pView = static_cast<CPdfDoc*>(m_pDoc)->GetPdfView();
		if (pView && pView->PageCount() > 0) Add(CONTENT, _T("Pages"), Number(pView->PageCount()));
	}
}

void CFileInfoDlg::FillList()
{
	m_List.SetRedraw(FALSE);
	m_List.DeleteAllItems();
	m_List.RemoveAllGroups();
	for (int g = 0; g < GROUP_COUNT; ++g)
	{
		if (std::none_of(m_Rows.begin(), m_Rows.end(), [g](const Row& r) { return r.group == g; })) continue;
		LVGROUP lg = { sizeof(LVGROUP) };
		lg.mask = LVGF_HEADER | LVGF_GROUPID;
		lg.pszHeader = const_cast<LPWSTR>(kGroupNames[g]);
		lg.iGroupId = g;
		m_List.InsertGroup(g, &lg);
	}
	int i = 0;
	for (const auto& r : m_Rows)
	{
		LVITEM item = {};
		item.mask = LVIF_TEXT | LVIF_GROUPID;
		item.iItem = i;
		item.iGroupId = r.group;
		item.pszText = const_cast<LPTSTR>(static_cast<LPCTSTR>(r.name));
		m_List.InsertItem(&item);
		m_List.SetItemText(i++, 1, r.value);
	}
	m_List.SetRedraw(TRUE);
	m_List.Invalidate();
}

void CFileInfoDlg::Layout()
{
	if (!m_List.m_hWnd) return;
	CRect rc;
	GetClientRect(rc);
	CRect unit(0, 0, 7, 14); // margin and button height in dialog units
	MapDialogRect(unit);
	const int margin = unit.right, buttonH = unit.bottom, gap = margin / 2;
	const int y = rc.bottom - margin - buttonH;
	int x = margin;
	for (UINT id : { IDC_FILE_INFO_COPY, IDC_FILE_INFO_FOLDER, IDC_FILE_INFO_PROPERTIES, IDC_FILE_INFO_HASH })
	{
		CWnd* p = GetDlgItem(id);
		CRect b;
		p->GetWindowRect(b);
		p->MoveWindow(x, y, b.Width(), buttonH);
		x += b.Width() + gap;
	}
	CWnd* pClose = GetDlgItem(IDCANCEL);
	CRect b;
	pClose->GetWindowRect(b);
	pClose->MoveWindow(rc.right - margin - b.Width(), y, b.Width(), buttonH);
	m_List.MoveWindow(margin, margin, rc.Width() - 2 * margin, y - 2 * margin + gap);
	CRect lc;
	m_List.GetClientRect(lc);
	m_List.SetColumnWidth(1, max(100, lc.Width() - m_List.GetColumnWidth(0)));
	Invalidate();
}

void CFileInfoDlg::OnSize(UINT nType, int cx, int cy)
{
	CDlgBase::OnSize(nType, cx, cy);
	if (nType != SIZE_MINIMIZED) Layout();
}

void CFileInfoDlg::OnGetMinMaxInfo(MINMAXINFO* lpMMI)
{
	if (m_MinSize.cx) lpMMI->ptMinTrackSize = CPoint(m_MinSize.cx, m_MinSize.cy * 2 / 3);
	CDlgBase::OnGetMinMaxInfo(lpMMI);
}

CString CFileInfoDlg::GetAllText() const
{
	CString out;
	int last = -1;
	for (const auto& r : m_Rows)
	{
		if (r.group != last)
		{
			if (last != -1) out += _T("\r\n");
			out += CString(_T("[")) + kGroupNames[r.group] + _T("]\r\n");
			last = r.group;
		}
		out += r.name + _T(": ") + r.value + _T("\r\n");
	}
	return out;
}

void CFileInfoDlg::OnCopyAll()
{
	CString header = _T("File Information - ") + m_strPath + _T("\r\n\r\n");
	CopyText(m_hWnd, header + GetAllText());
}

void CFileInfoDlg::CopySelected()
{
	CString out;
	for (POSITION pos = m_List.GetFirstSelectedItemPosition(); pos;)
	{
		const int i = m_List.GetNextSelectedItem(pos);
		if (!out.IsEmpty()) out += _T("\r\n");
		out += m_List.GetItemText(i, 1);
	}
	if (!out.IsEmpty()) CopyText(m_hWnd, out);
}

void CFileInfoDlg::OnListKeyDown(NMHDR* pNMHDR, LRESULT* pResult)
{
	const NMLVKEYDOWN* pKey = reinterpret_cast<NMLVKEYDOWN*>(pNMHDR);
	if (pKey->wVKey == 'C' && (::GetKeyState(VK_CONTROL) & 0x8000)) CopySelected();
	else if (pKey->wVKey == 'A' && (::GetKeyState(VK_CONTROL) & 0x8000)) m_List.SetItemState(-1, LVIS_SELECTED, LVIS_SELECTED);
	*pResult = 0;
}

void CFileInfoDlg::OnListDblClk(NMHDR* /*pNMHDR*/, LRESULT* pResult)
{
	CopySelected(); // the value of the row
	*pResult = 0;
}

void CFileInfoDlg::OnOpenFolder()
{
	PIDLIST_ABSOLUTE pidl = ::ILCreateFromPathW(m_strPath);
	if (pidl)
	{
		::SHOpenFolderAndSelectItems(pidl, 0, NULL, 0);
		::ILFree(pidl);
	}
}

void CFileInfoDlg::OnWindowsProperties()
{
	::SHObjectProperties(m_hWnd, SHOP_FILEPATH, m_strPath, NULL);
}

void CFileInfoDlg::OnChecksums()
{
	if (m_bChecksums) return;
	CWaitCursor wait;
	CString hash[3];
	if (HashFile(m_strPath, hash))
	{
		Add(CHECKSUMS, _T("MD5"), hash[0]);
		Add(CHECKSUMS, _T("SHA-1"), hash[1]);
		Add(CHECKSUMS, _T("SHA-256"), hash[2]);
	}
	else Add(CHECKSUMS, _T("Status"), _T("The file cannot be read."));
	m_bChecksums = TRUE;
	GetDlgItem(IDC_FILE_INFO_HASH)->EnableWindow(FALSE);
	FillList();
	m_List.EnsureVisible(m_List.GetItemCount() - 1, FALSE);
}
