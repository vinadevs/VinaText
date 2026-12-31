/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "ResourceText.h"
#include "LanguageUI.h"
#include "Messages.h"
#include "Log.h"
#include "VinaTextApp.h"
#include "MainFrm.h"
#include "MarkdownDoc.h"
#include "MarkdownView.h"
#include "EditorDoc.h"
#include "EditorView.h"
#include "Editor.h"
#include "AppUtil.h"
#include "AppSettings.h"
#include "AppTheme.h"
#include "IconManager.h"

#include <wrl.h>
#include <shlwapi.h>

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Callback;

namespace
{
	constexpr UINT WM_MARKDOWN_OPEN_LINKS = WM_APP + 0x332;
	constexpr UINT WM_MARKDOWN_KEY_COMMAND = WM_APP + 0x333;   // wParam = command (KeyCommand)
	constexpr UINT WM_MARKDOWN_APP_KEY = WM_APP + 0x334;       // an application shortcut pressed in the page
	constexpr UINT TIMER_RENDER = 1;
	constexpr UINT TIMER_SYNC = 2;
	constexpr int TOOLBAR_ICON = 20;
	constexpr size_t MAX_IMAGE_BYTES = 32u * 1024 * 1024;
	constexpr size_t MAX_SCRIPT_UPDATE = 24u * 1024 * 1024;   // larger pages are loaded again instead of patched
	const double ZOOM_STEPS[] = { 0.5, 0.67, 0.75, 0.8, 0.9, 1.0, 1.1, 1.25, 1.5, 1.75, 2.0, 2.5, 3.0 };
	enum { IDC_FIND_EDIT = 101, IDC_FIND_PREV, IDC_FIND_NEXT, IDC_FIND_CASE, IDC_FIND_CLOSE, IDC_FIND_STATUS, IDC_RUNTIME_BUTTON, IDC_RETRY_BUTTON };
	const wchar_t RESOURCE_PREFIX[] = L"https://vinatext.md/res/";
	const wchar_t LINK_PREFIX[] = L"https://vinatext.md/link/";
	const wchar_t PAGE_PREFIX[] = L"https://vinatext.md/preview/";

	bool IsDark() { return ThemeMgr.IsDark(); }
	COLORREF BarBackground() { return IsDark() ? RGB(45, 45, 48) : RGB(249, 249, 250); }
	COLORREF BarText() { return IsDark() ? RGB(230, 230, 230) : RGB(32, 32, 32); }
	COLORREF BarSecondaryText() { return IsDark() ? RGB(170, 170, 170) : RGB(96, 96, 96); }
	COLORREF BarHot() { return IsDark() ? RGB(66, 66, 70) : RGB(222, 226, 233); }
	COLORREF BarChecked() { return IsDark() ? RGB(30, 82, 140) : RGB(204, 224, 247); }
	COLORREF BarLine() { return IsDark() ? RGB(70, 70, 74) : RGB(218, 218, 222); }

	std::wstring Wide(const std::string& s) { return Markdown::Utf8ToWide(s); }
	std::string Utf8(const std::wstring& s) { return Markdown::WideToUtf8(s); }
	std::string Utf8(const CString& s) { return Markdown::WideToUtf8(std::wstring(s.GetString(), s.GetLength())); }
	std::wstring Js(const std::string& utf8) { return Wide(Markdown::JsonString(utf8)); }
	std::wstring Js(const CString& s) { return Js(Utf8(s)); }

	bool StartsWith(const std::wstring& s, const wchar_t* prefix)
	{
		const size_t n = wcslen(prefix);
		return s.size() >= n && _wcsnicmp(s.c_str(), prefix, n) == 0;
	}

	std::wstring TakeString(LPWSTR p)
	{
		std::wstring s = p ? p : L"";
		if (p) ::CoTaskMemFree(p);
		return s;
	}

	// a JSON string value ("...") -> text; other JSON values are returned as they are
	std::wstring JsonValueToText(const std::wstring& json)
	{
		if (json.size() < 2 || json.front() != L'"') return json;
		std::wstring out;
		for (size_t i = 1; i + 1 < json.size(); ++i)
		{
			wchar_t c = json[i];
			if (c != L'\\') { out += c; continue; }
			if (i + 2 >= json.size()) break;
			c = json[++i];
			switch (c)
			{
			case L'n': out += L'\n'; break;
			case L'r': out += L'\r'; break;
			case L't': out += L'\t'; break;
			case L'b': out += L'\b'; break;
			case L'f': out += L'\f'; break;
			case L'u':
				if (i + 4 < json.size()) { out += static_cast<wchar_t>(wcstoul(json.substr(i + 1, 4).c_str(), nullptr, 16)); i += 4; }
				break;
			default: out += c; break;
			}
		}
		return out;
	}

	int JsonNumber(const std::wstring& json, const wchar_t* key)
	{
		const std::wstring k = std::wstring(L"\"") + key + L"\":";
		const size_t p = json.find(k);
		return p == std::wstring::npos ? 0 : _wtoi(json.c_str() + p + k.size());
	}

	// scripts run by the view (the page itself runs no script)
	const wchar_t SCRIPT_UPDATE[] = LR"JS((function(b,cc,st,t){var d=document,c=d.getElementById('vt-content');if(!c)return 0;var y=window.scrollY;
c.innerHTML=b;d.getElementById('vt-code').textContent=cc;if(st!==null)d.getElementById('vt-style').textContent=st;d.title=t;window.__vtFind=null;window.scrollTo(0,y);return 1;}))JS";

	const wchar_t SCRIPT_FIND[] = LR"JS((function(q,mc,dir){var d=document,w=window,c=d.getElementById('vt-content');if(!c)return {count:0,cur:0};
var S=w.__vtFind;function clear(){var m=c.querySelectorAll('mark.vt-find');for(var i=0;i<m.length;i++){var p=m[i].parentNode;p.replaceChild(d.createTextNode(m[i].textContent),m[i]);p.normalize();}}
if(dir===0||!S||S.q!==q||S.mc!==mc||(S.marks.length&&!c.contains(S.marks[0]))){var keep=(S&&S.q===q&&S.mc===mc)?S.cur:-1;clear();S=w.__vtFind={q:q,mc:mc,cur:-1,marks:[]};
if(q){var nq=mc?q:q.toLowerCase(),tw=d.createTreeWalker(c,NodeFilter.SHOW_TEXT,null),nodes=[],n;while((n=tw.nextNode()))nodes.push(n);
for(var k=0;k<nodes.length&&S.marks.length<10000;k++){var t=nodes[k],s=t.nodeValue,hs=mc?s:s.toLowerCase(),from=0,idx,parts=[];
while((idx=hs.indexOf(nq,from))>=0){parts.push(idx);from=idx+nq.length;if(S.marks.length+parts.length>=10000)break;}if(!parts.length)continue;
var f=d.createDocumentFragment(),last=0;for(var j=0;j<parts.length;j++){if(parts[j]>last)f.appendChild(d.createTextNode(s.substring(last,parts[j])));
var mk=d.createElement('mark');mk.className='vt-find';mk.textContent=s.substr(parts[j],q.length);f.appendChild(mk);S.marks.push(mk);last=parts[j]+q.length;}
if(last<s.length)f.appendChild(d.createTextNode(s.substring(last)));t.parentNode.replaceChild(f,t);}}if(dir===2&&keep>=0)S.cur=Math.min(keep,S.marks.length-1);}
var m=S.marks;if(!m.length)return {count:0,cur:0};if(dir===1)S.cur=(S.cur+1)%m.length;else if(dir===-1)S.cur=(S.cur<=0?m.length:S.cur)-1;else if(dir===0)S.cur=0;else if(S.cur<0||S.cur>=m.length)S.cur=0;
for(var i=0;i<m.length;i++)m[i].classList.remove('vt-current');m[S.cur].classList.add('vt-current');if(dir!==2)m[S.cur].scrollIntoView({block:'center'});return {count:m.length,cur:S.cur+1};}))JS";

	const wchar_t SCRIPT_CLEAR_FIND[] = LR"JS((function(){var d=document,m=d.querySelectorAll('mark.vt-find');for(var i=0;i<m.length;i++){var p=m[i].parentNode;p.replaceChild(d.createTextNode(m[i].textContent),m[i]);p.normalize();}window.__vtFind=null;return 0;})())JS";

	const wchar_t SCRIPT_SCROLL_LINE[] = LR"JS((function(n){var els=document.querySelectorAll('#vt-content [data-line]'),a=null,al=0,b=null,bl=0;
for(var i=0;i<els.length;i++){var e=els[i];if(!e.getClientRects().length)continue;var l=+e.getAttribute('data-line');if(l<=n){if(!a||l>=al){a=e;al=l;}}else{b=e;bl=l;break;}}
function top(e){return e.getBoundingClientRect().top+window.scrollY;}var y=0;if(a){var ta=top(a);y=ta;if(b&&bl>al){var tb=top(b);if(tb>ta)y=ta+(tb-ta)*(n-al)/(bl-al);}}
window.scrollTo(0,Math.max(0,y-8));return Math.round(y);}))JS";

	const wchar_t SCRIPT_LINE_AT[] = LR"JS((function(x,y){var e=document.elementFromPoint(x,y);while(e&&e.nodeType===1&&!e.hasAttribute('data-line'))e=e.parentElement;return (e&&e.getAttribute)?(+e.getAttribute('data-line')||0):0;}))JS";

	const wchar_t SCRIPT_ANCHOR[] = LR"JS((function(a){var d=document,e=d.getElementById(a);if(!e){try{e=d.getElementById(decodeURIComponent(a));}catch(x){}}if(!e)e=d.getElementById(a.toLowerCase());
if(!e){var n=d.getElementsByName(a);e=n.length?n[0]:null;}if(e){e.scrollIntoView();return 1;}return 0;}))JS";

	const wchar_t SCRIPT_SELECT_ALL[] = LR"JS((function(){var s=window.getSelection(),r=document.createRange();r.selectNodeContents(document.getElementById('vt-content'));s.removeAllRanges();s.addRange(r);return 0;})())JS";
	const wchar_t SCRIPT_SELECTION[] = LR"JS((function(){return window.getSelection().toString();})())JS";

	bool IsDangerousFile(const std::wstring& path)
	{
		static const wchar_t* const kinds[] = { L".exe", L".com", L".scr", L".pif", L".msi", L".msp", L".lnk", L".url", L".cpl", L".hta", L".appref-ms", L".application", L".msc", L".sys", L".dll" };
		const wchar_t* ext = ::PathFindExtensionW(path.c_str());
		for (const wchar_t* k : kinds) if (_wcsicmp(ext, k) == 0) return true;
		return false;
	}
}

// ================================================================================================== toolbar

BEGIN_MESSAGE_MAP(CMarkdownToolbar, CWnd)
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_MOUSEMOVE()
	ON_WM_MOUSELEAVE()
	ON_WM_LBUTTONUP()
	ON_WM_SIZE()
	ON_REGISTERED_MESSAGE(LanguageUI::WM_CHANGED, &CMarkdownToolbar::OnLanguageChanged)
END_MESSAGE_MAP()

LRESULT CMarkdownToolbar::OnLanguageChanged(WPARAM, LPARAM)
{
	LanguageUI::RetextItems(m_items);
	Relayout();
	return 0;
}

void CMarkdownToolbar::Build()
{
	m_items =
	{
		{ ID_MARKDOWN_OPEN_SOURCE, "settings.editor", nullptr, Loc::T("markdown.open_source_ctrl_f12", L"Open Source (Ctrl+F12)"), 0 },
		{ ID_MARKDOWN_REFRESH, "file.reload", nullptr, Loc::T("markdown.refresh_f5", L"Refresh (F5)"), 0 },
		{ 0, nullptr, nullptr, nullptr, 1 },
		{ ID_MARKDOWN_OUTLINE, "dialog.outline", nullptr, Loc::T("markdown.outline_headings", L"Outline (headings)"), 0 },
		{ ID_MARKDOWN_FIND, "search.find", nullptr, Loc::T("markdown.find_ctrl_f", L"Find (Ctrl+F)"), 0 },
		{ 0, nullptr, nullptr, nullptr, 1 },
		{ ID_MARKDOWN_ZOOM_OUT, "view.zoomOut", nullptr, Loc::T("markdown.zoom_out_ctrl_minus", L"Zoom Out (Ctrl+Minus)"), 0 },
		{ ID_MARKDOWN_ZOOM_RESET, nullptr, nullptr, Loc::T("markdown.actual_size_ctrl_0", L"Actual Size (Ctrl+0)"), 2 },
		{ ID_MARKDOWN_ZOOM_IN, "view.zoomIn", nullptr, Loc::T("markdown.zoom_in_ctrl_plus", L"Zoom In (Ctrl+Plus)"), 0 },
		{ 0, nullptr, nullptr, nullptr, 1 },
		{ ID_MARKDOWN_SYNC_SCROLL, "view.syncScroll", nullptr, Loc::T("markdown.synchronize_scrolling_with_the_source", L"Synchronize Scrolling with the Source"), 0 },
		{ 0, nullptr, nullptr, nullptr, 1 },
		{ ID_MARKDOWN_PRINT, "file.print", nullptr, Loc::T("markdown.print_ctrl_p", L"Print (Ctrl+P)"), 0 },
		{ ID_MARKDOWN_EXPORT_HTML, nullptr, _T("HTML"), Loc::T("markdown.export_as_html", L"Export as HTML"), 0 },
		{ ID_MARKDOWN_EXPORT_PDF, nullptr, _T("PDF"), Loc::T("markdown.export_as_pdf", L"Export as PDF"), 0 },
		{ 0, nullptr, nullptr, nullptr, 3 },
	};
	m_font.CreatePointFont(90, _T("Segoe UI"));
	m_tips.Create(this, TTS_ALWAYSTIP);
	Relayout();
}

