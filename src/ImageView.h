/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// Image viewer (WIC decoding on worker threads, Direct2D rendering): toolbar, image canvas, filmstrip of the
// folder, information panel, edit panel (crop, rotate, flip, adjustments, markup), full screen and slideshow.
// Viewing transformations (rotation, mirror) never change the file; edits are applied to the document and saved
// only with Save / Save As.

#include "ViewBase.h"
#include "ImageEngine.h"
#include <list>
#include <set>

class CImageDoc;
class CImageView;

// results of worker tasks, delivered to the view on the UI thread (shared with the tasks; may outlive the view)
struct ImageViewSink
{
	HWND hWnd = nullptr;
	std::atomic<bool> bClosed{ false };
	std::atomic<unsigned> nLoadGeneration{ 1 };
	std::atomic<unsigned> nFolderGeneration{ 1 };
	std::atomic<unsigned> nAnimationGeneration{ 1 };
	std::mutex mutex;
	bool bNotifyPosted = false;
	struct Decoded { unsigned nGeneration; std::wstring path; FILETIME stamp; ULONGLONG size; Img::DecodeResult result; bool bPrefetch; };
	struct Thumb { std::wstring key; Img::PixelsPtr pixels; };
	struct Folder { unsigned nGeneration; std::wstring folder; std::vector<Img::FileEntry> entries; };
	struct Frame { unsigned nGeneration; UINT nIndex; Img::PixelsPtr pixels; UINT nDelay; };
	std::vector<Decoded> decoded;
	std::vector<Thumb> thumbs;
	std::vector<Folder> folders;
	std::vector<Frame> frames;
	void Notify();
};

class CImageToolbar : public CWnd
{
public:
	struct Item { UINT nID; const char* szIcon; LPCTSTR szText; LPCTSTR szTip; int nKind; CRect rect; };   // kind: 0 button, 1 separator, 2 zoom box, 3 position text, 4 spring
	CImageView* m_pView = nullptr;
	std::vector<Item> m_items;
	CFont m_font;
	CToolTipCtrl m_tips;
	int m_nHot = -1;
	int m_nHeight = 40;
	void Build();
	void Relayout();
protected:
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC*) { return TRUE; }
	afx_msg void OnMouseMove(UINT nFlags, CPoint pt);
	afx_msg void OnMouseLeave();
	afx_msg void OnLButtonUp(UINT nFlags, CPoint pt);
	afx_msg void OnSize(UINT nType, int cx, int cy);
	virtual BOOL PreTranslateMessage(MSG* pMsg);
	afx_msg LRESULT OnLanguageChanged(WPARAM wParam, LPARAM lParam);
	DECLARE_MESSAGE_MAP()
};

class CImageCanvas : public CWnd
{
public:
	CImageView* m_pView = nullptr;
protected:
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC*) { return TRUE; }
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg BOOL OnMouseWheel(UINT nFlags, short zDelta, CPoint pt);
	afx_msg void OnMouseHWheel(UINT nFlags, short zDelta, CPoint pt);
	afx_msg void OnLButtonDown(UINT nFlags, CPoint pt);
	afx_msg void OnLButtonUp(UINT nFlags, CPoint pt);
	afx_msg void OnLButtonDblClk(UINT nFlags, CPoint pt);
	afx_msg void OnMButtonDown(UINT nFlags, CPoint pt);
	afx_msg void OnMButtonUp(UINT nFlags, CPoint pt);
	afx_msg void OnMouseMove(UINT nFlags, CPoint pt);
	afx_msg BOOL OnSetCursor(CWnd* pWnd, UINT nHitTest, UINT message);
	afx_msg void OnContextMenu(CWnd* pWnd, CPoint pt);
	afx_msg void OnCaptureChanged(CWnd* pWnd);
	DECLARE_MESSAGE_MAP()
};

