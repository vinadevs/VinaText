/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once
#include "DialogBase.h"
#include "UserExtension.h"

// Tools > Extensions > Manage Extensions...: the list of the user's extensions (add, duplicate, remove, reorder)
// and the details of the selected one: name, command (with a program browser and the variables to insert),
// working folder, console and save options, and the command as it would run now. Save writes the extensions
// and rebuilds the Extensions menu; Cancel keeps them as they were.
class CUserExtensionsDlg : public CDlgBase
{
public:
	CUserExtensionsDlg(CUserExtension& store, CWnd* pParent = nullptr);
	enum { IDD = IDD_USER_EXTENSIONS };

protected:
	virtual BOOL OnInitDialog();
	virtual void DoDataExchange(CDataExchange* pDX);
	virtual void OnOK();
	virtual BOOL PreTranslateMessage(MSG* pMsg);

	afx_msg void OnAdd();
	afx_msg void OnDuplicate();
	afx_msg void OnRemove();
	afx_msg void OnMoveUp();
	afx_msg void OnMoveDown();
	afx_msg void OnBrowseProgram();
	afx_msg void OnInsertVariable();
	afx_msg void OnTestRun();
	afx_msg void OnListItemChanged(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnListEmptyMarkup(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnFieldChanged();
	afx_msg void OnFieldFocus(UINT id);
	afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
	DECLARE_MESSAGE_MAP()

private:
	void FillList();
	void Select(int index);
	void ShowCurrent();       // the fields of the selected extension
	void UpdatePreview();
	void UpdateButtons();
	void Move(int delta);
	UserExtensions::Extension* Current();

	CUserExtension& m_Store;
	std::vector<UserExtensions::Extension> m_Items; // the working copy (Save keeps it)
	int m_nCurrent = -1;
	bool m_bLoading = false;
	bool m_bPreviewHint = false; // "Runs as" shows a hint, not a command
	UINT m_nVariableTarget;   // the edit box the variables go into (the last one with the focus)
	CListCtrl m_List;
	CBrowseEdit m_Folder;
};