void CMarkdownToolbar::Relayout()
{
	CClientDC dc(this);
	CFont* pOld = dc.SelectObject(&m_font);
	const float k = dc.GetDeviceCaps(LOGPIXELSX) / 96.0f;
	m_nHeight = static_cast<int>(34 * k);
	const int button = static_cast<int>(28 * k);
	const int top = (m_nHeight - button) / 2;
	CRect rcClient;
	GetClientRect(&rcClient);
	int x = static_cast<int>(6 * k);
	for (size_t i = 0; i < m_items.size(); ++i) m_tips.DelTool(this, static_cast<UINT_PTR>(i + 1));
	for (size_t i = 0; i < m_items.size(); ++i)
	{
		Item& item = m_items[i];
		int w = button;
		if (item.nKind == 1) w = static_cast<int>(9 * k);
		else if (item.nKind == 2) w = dc.GetTextExtent(_T("300%")).cx + static_cast<int>(12 * k);
		else if (item.nKind == 3) w = (std::max)(0, static_cast<int>(rcClient.right) - x - static_cast<int>(8 * k));
		else if (item.szText) w = dc.GetTextExtent(item.szText).cx + static_cast<int>(16 * k);
		item.rect = CRect(x, top, x + w, top + button);
		if (item.szTip) m_tips.AddTool(this, item.szTip, item.rect, static_cast<UINT_PTR>(i + 1));
		x += w + static_cast<int>(2 * k);
	}
	dc.SelectObject(pOld);
	Invalidate(FALSE);
}

void CMarkdownToolbar::OnSize(UINT nType, int cx, int cy)
{
	CWnd::OnSize(nType, cx, cy);
	if (!m_items.empty()) Relayout();
}

void CMarkdownToolbar::OnPaint()
{
	CPaintDC paint(this);
	CRect rc;
	GetClientRect(&rc);
	if (rc.IsRectEmpty()) return;
	CDC dc;
	dc.CreateCompatibleDC(&paint);
	CBitmap bmp;
	bmp.CreateCompatibleBitmap(&paint, rc.Width(), rc.Height());
	CBitmap* pOldBmp = dc.SelectObject(&bmp);
	dc.FillSolidRect(&rc, BarBackground());
	dc.FillSolidRect(rc.left, rc.bottom - 1, rc.Width(), 1, BarLine());
	CFont* pOldFont = dc.SelectObject(&m_font);
	dc.SetBkMode(TRANSPARENT);
	dc.SetTextColor(BarText());
	const float k = dc.GetDeviceCaps(LOGPIXELSX) / 96.0f;
	const int iconPx = static_cast<int>(TOOLBAR_ICON * k);
	for (size_t i = 0; i < m_items.size(); ++i)
	{
		const Item& item = m_items[i];
		if (item.nKind == 1)
		{
			dc.FillSolidRect(item.rect.CenterPoint().x, item.rect.top + 4, 1, item.rect.Height() - 8, BarLine());
			continue;
		}
		if (item.nKind == 3)
		{
			dc.SetTextColor(BarSecondaryText());
			dc.DrawText(m_strStatus, CRect(item.rect), DT_SINGLELINE | DT_VCENTER | DT_RIGHT | DT_END_ELLIPSIS | DT_NOPREFIX);
			dc.SetTextColor(BarText());
			continue;
		}
		const bool bEnabled = m_pView && m_pView->IsCommandEnabled(item.nID);
		const bool bChecked = m_pView && m_pView->IsCommandChecked(item.nID);
		const bool bHot = static_cast<int>(i) == m_nHot && bEnabled;
		if (bChecked || bHot)
		{
			CBrush brush(bChecked ? BarChecked() : BarHot());
			CBrush* pOldBrush = dc.SelectObject(&brush);
			CPen pen(PS_SOLID, 1, bChecked ? BarChecked() : BarHot());
			CPen* pOldPen = dc.SelectObject(&pen);
			dc.RoundRect(item.rect, CPoint(static_cast<int>(6 * k), static_cast<int>(6 * k)));
			dc.SelectObject(pOldPen);
			dc.SelectObject(pOldBrush);
		}
		dc.SetTextColor(bEnabled ? BarText() : BarLine());
		if (item.nKind == 2)
		{
			CString s;
			s.Format(_T("%d%%"), m_pView ? static_cast<int>(m_pView->m_zoom * 100 + 0.5) : 100);
			dc.DrawText(s, CRect(item.rect), DT_SINGLELINE | DT_VCENTER | DT_CENTER);
		}
		else if (item.szIcon)
		{
			HICON hIcon = IconMgr.GetIcon(item.szIcon, iconPx, bChecked ? BarChecked() : (bHot ? BarHot() : BarBackground()));
			if (hIcon) ::DrawIconEx(dc.GetSafeHdc(), item.rect.CenterPoint().x - iconPx / 2, item.rect.CenterPoint().y - iconPx / 2, hIcon, iconPx, iconPx, 0, nullptr, DI_NORMAL);
		}
		else if (item.szText)
		{
			dc.DrawText(item.szText, CRect(item.rect), DT_SINGLELINE | DT_VCENTER | DT_CENTER);
		}
		dc.SetTextColor(BarText());
	}
	dc.SelectObject(pOldFont);
	paint.BitBlt(0, 0, rc.Width(), rc.Height(), &dc, 0, 0, SRCCOPY);
	dc.SelectObject(pOldBmp);
}

void CMarkdownToolbar::OnMouseMove(UINT nFlags, CPoint pt)
{
	int nHot = -1;
	for (size_t i = 0; i < m_items.size(); ++i)
	{
		if ((m_items[i].nKind == 0 || m_items[i].nKind == 2) && m_items[i].rect.PtInRect(pt)) nHot = static_cast<int>(i);
	}
	if (nHot != m_nHot)
	{
		m_nHot = nHot;
		Invalidate(FALSE);
		TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, m_hWnd, 0 };
		::TrackMouseEvent(&tme);
	}
	CWnd::OnMouseMove(nFlags, pt);
}

void CMarkdownToolbar::OnMouseLeave()
{
	m_nHot = -1;
	Invalidate(FALSE);
}

void CMarkdownToolbar::OnLButtonUp(UINT nFlags, CPoint pt)
{
	for (const Item& item : m_items)
	{
		if ((item.nKind != 0 && item.nKind != 2) || !item.rect.PtInRect(pt)) continue;
		if (m_pView && m_pView->IsCommandEnabled(item.nID)) m_pView->Execute(item.nID);
		break;
	}
	CWnd::OnLButtonUp(nFlags, pt);
}

BOOL CMarkdownToolbar::PreTranslateMessage(MSG* pMsg)
{
	if (m_tips.GetSafeHwnd()) m_tips.RelayEvent(pMsg);
	return CWnd::PreTranslateMessage(pMsg);
}

// ================================================================================================= find bar

BEGIN_MESSAGE_MAP(CMarkdownFindBar, CWnd)
	ON_WM_PAINT()
	ON_WM_SIZE()
	ON_WM_CTLCOLOR()
END_MESSAGE_MAP()

void CMarkdownFindBar::Relayout()
{
	CRect rc;
	GetClientRect(&rc);
	CClientDC dc(this);
	const float k = dc.GetDeviceCaps(LOGPIXELSX) / 96.0f;
	const int h = static_cast<int>(24 * k), top = (rc.Height() - h) / 2, b = static_cast<int>(28 * k);
	int x = static_cast<int>(8 * k);
	const int statusW = static_cast<int>(110 * k);
	const int editW = (std::max)(static_cast<int>(80 * k), (std::min)(static_cast<int>(360 * k), rc.Width() - x - statusW - 4 * b - static_cast<int>(24 * k)));
	m_edit.MoveWindow(x, top, editW, h); x += editW + 4;
	m_prev.MoveWindow(x, top, b, h); x += b + 2;
	m_next.MoveWindow(x, top, b, h); x += b + 6;
	m_case.MoveWindow(x, top, b, h); x += b + 6;
	m_status.MoveWindow(x, top + static_cast<int>(4 * k), statusW, h - static_cast<int>(4 * k));
	m_close.MoveWindow(rc.right - b - static_cast<int>(8 * k), top, b, h);
}

void CMarkdownFindBar::OnSize(UINT nType, int cx, int cy)
{
	CWnd::OnSize(nType, cx, cy);
	if (m_edit.GetSafeHwnd()) Relayout();
}

void CMarkdownFindBar::OnPaint()
{
	CPaintDC dc(this);
	CRect rc;
	GetClientRect(&rc);
	dc.FillSolidRect(&rc, BarBackground());
	dc.FillSolidRect(rc.left, rc.bottom - 1, rc.Width(), 1, BarLine());
}

HBRUSH CMarkdownFindBar::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor)
{
	if (nCtlColor == CTLCOLOR_STATIC)
	{
		static CBrush brush;
		static COLORREF last = CLR_INVALID;
		if (last != BarBackground()) { brush.DeleteObject(); brush.CreateSolidBrush(BarBackground()); last = BarBackground(); }
		pDC->SetBkColor(BarBackground());
		pDC->SetTextColor(BarText());
		return brush;
	}
	return CWnd::OnCtlColor(pDC, pWnd, nCtlColor);
}

BOOL CMarkdownFindBar::OnCommand(WPARAM wParam, LPARAM lParam)
{
	CString s;
	switch (LOWORD(wParam))
	{
	case IDC_FIND_EDIT:
		if (HIWORD(wParam) == EN_CHANGE)
		{
			m_edit.GetWindowText(s);
			m_pView->Find(s, m_case.GetCheck() == BST_CHECKED, 0);
		}
		return TRUE;
	case IDC_FIND_PREV: m_edit.GetWindowText(s); m_pView->Find(s, m_case.GetCheck() == BST_CHECKED, -1); return TRUE;
	case IDC_FIND_NEXT: m_edit.GetWindowText(s); m_pView->Find(s, m_case.GetCheck() == BST_CHECKED, 1); return TRUE;
	case IDC_FIND_CASE:
		m_edit.GetWindowText(s);
		m_pView->Find(s, m_case.GetCheck() == BST_CHECKED, 0);
		m_edit.SetFocus();
		return TRUE;
	case IDC_FIND_CLOSE: m_pView->ShowFindBar(false); return TRUE;
	}
	return CWnd::OnCommand(wParam, lParam);
}

// ===================================================================================================== view

struct CMarkdownView::ResourceJob
{
	std::wstring folder;
	std::string address;
	Markdown::LocalPolicy policy = Markdown::LocalPolicy::DocumentFolder;
	Markdown::LoadedFile file;
	std::atomic<bool> done{ false };
	HWND hWnd = nullptr;
	std::shared_ptr<std::atomic<bool>> closed;
};

struct CMarkdownView::PendingResource
{
	std::shared_ptr<ResourceJob> job;
	ComPtr<ICoreWebView2WebResourceRequestedEventArgs> args;
	ComPtr<ICoreWebView2Deferral> deferral;
};

IMPLEMENT_DYNCREATE(CMarkdownView, CViewBase)

BEGIN_MESSAGE_MAP(CMarkdownView, CViewBase)
	ON_WM_CREATE()
	ON_WM_DESTROY()
	ON_WM_SIZE()
	ON_WM_SETFOCUS()
	ON_WM_ERASEBKGND()
	ON_WM_PAINT()
	ON_WM_TIMER()
	ON_WM_CTLCOLOR()
	ON_MESSAGE(MarkdownPreview::WM_MARKDOWN_RENDERED, &CMarkdownView::OnRendered)
	ON_MESSAGE(MarkdownPreview::WM_MARKDOWN_RESOURCE, &CMarkdownView::OnResourceLoaded)
	ON_MESSAGE(WM_MARKDOWN_OPEN_LINKS, &CMarkdownView::OnOpenLinks)
	ON_MESSAGE(WM_MARKDOWN_KEY_COMMAND, &CMarkdownView::OnKeyCommand)
	ON_MESSAGE(WM_MARKDOWN_APP_KEY, &CMarkdownView::OnAppKey)
	ON_COMMAND_RANGE(ID_MARKDOWN_OPEN_PREVIEW, ID_MARKDOWN_SETTINGS, &CMarkdownView::OnCommandRange)
	ON_UPDATE_COMMAND_UI_RANGE(ID_MARKDOWN_OPEN_PREVIEW, ID_MARKDOWN_SETTINGS, &CMarkdownView::OnUpdateCommandRange)
	// the preview is read-only: the editing commands of the application do nothing here
	ON_UPDATE_COMMAND_UI(ID_FILE_SAVE, &CMarkdownView::OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_FILE_SAVE_AS, &CMarkdownView::OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_FILE_SAVE_A_COPY_AS, &CMarkdownView::OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_FILE_PRINT_PREVIEW, &CMarkdownView::OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_EDIT_CUT, &CMarkdownView::OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_EDIT_PASTE, &CMarkdownView::OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_EDIT_UNDO, &CMarkdownView::OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_EDIT_REDO, &CMarkdownView::OnDisableUpdate)
	ON_COMMAND(ID_EDIT_COPY, &CMarkdownView::OnEditCopy)
	ON_UPDATE_COMMAND_UI(ID_EDIT_COPY, &CMarkdownView::OnUpdateEnabled)
	ON_COMMAND(ID_EDIT_SELECT_ALL, &CMarkdownView::OnEditSelectAll)
	ON_UPDATE_COMMAND_UI(ID_EDIT_SELECT_ALL, &CMarkdownView::OnUpdateEnabled)
	ON_COMMAND(ID_QUICK_SEARCH, &CMarkdownView::OnQuickSearch)
	ON_UPDATE_COMMAND_UI(ID_QUICK_SEARCH, &CMarkdownView::OnUpdateEnabled)
	ON_COMMAND(ID_FILE_PRINT, &CMarkdownView::OnPrintCommand)
	ON_UPDATE_COMMAND_UI(ID_FILE_PRINT, &CMarkdownView::OnUpdateEnabled)
	ON_COMMAND(ID_EXPLORER_PRINT_SETUP_DLG, &CMarkdownView::OnPrintCommand)
	ON_UPDATE_COMMAND_UI(ID_EXPLORER_PRINT_SETUP_DLG, &CMarkdownView::OnUpdateEnabled)
	ON_COMMAND_EX(ID_VIEW_ZOOM_IN, &CMarkdownView::OnViewZoom)
	ON_COMMAND_EX(ID_VIEW_ZOOM_OUT, &CMarkdownView::OnViewZoom)
	ON_COMMAND_EX(ID_VIEW_ZOOM_RESET, &CMarkdownView::OnViewZoom)
	ON_UPDATE_COMMAND_UI(ID_VIEW_ZOOM_IN, &CMarkdownView::OnUpdateEnabled)
	ON_UPDATE_COMMAND_UI(ID_VIEW_ZOOM_OUT, &CMarkdownView::OnUpdateEnabled)
	ON_UPDATE_COMMAND_UI(ID_VIEW_ZOOM_RESET, &CMarkdownView::OnUpdateEnabled)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_ENCODING, &CMarkdownView::OnUpdateIndicatorEncoding)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_CURRENT_LANGUAGE, &CMarkdownView::OnUpdateIndicatorLanguage)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_CARET_INFO, &CMarkdownView::OnUpdateIndicatorCaret)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_MATCHEDS, &CMarkdownView::OnUpdateIndicatorEmpty)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_EDITOR_MODE, &CMarkdownView::OnUpdateIndicatorEmpty)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_INDENTATION, &CMarkdownView::OnUpdateIndicatorEmpty)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_EDITOR_EOL, &CMarkdownView::OnUpdateIndicatorEmpty)
	ON_BN_CLICKED(IDC_RUNTIME_BUTTON, &CMarkdownView::OnRuntimeButton)
	ON_BN_CLICKED(IDC_RETRY_BUTTON, &CMarkdownView::OnRetryButton)
	ON_REGISTERED_MESSAGE(LanguageUI::WM_CHANGED, &CMarkdownView::OnLanguageChanged)
