#pragma once
/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "DialogBase.h"
#include "AppTheme.h"

// Themes (Settings > Appearance > Theme manager): every application theme with a preview. Built-in themes can be
// duplicated; the user's own themes can be renamed, recolored (picker, #RRGGBB, search), deleted, imported and
// exported. "Preview in VinaText" shows the selected theme in the whole window until the dialog closes;
// "Use This Theme" makes it the theme of its mode (light or dark) and saves that choice.
class CThemeManagerDlg : public CDlgBase
{
public:
	explicit CThemeManagerDlg(CWnd* pParent = nullptr);
	enum { IDD = IDD_THEME_MANAGER };

	bool SettingsChanged() const { return m_bSettingsChanged; } // "Use This Theme" saved the theme settings

	// drawing of a small window in the colors of a palette (also used by tests and Settings Center)
	static void DrawPreview(CDC& dc, const CRect& rc, const AppTheme::Palette& p, const CString& strName);

protected:
	virtual BOOL OnInitDialog() override;
	virtual void OnCancel() override;
	virtual void OnOK() override;
	virtual BOOL OnNotify(WPARAM wParam, LPARAM lParam, LRESULT* pResult) override;
	afx_msg void OnDrawItem(int nIDCtl, LPDRAWITEMSTRUCT lpDrawItemStruct);
	afx_msg void OnThemeSelChanged(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnColorSelChanged(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnColorDblClk(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnSearchChanged();
	afx_msg void OnNameChanged();
	afx_msg void OnSet();
	afx_msg void OnPick();
	afx_msg void OnReset();
	afx_msg void OnDuplicate();
	afx_msg void OnDelete();
	afx_msg void OnImport();
	afx_msg void OnExport();
	afx_msg void OnLive();
	afx_msg void OnUse();
	afx_msg void OnSave();
	DECLARE_MESSAGE_MAP()

private:
	void FillThemes(const std::string& select);
	bool Select(const std::string& id);            // false: the user kept the current theme (unsaved changes)
	bool AskSave();                                // false: cancel
	bool Save();
	void FillColors();
	void UpdateValues();                           // the value column and the controls, after a color change
	void UpdateControls();
	void ColorChanged();
	int SelectedRole() const;                      // -1: none
	void SetRoleColor(int role, COLORREF color);
	bool Editable() const { return !m_Edit.builtIn && !m_Edit.id.empty(); }
	void ShowLive();
	CString ContrastNote() const;

	CListCtrl m_Themes, m_Colors;
	std::vector<std::string> m_ThemeIds;           // row -> theme id
	std::vector<int> m_ColorRoles;                 // row -> role
	AppTheme::Definition m_Edit;                   // the selected theme, with the changes not saved yet
	AppTheme::Palette m_Palette2;                  // m_Edit resolved
	bool m_bResolved = false;
	bool m_bDirty = false;
	bool m_bFilling = false;
	bool m_bSettingsChanged = false;
	CString m_strResolveError;
};
