/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "LanguageUI.h"
#include "VirtualFile.h"
#include "Messages.h"
#include "Log.h"
#include "VinaTextApp.h"
#include "MainFrm.h"
#include "ImageDoc.h"
#include "ImageView.h"
#include "AppUtil.h"
#include "AppSettings.h"
#include "TemporarySettings.h"
#include "IconManager.h"
#include "FileIO.h"
#include "DialogBase.h"
#include <random>
#include <d2d1effects.h>

#pragma comment(lib, "dxguid.lib")   // CLSID_D2D1ColorMatrix

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

using namespace ImageUi;

namespace
{
	constexpr UINT WM_IMAGE_RESULTS = WM_APP + 0x330;
	enum { TIMER_ANIMATION = 1, TIMER_SLIDESHOW, TIMER_ZOOM_TEXT, TIMER_WATCH, TIMER_LOADING };
	const float ZOOM_PRESETS[] = { 0.10f, 0.25f, 0.50f, 0.75f, 1.0f, 1.25f, 1.5f, 2.0f, 3.0f, 4.0f, 8.0f };
	const int SLIDESHOW_INTERVALS[] = { 2, 3, 5, 10, 15, 30 };
	constexpr float ZOOM_MIN = 0.01f, ZOOM_MAX = 32.0f;

	D2D1_POINT_2F Apply(const D2D1::Matrix3x2F& m, D2D1_POINT_2F p) { return m.TransformPoint(p); }

	D2D1_RECT_F Normalize(D2D1_POINT_2F a, D2D1_POINT_2F b)
	{
		return D2D1::RectF((std::min)(a.x, b.x), (std::min)(a.y, b.y), (std::max)(a.x, b.x), (std::max)(a.y, b.y));
	}

	bool IsEmptyRect(const D2D1_RECT_F& r) { return r.right - r.left < 0.5f || r.bottom - r.top < 0.5f; }

	CString FormatFileTime(const FILETIME& ft)
	{
		if (ft.dwLowDateTime == 0 && ft.dwHighDateTime == 0) return CString();
		FILETIME local;
		SYSTEMTIME st;
		::FileTimeToLocalFileTime(&ft, &local);
		::FileTimeToSystemTime(&local, &st);
		wchar_t date[64] = {}, time[64] = {};
		::GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_LONGDATE, &st, nullptr, date, 64, nullptr);
		::GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &st, nullptr, time, 64);
		return CString(date) + _T("  ") + time;
	}

	UINT Gcd(UINT a, UINT b) { while (b) { const UINT t = a % b; a = b; b = t; } return a; }

	// simple input dialog (rename, text annotation)
	class CImageInputDlg : public CDlgBase
	{
	public:
		CImageInputDlg(LPCTSTR szTitle, LPCTSTR szLabel, const CString& strValue) : CDlgBase(IDD_IMAGE_INPUT), m_strTitle(szTitle), m_strLabel(szLabel), m_strValue(strValue) {}
		CString m_strValue;
		int m_nSelectEnd = -1;
	protected:
		virtual BOOL OnInitDialog()
		{
			CDlgBase::OnInitDialog();
			SetWindowText(m_strTitle);
			SetDlgItemText(IDC_IMAGE_INPUT_LABEL, m_strLabel);
			SetDlgItemText(IDC_IMAGE_INPUT_EDIT, m_strValue);
			CEdit* pEdit = static_cast<CEdit*>(GetDlgItem(IDC_IMAGE_INPUT_EDIT));
			pEdit->SetFocus();
			pEdit->SetSel(0, m_nSelectEnd);
			return FALSE;
		}
		virtual void OnOK() { GetDlgItemText(IDC_IMAGE_INPUT_EDIT, m_strValue); CDlgBase::OnOK(); }
		CString m_strTitle, m_strLabel;
	};

	// Resize Image: pixels or percent, aspect ratio, resampling quality, memory check
	class CImageResizeDlg : public CDlgBase
	{
	public:
		CImageResizeDlg(UINT width, UINT height) : CDlgBase(IDD_IMAGE_RESIZE), m_w0(width), m_h0(height), m_width(width), m_height(height) {}
		UINT m_width, m_height;
		int m_nQuality = 0;
	protected:
		UINT m_w0, m_h0;
		bool m_bUpdating = false;
		virtual BOOL OnInitDialog()
		{
			CDlgBase::OnInitDialog();
			CString s;
			const UINT g = Gcd(m_w0, m_h0);
			s = Loc::F("image.original_size_x_pixels_aspect_ratio", L"Original size: {1} x {2} pixels (aspect ratio {3}:{4})", m_w0, m_h0, m_w0 / g, m_h0 / g);
			SetDlgItemText(IDC_IMAGE_RESIZE_ORIGINAL, s);
			CheckRadioButton(IDC_IMAGE_RESIZE_PIXELS, IDC_IMAGE_RESIZE_PERCENT, IDC_IMAGE_RESIZE_PIXELS);
			CheckDlgButton(IDC_IMAGE_RESIZE_KEEP_RATIO, BST_CHECKED);
			CComboBox* pPercent = static_cast<CComboBox*>(GetDlgItem(IDC_IMAGE_RESIZE_PERCENT_COMBO));
			for (LPCTSTR p : { _T("25"), _T("50"), _T("75"), _T("100"), _T("150"), _T("200") }) pPercent->AddString(p);
			pPercent->SetWindowText(_T("50"));
			CComboBox* pQuality = static_cast<CComboBox*>(GetDlgItem(IDC_IMAGE_RESIZE_QUALITY));
			pQuality->AddString(Loc::T("image.high_quality_recommended", L"High quality (recommended)"));
			pQuality->AddString(Loc::T("image.bilinear", L"Bilinear"));
			pQuality->AddString(Loc::T("image.nearest_neighbor_pixel_art", L"Nearest neighbor (pixel art)"));
			pQuality->SetCurSel(0);
			SetDlgItemInt(IDC_IMAGE_RESIZE_WIDTH, m_w0, FALSE);
			SetDlgItemInt(IDC_IMAGE_RESIZE_HEIGHT, m_h0, FALSE);
			UpdateMode();
			return TRUE;
		}
		bool IsPercent() { return IsDlgButtonChecked(IDC_IMAGE_RESIZE_PERCENT) == BST_CHECKED; }
		void UpdateMode()
		{
			const bool bPercent = IsPercent();
			GetDlgItem(IDC_IMAGE_RESIZE_WIDTH)->EnableWindow(!bPercent);
			GetDlgItem(IDC_IMAGE_RESIZE_HEIGHT)->EnableWindow(!bPercent);
			GetDlgItem(IDC_IMAGE_RESIZE_KEEP_RATIO)->EnableWindow(!bPercent);
			GetDlgItem(IDC_IMAGE_RESIZE_PERCENT_COMBO)->EnableWindow(bPercent);
			Compute();
		}
		void Compute()
		{
			if (IsPercent())
			{
				CString s;
				GetDlgItemText(IDC_IMAGE_RESIZE_PERCENT_COMBO, s);
				const double p = _tstof(s);
				m_width = static_cast<UINT>((std::max)(0.0, m_w0 * p / 100.0 + 0.5));
				m_height = static_cast<UINT>((std::max)(0.0, m_h0 * p / 100.0 + 0.5));
			}
			else
			{
				BOOL ok1 = FALSE, ok2 = FALSE;
				m_width = GetDlgItemInt(IDC_IMAGE_RESIZE_WIDTH, &ok1, FALSE);
				m_height = GetDlgItemInt(IDC_IMAGE_RESIZE_HEIGHT, &ok2, FALSE);
				if (!ok1) m_width = 0;
				if (!ok2) m_height = 0;
			}
			CString s;
			const unsigned long long bytes = Img::ImageBytes(m_width, m_height);
			if (m_width == 0 || m_height == 0 || m_width > 65535 || m_height > 65535 || bytes == 0) s = Loc::T("image.new_size_invalid_1_to_65535_pixels_per_side", L"New size: invalid (1 to 65535 pixels per side)");
			else
			{
				s = Loc::F("image.new_size_x_pixels_mp_in_memory", L"New size: {1} x {2} pixels ({3} MP, {4} in memory)", m_width, m_height, Loc::Decimal(m_width * static_cast<double>(m_height) / 1e6, 1), Img::FormatBytes(bytes).c_str());
				if (1ull * m_width * m_height > 1ull * m_w0 * m_h0) s += Loc::T("image.enlarged", L" - enlarged");
			}
			SetDlgItemText(IDC_IMAGE_RESIZE_RESULT, s);
		}
		virtual BOOL OnCommand(WPARAM wParam, LPARAM lParam)
		{
			const UINT id = LOWORD(wParam), code = HIWORD(wParam);
			if (!m_bUpdating)
			{
				if (id == IDC_IMAGE_RESIZE_PIXELS || id == IDC_IMAGE_RESIZE_PERCENT) UpdateMode();
				else if ((id == IDC_IMAGE_RESIZE_WIDTH || id == IDC_IMAGE_RESIZE_HEIGHT) && code == EN_CHANGE)
				{
					if (IsDlgButtonChecked(IDC_IMAGE_RESIZE_KEEP_RATIO) == BST_CHECKED && !IsPercent())
					{
						BOOL ok = FALSE;
						const UINT v = GetDlgItemInt(id, &ok, FALSE);
						if (ok && v > 0)
						{
							m_bUpdating = true;
							if (id == IDC_IMAGE_RESIZE_WIDTH) SetDlgItemInt(IDC_IMAGE_RESIZE_HEIGHT, (std::max)(1u, static_cast<UINT>(static_cast<double>(v) * m_h0 / m_w0 + 0.5)), FALSE);
							else SetDlgItemInt(IDC_IMAGE_RESIZE_WIDTH, (std::max)(1u, static_cast<UINT>(static_cast<double>(v) * m_w0 / m_h0 + 0.5)), FALSE);
							m_bUpdating = false;
						}
					}
					Compute();
				}
				else if (id == IDC_IMAGE_RESIZE_PERCENT_COMBO && (code == CBN_EDITCHANGE || code == CBN_SELCHANGE))
				{
					if (code == CBN_SELCHANGE)
					{
						CComboBox* p = static_cast<CComboBox*>(GetDlgItem(id));
						CString s;
						p->GetLBText(p->GetCurSel(), s);
						p->SetWindowText(s);
					}
					Compute();
				}
			}
			return CDlgBase::OnCommand(wParam, lParam);
		}
		virtual void OnOK()
		{
			Compute();
			const unsigned long long bytes = Img::ImageBytes(m_width, m_height);
			if (m_width == 0 || m_height == 0 || m_width > 65535 || m_height > 65535 || bytes == 0)
			{
				Msg::Show("Image.Resize.InvalidSize");
				return;
			}
			const unsigned long long limit = static_cast<unsigned long long>((std::max)(128, AppSettingMgr.m_nImageMaxDecodeMB)) * 1024 * 1024;
			if (bytes > limit)
			{
				Msg::Show("Image.Resize.TooLarge", { { L"size", Img::FormatBytes(bytes) }, { L"limit", Img::FormatBytes(limit) } });
				return;
			}
			if (1ull * m_width * m_height > 1ull * m_w0 * m_h0 && IDYES != Msg::Show("Image.Resize.Enlarge"))
				return;
			m_nQuality = static_cast<CComboBox*>(GetDlgItem(IDC_IMAGE_RESIZE_QUALITY))->GetCurSel();
			CDlgBase::OnOK();
		}
	};
}

IMPLEMENT_DYNCREATE(CImageView, CViewBase)

BEGIN_MESSAGE_MAP(CImageView, CViewBase)
	ON_WM_CREATE()
	ON_WM_DESTROY()
	ON_WM_SIZE()
	ON_WM_SETFOCUS()
	ON_WM_ERASEBKGND()
	ON_WM_PAINT()
	ON_WM_TIMER()
	ON_MESSAGE(WM_IMAGE_RESULTS, &CImageView::OnWorkerResults)
	ON_COMMAND_RANGE(ID_IMAGE_OPEN, ID_IMAGE_SLIDESHOW_INTERVAL_LAST, &CImageView::OnCommandRange)
	ON_UPDATE_COMMAND_UI_RANGE(ID_IMAGE_OPEN, ID_IMAGE_SLIDESHOW_INTERVAL_LAST, &CImageView::OnUpdateCommandRange)
	// commands kept from the previous viewer (menus, icon themes)
	ON_COMMAND_RANGE(ID_IMAGE_ZOOM_IN, ID_IMAGE_MIRROR, &CImageView::OnCommandRange)
	ON_UPDATE_COMMAND_UI_RANGE(ID_IMAGE_ZOOM_IN, ID_IMAGE_MIRROR, &CImageView::OnUpdateCommandRange)
	ON_COMMAND_RANGE(ID_IMAGE_RETURN_ORIGINAL, ID_IMAGE_GIF_PAUSE, &CImageView::OnCommandRange)
	ON_UPDATE_COMMAND_UI_RANGE(ID_IMAGE_RETURN_ORIGINAL, ID_IMAGE_GIF_PAUSE, &CImageView::OnUpdateCommandRange)
	ON_COMMAND_RANGE(ID_IMAGE_SHOW_SYSTEM_MENU, ID_IMAGE_SHOW_SYSTEM_MENU, &CImageView::OnCommandRange)
	ON_UPDATE_COMMAND_UI_RANGE(ID_IMAGE_SHOW_SYSTEM_MENU, ID_IMAGE_SHOW_SYSTEM_MENU, &CImageView::OnUpdateCommandRange)
	ON_COMMAND_RANGE(ID_IMAGE_EDIT_COPY, ID_IMAGE_EDIT_COPY, &CImageView::OnCommandRange)
	ON_UPDATE_COMMAND_UI_RANGE(ID_IMAGE_EDIT_COPY, ID_IMAGE_EDIT_COPY, &CImageView::OnUpdateCommandRange)
	ON_COMMAND(ID_EDIT_COPY, &CImageView::OnEditCopy)
	ON_COMMAND_EX(ID_VIEW_ZOOM_IN, &CImageView::OnViewZoom)
	ON_COMMAND_EX(ID_VIEW_ZOOM_OUT, &CImageView::OnViewZoom)
	ON_COMMAND_EX(ID_VIEW_ZOOM_RESET, &CImageView::OnViewZoom)
	ON_UPDATE_COMMAND_UI(ID_VIEW_ZOOM_IN, &CImageView::OnUpdateViewZoom)
	ON_UPDATE_COMMAND_UI(ID_VIEW_ZOOM_OUT, &CImageView::OnUpdateViewZoom)
	ON_UPDATE_COMMAND_UI(ID_VIEW_ZOOM_RESET, &CImageView::OnUpdateViewZoom)
	ON_UPDATE_COMMAND_UI(ID_EDIT_COPY, &CImageView::OnUpdateEditCopy)
	ON_COMMAND(ID_EDIT_UNDO, &CImageView::OnEditUndo)
	ON_COMMAND(ID_EDIT_REDO, &CImageView::OnEditRedo)
	ON_UPDATE_COMMAND_UI(ID_EDIT_UNDO, &CImageView::OnUpdateEditUndo)
	ON_UPDATE_COMMAND_UI(ID_EDIT_REDO, &CImageView::OnUpdateEditRedo)
	// text editor commands that mean nothing for an image
	ON_UPDATE_COMMAND_UI(ID_EDIT_CUT, &CImageView::OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_EDIT_PASTE, &CImageView::OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_EDIT_SELECT_ALL, &CImageView::OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_ENCODING, &CImageView::OnUpdateIndicatorEncoding)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_CURRENT_LANGUAGE, &CImageView::OnUpdateIndicatorLanguage)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_CARET_INFO, &CImageView::OnUpdateIndicatorCaret)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_MATCHEDS, &CImageView::OnUpdateIndicatorEmpty)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_EDITOR_MODE, &CImageView::OnUpdateIndicatorEmpty)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_INDENTATION, &CImageView::OnUpdateIndicatorEmpty)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_EDITOR_EOL, &CImageView::OnUpdateIndicatorEmpty)
	ON_REGISTERED_MESSAGE(LanguageUI::WM_CHANGED, &CImageView::OnLanguageChanged)
END_MESSAGE_MAP()

LRESULT CImageView::OnLanguageChanged(WPARAM, LPARAM)
{
	RecalcLayout();
	return 0;
}

#ifdef _DEBUG
void CImageView::AssertValid() const { CViewBase::AssertValid(); }
void CImageView::Dump(CDumpContext& dc) const { CViewBase::Dump(dc); }
#endif

CImageView::~CImageView()
{
	for (auto& t : m_thumbs) if (t.second.hBitmap) ::DeleteObject(t.second.hBitmap);
}

CImageDoc* CImageView::GetImageDocument() const
{
	return dynamic_cast<CImageDoc*>(m_pDocument);
}

CString CImageView::ImagePath() const
{
	return m_pDocument ? m_pDocument->GetPathName() : CString();
}

// ============================================================================================ creation

int CImageView::OnCreate(LPCREATESTRUCT lpCreateStruct)
{
	if (CViewBase::OnCreate(lpCreateStruct) == -1) return -1;
	ModifyStyle(0, WS_CLIPCHILDREN);
	{
		CClientDC dc(this);
		m_dpi = dc.GetDeviceCaps(LOGPIXELSX) / 96.0f;
	}
	m_sink = std::make_shared<ImageViewSink>();
	m_sink->hWnd = m_hWnd;
	m_bFilmstrip = AppSettingMgr.m_bImageShowFilmstrip != FALSE;
	m_bInfoPanel = AppSettingMgr.m_bImageShowInfoPanel != FALSE;

	m_toolbar.m_pView = this;
	m_toolbar.Create(AfxRegisterWndClass(CS_HREDRAW | CS_VREDRAW, ::LoadCursor(nullptr, IDC_ARROW)), _T("ImageToolbar"), WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, CRect(0, 0, 10, 10), this, 1);
	m_toolbar.Build();
	m_canvas.m_pView = this;
	m_canvas.CreateEx(0, AfxRegisterWndClass(CS_DBLCLKS, ::LoadCursor(nullptr, IDC_ARROW)), Loc::T("image.image", L"Image"), WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_CLIPSIBLINGS, CRect(0, 0, 10, 10), this, 2);
	m_filmstrip.m_pView = this;
	m_filmstrip.CreateEx(0, AfxRegisterWndClass(0, ::LoadCursor(nullptr, IDC_ARROW)), Loc::T("image.filmstrip", L"Filmstrip"), WS_CHILD | WS_HSCROLL | WS_CLIPSIBLINGS, CRect(0, 0, 10, 10), this, 3);
	m_info.m_pView = this;
	m_info.CreateEx(0, AfxRegisterWndClass(0, ::LoadCursor(nullptr, IDC_ARROW)), Loc::T("image.image_information", L"Image Information"), WS_CHILD | WS_VSCROLL | WS_CLIPSIBLINGS, CRect(0, 0, 10, 10), this, 4);
	m_info.m_font.CreatePointFont(90, _T("Segoe UI"));
	m_info.m_fontBold.CreateFont(-MulDiv(10, static_cast<int>(96 * m_dpi), 72), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, _T("Segoe UI"));
	m_edit.Create(this, this);
	SetTimer(TIMER_WATCH, 2000, nullptr);
	return 0;
}