class CImageFilmstrip : public CWnd
{
public:
	CImageView* m_pView = nullptr;
	int m_nScroll = 0;
	int m_nHot = -1;
	int ItemWidth() const;
	int ItemHeight() const;
	void EnsureVisible(int nIndex);
	void UpdateScrollBar();
	int HitTest(CPoint pt) const;
protected:
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC*) { return TRUE; }
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg void OnHScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar);
	afx_msg BOOL OnMouseWheel(UINT nFlags, short zDelta, CPoint pt);
	afx_msg void OnLButtonUp(UINT nFlags, CPoint pt);
	afx_msg void OnMouseMove(UINT nFlags, CPoint pt);
	afx_msg void OnMouseLeave();
	DECLARE_MESSAGE_MAP()
};

class CImageInfoPanel : public CWnd
{
public:
	CImageView* m_pView = nullptr;
	CFont m_font, m_fontBold;
	int m_nScroll = 0;
	int m_nContentHeight = 0;
	CRect m_rcCopy;
	bool m_bCopyHot = false;
protected:
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC*) { return TRUE; }
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg BOOL OnMouseWheel(UINT nFlags, short zDelta, CPoint pt);
	afx_msg void OnVScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar);
	afx_msg void OnLButtonUp(UINT nFlags, CPoint pt);
	afx_msg void OnMouseMove(UINT nFlags, CPoint pt);
	DECLARE_MESSAGE_MAP()
};

// edit panel: buttons and labels are drawn by the panel (themed like the toolbar); sliders are child controls
class CImageEditPanel : public CWnd
{
public:
	enum Cmd
	{
		CMD_TAB_CROP = 1, CMD_TAB_ADJUST, CMD_TAB_MARKUP, CMD_RATIO, CMD_ROTATE_LEFT, CMD_ROTATE_RIGHT, CMD_FLIP_H, CMD_FLIP_V, CMD_RESET_CROP,
		CMD_GRAYSCALE, CMD_RESET_ADJUST, CMD_TOOL_FIRST, CMD_TOOL_LAST = CMD_TOOL_FIRST + 6, CMD_COLOR, CMD_DELETE_MARK,
		CMD_UNDO, CMD_REDO, CMD_RESET, CMD_CANCEL, CMD_APPLY
	};
	struct Button { int nCmd; CString text; CRect rect; int nTab; };   // nTab: -1 every tab
	struct SliderRow { int nTab; CString label; CRect rcLabel; };
	CImageView* m_pView = nullptr;
	CFont m_font, m_fontBold;
	CSliderCtrl m_slider[7];          // 0..3 brightness, contrast, saturation, exposure; 4 width, 5 opacity, 6 font size
	SliderRow m_rows[7];
	std::vector<Button> m_buttons;
	CRect m_rcInfo;                   // crop size / hints
	int m_nHot = -1;
	CBrush m_brush;
	COLORREF m_brushColor = CLR_INVALID;
	void Create(CImageView* pView, CWnd* pParent);
	void Relayout();
	void SyncFromState();
	CString SliderValueText(int i) const;
	enum { COMMAND_BASE = 0x5000 };
	void RunCommand(int nCmd, CRect rcButton);
protected:
	virtual BOOL OnCommand(WPARAM wParam, LPARAM lParam);
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC*) { return TRUE; }
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
	afx_msg void OnHScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar);
	afx_msg void OnMouseMove(UINT nFlags, CPoint pt);
	afx_msg void OnMouseLeave();
	afx_msg void OnLButtonUp(UINT nFlags, CPoint pt);
	DECLARE_MESSAGE_MAP()
};

class CImageFullscreenWnd : public CWnd
{
public:
	CImageView* m_pView = nullptr;
protected:
	virtual BOOL PreTranslateMessage(MSG* pMsg);
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg BOOL OnEraseBkgnd(CDC* pDC);
	afx_msg void OnClose();
	afx_msg void OnTimer(UINT_PTR nIDEvent);
	DECLARE_MESSAGE_MAP()
};

