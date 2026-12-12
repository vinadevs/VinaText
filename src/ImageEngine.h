/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// Image engine of the image viewer: decoding, encoding, metadata (Windows Imaging Component), pixel operations,
// folder listing and the worker threads. Nothing in this file touches a window; everything except the
// Direct2D helpers (D2DFactory, DrawAnnotation, RenderAnnotations: UI thread) can run on a worker thread.
//
// Pixels are always 32 bpp premultiplied BGRA (GUID_WICPixelFormat32bppPBGRA), top-down, in sRGB (an embedded
// color profile is converted when the image is decoded), with the EXIF orientation applied.

#include <atomic>
#include <condition_variable>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <wincodec.h>
#include <d2d1_1.h>
#include <dwrite.h>

namespace Img
{
	struct Pixels
	{
		UINT width = 0;
		UINT height = 0;
		UINT stride = 0;
		std::unique_ptr<BYTE[]> data;
		size_t Bytes() const { return static_cast<size_t>(stride) * height; }
		// nullptr when the size is invalid or the memory can not be allocated (never throws)
		static std::shared_ptr<Pixels> Create(UINT width, UINT height);
	};
	using PixelsPtr = std::shared_ptr<const Pixels>;

	// bytes of a width x height 32 bpp image; 0 when it overflows or a side is 0
	unsigned long long ImageBytes(unsigned long long width, unsigned long long height);

	struct InfoItem
	{
		std::wstring label;
		std::wstring value;
	};

	struct ImageInfo
	{
		std::wstring format;            // "JPEG", "PNG", ... (codec name)
		GUID container = GUID_NULL;
		UINT width = 0, height = 0;     // as displayed: orientation applied, frame of the image
		UINT frameCount = 1;
		UINT frame = 0;                 // decoded frame
		bool animated = false;          // GIF / WebP with several frames
		bool hasAlpha = false;
		UINT bitsPerPixel = 0;
		std::wstring pixelFormat;       // "24 bpp RGB", "8 bpp indexed", ...
		double dpiX = 0, dpiY = 0;
		int orientation = 1;            // EXIF orientation of the file (1..8), applied
		std::wstring colorProfile;      // empty: none
		std::vector<InfoItem> camera;   // EXIF values that exist in the file (nothing invented)
		bool reduced = false;           // decoded smaller than the original (decoding memory limit)
		UINT originalWidth = 0, originalHeight = 0;
	};

	struct DecodeResult
	{
		PixelsPtr pixels;
		ImageInfo info;
		std::wstring error;             // empty when pixels is set
	};

	// installed WIC codecs (detected at run time)
	struct Codec
	{
		std::wstring name;
		GUID container = GUID_NULL;
		std::vector<std::wstring> extensions;   // lower case, with the dot
	};
	const std::vector<Codec>& Decoders();
	const std::vector<Codec>& Encoders();
	bool IsDecodableExtension(const std::wstring& strPath);       // a decoder is installed for the extension
	const Codec* EncoderForPath(const std::wstring& strPath);      // by extension; nullptr: no encoder
	const Codec* EncoderForContainer(const GUID& container);
	std::wstring OpenFilter();                                     // "Images|*.jpg;...|JPEG|*.jpg;*.jpeg|...|"
	std::wstring SaveFilter(const GUID& preferred, int& nPreferredIndex);   // encoders only, 1-based index

	// header only: format, size, frames, metadata. Fast (no pixel decoding). Used before a tab is created.
	bool Probe(const std::wstring& strPath, ImageInfo& info, std::wstring& error);
	// full decode of a frame (UINT_MAX: default frame, the largest one of an icon). Images larger than maxBytes
	// are decoded smaller (info.reduced); images over the absolute limit are refused.
	DecodeResult Decode(const std::wstring& strPath, UINT nFrame, unsigned long long maxBytes);
	// small version for thumbnails (longest side <= maxSide), orientation applied
	PixelsPtr DecodeThumbnail(const std::wstring& strPath, UINT maxSide);

	// animation frames composed in order (GIF disposal and offsets); one user at a time (a worker task)
	class Animator
	{
	public:
		static std::shared_ptr<Animator> Open(const std::wstring& strPath, std::wstring& error);
		~Animator();
		UINT Width() const { return m_width; }
		UINT Height() const { return m_height; }
		UINT FrameCount() const { return m_frameCount; }
		UINT LoopCount() const { return m_loopCount; }   // 0: forever
		// composed frame nIndex (0-based); delay in milliseconds
		PixelsPtr Frame(UINT nIndex, UINT& nDelayMs);
	private:
		Animator() = default;
		bool ComposeNext(std::wstring& error);
		HANDLE m_hFile = INVALID_HANDLE_VALUE;
		IWICBitmapDecoder* m_pDecoder = nullptr;
		bool m_bGif = false;
		UINT m_width = 0, m_height = 0, m_frameCount = 0, m_loopCount = 0;
		std::shared_ptr<Pixels> m_canvas;
		std::shared_ptr<Pixels> m_saved;        // disposal "restore previous"
		int m_nComposed = -1;                   // last composed frame
		RECT m_lastRect = {};
		UINT m_lastDisposal = 0;
		std::vector<PixelsPtr> m_cache;
		std::vector<UINT> m_delays;
		size_t m_nCacheBytes = 0;
	};