END_MESSAGE_MAP()

LRESULT CMarkdownView::OnLanguageChanged(WPARAM, LPARAM)
{
	RefreshStatus();
	RecalcLayout();
	return 0;
}

#ifdef _DEBUG
void CMarkdownView::AssertValid() const { CViewBase::AssertValid(); }
void CMarkdownView::Dump(CDumpContext& dc) const { CViewBase::Dump(dc); }
#endif

CMarkdownView::CMarkdownView() {}

CMarkdownView::~CMarkdownView() {}

CMarkdownDoc* CMarkdownView::GetMarkdownDocument() const
{
	return dynamic_cast<CMarkdownDoc*>(m_pDocument);
}

int CMarkdownView::OnCreate(LPCREATESTRUCT lpCreateStruct)
{
	if (CViewBase::OnCreate(lpCreateStruct) == -1) return -1;
	ModifyStyle(0, WS_CLIPCHILDREN);
	m_alive = std::make_shared<bool>(true);
	m_closed = std::make_shared<std::atomic<bool>>(false);
	m_sink = std::make_shared<MarkdownPreview::Sink>();
	m_sink->hWnd = m_hWnd;
	m_bSync = AppSettingMgr.m_bMarkdownSyncScroll != FALSE;
	static unsigned s_nextId = 1;
	m_strPageUri = std::wstring(PAGE_PREFIX) + std::to_wstring(s_nextId++) + L"/";

	m_toolbar.m_pView = this;
	m_toolbar.Create(AfxRegisterWndClass(CS_HREDRAW | CS_VREDRAW, ::LoadCursor(nullptr, IDC_ARROW)), _T("MarkdownToolbar"), WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, CRect(0, 0, 10, 10), this, 1);
	m_toolbar.Build();

	m_findBar.m_pView = this;
	m_findBar.Create(AfxRegisterWndClass(0, ::LoadCursor(nullptr, IDC_ARROW)), _T("MarkdownFind"), WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, CRect(0, 0, 10, 10), this, 2);
	m_findBar.m_font.CreatePointFont(90, _T("Segoe UI"));
	m_findBar.m_edit.CreateEx(WS_EX_CLIENTEDGE, _T("EDIT"), _T(""), WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, CRect(0, 0, 10, 10), &m_findBar, IDC_FIND_EDIT);
	m_findBar.m_edit.SetCueBanner(Loc::T("markdown.find_in_preview", L"Find in preview"));
	m_findBar.m_status.Create(_T(""), WS_CHILD | WS_VISIBLE | SS_LEFT, CRect(0, 0, 10, 10), &m_findBar, IDC_FIND_STATUS);
	m_findBar.m_prev.Create(_T("\x2191"), WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 10, 10), &m_findBar, IDC_FIND_PREV);
	m_findBar.m_next.Create(_T("\x2193"), WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 10, 10), &m_findBar, IDC_FIND_NEXT);
	m_findBar.m_case.Create(_T("Aa"), WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX | BS_PUSHLIKE, CRect(0, 0, 10, 10), &m_findBar, IDC_FIND_CASE);
	m_findBar.m_close.Create(_T("\x2715"), WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 10, 10), &m_findBar, IDC_FIND_CLOSE);
	for (CWnd* pWnd : { static_cast<CWnd*>(&m_findBar.m_edit), static_cast<CWnd*>(&m_findBar.m_status), static_cast<CWnd*>(&m_findBar.m_prev),
		static_cast<CWnd*>(&m_findBar.m_next), static_cast<CWnd*>(&m_findBar.m_case), static_cast<CWnd*>(&m_findBar.m_close) }) pWnd->SetFont(&m_findBar.m_font);

	m_fontPanel.CreatePointFont(100, _T("Segoe UI"));
	m_btnRuntime.Create(Loc::T("markdown.get_the_webview2_runtime", L"Get the WebView2 Runtime"), WS_CHILD | BS_PUSHBUTTON, CRect(0, 0, 10, 10), this, IDC_RUNTIME_BUTTON);
	m_btnRetry.Create(Loc::T("common.try_again", L"Try Again"), WS_CHILD | BS_PUSHBUTTON, CRect(0, 0, 10, 10), this, IDC_RETRY_BUTTON);
	m_btnRuntime.SetFont(&m_fontPanel);
	m_btnRetry.SetFont(&m_fontPanel);
	return 0;
}

void CMarkdownView::OnInitialUpdate()
{
	CViewBase::OnInitialUpdate();
	if (CMarkdownDoc* pDoc = GetMarkdownDocument()) pDoc->SetTitle(nullptr);
	m_strCss = Markdown::BuildCss(MarkdownPreview::CurrentTheme(), MarkdownPreview::CurrentAppearance());
	RequestRender();
	CreateBrowser();
	RefreshStatus();
}

void CMarkdownView::OnDestroy()
{
	KillTimer(TIMER_RENDER);
	KillTimer(TIMER_SYNC);
	if (m_sink) m_sink->closed = true;
	if (m_closed) *m_closed = true;
	m_alive.reset();               // pending callbacks see the view is gone
	m_resources.clear();           // the requests still waiting fail (their deferrals are released)
	CloseBrowser();
	CViewBase::OnDestroy();
}

void CMarkdownView::CloseBrowser()
{
	if (m_controller) m_controller->Close();
	m_webview.Reset();
	m_controller.Reset();
	m_environment.Reset();
	m_bLoaded = false;
	m_bNavigating = false;
}

BOOL CMarkdownView::OnEraseBkgnd(CDC*) { return TRUE; }

void CMarkdownView::OnPaint()
{
	CPaintDC dc(this);
	CRect rc;
	GetClientRect(&rc);
	CRect rcBody = m_rcBrowser;
	const Markdown::ThemeColors theme = MarkdownPreview::CurrentTheme();
	dc.FillSolidRect(&rcBody, static_cast<COLORREF>(theme.background));
	if (m_state == State::Ready) return;
	CFont* pOld = dc.SelectObject(&m_fontPanel);
	dc.SetBkMode(TRANSPARENT);
	dc.SetTextColor(static_cast<COLORREF>(theme.text));
	CString s;
	if (m_state == State::Starting) s = Loc::T("markdown.preparing_the_preview", L"Preparing the preview...");
	else
	{
		CString strVersion;
		if (!MarkdownPreview::IsRuntimeInstalled(&strVersion))
			s = Loc::T("markdown.the_markdown_preview_needs_the_microsoft_edge", L"The Markdown preview needs the Microsoft Edge WebView2 Runtime, which is not installed on this computer.\n\nIt is part of Windows 11 and of most Windows 10 installations. Install it from Microsoft, then choose Try Again. The Markdown file itself is not affected: it stays open as text.");
		else
			s = Loc::F("markdown.the_preview_could_not_be_started_webview2", L"The preview could not be started (WebView2 Runtime {1}, error 0x{2}).\n\nChoose Try Again. If the problem stays, restart VinaText. The Markdown file stays open as text.", (LPCTSTR)strVersion, AfxCStringFormat(_T("%08X"), static_cast<unsigned>(m_hrFailure)));
	}
	CClientDC measure(this);
	const float k = measure.GetDeviceCaps(LOGPIXELSX) / 96.0f;
	CRect rcText(rcBody.left + static_cast<int>(32 * k), rcBody.top + static_cast<int>(32 * k), rcBody.right - static_cast<int>(32 * k), rcBody.bottom);
	dc.DrawText(s, rcText, DT_WORDBREAK | ResourceText::WrapFlag(s) | DT_NOPREFIX | DT_LEFT);
	dc.SelectObject(pOld);
}

HBRUSH CMarkdownView::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor)
{
	return CViewBase::OnCtlColor(pDC, pWnd, nCtlColor);
}

void CMarkdownView::OnSize(UINT nType, int cx, int cy)
{
	CViewBase::OnSize(nType, cx, cy);
	RecalcLayout();
}

void CMarkdownView::RecalcLayout()
{
	if (!m_toolbar.GetSafeHwnd()) return;
	CRect rc;
	GetClientRect(&rc);
	CClientDC dc(this);
	const float k = dc.GetDeviceCaps(LOGPIXELSX) / 96.0f;
	int top = m_toolbar.m_nHeight;
	m_toolbar.MoveWindow(0, 0, rc.Width(), top);
	if (m_bFindBar)
	{
		const int h = static_cast<int>(36 * k);
		m_findBar.SetWindowPos(nullptr, 0, top, rc.Width(), h, SWP_NOZORDER | SWP_SHOWWINDOW);
		top += h;
	}
	else m_findBar.ShowWindow(SW_HIDE);
	m_rcBrowser = CRect(0, top, rc.Width(), (std::max)(static_cast<int>(top), static_cast<int>(rc.bottom)));
	if (m_controller) m_controller->put_Bounds(m_rcBrowser);
	const bool bPanel = m_state == State::Failed;
	if (bPanel)
	{
		const int bw = static_cast<int>(220 * k), bh = static_cast<int>(30 * k);
		const int y = m_rcBrowser.top + static_cast<int>(150 * k);
		const int x = m_rcBrowser.left + static_cast<int>(32 * k);
		m_btnRuntime.SetWindowPos(nullptr, x, y, bw, bh, SWP_NOZORDER | SWP_SHOWWINDOW);
		m_btnRetry.SetWindowPos(nullptr, x + bw + static_cast<int>(8 * k), y, static_cast<int>(120 * k), bh, SWP_NOZORDER | SWP_SHOWWINDOW);
	}
	else
	{
		m_btnRuntime.ShowWindow(SW_HIDE);
		m_btnRetry.ShowWindow(SW_HIDE);
	}
	Invalidate(FALSE);
}

void CMarkdownView::OnSetFocus(CWnd* pOldWnd)
{
	CViewBase::OnSetFocus(pOldWnd);
	if (m_controller) m_controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
}

void CMarkdownView::OnActivateView(BOOL bActivate, CView* pActivateView, CView* pDeactiveView)
{
	CViewBase::OnActivateView(bActivate, pActivateView, pDeactiveView);
	if (!bActivate || pActivateView != this) return;
	// the place of the source the user was reading
	CMarkdownDoc* pDoc = GetMarkdownDocument();
	CEditorDoc* pSource = pDoc ? pDoc->GetSource() : nullptr;
	if (pSource && m_bSync && MarkdownPreview::IsAliveDocument(pSource))
	{
		CEditorView* pView = pSource->GetEditorView();
		CEditorCtrl* pEditor = pView ? pView->GetEditorCtrl() : nullptr;
		if (pEditor && pEditor->GetSafeHwnd())
		{
			const auto nVisible = pEditor->DoCommand(SCI_GETFIRSTVISIBLELINE);
			const int nLine = static_cast<int>(pEditor->DoCommand(SCI_DOCLINEFROMVISIBLE, nVisible)) + 1;
			if (nLine != m_nSourceLine) OnSourceScrolled(nLine);
		}
	}
}

// ------------------------------------------------------------------------------------------------ rendering

std::string CMarkdownView::ReadSavedFile() const
{
	CMarkdownDoc* pDoc = GetMarkdownDocument();
	const CString strPath = pDoc ? pDoc->GetSourcePath() : CString();
	if (strPath.IsEmpty()) return std::string();
	HANDLE h = ::CreateFile(strPath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
	if (h == INVALID_HANDLE_VALUE) return std::string();
	LARGE_INTEGER size = {};
	std::string data;
	if (::GetFileSizeEx(h, &size) && size.QuadPart < 512ll * 1024 * 1024)
	{
		data.resize(static_cast<size_t>(size.QuadPart));
		DWORD read = 0;
		size_t done = 0;
		while (done < data.size() && ::ReadFile(h, &data[done], static_cast<DWORD>((std::min)(data.size() - done, static_cast<size_t>(1u << 24))), &read, nullptr) && read) done += read;
		data.resize(done);
	}
	::CloseHandle(h);
	// UTF-16 files with a byte order mark; other files are read as UTF-8 (or the ANSI code page when they are not UTF-8)
	if (data.size() >= 2 && static_cast<unsigned char>(data[0]) == 0xFF && static_cast<unsigned char>(data[1]) == 0xFE)
		return Utf8(std::wstring(reinterpret_cast<const wchar_t*>(data.data() + 2), (data.size() - 2) / 2));
	if (!data.empty() && ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, data.data(), static_cast<int>(data.size()), nullptr, 0) == 0)
	{
		const int n = ::MultiByteToWideChar(CP_ACP, 0, data.data(), static_cast<int>(data.size()), nullptr, 0);
		std::wstring wide(n > 0 ? n : 0, L'\0');
		if (n > 0) ::MultiByteToWideChar(CP_ACP, 0, data.data(), static_cast<int>(data.size()), &wide[0], n);
		return Utf8(wide);
	}
	return data;
}

void CMarkdownView::RequestRender()
{
	KillTimer(TIMER_RENDER);
	m_bRenderPending = false;
	m_bStale = false;
	CMarkdownDoc* pDoc = GetMarkdownDocument();
	if (!pDoc) return;
	MarkdownPreview::Job job;
	CEditorDoc* pSource = pDoc->GetSource();
	if (pSource && MarkdownPreview::IsAliveDocument(pSource)) job.markdown = MarkdownPreview::SourceText(pSource);
	else job.markdown = ReadSavedFile();
	job.sink = m_sink;
	job.generation = ++m_nGeneration;
	m_options = MarkdownPreview::CurrentOptions();
	job.options = m_options;
	if (job.options.highlight) job.highlight = MarkdownPreview::CurrentHighlight();
	MarkdownPreview::Submit(std::move(job));
}

LRESULT CMarkdownView::OnRendered(WPARAM, LPARAM)
{
	std::unique_ptr<MarkdownPreview::RenderOutput> out;
	{
		std::lock_guard<std::mutex> lock(m_sink->mutex);
		out = std::move(m_sink->output);
	}
	if (out && out->generation > m_nAppliedGeneration) ApplyRender(std::move(out));
	return 0;
}

