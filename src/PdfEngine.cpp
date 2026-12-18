/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "VirtualFile.h"
#include "PdfEngine.h"
#include "pdf/PDFium/fpdfview.h"
#include "pdf/PDFium/fpdf_text.h"
#include "pdf/PDFium/fpdf_doc.h"

#pragma comment(lib, "pdf\\PDFium\\lib\\pdfium.dll.lib")

namespace Pdf
{
	// ------------------------------------------------------------------------------------------- engine

	namespace { std::atomic<bool> g_bEngineStarted{ false }; }

	Engine& Engine::Get()
	{
		static Engine engine;
		g_bEngineStarted = true;
		return engine;
	}

	void Engine::ShutdownIfStarted()
	{
		if (g_bEngineStarted) Get().Shutdown();
	}

	Engine::Engine()
	{
		m_thread = std::thread([this]() { Run(); });
		m_threadId = m_thread.get_id();
	}

	Engine::~Engine()
	{
		// normally stopped by Shutdown() from the application; never block in static destruction
		if (m_thread.joinable()) m_thread.detach();
	}

	void Engine::Post(std::function<void()> task, int nPriority)
	{
		{
			std::lock_guard<std::mutex> lock(m_mutex);
			if (!m_bStop)
			{
				m_queue.emplace(std::make_pair(-nPriority, m_nOrder++), std::move(task));
				m_wake.notify_one();
				return;
			}
		}
		// stopped (application exit): nothing else uses PDFium any more, run here (only "Call" tasks matter)
		if (nPriority == PRIORITY_CALL) task();
	}

	void Engine::Run()
	{
		FPDF_LIBRARY_CONFIG config = {};
		config.version = 2;
		config.m_pUserFontPaths = nullptr;
		config.m_pIsolate = nullptr;      // no V8: PDF JavaScript is never run
		config.m_v8EmbedderSlot = 0;
		FPDF_InitLibraryWithConfig(&config);
		for (;;)
		{
			std::function<void()> task;
			{
				std::unique_lock<std::mutex> lock(m_mutex);
				m_wake.wait(lock, [this]() { return m_bStop || !m_queue.empty(); });
				if (m_bStop) break;
				auto it = m_queue.begin();
				task = std::move(it->second);
				m_queue.erase(it);
			}
			try { task(); }
			catch (...) { /* a task must not end the engine thread */ }
		}
		FPDF_DestroyLibrary();
	}

	void Engine::Shutdown()
	{
		decltype(m_queue) dropped;
		{
			std::lock_guard<std::mutex> lock(m_mutex);
			m_bStop = true;
			dropped.swap(m_queue);
			m_wake.notify_all();
		}
		if (m_thread.joinable() && !IsEngineThread()) m_thread.join();
	}

	// ------------------------------------------------------------------------------------------ geometry

	PageSize RotatedSize(const PageSize& size, int nRotation)
	{
		return (nRotation & 1) ? PageSize{ size.height, size.width } : size;
	}

	void RotatePoint(const PageSize& s, int nRotation, float x, float y, float& rx, float& ry)
	{
		switch (nRotation & 3)
		{
		case 1: rx = s.height - y; ry = x; break;              // 90 degrees clockwise
		case 2: rx = s.width - x; ry = s.height - y; break;
		case 3: rx = y; ry = s.width - x; break;               // 90 degrees counter-clockwise
		default: rx = x; ry = y; break;
		}
	}

	void UnrotatePoint(const PageSize& s, int nRotation, float rx, float ry, float& x, float& y)
	{
		switch (nRotation & 3)
		{
		case 1: x = ry; y = s.height - rx; break;
		case 2: x = s.width - rx; y = s.height - ry; break;
		case 3: x = s.width - ry; y = rx; break;
		default: x = rx; y = ry; break;
		}
	}

	RectF RotateRect(const PageSize& size, int nRotation, const RectF& rect)
	{
		float x1, y1, x2, y2;
		RotatePoint(size, nRotation, rect.l, rect.t, x1, y1);
		RotatePoint(size, nRotation, rect.r, rect.b, x2, y2);
		return RectF{ (std::min)(x1, x2), (std::min)(y1, y2), (std::max)(x1, x2), (std::max)(y1, y2) };
	}

