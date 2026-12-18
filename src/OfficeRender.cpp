/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// no precompiled header: tests/office builds this file alone

#include "OfficeRender.h"
#include "Localization.h"

#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <list>

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "windowscodecs.lib")

using Microsoft::WRL::ComPtr;

namespace Office
{
	namespace
	{
		const double EMU_PER_PT = 12700.0;
		const double PI = 3.14159265358979323846;

		class ComScope
		{
		public:
			ComScope() { const HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED); m_bUninit = hr == S_OK || hr == S_FALSE; }
			~ComScope() { if (m_bUninit) CoUninitialize(); }
		private:
			bool m_bUninit = false;
		};

		ComPtr<IWICImagingFactory> WicFactory()
		{
			ComPtr<IWICImagingFactory> f;
			CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f));
			return f;
		}

		bool IsEmf(const std::string& b) { return b.size() >= 88 && *reinterpret_cast<const uint32_t*>(b.data()) == 1 && memcmp(b.data() + 40, " EMF", 4) == 0; }
		bool IsWmf(const std::string& b)
		{
			if (b.size() < 22) return false;
			const uint32_t key = *reinterpret_cast<const uint32_t*>(b.data());
			if (key == 0x9AC6CDD7u) return true;
			const uint16_t type = *reinterpret_cast<const uint16_t*>(b.data()), header = *reinterpret_cast<const uint16_t*>(b.data() + 2);
			return (type == 1 || type == 2) && header == 9;
		}

		// a metafile drawn twice (on black and on white) gives its colors and its transparency
		bool DecodeMetafile(const std::string& bytes, const Limits& limits, uint32_t maxSide, Bitmap& out)
		{
			HENHMETAFILE emf = nullptr;
			double wmm = 0, hmm = 0;
			if (IsEmf(bytes))
			{
				if (bytes.size() > 64u * 1024 * 1024) return false;
				emf = SetEnhMetaFileBits(static_cast<UINT>(bytes.size()), reinterpret_cast<const BYTE*>(bytes.data()));
				if (!emf) return false;
				ENHMETAHEADER h = {};
				GetEnhMetaFileHeader(emf, sizeof(h), &h);
				wmm = (h.rclFrame.right - h.rclFrame.left) / 100.0;
				hmm = (h.rclFrame.bottom - h.rclFrame.top) / 100.0;
			}
			else
			{
				size_t offset = 0;
				METAFILEPICT mfp = { MM_ANISOTROPIC, 0, 0, nullptr };
				if (*reinterpret_cast<const uint32_t*>(bytes.data()) == 0x9AC6CDD7u)
				{
					offset = 22;
					const int16_t* r = reinterpret_cast<const int16_t*>(bytes.data() + 6);
					const uint16_t inch = *reinterpret_cast<const uint16_t*>(bytes.data() + 14);
					if (inch > 0) { wmm = (r[2] - r[0]) * 25.4 / inch; hmm = (r[3] - r[1]) * 25.4 / inch; }
					mfp.xExt = static_cast<LONG>(wmm * 100);
					mfp.yExt = static_cast<LONG>(hmm * 100);
				}
				if (bytes.size() - offset > 64u * 1024 * 1024) return false;
				emf = SetWinMetaFileBits(static_cast<UINT>(bytes.size() - offset), reinterpret_cast<const BYTE*>(bytes.data() + offset), nullptr, mfp.xExt ? &mfp : nullptr);
				if (!emf) return false;
				if (wmm <= 0) { ENHMETAHEADER h = {}; GetEnhMetaFileHeader(emf, sizeof(h), &h); wmm = (h.rclFrame.right - h.rclFrame.left) / 100.0; hmm = (h.rclFrame.bottom - h.rclFrame.top) / 100.0; }
			}
			double w = std::fabs(wmm) / 25.4 * 96, h = std::fabs(hmm) / 25.4 * 96;
			if (!(w >= 1 && h >= 1)) { w = 400; h = 300; }
			const double side = (std::min)(static_cast<double>(maxSide), static_cast<double>(limits.maxImageSide));
			const double f = (std::min)(1.0, side / (std::max)(w, h));
			// small metafiles are drawn larger (they are vector pictures)
			const double up = (std::max)(w, h) < 800 ? (std::min)(2.0, side / (std::max)(w, h)) : 1.0;
			const int W = (std::max)(1, static_cast<int>(w * (f < 1 ? f : up))), H = (std::max)(1, static_cast<int>(h * (f < 1 ? f : up)));
			if (static_cast<uint64_t>(W) * H > limits.maxImagePixels) { DeleteEnhMetaFile(emf); return false; }
			BITMAPINFO bi = {};
			bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
			bi.bmiHeader.biWidth = W;
			bi.bmiHeader.biHeight = -H;
			bi.bmiHeader.biPlanes = 1;
			bi.bmiHeader.biBitCount = 32;
			bool ok = false;
			HDC dc = CreateCompatibleDC(nullptr);
			void* bits[2] = { nullptr, nullptr };
			HBITMAP bmp[2] = { CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits[0], nullptr, 0), CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits[1], nullptr, 0) };
			if (dc && bmp[0] && bmp[1])
			{
				for (int k = 0; k < 2; ++k)
				{
					HGDIOBJ old = SelectObject(dc, bmp[k]);
					memset(bits[k], k == 0 ? 0 : 0xFF, static_cast<size_t>(W) * H * 4);
					RECT rc = { 0, 0, W, H };
					SetStretchBltMode(dc, HALFTONE);
					PlayEnhMetaFile(dc, emf, &rc);
					GdiFlush();
					SelectObject(dc, old);
				}
				out.width = W;
				out.height = H;
				out.pixels.resize(static_cast<size_t>(W) * H * 4);
				const uint8_t* b = static_cast<const uint8_t*>(bits[0]);
				const uint8_t* wht = static_cast<const uint8_t*>(bits[1]);
				for (size_t i = 0; i < out.pixels.size(); i += 4)
				{
					const int diff = (std::max)({ wht[i] - b[i], wht[i + 1] - b[i + 1], wht[i + 2] - b[i + 2] });
					const uint8_t a = static_cast<uint8_t>(255 - (std::max)(0, (std::min)(255, diff)));
					out.pixels[i] = (std::min)(b[i], a);
					out.pixels[i + 1] = (std::min)(b[i + 1], a);
					out.pixels[i + 2] = (std::min)(b[i + 2], a);
					out.pixels[i + 3] = a;
				}
				ok = true;
			}
			if (bmp[0]) DeleteObject(bmp[0]);
			if (bmp[1]) DeleteObject(bmp[1]);
			if (dc) DeleteDC(dc);
			DeleteEnhMetaFile(emf);
			return ok;
		}
	}

	bool DecodePicture(const std::string& bytes, const Limits& limits, uint32_t maxSide, Bitmap& out)
	{
		out = Bitmap();
		if (bytes.empty() || bytes.size() > 0x7FFFFFFF) return false;
		ComScope com;
		if (IsEmf(bytes) || IsWmf(bytes)) return DecodeMetafile(bytes, limits, maxSide, out);
		ComPtr<IWICImagingFactory> wic = WicFactory();
		if (!wic) return false;
		ComPtr<IWICStream> stream;
		if (FAILED(wic->CreateStream(&stream)) || FAILED(stream->InitializeFromMemory(reinterpret_cast<BYTE*>(const_cast<char*>(bytes.data())), static_cast<DWORD>(bytes.size())))) return false;
		ComPtr<IWICBitmapDecoder> decoder;
		if (FAILED(wic->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder))) return false;
		ComPtr<IWICBitmapFrameDecode> frame;
		if (FAILED(decoder->GetFrame(0, &frame))) return false;
		UINT w = 0, h = 0;
		if (FAILED(frame->GetSize(&w, &h)) || w == 0 || h == 0) return false;
		if (w > limits.maxImageSide || h > limits.maxImageSide || static_cast<uint64_t>(w) * h > limits.maxImagePixels) return false;
		ComPtr<IWICBitmapSource> source = frame;
		UINT tw = w, th = h;
		if (maxSide > 0 && (w > maxSide || h > maxSide))
		{
			const double f = static_cast<double>(maxSide) / (std::max)(w, h);
			tw = (std::max)(1u, static_cast<UINT>(w * f));
			th = (std::max)(1u, static_cast<UINT>(h * f));
			ComPtr<IWICBitmapScaler> scaler;
			if (FAILED(wic->CreateBitmapScaler(&scaler)) || FAILED(scaler->Initialize(frame.Get(), tw, th, WICBitmapInterpolationModeFant))) return false;
			source = scaler;
		}
		ComPtr<IWICFormatConverter> conv;
		if (FAILED(wic->CreateFormatConverter(&conv)) || FAILED(conv->Initialize(source.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) return false;
		out.width = static_cast<int>(tw);
		out.height = static_cast<int>(th);
		out.pixels.resize(static_cast<size_t>(tw) * th * 4);
		if (FAILED(conv->CopyPixels(nullptr, tw * 4, static_cast<UINT>(out.pixels.size()), out.pixels.data()))) { out = Bitmap(); return false; }
		return true;
	}

	bool PictureToPng(const std::string& bytes, const Limits& limits, uint32_t maxSide, std::string& png)
	{
		png.clear();
		Bitmap bmp;
		if (!DecodePicture(bytes, limits, maxSide, bmp)) return false;
		ComScope com;
		ComPtr<IWICImagingFactory> wic = WicFactory();
		if (!wic) return false;
		ComPtr<IStream> mem;
		if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &mem))) return false;
		ComPtr<IWICBitmapEncoder> enc;
		if (FAILED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc)) || FAILED(enc->Initialize(mem.Get(), WICBitmapEncoderNoCache))) return false;
		ComPtr<IWICBitmapFrameEncode> frame;
		if (FAILED(enc->CreateNewFrame(&frame, nullptr)) || FAILED(frame->Initialize(nullptr))) return false;
		frame->SetSize(bmp.width, bmp.height);
		WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppPBGRA;
		frame->SetPixelFormat(&fmt);
		// PNG keeps straight alpha: un-premultiply when the encoder asks for BGRA
		std::vector<uint8_t> px = bmp.pixels;
		if (fmt == GUID_WICPixelFormat32bppBGRA)
			for (size_t i = 0; i < px.size(); i += 4)
			{
				const uint8_t a = px[i + 3];
				if (a > 0 && a < 255) for (int k = 0; k < 3; ++k) px[i + k] = static_cast<uint8_t>((std::min)(255, px[i + k] * 255 / a));
			}
		if (FAILED(frame->WritePixels(bmp.height, bmp.width * 4, static_cast<UINT>(px.size()), px.data())) || FAILED(frame->Commit()) || FAILED(enc->Commit())) return false;
		STATSTG stat = {};
		mem->Stat(&stat, STATFLAG_NONAME);
		png.resize(static_cast<size_t>(stat.cbSize.QuadPart));
		LARGE_INTEGER zero = {};
		mem->Seek(zero, STREAM_SEEK_SET, nullptr);
		ULONG read = 0;
		mem->Read(&png[0], static_cast<ULONG>(png.size()), &read);
		png.resize(read);
		return !png.empty();
	}

	namespace Slides
	{
		namespace
		{
			void LowerInPlace(std::wstring& s) { if (!s.empty()) CharLowerBuffW(&s[0], static_cast<DWORD>(s.size())); }

			std::vector<size_t> FindAll(const std::wstring& lowerText, const std::wstring& lowerNeedle)
			{
				std::vector<size_t> out;
				if (lowerNeedle.empty()) return out;
				for (size_t p = lowerText.find(lowerNeedle); p != std::wstring::npos && out.size() < 10000; p = lowerText.find(lowerNeedle, p + lowerNeedle.size())) out.push_back(p);
				return out;
			}

			// the text bodies of a slide in drawing order (search order)
			template <typename F> void ForEachBody(const Slide& slide, F f)
			{
				for (const Shape& s : slide.shapes)
				{
					if (s.hasText) f(s.text);
					if (s.table) for (const auto& row : s.table->cells) for (const TableCell& c : row) if (!c.merged) f(c.text);
				}
			}

			D2D1_COLOR_F Color(const Rgba& c, float alpha = 1.0f) { return D2D1::ColorF(c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, c.a / 255.0f * alpha); }
		}

		int CountMatches(const Slide& slide, const std::wstring& text)
		{
			std::wstring needle = text;
			LowerInPlace(needle);
			int n = 0;
			ForEachBody(slide, [&](const TextBody& body) { for (const Paragraph& p : body.paragraphs) { std::wstring t = p.Text(); LowerInPlace(t); n += static_cast<int>(FindAll(t, needle).size()); } });
			return n;
		}

		struct Renderer::Impl
		{
			ComScope com;
			ComPtr<ID2D1Factory> d2d;
			ComPtr<IDWriteFactory> dwrite;
			ComPtr<IWICImagingFactory> wic;
			ComPtr<ID2D1StrokeStyle> dashes[4];

			// decoded pictures (by document and part), least recently used first out
			struct Entry { std::string key; std::shared_ptr<Bitmap> bitmap; };
			std::list<Entry> cache;
			size_t cacheBytes = 0;
			static const size_t CACHE_LIMIT = 96u * 1024 * 1024;

			// state of one render
			ComPtr<ID2D1RenderTarget> rt;
			const Presentation* pres = nullptr;
			double scale = 1;    // pixels per EMU
			std::wstring needle;
			int currentMatch = -1, matchIndex = 0;
			RenderResult* result = nullptr;
			bool pictureFailed = false;

			std::shared_ptr<Bitmap> Picture(const std::string& part)
			{
				const std::string key = std::to_string(reinterpret_cast<uintptr_t>(pres->package.get())) + "|" + part;
				for (auto it = cache.begin(); it != cache.end(); ++it)
					if (it->key == key) { cache.splice(cache.end(), cache, it); return cache.back().bitmap; }
				auto bmp = std::make_shared<Bitmap>();
				std::string bytes;
				Status st;
				if (!pres->package->Read(part, bytes, st, 128ull * 1024 * 1024) || !DecodePicture(bytes, pres->package->GetLimits(), 4096, *bmp)) bmp.reset();
				const size_t size = bmp ? bmp->pixels.size() : 64;
				cache.push_back({ key, bmp });
				cacheBytes += size;
				while (cacheBytes > CACHE_LIMIT && cache.size() > 1) { cacheBytes -= cache.front().bitmap ? cache.front().bitmap->pixels.size() : 64; cache.pop_front(); }
				return bmp;
			}

			ComPtr<ID2D1Bitmap> D2DBitmap(const Bitmap& b)
			{
				ComPtr<ID2D1Bitmap> out;
				const D2D1_BITMAP_PROPERTIES props = D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
				rt->CreateBitmap(D2D1::SizeU(b.width, b.height), b.pixels.data(), b.width * 4, props, &out);
				return out;
			}

			ComPtr<ID2D1PathGeometry> Geometry(const std::vector<Path>& paths, double w, double h, bool& filled)
			{
				ComPtr<ID2D1PathGeometry> g;
				if (FAILED(d2d->CreatePathGeometry(&g))) return g;
				ComPtr<ID2D1GeometrySink> sink;
				if (FAILED(g->Open(&sink))) return nullptr;
				sink->SetFillMode(D2D1_FILL_MODE_ALTERNATE);
				filled = false;
				for (const Path& p : paths)
				{
					const double sx = p.w > 0 ? w / p.w : 1, sy = p.h > 0 ? h / p.h : 1;
					auto pt = [&](const Point& q) { return D2D1::Point2F(static_cast<float>(q.x * sx), static_cast<float>(q.y * sy)); };
					bool open = false;
					D2D1_POINT_2F cur = D2D1::Point2F(0, 0);
					filled |= p.fill;
					for (const PathCommand& c : p.commands)
					{
						switch (c.op)
						{
						case 'M':
							if (open) sink->EndFigure(D2D1_FIGURE_END_OPEN);
							cur = pt(c.p[0]);
							sink->BeginFigure(cur, p.fill ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW);
							open = true;
							break;
						case 'L':
							if (!open) { sink->BeginFigure(cur, p.fill ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW); open = true; }
							cur = pt(c.p[0]);
							sink->AddLine(cur);
							break;
						case 'C':
							if (!open) { sink->BeginFigure(cur, p.fill ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW); open = true; }
							sink->AddBezier(D2D1::BezierSegment(pt(c.p[0]), pt(c.p[1]), pt(c.p[2])));
							cur = pt(c.p[2]);
							break;
						case 'Q':
							if (!open) { sink->BeginFigure(cur, p.fill ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW); open = true; }
							sink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(pt(c.p[0]), pt(c.p[1])));
							cur = pt(c.p[1]);
							break;
						case 'Z':
							if (open) { sink->EndFigure(D2D1_FIGURE_END_CLOSED); open = false; }
							break;
						}
					}
					if (open) sink->EndFigure(D2D1_FIGURE_END_OPEN);
				}
				if (FAILED(sink->Close())) return nullptr;
				return g;
			}

			ComPtr<ID2D1Brush> FillBrush(const Fill& f, const D2D1_RECT_F& box)
			{
				ComPtr<ID2D1Brush> out;
				if (f.kind == Fill::Solid)
				{
					ComPtr<ID2D1SolidColorBrush> b;
					rt->CreateSolidColorBrush(Color(f.color), &b);
					out = b;
				}
				else if (f.kind == Fill::Gradient)
				{
					D2D1_GRADIENT_STOP stops[2] = { { 0.0f, Color(f.color) }, { 1.0f, Color(f.color2) } };
					ComPtr<ID2D1GradientStopCollection> coll;
					if (FAILED(rt->CreateGradientStopCollection(stops, 2, &coll))) return out;
					const double a = f.angle * PI / 180, dx = std::cos(a), dy = std::sin(a);
					const double w = box.right - box.left, h = box.bottom - box.top, cx = box.left + w / 2, cy = box.top + h / 2;
					const double len = std::fabs(w * dx) / 2 + std::fabs(h * dy) / 2;
					ComPtr<ID2D1LinearGradientBrush> b;
					rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(static_cast<float>(cx - dx * len), static_cast<float>(cy - dy * len)),
						D2D1::Point2F(static_cast<float>(cx + dx * len), static_cast<float>(cy + dy * len))), coll.Get(), &b);
					out = b;
				}
				return out;
			}

			void DrawPicture(const std::string& part, const D2D1_RECT_F& box, ID2D1Geometry* clip, double cl, double ct, double cr, double cb)
			{
				std::shared_ptr<Bitmap> bmp = Picture(part);
				if (!bmp) { pictureFailed = true; DrawLabel(box, Loc::T("office.picture", L"Picture")); return; }
				ComPtr<ID2D1Bitmap> d = D2DBitmap(*bmp);
				if (!d) return;
				const float W = static_cast<float>(bmp->width), H = static_cast<float>(bmp->height);
				D2D1_RECT_F src = D2D1::RectF(static_cast<float>(W * (std::max)(0.0, cl)), static_cast<float>(H * (std::max)(0.0, ct)), static_cast<float>(W * (1 - (std::max)(0.0, cr))), static_cast<float>(H * (1 - (std::max)(0.0, cb))));
				if (src.right <= src.left || src.bottom <= src.top) src = D2D1::RectF(0, 0, W, H);
				if (clip)
				{
					ComPtr<ID2D1Layer> layer;
					rt->CreateLayer(&layer);
					rt->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), clip), layer.Get());
					rt->DrawBitmap(d.Get(), box, 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, src);
					rt->PopLayer();
				}
				else rt->DrawBitmap(d.Get(), box, 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, src);
			}

			void DrawLabel(const D2D1_RECT_F& box, const std::wstring& label)
			{
				ComPtr<ID2D1SolidColorBrush> fill, edge, text;
				rt->CreateSolidColorBrush(D2D1::ColorF(0.5f, 0.5f, 0.5f, 0.12f), &fill);
				rt->CreateSolidColorBrush(D2D1::ColorF(0.45f, 0.45f, 0.45f, 0.8f), &edge);
				rt->CreateSolidColorBrush(D2D1::ColorF(0.35f, 0.35f, 0.35f, 1.0f), &text);
				rt->FillRectangle(box, fill.Get());
				rt->DrawRectangle(box, edge.Get(), 1.0f, dashes[1].Get());
				const float w = box.right - box.left, h = box.bottom - box.top;
				const float size = (std::max)(6.0f, (std::min)(28.0f, (std::min)(w, h) * 0.12f));
				ComPtr<IDWriteTextFormat> fmt;
				if (FAILED(dwrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"", &fmt))) return;
				fmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
				fmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
				rt->DrawText(label.c_str(), static_cast<UINT32>(label.size()), fmt.Get(), box, text.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
			}

			void Stroke(ID2D1Geometry* g, const Line& l, const std::vector<Path>& paths, double w, double h)
			{
				if (l.kind != Line::Solid) return;
				ComPtr<ID2D1SolidColorBrush> b;
				rt->CreateSolidColorBrush(Color(l.color), &b);
				const float width = static_cast<float>((std::max)(0.75, l.widthEmu * scale));
				rt->DrawGeometry(g, b.Get(), width, dashes[(std::max)(0, (std::min)(3, l.dash))].Get());
				// arrow heads on open lines
				if ((l.headArrow || l.tailArrow) && !paths.empty())
				{
					std::vector<D2D1_POINT_2F> pts;
					const Path& p = paths.front();
					const double sx = p.w > 0 ? w / p.w : 1, sy = p.h > 0 ? h / p.h : 1;
					for (const PathCommand& c : p.commands)
					{
						if (c.op == 'M' || c.op == 'L') pts.push_back(D2D1::Point2F(static_cast<float>(c.p[0].x * sx), static_cast<float>(c.p[0].y * sy)));
						else if (c.op == 'C') { pts.push_back(D2D1::Point2F(static_cast<float>(c.p[1].x * sx), static_cast<float>(c.p[1].y * sy))); pts.push_back(D2D1::Point2F(static_cast<float>(c.p[2].x * sx), static_cast<float>(c.p[2].y * sy))); }
						else if (c.op == 'Q') { pts.push_back(D2D1::Point2F(static_cast<float>(c.p[0].x * sx), static_cast<float>(c.p[0].y * sy))); pts.push_back(D2D1::Point2F(static_cast<float>(c.p[1].x * sx), static_cast<float>(c.p[1].y * sy))); }
					}
					if (pts.size() < 2) return;
					auto arrow = [&](D2D1_POINT_2F tip, D2D1_POINT_2F from)
					{
						const float dx = tip.x - from.x, dy = tip.y - from.y, len = std::sqrt(dx * dx + dy * dy);
						if (len < 0.01f) return;
						const float ux = dx / len, uy = dy / len, size = (std::max)(5.0f, width * 3.5f);
						const D2D1_POINT_2F a = D2D1::Point2F(tip.x - ux * size - uy * size * 0.5f, tip.y - uy * size + ux * size * 0.5f);
						const D2D1_POINT_2F c = D2D1::Point2F(tip.x - ux * size + uy * size * 0.5f, tip.y - uy * size - ux * size * 0.5f);
						ComPtr<ID2D1PathGeometry> tri;
						d2d->CreatePathGeometry(&tri);
						ComPtr<ID2D1GeometrySink> s;
						if (!tri || FAILED(tri->Open(&s))) return;
						s->BeginFigure(tip, D2D1_FIGURE_BEGIN_FILLED);
						s->AddLine(a);
						s->AddLine(c);
						s->EndFigure(D2D1_FIGURE_END_CLOSED);
						s->Close();
						rt->FillGeometry(tri.Get(), b.Get());
					};
					if (l.tailArrow) arrow(pts.back(), pts[pts.size() - 2]);
					if (l.headArrow) arrow(pts.front(), pts[1]);
				}
			}

			// ---- text
			struct LaidParagraph
			{
				ComPtr<IDWriteTextLayout> layout, bullet;
				float x = 0, y = 0, height = 0, bulletX = 0;
				std::vector<ComPtr<ID2D1SolidColorBrush>> brushes;
				const Paragraph* para = nullptr;
			};

			float Px(double pt) const { return static_cast<float>((std::max)(0.5, pt * EMU_PER_PT * scale)); }

			ComPtr<IDWriteTextLayout> MakeLayout(const std::wstring& text, const std::wstring& font, float size, float width, int align, bool wrap, float lineHeight)
			{
				ComPtr<IDWriteTextFormat> fmt;
				ComPtr<IDWriteTextLayout> layout;
				if (FAILED(dwrite->CreateTextFormat(font.empty() ? L"Calibri" : font.c_str(), nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"", &fmt))) return layout;
				fmt->SetTextAlignment(align == 1 ? DWRITE_TEXT_ALIGNMENT_CENTER : align == 2 ? DWRITE_TEXT_ALIGNMENT_TRAILING : align == 3 ? DWRITE_TEXT_ALIGNMENT_JUSTIFIED : DWRITE_TEXT_ALIGNMENT_LEADING);
				fmt->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
				fmt->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, lineHeight, lineHeight * 0.8f);
				if (FAILED(dwrite->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()), fmt.Get(), (std::max)(1.0f, width), 100000.0f, &layout))) layout.Reset();
				return layout;
			}

			void DrawBody(const TextBody& body, D2D1_RECT_F box)
			{
				box.left += static_cast<float>(body.leftEmu * scale);
				box.right -= static_cast<float>(body.rightEmu * scale);
				box.top += static_cast<float>(body.topEmu * scale);
				box.bottom -= static_cast<float>(body.bottomEmu * scale);
				const float width = (std::max)(1.0f, box.right - box.left);
				std::vector<LaidParagraph> laid;
				float y = 0;
				bool first = true;
				for (const Paragraph& p : body.paragraphs)
				{
					LaidParagraph lp;
					lp.para = &p;
					double maxSize = p.endSizePt;
					if (!p.runs.empty()) { maxSize = 0; for (const Run& r : p.runs) maxSize = (std::max)(maxSize, r.sizePt); }
					const float lineHeight = Px(maxSize) * 1.2f * static_cast<float>((std::max)(0.3, (std::min)(5.0, p.lineSpacing)));
					if (!first) y += Px(p.spaceBeforePt);
					first = false;
					const float marL = static_cast<float>(p.marginLeftEmu * scale);
					lp.x = box.left + marL;
					lp.y = y;
					std::wstring text;
					for (const Run& r : p.runs) text += r.text;
					if (text.empty())
					{
						lp.height = lineHeight;
					}
					else
					{
						const Run& r0 = p.runs[0];
						lp.layout = MakeLayout(text, r0.font, Px(r0.sizePt), width - marL, p.align, body.wrap, lineHeight);
						if (!lp.layout) continue;
						UINT32 pos = 0;
						for (const Run& r : p.runs)
						{
							const DWRITE_TEXT_RANGE range = { pos, static_cast<UINT32>(r.text.size()) };
							pos += range.length;
							if (!range.length) continue;
							lp.layout->SetFontFamilyName(r.font.empty() ? L"Calibri" : r.font.c_str(), range);
							lp.layout->SetFontSize(Px(r.sizePt) * (r.baseline != 0 ? 0.66f : 1.0f), range);
							lp.layout->SetFontWeight(r.bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL, range);
							lp.layout->SetFontStyle(r.italic ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL, range);
							lp.layout->SetUnderline(r.underline, range);
							lp.layout->SetStrikethrough(r.strike, range);
							ComPtr<ID2D1SolidColorBrush> brush;
							rt->CreateSolidColorBrush(Color(r.color), &brush);
							if (brush) { lp.layout->SetDrawingEffect(brush.Get(), range); lp.brushes.push_back(brush); }
						}
						DWRITE_TEXT_METRICS m = {};
						lp.layout->GetMetrics(&m);
						lp.height = (std::max)(m.height, lineHeight);
						if (!p.bullet.empty())
						{
							lp.bullet = MakeLayout(p.bullet, p.bulletFont, Px(p.bulletSizePt > 0 ? p.bulletSizePt : r0.sizePt), (std::max)(1.0f, width), 0, false, lineHeight);
							lp.bulletX = box.left + static_cast<float>((p.marginLeftEmu + p.indentEmu) * scale);
							ComPtr<ID2D1SolidColorBrush> brush;
							rt->CreateSolidColorBrush(Color(p.bulletColor), &brush);
							if (brush && lp.bullet) { lp.bullet->SetDrawingEffect(brush.Get(), { 0, static_cast<UINT32>(p.bullet.size()) }); lp.brushes.push_back(brush); }
						}
					}
					y += lp.height + Px(p.spaceAfterPt);
					laid.push_back(std::move(lp));
				}
				const float total = y;
				float top = box.top;
				if (body.anchor == 1) top = box.top + ((box.bottom - box.top) - total) / 2;
				else if (body.anchor == 2) top = box.bottom - total;
				ComPtr<ID2D1SolidColorBrush> black, mark, current;
				rt->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0, 1), &black);
				rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 0.92f, 0.23f, 0.85f), &mark);
				rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 0.55f, 0.0f, 0.9f), &current);
				for (LaidParagraph& lp : laid)
				{
					if (!lp.layout) continue;
					const D2D1_POINT_2F origin = D2D1::Point2F(lp.x, top + lp.y);
					if (!needle.empty())
					{
						std::wstring t = lp.para->Text();
						LowerInPlace(t);
						for (size_t pos : FindAll(t, needle))
						{
							const bool cur = matchIndex == currentMatch;
							++matchIndex;
							UINT32 count = 0;
							lp.layout->HitTestTextRange(static_cast<UINT32>(pos), static_cast<UINT32>(needle.size()), origin.x, origin.y, nullptr, 0, &count);
							if (!count) continue;
							std::vector<DWRITE_HIT_TEST_METRICS> rects(count);
							lp.layout->HitTestTextRange(static_cast<UINT32>(pos), static_cast<UINT32>(needle.size()), origin.x, origin.y, rects.data(), count, &count);
							for (UINT32 i = 0; i < count; ++i)
								rt->FillRectangle(D2D1::RectF(rects[i].left, rects[i].top, rects[i].left + rects[i].width, rects[i].top + rects[i].height), cur ? current.Get() : mark.Get());
						}
					}
					if (lp.bullet) rt->DrawTextLayout(D2D1::Point2F(lp.bulletX, origin.y), lp.bullet.Get(), black.Get());
					rt->DrawTextLayout(origin, lp.layout.Get(), black.Get());
				}
			}

			// ---- shapes
			void DrawTable(const Shape& s, const D2D1_RECT_F& frame)
			{
				const Table& t = *s.table;
				const size_t rows = t.cells.size(), cols = t.columns.size();
				if (!rows || !cols) return;
				std::vector<float> xs(cols + 1), ys(rows + 1);
				xs[0] = frame.left;
				for (size_t c = 0; c < cols; ++c) xs[c + 1] = xs[c] + static_cast<float>(t.columns[c] * scale);
				ys[0] = frame.top;
				for (size_t r = 0; r < rows; ++r) ys[r + 1] = ys[r] + static_cast<float>((r < t.rows.size() ? t.rows[r] : 0) * scale);
				struct CellBox { const TableCell* cell; D2D1_RECT_F box; };
				std::vector<CellBox> boxes;
				for (size_t r = 0; r < rows; ++r)
				{
					size_t c = 0;
					for (const TableCell& cell : t.cells[r])
					{
						if (c >= cols) break;
						const size_t c2 = (std::min)(cols, c + static_cast<size_t>(cell.colSpan));
						const size_t r2 = (std::min)(rows, r + static_cast<size_t>(cell.rowSpan));
						if (!cell.merged) boxes.push_back({ &cell, D2D1::RectF(xs[c], ys[r], xs[c2], ys[r2]) });
						c += cell.merged ? 1 : static_cast<size_t>(cell.colSpan);
					}
				}
				for (const CellBox& b : boxes) if (ComPtr<ID2D1Brush> br = FillBrush(b.cell->fill, b.box)) rt->FillRectangle(b.box, br.Get());
				for (const CellBox& b : boxes) DrawBody(b.cell->text, b.box);
				for (const CellBox& b : boxes)
				{
					const struct { const Line* l; D2D1_POINT_2F a, z; } edges[] = {
						{ &b.cell->left, { b.box.left, b.box.top }, { b.box.left, b.box.bottom } }, { &b.cell->right, { b.box.right, b.box.top }, { b.box.right, b.box.bottom } },
						{ &b.cell->top, { b.box.left, b.box.top }, { b.box.right, b.box.top } }, { &b.cell->bottom, { b.box.left, b.box.bottom }, { b.box.right, b.box.bottom } } };
					for (const auto& e : edges)
					{
						if (e.l->kind != Line::Solid) continue;
						ComPtr<ID2D1SolidColorBrush> br;
						rt->CreateSolidColorBrush(Color(e.l->color), &br);
						rt->DrawLine(e.a, e.z, br.Get(), static_cast<float>((std::max)(0.75, e.l->widthEmu * scale)), dashes[(std::max)(0, (std::min)(3, e.l->dash))].Get());
					}
				}
			}

			void DrawShape(const Shape& s)
			{
				const float x = static_cast<float>(s.x * scale), y = static_cast<float>(s.y * scale);
				const float w = static_cast<float>(s.cx * scale), h = static_cast<float>(s.cy * scale);
				if (!(w >= 0 && h >= 0) || w > 1e6f || h > 1e6f) return;
				const D2D1_POINT_2F center = D2D1::Point2F(x + w / 2, y + h / 2);
				D2D1_MATRIX_3X2_F base;
				rt->GetTransform(&base);
				// geometry: rotation and flips; text: rotation only (flipped text is not mirrored)
				const D2D1_MATRIX_3X2_F rot = D2D1::Matrix3x2F::Rotation(static_cast<float>(s.rotation), center);
				const D2D1_MATRIX_3X2_F flip = D2D1::Matrix3x2F::Scale(s.flipH ? -1.0f : 1.0f, s.flipV ? -1.0f : 1.0f, center);
				const D2D1_RECT_F box = D2D1::RectF(x, y, x + w, y + h);
				rt->SetTransform(flip * rot * base);
				if (s.kind == Shape::TableFrame && s.table)
				{
					rt->SetTransform(rot * base);
					DrawTable(s, box);
				}
				else if (s.kind == Shape::Unsupported)
				{
					rt->SetTransform(rot * base);
					DrawLabel(box, s.label);
				}
				else
				{
					std::vector<Path> paths;
					bool known = true;
					if (s.geometry == L"custom" && !s.paths.empty()) paths = s.paths;
					else paths.push_back(PresetPath(s.geometry, w, h, s.adjust, known));
					bool filled = true;
					ComPtr<ID2D1PathGeometry> g = Geometry(paths, w, h, filled);
					ComPtr<ID2D1TransformedGeometry> tg;
					if (g) d2d->CreateTransformedGeometry(g.Get(), D2D1::Matrix3x2F::Translation(x, y), &tg);
					if (tg)
					{
						if (s.kind == Shape::Picture && !s.imagePart.empty()) DrawPicture(s.imagePart, box, s.geometry == L"rect" ? nullptr : tg.Get(), s.cropL, s.cropT, s.cropR, s.cropB);
						if (filled && s.fill.kind == Fill::Picture && !s.fill.imagePart.empty()) DrawPicture(s.fill.imagePart, box, tg.Get(), 0, 0, 0, 0);
						else if (filled) if (ComPtr<ID2D1Brush> br = FillBrush(s.fill, box)) rt->FillGeometry(tg.Get(), br.Get());
						rt->SetTransform(D2D1::Matrix3x2F::Translation(x, y) * flip * rot * base);
						Stroke(g.Get(), s.line, paths, w, h);
						rt->SetTransform(flip * rot * base);
					}
					if (s.hasText)
					{
						D2D1_MATRIX_3X2_F textXf = rot * base;
						D2D1_RECT_F tbox = box;
						if (s.text.vertical)
						{
							textXf = D2D1::Matrix3x2F::Rotation(90, center) * textXf;
							tbox = D2D1::RectF(center.x - h / 2, center.y - w / 2, center.x + h / 2, center.y + w / 2);
						}
						if (s.flipV) textXf = D2D1::Matrix3x2F::Rotation(180, center) * textXf;
						rt->SetTransform(textXf);
						DrawBody(s.text, tbox);
					}
				}
				rt->SetTransform(base);
			}
		};

		Renderer::Renderer() : m_impl(new Impl)
		{
			D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, m_impl->d2d.GetAddressOf());
			DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(m_impl->dwrite.GetAddressOf()));
			m_impl->wic = WicFactory();
			if (m_impl->d2d)
			{
				const D2D1_DASH_STYLE styles[4] = { D2D1_DASH_STYLE_SOLID, D2D1_DASH_STYLE_DASH, D2D1_DASH_STYLE_DOT, D2D1_DASH_STYLE_DASH_DOT };
				for (int i = 0; i < 4; ++i)
					m_impl->d2d->CreateStrokeStyle(D2D1::StrokeStyleProperties(i == 2 ? D2D1_CAP_STYLE_ROUND : D2D1_CAP_STYLE_FLAT, i == 2 ? D2D1_CAP_STYLE_ROUND : D2D1_CAP_STYLE_FLAT,
						i == 2 ? D2D1_CAP_STYLE_ROUND : D2D1_CAP_STYLE_FLAT, D2D1_LINE_JOIN_MITER, 10.0f, styles[i]), nullptr, 0, &m_impl->dashes[i]);
			}
		}

		Renderer::~Renderer() = default;

		bool Renderer::Ok() const { return m_impl->d2d && m_impl->dwrite && m_impl->wic; }

		bool Renderer::Render(const Presentation& pres, const Slide& slide, const RenderOptions& options, const CancelFlag& cancel, Bitmap& out, RenderResult& result)
		{
			out = Bitmap();
			result = RenderResult();
			if (!Ok() || pres.widthEmu <= 0 || pres.heightEmu <= 0) return false;
			Impl& m = *m_impl;
			int W = (std::max)(16, (std::min)(8192, options.width > 0 ? options.width : 1280));
			int H = static_cast<int>(std::lround(W * pres.heightEmu / pres.widthEmu));
			if (H > 8192) { W = static_cast<int>(W * 8192.0 / H); H = 8192; }
			H = (std::max)(1, H);
			ComPtr<IWICBitmap> target;
			if (FAILED(m.wic->CreateBitmap(W, H, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &target))) return false;
			const D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.0f, 96.0f);
			if (FAILED(m.d2d->CreateWicBitmapRenderTarget(target.Get(), props, &m.rt))) return false;
			m.pres = &pres;
			m.scale = W / pres.widthEmu;
			m.needle = options.highlight;
			LowerInPlace(m.needle);
			m.currentMatch = options.currentMatch;
			m.matchIndex = 0;
			m.result = &result;
			m.pictureFailed = false;
			m.rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
			m.rt->BeginDraw();
			m.rt->Clear(D2D1::ColorF(1, 1, 1, 1));
			const D2D1_RECT_F page = D2D1::RectF(0, 0, static_cast<float>(W), static_cast<float>(H));
			if (slide.background.kind == Fill::Picture && !slide.background.imagePart.empty()) m.DrawPicture(slide.background.imagePart, page, nullptr, 0, 0, 0, 0);
			else if (ComPtr<ID2D1Brush> b = m.FillBrush(slide.background, page)) m.rt->FillRectangle(page, b.Get());
			bool cancelled = false;
			for (const Shape& s : slide.shapes)
			{
				if (IsCancelled(cancel)) { cancelled = true; break; }
				if (s.kind == Shape::Unsupported && !options.placeholdersForUnsupported) continue;
				m.DrawShape(s);
			}
			const HRESULT hr = m.rt->EndDraw();
			m.rt.Reset();
			result.matches = m.matchIndex;
			if (m.pictureFailed) result.warnings.push_back(Loc::T("office.some_pictures_could_not_be_shown_unknown", L"Some pictures could not be shown (unknown format or too large)."));
			if (cancelled || FAILED(hr)) return false;
			out.width = W;
			out.height = H;
			out.pixels.resize(static_cast<size_t>(W) * H * 4);
			if (FAILED(target->CopyPixels(nullptr, W * 4, static_cast<UINT>(out.pixels.size()), out.pixels.data()))) { out = Bitmap(); return false; }
			return true;
		}
	}
}