void CMarkdownView::ApplyRender(std::unique_ptr<MarkdownPreview::RenderOutput> out)
{
	m_nAppliedGeneration = out->generation;
	m_dLastRenderMs = out->milliseconds;
	m_nLastSourceBytes = out->sourceBytes;
	m_strBody = std::move(out->result.body);
	m_strCodeCss = std::move(out->result.codeCss);
	m_outline = std::move(out->result.outline);
	m_nBlockedImages = out->result.blockedImages;
	m_nBlockedLinks = out->result.blockedLinks;
	if (!out->result.ok) m_strBody = "<p class=\"md-error\">" + Loc::U("markdown.the_document_could_not_be_shown", L"The document could not be shown.") + "</p>";
	m_bHaveContent = true;
	if (m_state == State::Ready)
	{
		if (!m_bNavigating && !m_bLoaded) Navigate();
		else if (m_bNavigating) m_bUpdateAfterLoad = true;
		else UpdatePage(false);
	}
	RefreshStatus();
}

std::string CMarkdownView::BuildPage()
{
	CMarkdownDoc* pDoc = GetMarkdownDocument();
	const std::string title = Utf8(pDoc ? pDoc->GetSourceName() : CString(_T("Markdown")));
	return Markdown::BuildPage(title, m_strCss, m_strCodeCss, m_strBody, Markdown::BuildCsp(m_options));
}

void CMarkdownView::UpdatePage(bool bStyle)
{
	if (!m_webview || !m_bLoaded) return;
	if (m_strBody.size() > MAX_SCRIPT_UPDATE)
	{
		// very large documents: loading the page again is cheaper than one huge script
		m_bUpdateAfterLoad = false;
		Navigate();
		return;
	}
	CMarkdownDoc* pDoc = GetMarkdownDocument();
	std::wstring script = SCRIPT_UPDATE;
	script += L"(" + Js(m_strBody) + L"," + Js(m_strCodeCss) + L"," + (bStyle ? Js(m_strCss) : std::wstring(L"null")) + L"," + Js(pDoc ? pDoc->GetSourceName() : CString()) + L")";
	std::weak_ptr<bool> alive = m_alive;
	RunScript(script, [this, alive](const std::wstring&)
	{
		if (alive.expired()) return;
		if (m_bFindBar && !m_strFind.IsEmpty()) Find(m_strFind, m_bMatchCase, 2);
	});
}

void CMarkdownView::RefreshStatus()
{
	CMarkdownDoc* pDoc = GetMarkdownDocument();
	CString s;
	if (pDoc && !pDoc->GetSource()) s = pDoc->GetSourcePath().IsEmpty() ? Loc::T("markdown.the_source_was_closed", L"The source was closed") : Loc::T("markdown.the_source_is_closed_showing_the_saved_file", L"The source is closed: showing the saved file");
	else if (m_bStale) s = Loc::T("markdown.the_source_changed_press_f5_to_update", L"The source changed: press F5 to update");
	if (m_nBlockedImages > 0)
	{
		CString t;
		t = Loc::F("markdown.images_not_loaded", L"{1} {1|image|images} not loaded", m_nBlockedImages);
		s = s.IsEmpty() ? t : s + _T("   ") + t;
	}
	m_toolbar.SetStatus(s);
	m_toolbar.Invalidate(FALSE);
}

// --------------------------------------------------------------------------------------- source notifications

void CMarkdownView::OnSourceModified()
{
	if (!AppSettingMgr.m_bMarkdownLivePreview)
	{
		if (!m_bStale) { m_bStale = true; RefreshStatus(); }
		return;
	}
	// a slow render (very large document) stretches the delay so typing stays fluent
	UINT nDelay = static_cast<UINT>((std::max)(50, (std::min)(3000, AppSettingMgr.m_nMarkdownPreviewDelay)));
	if (m_dLastRenderMs > nDelay) nDelay = static_cast<UINT>((std::min)(3000.0, m_dLastRenderMs * 1.5));
	m_bRenderPending = true;
	SetTimer(TIMER_RENDER, nDelay, nullptr);
}

void CMarkdownView::OnSourceScrolled(int nLine)
{
	m_nSourceLine = nLine;
	if (!m_bSync) return;
	m_nPendingLine = nLine;
	SetTimer(TIMER_SYNC, 40, nullptr);
}

void CMarkdownView::OnSourceInfoChanged(bool bSaved)
{
	if (CMarkdownDoc* pDoc = GetMarkdownDocument()) pDoc->SetTitle(nullptr);
	if (bSaved && (m_bStale || !AppSettingMgr.m_bMarkdownLivePreview)) RequestRender();
	else if (!bSaved) RequestRender();   // another folder: relative images and links change
	RefreshStatus();
}

void CMarkdownView::OnSourceClosed()
{
	CMarkdownDoc* pDoc = GetMarkdownDocument();
	if (pDoc && pDoc->GetSourcePath().IsEmpty())
	{
		// nothing to come back to: the preview of an unsaved document closes with it
		if (CFrameWnd* pFrame = GetParentFrame()) pFrame->PostMessage(WM_CLOSE);
		return;
	}
	KillTimer(TIMER_RENDER);
	m_bRenderPending = false;
	RefreshStatus();
}

void CMarkdownView::OnSettingsChanged()
{
	m_bSync = AppSettingMgr.m_bMarkdownSyncScroll != FALSE;
	m_strCss = Markdown::BuildCss(MarkdownPreview::CurrentTheme(), MarkdownPreview::CurrentAppearance());
	if (m_controller)
	{
		ComPtr<ICoreWebView2Controller2> controller2;
		if (SUCCEEDED(m_controller.As(&controller2)))
		{
			const COLORREF back = static_cast<COLORREF>(MarkdownPreview::CurrentTheme().background);
			controller2->put_DefaultBackgroundColor({ 255, GetRValue(back), GetGValue(back), GetBValue(back) });
		}
	}
	const Markdown::Options options = MarkdownPreview::CurrentOptions();
	const bool bCspChanged = options.allowRemoteImages != m_options.allowRemoteImages;
	if (bCspChanged && m_bLoaded) m_bLoaded = false;   // the policy of the page changes: load it again with the next render
	UpdatePage(true);
	RequestRender();   // options, highlighting colors
	m_toolbar.Invalidate(FALSE);
	m_findBar.Invalidate();
	Invalidate(FALSE);
}

void CMarkdownView::ScrollToAnchorWhenReady(const std::string& anchor)
{
	if (m_bLoaded && !m_bNavigating) ScrollToAnchor(anchor);
	else m_strPendingAnchor = anchor;
}

void CMarkdownView::OnTimer(UINT_PTR nIDEvent)
{
	if (nIDEvent == TIMER_RENDER)
	{
		KillTimer(TIMER_RENDER);
		if (m_bRenderPending) RequestRender();
		return;
	}
	if (nIDEvent == TIMER_SYNC)
	{
		KillTimer(TIMER_SYNC);
		if (m_nPendingLine > 0 && m_bLoaded && !m_bNavigating) { ScrollToLine(m_nPendingLine); m_nPendingLine = 0; }
		return;
	}
	CViewBase::OnTimer(nIDEvent);
}

// ------------------------------------------------------------------------------------------------- browser

void CMarkdownView::CreateBrowser()
{
	m_state = State::Starting;
	m_hrFailure = S_OK;
	RecalcLayout();
	std::weak_ptr<bool> alive = m_alive;
	MarkdownPreview::GetEnvironment([this, alive](HRESULT hr, ICoreWebView2Environment* pEnvironment)
	{
		if (alive.expired()) return;
		OnEnvironmentReady(hr, pEnvironment);
	});
}

void CMarkdownView::ShowFallback(HRESULT hr)
{
	CloseBrowser();
	m_state = State::Failed;
	m_hrFailure = hr;
	Log::Writef(Log::Level::Warning, Log::Component::Markdown, _T("The preview could not start WebView2 (0x%08X)"), static_cast<unsigned>(hr));
	RecalcLayout();
	Invalidate();
}

void CMarkdownView::OnEnvironmentReady(HRESULT hr, ICoreWebView2Environment* pEnvironment)
{
	if (FAILED(hr) || !pEnvironment) { ShowFallback(FAILED(hr) ? hr : E_FAIL); return; }
	m_environment = pEnvironment;
	std::weak_ptr<bool> alive = m_alive;
	const HRESULT hrCreate = pEnvironment->CreateCoreWebView2Controller(m_hWnd, Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
		[this, alive](HRESULT result, ICoreWebView2Controller* pController) -> HRESULT
	{
		if (alive.expired())
		{
			if (pController) pController->Close();   // the tab was closed meanwhile
			return S_OK;
		}
		OnControllerReady(result, pController);
		return S_OK;
	}).Get());
	if (FAILED(hrCreate)) ShowFallback(hrCreate);
}

void CMarkdownView::OnControllerReady(HRESULT hr, ICoreWebView2Controller* pController)
{
	if (FAILED(hr) || !pController) { ShowFallback(FAILED(hr) ? hr : E_FAIL); return; }
	m_controller = pController;
	if (FAILED(m_controller->get_CoreWebView2(&m_webview)) || !m_webview) { ShowFallback(E_NOINTERFACE); return; }

	// ---- settings: a document viewer, not a browser
	ComPtr<ICoreWebView2Settings> settings;
	if (SUCCEEDED(m_webview->get_Settings(&settings)))
	{
		settings->put_IsScriptEnabled(FALSE);
		settings->put_IsWebMessageEnabled(FALSE);
		settings->put_AreHostObjectsAllowed(FALSE);
		settings->put_AreDefaultScriptDialogsEnabled(FALSE);
		settings->put_AreDevToolsEnabled(FALSE);
		settings->put_IsStatusBarEnabled(FALSE);
		settings->put_IsZoomControlEnabled(TRUE);   // Ctrl+mouse wheel; the zoom is kept in step below (pinch zoom stays off)
		settings->put_IsBuiltInErrorPageEnabled(FALSE);
		ComPtr<ICoreWebView2Settings3> s3;
		if (SUCCEEDED(settings.As(&s3))) s3->put_AreBrowserAcceleratorKeysEnabled(FALSE);
		ComPtr<ICoreWebView2Settings4> s4;
		if (SUCCEEDED(settings.As(&s4))) { s4->put_IsPasswordAutosaveEnabled(FALSE); s4->put_IsGeneralAutofillEnabled(FALSE); }
		ComPtr<ICoreWebView2Settings5> s5;
		if (SUCCEEDED(settings.As(&s5))) s5->put_IsPinchZoomEnabled(FALSE);
		ComPtr<ICoreWebView2Settings6> s6;
		if (SUCCEEDED(settings.As(&s6))) s6->put_IsSwipeNavigationEnabled(FALSE);
		ComPtr<ICoreWebView2Settings8> s8;
		if (SUCCEEDED(settings.As(&s8))) s8->put_IsReputationCheckingRequired(FALSE);
	}
	ComPtr<ICoreWebView2Controller2> controller2;
	if (SUCCEEDED(m_controller.As(&controller2)))
	{
		const COLORREF back = static_cast<COLORREF>(MarkdownPreview::CurrentTheme().background);
		controller2->put_DefaultBackgroundColor({ 255, GetRValue(back), GetGValue(back), GetBValue(back) });
	}

	std::weak_ptr<bool> alive = m_alive;
	EventRegistrationToken token;

	// ---- the page and its images come from this view
	// every request of the page passes here (the CSP is the first barrier, this the second): only the preview's
	// own addresses are answered, and web images only when the setting allows them
	m_webview->AddWebResourceRequestedFilter(L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
	m_webview->add_WebResourceRequested(Callback<ICoreWebView2WebResourceRequestedEventHandler>(
		[this, alive](ICoreWebView2*, ICoreWebView2WebResourceRequestedEventArgs* args) -> HRESULT
	{
		if (alive.expired()) return S_OK;
		ComPtr<ICoreWebView2WebResourceRequest> request;
		LPWSTR uri = nullptr;
		if (FAILED(args->get_Request(&request)) || FAILED(request->get_Uri(&uri))) return S_OK;
		const std::wstring u = TakeString(uri);
		if (IsPageUri(u)) ServePage(args);
		else if (StartsWith(u, RESOURCE_PREFIX)) ServeImage(args, u);
		else if (StartsWith(u, L"https://vinatext.md/")) Respond(args, 404, std::string(), L"text/plain", L"");
		else
		{
			COREWEBVIEW2_WEB_RESOURCE_CONTEXT context = COREWEBVIEW2_WEB_RESOURCE_CONTEXT_OTHER;
			args->get_ResourceContext(&context);
			const bool bWebImage = context == COREWEBVIEW2_WEB_RESOURCE_CONTEXT_IMAGE && (StartsWith(u, L"https://") || StartsWith(u, L"http://"));
			if (!(bWebImage && m_options.allowRemoteImages))
			{
				++m_nBlockedRequests;
				Respond(args, 403, std::string(), L"text/plain", L"");
			}
		}
		return S_OK;
	}).Get(), &token);

	// ---- no navigation away from the page: links are opened by VinaText or the browser
	m_webview->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
		[this, alive](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args) -> HRESULT
	{
		if (alive.expired()) return S_OK;
		LPWSTR uri = nullptr;
		args->get_Uri(&uri);
		const std::wstring u = TakeString(uri);
		if (IsPageUri(u)) return S_OK;
		args->put_Cancel(TRUE);
		BOOL bUser = FALSE;
		args->get_IsUserInitiated(&bUser);
		m_links.push_back({ u, bUser != FALSE });
		PostMessage(WM_MARKDOWN_OPEN_LINKS);
		return S_OK;
	}).Get(), &token);
	m_webview->add_FrameNavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
		[](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args) -> HRESULT
	{
		args->put_Cancel(TRUE);   // the page has no frames: nothing may load one
		return S_OK;
	}).Get(), &token);
	m_webview->add_NavigationCompleted(Callback<ICoreWebView2NavigationCompletedEventHandler>(
		[this, alive](ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs* args) -> HRESULT
	{
		if (alive.expired()) return S_OK;
		BOOL bSuccess = FALSE;
		args->get_IsSuccess(&bSuccess);
		m_bNavigating = false;
		m_bLoaded = bSuccess != FALSE;
		m_toolbar.Invalidate(FALSE);   // Print, Export as PDF, Find... are enabled once the page is loaded: draw them so now, not at the next hover
		if (!m_bLoaded)
		{
			COREWEBVIEW2_WEB_ERROR_STATUS status = COREWEBVIEW2_WEB_ERROR_STATUS_UNKNOWN;
			args->get_WebErrorStatus(&status);
			Log::Writef(Log::Level::Warning, Log::Component::Markdown, _T("The preview page did not load (status %d)"), static_cast<int>(status));
			return S_OK;
		}
		if (m_bUpdateAfterLoad) { m_bUpdateAfterLoad = false; UpdatePage(true); }
		if (!m_strPendingAnchor.empty()) { ScrollToAnchor(m_strPendingAnchor); m_strPendingAnchor.clear(); }
		else if (m_nPendingLine > 0 || (m_bSync && m_nSourceLine > 1)) { ScrollToLine(m_nPendingLine > 0 ? m_nPendingLine : m_nSourceLine); m_nPendingLine = 0; }
		if (m_bFindBar && !m_strFind.IsEmpty()) Find(m_strFind, m_bMatchCase, 2);
		return S_OK;
	}).Get(), &token);

	// ---- no new windows, downloads or permissions
	m_webview->add_NewWindowRequested(Callback<ICoreWebView2NewWindowRequestedEventHandler>(
		[this, alive](ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* args) -> HRESULT
	{
		args->put_Handled(TRUE);   // no new window is created
		if (alive.expired()) return S_OK;
		LPWSTR uri = nullptr;
		BOOL bUser = FALSE;
		args->get_Uri(&uri);
		args->get_IsUserInitiated(&bUser);
		m_links.push_back({ TakeString(uri), bUser != FALSE });   // Ctrl+click and middle click: the same as a click
		PostMessage(WM_MARKDOWN_OPEN_LINKS);
		return S_OK;
	}).Get(), &token);
	m_webview->add_PermissionRequested(Callback<ICoreWebView2PermissionRequestedEventHandler>(
		[](ICoreWebView2*, ICoreWebView2PermissionRequestedEventArgs* args) -> HRESULT
	{
		args->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY);
		return S_OK;
	}).Get(), &token);
	ComPtr<ICoreWebView2_4> webview4;
	if (SUCCEEDED(m_webview.As(&webview4)))
	{
		webview4->add_DownloadStarting(Callback<ICoreWebView2DownloadStartingEventHandler>(
			[](ICoreWebView2*, ICoreWebView2DownloadStartingEventArgs* args) -> HRESULT
		{
			args->put_Cancel(TRUE);
			args->put_Handled(TRUE);
			return S_OK;
		}).Get(), &token);
	}

	// ---- context menu of VinaText
	ComPtr<ICoreWebView2_11> webview11;
	if (SUCCEEDED(m_webview.As(&webview11)))
	{
		webview11->add_ContextMenuRequested(Callback<ICoreWebView2ContextMenuRequestedEventHandler>(
			[this, alive](ICoreWebView2*, ICoreWebView2ContextMenuRequestedEventArgs* args) -> HRESULT
		{
			if (alive.expired()) return S_OK;
			ShowContextMenu(args);
			return S_OK;
		}).Get(), &token);
	}
	else if (settings) settings->put_AreDefaultContextMenusEnabled(FALSE);   // no menu rather than the browser menu

	// ---- keys: the shortcuts of the preview, then those of the application
	m_controller->add_AcceleratorKeyPressed(Callback<ICoreWebView2AcceleratorKeyPressedEventHandler>(
		[this, alive](ICoreWebView2Controller*, ICoreWebView2AcceleratorKeyPressedEventArgs* args) -> HRESULT
	{
		if (alive.expired()) return S_OK;
		OnBrowserKey(args);
		return S_OK;
	}).Get(), &token);

	// ---- the browser or the page process ended: start again
	m_webview->add_ProcessFailed(Callback<ICoreWebView2ProcessFailedEventHandler>(
		[this, alive](ICoreWebView2*, ICoreWebView2ProcessFailedEventArgs* args) -> HRESULT
	{
		if (alive.expired()) return S_OK;
		COREWEBVIEW2_PROCESS_FAILED_KIND kind = COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED;
		args->get_ProcessFailedKind(&kind);
		Log::Writef(Log::Level::Warning, Log::Component::Markdown, _T("A WebView2 process of the preview ended (kind %d)"), static_cast<int>(kind));
		if (kind == COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED)
		{
			PostMessage(WM_COMMAND, IDC_RETRY_BUTTON);
		}
		else if (kind == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED || kind == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_UNRESPONSIVE)
		{
			m_bLoaded = false;
			m_bNavigating = false;
			if (m_bHaveContent) Navigate();
		}
		return S_OK;
	}).Get(), &token);

	// Ctrl+mouse wheel zooms the page: the preview's zoom (toolbar, commands, limits) follows it
	m_controller->add_ZoomFactorChanged(Callback<ICoreWebView2ZoomFactorChangedEventHandler>(
		[this, alive](ICoreWebView2Controller* controller, IUnknown*) -> HRESULT
	{
		if (alive.expired()) return S_OK;
		double zoom = 1.0;
		controller->get_ZoomFactor(&zoom);
		OnPageZoomChanged(zoom);
		return S_OK;
	}).Get(), &token);
	m_controller->put_ZoomFactor(m_zoom);
	m_controller->put_Bounds(m_rcBrowser);
	m_controller->put_IsVisible(TRUE);
	m_state = State::Ready;
	RecalcLayout();
	m_toolbar.Invalidate(FALSE);   // the zoom buttons are enabled from now on
	if (m_bHaveContent) Navigate();
	if (::GetFocus() == m_hWnd) m_controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
}