class CImageView : public CViewBase
{
	friend class CImageToolbar;
	friend class CImageCanvas;
	friend class CImageFilmstrip;
	friend class CImageInfoPanel;
	friend class CImageEditPanel;
	friend class CImageFullscreenWnd;
protected:
	CImageView() {}
	DECLARE_DYNCREATE(CImageView)

public:
	virtual BOOL PreTranslateMessage(MSG* pMsg);
	virtual void OnInitialUpdate();
	virtual void UpdatePreviewFileContent();
	CImageDoc* GetImageDocument() const;
	void OnDocumentSaved();
	// used by the main frame (Ctrl+C) and the printer
	void OnEditCopy();
	HBITMAP GetCurrentBitmap();   // caller owns the bitmap
	bool HasPendingEdit() const { return m_bEditMode && m_editHistory.size() > 1; }
	void ApplyPendingEdit() { ApplyEdit(); }
	void CancelPendingEdit() { CancelEdit(); }

protected:
	virtual void UpdateFileLastWriteTime(const CString& strFilePath);
	virtual int WatchFileSystemState();
	virtual void OnDraw(CDC*) {}
	virtual ~CImageView();
#ifdef _DEBUG
	virtual void AssertValid() const;
	virtual void Dump(CDumpContext& dc) const;
#endif

	// ---- children
	std::shared_ptr<ImageViewSink> m_sink;
	CImageToolbar m_toolbar;
	CImageCanvas m_canvas;
	CImageFilmstrip m_filmstrip;
	CImageInfoPanel m_info;
	CImageEditPanel m_edit;
	CImageFullscreenWnd m_fullscreen;
	bool m_bFilmstrip = true;
	bool m_bInfoPanel = false;
	bool m_bFullscreen = false;
	FILETIME m_FileSystemTime = {};
	BOOL m_bIsWatchFileProcessing = FALSE;
	BOOL m_bDocumentReadOnly = FALSE;
	bool m_bChromeHidden = false;    // full screen: toolbar hidden until the mouse moves
	float m_dpi = 1.0f;              // device pixels per 96 dpi pixel

	// ---- current image
	enum LoadState { STATE_EMPTY, STATE_LOADING, STATE_READY, STATE_ERROR };
	LoadState m_state = STATE_EMPTY;
	CString m_strError;
	CString m_strLoadedPath;          // path of the pixels shown
	Img::PixelsPtr m_shown;           // pixels on screen (document pixels, animation frame or placeholder)
	bool m_bPlaceholder = false;      // m_shown is a thumbnail while the image decodes
	ULONGLONG m_nLoadStart = 0;

	// ---- folder
	std::vector<Img::FileEntry> m_files;
	int m_nIndex = -1;
	CString m_strFolder;
	FILETIME m_ftFolder = {};
	bool m_bFolderListed = false;

	// ---- decoded cache (bounded, LRU) and thumbnails
	struct CacheEntry { std::wstring path; FILETIME stamp; ULONGLONG size; Img::DecodeResult result; unsigned long long nLastUse; };
	std::list<CacheEntry> m_cache;
	size_t m_nCacheBytes = 0;
	std::set<std::wstring> m_prefetching;
	struct ThumbEntry { Img::PixelsPtr pixels; HBITMAP hBitmap; unsigned long long nLastUse; size_t nBytes; };
	std::map<std::wstring, ThumbEntry> m_thumbs;
	size_t m_nThumbBytes = 0;
	std::set<std::wstring> m_thumbPending;
	unsigned long long m_nUse = 0;

	// ---- view transformation (viewing only, never saved)
	int m_nViewTurns = 0;
	bool m_bViewMirror = false;
	enum ZoomMode { ZOOM_FIT, ZOOM_FIT_WIDTH, ZOOM_FIT_HEIGHT, ZOOM_CUSTOM };
	ZoomMode m_zoomMode = ZOOM_FIT;
	float m_zoom = 1.0f;              // device pixels per image pixel
	D2D1_POINT_2F m_center = { 0, 0 };   // oriented image point at the center of the canvas
	bool m_bPanning = false;
	CPoint m_ptPan;
	D2D1_POINT_2F m_centerPan = { 0, 0 };
	ULONGLONG m_nZoomTextUntil = 0;

	// ---- animation and frames
	std::shared_ptr<Img::Animator> m_animator;
	bool m_bAnimationPlaying = true;
	bool m_bFrameRequested = false;
	bool m_bFrameDue = false;         // the timer fired before the next frame was ready
	bool m_bAnimationStart = false;   // frame 0 requested for its delay
	UINT m_nFrame = 0;
	Img::PixelsPtr m_pendingFrame;    // next frame, shown when the current frame's delay ends
	UINT m_nPendingIndex = 0, m_nPendingDelay = 100;
	bool m_bKeepViewOnLoad = false;