void CImageView::OnDestroy()
{
	if (m_bFullscreen) ToggleFullscreen();
	if (m_fullscreen.GetSafeHwnd()) m_fullscreen.DestroyWindow();
	if (m_sink)
	{
		// outstanding worker results are dropped
		m_sink->bClosed = true;
		++m_sink->nLoadGeneration;
		++m_sink->nFolderGeneration;
		++m_sink->nAnimationGeneration;
	}
	m_animator.reset();
	DiscardDeviceResources();
	m_cache.clear();
	m_shown.reset();
	CViewBase::OnDestroy();
}

BOOL CImageView::OnEraseBkgnd(CDC*) { return TRUE; }

void CImageView::OnPaint()
{
	CPaintDC dc(this);
	CRect rc;
	GetClientRect(&rc);
	dc.FillSolidRect(&rc, BarLine());
}

void CImageView::OnSize(UINT nType, int cx, int cy)
{
	CViewBase::OnSize(nType, cx, cy);
	RecalcLayout();
}

void CImageView::RecalcLayout()
{
	if (!m_toolbar.GetSafeHwnd() || !m_canvas.GetSafeHwnd() || !m_filmstrip.GetSafeHwnd() || !m_info.GetSafeHwnd() || !m_edit.GetSafeHwnd() || m_bFullscreen) return;
	CRect rc;
	GetClientRect(&rc);
	const int tb = m_toolbar.m_nHeight;
	m_toolbar.MoveWindow(0, 0, rc.Width(), tb);
	int bottom = rc.bottom;
	const CImageDoc* pImageDoc = GetImageDocument();
	const bool bInFolder = !pImageDoc || !pImageDoc->IsVirtual();   // an archive entry has no folder on the disk to show
	if (m_bFilmstrip && !m_bEditMode && bInFolder)
	{
		const int h = m_filmstrip.ItemHeight() + static_cast<int>(12 * m_dpi) + ::GetSystemMetrics(SM_CYHSCROLL);
		m_filmstrip.MoveWindow(0, rc.bottom - h, rc.Width(), h);
		m_filmstrip.ShowWindow(SW_SHOW);
		bottom -= h;
	}
	else m_filmstrip.ShowWindow(SW_HIDE);
	int right = rc.right;
	const int panelW = static_cast<int>(300 * m_dpi);
	if (m_bEditMode)
	{
		m_edit.MoveWindow(rc.right - panelW, tb, panelW, (std::max)(0, bottom - tb));
		m_edit.ShowWindow(SW_SHOW);
		right -= panelW;
		m_info.ShowWindow(SW_HIDE);
	}
	else
	{
		m_edit.ShowWindow(SW_HIDE);
		if (m_bInfoPanel)
		{
			m_info.MoveWindow(rc.right - panelW, tb, panelW, (std::max)(0, bottom - tb));
			m_info.ShowWindow(SW_SHOW);
			right -= panelW;
		}
		else m_info.ShowWindow(SW_HIDE);
	}
	m_canvas.MoveWindow(0, tb, (std::max)(0, right), (std::max)(0, bottom - tb));
	m_filmstrip.UpdateScrollBar();
}

CRect CImageView::ViewportRect() const
{
	CRect rc;
	if (m_canvas.GetSafeHwnd()) m_canvas.GetClientRect(&rc);
	return rc;
}

// ============================================================================================= loading

void CImageView::OnInitialUpdate()
{
	CViewBase::OnInitialUpdate();
	// the frame calls OnInitialUpdate again for "Reload"
	StartLoad(m_state == STATE_READY);
	UpdateFileLastWriteTime(ImagePath());
}

void CImageView::UpdatePreviewFileContent()
{
	StartLoad(false);
	UpdateFileLastWriteTime(ImagePath());
}

void CImageView::StartLoad(bool bKeepView)
{
	const CString strPath = ImagePath();
	if (strPath.IsEmpty() || !m_sink) return;
	if (m_bEditMode) CancelEdit();
	m_bKeepViewOnLoad = bKeepView;
	const unsigned gen = ++m_sink->nLoadGeneration;
	++m_sink->nAnimationGeneration;
	m_animator.reset();
	m_pendingFrame.reset();
	m_bFrameRequested = false;
	KillTimer(TIMER_ANIMATION);
	m_state = STATE_LOADING;
	m_strError.Empty();
	m_nLoadStart = ::GetTickCount64();
	m_nFrame = 0;

	// folder listing (new folder, or the first load)
	const CString strFolder = PathUtils::GetContainerPath(strPath);
	if (!m_bFolderListed || strFolder.CompareNoCase(m_strFolder) != 0)
	{
		m_strFolder = strFolder;
		m_bFolderListed = false;
		m_files.clear();
		m_nIndex = -1;
		ListFolder();
	}
	else
	{
		m_nIndex = -1;
		const CString name = PathFindFileName(strPath);
		for (size_t i = 0; i < m_files.size(); ++i) if (name.CompareNoCase(m_files[i].name.c_str()) == 0) { m_nIndex = static_cast<int>(i); break; }
		m_filmstrip.EnsureVisible(m_nIndex);
	}

	// decoded already (prefetch, or an image seen a moment ago) and unchanged on disk
	const std::wstring path = static_cast<LPCWSTR>(strPath);
	if (const CacheEntry* pCached = FindCached(path))
	{
		Img::DecodeResult result = pCached->result;
		ShowDecoded(result, strPath);
		return;
	}
	// placeholder: the thumbnail, scaled, while the image decodes
	m_shown.reset();
	m_bPlaceholder = false;
	if (m_nIndex >= 0)
	{
		auto it = m_thumbs.find(ThumbKey(m_nIndex));
		if (it != m_thumbs.end() && it->second.pixels) { m_shown = it->second.pixels; m_bPlaceholder = true; }
	}
	if (!bKeepView) ResetView();
	WIN32_FILE_ATTRIBUTE_DATA a = {};
	::GetFileAttributesExW(Img::LongPath(path).c_str(), GetFileExInfoStandard, &a);
	const FILETIME stamp = a.ftLastWriteTime;
	const ULONGLONG size = (static_cast<ULONGLONG>(a.nFileSizeHigh) << 32) | a.nFileSizeLow;
	const unsigned long long maxBytes = static_cast<unsigned long long>((std::max)(128, AppSettingMgr.m_nImageMaxDecodeMB)) * 1024 * 1024;
	std::shared_ptr<ImageViewSink> sink = m_sink;
	Img::Workers::Get().Post([sink, path, gen, stamp, size, maxBytes]()
	{
		if (sink->bClosed || sink->nLoadGeneration != gen) return;   // the user moved on
		Img::DecodeResult r = Img::Decode(path, UINT_MAX, maxBytes);
		{
			std::lock_guard<std::mutex> lock(sink->mutex);
			sink->decoded.push_back({ gen, path, stamp, size, std::move(r), false });
		}
		sink->Notify();
	}, Img::Workers::PRIORITY_CURRENT);
	SetTimer(TIMER_LOADING, 250, nullptr);
	UpdateToolbarState();
	m_canvas.Invalidate(FALSE);
}

void CImageView::ShowDecoded(const Img::DecodeResult& result, const CString& strPath)
{
	KillTimer(TIMER_LOADING);
	CImageDoc* pDoc = GetImageDocument();
	m_bPlaceholder = false;
	if (!result.pixels)
	{
		m_state = STATE_ERROR;
		m_strError = result.error.c_str();
		m_shown.reset();
		if (pDoc) { Img::DecodeResult empty; empty.info = result.info; pDoc->SetDecoded(empty); }
		Log::Write(Log::Level::Warning, Log::Component::Image, AfxCStringFormat(_T("%s: %s"), (LPCTSTR)strPath, (LPCTSTR)m_strError));
		UpdateToolbarState();
		m_canvas.Invalidate(FALSE);
		m_info.Invalidate(FALSE);
		return;
	}
	if (pDoc) pDoc->SetDecoded(result);
	m_shown = result.pixels;
	m_state = STATE_READY;
	m_strLoadedPath = strPath;
	if (!m_bKeepViewOnLoad) ResetView();
	if (m_zoomMode != ZOOM_CUSTOM) m_zoom = FitZoom(m_zoomMode);
	ClampCenter();
	if (result.info.animated)
	{
		std::wstring error;
		m_animator = Img::Animator::Open(static_cast<LPCWSTR>(strPath), error);
		m_nFrame = 0;
		m_bAnimationPlaying = true;
		m_bAnimationStart = true;
		m_bFrameDue = false;
		if (m_animator) RequestFrame();
	}
	if (!TemporarySettings.m_bIsReloadByPreviewMode)
	{
		const ULONGLONG ms = ::GetTickCount64() - m_nLoadStart;
		Log::Write(Log::Level::Info, Log::Component::Image, AfxCStringFormat(_T("%s: %u x %u %s%s - %llu ms"), (LPCTSTR)strPath, result.info.width, result.info.height, result.info.format.c_str(),
			result.info.reduced ? _T(" (reduced preview: decoding memory limit)") : _T(""), ms));
	}
	Prefetch();
	UpdateToolbarState();
	m_canvas.Invalidate(FALSE);
	m_info.Invalidate(FALSE);
}

const CImageView::CacheEntry* CImageView::FindCached(const std::wstring& path)
{
	WIN32_FILE_ATTRIBUTE_DATA a;
	if (!::GetFileAttributesExW(Img::LongPath(path).c_str(), GetFileExInfoStandard, &a)) return nullptr;
	const ULONGLONG size = (static_cast<ULONGLONG>(a.nFileSizeHigh) << 32) | a.nFileSizeLow;
	for (auto it = m_cache.begin(); it != m_cache.end(); ++it)
	{
		if (_wcsicmp(it->path.c_str(), path.c_str()) != 0) continue;
		if (::CompareFileTime(&it->stamp, &a.ftLastWriteTime) != 0 || it->size != size)
		{
			// changed on disk: stale
			m_nCacheBytes -= it->result.pixels ? it->result.pixels->Bytes() : 0;
			m_cache.erase(it);
			return nullptr;
		}
		it->nLastUse = ++m_nUse;
		return &*it;
	}
	return nullptr;
}

void CImageView::AddToCache(const std::wstring& path, FILETIME stamp, ULONGLONG size, const Img::DecodeResult& result)
{
	if (!result.pixels || result.info.animated) return;
	const size_t budget = static_cast<size_t>((std::max)(32, AppSettingMgr.m_nImageCacheMB)) * 1024 * 1024;
	if (result.pixels->Bytes() > budget / 2) return;   // very large images are not kept for switching
	for (auto it = m_cache.begin(); it != m_cache.end(); ++it)
		if (_wcsicmp(it->path.c_str(), path.c_str()) == 0) { m_nCacheBytes -= it->result.pixels ? it->result.pixels->Bytes() : 0; m_cache.erase(it); break; }
	m_cache.push_back({ path, stamp, size, result, ++m_nUse });
	m_nCacheBytes += result.pixels->Bytes();
	TrimCache();
}

void CImageView::TrimCache()
{
	const size_t budget = static_cast<size_t>((std::max)(32, AppSettingMgr.m_nImageCacheMB)) * 1024 * 1024;
	const std::wstring current = static_cast<LPCWSTR>(ImagePath());
	while (m_nCacheBytes > budget && !m_cache.empty())
	{
		auto oldest = m_cache.end();
		for (auto it = m_cache.begin(); it != m_cache.end(); ++it)
		{
			if (_wcsicmp(it->path.c_str(), current.c_str()) == 0) continue;   // the displayed image stays
			if (oldest == m_cache.end() || it->nLastUse < oldest->nLastUse) oldest = it;
		}
		if (oldest == m_cache.end()) break;
		m_nCacheBytes -= oldest->result.pixels ? oldest->result.pixels->Bytes() : 0;
		m_cache.erase(oldest);
	}
}

void CImageView::Prefetch()
{
	if (!AppSettingMgr.m_bImagePrefetch || !m_bFolderListed || m_nIndex < 0 || m_files.size() < 2) return;
	const size_t budget = static_cast<size_t>((std::max)(32, AppSettingMgr.m_nImageCacheMB)) * 1024 * 1024;
	const unsigned long long maxBytes = static_cast<unsigned long long>((std::max)(128, AppSettingMgr.m_nImageMaxDecodeMB)) * 1024 * 1024;
	std::shared_ptr<ImageViewSink> sink = m_sink;
	for (int delta : { 1, -1 })
	{
		const int i = m_nIndex + delta;
		if (i < 0 || i >= static_cast<int>(m_files.size())) continue;
		const std::wstring path = static_cast<LPCWSTR>(FilePath(i));
		if (FindCached(path) || m_prefetching.count(path)) continue;
		m_prefetching.insert(path);
		const FILETIME stamp = m_files[i].modified;
		const ULONGLONG size = m_files[i].size;
		Img::Workers::Get().Post([sink, path, stamp, size, budget, maxBytes]()
		{
			if (sink->bClosed) return;
			Img::ImageInfo info;
			std::wstring error;
			Img::DecodeResult r;
			// only images that fit in the cache are decoded ahead
			if (Img::Probe(path, info, error) && !info.animated && Img::ImageBytes(info.width, info.height) <= budget / 2) r = Img::Decode(path, UINT_MAX, maxBytes);
			{
				std::lock_guard<std::mutex> lock(sink->mutex);
				sink->decoded.push_back({ 0, path, stamp, size, std::move(r), true });
			}
			sink->Notify();
		}, Img::Workers::PRIORITY_PREFETCH);
	}
}

void CImageView::ListFolder()
{
	if (m_strFolder.IsEmpty() || VirtualFile::Is(m_strFolder)) return;   // an archive entry: the archive tab is the list
	const unsigned gen = ++m_sink->nFolderGeneration;
	const std::wstring folder = static_cast<LPCWSTR>(m_strFolder);
	const int order = AppSettingMgr.m_nImageSortOrder;
	const bool desc = AppSettingMgr.m_bImageSortDescending != FALSE;
	WIN32_FILE_ATTRIBUTE_DATA a;
	if (::GetFileAttributesExW(Img::LongPath(folder).c_str(), GetFileExInfoStandard, &a)) m_ftFolder = a.ftLastWriteTime;
	std::shared_ptr<ImageViewSink> sink = m_sink;
	Img::Workers::Get().Post([sink, folder, gen, order, desc]()
	{
		if (sink->bClosed || sink->nFolderGeneration != gen) return;
		std::vector<Img::FileEntry> entries = Img::ListFolder(folder, nullptr);
		Img::SortEntries(entries, order, desc);
		{
			std::lock_guard<std::mutex> lock(sink->mutex);
			sink->folders.push_back({ gen, folder, std::move(entries) });
		}
		sink->Notify();
	}, Img::Workers::PRIORITY_FOLDER);
}

CString CImageView::FilePath(int nIndex) const
{
	if (nIndex < 0 || nIndex >= static_cast<int>(m_files.size())) return CString();
	CString s = m_strFolder;
	if (!s.IsEmpty() && s.Right(1) != _T("\\")) s += _T("\\");
	return s + m_files[nIndex].name.c_str();
}

std::wstring CImageView::ThumbKey(int nIndex) const
{
	if (nIndex < 0 || nIndex >= static_cast<int>(m_files.size())) return std::wstring();
	const auto& f = m_files[nIndex];
	// the file identity includes its time and size: a changed file gets a new thumbnail
	wchar_t s[64];
	swprintf_s(s, L"|%08X%08X|%llu", f.modified.dwHighDateTime, f.modified.dwLowDateTime, f.size);
	return std::wstring(static_cast<LPCWSTR>(FilePath(nIndex))) + s;
}

Img::PixelsPtr CImageView::Thumbnail(int nIndex)
{
	auto it = m_thumbs.find(ThumbKey(nIndex));
	return it != m_thumbs.end() ? it->second.pixels : nullptr;
}

void CImageView::RequestThumbnail(int nIndex)
{
	const std::wstring key = ThumbKey(nIndex);
	if (key.empty() || m_thumbs.count(key) || m_thumbPending.count(key)) return;
	m_thumbPending.insert(key);
	const std::wstring path = static_cast<LPCWSTR>(FilePath(nIndex));
	const UINT px = static_cast<UINT>(m_filmstrip.ItemHeight());
	std::shared_ptr<ImageViewSink> sink = m_sink;
	Img::Workers::Get().Post([sink, path, key, px]()
	{
		if (sink->bClosed) return;
		Img::PixelsPtr p = Img::DecodeThumbnail(path, px);
		{
			std::lock_guard<std::mutex> lock(sink->mutex);
			sink->thumbs.push_back({ key, p });
		}
		sink->Notify();
	}, Img::Workers::PRIORITY_THUMBNAIL);
}

void CImageView::RequestFrame()
{
	// one request at a time: frame 0 at the start (for its delay), then the frame after the one on screen
	if (!m_animator || m_bFrameRequested || m_pendingFrame) return;
	m_bFrameRequested = true;
	const UINT next = m_bAnimationStart ? 0 : (m_nFrame + 1) % m_animator->FrameCount();
	const unsigned gen = m_sink->nAnimationGeneration;
	std::shared_ptr<Img::Animator> anim = m_animator;
	std::shared_ptr<ImageViewSink> sink = m_sink;
	Img::Workers::Get().Post([sink, anim, next, gen]()
	{
		if (sink->bClosed || sink->nAnimationGeneration != gen) return;
		UINT delay = 100;
		Img::PixelsPtr p = anim->Frame(next, delay);
		{
			std::lock_guard<std::mutex> lock(sink->mutex);
			sink->frames.push_back({ gen, next, p, delay });
		}
		sink->Notify();
	}, Img::Workers::PRIORITY_ANIMATION);
}

