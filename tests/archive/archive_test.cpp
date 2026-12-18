// Archive viewer engine tests: kinds, names, the index, search, sort, every supported format, passwords, damaged and
// hostile archives, limits, temporary files, the cache, fuzzing, performance figures.
// usage: archive_test.exe <fixtures folder> <folder of VinaTextArchive.dll> [--large] [--fuzz N]
// The fixtures are written by tests/archive/make_fixtures.py (run.py does both).

#include "ArchiveCore.h"
#include "ArchiveReader.h"
#include "VirtualFile.h"

#include <psapi.h>
#include <chrono>
#include <cstdio>
#include <random>
#include <set>
#include <string>
#include <thread>

#pragma comment(lib, "psapi.lib")

using namespace Archive;

static int g_failed = 0, g_passed = 0;
static std::wstring g_dir;

static std::string Utf8(const std::wstring& s)
{
	const int n = ::WideCharToMultiByte(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
	std::string out(static_cast<size_t>(n), '\0');
	if (n) ::WideCharToMultiByte(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), &out[0], n, nullptr, nullptr);
	return out;
}
static std::string Show(const std::wstring& s) { return Utf8(s); }
template <typename T> static std::string Show(const T& v) { return std::to_string(static_cast<long long>(v)); }

#define CHECK(cond) do { if (cond) ++g_passed; else { ++g_failed; printf("FAIL line %d: %s\n", __LINE__, #cond); } } while (0)
#define CHECK_EQ(a, b) do { const auto _a = (a); const auto _b = (b); if (_a == _b) ++g_passed; else { ++g_failed; printf("FAIL line %d: %s == %s\n   got: [%s]\n  want: [%s]\n", __LINE__, #a, #b, Show(_a).c_str(), Show(_b).c_str()); } } while (0)
#define CHECK_NAMED(name, cond) do { if (cond) ++g_passed; else { ++g_failed; printf("FAIL line %d [%s]: %s\n", __LINE__, Show(std::wstring(name)).c_str(), #cond); } } while (0)

static double Ms(std::chrono::steady_clock::time_point since) { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - since).count(); }
static std::chrono::steady_clock::time_point Now() { return std::chrono::steady_clock::now(); }
static SecretPtr Password(const wchar_t* p) { return std::make_shared<Secret>(p, wcslen(p)); }
static size_t PrivateMB() { PROCESS_MEMORY_COUNTERS_EX c = {}; c.cb = sizeof(c); ::GetProcessMemoryInfo(::GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&c), sizeof(c)); return c.PrivateUsage >> 20; }
static size_t PeakMB() { PROCESS_MEMORY_COUNTERS c = {}; ::GetProcessMemoryInfo(::GetCurrentProcess(), &c, sizeof(c)); return c.PeakPagefileUsage >> 20; }

static std::shared_ptr<Reader> Open(const std::wstring& name, Status& st, SecretPtr password = nullptr, Limits limits = Limits(), CancelFlag cancel = nullptr)
{
	Input in;
	in.path = g_dir + L"\\" + name;
	OpenOptions o;
	o.limits = limits;
	o.password = password;
	o.cancel = cancel;
	st = Status();
	return Reader::Open(in, o, st);
}

static uint32_t FindEntry(const Index& index, const std::wstring& path)
{
	for (const Entry& e : index.Entries()) if (!e.Has(IsFolder) && index.PathOf(e) == path) return e.index;
	return None32;
}

static bool Read(Reader& r, const std::wstring& path, std::string& out, Status& st, SecretPtr password = nullptr, uint64_t limit = 64 << 20)
{
	st = Status();
	out.clear();
	const uint32_t index = FindEntry(*r.GetIndex(), path);
	if (index == None32) { st.Set(Error::EntryNotFound, L"(test) no such entry"); return false; }
	ExtractOptions o;
	o.maxBytes = limit;
	o.password = password;
	Bytes bytes;
	const bool ok = r.ExtractToMemory(index, o, bytes, st);
	out.assign(bytes.begin(), bytes.end());
	return ok;
}

// ================================================================================================ core

