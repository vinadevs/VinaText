/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "Messages.h"
#include "Log.h"
#include "Resource.h"
#include "BookMarkPathDlg.h"
#include "AppUtil.h"
#include "SetBookmarkPathDlg.h"
#include "MainFrm.h"
#include "AppSettings.h"
#include "GuiUtils.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif //#ifdef _DEBUG

#pragma warning(suppress: 26455)
CBookMarkPathDlg::CBookMarkPathDlg(const CString& strBookmarkFile, CWnd* pParent)
	: CDlgBase(CBookMarkPathDlg::IDD, pParent)
	, m_strBookmarkFile(strBookmarkFile)
{
}

void CBookMarkPathDlg::DoDataExchange(CDataExchange* pDX)
{
	//Let the base class do its thing
	__super::DoDataExchange(pDX);
	DDX_Control(pDX, IDC_LIST_BOOKMARK_PATH, m_listPath);
}

BOOL CBookMarkPathDlg::OnInitDialog()
{
	CDlgBase::OnInitDialog();
	InitListBookmarkPath();
	UINT buttons[] = { ID_BOOKMARK_OPEN, ID_BOOKMARK_OPEN_CONTAINER, ID_BOOKMARK_REVEAL_IN_EXPLORER, ID_BOOKMARK_OPEN_CMD, ID_BOOKMARK_TO_EXPLORER,
		ID_BOOKMARK_COPY_PATH, ID_BOOKMARK_COPY_CLIPBOARD, ID_ADD_BOOKBARK_PATH, ID_REMOVE_BOOKBARK_PATH, ID_BOOKMARK_CLEAR_ALL };
	EnableResize({ { IDC_LIST_BOOKMARK_PATH, 0, 0, 100, 100 }, { IDCANCEL, 100, 100, 0, 0 } }, _T("PathBookmarks"));
	for (UINT id : buttons) GetDynamicLayout()->AddItem(GetDlgItem(id)->GetSafeHwnd(), CMFCDynamicLayout::MoveHorizontal(100), CMFCDynamicLayout::SizeNone());
	SetFillColumn(IDC_LIST_BOOKMARK_PATH, 0);
	UpdateData(FALSE);
	return TRUE;
}

void CBookMarkPathDlg::PostNcDestroy()
{
	/*Close & Delete a modeless Dialogs.
	A proper Way is : Override PostNcDestroy, OnOk() and OnCancel() for the Modeless Dialogs*/
	CDlgBase::PostNcDestroy();
	delete this;
	CMainFrame* pFrame = DYNAMIC_DOWNCAST(CMainFrame, AfxGetMainWnd());
	ASSERT(pFrame);
	if (!pFrame) return;
	pFrame->ReleaseBookMarkTableDialog();
}

void CBookMarkPathDlg::OnCancel()
{
	CDlgBase::DestroyWindow();
}

BOOL CBookMarkPathDlg::PreTranslateMessage(MSG * pMsg)
{
	switch (pMsg->message)
	{
		case WM_KEYDOWN:
		{
			switch (pMsg->wParam)
			{
				case 'C':
				{
					if ((GetKeyState(VK_CONTROL) & 0x8000))
					{
						OnBnClickedBookmarkCopyPath();
						return TRUE;
					}
					break;
				}
				case 'E':
				{
					if ((GetKeyState(VK_CONTROL) & 0x8000))
					{
						OnBnClickedBookmarkOpenContainer();
						return TRUE;
					}
					break;
				}
				case 'Q':
				{
					if ((GetKeyState(VK_CONTROL) & 0x8000) && (GetKeyState(VK_SHIFT) & 0x8000))
					{
						OnBnClickedBookmarkRevealInExplorer();
						return TRUE;
					}
					break;
				}
				case 'T':
				{
					if ((GetKeyState(VK_CONTROL) & 0x8000) && (GetKeyState(VK_MENU) & 0x8000))
					{
						OnBnClickedBookmarkOpenCmd();
						return TRUE;
					}
					break;
				}
				case VK_RETURN:
				{
					OnBnClickedBookmarkOpen();
					break;
				}
				case VK_DELETE:
				{
					OnBnClickedRemoveBookbarkPath();
					break;
				}
			}
		}
	}
	return CDlgBase::PreTranslateMessage(pMsg);
}

