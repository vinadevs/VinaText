#pragma once
/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// Colors and drawing shared by the application's dialogs (Settings Center, File Information and every
// dialog based on CDlgBase). All dialog colors come from here; they follow the application theme
// (Settings > Appearance > Theme) and the Windows high contrast mode.

struct DialogPalette
{
	bool dark = false;
	bool highContrast = false;
	COLORREF back = 0;       // dialog background
	COLORREF side = 0;       // side panel, header band
	COLORREF card = 0;       // content panel
	COLORREF border = 0;     // borders and separators
	COLORREF text = 0;       // main text
	COLORREF secondary = 0;  // labels of lesser weight, descriptions
	COLORREF accent = 0;     // primary button, checked boxes, links
	COLORREF accentText = 0; // text on the accent color
	COLORREF field = 0;      // edit boxes, lists
	COLORREF hover = 0;      // control under the mouse
	COLORREF selection = 0;  // pressed control, selected row
	COLORREF error = 0;      // validation errors
	COLORREF mark = 0;       // highlighted match
	static DialogPalette Current();
	// a dialog docked in a pane: the pane background (the application theme color) instead of the dialog gray
	static DialogPalette ForPane();
	bool operator==(const DialogPalette& o) const;
};

namespace DialogTheme
{
	COLORREF Blend(COLORREF a, COLORREF b, int percentB);
	void FillRound(CDC& dc, const CRect& rc, int radius, COLORREF fill, COLORREF border);

	// dark or light look of a Windows control (scroll bars, combo box arrows, list headers)
	void ThemeControl(HWND hWnd, bool dark, LPCWSTR darkTheme);
	// dark title bar of a top-level window (Windows 10 2004 and later; no effect elsewhere)
	void UseDarkTitleBar(HWND hWnd, bool dark);

	// solid brushes of the palette colors, made once and kept until the colors change
	class BrushCache
	{
	public:
		~BrushCache() { Clear(); }
		HBRUSH Get(COLORREF color);
		void Clear();
	private:
		std::map<COLORREF, HBRUSH> m_brushes;
	};

	// colors of a child control (WM_CTLCOLOR*); nullptr: the system colors (high contrast)
	HBRUSH CtlColor(const DialogPalette& pal, BrushCache& brushes, CDC* pDC, CWnd* pWnd, UINT nCtlColor);

	// buttons (push, default, check box, radio button) drawn in the palette from NM_CUSTOMDRAW;
	// false: the system draws it (high contrast, or a button style not handled)
	bool DrawButton(const DialogPalette& pal, NMCUSTOMDRAW* p, COLORREF behind, bool bPrimary, int dpi);

	// the palette on every child control of pDlg: list, tree and combo colors, scroll bars, group boxes
	void ApplyToChildren(CWnd* pDlg, const DialogPalette& pal);

	// open dialogs that follow the theme: told when it changes (DialogTheme::NotifyThemeChanged)
	void Register(HWND hWnd);
	void Unregister(HWND hWnd);
	void NotifyThemeChanged();
	UINT ThemeChangedMessage();
}