static void TestCore()
{
	CHECK(DetectKind("PK\3\4", 4) == Kind::Zip);
	CHECK(DetectKind("PK\5\6", 4) == Kind::Zip);
	CHECK(DetectKind("Rar!\x1a\x07\x00", 7) == Kind::Rar4);
	CHECK(DetectKind("Rar!\x1a\x07\x01\x00", 8) == Kind::Rar5);
	CHECK(DetectKind("7z\xbc\xaf\x27\x1c", 6) == Kind::SevenZip);
	CHECK(DetectKind("PK", 2) == Kind::Unknown);
	CHECK(DetectKind("", 0) == Kind::Unknown);
	CHECK(KindFromPath(L"C:\\a.b\\X.ZIP") == Kind::Zip);
	CHECK(KindFromPath(L"a.7z") == Kind::SevenZip);
	CHECK(KindFromPath(L"a.docx") == Kind::Unknown);
	CHECK(KindFromPath(L"C:\\x.zip\\file") == Kind::Unknown);
	CHECK_EQ(MethodMemory(L"LZMA2:26"), 1ull << 26);
	CHECK_EQ(MethodMemory(L"BCJ2 LZMA:48m LZMA:20:lc0:lp2"), 48ull << 20);
	CHECK_EQ(MethodMemory(L"PPMD:o32:mem1g"), 1ull << 30);
	CHECK_EQ(MethodMemory(L"PPMD:o6:mem24"), 1ull << 24);
	CHECK_EQ(MethodMemory(L"v6:m3:128m AES:15:1"), 128ull << 20);
	CHECK_EQ(MethodMemory(L"m3:22"), 1ull << 22);
	CHECK_EQ(MethodMemory(L"Deflate"), 0ull);
	CHECK_EQ(MethodMemory(L"AES-256 Deflate:Maximum"), 0ull);
	CHECK_EQ(MethodMemory(L""), 0ull);
	// names
	CHECK_EQ(MakeDisplayName(L"main.cpp").flags, 0u);
	CHECK(MakeDisplayName(L"..").flags & NameTraversal);
	CHECK(MakeDisplayName(L"C:").flags & NameAbsolute);
	CHECK(MakeDisplayName(L"a.txt:stream").flags & NameStream);
	for (const wchar_t* n : { L"NUL", L"con.txt", L"Aux", L"COM1", L"lpt9.log", L"CONIN$", L"nul .txt" }) CHECK_NAMED(n, MakeDisplayName(n).flags & NameReserved);
	for (const wchar_t* n : { L"console.txt", L"com10", L"nullable.h", L"comx", L"auxiliary" }) CHECK_NAMED(n, !(MakeDisplayName(n).flags & NameReserved));
	const SafeName rtl = MakeDisplayName(L"safe\u202Etxt.exe");
	CHECK(rtl.flags & NameControl);
	CHECK(rtl.text.find(L'\u202E') == std::wstring::npos);
	CHECK(MakeDisplayName(L"a ").flags & NameTrailing);
	bool absolute = false;
	CHECK_EQ(SplitPath(L"a//b/./c\\d", 10, absolute).size(), 4u);
	CHECK(!absolute);
	CHECK_EQ(SplitPath(L"/etc/passwd", 10, absolute).size(), 2u);
	CHECK(absolute);
	CHECK_EQ(SplitPath(L"1/2/3/4/5", 3, absolute).size(), 4u);
	CHECK_EQ(SplitPath(L"1/2/3/4/5", 3, absolute).back(), std::wstring(L"4/5"));
	CHECK_EQ(ExtensionOf(L"a.TAR.GZ"), std::wstring(L".gz"));
	CHECK_EQ(ExtensionOf(L"folder.d/file"), std::wstring());
	CHECK_EQ(ExtensionOf(L"file."), std::wstring());
	CHECK_EQ(FormatSize(0), std::wstring(L"0 bytes"));
	CHECK_EQ(FormatSize(1), std::wstring(L"1 byte"));
	CHECK_EQ(FormatSize(1536), std::wstring(L"1.50 KB"));
	CHECK_EQ(FormatCount(1234567), std::wstring(L"1,234,567"));
	CHECK(ContentFromName(L"a.JPG") == Content::Image);
	CHECK(ContentFromName(L"setup.exe") == Content::Executable);
	CHECK(ContentFromName(L"a.lnk") == Content::Executable);
	CHECK(ContentFromName(L"run.ps1") == Content::Text);      // shown as text, never run
	CHECK(ContentFromName(L"Makefile") == Content::Text);
	CHECK(ContentFromName(L"a.docm") == Content::Other);
	CHECK(!LooksBinary("plain text\n", 11));
	CHECK(!LooksBinary("\xff\xfe" "a\0b\0", 6));
	CHECK(LooksBinary("ab\0cd", 5));
	CHECK(!LooksBinary("", 0));
	CHECK(WildcardMatch(L"*.cpp", L"main.cpp"));
	CHECK(!WildcardMatch(L"*.cpp", L"main.cp"));
	CHECK(WildcardMatch(L"m??n*", L"main.cpp"));
	CHECK(WildcardMatch(L"*", L""));
	const std::wstring longName(30000, L'a');                 // a pattern that is slow for a naive matcher
	const auto t = Now();
	CHECK(!WildcardMatch(L"*a*a*a*a*a*a*a*a*b", longName.c_str()));
	CHECK(Ms(t) < 2000);
	Secret a(L"abc", 3), b(L"abc", 3), c(L"abd", 3);
	CHECK(a.Equals(b) && !a.Equals(c) && a.Length() == 3);
	VirtualFile::Budget budget;
	budget.limit = 100;
	CHECK(budget.Take(60) && !budget.Take(50) && budget.Take(40) && !budget.Take(1) && !budget.Take(UINT64_MAX));
}

static void TestIndex()
{
	Index index;
	const Limits limits;
	auto add = [&](const wchar_t* path, bool folder, uint64_t size, uint32_t i, uint32_t flags = 0)
	{
		RawEntry r;
		r.path = path;
		r.isFolder = folder;
		r.entry.index = i;
		r.entry.size = size;
		r.entry.flags = flags | (folder ? 0 : HasSize);
		index.Add(r, limits);
	};
	add(L"src/main.cpp", false, 10, 0);
	add(L"src/lib/a10.h", false, 5, 1);
	add(L"src/lib/a2.h", false, 7, 2);
	add(L"src", true, 0, 3);
	add(L"empty", true, 0, 4);
	add(L"Big.bin", false, UINT64_MAX - 5, 5);
	add(L"readme.md", false, 3, 6, Encrypted);
	add(L"src/lib/A2.h", false, 9, 7);
	index.Finish();
	CHECK_EQ(index.FolderCount(), 3u);
	CHECK_EQ(index.FileCount(), 6u);
	CHECK_EQ(index.TotalSize(), UINT64_MAX);                  // sizes that would overflow stay at the maximum
	CHECK_EQ(index.props.encryptedEntries, 1u);
	const uint32_t src = index.FindFolder(L"src"), lib = index.FindFolder(L"src/lib");
	CHECK(src != None32 && lib != None32);
	CHECK_EQ(index.FindFolder(L"SRC"), None32);               // case matters
	CHECK_EQ(index.FindFolder(L""), 0u);
	CHECK_EQ(index.FolderPath(lib), std::wstring(L"src/lib"));
	CHECK(index.IsInside(lib, src) && index.IsInside(lib, 0) && !index.IsInside(src, lib));
	CHECK_EQ(index.Folders()[src].totalFiles, 4u);
	CHECK_EQ(index.Folders()[src].totalSize, 31ull);
	CHECK_EQ(index.Folders()[src].entry, 3u);                 // the folder existed before its own entry came
	CHECK_EQ(index.Folders()[lib].entry, None32);             // implied
	std::vector<Row> rows = ListFolder(index, 0, true);
	CHECK_EQ(rows.size(), 4u);
	CHECK(SortRows(index, rows, SortOrder()));
	CHECK(rows[0].folder && rows[1].folder && !rows[2].folder);
	rows = ListFolder(index, lib, true);
	SortRows(index, rows, SortOrder());
	CHECK_EQ(index.At(rows.back().id).name, std::wstring(L"a10.h"));   // natural order
	SortOrder size; size.column = Column::Size; size.descending = true;
	SortRows(index, rows, size);
	CHECK_EQ(index.At(rows[0].id).size, 9ull);
	for (int c = 0; c < static_cast<int>(Column::Count); ++c) for (bool d : { false, true })
	{
		SortOrder o; o.column = static_cast<Column>(c); o.descending = d;
		std::vector<Row> all = ListFolder(index, 0, true);
		const size_t n = all.size();
		CHECK(SortRows(index, all, o) && all.size() == n && all[0].folder);
	}
	Query q;
	q.text = L"A2";
	CHECK_EQ(Search(index, q).rows.size(), 2u);
	q.matchCase = true;
	CHECK_EQ(Search(index, q).rows.size(), 1u);
	q = Query(); q.text = L"*.h"; CHECK_EQ(Search(index, q).rows.size(), 3u);
	q.text = L"src/lib"; CHECK_EQ(Search(index, q).rows.size(), 4u);       // the folder and what is in it
	q.text = L"src\\lib\\a1"; CHECK_EQ(Search(index, q).rows.size(), 1u);
	q = Query(); q.wholeArchive = false; q.scope = lib; CHECK_EQ(Search(index, q).rows.size(), 3u);
	q = Query(); q.filter = TypeFilter::Folders; CHECK_EQ(Search(index, q).rows.size(), 3u);
	q.filter = TypeFilter::Encrypted; CHECK_EQ(Search(index, q).rows.size(), 1u);
	q.filter = TypeFilter::Documents; CHECK_EQ(Search(index, q).rows.size(), 1u);
	q = Query(); q.maxResults = 2; CHECK(Search(index, q).truncated);
	q = Query(); q.text = L"nothing here"; CHECK(Search(index, q).rows.empty());
	CHECK_EQ(index.PositionOf(99), None32);
}