void CBookMarkPathDlg::InitListBookmarkPath(BOOL bIsAddBookMark)
{
	m_listPath.SetExtendedStyle(m_listPath.GetExtendedStyle() | LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);

	if (!PathFileExists(m_strBookmarkFile))
	{
		// Try to create the new file
		HANDLE hCreateFile = CreateFile(m_strBookmarkFile, // name of the file
			GENERIC_READ, // open for writing
			0,             // sharing mode, none in this case
			0,             // use default security descriptor
			CREATE_ALWAYS, // overwrite if exists
			FILE_ATTRIBUTE_NORMAL,
			0);
		if (!hCreateFile)
		{
			Log::Write(Log::Level::Error, Log::Component::Bookmarks, _T("Failed to create the file ") + m_strBookmarkFile);
		}
		else
		{
			DELETE_WIN32_HANDLE(hCreateFile)
			Log::Write(Log::Level::Info, Log::Component::Bookmarks, _T("Created the file ") + m_strBookmarkFile);
		}
	}
	CStringArray arrPath;
	CString strFileContent;
	PathUtils::OpenFile(m_strBookmarkFile, strFileContent);
	AppUtils::SplitCString(strFileContent, EDITOR_NEW_LINE, arrPath);
	int nCountPath = static_cast<int>(arrPath.GetCount());
	if (nCountPath == 0) nCountPath = 1;

	if (!bIsAddBookMark)
	{
		m_listPath.InsertColumn(0, Loc::F("bookmark.saved_paths", L"Saved Paths ({1})", nCountPath - 1), LVCFMT_LEFT, Scale(400));
		m_listPath.InsertColumn(1, Loc::T("common.description", L"Description"), LVCFMT_LEFT, Scale(120));
		m_listPath.InsertColumn(2, Loc::T("bookmark.status", L"Status"), LVCFMT_LEFT, Scale(80));
	}
	else
	{
		m_listPath.DeleteColumn(0);
		m_listPath.InsertColumn(0, Loc::F("bookmark.saved_paths", L"Saved Paths ({1})", nCountPath - 1), LVCFMT_LEFT, Scale(400));
	}

	m_listPath.DeleteAllItems();

	for (int i = 0; i < arrPath.GetSize(); ++i)
	{
		CString strStatusFile = Loc::T("bookmark.status_ok", L"OK");
		CString strPath = arrPath[i].Trim();
		if (strPath.IsEmpty()) continue;
		if (!PathFileExists(strPath))
		{
			strStatusFile = Loc::T("bookmark.not_existed", L"Not Existed");
		}
		int nItem = 0;
		nItem = m_listPath.InsertItem(0, strPath);
		if (PathUtils::IsDirectory(strPath))
		{
			m_listPath.SetItemText(nItem, 1, Loc::T("common.folder", L"Folder"));
		}
		else
		{
			m_listPath.SetItemText(nItem, 1, Loc::T("common.file", L"File"));
		}
		m_listPath.SetItemText(nItem, 2, strStatusFile);
	}
	m_listPath.SetItemState(0, LVIS_SELECTED, LVIS_SELECTED);
}

#pragma warning(suppress: 26433 26440)
BEGIN_MESSAGE_MAP(CBookMarkPathDlg, CDlgBase)
	ON_BN_CLICKED(ID_ADD_BOOKBARK_PATH, &CBookMarkPathDlg::OnBnClickedAddBookbarkPath)
	ON_BN_CLICKED(ID_REMOVE_BOOKBARK_PATH, &CBookMarkPathDlg::OnBnClickedRemoveBookbarkPath)
	ON_BN_CLICKED(ID_BOOKMARK_OPEN, &CBookMarkPathDlg::OnBnClickedBookmarkOpen)
	ON_BN_CLICKED(ID_BOOKMARK_TO_EXPLORER, &CBookMarkPathDlg::OnBnClickedBookmarkToExplorer)
	ON_BN_CLICKED(ID_BOOKMARK_REVEAL_IN_EXPLORER, &CBookMarkPathDlg::OnBnClickedBookmarkRevealInExplorer)
	ON_BN_CLICKED(ID_BOOKMARK_COPY_PATH, &CBookMarkPathDlg::OnBnClickedBookmarkCopyPath)
	ON_BN_CLICKED(ID_BOOKMARK_OPEN_CMD, &CBookMarkPathDlg::OnBnClickedBookmarkOpenCmd)
	ON_BN_CLICKED(ID_BOOKMARK_CLEAR_ALL, &CBookMarkPathDlg::OnBnClickedBookmarkClearAll)
	ON_BN_CLICKED(ID_BOOKMARK_OPEN_CONTAINER, &CBookMarkPathDlg::OnBnClickedBookmarkOpenContainer)
	ON_NOTIFY(NM_DBLCLK, IDC_LIST_BOOKMARK_PATH, &CBookMarkPathDlg::OnNMDblclkListBookmarkPath)
	ON_BN_CLICKED(ID_BOOKMARK_COPY_CLIPBOARD, &CBookMarkPathDlg::OnBnClickedBookmarkCopyClipboard)
END_MESSAGE_MAP()

