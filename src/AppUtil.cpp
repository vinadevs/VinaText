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
#include "AppUtil.h"
#include "DialogTheme.h"
#include "PathUtil.h"
#include "OSUtil.h"
#include "VinaTextApp.h"
#include "MainFrm.h"
#include "EditorDoc.h"
#include "EditorView.h"
#include "MinimapWnd.h"
#include "ImageDoc.h"
#include "PdfDoc.h"
#include "MediaDoc.h"
#include "HostDoc.h"
#include "FileUtil.h"
#include "AppSettings.h"
#include "TemporarySettings.h"
#include "StringHelper.h"        
#include <imm.h>
#include "TerminalCtrl.h"
#include "afxtaskdialog.h"
#include "MarkdownPreview.h"
#include "TextCompare.h"
#include "ArchiveDoc.h"
#include "PromptStudio/UI/PromptStudioDoc.h"

#pragma warning(disable:4996)

///////////////// EDITOR HELPERS //////////////////////////

static unsigned int g_uiCodePage = CP_THREAD_ACP;	

bool AppUtils::OpenClipboardPatiently(HWND hOwner, DWORD dwTimeoutMs)
{
	const ULONGLONG start = ::GetTickCount64();
	for (;;)
	{
		if (::OpenClipboard(hOwner)) return true;
		if (::GetTickCount64() - start >= dwTimeoutMs) return false;
		::Sleep(10);
	}
}

bool AppUtils::WaitForClipboard(HWND hOwner, DWORD dwTimeoutMs)
{
	if (!OpenClipboardPatiently(hOwner, dwTimeoutMs)) return false;
	::CloseClipboard();
	return true;
}

COLORREF AppUtils::RGBCStringToColor(const CString& strRGBColor)
{
	COLORREF color = RGB(255,255,255);
	int nPosBracketBegin = strRGBColor.Find(_T("("));
	int nPosBracketEnd = strRGBColor.ReverseFind(_T(')'));
	if (nPosBracketBegin != -1 && nPosBracketEnd != -1)
	{
		CString strRGBValue = strRGBColor.Mid(nPosBracketBegin + 1, nPosBracketEnd - nPosBracketBegin - 1);
		CStringArray listRGB;
		SplitCString(strRGBValue, _T(", "), listRGB);
		if (listRGB.GetSize() == 3)
		{
			int nRed = CStringToInt(listRGB[0].Trim());
			int nGreen = CStringToInt(listRGB[1].Trim());
			int nBlue = CStringToInt(listRGB[2].Trim());
			return COLORREF(RGB(nRed, nGreen, nBlue));
		}
	}
	return color;
}

CString AppUtils::IntToCString(int n)
{
	CString str;
	str.Format(_T("%d"), n);
	return(str);
}

int AppUtils::CStringToInt(const CString& str)
{
	return _ttoi(str);
}

std::string AppUtils::CStringToStd(const CString& str)
{
	CT2CA pszConvertedAnsiString(str);
	std::string strStd(pszConvertedAnsiString);
	return strStd;
}

CString AppUtils::StdToCString(const std::string& str)
{
	CString cs(str.c_str());
	return cs;
}

std::wstring AppUtils::CStringToWStd(const CString& str)
{
	std::wstring wcs(str);
	return wcs;
}

CString AppUtils::DecimalToRomanNumerals(int nDecimalNumber)
{
	std::string strRomanNumer;
	int num[] = { 1,4,5,9,10,40,50,90,100,400,500,900,1000 };
	std::string symbolRoman[] = { "I","IV","V","IX","X","XL","L","XC","C","CD","D","CM","M" };
	int i = 12;
	while (nDecimalNumber > 0)
	{
		int div = nDecimalNumber / num[i];
		nDecimalNumber = nDecimalNumber % num[i];
		while (div--)
		{
			strRomanNumer += symbolRoman[i];
		}
		i--;
	}
	return StdToCString(strRomanNumer);
}

CStringA AppUtils::UTF16_TO_UTF8(const CStringW& utf16)
{
	if (utf16.IsEmpty()) return "";
	CStringA utf8;
	int cc = 0;

	if ((cc = WideCharToMultiByte(CP_UTF8, 0, utf16, -1, NULL, 0, 0, 0) - 1) > 0)
	{
		char * buf = utf8.GetBuffer(cc);
		if (buf) WideCharToMultiByte(CP_UTF8, 0, utf16, -1, buf, cc, 0, 0);
		utf8.ReleaseBuffer();
	}
	return utf8;
}

CStringW AppUtils::UTF8_TO_UTF16(const CStringA& utf8)
{
	if (utf8.IsEmpty()) return L"";
	CStringW utf16;
	int cc = 0;

	if ((cc = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, NULL, 0) - 1) > 0)
	{
		wchar_t *buf = utf16.GetBuffer(cc);
		if (buf) MultiByteToWideChar(CP_UTF8, 0, utf8, -1, buf, cc);
		utf16.ReleaseBuffer();
	}
	return utf16;
}

int AppUtils::FindFirstCharacterNotOf(const CString& str, const CString& strDelim)
{
	if (str.IsEmpty()) return -1;
	const std::wstring delims = CStringToWStd(strDelim);
	std::wstring::size_type pos = CStringToWStd(str).find_first_not_of(delims);
	return int(pos);
}

;

CString	AppUtils::WStdToCString(const std::wstring& str)
{
	CString cs(str.c_str());
	return cs;
}

CString AppUtils::GetSubCStringBetweenTwoDelimiter(const CString & strTarget, const CString & strDelimitersStart, const CString & strDelimitersStop)
{
	int nStartPos = strTarget.Find(strDelimitersStart);
	int nStopPos = strTarget.Find(strDelimitersStop);
	return strTarget.Mid(nStartPos + 1, nStopPos - nStartPos - 1);
}

// https://www.codeproject.com/Tips/676464/How-to-Parse-Empty-Tokens-using-CString-Tokenize
void AppUtils::SplitCString(const CString & strFields, const CString & strDelimiters, CStringArray & arFields, BOOL bForceTrim)
{
	arFields.RemoveAll();
	if (!strFields.IsEmpty() && !strDelimiters.IsEmpty())
	{
		int nPosition = 0, nTotalFields = 0;
		do
		{
			int nOldPosition = nPosition;
			CString strField = strFields.Tokenize(strDelimiters, nPosition);
			if (nPosition != -1)
			{
				nTotalFields += (nPosition - nOldPosition - strField.GetLength());
			}
			else
			{
				nTotalFields += (strFields.GetLength() + 1 - nOldPosition);
			}
			if (bForceTrim)
			{
				if (!strField.Trim().IsEmpty())
					arFields.SetAtGrow(nTotalFields - 1, strField);
			}
			else 
				arFields.SetAtGrow(nTotalFields - 1, strField);
		} while (nPosition != -1 && nPosition <= strFields.GetLength());
	}
}

