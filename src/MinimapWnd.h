#pragma once
/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// The editor minimap: a small picture of the whole file next to the text (Visual Studio Code style).
//
// One minimap per editor view, a child window of the view next to the Scintilla control. It never keeps a copy of
// the document: each time it draws, it reads only the lines it shows (at most one per pixel row) straight from the
// editor, with their code colors. So the work does not grow with the size of the file.
//
// Parts:
//  - MinimapLayout.h: the geometry (rows, the visible-area box, clicks and drags). No windows; unit tested.
//  - this window: reads the editor (document adapter), draws the text into a memory bitmap (renderer), adds
//    the markers, the visible area and the separator on top (compositor), and handles the mouse.
// Changes arrive as Scintilla notifications (OnEditorNotify). They only mark what is out of date; one posted
// message later does the smallest update that covers them (a moved view only redraws the visible-area box, an
// edit only the changed lines, a new bookmark only the markers).

#include "MinimapLayout.h"
#include <vector>
#include <cstdint>

class CEditorCtrl;
struct SCNotification;

// invisible Scintilla markers that follow the changed lines (markers move with the text by themselves)
#define SC_MARKER_MINIMAP_UNSAVED 20  // changed since the last save
#define SC_MARKER_MINIMAP_SAVED   21  // changed and saved since the file was opened

class CMinimapWnd : public CWnd
{
public:
	CMinimapWnd();
	virtual ~CMinimapWnd();

	BOOL Create(CWnd* pParentView, CEditorCtrl* pEditor);

	// the width the view must leave for the minimap (0: hidden), for a view cx pixels wide
	int WidthFor(int cx) const;
	bool OnLeftSide() const;

	// from the view: every notification of its editor (called first, before the view handles it)
	void OnEditorNotify(const SCNotification* pNotification);
	// the file was loaded or reloaded: no changed lines
	void OnDocumentLoaded();
	// settings, theme, language or code colors changed
	void OnSettingsChanged();
	// the view was shown again or laid out: bring the picture up to date
	void Refresh();

	// every minimap of the application: the settings changed (relays out their views)
	static void ApplySettingsToAll();

	// test hook (registered message "VinaText.Test.Minimap", sent to this window); see OnTestMessage
	static UINT TestMessage();

protected:
	struct Dib
	{
		HBITMAP bitmap = nullptr;
		uint32_t* bits = nullptr;
		HDC dc = nullptr;
		HGDIOBJ old = nullptr;
		int w = 0, h = 0;
		bool Ensure(int width, int height);
		void Release();
		~Dib() { Release(); }
	};
	// a drawn row of the picture
	struct Drawn
	{
		int64_t row = -1;
		int y = 0, h = 0;
		int64_t docLine = -1;
		int sub = 0;            // part of a wrapped line
		bool valid = false;
	};
	// a marked range of cells in a drawn row (search matches, spelling)
	struct CellMark { int span; int col0; int col1; Minimap::Mark mark; };
	// one character cell: the code color and what to draw (an ASCII glyph, a block, or nothing)
	struct Cell { uint8_t style; uint8_t glyph; };

	enum Dirty : unsigned
	{
		DIRTY_VIEW = 1,      // the editor scrolled: the visible area (and maybe the drawn rows)
		DIRTY_TEXT = 2,      // text or code colors changed in m_nDirtyFirst..m_nDirtyLast
		DIRTY_MARKS = 4,     // markers or search matches
		DIRTY_ALL = 8,       // everything (settings, theme, size, language)
	};
	void MarkDirty(unsigned what);
	void Update();                 // the posted update
	void ComputeLayout();
	void StyleShownRows();
	void RenderDocument(bool bAll);
	void RenderSpan(const Minimap::Span& span, Drawn& drawn);
	void ReadRow(int64_t docLine, int sub, int wraps, std::vector<Cell>& cells);
	void CollectMarks();
	void Compose();
	void ReadColors();
	void ApplyPendingChangedLines();
	void SetEditorFirstRow(int64_t row);
	bool IsShown() const;
	int Dpi() const;
	int Px(int logical) const;     // logical pixels (at 100 %) to screen pixels
	int ContentLeft() const;       // x of the first text column
	void UseBuffers();             // this minimap draws: it keeps its bitmaps, the least recent others free theirs
	void ReleaseBuffers();
	void EndPress();

