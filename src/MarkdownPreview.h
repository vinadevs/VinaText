/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// Markdown preview: the link between Markdown editor documents and their preview tabs.
//
//   MarkdownRenderer  : Markdown -> HTML (MD4C), sanitizing, code highlighting, page and CSS (no MFC, no WebView2)
//   MarkdownResource  : the local files a preview may read (images) or open (links)
//   MarkdownPreview   : this file: one render thread, configuration snapshots (settings, theme, syntax colors),
//                       the shared WebView2 environment, and the registry source document -> preview document
//   CMarkdownDoc/View : the preview tab (toolbar, find bar, WebView2 host)
//
// A preview never writes its source. The source stays an ordinary editable text document.

#include "MarkdownRenderer.h"
#include "MarkdownResource.h"
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>

class CEditorDoc;
class CMarkdownDoc;
struct ICoreWebView2Environment;

namespace MarkdownPreview
{
	constexpr UINT WM_MARKDOWN_RENDERED = WM_APP + 0x330;   // to the view: a render finished (no payload)
	constexpr UINT WM_MARKDOWN_RESOURCE = WM_APP + 0x331;   // to the view: a local image was read (no payload)

	struct RenderOutput
	{
		unsigned generation = 0;
		Markdown::Result result;
		double milliseconds = 0;
		size_t sourceBytes = 0;
	};

	// shared by a view and the render thread; outlives the view when a render is still running
	struct Sink
	{
		HWND hWnd = nullptr;
		std::atomic<bool> closed{ false };
		std::mutex mutex;
		std::unique_ptr<RenderOutput> output;   // the latest finished render, taken by the view
		void Deliver(std::unique_ptr<RenderOutput> out);
	};

	struct Job
	{
		std::shared_ptr<Sink> sink;
		unsigned generation = 0;
		std::string markdown;
		Markdown::Options options;
		std::shared_ptr<const Markdown::HighlightSet> highlight;
	};

	void Submit(Job job);       // a job still waiting for the same sink is replaced (only the latest text matters)
	void Shutdown();            // application exit: the thread ends, waiting jobs are dropped

	// documents
	bool IsMarkdownPath(const CString& strPath);
	bool IsMarkdownDocument(CDocument* pDoc);          // an editor document with a Markdown extension or language
	bool IsAliveDocument(CDocument* pDoc);             // still open
	std::string SourceText(CEditorDoc* pDoc);          // UTF-8
	CMarkdownDoc* FindPreview(CDocument* pSource);
	CMarkdownDoc* OpenPreview(CEditorDoc* pSource);    // the existing preview or a new one, activated
	int PreviewCount();

	// notifications from editor documents (cheap when the document has no preview)
	void OnSourceModified(CEditorDoc* pSource);
	void OnSourceScrolled(CEditorDoc* pSource, int nLine);   // first visible document line, 1-based
	void OnSourcePathChanged(CEditorDoc* pSource);
	void OnSourceSaved(CEditorDoc* pSource);
	void OnSourceClosing(CEditorDoc* pSource);
	void OnSettingsChanged();                                 // settings, application theme, syntax colors

	// configuration snapshots (UI thread)
	Markdown::Options CurrentOptions();
	Markdown::ThemeColors CurrentTheme();
	Markdown::Appearance CurrentAppearance();
	std::shared_ptr<const Markdown::HighlightSet> CurrentHighlight();   // built once, rebuilt after a theme or syntax change
	Markdown::LocalPolicy CurrentLocalPolicy();

	// the WebView2 environment shared by every preview (created on first use, released at exit)
	using EnvironmentCallback = std::function<void(HRESULT hr, ICoreWebView2Environment* pEnvironment)>;
	void GetEnvironment(EnvironmentCallback callback);
	bool IsRuntimeInstalled(CString* pVersion = nullptr);
	CString RuntimeDownloadUrl();
	void ReleaseEnvironment();
}
