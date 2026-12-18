/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

#include "STLHelper.h"
#include "AppSettings.h"

class CMainFrame;
class CVinaTextApp;
class CEditorDoc;
class CEditorCtrl;

//////////////////////////////////
// basic color

namespace BasicColors
{
	const COLORREF black = RGB(0, 0, 0);
	const COLORREF white = RGB(255, 255, 255);
	const COLORREF light_white = RGB(200, 200, 200);
	const COLORREF gray = RGB(128, 128, 128);
	const COLORREF green = RGB(0, 255, 0);
	const COLORREF light_green = RGB(47, 79, 79);
	const COLORREF red = RGB(255, 0, 0);
	const COLORREF orange = RGB(255, 69, 0);
	const COLORREF light_orange = RGB(253, 151, 31);
	const COLORREF blue = RGB(0, 0, 255);
	const COLORREF yellow = RGB(235, 245, 0);
}

//////////////////////////////////
// general utils

namespace AppUtils
{
	// the clipboard, waiting while another program (clipboard history, a clipboard manager, Remote Desktop) has it
	// open: OpenClipboardPatiently leaves it open on success (close it), WaitForClipboard only checks it can be opened
	bool OpenClipboardPatiently(HWND hOwner, DWORD dwTimeoutMs = 500);
	bool WaitForClipboard(HWND hOwner, DWORD dwTimeoutMs = 500);
	COLORREF RGBCStringToColor(const CString& strRGBColor);
	CString IntToCString(int n);
	int CStringToInt(const CString& str);
	std::string  CStringToStd(const CString& str);
	CString      StdToCString(const std::string& str);
	std::wstring CStringToWStd(const CString& str);
	CString DecimalToRomanNumerals(int nDecimalNumber);
	CStringW UTF8_TO_UTF16(const CStringA & utf8);
	CStringA UTF16_TO_UTF8(const CStringW & utf16);
	CString		 WStdToCString(const std::wstring& stdSt);
	CString GetSubCStringBetweenTwoDelimiter(const CString & strTarget, const CString & strDelimitersStart, const CString & strDelimitersStop);
	void SplitCString(const CString& strFields, const CString& strDelimiters, CStringArray& arFields, BOOL bForceTrim = FALSE);
	void SplitCString(const CString& strFields, const CString& strDelimiters, std::list<CString>& arFields, BOOL bForceTrim = FALSE);
	void SetCurrentCodePage(unsigned int uiCodePage);
	unsigned int GetCurrentCodePage();
	CString ArrayCharToCString(const char * szText);
	CVinaTextApp* GetVinaTextApp();
	CMainFrame * GetMainFrame();
	CFrameWnd* GetActiveFrame();
	CDocument* GetMDIActiveDocument();
	CView* GetMDIActiveView();
	BOOL SetActiveDocument(CDocument* pDoc);
	void CloseAllPreviewDocument(PREVIEW_TYPE type);
	void CloseAllDocument();
	CDocument* GetNextPreviewDocument(PREVIEW_TYPE type);
	CDocument* GetExistedDocument(CString strFile);
	CDocument* GetDocumentFromTitle(const CString & strTitle);
	CDocument* CreateDocumentFromFile(const CString & strFile);
	CDocument* CreateNewPreviewDocument(const CString & strFile);
	void CloseMDIDocument(CDocument * pDocTarget);
	void CloseDocumentByFilePath(CString strFile);
	void CloseDeletedDocument(CView * pCloseView, const CString& strFileDeleted);
	void CloseAllDocumentUnmodified();
	void CloseAllDocumentLeft(CView * pActiveView);
	void CloseAllDocumentRight(CView * pActiveView);
	void CloseAllDocumentButThis(CView * pActiveView);
	BOOL CanCloseAllDocumentLeft(CView * pActiveView);
	BOOL CanCloseAllDocumentRight(CView * pActiveView);
	BOOL SaveAllModifiedDocuments(BOOL bIsClosingApp = FALSE); // TRUE when no document is left modified
	int GetModifiedDocumentCount();
	std::vector<CDocument*> GetAllDocuments();
	std::vector<CDocument*> GetAllDocumentTypes(DOCUMENT_TYPE type);
	void SyncActionAllEditorDocuments(std::function<void(CEditorDoc* pDoc)> pFunctor, CEditorDoc* pExcludeDoc = NULL);
	int GetDocumentTypeCount(DOCUMENT_TYPE type);
	void CheckLastOpenDocument();
	void UpdateModifiedDocumentTitle(CDocument * pDoc, BOOL bAddMarker = TRUE);
	void ReplaceAllInWStdString(std::wstring & str, const std::wstring & from, const std::wstring & to);
	BOOL IsXMLWhitespace(int ch);
	BOOL IsLanguageSupportLexer(VINATEXT_SUPPORTED_LANGUAGE language);
	std::vector<CString> SplitterCString(const CString& str, const std::string& delimiter);
	int ReplaceFirstOf(CString & str, const CString& pszOld, const CString& pszNew);
	int FindFirstCharacterNotOf(const CString& str, const CString& strDelim);
	BOOL IsCStringAllDigits(const CString & str);
	BOOL IsUrlHyperLink(const CString& strString);
	BOOL IsUrlHyperLink(TCHAR * text, int textLen, int start, int * segmentLen);
	CString RemoveJunkFromCString(const CString& strString);
	void CreateNewEditorWithText(const CString & strTitle, const CString & strText);
	CString GetFileTypeByExtension(const CString& strFileExt);
	CString GetFileFormatDescription(const CString& strFileExt);
	void UpdateSettingsForVinatext(BOOL bKeepIndentation = FALSE);
	void UpdatePanesForSettings();
}

//////////////////////////////////
// GLOBAL API 
// Logging: Log.h (Log::Write). Messages shown to the user: Messages.h (Msg::Show / Msg::Notify).

// Docking Window and Frames update
inline void UPDATE_MAIN_FRAME(UINT uiTarget, UINT uiHint, CDocument* pDoc = NULL)
{
	AfxGetMainWnd()->SendMessage(UMW_MAIN_FRAME_UPDATE, MAKEWPARAM(uiTarget, uiHint), (LPARAM)pDoc);
}

// View Update
inline void UPDATE_ALL_VIEWS(UINT uiTarget, UINT uiHint, CDocument* pDoc = NULL)
{
	if (pDoc == NULL) return;
	pDoc->UpdateAllViews(NULL, MAKEWPARAM(uiTarget, uiHint));
}

// helper message box
// helper CString format
CString AfxCStringFormat(const TCHAR * Fmt, ...);