void AppUtils::SplitCString(const CString& strFields, const CString& strDelimiters, std::list<CString>& arFields, BOOL bForceTrim)
{
	arFields.clear();
	if (!strFields.IsEmpty() && !strDelimiters.IsEmpty())
	{
		int nPosition = 0, nTotalFields = 0;
		do
		{
			int nOldPosition = nPosition;
			CString strField = strFields.Tokenize(strDelimiters, nPosition);
			if (nPosition != -1)
			{
				nTotalFields += (nPosition - nOldPosition - strField.GetLength());
			}
			else
			{
				nTotalFields += (strFields.GetLength() + 1 - nOldPosition);
			}
			if (bForceTrim)
			{
				if (!strField.Trim().IsEmpty())
					arFields.push_back(strField);
			}
			else
				arFields.push_back(strField);
		} while (nPosition != -1 && nPosition <= strFields.GetLength());
	}
}


void AppUtils::SetCurrentCodePage(unsigned int uiCodePage)
{
	g_uiCodePage = uiCodePage;
}

unsigned int AppUtils::GetCurrentCodePage()
{
	return g_uiCodePage;
}

CString AppUtils::ArrayCharToCString(const char* szText)
{
	return CString(CA2CTEX<_MAX_PATH>(szText, g_uiCodePage));
}

CVinaTextApp * AppUtils::GetVinaTextApp()
{
	CVinaTextApp* pApp = ((CVinaTextApp*)AfxGetApp());
#pragma warning(suppress: 26496)
	AFXASSUME(pApp != NULL);
	return pApp;
}

CMainFrame* AppUtils::GetMainFrame()
{
	CMainFrame* pFrame = DYNAMIC_DOWNCAST(CMainFrame, AfxGetMainWnd());
	ASSERT(pFrame);
	if (!pFrame) return NULL;
	return pFrame;
}

std::vector<CString> AppUtils::SplitterCString(const CString & str, const std::string & delimiter)
{
	std::vector<CString> strings;
	std::string::size_type pos = 0;
	std::string::size_type prev = 0;
	std::string strTemp = CStringToStd(str);
	while ((pos = strTemp.find(delimiter, prev)) != std::string::npos)
	{
		if (!strTemp.substr(prev, pos - prev).empty())
		{
			strings.push_back(StdToCString(strTemp.substr(prev, pos - prev)));
		}
		prev = pos + 1;
	}
	if (!strTemp.substr(prev).empty())
	{
		strings.push_back(StdToCString(strTemp.substr(prev)));
	}
	return strings;
}

int AppUtils::ReplaceFirstOf(CString& str, const CString& pszOld, const CString& pszNew)
{
	int found = str.Find(pszOld);
	if (found >= 0)
	{
		str.Delete(found, 1);
		str.Insert(found, pszNew);
	}
	return found;
}

#if 0
void AppUtils::RemoveSpecialCharacters(CString & strWord)
{
	std::wstring str = CStringToWStd(strWord);
	str.erase(std::remove_if(str.begin(),
		str.end(), [](char c)
	{
		return !(isalpha((unsigned char)c) || '_' == c);
	}), str.end());
	strWord = WStdToCString(str);
}
#endif

BOOL AppUtils::IsCStringAllDigits(const CString &str)
{
	for (auto const& i : CStringToWStd(str))
	{
		if (i < 48 || i > 57) return FALSE;
	}
	return TRUE;
}

BOOL AppUtils::IsUrlHyperLink(const CString & strString)
{
	BOOL bRet = FALSE;
	HRESULT hr;
	hr = IsValidURL(NULL, strString, 0);
	switch (hr)
	{
		case S_OK:
			bRet = TRUE;
			break;
		case S_FALSE:
			bRet = FALSE;
			break;
		case E_INVALIDARG:
			bRet = FALSE;
			break;
		default:
			break;
	}
	return bRet;
}

BOOL AppUtils::IsUrlHyperLink(TCHAR * text, int textLen, int start, int* segmentLen)
{
	int dist = 0, schemeLen = 0;
	if (StringHelper::scanToUrlStart(text, textLen, start, &dist, &schemeLen))
	{
		if (dist)
		{
			*segmentLen = dist;
			return false;
		}
		int len = 0;
		StringHelper::scanToUrlEnd(text, textLen, start + schemeLen, &len);
		if (len)
		{
			len += schemeLen;
			URL_COMPONENTS url;
			memset(&url, 0, sizeof(url));
			url.dwStructSize = sizeof(url);
			bool r = InternetCrackUrl(&text[start], len, 0, &url) && StringHelper::isUrlSchemeSupported(url.nScheme);
			if (r)
			{
				while (StringHelper::removeUnwantedTrailingCharFromUrl(&text[start], &len));
				*segmentLen = len;
				return true;
			}
		}
		len = 1;
		int lMax = textLen - start;
		while (StringHelper::isUrlSchemeStartChar(text[start + len]) && (len < lMax)) len++;
		*segmentLen = len;
		return false;
	}
	*segmentLen = dist;
	return false;
}

CString AppUtils::RemoveJunkFromCString(const CString & strString)
{
	std::wregex reg(L"[^^(\n)\x20-\x7E]");
	auto wstringret = std::regex_replace(AppUtils::CStringToWStd(strString), reg, L"");
	CString str = AppUtils::WStdToCString(wstringret);
	return str;
}

void AppUtils::CreateNewEditorWithText(const CString & strTitle, const CString & strText)
{
	GetVinaTextApp()->OnFileNewEditor();
	auto pEditorDoc = dynamic_cast<CEditorDoc*>(GetMDIActiveDocument());
	if (pEditorDoc)
	{
		pEditorDoc->SetTitle(strTitle);
		if (!strText.IsEmpty())
		{
			auto pEditor = pEditorDoc->GetEditorCtrl();
			if (pEditor)
			{
				pEditor->SetTextToEditor(strText);
				pEditor->DoCommand(SCI_CONVERTEOLS, SC_EOL_CRLF, 0);
			}
		}
	}
}