void CMarkdownView::Navigate()
{
	if (!m_webview) return;
	m_strServedPage = BuildPage();
	m_bLoaded = false;
	m_bNavigating = true;
	if (m_toolbar.GetSafeHwnd()) m_toolbar.Invalidate(FALSE);   // the page commands are off until it is loaded again
	m_webview->Navigate(m_strPageUri.c_str());
}

bool CMarkdownView::IsPageUri(const std::wstring& uri) const
{
	if (uri.size() < m_strPageUri.size() || _wcsnicmp(uri.c_str(), m_strPageUri.c_str(), m_strPageUri.size()) != 0) return false;
	return uri.size() == m_strPageUri.size() || uri[m_strPageUri.size()] == L'#';
}

void CMarkdownView::Respond(ICoreWebView2WebResourceRequestedEventArgs* args, int nStatus, const std::string& data, const std::wstring& contentType, const std::wstring& extraHeaders)
{
	if (!m_environment || !args) return;
	ComPtr<IStream> stream;
	stream.Attach(::SHCreateMemStream(reinterpret_cast<const BYTE*>(data.data()), static_cast<UINT>(data.size())));
	std::wstring headers = L"Content-Type: " + std::wstring(contentType) + L"\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nReferrer-Policy: no-referrer";
	if (!extraHeaders.empty()) headers += L"\r\n" + extraHeaders;
	const wchar_t* reason = nStatus == 200 ? L"OK" : nStatus == 403 ? L"Forbidden" : nStatus == 413 ? L"Too Large" : L"Not Found";
	ComPtr<ICoreWebView2WebResourceResponse> response;
	if (SUCCEEDED(m_environment->CreateWebResourceResponse(stream.Get(), nStatus, reason, headers.c_str(), &response))) args->put_Response(response.Get());
}

void CMarkdownView::ServePage(ICoreWebView2WebResourceRequestedEventArgs* args)
{
	Respond(args, 200, m_strServedPage, L"text/html; charset=utf-8", L"Content-Security-Policy: " + Wide(Markdown::BuildCsp(m_options)));
}

void CMarkdownView::ServeImage(ICoreWebView2WebResourceRequestedEventArgs* args, const std::wstring& uri)
{
	// read on a pool thread; the request waits (deferral) and is answered on this thread
	CMarkdownDoc* pDoc = GetMarkdownDocument();
	auto job = std::make_shared<ResourceJob>();
	std::wstring encoded = uri.substr(wcslen(RESOURCE_PREFIX));
	const size_t query = encoded.find_first_of(L"?#");
	if (query != std::wstring::npos) encoded.resize(query);
	job->address = Markdown::PercentDecode(Utf8(encoded));
	job->folder = pDoc ? std::wstring(pDoc->GetSourceFolder().GetString()) : std::wstring();
	job->policy = MarkdownPreview::CurrentLocalPolicy();
	job->hWnd = m_hWnd;
	job->closed = m_closed;
	auto pending = std::make_shared<PendingResource>();
	pending->job = job;
	pending->args = args;
	if (FAILED(args->GetDeferral(&pending->deferral))) return;
	m_resources.push_back(pending);
	auto* pJob = new std::shared_ptr<ResourceJob>(job);
	auto work = [](PTP_CALLBACK_INSTANCE, PVOID context)
	{
		std::unique_ptr<std::shared_ptr<ResourceJob>> holder(static_cast<std::shared_ptr<ResourceJob>*>(context));
		ResourceJob& j = **holder;
		j.file = Markdown::LoadImageFile(j.folder, j.address, j.policy, MAX_IMAGE_BYTES);
		j.done = true;
		if (!*j.closed) ::PostMessage(j.hWnd, MarkdownPreview::WM_MARKDOWN_RESOURCE, 0, 0);
	};
	if (!::TrySubmitThreadpoolCallback(work, pJob, nullptr)) work(nullptr, pJob);
}

LRESULT CMarkdownView::OnResourceLoaded(WPARAM, LPARAM)
{
	for (auto it = m_resources.begin(); it != m_resources.end();)
	{
		PendingResource& p = **it;
		if (!p.job->done) { ++it; continue; }
		const Markdown::LoadedFile& f = p.job->file;
		if (f.status != 200)
			Log::Writef(Log::Level::Debug, Log::Component::Markdown, _T("Preview image not shown (%d, %s)"), f.status, static_cast<LPCTSTR>(CString(f.reason.c_str())));
		std::wstring extra;
		if (f.contentType == L"image/svg+xml") extra = L"Content-Security-Policy: default-src 'none'; style-src 'unsafe-inline'; img-src data:";
		Respond(p.args.Get(), f.status, f.data, f.status == 200 ? f.contentType : std::wstring(L"text/plain"), extra);
		p.deferral->Complete();
		it = m_resources.erase(it);
	}
	return 0;
}

// --------------------------------------------------------------------------------------------------- links

LRESULT CMarkdownView::OnOpenLinks(WPARAM, LPARAM)
{
	while (!m_links.empty())
	{
		const auto link = m_links.front();
		m_links.pop_front();
		HandleLink(link.first, link.second);
	}
	return 0;
}

bool CMarkdownView::DryRun(const std::wstring& decision)
{
	// Debug builds only: the link tests record what would happen instead of opening anything
#ifdef _DEBUG
	if (m_bTestDryRun) { m_strTestDecisions += decision + L"\n"; return true; }
#endif
	UNREFERENCED_PARAMETER(decision);
	return false;
}

void CMarkdownView::HandleLink(const std::wstring& uri, bool bUserInitiated)
{
	if (!bUserInitiated)
	{
		++m_nBlockedNavigations;
		DryRun(L"blocked " + uri);
		Log::Write(Log::Level::Debug, Log::Component::Markdown, L"A navigation the user did not start was blocked");
		return;
	}
	if (StartsWith(uri, LINK_PREFIX))
	{
		std::wstring encoded = uri.substr(wcslen(LINK_PREFIX));
		OpenLocalLink(Markdown::PercentDecode(Utf8(encoded)));
		return;
	}
	if (StartsWith(uri, L"https://") || StartsWith(uri, L"http://") || StartsWith(uri, L"mailto:"))
	{
		if (StartsWith(uri, L"https://vinatext.md/")) { DryRun(L"ignored " + uri); return; }   // an address of the preview itself
		if (DryRun(L"browser " + uri)) return;
		::ShellExecuteW(m_hWnd, L"open", uri.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
		return;
	}
	if (DryRun(L"refused " + uri)) return;
	Msg::Show("Markdown.Link.NotAllowed", { { L"reason", CString(Loc::T("markdown.only_web_email_and_local_file_links_are", L"Only web, email and local file links are opened.")) }, { L"link", CString(uri.c_str()) } });
}

void CMarkdownView::OpenLocalLink(const std::string& address)
{
	if (!address.empty() && address[0] == '#')
	{
		if (DryRun(L"anchor " + Wide(address))) return;
		ScrollToAnchor(Markdown::PercentDecode(address.substr(1)));
		return;
	}
	CMarkdownDoc* pDoc = GetMarkdownDocument();
	if (!pDoc) return;
	const Markdown::LocalPath p = Markdown::ResolveLocalPath(std::wstring(pDoc->GetSourceFolder().GetString()), address, Markdown::LocalPolicy::AnyLocal, false);
	const CString strLink(Wide(address).c_str());
	if (!p.ok)
	{
		if (DryRun((p.missing ? L"missing " : L"refused ") + Wide(address))) return;
		if (p.missing) Msg::Show("Markdown.Link.NotFound", { { L"file", CString(p.path.c_str()) } });
		else Msg::Show("Markdown.Link.NotAllowed", { { L"reason", CString(Wide(p.reason).c_str()) }, { L"link", strLink } });
		return;
	}
	if (p.directory)
	{
		if (DryRun(L"refused " + Wide(address))) return;
		Msg::Show("Markdown.Link.NotAllowed", { { L"reason", CString(Loc::T("markdown.folders_are_not_opened_from_the_preview", L"Folders are not opened from the preview.")) }, { L"link", strLink } });
		return;
	}
	if (IsDangerousFile(p.path))
	{
		if (DryRun(L"refused " + Wide(address))) return;
		Msg::Show("Markdown.Link.NotAllowed", { { L"reason", CString(Loc::T("markdown.programs_and_shortcuts_are_not_started_from", L"Programs and shortcuts are not started from the preview.")) }, { L"link", strLink } });
		return;
	}
	if (!pDoc->GetSourcePath().IsEmpty() && pDoc->GetSourcePath().CompareNoCase(p.path.c_str()) == 0)
	{
		if (DryRun(L"anchor #" + Wide(p.fragment))) return;
		if (!p.fragment.empty()) ScrollToAnchor(p.fragment);
		return;
	}
	if (DryRun(L"open " + p.path + (p.fragment.empty() ? L"" : L"#" + Wide(p.fragment)))) return;
	CDocument* pOpened = AfxGetApp()->OpenDocumentFile(p.path.c_str());
	CEditorDoc* pEditorDoc = dynamic_cast<CEditorDoc*>(pOpened);
	if (pEditorDoc && MarkdownPreview::IsMarkdownPath(pEditorDoc->GetPathName()))
	{
		// another Markdown document: show its preview, at the heading the link names
		if (CMarkdownDoc* pPreview = MarkdownPreview::OpenPreview(pEditorDoc))
			if (!p.fragment.empty())
				if (CMarkdownView* pView = pPreview->GetPreviewView()) pView->ScrollToAnchorWhenReady(p.fragment);
	}
}

void CMarkdownView::ScrollToAnchor(const std::string& anchor)
{
	RunScript(std::wstring(SCRIPT_ANCHOR) + L"(" + Js(anchor) + L")");
}

void CMarkdownView::ScrollToLine(int nLine)
{
	RunScript(std::wstring(SCRIPT_SCROLL_LINE) + L"(" + std::to_wstring(nLine) + L")");
}

void CMarkdownView::RunScript(const std::wstring& script, std::function<void(const std::wstring& json)> done)
{
	if (!m_webview) return;
	m_webview->ExecuteScript(script.c_str(), Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
		[done](HRESULT hr, LPCWSTR result) -> HRESULT
	{
		if (done) done(SUCCEEDED(hr) && result ? std::wstring(result) : std::wstring());
		return S_OK;
	}).Get());
}

