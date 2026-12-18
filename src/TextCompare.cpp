/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "TextCompare.h"
#include "TextCompareDoc.h"
#include "TextCompareView.h"
#include "TextCompareDlg.h"
#include "Messages.h"
#include "Log.h"
#include "VinaTextApp.h"
#include "MainFrm.h"
#include "EditorDoc.h"
#include "EditorView.h"
#include "Editor.h"
#include "AppUtil.h"
#include "AppSettings.h"
#include "SearchFileText.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

namespace TextCompare
{
	namespace
	{
		Source g_selected;
		bool g_bSelected = false;
		CString g_testClipboard;

		CMultiDocTemplateEx* Template() { return theApp.m_pTextCompareDocTemplate; }

		CTextCompareView* ViewOf(CTextCompareDoc* pDoc) { return pDoc ? pDoc->GetCompareView() : nullptr; }

		std::string ToUtf8(const CString& s)
		{
			if (s.IsEmpty()) return std::string();
			const int n = ::WideCharToMultiByte(CP_UTF8, 0, s, s.GetLength(), nullptr, 0, nullptr, nullptr);
			std::string out(static_cast<size_t>(n > 0 ? n : 0), '\0');
			if (n > 0) ::WideCharToMultiByte(CP_UTF8, 0, s, s.GetLength(), &out[0], n, nullptr, nullptr);
			return out;
		}

		CString FromUtf8(const std::string& s)
		{
			if (s.empty()) return CString();
			const int n = ::MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
			CString out;
			if (n > 0) { ::MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.GetBuffer(n), n); out.ReleaseBuffer(n); }
			return out;
		}

