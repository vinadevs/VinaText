/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// The terminal inside a terminal tab (CHostView): draws the screen model (TerminalEngine.h) of a shell that runs in
// a pseudoconsole (TerminalSession.h) and sends it the keyboard, the mouse selection and the pastes.
//
//  - drawing: GDI into a back buffer, only the rows that changed; at most ~30 paints a second while output streams
//  - keys: everything goes to the shell (Ctrl+letters, Alt+letters, F1-F12, arrows...) except the shortcuts of the
//    application: Ctrl+Tab, Ctrl+Shift+Tab, Ctrl+F4, Alt+F4, Alt+Space and Ctrl+Shift+letter/digit (but C and V)
//  - Ctrl+C copies when text is selected and interrupts otherwise; Ctrl+V, Ctrl+Shift+V and Shift+Insert paste;
//    the right mouse button copies the selection, or pastes when nothing is selected
//  - pastes: control characters removed; text of several lines asks first unless the shell uses bracketed paste
//  - the view stays where it is while scrolled back; typing returns to the end

#include <memory>
#include <string>
#include <vector>
#include "TerminalEngine.h"
#include "TerminalSession.h"

class CTerminalCtrl : public CWnd
{
public:
	CTerminalCtrl();
	virtual ~CTerminalCtrl();

	static bool IsSupported() { return Terminal::Session::IsSupported(); }
	static void ApplySettingsToAll();   // theme and settings changed

	BOOL Create(CWnd* pParent, UINT nID);
	// 0 when the shell runs, else a Win32 error code
	DWORD Start(const std::wstring& program, const std::wstring& arguments, const std::wstring& workingFolder);
	void Restart();
	void Stop();
	// text sent to the shell as if typed (a file name for the command line...)
	void TypeText(const CString& text);

	// Edit menu, toolbar and context menu commands
	bool CanCopy() const { return HasSelection(); }
	bool CanPaste() const;
	void Copy();
	void PasteClipboard() { Paste(); }
	void SelectAll();

	// state for the tests and the diagnostics
	CString DescribeState() const;
#ifdef _DEBUG
	// tests: a file instead of the clipboard (empty: the clipboard), and the Ctrl/Shift/Alt state of routed keys
	// (KeyModifier bits; -1: the keyboard)
	static void SetTestClipboardFile(const CString& strFile);
	static void SetTestModifiers(int modifiers);
	// tests: the mouse messages of a gesture, given in cells (col, row of the view), sent to this window
	// action 1 drag (col1,row1)-(col2,row2), 2 double click at (col1,row1), 3 Shift+click at (col2,row2),
	// 4 click at (col1,row1); returns 1 when done
	int TestMouse(int action, int col1, int row1, int col2, int row2);
	// tests: the context menu chooses this item instead of showing (0: none); returns the enabled items
	// (1 Copy, 2 Paste, 4 Select All) of the menu it built
	int TestContextMenu(int choice);
#endif
	bool IsRunning() const { return m_session && m_session->IsRunning(); }

protected:
	enum : UINT { WM_TERMINAL_OUTPUT = WM_APP + 0x310, WM_TERMINAL_EXIT };
	enum : UINT_PTR { TIMER_BLINK = 1, TIMER_AUTOSCROLL = 2 };
	enum FontStyle { FontNormal, FontBold, FontItalic, FontBoldItalic, FontStyles };

	struct SelPoint { uint64_t line = 0; int col = 0; };

	void ApplySettings();
	void CreateFonts();
	void DestroyFonts();
	void UpdatePalette();
	void UpdateLayout(bool bForce);
	void UpdateScrollBar();
	void ProcessOutput();
	void InvalidateDamage();
	void ScrollToBottom();
	void ScrollViewBy(int lines);
	void SendBytes(const std::string& bytes);
	void Paste();
	bool CopySelection();
	bool ReadClipboardText(std::wstring& text);
	bool WriteClipboardText(const std::wstring& text);
	void ClearSelection();
	bool HasSelection() const { return m_bSelection && (m_selA.line != m_selB.line || m_selA.col != m_selB.col); }
	void SelectionRange(SelPoint& from, SelPoint& to) const;
	bool IsSelected(uint64_t line, int col) const;
	SelPoint PointFromClient(CPoint pt, bool bClamp) const;
	void SelectWordAt(const SelPoint& p);
	void ShowExitLine(DWORD code);
	void PlaceImeWindow();
	bool HandleKey(MSG* pMsg);