// -------------------------------------------------------------------------------------------- context menu

void CMarkdownView::ShowContextMenu(ICoreWebView2ContextMenuRequestedEventArgs* args)
{
	args->put_Handled(TRUE);
	ComPtr<ICoreWebView2ContextMenuTarget> target;
	BOOL bLink = FALSE, bSelection = FALSE;
	std::wstring link, selection;
	if (SUCCEEDED(args->get_ContextMenuTarget(&target)) && target)
	{
		target->get_HasLinkUri(&bLink);
		target->get_HasSelection(&bSelection);
		LPWSTR p = nullptr;
		if (bLink && SUCCEEDED(target->get_LinkUri(&p))) link = TakeString(p);
		p = nullptr;
		if (bSelection && SUCCEEDED(target->get_SelectionText(&p))) selection = TakeString(p);
	}
	POINT pt = {};
	args->get_Location(&pt);
	enum { CMD_COPY = 1, CMD_SELECT_ALL, CMD_FIND, CMD_OPEN_LINK, CMD_COPY_LINK, CMD_SHOW_SOURCE, CMD_OPEN_SOURCE, CMD_REFRESH, CMD_ZOOM_IN, CMD_ZOOM_OUT, CMD_ZOOM_RESET, CMD_PRINT, CMD_EXPORT_HTML, CMD_EXPORT_PDF };
	CMenu menu;
	menu.CreatePopupMenu();
	menu.AppendMenu(MF_STRING | (selection.empty() ? MF_GRAYED : 0), CMD_COPY, Loc::T("markdown.copy", L"&Copy\tCtrl+C"));
	menu.AppendMenu(MF_STRING, CMD_SELECT_ALL, Loc::T("markdown.select_all", L"Select &All\tCtrl+A"));
	menu.AppendMenu(MF_STRING, CMD_FIND, Loc::T("markdown.find", L"&Find...\tCtrl+F"));
	if (!link.empty())
	{
		menu.AppendMenu(MF_SEPARATOR);
		menu.AppendMenu(MF_STRING, CMD_OPEN_LINK, Loc::T("markdown.open_link", L"&Open Link"));
		menu.AppendMenu(MF_STRING, CMD_COPY_LINK, Loc::T("markdown.copy_link_address", L"Copy &Link Address"));
	}
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING | (IsCommandEnabled(ID_MARKDOWN_SHOW_IN_SOURCE) ? 0 : MF_GRAYED), CMD_SHOW_SOURCE, Loc::T("markdown.show_in_source", L"Show in &Source"));
	menu.AppendMenu(MF_STRING | (IsCommandEnabled(ID_MARKDOWN_OPEN_SOURCE) ? 0 : MF_GRAYED), CMD_OPEN_SOURCE, Loc::T("markdown.open_source", L"Open So&urce\tCtrl+F12"));
	menu.AppendMenu(MF_STRING, CMD_REFRESH, Loc::T("markdown.refresh", L"&Refresh\tF5"));
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING, CMD_ZOOM_IN, Loc::T("markdown.zoom_in", L"Zoom &In\tCtrl+Plus"));
	menu.AppendMenu(MF_STRING, CMD_ZOOM_OUT, Loc::T("markdown.zoom_out", L"Zoom O&ut\tCtrl+Minus"));
	menu.AppendMenu(MF_STRING, CMD_ZOOM_RESET, Loc::T("markdown.actual_size", L"Actual Si&ze\tCtrl+0"));
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING, CMD_PRINT, Loc::T("markdown.print", L"&Print...\tCtrl+P"));
	menu.AppendMenu(MF_STRING, CMD_EXPORT_HTML, Loc::T("markdown.export_as_html_2", L"Export as &HTML..."));
	menu.AppendMenu(MF_STRING, CMD_EXPORT_PDF, Loc::T("markdown.export_as_pdf_2", L"Export as P&DF..."));
	CPoint ptScreen(m_rcBrowser.left + pt.x, m_rcBrowser.top + pt.y);
	ClientToScreen(&ptScreen);
	const int cmd = static_cast<int>(menu.TrackPopupMenu(TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_LEFTALIGN, ptScreen.x, ptScreen.y, this));
	switch (cmd)
	{
	case CMD_COPY: CopyText(CString(selection.c_str())); break;
	case CMD_SELECT_ALL: SelectAll(); break;
	case CMD_FIND: ShowFindBar(true); break;
	case CMD_OPEN_LINK: m_links.push_back({ link, true }); PostMessage(WM_MARKDOWN_OPEN_LINKS); break;
	case CMD_COPY_LINK:
		// the address as written in the document, not the internal address of the preview
		if (StartsWith(link, LINK_PREFIX)) CopyText(CString(Wide(Markdown::PercentDecode(Utf8(link.substr(wcslen(LINK_PREFIX))))).c_str()));
		else CopyText(CString(link.c_str()));
		break;
	case CMD_SHOW_SOURCE:
	{
		// the block under the mouse: CSS pixels = device pixels / (zoom x scale)
		double scale = 1.0;
		ComPtr<ICoreWebView2Controller3> controller3;
		if (m_controller && SUCCEEDED(m_controller.As(&controller3))) controller3->get_RasterizationScale(&scale);
		const double k = (scale > 0 ? scale : 1.0) * (m_zoom > 0 ? m_zoom : 1.0);
		std::weak_ptr<bool> alive = m_alive;
		RunScript(std::wstring(SCRIPT_LINE_AT) + L"(" + std::to_wstring(static_cast<int>(pt.x / k)) + L"," + std::to_wstring(static_cast<int>(pt.y / k)) + L")",
			[this, alive](const std::wstring& json) { if (!alive.expired()) OpenSource((std::max)(1, _wtoi(json.c_str()))); });
		break;
	}
	case CMD_OPEN_SOURCE: OpenSource(); break;
	case CMD_REFRESH: Execute(ID_MARKDOWN_REFRESH); break;
	case CMD_ZOOM_IN: Execute(ID_MARKDOWN_ZOOM_IN); break;
	case CMD_ZOOM_OUT: Execute(ID_MARKDOWN_ZOOM_OUT); break;
	case CMD_ZOOM_RESET: Execute(ID_MARKDOWN_ZOOM_RESET); break;
	case CMD_PRINT: Print(); break;
	case CMD_EXPORT_HTML: ExportHtml(); break;
	case CMD_EXPORT_PDF: ExportPdf(); break;
	}
}

// ---------------------------------------------------------------------------------------------------- keys

// the shortcuts of the preview: a command, KEY_CLOSE_FIND, or 0 (not a shortcut of the preview)
UINT CMarkdownView::KeyCommand(UINT vk, bool bCtrl, bool bShift, bool bAlt) const
{
	if (bAlt) return 0;
	switch (vk)
	{
	case 'F': if (bCtrl && !bShift) return ID_MARKDOWN_FIND; break;
	case VK_F3: if (!bCtrl) return bShift ? ID_MARKDOWN_FIND_PREVIOUS : ID_MARKDOWN_FIND_NEXT; break;
	case 'G': if (bCtrl) return bShift ? ID_MARKDOWN_FIND_PREVIOUS : ID_MARKDOWN_FIND_NEXT; break;   // as in browsers
	case VK_ESCAPE: if (m_bFindBar && !bCtrl && !bShift) return KEY_CLOSE_FIND; break;
	case VK_F5: if (!bShift) return ID_MARKDOWN_REFRESH; break;   // F5 and Ctrl+F5
	case 'R': if (bCtrl && !bShift) return ID_MARKDOWN_REFRESH; break;
	case 'P': if (bCtrl && !bShift) return ID_MARKDOWN_PRINT; break;
	case VK_OEM_PLUS: case VK_ADD: if (bCtrl) return ID_MARKDOWN_ZOOM_IN; break;
	case VK_OEM_MINUS: case VK_SUBTRACT: if (bCtrl) return ID_MARKDOWN_ZOOM_OUT; break;
	case '0': case VK_NUMPAD0: if (bCtrl && !bShift) return ID_MARKDOWN_ZOOM_RESET; break;
	case VK_F12: if (bCtrl && !bShift) return ID_MARKDOWN_OPEN_SOURCE; break;
	}
	return 0;
}

void CMarkdownView::RunKeyCommand(UINT nCommand)
{
	if (nCommand == KEY_CLOSE_FIND) { if (m_bFindBar) ShowFindBar(false); return; }
	if (nCommand == ID_MARKDOWN_FIND) { ShowFindBar(true); return; }   // also before the page has loaded
	if (IsCommandEnabled(nCommand)) Execute(nCommand);
}

bool CMarkdownView::HandleKey(UINT vk, bool bCtrl, bool bShift, bool bAlt)
{
	const UINT nCommand = KeyCommand(vk, bCtrl, bShift, bAlt);
	if (!nCommand) return false;
	RunKeyCommand(nCommand);
	return true;
}

void CMarkdownView::OnBrowserKey(ICoreWebView2AcceleratorKeyPressedEventArgs* args)
{
	// keys pressed while the page has the keyboard. Nothing is done inside this callback (moving the focus or closing
	// the tab from here is not safe): the decision is made now, the action is posted to the view
	COREWEBVIEW2_KEY_EVENT_KIND kind = COREWEBVIEW2_KEY_EVENT_KIND_KEY_UP;
	args->get_KeyEventKind(&kind);
	if (kind != COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN && kind != COREWEBVIEW2_KEY_EVENT_KIND_SYSTEM_KEY_DOWN) return;
	UINT vk = 0;
	INT lParam = 0;
	args->get_VirtualKey(&vk);
	args->get_KeyEventLParam(&lParam);
	const bool bCtrl = (::GetKeyState(VK_CONTROL) & 0x8000) != 0;
	const bool bShift = (::GetKeyState(VK_SHIFT) & 0x8000) != 0;
	const bool bAlt = (::GetKeyState(VK_MENU) & 0x8000) != 0;
	if (RouteBrowserKey(vk, bCtrl, bShift, bAlt, kind == COREWEBVIEW2_KEY_EVENT_KIND_SYSTEM_KEY_DOWN, lParam)) args->put_Handled(TRUE);
}

// true: the page does not get the key (a shortcut of the preview or of the application, posted to the view)
bool CMarkdownView::RouteBrowserKey(UINT vk, bool bCtrl, bool bShift, bool bAlt, bool bSystemKey, LPARAM lParam)
{
	const UINT nCommand = KeyCommand(vk, bCtrl, bShift, bAlt);
	if (nCommand)
	{
		PostMessage(WM_MARKDOWN_KEY_COMMAND, nCommand);
		return true;
	}
	if (vk == VK_CONTROL || vk == VK_SHIFT || vk == VK_MENU || vk == VK_LWIN || vk == VK_RWIN) return false;
	// what stays in the page: copying and selecting, moving around (Ctrl+Home, Ctrl+arrows ...), plain keys
	if (bCtrl && !bAlt && (vk == 'C' || vk == 'A' || vk == VK_INSERT)) return false;
	if (bCtrl && !bAlt && ((vk >= VK_PRIOR && vk <= VK_DOWN) || vk == VK_SPACE)) return false;
	if (!bCtrl && !bAlt && !(vk >= VK_F1 && vk <= VK_F24)) return false;
	// the other shortcuts belong to the application (Ctrl+W, Ctrl+Tab, Ctrl+N, Alt+letter for the menu ...)
	const WPARAM mods = (bCtrl ? 4 : 0) | (bAlt ? 2 : 0) | (bShift ? 1 : 0) | (bSystemKey ? 8 : 0);
	PostMessage(WM_MARKDOWN_APP_KEY, (mods << 16) | (vk & 0xFFFF), lParam);
	return true;
}

void CMarkdownView::OnPageZoomChanged(double zoom)
{
	// the page zoomed by itself (Ctrl+mouse wheel): the preview's zoom follows, within its limits
	const double limited = (std::max)(ZOOM_STEPS[0], (std::min)(ZOOM_STEPS[_countof(ZOOM_STEPS) - 1], zoom));
	m_zoom = limited;
	if (fabs(limited - zoom) > 0.001) PostMessage(WM_MARKDOWN_KEY_COMMAND, KEY_APPLY_ZOOM);   // back within the limits
	m_toolbar.Invalidate(FALSE);
}

LRESULT CMarkdownView::OnKeyCommand(WPARAM wParam, LPARAM)
{
	if (wParam == KEY_APPLY_ZOOM) { if (m_controller) m_controller->put_ZoomFactor(m_zoom); return 0; }
	RunKeyCommand(static_cast<UINT>(wParam));
	return 0;
}

