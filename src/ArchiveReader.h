/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// Archive viewer: opens an archive, lists it and decompresses single entries. Reading only: the interface has no way to
// write, and the DLL behind it (VinaTextArchive.dll, 7-Zip 26.06 built without encoders and archive writers) neither.
// No MFC, no window. The DLL is loaded by the first Open, not when VinaText starts.

#include "ArchiveCore.h"
#include <mutex>

namespace Archive
{
	using Bytes = std::vector<uint8_t>;
	using BytesPtr = std::shared_ptr<const Bytes>;

	// a password in memory: cleared when the last user lets go of it; never written, logged or copied into a std::wstring
	class Secret
	{
	public:
		Secret(const wchar_t* text, size_t length);
		~Secret();
		Secret(const Secret&) = delete;
		Secret& operator=(const Secret&) = delete;
		const wchar_t* Text() const { return m_text.data(); }
		size_t Length() const { return m_text.size() - 1; }
		bool Equals(const Secret& other) const;
	private:
		std::vector<wchar_t> m_text;   // with a zero at the end
	};
	using SecretPtr = std::shared_ptr<const Secret>;

	// where the archive is: a file, or an entry of another archive held in memory
	struct Input
	{
		std::wstring path;             // the file; volumes are looked for next to it
		BytesPtr memory;               // used instead of the file when set
	};

	using Progress = std::function<void(uint64_t done, uint64_t total)>;   // on the calling thread or one of the decoder's

	struct OpenOptions
	{
		Limits limits;
		CancelFlag cancel;
		Progress progress;             // open: entries found so far, 0
		SecretPtr password;            // for encrypted headers
	};

	struct ExtractOptions
	{
		uint64_t maxBytes = 0;         // the entry may not become larger (declared or not)
		CancelFlag cancel;
		Progress progress;
		SecretPtr password;
	};

	// receives the decompressed bytes; false: stop (writing failed)
	using Sink = std::function<bool(const void* data, size_t size)>;

	class Reader
	{
	public:
		// nullptr: st says why (PasswordRequired: the file names are encrypted, ask and call again)
		static std::shared_ptr<Reader> Open(const Input& input, const OpenOptions& options, Status& st);
		~Reader();
		Reader(const Reader&) = delete;
		Reader& operator=(const Reader&) = delete;

		IndexPtr GetIndex() const { return m_index; }
		// decompresses one entry; nothing is kept. One at a time: other callers wait
		bool Extract(uint32_t archiveIndex, const Sink& sink, const ExtractOptions& options, Status& st);
		bool ExtractToMemory(uint32_t archiveIndex, const ExtractOptions& options, Bytes& out, Status& st);
		// the files of the archive still have the size and time they had when it was opened
		bool IsUnchanged() const;

	private:
		Reader();
		struct Impl;
		std::unique_ptr<Impl> m_impl;
		IndexPtr m_index;
		std::mutex m_mutex;
	};

	// VinaTextArchive.dll
	namespace Backend
	{
		void SetFolder(const std::wstring& folder);   // tests; the default is the folder of the program
		bool IsLoaded();
		bool Load(Status& st);
		std::wstring Version();                       // "26.06", from the version resource of the DLL; empty when it is not there
	}
}
