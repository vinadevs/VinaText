/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// The dynamic form engine: controls made from field definitions (Prompt::Field). It knows no template and no document.
// Every form of Prompt Studio is one: the sections of a prompt, its details, a context item, and the properties in the
// template designer. A new field type is added here and in PromptField.cpp, nowhere else.

#include "PromptControls.h"
#include "../Core/PromptDocument.h"
#include <map>
#include <memory>

class CDynamicForm : public CWnd
{
public:
	struct Item
	{
		Prompt::Field field;     // fields inside a group are items of their own, after it
		Prompt::Json value;
		int indent = 0;
		bool open = true;        // of a group
	};
	// the items of the visible fields of a section; groups: which ones the user opened or closed, by prefix + id
	static void AddFields(std::vector<Item>& items, const Prompt::Section& section, const std::vector<Prompt::Field>& fields, const std::set<std::string>& visible,
		const std::map<std::string, bool>& groups, const std::string& prefix, int indent);
	std::function<void(const std::string& id, const Prompt::Json& value, bool typing)> onChange;
	std::function<void(const std::string& id, bool open)> onGroup;
	std::function<void(const std::string& id)> onFocus;

	BOOL Create(CWnd* pParent, UINT nID);
	// the controls of items that did not change stay (with focus and caret), whatever else comes or goes
	void Show(const CString& strTitle, const CString& strInfo, std::vector<Item>&& items, const CString& strKey);
	void SetErrors(const std::map<std::string, CString>& errors);
	bool FocusField(const std::string& id);
	void ShowControl(HWND hControl) { if (const Row* p = RowOf(hControl)) MakeVisible(*p); }   // scrolls to it
	bool InsertText(const CString& s);                       // into the edit box used last
	void ApplyTheme();
	void SetDocumentColors(bool bOn) { m_bDocument = bOn; }
	size_t FieldCount() const { return m_rows.size(); }
	CWnd* ControlOf(const std::string& id) const;            // the first control (tests)

	static bool UsesOwnWheel(HWND hWnd);
protected:
	struct Row
	{
		Item item;
		std::string definition;                              // to see whether it changed
		std::unique_ptr<CStatic> label;
		std::vector<std::unique_ptr<CWnd>> controls;
		std::unique_ptr<CPromptGrid> grid;
		CRect box;                                           // painted frame of an edit box or grid
		CRect help, error;
		CString helpText, errorText;
		int lines = 0;                                       // of a multiline box
	};
	std::vector<std::unique_ptr<Row>> m_rows;
	CString m_strTitle, m_strInfo, m_strKey;
public:
	void Forget() { m_strKey = _T("\x1"); } // the next Show makes every row again (another language)
protected:
	CRect m_rcTitle, m_rcInfo;
	DialogPalette m_palette;
	DialogTheme::BrushCache m_brushes;
	CFont m_font, m_fontBold, m_fontTitle, m_fontSmall, m_fontCode;
	CToolTipCtrl m_tips;
	bool m_bUpdating = false, m_bDocument = true;
	int m_nScroll = 0, m_nHeight = 0;
	UINT m_nNextId = 1000;
	HWND m_hLastEdit = nullptr;
	float m_k = 1.0f;

	int Px(int n) const { return static_cast<int>(n * m_k); }
	void CreateRow(Row& row);
	void SetValue(Row& row, const Prompt::Json& value);
	void Report(Row& row, bool typing);
	Prompt::Json ReadValue(const Row& row) const;
	Row* RowOf(HWND hControl);
	void Relayout();
	void ScrollTo(int y);
	void MakeVisible(const Row& row);
	void Browse(Row& row);
	afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct);
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC*) { return TRUE; }
	afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
	afx_msg void OnVScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar);
	afx_msg void OnHScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar);
	afx_msg BOOL OnMouseWheel(UINT nFlags, short zDelta, CPoint pt);
	afx_msg LRESULT OnRelayout(WPARAM, LPARAM);
	virtual BOOL OnCommand(WPARAM wParam, LPARAM lParam);
	virtual BOOL OnNotify(WPARAM wParam, LPARAM lParam, LRESULT* pResult);
	virtual BOOL PreTranslateMessage(MSG* pMsg);
	DECLARE_MESSAGE_MAP()
};