CString AppUtils::GetFileTypeByExtension(const CString & strFileExt)
{
	if (strFileExt.CompareNoCase(_T("pyc")) == 0)
	{
		return _T("Bytecode");
	}
	else if (strFileExt.CompareNoCase(_T("reg")) == 0)
	{
		return _T("Registry");
	}
	else if (strFileExt.CompareNoCase(_T("xlsx")) == 0 || strFileExt.CompareNoCase(_T("xls")) == 0 || strFileExt.CompareNoCase(_T("csv")) == 0)
	{
		return _T("Excel");
	}
	else if (strFileExt.CompareNoCase(_T("rc")) == 0)
	{
		return Loc::T("app.resource", L"Resource");
	}
	else if (strFileExt.CompareNoCase(_T("sln")) == 0)
	{
		return _T("VSSolution");
	}
	else if (strFileExt.CompareNoCase(_T("jpl")) == 0)
	{
		return _T("Macro");
	}
	else if (strFileExt.CompareNoCase(_T("mk")) == 0)
	{
		return _T("MakeFile");
	}
	else if (strFileExt.CompareNoCase(_T("class")) == 0)
	{
		return _T("JavaClass");
	}
	else if (strFileExt.CompareNoCase(_T("tfrecords")) == 0)
	{
		return _T("TensorFlow");
	}
	else if (strFileExt.CompareNoCase(_T("npy")) == 0)
	{
		return _T("Numpy");
	}
	else if (strFileExt.CompareNoCase(_T("petastorm")) == 0)
	{
		return _T("Petastorm");
	}
	else if (strFileExt.CompareNoCase(_T("dat")) == 0)
	{
		return Loc::T("app.raw_data", L"Raw Data");
	}
	else if (strFileExt.CompareNoCase(_T("pb")) == 0)
	{
		return _T("Protobufer");
	}
	else if (strFileExt.CompareNoCase(_T("pkl")) == 0)
	{
		return _T("Pickle");
	}
	else if (strFileExt.CompareNoCase(_T("pem")) == 0 || strFileExt.CompareNoCase(_T("crt")) == 0)
	{
		return Loc::T("app.certificate", L"Certificate");
	}
	else if (strFileExt.CompareNoCase(_T("hdf")) == 0 || strFileExt.CompareNoCase(_T("hdf5")) == 0)
	{
		return _T("HDF Data");
	}
	else if (strFileExt.CompareNoCase(_T("png")) == 0 || strFileExt.CompareNoCase(_T("jpg")) == 0
		|| strFileExt.CompareNoCase(_T("bmp")) == 0 || strFileExt.CompareNoCase(_T("gif")) == 0
		|| strFileExt.CompareNoCase(_T("ico")) == 0 || strFileExt.CompareNoCase(_T("jpeg")) == 0)
	{
		return Loc::T("app.image", L"Image");
	}
	else if (strFileExt.CompareNoCase(_T("cfg")) == 0 || strFileExt.CompareNoCase(_T("conf")) == 0)
	{
		return Loc::T("app.config", L"Config");
	}
	else if (strFileExt.CompareNoCase(_T("key")) == 0)
	{
		return Loc::T("app.security_key", L"Security Key");
	}
	else if (strFileExt.CompareNoCase(_T("yml")) == 0 || strFileExt.CompareNoCase(_T("lock")) == 0)
	{
		return _T("Yaml");
	}
	else if (strFileExt.CompareNoCase(_T("sh")) == 0)
	{
		return Loc::T("app.unix_shell", L"Unix Shell");
	}
	else if (strFileExt.CompareNoCase(_T("txt")) == 0 || strFileExt.IsEmpty())
	{
		return _T("TEXT");
	}
	else
	{
		int nPos = AppUtils::FindFirstCharacterNotOf(strFileExt, _T(" \t"));
		std::wstring strSTD = CStringToWStd(strFileExt);
		boost::to_lower(strSTD);
		std::wstring strFirstChar(1, strSTD[nPos]);
		boost::to_upper(strFirstChar);
		std::wstring strSentenceCase = strSTD.replace(nPos, 1, strFirstChar);
		return WStdToCString(strSTD);
	}
}

CString AppUtils::GetFileFormatDescription(const CString & strFileExt)
{
	CString strFileDescription = Loc::T("app.normal_file", L"Normal File");
	if (AppUtils::GetVinaTextApp()->m_FileDescriptionData.IsEmpty())
	{
		CString strFilePath = PathUtils::GetVinaTextPackagePath() + _T("data-packages\\file-format-description.dat");
		if (PathFileExists(strFilePath))
		{
			CString strFileContent;
			PathUtils::OpenFile(strFilePath, strFileContent);
			CStringArray arrLines;
			AppUtils::SplitCString(strFileContent, EDITOR_NEW_LINE, arrLines);
			for (int i = 0; i < arrLines.GetSize(); ++i)
			{
				CString strLine = arrLines[i].Trim();
				if (strLine.IsEmpty()) continue;
				int DelimiterPos = strLine.Find(_T("|"));
				CString ext = strLine.Mid(0, DelimiterPos).Trim();
				CString desc = strLine.Mid(DelimiterPos + 1).Trim();
				AppUtils::GetVinaTextApp()->m_FileDescriptionData[ext.MakeLower()] = desc;
				if (ext.CompareNoCase(_T(".") + strFileExt) == 0)
				{
					strFileDescription = desc;
				}
			}
		}
	}
	else
	{
		CString strFindWhat = _T(".") + strFileExt;
		auto iter = AppUtils::GetVinaTextApp()->m_FileDescriptionData.Lookup(strFindWhat);
		if (iter)
		{
			strFileDescription = iter->m_value;
		}
	}
	return strFileDescription;
}

CFrameWnd* AppUtils::GetActiveFrame()
{
	CWnd* pWndMain = AfxGetMainWnd();
	ASSERT(pWndMain);
	if (!pWndMain) return NULL;
	ASSERT(pWndMain->IsKindOf(RUNTIME_CLASS(CMDIFrameWnd))); // Not an MDI app.
	CFrameWnd* pFrame = ((CMDIFrameWnd*)pWndMain)->MDIGetActive();
	return pFrame;
}

CDocument* AppUtils::GetMDIActiveDocument()
{
	CDocument* pDoc = NULL;
	CWnd* pWndMain = AfxGetMainWnd();
	if (!pWndMain) return pDoc;
	ASSERT(pWndMain->IsKindOf(RUNTIME_CLASS(CMDIFrameWnd))); // Not an MDI app.

	CFrameWnd* pFrame = ((CMDIFrameWnd*)pWndMain)->MDIGetActive();
	if (NULL != pFrame)
	{
		pDoc = pFrame->GetActiveDocument(); // get the active document
	}
	return pDoc;
}