	CString ErrorMessage(unsigned long nError)
	{
		switch (nError)
		{
		case FPDF_ERR_SUCCESS: return Loc::T("pdf.no_error", L"No error.");
		case FPDF_ERR_FILE: return Loc::T("pdf.the_file_cannot_be_opened", L"The file cannot be opened.");
		case FPDF_ERR_FORMAT: return Loc::T("pdf.the_file_is_not_a_pdf_document_or_it", L"The file is not a PDF document or it is damaged.");
		case FPDF_ERR_PASSWORD: return Loc::T("pdf.the_password_is_wrong", L"The password is wrong.");
		case FPDF_ERR_SECURITY: return Loc::T("pdf.the_document_uses_an_unsupported_security", L"The document uses an unsupported security scheme.");
		case FPDF_ERR_PAGE: return Loc::T("pdf.a_page_could_not_be_loaded", L"A page could not be loaded.");
		default: return Loc::T("pdf.the_document_cannot_be_opened_unknown_error", L"The document cannot be opened (unknown error).");
		}
	}

	// ------------------------------------------------------------------------------------------ document

	// file read through our own handle: shared for reading, writing and deleting so that other programs can
	// still update the PDF (the viewer then reloads)
	struct Document::FileAccess
	{
		HANDLE hFile = INVALID_HANDLE_VALUE;
		FPDF_FILEACCESS access = {};
		VirtualFile::FilePtr entry;            // an archive entry: read from memory
		~FileAccess() { if (hFile != INVALID_HANDLE_VALUE) ::CloseHandle(hFile); }
		static int GetBlock(void* param, unsigned long position, unsigned char* pBuf, unsigned long size)
		{
			FileAccess* self = static_cast<FileAccess*>(param);
			if (self->entry)
			{
				const Archive::Bytes& b = *self->entry->bytes;
				if (position > b.size() || size > b.size() - position) return 0;
				memcpy(pBuf, b.data() + position, size);
				return 1;
			}
			OVERLAPPED ov = {};
			ov.Offset = position;
			DWORD read = 0;
			return ::ReadFile(self->hFile, pBuf, size, &read, &ov) && read == size ? 1 : 0;
		}
	};

	std::shared_ptr<Document> Document::Open(const CString& strPath, const std::string& password, unsigned long& nError)
	{
		return Engine::Get().Call([&]() -> std::shared_ptr<Document>
		{
			nError = FPDF_ERR_FILE;
			std::shared_ptr<Document> doc(new Document());
			auto file = std::make_unique<FileAccess>();
			if (VirtualFile::Is(strPath))
			{
				file->entry = VirtualFile::Find(strPath);
				if (!file->entry || !file->entry->bytes) return nullptr;
			}
			else file->hFile = ::CreateFileW(strPath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_RANDOM_ACCESS, nullptr);
			if (!file->entry && file->hFile == INVALID_HANDLE_VALUE) return nullptr;
			LARGE_INTEGER size = {};
			if (file->entry) size.QuadPart = static_cast<LONGLONG>(file->entry->bytes->size());
			if ((!file->entry && !::GetFileSizeEx(file->hFile, &size)) || size.QuadPart <= 0) { nError = FPDF_ERR_FORMAT; return nullptr; }
			doc->m_nFileSize = static_cast<unsigned long long>(size.QuadPart);
			const char* szPassword = password.empty() ? nullptr : password.c_str();
			if (size.QuadPart < 0xFFFFFFFFll)
			{
				file->access.m_FileLen = static_cast<unsigned long>(size.QuadPart);
				file->access.m_GetBlock = &FileAccess::GetBlock;
				file->access.m_Param = file.get();
				doc->m_hDoc = FPDF_LoadCustomDocument(&file->access, szPassword);
				doc->m_pFile = std::move(file);
			}
			else
			{
				// 4 GB and more: PDFium reads the file itself (UTF-8 path)
				file.reset();
				const int nBytes = ::WideCharToMultiByte(CP_UTF8, 0, strPath, -1, nullptr, 0, nullptr, nullptr);
				std::string utf8(nBytes > 0 ? nBytes : 1, '\0');
				::WideCharToMultiByte(CP_UTF8, 0, strPath, -1, &utf8[0], nBytes, nullptr, nullptr);
				doc->m_hDoc = FPDF_LoadDocument(utf8.c_str(), szPassword);
			}
			if (!doc->m_hDoc)
			{
				nError = FPDF_GetLastError();
				return nullptr;
			}
			const int nPages = FPDF_GetPageCount(static_cast<FPDF_DOCUMENT>(doc->m_hDoc));
			if (nPages <= 0)
			{
				nError = FPDF_ERR_PAGE;
				return nullptr;   // ~Document closes the handle
			}
			doc->m_pages.resize(nPages);
			for (int i = 0; i < nPages; ++i)
			{
				FS_SIZEF sz = {};
				if (!FPDF_GetPageSizeByIndexF(static_cast<FPDF_DOCUMENT>(doc->m_hDoc), i, &sz)) sz = { 612, 792 };
				// damaged documents: keep sizes sane (1 pt .. 200 inches)
				auto sane = [](float v, float fallback) { return (v >= 1.0f && v <= 14400.0f) ? v : fallback; };
				doc->m_pages[i] = PageSize{ sane(sz.width, 612), sane(sz.height, 792) };
			}
			const unsigned long perms = FPDF_GetDocPermissions(static_cast<FPDF_DOCUMENT>(doc->m_hDoc));
			doc->m_bCanCopy = (perms & 0x10) != 0;   // bit 5: copy or extract text
			nError = FPDF_ERR_SUCCESS;
			return doc;
		});
	}