// ================================================================================================ formats

// what make_fixtures.py sample() puts into every ordinary archive
static void CheckSample(const std::wstring& name, SecretPtr password = nullptr, SecretPtr openPassword = nullptr)
{
	Status st;
	auto r = Open(name, st, openPassword);
	CHECK_NAMED(name, r != nullptr);
	if (!r) { printf("   %s: %s\n", Utf8(name).c_str(), Utf8(st.detail).c_str()); return; }
	const Index& index = *r->GetIndex();
	CHECK_NAMED(name, index.FileCount() == 10);
	CHECK_NAMED(name, index.FindFolder(L"empty folder") != None32);
	CHECK_NAMED(name, index.FindFolder(L"deep/a/b/c/d/e/f/g") != None32);
	CHECK_NAMED(name, index.props.warnings.empty());
	for (const auto& w : index.props.warnings) printf("   %s: %s\n", Utf8(name).c_str(), Utf8(w).c_str());
	std::string text;
	CHECK_NAMED(name, Read(*r, L"readme.txt", text, st, password) && text == "Synthetic archive of the VinaText tests.\r\nSecond line.\r\n");
	if (!st.Ok()) printf("   %s: %s\n", Utf8(name).c_str(), Utf8(st.detail).c_str());
	CHECK_NAMED(name, Read(*r, L"data/numbers.csv", text, st, password) && text.size() > 180000 && text.compare(0, 9, "0,0,0\r\n1,") == 0);
	CHECK_NAMED(name, Read(*r, L"empty.txt", text, st, password) && text.empty());
	CHECK_NAMED(name, Read(*r, L"deep/a/b/c/d/e/f/g/leaf.txt", text, st, password) && text == "leaf\n");
	CHECK_NAMED(name, Read(*r, L"t\u00e0i li\u1ec7u/Ghi ch\u00fa.txt", text, st, password) && text.find("xin ch") != std::string::npos);
	CHECK_NAMED(name, Read(*r, L"\u65e5\u672c\u8a9e/\u30d5\u30a1\u30a4\u30eb.txt", text, st, password) && text.size() == 16);
	CHECK_NAMED(name, Read(*r, L"images/logo.png", text, st, password) && text.compare(1, 3, "PNG") == 0);
	const Entry& e = index.At(index.PositionOf(FindEntry(index, L"data/numbers.csv")));
	CHECK_NAMED(name, e.Has(HasSize) && e.size > 180000);
	CHECK_NAMED(name, e.Has(HasTime) && !FormatTime(e.modified).empty());
	CHECK_NAMED(name, e.Has(Encrypted) == (password != nullptr));
	CHECK_NAMED(name, r->IsUnchanged());
}

