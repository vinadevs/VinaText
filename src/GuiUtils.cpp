/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "Log.h"
#include "GuiUtils.h"
#include "AppUtil.h"

//////////////////////////////////
// Editor UI utils

void GuiUtils::ShowToolTipOnScreen(HWND hwndTT, TOOLINFO ti, BOOL bShow, const CString & strText, int x, int y)
{
	if (bShow)
	{
		unsigned int uid = 0; // for ti initialization
							  // CREATE A TOOLTIP WINDOW
		hwndTT = CreateWindowEx(WS_EX_TOPMOST,
			TOOLTIPS_CLASS,
			NULL,
			TTS_NOPREFIX | TTS_ALWAYSTIP,
			CW_USEDEFAULT,
			CW_USEDEFAULT,
			CW_USEDEFAULT,
			CW_USEDEFAULT,
			NULL,
			NULL,
			NULL,
			NULL
		);
		// INITIALIZE MEMBERS OF THE TOOLINFO STRUCTURE
		ti.cbSize = TTTOOLINFO_V1_SIZE;
		ti.uFlags = TTF_TRACK;
		ti.hwnd = NULL;
		ti.hinst = NULL;
		ti.uId = uid;
		ti.lpszText = (LPTSTR)(LPCTSTR)strText;
		// ToolTip control will cover the whole window
		ti.rect.left = 0;
		ti.rect.top = 0;
		ti.rect.right = 0;
		ti.rect.bottom = 0;
		// SEND AN ADDTOOL MESSAGE TO THE TOOLTIP CONTROL WINDOW
		::SendMessage(hwndTT, TTM_ADDTOOL, 0, (LPARAM)(LPTOOLINFO)&ti);
		::SendMessage(hwndTT, TTM_TRACKPOSITION, 0, (LPARAM)(DWORD)MAKELONG(x, y));
		::SendMessage(hwndTT, TTM_TRACKACTIVATE, true, (LPARAM)(LPTOOLINFO)&ti);
	}
	else
	{
		::SendMessage(hwndTT, TTM_TRACKACTIVATE, false, (LPARAM)(LPTOOLINFO)&ti);
	}
}

HICON GuiUtils::LoadIconWithSize(HINSTANCE hInstance, LPCWSTR lpIconName, int iconWidth, int iconHeight)
{
	if (iconWidth == 0)
		iconWidth = GetSystemMetrics(SM_CXSMICON);
	if (iconHeight == 0)
		iconHeight = GetSystemMetrics(SM_CYSMICON);
	HICON hIcon = NULL;
	if (FAILED(LoadIconWithScaleDown(hInstance, lpIconName, iconWidth, iconHeight, &hIcon)))
	{
		// fallback, just in case
		hIcon = static_cast<HICON>(LoadImage(hInstance, lpIconName, IMAGE_ICON, iconWidth, iconHeight, LR_DEFAULTCOLOR));
	}
	return hIcon;
}

std::unique_ptr<UINT[]> GuiUtils::HIconToImageByte(HICON hIcon)
{
	if (hIcon == NULL)
		return NULL;

	ICONINFO iconInfo;
	if (!GetIconInfo(hIcon, &iconInfo))
		return NULL;
	// GetIconInfo makes copies of the icon's bitmaps: they are deleted on every way out
	struct IconBitmaps
	{
		ICONINFO& info;
		~IconBitmaps() { if (info.hbmColor) DeleteObject(info.hbmColor); if (info.hbmMask) DeleteObject(info.hbmMask); }
	} iconBitmaps{ iconInfo };

	BITMAP bm;
	if (!iconInfo.hbmColor || !GetObject(iconInfo.hbmColor, sizeof(BITMAP), &bm))
		return NULL;

	int        width = bm.bmWidth;
	int        height = bm.bmHeight;
	int        bytesPerScanLine = (width * 3 + 3) & 0xFFFFFFFC;
	int        size = bytesPerScanLine * height;
	BITMAPINFO infoHeader;
	infoHeader.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	infoHeader.bmiHeader.biWidth = width;
	infoHeader.bmiHeader.biHeight = height;
	infoHeader.bmiHeader.biPlanes = 1;
	infoHeader.bmiHeader.biBitCount = 24;
	infoHeader.bmiHeader.biCompression = BI_RGB;
	infoHeader.bmiHeader.biSizeImage = size;

	auto   ptrb = std::make_unique<BYTE[]>(2LL * size + 4LL * height * width);
	LPBYTE pixelsIconRGB = ptrb.get();
	LPBYTE alphaPixels = pixelsIconRGB + size;
	HDC hDC = CreateCompatibleDC(NULL);
	if (!hDC)
		return NULL;
	struct MemoryDC { HDC h; ~MemoryDC() { DeleteDC(h); } } memoryDC{ hDC };
	HBITMAP hBmpOld = static_cast<HBITMAP>(SelectObject(hDC, static_cast<HGDIOBJ>(iconInfo.hbmColor)));
	if (!GetDIBits(hDC, iconInfo.hbmColor, 0, height, static_cast<LPVOID>(pixelsIconRGB), &infoHeader, DIB_RGB_COLORS))
	{
		SelectObject(hDC, hBmpOld);
		return NULL;
	}

	SelectObject(hDC, hBmpOld);
	if (!GetDIBits(hDC, iconInfo.hbmMask, 0, height, static_cast<LPVOID>(alphaPixels), &infoHeader, DIB_RGB_COLORS))
		return NULL;

	auto imagePixels = std::make_unique<UINT[]>(static_cast<size_t>(height) * width);
	int  lsSrc = width * 3;
	int  vsDest = height - 1;
	for (int y = 0; y < height; y++)
	{
		int linePosSrc = (vsDest - y) * lsSrc;
		int linePosDest = y * width;
		for (int x = 0; x < width; x++)
		{
			int currentDestPos = linePosDest + x;
			int currentSrcPos = linePosSrc + x * 3;
			imagePixels[currentDestPos] = (static_cast<UINT>((((pixelsIconRGB[currentSrcPos + 2] /*Red*/) | (pixelsIconRGB[currentSrcPos + 1] << 8 /*Green*/)) | pixelsIconRGB[currentSrcPos] << 16 /*Blue*/) | ((alphaPixels[currentSrcPos] ? 0 : 0xff) << 24)) & 0xffffffff);
		}
	}
	return imagePixels;
}