LRESULT CImageView::OnWorkerResults(WPARAM, LPARAM)
{
	std::vector<ImageViewSink::Decoded> decoded;
	std::vector<ImageViewSink::Thumb> thumbs;
	std::vector<ImageViewSink::Folder> folders;
	std::vector<ImageViewSink::Frame> frames;
	{
		std::lock_guard<std::mutex> lock(m_sink->mutex);
		decoded.swap(m_sink->decoded);
		thumbs.swap(m_sink->thumbs);
		folders.swap(m_sink->folders);
		frames.swap(m_sink->frames);
		m_sink->bNotifyPosted = false;
	}
	for (auto& f : folders)
	{
		if (f.nGeneration != m_sink->nFolderGeneration || _wcsicmp(f.folder.c_str(), static_cast<LPCWSTR>(m_strFolder)) != 0) continue;
		m_files = std::move(f.entries);
		m_bFolderListed = true;
		m_nIndex = -1;
		const CString name = PathFindFileName(ImagePath());
		for (size_t i = 0; i < m_files.size(); ++i) if (name.CompareNoCase(m_files[i].name.c_str()) == 0) { m_nIndex = static_cast<int>(i); break; }
		m_filmstrip.UpdateScrollBar();
		m_filmstrip.EnsureVisible(m_nIndex);
		m_filmstrip.Invalidate(FALSE);
		if (m_state == STATE_READY) Prefetch();
	}
	for (auto& d : decoded)
	{
		if (d.bPrefetch)
		{
			m_prefetching.erase(d.path);
			AddToCache(d.path, d.stamp, d.size, d.result);
			continue;
		}
		if (d.nGeneration != m_sink->nLoadGeneration) continue;   // obsolete: the user moved to another image
		if (_wcsicmp(d.path.c_str(), static_cast<LPCWSTR>(ImagePath())) != 0) continue;
		AddToCache(d.path, d.stamp, d.size, d.result);
		ShowDecoded(d.result, d.path.c_str());
	}
	if (!thumbs.empty())
	{
		const size_t budget = static_cast<size_t>((std::max)(8, AppSettingMgr.m_nImageThumbnailCacheMB)) * 1024 * 1024;
		for (auto& t : thumbs)
		{
			m_thumbPending.erase(t.key);
			ThumbEntry e = { t.pixels, nullptr, ++m_nUse, t.pixels ? t.pixels->Bytes() * 2 : 64 };
			// premultiplied DIB for AlphaBlend (transparency kept in the filmstrip)
			if (t.pixels)
			{
				BITMAPINFO bi = {};
				bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
				bi.bmiHeader.biWidth = static_cast<LONG>(t.pixels->width);
				bi.bmiHeader.biHeight = -static_cast<LONG>(t.pixels->height);
				bi.bmiHeader.biPlanes = 1;
				bi.bmiHeader.biBitCount = 32;
				void* bits = nullptr;
				e.hBitmap = ::CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
				if (e.hBitmap && bits) memcpy(bits, t.pixels->data.get(), t.pixels->Bytes());
			}
			auto old = m_thumbs.find(t.key);
			if (old != m_thumbs.end()) { m_nThumbBytes -= old->second.nBytes; if (old->second.hBitmap) ::DeleteObject(old->second.hBitmap); m_thumbs.erase(old); }
			m_thumbs[t.key] = e;
			m_nThumbBytes += e.nBytes;
			// placeholder for the image being decoded
			if (m_state == STATE_LOADING && !m_shown && m_nIndex >= 0 && t.key == ThumbKey(m_nIndex) && t.pixels) { m_shown = t.pixels; m_bPlaceholder = true; m_canvas.Invalidate(FALSE); }
		}
		while (m_nThumbBytes > budget && m_thumbs.size() > 1)
		{
			auto oldest = m_thumbs.begin();
			for (auto it = m_thumbs.begin(); it != m_thumbs.end(); ++it) if (it->second.nLastUse < oldest->second.nLastUse) oldest = it;
			m_nThumbBytes -= oldest->second.nBytes;
			if (oldest->second.hBitmap) ::DeleteObject(oldest->second.hBitmap);
			m_thumbs.erase(oldest);
		}
		m_filmstrip.Invalidate(FALSE);
	}
	for (auto& f : frames)
	{
		if (f.nGeneration != m_sink->nAnimationGeneration || !m_animator) continue;
		m_bFrameRequested = false;
		if (!f.pixels) continue;
		if (m_bAnimationStart && f.nIndex == 0)
		{
			// first frame (already on screen from the decode): its delay starts now
			m_bAnimationStart = false;
			m_shown = f.pixels;
			m_nFrame = 0;
			if (m_bAnimationPlaying) SetTimer(TIMER_ANIMATION, (std::max)(20u, f.nDelay), nullptr);
			m_canvas.Invalidate(FALSE);
			RequestFrame();
			continue;
		}
		m_pendingFrame = f.pixels;
		m_nPendingIndex = f.nIndex;
		m_nPendingDelay = f.nDelay;
		if (m_bFrameDue)
		{
			// the timer fired already: shown now
			m_bFrameDue = false;
			OnTimer(TIMER_ANIMATION);
		}
	}
	return 0;
}

// ========================================================================================== navigation

void CImageView::GoTo(int nIndex)
{
	if (m_bEditMode || nIndex < 0 || nIndex >= static_cast<int>(m_files.size())) return;
	NavigateTo(FilePath(nIndex));
}

void CImageView::NavigateTo(const CString& strPath)
{
	CImageDoc* pDoc = GetImageDocument();
	if (!pDoc) return;
	if (!pDoc->Navigate(strPath))
	{
		// the file disappeared or is not an image any more: the folder is listed again
		ListFolder();
		return;
	}
	StartLoad(AppSettingMgr.m_bImageRememberZoom != FALSE);
	UpdateFileLastWriteTime(strPath);
	m_info.m_nScroll = 0;
	m_info.Invalidate(FALSE);
}

// ============================================================================================ geometry

void CImageView::Orientation(int& nTurns, bool& bMirror) const
{
	if (m_bEditMode) { nTurns = m_edit0.nTurns; bMirror = m_edit0.bMirror; }
	else { nTurns = m_nViewTurns; bMirror = m_bViewMirror; }
	nTurns = ((nTurns % 4) + 4) % 4;
}

D2D1_SIZE_F CImageView::OrientedSize() const
{
	float w = 0, h = 0;
	CImageDoc* pDoc = GetImageDocument();
	if (m_shown && !m_bPlaceholder) { w = static_cast<float>(m_shown->width); h = static_cast<float>(m_shown->height); }
	else if (pDoc) { w = static_cast<float>(pDoc->Info().width); h = static_cast<float>(pDoc->Info().height); }
	int t; bool m;
	Orientation(t, m);
	return (t & 1) ? D2D1::SizeF(h, w) : D2D1::SizeF(w, h);
}

D2D1::Matrix3x2F CImageView::OrientMatrix() const
{
	int t; bool mirror;
	Orientation(t, mirror);
	const D2D1_SIZE_F o = OrientedSize();
	const float w = (t & 1) ? o.height : o.width, h = (t & 1) ? o.width : o.height;   // image size
	D2D1::Matrix3x2F m;
	switch (t)
	{
	case 1: m = D2D1::Matrix3x2F(0, 1, -1, 0, h, 0); break;
	case 2: m = D2D1::Matrix3x2F(-1, 0, 0, -1, w, h); break;
	case 3: m = D2D1::Matrix3x2F(0, -1, 1, 0, 0, w); break;
	default: m = D2D1::Matrix3x2F::Identity(); break;
	}
	if (mirror) m = m * D2D1::Matrix3x2F(-1, 0, 0, 1, o.width, 0);
	return m;
}

D2D1::Matrix3x2F CImageView::ScreenMatrix() const
{
	const CRect rc = ViewportRect();
	return D2D1::Matrix3x2F::Scale(m_zoom, m_zoom) * D2D1::Matrix3x2F::Translation(rc.Width() / 2.0f - m_center.x * m_zoom, rc.Height() / 2.0f - m_center.y * m_zoom);
}

D2D1_POINT_2F CImageView::ClientToOriented(CPoint pt) const
{
	const CRect rc = ViewportRect();
	return D2D1::Point2F((pt.x - rc.Width() / 2.0f) / m_zoom + m_center.x, (pt.y - rc.Height() / 2.0f) / m_zoom + m_center.y);
}

float CImageView::FitZoom(ZoomMode mode) const
{
	const CRect rc = ViewportRect();
	const D2D1_SIZE_F o = OrientedSize();
	if (o.width < 1 || o.height < 1 || rc.Width() < 1 || rc.Height() < 1) return 1.0f;
	const float margin = m_bEditMode ? 32 * m_dpi : 0;
	const float fw = (rc.Width() - margin) / o.width, fh = (rc.Height() - margin) / o.height;
	float z = mode == ZOOM_FIT_WIDTH ? fw : (mode == ZOOM_FIT_HEIGHT ? fh : (std::min)(fw, fh));
	// default "fit": small images stay at 100 % (no blurry enlargement)
	if (mode == ZOOM_FIT && AppSettingMgr.m_nImageDefaultZoom == 0 && !m_bEditMode) z = (std::min)(z, 1.0f);
	return (std::max)(ZOOM_MIN, (std::min)(ZOOM_MAX, z));
}

void CImageView::ClampCenter()
{
	const CRect rc = ViewportRect();
	const D2D1_SIZE_F o = OrientedSize();
	auto clamp = [&](float& c, float size, float view)
	{
		const float half = view / (2 * m_zoom);
		if (size * m_zoom <= view) c = size / 2;   // smaller than the view: centered
		else c = (std::max)(half, (std::min)(size - half, c));
	};
	clamp(m_center.x, o.width, static_cast<float>(rc.Width()));
	clamp(m_center.y, o.height, static_cast<float>(rc.Height()));
}

void CImageView::SetZoom(float zoom, ZoomMode mode, const CPoint* pAnchor)
{
	zoom = (std::max)(ZOOM_MIN, (std::min)(ZOOM_MAX, zoom));
	if (mode != ZOOM_CUSTOM) zoom = FitZoom(mode);
	if (pAnchor)
	{
		// the image point under the mouse stays under the mouse
		const D2D1_POINT_2F p = ClientToOriented(*pAnchor);
		const CRect rc = ViewportRect();
		m_center.x = p.x - (pAnchor->x - rc.Width() / 2.0f) / zoom;
		m_center.y = p.y - (pAnchor->y - rc.Height() / 2.0f) / zoom;
	}
	m_zoom = zoom;
	m_zoomMode = mode;
	ClampCenter();
	if (AppSettingMgr.m_bImageShowZoomText)
	{
		m_nZoomTextUntil = ::GetTickCount64() + 900;
		SetTimer(TIMER_ZOOM_TEXT, 950, nullptr);
	}
	UpdateToolbarState();
	m_canvas.Invalidate(FALSE);
}

void CImageView::StepZoom(bool bIn, const CPoint* pAnchor)
{
	float next = bIn ? m_zoom * 1.25f : m_zoom / 1.25f;
	if (bIn) { for (float z : ZOOM_PRESETS) if (z > m_zoom * 1.01f) { next = (std::min)(next, z); break; } }
	else { for (int i = _countof(ZOOM_PRESETS) - 1; i >= 0; --i) if (ZOOM_PRESETS[i] < m_zoom * 0.99f) { next = (std::max)(next, ZOOM_PRESETS[i]); break; } }
	SetZoom(next, ZOOM_CUSTOM, pAnchor);
}

void CImageView::ResetView()
{
	m_nViewTurns = 0;
	m_bViewMirror = false;
	m_zoomMode = AppSettingMgr.m_nImageDefaultZoom == 2 ? ZOOM_CUSTOM : ZOOM_FIT;
	m_zoom = m_zoomMode == ZOOM_CUSTOM ? 1.0f : FitZoom(ZOOM_FIT);
	const D2D1_SIZE_F o = OrientedSize();
	m_center = D2D1::Point2F(o.width / 2, o.height / 2);
	ClampCenter();
}

// =========================================================================================== rendering

bool CImageView::CreateDeviceResources()
{
	if (m_target) return true;
	const CRect rc = ViewportRect();
	D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
	if (FAILED(Img::D2DFactory()->CreateHwndRenderTarget(props, D2D1::HwndRenderTargetProperties(m_canvas.m_hWnd, D2D1::SizeU(static_cast<UINT32>((std::max)(1, rc.Width())), static_cast<UINT32>((std::max)(1, rc.Height())))), &m_target)))
		return false;
	m_target->SetDpi(96, 96);   // one unit = one device pixel: 100 % shows one image pixel per screen pixel
	m_target.QueryInterface(&m_dc);
	if (m_dc) m_dc->CreateEffect(CLSID_D2D1ColorMatrix, &m_colorEffect);
	// checkerboard brush (screen space)
	const UINT cell = static_cast<UINT>(8 * m_dpi);
	std::vector<UINT32> px(4 * cell * cell);
	const UINT32 a = IsDark() ? 0xFF3A3A3A : 0xFFFFFFFF, b = IsDark() ? 0xFF2C2C2C : 0xFFE6E6E6;
	for (UINT y = 0; y < 2 * cell; ++y) for (UINT x = 0; x < 2 * cell; ++x) px[y * 2 * cell + x] = ((x / cell) ^ (y / cell)) ? b : a;
	CComPtr<ID2D1Bitmap> bmp;
	if (SUCCEEDED(m_target->CreateBitmap(D2D1::SizeU(2 * cell, 2 * cell), px.data(), 2 * cell * 4, D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)), &bmp)))
		m_target->CreateBitmapBrush(bmp, D2D1::BitmapBrushProperties(D2D1_EXTEND_MODE_WRAP, D2D1_EXTEND_MODE_WRAP), &m_checker);
	if (!m_textFormat)
	{
		Img::DWriteFactory()->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 15 * m_dpi, L"", &m_textFormat);
		Img::DWriteFactory()->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 12 * m_dpi, L"", &m_smallFormat);
		for (IDWriteTextFormat* f : { m_textFormat.p, m_smallFormat.p })
		{
			if (!f) continue;
			f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
			f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
		}
	}
	return true;
}

void CImageView::DiscardDeviceResources()
{
	m_tiles.clear();
	m_pTilesSource = nullptr;
	m_checker.Release();
	m_colorEffect.Release();
	m_dc.Release();
	m_target.Release();
}

void CImageView::UpdateTiles()
{
	if (!m_shown || !m_dc) { m_tiles.clear(); m_pTilesSource = nullptr; return; }
	if (m_pTilesSource == m_shown.get() && !m_tiles.empty()) return;
	m_tiles.clear();
	m_pTilesSource = m_shown.get();
	const Img::Pixels& p = *m_shown;
	// images larger than the largest texture are drawn as several bitmaps
	const UINT maxSide = (std::max)(1024u, (std::min)(16384u, m_dc->GetMaximumBitmapSize()));
	const D2D1_BITMAP_PROPERTIES1 props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
	for (UINT y = 0; y < p.height; y += maxSide)
	{
		for (UINT x = 0; x < p.width; x += maxSide)
		{
			const UINT w = (std::min)(maxSide, p.width - x), h = (std::min)(maxSide, p.height - y);
			Tile t;
			if (FAILED(m_dc->CreateBitmap(D2D1::SizeU(w, h), p.data.get() + static_cast<size_t>(y) * p.stride + x * 4, p.stride, props, &t.bitmap)))
			{
				m_tiles.clear();
				m_strError = Loc::T("image.not_enough_graphics_memory_to_display_this", L"Not enough graphics memory to display this image.");
				return;
			}
			t.rect = D2D1::RectF(static_cast<float>(x), static_cast<float>(y), static_cast<float>(x + w), static_cast<float>(y + h));
			m_tiles.push_back(t);
		}
	}
}

D2D1_COLOR_F CImageView::BackgroundColor() const
{
	if (m_bFullscreen) return D2D1::ColorF(0, 0, 0);
	COLORREF c;
	switch (AppSettingMgr.m_nImageBackground)
	{
	case 1: c = RGB(28, 28, 28); break;
	case 2: c = RGB(250, 250, 250); break;
	case 3: c = RGB(128, 128, 128); break;
	case 4: c = AppSettingMgr.m_crImageBackground; break;
	default: c = IsDark() ? RGB(32, 32, 32) : RGB(240, 240, 240); break;
	}
	return D2D1::ColorF(GetRValue(c) / 255.0f, GetGValue(c) / 255.0f, GetBValue(c) / 255.0f);
}

D2D1_INTERPOLATION_MODE CImageView::Interpolation() const
{
	// pixels are shown as squares from 400 % (setting), otherwise the scaling quality setting
	if (AppSettingMgr.m_nImageScalingQuality == 2 || (AppSettingMgr.m_bImageShowPixels && m_zoom >= 4.0f && !m_bPlaceholder)) return D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR;
	if (AppSettingMgr.m_nImageScalingQuality == 1) return D2D1_INTERPOLATION_MODE_LINEAR;
	return D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC;
}

void CImageView::DrawCenteredText(ID2D1DeviceContext* dc, const CString& s, bool bSmall, float y)
{
	IDWriteTextFormat* f = bSmall ? m_smallFormat : m_textFormat;
	if (!f || s.IsEmpty()) return;
	const CRect rc = ViewportRect();
	CComPtr<IDWriteTextLayout> layout;
	if (FAILED(Img::DWriteFactory()->CreateTextLayout(s, s.GetLength(), f, rc.Width() * 0.8f, 2000, &layout))) return;
	DWRITE_TEXT_METRICS m;
	layout->GetMetrics(&m);
	const float pad = 10 * m_dpi;
	const float cy = y < 0 ? rc.Height() / 2.0f : y;
	const D2D1_RECT_F box = D2D1::RectF(rc.Width() / 2.0f - m.width / 2 - pad, cy - m.height / 2 - pad / 2, rc.Width() / 2.0f + m.width / 2 + pad, cy + m.height / 2 + pad / 2);
	CComPtr<ID2D1SolidColorBrush> back, fore;
	dc->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0, 0.65f), &back);
	dc->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1), &fore);
	if (!back || !fore) return;
	dc->FillRoundedRectangle(D2D1::RoundedRect(box, 6 * m_dpi, 6 * m_dpi), back);
	layout->SetMaxWidth(box.right - box.left);
	layout->SetMaxHeight(box.bottom - box.top);
	dc->DrawTextLayout(D2D1::Point2F(box.left, box.top), layout, fore);
}

