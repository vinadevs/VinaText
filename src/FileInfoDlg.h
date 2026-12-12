/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

#include "DialogBase.h"

// File Information: everything about the file of a tab (name, size, dates, attributes, owner,
// and for text files the encoding, line endings and counts), with checksums on request.

class CFileInfoDlg : public CDlgBase
{
public:
	CFileInfoDlg(CDocument* pDoc, CWnd* pParent = NULL);

#ifdef AFX_DESIGN_TIME
	enum { IDD = IDD_FILE_INFO };
#endif

	// the rows as "group / property / value" (for tests and Copy All)
	CString GetAllText() const;

protected:
	struct Row { int group; CString name, value; };
	enum Group { GENERAL, SIZE, DATES, ATTRIBUTES, CONTENT, CHECKSUMS, GROUP_COUNT };

	virtual BOOL OnInitDialog();
	virtual void DoDataExchange(CDataExchange* pDX);
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg void OnGetMinMaxInfo(MINMAXINFO* lpMMI);
	afx_msg void OnCopyAll();
	afx_msg void OnOpenFolder();
	afx_msg void OnWindowsProperties();
	afx_msg void OnChecksums();
	afx_msg void OnListKeyDown(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnListDblClk(NMHDR* pNMHDR, LRESULT* pResult);
	DECLARE_MESSAGE_MAP()

	void Collect();
	void CollectFile();
	void CollectContent();
	void Add(int group, LPCTSTR name, const CString& value);
	void FillList();
	void Layout();
	void CopySelected();

	CDocument* m_pDoc;
	CString m_strPath;
	std::vector<Row> m_Rows;
	CListCtrl m_List;
	CSize m_MinSize;
	BOOL m_bChecksums = FALSE;
};