// name - the name of the item that is searched for
// tree - a reference to the tree control
// hRoot - the handle to the item where the search begins
HTREEITEM GuiUtils::FindTreeCtrlItem(const CString& name, CTreeCtrl& tree, HTREEITEM hRoot)
{
	// check whether the current item is the searched one
	CString text = tree.GetItemText(hRoot);
	if (text.Compare(name) == 0)
		return hRoot;
	// get a handle to the first child item
	HTREEITEM hSub = tree.GetChildItem(hRoot);
	// iterate as long a new item is found
	while (hSub)
	{
		// check the children of the current item
		HTREEITEM hFound = GuiUtils::FindTreeCtrlItem(name, tree, hSub);
		if (hFound)
			return hFound;

		// get the next sibling of the current item
		hSub = tree.GetNextSiblingItem(hSub);
	}
	// return NULL if nothing was found
	return NULL;
}

CSize GuiUtils::GetTextSize(const CString & strText)
{
	HDC textHDC = ::GetDC(NULL);
	CDC *pDC = CDC::FromHandle(textHDC);
	return CSize(pDC->GetTextExtent(strText));
}

// This simple function takes a path and gets a shell UI object from it.   
// We convert the path to a pidl with SHParseDisplayName, then bind to the   
// pidl's parent with SHBindToParent, then ask the parent for the UI object   
// of the child with IShellFolder::GetUIObjectOf  

class COleInitialize
{
public:
	COleInitialize() : m_hrOLE(OleInitialize(NULL)) { }
	~COleInitialize() { if (SUCCEEDED(m_hrOLE)) OleUninitialize(); }
	operator HRESULT() const { return m_hrOLE; }
	HRESULT m_hrOLE;
};

HRESULT GetUIObjectOfFile(HWND hwnd, LPCWSTR pszPath, REFIID riid, void **ppv)
{
	*ppv = NULL;
	HRESULT hr;
	LPITEMIDLIST pidl;
	SFGAOF sfgao;
	// Translates a Shell namespace object's display name into an item identifier list   
	// and returns the attributes of the object. This function is the preferred method   
	// to convert a string to a PIDL.  
	hr = SHParseDisplayName(pszPath, NULL, &pidl, SFGAO_CANCOPY, &sfgao);
	if (SUCCEEDED(hr)) {
		IShellFolder *psf;
		LPCITEMIDLIST pidlChild;
		if (SUCCEEDED(hr = SHBindToParent(pidl, IID_IShellFolder, (void**)&psf, &pidlChild))) {
			hr = psf->GetUIObjectOf(hwnd, 1, &pidlChild, riid, NULL, ppv);
			psf->Release();
		}
		CoTaskMemFree(pidl);
	}
	return hr;
}

BOOL GuiUtils::PushFileObjectToClipboard(const CString & strFilePath)
{
	COleInitialize init;
	CComPtr<IDataObject> spdto;
	if (SUCCEEDED(init) &&
		SUCCEEDED(GetUIObjectOfFile(nullptr,strFilePath, IID_PPV_ARGS(&spdto))) &&
		SUCCEEDED(OleSetClipboard(spdto)) &&
		SUCCEEDED(OleFlushClipboard()))
	{
		Log::Writef(Log::Level::Info, Log::Component::Editor, _T("Copied the file %s to the clipboard."), strFilePath);
		return TRUE;
	}
	return FALSE;
}

