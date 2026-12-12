/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "MarkdownPreview.h"
#include "MarkdownDoc.h"
#include "MarkdownView.h"
#include "VinaTextApp.h"
#include "EditorDoc.h"
#include "EditorView.h"
#include "Editor.h"
#include "AppUtil.h"
#include "AppSettings.h"
#include "AppTheme.h"
#include "PathUtil.h"
#include "SyntaxEngine.h"
#include "MultiDocTemplateEx.h"
#include "Log.h"

#include <wrl.h>
#include "webview2/WebView2.h"
#include "webview2/WebView2EnvironmentOptions.h"
#include <condition_variable>
#include <deque>
#include <thread>

#pragma comment(lib, "WebView2LoaderStatic.lib")
#pragma comment(lib, "version.lib")

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Callback;
using Microsoft::WRL::Make;

namespace MarkdownPreview
{
	namespace
	{
		std::string Utf8(const CString& s) { return Markdown::WideToUtf8(std::wstring(s.GetString(), s.GetLength())); }

		std::string Lower(std::string s)
		{
			for (auto& c : s) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
			return s;
		}

		// ---------------------------------------------------------------------------------- render thread
		class Worker
		{
		public:
			~Worker()
			{
				// normally stopped by Shutdown() (ExitInstance); never block the process exit here
				{
					std::lock_guard<std::mutex> lock(m_mutex);
					m_bStop = true;
					m_queue.clear();
				}
				m_cv.notify_all();
				if (m_thread.joinable()) m_thread.detach();
			}

			void Submit(Job job)
			{
				std::lock_guard<std::mutex> lock(m_mutex);
				if (m_bStop) return;
				for (auto& waiting : m_queue)
				{
					if (waiting.sink == job.sink) { waiting = std::move(job); m_cv.notify_one(); return; }
				}
				m_queue.push_back(std::move(job));
				if (!m_thread.joinable()) m_thread = std::thread([this] { Run(); });
				m_cv.notify_one();
			}

			void Shutdown()
			{
				{
					std::lock_guard<std::mutex> lock(m_mutex);
					m_bStop = true;
					m_queue.clear();
				}
				m_cv.notify_all();
				if (m_thread.joinable()) m_thread.join();
			}

		private:
			void Run()
			{
				::SetThreadDescription(::GetCurrentThread(), L"VinaText Markdown render");
				for (;;)
				{
					Job job;
					{
						std::unique_lock<std::mutex> lock(m_mutex);
						m_cv.wait(lock, [this] { return m_bStop || !m_queue.empty(); });
						if (m_bStop) return;
						job = std::move(m_queue.front());
						m_queue.pop_front();
					}
					if (!job.sink || job.sink->closed) continue;
					auto out = std::make_unique<RenderOutput>();
					out->generation = job.generation;
					out->sourceBytes = job.markdown.size();
					LARGE_INTEGER f, a, b;
					::QueryPerformanceFrequency(&f);
					::QueryPerformanceCounter(&a);
					try
					{
						out->result = Markdown::Render(job.markdown, job.options, job.highlight.get());
					}
					catch (...)
					{
						out->result = Markdown::Result();
						out->result.ok = false;
					}
					::QueryPerformanceCounter(&b);
					out->milliseconds = (b.QuadPart - a.QuadPart) * 1000.0 / f.QuadPart;
					job.markdown.clear();
					job.markdown.shrink_to_fit();
					job.sink->Deliver(std::move(out));
				}
			}

			std::mutex m_mutex;
			std::condition_variable m_cv;
			std::deque<Job> m_queue;
			std::thread m_thread;
			bool m_bStop = false;
		};

		Worker& TheWorker()
		{
			static Worker worker;
			return worker;
		}

		// ---------------------------------------------------------------------------------- snapshots
		std::shared_ptr<const Markdown::HighlightSet> g_highlight;

		// WebView2 environment
		ComPtr<ICoreWebView2Environment> g_environment;
		bool g_bCreatingEnvironment = false;
		std::vector<EnvironmentCallback> g_waiting;

