/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "VirtualFile.h"
#include "Localization.h"
#include <bcrypt.h>
#include <sddl.h>
#include <algorithm>

#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "advapi32.lib")

namespace VirtualFile
{
	namespace
	{
		std::mutex g_mutex;                                             // the registry and the temporary folder
		std::unordered_map<std::wstring, std::weak_ptr<const File>> g_files;
		std::wstring g_root;                                            // tests
		std::wstring g_session;
		HANDLE g_lock = INVALID_HANDLE_VALUE;
		std::atomic<uint64_t> g_bytesOnDisk{ 0 };
		constexpr uint64_t KEEP_FREE = 256ull * 1024 * 1024;            // left free on the drive

		std::wstring RandomHex()
		{
			uint8_t random[16] = {};
			if (::BCryptGenRandom(nullptr, random, sizeof(random), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) return std::wstring();
			std::wstring s;
			for (uint8_t b : random) { s += L"0123456789abcdef"[b >> 4]; s += L"0123456789abcdef"[b & 15]; }
			return s;
		}

		// a folder only this user (and Windows) may open; not inherited from %TEMP%
		bool CreatePrivateFolder(const std::wstring& path)
		{
			std::wstring sid;
			HANDLE token = nullptr;
			if (::OpenProcessToken(::GetCurrentProcess(), TOKEN_QUERY, &token))
			{
				uint8_t buffer[256];
				DWORD n = 0;
				LPWSTR text = nullptr;
				if (::GetTokenInformation(token, TokenUser, buffer, sizeof(buffer), &n) && ::ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(buffer)->User.Sid, &text)) { sid = text; ::LocalFree(text); }
				::CloseHandle(token);
			}
			if (sid.empty()) return false;
			const std::wstring sddl = L"D:P(A;OICI;FA;;;SY)(A;OICI;FA;;;" + sid + L")";
			SECURITY_ATTRIBUTES sa = { sizeof(sa), nullptr, FALSE };
			if (!::ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl.c_str(), SDDL_REVISION_1, &sa.lpSecurityDescriptor, nullptr)) return false;
			const BOOL ok = ::CreateDirectoryW(path.c_str(), &sa);
			const DWORD error = ::GetLastError();
			::LocalFree(sa.lpSecurityDescriptor);
			::SetLastError(error);
			return ok != FALSE;
		}