	Document::~Document()
	{
		auto close = [this]()
		{
			CloseAllPages();
			m_textCache.clear();
			if (m_hDoc) FPDF_CloseDocument(static_cast<FPDF_DOCUMENT>(m_hDoc));
			m_hDoc = nullptr;
			m_pFile.reset();
		};
		if (Engine::Get().IsEngineThread()) close();
		else Engine::Get().Call([&]() { close(); });
	}

	void* Document::LoadPage(int nPage)
	{
		for (size_t i = 0; i < m_pageCache.size(); ++i)
		{
			if (m_pageCache[i].first == nPage)
			{
				auto entry = m_pageCache[i];
				m_pageCache.erase(m_pageCache.begin() + i);
				m_pageCache.insert(m_pageCache.begin(), entry);
				return entry.second;
			}
		}
		FPDF_PAGE page = FPDF_LoadPage(static_cast<FPDF_DOCUMENT>(m_hDoc), nPage);
		if (!page) return nullptr;
		m_pageCache.insert(m_pageCache.begin(), { nPage, page });
		while (m_pageCache.size() > 6)
		{
			FPDF_ClosePage(static_cast<FPDF_PAGE>(m_pageCache.back().second));
			m_pageCache.pop_back();
		}
		return page;
	}

	void Document::CloseAllPages()
	{
		for (auto& entry : m_pageCache) FPDF_ClosePage(static_cast<FPDF_PAGE>(entry.second));
		m_pageCache.clear();
	}

	HBITMAP Document::Render(int nPage, float scale, int nRotation, const RECT* pClip, int& nWidth, int& nHeight)
	{
		nWidth = nHeight = 0;
		if (nPage < 0 || nPage >= PageCount() || !(scale > 0)) return nullptr;
		const PageSize rotated = RotatedSize(m_pages[nPage], nRotation);
		const long long fullW = static_cast<long long>(rotated.width * scale + 0.5f);
		const long long fullH = static_cast<long long>(rotated.height * scale + 0.5f);
		if (fullW <= 0 || fullH <= 0 || fullW > 1000000 || fullH > 1000000) return nullptr;
		RECT part = { 0, 0, static_cast<LONG>(fullW), static_cast<LONG>(fullH) };
		if (pClip) ::IntersectRect(&part, &part, pClip);
		const long long w = part.right - part.left, h = part.bottom - part.top;
		if (w <= 0 || h <= 0 || w > MAX_BITMAP_SIDE || h > MAX_BITMAP_SIDE || w * h > MAX_PAGE_PIXELS) return nullptr;
		FPDF_PAGE page = static_cast<FPDF_PAGE>(LoadPage(nPage));
		if (!page) return nullptr;

		BITMAPINFO bmi = {};
		bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
		bmi.bmiHeader.biWidth = static_cast<LONG>(w);
		bmi.bmiHeader.biHeight = -static_cast<LONG>(h);   // top-down, like PDFium
		bmi.bmiHeader.biPlanes = 1;
		bmi.bmiHeader.biBitCount = 32;
		bmi.bmiHeader.biCompression = BI_RGB;
		void* pBits = nullptr;
		HBITMAP hBitmap = ::CreateDIBSection(nullptr, &bmi, DIB_RGB_COLORS, &pBits, nullptr, 0);
		if (!hBitmap || !pBits) return nullptr;
		const int stride = static_cast<int>(w) * 4;
		FPDF_BITMAP bitmap = FPDFBitmap_CreateEx(static_cast<int>(w), static_cast<int>(h), FPDFBitmap_BGRx, pBits, stride);
		if (!bitmap) { ::DeleteObject(hBitmap); return nullptr; }
		FPDFBitmap_FillRect(bitmap, 0, 0, static_cast<int>(w), static_cast<int>(h), 0xFFFFFFFF);
		// annotations' appearances are drawn (read-only), no forms, no JavaScript
		FPDF_RenderPageBitmap(bitmap, page, -part.left, -part.top, static_cast<int>(fullW), static_cast<int>(fullH), nRotation & 3, FPDF_ANNOT);
		FPDFBitmap_Destroy(bitmap);   // the pixels belong to the DIB section
		::GdiFlush();
		nWidth = static_cast<int>(w);
		nHeight = static_cast<int>(h);
		return hBitmap;
	}