		int Mix(COLORREF a, COLORREF b, int percentOfB)
		{
			auto c = [&](int shift) { return ((((a >> shift) & 0xFF) * (100 - percentOfB) + ((b >> shift) & 0xFF) * percentOfB) / 100) & 0xFF; };
			return static_cast<int>(c(0) | (c(8) << 8) | (c(16) << 16));
		}

		double Luminance(COLORREF c)
		{
			return 0.2126 * GetRValue(c) + 0.7152 * GetGValue(c) + 0.0722 * GetBValue(c);
		}

		CMultiDocTemplate* PreviewTemplate()
		{
			return theApp.m_pMarkdownDocTemplate;
		}

		CMarkdownView* ViewOf(CMarkdownDoc* pDoc) { return pDoc ? pDoc->GetPreviewView() : nullptr; }
	}

	void Sink::Deliver(std::unique_ptr<RenderOutput> out)
	{
		if (closed) return;
		bool bPost = false;
		{
			std::lock_guard<std::mutex> lock(mutex);
			bPost = !output;   // one wake-up message while a result waits
			output = std::move(out);
		}
		if (bPost && hWnd) ::PostMessage(hWnd, WM_MARKDOWN_RENDERED, 0, 0);
	}

	void Submit(Job job) { TheWorker().Submit(std::move(job)); }

	void Shutdown()
	{
		TheWorker().Shutdown();
		g_highlight.reset();
		ReleaseEnvironment();
	}

	// ------------------------------------------------------------------------------------------- documents

	bool IsMarkdownPath(const CString& strPath)
	{
		const LPCTSTR ext = ::PathFindExtension(strPath);
		if (!ext || !*ext) return false;
		static const LPCTSTR known[] = { _T(".md"), _T(".markdown"), _T(".mdown"), _T(".mkd"), _T(".mkdn"), _T(".mdwn"), _T(".mdtxt"), _T(".mdtext"), _T(".rmd") };
		for (LPCTSTR k : known) if (_tcsicmp(ext, k) == 0) return true;
		return false;
	}

	bool IsMarkdownDocument(CDocument* pDoc)
	{
		CEditorDoc* pEditorDoc = dynamic_cast<CEditorDoc*>(pDoc);
		if (!pEditorDoc) return false;
		if (IsMarkdownPath(pEditorDoc->GetPathName())) return true;
		CEditorView* pView = pEditorDoc->GetEditorView();
		CEditorCtrl* pEditor = pView ? pView->GetEditorCtrl() : nullptr;
		return pEditor && pEditor->GetLanguageId().CompareNoCase(_T("markdown")) == 0;
	}

	bool IsAliveDocument(CDocument* pDoc)
	{
		if (!pDoc) return false;
		for (CDocument* p : AppUtils::GetAllDocuments()) if (p == pDoc) return true;
		return false;
	}