CView* AppUtils::GetMDIActiveView()
{
	CDocument* pDoc = GetMDIActiveDocument();
	if (!pDoc) return 0;
	CFrameWnd* pMainFrame = (CFrameWnd*)AfxGetMainWnd();
	if (!pMainFrame) return 0;
	CFrameWnd* pChildFrame = pMainFrame->GetActiveFrame();
	if (!pChildFrame) return 0;
	CView* pView = pChildFrame->GetActiveView();
	if (!pView)
	{
		return NULL;
	}
	return pView;
}

BOOL AppUtils::SetActiveDocument(CDocument* pDoc)
{
	if (!pDoc) return FALSE;
	POSITION posTemplate = AfxGetApp()->GetFirstDocTemplatePosition();
	while (posTemplate)
	{
		CDocTemplate *doctempl = AfxGetApp()->GetNextDocTemplate(posTemplate);
		if (!doctempl) return FALSE;
		POSITION posDoc = doctempl->GetFirstDocPosition();
		while (posDoc)
		{
			CDocument* doc = doctempl->GetNextDoc(posDoc);
			if (doc == pDoc)
			{
				POSITION p3 = doc->GetFirstViewPosition();
				while (p3)
				{
					CView* pView = doc->GetNextView(p3);
					if (pView)
					{
						pView->GetParentFrame()->ActivateFrame();
						pView->SetFocus();
						return TRUE;
					}
				}
			}
		}
	}
	return FALSE;
}

void AppUtils::CloseAllPreviewDocument(PREVIEW_TYPE type)
{
	POSITION posTemplate = AfxGetApp()->GetFirstDocTemplatePosition();
	while (posTemplate)
	{
		CDocTemplate *doctempl = AfxGetApp()->GetNextDocTemplate(posTemplate);
		if (!doctempl) return;
		POSITION posDoc = doctempl->GetFirstDocPosition();
		while (posDoc)
		{
			CBaseDoc* pDoc = dynamic_cast<CBaseDoc*>(doctempl->GetNextDoc(posDoc));
			if (pDoc && pDoc->IsPreviewMode())
			{
				if (type == PREVIEW_TYPE::PREVIEW_EDITOR && pDoc->IsKindOf(RUNTIME_CLASS(CEditorDoc)))
				{
					CloseMDIDocument(pDoc);
				}
				else if (type == PREVIEW_TYPE::PREVIEW_IMAGE && pDoc->IsKindOf(RUNTIME_CLASS(CImageDoc)))
				{
					CloseMDIDocument(pDoc);
				}
				else if (type == PREVIEW_TYPE::PREVIEW_MEDIA && pDoc->IsKindOf(RUNTIME_CLASS(CMediaDoc)))
				{
					CloseMDIDocument(pDoc);
				}
				else if (type == PREVIEW_TYPE::PREVIEW_PDF && pDoc->IsKindOf(RUNTIME_CLASS(CPdfDoc)))
				{
					CloseMDIDocument(pDoc);
				}
			}
		}
	}
}

CDocument * AppUtils::GetNextPreviewDocument(PREVIEW_TYPE type)
{
	POSITION posTemplate = AfxGetApp()->GetFirstDocTemplatePosition();
	while (posTemplate)
	{
		CDocTemplate *doctempl = AfxGetApp()->GetNextDocTemplate(posTemplate);
		if (!doctempl) return NULL;
		POSITION posDoc = doctempl->GetFirstDocPosition();
		while (posDoc)
		{
			CBaseDoc* pDoc = dynamic_cast<CBaseDoc*>(doctempl->GetNextDoc(posDoc));
			if (pDoc && pDoc->IsPreviewMode())
			{
				if (type == PREVIEW_TYPE::PREVIEW_EDITOR && pDoc->IsKindOf(RUNTIME_CLASS(CEditorDoc)))
				{
					return pDoc;
				}
				else if (type == PREVIEW_TYPE::PREVIEW_IMAGE && pDoc->IsKindOf(RUNTIME_CLASS(CImageDoc)))
				{
					return pDoc;
				}
				else if (type == PREVIEW_TYPE::PREVIEW_MEDIA && pDoc->IsKindOf(RUNTIME_CLASS(CMediaDoc)))
				{
					return pDoc;
				}
				else if (type == PREVIEW_TYPE::PREVIEW_PDF && pDoc->IsKindOf(RUNTIME_CLASS(CPdfDoc)))
				{
					return pDoc;
				}
			}
		}
	}
	return NULL;
}

CDocument* AppUtils::GetExistedDocument(CString strFile)
{
	if (PathFileExists(strFile) || VirtualFile::Is(strFile))   // a file, or an entry opened from an archive
	{
		POSITION posTemplate = AfxGetApp()->GetFirstDocTemplatePosition();
		while (posTemplate)
		{
			CDocTemplate *doctempl = AfxGetApp()->GetNextDocTemplate(posTemplate);
			if (!doctempl) return NULL;
			POSITION posDoc = doctempl->GetFirstDocPosition();
			while (posDoc)
			{
				CDocument* pDocTarget = doctempl->GetNextDoc(posDoc);
				if (pDocTarget)
				{
					CString strPathName = pDocTarget->GetPathName();
					strPathName.Replace(_T("\\"), _T("/"));
					strFile.Replace(_T("\\"), _T("/"));
					if (strFile.CompareNoCase(strPathName) == 0)
					{
						return pDocTarget;
					}
				}
			}
		}
	}
	return NULL;
}

CDocument * AppUtils::GetDocumentFromTitle(const CString& strTitle)
{
	if (!strTitle.IsEmpty())
	{
		POSITION posTemplate = AfxGetApp()->GetFirstDocTemplatePosition();
		while (posTemplate)
		{
			CDocTemplate *doctempl = AfxGetApp()->GetNextDocTemplate(posTemplate);
			if (!doctempl) return NULL;
			POSITION posDoc = doctempl->GetFirstDocPosition();
			while (posDoc)
			{
				CDocument* pDocTarget = doctempl->GetNextDoc(posDoc);
				if (pDocTarget && pDocTarget->GetTitle() == strTitle)
				{
					return pDocTarget;
				}
			}
		}
	}
	return NULL;
}

void AppUtils::CloseMDIDocument(CDocument* pDocTarget)
{
	if (pDocTarget)
	{
		POSITION p3 = pDocTarget->GetFirstViewPosition();
		while (p3)
		{
			CView* view = pDocTarget->GetNextView(p3);
			if (view && view->GetParentFrame())
			{
				view->GetParentFrame()->SendMessage(WM_CLOSE);
			}
		}
	}
}

