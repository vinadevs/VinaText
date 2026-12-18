/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "VirtualFile.h"
#include "ImageEngine.h"
#include <shlwapi.h>
#include <propvarutil.h>

#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "propsys.lib")

namespace Img
{
	namespace
	{
		constexpr unsigned long long ABSOLUTE_MAX_PIXELS = 1500ull * 1000 * 1000;   // above: refused (no reduced preview)
		constexpr UINT MAX_SIDE = 65535;
		constexpr size_t ANIMATION_CACHE_BYTES = 96ull * 1024 * 1024;
		constexpr UINT MAX_ANIMATION_FRAMES = 10000;

		std::once_flag g_factoryOnce;
		IWICImagingFactory* g_pFactory = nullptr;
		std::atomic<bool> g_bWorkersStarted{ false };

		struct Source
		{
			HANDLE hFile = INVALID_HANDLE_VALUE;
			CComPtr<IWICBitmapDecoder> decoder;
			VirtualFile::FilePtr entry;           // an archive entry: its memory is read in place
			~Source() { decoder.Release(); if (hFile != INVALID_HANDLE_VALUE) ::CloseHandle(hFile); }
		};

		std::wstring Lower(std::wstring s)
		{
			if (!s.empty()) ::CharLowerBuffW(&s[0], static_cast<DWORD>(s.size()));
			return s;
		}

		std::wstring Extension(const std::wstring& strPath)
		{
			const wchar_t* ext = ::PathFindExtensionW(strPath.c_str());
			return Lower(ext ? ext : L"");
		}