	std::string SourceText(CEditorDoc* pDoc)
	{
		CEditorView* pView = pDoc ? pDoc->GetEditorView() : nullptr;
		CEditorCtrl* pEditor = pView ? pView->GetEditorCtrl() : nullptr;
		if (!pEditor || !pEditor->GetSafeHwnd()) return std::string();
		const auto nLength = pEditor->DoCommand(SCI_GETLENGTH);
		const char* p = reinterpret_cast<const char*>(pEditor->DoCommand(SCI_GETCHARACTERPOINTER));
		if (!p || nLength <= 0) return std::string();
		std::string text(p, static_cast<size_t>(nLength));
		const int nCodePage = static_cast<int>(pEditor->DoCommand(SCI_GETCODEPAGE));
		if (nCodePage != SC_CP_UTF8 && nCodePage != 0)
		{
			// the buffer is in another code page: through UTF-16 to UTF-8
			const int n = ::MultiByteToWideChar(nCodePage, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
			std::wstring wide(n > 0 ? n : 0, L'\0');
			if (n > 0) ::MultiByteToWideChar(nCodePage, 0, text.data(), static_cast<int>(text.size()), &wide[0], n);
			text = Markdown::WideToUtf8(wide);
		}
		return text;
	}

	CMarkdownDoc* FindPreview(CDocument* pSource)
	{
		CMultiDocTemplate* pTemplate = PreviewTemplate();
		if (!pTemplate || !pSource) return nullptr;
		POSITION pos = pTemplate->GetFirstDocPosition();
		while (pos)
		{
			CMarkdownDoc* pDoc = dynamic_cast<CMarkdownDoc*>(pTemplate->GetNextDoc(pos));
			if (pDoc && pDoc->GetSource() == pSource) return pDoc;
		}
		return nullptr;
	}

	int PreviewCount()
	{
		CMultiDocTemplate* pTemplate = PreviewTemplate();
		int n = 0;
		if (!pTemplate) return 0;
		POSITION pos = pTemplate->GetFirstDocPosition();
		while (pos) { pTemplate->GetNextDoc(pos); ++n; }
		return n;
	}

	CMarkdownDoc* OpenPreview(CEditorDoc* pSource)
	{
		CMultiDocTemplateEx* pTemplate = theApp.m_pMarkdownDocTemplate;
		if (!pTemplate || !pSource || !IsAliveDocument(pSource)) return nullptr;
		CMarkdownDoc* pPreview = FindPreview(pSource);
		if (!pPreview && !pSource->GetPathName().IsEmpty())
		{
			// a preview whose source was closed and opened again: it takes the document back
			POSITION pos = pTemplate->GetFirstDocPosition();
			while (pos)
			{
				CMarkdownDoc* pDoc = dynamic_cast<CMarkdownDoc*>(pTemplate->GetNextDoc(pos));
				if (pDoc && !pDoc->GetSource() && pDoc->GetSourcePath().CompareNoCase(pSource->GetPathName()) == 0)
				{
					pDoc->AttachSource(pSource);
					pPreview = pDoc;
					if (CMarkdownView* pView = ViewOf(pDoc)) pView->OnSourceInfoChanged(true);
					break;
				}
			}
		}
		if (pPreview)
		{
			AppUtils::SetActiveDocument(pPreview);
			return pPreview;
		}
		CMarkdownDoc::s_pPendingSource = pSource;
		CDocument* pNew = pTemplate->OpenNewDocument(nullptr, FALSE, TRUE);
		CMarkdownDoc::s_pPendingSource = nullptr;
		pPreview = dynamic_cast<CMarkdownDoc*>(pNew);
		if (pPreview) Log::Write(Log::Level::Debug, Log::Component::Markdown, _T("Markdown preview opened"));
		return pPreview;
	}

	// ------------------------------------------------------------------------------------------- notifications

	void OnSourceModified(CEditorDoc* pSource)
	{
		if (CMarkdownView* pView = ViewOf(FindPreview(pSource))) pView->OnSourceModified();
	}

	void OnSourceScrolled(CEditorDoc* pSource, int nLine)
	{
		if (!theApp.m_pMarkdownDocTemplate || theApp.m_pMarkdownDocTemplate->GetFirstDocPosition() == nullptr) return;   // the common case: no preview
		if (CMarkdownView* pView = ViewOf(FindPreview(pSource))) pView->OnSourceScrolled(nLine);
	}

	void OnSourcePathChanged(CEditorDoc* pSource)
	{
		if (CMarkdownDoc* pDoc = FindPreview(pSource))
		{
			pDoc->UpdateFromSource();
			if (CMarkdownView* pView = ViewOf(pDoc)) pView->OnSourceInfoChanged(false);
		}
	}

	void OnSourceSaved(CEditorDoc* pSource)
	{
		if (CMarkdownDoc* pDoc = FindPreview(pSource))
		{
			pDoc->UpdateFromSource();
			if (CMarkdownView* pView = ViewOf(pDoc)) pView->OnSourceInfoChanged(true);
		}
	}

	void OnSourceClosing(CEditorDoc* pSource)
	{
		CMarkdownDoc* pDoc = FindPreview(pSource);
		if (!pDoc) return;
		pDoc->UpdateFromSource();
		pDoc->DetachSource();
		if (CMarkdownView* pView = ViewOf(pDoc)) pView->OnSourceClosed();
	}

	void OnSettingsChanged()
	{
		g_highlight.reset();
		CMultiDocTemplate* pTemplate = PreviewTemplate();
		if (!pTemplate) return;
		POSITION pos = pTemplate->GetFirstDocPosition();
		while (pos)
		{
			if (CMarkdownView* pView = ViewOf(dynamic_cast<CMarkdownDoc*>(pTemplate->GetNextDoc(pos)))) pView->OnSettingsChanged();
		}
	}

	// ------------------------------------------------------------------------------------------- configuration

	Markdown::Options CurrentOptions()
	{
		const CAppSettings& s = AppSettingMgr;
		Markdown::Options o;
		o.tables = s.m_bMarkdownTables != FALSE;
		o.strikethrough = s.m_bMarkdownStrikethrough != FALSE;
		o.taskLists = s.m_bMarkdownTaskLists != FALSE;
		o.autolinks = s.m_bMarkdownAutolinks != FALSE;
		o.alerts = s.m_bMarkdownAlerts != FALSE;
		o.highlight = s.m_bMarkdownHighlightCode != FALSE;
		o.allowRawHtml = s.m_bMarkdownAllowRawHtml != FALSE;
		o.allowRemoteImages = s.m_bMarkdownAllowRemoteImages != FALSE;
		return o;
	}

	Markdown::LocalPolicy CurrentLocalPolicy()
	{
		switch (AppSettingMgr.m_nMarkdownLocalResources)
		{
		case 1: return Markdown::LocalPolicy::AnyLocal;
		case 2: return Markdown::LocalPolicy::None;
		default: return Markdown::LocalPolicy::DocumentFolder;
		}
	}

	Markdown::Appearance CurrentAppearance()
	{
		const CAppSettings& s = AppSettingMgr;
		Markdown::Appearance a;
		a.fontFamily = Utf8(s.m_strMarkdownFontFamily);
		a.codeFontFamily = Utf8(s.m_strMarkdownCodeFontFamily);
		a.fontSizePx = (std::max)(8, (std::min)(48, s.m_nMarkdownFontSize));
		a.codeFontSizePx = (std::max)(8, (std::min)(48, s.m_nMarkdownCodeFontSize));
		a.lineHeightPercent = (std::max)(100, (std::min)(300, s.m_nMarkdownLineHeight));
		a.maxWidthPx = (std::max)(0, (std::min)(4000, s.m_nMarkdownMaxWidth));
		return a;
	}

	Markdown::ThemeColors CurrentTheme()
	{
		using AppTheme::Role;
		Markdown::ThemeColors t;
		const auto highlight = CurrentHighlight();
		const COLORREF background = highlight && highlight->editorBack >= 0 ? static_cast<COLORREF>(highlight->editorBack) : THEME_COLOR(Background);
		const COLORREF text = highlight && highlight->editorFore >= 0 ? static_cast<COLORREF>(highlight->editorFore) : THEME_COLOR(Foreground);
		// the page follows the editor colors; dark when the background is dark (the syntax theme may differ from the window)
		t.dark = Luminance(background) < 128;
		t.background = static_cast<int>(background);
		t.text = static_cast<int>(text);
		t.heading = t.text;
		t.secondaryText = Mix(text, background, 35);
		t.link = static_cast<int>(THEME_COLOR(Accent));
		if (std::abs(Luminance(static_cast<COLORREF>(t.link)) - Luminance(background)) < 60)
			t.link = t.dark ? 0xFAA658 : 0xD26909;   // the accent is too close to the background: a readable blue
		t.border = Mix(background, text, 18);
		t.rule = Mix(background, text, 15);
		t.tableHeader = Mix(background, text, 6);
		t.tableStripe = Mix(background, text, 3);
		t.quoteText = Mix(text, background, 30);
		t.quoteBorder = Mix(background, text, 22);
		t.inlineCodeBack = Mix(background, text, 10);
		t.inlineCodeText = t.text;
		t.codeBack = Mix(background, text, 5);
		t.codeText = t.text;
		t.taskAccent = t.link;
		t.scrollbarThumb = Mix(background, text, 28);
		t.scrollbarTrack = t.background;
		t.selection = static_cast<int>(THEME_COLOR(SelectionBackground));
		if (t.dark) { t.findBack = 0x2E7A9C; t.findCurrentBack = 0x1E8FE6; t.findText = 0xFFFFFF; }
		return t;
	}

	std::shared_ptr<const Markdown::HighlightSet> CurrentHighlight()
	{
		if (g_highlight) return g_highlight;
		auto set = std::make_shared<Markdown::HighlightSet>();
		Syntax::Engine& engine = Syntax::Engine::Instance();
		if (engine.IsReady() && !AppSettingMgr.m_bUseLegacySyntaxEngine)
		{
			set->createLexer = reinterpret_cast<Markdown::CreateLexerFn>(engine.CreateLexerFunction());
			const Syntax::ApplyContext ctx = engine.CommittedContext();
			const Syntax::StyleSpec editor = engine.ResolveEditorStyle(ctx);
			set->editorFore = editor.fore;
			set->editorBack = editor.back;
			for (const Syntax::LanguageDefinition* def : engine.Languages())
			{
				if (!def || def->IsPlainText() || !engine.IsLexerAvailable(def->lexer)) continue;
				Markdown::HighlightLanguage language;
				language.id = def->id;
				language.lexer = def->lexer;
				for (int k = 0; k < 9; ++k)
				{
					const std::string words = def->EffectiveKeywords(k);
					if (!words.empty() || def->keywords.count(k)) language.keywords[k] = words;
				}
				language.properties = def->properties;
				const Syntax::LexerInfo& info = engine.GetLexerInfo(def->lexer);
				std::set<int> styleIds;
				for (const auto& s : info.styles) styleIds.insert(s.id);
				if (ctx.theme)
				{
					auto l = ctx.theme->languages.find(def->id);
					if (l != ctx.theme->languages.end()) for (const auto& s : l->second) styleIds.insert(s.first);
					auto x = ctx.theme->lexers.find(def->lexer);
					if (x != ctx.theme->lexers.end()) for (const auto& s : x->second) styleIds.insert(s.first);
				}
				if (ctx.overrides)
				{
					auto l = ctx.overrides->languages.find(def->id);
					if (l != ctx.overrides->languages.end()) for (const auto& s : l->second) styleIds.insert(s.first);
					auto x = ctx.overrides->lexers.find(def->lexer);
					if (x != ctx.overrides->lexers.end()) for (const auto& s : x->second) styleIds.insert(s.first);
				}
				for (int id : styleIds)
				{
					if (id < 0 || id > 255 || (id >= STYLE_DEFAULT && id <= STYLE_LASTPREDEFINED)) continue;
					const Syntax::StyleSpec s = engine.ResolveStyle(*def, id, engine.CategoryOfStyle(info, id), ctx);
					Markdown::HighlightStyle h;
					h.fore = s.fore;
					h.back = (s.back >= 0 && s.back != editor.back) ? s.back : -1;   // the code block background shows through
					h.bold = s.bold;
					h.italic = s.italic;
					h.underline = s.underline;
					if (h.fore >= 0 || h.back >= 0 || h.bold > 0 || h.italic > 0 || h.underline > 0) language.styles[id] = h;
				}
				const int index = static_cast<int>(set->languages.size());
				set->languages.push_back(std::move(language));
				set->lookup.emplace(Lower(def->id), index);
				for (const auto& alias : def->aliases) set->lookup.emplace(Lower(alias), index);
				for (const auto& ext : def->extensions) set->lookup.emplace(Lower(ext.size() > 1 && ext[0] == '.' ? ext.substr(1) : ext), index);
			}
			// fence names people write that are not ids, aliases or extensions of the configuration
			static const char* const common[][2] = {
				{ "c++", "cpp" }, { "js", "javascript" }, { "jsx", "javascript" }, { "ts", "typescript" }, { "tsx", "typescript" },
				{ "py", "python" }, { "python3", "python" }, { "sh", "bash" }, { "shell", "bash" }, { "zsh", "bash" }, { "console", "bash" },
				{ "ps", "powershell" }, { "ps1", "powershell" }, { "pwsh", "powershell" }, { "cs", "csharp" }, { "c#", "csharp" },
				{ "rb", "ruby" }, { "rs", "rust" }, { "golang", "go" }, { "yml", "yaml" }, { "md", "markdown" }, { "htm", "html" },
				{ "xhtml", "html" }, { "svg", "xml" }, { "bat", "batch" }, { "cmd", "batch" }, { "jsonc", "json" }, { "vb", "visualbasic" },
				{ "f90", "fortran" }, { "pl", "perl" }, { "kt", "kotlin" }, { "objc", "objectivec" }, { "make", "makefile" },
			};
			for (const auto& c : common)
			{
				auto target = set->lookup.find(c[1]);
				if (target != set->lookup.end()) set->lookup.emplace(c[0], target->second);
			}
		}
		g_highlight = set;
		return g_highlight;
	}

	// ------------------------------------------------------------------------------------------- WebView2

	bool IsRuntimeInstalled(CString* pVersion)
	{
		LPWSTR version = nullptr;
		const HRESULT hr = ::GetAvailableCoreWebView2BrowserVersionString(nullptr, &version);
		const bool ok = SUCCEEDED(hr) && version && *version;
		if (pVersion) *pVersion = version ? version : L"";
		if (version) ::CoTaskMemFree(version);
		return ok;
	}

	CString RuntimeDownloadUrl()
	{
		return _T("https://developer.microsoft.com/microsoft-edge/webview2/");
	}

	void GetEnvironment(EnvironmentCallback callback)
	{
		if (g_environment)
		{
			callback(S_OK, g_environment.Get());
			return;
		}
		g_waiting.push_back(std::move(callback));
		if (g_bCreatingEnvironment) return;
		g_bCreatingEnvironment = true;

		auto finish = [](HRESULT hr, ICoreWebView2Environment* pEnvironment)
		{
			g_bCreatingEnvironment = false;
			if (SUCCEEDED(hr) && pEnvironment) g_environment = pEnvironment;
			else Log::Writef(Log::Level::Warning, Log::Component::Markdown, _T("Markdown preview: WebView2 is not available (0x%08X)"), static_cast<unsigned>(hr));
			std::vector<EnvironmentCallback> waiting;
			waiting.swap(g_waiting);
			for (auto& cb : waiting) cb(SUCCEEDED(hr) && pEnvironment ? S_OK : (FAILED(hr) ? hr : E_FAIL), g_environment.Get());
		};

		// the browser process does no background work of its own: no component updates, sync, pings or reporting
		auto options = Make<CoreWebView2EnvironmentOptions>();
		options->put_AdditionalBrowserArguments(L"--disable-background-networking --disable-component-update --disable-sync --no-pings "
			L"--disable-domain-reliability --disable-breakpad --disable-features=msSmartScreenProtection,msEdgeShopping,AutofillServerCommunication,OptimizationHints");
		options->put_Language(L"en-US");
		CString strUserData = PathUtils::GetVinaTextAppDataPath();
		if (!strUserData.IsEmpty() && strUserData.Right(1) != _T("\\")) strUserData += _T("\\");
		strUserData += _T("WebView2");
		const HRESULT hr = ::CreateCoreWebView2EnvironmentWithOptions(nullptr, strUserData, options.Get(),
			Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>([finish](HRESULT result, ICoreWebView2Environment* pEnvironment) -> HRESULT
			{
				finish(result, pEnvironment);
				return S_OK;
			}).Get());
		if (FAILED(hr)) finish(hr, nullptr);
	}

	void ReleaseEnvironment()
	{
		g_environment.Reset();
		g_waiting.clear();
	}
}