void CImageView::Paint()
{
	if (!CreateDeviceResources() || !m_dc) return;
	ID2D1DeviceContext* dc = m_dc;
	dc->BeginDraw();
	dc->SetTransform(D2D1::Matrix3x2F::Identity());
	dc->Clear(BackgroundColor());
	CImageDoc* pDoc = GetImageDocument();
	if (m_shown)
	{
		UpdateTiles();
		const D2D1::Matrix3x2F screen = ScreenMatrix();
		D2D1::Matrix3x2F image = OrientMatrix() * screen;
		if (m_bPlaceholder && pDoc && m_shown->width && m_shown->height)
		{
			// thumbnail stretched to the size of the image being decoded
			const float sx = static_cast<float>(pDoc->Info().width) / m_shown->width, sy = static_cast<float>(pDoc->Info().height) / m_shown->height;
			image = D2D1::Matrix3x2F::Scale(sx, sy) * image;
		}
		const D2D1_SIZE_F o = OrientedSize();
		// checkerboard behind transparent images (screen space, does not scale)
		if (AppSettingMgr.m_bImageCheckerboard && m_checker && pDoc && pDoc->Info().hasAlpha)
		{
			const D2D1_POINT_2F a = Apply(screen, D2D1::Point2F(0, 0)), b = Apply(screen, D2D1::Point2F(o.width, o.height));
			dc->FillRectangle(Normalize(a, b), m_checker);
		}
		dc->SetTransform(image);
		const D2D1_INTERPOLATION_MODE interp = Interpolation();
		const bool bAdjust = m_bEditMode && !m_edit0.adjust.IsIdentity() && m_colorEffect;
		if (bAdjust)
		{
			float m[5][4];
			m_edit0.adjust.Matrix(m);
			D2D1_MATRIX_5X4_F mat;
			memcpy(&mat, m, sizeof(mat));
			m_colorEffect->SetValue(D2D1_COLORMATRIX_PROP_COLOR_MATRIX, mat);
			m_colorEffect->SetValue(D2D1_COLORMATRIX_PROP_ALPHA_MODE, D2D1_COLORMATRIX_ALPHA_MODE_PREMULTIPLIED);
			m_colorEffect->SetValue(D2D1_COLORMATRIX_PROP_CLAMP_OUTPUT, TRUE);
		}
		for (const Tile& t : m_tiles)
		{
			if (bAdjust)
			{
				m_colorEffect->SetInput(0, t.bitmap);
				dc->DrawImage(m_colorEffect, D2D1::Point2F(t.rect.left, t.rect.top), interp);
			}
			else dc->DrawBitmap(t.bitmap, t.rect, 1.0f, interp, nullptr);
		}
		if (m_bEditMode)
		{
			// markup in edit space
			dc->SetTransform(screen);
			dc->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
			for (size_t i = 0; i < m_edit0.marks.size(); ++i)
			{
				Img::DrawAnnotation(dc, m_edit0.marks[i]);
				if (static_cast<int>(i) == m_nSelectedMark && m_nEditTab == 2)
				{
					CComPtr<ID2D1SolidColorBrush> brush;
					CComPtr<ID2D1StrokeStyle> dash;
					dc->CreateSolidColorBrush(D2D1::ColorF(0.0f, 0.47f, 0.84f), &brush);
					Img::D2DFactory()->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_LINE_JOIN_MITER, 10, D2D1_DASH_STYLE_DASH), nullptr, 0, &dash);
					if (brush) dc->DrawRectangle(m_edit0.marks[i].Bounds(), brush, 1.5f / m_zoom, dash);
				}
			}
			dc->SetTransform(D2D1::Matrix3x2F::Identity());
			if (m_nEditTab == 0) DrawCropOverlay(dc);
		}
	}
	dc->SetTransform(D2D1::Matrix3x2F::Identity());
	if (m_state == STATE_ERROR)
	{
		CString s;
		s.Format(_T("%s\n\n%s"), (LPCTSTR)PathFindFileName(ImagePath()), (LPCTSTR)m_strError);
		DrawCenteredText(dc, s, false);
	}
	else if (!m_strError.IsEmpty()) DrawCenteredText(dc, m_strError, false);
	else if (m_state == STATE_LOADING && ::GetTickCount64() - m_nLoadStart >= 250) DrawCenteredText(dc, Loc::T("common.loading", L"Loading..."), false);
	if (::GetTickCount64() < m_nZoomTextUntil && m_shown)
	{
		CString s;
		s.Format(_T("%d%%"), static_cast<int>(m_zoom * 100 + 0.5f));
		DrawCenteredText(dc, s, true, ViewportRect().Height() - 40 * m_dpi);
	}
	if (pDoc && pDoc->Info().reduced && m_state == STATE_READY && !m_bEditMode)
	{
		CString s;
		s = Loc::F("image.reduced_preview_original_x_read_only", L"Reduced preview (original {1} x {2}): read-only", pDoc->Info().originalWidth, pDoc->Info().originalHeight);
		DrawCenteredText(dc, s, true, 24 * m_dpi);
	}
	if (m_bSlideshow && m_bSlideshowPaused) DrawCenteredText(dc, Loc::T("image.slideshow_paused_space_to_resume_esc_to_stop", L"Slideshow paused (Space to resume, Esc to stop)"), true, 24 * m_dpi);
	const HRESULT hr = dc->EndDraw();
	if (hr == D2DERR_RECREATE_TARGET)
	{
		// device lost (driver update, remote session, ...): everything is created again on the next paint
		DiscardDeviceResources();
		m_canvas.Invalidate(FALSE);
	}
}

void CImageView::DrawCropOverlay(ID2D1DeviceContext* dc)
{
	const D2D1::Matrix3x2F screen = ScreenMatrix();
	const D2D1_RECT_F c = CropRect();
	const D2D1_SIZE_F o = OrientedSize();
	const D2D1_RECT_F img = Normalize(Apply(screen, D2D1::Point2F(0, 0)), Apply(screen, D2D1::Point2F(o.width, o.height)));
	const D2D1_RECT_F r = Normalize(Apply(screen, D2D1::Point2F(c.left, c.top)), Apply(screen, D2D1::Point2F(c.right, c.bottom)));
	CComPtr<ID2D1SolidColorBrush> dim, line, handle;
	dc->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0, 0.55f), &dim);
	dc->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 0.9f), &line);
	dc->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1), &handle);
	if (!dim || !line || !handle) return;
	// dimmed outside of the crop rectangle
	dc->FillRectangle(D2D1::RectF(img.left, img.top, img.right, r.top), dim);
	dc->FillRectangle(D2D1::RectF(img.left, r.bottom, img.right, img.bottom), dim);
	dc->FillRectangle(D2D1::RectF(img.left, r.top, r.left, r.bottom), dim);
	dc->FillRectangle(D2D1::RectF(r.right, r.top, img.right, r.bottom), dim);
	dc->DrawRectangle(r, line, 1.5f * m_dpi);
	// rule of thirds
	line->SetOpacity(0.45f);
	for (int i = 1; i <= 2; ++i)
	{
		const float x = r.left + (r.right - r.left) * i / 3, y = r.top + (r.bottom - r.top) * i / 3;
		dc->DrawLine(D2D1::Point2F(x, r.top), D2D1::Point2F(x, r.bottom), line, 1.0f);
		dc->DrawLine(D2D1::Point2F(r.left, y), D2D1::Point2F(r.right, y), line, 1.0f);
	}
	// corner and edge handles
	const float h = 5 * m_dpi;
	const D2D1_POINT_2F pts[8] = { { r.left, r.top }, { (r.left + r.right) / 2, r.top }, { r.right, r.top }, { r.right, (r.top + r.bottom) / 2 },
		{ r.right, r.bottom }, { (r.left + r.right) / 2, r.bottom }, { r.left, r.bottom }, { r.left, (r.top + r.bottom) / 2 } };
	for (const auto& p : pts) dc->FillRectangle(D2D1::RectF(p.x - h, p.y - h, p.x + h, p.y + h), handle);
	CString s;
	s.Format(_T("%d x %d"), static_cast<int>(c.right - c.left + 0.5f), static_cast<int>(c.bottom - c.top + 0.5f));
	DrawCenteredText(dc, s, true, (std::min)(static_cast<float>(ViewportRect().Height()) - 20 * m_dpi, r.bottom + 22 * m_dpi));
}

// =========================================================================================== edit mode

D2D1_RECT_F CImageView::CropRect() const
{
	const D2D1_SIZE_F o = OrientedSize();
	if (IsEmptyRect(m_edit0.crop)) return D2D1::RectF(0, 0, o.width, o.height);
	return m_edit0.crop;
}

float CImageView::RatioValue(int nIndex) const
{
	static const float ratios[] = { 0, -1, 1.0f, 4.0f / 3, 3.0f / 2, 16.0f / 9, 9.0f / 16, 4.0f / 5 };
	if (nIndex <= 0 || nIndex >= _countof(ratios)) return 0;
	if (ratios[nIndex] < 0)
	{
		const D2D1_SIZE_F o = OrientedSize();
		return o.height > 0 ? o.width / o.height : 0;
	}
	return ratios[nIndex];
}

void CImageView::EnterEdit(int nTab)
{
	CImageDoc* pDoc = GetImageDocument();
	if (!pDoc || !pDoc->CanEdit())
	{
		if (pDoc && pDoc->Info().animated) Msg::Show("Image.Edit.Animated");
		else if (pDoc && pDoc->Info().reduced) Msg::Show("Image.Edit.TooLarge");
		return;
	}
	if (m_bSlideshow) StopSlideshow();
	if (!m_bEditMode)
	{
		// viewing transformations are not edits: the image is shown as it is in the file
		m_nViewTurns = 0;
		m_bViewMirror = false;
		m_bEditMode = true;
		m_edit0 = EditState();
		m_editHistory.assign(1, m_edit0);
		m_nEditCurrent = 0;
		m_nSelectedMark = -1;
		m_nCropRatio = 0;
		RecalcLayout();
		SetZoom(m_zoom, ZOOM_FIT);
	}
	m_nEditTab = nTab;
	m_edit.Relayout();
	UpdateToolbarState();
	m_canvas.Invalidate(FALSE);
	m_canvas.SetFocus();
}

void CImageView::PushEditState()
{
	m_editHistory.resize(m_nEditCurrent + 1);
	m_editHistory.push_back(m_edit0);
	m_nEditCurrent = m_editHistory.size() - 1;
	m_edit.Invalidate(FALSE);
	m_canvas.Invalidate(FALSE);
	UpdateToolbarState();
}

void CImageView::EditUndo()
{
	if (m_nEditCurrent == 0) return;
	m_edit0 = m_editHistory[--m_nEditCurrent];
	m_nSelectedMark = -1;
	m_zoom = FitZoom(ZOOM_FIT);
	ClampCenter();
	m_edit.SyncFromState();
	m_canvas.Invalidate(FALSE);
	UpdateToolbarState();
}

void CImageView::EditRedo()
{
	if (m_nEditCurrent + 1 >= m_editHistory.size()) return;
	m_edit0 = m_editHistory[++m_nEditCurrent];
	m_nSelectedMark = -1;
	m_zoom = FitZoom(ZOOM_FIT);
	ClampCenter();
	m_edit.SyncFromState();
	m_canvas.Invalidate(FALSE);
	UpdateToolbarState();
}

void CImageView::EditRotate(int nDelta)
{
	// the crop rectangle and the marks follow the image (edit space coordinates)
	const D2D1_SIZE_F o = OrientedSize();
	auto map = [&](D2D1_POINT_2F p) { return nDelta > 0 ? D2D1::Point2F(o.height - p.y, p.x) : D2D1::Point2F(p.y, o.width - p.x); };
	if (!IsEmptyRect(m_edit0.crop)) m_edit0.crop = Normalize(map(D2D1::Point2F(m_edit0.crop.left, m_edit0.crop.top)), map(D2D1::Point2F(m_edit0.crop.right, m_edit0.crop.bottom)));
	for (auto& m : m_edit0.marks)
	{
		for (auto& p : m.points) p = map(p);
	}
	// rotate after a mirror = mirror after the opposite rotation
	m_edit0.nTurns += m_edit0.bMirror ? -nDelta : nDelta;
	m_edit0.nTurns = ((m_edit0.nTurns % 4) + 4) % 4;
	m_zoom = FitZoom(ZOOM_FIT);
	m_center = D2D1::Point2F(o.height / 2, o.width / 2);
	ClampCenter();
	PushEditState();
}

void CImageView::EditFlip(bool bVertical)
{
	const D2D1_SIZE_F o = OrientedSize();
	auto map = [&](D2D1_POINT_2F p) { return bVertical ? D2D1::Point2F(p.x, o.height - p.y) : D2D1::Point2F(o.width - p.x, p.y); };
	if (!IsEmptyRect(m_edit0.crop)) m_edit0.crop = Normalize(map(D2D1::Point2F(m_edit0.crop.left, m_edit0.crop.top)), map(D2D1::Point2F(m_edit0.crop.right, m_edit0.crop.bottom)));
	for (auto& m : m_edit0.marks) for (auto& p : m.points) p = map(p);
	m_edit0.bMirror = !m_edit0.bMirror;
	if (bVertical) m_edit0.nTurns = (m_edit0.nTurns + 2) % 4;   // vertical flip = mirror + half turn
	PushEditState();
}

void CImageView::SetCropRatio(int nIndex)
{
	m_nCropRatio = nIndex;
	const float r = RatioValue(nIndex);
	if (r > 0)
	{
		// largest rectangle with the ratio, centered in the current crop
		const D2D1_RECT_F c = CropRect();
		float w = c.right - c.left, h = c.bottom - c.top;
		if (w / h > r) w = h * r; else h = w / r;
		const float cx = (c.left + c.right) / 2, cy = (c.top + c.bottom) / 2;
		const D2D1_SIZE_F o = OrientedSize();
		D2D1_RECT_F n = D2D1::RectF(cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2);
		if (n.left < 0) { n.right -= n.left; n.left = 0; }
		if (n.top < 0) { n.bottom -= n.top; n.top = 0; }
		if (n.right > o.width) { n.left -= n.right - o.width; n.right = o.width; }
		if (n.bottom > o.height) { n.top -= n.bottom - o.height; n.bottom = o.height; }
		m_edit0.crop = n;
	}
	PushEditState();
}

int CImageView::CropHandleAt(CPoint pt) const
{
	const D2D1::Matrix3x2F screen = ScreenMatrix();
	const D2D1_RECT_F c = CropRect();
	const D2D1_RECT_F r = Normalize(Apply(screen, D2D1::Point2F(c.left, c.top)), Apply(screen, D2D1::Point2F(c.right, c.bottom)));
	const float tol = 9 * m_dpi;
	const D2D1_POINT_2F pts[8] = { { r.left, r.top }, { (r.left + r.right) / 2, r.top }, { r.right, r.top }, { r.right, (r.top + r.bottom) / 2 },
		{ r.right, r.bottom }, { (r.left + r.right) / 2, r.bottom }, { r.left, r.bottom }, { r.left, (r.top + r.bottom) / 2 } };
	for (int i = 0; i < 8; ++i) if (fabsf(pt.x - pts[i].x) <= tol && fabsf(pt.y - pts[i].y) <= tol) return 3 + i;
	if (pt.x > r.left && pt.x < r.right && pt.y > r.top && pt.y < r.bottom) return 2;
	return 1;
}

void CImageView::UpdateCropDrag(D2D1_POINT_2F p, bool bShift)
{
	const D2D1_SIZE_F o = OrientedSize();
	p.x = (std::max)(0.0f, (std::min)(o.width, p.x));
	p.y = (std::max)(0.0f, (std::min)(o.height, p.y));
	D2D1_RECT_F r = m_cropDragStart;
	const float ratio = RatioValue(m_nCropRatio) > 0 ? RatioValue(m_nCropRatio) : (bShift ? (r.bottom > r.top ? (r.right - r.left) / (r.bottom - r.top) : 1.0f) : 0);
	switch (m_nDrag)
	{
	case 1: r = Normalize(m_ptDragStart, p); break;
	case 2:
	{
		const float dx = p.x - m_ptDragStart.x, dy = p.y - m_ptDragStart.y;
		const float w = r.right - r.left, h = r.bottom - r.top;
		r.left = (std::max)(0.0f, (std::min)(o.width - w, r.left + dx));
		r.top = (std::max)(0.0f, (std::min)(o.height - h, r.top + dy));
		r.right = r.left + w;
		r.bottom = r.top + h;
		m_edit0.crop = r;
		return;
	}
	default:
	{
		const int h = m_nDrag - 3;   // 0 TL, 1 T, 2 TR, 3 R, 4 BR, 5 B, 6 BL, 7 L
		if (h == 0 || h == 6 || h == 7) r.left = p.x;
		if (h == 2 || h == 3 || h == 4) r.right = p.x;
		if (h == 0 || h == 1 || h == 2) r.top = p.y;
		if (h == 4 || h == 5 || h == 6) r.bottom = p.y;
		r = Normalize(D2D1::Point2F(r.left, r.top), D2D1::Point2F(r.right, r.bottom));
	}
	}
	if (ratio > 0 && m_nDrag != 2)
	{
		// keep the ratio: the height follows the width (inside the image)
		float w = r.right - r.left, h = w / ratio;
		if (r.top + h > o.height) { h = o.height - r.top; w = h * ratio; }
		if (m_nDrag == 1 && p.y < m_ptDragStart.y) r.top = r.bottom - h; else r.bottom = r.top + h;
		if (m_nDrag == 1 && p.x < m_ptDragStart.x) r.left = r.right - w; else r.right = r.left + w;
	}
	m_edit0.crop = r;
}

int CImageView::MarkAt(D2D1_POINT_2F p) const
{
	for (int i = static_cast<int>(m_edit0.marks.size()) - 1; i >= 0; --i)
	{
		const D2D1_RECT_F b = m_edit0.marks[i].Bounds();
		const float tol = 4 / m_zoom;
		if (p.x >= b.left - tol && p.x <= b.right + tol && p.y >= b.top - tol && p.y <= b.bottom + tol) return i;
	}
	return -1;
}