void AppUtils::CloseDocumentByFilePath(CString strFile)
{
	POSITION posTemplate = AfxGetApp()->GetFirstDocTemplatePosition();
	while (posTemplate)
	{
		CDocTemplate *doctempl = AfxGetApp()->GetNextDocTemplate(posTemplate);
		if (!doctempl) return;
		POSITION posDoc = doctempl->GetFirstDocPosition();
		while (posDoc)
		{
			CDocument* pDocTarget = doctempl->GetNextDoc(posDoc);
			if (pDocTarget)
			{
				CString strPathName = pDocTarget->GetPathName();
				strPathName.Replace(_T("\\"), _T("/"));
				strFile.Replace(_T("\\"), _T("/"));
				if (strFile.CompareNoCase(strPathName) == 0)
				{
					CloseMDIDocument(pDocTarget);
				}
			}
		}
	}
}

void AppUtils::CloseDeletedDocument(CView * pCloseView, const CString & strFileDeleted)
{
	POSITION posTemplate = AfxGetApp()->GetFirstDocTemplatePosition();
	while (posTemplate)
	{
		CDocTemplate* doctempl = AfxGetApp()->GetNextDocTemplate(posTemplate);
		if (!doctempl) return;
		POSITION posDoc = doctempl->GetFirstDocPosition();
		while (posDoc)
		{
			CDocument* doc = doctempl->GetNextDoc(posDoc);
			if (doc) {
				POSITION p3 = doc->GetFirstViewPosition();
				while (p3)
				{
					CView* view = doc->GetNextView(p3);
					if (view && view->GetParentFrame() && view == pCloseView)
					{
						view->GetParentFrame()->PostMessage(WM_CLOSE);
					}
				}
			}
		}
	}
	// remove it from explorer also...
	CMainFrame* pFrame = AppUtils::GetMainFrame();
	if (pFrame)
	{
		HTREEITEM hDeleteItem = pFrame->GetFileExplorerCtrl().PathToItem(strFileDeleted);
		if (hDeleteItem)
		{
			pFrame->GetFileExplorerCtrl().DeleteItem(hDeleteItem);
		}
	}
}

void AppUtils::CloseAllDocument()
{
	int nAnwser = IDNO;
	if (GetModifiedDocumentCount() > 0) // also with a single modified document: it was closed without asking
	{
		nAnwser = Msg::Show("File.CloseAll.SaveChanges", { { L"count", GetModifiedDocumentCount() } });
		if (IDYES == nAnwser)
		{
			if (!SaveAllModifiedDocuments())
			{
				// never close a document whose save failed or was cancelled
				CloseAllDocumentUnmodified();
				Msg::Show("File.CloseAll.SomeNotSaved");
				return;
			}
			AfxGetApp()->CloseAllDocuments(TRUE);
			return;
		}
		else if (IDCANCEL == nAnwser)
		{
			return;
		}
	}
	POSITION posTemplate = AfxGetApp()->GetFirstDocTemplatePosition();
	while (posTemplate)
	{
		CDocTemplate *doctempl = AfxGetApp()->GetNextDocTemplate(posTemplate);
		if (!doctempl) return;
		POSITION posDoc = doctempl->GetFirstDocPosition();
		while (posDoc)
		{
			CDocument* doc = doctempl->GetNextDoc(posDoc);
			if (nAnwser == IDNO)
			{
				doc->SetModifiedFlag(FALSE);
			}
			CloseMDIDocument(doc);
		}
	}
}

void AppUtils::CloseAllDocumentUnmodified()
{
	POSITION posTemplate = AfxGetApp()->GetFirstDocTemplatePosition();
	while (posTemplate)
	{
		CDocTemplate *doctempl = AfxGetApp()->GetNextDocTemplate(posTemplate);
		if (!doctempl) return;
		POSITION posDoc = doctempl->GetFirstDocPosition();
		while (posDoc)
		{
			CDocument* doc = doctempl->GetNextDoc(posDoc);
			if (!doc->IsModified())
			{
				CloseMDIDocument(doc);
			}
		}
	}
}

void AppUtils::CloseAllDocumentLeft(CView * pActiveView)
{
	CMainFrame* pFrame = DYNAMIC_DOWNCAST(CMainFrame, AfxGetMainWnd());
	if (!pFrame) return;
	std::vector<CWnd*> leftTabs;
	const CObList& tabGroups = pFrame->GetMDIClientAreaWnd().GetMDITabGroups();
	if (tabGroups.GetCount() > 0)
	{
		POSITION pos = tabGroups.GetHeadPosition();
		CMFCTabCtrl* pCrtTabCtrl;

		while (pos != NULL)
		{
			pCrtTabCtrl = DYNAMIC_DOWNCAST(CMFCTabCtrl, tabGroups.GetNext(pos));

			int count = pCrtTabCtrl->GetTabsNum();
			for (int i = 0; i < count; i++)
			{
				CWnd* pWnd = pCrtTabCtrl->GetTabWndNoWrapper(i);
				CMDIChildWnd *pChild = ((CMDIChildWnd*)(pWnd));
				if (pChild)
				{
					CView *pView = pChild->GetActiveView();
					if (pView)
					{
						if (pView != pActiveView)
						{
							leftTabs.push_back(pWnd);
						}
						else
						{
							break;
						}
					}
				}
			}
		}
	}
	for (auto const& pTab : leftTabs)
	{
		if (pTab)
		{
			pTab->SendMessage(WM_CLOSE);
		}
	}
	SetActiveDocument(pActiveView->GetDocument());
}

void AppUtils::CloseAllDocumentRight(CView * pActiveView)
{
	CMainFrame* pFrame = DYNAMIC_DOWNCAST(CMainFrame, AfxGetMainWnd());
	if (!pFrame) return;
	std::vector<CWnd*> rightTabs;
	const CObList& tabGroups = pFrame->GetMDIClientAreaWnd().GetMDITabGroups();
	if (tabGroups.GetCount() > 0)
	{
		POSITION pos = tabGroups.GetHeadPosition();
		CMFCTabCtrl* pCrtTabCtrl;

		while (pos != NULL)
		{
			pCrtTabCtrl = DYNAMIC_DOWNCAST(CMFCTabCtrl, tabGroups.GetNext(pos));
			BOOL bCheckRightTabs = FALSE;
			int count = pCrtTabCtrl->GetTabsNum();
			for (int i = 0; i < count; i++)
			{
				CWnd* pWnd = pCrtTabCtrl->GetTabWndNoWrapper(i);
				CMDIChildWnd *pChild = ((CMDIChildWnd*)(pWnd));
				if (pChild)
				{
					CView *pView = pChild->GetActiveView();
					if (pView)
					{
						if (pView == pActiveView)
						{
							bCheckRightTabs = TRUE;
						}
						else if (bCheckRightTabs)
						{
							rightTabs.push_back(pWnd);
						}
					}
				}
			}
		}
	}
	for (auto const& pTab : rightTabs)
	{
		if (pTab)
		{
			pTab->SendMessage(WM_CLOSE);
		}
	}
	SetActiveDocument(pActiveView->GetDocument());
}