		std::wstring HResultText(HRESULT hr)
		{
			switch (hr)
			{
			case WINCODEC_ERR_COMPONENTNOTFOUND: return Loc::T("image.the_file_is_not_an_image_or_no_decoder", L"The file is not an image, or no decoder for its format is installed.");
			case WINCODEC_ERR_UNKNOWNIMAGEFORMAT: return Loc::T("image.the_file_format_is_not_recognized", L"The file format is not recognized.");
			case WINCODEC_ERR_BADHEADER: return Loc::T("image.the_image_header_is_damaged", L"The image header is damaged.");
			case WINCODEC_ERR_BADIMAGE: return Loc::T("image.the_image_data_is_damaged", L"The image data is damaged.");
			case WINCODEC_ERR_FRAMEMISSING: return Loc::T("image.the_image_frame_is_missing", L"The image frame is missing.");
			case WINCODEC_ERR_STREAMREAD: case WINCODEC_ERR_STREAMNOTAVAILABLE: case HRESULT_FROM_WIN32(ERROR_HANDLE_EOF): return Loc::T("image.the_image_file_is_truncated_or_cannot_be_read", L"The image file is truncated or cannot be read.");
			case WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT: return Loc::T("image.the_pixel_format_of_the_image_is_not", L"The pixel format of the image is not supported.");
			case WINCODEC_ERR_IMAGESIZEOUTOFRANGE: case WINCODEC_ERR_VALUEOUTOFRANGE: return Loc::T("image.the_image_size_is_out_of_range", L"The image size is out of range.");
			case E_OUTOFMEMORY: return Loc::T("image.not_enough_memory_to_decode_the_image", L"Not enough memory to decode the image.");
			case HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND): case HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND): return Loc::T("image.the_file_does_not_exist", L"The file does not exist.");
			case HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED): return Loc::T("image.access_to_the_file_is_denied", L"Access to the file is denied.");
			case HRESULT_FROM_WIN32(ERROR_SHARING_VIOLATION): return Loc::T("image.the_file_is_locked_by_another_program", L"The file is locked by another program.");
			}
			wchar_t buffer[512] = {};
			if (::FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, hr, 0, buffer, _countof(buffer), nullptr))
			{
				std::wstring s(buffer);
				while (!s.empty() && (s.back() == L'\r' || s.back() == L'\n')) s.pop_back();
				return s;
			}
			wchar_t code[32];
			swprintf_s(code, L"0x%08X", static_cast<unsigned>(hr));
			return code;
		}

		HRESULT OpenSource(const std::wstring& strPath, Source& src)
		{
			IWICImagingFactory* f = Factory();
			if (!f) return E_FAIL;
			if (VirtualFile::Is(strPath.c_str()))
			{
				src.entry = VirtualFile::Find(strPath.c_str());
				if (!src.entry || !src.entry->bytes || src.entry->bytes->empty()) return HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
				CComPtr<IWICStream> stream;
				HRESULT hr = f->CreateStream(&stream);
				// opened for reading by the decoder; the stream of WIC takes a pointer without const
				if (SUCCEEDED(hr)) hr = stream->InitializeFromMemory(const_cast<BYTE*>(src.entry->bytes->data()), static_cast<DWORD>(src.entry->bytes->size()));
				return SUCCEEDED(hr) ? f->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnDemand, &src.decoder) : hr;
			}
			src.hFile = ::CreateFileW(LongPath(strPath).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
			if (src.hFile == INVALID_HANDLE_VALUE) return HRESULT_FROM_WIN32(::GetLastError());
			// the format is detected from the content (a PNG named .jpg opens)
			return f->CreateDecoderFromFileHandle(reinterpret_cast<ULONG_PTR>(src.hFile), nullptr, WICDecodeMetadataCacheOnDemand, &src.decoder);
		}

		std::wstring CodecName(IWICBitmapDecoder* pDecoder, GUID& container)
		{
			container = GUID_NULL;
			pDecoder->GetContainerFormat(&container);
			CComPtr<IWICBitmapDecoderInfo> info;
			if (SUCCEEDED(pDecoder->GetDecoderInfo(&info)))
			{
				UINT n = 0;
				info->GetFriendlyName(0, nullptr, &n);
				std::wstring name(n, L'\0');
				if (n && SUCCEEDED(info->GetFriendlyName(n, &name[0], &n)))
				{
					name.resize(wcslen(name.c_str()));
					// "JPEG Decoder", "Microsoft Webp Decoder" -> "JPEG", "WebP"
					for (const wchar_t* cut : { L" Decoder", L"Microsoft " }) { const size_t p = name.find(cut); if (p != std::wstring::npos) name.erase(p, wcslen(cut)); }
					if (_wcsicmp(name.c_str(), L"Webp") == 0) name = Loc::T("image.webp", L"WebP");
					return name;
				}
			}
			return Loc::T("image.image", L"Image");
		}

		bool GetMeta(IWICMetadataQueryReader* q, const wchar_t* name, PROPVARIANT& v)
		{
			::PropVariantInit(&v);
			return q && SUCCEEDED(q->GetMetadataByName(name, &v)) && v.vt != VT_EMPTY;
		}

		bool GetMetaUInt(IWICMetadataQueryReader* q, const wchar_t* name, UINT& value)
		{
			PROPVARIANT v;
			if (!GetMeta(q, name, v)) return false;
			bool ok = true;
			switch (v.vt)
			{
			case VT_UI1: value = v.bVal; break;
			case VT_UI2: value = v.uiVal; break;
			case VT_UI4: value = v.ulVal; break;
			case VT_I2: value = static_cast<UINT>(v.iVal); break;
			case VT_I4: value = static_cast<UINT>(v.lVal); break;
			case VT_BOOL: value = v.boolVal ? 1 : 0; break;
			default: ok = false;
			}
			::PropVariantClear(&v);
			return ok;
		}

		std::wstring MetaText(IWICMetadataQueryReader* q, const wchar_t* name)
		{
			PROPVARIANT v;
			if (!GetMeta(q, name, v)) return L"";
			std::wstring s;
			if (v.vt == VT_LPSTR && v.pszVal) { const int n = ::MultiByteToWideChar(CP_UTF8, 0, v.pszVal, -1, nullptr, 0); s.resize(n > 0 ? n : 0); if (n > 0) ::MultiByteToWideChar(CP_UTF8, 0, v.pszVal, -1, &s[0], n); s.resize(wcslen(s.c_str())); }
			else if (v.vt == VT_LPWSTR && v.pwszVal) s = v.pwszVal;
			else if (v.vt == (VT_VECTOR | VT_LPWSTR) && v.calpwstr.cElems > 0 && v.calpwstr.pElems[0]) s = v.calpwstr.pElems[0];
			else
			{
				PWSTR text = nullptr;
				if (SUCCEEDED(::PropVariantToStringAlloc(v, &text)) && text) { s = text; ::CoTaskMemFree(text); }
			}
			::PropVariantClear(&v);
			while (!s.empty() && (s.back() == L' ' || s.back() == L'\0')) s.pop_back();
			return s;
		}

		bool MetaDouble(IWICMetadataQueryReader* q, const wchar_t* name, double& value)
		{
			PROPVARIANT v;
			if (!GetMeta(q, name, v)) return false;
			bool ok = SUCCEEDED(::PropVariantToDouble(v, &value));
			if (!ok && (v.vt == VT_UI8 || v.vt == VT_I8))
			{
				// EXIF rationals as 64-bit numerator/denominator pairs
				const ULONGLONG raw = v.uhVal.QuadPart;
				const long long num = v.vt == VT_I8 ? static_cast<int>(raw & 0xFFFFFFFF) : static_cast<long long>(raw & 0xFFFFFFFF);
				const long long den = v.vt == VT_I8 ? static_cast<int>(raw >> 32) : static_cast<long long>(raw >> 32);
				if (den) { value = static_cast<double>(num) / static_cast<double>(den); ok = true; }
			}
			::PropVariantClear(&v);
			return ok;
		}

		// GPS coordinates: three rationals (degrees, minutes, seconds)
		bool MetaGps(IWICMetadataQueryReader* q, const wchar_t* name, const wchar_t* refName, std::wstring& out)
		{
			PROPVARIANT v;
			if (!GetMeta(q, name, v)) return false;
			double d[3] = {};
			bool ok = false;
			if (v.vt == (VT_VECTOR | VT_R8) && v.cadbl.cElems >= 3) { for (int i = 0; i < 3; ++i) d[i] = v.cadbl.pElems[i]; ok = true; }
			else if (v.vt == (VT_VECTOR | VT_UI8) && v.cauh.cElems >= 3)
			{
				for (int i = 0; i < 3; ++i) { const ULONGLONG r = v.cauh.pElems[i].QuadPart; const double den = static_cast<double>(r >> 32); d[i] = den ? static_cast<double>(r & 0xFFFFFFFF) / den : 0; }
				ok = true;
			}
			::PropVariantClear(&v);
			if (!ok) return false;
			const std::wstring ref = MetaText(q, refName);
			wchar_t s[96];
			swprintf_s(s, L"%.0f° %.0f' %.2f\" %s", d[0], d[1], d[2], ref.c_str());
			out = s;
			return true;
		}

		// ICC profile description ('desc' v2 or 'mluc' v4)
		std::wstring ProfileDescription(const std::vector<BYTE>& icc)
		{
			auto be32 = [&](size_t o) -> UINT { return o + 4 <= icc.size() ? (UINT(icc[o]) << 24) | (UINT(icc[o + 1]) << 16) | (UINT(icc[o + 2]) << 8) | icc[o + 3] : 0; };
			if (icc.size() < 132) return L"";
			const UINT count = be32(128);
			for (UINT i = 0; i < count && i < 100; ++i)
			{
				const size_t e = 132 + i * 12;
				if (be32(e) != 0x64657363 /* desc */) continue;
				const size_t off = be32(e + 4), size = be32(e + 8);
				if (off + size > icc.size() || size < 12) return L"";
				const UINT type = be32(off);
				if (type == 0x64657363)   // 'desc': ASCII count + text
				{
					const UINT n = be32(off + 8);
					if (off + 12 + n > icc.size()) return L"";
					std::wstring s;
					for (UINT k = 0; k < n && icc[off + 12 + k]; ++k) s += static_cast<wchar_t>(icc[off + 12 + k]);
					return s;
				}
				if (type == 0x6D6C7563)   // 'mluc': first record, UTF-16BE
				{
					if (size < 28) return L"";
					const UINT len = be32(off + 20), rec = be32(off + 24);
					if (off + rec + len > icc.size()) return L"";
					std::wstring s;
					for (UINT k = 0; k + 1 < len; k += 2) s += static_cast<wchar_t>((icc[off + rec + k] << 8) | icc[off + rec + k + 1]);
					return s;
				}
			}
			return L"";
		}

		struct PixelFormatInfo { UINT bpp = 0; bool alpha = false; std::wstring text; };
		PixelFormatInfo DescribePixelFormat(const WICPixelFormatGUID& fmt)
		{
			PixelFormatInfo r;
			CComPtr<IWICComponentInfo> ci;
			if (Factory() && SUCCEEDED(Factory()->CreateComponentInfo(fmt, &ci)))
			{
				CComQIPtr<IWICPixelFormatInfo2> pfi(ci);
				if (pfi)
				{
					pfi->GetBitsPerPixel(&r.bpp);
					BOOL transparency = FALSE;
					pfi->SupportsTransparency(&transparency);
					r.alpha = transparency != FALSE;
					UINT n = 0;
					pfi->GetFriendlyName(0, nullptr, &n);
					if (n) { r.text.resize(n); pfi->GetFriendlyName(n, &r.text[0], &n); r.text.resize(wcslen(r.text.c_str())); }
				}
			}
			if (fmt == GUID_WICPixelFormat8bppIndexed || fmt == GUID_WICPixelFormat4bppIndexed || fmt == GUID_WICPixelFormat2bppIndexed || fmt == GUID_WICPixelFormat1bppIndexed)
				r.alpha = true;   // a palette can have transparent entries: checked with the palette below
			return r;
		}

		// orientation 1..8 -> clockwise quarter turns, then mirror (left-right)
		void OrientationTransform(int orientation, int& turns, bool& mirror)
		{
			static const int t[9] = { 0, 0, 0, 2, 2, 1, 1, 3, 3 };
			static const bool m[9] = { false, false, true, false, true, true, false, true, false };
			if (orientation < 1 || orientation > 8) orientation = 1;
			turns = t[orientation];
			mirror = m[orientation];
		}

		// default frame: 0, or the largest frame of an icon
		UINT DefaultFrame(IWICBitmapDecoder* pDecoder, const GUID& container, UINT count)
		{
			if (container != GUID_ContainerFormatIco || count <= 1) return 0;
			UINT best = 0;
			unsigned long long bestArea = 0;
			for (UINT i = 0; i < count; ++i)
			{
				CComPtr<IWICBitmapFrameDecode> f;
				UINT w = 0, h = 0;
				if (SUCCEEDED(pDecoder->GetFrame(i, &f)) && SUCCEEDED(f->GetSize(&w, &h)) && 1ull * w * h > bestArea) { bestArea = 1ull * w * h; best = i; }
			}
			return best;
		}

		void ReadInfo(IWICBitmapDecoder* pDecoder, IWICBitmapFrameDecode* pFrame, ImageInfo& info)
		{
			info.format = CodecName(pDecoder, info.container);
			UINT w = 0, h = 0;
			pFrame->GetSize(&w, &h);
			info.originalWidth = w;
			info.originalHeight = h;
			WICPixelFormatGUID fmt = GUID_WICPixelFormatUndefined;
			pFrame->GetPixelFormat(&fmt);
			const PixelFormatInfo pf = DescribePixelFormat(fmt);
			info.bitsPerPixel = pf.bpp;
			info.pixelFormat = pf.text;
			info.hasAlpha = pf.alpha;
			if (pf.alpha && pf.bpp <= 8)
			{
				// indexed: transparent only when the palette has a transparent entry
				CComPtr<IWICPalette> palette;
				BOOL bAlpha = FALSE;
				if (SUCCEEDED(Factory()->CreatePalette(&palette)) && SUCCEEDED(pFrame->CopyPalette(palette)) && SUCCEEDED(palette->HasAlpha(&bAlpha))) info.hasAlpha = bAlpha != FALSE;
			}
			pFrame->GetResolution(&info.dpiX, &info.dpiY);

			CComPtr<IWICMetadataQueryReader> q;
			pFrame->GetMetadataQueryReader(&q);
			UINT orientation = 1;
			// HEIF/AVIF decoders apply their own rotation; the EXIF tag is applied for the other formats
			if (q && info.container != GUID_ContainerFormatHeif && GetMetaUInt(q, L"System.Photo.Orientation", orientation) && orientation >= 1 && orientation <= 8)
				info.orientation = static_cast<int>(orientation);
			const bool swap = info.orientation >= 5;
			info.width = swap ? h : w;
			info.height = swap ? w : h;

			// color profile
			UINT nContexts = 0;
			if (SUCCEEDED(pFrame->GetColorContexts(0, nullptr, &nContexts)) && nContexts > 0 && nContexts < 16)
			{
				std::vector<IWICColorContext*> contexts(nContexts, nullptr);
				for (auto& c : contexts) Factory()->CreateColorContext(&c);
				UINT got = 0;
				if (SUCCEEDED(pFrame->GetColorContexts(nContexts, contexts.data(), &got)))
				{
					for (UINT i = 0; i < got && info.colorProfile.empty(); ++i)
					{
						WICColorContextType type;
						if (FAILED(contexts[i]->GetType(&type))) continue;
						if (type == WICColorContextExifColorSpace)
						{
							UINT cs = 0;
							contexts[i]->GetExifColorSpace(&cs);
							if (cs == 1) info.colorProfile = L"sRGB (EXIF)";
							else if (cs == 2) info.colorProfile = L"Adobe RGB (EXIF)";
							continue;
						}
						UINT n = 0;
						contexts[i]->GetProfileBytes(0, nullptr, &n);
						std::vector<BYTE> icc(n);
						if (n && SUCCEEDED(contexts[i]->GetProfileBytes(n, icc.data(), &n)))
						{
							std::wstring d = ProfileDescription(icc);
							info.colorProfile = d.empty() ? Loc::T("image.embedded_icc_profile", L"Embedded ICC profile") : d;
						}
					}
				}
				for (auto c : contexts) if (c) c->Release();
			}

			// camera (only values present in the file)
			if (q)
			{
				auto add = [&](const wchar_t* label, const std::wstring& value) { if (!value.empty()) info.camera.push_back({ label, value }); };
				add(Loc::T("image.camera_maker", L"Camera maker"), MetaText(q, L"System.Photo.CameraManufacturer"));
				add(Loc::T("image.camera_model", L"Camera model"), MetaText(q, L"System.Photo.CameraModel"));
				add(Loc::T("image.lens", L"Lens"), MetaText(q, L"System.Photo.LensModel"));
				UINT iso = 0;
				if (GetMetaUInt(q, L"System.Photo.ISOSpeed", iso) && iso) add(L"ISO", std::to_wstring(iso));
				double d = 0;
				wchar_t s[64];
				if (MetaDouble(q, L"System.Photo.FNumber", d) && d > 0) { swprintf_s(s, L"f/%.1f", d); add(Loc::T("image.aperture", L"Aperture"), s); }
				if (MetaDouble(q, L"System.Photo.ExposureTime", d) && d > 0)
				{
					if (d < 1) swprintf_s(s, L"1/%.0f s", 1.0 / d); else swprintf_s(s, L"%.1f s", d);
					add(Loc::T("image.shutter_speed", L"Shutter speed"), s);
				}
				if (MetaDouble(q, L"System.Photo.FocalLength", d) && d > 0) { swprintf_s(s, L"%.0f mm", d); add(Loc::T("image.focal_length", L"Focal length"), s); }
				if (MetaDouble(q, L"System.Photo.ExposureBias", d)) { swprintf_s(s, L"%+.2f EV", d); add(Loc::T("image.exposure_compensation", L"Exposure compensation"), s); }
				std::wstring taken = MetaText(q, L"/app1/ifd/exif/{ushort=36867}");
				if (taken.empty()) taken = MetaText(q, L"/ifd/exif/{ushort=36867}");
				add(Loc::T("image.date_taken", L"Date taken"), taken);
				if (orientation != 1) add(Loc::T("image.orientation", L"Orientation"), Loc::W("image.orientation_applied", L"{1} (applied)", static_cast<int>(orientation)));
				// GPS: policy names first, then the EXIF GPS tags of JPEG (/app1) and TIFF (/ifd) files
				std::wstring lat, lon;
				if (MetaGps(q, L"System.GPS.Latitude", L"System.GPS.LatitudeRef", lat) || MetaGps(q, L"/app1/ifd/gps/{ushort=2}", L"/app1/ifd/gps/{ushort=1}", lat)
					|| MetaGps(q, L"/ifd/gps/{ushort=2}", L"/ifd/gps/{ushort=1}", lat)) add(Loc::T("image.gps_latitude", L"GPS latitude"), lat);
				if (MetaGps(q, L"System.GPS.Longitude", L"System.GPS.LongitudeRef", lon) || MetaGps(q, L"/app1/ifd/gps/{ushort=4}", L"/app1/ifd/gps/{ushort=3}", lon)
					|| MetaGps(q, L"/ifd/gps/{ushort=4}", L"/ifd/gps/{ushort=3}", lon)) add(Loc::T("image.gps_longitude", L"GPS longitude"), lon);
			}
		}

		// source -> 32bpp PBGRA in sRGB
		HRESULT ConvertedSource(IWICBitmapFrameDecode* pFrame, CComPtr<IWICBitmapSource>& out)
		{
			IWICImagingFactory* f = Factory();
			CComPtr<IWICBitmapSource> src = pFrame;
			// embedded ICC profile -> sRGB
			UINT nContexts = 0;
			if (SUCCEEDED(pFrame->GetColorContexts(0, nullptr, &nContexts)) && nContexts > 0 && nContexts < 16)
			{
				std::vector<IWICColorContext*> contexts(nContexts, nullptr);
				for (auto& c : contexts) f->CreateColorContext(&c);
				UINT got = 0;
				IWICColorContext* profile = nullptr;
				if (SUCCEEDED(pFrame->GetColorContexts(nContexts, contexts.data(), &got)))
				{
					for (UINT i = 0; i < got; ++i)
					{
						WICColorContextType type;
						if (SUCCEEDED(contexts[i]->GetType(&type)) && type == WICColorContextProfile) { profile = contexts[i]; break; }
					}
				}
				if (profile)
				{
					CComPtr<IWICColorContext> srgb;
					CComPtr<IWICColorTransform> transform;
					CComPtr<IWICFormatConverter> pre;
					if (SUCCEEDED(f->CreateColorContext(&srgb)) && SUCCEEDED(srgb->InitializeFromExifColorSpace(1))
						&& SUCCEEDED(f->CreateFormatConverter(&pre)) && SUCCEEDED(pre->Initialize(pFrame, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))
						&& SUCCEEDED(f->CreateColorTransformer(&transform)) && SUCCEEDED(transform->Initialize(pre, profile, srgb, GUID_WICPixelFormat32bppBGRA)))
					{
						src = transform;   // an invalid profile leaves the colors as they are
					}
				}
				for (auto c : contexts) if (c) c->Release();
			}
			CComPtr<IWICFormatConverter> conv;
			HRESULT hr = f->CreateFormatConverter(&conv);
			if (SUCCEEDED(hr)) hr = conv->Initialize(src, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom);
			if (SUCCEEDED(hr)) out = conv;
			return hr;
		}

		std::shared_ptr<Pixels> CopyFrom(IWICBitmapSource* src, HRESULT& hr)
		{
			UINT w = 0, h = 0;
			hr = src->GetSize(&w, &h);
			if (FAILED(hr)) return nullptr;
			std::shared_ptr<Pixels> p = Pixels::Create(w, h);
			if (!p) { hr = E_OUTOFMEMORY; return nullptr; }
			hr = src->CopyPixels(nullptr, p->stride, static_cast<UINT>(p->Bytes()), p->data.get());
			return SUCCEEDED(hr) ? p : nullptr;
		}

		template <class F> void ParallelRows(UINT rows, F&& f)
		{
			const unsigned n = (std::max)(1u, (std::min)(8u, std::thread::hardware_concurrency()));
			if (rows < 256 || n == 1) { f(0u, rows); return; }
			std::vector<std::thread> threads;
			const UINT chunk = (rows + n - 1) / n;
			for (unsigned i = 0; i < n; ++i)
			{
				const UINT a = i * chunk, b = (std::min)(rows, a + chunk);
				if (a < b) threads.emplace_back([&f, a, b]() { f(a, b); });
			}
			for (auto& t : threads) t.join();
		}

		std::vector<Codec> EnumerateCodecs(WICComponentType type)
		{
			std::vector<Codec> codecs;
			IWICImagingFactory* f = Factory();
			CComPtr<IEnumUnknown> e;
			if (!f || FAILED(f->CreateComponentEnumerator(type, WICComponentEnumerateDefault, &e))) return codecs;
			CComPtr<IUnknown> unk;
			ULONG fetched = 0;
			while (e->Next(1, &unk, &fetched) == S_OK)
			{
				CComQIPtr<IWICBitmapCodecInfo> ci(unk);
				unk.Release();
				if (!ci) continue;
				Codec c;
				ci->GetContainerFormat(&c.container);
				UINT n = 0;
				ci->GetFriendlyName(0, nullptr, &n);
				if (n) { c.name.resize(n); ci->GetFriendlyName(n, &c.name[0], &n); c.name.resize(wcslen(c.name.c_str())); }
				for (const wchar_t* cut : { L" Decoder", L" Encoder", L"Microsoft " }) { const size_t p = c.name.find(cut); if (p != std::wstring::npos) c.name.erase(p, wcslen(cut)); }
				if (_wcsicmp(c.name.c_str(), L"Webp") == 0) c.name = L"WebP";
				n = 0;
				ci->GetFileExtensions(0, nullptr, &n);
				std::wstring exts(n, L'\0');
				if (n) { ci->GetFileExtensions(n, &exts[0], &n); exts.resize(wcslen(exts.c_str())); }
				size_t start = 0;
				exts = Lower(exts);
				while (start < exts.size())
				{
					size_t comma = exts.find(L',', start);
					if (comma == std::wstring::npos) comma = exts.size();
					std::wstring ext = exts.substr(start, comma - start);
					while (!ext.empty() && ext[0] == L' ') ext.erase(0, 1);
					if (!ext.empty() && ext[0] != L'.') ext.insert(0, 1, L'.');
					if (ext.size() > 1) c.extensions.push_back(ext);
					start = comma + 1;
				}
				if (!c.extensions.empty()) codecs.push_back(c);
			}
			return codecs;
		}
	}

	// ------------------------------------------------------------------------------------------------- basics

	IWICImagingFactory* Factory()
	{
		std::call_once(g_factoryOnce, []()
		{
			// free-threaded: one factory for every thread
			if (FAILED(::CoCreateInstance(CLSID_WICImagingFactory2, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&g_pFactory))))
				::CoCreateInstance(CLSID_WICImagingFactory1, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&g_pFactory));
		});
		return g_pFactory;
	}

	unsigned long long ImageBytes(unsigned long long width, unsigned long long height)
	{
		if (width == 0 || height == 0 || width > MAX_SIDE * 4ull || height > MAX_SIDE * 4ull) return 0;
		return width * 4 * height;
	}

	std::shared_ptr<Pixels> Pixels::Create(UINT width, UINT height)
	{
		const unsigned long long bytes = ImageBytes(width, height);
		if (bytes == 0 || bytes > (1ull << 36)) return nullptr;
		auto p = std::make_shared<Pixels>();
		p->data.reset(new (std::nothrow) BYTE[static_cast<size_t>(bytes)]);
		if (!p->data) return nullptr;
		p->width = width;
		p->height = height;
		p->stride = width * 4;
		return p;
	}

	std::wstring LongPath(const std::wstring& strPath)
	{
		if (strPath.size() < MAX_PATH - 12 || strPath.compare(0, 4, L"\\\\?\\") == 0) return strPath;
		if (strPath.compare(0, 2, L"\\\\") == 0) return L"\\\\?\\UNC\\" + strPath.substr(2);
		return L"\\\\?\\" + strPath;
	}

	std::wstring FormatBytes(ULONGLONG n)
	{
		wchar_t s[64];
		if (n < 1024) return Loc::W("common.bytes", L"{1} {1|byte|bytes}", n);
		else if (n < 1024ull * 1024) swprintf_s(s, L"%s KB", Loc::Decimal(n / 1024.0, 1).c_str());
		else if (n < 1024ull * 1024 * 1024) swprintf_s(s, L"%s MB", Loc::Decimal(n / (1024.0 * 1024), 1).c_str());
		else swprintf_s(s, L"%s GB", Loc::Decimal(n / (1024.0 * 1024 * 1024), 2).c_str());
		return s;
	}

	// ------------------------------------------------------------------------------------------------- codecs

	const std::vector<Codec>& Decoders()
	{
		static std::once_flag once;
		static std::vector<Codec> codecs;
		std::call_once(once, []() { codecs = EnumerateCodecs(WICDecoder); });
		return codecs;
	}

	const std::vector<Codec>& Encoders()
	{
		static std::once_flag once;
		static std::vector<Codec> codecs;
		std::call_once(once, []() { codecs = EnumerateCodecs(WICEncoder); });
		return codecs;
	}

	bool IsDecodableExtension(const std::wstring& strPath)
	{
		const std::wstring ext = Extension(strPath);
		if (ext.empty()) return false;
		for (const Codec& c : Decoders()) for (const auto& e : c.extensions) if (e == ext) return true;
		return false;
	}

	const Codec* EncoderForPath(const std::wstring& strPath)
	{
		const std::wstring ext = Extension(strPath);
		for (const Codec& c : Encoders()) for (const auto& e : c.extensions) if (e == ext) return &c;
		return nullptr;
	}

	const Codec* EncoderForContainer(const GUID& container)
	{
		for (const Codec& c : Encoders()) if (c.container == container) return &c;
		return nullptr;
	}

	std::wstring SaveFilter(const GUID& preferred, int& nPreferredIndex)
	{
		std::wstring filter;
		nPreferredIndex = 1;
		int i = 0;
		for (const Codec& c : Encoders())
		{
			++i;
			std::wstring pattern;
			for (const auto& e : c.extensions) pattern += (pattern.empty() ? L"*" : L";*") + e;
			filter += c.name + L" (" + pattern + L")|" + pattern + L"|";
			if (c.container == preferred) nPreferredIndex = i;
		}
		return filter + L"|";
	}

	// ------------------------------------------------------------------------------------------------ decoding

	bool Probe(const std::wstring& strPath, ImageInfo& info, std::wstring& error)
	{
		Source src;
		HRESULT hr = OpenSource(strPath, src);
		CComPtr<IWICBitmapFrameDecode> frame;
		UINT count = 0;
		if (SUCCEEDED(hr)) hr = src.decoder->GetFrameCount(&count);
		if (SUCCEEDED(hr) && count == 0) hr = WINCODEC_ERR_FRAMEMISSING;
		GUID container = GUID_NULL;
		if (SUCCEEDED(hr)) src.decoder->GetContainerFormat(&container);
		const UINT nFrame = SUCCEEDED(hr) ? DefaultFrame(src.decoder, container, count) : 0;
		if (SUCCEEDED(hr)) hr = src.decoder->GetFrame(nFrame, &frame);
		if (FAILED(hr)) { error = HResultText(hr); return false; }
		info = ImageInfo();
		ReadInfo(src.decoder, frame, info);
		info.frameCount = count;
		info.frame = nFrame;
		info.animated = count > 1 && (container == GUID_ContainerFormatGif || container == GUID_ContainerFormatWebp);
		if (info.originalWidth == 0 || info.originalHeight == 0 || info.originalWidth > MAX_SIDE || info.originalHeight > MAX_SIDE)
		{
			error = Loc::T("image.the_image_size_is_invalid_or_out_of_range", L"The image size is invalid or out of range.");
			return false;
		}
		if (1ull * info.originalWidth * info.originalHeight > ABSOLUTE_MAX_PIXELS)
		{
			// decompression bombs and gigantic images: refused before anything is allocated
			error = Loc::W("image.too_large_megapixels", L"The image is too large to open ({1} x {2} pixels, more than {3} megapixels).", info.originalWidth, info.originalHeight, ABSOLUTE_MAX_PIXELS / 1000000);
			return false;
		}
		return true;
	}

	DecodeResult Decode(const std::wstring& strPath, UINT nFrame, unsigned long long maxBytes)
	{
		DecodeResult r;
		Source src;
		HRESULT hr = OpenSource(strPath, src);
		UINT count = 0;
		if (SUCCEEDED(hr)) hr = src.decoder->GetFrameCount(&count);
		if (SUCCEEDED(hr) && count == 0) hr = WINCODEC_ERR_FRAMEMISSING;
		if (FAILED(hr)) { r.error = HResultText(hr); return r; }
		GUID container = GUID_NULL;
		src.decoder->GetContainerFormat(&container);
		if (nFrame == UINT_MAX) nFrame = DefaultFrame(src.decoder, container, count);
		if (nFrame >= count) nFrame = 0;
		CComPtr<IWICBitmapFrameDecode> frame;
		hr = src.decoder->GetFrame(nFrame, &frame);
		if (FAILED(hr)) { r.error = HResultText(hr); return r; }
		ReadInfo(src.decoder, frame, r.info);
		r.info.frameCount = count;
		r.info.frame = nFrame;
		r.info.animated = count > 1 && (container == GUID_ContainerFormatGif || container == GUID_ContainerFormatWebp);

		const UINT w = r.info.originalWidth, h = r.info.originalHeight;
		const unsigned long long pixels = 1ull * w * h;
		if (w == 0 || h == 0 || w > MAX_SIDE || h > MAX_SIDE || pixels > ABSOLUTE_MAX_PIXELS)
		{
			r.error = Loc::W("image.too_large_pixels", L"The image is too large to open ({1} x {2} pixels).", w, h);
			return r;
		}

		if (r.info.animated && container == GUID_ContainerFormatGif)
		{
			// first frame composed on the logical screen (offsets and transparency)
			std::wstring error;
			std::shared_ptr<Animator> anim = Animator::Open(strPath, error);
			UINT delay = 0;
			PixelsPtr first = anim ? anim->Frame(0, delay) : nullptr;
			if (!first) { r.error = error.empty() ? HResultText(WINCODEC_ERR_BADIMAGE) : error; return r; }
			r.pixels = first;
			r.info.width = first->width;
			r.info.height = first->height;
			return r;
		}

		CComPtr<IWICBitmapSource> conv;
		hr = ConvertedSource(frame, conv);
		if (FAILED(hr)) { r.error = HResultText(hr); return r; }
		CComPtr<IWICBitmapSource> source = conv;
		const unsigned long long bytes = ImageBytes(w, h);
		if (maxBytes && bytes > maxBytes)
		{
			// reduced preview: memory stays within the limit (the full image is never allocated)
			const double f = sqrt(static_cast<double>(maxBytes) / static_cast<double>(bytes));
			const UINT sw = (std::max)(1u, static_cast<UINT>(w * f)), sh = (std::max)(1u, static_cast<UINT>(h * f));
			CComPtr<IWICBitmapScaler> scaler;
			hr = Factory()->CreateBitmapScaler(&scaler);
			if (SUCCEEDED(hr)) hr = scaler->Initialize(conv, sw, sh, WICBitmapInterpolationModeFant);
			if (FAILED(hr)) { r.error = HResultText(hr); return r; }
			source = scaler;
			r.info.reduced = true;
		}
		std::shared_ptr<Pixels> p = CopyFrom(source, hr);
		if (!p) { r.error = HResultText(hr); return r; }
		if (r.info.orientation != 1)
		{
			int turns; bool mirror;
			OrientationTransform(r.info.orientation, turns, mirror);
			PixelsPtr t = Transform(*p, turns, mirror);
			if (!t) { r.error = HResultText(E_OUTOFMEMORY); return r; }
			r.pixels = t;
		}
		else r.pixels = p;
		if (r.info.reduced) { r.info.width = r.pixels->width; r.info.height = r.pixels->height; }
		return r;
	}

	PixelsPtr DecodeThumbnail(const std::wstring& strPath, UINT maxSide)
	{
		Source src;
		UINT count = 0;
		if (FAILED(OpenSource(strPath, src)) || FAILED(src.decoder->GetFrameCount(&count)) || count == 0) return nullptr;
		GUID container = GUID_NULL;
		src.decoder->GetContainerFormat(&container);
		CComPtr<IWICBitmapFrameDecode> frame;
		if (FAILED(src.decoder->GetFrame(DefaultFrame(src.decoder, container, count), &frame))) return nullptr;
		UINT w = 0, h = 0;
		if (FAILED(frame->GetSize(&w, &h)) || w == 0 || h == 0 || w > MAX_SIDE || h > MAX_SIDE || 1ull * w * h > ABSOLUTE_MAX_PIXELS) return nullptr;
		int orientation = 1;
		{
			CComPtr<IWICMetadataQueryReader> q;
			UINT o = 1;
			if (container != GUID_ContainerFormatHeif && SUCCEEDED(frame->GetMetadataQueryReader(&q)) && GetMetaUInt(q, L"System.Photo.Orientation", o) && o >= 1 && o <= 8) orientation = static_cast<int>(o);
		}
		CComPtr<IWICBitmapSource> source = frame;
		// embedded thumbnail (JPEG EXIF) when it is large enough
		CComPtr<IWICBitmapSource> embedded;
		UINT tw = 0, th = 0;
		if (SUCCEEDED(frame->GetThumbnail(&embedded)) && embedded && SUCCEEDED(embedded->GetSize(&tw, &th)) && (std::max)(tw, th) >= maxSide
			&& std::abs(static_cast<double>(tw) / th - static_cast<double>(w) / h) < 0.02)
		{
			source = embedded; w = tw; h = th;
		}
		const double f = (std::min)(1.0, static_cast<double>(maxSide) / (std::max)(w, h));
		const UINT sw = (std::max)(1u, static_cast<UINT>(w * f + 0.5)), sh = (std::max)(1u, static_cast<UINT>(h * f + 0.5));
		CComPtr<IWICFormatConverter> conv;
		CComPtr<IWICBitmapScaler> scaler;
		HRESULT hr = Factory()->CreateBitmapScaler(&scaler);
		if (SUCCEEDED(hr)) hr = scaler->Initialize(source, sw, sh, WICBitmapInterpolationModeFant);
		if (SUCCEEDED(hr)) hr = Factory()->CreateFormatConverter(&conv);
		if (SUCCEEDED(hr)) hr = conv->Initialize(scaler, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom);
		if (FAILED(hr)) return nullptr;
		std::shared_ptr<Pixels> p = CopyFrom(conv, hr);
		if (!p) return nullptr;
		if (orientation == 1) return p;
		int turns; bool mirror;
		OrientationTransform(orientation, turns, mirror);
		return Transform(*p, turns, mirror);
	}

	// ----------------------------------------------------------------------------------------------- animation

	std::shared_ptr<Animator> Animator::Open(const std::wstring& strPath, std::wstring& error)
	{
		std::shared_ptr<Animator> a(new Animator());
		Source src;
		HRESULT hr = OpenSource(strPath, src);
		if (FAILED(hr)) { error = HResultText(hr); return nullptr; }
		GUID container = GUID_NULL;
		src.decoder->GetContainerFormat(&container);
		src.decoder->GetFrameCount(&a->m_frameCount);
		a->m_bGif = container == GUID_ContainerFormatGif;
		if (a->m_frameCount == 0) { error = HResultText(WINCODEC_ERR_FRAMEMISSING); return nullptr; }
		a->m_frameCount = (std::min)(a->m_frameCount, MAX_ANIMATION_FRAMES);
		CComPtr<IWICMetadataQueryReader> q;
		if (a->m_bGif && SUCCEEDED(src.decoder->GetMetadataQueryReader(&q)))
		{
			GetMetaUInt(q, L"/logscrdesc/Width", a->m_width);
			GetMetaUInt(q, L"/logscrdesc/Height", a->m_height);
			// NETSCAPE2.0 loop count
			PROPVARIANT v;
			if (GetMeta(q, L"/appext/application", v))
			{
				const bool netscape = v.vt == (VT_UI1 | VT_VECTOR) && v.caub.cElems == 11 && memcmp(v.caub.pElems, "NETSCAPE2.0", 11) == 0;
				::PropVariantClear(&v);
				if (netscape && GetMeta(q, L"/appext/data", v))
				{
					if (v.vt == (VT_UI1 | VT_VECTOR) && v.caub.cElems >= 4 && v.caub.pElems[0] >= 3 && v.caub.pElems[1] == 1)
						a->m_loopCount = v.caub.pElems[2] | (v.caub.pElems[3] << 8);
					::PropVariantClear(&v);
				}
			}
		}
		if (a->m_width == 0 || a->m_height == 0)
		{
			CComPtr<IWICBitmapFrameDecode> f0;
			if (SUCCEEDED(src.decoder->GetFrame(0, &f0))) f0->GetSize(&a->m_width, &a->m_height);
		}
		if (a->m_width == 0 || a->m_height == 0 || a->m_width > MAX_SIDE || a->m_height > MAX_SIDE) { error = Loc::T("image.the_animation_size_is_invalid", L"The animation size is invalid."); return nullptr; }
		a->m_canvas = Pixels::Create(a->m_width, a->m_height);
		if (!a->m_canvas) { error = HResultText(E_OUTOFMEMORY); return nullptr; }
		memset(a->m_canvas->data.get(), 0, a->m_canvas->Bytes());
		a->m_cache.resize(a->m_frameCount);
		a->m_delays.resize(a->m_frameCount, 100);
		a->m_hFile = src.hFile;
		src.hFile = INVALID_HANDLE_VALUE;
		a->m_pDecoder = src.decoder.Detach();
		a->m_entry = src.entry;
		return a;
	}

	Animator::~Animator()
	{
		if (m_pDecoder) m_pDecoder->Release();
		if (m_hFile != INVALID_HANDLE_VALUE) ::CloseHandle(m_hFile);
	}

	bool Animator::ComposeNext(std::wstring& error)
	{
		const UINT index = static_cast<UINT>(m_nComposed + 1);
		CComPtr<IWICBitmapFrameDecode> frame;
		HRESULT hr = m_pDecoder->GetFrame(index, &frame);
		if (FAILED(hr)) { error = HResultText(hr); return false; }
		UINT left = 0, top = 0, disposal = 0, delay = 10;
		CComPtr<IWICMetadataQueryReader> q;
		if (m_bGif && SUCCEEDED(frame->GetMetadataQueryReader(&q)))
		{
			GetMetaUInt(q, L"/imgdesc/Left", left);
			GetMetaUInt(q, L"/imgdesc/Top", top);
			GetMetaUInt(q, L"/grctlext/Disposal", disposal);
			GetMetaUInt(q, L"/grctlext/Delay", delay);
		}
		else if (SUCCEEDED(frame->GetMetadataQueryReader(&q)))
		{
			UINT d = 0;
			if (GetMetaUInt(q, L"/ANMF/FrameDuration", d)) delay = (d + 5) / 10;
		}
		// browsers: delays under 20 ms are shown as 100 ms
		m_delays[index] = delay < 2 ? 100 : delay * 10;

		// disposal of the previous frame
		if (m_nComposed >= 0)
		{
			if (m_lastDisposal == 2)
			{
				for (LONG y = m_lastRect.top; y < m_lastRect.bottom; ++y)
					memset(m_canvas->data.get() + static_cast<size_t>(y) * m_canvas->stride + m_lastRect.left * 4, 0, static_cast<size_t>(m_lastRect.right - m_lastRect.left) * 4);
			}
			else if (m_lastDisposal == 3 && m_saved)
			{
				memcpy(m_canvas->data.get(), m_saved->data.get(), m_canvas->Bytes());
			}
		}
		else memset(m_canvas->data.get(), 0, m_canvas->Bytes());

		CComPtr<IWICFormatConverter> conv;
		hr = Factory()->CreateFormatConverter(&conv);
		if (SUCCEEDED(hr)) hr = conv->Initialize(frame, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom);
		std::shared_ptr<Pixels> fp = SUCCEEDED(hr) ? CopyFrom(conv, hr) : nullptr;
		if (!fp) { error = HResultText(hr); return false; }
		if (disposal == 3)
		{
			if (!m_saved) m_saved = Pixels::Create(m_width, m_height);
			if (m_saved) memcpy(m_saved->data.get(), m_canvas->data.get(), m_canvas->Bytes());
		}
		// frame over the canvas (source-over, premultiplied); WebP frames are full canvases
		const UINT fw = (std::min)(fp->width, left < m_width ? m_width - left : 0), fh = (std::min)(fp->height, top < m_height ? m_height - top : 0);
		for (UINT y = 0; y < fh; ++y)
		{
			const BYTE* s = fp->data.get() + static_cast<size_t>(y) * fp->stride;
			BYTE* d = m_canvas->data.get() + static_cast<size_t>(top + y) * m_canvas->stride + left * 4;
			for (UINT x = 0; x < fw; ++x, s += 4, d += 4)
			{
				const UINT a = s[3];
				if (a == 255 || !m_bGif) { memcpy(d, s, 4); }
				else if (a) { for (int c = 0; c < 4; ++c) d[c] = static_cast<BYTE>(s[c] + d[c] * (255 - a) / 255); }
			}
		}
		m_lastRect = { static_cast<LONG>(left), static_cast<LONG>(top), static_cast<LONG>(left + fw), static_cast<LONG>(top + fh) };
		m_lastDisposal = disposal;
		m_nComposed = static_cast<int>(index);
		return true;
	}

	PixelsPtr Animator::Frame(UINT nIndex, UINT& nDelayMs)
	{
		if (nIndex >= m_frameCount) nIndex = 0;
		if (m_cache[nIndex]) { nDelayMs = m_delays[nIndex]; return m_cache[nIndex]; }
		if (static_cast<int>(nIndex) <= m_nComposed) m_nComposed = -1;   // restart from the first frame
		std::wstring error;
		while (m_nComposed < static_cast<int>(nIndex))
		{
			if (!ComposeNext(error)) return nullptr;
		}
		std::shared_ptr<Pixels> copy = Pixels::Create(m_width, m_height);
		if (!copy) return nullptr;
		memcpy(copy->data.get(), m_canvas->data.get(), m_canvas->Bytes());
		nDelayMs = m_delays[nIndex];
		// bounded cache of composed frames: small animations loop without decoding again
		if (m_nCacheBytes + copy->Bytes() <= ANIMATION_CACHE_BYTES)
		{
			m_cache[nIndex] = copy;
			m_nCacheBytes += copy->Bytes();
		}
		return copy;
	}

	// ------------------------------------------------------------------------------------------------ encoding

	bool Encode(const Pixels& pixels, const GUID& container, const EncodeOptions& options, std::vector<BYTE>& out, std::wstring& error)
	{
		IWICImagingFactory* f = Factory();
		out.clear();
		CComPtr<IStream> stream;
		CComPtr<IWICBitmapEncoder> encoder;
		CComPtr<IWICBitmapFrameEncode> frame;
		CComPtr<IPropertyBag2> props;
		HRESULT hr = ::CreateStreamOnHGlobal(nullptr, TRUE, &stream);
		if (SUCCEEDED(hr)) hr = f->CreateEncoder(container, nullptr, &encoder);
		if (SUCCEEDED(hr)) hr = encoder->Initialize(stream, WICBitmapEncoderNoCache);
		if (SUCCEEDED(hr)) hr = encoder->CreateNewFrame(&frame, &props);
		if (FAILED(hr)) { error = Loc::W("image.no_encoder_is_available_for_this_format", L"No encoder is available for this format. {1}", HResultText(hr)); return false; }
		if (props)
		{
			// quality for the lossy formats (other encoders ignore unknown options: errors are not fatal)
			PROPBAG2 option = {};
			VARIANT value;
			::VariantInit(&value);
			option.pstrName = const_cast<LPOLESTR>(L"ImageQuality");
			value.vt = VT_R4;
			value.fltVal = (std::max)(0.0f, (std::min)(1.0f, options.quality));
			props->Write(1, &option, &value);
		}
		hr = frame->Initialize(props);
		if (SUCCEEDED(hr)) hr = frame->SetSize(pixels.width, pixels.height);
		WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppBGRA;
		if (SUCCEEDED(hr)) hr = frame->SetPixelFormat(&fmt);
		if (FAILED(hr)) { error = HResultText(hr); return false; }

		if (options.bKeepMetadata && !options.strMetadataSource.empty())
		{
			// camera metadata of the source file (whitelist), orientation 1: the pixels are already oriented
			Source src;
			CComPtr<IWICBitmapFrameDecode> sf;
			CComPtr<IWICMetadataQueryReader> qr;
			CComPtr<IWICMetadataQueryWriter> qw;
			if (SUCCEEDED(OpenSource(options.strMetadataSource, src)) && SUCCEEDED(src.decoder->GetFrame(0, &sf)) && SUCCEEDED(sf->GetMetadataQueryReader(&qr))
				&& SUCCEEDED(frame->GetMetadataQueryWriter(&qw)))
			{
				static const wchar_t* keep[] = { L"System.Photo.CameraManufacturer", L"System.Photo.CameraModel", L"System.Photo.LensModel", L"System.Photo.ISOSpeed",
					L"System.Photo.FNumber", L"System.Photo.ExposureTime", L"System.Photo.FocalLength", L"System.Photo.ExposureBias", L"System.Photo.DateTaken",
					L"System.Photo.Flash", L"System.Photo.WhiteBalance", L"System.Author", L"System.Copyright", L"System.Title", L"System.Comment",
					L"System.GPS.Latitude", L"System.GPS.LatitudeRef", L"System.GPS.Longitude", L"System.GPS.LongitudeRef", L"System.GPS.Altitude", L"System.GPS.AltitudeRef" };
				for (const wchar_t* name : keep)
				{
					PROPVARIANT v;
					if (GetMeta(qr, name, v)) { qw->SetMetadataByName(name, &v); ::PropVariantClear(&v); }
				}
				PROPVARIANT o;
				::PropVariantInit(&o);
				o.vt = VT_UI2;
				o.uiVal = 1;
				UINT dummy = 0;
				if (GetMetaUInt(qr, L"System.Photo.Orientation", dummy)) qw->SetMetadataByName(L"System.Photo.Orientation", &o);
			}
		}

		// premultiplied -> straight alpha for the file
		std::shared_ptr<Pixels> straight = Pixels::Create(pixels.width, pixels.height);
		if (!straight) { error = HResultText(E_OUTOFMEMORY); return false; }
		ParallelRows(pixels.height, [&](UINT a, UINT b)
		{
			for (UINT y = a; y < b; ++y)
			{
				const BYTE* s = pixels.data.get() + static_cast<size_t>(y) * pixels.stride;
				BYTE* d = straight->data.get() + static_cast<size_t>(y) * straight->stride;
				for (UINT x = 0; x < pixels.width; ++x, s += 4, d += 4)
				{
					const UINT al = s[3];
					if (al == 255 || al == 0) { memcpy(d, s, 4); continue; }
					for (int c = 0; c < 3; ++c) d[c] = static_cast<BYTE>((std::min)(255u, (s[c] * 255u + al / 2) / al));
					d[3] = static_cast<BYTE>(al);
				}
			}
		});
		if (fmt == GUID_WICPixelFormat32bppBGRA)
		{
			hr = frame->WritePixels(pixels.height, straight->stride, static_cast<UINT>(straight->Bytes()), straight->data.get());
		}
		else
		{
			// the encoder wants another format (JPEG: 24 bpp, GIF: indexed): converted by WIC
			CComPtr<IWICBitmap> bmp;
			CComPtr<IWICFormatConverter> conv;
			hr = f->CreateBitmapFromMemory(pixels.width, pixels.height, GUID_WICPixelFormat32bppBGRA, straight->stride, static_cast<UINT>(straight->Bytes()), straight->data.get(), &bmp);
			if (SUCCEEDED(hr)) hr = f->CreateFormatConverter(&conv);
			if (SUCCEEDED(hr))
			{
				CComPtr<IWICPalette> palette;
				const bool indexed = fmt == GUID_WICPixelFormat8bppIndexed;
				if (indexed && SUCCEEDED(f->CreatePalette(&palette))) palette->InitializeFromBitmap(bmp, 256, TRUE);
				hr = conv->Initialize(bmp, fmt, indexed ? WICBitmapDitherTypeErrorDiffusion : WICBitmapDitherTypeNone, indexed ? palette.p : nullptr, 0, indexed ? WICBitmapPaletteTypeCustom : WICBitmapPaletteTypeCustom);
				if (SUCCEEDED(hr) && indexed && palette) frame->SetPalette(palette);
			}
			if (SUCCEEDED(hr)) hr = frame->WriteSource(conv, nullptr);
		}
		if (SUCCEEDED(hr)) hr = frame->Commit();
		if (SUCCEEDED(hr)) hr = encoder->Commit();
		if (FAILED(hr)) { error = HResultText(hr); return false; }
		HGLOBAL hg = nullptr;
		if (FAILED(::GetHGlobalFromStream(stream, &hg)) || !hg) { error = Loc::T("image.encoding_failed", L"Encoding failed."); return false; }
		STATSTG st = {};
		stream->Stat(&st, STATFLAG_NONAME);
		const SIZE_T size = static_cast<SIZE_T>(st.cbSize.QuadPart);
		const BYTE* data = static_cast<const BYTE*>(::GlobalLock(hg));
		if (!data || size == 0) { if (data) ::GlobalUnlock(hg); error = Loc::T("image.the_encoder_produced_no_data", L"The encoder produced no data."); return false; }
		out.assign(data, data + size);
		::GlobalUnlock(hg);

		// verification: the result is decoded again and must have the same size
		CComPtr<IWICStream> check;
		CComPtr<IWICBitmapDecoder> dec;
		CComPtr<IWICBitmapFrameDecode> df;
		UINT w = 0, h = 0;
		hr = f->CreateStream(&check);
		if (SUCCEEDED(hr)) hr = check->InitializeFromMemory(out.data(), static_cast<DWORD>(out.size()));
		if (SUCCEEDED(hr)) hr = f->CreateDecoderFromStream(check, nullptr, WICDecodeMetadataCacheOnDemand, &dec);
		if (SUCCEEDED(hr)) hr = dec->GetFrame(0, &df);
		if (SUCCEEDED(hr)) hr = df->GetSize(&w, &h);
		if (SUCCEEDED(hr))
		{
			CComPtr<IWICFormatConverter> conv;
			std::vector<BYTE> row(static_cast<size_t>(w) * 4);
			WICRect last = { 0, static_cast<INT>(h) - 1, static_cast<INT>(w), 1 };
			if (SUCCEEDED(f->CreateFormatConverter(&conv)) && SUCCEEDED(conv->Initialize(df, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)))
				hr = conv->CopyPixels(&last, w * 4, static_cast<UINT>(row.size()), row.data());   // decodes up to the last row
		}
		if (FAILED(hr) || w != pixels.width || h != pixels.height)
		{
			out.clear();
			error = Loc::W("image.the_encoded_image_could_not_be_verified", L"The encoded image could not be verified. {1}", (FAILED(hr) ? HResultText(hr) : std::wstring(Loc::T("image.its_size_is_wrong", L"Its size is wrong."))));
			return false;
		}
		return true;
	}

	// ---------------------------------------------------------------------------------------- pixel operations

	PixelsPtr Transform(const Pixels& src, int nQuarterTurns, bool bMirror)
	{
		nQuarterTurns = ((nQuarterTurns % 4) + 4) % 4;
		const UINT w = src.width, h = src.height;
		const bool swap = (nQuarterTurns & 1) != 0;
		std::shared_ptr<Pixels> dst = Pixels::Create(swap ? h : w, swap ? w : h);
		if (!dst) return nullptr;
		const UINT dw = dst->width;
		ParallelRows(dst->height, [&](UINT a, UINT b)
		{
			for (UINT y = a; y < b; ++y)
			{
				UINT32* d = reinterpret_cast<UINT32*>(dst->data.get() + static_cast<size_t>(y) * dst->stride);
				for (UINT x = 0; x < dw; ++x)
				{
					const UINT dx = bMirror ? dw - 1 - x : x;   // mirror applies after the rotation
					UINT sx, sy;
					switch (nQuarterTurns)
					{
					case 1: sx = y; sy = h - 1 - dx; break;           // 90 cw: dest(x, y) = src(y, h-1-x)
					case 2: sx = w - 1 - dx; sy = h - 1 - y; break;
					case 3: sx = w - 1 - y; sy = dx; break;
					default: sx = dx; sy = y; break;
					}
					d[x] = reinterpret_cast<const UINT32*>(src.data.get() + static_cast<size_t>(sy) * src.stride)[sx];
				}
			}
		});
		return dst;
	}

	PixelsPtr Crop(const Pixels& src, const RECT& rcIn)
	{
		RECT rc = rcIn;
		rc.left = (std::max)(0L, rc.left); rc.top = (std::max)(0L, rc.top);
		rc.right = (std::min)(static_cast<LONG>(src.width), rc.right); rc.bottom = (std::min)(static_cast<LONG>(src.height), rc.bottom);
		if (rc.right <= rc.left || rc.bottom <= rc.top) return nullptr;
		std::shared_ptr<Pixels> dst = Pixels::Create(rc.right - rc.left, rc.bottom - rc.top);
		if (!dst) return nullptr;
		for (UINT y = 0; y < dst->height; ++y)
			memcpy(dst->data.get() + static_cast<size_t>(y) * dst->stride, src.data.get() + static_cast<size_t>(rc.top + y) * src.stride + rc.left * 4, dst->stride);
		return dst;
	}

	PixelsPtr Resize(const Pixels& src, UINT width, UINT height, int nQuality)
	{
		IWICImagingFactory* f = Factory();
		CComPtr<IWICBitmap> bmp;
		CComPtr<IWICBitmapScaler> scaler;
		HRESULT hr = f->CreateBitmapFromMemory(src.width, src.height, GUID_WICPixelFormat32bppPBGRA, src.stride, static_cast<UINT>(src.Bytes()), src.data.get(), &bmp);
		WICBitmapInterpolationMode mode = WICBitmapInterpolationModeHighQualityCubic;
		if (nQuality == 1) mode = WICBitmapInterpolationModeLinear;
		else if (nQuality == 2) mode = WICBitmapInterpolationModeNearestNeighbor;
		else if (1ull * width * height < 1ull * src.width * src.height) mode = WICBitmapInterpolationModeFant;   // downscale
		if (SUCCEEDED(hr)) hr = f->CreateBitmapScaler(&scaler);
		if (SUCCEEDED(hr)) hr = scaler->Initialize(bmp, width, height, mode);
		if (FAILED(hr) && mode == WICBitmapInterpolationModeHighQualityCubic) hr = scaler->Initialize(bmp, width, height, WICBitmapInterpolationModeCubic);
		if (FAILED(hr)) return nullptr;
		return CopyFrom(scaler, hr);
	}

	void Adjustments::Matrix(float m[5][4]) const
	{
		// v1 = v * 2^exposure; saturation around the luminance; contrast around 0.5; brightness offset
		const float e = powf(2.0f, exposure);
		const float s = grayscale ? 0.0f : 1.0f + saturation;
		const float k = 1.0f + contrast;
		const float lr = 0.2126f, lg = 0.7152f, lb = 0.0722f;
		const float sat[3][3] =
		{
			{ lr * (1 - s) + s, lr * (1 - s), lr * (1 - s) },        // input r -> outputs r g b
			{ lg * (1 - s), lg * (1 - s) + s, lg * (1 - s) },
			{ lb * (1 - s), lb * (1 - s), lb * (1 - s) + s },
		};
		memset(m, 0, sizeof(float) * 20);
		for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) m[i][j] = sat[i][j] * e * k;
		m[3][3] = 1.0f;
		for (int j = 0; j < 3; ++j) m[4][j] = 0.5f * (1 - k) + brightness * 0.4f;
	}

	PixelsPtr Adjust(const Pixels& src, const Adjustments& adjust)
	{
		std::shared_ptr<Pixels> dst = Pixels::Create(src.width, src.height);
		if (!dst) return nullptr;
		float m[5][4];
		adjust.Matrix(m);
		ParallelRows(src.height, [&](UINT a, UINT b)
		{
			for (UINT y = a; y < b; ++y)
			{
				const BYTE* s = src.data.get() + static_cast<size_t>(y) * src.stride;
				BYTE* d = dst->data.get() + static_cast<size_t>(y) * dst->stride;
				for (UINT x = 0; x < src.width; ++x, s += 4, d += 4)
				{
					const UINT al = s[3];
					if (al == 0) { *reinterpret_cast<UINT32*>(d) = 0; continue; }
					// straight color (0..1), matrix, clamp, premultiply (same as the Direct2D color matrix effect)
					const float inv = 1.0f / al;
					const float bb = s[0] * inv, gg = s[1] * inv, rr = s[2] * inv;
					float out[3];
					for (int j = 0; j < 3; ++j)
					{
						float v = rr * m[0][j] + gg * m[1][j] + bb * m[2][j] + m[4][j];
						out[j] = v < 0 ? 0 : (v > 1 ? 1 : v);
					}
					d[2] = static_cast<BYTE>(out[0] * al + 0.5f);
					d[1] = static_cast<BYTE>(out[1] * al + 0.5f);
					d[0] = static_cast<BYTE>(out[2] * al + 0.5f);
					d[3] = static_cast<BYTE>(al);
				}
			}
		});
		return dst;
	}

	// ------------------------------------------------------------------------------------------- annotations

	D2D1_RECT_F Annotation::Bounds() const
	{
		D2D1_RECT_F r = { FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX };
		for (const auto& p : points) { r.left = (std::min)(r.left, p.x); r.top = (std::min)(r.top, p.y); r.right = (std::max)(r.right, p.x); r.bottom = (std::max)(r.bottom, p.y); }
		if (points.empty()) return D2D1::RectF();
		if (kind == TEXT)
		{
			const float w = fontSize * 0.6f * (std::max)(static_cast<size_t>(1), text.size());
			r.right = r.left + w;
			r.bottom = r.top + fontSize * 1.3f;
		}
		const float pad = width / 2 + 2;
		return D2D1::RectF(r.left - pad, r.top - pad, r.right + pad, r.bottom + pad);
	}

	ID2D1Factory1* D2DFactory()
	{
		static CComPtr<ID2D1Factory1> factory;
		if (!factory) ::D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &factory);
		return factory;
	}

	IDWriteFactory* DWriteFactory()
	{
		static CComPtr<IDWriteFactory> factory;
		if (!factory) ::DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(&factory));
		return factory;
	}

	void DrawAnnotation(ID2D1RenderTarget* t, const Annotation& a)
	{
		if (a.points.empty()) return;
		CComPtr<ID2D1SolidColorBrush> brush;
		t->CreateSolidColorBrush(D2D1::ColorF(GetRValue(a.color) / 255.0f, GetGValue(a.color) / 255.0f, GetBValue(a.color) / 255.0f, a.opacity), &brush);
		if (!brush) return;
		CComPtr<ID2D1StrokeStyle> style;
		D2DFactory()->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND), nullptr, 0, &style);
		const D2D1_POINT_2F p0 = a.points.front(), p1 = a.points.back();
		switch (a.kind)
		{
		case Annotation::PEN:
		{
			if (a.points.size() == 1) { t->FillEllipse(D2D1::Ellipse(p0, a.width / 2, a.width / 2), brush); break; }
			CComPtr<ID2D1PathGeometry> path;
			CComPtr<ID2D1GeometrySink> sink;
			if (SUCCEEDED(D2DFactory()->CreatePathGeometry(&path)) && SUCCEEDED(path->Open(&sink)))
			{
				sink->BeginFigure(p0, D2D1_FIGURE_BEGIN_HOLLOW);
				for (size_t i = 1; i < a.points.size(); ++i) sink->AddLine(a.points[i]);
				sink->EndFigure(D2D1_FIGURE_END_OPEN);
				sink->Close();
				t->DrawGeometry(path, brush, a.width, style);
			}
			break;
		}
		case Annotation::LINE:
			t->DrawLine(p0, p1, brush, a.width, style);
			break;
		case Annotation::ARROW:
		{
			t->DrawLine(p0, p1, brush, a.width, style);
			const float dx = p1.x - p0.x, dy = p1.y - p0.y, len = sqrtf(dx * dx + dy * dy);
			if (len > 1)
			{
				const float head = (std::max)(a.width * 4, 12.0f), ux = dx / len, uy = dy / len;
				const D2D1_POINT_2F l = D2D1::Point2F(p1.x - ux * head - uy * head * 0.5f, p1.y - uy * head + ux * head * 0.5f);
				const D2D1_POINT_2F r = D2D1::Point2F(p1.x - ux * head + uy * head * 0.5f, p1.y - uy * head - ux * head * 0.5f);
				t->DrawLine(p1, l, brush, a.width, style);
				t->DrawLine(p1, r, brush, a.width, style);
			}
			break;
		}
		case Annotation::RECTANGLE:
			t->DrawRectangle(D2D1::RectF((std::min)(p0.x, p1.x), (std::min)(p0.y, p1.y), (std::max)(p0.x, p1.x), (std::max)(p0.y, p1.y)), brush, a.width, style);
			break;
		case Annotation::ELLIPSE:
			t->DrawEllipse(D2D1::Ellipse(D2D1::Point2F((p0.x + p1.x) / 2, (p0.y + p1.y) / 2), fabsf(p1.x - p0.x) / 2, fabsf(p1.y - p0.y) / 2), brush, a.width, style);
			break;
		case Annotation::TEXT:
		{
			CComPtr<IDWriteTextFormat> format;
			if (!a.text.empty() && SUCCEEDED(DWriteFactory()->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, (std::max)(4.0f, a.fontSize), L"", &format)))
			{
				format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
				t->DrawText(a.text.c_str(), static_cast<UINT32>(a.text.size()), format, D2D1::RectF(p0.x, p0.y, p0.x + 100000, p0.y + a.fontSize * 2), brush);
			}
			break;
		}
		}
	}

	PixelsPtr RenderAnnotations(const Pixels& src, const std::vector<Annotation>& annotations)
	{
		if (annotations.empty()) return nullptr;
		IWICImagingFactory* f = Factory();
		CComPtr<IWICBitmap> bmp;
		CComPtr<ID2D1RenderTarget> rt;
		HRESULT hr = f->CreateBitmapFromMemory(src.width, src.height, GUID_WICPixelFormat32bppPBGRA, src.stride, static_cast<UINT>(src.Bytes()), src.data.get(), &bmp);
		const D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
		if (SUCCEEDED(hr)) hr = D2DFactory()->CreateWicBitmapRenderTarget(bmp, props, &rt);
		if (FAILED(hr)) return nullptr;
		rt->BeginDraw();
		rt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
		for (const Annotation& a : annotations) DrawAnnotation(rt, a);
		hr = rt->EndDraw();
		if (FAILED(hr)) return nullptr;
		rt.Release();
		return CopyFrom(bmp, hr);
	}

	// --------------------------------------------------------------------------------------------- clipboard

	HGLOBAL MakeDibV5(const Pixels& p)
	{
		const size_t bytes = p.Bytes();
		HGLOBAL h = ::GlobalAlloc(GMEM_MOVEABLE, sizeof(BITMAPV5HEADER) + bytes);
		if (!h) return nullptr;
		BYTE* mem = static_cast<BYTE*>(::GlobalLock(h));
		if (!mem) { ::GlobalFree(h); return nullptr; }
		BITMAPV5HEADER* hdr = reinterpret_cast<BITMAPV5HEADER*>(mem);
		memset(hdr, 0, sizeof(*hdr));
		hdr->bV5Size = sizeof(BITMAPV5HEADER);
		hdr->bV5Width = static_cast<LONG>(p.width);
		hdr->bV5Height = static_cast<LONG>(p.height);   // bottom-up
		hdr->bV5Planes = 1;
		hdr->bV5BitCount = 32;
		hdr->bV5Compression = BI_BITFIELDS;
		hdr->bV5SizeImage = static_cast<DWORD>(bytes);
		hdr->bV5RedMask = 0x00FF0000; hdr->bV5GreenMask = 0x0000FF00; hdr->bV5BlueMask = 0x000000FF; hdr->bV5AlphaMask = 0xFF000000;
		hdr->bV5CSType = LCS_sRGB;
		hdr->bV5Intent = LCS_GM_IMAGES;
		BYTE* bits = mem + sizeof(BITMAPV5HEADER);
		for (UINT y = 0; y < p.height; ++y)
		{
			const BYTE* s = p.data.get() + static_cast<size_t>(p.height - 1 - y) * p.stride;
			BYTE* d = bits + static_cast<size_t>(y) * p.stride;
			for (UINT x = 0; x < p.width; ++x, s += 4, d += 4)
			{
				const UINT a = s[3];   // straight alpha in the clipboard format
				if (a == 0 || a == 255) { memcpy(d, s, 4); continue; }
				for (int c = 0; c < 3; ++c) d[c] = static_cast<BYTE>((std::min)(255u, s[c] * 255u / a));
				d[3] = static_cast<BYTE>(a);
			}
		}
		::GlobalUnlock(h);
		return h;
	}

	HBITMAP MakeHBitmap(const Pixels& p)
	{
		BITMAPINFO bi = {};
		bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
		bi.bmiHeader.biWidth = static_cast<LONG>(p.width);
		bi.bmiHeader.biHeight = -static_cast<LONG>(p.height);
		bi.bmiHeader.biPlanes = 1;
		bi.bmiHeader.biBitCount = 32;
		bi.bmiHeader.biCompression = BI_RGB;
		void* bits = nullptr;
		HBITMAP h = ::CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
		if (!h || !bits) return h;
		for (UINT y = 0; y < p.height; ++y)
		{
			const BYTE* s = p.data.get() + static_cast<size_t>(y) * p.stride;
			BYTE* d = static_cast<BYTE*>(bits) + static_cast<size_t>(y) * p.width * 4;
			for (UINT x = 0; x < p.width; ++x, s += 4, d += 4) { for (int c = 0; c < 3; ++c) d[c] = static_cast<BYTE>(s[c] + (255 - s[3])); d[3] = 255; }
		}
		return h;
	}

	// ------------------------------------------------------------------------------------------------ folders

	std::vector<FileEntry> ListFolder(const std::wstring& strFolder, const std::atomic<bool>* pCancel)
	{
		std::vector<FileEntry> entries;
		std::wstring pattern = strFolder;
		if (!pattern.empty() && pattern.back() != L'\\') pattern += L'\\';
		pattern += L'*';
		WIN32_FIND_DATAW fd;
		HANDLE h = ::FindFirstFileExW(LongPath(pattern).c_str(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
		if (h == INVALID_HANDLE_VALUE) return entries;
		do
		{
			if (pCancel && *pCancel) break;
			if (fd.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_HIDDEN)) continue;
			if (!IsDecodableExtension(fd.cFileName)) continue;
			FileEntry e;
			e.name = fd.cFileName;
			e.size = (static_cast<ULONGLONG>(fd.nFileSizeHigh) << 32) | fd.nFileSizeLow;
			e.modified = fd.ftLastWriteTime;
			e.created = fd.ftCreationTime;
			entries.push_back(std::move(e));
		} while (::FindNextFileW(h, &fd));
		::FindClose(h);
		return entries;
	}

	void SortEntries(std::vector<FileEntry>& entries, int nOrder, bool bDescending)
	{
		auto name = [](const FileEntry& a, const FileEntry& b) { return ::StrCmpLogicalW(a.name.c_str(), b.name.c_str()) < 0; };   // natural: image2 < image10
		std::stable_sort(entries.begin(), entries.end(), [&](const FileEntry& a, const FileEntry& b)
		{
			int c = 0;
			switch (nOrder)
			{
			case SORT_MODIFIED: c = ::CompareFileTime(&a.modified, &b.modified); break;
			case SORT_CREATED: c = ::CompareFileTime(&a.created, &b.created); break;
			case SORT_SIZE: c = a.size < b.size ? -1 : (a.size > b.size ? 1 : 0); break;
			case SORT_TYPE: c = _wcsicmp(::PathFindExtensionW(a.name.c_str()), ::PathFindExtensionW(b.name.c_str())); break;
			}
			if (c == 0) c = name(a, b) ? -1 : (name(b, a) ? 1 : 0);
			return bDescending ? c > 0 : c < 0;
		});
	}

	// ------------------------------------------------------------------------------------------------ workers

	Workers& Workers::Get()
	{
		static Workers workers;
		return workers;
	}

	Workers::Workers()
	{
		g_bWorkersStarted = true;
		const unsigned n = (std::max)(2u, (std::min)(3u, std::thread::hardware_concurrency() / 2));
		for (unsigned i = 0; i < n; ++i) m_threads.emplace_back([this]() { Run(); });
	}

	void Workers::Post(std::function<void()> task, int nPriority)
	{
		{
			std::lock_guard<std::mutex> lock(m_mutex);
			if (m_bStop) return;
			m_queue.emplace(std::make_pair(-nPriority, m_nOrder++), std::move(task));
		}
		m_cv.notify_one();
	}

	void Workers::Run()
	{
		const HRESULT hrCom = ::CoInitializeEx(nullptr, COINIT_MULTITHREADED);
		for (;;)
		{
			std::function<void()> task;
			{
				std::unique_lock<std::mutex> lock(m_mutex);
				m_cv.wait(lock, [this]() { return m_bStop || !m_queue.empty(); });
				if (m_bStop) break;
				task = std::move(m_queue.begin()->second);
				m_queue.erase(m_queue.begin());
			}
			try { task(); } catch (...) {}
		}
		if (SUCCEEDED(hrCom)) ::CoUninitialize();
	}

	void Workers::Shutdown()
	{
		{
			std::lock_guard<std::mutex> lock(m_mutex);
			m_bStop = true;
			m_queue.clear();
		}
		m_cv.notify_all();
		for (auto& t : m_threads) if (t.joinable()) t.join();
		m_threads.clear();
	}

	void Workers::ShutdownIfStarted()
	{
		if (g_bWorkersStarted) Get().Shutdown();
	}
}
