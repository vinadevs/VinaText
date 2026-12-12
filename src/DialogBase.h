#pragma once
/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/
#include "UndoRedoEditControl.h"
#include "DialogTheme.h"

// An edit box with a browse button. MFC's EnableFileBrowseButton / EnableFolderBrowseButton load the button
// picture and never free it (one GDI object lost each time a dialog opens); these do the same without the leak.
class CBrowseEdit : public CMFCEditBrowseCtrl
{
public:
	void EnableFileBrowse(LPCTSTR lpszDefExt = NULL, LPCTSTR lpszFilter = NULL, DWORD dwFlags = OFN_HIDEREADONLY | OFN_OVERWRITEPROMPT);
	void EnableFolderBrowse(LPCTSTR lpszTitle = NULL, UINT ulFlags = BIF_RETURNONLYFSDIRS);
private:
	void LoadBrowseImage();
};

// Base of the application's dialogs: the application icon, the caption, the theme colors
// (light, dark, high contrast; updated while the dialog is open), themed buttons, check boxes,
// radio buttons and group boxes, and optionally a resizable layout that remembers its size.
class CDlgBase : public CDialogEx
{
public:
	//Constructors
	CDlgBase(UINT nIDTemplate, CWnd *pParent = NULL);
	CString m_strDlgCaption; // empty: the caption of the dialog template

	// how a control follows a resized dialog: the percent of the size change it moves and grows by
	struct Anchor { UINT id; int moveX, moveY, sizeX, sizeY; };

protected:
	//Methods
	virtual BOOL OnInitDialog();
	// colors for the current theme on the dialog and its controls (also after a theme change)
	virtual void ApplyTheme();
	// call in OnInitDialog: a resizable dialog (its first size is the smallest); strStateKey: remember size and position
	void EnableResize(std::initializer_list<Anchor> anchors, LPCTSTR strStateKey = nullptr);
	// the dialog sits in a docked pane: the pane background instead of the dialog background
	void SetPaneDialog(BOOL bPane) { m_bPaneDialog = bPane; }
	int Scale(int n) const;
	void PreventChildFlicker();   // WS_CLIPCHILDREN, group boxes kept transparent
	// the column of the list that takes the width the other columns leave (also when the dialog is resized)
	void SetFillColumn(UINT listId, int column);
	void FitFillColumns();

	afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
	afx_msg BOOL OnEraseBkgnd(CDC* pDC);
	afx_msg void OnDestroy();
	afx_msg void OnSysColorChange();
	afx_msg void OnSettingChange(UINT uFlags, LPCTSTR lpszSection);
	afx_msg LRESULT OnThemeChanged(WPARAM wParam, LPARAM lParam);
	afx_msg void OnGetMinMaxInfo(MINMAXINFO* lpMMI);
	afx_msg void OnSize(UINT nType, int cx, int cy);
	virtual BOOL OnNotify(WPARAM wParam, LPARAM lParam, LRESULT* pResult);

	CUndoRedoEditControl m_EditUndoRedo;
	CUndoRedoEditControl m_EditUndoRedo2;
	DialogPalette m_Palette;               // the colors in use; group boxes keep a pointer to it
	DialogTheme::BrushCache m_Brushes;
	BOOL m_bPaneDialog = FALSE;
	CSize m_MinTrackSize = CSize(0, 0);
	CString m_strStateKey;
	std::vector<std::pair<UINT, int>> m_FillColumns;
	DECLARE_MESSAGE_MAP()
};