void AppUtils::CloseAllDocumentButThis(CView * pActiveView)
{
	POSITION posTemplate = AfxGetApp()->GetFirstDocTemplatePosition();
	while (posTemplate)
	{
		CDocTemplate *doctempl = AfxGetApp()->GetNextDocTemplate(posTemplate);
		if (!doctempl) return;
		POSITION posDoc = doctempl->GetFirstDocPosition();
		while (posDoc)
		{
			CDocument* pDocument = doctempl->GetNextDoc(posDoc);
			if (pDocument)
			{
				POSITION p3 = pDocument->GetFirstViewPosition();
				while (p3)
				{
					CView* view = pDocument->GetNextView(p3);
					if (view && view->GetParentFrame() && view != pActiveView)
					{
						view->GetParentFrame()->SendMessage(WM_CLOSE);
					}
				}
			}
		}
	}
}

BOOL AppUtils::CanCloseAllDocumentLeft(CView * pActiveView)
{
	CMainFrame* pFrame = DYNAMIC_DOWNCAST(CMainFrame, AfxGetMainWnd());
	if (!pFrame) return FALSE;
	std::vector<CWnd*> leftTabs;
	const CObList& tabGroups = pFrame->GetMDIClientAreaWnd().GetMDITabGroups();
	if (tabGroups.GetCount() > 0)
	{
		POSITION pos = tabGroups.GetHeadPosition();
		CMFCTabCtrl* pCrtTabCtrl;

		while (pos != NULL)
		{
			pCrtTabCtrl = DYNAMIC_DOWNCAST(CMFCTabCtrl, tabGroups.GetNext(pos));

			int count = pCrtTabCtrl->GetTabsNum();
			for (int i = 0; i < count; i++)
			{
				CWnd* pWnd = pCrtTabCtrl->GetTabWndNoWrapper(i);
				CMDIChildWnd *pChild = ((CMDIChildWnd*)(pWnd));
				if (pChild)
				{
					CView *pView = pChild->GetActiveView();
					if (pView)
					{
						if (pView != pActiveView)
						{
							leftTabs.push_back(pWnd);
						}
						else
						{
							break;
						}
					}
				}
			}
		}
	}
	if (leftTabs.size() > 0)
	{
		return TRUE;
	}
	return FALSE;
}

BOOL AppUtils::CanCloseAllDocumentRight(CView * pActiveView)
{
	CMainFrame* pFrame = DYNAMIC_DOWNCAST(CMainFrame, AfxGetMainWnd());
	if (!pFrame) return FALSE;
	std::vector<CWnd*> rightTabs;
	const CObList& tabGroups = pFrame->GetMDIClientAreaWnd().GetMDITabGroups();
	if (tabGroups.GetCount() > 0)
	{
		POSITION pos = tabGroups.GetHeadPosition();
		CMFCTabCtrl* pCrtTabCtrl;

		while (pos != NULL)
		{
			pCrtTabCtrl = DYNAMIC_DOWNCAST(CMFCTabCtrl, tabGroups.GetNext(pos));
			BOOL bCheckRightTabs = FALSE;
			int count = pCrtTabCtrl->GetTabsNum();
			for (int i = 0; i < count; i++)
			{
				CWnd* pWnd = pCrtTabCtrl->GetTabWndNoWrapper(i);
				CMDIChildWnd *pChild = ((CMDIChildWnd*)(pWnd));
				if (pChild)
				{
					CView *pView = pChild->GetActiveView();
					if (pView)
					{
						if (pView == pActiveView)
						{
							bCheckRightTabs = TRUE;
						}
						else if (bCheckRightTabs)
						{
							rightTabs.push_back(pWnd);
						}
					}
				}
			}
		}
	}
	if (rightTabs.size() > 0)
	{
		return TRUE;
	}
	return FALSE;
}

BOOL AppUtils::SaveAllModifiedDocuments(BOOL bIsClosingApp/* = FALSE*/)
{
	POSITION posTemplate = AfxGetApp()->GetFirstDocTemplatePosition();
	while (posTemplate)
	{
		CDocTemplate *doctempl = AfxGetApp()->GetNextDocTemplate(posTemplate);
		if (!doctempl) return FALSE;
		POSITION posDoc = doctempl->GetFirstDocPosition();
		while (posDoc)
		{
			CDocument* pDoc = doctempl->GetNextDoc(posDoc);
			if (pDoc && pDoc->IsModified())
			{
				if (pDoc->IsKindOf(RUNTIME_CLASS(CEditorDoc)))
				{
					CEditorDoc* pEditorDoc = dynamic_cast<CEditorDoc*>(pDoc);
					if (pEditorDoc)
					{
						pEditorDoc->OnFileSave();
					}
				}
				else if (pDoc->IsKindOf(RUNTIME_CLASS(CImageDoc)))
				{
					CImageDoc* pImageDoc = dynamic_cast<CImageDoc*>(pDoc);
					if (pImageDoc)
					{
						pImageDoc->OnFileSave();
					}
				}
				else if (CPromptStudioDoc* pPromptDoc = dynamic_cast<CPromptStudioDoc*>(pDoc))
				{
					pPromptDoc->OnFileSave();
				}
			}
		}
	}
	const int nNotSaved = GetModifiedDocumentCount();
	if (!bIsClosingApp)
	{
		if (nNotSaved == 0) Log::Write(Log::Level::Info, Log::Component::Documents, _T("Saved all modified documents."));
		else Log::Writef(Log::Level::Info, Log::Component::FileIO, _T("%d document(s) not saved (failed or cancelled)"), nNotSaved);
	}
	return nNotSaved == 0;
}

CDocument* AppUtils::CreateDocumentFromFile(const CString & strFile)
{
	auto pDoc = dynamic_cast<CBaseDoc*>(GetExistedDocument(strFile));
	if (pDoc)
	{
		SetActiveDocument(pDoc);
		pDoc->SetPreviewMode(FALSE);
		return pDoc;
	}
	return GetVinaTextApp()->OnOpenDocument(strFile);
}