	// ---- slideshow
	bool m_bSlideshow = false;
	bool m_bSlideshowPaused = false;
	bool m_bSlideshowFullscreen = false;

	// ---- edit mode: state changes are cheap (no pixel copies) until Apply
	struct EditState
	{
		int nTurns = 0;
		bool bMirror = false;
		D2D1_RECT_F crop = {};            // edit space (after turns / mirror); empty: whole image
		Img::Adjustments adjust;
		std::vector<Img::Annotation> marks;
	};
	bool m_bEditMode = false;
	int m_nEditTab = 0;                   // 0 crop, 1 adjust, 2 markup
	int m_nCropRatio = 0;                 // index of the aspect ratio list
	int m_nMarkTool = 0;                  // 0 select, 1 pen, 2 line, 3 arrow, 4 rectangle, 5 ellipse, 6 text
	COLORREF m_markColor = RGB(230, 30, 30);
	float m_markWidth = 6, m_markOpacity = 1, m_markFont = 40;
	int m_nSelectedMark = -1;
	std::vector<EditState> m_editHistory; // [0] = state at entry
	size_t m_nEditCurrent = 0;
	EditState m_edit0;                    // working state while dragging
	int m_nDrag = 0;                      // 0 none, 1 new crop, 2 move crop, 3..10 crop handles, 11 new mark, 12 move mark
	D2D1_POINT_2F m_ptDragStart = {};
	D2D1_RECT_F m_cropDragStart = {};
	EditState& Edit() { return m_edit0; }

	// ---- Direct2D
	CComPtr<ID2D1HwndRenderTarget> m_target;
	CComPtr<ID2D1DeviceContext> m_dc;
	CComPtr<ID2D1Effect> m_colorEffect;
	CComPtr<ID2D1BitmapBrush> m_checker;
	struct Tile { CComPtr<ID2D1Bitmap1> bitmap; D2D1_RECT_F rect; };
	std::vector<Tile> m_tiles;
	const Img::Pixels* m_pTilesSource = nullptr;
	CComPtr<IDWriteTextFormat> m_textFormat, m_smallFormat;

	// ---- loading
	void StartLoad(bool bKeepView);
	void ShowDecoded(const Img::DecodeResult& result, const CString& strPath);
	const CacheEntry* FindCached(const std::wstring& path);
	void AddToCache(const std::wstring& path, FILETIME stamp, ULONGLONG size, const Img::DecodeResult& result);
	void TrimCache();
	void Prefetch();
	void ListFolder();
	void RequestThumbnail(int nIndex);
	Img::PixelsPtr Thumbnail(int nIndex);
	CString FilePath(int nIndex) const;
	std::wstring ThumbKey(int nIndex) const;
	LRESULT OnWorkerResults(WPARAM, LPARAM);
	void RequestFrame();
	void SelectFrame(int nDelta);

	// ---- navigation
	void GoTo(int nIndex);
	void NavigateTo(const CString& strPath);

	// ---- geometry: image (document pixels) -> oriented (view / edit transformation) -> client
	void Orientation(int& nTurns, bool& bMirror) const;
	D2D1_SIZE_F OrientedSize() const;
	D2D1::Matrix3x2F OrientMatrix() const;       // image pixels -> oriented
	D2D1::Matrix3x2F ScreenMatrix() const;       // oriented -> client
	D2D1_POINT_2F ClientToOriented(CPoint pt) const;
	CRect ViewportRect() const;
	float FitZoom(ZoomMode mode) const;
	void SetZoom(float zoom, ZoomMode mode, const CPoint* pAnchor = nullptr);
	void ClampCenter();
	void ResetView();
	void StepZoom(bool bIn, const CPoint* pAnchor = nullptr);

	// ---- rendering
	void Paint();
	bool CreateDeviceResources();
	void DiscardDeviceResources();
	void UpdateTiles();
	D2D1_COLOR_F BackgroundColor() const;
	D2D1_INTERPOLATION_MODE Interpolation() const;
	void DrawCropOverlay(ID2D1DeviceContext* dc);
	void DrawCenteredText(ID2D1DeviceContext* dc, const CString& s, bool bSmall, float y = -1);

