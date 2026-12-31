/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// Settings Center: one window for every setting of SettingsSchema.cpp. The pages are built from the schema; the window
// works on a copy of the values (m_Pending) and changes the application only when the user applies it.

#include "SettingsSchema.h"
#include <memory>
#include <set>

class CSettingsCenterDlg;

#include "DialogTheme.h"
using SettingsPalette = DialogPalette; // the colors of every application dialog (DialogTheme.h)

// the scrolling page: title, sections and one row for each setting
class CSettingsPage : public CWnd
{
public:
	enum Action { ActNone, ActSyntax, ActThemes, ActOpenFolder, ActExport, ActImport, ActResetLayout, ActOpenLogs, ActDeleteLogs, ActOpenCrashFolder, ActManageCrashReports, ActDeleteCrashReports, ActClearArchiveCache, ActCheckUpdates, ActShowSkippedVersion };
	struct ActionDef { const wchar_t *category, *section, *name, *description, *button, *keywords; Action action;
		const wchar_t* Text(const char* part) const; };   // "name", "description", "button" in the current language
	static const std::vector<ActionDef>& Actions();

	CSettingsPage(CSettingsCenterDlg& owner) : m_Owner(owner) {}
	BOOL CreatePage(CWnd* pParent, UINT nID);
	void ShowCategory(const std::wstring& category, const std::string& focusId = std::string());
	void ShowSearch(const std::wstring& query);
	void UpdateRows();              // after values changed elsewhere (reset, import, errors)
	void RefreshState();            // reset buttons, parents, previews
	void ApplyTheme();
	bool FocusSetting(const std::string& id, bool bAtTop = false); // bAtTop: scrolled to the top of the page
	void ScrollByWheel(short zDelta);
	void FocusFirst();
	int ResultCount() const { return m_nResults; }

protected:
	enum Kind { KIND_TITLE, KIND_SECTION, KIND_SETTING, KIND_ACTION, KIND_PREVIEW_FONT, KIND_PREVIEW_ICONS, KIND_PREVIEW_THEME, KIND_MESSAGE };
	enum Part { PART_MAIN, PART_BROWSE, PART_RESET, PART_GOTO, PART_SPIN, PART_SLIDER, PART_SAMPLE, PART_COUNT = 8 };
	struct Row
	{
		Kind kind = KIND_SETTING;
		const Settings::Def* def = nullptr;
		const ActionDef* action = nullptr;
		std::wstring title, text, path;
		std::unique_ptr<CWnd> part[PART_COUNT];
		std::vector<std::wstring> choiceValues;
		std::unique_ptr<CFont> sampleFont;   // font settings: the selected font, for the sample text box under the list
		CRect card, rcTitle, rcText, rcError;
	};
	enum { ID_FIRST = 3000, ID_FILTER = 2900, ID_SHORTCUTS = 2901 };

	void Clear();
	void AddRow(Kind kind, const std::wstring& title, const std::wstring& text = std::wstring());
	void AddSetting(const Settings::Def& def, bool bShowPath);
	void AddAction(const ActionDef& action, bool bShowPath);
	void CreateControls(size_t index);
	void FillControl(Row& row);
	void UpdateSample(Row& row);
	int SampleHeight() const;
	void Finish();
	void Layout();
	void LayoutShortcuts();
	void FillShortcuts();
	void ShowShortcuts();
	void EnsureVisible(const Row& row);
	void ScrollTo(int y);
	void PaintRow(CDC& dc, Row& row);
	void DrawMarked(CDC& dc, const std::wstring& text, const CRect& rc, COLORREF color, CFont* pFont);
	void DrawFontPreview(CDC& dc, const CRect& rc);
	void DrawThemePreview(CDC& dc, const CRect& rc);
	void DrawIconPreview(CDC& dc, const CRect& rc);
	std::wstring Description(const Row& row) const;
	bool IsEnabled(const Row& row) const;
	Row* FromControl(UINT nID, int& part);
	void SetFromControl(Row& row, const std::wstring& value);
	int S(int n) const;
	int TextHeight(CDC& dc, const std::wstring& text, int width, CFont* pFont) const;