void CImageView::OnCanvasDown(CPoint pt, UINT nFlags)
{
	const D2D1_POINT_2F p = ClientToOriented(pt);
	m_ptDragStart = p;
	if (m_nEditTab == 0)
	{
		m_nDrag = CropHandleAt(pt);
		// no crop yet (whole image): dragging inside draws a new rectangle
		if (m_nDrag == 2 && IsEmptyRect(m_edit0.crop)) m_nDrag = 1;
		m_cropDragStart = CropRect();
		if (m_nDrag == 1) UpdateCropDrag(p, (nFlags & MK_SHIFT) != 0);
		return;
	}
	// markup
	if (m_nMarkTool == 0)
	{
		m_nSelectedMark = MarkAt(p);
		m_nDrag = m_nSelectedMark >= 0 ? 12 : 0;
		if (m_nSelectedMark >= 0)
		{
			const auto& m = m_edit0.marks[m_nSelectedMark];
			m_markColor = m.color; m_markWidth = m.width; m_markOpacity = m.opacity; m_markFont = m.fontSize;
			m_edit.SyncFromState();
		}
		m_canvas.Invalidate(FALSE);
		m_edit.Invalidate(FALSE);
		return;
	}
	Img::Annotation a;
	a.kind = static_cast<Img::Annotation::Kind>(m_nMarkTool - 1);
	a.color = m_markColor;
	a.width = m_markWidth / m_zoom * m_dpi;     // the width chosen on screen
	a.opacity = m_markOpacity;
	a.fontSize = m_markFont / m_zoom * m_dpi;
	if (m_nMarkTool == 6)
	{
		ReleaseCapture();
		CImageInputDlg dlg(Loc::T("image.add_text", L"Add Text"), Loc::T("image.text", L"Text:"), CString());
		if (dlg.DoModal() != IDOK || dlg.m_strValue.IsEmpty()) return;
		a.text = static_cast<LPCWSTR>(dlg.m_strValue);
		a.points.push_back(p);
		m_edit0.marks.push_back(a);
		m_nSelectedMark = static_cast<int>(m_edit0.marks.size()) - 1;
		PushEditState();
		return;
	}
	a.points.push_back(p);
	if (a.kind != Img::Annotation::PEN) a.points.push_back(p);
	m_edit0.marks.push_back(a);
	m_nSelectedMark = -1;
	m_nDrag = 11;
	m_canvas.Invalidate(FALSE);
}

void CImageView::OnCanvasMove(CPoint pt, UINT nFlags)
{
	const D2D1_POINT_2F p = ClientToOriented(pt);
	if (m_nDrag >= 1 && m_nDrag <= 10) UpdateCropDrag(p, (nFlags & MK_SHIFT) != 0);
	else if (m_nDrag == 11 && !m_edit0.marks.empty())
	{
		auto& a = m_edit0.marks.back();
		if (a.kind == Img::Annotation::PEN)
		{
			const auto& last = a.points.back();
			if (fabsf(last.x - p.x) * m_zoom + fabsf(last.y - p.y) * m_zoom >= 2) a.points.push_back(p);
		}
		else a.points.back() = p;
	}
	else if (m_nDrag == 12 && m_nSelectedMark >= 0)
	{
		auto& a = m_edit0.marks[m_nSelectedMark];
		const float dx = p.x - m_ptDragStart.x, dy = p.y - m_ptDragStart.y;
		for (auto& q : a.points) { q.x += dx; q.y += dy; }
		m_ptDragStart = p;
	}
	m_canvas.Invalidate(FALSE);
	if (m_nEditTab == 0) m_edit.Invalidate(FALSE);
}

void CImageView::OnCanvasUp(CPoint)
{
	const int drag = m_nDrag;
	m_nDrag = 0;
	if (drag >= 1 && drag <= 10)
	{
		// a click without dragging leaves the crop as it was
		if (IsEmptyRect(m_edit0.crop) || (m_edit0.crop.right - m_edit0.crop.left) * m_zoom < 3 || (m_edit0.crop.bottom - m_edit0.crop.top) * m_zoom < 3) m_edit0.crop = m_cropDragStart;
		const D2D1_SIZE_F o = OrientedSize();
		if (fabsf(m_edit0.crop.left) < 0.5f && fabsf(m_edit0.crop.top) < 0.5f && fabsf(m_edit0.crop.right - o.width) < 0.5f && fabsf(m_edit0.crop.bottom - o.height) < 0.5f) m_edit0.crop = D2D1::RectF();
		if (memcmp(&m_edit0.crop, &m_editHistory[m_nEditCurrent].crop, sizeof(D2D1_RECT_F)) != 0) PushEditState();
	}
	else if (drag == 11 && !m_edit0.marks.empty())
	{
		const D2D1_RECT_F b = m_edit0.marks.back().Bounds();
		if ((b.right - b.left) * m_zoom < 4 && (b.bottom - b.top) * m_zoom < 4 && m_edit0.marks.back().kind != Img::Annotation::PEN) m_edit0.marks.pop_back();
		else PushEditState();
	}
	else if (drag == 12) PushEditState();
	m_canvas.Invalidate(FALSE);
}

void CImageView::ApplyEdit()
{
	CImageDoc* pDoc = GetImageDocument();
	if (!m_bEditMode || !pDoc) return;
	const EditState s = m_edit0;
	const D2D1_SIZE_F o = OrientedSize();
	const bool bCrop = !IsEmptyRect(s.crop);
	const bool bChanged = (s.nTurns % 4) != 0 || s.bMirror || bCrop || !s.adjust.IsIdentity() || !s.marks.empty();
	if (bChanged)
	{
		CWaitCursor wait;
		auto start = OSUtils::StartBenchmark();
		Img::PixelsPtr p = pDoc->Pixels();
		CString strAction;
		// full resolution: orientation, colors, markup, crop (in this order, as previewed)
		if (p && ((s.nTurns % 4) != 0 || s.bMirror)) { p = Img::Transform(*p, s.nTurns, s.bMirror); strAction += CString(strAction.IsEmpty() ? _T("") : _T(", ")) + _T("Rotate/Flip"); }
		if (p && !s.adjust.IsIdentity()) { p = Img::Adjust(*p, s.adjust); strAction += Loc::F("image.adjust", L"{1}Adjust", CString(strAction.IsEmpty() ? _T("") : _T(", "))); }
		if (p && !s.marks.empty()) { p = Img::RenderAnnotations(*p, s.marks); strAction += Loc::F("image.markup", L"{1}Markup", CString(strAction.IsEmpty() ? _T("") : _T(", "))); }
		if (p && bCrop)
		{
			RECT rc = { static_cast<LONG>(floorf(s.crop.left + 0.5f)), static_cast<LONG>(floorf(s.crop.top + 0.5f)), static_cast<LONG>(floorf(s.crop.right + 0.5f)), static_cast<LONG>(floorf(s.crop.bottom + 0.5f)) };
			rc.right = (std::min)(rc.right, static_cast<LONG>(o.width));
			rc.bottom = (std::min)(rc.bottom, static_cast<LONG>(o.height));
			if (rc.right - rc.left < 1 || rc.bottom - rc.top < 1) { Msg::Show("Image.Crop.Empty"); return; }
			p = Img::Crop(*p, rc);
			strAction += Loc::F("image.crop", L"{1}Crop", CString(strAction.IsEmpty() ? _T("") : _T(", ")));
		}
		if (!p)
		{
			Msg::Show("Image.Edit.NoMemory");
			return;
		}
		strAction.Trim();
		pDoc->Commit(p, strAction);
		m_shown = p;
		OSUtils::LogStopBenchmark(Log::Component::Image, start, Loc::F("image.applied_x", L"{1} applied ({2} x {3})", (LPCTSTR)strAction, p->width, p->height));
	}
	m_bEditMode = false;
	m_editHistory.clear();
	m_nEditCurrent = 0;
	m_edit0 = EditState();
	RecalcLayout();
	ResetView();
	UpdateToolbarState();
	m_canvas.Invalidate(FALSE);
	m_info.Invalidate(FALSE);
}

void CImageView::CancelEdit()
{
	if (!m_bEditMode) return;
	m_bEditMode = false;
	m_editHistory.clear();
	m_nEditCurrent = 0;
	m_edit0 = EditState();
	m_nDrag = 0;
	RecalcLayout();
	ResetView();
	UpdateToolbarState();
	m_canvas.Invalidate(FALSE);
}

// ============================================================================================ commands

bool CImageView::IsCommandChecked(UINT nID) const
{
	switch (nID)
	{
	case ID_IMAGE_ZOOM_FIT: return m_zoomMode == ZOOM_FIT;
	case ID_IMAGE_ZOOM_FIT_WIDTH: return m_zoomMode == ZOOM_FIT_WIDTH;
	case ID_IMAGE_ZOOM_FIT_HEIGHT: return m_zoomMode == ZOOM_FIT_HEIGHT;
	case ID_IMAGE_ZOOM_ACTUAL: return m_zoomMode == ZOOM_CUSTOM && fabsf(m_zoom - 1.0f) < 0.001f;
	case ID_IMAGE_EDIT: return m_bEditMode;
	case ID_IMAGE_CROP: return m_bEditMode && m_nEditTab == 0;
	case ID_IMAGE_ADJUST: return m_bEditMode && m_nEditTab == 1;
	case ID_IMAGE_MARKUP: return m_bEditMode && m_nEditTab == 2;
	case ID_IMAGE_SLIDESHOW: return m_bSlideshow;
	case ID_IMAGE_FULLSCREEN: return m_bFullscreen;
	case ID_IMAGE_INFO: return m_bInfoPanel;
	case ID_IMAGE_FILMSTRIP: return m_bFilmstrip && !(GetImageDocument() && GetImageDocument()->IsVirtual());
	case ID_IMAGE_MIRROR: return m_bViewMirror && !m_bEditMode;
	case ID_IMAGE_GIF_PAUSE: return m_animator && !m_bAnimationPlaying;
	case ID_IMAGE_SORT_DESCENDING: return AppSettingMgr.m_bImageSortDescending != FALSE;
	case ID_IMAGE_CHECKERBOARD: return AppSettingMgr.m_bImageCheckerboard != FALSE;
	case ID_IMAGE_SHOW_PIXELS: return AppSettingMgr.m_bImageShowPixels != FALSE;
	case ID_IMAGE_SLIDESHOW_RANDOM: return AppSettingMgr.m_bImageSlideshowRandom != FALSE;
	case ID_IMAGE_SLIDESHOW_LOOP: return AppSettingMgr.m_bImageSlideshowLoop != FALSE;
	}
	if (nID >= ID_IMAGE_SORT_NAME && nID <= ID_IMAGE_SORT_TYPE) return static_cast<int>(nID - ID_IMAGE_SORT_NAME) == AppSettingMgr.m_nImageSortOrder;
	if (nID >= ID_IMAGE_BG_THEME && nID <= ID_IMAGE_BG_CUSTOM) return static_cast<int>(nID - ID_IMAGE_BG_THEME) == AppSettingMgr.m_nImageBackground;
	if (nID >= ID_IMAGE_SLIDESHOW_INTERVAL_FIRST && nID <= ID_IMAGE_SLIDESHOW_INTERVAL_LAST) return SLIDESHOW_INTERVALS[nID - ID_IMAGE_SLIDESHOW_INTERVAL_FIRST] == AppSettingMgr.m_nImageSlideshowInterval;
	return false;
}

bool CImageView::IsCommandEnabled(UINT nID) const
{
	CImageDoc* pDoc = GetImageDocument();
	const bool bImage = m_shown && m_state == STATE_READY;
	const bool bFile = pDoc && PathFileExists(pDoc->GetPathName());
	const int n = static_cast<int>(m_files.size());
	switch (nID)
	{
	case ID_IMAGE_OPEN: return true;
	case ID_IMAGE_PREVIOUS: case ID_IMAGE_FIRST: return !m_bEditMode && m_bFolderListed && m_nIndex > 0;
	case ID_IMAGE_NEXT: case ID_IMAGE_LAST: return !m_bEditMode && m_bFolderListed && m_nIndex >= 0 && m_nIndex < n - 1;
	case ID_IMAGE_ZOOM_IN: case ID_IMAGE_ZOOM_OUT: case ID_IMAGE_ZOOM_ACTUAL: case ID_IMAGE_ZOOM_FIT: case ID_IMAGE_ZOOM_FIT_WIDTH: case ID_IMAGE_ZOOM_FIT_HEIGHT: case ID_IMAGE_ZOOM_MENU:
		return m_shown != nullptr;
	case ID_IMAGE_LEFT_ROTATE: case ID_IMAGE_RIGHT_ROTATE: case ID_IMAGE_ROTATE_180: case ID_IMAGE_MIRROR: case ID_IMAGE_FLIP: case ID_IMAGE_RETURN_ORIGINAL:
		return bImage && !m_bEditMode;
	case ID_IMAGE_EDIT: case ID_IMAGE_CROP: case ID_IMAGE_ADJUST: case ID_IMAGE_MARKUP: return bImage && pDoc->CanEdit();
	case ID_IMAGE_RESIZE: return bImage && pDoc->CanEdit() && !m_bEditMode;
	case ID_IMAGE_EDIT_APPLY: case ID_IMAGE_EDIT_CANCEL: return m_bEditMode;
	case ID_IMAGE_SLIDESHOW: return !m_bEditMode && m_bFolderListed && n > 0;
	case ID_IMAGE_FULLSCREEN: case ID_IMAGE_INFO: case ID_IMAGE_MORE: return true;
	case ID_IMAGE_FILMSTRIP: return !m_bEditMode && !m_bFullscreen && !(GetImageDocument() && GetImageDocument()->IsVirtual());
	case ID_IMAGE_DELETE: case ID_IMAGE_RENAME: return bFile && !m_bEditMode;
	case ID_IMAGE_RELOAD: case ID_IMAGE_OPEN_LOCATION: case ID_IMAGE_OPEN_DEFAULT_APP: case ID_IMAGE_SHOW_SYSTEM_MENU: return bFile;
	case ID_IMAGE_COPY_PATH: case ID_IMAGE_COPY_NAME: case ID_IMAGE_COPY_INFO: return pDoc != nullptr;
	case ID_IMAGE_EDIT_COPY: return bImage;
	case ID_IMAGE_NEXT_FRAME: case ID_IMAGE_PREVIOUS_FRAME: return pDoc && pDoc->Info().frameCount > 1 && !pDoc->Info().animated && !m_bEditMode && !pDoc->IsModified();
	case ID_IMAGE_GIF_PAUSE: return m_animator != nullptr;
	}
	return true;
}

