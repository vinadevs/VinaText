/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

#include <atomic>
#include <functional>
#include <set>
#include <string>
#include <vector>

// Files read and written by Search in Files / Replace in Files.
// Loading keeps the exact text (no line ending conversion) and remembers the encoding, so that a file is
// written back byte for byte except for the replaced text. Nothing here touches a window: safe on worker threads.
namespace SearchFileText
{
	enum class TextEncoding { Utf8, Utf8Bom, Utf16LE, Utf16BE, Ansi };

	struct FileText
	{
		std::string utf8;                    // content as UTF-8, line endings unchanged
		TextEncoding encoding = TextEncoding::Utf8;
		UINT codePage = CP_UTF8;             // for TextEncoding::Ansi
		ULONGLONG size = 0;                  // on disk, when loaded (revision check before writing)
		FILETIME lastWrite = {};
		CString strDetectedCharset;           // what the encoding detection reported (diagnostics)
	};

	enum class LoadStatus { Ok, NotFound, ReadFailed, Binary, TooLarge, Undecodable };
	enum class SaveStatus { Ok, ChangedOnDisk, ReadOnly, Unencodable, WriteFailed };

	constexpr ULONGLONG DEFAULT_MAX_FILE_BYTES = 64ull * 1024 * 1024;

	// bGuessLegacyEncoding: an 8-bit file whose code page is not identified is read as Windows-1252 (search
	// only: reading can not damage the file). Replace in Files writes only files whose encoding was identified.
	LoadStatus Load(const CString& strPath, FileText& file, ULONGLONG maxBytes = DEFAULT_MAX_FILE_BYTES, bool bGuessLegacyEncoding = false);
	// Writes utf8 in the encoding of file. Refuses when the file changed on disk since Load. Atomic: the new
	// content goes to a temporary file in the same folder, which then replaces the original (attributes kept).
	SaveStatus Save(const CString& strPath, const FileText& file, const std::string& utf8);
	CString Describe(LoadStatus status);
	CString Describe(SaveStatus status);

	// File filter: patterns separated by ';' or ','; case-insensitive wildcards (*, ?) matched on the file name.
	// A pattern starting with '!' excludes matching files and folders. No include pattern, "*" or "*.*" = all files.
	class FileFilter
	{
	public:
		explicit FileFilter(const CString& strPatterns = CString());
		bool MatchFile(const CString& strPath) const;
		bool ExcludeFolder(const CString& strFolderName) const;
	private:
		std::vector<CString> m_includes;
		std::vector<CString> m_excludes;
		bool m_bAllFiles = true;
	};

	// Enumerates the files of a folder (no 1024 character path limit, no symbolic link / junction loops,
	// version control folders .git .svn .hg skipped). Stops when bCancel becomes true.
	void EnumerateFiles(const CString& strFolder, bool bRecursive, const FileFilter& filter,
		const std::atomic<bool>& bCancel, std::vector<CString>& files);

	// Full path in lower case: key to compare paths of open documents with paths found on disk.
	CString PathKey(const CString& strPath);

	std::string ToUtf8(const CString& strText);
	CString FromUtf8(const std::string& utf8);

	// Waits for a worker thread while keeping the UI responsive (messages dispatched, no busy loop).
	// onTick runs about ten times per second on the calling (UI) thread. A WM_QUIT received while waiting is
	// posted again afterwards.
	void WaitForThread(HANDLE hThread, const std::function<void()>& onTick);
}
