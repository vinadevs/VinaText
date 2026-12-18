// Office viewer engine tests: package checks, security limits, Word -> HTML, Excel model and number formats,
// PowerPoint model and rendering, performance figures. usage: office_test.exe <fixtures folder> [--verbose]
// The fixtures are written by tests/office/make_fixtures.py (run.py does both).

#include "OfficeCore.h"
#include "OfficeWord.h"
#include "OfficeExcel.h"
#include "OfficeSlides.h"
#include "OfficeRender.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <thread>

using namespace Office;

static int g_failed = 0, g_passed = 0;
static std::wstring g_dir;

static std::string Narrow(const std::wstring& s) { return ToUtf8(s); }

#define CHECK(cond) do { if (cond) ++g_passed; else { ++g_failed; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_EQ(a, b) do { const auto _a = (a); const auto _b = (b); if (_a == _b) ++g_passed; else { ++g_failed; printf("FAIL %s:%d: %s == %s\n   got: [%s]\n  want: [%s]\n", __FILE__, __LINE__, #a, #b, Show(_a).c_str(), Show(_b).c_str()); } } while (0)

static std::string Show(const std::wstring& s) { return Narrow(s); }
static std::string Show(const std::string& s) { return s; }
template <typename T> static std::string Show(const T& v) { return std::to_string(static_cast<long long>(v)); }
static std::string Show(double v) { char b[64]; sprintf_s(b, "%.9g", v); return b; }
static std::string Show(Error e) { return std::to_string(static_cast<int>(e)); }
static std::string Show(Kind k) { return std::to_string(static_cast<int>(k)); }

static std::wstring Path(const wchar_t* name) { return g_dir + L"\\" + name; }

static double Ms(std::chrono::steady_clock::time_point since) { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - since).count(); }

static std::shared_ptr<Package> Open(const wchar_t* name, Status& st, const Limits& limits = Limits()) { return OpenDocumentFile(Path(name), limits, st); }

static bool Contains(const std::string& s, const char* what) { return s.find(what) != std::string::npos; }
static bool Contains(const std::wstring& s, const wchar_t* what) { return s.find(what) != std::wstring::npos; }
static bool AnyContains(const std::vector<std::wstring>& v, const wchar_t* what) { for (const auto& s : v) if (Contains(s, what)) return true; return false; }

// ================================================================================================ core

static void TestCore()
{
	const unsigned char zip[] = { 'P', 'K', 3, 4 }, cfb[] = { 0xD0, 0xCF, 0x11, 0xE0, 0xA1, 0xB1, 0x1A, 0xE1 };
	CHECK(DetectContainer(zip, 4) == Container::Zip);
	CHECK(DetectContainer(cfb, 8) == Container::Cfb);
	CHECK(DetectContainer("abc", 3) == Container::Other);
	CHECK(DetectContainer("", 0) == Container::Empty);
	CHECK_EQ(KindFromPath(L"C:\\x\\Report.DOCX"), Kind::Word);
	CHECK_EQ(KindFromPath(L"a.xltx"), Kind::Excel);
	CHECK_EQ(KindFromPath(L"a.ppsx"), Kind::PowerPoint);
	CHECK_EQ(KindFromPath(L"a.docm"), Kind::Unknown);      // macro-enabled: out of scope
	CHECK_EQ(KindFromPath(L"a.odt"), Kind::Unknown);
	CHECK_EQ(LegacyKindFromPath(L"a.xls"), Kind::Excel);
	CHECK_EQ(Package::ResolveTarget("word/document.xml", "media/image1.png"), std::string("word/media/image1.png"));
	CHECK_EQ(Package::ResolveTarget("ppt/slides/slide1.xml", "../media/a.png"), std::string("ppt/media/a.png"));
	CHECK_EQ(Package::ResolveTarget("word/document.xml", "../../../evil.xml"), std::string());
	CHECK_EQ(Package::ResolveTarget("word/document.xml", "/word/styles.xml"), std::string("word/styles.xml"));
	CHECK_EQ(Package::Normalize("/Word/Media/Image%201.PNG"), std::string("word/media/image 1.png"));
	CHECK_EQ(HtmlEscape(L"<a href=\"x\">&'\x01"), std::string("&lt;a href=&quot;x&quot;&gt;&amp;&#39;"));
	Rgba c;
	CHECK(ParseHexColor(L"FF336699", c) && c.r == 0x33 && c.g == 0x66 && c.b == 0x99 && c.a == 0xFF);
	CHECK(!ParseHexColor(L"zz", c));
}