void CImageView::Execute(UINT nID)
{
	const int n = static_cast<int>(m_files.size());
	if (!IsCommandEnabled(nID)) return;
	switch (nID)
	{
	case ID_IMAGE_OPEN: AfxGetMainWnd()->PostMessage(WM_COMMAND, ID_FILE_OPEN); break;
	case ID_IMAGE_PREVIOUS: GoTo(m_nIndex - 1); break;
	case ID_IMAGE_NEXT: GoTo(m_nIndex + 1); break;
	case ID_IMAGE_FIRST: GoTo(0); break;
	case ID_IMAGE_LAST: GoTo(n - 1); break;
	case ID_IMAGE_ZOOM_IN: StepZoom(true); break;
	case ID_IMAGE_ZOOM_OUT: StepZoom(false); break;
	case ID_IMAGE_ZOOM_ACTUAL: SetZoom(1.0f, ZOOM_CUSTOM); break;
	case ID_IMAGE_ZOOM_FIT: SetZoom(m_zoom, ZOOM_FIT); break;
	case ID_IMAGE_ZOOM_FIT_WIDTH: SetZoom(m_zoom, ZOOM_FIT_WIDTH); break;
	case ID_IMAGE_ZOOM_FIT_HEIGHT: SetZoom(m_zoom, ZOOM_FIT_HEIGHT); break;
	case ID_IMAGE_LEFT_ROTATE: RotateView(-1); break;
	case ID_IMAGE_RIGHT_ROTATE: RotateView(1); break;
	case ID_IMAGE_ROTATE_180: RotateView(2); break;
	case ID_IMAGE_MIRROR: MirrorView(false); break;
	case ID_IMAGE_FLIP: MirrorView(true); break;
	case ID_IMAGE_RETURN_ORIGINAL: ResetView(); m_canvas.Invalidate(FALSE); break;
	case ID_IMAGE_EDIT: if (m_bEditMode) CancelEdit(); else EnterEdit(1); break;
	case ID_IMAGE_CROP: EnterEdit(0); break;
	case ID_IMAGE_ADJUST: EnterEdit(1); break;
	case ID_IMAGE_MARKUP: EnterEdit(2); break;
	case ID_IMAGE_EDIT_APPLY: ApplyEdit(); break;
	case ID_IMAGE_EDIT_CANCEL: CancelEdit(); break;
	case ID_IMAGE_RESIZE: ResizeImage(); break;
	case ID_IMAGE_SLIDESHOW: if (m_bSlideshow) StopSlideshow(); else StartSlideshow(); break;
	case ID_IMAGE_FULLSCREEN: ToggleFullscreen(); break;
	case ID_IMAGE_INFO: m_bInfoPanel = !m_bInfoPanel; AppSettingMgr.m_bImageShowInfoPanel = m_bInfoPanel; RecalcLayout(); break;
	case ID_IMAGE_FILMSTRIP: m_bFilmstrip = !m_bFilmstrip; AppSettingMgr.m_bImageShowFilmstrip = m_bFilmstrip; RecalcLayout(); break;
	case ID_IMAGE_DELETE: DeleteImage(); break;
	case ID_IMAGE_RENAME: RenameImage(); break;
	case ID_IMAGE_RELOAD: ReloadImage(); break;
	case ID_IMAGE_EDIT_COPY: CopyImage(); break;
	case ID_IMAGE_COPY_PATH: CopyText(VirtualFile::DisplayPath(ImagePath()).c_str()); break;
	case ID_IMAGE_COPY_NAME: CopyText(PathFindFileName(ImagePath())); break;
	case ID_IMAGE_COPY_INFO: CopyText(InfoText()); break;
	case ID_IMAGE_OPEN_LOCATION:
	{
		PIDLIST_ABSOLUTE pidl = nullptr;
		if (SUCCEEDED(::SHParseDisplayName(Img::LongPath(static_cast<LPCWSTR>(ImagePath())).c_str(), nullptr, &pidl, 0, nullptr)) && pidl)
		{
			::SHOpenFolderAndSelectItems(pidl, 0, nullptr, 0);
			::CoTaskMemFree(pidl);
		}
		break;
	}
	case ID_IMAGE_OPEN_DEFAULT_APP:
	{
		SHELLEXECUTEINFOW sei = { sizeof(sei) };
		const std::wstring path = Img::LongPath(static_cast<LPCWSTR>(ImagePath()));
		sei.lpFile = path.c_str();
		sei.nShow = SW_SHOWNORMAL;
		sei.hwnd = m_hWnd;
		if (!::ShellExecuteExW(&sei)) Msg::Show("Image.OpenWith.Failed", {}, Msg::Details::Win32(::GetLastError(), path.c_str()));
		break;
	}
	case ID_IMAGE_SHOW_SYSTEM_MENU:
		if (CMainFrame* pFrame = AppUtils::GetMainFrame()) pFrame->GetFileExplorerCtrl().ShowExplorerShellContextMenu(ImagePath());
		break;
	case ID_IMAGE_NEXT_FRAME: SelectFrame(1); break;
	case ID_IMAGE_PREVIOUS_FRAME: SelectFrame(-1); break;
	case ID_IMAGE_GIF_PAUSE:
		m_bAnimationPlaying = !m_bAnimationPlaying;
		if (m_bAnimationPlaying) { KillTimer(TIMER_ANIMATION); OnTimer(TIMER_ANIMATION); }
		else KillTimer(TIMER_ANIMATION);
		break;
	case ID_IMAGE_SORT_DESCENDING: AppSettingMgr.m_bImageSortDescending = !AppSettingMgr.m_bImageSortDescending; ListFolder(); break;
	case ID_IMAGE_CHECKERBOARD: AppSettingMgr.m_bImageCheckerboard = !AppSettingMgr.m_bImageCheckerboard; m_canvas.Invalidate(FALSE); break;
	case ID_IMAGE_SHOW_PIXELS: AppSettingMgr.m_bImageShowPixels = !AppSettingMgr.m_bImageShowPixels; m_canvas.Invalidate(FALSE); break;
	case ID_IMAGE_SLIDESHOW_RANDOM: AppSettingMgr.m_bImageSlideshowRandom = !AppSettingMgr.m_bImageSlideshowRandom; break;
	case ID_IMAGE_SLIDESHOW_LOOP: AppSettingMgr.m_bImageSlideshowLoop = !AppSettingMgr.m_bImageSlideshowLoop; break;
	default:
		if (nID >= ID_IMAGE_ZOOM_PRESET_FIRST && nID <= ID_IMAGE_ZOOM_PRESET_LAST) SetZoom(ZOOM_PRESETS[nID - ID_IMAGE_ZOOM_PRESET_FIRST], ZOOM_CUSTOM);
		else if (nID >= ID_IMAGE_SORT_NAME && nID <= ID_IMAGE_SORT_TYPE) { AppSettingMgr.m_nImageSortOrder = nID - ID_IMAGE_SORT_NAME; ListFolder(); }
		else if (nID >= ID_IMAGE_BG_THEME && nID <= ID_IMAGE_BG_CUSTOM)
		{
			if (nID == ID_IMAGE_BG_CUSTOM)
			{
				static COLORREF custom[16] = {};
				CHOOSECOLOR cc = { sizeof(cc) };
				cc.hwndOwner = m_hWnd;
				cc.rgbResult = AppSettingMgr.m_crImageBackground;
				cc.lpCustColors = custom;
				cc.Flags = CC_RGBINIT | CC_FULLOPEN;
				if (!::ChooseColor(&cc)) break;
				AppSettingMgr.m_crImageBackground = cc.rgbResult;
			}
			AppSettingMgr.m_nImageBackground = nID - ID_IMAGE_BG_THEME;
			m_canvas.Invalidate(FALSE);
		}
		else if (nID >= ID_IMAGE_SLIDESHOW_INTERVAL_FIRST && nID <= ID_IMAGE_SLIDESHOW_INTERVAL_LAST)
		{
			AppSettingMgr.m_nImageSlideshowInterval = SLIDESHOW_INTERVALS[nID - ID_IMAGE_SLIDESHOW_INTERVAL_FIRST];
			if (m_bSlideshow) SetTimer(TIMER_SLIDESHOW, AppSettingMgr.m_nImageSlideshowInterval * 1000, nullptr);
		}
		break;
	}
	UpdateToolbarState();
}

void CImageView::ShowZoomMenu(CPoint ptScreen)
{
	CMenu menu;
	menu.CreatePopupMenu();
	for (int i = 0; i < _countof(ZOOM_PRESETS); ++i)
	{
		CString s;
		s.Format(_T("%d%%"), static_cast<int>(ZOOM_PRESETS[i] * 100 + 0.5f));
		menu.AppendMenu(MF_STRING | (m_zoomMode == ZOOM_CUSTOM && fabsf(m_zoom - ZOOM_PRESETS[i]) < 0.001f ? MF_CHECKED : 0), ID_IMAGE_ZOOM_PRESET_FIRST + i, s);
	}
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING | (IsCommandChecked(ID_IMAGE_ZOOM_FIT) ? MF_CHECKED : 0), ID_IMAGE_ZOOM_FIT, Loc::T("image.fit_window", L"Fit Window\tCtrl+9"));
	menu.AppendMenu(MF_STRING | (IsCommandChecked(ID_IMAGE_ZOOM_FIT_WIDTH) ? MF_CHECKED : 0), ID_IMAGE_ZOOM_FIT_WIDTH, Loc::T("image.fit_width", L"Fit Width"));
	menu.AppendMenu(MF_STRING | (IsCommandChecked(ID_IMAGE_ZOOM_FIT_HEIGHT) ? MF_CHECKED : 0), ID_IMAGE_ZOOM_FIT_HEIGHT, Loc::T("image.fit_height", L"Fit Height"));
	menu.AppendMenu(MF_STRING, ID_IMAGE_ZOOM_ACTUAL, Loc::T("image.actual_size", L"Actual Size\tCtrl+0"));
	const UINT cmd = menu.TrackPopupMenu(TPM_LEFTALIGN | TPM_RETURNCMD | TPM_NONOTIFY, ptScreen.x, ptScreen.y, this);
	if (cmd) Execute(cmd);
}

void CImageView::ShowMoreMenu(CPoint ptScreen)
{
	CImageDoc* pDoc = GetImageDocument();
	CMenu menu, slideshow, sort, background;
	menu.CreatePopupMenu();
	slideshow.CreatePopupMenu();
	sort.CreatePopupMenu();
	background.CreatePopupMenu();
	auto add = [&](CMenu& m, UINT id, LPCTSTR text) { m.AppendMenu(MF_STRING | (IsCommandEnabled(id) ? 0 : MF_GRAYED) | (IsCommandChecked(id) ? MF_CHECKED : 0), id, text); };
	add(slideshow, ID_IMAGE_SLIDESHOW, m_bSlideshow ? Loc::T("image.stop_slideshow", L"Stop Slideshow") : Loc::T("image.start_slideshow", L"Start Slideshow"));
	slideshow.AppendMenu(MF_SEPARATOR);
	for (int i = 0; i < _countof(SLIDESHOW_INTERVALS); ++i) { CString s; s = Loc::F("image.seconds", L"{1} {1|second|seconds}", SLIDESHOW_INTERVALS[i]); add(slideshow, ID_IMAGE_SLIDESHOW_INTERVAL_FIRST + i, s); }
	slideshow.AppendMenu(MF_SEPARATOR);
	add(slideshow, ID_IMAGE_SLIDESHOW_RANDOM, Loc::T("image.random_order", L"Random Order"));
	add(slideshow, ID_IMAGE_SLIDESHOW_LOOP, Loc::T("image.loop", L"Loop"));
	const LPCTSTR sorts[] = { Loc::T("common.name", L"Name"), Loc::T("image.date_modified", L"Date Modified"), Loc::T("image.date_created", L"Date Created"), Loc::T("common.size", L"Size"), Loc::T("common.type", L"Type") };
	for (int i = 0; i < 5; ++i) add(sort, ID_IMAGE_SORT_NAME + i, sorts[i]);
	sort.AppendMenu(MF_SEPARATOR);
	add(sort, ID_IMAGE_SORT_DESCENDING, Loc::T("image.descending", L"Descending"));
	const LPCTSTR backs[] = { Loc::T("image.theme", L"Theme"), Loc::T("image.dark", L"Dark"), Loc::T("image.light", L"Light"), Loc::T("image.neutral_gray", L"Neutral Gray"), Loc::T("image.custom_color", L"Custom Color...") };
	for (int i = 0; i < 5; ++i) add(background, ID_IMAGE_BG_THEME + i, backs[i]);
	background.AppendMenu(MF_SEPARATOR);
	add(background, ID_IMAGE_CHECKERBOARD, Loc::T("image.checkerboard_behind_transparency", L"Checkerboard Behind Transparency"));
	add(background, ID_IMAGE_SHOW_PIXELS, Loc::T("image.show_pixels_from_400", L"Show Pixels from 400%"));
	menu.AppendMenu(MF_POPUP, reinterpret_cast<UINT_PTR>(slideshow.Detach()), Loc::T("image.slideshow", L"Slideshow"));
	menu.AppendMenu(MF_POPUP, reinterpret_cast<UINT_PTR>(sort.Detach()), Loc::T("image.sort_images_by", L"Sort Images By"));
	menu.AppendMenu(MF_POPUP, reinterpret_cast<UINT_PTR>(background.Detach()), Loc::T("image.background", L"Background"));
	menu.AppendMenu(MF_SEPARATOR);
	if (pDoc && pDoc->Info().frameCount > 1 && !pDoc->Info().animated)
	{
		add(menu, ID_IMAGE_PREVIOUS_FRAME, Loc::T("image.previous_page_frame", L"Previous Page / Frame\tPage Up"));
		add(menu, ID_IMAGE_NEXT_FRAME, Loc::T("image.next_page_frame", L"Next Page / Frame\tPage Down"));
		menu.AppendMenu(MF_SEPARATOR);
	}
	if (m_animator) { add(menu, ID_IMAGE_GIF_PAUSE, Loc::T("image.pause_animation", L"Pause Animation\tSpace")); menu.AppendMenu(MF_SEPARATOR); }
	add(menu, ID_IMAGE_ROTATE_180, Loc::T("image.rotate_180_view", L"Rotate 180\x00B0 (View)"));
	add(menu, ID_IMAGE_MIRROR, Loc::T("image.flip_horizontal_view", L"Flip Horizontal (View)"));
	add(menu, ID_IMAGE_FLIP, Loc::T("image.flip_vertical_view", L"Flip Vertical (View)"));
	add(menu, ID_IMAGE_RETURN_ORIGINAL, Loc::T("image.reset_view", L"Reset View"));
	menu.AppendMenu(MF_SEPARATOR);
	add(menu, ID_IMAGE_ADJUST, Loc::T("image.adjust_colors", L"Adjust Colors..."));
	add(menu, ID_IMAGE_MARKUP, Loc::T("image.markup_2", L"Markup..."));
	menu.AppendMenu(MF_STRING | (pDoc && pDoc->HasPixels() && !pDoc->Info().reduced ? 0 : MF_GRAYED), ID_FILE_SAVE_A_COPY_AS, Loc::T("image.save_a_copy_as", L"Save a Copy As..."));
	menu.AppendMenu(MF_SEPARATOR);
	add(menu, ID_IMAGE_EDIT_COPY, Loc::T("image.copy_image", L"Copy Image\tCtrl+C"));
	add(menu, ID_IMAGE_COPY_PATH, Loc::T("image.copy_file_path", L"Copy File Path"));
	add(menu, ID_IMAGE_COPY_NAME, Loc::T("image.copy_file_name", L"Copy File Name"));
	add(menu, ID_IMAGE_COPY_INFO, Loc::T("image.copy_image_information", L"Copy Image Information"));
	menu.AppendMenu(MF_SEPARATOR);
	add(menu, ID_IMAGE_OPEN_LOCATION, Loc::T("image.open_file_location", L"Open File Location"));
	add(menu, ID_IMAGE_OPEN_DEFAULT_APP, Loc::T("image.open_with_default_application", L"Open with Default Application"));
	add(menu, ID_IMAGE_RENAME, Loc::T("image.rename", L"Rename...\tF2"));
	add(menu, ID_IMAGE_RELOAD, Loc::T("image.reload", L"Reload\tF5"));
	add(menu, ID_IMAGE_SHOW_SYSTEM_MENU, Loc::T("image.windows_context_menu", L"Windows Context Menu"));
	IconMgr.ApplyToMenu(menu.GetSafeHmenu());
	const UINT cmd = menu.TrackPopupMenu(TPM_LEFTALIGN | TPM_RETURNCMD | TPM_NONOTIFY, ptScreen.x, ptScreen.y, this);
	if (cmd == ID_FILE_SAVE_A_COPY_AS) { if (pDoc) pDoc->DoSaveAsDialog(CImageDoc::SAVE_COPY); }
	else if (cmd) Execute(cmd);
}

void CImageView::RotateView(int nDelta)
{
	// viewing only: the file is not changed. Rotating after a mirror turns the other way (as seen on screen)
	m_nViewTurns = (((m_nViewTurns + (m_bViewMirror ? -nDelta : nDelta)) % 4) + 4) % 4;
	if (m_zoomMode != ZOOM_CUSTOM) m_zoom = FitZoom(m_zoomMode);
	const D2D1_SIZE_F o = OrientedSize();
	m_center = D2D1::Point2F(o.width / 2, o.height / 2);
	ClampCenter();
	m_canvas.Invalidate(FALSE);
	UpdateToolbarState();
}

void CImageView::MirrorView(bool bVertical)
{
	m_bViewMirror = !m_bViewMirror;
	if (bVertical) m_nViewTurns = (m_nViewTurns + 2) % 4;
	m_canvas.Invalidate(FALSE);
	UpdateToolbarState();
}

void CImageView::SelectFrame(int nDelta)
{
	CImageDoc* pDoc = GetImageDocument();
	if (!pDoc) return;
	const UINT count = pDoc->Info().frameCount;
	const UINT frame = (pDoc->Info().frame + count + nDelta) % count;
	CWaitCursor wait;
	const unsigned long long maxBytes = static_cast<unsigned long long>((std::max)(128, AppSettingMgr.m_nImageMaxDecodeMB)) * 1024 * 1024;
	const Img::DecodeResult r = Img::Decode(static_cast<LPCWSTR>(ImagePath()), frame, maxBytes);
	m_bKeepViewOnLoad = false;
	ShowDecoded(r, ImagePath());
}

void CImageView::ResizeImage()
{
	CImageDoc* pDoc = GetImageDocument();
	Img::PixelsPtr p = pDoc ? pDoc->Pixels() : nullptr;
	if (!p) return;
	CImageResizeDlg dlg(p->width, p->height);
	if (dlg.DoModal() != IDOK || (dlg.m_width == p->width && dlg.m_height == p->height)) return;
	CWaitCursor wait;
	Img::PixelsPtr r = Img::Resize(*p, dlg.m_width, dlg.m_height, dlg.m_nQuality);
	if (!r) { Msg::Show("Image.Resize.NoMemory"); return; }
	CString s;
	s = Loc::F("image.resize_to_x", L"Resize to {1} x {2}", r->width, r->height);
	pDoc->Commit(r, s);
	m_shown = r;
	ResetView();
	UpdateToolbarState();
	m_canvas.Invalidate(FALSE);
	m_info.Invalidate(FALSE);
}

// ======================================================================================== full screen

void CImageView::ToggleFullscreen()
{
	if (!m_bFullscreen)
	{
		CWnd* pMain = AfxGetMainWnd();
		MONITORINFO mi = { sizeof(mi) };
		::GetMonitorInfo(::MonitorFromWindow(pMain->GetSafeHwnd(), MONITOR_DEFAULTTONEAREST), &mi);
		if (!m_fullscreen.GetSafeHwnd())
		{
			m_fullscreen.m_pView = this;
			m_fullscreen.CreateEx(0, AfxRegisterWndClass(CS_DBLCLKS, ::LoadCursor(nullptr, IDC_ARROW), nullptr), Loc::T("image.image_full_screen", L"Image Full Screen"), WS_POPUP | WS_CLIPCHILDREN, CRect(mi.rcMonitor), pMain, 0);
		}
		m_bFullscreen = true;
		m_bChromeHidden = false;
		m_canvas.SetParent(&m_fullscreen);
		m_toolbar.SetParent(&m_fullscreen);
		m_filmstrip.ShowWindow(SW_HIDE);
		m_info.ShowWindow(SW_HIDE);
		m_edit.ShowWindow(SW_HIDE);
		m_fullscreen.SetWindowPos(&CWnd::wndTop, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_SHOWWINDOW);
		m_fullscreen.SetTimer(1, 2500, nullptr);
		m_canvas.SetFocus();
	}
	else
	{
		m_bFullscreen = false;
		m_fullscreen.KillTimer(1);
		m_canvas.SetParent(this);
		m_toolbar.SetParent(this);
		m_toolbar.ShowWindow(SW_SHOW);
		m_fullscreen.ShowWindow(SW_HIDE);
		RecalcLayout();
		if (m_bSlideshow && m_bSlideshowFullscreen) StopSlideshow();
		m_canvas.SetFocus();
	}
	if (m_zoomMode != ZOOM_CUSTOM) m_zoom = FitZoom(m_zoomMode);
	ClampCenter();
	m_canvas.Invalidate(FALSE);
	UpdateToolbarState();
}