	struct EncodeOptions
	{
		float quality = 0.9f;                   // JPEG, HEIF, JPEG XR, WebP: 0..1
		bool bKeepMetadata = true;              // copies camera metadata of strMetadataSource (orientation set to 1)
		std::wstring strMetadataSource;
	};
	// encodes into memory, then decodes the result again to verify it
	bool Encode(const Pixels& pixels, const GUID& container, const EncodeOptions& options, std::vector<BYTE>& out, std::wstring& error);

	// ---- pixel operations (full resolution; nullptr when the memory is missing)
	PixelsPtr Transform(const Pixels& src, int nQuarterTurns, bool bMirror);   // clockwise turns, then mirror left-right
	PixelsPtr Crop(const Pixels& src, const RECT& rc);
	PixelsPtr Resize(const Pixels& src, UINT width, UINT height, int nQuality);   // 0 high quality, 1 bilinear, 2 nearest

	struct Adjustments
	{
		float brightness = 0;    // -1..1
		float contrast = 0;      // -1..1
		float saturation = 0;    // -1..1
		float exposure = 0;      // stops, -2..2
		bool grayscale = false;
		bool IsIdentity() const { return brightness == 0 && contrast == 0 && saturation == 0 && exposure == 0 && !grayscale; }
		// out = in * m (row vector [r g b a 1], straight alpha), the layout of D2D1_MATRIX_5X4_F
		void Matrix(float m[5][4]) const;
	};
	PixelsPtr Adjust(const Pixels& src, const Adjustments& adjust);

	struct Annotation
	{
		enum Kind { PEN, LINE, ARROW, RECTANGLE, ELLIPSE, TEXT };
		Kind kind = PEN;
		std::vector<D2D1_POINT_2F> points;      // image pixels (pen: path; others: 2 points; text: 1 point)
		COLORREF color = RGB(255, 0, 0);
		float width = 4;                        // image pixels
		float opacity = 1;
		float fontSize = 32;                    // image pixels
		std::wstring text;
		D2D1_RECT_F Bounds() const;
	};

	// ---- Direct2D helpers (UI thread)
	ID2D1Factory1* D2DFactory();
	IDWriteFactory* DWriteFactory();
	void DrawAnnotation(ID2D1RenderTarget* pTarget, const Annotation& a);   // image coordinates (caller's transform)
	PixelsPtr RenderAnnotations(const Pixels& src, const std::vector<Annotation>& annotations);

	// ---- clipboard bitmap (CF_DIBV5 with alpha, CF_DIB) and PNG
	HGLOBAL MakeDibV5(const Pixels& pixels);
	HGLOBAL MakeDib(const Pixels& pixels);
	HBITMAP MakeHBitmap(const Pixels& pixels);   // 24 bpp DIB section over white (printing)

	// ---- folders
	struct FileEntry
	{
		std::wstring name;
		ULONGLONG size = 0;
		FILETIME modified = {};
		FILETIME created = {};
	};
	std::vector<FileEntry> ListFolder(const std::wstring& strFolder, const std::atomic<bool>* pCancel);
	enum SortOrder { SORT_NAME = 0, SORT_MODIFIED, SORT_CREATED, SORT_SIZE, SORT_TYPE };
	void SortEntries(std::vector<FileEntry>& entries, int nOrder, bool bDescending);
	std::wstring LongPath(const std::wstring& strPath);   // \\?\ prefix for paths longer than MAX_PATH

	// ---- worker threads (COM multithreaded apartment), prioritized queue
	class Workers
	{
	public:
		enum Priority { PRIORITY_THUMBNAIL = 1, PRIORITY_PREFETCH = 2, PRIORITY_FOLDER = 3, PRIORITY_ANIMATION = 4, PRIORITY_CURRENT = 5 };
		static Workers& Get();
		void Post(std::function<void()> task, int nPriority);
		void Shutdown();
		static void ShutdownIfStarted();
	private:
		Workers();
		void Run();
		std::mutex m_mutex;
		std::condition_variable m_cv;
		std::multimap<std::pair<int, unsigned long long>, std::function<void()>> m_queue;
		unsigned long long m_nOrder = 0;
		bool m_bStop = false;
		std::vector<std::thread> m_threads;
	};

	IWICImagingFactory* Factory();
	std::wstring FormatBytes(ULONGLONG nBytes);
}