		bool IsPlainFolder(const std::wstring& path)
		{
			const DWORD a = ::GetFileAttributesW(path.c_str());
			return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) && !(a & FILE_ATTRIBUTE_REPARSE_POINT);
		}

		std::wstring RootLocked()
		{
			if (!g_root.empty()) return g_root;
			wchar_t temp[MAX_PATH + 2] = {};
			const DWORD n = ::GetTempPathW(MAX_PATH + 1, temp);
			if (n == 0 || n > MAX_PATH) return std::wstring();
			return std::wstring(temp, n) + L"VinaText-Archive";
		}

		// deletes the files in one session folder, then the folder; never follows links, never goes deeper
		bool RemoveSession(const std::wstring& folder)
		{
			if (!IsPlainFolder(folder)) return false;
			WIN32_FIND_DATAW find;
			const HANDLE h = ::FindFirstFileW((folder + L"\\*").c_str(), &find);
			if (h != INVALID_HANDLE_VALUE)
			{
				do
				{
					if (!(find.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) ::DeleteFileW((folder + L"\\" + find.cFileName).c_str());
				} while (::FindNextFileW(h, &find));
				::FindClose(h);
			}
			return ::RemoveDirectoryW(folder.c_str()) != FALSE;
		}

		int CleanStaleLocked()
		{
			const std::wstring root = RootLocked();
			if (root.empty() || !IsPlainFolder(root)) return 0;
			FILETIME nowTime;
			::GetSystemTimeAsFileTime(&nowTime);
			const uint64_t now = (static_cast<uint64_t>(nowTime.dwHighDateTime) << 32) | nowTime.dwLowDateTime;
			int removed = 0;
			WIN32_FIND_DATAW find;
			const HANDLE h = ::FindFirstFileW((root + L"\\s-*").c_str(), &find);
			if (h == INVALID_HANDLE_VALUE) return 0;
			do
			{
				if (!(find.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || (find.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) continue;
				const std::wstring folder = root + L"\\" + find.cFileName;
				if (folder == g_session) continue;
				// a running VinaText holds its lock file open; one that is just starting has a new folder without a lock yet
				const HANDLE lock = ::CreateFileW((folder + L"\\lock").c_str(), GENERIC_READ | DELETE, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
				if (lock == INVALID_HANDLE_VALUE)
				{
					if (::GetLastError() != ERROR_FILE_NOT_FOUND) continue;
					const uint64_t created = (static_cast<uint64_t>(find.ftCreationTime.dwHighDateTime) << 32) | find.ftCreationTime.dwLowDateTime;
					if (now < created || now - created < 60ull * 10000000) continue;
				}
				else ::CloseHandle(lock);
				if (RemoveSession(folder)) ++removed;
			} while (::FindNextFileW(h, &find));
			::FindClose(h);
			return removed;
		}

		std::wstring EnsureSessionLocked()
		{
			if (!g_session.empty()) return g_session;
			const std::wstring root = RootLocked();
			if (root.empty()) return std::wstring();
			if (!CreatePrivateFolder(root) && ::GetLastError() != ERROR_ALREADY_EXISTS) return std::wstring();
			if (!IsPlainFolder(root)) return std::wstring();   // a link somebody put there
			CleanStaleLocked();
			const std::wstring name = RandomHex();
			if (name.empty()) return std::wstring();
			const std::wstring folder = root + L"\\s-" + name;
			if (!CreatePrivateFolder(folder)) return std::wstring();
			g_lock = ::CreateFileW((folder + L"\\lock").c_str(), GENERIC_WRITE | DELETE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_HIDDEN | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
			if (g_lock == INVALID_HANDLE_VALUE) { ::RemoveDirectoryW(folder.c_str()); return std::wstring(); }
			g_session = folder;
			return g_session;
		}

		std::wstring SafeExtension(const std::wstring& extension)
		{
			const Archive::Content c = Archive::ContentFromName(L"a" + extension);
			return c == Archive::Content::Audio || c == Archive::Content::Video ? Archive::Lower(extension) : std::wstring(L".tmp");
		}
	}

	// -------------------------------------------------------------------------------------- temporary files

	std::shared_ptr<TempFile> TempFile::Create(const std::wstring& extension, uint64_t expectedSize, Archive::Status& st)
	{
		std::wstring folder;
		{ std::lock_guard<std::mutex> lock(g_mutex); folder = EnsureSessionLocked(); }
		if (folder.empty()) { st.Set(Archive::Error::TempFailed, Loc::T("archive.the_folder_for_temporary_files_could_not_be", L"The folder for temporary files could not be created.")); return nullptr; }
		ULARGE_INTEGER available = {};
		if (::GetDiskFreeSpaceExW(folder.c_str(), &available, nullptr, nullptr) && available.QuadPart < expectedSize + KEEP_FREE)
		{
			st.Set(Archive::Error::TempFailed, Loc::T("archive.there_is_not_enough_free_disk_space_for_the", L"There is not enough free disk space for the temporary file."));
			return nullptr;
		}
		std::shared_ptr<TempFile> file(new TempFile());
		file->m_path = folder + L"\\" + RandomHex() + SafeExtension(extension);
		file->m_handle = ::CreateFileW(file->m_path.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, CREATE_NEW, FILE_ATTRIBUTE_TEMPORARY | FILE_ATTRIBUTE_NOT_CONTENT_INDEXED, nullptr);
		if (file->m_handle == INVALID_HANDLE_VALUE)
		{
			file->m_path.clear();
			st.Set(Archive::Error::TempFailed, Archive::ErrorText(Archive::Error::TempFailed));
			return nullptr;
		}
		return file;
	}

	bool TempFile::Write(const void* data, size_t size)
	{
		const uint8_t* p = static_cast<const uint8_t*>(data);
		while (size)
		{
			DWORD n = 0;
			const DWORD part = static_cast<DWORD>((std::min)(size, static_cast<size_t>(1 << 24)));
			if (m_handle == INVALID_HANDLE_VALUE || !::WriteFile(m_handle, p, part, &n, nullptr) || n == 0) return false;
			p += n;
			size -= n;
			m_size += n;
			g_bytesOnDisk += n;
		}
		return true;
	}

	bool TempFile::Finish()
	{
		const bool ok = m_handle != INVALID_HANDLE_VALUE;
		if (ok) ::CloseHandle(m_handle);
		m_handle = INVALID_HANDLE_VALUE;
		return ok;
	}

	TempFile::~TempFile()
	{
		Finish();
		g_bytesOnDisk -= m_size;
		// a player may still let go of the file; what cannot be deleted now goes with the folder at the end, or at the next start
		if (!m_path.empty()) for (int i = 0; i < 10 && !::DeleteFileW(m_path.c_str()) && ::GetLastError() == ERROR_SHARING_VIOLATION; ++i) ::Sleep(20);
	}

	namespace Temp
	{
		std::wstring Root() { std::lock_guard<std::mutex> lock(g_mutex); return RootLocked(); }
		int CleanStale() { std::lock_guard<std::mutex> lock(g_mutex); return CleanStaleLocked(); }
		uint64_t BytesOnDisk() { return g_bytesOnDisk; }
		void SetRoot(const std::wstring& root) { std::lock_guard<std::mutex> lock(g_mutex); g_root = root; }
		void Shutdown()
		{
			std::lock_guard<std::mutex> lock(g_mutex);
			if (g_session.empty()) return;
			if (g_lock != INVALID_HANDLE_VALUE) ::CloseHandle(g_lock);
			g_lock = INVALID_HANDLE_VALUE;
			RemoveSession(g_session);
			::RemoveDirectoryW(RootLocked().c_str());   // only when no other VinaText uses it
			g_session.clear();
		}
	}

	// ------------------------------------------------------------------------------------------- documents

	std::wstring MakeDocPath(const std::wstring& archivePath, uint32_t generation, uint32_t archiveIndex, const std::wstring& name)
	{
		// the viewers look at the extension; everything else only has to be a readable, harmless file name
		std::wstring safe;
		for (wchar_t c : name) safe += (c < 0x20 || wcschr(L"\\/:*?\"<>|", c) || c == 0xFFFD) ? L'_' : c;
		while (!safe.empty() && (safe.back() == L'.' || safe.back() == L' ')) safe.pop_back();
		if (safe.empty()) safe = L"_";
		if (safe.size() > 100)
		{
			const std::wstring extension = Archive::ExtensionOf(safe);
			safe = safe.substr(0, 100 - extension.size()) + extension;
		}
		return archivePath + L"|" + std::to_wstring(generation) + L"-" + std::to_wstring(archiveIndex) + L"\\" + safe;
	}

	BytesPtr MakeBytes(Archive::Bytes&& bytes, bool clearWhenFreed)
	{
		Archive::Bytes* p = new Archive::Bytes(std::move(bytes));
		return BytesPtr(p, [clearWhenFreed](const Archive::Bytes* b)
		{
			if (clearWhenFreed && !b->empty()) ::SecureZeroMemory(const_cast<uint8_t*>(b->data()), b->size());
			delete b;
		});
	}

	void Register(const FilePtr& file)
	{
		if (!file) return;
		std::lock_guard<std::mutex> lock(g_mutex);
		for (auto it = g_files.begin(); it != g_files.end();) { if (it->second.expired()) it = g_files.erase(it); else ++it; }
		g_files[Archive::Lower(file->docPath)] = file;
	}

	FilePtr Find(const wchar_t* docPath)
	{
		if (!Is(docPath)) return nullptr;
		const std::wstring key = Archive::Lower(docPath);
		std::lock_guard<std::mutex> lock(g_mutex);
		const auto it = g_files.find(key);
		return it == g_files.end() ? nullptr : it->second.lock();
	}

	std::wstring DisplayPath(const wchar_t* docPath)
	{
		const FilePtr f = Find(docPath);
		return f ? f->DisplayPath() : std::wstring(docPath ? docPath : L"");
	}

	// ----------------------------------------------------------------------------------------------- cache

	Cache& Cache::Instance()
	{
		static Cache* cache = new Cache();   // not destroyed: worker threads may still use it while the program ends
		return *cache;
	}

	void Cache::SetLimits(uint64_t memoryBytes, uint64_t diskBytes)
	{
		std::vector<FilePtr> dropped;   // freed after the lock
		std::lock_guard<std::mutex> lock(m_mutex);
		m_memoryLimit = (std::min)(memoryBytes, Archive::Hard::MemoryCacheBytes);
		m_diskLimit = (std::min)(diskBytes, Archive::Hard::DiskCacheBytes);
		Trim(dropped);
	}

	FilePtr Cache::Get(const std::wstring& docPath)
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		for (auto it = m_files.begin(); it != m_files.end(); ++it)
		{
			if ((*it)->docPath != docPath) continue;
			m_files.splice(m_files.begin(), m_files, it);
			return m_files.front();
		}
		return nullptr;
	}

	void Cache::Put(const FilePtr& file)
	{
		if (!file || file->encrypted) return;
		std::vector<FilePtr> dropped;
		std::lock_guard<std::mutex> lock(m_mutex);
		for (auto it = m_files.begin(); it != m_files.end(); ++it) if ((*it)->docPath == file->docPath) { dropped.push_back(*it); m_files.erase(it); break; }
		m_files.push_front(file);
		Trim(dropped);
	}

	void Cache::Trim(std::vector<FilePtr>& dropped)
	{
		uint64_t memory = 0, disk = 0;
		for (auto it = m_files.begin(); it != m_files.end();)
		{
			const uint64_t m = (*it)->bytes ? (*it)->bytes->size() : 0;
			const uint64_t d = (*it)->temp ? (*it)->temp->Size() : 0;
			if (memory + m > m_memoryLimit || disk + d > m_diskLimit) { dropped.push_back(*it); it = m_files.erase(it); continue; }
			memory += m;
			disk += d;
			++it;
		}
	}

	void Cache::RemoveArchive(const std::wstring& archivePath)
	{
		std::vector<FilePtr> dropped;
		const std::wstring prefix = Archive::Lower(archivePath) + L"|";
		std::lock_guard<std::mutex> lock(m_mutex);
		for (auto it = m_files.begin(); it != m_files.end();)
		{
			if (Archive::Lower((*it)->docPath).compare(0, prefix.size(), prefix) == 0) { dropped.push_back(*it); it = m_files.erase(it); }
			else ++it;
		}
	}

	void Cache::Clear()
	{
		std::list<FilePtr> dropped;
		std::lock_guard<std::mutex> lock(m_mutex);
		dropped.swap(m_files);
	}

	uint64_t Cache::MemoryBytes() const { std::lock_guard<std::mutex> lock(m_mutex); uint64_t n = 0; for (const auto& f : m_files) if (f->bytes) n += f->bytes->size(); return n; }
	uint64_t Cache::DiskBytes() const { std::lock_guard<std::mutex> lock(m_mutex); uint64_t n = 0; for (const auto& f : m_files) if (f->temp) n += f->temp->Size(); return n; }
	size_t Cache::Count() const { std::lock_guard<std::mutex> lock(m_mutex); return m_files.size(); }
}