	virtual BOOL OnCommand(WPARAM wParam, LPARAM lParam) override;
	virtual BOOL OnNotify(WPARAM wParam, LPARAM lParam, LRESULT* pResult) override;
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC* pDC) { return TRUE; }
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg void OnVScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar);
	afx_msg void OnHScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar);
	afx_msg BOOL OnMouseWheel(UINT nFlags, short zDelta, CPoint pt);
	afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
	DECLARE_MESSAGE_MAP()

	CSettingsCenterDlg& m_Owner;
	std::vector<std::unique_ptr<Row>> m_Rows;
	std::wstring m_Category, m_Query;
	bool m_bFilling = false;
	bool m_bShortcuts = false;
	int m_nResults = 0;
	int m_nHeight = 0, m_nScroll = 0;
	CToolTipCtrl m_Tips;
	CListCtrl m_Shortcuts;
	CEdit m_Filter;
	struct Shortcut { CString command, category, key, note; };
	std::vector<Shortcut> m_ShortcutData;
};

class CSettingsCenterDlg : public CDialogEx
{
	friend class CSettingsPage;
public:
	enum { RESULT_RESET_LAYOUT = 500 };
	// category: name of a page (empty: the first); settingId: setting to show
	CSettingsCenterDlg(const std::wstring& category = std::wstring(), CWnd* pParent = nullptr, const std::string& settingId = std::string());

protected:
	virtual BOOL OnInitDialog() override;
	virtual BOOL PreTranslateMessage(MSG* pMsg) override;
	virtual void OnOK() override;
	virtual void OnCancel() override;
	virtual BOOL OnNotify(WPARAM wParam, LPARAM lParam, LRESULT* pResult) override;
	afx_msg void OnClose();
	afx_msg void OnDestroy();
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg void OnGetMinMaxInfo(MINMAXINFO* pInfo);
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC* pDC) { return TRUE; }
	afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
	afx_msg void OnMeasureItem(int nID, LPMEASUREITEMSTRUCT p);
	afx_msg void OnDrawItem(int nID, LPDRAWITEMSTRUCT p);
	afx_msg void OnNavChanged();
	afx_msg void OnSearchChanged();
	afx_msg void OnClearSearch();
	afx_msg void OnTimer(UINT_PTR nID);
	afx_msg void OnApply();
	afx_msg void OnRestoreDefaults();
	afx_msg void OnSysColorChange();
	afx_msg LRESULT OnApplicationThemeChanged(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnLanguageChanged(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnReleaseCheckChanged(WPARAM wParam, LPARAM lParam);
	DECLARE_MESSAGE_MAP()

	const std::wstring& Value(const std::string& id) const;
	void SetValue(const std::string& id, const std::wstring& value);
	const std::wstring& ErrorOf(const std::string& id) const;
	void Changed();
	void RunAction(CSettingsPage::Action action);
	void GoTo(const std::string& id);
	void SelectCategory(const std::wstring& category, const std::string& id = std::string());

	bool Apply(bool bQuiet);
	void ApplyToApplication(const std::vector<std::string>& ids);
	bool ValidateAll(Settings::Values& canonical);
	bool CheckSystem(const Settings::Def& def, const std::wstring& value, std::wstring& error) const;
	bool CanClose();
	void ResetValues(const std::wstring& category);
	void Import();
	void Export();
	void Layout();
	void ApplyTheme();
	void RestorePlacement();
	std::vector<Settings::Choice> ChoicesOf(const Settings::Def& def) const;
	CString ChangeList(const std::vector<std::string>& ids, const Settings::Values& from, const Settings::Values& to) const;
	int S(int n) const;

	std::wstring m_StartCategory;
	std::string m_StartSetting;     // shown and focused when the window opens (empty: none)
	Settings::Values m_Baseline;                 // applied values
	Settings::Values m_Pending;                  // edited values (may be invalid while typing)
	Settings::Values m_Defaults;
	std::map<std::string, std::wstring> m_Errors;
	std::wstring m_CurrentCategory;
	SettingsPalette m_Palette;
	CBrush m_brBack, m_brSide, m_brCard, m_brField;
	CFont m_Font, m_FontBold, m_FontTitle;
	CListBox m_Nav;
	CEdit m_Search;
	CButton m_ClearSearch, m_Restore, m_Ok, m_Cancel, m_Apply;
	CSettingsPage m_Page;
	CRect m_rcHeader, m_rcFooter, m_rcStatus;
	bool m_bReady = false;
};
