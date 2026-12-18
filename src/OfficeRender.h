/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// Slide model -> 32-bit top-down BGRA bitmap (premultiplied), drawn with Direct2D and DirectWrite into a WIC bitmap.
// Runs on any thread (one Renderer per thread: the factories are not shared between threads).

#include "OfficeSlides.h"

namespace Office
{
	struct Bitmap
	{
		int width = 0, height = 0;
		std::vector<uint8_t> pixels;   // BGRA, premultiplied, stride width * 4
		bool Empty() const { return width <= 0 || height <= 0 || pixels.empty(); }
	};

	// decodes a picture (PNG, JPEG, GIF, BMP, TIFF, ICO, WebP with the codec; EMF and WMF with GDI+) into a bitmap
	// no larger than maxSide (scaled down); false: unknown format or over the limits
	bool DecodePicture(const std::string& bytes, const Limits& limits, uint32_t maxSide, Bitmap& out);
	// a picture as PNG (for pictures the WebView2 page cannot show: EMF, WMF, TIFF)
	bool PictureToPng(const std::string& bytes, const Limits& limits, uint32_t maxSide, std::string& png);

	namespace Slides
	{
		struct RenderOptions
		{
			int width = 0;                   // pixels (the height follows the slide's proportions)
			std::wstring highlight;          // text to mark (find), case-insensitive
			int currentMatch = -1;           // the match drawn in the stronger color (index on this slide)
			bool placeholdersForUnsupported = true;
		};

		struct RenderResult
		{
			int matches = 0;                 // of options.highlight on this slide
			std::vector<std::wstring> warnings;
		};

		class Renderer
		{
		public:
			Renderer();
			~Renderer();
			Renderer(const Renderer&) = delete;
			Renderer& operator=(const Renderer&) = delete;
			bool Ok() const;
			bool Render(const Presentation& pres, const Slide& slide, const RenderOptions& options, const CancelFlag& cancel, Bitmap& out, RenderResult& result);
		private:
			struct Impl;
			std::unique_ptr<Impl> m_impl;
		};

		// matches of text in a slide (case-insensitive), in drawing order
		int CountMatches(const Slide& slide, const std::wstring& text);
	}
}
