/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "ArchiveReader.h"
#include "Localization.h"
#include "ArchiveSevenZip.h"
#include <wrl/client.h>
#include <algorithm>
#include <new>

#pragma comment(lib, "oleaut32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "version.lib")

using Microsoft::WRL::ComPtr;
namespace Z = SevenZip;

namespace Archive
{
	// --------------------------------------------------------------------------------------------- password

	Secret::Secret(const wchar_t* text, size_t length) : m_text(text, text + length) { m_text.push_back(0); }
	Secret::~Secret() { ::SecureZeroMemory(m_text.data(), m_text.size() * sizeof(wchar_t)); }
	bool Secret::Equals(const Secret& o) const { return m_text == o.m_text; }

	// ---------------------------------------------------------------------------------------------- backend

	namespace Backend
	{
		namespace
		{
			std::mutex g_mutex;
			std::wstring g_folder;
			HMODULE g_module = nullptr;
			Z::CreateObjectFn g_create = nullptr;

			std::wstring DllPath()
			{
				std::wstring folder = g_folder;
				if (folder.empty())
				{
					std::vector<wchar_t> buffer(32768);
					const DWORD n = ::GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
					folder.assign(buffer.data(), n);
					folder.resize(folder.find_last_of(L'\\') == std::wstring::npos ? 0 : folder.find_last_of(L'\\'));
				}
				return folder + L"\\VinaTextArchive.dll";
			}
		}

		void SetFolder(const std::wstring& folder) { std::lock_guard<std::mutex> lock(g_mutex); g_folder = folder; }
		bool IsLoaded() { std::lock_guard<std::mutex> lock(g_mutex); return g_module != nullptr; }

