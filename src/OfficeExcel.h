/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// Excel workbook (.xlsx): sheets, styles and cells for a read-only grid.
//   - cells are stored sparsely (rows that exist, cells that exist): the declared size of a sheet is never trusted
//   - formulas are shown, never calculated: the value is the one Excel stored with the file
//   - a worksheet is parsed when it is first shown (LoadSheet), from the compressed package kept in memory

#include "OfficeCore.h"

namespace Office
{
	namespace Excel
	{
		enum class CellType : uint8_t { Empty = 0, Number, Text, Boolean, Error, DateText };

		enum CellFlags : uint8_t
		{
			FLAG_FORMULA = 1,          // the cell has a formula
			FLAG_NO_VALUE = 2,         // ... and no stored result
			FLAG_SHARED = 4,           // the formula is a shared one (text derived from its first cell)
			FLAG_ARRAY = 8,            // array formula
			FLAG_LINK = 16,            // hyperlink
			FLAG_COMMENT = 32,         // note / comment
		};

		struct Cell
		{
			uint32_t col = 0;          // 0-based
			uint32_t xf = 0;           // cell format
			uint32_t text = 0;         // CellType::Text: index in the shared strings (bit 31 clear) or in the sheet's strings (bit 31 set)
			uint32_t formula = 0;      // index + 1 in Sheet::formulas (0: none)
			double number = 0;         // Number, Boolean (0/1); Error: index in the sheet's strings
			CellType type = CellType::Empty;
			uint8_t flags = 0;
		};

		struct Row
		{
			uint32_t index = 0;        // 0-based
			float heightPt = 0;        // 0: default
			bool hidden = false;
			uint32_t xf = 0;           // row format (customFormat)
			bool hasXf = false;
			std::vector<Cell> cells;   // sorted by column
		};

		struct Column { uint32_t min = 0, max = 0; double width = 0; bool hidden = false; uint32_t xf = 0; };   // 0-based, inclusive
		struct Range { uint32_t r1 = 0, c1 = 0, r2 = 0, c2 = 0; };   // 0-based, inclusive
		struct Formula { std::wstring text; uint32_t row = 0, col = 0; };   // shared formulas: the first cell's position
		struct Link { uint32_t row = 0, col = 0; std::wstring address; std::wstring location; };

		struct Font { std::wstring name = L"Calibri"; double size = 11; bool bold = false, italic = false, strike = false; int underline = 0; bool hasColor = false; Rgba color; };
		struct Fill { bool solid = false; Rgba color; };
		struct BorderSide { int style = 0; Rgba color; };     // 0 none, 1 thin, 2 medium, 3 thick, 4 dashed, 5 dotted, 6 double, 7 hair
		struct Borders { BorderSide left, right, top, bottom; };
		enum HAlign : uint8_t { H_GENERAL = 0, H_LEFT, H_CENTER, H_RIGHT, H_FILL, H_JUSTIFY, H_CENTER_ACROSS, H_DISTRIBUTED };
		enum VAlign : uint8_t { V_BOTTOM = 0, V_CENTER, V_TOP };
		struct Xf { uint32_t numFmt = 0, font = 0, fill = 0, border = 0; HAlign h = H_GENERAL; VAlign v = V_BOTTOM; bool wrap = false; int indent = 0; int rotation = 0; };

		struct Styles
		{
			std::map<uint32_t, std::wstring> numFmts;   // custom formats
			std::vector<Font> fonts;
			std::vector<Fill> fills;
			std::vector<Borders> borders;
			std::vector<Xf> xfs;
			const Xf& GetXf(uint32_t i) const { static const Xf none; return i < xfs.size() ? xfs[i] : none; }
			const Font& GetFont(uint32_t i) const { static const Font none; return i < fonts.size() ? fonts[i] : (fonts.empty() ? none : fonts[0]); }
			const Fill& GetFill(uint32_t i) const { static const Fill none; return i < fills.size() ? fills[i] : none; }
			const Borders& GetBorders(uint32_t i) const { static const Borders none; return i < borders.size() ? borders[i] : none; }
			std::wstring FormatCode(uint32_t numFmt) const;
		};