CDocument * AppUtils::CreateNewPreviewDocument(const CString & strFile)
{
	CDocument* pNewPreviewDoc = AppUtils::CreateDocumentFromFile(strFile);
	auto pNewPreviewBaseDoc = dynamic_cast<CBaseDoc*>(pNewPreviewDoc);
	if (pNewPreviewBaseDoc)
	{
		pNewPreviewBaseDoc->SetPreviewMode(TRUE);
	}
	else
	{
		return NULL;
	}
	return (CDocument*)pNewPreviewBaseDoc;
}

int AppUtils::GetModifiedDocumentCount()
{
	int nCount = 0;
	POSITION posTemplate = AfxGetApp()->GetFirstDocTemplatePosition();
	while (posTemplate)
	{
		CDocTemplate *doctempl = AfxGetApp()->GetNextDocTemplate(posTemplate);
		if (!doctempl) return NULL;
		POSITION posDoc = doctempl->GetFirstDocPosition();
		while (posDoc)
		{
			CDocument* pDoc = doctempl->GetNextDoc(posDoc);
			if (pDoc && pDoc->IsModified())
			{
				nCount++;
			}
		}
	}
	return nCount;
}

std::vector<CDocument*> AppUtils::GetAllDocuments()
{
	std::vector<CDocument*> vecDocs;
	POSITION posTemplate = AfxGetApp()->GetFirstDocTemplatePosition();
	while (posTemplate)
	{
		CDocTemplate *doctempl = AfxGetApp()->GetNextDocTemplate(posTemplate);
		if (doctempl)
		{
			POSITION posDoc = doctempl->GetFirstDocPosition();
			while (posDoc)
			{
				CDocument* pDocTarget = doctempl->GetNextDoc(posDoc);
				if (pDocTarget)
				{
					vecDocs.push_back(pDocTarget);
				}
			}
		}
	}
	return vecDocs;
}

std::vector<CDocument*> AppUtils::GetAllDocumentTypes(DOCUMENT_TYPE type)
{
	std::vector<CDocument*> vecDocs;
	POSITION posTemplate = AfxGetApp()->GetFirstDocTemplatePosition();
	while (posTemplate)
	{
		CDocTemplate *doctempl = AfxGetApp()->GetNextDocTemplate(posTemplate);
		if (doctempl)
		{
			POSITION posDoc = doctempl->GetFirstDocPosition();
			while (posDoc)
			{
				CDocument* pDocTarget = doctempl->GetNextDoc(posDoc);
				if (pDocTarget)
				{
					if (type == DOCUMENT_TYPE::DOC_EDITOR && pDocTarget->IsKindOf(RUNTIME_CLASS(CEditorDoc)))
					{
						vecDocs.push_back(pDocTarget);
					}
					else if (type == DOCUMENT_TYPE::DOC_IMAGE && pDocTarget->IsKindOf(RUNTIME_CLASS(CImageDoc)))
					{
						vecDocs.push_back(pDocTarget);
					}
					else if (type == DOCUMENT_TYPE::DOC_PDF && pDocTarget->IsKindOf(RUNTIME_CLASS(CPdfDoc)))
					{
						vecDocs.push_back(pDocTarget);
					}
					else if (type == DOCUMENT_TYPE::DOC_MEDIA && pDocTarget->IsKindOf(RUNTIME_CLASS(CMediaDoc)))
					{
						vecDocs.push_back(pDocTarget);
					}
					else if (type == DOCUMENT_TYPE::DOC_HOST && pDocTarget->IsKindOf(RUNTIME_CLASS(CHostDoc)))
					{
						vecDocs.push_back(pDocTarget);
					}
				}
			}
		}
	}
	return vecDocs;
}

void AppUtils::SyncActionAllEditorDocuments(std::function<void(CEditorDoc* pDoc)> pAction, CEditorDoc* pExcludeDoc)
{
	POSITION posTemplate = AfxGetApp()->GetFirstDocTemplatePosition();
	while (posTemplate)
	{
		CDocTemplate* pDocTemplate = AfxGetApp()->GetNextDocTemplate(posTemplate);
		if (pDocTemplate)
		{
			POSITION posDoc = pDocTemplate->GetFirstDocPosition();
			while (posDoc)
			{
				CDocument* pDocument = pDocTemplate->GetNextDoc(posDoc);
				if (pDocument)
				{
					if (pDocument->IsKindOf(RUNTIME_CLASS(CEditorDoc)))
					{
						CEditorDoc* pTmpDoc = dynamic_cast<CEditorDoc*>(pDocument);
						if (pTmpDoc)
						{
							if (pExcludeDoc && pTmpDoc == pExcludeDoc)
							{
								continue;
							}
							pAction(pTmpDoc);
						}
					}
				}
			}
		}
	}
}

int AppUtils::GetDocumentTypeCount(DOCUMENT_TYPE type)
{
	int nCount = 0;
	POSITION posTemplate = AfxGetApp()->GetFirstDocTemplatePosition();
	while (posTemplate)
	{
		CDocTemplate* doctempl = AfxGetApp()->GetNextDocTemplate(posTemplate);
		if (doctempl)
		{
			POSITION posDoc = doctempl->GetFirstDocPosition();
			while (posDoc)
			{
				CDocument* pDocTarget = doctempl->GetNextDoc(posDoc);
				if (pDocTarget)
				{
					if (type == DOCUMENT_TYPE::DOC_ALL)
					{
						nCount++;
					}
					else if (type == DOCUMENT_TYPE::DOC_EDITOR && pDocTarget->IsKindOf(RUNTIME_CLASS(CEditorDoc)))
					{
						nCount++;
					}
					else if (type == DOCUMENT_TYPE::DOC_IMAGE && pDocTarget->IsKindOf(RUNTIME_CLASS(CImageDoc)))
					{
						nCount++;
					}
					else if (type == DOCUMENT_TYPE::DOC_PDF && pDocTarget->IsKindOf(RUNTIME_CLASS(CPdfDoc)))
					{
						nCount++;
					}
					else if (type == DOCUMENT_TYPE::DOC_MEDIA && pDocTarget->IsKindOf(RUNTIME_CLASS(CMediaDoc)))
					{
						nCount++;
					}
					else if (type == DOCUMENT_TYPE::DOC_HOST && pDocTarget->IsKindOf(RUNTIME_CLASS(CHostDoc)))
					{
						nCount++;
					}
				}
			}
		}
	}
	return nCount;
}