	// drawing
	size_t ViewTopIndex() const;   // index (Screen::LineAt) of the first visible line
	void PaintRows(CDC& dc, int firstRow, int lastRow);
	void PaintRow(CDC& dc, int row, size_t index);
	COLORREF ColorOf(uint32_t color, bool fg) const;
	int FontForChar(char32_t cp, int style);
	void ResetBlink();

	std::unique_ptr<Terminal::Screen> m_screen;
	std::unique_ptr<Terminal::Session> m_session;
	std::wstring m_program, m_arguments, m_workingFolder;
	bool m_bExited = false;

	// layout
	int m_cellW = 8, m_cellH = 16, m_ascent = 12, m_pad = 4;
	int m_cols = 80, m_rows = 25;
	int m_dpi = 96;
	int m_nZoom = 0;   // Ctrl+wheel steps (not saved)
	std::vector<HFONT> m_fonts;            // FontStyles per face: primary face first, then the fallback faces
	std::vector<std::wstring> m_faces;
	std::vector<std::vector<uint8_t>> m_coverage;  // per fallback face: 0 unknown, 1 has, 2 lacks (BMP)

	// colors
	COLORREF m_palette[256] = {};
	COLORREF m_fg = 0, m_bg = 0, m_selFg = 0, m_selBg = 0, m_cursor = 0;
	bool m_bHighContrast = false;

	// view and selection
	bool m_bFollow = true;        // showing the end of the output
	uint64_t m_viewTop = 0;       // line number (Screen::FirstLineNumber based) of the first row when not following
	uint64_t m_lastPushed = 0;
	bool m_lastAlt = false;
	bool m_bSelection = false, m_bSelecting = false;
	SelPoint m_selA, m_selB;
	int m_wheelRemainder = 0;

	// cursor
	bool m_bFocus = false;
	bool m_bBlinkOn = true;
	int m_lastCursorRow = -1;

	// painting
	CDC m_memDC;
	CBitmap m_memBitmap;
	CBitmap* m_pOldBitmap = nullptr;
	CSize m_memSize;
	ULONGLONG m_lastPaint = 0;

	wchar_t m_highSurrogate = 0;
	std::string m_pending;   // output taken from the session, reused

	virtual BOOL PreTranslateMessage(MSG* pMsg);
	afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct);
	afx_msg void OnDestroy();
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC* pDC);
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg void OnSetFocus(CWnd* pOldWnd);
	afx_msg void OnKillFocus(CWnd* pNewWnd);
	afx_msg void OnChar(UINT nChar, UINT nRepCnt, UINT nFlags);
	afx_msg void OnSysChar(UINT nChar, UINT nRepCnt, UINT nFlags);
	afx_msg void OnLButtonDown(UINT nFlags, CPoint point);
	afx_msg void OnLButtonUp(UINT nFlags, CPoint point);
	afx_msg void OnLButtonDblClk(UINT nFlags, CPoint point);
	afx_msg void OnMouseMove(UINT nFlags, CPoint point);
	afx_msg void OnContextMenu(CWnd* pWnd, CPoint point);
	afx_msg BOOL OnMouseWheel(UINT nFlags, short zDelta, CPoint pt);
	afx_msg void OnVScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar);
	afx_msg void OnTimer(UINT_PTR nIDEvent);
	afx_msg void OnCaptureChanged(CWnd* pWnd);
	afx_msg UINT OnGetDlgCode();
	afx_msg BOOL OnSetCursor(CWnd* pWnd, UINT nHitTest, UINT message);
	afx_msg LRESULT OnTerminalOutput(WPARAM, LPARAM);
	afx_msg LRESULT OnTerminalExit(WPARAM, LPARAM);
	afx_msg LRESULT OnImeStartComposition(WPARAM, LPARAM);
	afx_msg LRESULT OnDpiChangedAfterParent(WPARAM, LPARAM);
	DECLARE_MESSAGE_MAP()
};