		struct SheetInfo
		{
			std::wstring name;
			std::string part;
			int state = 0;             // 0 visible, 1 hidden, 2 very hidden
			bool chartsheet = false;
		};

		struct Sheet
		{
			std::vector<Row> rows;                 // sorted by index
			std::vector<Column> columns;           // sorted by min
			std::vector<Range> merges;
			std::vector<std::wstring> strings;     // inline strings, formula strings, errors
			std::vector<Formula> formulas;
			std::vector<Link> links;
			std::map<uint64_t, std::wstring> comments;   // key: row << 32 | col
			double defaultRowHeightPt = 15;
			double defaultColumnWidth = 9.140625;  // characters, with the padding (8.43 characters: 64 pixels)
			bool showGridLines = true;
			uint32_t frozenRows = 0, frozenCols = 0;
			uint32_t activeRow = 0, activeCol = 0;
			uint32_t usedRows = 0, usedCols = 0;  // last row / column with a cell + 1
			uint64_t cellCount = 0, formulaCount = 0;
			bool truncated = false;               // more cells than the limit
			bool hasCharts = false, hasPictures = false, hasConditionalFormats = false, hasTables = false, hasControls = false;
			int outOfRange = 0;                   // cells outside the Excel grid (ignored)

			const Row* FindRow(uint32_t r) const;
			const Cell* FindCell(uint32_t r, uint32_t c) const;
			const Column* FindColumn(uint32_t c) const;
			const Range* MergeAt(uint32_t r, uint32_t c) const;   // the merged range covering the cell
			std::wstring Comment(uint32_t r, uint32_t c) const;
			const Link* LinkAt(uint32_t r, uint32_t c) const;
		};

		struct Workbook
		{
			std::shared_ptr<Package> package;
			Styles styles;
			std::vector<std::wstring> sharedStrings;
			std::vector<Rgba> indexedColors;
			Theme theme;
			bool date1904 = false;
			std::vector<SheetInfo> sheets;
			std::vector<std::wstring> warnings;
			int activeSheet = 0;
		};

		bool LoadWorkbook(const std::shared_ptr<Package>& package, const CancelFlag& cancel, Workbook& out, Status& st);
		// thread-safe for a loaded workbook (one sheet per call)
		bool LoadSheet(const Workbook& book, size_t index, const CancelFlag& cancel, Sheet& out, Status& st);
		std::vector<std::wstring> SheetWarnings(const Sheet& sheet);

		// ---- display
		struct Display
		{
			std::wstring text;
			bool hasColor = false;     // a [Red] section of the number format
			Rgba color;
			HAlign align = H_LEFT;     // the effective alignment (general: numbers right, text left, booleans and errors centered)
		};
		Display FormatCell(const Workbook& book, const Sheet& sheet, const Cell& cell);
		std::wstring CellText(const Workbook& book, const Sheet& sheet, const Cell& cell);   // the stored text or value (no number format)
		std::wstring FormulaText(const Sheet& sheet, uint32_t row, const Cell& cell);        // "=SUM(A1:A3)", "" when none
		// value with a number format code ("0.00", "m/d/yyyy", "#,##0 ;[Red](#,##0)" ...)
		std::wstring FormatValue(double value, const std::wstring& code, bool date1904, Rgba* pColor = nullptr, bool* pHasColor = nullptr);
		std::wstring FormatText(const std::wstring& text, const std::wstring& code);

		std::wstring ColumnName(uint32_t col);                      // 0 -> "A"
		std::wstring Address(uint32_t row, uint32_t col);           // (0,0) -> "A1"
		bool ParseAddress(const std::wstring& text, uint32_t& row, uint32_t& col);   // "B12", "$B$12", "b12"
		// a formula moved by (rows, cols): relative references follow (shared formulas)
		std::wstring ShiftFormula(const std::wstring& formula, int rows, int cols);
		double ColumnWidthPixels(double widthChars);                // at 96 dpi, Calibri 11 (max digit width 7)
	}
}