int GuiUtils::LayoutButtonRows(CWnd* parent, const std::vector<int>& buttonIDs, int left, int right)
{
	if (!parent || buttonIDs.empty() || right <= left) return 0;
	const int dpi = static_cast<int>(::GetDpiForWindow(parent->m_hWnd));
	auto S = [dpi](int n) { return ::MulDiv(n, dpi ? dpi : 96, 96); };
	const int spacing = S(6);
	// what each button needs: its label and some room around it
	std::vector<CWnd*> buttons;
	std::vector<int> needed;
	CClientDC dc(parent);
	for (int id : buttonIDs)
	{
		CWnd* pButton = parent->GetDlgItem(id);
		if (!pButton) continue;
		CString text;
		pButton->GetWindowText(text);
		text.Remove(_T('&'));
		CFont* pOld = dc.SelectObject(pButton->GetFont());
		needed.push_back(dc.GetTextExtent(text).cx + S(24));
		dc.SelectObject(pOld);
		buttons.push_back(pButton);
	}
	if (buttons.empty()) return 0;
	CRect first;
	buttons[0]->GetWindowRect(&first);
	parent->ScreenToClient(&first);
	const int count = static_cast<int>(buttons.size());
	const int width = right - left;
	// the most buttons per row that still fit their labels
	int perRow = count;
	for (; perRow > 1; --perRow)
	{
		const int w = (width - (perRow - 1) * spacing) / perRow;
		bool fits = true;
		for (int need : needed) fits = fits && need <= w;
		if (fits) break;
	}
	const int w = (width - (perRow - 1) * spacing) / perRow;
	const int h = first.Height();
	int bottom = first.top;
	for (int i = 0; i < count; ++i)
	{
		const int row = i / perRow, col = i % perRow;
		const int x = left + col * (w + spacing), y = first.top + row * (h + spacing);
		buttons[static_cast<size_t>(i)]->SetWindowPos(nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
		bottom = y + h;
	}
	return bottom;
}

void GuiUtils::FitControlsInGroupBox(CWnd* parent, int groupBoxID)
{
	CWnd* pGroup = parent ? parent->GetDlgItem(groupBoxID) : nullptr;
	if (!pGroup) return;
	const int dpi = static_cast<int>(::GetDpiForWindow(parent->m_hWnd));
	CRect group;
	pGroup->GetWindowRect(&group);
	parent->ScreenToClient(&group);
	const int innerRight = group.right - ::MulDiv(8, dpi ? dpi : 96, 96);
	for (CWnd* pChild = parent->GetWindow(GW_CHILD); pChild; pChild = pChild->GetWindow(GW_HWNDNEXT))
	{
		if (pChild == pGroup) continue;
		CRect rc;
		pChild->GetWindowRect(&rc);
		parent->ScreenToClient(&rc);
		// a control inside the group box (by its top-left corner) reaches its inner right edge, no further:
		// it grows back when the pane widens again
		if (rc.left > group.left && rc.left < innerRight && rc.top > group.top && rc.top < group.bottom && rc.right != innerRight)
			pChild->SetWindowPos(nullptr, 0, 0, innerRight - rc.left, rc.Height(), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
	}
}

void GuiUtils::ResizeControlsHorizontally(CWnd* parentDialog, const std::vector<int>& controlIDs,
	int cx, int cy, int padding, int spacing, int bolderOffsetLeft, int bolderOffsetRight)
{
	if (cx <= 0 || cy <= 0 || controlIDs.empty() || !parentDialog)
		return;
	// Calculate the total width available for buttons
	const int totalWidth = cx - 2 * padding;  // Account for padding on both sides
	// Number of controls (buttons) to resize
	const int controlCount = static_cast<int>(controlIDs.size());
	// Calculate the width of each control, considering the spacing between them
	const int controlWidth = (totalWidth - (controlCount - 1) * spacing) / controlCount - bolderOffsetRight;
	// Iterate through each control ID and resize it
	for (int i = 0; i < controlCount; ++i)
	{
		// Get control by its ID
		CWnd* pControl = parentDialog->GetDlgItem(controlIDs[i]);
		if (pControl)
		{
			// Get the current position and size of the control
			CRect rect;
			pControl->GetWindowRect(&rect);
			parentDialog->ScreenToClient(&rect);
			// Calculate new left and right positions
			const int newLeft = padding + i * (controlWidth + spacing) + bolderOffsetLeft;
			// Resize the control, keeping the height unchanged
			pControl->MoveWindow(newLeft, rect.top, controlWidth, rect.Height());
		}
	}
}