	CEditorCtrl* m_pEditor = nullptr;
	Dib m_doc;                     // the text, drawn
	Dib m_out;                     // what is shown: the text with the markers and the visible area on top
	Minimap::Layout m_layout;
	std::vector<Minimap::Span> m_spans;
	std::vector<Drawn> m_drawn;    // what m_doc shows, per span
	std::vector<CellMark> m_cellMarks;
	std::vector<uint8_t> m_rowMarks; // per span: bit 0 bookmark, 1 unsaved, 2 saved
	COLORREF m_styleFore[256] = {};
	COLORREF m_back = 0, m_fore = 0;
	bool m_bBlocks = false;        // block mode in use (setting, or a long file)
	bool m_bWrapped = false;
	bool m_bUtf8 = true;
	int m_nTabWidth = 4;
	Minimap::Cell m_cell;
	int m_nMaxColumns = 120;
	unsigned m_dirty = DIRTY_ALL;
	int64_t m_nDirtyFirst = 0, m_nDirtyLast = -1;
	bool m_bLinesChanged = false;
	bool m_bPosted = false;
	bool m_bStyling = false;      // the minimap itself is asking Scintilla for code colors
	unsigned m_nThemeGeneration = 0;
	unsigned m_nSettingsGeneration = 0, m_nDrawnSettingsGeneration = ~0u;
	int m_nDrawnTop = 0;
	double m_dDrawnRowH = 0;
	// changed lines waiting for their markers (Scintilla must not be changed while it notifies)
	struct LineRange { int64_t first, last; };
	std::vector<LineRange> m_pendingChanged;
	// mouse
	bool m_bHover = false, m_bDragging = false, m_bTracking = false;
	int m_nPressY = 0;
	int64_t m_nPressFirst = 0;
	Minimap::Layout m_pressLayout;
	int64_t m_nHoverLine = -1;
	int m_nHoverY = -1;
	HFONT m_hLabelFont = nullptr;
	int m_nLabelFontDpi = 0;
	// statistics for the tests and the log
	struct Stats { uint64_t fullRenders = 0, partialRenders = 0, spansDrawn = 0, composes = 0, updates = 0; double lastRenderMs = 0, lastComposeMs = 0, totalUpdateMs = 0, maxUpdateMs = 0; unsigned lastFullReason = 0; } m_stats;
	// why the whole picture is drawn again (bits, for the tests): 1 buffers freed, 2 loaded, 4 settings, 8 colors,
	// 16 more code colors, 32 theme, 64 settings generation, 128 nothing drawn, 256 paint before drawn, 512 size,
	// 1024 row height, 2048 scrolled too far to move the picture
	unsigned m_nWhy = 0;

	DECLARE_MESSAGE_MAP()
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC* pDC);
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg void OnDestroy();
	afx_msg void OnLButtonDown(UINT nFlags, CPoint point);
	afx_msg void OnLButtonUp(UINT nFlags, CPoint point);
	afx_msg void OnMouseMove(UINT nFlags, CPoint point);
	afx_msg LRESULT OnMouseLeave(WPARAM, LPARAM);
	afx_msg BOOL OnMouseWheel(UINT nFlags, short zDelta, CPoint pt);
	afx_msg void OnMouseHWheel(UINT nFlags, short zDelta, CPoint pt);
	afx_msg void OnCaptureChanged(CWnd* pWnd);
	afx_msg void OnContextMenu(CWnd* pWnd, CPoint point);
	afx_msg int OnMouseActivate(CWnd* pDesktopWnd, UINT nHitTest, UINT message);
	afx_msg LRESULT OnPostedUpdate(WPARAM, LPARAM);
	afx_msg LRESULT OnTestMessage(WPARAM, LPARAM);
};