		CString CleanTitle(CString s)
		{
			s.TrimRight(_T(" *"));
			s.Trim();
			return s;
		}
	}

	// --------------------------------------------------------------------------------------------- sources

	CString Source::DisplayName() const
	{
		if (!strPath.IsEmpty()) return ::PathFindFileName(strPath);
		const CString t = CleanTitle(strTitle);
		return t.IsEmpty() ? CString(Loc::T("compare.untitled", L"Untitled")) : t;
	}

	CString Source::Identity() const
	{
		CString s;
		if (kind == Kind::Document && pDoc) s.Format(_T("doc:%p"), static_cast<void*>(pDoc));
		else s = _T("file:") + strPath;
		if (bSavedVersion) s += _T(":saved");
		s.MakeLower();
		return s;
	}

	Source FromDocument(CEditorDoc* pDoc)
	{
		Source s;
		s.kind = Source::Kind::Document;
		s.pDoc = pDoc;
		s.strPath = pDoc ? pDoc->GetPathName() : CString();
		s.strTitle = pDoc ? CleanTitle(pDoc->GetTitle()) : CString();
		if (pDoc && pDoc->IsModified()) s.strLabel = Loc::T("compare.unsaved_changes", L"(unsaved changes)");
		return s;
	}

	Source FromFile(const CString& strPath)
	{
		Source s;
		s.kind = Source::Kind::File;
		s.strPath = strPath;
		s.strTitle = ::PathFindFileName(strPath);
		return s;
	}

	// ---------------------------------------------------------------------------------------- settings

	TextDiff::Options DefaultOptions()
	{
		const CAppSettings& s = AppSettingMgr;
		TextDiff::Options o;
		o.ignoreLeadingWhitespace = s.m_bCompareIgnoreLeading != FALSE;
		o.ignoreTrailingWhitespace = s.m_bCompareIgnoreTrailing != FALSE;
		o.ignoreWhitespaceChanges = s.m_bCompareIgnoreWsChanges != FALSE;
		o.ignoreAllWhitespace = s.m_bCompareIgnoreAllWs != FALSE;
		o.ignoreBlankLines = s.m_bCompareIgnoreBlank != FALSE;
		o.ignoreCase = s.m_bCompareIgnoreCase != FALSE;
		o.ignoreLineEndings = s.m_bCompareIgnoreEol != FALSE;
		return o;
	}

	TextDiff::Limits CurrentLimits() { return TextDiff::Limits(); }

	TextDiff::Algorithm CurrentAlgorithm() { return AppSettingMgr.m_nCompareAlgorithm == 1 ? TextDiff::Algorithm::Myers : TextDiff::Algorithm::Patience; }

	TextDiff::InlineMode CurrentInlineMode()
	{
		switch (AppSettingMgr.m_nCompareInline)
		{
		case 1: return TextDiff::InlineMode::Characters;
		case 2: return TextDiff::InlineMode::None;
		default: return TextDiff::InlineMode::Words;
		}
	}

	ULONGLONG MaxFileBytes()
	{
		const int mb = (std::max)(1, (std::min)(1024, AppSettingMgr.m_nCompareMaxFileMB));
		return static_cast<ULONGLONG>(mb) * 1024 * 1024;
	}

	// --------------------------------------------------------------------------------------- documents

	bool IsAliveEditorDocument(CEditorDoc* pDoc)
	{
		if (!pDoc) return false;
		for (CDocument* p : AppUtils::GetAllDocuments()) if (p == pDoc) return true;
		return false;
	}

	std::vector<CEditorDoc*> OpenTextDocuments()
	{
		std::vector<CEditorDoc*> docs;
		for (CDocument* p : AppUtils::GetAllDocuments())
			if (CEditorDoc* d = dynamic_cast<CEditorDoc*>(p)) docs.push_back(d);
		return docs;
	}

	std::vector<CTextCompareDoc*> AllComparisons()
	{
		std::vector<CTextCompareDoc*> docs;
		CMultiDocTemplate* pTemplate = Template();
		if (!pTemplate) return docs;
		POSITION pos = pTemplate->GetFirstDocPosition();
		while (pos) if (CTextCompareDoc* d = dynamic_cast<CTextCompareDoc*>(pTemplate->GetNextDoc(pos))) docs.push_back(d);
		return docs;
	}

	unsigned DocumentVersion(CEditorDoc* pDoc)
	{
		CEditorView* pView = pDoc ? pDoc->GetEditorView() : nullptr;
		return pView ? pView->GetModificationCounter() : 0;
	}

	Snapshot TakeDocumentSnapshot(CEditorDoc* pDoc)
	{
		Snapshot snap;
		CEditorView* pView = pDoc ? pDoc->GetEditorView() : nullptr;
		CEditorCtrl* pEditor = pView ? pView->GetEditorCtrl() : nullptr;
		if (!pEditor || !pEditor->GetSafeHwnd()) { snap.strError = Loc::T("compare.the_document_is_not_available", L"The document is not available."); return snap; }
		const auto nLength = pEditor->DoCommand(SCI_GETLENGTH);
		const char* p = reinterpret_cast<const char*>(pEditor->DoCommand(SCI_GETCHARACTERPOINTER));
		std::string text;
		if (p && nLength > 0) text.assign(p, static_cast<size_t>(nLength));
		const int nCodePage = static_cast<int>(pEditor->DoCommand(SCI_GETCODEPAGE));
		if (nCodePage != SC_CP_UTF8 && nCodePage != 0 && !text.empty())
		{
			// the buffer is in another code page: through UTF-16 to UTF-8
			const int n = ::MultiByteToWideChar(nCodePage, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
			std::wstring wide(static_cast<size_t>(n > 0 ? n : 0), L'\0');
			if (n > 0) ::MultiByteToWideChar(nCodePage, 0, text.data(), static_cast<int>(text.size()), &wide[0], n);
			text = ToUtf8(CString(wide.c_str(), static_cast<int>(wide.size())));
		}
		snap.text = std::make_shared<const TextDiff::Text>(std::move(text));
		snap.strEncoding = pEditor->GetEncodingName();
		snap.strLexer = pEditor->GetLexerName();
		snap.bUserLexer = pEditor->IsUserLanguageMode() != FALSE;
		snap.nDocVersion = pView->GetModificationCounter();
		return snap;
	}

	CString CheckFile(const CString& strPath)
	{
		if (strPath.IsEmpty()) return Loc::T("compare.choose_a_file", L"Choose a file.");
		const DWORD attributes = ::GetFileAttributes(strPath);
		if (attributes == INVALID_FILE_ATTRIBUTES) return Loc::T("compare.the_file_does_not_exist", L"The file does not exist.");
		if (attributes & FILE_ATTRIBUTE_DIRECTORY) return Loc::T("compare.this_is_a_folder_not_a_file", L"This is a folder, not a file.");
		HANDLE h = ::CreateFile(strPath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (h == INVALID_HANDLE_VALUE) return Loc::T("compare.the_file_cannot_be_read_access_denied_or_in", L"The file cannot be read (access denied or in use).");
		LARGE_INTEGER size = {};
		::GetFileSizeEx(h, &size);
		unsigned char head[8192];
		DWORD read = 0;
		const BOOL bRead = ::ReadFile(h, head, sizeof(head), &read, nullptr);
		::CloseHandle(h);
		if (!bRead) return Loc::T("compare.the_file_cannot_be_read", L"The file cannot be read.");
		if (static_cast<ULONGLONG>(size.QuadPart) > MaxFileBytes())
		{
			CString s;
			s = Loc::F("compare.the_file_is_too_large_to_compare_mb_the", L"The file is too large to compare ({1} MB; the limit is {2} MB, Settings > Text Compare).", static_cast<ULONGLONG>(size.QuadPart) / (1024 * 1024), MaxFileBytes() / (1024 * 1024));
			return s;
		}
		// a NUL byte in a file without a UTF-16 byte order mark: binary
		const bool bUtf16 = read >= 2 && ((head[0] == 0xFF && head[1] == 0xFE) || (head[0] == 0xFE && head[1] == 0xFF));
		if (!bUtf16 && memchr(head, 0, read) != nullptr) return Loc::T("compare.the_file_is_binary_only_text_files_can_be", L"The file is binary: only text files can be compared.");
		return CString();
	}

	// ------------------------------------------------------------------------------------- comparisons

	CTextCompareDoc* CompareSources(const Source& original, const Source& modified, const TextDiff::Options* pOptions)
	{
		CMultiDocTemplate* pTemplate = Template();
		if (!pTemplate) return nullptr;
		// files: checked first, with a clear message
		for (const Source* s : { &original, &modified })
		{
			if (s->kind != Source::Kind::File) continue;
			const CString why = CheckFile(s->strPath);
			if (!why.IsEmpty())
			{
				Msg::Show("Compare.File.Invalid", { { L"file", std::wstring(s->strPath.GetString()) }, { L"reason", std::wstring(why.GetString()) } });
				return nullptr;
			}
		}
		// the same two sources: that comparison, refreshed
		const CString a = original.Identity(), b = modified.Identity();
		for (CTextCompareDoc* pDoc : AllComparisons())
		{
			if (pDoc->Original().Identity() == a && pDoc->Modified().Identity() == b)
			{
				AppUtils::SetActiveDocument(pDoc);
				if (CTextCompareView* pView = ViewOf(pDoc)) pView->Refresh(true);
				return pDoc;
			}
		}
		CTextCompareDoc::Pending pending;
		pending.original = original;
		pending.modified = modified;
		pending.options = pOptions ? *pOptions : DefaultOptions();
		CTextCompareDoc::s_pPending = &pending;
		CDocument* pNew = static_cast<CMultiDocTemplateEx*>(pTemplate)->OpenNewDocument(nullptr, FALSE, TRUE);
		CTextCompareDoc::s_pPending = nullptr;
		CTextCompareDoc* pDoc = dynamic_cast<CTextCompareDoc*>(pNew);
		if (pDoc) Log::Write(Log::Level::Debug, Log::Component::Editor, _T("Text Compare opened: ") + pDoc->GetTitle());
		return pDoc;
	}

	CTextCompareDoc* CompareFiles(const CString& strOriginal, const CString& strModified)
	{
		// a file that is open: its document, with the text being edited
		auto source = [](const CString& path) -> Source
		{
			for (CEditorDoc* d : OpenTextDocuments())
				if (!d->GetPathName().IsEmpty() && d->GetPathName().CompareNoCase(path) == 0 && d->IsModified()) return FromDocument(d);
			return FromFile(path);
		};
		return CompareSources(source(strOriginal), source(strModified));
	}

	bool CanCompareWithSaved(CEditorDoc* pDoc)
	{
		if (!pDoc || pDoc->GetPathName().IsEmpty()) return false;
		const DWORD attributes = ::GetFileAttributes(pDoc->GetPathName());
		return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
	}

	CTextCompareDoc* CompareWithSavedVersion(CEditorDoc* pDoc)
	{
		if (!CanCompareWithSaved(pDoc))
		{
			Msg::Status("Compare.Saved.NotAvailable");
			return nullptr;
		}
		Source saved = FromFile(pDoc->GetPathName());
		saved.bSavedVersion = true;
		saved.strLabel = Loc::T("compare.saved", L"(saved)");
		Source working = FromDocument(pDoc);
		working.strLabel = Loc::T("compare.working_copy", L"(working copy)");
		return CompareSources(saved, working);
	}

	void CompareWithFile(CEditorDoc* pDoc)
	{
		if (!pDoc) return;
		CString strInitial;
		if (!pDoc->GetPathName().IsEmpty())
		{
			strInitial = pDoc->GetPathName();
			::PathRemoveFileSpec(strInitial.GetBuffer());
			strInitial.ReleaseBuffer();
		}
		CFileDialog dlg(TRUE, nullptr, nullptr, OFN_FILEMUSTEXIST | OFN_ENABLESIZING | OFN_HIDEREADONLY, Loc::T("compare.all_files", L"All Files (*.*)|*.*||"), AfxGetMainWnd());
		dlg.m_ofn.lpstrTitle = Loc::T("compare.compare_with_file", L"Compare with File");
		if (!strInitial.IsEmpty()) dlg.m_ofn.lpstrInitialDir = strInitial;
		if (dlg.DoModal() != IDOK) return;
		CompareSources(FromFile(dlg.GetPathName()), FromDocument(pDoc));
	}

	void ShowCompareDialog(CEditorDoc* pFirst, CEditorDoc* pSecond)
	{
		CCompareFilesDlg dlg(AfxGetMainWnd());
		if (pFirst) dlg.m_original = FromDocument(pFirst);
		if (pSecond) dlg.m_modified = FromDocument(pSecond);
		dlg.m_options = DefaultOptions();
		if (dlg.DoModal() != IDOK) return;
		CompareSources(dlg.m_original, dlg.m_modified, &dlg.m_options);
	}

	// ---------------------------------------------------------------------------------- select, compare

	void SelectForCompare(const Source& source)
	{
		g_selected = source;
		g_bSelected = true;
		Msg::Status("Compare.Selected", { { L"name", std::wstring(source.DisplayName().GetString()) } });
	}

	bool HasSelection() { return g_bSelected; }

	CString SelectionName() { return g_bSelected ? g_selected.DisplayName() : CString(); }

	bool IsSelected(const Source& source) { return g_bSelected && g_selected.Identity() == source.Identity(); }

	void CompareWithSelected(const Source& source)
	{
		if (!g_bSelected) return;
		if (g_selected.Identity() == source.Identity())
		{
			Msg::Status("Compare.Selected.Same");
			return;
		}
		CompareSources(g_selected, source);
	}

	// ------------------------------------------------------------------------------------ notifications

	void OnDocumentModified(CEditorDoc* pDoc)
	{
		CMultiDocTemplate* pTemplate = Template();
		if (!pTemplate || pTemplate->GetFirstDocPosition() == nullptr) return;   // the common case: no comparison
		for (CTextCompareDoc* d : AllComparisons()) if (d->UsesDocument(pDoc)) if (CTextCompareView* v = ViewOf(d)) v->OnSourceModified(pDoc);
	}

	void OnDocumentClosing(CEditorDoc* pDoc)
	{
		if (g_bSelected && g_selected.pDoc == pDoc)
		{
			// the selection keeps the file, or ends with an unsaved document
			if (!g_selected.strPath.IsEmpty()) { g_selected.kind = Source::Kind::File; g_selected.pDoc = nullptr; g_selected.strLabel.Empty(); }
			else { g_bSelected = false; g_selected = Source(); }
		}
		CMultiDocTemplate* pTemplate = Template();
		if (!pTemplate || pTemplate->GetFirstDocPosition() == nullptr) return;
		for (CTextCompareDoc* d : AllComparisons()) if (d->UsesDocument(pDoc))
		{
			if (CTextCompareView* v = ViewOf(d)) v->OnSourceClosing(pDoc);
			else
			{
				// no view (closing): forget the document
				if (d->Original().pDoc == pDoc) d->Original().pDoc = nullptr;
				if (d->Modified().pDoc == pDoc) d->Modified().pDoc = nullptr;
			}
		}
	}

	void OnDocumentPathChanged(CEditorDoc* pDoc)
	{
		if (g_bSelected && g_selected.pDoc == pDoc) { g_selected.strPath = pDoc->GetPathName(); g_selected.strTitle = CleanTitle(pDoc->GetTitle()); }
		CMultiDocTemplate* pTemplate = Template();
		if (!pTemplate || pTemplate->GetFirstDocPosition() == nullptr) return;
		for (CTextCompareDoc* d : AllComparisons()) if (d->UsesDocument(pDoc)) if (CTextCompareView* v = ViewOf(d)) v->OnSourcePathChanged(pDoc);
	}

	void OnSettingsChanged()
	{
		for (CTextCompareDoc* d : AllComparisons()) if (CTextCompareView* v = ViewOf(d)) v->OnSettingsChanged();
	}

	// ---------------------------------------------------------------------------------------- clipboard

	void SetTestClipboardFile(const CString& strPath) { g_testClipboard = strPath; }

	void CopyToClipboard(HWND hOwner, const CString& strText)
	{
		if (!g_testClipboard.IsEmpty())
		{
			const std::string bytes = ToUtf8(strText);
			CFile file;
			if (file.Open(g_testClipboard, CFile::modeCreate | CFile::modeWrite)) file.Write(bytes.data(), static_cast<UINT>(bytes.size()));
			return;
		}
		if (!::OpenClipboard(hOwner)) return;
		::EmptyClipboard();
		const size_t bytes = (static_cast<size_t>(strText.GetLength()) + 1) * sizeof(wchar_t);
		HGLOBAL hMem = ::GlobalAlloc(GMEM_MOVEABLE, bytes);
		if (hMem)
		{
			if (void* p = ::GlobalLock(hMem))
			{
				memcpy(p, strText.GetString(), bytes);
				::GlobalUnlock(hMem);
				if (!::SetClipboardData(CF_UNICODETEXT, hMem)) ::GlobalFree(hMem);
			}
			else ::GlobalFree(hMem);
		}
		::CloseClipboard();
	}

	// -------------------------------------------------------------------------------------------- tests

	CString TestCommand(const CString& strLine)
	{
		std::vector<CString> f;
		int pos = 0;
		CString line = strLine;
		while (pos >= 0)
		{
			const int tab = line.Find(_T('\t'), pos);
			f.push_back(tab < 0 ? line.Mid(pos) : line.Mid(pos, tab - pos));
			pos = tab < 0 ? -1 : tab + 1;
		}
		const CString cmd = f.empty() ? CString() : f[0];
		auto arg = [&](size_t i) { return i < f.size() ? f[i] : CString(); };
		CTextCompareView* pView = dynamic_cast<CTextCompareView*>(AppUtils::GetMDIActiveView());
		auto findDoc = [](const CString& path) -> CEditorDoc*
		{
			for (CEditorDoc* d : OpenTextDocuments()) if (d->GetPathName().CompareNoCase(path) == 0) return d;
			return nullptr;
		};
		if (cmd == _T("clipboard")) { SetTestClipboardFile(arg(1)); return _T("ok"); }
		if (cmd == _T("compare")) return CompareFiles(arg(1), arg(2)) ? _T("ok") : _T("fail");
		if (cmd == _T("comparesources"))
		{
			// kind:path for each side: f = file, d = open document
			auto make = [&](const CString& spec) -> Source
			{
				if (spec.Left(2) == _T("d:")) return FromDocument(findDoc(spec.Mid(2)));
				return FromFile(spec.Mid(2));
			};
			return CompareSources(make(arg(1)), make(arg(2))) ? _T("ok") : _T("fail");
		}
		if (cmd == _T("saved")) return CompareWithSavedVersion(findDoc(arg(1))) ? _T("ok") : _T("fail");
		if (cmd == _T("selectfor")) { SelectForCompare(FromFile(arg(1))); return _T("ok"); }
		if (cmd == _T("withselected")) { CompareWithSelected(FromFile(arg(1))); return _T("ok"); }
		if (cmd == _T("count")) { CString s; s.Format(_T("%Iu"), AllComparisons().size()); return s; }
		if (cmd == _T("check")) { const CString s = CheckFile(arg(1)); return s.IsEmpty() ? CString(_T("ok")) : s; }
		if (!pView) return _T("no compare view");
		if (cmd == _T("state")) return pView->DescribeState();
		if (cmd == _T("exec")) { pView->Execute(static_cast<UINT>(_ttoi(arg(1)))); return _T("ok"); }
		if (cmd == _T("enabled")) return pView->IsCommandEnabled(static_cast<UINT>(_ttoi(arg(1)))) ? _T("1") : _T("0");
		if (cmd == _T("find")) return pView->Find(arg(1), arg(2) == _T("1"), arg(3) == _T("1"), arg(4) == _T("1"), _ttoi(arg(5)), _ttoi(arg(6))) ? _T("found") : _T("none");
		if (cmd == _T("goto")) return pView->GoToLine(_ttoi(arg(1)), _ttoi(arg(2))) ? _T("ok") : _T("fail");
		if (cmd == _T("expand")) { pView->ExpandAtLine(_ttoi(arg(1)), _ttoi(arg(2))); return _T("ok"); }
		const int nPane = _ttoi(arg(1));
		CEditorCtrl* pPane = pView->Pane(nPane);
		if (!pPane || !pPane->GetSafeHwnd()) return _T("no pane");
		if (cmd == _T("focus")) { pPane->SetFocus(); return _T("ok"); }
		if (cmd == _T("select"))
		{
			pPane->SetFocus();
			const Sci_Position a = pPane->DoCommand(SCI_POSITIONFROMLINE, _ttoi(arg(2))) + _ttoi(arg(4));
			const Sci_Position b = pPane->DoCommand(SCI_POSITIONFROMLINE, _ttoi(arg(3))) + _ttoi(arg(5));
			pPane->DoCommand(SCI_SETSEL, a, b);
			return _T("ok");
		}
		if (cmd == _T("copy")) { pPane->SetFocus(); CopyToClipboard(nullptr, pView->SelectedTextForCopy(nPane)); return _T("ok"); }
		if (cmd == _T("line"))
		{
			const int l = _ttoi(arg(2));
			const Sci_Position s = pPane->DoCommand(SCI_POSITIONFROMLINE, l), e = pPane->DoCommand(SCI_GETLINEENDPOSITION, l);
			std::string buffer(static_cast<size_t>(e - s) + 1, '\0');
			Sci_TextRange tr;
			tr.chrg.cpMin = static_cast<Sci_PositionCR>(s);
			tr.chrg.cpMax = static_cast<Sci_PositionCR>(e);
			tr.lpstrText = &buffer[0];
			pPane->DoCommand(SCI_GETTEXTRANGE, 0, reinterpret_cast<LPARAM>(&tr));
			buffer.resize(static_cast<size_t>(e - s));
			CString margin;
			const int n = static_cast<int>(pPane->DoCommand(SCI_MARGINGETTEXT, l, 0));
			if (n > 0)
			{
				std::string m(static_cast<size_t>(n) + 1, '\0');
				pPane->DoCommand(SCI_MARGINGETTEXT, l, reinterpret_cast<LPARAM>(&m[0]));
				m.resize(static_cast<size_t>(n));
				margin = FromUtf8(m);
			}
			CString out;
			out.Format(_T("markers=%Id\nstyle=%Id\nmargin=%s\ntext="), pPane->DoCommand(SCI_MARKERGET, l), pPane->DoCommand(SCI_GETSTYLEAT, s), (LPCTSTR)margin);
			return out + FromUtf8(buffer);
		}
		if (cmd == _T("styles"))
		{
			// the distinct styles of a line (syntax highlighting check); forces styling first
			const int l = _ttoi(arg(2));
			const Sci_Position s = pPane->DoCommand(SCI_POSITIONFROMLINE, l), e = pPane->DoCommand(SCI_GETLINEENDPOSITION, l);
			pPane->DoCommand(SCI_COLOURISE, 0, e + 1);
			std::set<int> styles;
			for (Sci_Position p = s; p < e; ++p) styles.insert(static_cast<int>(pPane->DoCommand(SCI_GETSTYLEAT, p)));
			CString out;
			for (int st : styles) { CString v; v.Format(_T("%d "), st); out += v; }
			return out;
		}
		if (cmd == _T("indicator"))
		{
			// the ranges of an indicator on a line: "start-end " in bytes of the line
			const int l = _ttoi(arg(2)), ind = _ttoi(arg(3));
			const Sci_Position s = pPane->DoCommand(SCI_POSITIONFROMLINE, l), e = pPane->DoCommand(SCI_GETLINEENDPOSITION, l);
			CString out;
			for (Sci_Position p = s; p < e;)
			{
				if (pPane->DoCommand(SCI_INDICATORVALUEAT, ind, p))
				{
					const Sci_Position end = (std::min)(e, static_cast<Sci_Position>(pPane->DoCommand(SCI_INDICATOREND, ind, p)));
					CString v;
					v.Format(_T("%Id-%Id "), p - s, end - s);
					out += v;
					p = end > p ? end : p + 1;
				}
				else
				{
					const Sci_Position next = pPane->DoCommand(SCI_INDICATOREND, ind, p);
					p = next > p ? next : p + 1;
				}
			}
			return out;
		}
		if (cmd == _T("attack"))
		{
			// every way a key, a paste, IME or a command could change the text: the pane must stay as it was
			auto text = [&]() -> std::string
			{
				const Sci_Position n = pPane->DoCommand(SCI_GETLENGTH);
				const char* p = reinterpret_cast<const char*>(pPane->DoCommand(SCI_GETCHARACTERPOINTER));
				return p ? std::string(p, static_cast<size_t>(n)) : std::string();
			};
			const std::string before = text();
			pPane->SetFocus();
			pPane->DoCommand(SCI_SETSEL, 0, 5);
			HWND h = pPane->GetSafeHwnd();
			::SendMessage(h, WM_CHAR, 'x', 1);
			::SendMessage(h, WM_CHAR, VK_BACK, 1);
			::SendMessage(h, WM_CHAR, VK_RETURN, 1);
			::SendMessage(h, WM_IME_CHAR, 0x4E2D, 1);
			::SendMessage(h, WM_PASTE, 0, 0);
			::SendMessage(h, WM_CUT, 0, 0);
			::SendMessage(h, WM_CLEAR, 0, 0);
			::SendMessage(h, WM_UNDO, 0, 0);
			::SendMessage(h, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(_T("replaced")));
			for (UINT m : { SCI_CUT, SCI_PASTE, SCI_CLEAR, SCI_UNDO, SCI_REDO, SCI_DELETEBACK, SCI_NEWLINE, SCI_TAB, SCI_LINEDELETE, SCI_LINECUT,
				SCI_LINEDUPLICATE, SCI_SELECTIONDUPLICATE, SCI_UPPERCASE, SCI_LOWERCASE, SCI_LINETRANSPOSE, SCI_MOVESELECTEDLINESUP, SCI_DELWORDLEFT, SCI_DELLINERIGHT })
				pPane->DoCommand(m);
			pPane->DoCommand(SCI_REPLACESEL, 0, reinterpret_cast<LPARAM>("replaced"));
			pPane->DoCommand(SCI_ADDTEXT, 3, reinterpret_cast<LPARAM>("abc"));
			pPane->DoCommand(SCI_INSERTTEXT, 0, reinterpret_cast<LPARAM>("abc"));
			pPane->DoCommand(SCI_DELETERANGE, 0, 3);
			CTextCompareDoc* pDoc = pView->GetCompareDocument();
			if (pDoc) pDoc->SetModifiedFlag(TRUE);
			const std::string after = text();
			CString out;
			out.Format(_T("%s modified=%d undo=%d"), before == after ? _T("unchanged") : _T("CHANGED"), pDoc && pDoc->IsModified() ? 1 : 0,
				static_cast<int>(pPane->DoCommand(SCI_CANUNDO)));
			return out;
		}
		return _T("unknown command");
	}
}
