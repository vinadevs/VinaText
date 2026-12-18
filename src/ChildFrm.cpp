/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "VirtualFile.h"
#include "IconManager.h"
#include "VinaTextApp.h"
#include "MainFrm.h"
#include "EditorView.h"
#include "ImageView.h"
#include "PdfView.h"
#include "OfficeDoc.h"
#include "OfficeView.h"
#include "ArchiveDoc.h"
#include "PromptStudio/UI/PromptStudioDoc.h"
#include "MediaView.h"
#include "ImageDoc.h"
#include "PdfDoc.h"
#include "MediaDoc.h"
#include "HostDoc.h"
#include "HostView.h"
#include "MarkdownDoc.h"
#include "ChildFrm.h"
#include "AppUtil.h"
#include "TextCompareDoc.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

// CChildFrame

IMPLEMENT_DYNCREATE(CChildFrame, CMDIChildWndEx)

BEGIN_MESSAGE_MAP(CChildFrame, CMDIChildWndEx)
	ON_WM_SETICON()
	ON_WM_SETFOCUS()
END_MESSAGE_MAP()

// CChildFrame construction/destruction

CChildFrame::CChildFrame()
{
}

CChildFrame::~CChildFrame()
{
}

BOOL CChildFrame::PreCreateWindow(CREATESTRUCT& cs)
{
	cs.style &= ~WS_SYSMENU;

	if (!CMDIChildWndEx::PreCreateWindow(cs))
		return FALSE;
	// the frame of a tab does not paint over its editor (less flicker while resizing)
	cs.style |= WS_CLIPCHILDREN;

	return TRUE;
}

BOOL CChildFrame::CanShowOnTaskBarTabs()
{
	return FALSE;
}

void CChildFrame::ActivateFrame(int nCmdShow)
{
	nCmdShow = SW_MAXIMIZE;
	CMDIChildWndEx::ActivateFrame(nCmdShow);
}

// the keyboard never stays on the tab's frame: it goes to the view (the editor, terminal...), also while the
// frame is being created and has no active view yet
void CChildFrame::OnSetFocus(CWnd* pOldWnd)
{
	CView* pView = GetActiveView();
	if (!pView)
	{
		CWnd* pChild = GetDescendantWindow(AFX_IDW_PANE_FIRST, TRUE);
		pView = DYNAMIC_DOWNCAST(CView, pChild);
	}
	if (pView && pView->GetSafeHwnd() && pView->IsWindowVisible())
	{
		pView->SetFocus();
		return;
	}
	CMDIChildWndEx::OnSetFocus(pOldWnd);
}

LPCTSTR CChildFrame::GetDocumentName(CObject** pObj)
{
	// archive entries are not files: nothing to reopen, and their names do not go into the saved session
	CView* pView = GetActiveView();
	if (pView && pView->GetDocument() && VirtualFile::Is(pView->GetDocument()->GetPathName())) return _T("");
	return CMDIChildWndEx::GetDocumentName(pObj);
}

// CChildFrame diagnostics

#ifdef _DEBUG
void CChildFrame::AssertValid() const
{
	CMDIChildWndEx::AssertValid();
}

void CChildFrame::Dump(CDumpContext& dc) const
{
	CMDIChildWndEx::Dump(dc);
}
#endif //_DEBUG

// CChildFrame message handlers


void CChildFrame::OnUpdateFrameTitle(BOOL bAddToTitle)
{
	CMDIChildWndEx::OnUpdateFrameTitle(bAddToTitle);
	UpdateTabIcon();
}

// MFC gives the tab its new icon but does not draw the tab again: the tab of a file previewed from the File Explorer showed
// the icon of the file before it. Every icon change of a document tab comes through here
HICON CChildFrame::OnSetIcon(BOOL bIsLarge, HICON hIcon)
{
	HICON hOld = CMDIChildWndEx::OnSetIcon(bIsLarge, hIcon);
	CMFCTabCtrl* pTabs = bIsLarge ? nullptr : GetRelatedTabGroup();
	if (pTabs && ::IsWindow(pTabs->GetSafeHwnd())) pTabs->Invalidate();
	return hOld;
}

