/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// Archive viewer, core: what an archive contains (.zip, .rar, .7z), read-only. No MFC and no window: tests/archive
// builds these files alone.
//
//   ArchiveCore      : kinds, errors, limits, names that are safe to show, the index (a virtual file system), search, sort
//   ArchiveReader    : VinaTextArchive.dll (the decoders of 7-Zip), loaded when the first archive is opened
//   VirtualFile      : one decompressed entry for the viewers: in memory, or a private temporary file; the cache
//   CArchiveDoc/View : the archive tab (VinaText)
//
// Every archive is untrusted. The names in it are only ever shown: no path on the disk is made from them. Nothing here
// can write an archive (the DLL has no encoder and no archive writer), and nothing in an archive is ever run.

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace Archive
{
	enum class Kind { Unknown = 0, Zip, Rar4, Rar5, SevenZip };

	enum class Error
	{
		None = 0,
		NotFound,             // the file does not exist
		AccessDenied,         // no permission, or locked by another program
		ReadFailed,           // other I/O error (a removable or network drive that went away)
		BackendMissing,       // VinaTextArchive.dll is missing or cannot be used
		Empty,                // a file of zero bytes
		NotArchive,           // not a ZIP, RAR or 7z file
		UnsupportedVersion,   // a feature of the format the backend does not know
		UnsupportedMethod,    // a compression or encryption method the backend does not know
		Corrupt,              // damaged headers, or an entry whose checksum is wrong
		Truncated,            // the file ends too early
		PasswordRequired,
		WrongPassword,
		VolumeMissing,        // another part of a multi-volume archive is needed
		Changed,              // the archive was changed by another program since it was opened
		LimitExceeded,        // a safety limit
		EntryNotFound,
		Cancelled,
		OutOfMemory,
		TempFailed,           // the temporary file could not be written
	};

	struct Status
	{
		Error error = Error::None;
		std::wstring detail;       // English, shown to the user (never a password, never a path of the computer)
		bool Ok() const { return error == Error::None; }
		void Set(Error e, const std::wstring& d) { if (error == Error::None) { error = e; detail = d; } }
	};
	const wchar_t* ErrorText(Error error);        // the default sentence

	using CancelFlag = std::shared_ptr<std::atomic<bool>>;
	inline bool IsCancelled(const CancelFlag& c) { return c && c->load(std::memory_order_relaxed); }

	// safety limits. The settings can lower or raise some of them, never above the Hard values.
	struct Limits
	{
		uint32_t maxEntries = 1000 * 1000;                     // entries of one archive
		uint32_t maxPathDepth = 128;                           // folders in one entry name; the rest stays in the name
		uint32_t maxPathLength = 32767;                        // characters of one entry name
		uint64_t maxHeaderBytes = 256ull * 1024 * 1024;        // decompressed 7z header
		uint64_t maxDictionaryBytes = 1536ull * 1024 * 1024;   // memory one decoder may ask for
		uint64_t maxEntryBytes = 64ull * 1024 * 1024;          // one entry decompressed into memory
		uint64_t maxTempBytes = 1024ull * 1024 * 1024;         // one entry decompressed into a temporary file
		uint64_t maxSkipBytes = 64ull * 1024 * 1024 * 1024;    // data a solid archive makes us decode before the entry
		uint32_t maxNestedDepth = 3;                           // archives inside archives
		uint64_t maxNestedTotalBytes = 4096ull * 1024 * 1024;  // everything decompressed below one archive file
	};
	namespace Hard
	{
		constexpr uint64_t EntryBytes = 1024ull * 1024 * 1024;
		constexpr uint64_t TempBytes = 8192ull * 1024 * 1024;
		constexpr uint32_t NestedDepth = 5;
		constexpr uint64_t MemoryCacheBytes = 1024ull * 1024 * 1024;
		constexpr uint64_t DiskCacheBytes = 16384ull * 1024 * 1024;
	}

	// ---- kinds
	Kind DetectKind(const void* head, size_t size);            // by content
	Kind KindFromPath(const std::wstring& path);               // .zip | .rar | .7z
	const wchar_t* KindName(Kind kind);                        // "ZIP archive", ...
	// the 32 bytes at the start of a 7z file, and the decompressed size of its header (the only part that is
	// decompressed to list the archive); false: the header is damaged; 0: the header is not packed
	struct SevenZipStart { uint64_t headerOffset = 0, headerSize = 0; bool valid = false; };
	SevenZipStart ReadSevenZipStart(const uint8_t* first32);
	bool SevenZipHeaderUnpackSize(const uint8_t* header, size_t size, uint64_t& unpackSize);
	// the memory of a method as the backend names it: "LZMA2:26", "BCJ LZMA:48m", "PPMD:o32:mem1g"; 0: not known
	uint64_t MethodMemory(const std::wstring& method);

	// ---- names
	enum NameFlags : uint32_t { NameTraversal = 1, NameAbsolute = 2, NameReserved = 4, NameControl = 8, NameStream = 16, NameTrailing = 32 };
	struct SafeName { std::wstring text; uint32_t flags = 0; };
	SafeName MakeDisplayName(const std::wstring& component);   // control and direction characters replaced; flags: why it would be unsafe as a path
	std::vector<std::wstring> SplitPath(const std::wstring& path, uint32_t maxDepth, bool& absolute);
	std::wstring ExtensionOf(const std::wstring& name);        // ".cpp" in lower case, or empty
	std::wstring Lower(std::wstring s);
	std::wstring FormatSize(uint64_t bytes);                   // "12.4 KB"
	std::wstring FormatCount(uint64_t n);                      // "12,345"
	std::wstring FormatTime(const FILETIME& t);                // local time, "2026-12-14 09:30"; empty for no time
	std::wstring FormatAttributes(uint32_t attributes);        // "RHSA"
	enum class Content { Folder, Text, Markdown, Image, Pdf, Word, Excel, PowerPoint, Audio, Video, Archive, Executable, Other };
	Content ContentFromName(const std::wstring& name);         // what the entry probably is (by extension)
	const wchar_t* ContentName(Content content);
	bool LooksBinary(const void* data, size_t size);
	// the beginning of a text for the preview pane: by the byte order mark, else UTF-8, else the ANSI code page; lines end
	// with \r\n, zeros and other control characters become spaces
	std::wstring DecodeText(const void* data, size_t size, size_t maxBytes);

	// ---- the index
	constexpr uint32_t None32 = 0xFFFFFFFFu;

	enum EntryFlags : uint32_t
	{
		HasSize = 1, HasPacked = 2, HasTime = 4, HasCrc = 8, HasAttributes = 16,
		Encrypted = 32, Solid = 64, Link = 128, Special = 256, SplitBefore = 512, SplitAfter = 1024, UnsafeName = 2048,
		IsFolder = 4096, AltStream = 8192, HasCreated = 16384
	};

	struct Entry
	{
		std::wstring name;             // the last part, as shown
		std::wstring extra;            // target of a link
		uint64_t size = 0, packed = 0; // valid with HasSize, HasPacked
		FILETIME modified = {}, created = {};
		uint32_t index = 0;            // in the archive: the stable id
		uint32_t parent = 0;           // folder id
		uint32_t flags = 0, nameFlags = 0;
		uint32_t crc = 0, attributes = 0;
		uint16_t method = 0;           // into the methods of the index
		bool Has(uint32_t f) const { return (flags & f) == f; }
	};

	struct Folder
	{
		std::wstring name;
		uint32_t parent = None32;      // None32: the root
		uint32_t entry = None32;       // the archive's own entry for this folder (None32: only implied by a path)
		std::vector<uint32_t> folders; // in name order once the index is complete
		std::vector<uint32_t> files;   // entry positions
		uint32_t totalFiles = 0, totalFolders = 0;   // below this folder
		uint64_t totalSize = 0;
	};

	struct Properties
	{
		Kind kind = Kind::Unknown;
		uint64_t fileSize = 0;         // all volumes read
		std::wstring method;           // as the backend reports it
		std::wstring comment;
		bool solid = false, solidKnown = false;
		bool headersEncrypted = false;
		bool multiVolume = false;
		uint32_t volumes = 1;
		uint32_t encryptedEntries = 0;
		std::vector<std::wstring> warnings;   // the archive opened, but something is wrong with it
	};

	// what the archive says about one entry (filled by the reader)
	struct RawEntry
	{
		std::wstring path;
		bool isFolder = false;
		Entry entry;                   // everything but name, parent
		std::wstring method;
	};

	class Index
	{
	public:
		Index();
		// building (one thread)
		void Add(const RawEntry& raw, const Limits& limits);
		void Finish();                 // totals, folder order
		// reading (any thread; nothing changes after Finish)
		const std::vector<Entry>& Entries() const { return m_entries; }
		const std::vector<Folder>& Folders() const { return m_folders; }
		const Entry& At(uint32_t position) const { return m_entries[position]; }
		const std::wstring& MethodOf(const Entry& e) const { return m_methods[e.method]; }
		uint32_t PositionOf(uint32_t archiveIndex) const;                     // None32: not there
		std::wstring FolderPath(uint32_t folder) const;                       // "src/main", empty for the root
		std::wstring PathOf(const Entry& e) const;                            // "src/main/a.cpp"
		uint32_t FindFolder(const std::wstring& path) const;                  // exact names; None32
		bool IsInside(uint32_t folder, uint32_t ancestor) const;
		uint64_t TotalSize() const { return m_folders[0].totalSize; }
		uint32_t FileCount() const { return m_folders[0].totalFiles; }
		uint32_t FolderCount() const { return static_cast<uint32_t>(m_folders.size()) - 1; }
		size_t MemoryBytes() const;
		Properties props;
	private:
		uint32_t ChildFolder(uint32_t parent, const std::wstring& name);
		std::vector<Entry> m_entries;
		std::vector<Folder> m_folders;
		std::vector<std::wstring> m_methods;
		std::unordered_map<std::wstring, uint16_t> m_methodIds;
		std::unordered_map<std::wstring, uint32_t> m_folderIds;   // "<parent>/<name>" (case matters)
		std::unordered_map<uint32_t, uint32_t> m_positions;       // only when the archive index is not the position
		bool m_bIdentity = true;
	};
	using IndexPtr = std::shared_ptr<const Index>;

	// ---- rows of the list: a folder or a file
	struct Row
	{
		uint32_t id = 0;               // folder id or entry position
		bool folder = false;
		bool operator==(const Row& o) const { return id == o.id && folder == o.folder; }
	};

	enum class Column { Name = 0, Type, Size, Packed, Ratio, Modified, Attributes, Encrypted, Crc, Location, Count };
	struct SortOrder { Column column = Column::Name; bool descending = false; };

	std::vector<Row> ListFolder(const Index& index, uint32_t folder, bool includeHidden);
	// folders first; names in natural order (file2 before file10); false: cancelled
	bool SortRows(const Index& index, std::vector<Row>& rows, SortOrder order, const CancelFlag& cancel = nullptr);

	enum class TypeFilter { All = 0, Folders, Text, Images, Documents, Media, Archives, Encrypted };
	struct Query
	{
		std::wstring text;             // "main", "*.cpp", "src/lib" (with / : compared with the whole path)
		bool matchCase = false;
		bool wholeArchive = true;      // false: below scope
		uint32_t scope = 0;
		TypeFilter filter = TypeFilter::All;
		bool includeHidden = true;
		size_t maxResults = 200000;
	};
	struct SearchResult { std::vector<Row> rows; bool truncated = false, cancelled = false; };
	SearchResult Search(const Index& index, const Query& query, const CancelFlag& cancel = nullptr);
	bool WildcardMatch(const wchar_t* pattern, const wchar_t* text);
	bool IsHidden(const Index& index, const Row& row);
	int Ratio(const Entry& e);         // saved percent 0..100; -1: not known
}
