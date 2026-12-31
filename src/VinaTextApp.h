/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

#ifndef __AFXWIN_H__
#error "include 'stdafx.h' before including this file for PCH"
#endif

#include "resource.h"
#include "MultiDocTemplateEx.h"
#include "HostManager.h"

#include <memory>

class CUserCustomizeData;

class CVinaTextApp : public CWinAppEx
{
public:
	CVinaTextApp();

public:
	// Overrides
	virtual BOOL InitInstance();
	virtual int ExitInstance();
	virtual BOOL SaveAllModified();
	// every AfxMessageBox (also the prompts of MFC itself) goes through the message service
	virtual int DoMessageBox(LPCTSTR lpszPrompt, UINT nType, UINT nIDPrompt);

	CDocument* OnOpenDocument(LPCTSTR lpszPathName);
	// the first file of the command line, the shell and the recent file list: same rules as OnOpenDocument (folders, images...)
	virtual CDocument* OpenDocumentFile(LPCTSTR lpszFileName) override;
	virtual CDocument* OpenDocumentFile(LPCTSTR lpszFileName, BOOL bAddToMRU) override;
	void ActivateMainWindow();
	void ShowFolderInExplorerPane(const CString& strFolder);
	CDocument* CreateNewHostDocument(const CString& strAppName,
	const CString & strAppPathToHost, const CString & strAppArguments,
		BOOL bRemoveTitleBarWindow = FALSE, BOOL bSilentStartup = FALSE,
		UINT nAppIconID = -1, HostManager::HOST_METHOD HostType = HostManager::HOST_METHOD::USE_ENUMWINDOWS,
		int nWaitTime = 500, const CString& strClassAppName = NULL, BOOL bOpenFileMode = FALSE);

	BOOL SaveRecentFilesData();
	BOOL LoadRecentFilesData();

	afx_msg void OnFileOpen();
	afx_msg void OnFileNewEditor();
	afx_msg void OnHelpAppAbout();
	afx_msg void OnAddFolderToWorkSpace();
	afx_msg void OnOpenRecentClosedFile();
	afx_msg void OnOpenAllRecentClosedFile();
	afx_msg void OnClearRecentClosedFile();
	afx_msg void OnUpdateOpenRecentClosedFile(CCmdUI * pCmdUI);

	afx_msg void OnHelpReportIssue();
	afx_msg void OnHelpReleaseNotes();
	afx_msg void OnHelpReportCrash();
	afx_msg void OnHelpCheckForUpdates();
	afx_msg void OnUpdateHelpCheckForUpdates(CCmdUI* pCmdUI);

	// prompt studio
	afx_msg void OnPromptCommand(UINT nID);
	afx_msg void OnUpdatePromptCommand(CCmdUI* pCmdUI);

	// encoding...

	HINSTANCE  m_hDllEdtior = NULL;
	HINSTANCE  m_hDllLexer = NULL;
	HINSTANCE  m_hDllRichEdit = NULL;
	HostManager::STHostAppInfo m_STHostAppInfo;
	CAtlMap<CString, CString, CStringElementTraits<CString>> m_FileDescriptionData;

	// document templates
	CMultiDocTemplateEx* m_pEditorDocTemplate = NULL;
	CMultiDocTemplateEx* m_pImageDocTemplate = NULL;
	CMultiDocTemplateEx* m_pPdfDocTemplate = NULL;
	CMultiDocTemplateEx* m_pOfficeDocTemplate = NULL;
	CMultiDocTemplateEx* m_pArchiveDocTemplate = NULL;
	CMultiDocTemplateEx* m_pPromptDocTemplate = NULL;
	CMultiDocTemplateEx* m_pMediaDocTemplate = NULL;
	CMultiDocTemplateEx* m_pHostDocTemplate = NULL;
	CMultiDocTemplateEx* m_pMarkdownDocTemplate = NULL;
	CMultiDocTemplateEx* m_pTextCompareDocTemplate = NULL;

	// Customize User Data
	std::unique_ptr<CUserCustomizeData> m_userCustomizeData;

	DECLARE_MESSAGE_MAP()
protected:
	BOOL RegisterDocTemplates();
};

extern CVinaTextApp theApp;