// language / file type icon of the document tab (editor, image, pdf and media documents);
// read-only editor documents show a lock; other documents keep the icon of their document template
void CChildFrame::UpdateTabIcon(BOOL bForce)
{
	CView* pView = GetActiveView();
	CDocument* pDoc = pView ? pView->GetDocument() : nullptr;
	if (!pDoc || IconMgr.IsClassic() || IconMgr.FileIcons() == Icons::FileIconMode::None) return;
	CString strKey;
	HICON hIcon = nullptr;
	const int px = IconMgr.ScaleLogical(16);
	CEditorView* pEditorView = dynamic_cast<CEditorView*>(pView);
	if (pEditorView && pEditorView->GetEditorCtrl()->IsReadOnlyEditor())
	{
		strKey = _T("*readonly*");
		if (bForce || strKey != m_strTabIconKey) hIcon = IconMgr.GetIcon("tab.readOnly", px, Icons::CIconManager::ToolbarBackground());
	}
	else if (pEditorView || pDoc->IsKindOf(RUNTIME_CLASS(CImageDoc)) || pDoc->IsKindOf(RUNTIME_CLASS(CPdfDoc)) || pDoc->IsKindOf(RUNTIME_CLASS(CMediaDoc)) || pDoc->IsKindOf(RUNTIME_CLASS(COfficeDoc)) || pDoc->IsKindOf(RUNTIME_CLASS(CArchiveDoc)))
	{
		strKey = pDoc->GetPathName().IsEmpty() ? pDoc->GetTitle() : pDoc->GetPathName();
		if (bForce || strKey != m_strTabIconKey) hIcon = IconMgr.GetFileIcon(strKey, px);
	}
	else if (CMarkdownDoc* pMarkdown = dynamic_cast<CMarkdownDoc*>(pDoc))
	{
		// Markdown preview: the icon of its source file
		strKey = pMarkdown->GetSourcePath().IsEmpty() ? CString(_T("preview.md")) : pMarkdown->GetSourcePath();
		if (bForce || strKey != m_strTabIconKey) hIcon = IconMgr.GetFileIcon(strKey, px);
	}
	else
	{
		// prompt, terminal (hosted console) and Text Compare tabs
		const char* id = pDoc->IsKindOf(RUNTIME_CLASS(CPromptStudioDoc)) ? "prompt.new" : pDoc->IsKindOf(RUNTIME_CLASS(CHostDoc)) ? "tab.terminal" : (pDoc->IsKindOf(RUNTIME_CLASS(CTextCompareDoc)) ? "window.splitVertical" : nullptr);
		if (!id) return;
		strKey = CString(_T("*")) + CString(id);
		if (bForce || strKey != m_strTabIconKey) hIcon = IconMgr.GetIcon(id, px, Icons::CIconManager::ToolbarBackground());
	}
	if (hIcon && (bForce || strKey != m_strTabIconKey || hIcon != m_hTabIcon))
	{
		m_strTabIconKey = strKey;
		m_hTabIcon = hIcon;
		SetIcon(hIcon, FALSE);
	}
}


// icon of the document template (classic icon theme, or file icons switched off)
void CChildFrame::RestoreTemplateIcon()
{
	CView* pView = GetActiveView();
	CDocument* pDoc = pView ? pView->GetDocument() : nullptr;
	if (!pDoc) return;
	UINT nIcon = 0;
	CEditorView* pEditorView = dynamic_cast<CEditorView*>(pView);
	if (pEditorView) nIcon = pEditorView->GetEditorCtrl()->IsReadOnlyEditor() ? IDR_EDITOR_DOC_READ_ONLY : IDR_EDITOR_DOC;
	else if (pDoc->IsKindOf(RUNTIME_CLASS(CImageDoc))) nIcon = IDR_IMAGE_DOC;
	else if (pDoc->IsKindOf(RUNTIME_CLASS(CPdfDoc))) nIcon = IDR_PDF_DOC;
	else if (pDoc->IsKindOf(RUNTIME_CLASS(COfficeDoc))) nIcon = IDR_OFFICE_DOC;
	else if (pDoc->IsKindOf(RUNTIME_CLASS(CArchiveDoc))) nIcon = IDR_ARCHIVE_DOC;
	else if (pDoc->IsKindOf(RUNTIME_CLASS(CPromptStudioDoc))) nIcon = IDR_PROMPT_DOC;
	else if (pDoc->IsKindOf(RUNTIME_CLASS(CMediaDoc))) nIcon = IDR_MEDIA_DOC;
	else if (pDoc->IsKindOf(RUNTIME_CLASS(CHostDoc))) nIcon = IDR_TERMINAL_DOC;
	else if (pDoc->IsKindOf(RUNTIME_CLASS(CMarkdownDoc))) nIcon = IDR_MARKDOWN_DOC;
	else if (pDoc->IsKindOf(RUNTIME_CLASS(CTextCompareDoc))) nIcon = IDR_TEXTCOMPARE_DOC;
	if (!nIcon) return;
	m_hTabIcon = nullptr;
	m_strTabIconKey.Empty();
	SetIcon(AfxGetApp()->LoadIcon(nIcon), FALSE);
}