void CBookMarkPathDlg::OnBnClickedAddBookbarkPath()
{
	CString strFolderPath = PathUtils::GetVinaTextAppDataPath();
	if (!PathFileExists(strFolderPath))
	{
		Msg::Show("Bookmark.DataFolder.NotFound", { { L"path", strFolderPath } });
		return;
	}
	CSetPathDlg dlg;
	dlg.m_strDlgCaption = Loc::T("bookmark.add_bookmark", L"Add Bookmark");
	dlg.m_sPath = _T("C:\\");
	if (dlg.DoModal() == IDOK)
	{
		CString strPathBookmarkSave = strFolderPath + _T("path-book-mark.dat");
		PathUtils::SaveFileAppendNoDuplicateLine(strPathBookmarkSave, dlg.m_sPath + EDITOR_NEW_LINE_LF);
		Log::Writef(Log::Level::Info, Log::Component::Bookmarks, _T("Added new bookmark path: %s"), dlg.m_sPath);
	}
	InitListBookmarkPath(TRUE);
	FitFillColumns();
	UpdateData(FALSE);
}

void CBookMarkPathDlg::OnBnClickedRemoveBookbarkPath()
{
	int selectedRow = m_listPath.GetSelectionMark();
	if (selectedRow != -1)
	{
		auto strSelectedPath = m_listPath.GetItemText(selectedRow, 0);
		CString strFileContent;
		PathUtils::OpenFile(m_strBookmarkFile, strFileContent);

		CStringArray arrPath;
		CString strNewFileContent;
		AppUtils::SplitCString(strFileContent, EDITOR_NEW_LINE, arrPath);
		for (int i = 0; i < arrPath.GetSize(); ++i)
		{
			CString strPath = arrPath[i].Trim();
			if (strPath.IsEmpty()) continue;
			if (strPath != strSelectedPath.Trim())
			{
				strNewFileContent += strPath + EDITOR_NEW_LINE;
			}
		}
		PathUtils::SaveFileTruncate(m_strBookmarkFile, strNewFileContent);

		m_listPath.DeleteItem(selectedRow);
	}
	else
	{
		Msg::Show("Bookmark.Select.Required");
	}
	UpdateData(FALSE);
}

void CBookMarkPathDlg::OnBnClickedBookmarkOpen()
{
	int selectedRow = m_listPath.GetSelectionMark();
	if (selectedRow != -1)
	{
		// Get sub item of selectedRow at the first column
		CString strSelectedPath = m_listPath.GetItemText(selectedRow, 0);
		if (!PathFileExists(strSelectedPath))
		{
			Msg::Show("File.Path.NotFound", { { L"path", strSelectedPath } });
			return;
		}
		if (PathUtils::IsDirectory(strSelectedPath))
		{
			CMainFrame* pFrame = DYNAMIC_DOWNCAST(CMainFrame, AfxGetMainWnd());
			ASSERT(pFrame);
			if (!pFrame) return;
			pFrame->RevealInExplorerWindow(strSelectedPath);
		}
		else
		{
			AppUtils::CreateDocumentFromFile(strSelectedPath);
		}
	}
	else
	{
		Msg::Show("Bookmark.Select.Required");
	}
}

void CBookMarkPathDlg::OnBnClickedBookmarkToExplorer()
{
	int selectedRow = m_listPath.GetSelectionMark();
	if (selectedRow != -1)
	{
		// Get sub item of selectedRow at the first column
		CString strSelectedPath = m_listPath.GetItemText(selectedRow, 0);
		if (PathFileExists(strSelectedPath))
		{
			if (PathUtils::IsDirectory(strSelectedPath))
			{
				CMainFrame* pFrame = DYNAMIC_DOWNCAST(CMainFrame, AfxGetMainWnd());
				ASSERT(pFrame);
				if (!pFrame) return;
				if (pFrame->GetFileExplorerCtrl().GetRootFolder().IsEmpty())
				{
					pFrame->GetFileExplorerCtrl().SetRootFolder(strSelectedPath);
				}
				else if (pFrame->GetFileExplorerCtrl().GetRootFolder() != strSelectedPath)
				{
					pFrame->GetFileExplorerCtrl().AddPath(strSelectedPath, false);
				}
			}
			else
			{
				AppUtils::CreateDocumentFromFile(strSelectedPath);
			}
		}
	}
	else
	{
		Msg::Show("Bookmark.Select.Required");
	}
}

void CBookMarkPathDlg::OnBnClickedBookmarkRevealInExplorer()
{
	int selectedRow = m_listPath.GetSelectionMark();
	if (selectedRow != -1)
	{
		// Get sub item of selectedRow at the first column
		CString strSelectedPath = m_listPath.GetItemText(selectedRow, 0);
		if (!PathFileExists(strSelectedPath))
		{
			Msg::Show("File.Path.NotFound", { { L"path", strSelectedPath } });
			return;
		}
		CMainFrame* pFrame = DYNAMIC_DOWNCAST(CMainFrame, AfxGetMainWnd());
		ASSERT(pFrame);
		if (!pFrame) return;
		pFrame->RevealInExplorerWindow(strSelectedPath);
	}
	else
	{
		Msg::Show("Bookmark.Select.Required");
	}
}