static void TestFileErrors()
{
	struct Case { const wchar_t* file; Error error; };
	const Case cases[] = {
		{ L"missing.docx", Error::NotFound }, { L"empty.docx", Error::Empty }, { L"text.docx", Error::NotPackage },
		{ L"truncated.docx", Error::Corrupt }, { L"cfb_encrypted.docx", Error::Encrypted }, { L"legacy.doc", Error::LegacyFormat },
		{ L"legacy.xls", Error::LegacyFormat }, { L"legacy.ppt", Error::LegacyFormat }, { L"plain.zip.docx", Error::NotPackage },
	};
	for (const Case& k : cases)
	{
		Status st;
		auto pkg = Open(k.file, st);
		if (st.error != k.error) printf("  (%s: error %d, %s)\n", Narrow(k.file).c_str(), static_cast<int>(st.error), Narrow(st.detail).c_str());
		CHECK(!pkg);
		CHECK_EQ(st.error, k.error);
		CHECK(!st.detail.empty());
		CHECK(st.detail.find(g_dir) == std::wstring::npos);      // messages never contain the path
	}
	{
		Status st;
		auto pkg = Open(L"legacy.xls", st);
		CHECK(Contains(st.detail, L"Excel 97-2003"));
	}
	{
		// a workbook named .docx: opened as what it really is (the viewer then reports the mismatch)
		Status st;
		auto pkg = Open(L"wrongkind.docx", st);
		CHECK(pkg && pkg->MainKind() == Kind::Excel);
		Word::Document doc;
		Status ws;
		CHECK(!Word::Convert(*pkg, nullptr, doc, ws) && ws.error == Error::WrongKind);
	}
	{
		// the file limit
		Limits tiny;
		tiny.maxFileBytes = 1000;
		Status st;
		CHECK(!Open(L"basic.docx", st, tiny) && st.error == Error::FileTooLarge);
	}
	{
		// a file locked by another program (no sharing): access denied
		HANDLE h = CreateFileW(Path(L"basic.xlsx").c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
		Status st;
		CHECK(!Open(L"basic.xlsx", st) && st.error == Error::AccessDenied);
		CloseHandle(h);
	}
}

static void TestSecurity()
{
	{
		Status st;
		auto pkg = Open(L"xxe.docx", st);
		CHECK(pkg);
		Word::Document doc;
		Status ws;
		CHECK(!Word::Convert(*pkg, nullptr, doc, ws));
		CHECK_EQ(ws.error, Error::Corrupt);
		CHECK(doc.plainText.find(L"aaaaaaaaaa") == std::wstring::npos && doc.plainText.find(L"fonts") == std::wstring::npos);
	}
	{
		Status st;
		auto pkg = Open(L"deep.docx", st);
		CHECK(pkg);
		Word::Document doc;
		Status ws;
		CHECK(!Word::Convert(*pkg, nullptr, doc, ws));
		CHECK(ws.error == Error::LimitExceeded || ws.error == Error::Corrupt);
	}
	{
		Status st;
		auto pkg = Open(L"traversal.docx", st);
		CHECK(pkg);
		if (pkg)
		{
			CHECK_EQ(pkg->SuspiciousEntries(), 3);
			for (const std::string& n : pkg->PartNames()) CHECK(n.find("..") == std::string::npos && n.find(':') == std::string::npos && n[0] != '/');
			Word::Document doc;
			Status ws;
			CHECK(Word::Convert(*pkg, nullptr, doc, ws));
			CHECK(Contains(doc.plainText, L"Traversal test"));
		}
	}
	{
		Status st;
		auto pkg = Open(L"external_image.docx", st);
		CHECK(pkg);
		Word::Document doc;
		Status ws;
		CHECK(pkg && Word::Convert(*pkg, nullptr, doc, ws));
		CHECK(!Contains(doc.bodyHtml, "127.0.0.1"));
		CHECK(doc.images.empty());
	}
	{
		// the ZIP bomb (written with --bomb): refused when the part is read, after reading little
		Status st;
		auto pkg = Open(L"bomb.docx", st);
		if (!pkg && st.error == Error::NotFound) printf("  (bomb.docx not written: skipped)\n");
		else
		{
			const auto t0 = std::chrono::steady_clock::now();
			Word::Document doc;
			Status ws;
			const bool ok = pkg && Word::Convert(*pkg, nullptr, doc, ws);
			CHECK(!ok);
			CHECK(ws.error == Error::LimitExceeded || st.error == Error::LimitExceeded);
			CHECK(!pkg || pkg->BytesInflated() < 16u * 1024 * 1024);
			printf("  zip bomb refused in %.1f ms: %s\n", Ms(t0), Narrow(ws.detail.empty() ? st.detail : ws.detail).c_str());
		}
	}
	{
		// a ratio limit on an ordinary part (large.xlsx: a sheet of 30 MB compressed about 10 times)
		Limits l;
		l.maxRatio = 5;
		Status st;
		auto pkg = Open(L"large.xlsx", st, l);
		CHECK(pkg);
		Excel::Workbook book;
		Status ws;
		CHECK(pkg && Excel::LoadWorkbook(pkg, nullptr, book, ws));
		Excel::Sheet sheet;
		CHECK(!Excel::LoadSheet(book, 0, nullptr, sheet, ws) && ws.error == Error::LimitExceeded);
	}
	{
		// node limit
		Limits l;
		l.maxXmlNodes = 50;
		Status st;
		auto pkg = Open(L"basic.docx", st, l);
		Word::Document doc;
		Status ws;
		CHECK(pkg && !Word::Convert(*pkg, nullptr, doc, ws) && ws.error == Error::LimitExceeded);
	}
	{
		// picture limits: a PNG header announcing 40000 x 40000 pixels is not decoded
		std::string png("\x89PNG\r\n\x1a\n\0\0\0\x0dIHDR\0\0\x9c\x40\0\0\x9c\x40\x08\x02\0\0\0\0\0\0\0", 33);
		Bitmap b;
		CHECK(!DecodePicture(png, Limits(), 4096, b));
		CHECK(!DecodePicture("not a picture", Limits(), 4096, b));
	}
}

// ================================================================================================ Word

static void TestWord()
{
	Status st;
	auto pkg = Open(L"basic.docx", st);
	CHECK(pkg && pkg->MainKind() == Kind::Word);
	if (!pkg) return;
	Word::Document doc;
	const auto t0 = std::chrono::steady_clock::now();
	CHECK(Word::Convert(*pkg, nullptr, doc, st));
	printf("  basic.docx converted in %.2f ms (%zu bytes of HTML)\n", Ms(t0), doc.bodyHtml.size());
	const std::string& h = doc.bodyHtml;
	CHECK(Contains(h, "<h1") && Contains(h, "Quarterly Report"));
	CHECK(Contains(h, "<h2") && Contains(h, "Introduction"));
	CHECK(Contains(h, "font-weight:bold") || Contains(h, "<b>") || Contains(h, "<strong>"));
	CHECK(Contains(h, "#c00000") || Contains(h, "#C00000"));
	CHECK(Contains(h, ToUtf8(L"Tiếng Việt có dấu").c_str()));
	CHECK(Contains(h, ToUtf8(L"中文测试").c_str()) && Contains(h, ToUtf8(L"日本語").c_str()));
	CHECK(Contains(h, "colspan=\"2\""));
	CHECK(Contains(h, "rowspan=\"2\""));
	CHECK_EQ(doc.images.size(), static_cast<size_t>(1));
	CHECK(Contains(h, (std::string(Word::HOST) + "media/0").c_str()));
	CHECK(Contains(h, "alt=\"A blue rectangle\""));
	CHECK_EQ(doc.links.size(), static_cast<size_t>(1));
	if (!doc.links.empty()) CHECK_EQ(doc.links[0], std::wstring(L"https://example.com/page?a=1&b=2"));
	CHECK(!Contains(h, "javascript"));
	CHECK(Contains(h, "Script link"));                      // the text stays, without a link
	CHECK(Contains(h, "#bm-target") && Contains(h, "id=\"bm-target\""));
	CHECK(Contains(h, "The footnote text."));
	CHECK(Contains(h, "Header text") && Contains(h, "Footer text"));
	CHECK(doc.hasHeader && doc.hasFooter);
	CHECK_EQ(doc.headings, 2);
	CHECK_EQ(doc.tables, 1);
	CHECK_EQ(doc.pictures, 1);
	CHECK(doc.pageBreaks >= 1);
	CHECK(doc.sectionBreaks >= 1);
	CHECK_EQ(doc.footnotes, 1);
	CHECK(Contains(doc.plainText, L"findme") && Contains(doc.plainText, L"FINDME"));
	CHECK(Contains(h, "1.") && Contains(h, "a)"));          // numbering labels
	CHECK(doc.words > 30);
	CHECK(std::fabs(doc.pageWidthPt - 595.3) < 1);         // A4 from the first section
	const std::string page = Word::BuildPage(doc, Word::PageColors(), L"basic.docx");
	CHECK(Contains(page, "Content-Security-Policy"));
	CHECK(Contains(Word::PagePolicy(), "default-src 'none'"));
	CHECK(Contains(Word::PagePolicy(), "script-src 'none'") || !Contains(Word::PagePolicy(), "script-src"));
	CHECK(!Contains(page, "<script"));
	Properties props = ReadProperties(*pkg);
	CHECK_EQ(props.title, std::wstring(L"Basic Word Test"));
	// cancellation
	CancelFlag cancel = std::make_shared<std::atomic<bool>>(true);
	Word::Document d2;
	Status cs;
	CHECK(!Word::Convert(*pkg, cancel, d2, cs) && cs.error == Error::Cancelled);
}

// ================================================================================================ Excel

static void TestFormats()
{
	using Excel::FormatValue;
	CHECK_EQ(FormatValue(0.1 + 0.2, L"General", false), std::wstring(L"0.3"));
	CHECK_EQ(FormatValue(1234567.891, L"General", false), std::wstring(L"1234567.891"));
	CHECK_EQ(FormatValue(1e12, L"General", false), std::wstring(L"1E+12"));
	CHECK_EQ(FormatValue(123456789012.0, L"General", false), std::wstring(L"1.23457E+11"));
	CHECK_EQ(FormatValue(-5, L"General", false), std::wstring(L"-5"));
	CHECK_EQ(FormatValue(1234.5, L"#,##0.00", false), std::wstring(L"1,234.50"));
	CHECK_EQ(FormatValue(-1234.5, L"#,##0.00", false), std::wstring(L"-1,234.50"));
	CHECK_EQ(FormatValue(0.5, L"0", false), std::wstring(L"1"));
	CHECK_EQ(FormatValue(7, L"000", false), std::wstring(L"007"));
	CHECK_EQ(FormatValue(0.256, L"0.0%", false), std::wstring(L"25.6%"));
	CHECK_EQ(FormatValue(1234567, L"#,##0,", false), std::wstring(L"1,235"));
	CHECK_EQ(FormatValue(12345, L"0.00E+00", false), std::wstring(L"1.23E+04"));
	CHECK_EQ(FormatValue(0.00012, L"0.00E+00", false), std::wstring(L"1.20E-04"));
	CHECK_EQ(FormatValue(1.5, L"# ?/?", false), std::wstring(L"1 1/2"));
	CHECK_EQ(FormatValue(1234.5, L"$#,##0.00", false), std::wstring(L"$1,234.50"));
	CHECK_EQ(FormatValue(5, L"\"Total: \"0", false), std::wstring(L"Total: 5"));
	CHECK_EQ(FormatValue(1.25, L"0.0#", false), std::wstring(L"1.25"));
	CHECK_EQ(FormatValue(1.2, L"0.0#", false), std::wstring(L"1.2"));
	Rgba color;
	bool hasColor = false;
	CHECK_EQ(FormatValue(-42, L"#,##0.00;[Red]-#,##0.00", false, &color, &hasColor), std::wstring(L"-42.00"));
	CHECK(hasColor && color.r == 255 && color.g == 0);
	CHECK_EQ(FormatValue(-42, L"#,##0;(#,##0)", false), std::wstring(L"(42)"));
	CHECK_EQ(FormatValue(0, L"0;-0;\"zero\"", false), std::wstring(L"zero"));
	CHECK_EQ(FormatValue(150, L"[>100]\"big\";\"small\"", false), std::wstring(L"big"));
	// dates and times
	CHECK_EQ(FormatValue(46023, L"yyyy-mm-dd", false), std::wstring(L"2026-01-01"));
	CHECK_EQ(FormatValue(46023, L"m/d/yyyy", false), std::wstring(L"1/1/2026"));
	CHECK_EQ(FormatValue(46023, L"dddd, mmmm d, yyyy", false), std::wstring(L"Thursday, January 1, 2026"));
	CHECK_EQ(FormatValue(46023, L"ddd d-mmm-yy", false), std::wstring(L"Thu 1-Jan-26"));
	CHECK_EQ(FormatValue(60, L"yyyy-mm-dd", false), std::wstring(L"1900-02-29"));       // Excel's 1900 leap day
	CHECK_EQ(FormatValue(61, L"yyyy-mm-dd", false), std::wstring(L"1900-03-01"));
	CHECK_EQ(FormatValue(1, L"yyyy-mm-dd dddd", false), std::wstring(L"1900-01-01 Sunday"));
	CHECK_EQ(FormatValue(0, L"yyyy-mm-dd", true), std::wstring(L"1904-01-01"));
	CHECK_EQ(FormatValue(0.75, L"h:mm AM/PM", false), std::wstring(L"6:00 PM"));
	CHECK_EQ(FormatValue(0.5 + 1.0 / 86400 * 5, L"hh:mm:ss", false), std::wstring(L"12:00:05"));
	CHECK_EQ(FormatValue(1.5, L"[h]:mm:ss", false), std::wstring(L"36:00:00"));
	CHECK_EQ(FormatValue(46023.5, L"m/d/yyyy h:mm", false), std::wstring(L"1/1/2026 12:00"));
	CHECK_EQ(FormatValue(1.0 / 1440 * 90.5, L"mm:ss.0", false), std::wstring(L"30:30.0"));
	CHECK_EQ(FormatValue(-1, L"yyyy-mm-dd", false), std::wstring(L"###########"));
	CHECK_EQ(Excel::FormatText(L"abc", L"\"[\"@\"]\""), std::wstring(L"[abc]"));
	CHECK_EQ(Excel::FormatText(L"abc", L"0.00"), std::wstring(L"abc"));
	// addresses and formulas
	CHECK_EQ(Excel::ColumnName(0), std::wstring(L"A"));
	CHECK_EQ(Excel::ColumnName(25), std::wstring(L"Z"));
	CHECK_EQ(Excel::ColumnName(26), std::wstring(L"AA"));
	CHECK_EQ(Excel::ColumnName(16383), std::wstring(L"XFD"));
	uint32_t r = 0, c = 0;
	CHECK(Excel::ParseAddress(L"$B$12", r, c) && r == 11 && c == 1);
	CHECK(Excel::ParseAddress(L"xfd1048576", r, c) && r == 1048575 && c == 16383);
	CHECK(!Excel::ParseAddress(L"XFE1", r, c));
	CHECK(!Excel::ParseAddress(L"A0", r, c));
	CHECK(!Excel::ParseAddress(L"A1048577", r, c));
	CHECK(!Excel::ParseAddress(L"1A", r, c));
	CHECK_EQ(Excel::ShiftFormula(L"SUM(A1:$B$2)+Sheet1!C3", 1, 1), std::wstring(L"SUM(B2:$B$2)+Sheet1!D4"));
	CHECK_EQ(Excel::ShiftFormula(L"LOG10(A1)&\"A1\"", 2, 0), std::wstring(L"LOG10(A3)&\"A1\""));
	CHECK_EQ(Excel::ShiftFormula(L"A1", -1, 0), std::wstring(L"#REF!"));
	CHECK_EQ(Excel::ShiftFormula(L"'My Sheet'!A1*B$1", 3, 0), std::wstring(L"'My Sheet'!A4*B$1"));
	CHECK_EQ(Excel::ColumnWidthPixels(9.140625), 64.0);   // Excel's default width (8.43 characters with the padding)
	CHECK_EQ(FormatValue(2.5, L"0", false), std::wstring(L"3"));
	CHECK_EQ(FormatValue(1.005, L"0.00", false), std::wstring(L"1.01"));
	CHECK_EQ(Excel::ColumnWidthPixels(20), 140.0);
}

static void TestExcel()
{
	Status st;
	auto pkg = Open(L"basic.xlsx", st);
	CHECK(pkg && pkg->MainKind() == Kind::Excel);
	if (!pkg) return;
	Excel::Workbook book;
	CHECK(Excel::LoadWorkbook(pkg, nullptr, book, st));
	CHECK_EQ(book.sheets.size(), static_cast<size_t>(3));
	if (book.sheets.size() != 3) return;
	CHECK_EQ(book.sheets[0].name, std::wstring(L"Data"));
	CHECK_EQ(book.sheets[2].state, 1);
	Excel::Sheet s;
	CHECK(Excel::LoadSheet(book, 0, nullptr, s, st));
	auto text = [&](const wchar_t* a) -> std::wstring
	{
		uint32_t r = 0, c = 0;
		Excel::ParseAddress(a, r, c);
		const Excel::Cell* cell = s.FindCell(r, c);
		return cell ? Excel::FormatCell(book, s, *cell).text : std::wstring(L"<none>");
	};
	auto formula = [&](const wchar_t* a) -> std::wstring
	{
		uint32_t r = 0, c = 0;
		Excel::ParseAddress(a, r, c);
		const Excel::Cell* cell = s.FindCell(r, c);
		return cell ? Excel::FormulaText(s, r, *cell) : std::wstring(L"<none>");
	};
	CHECK_EQ(text(L"A1"), std::wstring(L"Name"));
	CHECK_EQ(text(L"A2"), std::wstring(L"Tiếng Việt"));
	CHECK_EQ(text(L"A3"), std::wstring(L"中文"));
	CHECK_EQ(text(L"B2"), std::wstring(L"1,234.50"));
	CHECK_EQ(text(L"B3"), std::wstring(L"-42.00"));
	CHECK_EQ(text(L"C2"), std::wstring(L"2026-01-01"));
	CHECK_EQ(text(L"C3"), std::wstring(L"1900-02-29"));
	CHECK_EQ(text(L"E3"), std::wstring(L"25.6%"));
	CHECK_EQ(text(L"B5"), std::wstring(L"1,192.50"));             // the stored result, never recalculated
	CHECK_EQ(formula(L"B5"), std::wstring(L"=SUM(B2:B3)"));
	CHECK_EQ(formula(L"C5"), std::wstring(L"=B5*2"));
	CHECK_EQ(formula(L"C6"), std::wstring(L"=B6*2"));
	CHECK_EQ(formula(L"C7"), std::wstring(L"=B7*2"));
	CHECK_EQ(text(L"C6"), std::wstring(L"0"));                    // stored as 0: shown as 0
	CHECK_EQ(text(L"D6"), std::wstring(L"TRUE"));
	CHECK_EQ(text(L"E6"), std::wstring(L"#DIV/0!"));
	CHECK_EQ(text(L"E7"), std::wstring(L"ab"));
	CHECK_EQ(text(L"A4"), std::wstring(L"Inline hidden row"));
	CHECK_EQ(text(L"A10"), std::wstring(L"findme cell"));
	CHECK_EQ(text(L"XFD10"), std::wstring(L"7"));
	CHECK_EQ(text(L"A1048576"), std::wstring(L"1"));
	{
		uint32_t r = 0, c = 0;
		Excel::ParseAddress(L"D7", r, c);
		const Excel::Cell* d7 = s.FindCell(r, c);
		CHECK(d7 && (d7->flags & Excel::FLAG_NO_VALUE) && d7->type == Excel::CellType::Empty);   // NOW() without a stored value: nothing invented
		CHECK(d7 && Excel::FormatCell(book, s, *d7).text.empty());
		Excel::ParseAddress(L"B3", r, c);
		const Excel::Cell* b3 = s.FindCell(r, c);
		CHECK(b3 && Excel::FormatCell(book, s, *b3).hasColor);
		Excel::ParseAddress(L"A1", r, c);
		const Excel::Cell* a1 = s.FindCell(r, c);
		CHECK(a1 && book.styles.GetFont(book.styles.GetXf(a1->xf).font).bold);
		CHECK(a1 && book.styles.GetFill(book.styles.GetXf(a1->xf).fill).solid);
		CHECK(a1 && book.styles.GetBorders(book.styles.GetXf(a1->xf).border).bottom.style == 6);
		CHECK(a1 && Excel::FormatCell(book, s, *a1).align == Excel::H_CENTER);
	}
	CHECK_EQ(s.frozenRows, 1u);
	CHECK_EQ(s.frozenCols, 0u);
	CHECK_EQ(s.activeRow, 1u);
	CHECK_EQ(s.activeCol, 1u);
	CHECK(s.FindRow(3) && s.FindRow(3)->hidden);
	CHECK(s.FindColumn(3) && s.FindColumn(3)->hidden);
	CHECK(s.FindColumn(0) && s.FindColumn(0)->width == 20);
	CHECK_EQ(s.merges.size(), static_cast<size_t>(1));
	CHECK(s.MergeAt(8, 2) != nullptr && s.MergeAt(9, 3) == nullptr);
	CHECK_EQ(s.links.size(), static_cast<size_t>(2));
	CHECK(s.LinkAt(1, 0) && s.LinkAt(1, 0)->address == L"https://example.com/");
	CHECK(s.LinkAt(2, 0) && s.LinkAt(2, 0)->location == L"Second!A1");
	CHECK_EQ(s.usedRows, 1048576u);
	CHECK_EQ(s.usedCols, 16384u);
	CHECK_EQ(s.outOfRange, 0);
	Excel::Sheet s2;
	CHECK(Excel::LoadSheet(book, 1, nullptr, s2, st));
	CHECK(s2.hasConditionalFormats);
	CHECK(AnyContains(Excel::SheetWarnings(s2), L"Conditional formatting"));
	// bad indexes
	{
		Status bs;
		auto bp = Open(L"badindex.xlsx", bs);
		Excel::Workbook bb;
		Excel::Sheet sh;
		CHECK(bp && Excel::LoadWorkbook(bp, nullptr, bb, bs) && Excel::LoadSheet(bb, 0, nullptr, sh, bs));
		CHECK(sh.FindCell(2, 0) == nullptr);                       // shared string index out of range: not shown
		CHECK(sh.outOfRange >= 3);
		CHECK(sh.FindRow(0) && sh.FindRow(1) && sh.FindRow(0)->index < sh.FindRow(1)->index);
		const Excel::Cell* b2 = sh.FindCell(1, 1);
		CHECK(b2 && Excel::FormatCell(bb, sh, *b2).text == L"4");  // unknown cell format: General
	}
	// 1904 dates
	{
		Status ds;
		auto dp = Open(L"date1904.xlsx", ds);
		Excel::Workbook db;
		Excel::Sheet sh;
		CHECK(dp && Excel::LoadWorkbook(dp, nullptr, db, ds) && db.date1904 && Excel::LoadSheet(db, 0, nullptr, sh, ds));
		const Excel::Cell* c2 = sh.FindCell(1, 2);
		CHECK(c2 && Excel::FormatCell(db, sh, *c2).text == L"2030-01-02");
	}
	// macros are reported, never run
	{
		Status ms;
		auto mp = Open(L"macros.xlsx", ms);
		Excel::Workbook mb;
		CHECK(mp && mp->HasMacros() && Excel::LoadWorkbook(mp, nullptr, mb, ms) && AnyContains(mb.warnings, L"macros"));
	}
}

static void TestExcelLarge()
{
	Status st;
	auto t0 = std::chrono::steady_clock::now();
	auto pkg = Open(L"large.xlsx", st);
	Excel::Workbook book;
	CHECK(pkg && Excel::LoadWorkbook(pkg, nullptr, book, st));
	if (!pkg) return;
	Excel::Sheet s;
	CHECK(Excel::LoadSheet(book, 0, nullptr, s, st));
	const double ms = Ms(t0);
	CHECK_EQ(s.cellCount, 1000000ull);
	CHECK_EQ(s.usedRows, 100000u);
	const Excel::Cell* c = s.FindCell(99999, 9);
	CHECK(c && c->number == 1000009);
	printf("  large.xlsx: %llu cells (%.1f MB file) loaded in %.0f ms\n", static_cast<unsigned long long>(s.cellCount), pkg->CompressedSize() / 1048576.0, ms);
	// lookups for drawing one screen (60 rows x 20 columns), many times
	t0 = std::chrono::steady_clock::now();
	size_t found = 0;
	for (int k = 0; k < 1000; ++k) for (uint32_t r = 50000; r < 50060; ++r) for (uint32_t col = 0; col < 20; ++col) found += s.FindCell(r, col) != nullptr;
	printf("  1000 screens of cell lookups: %.1f ms (%zu found)\n", Ms(t0), found);
	CHECK_EQ(found, static_cast<size_t>(600000));
	// cancellation stops loading
	CancelFlag cancel = std::make_shared<std::atomic<bool>>(false);
	std::thread stop([cancel] { Sleep(20); cancel->store(true); });
	Excel::Sheet s2;
	Status cs;
	t0 = std::chrono::steady_clock::now();
	const bool ok = Excel::LoadSheet(book, 0, cancel, s2, cs);
	stop.join();
	CHECK(!ok && cs.error == Error::Cancelled);
	printf("  cancel honoured after %.0f ms\n", Ms(t0));
	// cell limit
	Limits l;
	l.maxCells = 1000;
	Status ls;
	auto lp = Open(L"large.xlsx", ls, l);
	Excel::Workbook lb;
	Excel::Sheet sh;
	CHECK(lp && Excel::LoadWorkbook(lp, nullptr, lb, ls) && Excel::LoadSheet(lb, 0, nullptr, sh, ls));
	CHECK(sh.truncated && sh.cellCount == 1000);
}

// ================================================================================================ PowerPoint

static const Slides::Shape* FindShape(const Slides::Slide& s, const wchar_t* name)
{
	for (const auto& sh : s.shapes) if (sh.name == name) return &sh;
	return nullptr;
}

static void Pixel(const Bitmap& b, int x, int y, int& r, int& g, int& bl)
{
	const uint8_t* p = &b.pixels[(static_cast<size_t>(y) * b.width + x) * 4];
	bl = p[0]; g = p[1]; r = p[2];
}

static bool Near(int r, int g, int b, int R, int G, int B, int tol = 24) { return abs(r - R) <= tol && abs(g - G) <= tol && abs(b - B) <= tol; }

static void TestSlides()
{
	Status st;
	auto pkg = Open(L"basic.pptx", st);
	CHECK(pkg && pkg->MainKind() == Kind::PowerPoint);
	if (!pkg) return;
	Slides::Presentation pres;
	CHECK(Slides::LoadPresentation(pkg, nullptr, pres, st));
	CHECK_EQ(pres.slides.size(), static_cast<size_t>(3));
	if (pres.slides.size() != 3) return;
	CHECK_EQ(pres.widthEmu, 12192000.0);
	Slides::Slide s1;
	CHECK(Slides::LoadSlide(pres, 0, nullptr, s1, st));
	const Slides::Shape* title = FindShape(s1, L"Title 1");
	CHECK(title != nullptr);
	if (title)
	{
		CHECK_EQ(title->x, 838200.0);                              // position from the master placeholder
		CHECK_EQ(title->cy, 1325563.0);
		CHECK(!title->text.paragraphs.empty() && !title->text.paragraphs[0].runs.empty());
		if (!title->text.paragraphs.empty() && !title->text.paragraphs[0].runs.empty())
		{
			const auto& run = title->text.paragraphs[0].runs[0];
			CHECK_EQ(run.text, std::wstring(L"Viewer Test Deck"));
			CHECK_EQ(run.sizePt, 44.0);
			CHECK_EQ(run.font, std::wstring(L"Calibri Light"));
		}
	}
	const Slides::Shape* body = FindShape(s1, L"Content");
	CHECK(body && body->text.paragraphs.size() == 3);
	if (body && body->text.paragraphs.size() == 3)
	{
		CHECK_EQ(body->text.paragraphs[0].bullet, std::wstring(L"\x2022"));
		CHECK_EQ(body->text.paragraphs[1].bullet, std::wstring(L"\x2013"));
		CHECK_EQ(body->text.paragraphs[0].runs[0].sizePt, 28.0);
		CHECK_EQ(body->text.paragraphs[1].runs[0].sizePt, 24.0);
		CHECK_EQ(body->text.paragraphs[2].Text(), std::wstring(L"Tiếng Việt và 中文"));
		CHECK_EQ(body->y, 1825625.0);
	}
	const Slides::Shape* band = FindShape(s1, L"Master band");
	CHECK(band && band->fromMaster && band->fill.kind == Slides::Fill::Solid && band->fill.color.r == 0x44 && band->fill.color.b == 0xC4);
	CHECK(FindShape(s1, L"Title Placeholder") == nullptr);      // master prompts are not drawn
	const Slides::Shape* rot = FindShape(s1, L"Rotated");
	CHECK(rot && std::fabs(rot->rotation - 30) < 1e-9);
	const Slides::Shape* pic = FindShape(s1, L"Picture");
	CHECK(pic && pic->kind == Slides::Shape::Picture && pic->imagePart == "ppt/media/image1.png");
	const Slides::Shape* ell = FindShape(s1, L"Grouped ellipse");
	CHECK(ell && ell->x == 8000000 && ell->y == 500000 && ell->cx == 1000000 && ell->cy == 1000000);
	const Slides::Shape* star = FindShape(s1, L"Grouped star");
	CHECK(star && star->x == 9000000 && star->geometry == L"star5");
	CHECK(AnyContains(s1.warnings, L"Animations"));
	CHECK_EQ(s1.notes, std::wstring(L"Speaker notes for slide one"));
	CHECK(!s1.hidden);
	CHECK(Contains(s1.Text(), L"Viewer Test Deck") && Contains(s1.Text(), L"Rotated box"));
	Slides::Slide s2;
	CHECK(Slides::LoadSlide(pres, 1, nullptr, s2, st));
	CHECK(s2.background.kind == Slides::Fill::Gradient);
	const Slides::Shape* table = FindShape(s2, L"Table");
	CHECK(table && table->table && table->table->cells.size() == 2 && table->table->columns.size() == 2);
	if (table && table->table && table->table->cells.size() == 2)
	{
		const auto& head = table->table->cells[0][0];
		CHECK(head.fill.kind == Slides::Fill::Solid && head.fill.color.r == 0x44);
		CHECK(!head.text.paragraphs.empty() && head.text.paragraphs[0].runs[0].bold);
		CHECK_EQ(table->table->cells[1][1].text.paragraphs[0].Text(), std::wstring(L"findme 42"));
	}
	const Slides::Shape* chart = FindShape(s2, L"Chart");
	CHECK(chart && chart->kind == Slides::Shape::Unsupported && chart->label == L"Chart");
	CHECK(AnyContains(s2.warnings, L"Charts"));
	CHECK_EQ(Slides::CountMatches(s2, L"FINDME"), 1);
	Slides::Slide s3;
	CHECK(Slides::LoadSlide(pres, 2, nullptr, s3, st) && s3.hidden);

	// rendering
	Slides::Renderer renderer;
	CHECK(renderer.Ok());
	Bitmap bmp;
	Slides::RenderResult rr;
	Slides::RenderOptions opt;
	opt.width = 1280;
	auto t0 = std::chrono::steady_clock::now();
	CHECK(renderer.Render(pres, s1, opt, nullptr, bmp, rr));
	printf("  slide 1 rendered at 1280 px in %.1f ms\n", Ms(t0));
	CHECK(bmp.width == 1280 && bmp.height == 720);
	if (bmp.width == 1280 && bmp.height == 720)
	{
		int r, g, b;
		Pixel(bmp, 640, 715, r, g, b);                             // the master's band (accent 1)
		CHECK(Near(r, g, b, 0x44, 0x72, 0xC4));
		Pixel(bmp, static_cast<int>(9000000 * 1280.0 / 12192000), static_cast<int>(2500000 * 1280.0 / 12192000), r, g, b);   // the picture
		CHECK(Near(r, g, b, 220, 60, 60));
		Pixel(bmp, 20, 300, r, g, b);                              // the background (bg1 = white)
		CHECK(Near(r, g, b, 255, 255, 255, 2));
		Pixel(bmp, static_cast<int>(8500000 * 1280.0 / 12192000), static_cast<int>(1000000 * 1280.0 / 12192000), r, g, b);   // grouped ellipse (green)
		CHECK(Near(r, g, b, 0x70, 0xAD, 0x47));
		// some dark text pixels in the title area
		int dark = 0;
		for (int y = 40; y < 170; ++y) for (int x = 88; x < 700; ++x) { Pixel(bmp, x, y, r, g, b); dark += (r + g + b) < 200; }
		CHECK(dark > 300);
	}
	opt.highlight = L"findme";
	opt.currentMatch = 0;
	CHECK(renderer.Render(pres, s2, opt, nullptr, bmp, rr));
	CHECK_EQ(rr.matches, 1);
	// cancel
	CancelFlag cancel = std::make_shared<std::atomic<bool>>(true);
	CHECK(!renderer.Render(pres, s1, opt, cancel, bmp, rr));

	// 200 slides: model and thumbnails
	Status ms;
	auto many = Open(L"many.pptx", ms);
	Slides::Presentation mp;
	t0 = std::chrono::steady_clock::now();
	CHECK(many && Slides::LoadPresentation(many, nullptr, mp, ms));
	printf("  many.pptx: %zu slides listed in %.1f ms\n", mp.slides.size(), Ms(t0));
	CHECK_EQ(mp.slides.size(), static_cast<size_t>(200));
	t0 = std::chrono::steady_clock::now();
	Slides::RenderOptions thumb;
	thumb.width = 192;
	int rendered = 0;
	for (size_t i = 0; i < mp.slides.size(); ++i)
	{
		Slides::Slide sl;
		Status ss;
		if (Slides::LoadSlide(mp, i, nullptr, sl, ss) && renderer.Render(mp, sl, thumb, nullptr, bmp, rr)) ++rendered;
	}
	CHECK_EQ(rendered, 200);
	printf("  200 thumbnails (192 px) in %.0f ms (%.1f ms each)\n", Ms(t0), Ms(t0) / 200);
	// threads: slides of one presentation loaded at the same time (the viewer loads on a worker while the UI reads)
	std::vector<std::thread> threads;
	std::atomic<int> okCount{ 0 };
	for (int t = 0; t < 4; ++t)
		threads.emplace_back([&mp, &okCount, t] {
			Slides::Renderer rr2;
			for (size_t i = t; i < mp.slides.size(); i += 4)
			{
				Slides::Slide sl;
				Status ss;
				Bitmap b2;
				Slides::RenderResult res;
				Slides::RenderOptions o;
				o.width = 96;
				if (Slides::LoadSlide(mp, i, nullptr, sl, ss) && rr2.Render(mp, sl, o, nullptr, b2, res)) ++okCount;
			}
		});
	for (auto& t : threads) t.join();
	CHECK_EQ(okCount.load(), 200);
}

static void TestPictures()
{
	Status st;
	auto pkg = Open(L"basic.pptx", st);
	if (!pkg) { CHECK(false); return; }
	std::string bytes;
	CHECK(pkg->Read("ppt/media/image1.png", bytes, st));
	Bitmap b;
	CHECK(DecodePicture(bytes, Limits(), 4096, b) && b.width == 64 && b.height == 32);
	CHECK(DecodePicture(bytes, Limits(), 16, b) && b.width == 16 && b.height == 8);
	std::string png;
	CHECK(PictureToPng(bytes, Limits(), 4096, png) && ImageMimeType(png) == "image/png");
	uint32_t w = 0, h = 0;
	CHECK(ImageSize(png, w, h) && w == 64 && h == 32);
	// an EMF made here: a filled rectangle
	HDC dc = CreateEnhMetaFileW(nullptr, nullptr, nullptr, nullptr);
	HBRUSH brush = CreateSolidBrush(RGB(0, 128, 0));
	RECT rc = { 0, 0, 200, 100 };
	FillRect(dc, &rc, brush);
	DeleteObject(brush);
	HENHMETAFILE emf = CloseEnhMetaFile(dc);
	const UINT size = GetEnhMetaFileBits(emf, 0, nullptr);
	std::string emfBytes(size, '\0');
	GetEnhMetaFileBits(emf, size, reinterpret_cast<BYTE*>(&emfBytes[0]));
	DeleteEnhMetaFile(emf);
	CHECK(DecodePicture(emfBytes, Limits(), 1024, b) && b.width > 10 && b.height > 5);
	if (!b.Empty())
	{
		const uint8_t* p = &b.pixels[(static_cast<size_t>(b.height / 2) * b.width + b.width / 2) * 4];
		CHECK(p[3] == 255 && p[1] > 100 && p[2] < 30);
	}
	CHECK(PictureToPng(emfBytes, Limits(), 1024, png) && ImageMimeType(png) == "image/png");
}

// ================================================================================================ read-only

static void TestReadOnly()
{
	// opening and converting never changes the file and leaves no handle open
	const wchar_t* files[] = { L"basic.docx", L"basic.xlsx", L"basic.pptx" };
	for (const wchar_t* f : files)
	{
		WIN32_FILE_ATTRIBUTE_DATA before = {}, after = {};
		GetFileAttributesExW(Path(f).c_str(), GetFileExInfoStandard, &before);
		{
			Status st;
			FILETIME wt = {};
			uint64_t size = 0;
			auto pkg = OpenDocumentFile(Path(f), Limits(), st, &wt, &size);
			CHECK(pkg != nullptr);
			CHECK(CompareFileTime(&wt, &before.ftLastWriteTime) == 0);
			// while the package is open, other programs can still write the file
			HANDLE h = CreateFileW(Path(f).c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
			CHECK(h != INVALID_HANDLE_VALUE);
			if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
		}
		GetFileAttributesExW(Path(f).c_str(), GetFileExInfoStandard, &after);
		CHECK(CompareFileTime(&before.ftLastWriteTime, &after.ftLastWriteTime) == 0);
		CHECK(before.nFileSizeLow == after.nFileSizeLow);
	}
}

int wmain(int argc, wchar_t** argv)
{
	if (argc < 2) { printf("usage: office_test <fixtures folder>\n"); return 2; }
	g_dir = argv[1];
	CoInitializeEx(nullptr, COINIT_MULTITHREADED);
	struct { const char* name; void (*fn)(); } suites[] = {
		{ "core", TestCore }, { "file errors", TestFileErrors }, { "security", TestSecurity }, { "word", TestWord },
		{ "number formats", TestFormats }, { "excel", TestExcel }, { "excel large", TestExcelLarge },
		{ "powerpoint", TestSlides }, { "pictures", TestPictures }, { "read-only", TestReadOnly } };
	for (const auto& s : suites)
	{
		const int before = g_failed;
		printf("[%s]\n", s.name);
		s.fn();
		printf("  %s\n", g_failed == before ? "ok" : "FAILED");
	}
	printf("\n%d passed, %d failed\n", g_passed, g_failed);
	CoUninitialize();
	return g_failed ? 1 : 0;
}
