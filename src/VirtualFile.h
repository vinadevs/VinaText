/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// An entry of an archive as a read-only document for the viewers of VinaText.
//
// Its document path looks like   D:\Files\Project.zip|3-17\main.cpp   : the '|' cannot be in a Windows file name, so the
// path names nothing on the disk. Reading it goes through this file; a save, rename or delete of that path that some
// command might still try can only fail. The content is in memory. Only what a component of Windows must read itself
// (audio and video) is a temporary file: random name, own folder that only the user may open, deleted when it is closed.

#include "ArchiveReader.h"
#include <list>
#include <map>

namespace VirtualFile
{
	using Archive::BytesPtr;

	// a decompressed entry on the disk, deleted with the last reference
	class TempFile
	{
	public:
		// extension: ".mp4"; anything but a known media extension becomes ".tmp"
		static std::shared_ptr<TempFile> Create(const std::wstring& extension, uint64_t expectedSize, Archive::Status& st);
		~TempFile();
		TempFile(const TempFile&) = delete;
		TempFile& operator=(const TempFile&) = delete;
		bool Write(const void* data, size_t size);
		bool Finish();                                  // closes the file: a viewer may open it now
		const std::wstring& Path() const { return m_path; }
		uint64_t Size() const { return m_size; }
	private:
		TempFile() {}
		std::wstring m_path;
		HANDLE m_handle = INVALID_HANDLE_VALUE;
		uint64_t m_size = 0;
	};

	// the temporary folder of this process ("" until the first file); the rest is for tests and the settings
	namespace Temp
	{
		std::wstring Root();                            // %TEMP%\VinaText-Archive
		int CleanStale();                               // folders left by a VinaText that ended unexpectedly; number removed
		uint64_t BytesOnDisk();                         // of this process
		void Shutdown();                                // deletes the folder of this process
		void SetRoot(const std::wstring& root);         // tests
	}

	// everything decompressed below one archive file, nested archives included (a chain of bombs ends here)
	struct Budget
	{
		std::atomic<uint64_t> used{ 0 };
		uint64_t limit = 0;
		bool Take(uint64_t n) { const uint64_t now = used.fetch_add(n) + n; if (now > limit || now < n) { used.fetch_sub(n); return false; } return true; }
	};
	using BudgetPtr = std::shared_ptr<Budget>;

	struct File
	{
		std::wstring docPath;          // the path of the document (see above)
		std::wstring name;             // "main.cpp", as shown
		std::wstring innerPath;        // "src/main.cpp"
		std::wstring archivePath;      // path of the archive document (a virtual path itself for a nested archive)
		std::wstring archiveDisplay;   // "D:\Files\Project.zip", "D:\Files\a.zip!/b.zip"
		BytesPtr bytes;                // the content, or
		std::shared_ptr<TempFile> temp;
		uint64_t size = 0;
		FILETIME modified = {};
		uint32_t archiveIndex = 0;
		uint32_t depth = 1;            // 1: in an archive on the disk, 2: in an archive inside it
		bool encrypted = false;
		BudgetPtr budget;
		std::wstring DisplayPath() const { return archiveDisplay + L"!/" + innerPath; }
	};
	using FilePtr = std::shared_ptr<const File>;

	// true for the document path of an archive entry. Cheap: called wherever a document path is used as a file
	inline bool Is(const wchar_t* path) { return path && wcschr(path, L'|') != nullptr; }
	std::wstring MakeDocPath(const std::wstring& archivePath, uint32_t generation, uint32_t archiveIndex, const std::wstring& name);
	BytesPtr MakeBytes(Archive::Bytes&& bytes, bool clearWhenFreed);

	// documents find the content by the path while somebody holds the File (a document, the cache)
	void Register(const FilePtr& file);
	FilePtr Find(const wchar_t* docPath);
	std::wstring DisplayPath(const wchar_t* docPath);   // "D:\Files\Project.zip!/src/main.cpp"; other paths as they are

	// recently used entries, so that going back to one does not decompress it again. Entries that were encrypted are
	// never kept. The key contains the generation of the archive: after a change nothing old is found
	class Cache
	{
	public:
		static Cache& Instance();
		void SetLimits(uint64_t memoryBytes, uint64_t diskBytes);
		FilePtr Get(const std::wstring& docPath);
		void Put(const FilePtr& file);
		void RemoveArchive(const std::wstring& archivePath);   // and everything nested in it
		void Clear();
		uint64_t MemoryBytes() const;
		uint64_t DiskBytes() const;
		size_t Count() const;
	private:
		void Trim(std::vector<FilePtr>& dropped);
		mutable std::mutex m_mutex;
		std::list<FilePtr> m_files;    // most recently used first
		uint64_t m_memoryLimit = 128ull * 1024 * 1024, m_diskLimit = 1024ull * 1024 * 1024;
	};
}