void CImageView::ShowChrome(bool bShow)
{
	if (!m_bFullscreen) return;
	if (bShow)
	{
		m_fullscreen.SetTimer(1, 2500, nullptr);   // hidden again when the mouse rests
		if (!m_bChromeHidden) return;
	}
	else if (m_bChromeHidden) return;
	m_bChromeHidden = !bShow;
	CRect rc;
	m_fullscreen.GetClientRect(&rc);
	m_toolbar.SetWindowPos(&CWnd::wndTop, 0, 0, rc.Width(), m_toolbar.m_nHeight, SWP_NOACTIVATE | (bShow ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
	if (!bShow) ::SetCursor(nullptr);
}

// ========================================================================================== slideshow

void CImageView::StartSlideshow()
{
	if (m_files.empty()) return;
	m_bSlideshow = true;
	m_bSlideshowPaused = false;
	m_bSlideshowFullscreen = false;
	if (AppSettingMgr.m_bImageSlideshowFullscreen && !m_bFullscreen) { ToggleFullscreen(); m_bSlideshowFullscreen = true; }
	SetTimer(TIMER_SLIDESHOW, (std::max)(1, AppSettingMgr.m_nImageSlideshowInterval) * 1000, nullptr);
	Log::Write(Log::Level::Info, Log::Component::Image, AfxCStringFormat(_T("Slideshow: %d image(s), %d s%s%s"), static_cast<int>(m_files.size()), AppSettingMgr.m_nImageSlideshowInterval,
		AppSettingMgr.m_bImageSlideshowRandom ? _T(", random") : _T(""), AppSettingMgr.m_bImageSlideshowLoop ? _T(", loop") : _T("")));
	UpdateToolbarState();
}

void CImageView::StopSlideshow()
{
	if (!m_bSlideshow) return;
	m_bSlideshow = false;
	m_bSlideshowPaused = false;
	KillTimer(TIMER_SLIDESHOW);
	if (m_bSlideshowFullscreen && m_bFullscreen) { m_bSlideshowFullscreen = false; ToggleFullscreen(); }
	m_bSlideshowFullscreen = false;
	UpdateToolbarState();
	m_canvas.Invalidate(FALSE);
}

void CImageView::SlideshowStep()
{
	if (!m_bSlideshow || m_bSlideshowPaused || m_files.empty()) return;
	const int n = static_cast<int>(m_files.size());
	int next = m_nIndex + 1;
	if (AppSettingMgr.m_bImageSlideshowRandom && n > 1)
	{
		static std::mt19937 rng(static_cast<unsigned>(::GetTickCount64()));
		do { next = static_cast<int>(rng() % n); } while (next == m_nIndex);
	}
	else if (next >= n)
	{
		if (!AppSettingMgr.m_bImageSlideshowLoop) { StopSlideshow(); return; }
		next = 0;
	}
	if (next != m_nIndex) NavigateTo(FilePath(next));
}

// ===================================================================================== file management

void CImageView::DeleteImage()
{
	CImageDoc* pDoc = GetImageDocument();
	if (!pDoc) return;
	const CString strPath = ImagePath();
	bool bRecycle = AppSettingMgr.m_bImagePreferRecycleBin != FALSE;
	if (bRecycle)
	{
		// recycling is not available on every volume (network shares, some removable drives)
		CString root = strPath.Left(3);
		if (strPath.Left(2) == _T("\\\\")) root.Empty();
		SHQUERYRBINFO info = { sizeof(info) };
		if (root.IsEmpty() || FAILED(::SHQueryRecycleBinW(root, &info))) bRecycle = false;
	}
	const CString strEdits = pDoc->IsModified() ? Loc::T("image.your_unsaved_edits_of_this_image_will_be_lost", L"Your unsaved edits of this image will be lost.") : _T("");
	const Msg::Args deleteArgs = { { L"file", PathFindFileName(strPath) }, { L"extra", bRecycle ? strEdits : (strEdits.IsEmpty() ? CString() : _T(" ") + strEdits) } };
	if ((AppSettingMgr.m_bImageConfirmDelete || !bRecycle || pDoc->IsModified()) && IDYES != Msg::Show(bRecycle ? "Image.Delete.ConfirmRecycle" : "Image.Delete.ConfirmPermanent", deleteArgs))
		return;
	// the animation keeps the file open
	++m_sink->nAnimationGeneration;
	m_animator.reset();
	CComPtr<IFileOperation> op;
	CComPtr<IShellItem> item;
	HRESULT hr = op.CoCreateInstance(CLSID_FileOperation);
	if (SUCCEEDED(hr)) hr = op->SetOperationFlags(bRecycle ? (FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_WANTNUKEWARNING | FOF_SILENT) : (FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI));
	if (SUCCEEDED(hr)) hr = ::SHCreateItemFromParsingName(Img::LongPath(static_cast<LPCWSTR>(strPath)).c_str(), nullptr, IID_PPV_ARGS(&item));
	if (SUCCEEDED(hr)) hr = op->DeleteItem(item, nullptr);
	if (SUCCEEDED(hr)) hr = op->PerformOperations();
	BOOL bAborted = FALSE;
	if (op) op->GetAnyOperationsAborted(&bAborted);
	if (FAILED(hr) || bAborted || PathFileExists(strPath))
	{
		if (!bAborted) Msg::Show("Image.Delete.Failed", { { L"file", strPath } }, Msg::Details::HResult(hr));
		StartLoad(true);
		return;
	}
	Log::Write(Log::Level::Info, Log::Component::Image, AfxCStringFormat(_T("%s %s"), (LPCTSTR)strPath, bRecycle ? _T("moved to the Recycle Bin") : _T("deleted")));
	// next image (or the previous one at the end); the tab closes when the folder has no image left
	const int old = m_nIndex;
	if (old >= 0 && old < static_cast<int>(m_files.size())) m_files.erase(m_files.begin() + old);
	pDoc->SetDecoded(Img::DecodeResult());   // nothing to save any more
	if (m_files.empty())
	{
		AppUtils::CloseDeletedDocument(this, strPath);
		return;
	}
	const int next = (std::min)(old < 0 ? 0 : old, static_cast<int>(m_files.size()) - 1);
	NavigateTo(FilePath(next));
	m_filmstrip.UpdateScrollBar();
	ListFolder();
}

void CImageView::RenameImage()
{
	CImageDoc* pDoc = GetImageDocument();
	if (!pDoc) return;
	const CString strPath = ImagePath();
	const CString strName = PathFindFileName(strPath);
	CImageInputDlg dlg(Loc::T("image.rename_image", L"Rename Image"), Loc::T("image.new_name", L"New name:"), strName);
	const int dot = strName.ReverseFind(_T('.'));
	dlg.m_nSelectEnd = dot > 0 ? dot : -1;   // the name is selected, not the extension
	if (dlg.DoModal() != IDOK) return;
	CString strNew = dlg.m_strValue;
	strNew.Trim();
	if (strNew.IsEmpty() || strNew == strName) return;
	if (strNew.FindOneOf(_T("\\/:*?\"<>|")) >= 0 || strNew == _T(".") || strNew == _T(".."))
	{
		Msg::Show("Image.Rename.InvalidName");
		return;
	}
	if (CString(PathFindExtension(strNew)).CompareNoCase(PathFindExtension(strName)) != 0
		&& IDYES != Msg::Show("Image.Rename.ExtensionChange"))
		return;
	const CString strTarget = PathUtils::GetContainerPath(strPath) + _T("\\") + strNew;
	if (PathFileExists(strTarget) && !FileIO::IsSameFile(strTarget, strPath))
	{
		Msg::Show("Image.Rename.Exists", { { L"name", strNew } });
		return;
	}
	++m_sink->nAnimationGeneration;
	const bool bAnimated = m_animator != nullptr;
	m_animator.reset();
	if (!::MoveFileExW(Img::LongPath(static_cast<LPCWSTR>(strPath)).c_str(), Img::LongPath(static_cast<LPCWSTR>(strTarget)).c_str(), 0))
	{
		Msg::Show("Image.Rename.Failed", { { L"file", strPath } }, Msg::Details::Win32(::GetLastError()));
		if (bAnimated) StartLoad(true);
		return;
	}
	pDoc->SetPathName(strTarget, FALSE);   // the edits stay
	if (pDoc->IsModified()) AppUtils::UpdateModifiedDocumentTitle(pDoc, TRUE);
	pDoc->UpdateFileStamp();
	UpdateFileLastWriteTime(strTarget);
	Log::Write(Log::Level::Info, Log::Component::Image, AfxCStringFormat(_T("%s renamed to %s"), (LPCTSTR)strPath, (LPCTSTR)strNew));
	if (m_nIndex >= 0 && m_nIndex < static_cast<int>(m_files.size())) m_files[m_nIndex].name = static_cast<LPCWSTR>(strNew);
	if (bAnimated) StartLoad(true);
	ListFolder();
	UpdateToolbarState();
}

void CImageView::ReloadImage()
{
	CImageDoc* pDoc = GetImageDocument();
	if (!pDoc) return;
	if (pDoc->IsModified() && IDYES != Msg::Show("Image.Reload.DiscardEdits")) return;
	CString strError;
	if (!pDoc->Probe(ImagePath(), strError))
	{
		m_state = STATE_ERROR;
		m_strError = strError;
		m_shown.reset();
		m_canvas.Invalidate(FALSE);
		return;
	}
	pDoc->UpdateFileStamp();
	// the decoded copy is stale
	const std::wstring path = static_cast<LPCWSTR>(ImagePath());
	for (auto it = m_cache.begin(); it != m_cache.end(); ++it)
		if (_wcsicmp(it->path.c_str(), path.c_str()) == 0) { m_nCacheBytes -= it->result.pixels ? it->result.pixels->Bytes() : 0; m_cache.erase(it); break; }
	StartLoad(true);
	UpdateFileLastWriteTime(ImagePath());
}

// ========================================================================================== clipboard

void CImageView::CopyImage()
{
	CImageDoc* pDoc = GetImageDocument();
	// the edited image (or the frame on screen for animations)
	Img::PixelsPtr p = (pDoc && pDoc->HasPixels() && !pDoc->Info().animated) ? pDoc->Pixels() : (m_bPlaceholder ? nullptr : m_shown);
	if (!p) return;
	if (p->Bytes() > 512ull * 1024 * 1024)
	{
		Msg::Show("Image.Copy.TooLarge");
		return;
	}
	CWaitCursor wait;
	HGLOBAL hDib = Img::MakeDibV5(*p);
	HGLOBAL hPng = nullptr;
	if (1ull * p->width * p->height <= 64ull * 1000 * 1000)
	{
		// PNG keeps the transparency for programs that read it (Office, browsers)
		std::vector<BYTE> png;
		std::wstring error;
		Img::EncodeOptions o;
		o.bKeepMetadata = false;
		if (Img::Encode(*p, GUID_ContainerFormatPng, o, png, error) && (hPng = ::GlobalAlloc(GMEM_MOVEABLE, png.size())) != nullptr)
		{
			void* mem = ::GlobalLock(hPng);
			if (mem) { memcpy(mem, png.data(), png.size()); ::GlobalUnlock(hPng); }
		}
	}
	bool bOpen = false;
	for (int i = 0; i < 10 && !(bOpen = ::OpenClipboard(m_hWnd) != FALSE); ++i) ::Sleep(30);   // another program may hold it briefly
	if (!bOpen || !hDib)
	{
		if (hDib) ::GlobalFree(hDib);
		if (hPng) ::GlobalFree(hPng);
		Msg::Show("Clipboard.Unavailable");
		if (bOpen) ::CloseClipboard();
		return;
	}
	::EmptyClipboard();
	if (!::SetClipboardData(CF_DIBV5, hDib)) ::GlobalFree(hDib);
	if (hPng && !::SetClipboardData(::RegisterClipboardFormat(_T("PNG")), hPng)) ::GlobalFree(hPng);
	::CloseClipboard();
	Log::Write(Log::Level::Info, Log::Component::Image, AfxCStringFormat(_T("Copied %u x %u image to the clipboard"), p->width, p->height));
}

void CImageView::CopyText(const CString& s)
{
	if (s.IsEmpty()) return;
	const size_t bytes = (s.GetLength() + 1) * sizeof(wchar_t);
	HGLOBAL h = ::GlobalAlloc(GMEM_MOVEABLE, bytes);
	if (!h) return;
	void* mem = ::GlobalLock(h);
	if (!mem) { ::GlobalFree(h); return; }
	memcpy(mem, static_cast<LPCWSTR>(s), bytes);
	::GlobalUnlock(h);
	bool bOpen = false;
	for (int i = 0; i < 10 && !(bOpen = ::OpenClipboard(m_hWnd) != FALSE); ++i) ::Sleep(30);
	if (!bOpen) { ::GlobalFree(h); Msg::Show("Clipboard.Unavailable"); return; }
	::EmptyClipboard();
	if (!::SetClipboardData(CF_UNICODETEXT, h)) ::GlobalFree(h);
	::CloseClipboard();
}

void CImageView::OnEditCopy() { CopyImage(); }
void CImageView::OnUpdateEditCopy(CCmdUI* pCmdUI) { pCmdUI->Enable(IsCommandEnabled(ID_IMAGE_EDIT_COPY)); }

HBITMAP CImageView::GetCurrentBitmap()
{
	CImageDoc* pDoc = GetImageDocument();
	Img::PixelsPtr p = pDoc && pDoc->HasPixels() ? pDoc->Pixels() : (m_bPlaceholder ? nullptr : m_shown);
	return p ? Img::MakeHBitmap(*p) : nullptr;
}

// ========================================================================================= information

std::vector<std::pair<CString, std::vector<Img::InfoItem>>> CImageView::InfoGroups() const
{
	std::vector<std::pair<CString, std::vector<Img::InfoItem>>> groups;
	CImageDoc* pDoc = GetImageDocument();
	if (!pDoc) return groups;
	const Img::ImageInfo& info = pDoc->Info();
	const CString strPath = ImagePath();
	std::vector<Img::InfoItem> file, image;
	auto add = [](std::vector<Img::InfoItem>& v, LPCWSTR label, const CString& value) { if (!value.IsEmpty()) v.push_back({ label, static_cast<LPCWSTR>(value) }); };
	add(file, Loc::T("common.name", L"Name"), PathFindFileName(strPath));
	if (const auto& entry = pDoc->GetVirtualFile())
	{
		add(file, Loc::T("image.archive", L"Archive"), entry->archiveDisplay.c_str());
		add(file, Loc::T("image.path_in_archive", L"Path in archive"), entry->innerPath.c_str());
		add(file, Loc::T("common.size", L"Size"), Archive::FormatSize(entry->size).c_str());
	}
	else add(file, Loc::T("common.folder", L"Folder"), PathUtils::GetContainerPath(strPath));
	add(file, Loc::T("image.format", L"Format"), info.format.c_str());
	WIN32_FILE_ATTRIBUTE_DATA a;
	if (::GetFileAttributesExW(Img::LongPath(static_cast<LPCWSTR>(strPath)).c_str(), GetFileExInfoStandard, &a))
	{
		const ULONGLONG size = (static_cast<ULONGLONG>(a.nFileSizeHigh) << 32) | a.nFileSizeLow;
		CString s;
		s = Loc::F("image.bytes", L"{1} ({2} bytes)", Img::FormatBytes(size).c_str(), size);
		add(file, Loc::T("common.size", L"Size"), s);
		add(file, Loc::T("common.created", L"Created"), FormatFileTime(a.ftCreationTime));
		add(file, Loc::T("common.modified", L"Modified"), FormatFileTime(a.ftLastWriteTime));
		if (a.dwFileAttributes & FILE_ATTRIBUTE_READONLY) add(file, Loc::T("common.attributes", L"Attributes"), Loc::T("image.read_only", L"Read only"));
	}
	groups.push_back({ Loc::T("common.file", L"File"), file });
	Img::PixelsPtr p = pDoc->Pixels();
	const UINT w = p ? p->width : info.width, h = p ? p->height : info.height;
	if (w && h)
	{
		CString s;
		s = Loc::F("image.x_pixels", L"{1} x {2} pixels", w, h);
		if (info.reduced) s += Loc::F("image.preview_of_x", L" (preview of {1} x {2})", info.originalWidth, info.originalHeight);
		if (pDoc->IsModified()) s += Loc::T("image.edited", L" (edited)");
		add(image, Loc::T("image.dimensions", L"Dimensions"), s);
		const UINT g = Gcd(w, h);
		if (w / g <= 50 && h / g <= 50) s.Format(_T("%u:%u"), w / g, h / g); else s.Format(_T("%.3f:1"), static_cast<double>(w) / h);
		add(image, Loc::T("image.aspect_ratio", L"Aspect ratio"), s);
		s = Loc::F("image.megapixels_value", L"{1} MP", Loc::Decimal(w * static_cast<double>(h) / 1e6, 1));
		add(image, Loc::T("image.megapixels", L"Megapixels"), s);
	}
	if (info.bitsPerPixel) { CString s; s = Loc::F("image.bits_per_pixel", L"{1} {1|bit|bits} per pixel", info.bitsPerPixel); add(image, Loc::T("image.bit_depth", L"Bit depth"), s); }
	add(image, Loc::T("image.color_format", L"Color format"), info.pixelFormat.c_str());
	if (!info.format.empty()) add(image, Loc::T("image.transparency", L"Transparency"), info.hasAlpha ? Loc::T("common.yes", L"Yes") : _T("No"));
	if (info.dpiX > 0) { CString s; s = Loc::F("image.x_dpi", L"{1} x {2} dpi", Loc::Decimal(info.dpiX, 0), Loc::Decimal(info.dpiY, 0)); add(image, Loc::T("image.resolution", L"Resolution"), s); }
	add(image, Loc::T("image.color_profile", L"Color profile"), info.colorProfile.empty() ? CString() : CString(info.colorProfile.c_str()));
	if (info.frameCount > 1) { CString s; s = info.animated ? Loc::F("image.frames_animated", L"{1} (animated)", info.frameCount) : Loc::F("image.frames_showing", L"{1} (showing {2})", info.frameCount, info.frame + 1); add(image, Loc::T("image.frames", L"Frames"), s); }
	groups.push_back({ Loc::T("image.image", L"Image"), image });
	if (!info.camera.empty()) groups.push_back({ Loc::T("image.camera", L"Camera"), info.camera });
	return groups;
}

CString CImageView::InfoText() const
{
	CString s;
	for (const auto& g : InfoGroups())
	{
		s += g.first + _T("\r\n");
		for (const auto& item : g.second) s.AppendFormat(_T("  %s: %s\r\n"), item.label.c_str(), item.value.c_str());
	}
	return s;
}

// ================================================================================ undo, status, timers

void CImageView::OnEditUndo()
{
	if (m_bEditMode) { EditUndo(); return; }
	CImageDoc* pDoc = GetImageDocument();
	if (!pDoc || !pDoc->CanUndo()) return;
	pDoc->Undo();
	m_shown = pDoc->Pixels();
	ClampCenter();
	if (m_zoomMode != ZOOM_CUSTOM) m_zoom = FitZoom(m_zoomMode);
	ClampCenter();
	UpdateToolbarState();
	m_canvas.Invalidate(FALSE);
	m_info.Invalidate(FALSE);
}

void CImageView::OnEditRedo()
{
	if (m_bEditMode) { EditRedo(); return; }
	CImageDoc* pDoc = GetImageDocument();
	if (!pDoc || !pDoc->CanRedo()) return;
	pDoc->Redo();
	m_shown = pDoc->Pixels();
	if (m_zoomMode != ZOOM_CUSTOM) m_zoom = FitZoom(m_zoomMode);
	ClampCenter();
	UpdateToolbarState();
	m_canvas.Invalidate(FALSE);
	m_info.Invalidate(FALSE);
}

void CImageView::OnUpdateEditUndo(CCmdUI* pCmdUI)
{
	CImageDoc* pDoc = GetImageDocument();
	pCmdUI->Enable(m_bEditMode ? m_nEditCurrent > 0 : (pDoc && pDoc->CanUndo()));
}

void CImageView::OnUpdateEditRedo(CCmdUI* pCmdUI)
{
	CImageDoc* pDoc = GetImageDocument();
	pCmdUI->Enable(m_bEditMode ? m_nEditCurrent + 1 < m_editHistory.size() : (pDoc && pDoc->CanRedo()));
}

void CImageView::OnDisableUpdate(CCmdUI* pCmdUI) { pCmdUI->Enable(FALSE); }
void CImageView::OnCommandRange(UINT nID) { Execute(nID); }

void CImageView::OnUpdateCommandRange(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(IsCommandEnabled(pCmdUI->m_nID));
	pCmdUI->SetCheck(IsCommandChecked(pCmdUI->m_nID));
}

void CImageView::OnUpdateIndicatorEncoding(CCmdUI* pCmdUI)
{
	CImageDoc* pDoc = GetImageDocument();
	CString s;
	if (pDoc) s.Format(_T("%s%s"), pDoc->Info().format.c_str(), pDoc->IsModified() ? Loc::T("image.modified", L"  (modified)") : _T(""));
	pCmdUI->SetText(s);
	pCmdUI->Enable(TRUE);
}

void CImageView::OnUpdateIndicatorLanguage(CCmdUI* pCmdUI)
{
	CString s;
	if (m_bFolderListed && m_nIndex >= 0) s = Loc::F("image.image_2", L"Image {1} / {2}", m_nIndex + 1, static_cast<int>(m_files.size()));
	pCmdUI->SetText(s);
	pCmdUI->Enable(TRUE);
}

void CImageView::OnUpdateIndicatorCaret(CCmdUI* pCmdUI)
{
	CImageDoc* pDoc = GetImageDocument();
	CString s;
	if (pDoc && m_state == STATE_READY)
	{
		Img::PixelsPtr p = pDoc->Pixels();
		s = Loc::F("image.x_zoom", L"{1} x {2}   Zoom {3}%   {4}", p ? p->width : pDoc->Info().width, p ? p->height : pDoc->Info().height, static_cast<int>(m_zoom * 100 + 0.5f), Img::FormatBytes(pDoc->FileSize()).c_str());
	}
	pCmdUI->SetText(s);
	pCmdUI->Enable(TRUE);
}

void CImageView::OnUpdateIndicatorEmpty(CCmdUI* pCmdUI) { pCmdUI->SetText(_T("")); pCmdUI->Enable(TRUE); }

void CImageView::UpdateToolbarState()
{
	if (!m_toolbar.GetSafeHwnd()) return;
	UpdateStateText();
	m_toolbar.Invalidate(FALSE);
	m_filmstrip.Invalidate(FALSE);
}

void CImageView::UpdateStateText()
{
	if (!m_toolbar.GetSafeHwnd()) return;
	// summary for accessibility tools and tests (window text of the toolbar)
	CImageDoc* pDoc = GetImageDocument();
	static const LPCTSTR states[] = { _T("empty"), _T("loading"), _T("ready"), _T("error") };
	Img::PixelsPtr p = pDoc ? pDoc->Pixels() : nullptr;
	CString s;
	s.Format(_T("Image %d / %d | Zoom %d%% | Rotation %d | Mirror %d | Size %ux%u | State %s | Edit %d/%d | Modified %d | Slideshow %d | Fullscreen %d | Frame %u/%u | Undo %d | Crop %.0f,%.0f,%.0f,%.0f | Marks %d"),
		m_nIndex + 1, static_cast<int>(m_files.size()), static_cast<int>(m_zoom * 100 + 0.5f), m_nViewTurns * 90, m_bViewMirror ? 1 : 0,
		p ? p->width : 0, p ? p->height : 0, states[m_state], m_bEditMode ? 1 : 0, m_nEditTab, pDoc && pDoc->IsModified() ? 1 : 0, m_bSlideshow ? 1 : 0, m_bFullscreen ? 1 : 0,
		(m_animator ? m_nFrame : (pDoc ? pDoc->Info().frame : 0)) + 1, pDoc ? pDoc->Info().frameCount : 0, pDoc && pDoc->CanUndo() ? 1 : 0,
		CropRect().left, CropRect().top, CropRect().right, CropRect().bottom, static_cast<int>(m_edit0.marks.size()));
	m_toolbar.SetWindowText(s);
}

void CImageView::OnTimer(UINT_PTR nIDEvent)
{
	switch (nIDEvent)
	{
	case TIMER_ANIMATION:
		KillTimer(TIMER_ANIMATION);
		if (!m_animator || !m_bAnimationPlaying) return;
		if (!m_canvas.IsWindowVisible() && !m_bFullscreen) { SetTimer(TIMER_ANIMATION, 500, nullptr); return; }   // inactive tab: no work
		if (m_pendingFrame)
		{
			m_shown = m_pendingFrame;
			m_nFrame = m_nPendingIndex;
			m_pendingFrame.reset();
			SetTimer(TIMER_ANIMATION, (std::max)(20u, m_nPendingDelay), nullptr);
			m_canvas.Invalidate(FALSE);
			UpdateStateText();
			RequestFrame();
		}
		else
		{
			m_bFrameDue = true;   // shown as soon as it is composed
			RequestFrame();
		}
		return;
	case TIMER_SLIDESHOW: SlideshowStep(); return;
	case TIMER_ZOOM_TEXT: KillTimer(TIMER_ZOOM_TEXT); m_canvas.Invalidate(FALSE); return;
	case TIMER_LOADING: KillTimer(TIMER_LOADING); m_canvas.Invalidate(FALSE); return;
	case TIMER_WATCH:
		if (m_bFolderListed && !m_strFolder.IsEmpty())
		{
			// files added, removed or renamed in the folder (the folder's time changes)
			WIN32_FILE_ATTRIBUTE_DATA a;
			if (::GetFileAttributesExW(Img::LongPath(static_cast<LPCWSTR>(m_strFolder)).c_str(), GetFileExInfoStandard, &a) && ::CompareFileTime(&a.ftLastWriteTime, &m_ftFolder) != 0)
				ListFolder();
		}
		{
			// the active tab only (the other tabs check when they are activated)
			CFrameWnd* pMain = dynamic_cast<CFrameWnd*>(AfxGetMainWnd());
			if (pMain && pMain->GetActiveFrame() == GetParentFrame() && !m_bIsWatchFileProcessing && !m_bEditMode) WatchFileSystemState();
		}
		return;
	}
	CViewBase::OnTimer(nIDEvent);
}

void CImageView::OnDocumentSaved()
{
	// the saved file is the new reference: stale cache entries and thumbnails go
	const std::wstring path = static_cast<LPCWSTR>(ImagePath());
	for (auto it = m_cache.begin(); it != m_cache.end(); ++it)
		if (_wcsicmp(it->path.c_str(), path.c_str()) == 0) { m_nCacheBytes -= it->result.pixels ? it->result.pixels->Bytes() : 0; m_cache.erase(it); break; }
	UpdateFileLastWriteTime(ImagePath());
	ListFolder();
	UpdateToolbarState();
	m_info.Invalidate(FALSE);
}

// ===================================================================================== keyboard, focus

BOOL CImageView::PreTranslateMessage(MSG* pMsg)
{
	if (pMsg->message == WM_KEYDOWN || pMsg->message == WM_SYSKEYDOWN)
	{
		const bool bCtrl = (::GetKeyState(VK_CONTROL) & 0x8000) != 0;
		const bool bShift = (::GetKeyState(VK_SHIFT) & 0x8000) != 0;
		const bool bAlt = (::GetKeyState(VK_MENU) & 0x8000) != 0;
		// the keys belong to the viewer only when they are sent to it (canvas, filmstrip, panels)
		const HWND hFocus = pMsg->hwnd;
		const bool bOurs = hFocus == m_canvas.GetSafeHwnd() || hFocus == m_filmstrip.GetSafeHwnd() || hFocus == m_hWnd || hFocus == m_info.GetSafeHwnd() || hFocus == m_edit.GetSafeHwnd()
			|| hFocus == m_toolbar.GetSafeHwnd() || (m_bFullscreen && hFocus == m_fullscreen.GetSafeHwnd());
		bool bSlider = false;
		for (auto& s : m_edit.m_slider) if (hFocus == s.GetSafeHwnd()) bSlider = true;
		if (!bOurs && !bSlider) return CViewBase::PreTranslateMessage(pMsg);
		if (bSlider && (pMsg->wParam == VK_LEFT || pMsg->wParam == VK_RIGHT || pMsg->wParam == VK_HOME || pMsg->wParam == VK_END)) return CViewBase::PreTranslateMessage(pMsg);
		switch (pMsg->wParam)
		{
		case VK_ESCAPE:
			if (m_bEditMode) { CancelEdit(); return TRUE; }
			if (m_bSlideshow) { StopSlideshow(); return TRUE; }
			if (m_bFullscreen) { ToggleFullscreen(); return TRUE; }
			return TRUE;
		case VK_F11: ToggleFullscreen(); return TRUE;
		case VK_F2: if (!bCtrl && !bAlt) { Execute(ID_IMAGE_RENAME); return TRUE; } break;
		case VK_F5: if (!bCtrl && !bAlt) { Execute(ID_IMAGE_RELOAD); return TRUE; } break;
		case VK_RETURN:
			if (bAlt) { Execute(ID_IMAGE_INFO); return TRUE; }
			if (m_bEditMode) { ApplyEdit(); return TRUE; }
			break;
		case VK_DELETE:
			if (m_bEditMode && m_nEditTab == 2 && m_nSelectedMark >= 0)
			{
				m_edit0.marks.erase(m_edit0.marks.begin() + m_nSelectedMark);
				m_nSelectedMark = -1;
				PushEditState();
				return TRUE;
			}
			if (!bCtrl && !m_bEditMode) { Execute(ID_IMAGE_DELETE); return TRUE; }
			break;
		case VK_SPACE:
			if (m_bSlideshow) { m_bSlideshowPaused = !m_bSlideshowPaused; m_canvas.Invalidate(FALSE); return TRUE; }
			if (m_animator) { Execute(ID_IMAGE_GIF_PAUSE); return TRUE; }
			break;
		case VK_LEFT: if (!m_bEditMode && !bCtrl) { Execute(ID_IMAGE_PREVIOUS); return TRUE; } break;
		case VK_RIGHT: if (!m_bEditMode && !bCtrl) { Execute(ID_IMAGE_NEXT); return TRUE; } break;
		case VK_HOME: if (!m_bEditMode) { Execute(ID_IMAGE_FIRST); return TRUE; } break;
		case VK_END: if (!m_bEditMode) { Execute(ID_IMAGE_LAST); return TRUE; } break;
		case VK_PRIOR: Execute(ID_IMAGE_PREVIOUS_FRAME); return TRUE;
		case VK_NEXT: Execute(ID_IMAGE_NEXT_FRAME); return TRUE;
		case VK_UP: case VK_DOWN:
			if (m_shown) { m_center.y += (pMsg->wParam == VK_UP ? -48.0f : 48.0f) / m_zoom; ClampCenter(); m_canvas.Invalidate(FALSE); return TRUE; }
			break;
		case VK_OEM_PLUS: case VK_ADD: if (bCtrl || pMsg->wParam == VK_ADD) { Execute(ID_IMAGE_ZOOM_IN); return TRUE; } break;
		case VK_OEM_MINUS: case VK_SUBTRACT: if (bCtrl || pMsg->wParam == VK_SUBTRACT) { Execute(ID_IMAGE_ZOOM_OUT); return TRUE; } break;
		case '0': case VK_NUMPAD0: if (bCtrl) { Execute(ID_IMAGE_ZOOM_ACTUAL); return TRUE; } break;
		case '9': case VK_NUMPAD9: if (bCtrl) { Execute(ID_IMAGE_ZOOM_FIT); return TRUE; } break;
		case 'R': if (bCtrl && !bShift) { Execute(ID_IMAGE_RIGHT_ROTATE); return TRUE; } break;
		case 'L': if (bCtrl && !bShift) { Execute(ID_IMAGE_LEFT_ROTATE); return TRUE; } break;
		case 'E': if (bCtrl && !bShift) { Execute(ID_IMAGE_EDIT); return TRUE; } break;
		case 'I': if (bCtrl && !bShift) { Execute(ID_IMAGE_INFO); return TRUE; } break;
		case 'C': if (bCtrl && !bShift) { CopyImage(); return TRUE; } break;
		case 'Z': if (bCtrl && !bShift) { OnEditUndo(); return TRUE; } if (bCtrl && bShift) { OnEditRedo(); return TRUE; } break;
		case 'Y': if (bCtrl) { OnEditRedo(); return TRUE; } break;
		}
	}
	return CViewBase::PreTranslateMessage(pMsg);
}

void CImageView::OnSetFocus(CWnd* pOldWnd)
{
	CViewBase::OnSetFocus(pOldWnd);
	if (m_canvas.GetSafeHwnd() && !m_bFullscreen) m_canvas.SetFocus();
	if (!m_bIsWatchFileProcessing) WatchFileSystemState();
}

// ================================================================================== external changes

void CImageView::UpdateFileLastWriteTime(const CString& strFilePath)
{
	WIN32_FILE_ATTRIBUTE_DATA a;
	if (!strFilePath.IsEmpty() && ::GetFileAttributesExW(Img::LongPath(static_cast<LPCWSTR>(strFilePath)).c_str(), GetFileExInfoStandard, &a))
	{
		m_FileSystemTime = a.ftLastWriteTime;
		m_bDocumentReadOnly = (a.dwFileAttributes & FILE_ATTRIBUTE_READONLY) != 0;
	}
}

int CImageView::WatchFileSystemState()
{
	CImageDoc* pDoc = GetImageDocument();
	const CString strFile = pDoc ? pDoc->GetPathName() : CString();
	if (!pDoc || strFile.IsEmpty() || pDoc->IsVirtual() || m_bIsWatchFileProcessing) return FILE_SYSTEM_STATE::FILE_UNCHANGED;
	if (pDoc->IsPreviewMode() && PathFileExists(strFile)) return FILE_SYSTEM_STATE::FILE_UNCHANGED;
	m_bIsWatchFileProcessing = TRUE;
	int nState = 0;
	WIN32_FILE_ATTRIBUTE_DATA a;
	if (!::GetFileAttributesExW(Img::LongPath(static_cast<LPCWSTR>(strFile)).c_str(), GetFileExInfoStandard, &a))
	{
		nState = FILE_SYSTEM_STATE::FILE_DELETED;
		if (pDoc->IsModified())
		{
			// the edited version stays open: it can be saved with Save As
			Msg::Show("Image.External.DeletedWithEdits", { { L"file", strFile } });
			m_FileSystemTime = {};
			pDoc->UpdateFileStamp();
		}
		else if (m_bFolderListed && m_files.size() > 1)
		{
			// like a photo viewer: the next image of the folder is shown
			Log::Write(Log::Level::Info, Log::Component::Image, strFile + _T(" was deleted or renamed by another program"));
			const int old = m_nIndex;
			if (old >= 0 && old < static_cast<int>(m_files.size())) m_files.erase(m_files.begin() + old);
			const int next = (std::min)((std::max)(0, old), static_cast<int>(m_files.size()) - 1);
			pDoc->SetDecoded(Img::DecodeResult());
			m_bIsWatchFileProcessing = FALSE;
			NavigateTo(FilePath(next));
			ListFolder();
			return nState;
		}
		else
		{
			Msg::Show("File.External.Deleted", { { L"file", strFile } });
			m_bIsWatchFileProcessing = FALSE;
			AppUtils::CloseDeletedDocument(this, strFile);
			return nState;
		}
	}
	else if (pDoc->IsChangedOnDisk())
	{
		nState = FILE_SYSTEM_STATE::FILE_CONTENT_MODIFIED;
		pDoc->UpdateFileStamp();   // asked once per change
		UpdateFileLastWriteTime(strFile);
		if (pDoc->IsModified())
		{
			const int answer = Msg::Show("Image.External.ChangedWithEdits", { { L"file", strFile } });
			if (answer == IDYES) { pDoc->SetDecoded(Img::DecodeResult()); ReloadImage(); }
		}
		else if (AppSettingMgr.m_bImageAutoReload)
		{
			Log::Write(Log::Level::Info, Log::Component::Image, strFile + _T(" was changed by another program, reloaded"));
			ReloadImage();
		}
	}
	m_bIsWatchFileProcessing = FALSE;
	return nState;
}

UINT CImageView::ViewZoomCommand(UINT nID)
{
	switch (nID)
	{
	case ID_VIEW_ZOOM_IN: return ID_IMAGE_ZOOM_IN;
	case ID_VIEW_ZOOM_OUT: return ID_IMAGE_ZOOM_OUT;
	case ID_VIEW_ZOOM_RESET: return ID_IMAGE_ZOOM_ACTUAL;
	default: return 0;
	}
}

BOOL CImageView::OnViewZoom(UINT nID)
{
	const UINT nCommand = ViewZoomCommand(nID);
	if (nCommand) OnCommandRange(nCommand);
	return TRUE;
}

void CImageView::OnUpdateViewZoom(CCmdUI* pCmdUI)
{
	// the state of the viewer command; no check mark (these are actions)
	const UINT nID = pCmdUI->m_nID;
	pCmdUI->m_nID = ViewZoomCommand(nID);
	OnUpdateCommandRange(pCmdUI);
	pCmdUI->m_nID = nID;
	pCmdUI->SetCheck(0);
}