	namespace
	{
		// page space (PDF user space) -> display space in points (top-left origin, page /Rotate applied)
		struct DisplayMapper
		{
			FPDF_PAGE page;
			PageSize size;
			static constexpr int K = 16;   // sub-point precision of FPDF_PageToDevice (integer device)
			bool ToDisplay(double x, double y, float& dx, float& dy) const
			{
				double ox = 0, oy = 0;
				int ix = 0, iy = 0;
				if (!FPDF_PageToDevice(page, 0, 0, static_cast<int>(size.width * K), static_cast<int>(size.height * K), 0, x, y, &ix, &iy)) return false;
				(void)ox; (void)oy;
				dx = ix / static_cast<float>(K);
				dy = iy / static_cast<float>(K);
				return true;
			}
			RectF ToDisplayRect(double l, double t, double r, double b) const
			{
				float x1, y1, x2, y2;
				if (!ToDisplay(l, t, x1, y1) || !ToDisplay(r, b, x2, y2)) return RectF();
				return RectF{ (std::min)(x1, x2), (std::min)(y1, y2), (std::max)(x1, x2), (std::max)(y1, y2) };
			}
		};

		void Utf16Append(std::wstring& s, unsigned int cp, std::vector<RectF>& boxes, const RectF& box)
		{
			if (cp >= 0x10000 && cp <= 0x10FFFF)
			{
				cp -= 0x10000;
				s += static_cast<wchar_t>(0xD800 + (cp >> 10));
				s += static_cast<wchar_t>(0xDC00 + (cp & 0x3FF));
				boxes.push_back(box);
				boxes.push_back(box);
			}
			else
			{
				s += static_cast<wchar_t>(cp ? cp : 0xFFFD);
				boxes.push_back(box);
			}
		}
	}