LRESULT CMarkdownView::OnAppKey(WPARAM wParam, LPARAM lParam)
{
	// an application shortcut pressed in the page: through the main window's accelerators, with the modifiers as they
	// were when the key was pressed (set in this thread's key state only, and restored)
	const UINT vk = LOWORD(wParam);
	const int mods = HIWORD(wParam);
	CWnd* pMain = AfxGetMainWnd();
	if (!pMain) return 0;
	BYTE saved[256], keys[256];
	const bool bState = ::GetKeyboardState(saved) != FALSE;
	if (bState)
	{
		memcpy(keys, saved, sizeof(keys));
		keys[VK_CONTROL] = keys[VK_LCONTROL] = (mods & 4) ? 0x80 : 0;
		keys[VK_MENU] = keys[VK_LMENU] = (mods & 2) ? 0x80 : 0;
		keys[VK_SHIFT] = keys[VK_LSHIFT] = (mods & 1) ? 0x80 : 0;
		::SetKeyboardState(keys);
	}
	MSG msg = {};
	msg.hwnd = m_hWnd;
	msg.message = (mods & 8) ? WM_SYSKEYDOWN : WM_KEYDOWN;
	msg.wParam = vk;
	msg.lParam = lParam;
	msg.time = ::GetMessageTime();
	const BOOL bHandled = pMain->PreTranslateMessage(&msg);
	if (bState && ::IsWindow(pMain->GetSafeHwnd())) ::SetKeyboardState(saved);
	if (!bHandled && (mods & 2) && !(mods & 4) && ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')))
	{
		// Alt+letter opens the menu of the main window
		pMain->PostMessage(WM_SYSCOMMAND, SC_KEYMENU, static_cast<LPARAM>(vk >= 'A' && vk <= 'Z' ? vk - 'A' + 'a' : vk));
	}
	return 0;
}

LRESULT CMarkdownView::WindowProc(UINT message, WPARAM wParam, LPARAM lParam)
{
#ifdef _DEBUG
	// Debug builds only, for tests (tests/markdown/app_test.py): "VinaText.Test.Markdown", wParam = query.
	// Scripts (20, 21) write their result to %TEMP%\VinaText.Test.MarkdownState.txt when they complete.
	static const UINT WM_TEST_MARKDOWN = ::RegisterWindowMessage(_T("VinaText.Test.Markdown"));
	if (message == WM_TEST_MARKDOWN)
	{
		CMarkdownDoc* pDoc = GetMarkdownDocument();
		switch (wParam)
		{
		case 1: return static_cast<int>(m_state) | (m_bLoaded ? 16 : 0) | (m_bNavigating ? 32 : 0) | (m_bHaveContent ? 64 : 0) | (m_bFindBar ? 128 : 0);
		case 2: return static_cast<LRESULT>(m_nAppliedGeneration);
		case 3: return static_cast<LRESULT>(m_outline.size());
		case 4: return m_nMatchCount;
		case 5: return m_nMatchCurrent;
		case 6: return static_cast<LRESULT>(m_zoom * 100 + 0.5);
		case 7: return static_cast<LRESULT>(m_dLastRenderMs * 1000);   // microseconds
		case 8: return m_nBlockedImages;
		case 9: return m_nBlockedRequests;
		case 10: return m_nBlockedNavigations;
		case 11: return (pDoc && pDoc->GetSource() ? 1 : 0) | (pDoc && !pDoc->GetSourcePath().IsEmpty() ? 2 : 0);
		case 12: return m_bSync ? 1 : 0;
		case 13: return m_nSourceLine;
		case 14: return static_cast<LRESULT>(m_nGeneration);
		case 20: // state of the page (lParam unused)
		case 21: // attempts of the page to leave its sandbox (lParam = which)
		{
			static const wchar_t* const attacks[] =
			{
				L"",
				L"(location.href='https://example.com/','started')",
				L"(window.open('https://example.com/')===null)?'null':'window'",
				L"(function(){var i=new Image();i.src='https://example.com/x.png';document.body.appendChild(i);return 'img';})()",
				L"(location.href='file:///C:/Windows/win.ini','started')",
				L"(function(){var f=document.createElement('iframe');f.src='https://example.com/';document.body.appendChild(f);return 'iframe';})()",
				L"(function(){var s=document.createElement('script');s.textContent='document.title=\"pwned\"';document.body.appendChild(s);return document.title;})()",
				L"(function(){var a=document.createElement('a');a.href='https://vinatext.md/link/C%3A%2FWindows%2Fwin.ini';document.body.appendChild(a);a.click();return 'click';})()",
			};
			std::wstring script = L"JSON.stringify({scrollY:Math.round(window.scrollY),height:document.documentElement.scrollHeight,"
				L"imgs:document.images.length,imgsLoaded:Array.prototype.filter.call(document.images,function(i){return i.complete&&i.naturalWidth>0;}).length,"
				L"text:(document.getElementById('vt-content')||document.body).innerText.length,title:document.title,"
				L"headings:document.querySelectorAll('#vt-content h1,#vt-content h2,#vt-content h3,#vt-content h4,#vt-content h5,#vt-content h6').length,"
				L"marks:document.querySelectorAll('mark.vt-find').length,current:document.querySelectorAll('mark.vt-current').length,"
				L"tables:document.querySelectorAll('#vt-content table').length,tasks:document.querySelectorAll('#vt-content input[type=checkbox]').length,"
				L"code:document.querySelectorAll('#vt-content pre code').length,spans:document.querySelectorAll('#vt-content pre span').length,"
				L"scripts:document.scripts.length,bg:getComputedStyle(document.body).backgroundColor,color:getComputedStyle(document.body).color})";
			if (wParam == 21)
			{
				if (lParam < 1 || lParam >= static_cast<LPARAM>(_countof(attacks))) return 0;
				script = std::wstring(L"(function(){try{return String(") + attacks[lParam] + L");}catch(e){return 'error: '+e.name;}})()";
			}
			TCHAR temp[MAX_PATH] = {};
			::GetTempPath(MAX_PATH, temp);
			const CString path = CString(temp) + _T("VinaText.Test.MarkdownState.txt");
			::DeleteFile(path);
			if (!m_webview) return 0;
			RunScript(script, [path](const std::wstring& json)
			{
				const std::string text = Utf8(JsonValueToText(json));
				CFile file;
				if (file.Open(path, CFile::modeCreate | CFile::modeWrite)) file.Write(text.data(), static_cast<UINT>(text.size()));
			});
			return 1;
		}
		case 22: RunScript(L"window.scrollTo(0,document.documentElement.scrollHeight)"); return 1;
		case 23: m_bTestDryRun = lParam != 0; m_strTestDecisions.clear(); return 1;
		case 27: // the page zoomed by itself, as Ctrl+mouse wheel does (lParam = percent). WebView2 reports only a zoom the
		         // user made, not one set by the host, so the report is made here as the event handler makes it
			if (!m_controller) return 0;
			m_controller->put_ZoomFactor(lParam / 100.0);
			OnPageZoomChanged(lParam / 100.0);
			return 1;
		case 28: // the page's own zoom (percent)
		{
			double zoom = 0;
			if (m_controller) m_controller->get_ZoomFactor(&zoom);
			return static_cast<LRESULT>(zoom * 100 + 0.5);
		}
		case 26: // a key pressed while the page has the keyboard (LOWORD lParam = virtual key, HIWORD = Ctrl 4 | Alt 2 | Shift 1):
		         // 1 = kept from the page (posted to the view), 0 = left to the page
			return RouteBrowserKey(LOWORD(lParam), (HIWORD(lParam) & 4) != 0, (HIWORD(lParam) & 1) != 0, (HIWORD(lParam) & 2) != 0, (HIWORD(lParam) & 2) != 0, 1) ? 1 : 0;
		case 24:
		{
			TCHAR temp[MAX_PATH] = {};
			::GetTempPath(MAX_PATH, temp);
			CFile file;
			const std::string text = Utf8(m_strTestDecisions);
			m_strTestDecisions.clear();
			if (file.Open(CString(temp) + _T("VinaText.Test.MarkdownState.txt"), CFile::modeCreate | CFile::modeWrite)) file.Write(text.data(), static_cast<UINT>(text.size()));
			return 1;
		}
		case 25: // a link as a click on it would deliver it (lParam 1 = user initiated): the address from the state file
		{
			TCHAR temp[MAX_PATH] = {};
			::GetTempPath(MAX_PATH, temp);
			CFile file;
			if (!file.Open(CString(temp) + _T("VinaText.Test.MarkdownLink.txt"), CFile::modeRead)) return 0;
			std::string bytes(static_cast<size_t>(file.GetLength()), '\0');
			if (!bytes.empty()) file.Read(&bytes[0], static_cast<UINT>(bytes.size()));
			HandleLink(Wide(bytes), lParam != 0);
			return 1;
		}
		}
		return 0;
	}
#endif
	return CViewBase::WindowProc(message, wParam, lParam);
}

BOOL CMarkdownView::PreTranslateMessage(MSG* pMsg)
{
	if (pMsg->message == WM_KEYDOWN)
	{
		const bool bCtrl = (::GetKeyState(VK_CONTROL) & 0x8000) != 0;
		const bool bShift = (::GetKeyState(VK_SHIFT) & 0x8000) != 0;
		const bool bInFind = pMsg->hwnd == m_findBar.m_edit.GetSafeHwnd();
		if (bInFind && pMsg->wParam == VK_RETURN)
		{
			Execute(bShift ? ID_MARKDOWN_FIND_PREVIOUS : ID_MARKDOWN_FIND_NEXT);
			return TRUE;
		}
		if (HandleKey(static_cast<UINT>(pMsg->wParam), bCtrl, bShift, false)) return TRUE;
	}
	return CViewBase::PreTranslateMessage(pMsg);
}

// ------------------------------------------------------------------------------------------------ commands

bool CMarkdownView::IsCommandEnabled(UINT nID) const
{
	CMarkdownDoc* pDoc = GetMarkdownDocument();
	const bool bReady = m_state == State::Ready && m_bLoaded;
	switch (nID)
	{
	case ID_MARKDOWN_OPEN_PREVIEW:
	case ID_MARKDOWN_OPEN_SOURCE: return pDoc && (pDoc->GetSource() || !pDoc->GetSourcePath().IsEmpty());
	case ID_MARKDOWN_SHOW_IN_SOURCE: return bReady && pDoc && (pDoc->GetSource() || !pDoc->GetSourcePath().IsEmpty());
	case ID_MARKDOWN_REFRESH: return pDoc && (pDoc->GetSource() || !pDoc->GetSourcePath().IsEmpty() || m_state == State::Failed);
	case ID_MARKDOWN_OUTLINE: return bReady && !m_outline.empty();
	case ID_MARKDOWN_FIND: case ID_MARKDOWN_FIND_NEXT: case ID_MARKDOWN_FIND_PREVIOUS:
	case ID_MARKDOWN_COPY: case ID_MARKDOWN_SELECT_ALL: case ID_MARKDOWN_PRINT: case ID_MARKDOWN_EXPORT_PDF: return bReady;
	case ID_MARKDOWN_ZOOM_IN: return m_state == State::Ready && m_zoom < ZOOM_STEPS[_countof(ZOOM_STEPS) - 1] - 0.001;
	case ID_MARKDOWN_ZOOM_OUT: return m_state == State::Ready && m_zoom > ZOOM_STEPS[0] + 0.001;
	case ID_MARKDOWN_ZOOM_RESET: return m_state == State::Ready;
	case ID_MARKDOWN_EXPORT_HTML: return m_bHaveContent;
	case ID_MARKDOWN_SYNC_SCROLL: return pDoc && pDoc->GetSource() != nullptr;
	default: return false;   // link commands: context menu only
	}
}

bool CMarkdownView::IsCommandChecked(UINT nID) const
{
	return nID == ID_MARKDOWN_SYNC_SCROLL && m_bSync;
}

void CMarkdownView::OnCommandRange(UINT nID) { if (IsCommandEnabled(nID)) Execute(nID); }

void CMarkdownView::OnUpdateCommandRange(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(IsCommandEnabled(pCmdUI->m_nID));
	pCmdUI->SetCheck(IsCommandChecked(pCmdUI->m_nID) ? 1 : 0);
}

void CMarkdownView::Execute(UINT nID)
{
	switch (nID)
	{
	case ID_MARKDOWN_OPEN_PREVIEW:
	case ID_MARKDOWN_OPEN_SOURCE: OpenSource(); break;
	case ID_MARKDOWN_REFRESH:
		if (m_state == State::Failed) { CreateBrowser(); break; }
		MarkdownPreview::OnSettingsChanged();   // also picks up changed syntax colors and settings
		break;
	case ID_MARKDOWN_FIND: ShowFindBar(true); break;
	case ID_MARKDOWN_FIND_NEXT:
	case ID_MARKDOWN_FIND_PREVIOUS:
		if (!m_bFindBar || m_strFind.IsEmpty()) { ShowFindBar(true); break; }
		Find(m_strFind, m_bMatchCase, nID == ID_MARKDOWN_FIND_NEXT ? 1 : -1);
		break;
	case ID_MARKDOWN_OUTLINE: ShowOutline(); break;
	case ID_MARKDOWN_ZOOM_IN:
	case ID_MARKDOWN_ZOOM_OUT:
	{
		double next = m_zoom;
		if (nID == ID_MARKDOWN_ZOOM_IN) { for (double z : ZOOM_STEPS) if (z > m_zoom + 0.001) { next = z; break; } }
		else { for (double z : ZOOM_STEPS) if (z < m_zoom - 0.001) next = z; }
		SetZoom(next);
		break;
	}
	case ID_MARKDOWN_ZOOM_RESET: SetZoom(1.0); break;
	case ID_MARKDOWN_SYNC_SCROLL:
		m_bSync = !m_bSync;
		if (m_bSync && m_nSourceLine > 0) ScrollToLine(m_nSourceLine);
		m_toolbar.Invalidate(FALSE);
		break;
	case ID_MARKDOWN_PRINT: Print(); break;
	case ID_MARKDOWN_EXPORT_HTML: ExportHtml(); break;
	case ID_MARKDOWN_EXPORT_PDF: ExportPdf(); break;
	case ID_MARKDOWN_COPY: CopySelection(); break;
	case ID_MARKDOWN_SELECT_ALL: SelectAll(); break;
	case ID_MARKDOWN_SHOW_IN_SOURCE: OpenSource(m_nSourceLine); break;
	}
	m_toolbar.Invalidate(FALSE);
}

void CMarkdownView::OpenSource(int nLine)
{
	CMarkdownDoc* pDoc = GetMarkdownDocument();
	if (!pDoc) return;
	CEditorDoc* pSource = pDoc->GetSource();
	if (!pSource || !MarkdownPreview::IsAliveDocument(pSource))
	{
		if (pDoc->GetSourcePath().IsEmpty() || !::PathFileExists(pDoc->GetSourcePath())) return;
		pSource = dynamic_cast<CEditorDoc*>(AfxGetApp()->OpenDocumentFile(pDoc->GetSourcePath()));
		if (!pSource) return;
		pDoc->AttachSource(pSource);
		RequestRender();
		RefreshStatus();
	}
	AppUtils::SetActiveDocument(pSource);
	CEditorView* pView = pSource->GetEditorView();
	CEditorCtrl* pEditor = pView ? pView->GetEditorCtrl() : nullptr;
	if (pEditor && nLine > 0)
	{
		const int nDocLine = nLine - 1;
		pEditor->DoCommand(SCI_ENSUREVISIBLEENFORCEPOLICY, nDocLine);
		pEditor->DoCommand(SCI_GOTOLINE, nDocLine);
		pEditor->DoCommand(SCI_SETFIRSTVISIBLELINE, pEditor->DoCommand(SCI_VISIBLEFROMDOCLINE, nDocLine));
	}
	if (pEditor) pEditor->SetFocus();
}

void CMarkdownView::ShowOutline()
{
	if (m_outline.empty()) return;
	CMenu menu;
	menu.CreatePopupMenu();
	const size_t nMax = 400;
	for (size_t i = 0; i < m_outline.size() && i < nMax; ++i)
	{
		const Markdown::Heading& h = m_outline[i];
		CString text(Wide(h.text).c_str());
		if (text.GetLength() > 90) text = text.Left(88) + _T("\x2026");
		text.Replace(_T("&"), _T("&&"));
		CString item;
		for (int l = 1; l < h.level; ++l) item += _T("    ");
		item += text.IsEmpty() ? CString(Loc::T("markdown.empty_heading", L"(empty heading)")) : text;
		menu.AppendMenu(MF_STRING, static_cast<UINT>(i + 1), item);
	}
	if (m_outline.size() > nMax) menu.AppendMenu(MF_STRING | MF_GRAYED, 0, Loc::T("markdown.more_headings_use_find", L"(more headings: use Find)"));
	CRect rc;
	for (const auto& item : m_toolbar.m_items) if (item.nID == ID_MARKDOWN_OUTLINE) rc = item.rect;
	CPoint pt(rc.left, rc.bottom);
	m_toolbar.ClientToScreen(&pt);
	const int cmd = static_cast<int>(menu.TrackPopupMenu(TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN, pt.x, pt.y, this));
	if (cmd <= 0 || cmd > static_cast<int>(m_outline.size())) return;
	const Markdown::Heading& h = m_outline[static_cast<size_t>(cmd - 1)];
	ScrollToAnchor(h.id);
	// the source follows, without leaving the preview
	CMarkdownDoc* pDoc = GetMarkdownDocument();
	CEditorDoc* pSource = pDoc ? pDoc->GetSource() : nullptr;
	if (pSource && MarkdownPreview::IsAliveDocument(pSource) && h.line > 0)
	{
		CEditorView* pView = pSource->GetEditorView();
		CEditorCtrl* pEditor = pView ? pView->GetEditorCtrl() : nullptr;
		if (pEditor)
		{
			pEditor->DoCommand(SCI_ENSUREVISIBLEENFORCEPOLICY, h.line - 1);
			pEditor->DoCommand(SCI_GOTOLINE, h.line - 1);
		}
	}
	m_nSourceLine = h.line;
}

void CMarkdownView::ShowFindBar(bool bShow)
{
	m_bFindBar = bShow;
	RecalcLayout();
	if (bShow)
	{
		m_findBar.m_case.SetCheck(m_bMatchCase ? BST_CHECKED : BST_UNCHECKED);
		m_findBar.m_edit.SetFocus();
		m_findBar.m_edit.SetSel(0, -1);
		if (!m_strFind.IsEmpty()) Find(m_strFind, m_bMatchCase, 2);
	}
	else
	{
		RunScript(SCRIPT_CLEAR_FIND);
		m_nMatchCount = m_nMatchCurrent = 0;
		if (m_controller) m_controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
	}
}

void CMarkdownView::Find(const CString& strText, bool bMatchCase, int nDirection)
{
	m_strFind = strText;
	m_bMatchCase = bMatchCase;
	if (!m_webview || !m_bLoaded) return;
	std::wstring script = std::wstring(SCRIPT_FIND) + L"(" + Js(strText) + L"," + (bMatchCase ? L"true" : L"false") + L"," + std::to_wstring(nDirection) + L")";
	std::weak_ptr<bool> alive = m_alive;
	RunScript(script, [this, alive, strText](const std::wstring& json)
	{
		if (alive.expired()) return;
		m_nMatchCount = JsonNumber(json, L"count");
		m_nMatchCurrent = JsonNumber(json, L"cur");
		CString s;
		if (strText.IsEmpty()) s.Empty();
		else if (m_nMatchCount == 0) s = Loc::T("markdown.no_results", L"No results");
		else s = Loc::F("common.of", L"{1} of {2}", m_nMatchCurrent, m_nMatchCount);
		if (m_findBar.m_status.GetSafeHwnd()) m_findBar.m_status.SetWindowText(s);
	});
}

void CMarkdownView::SetZoom(double zoom)
{
	m_zoom = (std::max)(ZOOM_STEPS[0], (std::min)(ZOOM_STEPS[_countof(ZOOM_STEPS) - 1], zoom));
	if (m_controller) m_controller->put_ZoomFactor(m_zoom);
	m_toolbar.Invalidate(FALSE);
}

void CMarkdownView::Print()
{
	if (!m_webview || !m_bLoaded) return;
	ComPtr<ICoreWebView2_16> webview16;
	if (FAILED(m_webview.As(&webview16)) || FAILED(webview16->ShowPrintUI(COREWEBVIEW2_PRINT_DIALOG_KIND_BROWSER)))
		Msg::Show("Markdown.Print.Unavailable");
}

void CMarkdownView::ExportHtml()
{
	CMarkdownDoc* pDoc = GetMarkdownDocument();
	if (!pDoc) return;
	CString strName = pDoc->GetSourceName();
	::PathRemoveExtension(strName.GetBuffer());
	strName.ReleaseBuffer();
	CFileDialog dlg(FALSE, _T("html"), strName + _T(".html"), OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_NOREADONLYRETURN,
		Loc::T("markdown.html_files_html_htm_html_htm", L"HTML files (*.html;*.htm)|*.html;*.htm||"), this);
	const CString strFolder = pDoc->GetSourceFolder();
	if (!strFolder.IsEmpty()) dlg.m_ofn.lpstrInitialDir = strFolder;
	if (dlg.DoModal() != IDOK) return;
	const CString strPath = dlg.GetPathName();

	// rendered again for a file: relative addresses stay relative, private local paths are left out
	CWaitCursor wait;
	CEditorDoc* pSource = pDoc->GetSource();
	const std::string markdown = (pSource && MarkdownPreview::IsAliveDocument(pSource)) ? MarkdownPreview::SourceText(pSource) : ReadSavedFile();
	Markdown::Options options = MarkdownPreview::CurrentOptions();
	options.imageMode = Markdown::ImageMode::Export;
	options.sourceLines = false;
	const auto highlight = options.highlight ? MarkdownPreview::CurrentHighlight() : nullptr;
	const Markdown::Result result = Markdown::Render(markdown, options, highlight.get());
	const std::string page = Markdown::BuildPage(Utf8(pDoc->GetSourceName()), m_strCss, result.codeCss, result.body, Markdown::BuildCsp(options));

	// written next to the target first: an existing file is replaced only by a complete new one
	CString strTemp = strPath + _T(".vinatext-export.tmp");
	HANDLE h = ::CreateFile(strTemp, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	bool bOk = h != INVALID_HANDLE_VALUE;
	DWORD dwError = bOk ? ERROR_SUCCESS : ::GetLastError();
	if (bOk)
	{
		DWORD written = 0;
		bOk = ::WriteFile(h, page.data(), static_cast<DWORD>(page.size()), &written, nullptr) && written == page.size();
		if (!bOk) dwError = ::GetLastError();
		::FlushFileBuffers(h);
		::CloseHandle(h);
		if (bOk && !::MoveFileEx(strTemp, strPath, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) { bOk = false; dwError = ::GetLastError(); }
		if (!bOk) ::DeleteFile(strTemp);
	}
	if (!bOk)
	{
		CString strReason;
		LPWSTR pBuffer = nullptr;
		::FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, dwError, 0, reinterpret_cast<LPWSTR>(&pBuffer), 0, nullptr);
		strReason = pBuffer ? pBuffer : L"";
		if (pBuffer) ::LocalFree(pBuffer);
		strReason.Trim();
		Msg::Show("Markdown.Export.Failed", { { L"reason", strReason } });
		return;
	}
	Msg::Notify("Markdown.Export.Done", { { L"file", strPath } });
}

void CMarkdownView::ExportPdf()
{
	if (!m_webview || !m_bLoaded) return;
	ComPtr<ICoreWebView2_7> webview7;
	if (FAILED(m_webview.As(&webview7))) { Msg::Show("Markdown.Print.Unavailable"); return; }
	CMarkdownDoc* pDoc = GetMarkdownDocument();
	CString strName = pDoc ? pDoc->GetSourceName() : CString(_T("document"));
	::PathRemoveExtension(strName.GetBuffer());
	strName.ReleaseBuffer();
	CFileDialog dlg(FALSE, _T("pdf"), strName + _T(".pdf"), OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_NOREADONLYRETURN,
		Loc::T("markdown.pdf_files_pdf_pdf", L"PDF files (*.pdf)|*.pdf||"), this);
	const CString strFolder = pDoc ? pDoc->GetSourceFolder() : CString();
	if (!strFolder.IsEmpty()) dlg.m_ofn.lpstrInitialDir = strFolder;
	if (dlg.DoModal() != IDOK) return;
	const CString strPath = dlg.GetPathName();
	RunScript(SCRIPT_CLEAR_FIND);   // the highlights of Find are not printed
	std::weak_ptr<bool> alive = m_alive;
	webview7->PrintToPdf(strPath, nullptr, Callback<ICoreWebView2PrintToPdfCompletedHandler>(
		[this, alive, strPath](HRESULT hr, BOOL bSuccess) -> HRESULT
	{
		if (SUCCEEDED(hr) && bSuccess) Msg::Notify("Markdown.Export.Done", { { L"file", strPath } });
		else
		{
			CString strReason;
			strReason = Loc::F("markdown.the_pdf_file_could_not_be_written_0x", L"The PDF file could not be written (0x{1}).", AfxCStringFormat(_T("%08X"), static_cast<unsigned>(hr)));
			Msg::Show("Markdown.Export.Failed", { { L"reason", strReason } });
		}
		if (!alive.expired() && m_bFindBar && !m_strFind.IsEmpty()) Find(m_strFind, m_bMatchCase, 2);
		return S_OK;
	}).Get());
}

void CMarkdownView::CopyText(const CString& strText)
{
	if (strText.IsEmpty() || !::OpenClipboard(m_hWnd)) return;
	::EmptyClipboard();
	const size_t bytes = (static_cast<size_t>(strText.GetLength()) + 1) * sizeof(wchar_t);
	HGLOBAL hMem = ::GlobalAlloc(GMEM_MOVEABLE, bytes);
	if (hMem)
	{
		void* p = ::GlobalLock(hMem);
		if (p)
		{
			memcpy(p, strText.GetString(), bytes);
			::GlobalUnlock(hMem);
			if (!::SetClipboardData(CF_UNICODETEXT, hMem)) ::GlobalFree(hMem);
		}
		else ::GlobalFree(hMem);
	}
	::CloseClipboard();
}

void CMarkdownView::SelectAll()
{
	RunScript(SCRIPT_SELECT_ALL);
}

void CMarkdownView::CopySelection()
{
	std::weak_ptr<bool> alive = m_alive;
	RunScript(SCRIPT_SELECTION, [this, alive](const std::wstring& json)
	{
		if (alive.expired()) return;
		CopyText(CString(JsonValueToText(json).c_str()));
	});
}

void CMarkdownView::OnDisableUpdate(CCmdUI* pCmdUI) { pCmdUI->Enable(FALSE); }
void CMarkdownView::OnEditCopy() { CopySelection(); }
void CMarkdownView::OnEditSelectAll() { SelectAll(); }
void CMarkdownView::OnQuickSearch() { ShowFindBar(true); }
void CMarkdownView::OnPrintCommand() { Print(); }
void CMarkdownView::OnUpdateEnabled(CCmdUI* pCmdUI) { pCmdUI->Enable(m_state == State::Ready && m_bLoaded); pCmdUI->SetCheck(0); }

BOOL CMarkdownView::OnViewZoom(UINT nID)
{
	switch (nID)
	{
	case ID_VIEW_ZOOM_IN: Execute(ID_MARKDOWN_ZOOM_IN); break;
	case ID_VIEW_ZOOM_OUT: Execute(ID_MARKDOWN_ZOOM_OUT); break;
	default: Execute(ID_MARKDOWN_ZOOM_RESET); break;
	}
	return TRUE;
}

void CMarkdownView::OnUpdateIndicatorEncoding(CCmdUI* pCmdUI) { pCmdUI->SetText(Loc::T("markdown.markdown_preview", L"Markdown Preview")); pCmdUI->Enable(TRUE); }

void CMarkdownView::OnUpdateIndicatorLanguage(CCmdUI* pCmdUI)
{
	CString s;
	if (m_bHaveContent) s = Loc::F("markdown.heading_count", L"{1} {1|heading|headings}", static_cast<int>(m_outline.size()));
	pCmdUI->SetText(s);
	pCmdUI->Enable(TRUE);
}

void CMarkdownView::OnUpdateIndicatorCaret(CCmdUI* pCmdUI)
{
	CString s;
	s = Loc::F("markdown.zoom", L"Zoom {1}%", static_cast<int>(m_zoom * 100 + 0.5));
	if (m_bHaveContent)
	{
		CString t;
		t = Loc::F("markdown.rendered_in_ms", L"   Rendered in {1} ms", Loc::Decimal(m_dLastRenderMs, 0));
		s += t;
	}
	pCmdUI->SetText(s);
	pCmdUI->Enable(TRUE);
}

void CMarkdownView::OnUpdateIndicatorEmpty(CCmdUI* pCmdUI) { pCmdUI->SetText(_T("")); pCmdUI->Enable(TRUE); }

void CMarkdownView::OnRuntimeButton()
{
	// an explicit request of the user: the download page opens in the browser
	::ShellExecuteW(m_hWnd, L"open", MarkdownPreview::RuntimeDownloadUrl(), nullptr, nullptr, SW_SHOWNORMAL);
}

void CMarkdownView::OnRetryButton()
{
	CloseBrowser();
	MarkdownPreview::ReleaseEnvironment();   // a runtime installed or repaired meanwhile is found again
	m_bLoaded = false;
	m_bNavigating = false;
	CreateBrowser();
}