static void TestFormats()
{
	const SecretPtr pass = Password(L"test-pass");
	struct { const wchar_t* name; Kind kind; bool solid; } plain[] = {
		{ L"sample.zip", Kind::Zip, false }, { L"stored.zip", Kind::Zip, false }, { L"bzip2.zip", Kind::Zip, false }, { L"lzma.zip", Kind::Zip, false },
		{ L"deflate64.zip", Kind::Zip, false }, { L"ppmd.zip", Kind::Zip, false }, { L"xz.zip", Kind::Zip, false }, { L"unicode n\u00e0y \u65e5\u672c.zip", Kind::Zip, false },
		{ L"plain.7z", Kind::SevenZip, false }, { L"solid.7z", Kind::SevenZip, true }, { L"copy.7z", Kind::SevenZip, false }, { L"lzma.7z", Kind::SevenZip, true },
		{ L"ppmd.7z", Kind::SevenZip, true }, { L"bzip2.7z", Kind::SevenZip, true }, { L"deflate.7z", Kind::SevenZip, true }, { L"bcj.7z", Kind::SevenZip, true },
		{ L"rar4.rar", Kind::Rar4, false }, { L"rar4-solid.rar", Kind::Rar4, true }, { L"rar4-stored.rar", Kind::Rar4, false },
		{ L"rar5.rar", Kind::Rar5, false }, { L"rar5-solid.rar", Kind::Rar5, true }, { L"rar5-stored.rar", Kind::Rar5, false },
		{ L"rar4-volume.part1.rar", Kind::Rar4, false }, { L"rar5-volume.part1.rar", Kind::Rar5, false }, { L"rar4-oldvolume.rar", Kind::Rar4, false } };
	for (const auto& f : plain)
	{
		CheckSample(f.name);
		Status st;
		auto r = Open(f.name, st);
		if (!r) continue;
		CHECK_NAMED(f.name, r->GetIndex()->props.kind == f.kind);
		CHECK_NAMED(f.name, r->GetIndex()->props.solid == f.solid);
		CHECK_NAMED(f.name, r->GetIndex()->props.multiVolume == (wcsstr(f.name, L"volume") != nullptr));
		if (r->GetIndex()->props.multiVolume) CHECK_NAMED(f.name, r->GetIndex()->props.volumes == 4);
	}
	Status st;
	// the content decides, not the name
	auto wrong = Open(L"wrong-name.rar", st);
	CHECK(wrong && wrong->GetIndex()->props.kind == Kind::Zip);
	auto comment = Open(L"sample.zip", st);
	CHECK(comment && comment->GetIndex()->props.comment == L"Comment of the archive");
	comment = Open(L"rar5.rar", st);
	CHECK(comment && comment->GetIndex()->props.comment.find(L"Comment of the RAR archive") == 0);
	auto empty = Open(L"empty.zip", st);
	CHECK(empty && empty->GetIndex()->FileCount() == 0 && empty->GetIndex()->Folders().size() == 1);
	auto zip64 = Open(L"zip64.zip", st);
	std::string text;
	CHECK(zip64 && Read(*zip64, L"b/c.txt", text, st) && text == "zip64 c");
	auto implicit = Open(L"implicit.zip", st);
	CHECK(implicit && implicit->GetIndex()->FolderCount() == 3 && implicit->GetIndex()->Folders()[implicit->GetIndex()->FindFolder(L"one/two")].entry == None32);
	// passwords
	for (const wchar_t* name : { L"encrypted.7z", L"aes256.zip", L"zipcrypto.zip", L"rar4-encrypted.rar", L"rar5-encrypted.rar" })
	{
		CheckSample(name, pass);
		auto r = Open(name, st);
		if (!r) continue;
		CHECK_NAMED(name, !r->GetIndex()->props.headersEncrypted && r->GetIndex()->props.encryptedEntries >= 9);
		CHECK_NAMED(name, !Read(*r, L"data/numbers.csv", text, st) && st.error == Error::PasswordRequired && text.empty());
		for (const wchar_t* p : { L"wrong", L"", L"test-pas", L"TEST-PASS" })
		{
			CHECK_NAMED(name, !Read(*r, L"data/numbers.csv", text, st, Password(p)) && st.error == Error::WrongPassword && text.empty());
			if (st.error != Error::WrongPassword) printf("   %d %s\n", static_cast<int>(st.error), Utf8(st.detail).c_str());
		}
		CHECK_NAMED(name, Read(*r, L"src/main.cpp", text, st, pass));   // a wrong password leaves nothing broken
	}
	for (const wchar_t* name : { L"encrypted-headers.7z", L"rar4-encrypted-headers.rar", L"rar5-encrypted-headers.rar" })
	{
		CHECK_NAMED(name, !Open(name, st) && st.error == Error::PasswordRequired);
		CHECK_NAMED(name, !Open(name, st, Password(L"wrong")) && st.error == Error::WrongPassword);
		if (st.error != Error::WrongPassword) printf("   %d %s\n", static_cast<int>(st.error), Utf8(st.detail).c_str());
		CheckSample(name, pass, pass);
		auto r = Open(name, st, pass);
		CHECK_NAMED(name, r && r->GetIndex()->props.headersEncrypted);
	}
	// from memory (an archive inside an archive)
	auto nested = Open(L"nested.zip", st);
	int depth = 0;
	for (; nested; ++depth)
	{
		uint32_t inner = None32;
		for (const Entry& e : nested->GetIndex()->Entries()) if (ContentFromName(e.name) == Content::Archive) inner = e.index;
		if (inner == None32) break;
		Bytes bytes;
		ExtractOptions o;
		o.maxBytes = 1 << 20;
		CHECK(nested->ExtractToMemory(inner, o, bytes, st));
		Input in;
		in.memory = VirtualFile::MakeBytes(std::move(bytes), false);
		in.path = L"inner.zip";
		nested = Reader::Open(in, OpenOptions(), st);
		CHECK(nested != nullptr);
	}
	CHECK_EQ(depth, 7);
}

static void TestVolumes()
{
	// a part that is missing, and a part that is not the first
	Status st;
	const std::wstring dir = g_dir + L"\\parts";
	::CreateDirectoryW(dir.c_str(), nullptr);
	for (const wchar_t* v : { L"4", L"5" })
	{
		const std::wstring base = std::wstring(L"rar") + v + L"-volume.part";
		for (const wchar_t* n : { L"1", L"2" }) ::CopyFileW((g_dir + L"\\" + base + n + L".rar").c_str(), (dir + L"\\" + base + n + L".rar").c_str(), FALSE);
		auto r = Open(L"parts\\" + base + L"1.rar", st);
		CHECK_NAMED(base, r && !r->GetIndex()->props.warnings.empty());
		if (r)
		{
			std::string text;
			CHECK_NAMED(base, !Read(*r, L"data/numbers.csv", text, st) && (st.error == Error::VolumeMissing || st.error == Error::EntryNotFound));
			if (st.error != Error::VolumeMissing) printf("   %s: %d %s\n", Utf8(base).c_str(), static_cast<int>(st.error), Utf8(st.detail).c_str());
		}
		auto second = Open(L"parts\\" + base + L"2.rar", st);
		CHECK_NAMED(base, !second && st.error == Error::VolumeMissing);
		if (second || st.error != Error::VolumeMissing) printf("   %s second: %d %s\n", Utf8(base).c_str(), static_cast<int>(st.error), Utf8(st.detail).c_str());
	}
}

// ================================================================================================ hostile