	std::shared_ptr<const PageText> Document::Text(int nPage)
	{
		for (size_t i = 0; i < m_textCache.size(); ++i)
		{
			if (m_textCache[i].first == nPage)
			{
				auto entry = m_textCache[i];
				m_textCache.erase(m_textCache.begin() + i);
				m_textCache.insert(m_textCache.begin(), entry);
				return entry.second;
			}
		}
		auto text = std::make_shared<PageText>();
		FPDF_PAGE page = (nPage >= 0 && nPage < PageCount()) ? static_cast<FPDF_PAGE>(LoadPage(nPage)) : nullptr;
		if (page)
		{
			const DisplayMapper map{ page, m_pages[nPage] };
			FPDF_TEXTPAGE tp = FPDFText_LoadPage(page);
			if (tp)
			{
				const int n = (std::min)(FPDFText_CountChars(tp), 2000000);
				text->text.reserve(n);
				text->boxes.reserve(n);
				for (int i = 0; i < n; ++i)
				{
					const unsigned int cp = FPDFText_GetUnicode(tp, i);
					double l = 0, r = 0, b = 0, t = 0;
					RectF box;
					if (cp != '\r' && cp != '\n' && FPDFText_GetCharBox(tp, i, &l, &r, &b, &t)) box = map.ToDisplayRect(l, t, r, b);
					Utf16Append(text->text, cp, text->boxes, box);
				}
				FPDFText_ClosePage(tp);
			}
			// links: rectangles and targets; launch / JavaScript / remote actions are ignored
			int pos = 0;
			FPDF_LINK link = nullptr;
			for (int guard = 0; guard < 2000 && FPDFLink_Enumerate(page, &pos, &link); ++guard)
			{
				FS_RECTF rc = {};
				if (!FPDFLink_GetAnnotRect(link, &rc)) continue;
				Link item;
				item.rect = map.ToDisplayRect(rc.left, rc.top, rc.right, rc.bottom);
				FPDF_DEST dest = FPDFLink_GetDest(static_cast<FPDF_DOCUMENT>(m_hDoc), link);
				if (!dest)
				{
					FPDF_ACTION action = FPDFLink_GetAction(link);
					const unsigned long type = action ? FPDFAction_GetType(action) : PDFACTION_UNSUPPORTED;
					if (type == PDFACTION_GOTO) dest = FPDFAction_GetDest(static_cast<FPDF_DOCUMENT>(m_hDoc), action);
					else if (type == PDFACTION_URI)
					{
						const unsigned long len = FPDFAction_GetURIPath(static_cast<FPDF_DOCUMENT>(m_hDoc), action, nullptr, 0);
						if (len > 1 && len < 8192)
						{
							std::string uri(len, '\0');
							FPDFAction_GetURIPath(static_cast<FPDF_DOCUMENT>(m_hDoc), action, &uri[0], len);
							uri.resize(strlen(uri.c_str()));
							item.uri.assign(uri.begin(), uri.end());   // 7-bit ASCII by the PDF specification
						}
					}
				}
				if (dest)
				{
					item.page = FPDFDest_GetDestPageIndex(static_cast<FPDF_DOCUMENT>(m_hDoc), dest);
					if (item.page >= PageCount()) item.page = -1;
				}
				if (item.page >= 0 || !item.uri.empty()) text->links.push_back(std::move(item));
			}
		}
		std::shared_ptr<const PageText> result = text;
		m_textCache.insert(m_textCache.begin(), { nPage, result });
		while (m_textCache.size() > 48) m_textCache.pop_back();
		return result;
	}

	namespace
	{
		void ReadOutline(FPDF_DOCUMENT doc, FPDF_BOOKMARK parent, std::vector<OutlineItem>& items, int nDepth, int& nBudget, int nPages)
		{
			if (nDepth > 32) return;
			for (FPDF_BOOKMARK bm = FPDFBookmark_GetFirstChild(doc, parent); bm && nBudget > 0; bm = FPDFBookmark_GetNextSibling(doc, bm))
			{
				--nBudget;
				OutlineItem item;
				const unsigned long len = FPDFBookmark_GetTitle(bm, nullptr, 0);
				if (len >= 2 && len < 65536)
				{
					std::vector<unsigned short> buffer(len / 2 + 1);
					FPDFBookmark_GetTitle(bm, buffer.data(), len);
					item.title.assign(reinterpret_cast<const wchar_t*>(buffer.data()));
				}
				FPDF_DEST dest = FPDFBookmark_GetDest(doc, bm);
				if (!dest)
				{
					FPDF_ACTION action = FPDFBookmark_GetAction(bm);
					if (action && FPDFAction_GetType(action) == PDFACTION_GOTO) dest = FPDFAction_GetDest(doc, action);
				}
				if (dest)
				{
					item.page = FPDFDest_GetDestPageIndex(doc, dest);
					if (item.page >= nPages) item.page = -1;
				}
				ReadOutline(doc, bm, item.children, nDepth + 1, nBudget, nPages);
				items.push_back(std::move(item));
			}
		}
	}

	std::vector<OutlineItem> Document::Outline()
	{
		std::vector<OutlineItem> items;
		int nBudget = 20000;   // damaged documents can contain loops
		if (m_hDoc) ReadOutline(static_cast<FPDF_DOCUMENT>(m_hDoc), nullptr, items, 0, nBudget, PageCount());
		return items;
	}
}
