/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// PowerPoint presentation (.pptx) -> static slides: shapes with their final position, fill, line and text.
// Inheritance (slide -> layout -> master -> theme) is resolved here, so the renderer only draws.
// Animations, transitions, media playback, macros and embedded objects are not part of the model.

#include "OfficeCore.h"

namespace Office
{
	namespace Slides
	{
		struct Fill
		{
			enum Kind { Unset = 0, None, Solid, Gradient, Picture };
			Kind kind = Unset;
			Rgba color, color2;          // gradient: first and last stop
			double angle = 90;           // gradient direction in degrees (0: left to right, 90: top to bottom)
			std::string imagePart;       // picture fill
		};

		struct Line
		{
			enum Kind { Unset = 0, None, Solid };
			Kind kind = Unset;
			Rgba color;
			double widthEmu = 9525;
			int dash = 0;                // 0 solid, 1 dash, 2 dot, 3 dash-dot
			bool headArrow = false, tailArrow = false;
		};

		struct Run
		{
			std::wstring text;
			double sizePt = 18;
			bool bold = false, italic = false, underline = false, strike = false;
			Rgba color;
			std::wstring font;
			int baseline = 0;            // > 0 superscript, < 0 subscript
		};

		struct Paragraph
		{
			std::vector<Run> runs;
			int align = 0;               // 0 left, 1 center, 2 right, 3 justify
			double marginLeftEmu = 0, indentEmu = 0;
			std::wstring bullet;         // the bullet or number, already computed
			Rgba bulletColor;
			double bulletSizePt = 0;
			std::wstring bulletFont;
			double spaceBeforePt = 0, spaceAfterPt = 0;
			double lineSpacing = 1.0;    // multiple of single spacing
			double endSizePt = 18;       // height of an empty paragraph
			std::wstring Text() const;
		};

		struct TextBody
		{
			std::vector<Paragraph> paragraphs;
			double leftEmu = 91440, topEmu = 45720, rightEmu = 91440, bottomEmu = 45720;
			int anchor = 0;              // 0 top, 1 middle, 2 bottom
			bool wrap = true;
			bool vertical = false;       // vertical text (drawn horizontally)
			bool Empty() const;
		};

		struct Point { double x, y; };
		struct PathCommand { char op; Point p[3]; };   // 'M' move, 'L' line, 'C' cubic (3 points), 'Q' quadratic (2), 'Z' close
		struct Path { double w = 0, h = 0; bool fill = true, stroke = true; std::vector<PathCommand> commands; };

		struct TableCell { TextBody text; Fill fill; Line left, right, top, bottom; int colSpan = 1, rowSpan = 1; bool merged = false; };
		struct Table { std::vector<double> columns; std::vector<double> rows; std::vector<std::vector<TableCell>> cells; };

		struct Shape
		{
			enum Kind { Geometry, Picture, TableFrame, Connector, Unsupported };
			Kind kind = Geometry;
			std::wstring name;
			std::wstring geometry = L"rect";   // preset name
			std::vector<double> adjust;         // adjust values (preset geometry guides, 1/100000)
			std::vector<Path> paths;            // custom geometry
			double x = 0, y = 0, cx = 0, cy = 0;    // EMU, slide coordinates
			double rotation = 0;                // degrees, clockwise
			bool flipH = false, flipV = false;
			Fill fill;
			Line line;
			bool hasText = false;
			TextBody text;
			std::string imagePart;              // picture
			double cropL = 0, cropT = 0, cropR = 0, cropB = 0;   // fractions of the picture
			std::shared_ptr<Table> table;
			std::wstring label;                 // unsupported content: what it is ("Chart", "SmartArt graphic" ...)
			bool fromMaster = false;            // master or layout decoration
		};

		struct SlideInfo { std::string part; };

		struct Slide
		{
			std::vector<Shape> shapes;          // back to front
			Fill background;
			std::vector<std::wstring> warnings;
			std::wstring notes;                 // speaker notes (text)
			int number = 0;
			bool hidden = false;               // not shown in a slide show (the viewer marks it)
			std::wstring Text() const;           // all text, shape by shape (search, copy)
		};

		struct Presentation
		{
			std::shared_ptr<Package> package;
			double widthEmu = 12192000, heightEmu = 6858000;
			std::vector<SlideInfo> slides;
			std::vector<std::wstring> warnings;
			Theme theme;                         // the first master's theme (thumbnails, defaults)
			std::string presentationPart;        // presentation.xml (default text style)
			struct Cache;                        // parsed layouts, masters and themes (shared by threads)
			std::shared_ptr<Cache> cache;
		};

		bool LoadPresentation(const std::shared_ptr<Package>& package, const CancelFlag& cancel, Presentation& out, Status& st);
		// thread-safe for a loaded presentation
		bool LoadSlide(const Presentation& pres, size_t index, const CancelFlag& cancel, Slide& out, Status& st);

		// ---- preset shapes: outline in a box (w x h), as path commands
		Path PresetPath(const std::wstring& name, double w, double h, const std::vector<double>& adjust, bool& known);
	}
}