static void TestHostile()
{
	Status st;
	std::string text;
	CHECK(!Open(L"zero.zip", st) && st.error == Error::Empty);
	CHECK(!Open(L"text.zip", st) && st.error == Error::NotArchive);
	CHECK(!Open(L"no such file.zip", st) && st.error == Error::NotFound);
	for (const wchar_t* n : { L"random.7z", L"random.rar", L"random4.rar", L"truncated.7z" })
	{
		auto r = Open(n, st);
		CHECK_NAMED(n, r ? !r->GetIndex()->props.warnings.empty() : (st.error == Error::Corrupt || st.error == Error::Truncated || st.error == Error::NotArchive));
		if (!r) printf("   %s: %s\n", Utf8(n).c_str(), Utf8(st.detail).c_str());
	}
	// what is left of a truncated archive is shown, with a warning
	for (const wchar_t* n : { L"truncated.zip", L"truncated.rar" })
	{
		auto r = Open(n, st);
		CHECK_NAMED(n, r && !r->GetIndex()->props.warnings.empty() && r->GetIndex()->FileCount() > 0);
		if (r) CHECK_NAMED(n, !Read(*r, L"data/numbers.csv", text, st) && text.empty());
	}
	auto prefix = Open(L"prefix.zip", st);
	CHECK(prefix && Read(*prefix, L"readme.txt", text, st));
	CHECK(!Open(L"header-bomb.7z", st) && st.error == Error::LimitExceeded);
	CHECK(!Open(L"header-ok-size.7z", st) && st.error == Error::Corrupt);
	auto bad = Open(L"badcrc.zip", st);
	CHECK(bad && !Read(*bad, L"src/main.cpp", text, st) && st.error == Error::Corrupt && text.empty());
	CHECK(bad && Read(*bad, L"readme.txt", text, st));        // the other entries are still fine

	auto bomb = Open(L"bomb.zip", st);
	CHECK(bomb && !Read(*bomb, L"zeros.txt", text, st) && st.error == Error::LimitExceeded);
	CHECK(bomb && Read(*bomb, L"small.txt", text, st) && text == "small");
	// the declared size lies: the output stops at the declared size, whatever the limit is
	auto lying = Open(L"lying.zip", st);
	const size_t before = PrivateMB();
	CHECK(lying && !Read(*lying, L"liar.txt", text, st) && (st.error == Error::LimitExceeded || st.error == Error::Corrupt) && text.empty());
	CHECK(PrivateMB() <= before + 8);

	Limits few;
	few.maxEntries = 5;
	CHECK(!Open(L"sample.zip", st, nullptr, few) && st.error == Error::LimitExceeded);
	CHECK(!Open(L"rar5.rar", st, nullptr, few) && st.error == Error::LimitExceeded);
	Limits tight;
	tight.maxDictionaryBytes = 1 << 10;
	auto dictionary = Open(L"solid.7z", st, nullptr, tight);
	CHECK(dictionary && !Read(*dictionary, L"readme.txt", text, st) && st.error == Error::LimitExceeded);

	// names: nothing but text. Every folder and entry stays below the virtual root
	auto names = Open(L"hostile-names.zip", st);
	CHECK(names != nullptr);
	if (names)
	{
		const Index& index = *names->GetIndex();
		int unsafe = 0;
		uint32_t deepest = 0;
		for (const Entry& e : index.Entries())
		{
			if (e.Has(UnsafeName)) ++unsafe;
			CHECK(index.IsInside(e.parent, 0));
			CHECK(e.name.find_first_of(L"\x01\x1f\x202E") == std::wstring::npos);
			uint32_t d = 0;
			for (uint32_t f = e.parent; f != 0; f = index.Folders()[f].parent) ++d;
			deepest = (std::max)(deepest, d);
			std::string content;
			CHECK(names->GetIndex()->PositionOf(e.index) != None32);
		}
		CHECK(unsafe >= 12);
		CHECK_EQ(deepest, Limits().maxPathDepth);
		CHECK(index.FindFolder(L"../..") != None32);          // an ordinary folder of the list, called ".."
		// the path of a document never contains anything of the hostile name but harmless characters
		for (const Entry& e : index.Entries())
		{
			const std::wstring path = VirtualFile::MakeDocPath(L"C:\\x\\a.zip", 1, e.index, e.name);
			const std::wstring file = path.substr(path.find_last_of(L'\\') + 1);
			CHECK(VirtualFile::Is(path.c_str()) && !file.empty() && file.find_first_of(L"/:*?\"<>|") == std::wstring::npos && file != L".." && file.size() <= 100);
			const HANDLE h = ::CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
			CHECK(h == INVALID_HANDLE_VALUE);                 // Windows cannot create such a file
			if (h != INVALID_HANDLE_VALUE) ::CloseHandle(h);
		}
	}
	auto links = Open(L"links.zip", st);
	CHECK(links != nullptr);
	if (links)
	{
		const Index& index = *links->GetIndex();
		CHECK(index.At(index.PositionOf(FindEntry(index, L"link-to-passwd"))).Has(Link));
		CHECK(index.At(index.PositionOf(FindEntry(index, L"device"))).Has(Special));
		CHECK(!index.At(index.PositionOf(FindEntry(index, L"real.txt"))).Has(Link));
		CHECK(Read(*links, L"link-to-passwd", text, st) && text == "../../../etc/passwd");   // its own bytes, never the target
	}
	auto duplicate = Open(L"duplicate.zip", st);
	CHECK(duplicate != nullptr);
	if (duplicate)
	{
		const Index& index = *duplicate->GetIndex();
		std::vector<uint32_t> same;
		for (const Entry& e : index.Entries()) if (e.name == L"same.txt") same.push_back(e.index);
		CHECK_EQ(same.size(), 2u);
		ExtractOptions o;
		o.maxBytes = 100;
		Bytes first, second;
		CHECK(same.size() == 2 && duplicate->ExtractToMemory(same[0], o, first, st) && duplicate->ExtractToMemory(same[1], o, second, st));
		CHECK(first.size() == 5 && second.size() == 7);
		CHECK(FindEntry(index, L"Case.txt") != FindEntry(index, L"case.txt"));
		CHECK_EQ(index.FolderCount(), 2u);
		CHECK_EQ(ListFolder(index, 0, true).size(), 7u);
	}
}