void AppUtils::CheckLastOpenDocument()
{
	if (GetDocumentTypeCount(DOCUMENT_TYPE::DOC_ALL) == 0) {
		const CMainFrame* pFrame = DYNAMIC_DOWNCAST(CMainFrame, AfxGetMainWnd());
		ASSERT(pFrame); if (!pFrame) return;
		if (!TemporarySettings.m_bIsClosingMainFrame && !TemporarySettings.m_bIsReloadDocument) {
			GetVinaTextApp()->OnFileNewEditor();
		}
	}
}

void AppUtils::UpdateModifiedDocumentTitle(CDocument* pDoc, BOOL bAddMarker/* = TRUE*/)
{
	ASSERT(pDoc);
	if (!pDoc) return;
	if (bAddMarker)
	{
		pDoc->SetModifiedFlag(TRUE);
		CString strTitle = pDoc->GetTitle();
		if (!strTitle.IsEmpty())
		{
			int ncount = strTitle.Replace(_T("*"), _T(""));
			if (ncount == 0)
			{
				strTitle = strTitle + _T("*");
				pDoc->SetTitle(strTitle);
				CMainFrame* pFrame = AppUtils::GetMainFrame();
				if (!pFrame) return;
				pFrame->OnUpdateFrameTitle(FALSE);
			}
		}
	}
	else
	{
		pDoc->SetModifiedFlag(FALSE);
		CString strTitle = pDoc->GetTitle();
		if (!strTitle.IsEmpty())
		{
			strTitle.Replace(_T("*"), _T(""));
			pDoc->SetTitle(strTitle);
			GetMainFrame()->OnUpdateFrameTitle(FALSE);
		}
	}
}

void AppUtils::ReplaceAllInWStdString(std::wstring & str, const std::wstring & from, const std::wstring & to)
{
	if (from.empty()) return;
	size_t start_pos = 0;
	while ((start_pos = str.find(from, start_pos)) != std::wstring::npos)
	{
		str.replace(start_pos, from.length(), to);
		start_pos += to.length(); // In case 'to' contains 'from', like replacing 'x' with 'yx'
	}
}

BOOL AppUtils::IsXMLWhitespace(int ch)
{
	return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
}

const VINATEXT_SUPPORTED_LANGUAGE arrLangSupportErrorAnnotation[] = {
	VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_C,
	VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_CPP,
	VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_PYTHON,
	VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_JAVA,
	VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_PASCAL,
	VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_JAVASCRIPT,
	VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_CSHAPE,
	VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_PHP,
	VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_RUST,
	// update more...
};

BOOL AppUtils::IsLanguageSupportLexer(VINATEXT_SUPPORTED_LANGUAGE language)
{
	for (int languageEnum = VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_TEXT + 1;
		languageEnum < VINATEXT_SUPPORTED_LANGUAGE::LANGUAGE_END; ++languageEnum)
	{
		if (language == languageEnum)
		{
			return TRUE;
		}
	}
	return FALSE;
}

void AppUtils::UpdateSettingsForVinatext(BOOL bKeepIndentation)
{
	POSITION posTemplate = AfxGetApp()->GetFirstDocTemplatePosition();
	while (posTemplate)
	{
		CDocTemplate* pDocTemplate = AfxGetApp()->GetNextDocTemplate(posTemplate);
		if (pDocTemplate)
		{
			POSITION posDoc = pDocTemplate->GetFirstDocPosition();
			while (posDoc)
			{
				CDocument* pDocument = pDocTemplate->GetNextDoc(posDoc);
				if (pDocument)
				{
					if (pDocument->IsKindOf(RUNTIME_CLASS(CEditorDoc)))
					{
						CEditorDoc* pTmpDoc = dynamic_cast<CEditorDoc*>(pDocument);
						if (pTmpDoc)
						{
							CEditorCtrl* pEditor = pTmpDoc->GetEditorCtrl();
							if (pEditor)
							{
								// choices made for this document only (View menu) stay as they are
								std::vector<int> hiddenMargins;
								for (int i = 0; i < VINATEXT_MAXIMUM_MARGIN; ++i)
									if (pEditor->DoCommand(SCI_GETMARGINWIDTHN, i) == 0) hiddenMargins.push_back(i);
								const auto nGuides = pEditor->DoCommand(SCI_GETINDENTATIONGUIDES);
								const auto nUseTabs = pEditor->DoCommand(SCI_GETUSETABS), nTabWidth = pEditor->DoCommand(SCI_GETTABWIDTH), nIndent = pEditor->DoCommand(SCI_GETINDENT);
								pEditor->InitilizeSetting(pTmpDoc->GetDocLanguageDatabase());
								if (CEditorView* pView = pTmpDoc->GetEditorView()) pView->UpdateSpellCheckerSettings();
								if (bKeepIndentation)
								{
									pEditor->DoCommand(SCI_SETUSETABS, nUseTabs);
									pEditor->DoCommand(SCI_SETTABWIDTH, nTabWidth);
									pEditor->DoCommand(SCI_SETINDENT, nIndent);
								}
								for (int i : hiddenMargins) pEditor->DoCommand(SCI_SETMARGINWIDTHN, i, 0);
								pEditor->DoCommand(SCI_SETINDENTATIONGUIDES, nGuides);
							}
						}
					}
				}
			}
		}
	}
	CMinimapWnd::ApplySettingsToAll(); // every minimap (split views too): settings, colors, width
	CTerminalCtrl::ApplySettingsToAll(); // terminal tabs: colors, fonts, scrollback
	UpdatePanesForSettings();
}

void AppUtils::UpdatePanesForSettings()
{
	DialogTheme::NotifyThemeChanged(); // open dialogs take the new colors
	MarkdownPreview::OnSettingsChanged(); // Markdown previews: theme, syntax colors, Markdown settings
	TextCompare::OnSettingsChanged();     // comparisons: theme, syntax colors, Text Compare settings
	PromptStudio::OnSettingsChanged();    // prompt tabs: theme, preview
	ArchiveViewer::OnSettingsChanged();   // archive tabs: theme, columns, hidden entries, cache sizes
	UPDATE_MAIN_FRAME(MAIN_FRAME_UPDATE_MSG::MAIN_FRAME_UPDATE_ALL_DOCKPANE,
		MAIN_FRAME_UPDATE_HINT::MAIN_FRAME_UPDATE_HINT_SETTING_CHANGED);
}

///////////////// GLOBAL HELPERS //////////////////////////

CString AfxCStringFormat(const TCHAR * Fmt, ...)
{
	va_list args;
	va_start(args, Fmt);
	CString strMsg;
	strMsg.FormatV(Fmt, args);
	va_end(args);
	return strMsg;
}