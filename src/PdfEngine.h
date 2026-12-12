/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// Read-only PDF engine on top of PDFium.
//
// PDFium is not thread-safe: every PDFium call of the application runs on one dedicated engine thread
// (Engine::Post / Engine::Call). Results given to the UI are immutable (shared_ptr<const ...>) or plain
// GDI bitmaps handed over with their ownership. Nothing in this file touches a window.

#include <atomic>
#include <condition_variable>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace Pdf
{
	// Page geometry in points, as displayed (the page's own /Rotate applied), origin top-left.
	struct RectF
	{
		float l = 0, t = 0, r = 0, b = 0;
		bool IsEmpty() const { return r <= l || b <= t; }
	};

	struct PageSize
	{
		float width = 0;
		float height = 0;
	};

	struct Link
	{
		RectF rect;              // display space of the page
		int page = -1;           // internal destination
		float y = -1;            // display y of the destination, -1 unknown
		std::wstring uri;        // external link (http, https, mailto only are followed)
	};

	// Text of a page: one entry of boxes per character of text (generated line breaks have an empty box).
	struct PageText
	{
		std::wstring text;
		std::vector<RectF> boxes;
		std::vector<Link> links;
	};

	struct OutlineItem
	{
		std::wstring title;
		int page = -1;
		float y = -1;
		std::vector<OutlineItem> children;
	};

	struct Match
	{
		int page = 0;
		int start = 0;           // index in PageText::text
		int length = 0;
	};

	class Engine
	{
	public:
		enum Priority { PRIORITY_IDLE = 0, PRIORITY_THUMBNAIL = 1, PRIORITY_PREFETCH = 2, PRIORITY_SEARCH = 3, PRIORITY_TEXT = 4, PRIORITY_VISIBLE = 5, PRIORITY_CALL = 9 };
		static Engine& Get();
		void Post(std::function<void()> task, int nPriority);
		// runs on the engine thread and waits for the result
		template <class F> auto Call(F f) -> decltype(f())
		{
			auto task = std::make_shared<std::packaged_task<decltype(f())()>>(std::move(f));
			auto result = task->get_future();
			Post([task]() { (*task)(); }, PRIORITY_CALL);
			return result.get();
		}
		bool IsEngineThread() const { return std::this_thread::get_id() == m_threadId; }
		void Shutdown();   // application exit: pending tasks are dropped, the running one finishes
		static void ShutdownIfStarted();   // does not start the engine when no PDF was opened
		~Engine();
	private:
		Engine();
		void Run();
		struct Task { int nPriority; unsigned long long nOrder; std::function<void()> fn; };
		std::mutex m_mutex;
		std::condition_variable m_wake;
		std::multimap<std::pair<int, unsigned long long>, std::function<void()>> m_queue; // key: (-priority, order)
		unsigned long long m_nOrder = 0;
		bool m_bStop = false;
		std::thread m_thread;
		std::thread::id m_threadId;
	};

	class Document
	{
	public:
		// opens the file read-only (shared with other programs); nError: FPDF_ERR_* (4 = password)
		static std::shared_ptr<Document> Open(const CString& strPath, const std::string& password, unsigned long& nError);
		~Document();   // closes the PDFium document on the engine thread

		int PageCount() const { return static_cast<int>(m_pages.size()); }
		PageSize Page(int i) const { return (i >= 0 && i < PageCount()) ? m_pages[i] : PageSize(); }
		bool CanCopyText() const { return m_bCanCopy; }
		unsigned long long FileSize() const { return m_nFileSize; }

		// ---- engine thread only ----
		// renders the page (view rotation 0..3, clockwise) into a top-down 32-bit DIB section; the part
		// clip (in device pixels of the whole page) when bClip; returns nullptr on failure or too large
		HBITMAP Render(int nPage, float scale, int nRotation, const RECT* pClip, int& nWidth, int& nHeight);
		std::shared_ptr<const PageText> Text(int nPage);
		std::vector<OutlineItem> Outline();

	private:
		Document() = default;
		void* LoadPage(int nPage);   // cached FPDF_PAGE
		void CloseAllPages();
		struct FileAccess;
		std::unique_ptr<FileAccess> m_pFile;
		void* m_hDoc = nullptr;      // FPDF_DOCUMENT
		std::vector<PageSize> m_pages;
		std::vector<std::pair<int, void*>> m_pageCache;                     // recently used FPDF_PAGE
		std::vector<std::pair<int, std::shared_ptr<const PageText>>> m_textCache;
		bool m_bCanCopy = true;
		unsigned long long m_nFileSize = 0;
	};

	// rendering limits: larger pages are rendered in parts (the visible area)
	constexpr long long MAX_PAGE_PIXELS = 24ll * 1024 * 1024;
	constexpr int MAX_BITMAP_SIDE = 16384;

	// view rotation (0..3, clockwise) applied to a point / rectangle of the page display space
	void RotatePoint(const PageSize& size, int nRotation, float x, float y, float& rx, float& ry);
	RectF RotateRect(const PageSize& size, int nRotation, const RectF& rect);
	PageSize RotatedSize(const PageSize& size, int nRotation);
	// inverse: rotated display space -> page display space
	void UnrotatePoint(const PageSize& size, int nRotation, float rx, float ry, float& x, float& y);

	CString ErrorMessage(unsigned long nError);
}
