/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

#include <memory>

class CTerminalCtrl;

/////////////////////////////////////////////////////////////////////////////
// CHostView view: a terminal tab
//
// On Windows 10 1809 and later the shell runs in a pseudoconsole and VinaText draws it (CTerminalCtrl). On older
// Windows the console window of the shell is embedded in the tab instead (the legacy way).

class CHostView : public CView
{
protected:
	CHostView(); // protected constructor used by dynamic creation
	DECLARE_DYNCREATE(CHostView)

public:
	// text sent to the shell as if typed; FALSE when the tab cannot take it (legacy embedded console)
	BOOL TypeText(const CString& strText);
	CTerminalCtrl* GetTerminal() const { return m_pTerminal.get(); }

	// Attributes
protected:
	// legacy: an embedded console window
	HANDLE CreateWin32ProcessWithHWND(const CString& strAppPathToHost, const CString& strAppArguments, BOOL bOpenFileMode, int nWaitTime, BOOL bSilentStartup, HostManager::HOST_METHOD HostMethod, const CString& strClassName);
	HANDLE CreateWin32ProcessJob();
	void TerminateHostProcess();
	HANDLE m_hProcess = NULL; // app process handle
	HANDLE m_hJob = NULL; // app job handle
	HWND m_hWWND = NULL; // window handle
	DWORD m_dwThreadId = 0;

	std::unique_ptr<CTerminalCtrl> m_pTerminal;

	// Overrides
public:
	virtual void OnInitialUpdate();
	virtual void OnDraw(CDC* pDC);

	int CheckThreadID(HWND hwnd);

	// Implementation
protected:
	virtual ~CHostView();
#ifdef _DEBUG
	virtual void AssertValid() const;
	virtual void Dump(CDumpContext& dc) const;
#endif
	BOOL StartTerminal(const CString& strAppPathToHost, const CString& strAppArguments, const CString& strWorkingDir);
	afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct);
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg BOOL OnEraseBkgnd(CDC* pDC);
	afx_msg void OnDisableUpdate(CCmdUI* pCmdUI);
	afx_msg void OnNothingToSave() {}
	afx_msg void OnUpdateNothingToSave(CCmdUI* pCmdUI) { pCmdUI->Enable(FALSE); }
	afx_msg void OnSetFocus(CWnd * pOldWnd);
	afx_msg void OnEditCopy();
	afx_msg void OnUpdateEditCopy(CCmdUI* pCmdUI);
	afx_msg void OnEditPaste();
	afx_msg void OnUpdateEditPaste(CCmdUI* pCmdUI);
	afx_msg void OnEditSelectAll();
	afx_msg void OnUpdateEditSelectAll(CCmdUI* pCmdUI);
	DECLARE_MESSAGE_MAP()
};
