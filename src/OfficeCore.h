/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// Office document viewer, core: the package of a .docx / .xlsx / .pptx file (a ZIP archive, Open Packaging
// Conventions) and its XML parts, read with limits. No MFC and no window: tests/office builds these files alone.
//
//   OfficeCore     : file checks, ZIP package (miniz, reading only), content types, relationships, XML (XmlLite)
//   OfficeWord     : Word document -> sanitized HTML (shown by WebView2)
//   OfficeExcel    : Excel workbook -> sparse cell model, number formats
//   OfficeSlides   : PowerPoint presentation -> slide model
//   OfficeRender   : slide model -> bitmap (Direct2D, DirectWrite, WIC)
//   COfficeDoc/View: the document tab (VinaText)
//
// Every file is untrusted: nothing in it is run (macros, scripts, OLE objects, external data), nothing is fetched
// from the network, the file is never written. Every size read from the file is checked against Limits.

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace Office
{
	enum class Kind { Unknown = 0, Word = 1, Excel = 2, PowerPoint = 3 };

	enum class Error
	{
		None = 0,
		NotFound,          // the file does not exist
		AccessDenied,      // no permission, or locked by another program
		ReadFailed,        // other I/O error
		FileTooLarge,      // above Limits::maxFileBytes
		Empty,             // zero bytes
		NotPackage,        // not a ZIP package (and not a known Office format)
		LegacyFormat,      // .doc, .xls, .ppt (binary formats): not supported
		Encrypted,         // password-protected (an OLE container with an EncryptedPackage stream)
		Corrupt,           // damaged ZIP or XML
		MissingPart,       // a part the document needs is not in the package
		WrongKind,         // e.g. a .docx whose main part is a workbook
		LimitExceeded,     // a safety limit (size, ratio, entries, nesting, nodes)
		Cancelled,
		OutOfMemory,
	};

	struct Status
	{
		Error error = Error::None;
		std::wstring detail;   // English, shown to the user (no paths of the computer)
		bool Ok() const { return error == Error::None; }
		void Set(Error e, const std::wstring& d) { if (error == Error::None) { error = e; detail = d; } }
	};

	// safety limits (checked while reading; the defaults suit documents far larger than usual ones)
	struct Limits
	{
		uint64_t maxFileBytes = 512ull * 1024 * 1024;      // the file itself
		uint64_t maxPartBytes = 256ull * 1024 * 1024;      // one part, uncompressed
		uint64_t maxTotalBytes = 2048ull * 1024 * 1024;    // all parts read from one document, uncompressed
		uint32_t maxEntries = 50000;                       // files in the ZIP archive
		uint32_t maxRatio = 1000;                          // uncompressed / compressed size of a part above 1 MB
		uint32_t maxXmlDepth = 256;                        // element nesting
		uint64_t maxXmlNodes = 6000000;                    // elements of one part (kept in memory)
		uint64_t maxImagePixels = 100ull * 1000 * 1000;    // decoded picture
		uint32_t maxImageSide = 32768;
		uint32_t maxSheets = 4096;
		uint32_t maxSlides = 10000;
		uint64_t maxCells = 5ull * 1000 * 1000;            // cells of one worksheet (about 32 bytes each)
		uint32_t maxSharedStrings = 10 * 1000 * 1000;
		uint32_t maxRow = 1048576;                         // Excel's grid
		uint32_t maxColumn = 16384;
	};

	using CancelFlag = std::shared_ptr<std::atomic<bool>>;
	inline bool IsCancelled(const CancelFlag& c) { return c && c->load(std::memory_order_relaxed); }

	// ---- files
	enum class Container { Empty, Zip, Cfb, Other };
	Container DetectContainer(const void* head, size_t size);
	Kind KindFromPath(const std::wstring& path);            // .docx .dotx | .xlsx .xltx | .pptx .potx .ppsx
	Kind LegacyKindFromPath(const std::wstring& path);      // .doc .dot | .xls .xlt | .ppt .pot .pps
	bool IsSupportedPath(const std::wstring& path);
	const wchar_t* KindName(Kind kind);                     // "Word document", ...
	// an OLE compound file (CFB) holding a stream of this name (UTF-16 directory entries)
	bool CfbHasStream(const std::string& bytes, const wchar_t* name);
	// reads the file (shared: other programs may read and write it meanwhile); never writes
	bool ReadWholeFile(const std::wstring& path, uint64_t maxBytes, std::string& out, Status& st, FILETIME* pWriteTime = nullptr);

	// ---- text
	std::string ToUtf8(const std::wstring& s);
	std::wstring FromUtf8(const std::string& s);
	std::string HtmlEscape(const std::wstring& s);
	std::wstring Lower(std::wstring s);
	std::wstring Trim(const std::wstring& s);

	// ---- XML (XmlLite: no DTD, no external entities)
	struct XmlNode
	{
		std::wstring name;                                              // local name
		std::vector<std::pair<std::wstring, std::wstring>> attrs;       // local name; "r:" + name in the relationships namespace
		std::wstring text;                                              // character data directly inside
		std::vector<XmlNode*> children;
		const wchar_t* Attr(const wchar_t* key) const;                  // nullptr: missing
		std::wstring AttrOr(const wchar_t* key, const wchar_t* def = L"") const;
		int AttrInt(const wchar_t* key, int def = 0) const;
		long long AttrInt64(const wchar_t* key, long long def = 0) const;
		double AttrDouble(const wchar_t* key, double def = 0) const;
		bool AttrBool(const wchar_t* key, bool def) const;             // "1" "true" "on" / "0" "false" "off"
		const XmlNode* Child(const wchar_t* name) const;
		const XmlNode* Path(std::initializer_list<const wchar_t*> names) const;
		std::wstring AllText() const;                                   // text of the whole subtree
	};

	class XmlDocument
	{
	public:
		XmlNode* Root() const { return m_root; }
		size_t NodeCount() const { return m_nodes.size(); }
		XmlNode* NewNode() { m_nodes.emplace_back(); return &m_nodes.back(); }
		void SetRoot(XmlNode* p) { m_root = p; }
	private:
		std::deque<XmlNode> m_nodes;
		XmlNode* m_root = nullptr;
	};

	// whole part as a tree (mc:AlternateContent: the first Choice is kept, Fallback dropped)
	bool ParseXml(const std::string& bytes, XmlDocument& doc, const Limits& limits, Status& st, const CancelFlag& cancel = nullptr);

	// streaming reader for large parts (worksheets): elements and text, local names
	class XmlStream
	{
	public:
		enum Event { Start, End, Text, Done, Failed };
		XmlStream(const std::string& bytes, const Limits& limits);
		~XmlStream();
		Event Next();                                       // Start of an empty element is followed by its End
		const std::wstring& Name() const { return m_name; }
		const std::wstring& Value() const { return m_value; } // Text
		const std::vector<std::pair<std::wstring, std::wstring>>& Attrs() const { return m_attrs; }
		const wchar_t* Attr(const wchar_t* key) const;
		int Depth() const { return m_depth; }
		const std::wstring& ErrorText() const { return m_error; }
	private:
		struct Impl;
		std::unique_ptr<Impl> m_impl;
		std::wstring m_name, m_value, m_error;
		std::vector<std::pair<std::wstring, std::wstring>> m_attrs;
		std::vector<std::wstring> m_stack;
		bool m_pendingEnd = false;
		int m_depth = 0;
		uint32_t m_maxDepth = 256;
	};

	// ---- package
	struct Relationship
	{
		std::string id;
		std::string type;       // the last segment of the type URI: "image", "hyperlink", "officeDocument", ...
		std::string target;     // part name (no leading '/'), or the address when external
		bool external = false;
	};

	class Package
	{
	public:
		// the ZIP directory is checked (entries, names, sizes, ratios); bytes is kept (compressed), parts are inflated on demand
		static std::shared_ptr<Package> Open(std::string bytes, const Limits& limits, Status& st);
		~Package();
		Package(const Package&) = delete;
		Package& operator=(const Package&) = delete;

		bool Exists(const std::string& part) const;
		// inflates a part (thread-safe); maxBytes 0: Limits::maxPartBytes
		bool Read(const std::string& part, std::string& out, Status& st, uint64_t maxBytes = 0);
		bool ReadXml(const std::string& part, XmlDocument& doc, Status& st, const CancelFlag& cancel = nullptr);
		std::string ContentType(const std::string& part) const;
		std::vector<Relationship> Relationships(const std::string& sourcePart);     // "" = the package
		bool FindRelationship(const std::string& sourcePart, const std::string& id, Relationship& out);
		std::vector<Relationship> RelationshipsOfType(const std::string& sourcePart, const char* type);
		std::string MainPart() const { return m_main; }
		Kind MainKind() const { return m_kind; }
		bool HasMacros() const { return m_bMacros; }
		bool HasSignature() const { return m_bSignature; }
		const std::vector<std::string>& PartNames() const { return m_names; }
		uint64_t CompressedSize() const { return m_bytes.size(); }
		uint64_t BytesInflated() const { return m_nInflated; }
		const Limits& GetLimits() const { return m_limits; }
		int SuspiciousEntries() const { return m_nSuspicious; }   // names with "..", absolute paths, drives (ignored)

		// a target relative to the folder of sourcePart -> part name; "" when it leaves the package
		static std::string ResolveTarget(const std::string& sourcePart, const std::string& target);
		static std::string Normalize(const std::string& part);   // lower case, '/' only, no leading '/', %XX decoded

	private:
		Package() = default;
		struct Zip;
		std::unique_ptr<Zip> m_zip;
		std::string m_bytes;
		Limits m_limits;
		std::map<std::string, unsigned> m_index;     // normalized name -> entry
		std::vector<std::string> m_names;            // as in the archive
		std::map<std::string, std::string> m_defaults, m_overrides;   // content types (extension / part)
		std::map<std::string, std::vector<Relationship>> m_rels;
		std::string m_main;
		Kind m_kind = Kind::Unknown;
		bool m_bMacros = false;
		bool m_bSignature = false;
		int m_nSuspicious = 0;
		std::atomic<uint64_t> m_nInflated{ 0 };
		mutable std::mutex m_mutex;
		bool LoadContentTypes(Status& st);
		bool LoadRelationships(const std::string& sourcePart, std::vector<Relationship>& out);
	};

	// checks a file before a tab is opened: exists, readable, size, container, encryption, kind.
	// On success the package is open (the bytes are read once).
	// path: only for its extension (messages); the content is in bytes
	std::shared_ptr<Package> OpenDocumentBytes(std::string&& bytes, const std::wstring& path, const Limits& limits, Status& st);
	std::shared_ptr<Package> OpenDocumentFile(const std::wstring& path, const Limits& limits, Status& st, FILETIME* pWriteTime = nullptr, uint64_t* pFileSize = nullptr);

	// ---- document properties (docProps/core.xml, app.xml): shown in Document Information only, never logged
	struct Properties
	{
		std::wstring title, subject, creator, lastModifiedBy, created, modified, application, company;
		int pages = -1, words = -1, slides = -1;    // as stored by the program that saved the file (-1: not stored)
	};
	Properties ReadProperties(Package& package);

	// ---- shared drawing helpers
	struct Rgba { uint8_t r = 0, g = 0, b = 0, a = 255; };
	bool ParseHexColor(const std::wstring& s, Rgba& out);   // "RRGGBB" or "AARRGGBB"
	std::string CssColor(const Rgba& c);
	// a theme (theme1.xml): color scheme and fonts, used by all three formats
	struct Theme
	{
		std::map<std::wstring, Rgba> colors;   // dk1 lt1 dk2 lt2 accent1..6 hlink folHlink
		std::wstring majorLatin = L"Calibri Light", minorLatin = L"Calibri", majorEastAsia, minorEastAsia;
		bool loaded = false;
	};
	Theme ReadTheme(Package& package, const std::string& themePart);
	// color modifiers of DrawingML (lumMod, lumOff, tint, shade, alpha) applied to a color
	Rgba ApplyColorTransforms(Rgba c, const XmlNode* colorNode);
	// Excel tint (-1..1)
	Rgba ApplyTint(Rgba c, double tint);

	// dimensions of a picture without decoding it (PNG, JPEG, GIF, BMP); false: unknown format
	bool ImageSize(const std::string& bytes, uint32_t& width, uint32_t& height);
	std::string ImageMimeType(const std::string& bytes);   // "" when not a web image format
}