	// ---- edit mode
	void EnterEdit(int nTab);
	void ApplyEdit();
	void CancelEdit();
	void PushEditState();
	void EditUndo();
	void EditRedo();
	void EditRotate(int nDelta);
	void EditFlip(bool bVertical);
	void SetCropRatio(int nIndex);
	D2D1_RECT_F CropRect() const;              // effective crop rectangle (whole image when empty)
	float RatioValue(int nIndex) const;        // width / height, 0 free
	int CropHandleAt(CPoint pt) const;
	void UpdateCropDrag(D2D1_POINT_2F p, bool bShift);
	int MarkAt(D2D1_POINT_2F p) const;
	void OnCanvasDown(CPoint pt, UINT nFlags);
	void OnCanvasMove(CPoint pt, UINT nFlags);
	void OnCanvasUp(CPoint pt);

	// ---- commands
	void Execute(UINT nID);
	bool IsCommandChecked(UINT nID) const;
	bool IsCommandEnabled(UINT nID) const;
	void ShowZoomMenu(CPoint ptScreen);
	void ShowMoreMenu(CPoint ptScreen);
	void ResizeImage();
	void RotateView(int nDelta);
	void MirrorView(bool bVertical);
	void ToggleFullscreen();
	void ShowChrome(bool bShow);
	void StartSlideshow();
	void StopSlideshow();
	void SlideshowStep();
	void DeleteImage();
	void RenameImage();
	void ReloadImage();
	void CopyImage();
	void CopyText(const CString& s);
	CString InfoText() const;
	std::vector<std::pair<CString, std::vector<Img::InfoItem>>> InfoGroups() const;
	void RecalcLayout();
	void UpdateToolbarState();
	void UpdateStateText();   // window text of the toolbar only (cheap: animation frames)
	CString ImagePath() const;

	afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct);
	afx_msg void OnDestroy();
	afx_msg void OnSetFocus(CWnd* pOldWnd);
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg BOOL OnEraseBkgnd(CDC* pDC);
	afx_msg void OnPaint();
	afx_msg void OnTimer(UINT_PTR nIDEvent);
	afx_msg void OnCommandRange(UINT nID);
	// toolbar and View > Zoom: the zoom of this viewer
	afx_msg BOOL OnViewZoom(UINT nID);
	afx_msg void OnUpdateViewZoom(CCmdUI* pCmdUI);
	static UINT ViewZoomCommand(UINT nID);
	afx_msg void OnUpdateCommandRange(CCmdUI* pCmdUI);
	afx_msg void OnEditUndo();
	afx_msg void OnEditRedo();
	afx_msg void OnUpdateEditUndo(CCmdUI* pCmdUI);
	afx_msg void OnUpdateEditRedo(CCmdUI* pCmdUI);
	afx_msg void OnUpdateEditCopy(CCmdUI* pCmdUI);
	afx_msg void OnDisableUpdate(CCmdUI* pCmdUI);
	afx_msg void OnUpdateIndicatorEncoding(CCmdUI* pCmdUI);
	afx_msg void OnUpdateIndicatorLanguage(CCmdUI* pCmdUI);
	afx_msg void OnUpdateIndicatorCaret(CCmdUI* pCmdUI);
	afx_msg void OnUpdateIndicatorEmpty(CCmdUI* pCmdUI);
	afx_msg LRESULT OnLanguageChanged(WPARAM wParam, LPARAM lParam);
	DECLARE_MESSAGE_MAP()
};

// colors of the image viewer chrome (light / dark application theme)
namespace ImageUi
{
	bool IsDark();
	COLORREF BarBackground();
	COLORREF BarText();
	COLORREF BarSubText();
	COLORREF BarHot();
	COLORREF BarChecked();
	COLORREF BarLine();
	COLORREF Accent();
	COLORREF PanelBackground();
	void DrawButton(CDC& dc, const CRect& rc, const CString& text, bool bHot, bool bChecked, bool bAccent, bool bEnabled, float k);
}