		bool Load(Status& st)
		{
			std::lock_guard<std::mutex> lock(g_mutex);
			if (g_create) return true;
			// the full path, and only Windows' own folder for what the DLL itself needs: no search in other folders
			const HMODULE module = ::LoadLibraryExW(DllPath().c_str(), nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
			if (module)
			{
				const auto create = reinterpret_cast<Z::CreateObjectFn>(::GetProcAddress(module, "CreateObject"));
				const auto formats = reinterpret_cast<Z::GetNumberOfFormatsFn>(::GetProcAddress(module, "GetNumberOfFormats"));
				unsigned count = 0;
				if (create && formats && formats(&count) == S_OK && count >= 4)
				{
					g_module = module;   // stays loaded until VinaText ends
					g_create = create;
					return true;
				}
				::FreeLibrary(module);
			}
			st.Set(Error::BackendMissing, ErrorText(Error::BackendMissing));
			return false;
		}

		std::wstring Version()
		{
			std::wstring path;
			{ std::lock_guard<std::mutex> lock(g_mutex); path = DllPath(); }
			DWORD ignored = 0;
			const DWORD size = ::GetFileVersionInfoSizeW(path.c_str(), &ignored);
			if (!size) return std::wstring();
			std::vector<uint8_t> data(size);
			VS_FIXEDFILEINFO* info = nullptr;
			UINT n = 0;
			if (!::GetFileVersionInfoW(path.c_str(), 0, size, data.data()) || !::VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&info), &n) || !info) return std::wstring();
			wchar_t text[32];
			swprintf_s(text, L"%u.%02u", HIWORD(info->dwFileVersionMS), LOWORD(info->dwFileVersionMS));
			return text;
		}
	}

	// ---------------------------------------------------------------------------------------------- streams

	namespace
	{
		struct Prop : PROPVARIANT
		{
			Prop() { ::PropVariantInit(this); }
			~Prop() { ::PropVariantClear(this); }
			Prop(const Prop&) = delete;
			Prop& operator=(const Prop&) = delete;
			bool Bool() const { return vt == VT_BOOL && boolVal != VARIANT_FALSE; }
			bool Number(uint64_t& n) const
			{
				switch (vt)
				{
				case VT_UI1: n = bVal; return true;
				case VT_UI2: n = uiVal; return true;
				case VT_UI4: n = ulVal; return true;
				case VT_UI8: n = uhVal.QuadPart; return true;
				case VT_I4: n = lVal < 0 ? 0 : static_cast<uint64_t>(lVal); return true;
				case VT_I8: n = hVal.QuadPart < 0 ? 0 : static_cast<uint64_t>(hVal.QuadPart); return true;
				default: return false;
				}
			}
			std::wstring Text() const { return vt == VT_BSTR && bstrVal ? std::wstring(bstrVal, ::SysStringLen(bstrVal)) : std::wstring(); }
		};

		std::wstring LongPath(const std::wstring& path)
		{
			if (path.size() < MAX_PATH - 12 || path.compare(0, 4, L"\\\\?\\") == 0) return path;
			if (path.compare(0, 2, L"\\\\") == 0) return L"\\\\?\\UNC\\" + path.substr(2);
			return L"\\\\?\\" + path;
		}

		// one file of the archive, opened only while it is read: other programs can replace or delete it any time
		struct FileOnDisk
		{
			std::wstring path;
			uint64_t size = 0;
			FILETIME time = {};
			HANDLE handle = INVALID_HANDLE_VALUE;
			bool known = false;            // size and time are from the first opening
			bool changed = false;
			DWORD error = ERROR_SUCCESS;

			~FileOnDisk() { Close(); }
			void Close() { if (handle != INVALID_HANDLE_VALUE) ::CloseHandle(handle); handle = INVALID_HANDLE_VALUE; }
			bool Open()
			{
				if (handle != INVALID_HANDLE_VALUE) return true;
				const HANDLE h = ::CreateFileW(LongPath(path).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_RANDOM_ACCESS, nullptr);
				if (h == INVALID_HANDLE_VALUE) { error = ::GetLastError(); return false; }
				LARGE_INTEGER n = {};
				FILETIME t = {};
				if (::GetFileType(h) != FILE_TYPE_DISK || !::GetFileSizeEx(h, &n) || !::GetFileTime(h, nullptr, nullptr, &t))
				{
					error = ::GetLastError() ? ::GetLastError() : ERROR_INVALID_FUNCTION;
					::CloseHandle(h);
					return false;
				}
				if (!known) { size = static_cast<uint64_t>(n.QuadPart); time = t; known = true; }
				else if (size != static_cast<uint64_t>(n.QuadPart) || ::CompareFileTime(&time, &t) != 0) { changed = true; ::CloseHandle(h); return false; }
				handle = h;
				return true;
			}
			bool Unchanged() const
			{
				WIN32_FILE_ATTRIBUTE_DATA a;
				if (!::GetFileAttributesExW(LongPath(path).c_str(), GetFileExInfoStandard, &a)) return false;
				return ((static_cast<uint64_t>(a.nFileSizeHigh) << 32) | a.nFileSizeLow) == size && ::CompareFileTime(&a.ftLastWriteTime, &time) == 0;
			}
		};

		// what one Open or Extract needs to know from the callbacks
		struct Operation
		{
			CancelFlag cancel;
			Progress progress;
			SecretPtr password;
			bool passwordAsked = false;
			bool limit = false;
			std::wstring limitText;
			bool sinkFailed = false;
		};

		// base of the callbacks
		class Unknown
		{
		public:
			virtual ~Unknown() {}
		protected:
			std::atomic<ULONG> m_refs{ 1 };
		};
#define ARCHIVE_UNKNOWN \
		ULONG __stdcall AddRef() override { return ++m_refs; } \
		ULONG __stdcall Release() override { const ULONG n = --m_refs; if (n == 0) delete this; return n; }

		class InStream : public Unknown, public Z::IInStream, public Z::IStreamGetSize
		{
		public:
			InStream(std::shared_ptr<FileOnDisk> file, BytesPtr memory, std::shared_ptr<Operation> const* operation) : m_file(file), m_memory(memory), m_operation(operation) {}
			ARCHIVE_UNKNOWN
			HRESULT __stdcall QueryInterface(REFIID id, void** object) override
			{
				*object = nullptr;
				if (id == IID_IUnknown || id == Z::ISequentialInStream::Id() || id == Z::IInStream::Id()) *object = static_cast<Z::IInStream*>(this);
				else if (id == Z::IStreamGetSize::Id()) *object = static_cast<Z::IStreamGetSize*>(this);
				else return E_NOINTERFACE;
				AddRef();
				return S_OK;
			}
			HRESULT __stdcall Read(void* data, unsigned size, unsigned* processed) override
			{
				if (processed) *processed = 0;
				if (size == 0) return S_OK;
				if (*m_operation && IsCancelled((*m_operation)->cancel)) return E_ABORT;
				const uint64_t total = Size();
				if (m_position >= total) return S_OK;
				const unsigned n = static_cast<unsigned>((std::min)(static_cast<uint64_t>(size), total - m_position));
				if (m_memory)
				{
					memcpy(data, m_memory->data() + m_position, n);
					m_position += n;
					if (processed) *processed = n;
					return S_OK;
				}
				if (!m_file->Open()) return HRESULT_FROM_WIN32(m_file->changed ? ERROR_FILE_INVALID : m_file->error);
				OVERLAPPED at = {};
				at.Offset = static_cast<DWORD>(m_position);
				at.OffsetHigh = static_cast<DWORD>(m_position >> 32);
				DWORD read = 0;
				if (!::ReadFile(m_file->handle, data, n, &read, &at))
				{
					const DWORD e = ::GetLastError();
					if (e != ERROR_HANDLE_EOF) { m_file->error = e; return HRESULT_FROM_WIN32(e); }
				}
				m_position += read;
				if (processed) *processed = read;
				return S_OK;
			}
			HRESULT __stdcall Seek(long long offset, unsigned origin, unsigned long long* position) override
			{
				const long long base = origin == STREAM_SEEK_SET ? 0 : origin == STREAM_SEEK_CUR ? static_cast<long long>(m_position) : static_cast<long long>(Size());
				if (origin > 2) return STG_E_INVALIDFUNCTION;
				if ((offset > 0 && base > LLONG_MAX - offset) || base + offset < 0) return HRESULT_FROM_WIN32(ERROR_NEGATIVE_SEEK);
				m_position = static_cast<uint64_t>(base + offset);
				if (position) *position = m_position;
				return S_OK;
			}
			HRESULT __stdcall GetSize(unsigned long long* size) override { *size = Size(); return S_OK; }
		private:
			uint64_t Size() const { return m_memory ? m_memory->size() : m_file->size; }
			std::shared_ptr<FileOnDisk> m_file;
			BytesPtr m_memory;
			std::shared_ptr<Operation> const* m_operation;   // of the reader: the operation that runs now
			uint64_t m_position = 0;
		};

		HRESULT GivePassword(Operation& op, BSTR* password)
		{
			op.passwordAsked = true;
			if (!password) return E_INVALIDARG;
			*password = nullptr;
			if (!op.password) return E_ABORT;   // the caller asks the user and starts again
			*password = ::SysAllocStringLen(op.password->Text(), static_cast<UINT>(op.password->Length()));   // cleared by the DLL after use
			return *password ? S_OK : E_OUTOFMEMORY;
		}
	}

	// ----------------------------------------------------------------------------------------------- reader

	struct Reader::Impl
	{
		std::vector<std::shared_ptr<FileOnDisk>> files;   // the archive, then the other volumes as they are asked for
		BytesPtr memory;
		ComPtr<Z::IInArchive> archive;
		std::shared_ptr<Operation> operation;             // the one that runs now
		Limits limits;
		std::wstring missingVolume;
		bool changed = false;

		void CloseFiles() { for (auto& f : files) { changed = changed || f->changed; f->Close(); } }
		DWORD FileError() const { for (const auto& f : files) if (f->error != ERROR_SUCCESS) return f->error; return ERROR_SUCCESS; }
		std::shared_ptr<FileOnDisk> OpenVolume(const std::wstring& name);
	};

	namespace
	{
		class OpenCallback : public Unknown, public Z::IArchiveOpenCallback, public Z::IArchiveOpenVolumeCallback, public Z::ICryptoGetTextPassword
		{
		public:
			OpenCallback(std::shared_ptr<Operation> const* operation, uint32_t maxEntries, const std::wstring& name, uint64_t size,
				std::function<HRESULT(const std::wstring&, Z::IInStream**)> volume)
				: m_operation(operation), m_maxEntries(maxEntries), m_name(name), m_size(size), m_volume(volume) {}
			ARCHIVE_UNKNOWN
			HRESULT __stdcall QueryInterface(REFIID id, void** object) override
			{
				*object = nullptr;
				if (id == IID_IUnknown || id == Z::IArchiveOpenCallback::Id()) *object = static_cast<Z::IArchiveOpenCallback*>(this);
				else if (id == Z::IArchiveOpenVolumeCallback::Id() && m_volume) *object = static_cast<Z::IArchiveOpenVolumeCallback*>(this);
				else if (id == Z::ICryptoGetTextPassword::Id()) *object = static_cast<Z::ICryptoGetTextPassword*>(this);
				else return E_NOINTERFACE;
				AddRef();
				return S_OK;
			}
			HRESULT __stdcall SetTotal(const unsigned long long*, const unsigned long long*) override { return Check(0); }
			HRESULT __stdcall SetCompleted(const unsigned long long* files, const unsigned long long*) override { return Check(files ? *files : 0); }
			HRESULT __stdcall GetProperty(PROPID propID, PROPVARIANT* value) override
			{
				::PropVariantInit(value);
				if (propID == Z::kName) { value->vt = VT_BSTR; value->bstrVal = ::SysAllocStringLen(m_name.c_str(), static_cast<UINT>(m_name.size())); }
				else if (propID == Z::kIsDir) { value->vt = VT_BOOL; value->boolVal = VARIANT_FALSE; }
				else if (propID == Z::kSize) { value->vt = VT_UI8; value->uhVal.QuadPart = m_size; }
				return S_OK;
			}
			HRESULT __stdcall GetStream(const wchar_t* name, Z::IInStream** stream) override
			{
				*stream = nullptr;
				if (IsCancelled((*m_operation)->cancel)) return E_ABORT;
				try { return m_volume(name ? name : L"", stream); }
				catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
			}
			HRESULT __stdcall CryptoGetTextPassword(BSTR* password) override { return GivePassword(**m_operation, password); }
		private:
			HRESULT Check(uint64_t files)
			{
				Operation& op = **m_operation;
				if (IsCancelled(op.cancel)) return E_ABORT;
				if (files > m_maxEntries) { op.limit = true; op.limitText = Loc::W("archive.the_archive_has_more_than_entries", L"The archive has more than {1} entries.", FormatCount(m_maxEntries)); return E_ABORT; }
				if (files && op.progress) op.progress(files, 0);
				return S_OK;
			}
			std::shared_ptr<Operation> const* m_operation;
			uint32_t m_maxEntries;
			std::wstring m_name;
			uint64_t m_size;
			std::function<HRESULT(const std::wstring&, Z::IInStream**)> m_volume;
		};

		class OutStream : public Unknown, public Z::ISequentialOutStream
		{
		public:
			OutStream(std::shared_ptr<Operation> op, const Sink& sink, uint64_t limit, bool declared) : m_operation(op), m_sink(sink), m_limit(limit), m_declared(declared) {}
			ARCHIVE_UNKNOWN
			HRESULT __stdcall QueryInterface(REFIID id, void** object) override
			{
				*object = nullptr;
				if (id != IID_IUnknown && id != Z::ISequentialOutStream::Id()) return E_NOINTERFACE;
				*object = static_cast<Z::ISequentialOutStream*>(this);
				AddRef();
				return S_OK;
			}
			HRESULT __stdcall Write(const void* data, unsigned size, unsigned* processed) override
			{
				if (processed) *processed = 0;
				if (IsCancelled(m_operation->cancel)) return E_ABORT;
				// the real size counts, not the declared one: a ZIP bomb stops here
				if (size > m_limit - m_written)
				{
					m_operation->limit = true;
					m_operation->limitText = m_declared ? Loc::T("archive.the_entry_contains_more_data_than_the_archive", L"The entry contains more data than the archive declares. It was not opened.") : Loc::W("archive.the_entry_is_larger_than_the_limit_for", L"The entry is larger than the limit for previews ({1}).", FormatSize(m_limit));
					return E_ABORT;
				}
				bool ok = false;
				try { ok = m_sink(data, size); }
				catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
				if (!ok) { m_operation->sinkFailed = true; return E_ABORT; }
				m_written += size;
				if (processed) *processed = size;
				return S_OK;
			}
			uint64_t Written() const { return m_written; }
		private:
			std::shared_ptr<Operation> m_operation;
			const Sink& m_sink;
			uint64_t m_limit, m_written = 0;
			bool m_declared;
		};

		class ExtractCallback : public Unknown, public Z::IArchiveExtractCallback, public Z::ICryptoGetTextPassword, public Z::IArchiveRequestMemoryUseCallback
		{
		public:
			ExtractCallback(std::shared_ptr<Operation> op, unsigned index, OutStream* out, const Limits& limits) : m_operation(op), m_index(index), m_out(out), m_limits(limits) {}
			ARCHIVE_UNKNOWN
			HRESULT __stdcall QueryInterface(REFIID id, void** object) override
			{
				*object = nullptr;
				if (id == IID_IUnknown || id == Z::IProgress::Id() || id == Z::IArchiveExtractCallback::Id()) *object = static_cast<Z::IArchiveExtractCallback*>(this);
				else if (id == Z::ICryptoGetTextPassword::Id()) *object = static_cast<Z::ICryptoGetTextPassword*>(this);
				else if (id == Z::IArchiveRequestMemoryUseCallback::Id()) *object = static_cast<Z::IArchiveRequestMemoryUseCallback*>(this);
				else return E_NOINTERFACE;
				AddRef();
				return S_OK;
			}
			HRESULT __stdcall SetTotal(unsigned long long total) override
			{
				m_total = total;
				if (total > m_limits.maxSkipBytes)
				{
					m_operation->limit = true;
					m_operation->limitText = Loc::W("archive.the_archive_is_solid_would_have_to_be", L"The archive is solid: {1} would have to be decompressed to reach this entry.", FormatSize(total));
					return E_ABORT;
				}
				return IsCancelled(m_operation->cancel) ? E_ABORT : S_OK;
			}
			HRESULT __stdcall SetCompleted(const unsigned long long* completed) override
			{
				if (IsCancelled(m_operation->cancel)) return E_ABORT;
				if (completed && m_operation->progress) m_operation->progress(*completed, m_total);
				return S_OK;
			}
			HRESULT __stdcall GetStream(unsigned index, Z::ISequentialOutStream** stream, int askMode) override
			{
				*stream = nullptr;
				m_current = index;
				if (IsCancelled(m_operation->cancel)) return E_ABORT;
				// a solid archive decodes the entries before ours too: their data goes nowhere
				if (index != m_index || askMode != Z::AskExtract) return S_OK;
				m_out->AddRef();
				*stream = m_out;
				return S_OK;
			}
			HRESULT __stdcall PrepareOperation(int) override { return IsCancelled(m_operation->cancel) ? E_ABORT : S_OK; }
			HRESULT __stdcall SetOperationResult(int result) override
			{
				if (m_current == m_index) { m_result = result; m_done = true; }
				return IsCancelled(m_operation->cancel) ? E_ABORT : S_OK;
			}
			HRESULT __stdcall CryptoGetTextPassword(BSTR* password) override { return GivePassword(*m_operation, password); }
			HRESULT __stdcall RequestMemoryUse(unsigned, unsigned, unsigned, const wchar_t*, unsigned long long required, unsigned long long* allowed, unsigned* answer) override
			{
				if (required <= m_limits.maxDictionaryBytes)
				{
					if (allowed) *allowed = (std::max)(*allowed, required);
					if (answer) *answer = 1;   // allow
					return S_OK;
				}
				m_operation->limit = true;
				m_operation->limitText = Loc::W("archive.decompressing_this_entry_needs_of_memory", L"Decompressing this entry needs {1} of memory.", FormatSize(required));
				if (answer) *answer = 2;       // stop
				return E_ABORT;
			}
			bool m_done = false;
			int m_result = Z::OpOk;
		private:
			std::shared_ptr<Operation> m_operation;
			unsigned m_index, m_current = 0xFFFFFFFF;
			OutStream* m_out;
			const Limits& m_limits;
			std::atomic<unsigned long long> m_total{ 0 };
		};

		Error FromWin32(DWORD e)
		{
			switch (e)
			{
			case ERROR_FILE_NOT_FOUND: case ERROR_PATH_NOT_FOUND: case ERROR_INVALID_NAME: case ERROR_BAD_PATHNAME: return Error::NotFound;
			case ERROR_ACCESS_DENIED: case ERROR_SHARING_VIOLATION: case ERROR_LOCK_VIOLATION: case ERROR_NETWORK_ACCESS_DENIED: return Error::AccessDenied;
			case ERROR_NOT_ENOUGH_MEMORY: case ERROR_OUTOFMEMORY: return Error::OutOfMemory;
			default: return Error::ReadFailed;
			}
		}

		void SetError(Status& st, Error e) { st.Set(e, ErrorText(e)); }
	}

	std::shared_ptr<FileOnDisk> Reader::Impl::OpenVolume(const std::wstring& name)
	{
		// the name of the next volume is made by the DLL from the name of this one; still: a plain name, in the same folder
		if (name.empty() || name.find_first_of(L"\\/:*?\"<>|") != std::wstring::npos || name == L"." || name == L"..") return nullptr;
		const std::wstring& first = files[0]->path;
		auto f = std::make_shared<FileOnDisk>();
		f->path = first.substr(0, first.find_last_of(L'\\') + 1) + name;
		return f->Open() ? f : nullptr;
	}

	Reader::Reader() : m_impl(new Impl) {}

	Reader::~Reader()
	{
		if (m_impl->archive) m_impl->archive->Close();
		m_impl->archive.Reset();
	}

	bool Reader::IsUnchanged() const
	{
		if (m_impl->changed) return false;
		for (const auto& f : m_impl->files) if (!f->Unchanged()) return false;
		return true;
	}

	std::shared_ptr<Reader> Reader::Open(const Input& input, const OpenOptions& options, Status& st)
	{
		if (!Backend::Load(st)) return nullptr;
		try
		{
			std::shared_ptr<Reader> reader(new Reader());
			Impl& impl = *reader->m_impl;
			impl.limits = options.limits;
			impl.memory = input.memory;
			impl.operation = std::make_shared<Operation>();
			impl.operation->cancel = options.cancel;
			impl.operation->progress = options.progress;
			impl.operation->password = options.password;
			auto file = std::make_shared<FileOnDisk>();
			file->path = input.path;
			uint64_t size = 0;
			if (input.memory) size = input.memory->size();
			else
			{
				impl.files.push_back(file);
				if (!file->Open()) { SetError(st, FromWin32(file->error)); return nullptr; }
				size = file->size;
			}
			struct Closer { Impl& i; ~Closer() { i.CloseFiles(); } } closer{ impl };

			if (size == 0) { SetError(st, Error::Empty); return nullptr; }
			ComPtr<InStream> stream;
			stream.Attach(new InStream(file, input.memory, &impl.operation));
			auto readAt = [&](uint64_t offset, uint8_t* to, size_t length)
			{
				size_t done = 0;
				stream->Seek(static_cast<long long>(offset), STREAM_SEEK_SET, nullptr);
				while (done < length)
				{
					unsigned n = 0;
					if (FAILED(stream->Read(to + done, static_cast<unsigned>((std::min)(length - done, static_cast<size_t>(1 << 20))), &n)) || n == 0) break;
					done += n;
				}
				return done;
			};
			uint8_t head[32] = {};
			const size_t headSize = readAt(0, head, sizeof(head));
			if (!input.memory && file->error != ERROR_SUCCESS) { SetError(st, FromWin32(file->error)); return nullptr; }
			Kind kind = DetectKind(head, headSize);
			// a ZIP file may start with other data (a self-extracting stub): the DLL looks for the start of the archive
			if (kind == Kind::Unknown && KindFromPath(input.path) == Kind::Zip) kind = Kind::Zip;
			if (kind == Kind::Unknown) { SetError(st, Error::NotArchive); return nullptr; }

			if (kind == Kind::SevenZip && headSize == 32)
			{
				// the list of a 7z archive is compressed itself: its size is checked before it is decompressed
				const SevenZipStart start = ReadSevenZipStart(head);
				if (start.headerOffset <= size && start.headerSize <= size && 32 + start.headerOffset + start.headerSize <= size)   // else: the DLL reports the damage
				{
					if (start.headerSize > options.limits.maxHeaderBytes) { st.Set(Error::LimitExceeded, Loc::T("archive.the_list_of_files_of_this_archive_is_larger", L"The list of files of this archive is larger than the safety limit.")); return nullptr; }
					Bytes header(static_cast<size_t>(start.headerSize));
					if (readAt(32 + start.headerOffset, header.data(), header.size()) == header.size())
					{
						uint64_t unpacked = 0;
						if (!SevenZipHeaderUnpackSize(header.data(), header.size(), unpacked)) { SetError(st, Error::Corrupt); return nullptr; }
						if (unpacked > options.limits.maxHeaderBytes) { st.Set(Error::LimitExceeded, Loc::T("archive.the_list_of_files_of_this_archive_is_larger", L"The list of files of this archive is larger than the safety limit.")); return nullptr; }
					}
				}
			}
			stream->Seek(0, STREAM_SEEK_SET, nullptr);

			const GUID format = Z::FormatId(kind == Kind::Zip ? Z::FormatZip : kind == Kind::Rar4 ? Z::FormatRar : kind == Kind::Rar5 ? Z::FormatRar5 : Z::Format7z);
			const GUID wanted = Z::IInArchive::Id();
			if (Backend::g_create(&format, &wanted, reinterpret_cast<void**>(impl.archive.ReleaseAndGetAddressOf())) != S_OK || !impl.archive)
			{
				SetError(st, Error::BackendMissing);
				return nullptr;
			}
			std::function<HRESULT(const std::wstring&, Z::IInStream**)> volume;
			if (!input.memory) volume = [&impl](const std::wstring& name, Z::IInStream** out) -> HRESULT
			{
				std::shared_ptr<FileOnDisk> f = impl.files.size() < 10000 ? impl.OpenVolume(name) : nullptr;
				if (!f) { impl.missingVolume = MakeDisplayName(name).text; return S_FALSE; }
				impl.files.push_back(f);
				*out = new InStream(f, nullptr, &impl.operation);
				return S_OK;
			};
			ComPtr<OpenCallback> callback;
			const size_t slash = input.path.find_last_of(L"\\/");
			callback.Attach(new OpenCallback(&impl.operation, options.limits.maxEntries, slash == std::wstring::npos ? input.path : input.path.substr(slash + 1), size, volume));
			const unsigned long long search = kind == Kind::Zip ? 1ull << 22 : 0;
			const HRESULT hr = impl.archive->Open(stream.Get(), &search, callback.Get());
			Operation& op = *impl.operation;

			uint64_t flags = 0, warningFlags = 0;
			std::wstring errorText;
			{
				Prop p, w, t;
				if (impl.archive->GetArchiveProperty(Z::kErrorFlags, &p) == S_OK) p.Number(flags);
				if (impl.archive->GetArchiveProperty(Z::kWarningFlags, &w) == S_OK) w.Number(warningFlags);
				if (impl.archive->GetArchiveProperty(Z::kError, &t) == S_OK) errorText = t.Text();
			}
			if (hr != S_OK || (op.passwordAsked && (flags & Z::EncryptedHeadersError)))
			{
				if (IsCancelled(op.cancel)) SetError(st, Error::Cancelled);
				else if (op.limit) st.Set(Error::LimitExceeded, op.limitText);
				else if (op.passwordAsked) SetError(st, op.password ? Error::WrongPassword : Error::PasswordRequired);
				else if (hr == E_OUTOFMEMORY) SetError(st, Error::OutOfMemory);
				else if (impl.FileError() != ERROR_SUCCESS) SetError(st, FromWin32(impl.FileError()));
				else if (hr == E_NOTIMPL || (flags & (Z::UnsupportedFeature | Z::UnsupportedMethodFlag))) SetError(st, Error::UnsupportedVersion);
				else if (flags & Z::UnexpectedEnd) SetError(st, Error::Truncated);
				else if (DetectKind(head, headSize) == Kind::Unknown) SetError(st, Error::NotArchive);
				else SetError(st, Error::Corrupt);
				return nullptr;
			}

			unsigned count = 0;
			if (impl.archive->GetNumberOfItems(&count) != S_OK) { SetError(st, Error::Corrupt); return nullptr; }
			if (count > options.limits.maxEntries) { st.Set(Error::LimitExceeded, Loc::W("archive.the_archive_has_more_than_entries", L"The archive has more than {1} entries.", FormatCount(options.limits.maxEntries))); return nullptr; }

			auto index = std::make_shared<Index>();
			Properties& props = index->props;
			props.kind = kind;
			props.headersEncrypted = op.passwordAsked;
			{
				Prop method, comment, solid, isVolume, volumes, total, number;
				if (impl.archive->GetArchiveProperty(Z::kMethod, &method) == S_OK) props.method = method.Text();
				if (impl.archive->GetArchiveProperty(Z::kComment, &comment) == S_OK) props.comment = comment.Text().substr(0, 65536);
				if (impl.archive->GetArchiveProperty(Z::kSolid, &solid) == S_OK && solid.vt == VT_BOOL) { props.solid = solid.Bool(); props.solidKnown = true; }
				if (impl.archive->GetArchiveProperty(Z::kIsVolume, &isVolume) == S_OK) props.multiVolume = isVolume.Bool();
				uint64_t n = 0;
				if (impl.archive->GetArchiveProperty(Z::kNumVolumes, &volumes) == S_OK && volumes.Number(n)) props.volumes = static_cast<uint32_t>((std::max)(n, uint64_t(1)));
				if (props.volumes > 1) props.multiVolume = true;
				uint64_t first = 0;
				if (props.multiVolume && impl.archive->GetArchiveProperty(Z::kVolumeIndex, &number) == S_OK && number.Number(first) && first != 0)
				{
					st.Set(Error::VolumeMissing, Loc::W("archive.this_is_part_of_a_multi_volume_archive_open", L"This is part {1} of a multi-volume archive. Open the first part.", std::to_wstring(first + 1)));
					return nullptr;
				}
			}
			for (const auto& f : impl.files) props.fileSize += f->size;
			if (input.memory) props.fileSize = input.memory->size();
			if (kind == Kind::Zip) { props.solid = false; props.solidKnown = true; }

			for (unsigned i = 0; i < count; ++i)
			{
				if ((i & 255) == 0)
				{
					if (IsCancelled(op.cancel)) { SetError(st, Error::Cancelled); return nullptr; }
					if (op.progress) op.progress(i, count);
				}
				RawEntry raw;
				Entry& e = raw.entry;
				e.index = i;
				uint64_t n = 0;
				{ Prop p; if (impl.archive->GetProperty(i, Z::kPath, &p) == S_OK) raw.path = p.Text(); }
				{ Prop p; if (impl.archive->GetProperty(i, Z::kIsDir, &p) == S_OK) raw.isFolder = p.Bool(); }
				{ Prop p; if (impl.archive->GetProperty(i, Z::kSize, &p) == S_OK && p.Number(n)) { e.size = n; e.flags |= HasSize; } }
				{ Prop p; if (impl.archive->GetProperty(i, Z::kPackSize, &p) == S_OK && p.Number(n)) { e.packed = n; e.flags |= HasPacked; } }
				{ Prop p; if (impl.archive->GetProperty(i, Z::kMTime, &p) == S_OK && p.vt == VT_FILETIME) { e.modified = p.filetime; e.flags |= HasTime; } }
				{ Prop p; if (impl.archive->GetProperty(i, Z::kCTime, &p) == S_OK && p.vt == VT_FILETIME) { e.created = p.filetime; e.flags |= HasCreated; } }
				{ Prop p; if (impl.archive->GetProperty(i, Z::kCRC, &p) == S_OK && p.Number(n)) { e.crc = static_cast<uint32_t>(n); e.flags |= HasCrc; } }
				{ Prop p; if (impl.archive->GetProperty(i, Z::kEncrypted, &p) == S_OK && p.Bool()) e.flags |= Encrypted; }
				{ Prop p; if (impl.archive->GetProperty(i, Z::kSolid, &p) == S_OK && p.Bool()) e.flags |= Solid; }
				{ Prop p; if (impl.archive->GetProperty(i, Z::kSplitBefore, &p) == S_OK && p.Bool()) e.flags |= SplitBefore; }
				{ Prop p; if (impl.archive->GetProperty(i, Z::kSplitAfter, &p) == S_OK && p.Bool()) e.flags |= SplitAfter; }
				{ Prop p; if (impl.archive->GetProperty(i, Z::kIsAltStream, &p) == S_OK && p.Bool()) e.flags |= AltStream | Special; }
				{ Prop p; if (impl.archive->GetProperty(i, Z::kMethod, &p) == S_OK) raw.method = p.Text(); }
				uint32_t mode = 0;
				{
					Prop p;
					if (impl.archive->GetProperty(i, Z::kAttrib, &p) == S_OK && p.Number(n))
					{
						e.attributes = static_cast<uint32_t>(n);
						e.flags |= HasAttributes;
						if (n & 0x8000) mode = static_cast<uint32_t>(n >> 16);   // written on Unix: the mode is in the high half
						if (n & FILE_ATTRIBUTE_REPARSE_POINT && !(n & 0x8000)) e.flags |= Link;
					}
				}
				if (mode == 0) { Prop p; if (impl.archive->GetProperty(i, Z::kPosixAttrib, &p) == S_OK && p.Number(n)) mode = static_cast<uint32_t>(n); }
				switch (mode & 0xF000)
				{
				case 0xA000: e.flags |= Link; break;
				case 0x2000: case 0x6000: case 0x1000: case 0xC000: e.flags |= Special; break;   // device, pipe, socket
				default: break;
				}
				for (PROPID link : { Z::kSymLink, Z::kHardLink, Z::kCopyLink })
				{
					Prop p;
					if (impl.archive->GetProperty(i, link, &p) != S_OK) continue;
					const std::wstring target = p.Text();
					if (!target.empty()) { e.flags |= Link; e.extra = MakeDisplayName(target).text; break; }
				}
				if (raw.isFolder) e.flags &= ~static_cast<uint32_t>(HasSize | HasPacked | HasCrc);
				if (e.Has(Solid) && !props.solidKnown) props.solid = true;
				index->Add(raw, options.limits);
			}
			index->Finish();

			auto warn = [&](const std::wstring& text) { if (std::find(props.warnings.begin(), props.warnings.end(), text) == props.warnings.end()) props.warnings.push_back(text); };
			const bool incomplete = !index->Entries().empty() && index->Entries().back().Has(SplitAfter);
			if (!impl.missingVolume.empty() && (props.multiVolume || incomplete)) warn(Loc::W("archive.a_part_of_this_multi_volume_archive_is", L"A part of this multi-volume archive is missing: {1}. Entries that continue there cannot be opened.", impl.missingVolume));
			else if (incomplete) warn(Loc::T("archive.the_last_entry_continues_in_another_part_of", L"The last entry continues in another part of the archive."));
			if (flags & (Z::UnexpectedEnd | Z::UnavailableStart)) warn(Loc::T("archive.the_archive_is_incomplete_the_file_ends_too", L"The archive is incomplete: the file ends too early."));
			if (flags & (Z::HeadersError | Z::UnconfirmedStart | Z::CrcErrorFlag | Z::DataErrorFlag)) warn(Loc::T("archive.the_archive_is_damaged_the_list_of_files_may", L"The archive is damaged: the list of files may be incomplete."));
			if (flags & (Z::UnsupportedFeature | Z::UnsupportedMethodFlag)) warn(Loc::T("archive.the_archive_uses_features_this_viewer_does", L"The archive uses features this viewer does not know."));
			if ((flags | warningFlags) & Z::DataAfterEnd) warn(Loc::T("archive.there_is_other_data_after_the_end_of_the", L"There is other data after the end of the archive."));
			reader->m_index = index;
			op.progress = nullptr;
			op.password.reset();
			return reader;
		}
		catch (const std::bad_alloc&) { st = Status(); SetError(st, Error::OutOfMemory); }
		return nullptr;
	}

	bool Reader::Extract(uint32_t archiveIndex, const Sink& sink, const ExtractOptions& options, Status& st)
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		try
		{
			Impl& impl = *m_impl;
			const uint32_t position = m_index->PositionOf(archiveIndex);
			if (position == None32) { SetError(st, Error::EntryNotFound); return false; }
			const Entry& e = m_index->At(position);
			if (e.Has(IsFolder)) { SetError(st, Error::EntryNotFound); return false; }
			if (IsCancelled(options.cancel)) { SetError(st, Error::Cancelled); return false; }
			if (!IsUnchanged()) { SetError(st, Error::Changed); return false; }
			const std::wstring tooLarge = Loc::W("archive.the_entry_is_larger_than_the_limit_for", L"The entry is larger than the limit for previews ({1}).", FormatSize(options.maxBytes));
			if (e.Has(HasSize) && e.size > options.maxBytes) { st.Set(Error::LimitExceeded, tooLarge); return false; }
			const uint64_t memory = MethodMemory(m_index->MethodOf(e));
			if (memory > impl.limits.maxDictionaryBytes) { st.Set(Error::LimitExceeded, Loc::W("archive.decompressing_this_entry_needs_of_memory", L"Decompressing this entry needs {1} of memory.", FormatSize(memory))); return false; }

			auto op = std::make_shared<Operation>();
			op->cancel = options.cancel;
			op->progress = options.progress;
			op->password = options.password;
			impl.operation = op;
			struct Closer { Impl& i; ~Closer() { i.CloseFiles(); i.operation.reset(); } } closer{ impl };
			for (auto& f : impl.files) f->error = ERROR_SUCCESS;

			const bool declared = e.Has(HasSize) && e.size < options.maxBytes;
			ComPtr<OutStream> out;
			out.Attach(new OutStream(op, sink, declared ? e.size : options.maxBytes, declared));
			ComPtr<ExtractCallback> callback;
			callback.Attach(new ExtractCallback(op, archiveIndex, out.Get(), impl.limits));
			const unsigned index = archiveIndex;
			const HRESULT hr = impl.archive->Extract(&index, 1, 0, callback.Get());

			const bool encrypted = e.Has(Encrypted) || op->passwordAsked;
			for (auto& f : impl.files) impl.changed = impl.changed || f->changed;
			if (hr == S_OK && callback->m_done && callback->m_result == Z::OpOk && !op->limit && !op->sinkFailed)
			{
				if (declared && out->Written() != e.size) { SetError(st, Error::Corrupt); return false; }
				return true;
			}
			if (IsCancelled(op->cancel)) SetError(st, Error::Cancelled);
			else if (impl.changed) SetError(st, Error::Changed);
			else if (op->sinkFailed) SetError(st, Error::TempFailed);
			else if (op->passwordAsked && !op->password) SetError(st, Error::PasswordRequired);
			else if (op->limit) st.Set(Error::LimitExceeded, op->limitText);
			else if (hr == E_OUTOFMEMORY) SetError(st, Error::OutOfMemory);
			else if (impl.FileError() != ERROR_SUCCESS) SetError(st, FromWin32(impl.FileError()));
			else if (callback->m_done)
			{
				switch (callback->m_result)
				{
				case Z::OpWrongPassword: SetError(st, Error::WrongPassword); break;
				case Z::OpUnsupportedMethod: SetError(st, Error::UnsupportedMethod); break;
				case Z::OpUnavailable:
					if (m_index->props.multiVolume) SetError(st, Error::VolumeMissing);
					else st.Set(Error::Corrupt, Loc::T("archive.the_data_of_this_entry_is_not_in_the", L"The data of this entry is not in the archive."));
					break;
				case Z::OpUnexpectedEnd:
					if (encrypted) st.Set(Error::WrongPassword, Loc::T("archive.the_password_is_wrong_or_the_entry_is_damaged", L"The password is wrong, or the entry is damaged."));
					else if (e.Has(SplitAfter)) SetError(st, Error::VolumeMissing);
					else st.Set(Error::Truncated, Loc::T("archive.the_data_of_this_entry_ends_too_early_the", L"The data of this entry ends too early. The archive is damaged or incomplete."));
					break;
				default:
					// most formats notice a wrong password only by the checksum
					if (!impl.missingVolume.empty() && m_index->props.multiVolume) SetError(st, Error::VolumeMissing);
					else if (encrypted) st.Set(Error::WrongPassword, Loc::T("archive.the_password_is_wrong_or_the_entry_is_damaged", L"The password is wrong, or the entry is damaged."));
					else st.Set(Error::Corrupt, Loc::T("archive.the_entry_is_damaged_its_data_or_checksum_is", L"The entry is damaged: its data or checksum is wrong."));
				}
			}
			else if (hr == E_NOTIMPL) SetError(st, Error::UnsupportedMethod);
			else if (hr == S_OK) st.Set(Error::Corrupt, Loc::T("archive.the_entry_has_no_data_of_its_own", L"The entry has no data of its own."));
			else SetError(st, Error::Corrupt);
			return false;
		}
		catch (const std::bad_alloc&) { st = Status(); SetError(st, Error::OutOfMemory); return false; }
	}

	bool Reader::ExtractToMemory(uint32_t archiveIndex, const ExtractOptions& options, Bytes& out, Status& st)
	{
		out.clear();
		const uint32_t position = m_index->PositionOf(archiveIndex);
		try
		{
			// the declared size is only a hint: a large one is not believed before the data arrives
			if (position != None32 && m_index->At(position).Has(HasSize)) out.reserve(static_cast<size_t>((std::min)(m_index->At(position).size, static_cast<uint64_t>(16) << 20)));
		}
		catch (const std::bad_alloc&) { SetError(st, Error::OutOfMemory); return false; }
		const bool ok = Extract(archiveIndex, [&out](const void* data, size_t size)
		{
			const uint8_t* p = static_cast<const uint8_t*>(data);
			out.insert(out.end(), p, p + size);
			return true;
		}, options, st);
		if (!ok)
		{
			if (!out.empty()) ::SecureZeroMemory(out.data(), out.size());
			Bytes().swap(out);
		}
		return ok;
	}
}