void CBookMarkPathDlg::OnBnClickedBookmarkCopyPath()
{
	int selectedRow = m_listPath.GetSelectionMark();
	if (selectedRow != -1)
	{
		// Get sub item of selectedRow at the first column
		CString strSelectedPath = m_listPath.GetItemText(selectedRow, 0);
		if (!PathFileExists(strSelectedPath))
		{
			Msg::Show("File.Path.NotFound", { { L"path", strSelectedPath } });
			return;
		}
		if (OpenClipboard())
		{
			GLOBALHANDLE hGlobal;
			TCHAR* pGlobal;
			EmptyClipboard();
			hGlobal = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT | GMEM_SHARE, (strSelectedPath.GetLength() + 1) * sizeof(TCHAR));
			pGlobal = (TCHAR*)GlobalLock(hGlobal);
			_tcscpy(pGlobal, (LPTSTR)(LPCTSTR)strSelectedPath);
			GlobalUnlock(hGlobal);
			SetClipboardData(CF_UNICODETEXT, hGlobal);
			CloseClipboard();
		}
	}
	else
	{
		Msg::Show("Bookmark.Select.Required");
	}
}

void CBookMarkPathDlg::OnBnClickedBookmarkOpenCmd()
{
	int selectedRow = m_listPath.GetSelectionMark();
	if (selectedRow != -1)
	{
		// Get sub item of selectedRow at the first column
		CString strSelectedPath = m_listPath.GetItemText(selectedRow, 0);
		if (!PathFileExists(strSelectedPath))
		{
			Msg::Show("File.Path.NotFound", { { L"path", strSelectedPath } });
			return;
		}
		if (PathUtils::IsDirectory(strSelectedPath))
		{
			SetCurrentDirectoryW(strSelectedPath);
		}
		else
		{
			CString strFolderParent = PathUtils::GetContainerPath(strSelectedPath);
			if (PathFileExists(strFolderParent))
			{
				SetCurrentDirectoryW(strFolderParent);
			}
		}
		OSUtils::CreateWin32Process(OSUtils::SystemProgramCommand(_T("cmd.exe")));
	}
	else
	{
		Msg::Show("Bookmark.Select.Required");
	}
}

void CBookMarkPathDlg::OnBnClickedBookmarkClearAll()
{
	if (m_listPath.GetItemCount() == 0) return;
	if (Msg::Show("Bookmark.RemoveAll.Confirm") != IDYES) return;
	m_listPath.DeleteAllItems();
	m_listPath.DeleteColumn(0);
	m_listPath.InsertColumn(0, Loc::F("bookmark.saved_paths", L"Saved Paths ({1})", 0), LVCFMT_LEFT, Scale(400));
	FitFillColumns();
	::DeleteFile(m_strBookmarkFile);
}

void CBookMarkPathDlg::OnBnClickedBookmarkOpenContainer()
{
	int selectedRow = m_listPath.GetSelectionMark();
	if (selectedRow != -1)
	{
		// Get sub item of selectedRow at the first column
		CString strSelectedPath = m_listPath.GetItemText(selectedRow, 0);
		if (!PathFileExists(strSelectedPath))
		{
			Msg::Show("File.Path.NotFound", { { L"path", strSelectedPath } });
			return;
		}
		CString strFolderParent = PathUtils::GetContainerPath(strSelectedPath);
		if (PathFileExists(strFolderParent))
		{
			PathUtils::OpenFileSystem(strFolderParent);
		}
	}
	else
	{
		Msg::Show("Bookmark.Select.Required");
	}
}

void CBookMarkPathDlg::OnNMDblclkListBookmarkPath(NMHDR *pNMHDR, LRESULT *pResult)
{
	LPNMITEMACTIVATE pNMItemActivate = reinterpret_cast<LPNMITEMACTIVATE>(pNMHDR);
	OnBnClickedBookmarkOpen();
	*pResult = 0;
}


void CBookMarkPathDlg::OnBnClickedBookmarkCopyClipboard()
{
	int selectedRow = m_listPath.GetSelectionMark();
	if (selectedRow != -1)
	{
		// Get sub item of selectedRow at the first column
		CString strSelectedPath = m_listPath.GetItemText(selectedRow, 0);
		if (!PathFileExists(strSelectedPath))
		{
			Msg::Show("File.Path.NotFound", { { L"path", strSelectedPath } });
			return;
		}
		GuiUtils::PushFileObjectToClipboard(strSelectedPath);
	}
	else
	{
		Msg::Show("Bookmark.Select.Required");
	}
}