static void TestChangedAndCancelled()
{
	Status st;
	std::string text;
	const std::wstring copy = g_dir + L"\\changing.zip";
	::CopyFileW((g_dir + L"\\sample.zip").c_str(), copy.c_str(), FALSE);
	auto r = Open(L"changing.zip", st);
	CHECK(r && Read(*r, L"readme.txt", text, st));
	// the archive is not held open: another program can replace it at any time
	CHECK(::MoveFileExW(copy.c_str(), (copy + L".moved").c_str(), MOVEFILE_REPLACE_EXISTING));
	CHECK(r && !r->IsUnchanged());
	CHECK(r && !Read(*r, L"readme.txt", text, st) && st.error == Error::Changed);
	::CopyFileW((g_dir + L"\\stored.zip").c_str(), copy.c_str(), FALSE);
	CHECK(r && !Read(*r, L"readme.txt", text, st) && st.error == Error::Changed);
	r = Open(L"changing.zip", st);
	CHECK(r && Read(*r, L"readme.txt", text, st));
	// locked by another program
	const HANDLE lock = ::CreateFileW(copy.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
	CHECK(!Open(L"changing.zip", st) && st.error == Error::AccessDenied);
	::CloseHandle(lock);

	auto cancel = std::make_shared<std::atomic<bool>>(true);
	CHECK(!Open(L"sample.zip", st, nullptr, Limits(), cancel) && st.error == Error::Cancelled);
	auto bomb = Open(L"bomb.zip", st);
	if (bomb)
	{
		// cancelled while it runs
		cancel->store(false);
		ExtractOptions o;
		o.maxBytes = 1ull << 30;
		o.cancel = cancel;
		uint64_t seen = 0;
		Status s;
		const bool ok = bomb->Extract(FindEntry(*bomb->GetIndex(), L"zeros.txt"), [&](const void*, size_t n) { seen += n; if (seen > 1 << 20) cancel->store(true); return true; }, o, s);
		CHECK(!ok && s.error == Error::Cancelled && seen < 64 << 20);
		// the receiver fails (disk full)
		Status f;
		o.cancel = nullptr;
		CHECK(!bomb->Extract(FindEntry(*bomb->GetIndex(), L"zeros.txt"), [](const void*, size_t) { return false; }, o, f) && f.error == Error::TempFailed);
	}
	// several threads: one entry at a time, all get the right bytes
	auto shared = Open(L"solid.7z", st);
	std::atomic<int> good{ 0 };
	std::vector<std::thread> threads;
	for (int i = 0; i < 4; ++i) threads.emplace_back([&, i] { for (int k = 0; k < 5; ++k) { std::string s; Status t; if (Read(*shared, (i + k) & 1 ? L"readme.txt" : L"deep/a/b/c/d/e/f/g/leaf.txt", s, t) && (s == "leaf\n" || s.compare(0, 9, "Synthetic") == 0)) ++good; } });
	for (auto& t : threads) t.join();
	CHECK_EQ(good.load(), 20);
}

// ================================================================================================ virtual files

static VirtualFile::FilePtr MakeFile(const std::wstring& archive, uint32_t index, size_t size, bool encrypted = false)
{
	auto f = std::make_shared<VirtualFile::File>();
	f->docPath = VirtualFile::MakeDocPath(archive, 1, index, L"name.txt");
	f->name = L"name.txt";
	f->innerPath = L"dir/name.txt";
	f->archivePath = archive;
	f->archiveDisplay = archive;
	f->bytes = VirtualFile::MakeBytes(Bytes(size, 'x'), encrypted);
	f->size = size;
	f->encrypted = encrypted;
	return f;
}

static void TestVirtualFiles()
{
	using namespace VirtualFile;
	CHECK(!Is(L"C:\\a\\b.txt") && !Is(L"") && !Is(nullptr) && Is(L"C:\\a.zip|1-2\\b.txt"));
	CHECK_EQ(MakeDocPath(L"C:\\a.zip", 3, 7, L"a/b:c.txt"), std::wstring(L"C:\\a.zip|3-7\\a_b_c.txt"));
	CHECK_EQ(MakeDocPath(L"C:\\a.zip", 3, 7, L"..."), std::wstring(L"C:\\a.zip|3-7\\_"));
	{
		FilePtr f = MakeFile(L"C:\\a.zip", 1, 10);
		Register(f);
		CHECK(Find(f->docPath.c_str()) == f);
		CHECK_EQ(DisplayPath(f->docPath.c_str()), std::wstring(L"C:\\a.zip!/dir/name.txt"));
		const std::wstring path = f->docPath;
		f.reset();
		CHECK(!Find(path.c_str()));                           // nobody holds it: gone
		CHECK_EQ(DisplayPath(L"C:\\x.txt"), std::wstring(L"C:\\x.txt"));
	}
	Cache& cache = Cache::Instance();
	cache.SetLimits(1000, 0);
	for (uint32_t i = 0; i < 5; ++i) cache.Put(MakeFile(L"C:\\a.zip", i, 300));
	CHECK_EQ(cache.Count(), 3u);
	CHECK(cache.MemoryBytes() <= 1000);
	CHECK(!cache.Get(MakeDocPath(L"C:\\a.zip", 1, 0, L"name.txt")) && cache.Get(MakeDocPath(L"C:\\a.zip", 1, 2, L"name.txt")));
	cache.Put(MakeFile(L"C:\\a.zip", 9, 300));                // 2 was used last: 3 goes
	CHECK(cache.Get(MakeDocPath(L"C:\\a.zip", 1, 2, L"name.txt")) && !cache.Get(MakeDocPath(L"C:\\a.zip", 1, 3, L"name.txt")));
	CHECK(!cache.Get(MakeDocPath(L"C:\\a.zip", 2, 2, L"name.txt")));   // another generation
	cache.Put(MakeFile(L"C:\\a.zip", 9, 300));
	CHECK_EQ(cache.Count(), 3u);                              // the same entry is not kept twice
	cache.Put(MakeFile(L"C:\\b.zip", 1, 5000));
	CHECK(!cache.Get(MakeDocPath(L"C:\\b.zip", 1, 1, L"name.txt")));   // larger than the whole cache
	cache.Put(MakeFile(L"C:\\b.zip", 1, 5, true));
	CHECK(!cache.Get(MakeDocPath(L"C:\\b.zip", 1, 1, L"name.txt")));   // protected entries are never kept
	cache.Put(MakeFile(L"C:\\a.zip|1-2\\in.zip", 1, 10));
	cache.Put(MakeFile(L"C:\\other.zip", 1, 10));
	cache.RemoveArchive(L"c:\\A.zip");
	CHECK_EQ(cache.Count(), 1u);                              // nested entries went with their archive
	cache.Clear();
	CHECK_EQ(cache.Count(), 0u);

	// temporary files
	const std::wstring root = g_dir + L"\\temp root";
	Temp::SetRoot(root);
	::CreateDirectoryW(root.c_str(), nullptr);
	const std::wstring stale = root + L"\\s-0123456789abcdef0123456789abcdef";
	::CreateDirectoryW(stale.c_str(), nullptr);
	const HANDLE left = ::CreateFileW((stale + L"\\left.mp4").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
	::CloseHandle(left);
	// made a moment ago, without a lock: it could belong to a VinaText that is just starting
	CHECK_EQ(Temp::CleanStale(), 0);
	const HANDLE folder = ::CreateFileW(stale.c_str(), FILE_WRITE_ATTRIBUTES, 7, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
	FILETIME old = { 0, 0x01D00000 };
	::SetFileTime(folder, &old, nullptr, nullptr);
	::CloseHandle(folder);
	Status st;
	std::shared_ptr<TempFile> t = TempFile::Create(L".MP4", 1000, st);
	CHECK(t && st.Ok());
	CHECK(::GetFileAttributesW(stale.c_str()) == INVALID_FILE_ATTRIBUTES);   // cleaned when the first file was needed
	if (t)
	{
		CHECK(t->Write("hello", 5) && t->Finish());
		CHECK(t->Path().find(root) == 0 && ExtensionOf(t->Path()) == L".mp4" && t->Size() == 5);
		CHECK_EQ(Temp::BytesOnDisk(), 5ull);
		const DWORD a = ::GetFileAttributesW(t->Path().c_str());
		CHECK(a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_TEMPORARY));
		// a second VinaText starts: the folder in use stays
		CHECK_EQ(Temp::CleanStale(), 0);
		const std::wstring path = t->Path();
		t.reset();
		CHECK(::GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES);
		CHECK_EQ(Temp::BytesOnDisk(), 0ull);
	}
	for (const wchar_t* e : { L".exe", L".bat", L"", L".lnk", L".mp4\\..\\x", L".docx" })
	{
		auto x = TempFile::Create(e, 0, st);
		CHECK_NAMED(e, x && ExtensionOf(x->Path()) == L".tmp");
	}
	CHECK(!TempFile::Create(L".mp4", UINT64_MAX / 2, st) && st.error == Error::TempFailed);
	// what happens on the disk when the folder is a link to another place: nothing
	Temp::Shutdown();
	CHECK(::GetFileAttributesW(root.c_str()) == INVALID_FILE_ATTRIBUTES);
	Temp::SetRoot(L"");
}

// ================================================================================================ fuzzing, figures

// damaged copies of every format: whatever happens, no crash, no hang, no more memory than the limits allow
static void Fuzz(int rounds)
{
	std::mt19937 random(20261214);
	const wchar_t* const names[] = { L"sample.zip", L"lzma.zip", L"xz.zip", L"ppmd.zip", L"zipcrypto.zip", L"aes256.zip", L"plain.7z", L"solid.7z", L"ppmd.7z", L"bcj.7z", L"bzip2.7z",
		L"encrypted.7z", L"encrypted-headers.7z", L"rar4.rar", L"rar4-solid.rar", L"rar4-encrypted-headers.rar", L"rar5.rar", L"rar5-solid.rar", L"rar5-encrypted.rar", L"hostile-names.zip", L"links.zip", L"zip64.zip" };
	const SecretPtr pass = Password(L"test-pass");
	Limits limits;
	limits.maxDictionaryBytes = 64 << 20;
	limits.maxHeaderBytes = 16 << 20;
	limits.maxEntries = 10000;
	int opened = 0, entries = 0, failed = 0;
	double slowest = 0;
	for (const wchar_t* name : names)
	{
		Bytes original;
		{
			const HANDLE h = ::CreateFileW((g_dir + L"\\" + name).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
			original.resize(::GetFileSize(h, nullptr));
			DWORD n = 0;
			(void)::ReadFile(h, original.data(), static_cast<DWORD>(original.size()), &n, nullptr);
			::CloseHandle(h);
		}
		for (int i = 0; i < rounds; ++i)
		{
			Bytes b = original;
			const int changes = 1 + static_cast<int>(random() % 12);
			for (int c = 0; c < changes; ++c)
			{
				// the structures are at the start and at the end
				const size_t size = b.size();
				const size_t window = (std::min)(size, static_cast<size_t>(600));
				const size_t at = random() % 3 == 0 ? random() % size : random() % 2 ? random() % window : size - 1 - random() % window;
				switch (random() % 5)
				{
				case 0: b[at] = static_cast<uint8_t>(random()); break;
				case 1: b[at] = static_cast<uint8_t>(b[at] ^ (1u << (random() % 8))); break;
				case 2: b[at] = 0xFF; break;
				case 3: b[at] = 0; break;
				default: if (random() % 4 == 0) b.resize(at + 1); else for (size_t k = at; k < (std::min)(size, at + 8); ++k) b[k] = static_cast<uint8_t>(random()); break;
				}
			}
			// 7z: the checksum of the header must fit, or nothing behind it is ever reached
			if (b.size() > 64 && DetectKind(b.data(), b.size()) == Kind::SevenZip)
			{
				auto crc = [](const uint8_t* p, size_t n) { uint32_t v = ~0u; while (n--) { v ^= *p++; for (int k = 0; k < 8; ++k) v = (v >> 1) ^ (0xEDB88320u & (0u - (v & 1))); } return ~v; };
				const SevenZipStart s = ReadSevenZipStart(b.data());
				if (s.headerOffset < b.size() && s.headerSize < b.size() && 32 + s.headerOffset + s.headerSize <= b.size())
				{
					const uint32_t v = crc(b.data() + 32 + s.headerOffset, static_cast<size_t>(s.headerSize));
					memcpy(b.data() + 28, &v, 4);
				}
				const uint32_t v = crc(b.data() + 12, 20);
				memcpy(b.data() + 8, &v, 4);
			}
			const auto t = Now();
			Input in;
			in.path = name;
			in.memory = VirtualFile::MakeBytes(std::move(b), false);
			OpenOptions o;
			o.limits = limits;
			o.password = pass;
			Status st;
			auto r = Reader::Open(in, o, st);
			if (!r) { ++failed; CHECK(!st.Ok() && !st.detail.empty()); }
			else
			{
				++opened;
				int n = 0;
				for (const Entry& e : r->GetIndex()->Entries())
				{
					if (e.Has(IsFolder) || ++n > 6) continue;
					ExtractOptions x;
					x.maxBytes = 1 << 20;
					x.password = pass;
					Bytes out;
					Status s;
					const bool ok = r->ExtractToMemory(e.index, x, out, s);
					++entries;
					if (ok ? out.size() > x.maxBytes : (s.Ok() || !out.empty())) { ++g_failed; printf("FAIL fuzz %s round %d entry %u\n", Utf8(name).c_str(), i, e.index); }
				}
			}
			slowest = (std::max)(slowest, Ms(t));
		}
	}
	CHECK(slowest < 20000);
	CHECK(opened > 0 && failed > 0);
	printf("fuzz: %d damaged archives (%d still opened, %d entries read), slowest %.0f ms, peak memory %zu MB\n", opened + failed, opened, entries, slowest, PeakMB());
}

static void Figures(bool large)
{
	Status st;
	auto measure = [&](const wchar_t* name, const wchar_t* first, const wchar_t* last)
	{
		auto t = Now();
		auto r = Open(name, st);
		const double open = Ms(t);
		if (!r) return;
		std::string text;
		t = Now();
		Read(*r, first, text, st);
		const double early = Ms(t);
		t = Now();
		Read(*r, last, text, st);
		printf("figures: %-16s open and list %6.2f ms, first entry %6.2f ms, last entry %6.2f ms\n", Utf8(name).c_str(), open, early, Ms(t));
	};
	measure(L"sample.zip", L"readme.txt", L"deep/a/b/c/d/e/f/g/leaf.txt");
	measure(L"plain.7z", L"readme.txt", L"src/util/helper.h");
	measure(L"solid.7z", L"readme.txt", L"src/util/helper.h");
	measure(L"rar5.rar", L"readme.txt", L"src/util/helper.h");
	measure(L"rar5-solid.rar", L"readme.txt", L"src/util/helper.h");
	if (!large) return;
	const size_t before = PrivateMB();
	auto t = Now();
	auto r = Open(L"many.zip", st);
	const double open = Ms(t);
	CHECK(r && r->GetIndex()->FileCount() == 200000);
	if (!r) return;
	const Index& index = *r->GetIndex();
	printf("figures: 200,000 entries: open and list %.0f ms, index %zu MB, process +%zu MB\n", open, index.MemoryBytes() >> 20, PrivateMB() - before);
	Query q;
	t = Now(); SearchResult all = Search(index, q); const double list = Ms(t);
	CHECK(all.truncated || all.rows.size() >= 200000);
	q.text = L"file1999"; t = Now(); const SearchResult some = Search(index, q); const double find = Ms(t);
	CHECK_EQ(some.rows.size(), 100u);
	q.text = L"folder39*/sub1*/*9.txt"; t = Now(); Search(index, q); const double path = Ms(t);
	t = Now(); SortRows(index, all.rows, SortOrder()); const double byName = Ms(t);
	SortOrder o; o.column = Column::Modified; t = Now(); SortRows(index, all.rows, o); const double byTime = Ms(t);
	printf("figures: 200,000 entries: list all %.0f ms, search name %.0f ms, search path %.0f ms, sort by name %.0f ms, by date %.0f ms\n", list, find, path, byName, byTime);
	auto cancel = std::make_shared<std::atomic<bool>>(true);
	CHECK(Search(index, q, cancel).cancelled && !SortRows(index, all.rows, SortOrder(), cancel));
	auto big = Open(L"large.zip", st);
	if (!big) return;
	ExtractOptions x;
	x.maxBytes = 1ull << 30;
	uint64_t n = 0;
	const size_t memory = PrivateMB();
	size_t most = memory;
	t = Now();
	CHECK(big->Extract(FindEntry(*big->GetIndex(), L"random.bin"), [&](const void*, size_t s) { n += s; most = (std::max)(most, PrivateMB()); return true; }, x, st));
	printf("figures: %llu MB entry: %.0f MB/s, %zu MB more memory while it streams\n", n >> 20, static_cast<double>(n >> 20) / (Ms(t) / 1000), most - memory);
	CHECK(most - memory < 40);
}

int wmain(int argc, wchar_t** argv)
{
	setvbuf(stdout, nullptr, _IONBF, 0);
	if (argc < 3) return 2;
	g_dir = argv[1];
	bool large = false;
	int fuzz = 0;
	for (int i = 3; i < argc; ++i) { if (!wcscmp(argv[i], L"--large")) large = true; else if (!wcscmp(argv[i], L"--fuzz") && i + 1 < argc) fuzz = _wtoi(argv[++i]); }
	TestCore();
	TestIndex();
	// a missing component is an error message, not a crash
	Backend::SetFolder(g_dir);
	Status st;
	CHECK(!Open(L"sample.zip", st) && st.error == Error::BackendMissing);
	CHECK(!Backend::IsLoaded());
	Backend::SetFolder(argv[2]);
	const auto t = Now();
	st = Status();
	CHECK(Backend::Load(st));
	printf("figures: VinaTextArchive.dll %s loaded in %.2f ms\n", Utf8(Backend::Version()).c_str(), Ms(t));
	CHECK_EQ(Backend::Version(), std::wstring(L"26.06"));
	TestFormats();
	TestVolumes();
	TestHostile();
	TestChangedAndCancelled();
	TestVirtualFiles();
	Figures(large);
	if (fuzz) Fuzz(fuzz);
	printf("%d passed, %d failed\n", g_passed, g_failed);
	return g_failed ? 1 : 0;
}
