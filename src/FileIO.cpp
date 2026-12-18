/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "FileIO.h"

namespace FileIO
{
	namespace
	{
		class Handle
		{
		public:
			explicit Handle(HANDLE h = INVALID_HANDLE_VALUE) : m_h(h) {}
			~Handle() { Close(); }
			Handle(const Handle&) = delete;
			Handle& operator=(const Handle&) = delete;
			bool IsValid() const { return m_h != INVALID_HANDLE_VALUE && m_h != nullptr; }
			HANDLE Get() const { return m_h; }
			void Reset(HANDLE h) { Close(); m_h = h; }
			bool Close() { bool ok = true; if (IsValid()) ok = ::CloseHandle(m_h) != FALSE; m_h = INVALID_HANDLE_VALUE; return ok; }
		private:
			HANDLE m_h;
		};

		bool WriteAll(HANDLE hFile, const std::vector<ByteSpan>& parts, DWORD& dwError)
		{
			for (const auto& part : parts)
			{
				size_t done = 0;
				while (done < part.size)
				{
					const DWORD chunk = static_cast<DWORD>((std::min)(part.size - done, static_cast<size_t>(1 << 24)));
					DWORD written = 0;
					if (!::WriteFile(hFile, part.data + done, chunk, &written, nullptr))
					{
						dwError = ::GetLastError();
						return false;
					}
					if (written != chunk)
					{
						dwError = ERROR_WRITE_FAULT; // partial write
						return false;
					}
					done += written;
				}
			}
			return true;
		}

		WriteResult Fail(DWORD dwError, const CString& strStep)
		{
			WriteResult r;
			r.dwError = dwError;
			r.strError = strStep + _T(": ") + ErrorText(dwError);
			return r;
		}

		CString FolderOf(const CString& strPath)
		{
			const int n = strPath.ReverseFind(_T('\\'));
			return n > 0 ? strPath.Left(n) : CString(_T("."));
		}

		CString NameOf(const CString& strPath)
		{
			const int n = strPath.ReverseFind(_T('\\'));
			return n >= 0 ? strPath.Mid(n + 1) : strPath;
		}

		// final target of a symbolic link (the path itself when it is not a link)
		CString ResolveLink(const CString& strPath, DWORD dwAttributes)
		{
			if (!(dwAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) return strPath;
			Handle h(::CreateFileW(strPath, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
			if (!h.IsValid()) return strPath;
			wchar_t buffer[32768];
			const DWORD n = ::GetFinalPathNameByHandleW(h.Get(), buffer, _countof(buffer), FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
			if (n == 0 || n >= _countof(buffer)) return strPath;
			CString strFinal(buffer, n);
			if (strFinal.Left(8).CompareNoCase(_T("\\\\?\\UNC\\")) == 0) strFinal = _T("\\\\") + strFinal.Mid(8);
			else if (strFinal.Left(4) == _T("\\\\?\\")) strFinal = strFinal.Mid(4);
			return strFinal;
		}

		// In place: keeps file identity and hard links. The old content is read first and written back on failure.
		WriteResult WriteInPlace(const CString& strPath, const std::vector<ByteSpan>& parts)
		{
			Handle h(::CreateFileW(strPath, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
			if (!h.IsValid()) return Fail(::GetLastError(), Loc::T("file.cannot_open_the_file_for_writing", L"Cannot open the file for writing"));
			LARGE_INTEGER size = {};
			if (!::GetFileSizeEx(h.Get(), &size)) return Fail(::GetLastError(), Loc::T("file.cannot_read_the_file_size", L"Cannot read the file size"));
			if (static_cast<ULONGLONG>(size.QuadPart) > (1ull << 31)) return Fail(ERROR_FILE_TOO_LARGE, Loc::T("file.file_too_large_for_an_in_place_save", L"File too large for an in-place save"));
			std::string previous(static_cast<size_t>(size.QuadPart), '\0');
			size_t done = 0;
			while (done < previous.size())
			{
				DWORD read = 0;
				const DWORD chunk = static_cast<DWORD>((std::min)(previous.size() - done, static_cast<size_t>(1 << 24)));
				if (!::ReadFile(h.Get(), &previous[done], chunk, &read, nullptr) || read == 0) return Fail(::GetLastError(), Loc::T("file.cannot_read_the_current_content", L"Cannot read the current content"));
				done += read;
			}
			// reserve the space first: a full disk fails here, before the old content is touched
			ULONGLONG total = 0;
			for (const auto& part : parts) total += part.size;
			LARGE_INTEGER pos = {};
			pos.QuadPart = static_cast<LONGLONG>(total);
			if (total > previous.size())
			{
				if (!::SetFilePointerEx(h.Get(), pos, nullptr, FILE_BEGIN) || !::SetEndOfFile(h.Get()))
				{
					const DWORD err = ::GetLastError();
					LARGE_INTEGER old = {}; old.QuadPart = size.QuadPart;
					::SetFilePointerEx(h.Get(), old, nullptr, FILE_BEGIN); ::SetEndOfFile(h.Get());
					return Fail(err, Loc::T("file.not_enough_space", L"Not enough space"));
				}
			}
			LARGE_INTEGER zero = {};
			DWORD dwError = ERROR_SUCCESS;
			bool ok = ::SetFilePointerEx(h.Get(), zero, nullptr, FILE_BEGIN) && WriteAll(h.Get(), parts, dwError);
			if (ok)
			{
				ok = ::SetFilePointerEx(h.Get(), pos, nullptr, FILE_BEGIN) && ::SetEndOfFile(h.Get()) && ::FlushFileBuffers(h.Get());
				if (!ok) dwError = ::GetLastError();
			}
			if (!ok)
			{
				// put the previous content back
				DWORD dummy = 0;
				::SetFilePointerEx(h.Get(), zero, nullptr, FILE_BEGIN);
				const bool bRestored = WriteAll(h.Get(), { { previous.data(), previous.size() } }, dummy)
					&& ::SetFilePointerEx(h.Get(), size, nullptr, FILE_BEGIN) && ::SetEndOfFile(h.Get());
				WriteResult r = Fail(dwError, Loc::T("file.write_failed", L"Write failed"));
				if (!bRestored) r.strError += CString(_T(" ")) + Loc::T("file.not_written_back", L"The previous content could not be written back: the file may be damaged.");
				return r;
			}
			WriteResult r;
			r.bOk = h.Close();
			if (!r.bOk) return Fail(::GetLastError(), Loc::T("file.cannot_close_the_file", L"Cannot close the file"));
			r.strMethod = Loc::T("file.in_place", L"in place");
			return r;
		}
	}

	CString ErrorText(DWORD dwError)
	{
		LPWSTR pBuffer = nullptr;
		const DWORD n = ::FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
			nullptr, dwError, 0, reinterpret_cast<LPWSTR>(&pBuffer), 0, nullptr);
		CString strText = n ? CString(pBuffer, n) : CString();
		if (pBuffer) ::LocalFree(pBuffer);
		strText.Trim();
		CString strCode;
		strCode = Loc::F("file.error", L" (error {1})", dwError);
		return (strText.IsEmpty() ? CString(Loc::T("file.unknown_error", L"Unknown error")) : strText) + strCode;
	}

	bool IsSameFile(const CString& strPathA, const CString& strPathB)
	{
		auto identity = [](const CString& strPath, BY_HANDLE_FILE_INFORMATION& info) -> bool
		{
			Handle h(::CreateFileW(strPath, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr));
			return h.IsValid() && ::GetFileInformationByHandle(h.Get(), &info) != FALSE;
		};
		BY_HANDLE_FILE_INFORMATION a = {}, b = {};
		if (identity(strPathA, a) && identity(strPathB, b))
		{
			return a.dwVolumeSerialNumber == b.dwVolumeSerialNumber && a.nFileIndexHigh == b.nFileIndexHigh && a.nFileIndexLow == b.nFileIndexLow;
		}
		auto full = [](const CString& strPath) -> CString
		{
			wchar_t buffer[32768];
			const DWORD n = ::GetFullPathNameW(strPath, _countof(buffer), buffer, nullptr);
			return (n > 0 && n < _countof(buffer)) ? CString(buffer, n) : strPath;
		};
		return full(strPathA).CompareNoCase(full(strPathB)) == 0;
	}

	WriteResult WriteFileSafely(const CString& strRequestedPath, const std::vector<ByteSpan>& parts)
	{
		const DWORD dwAttributes = ::GetFileAttributesW(strRequestedPath);
		const bool bExists = dwAttributes != INVALID_FILE_ATTRIBUTES;
		if (bExists && (dwAttributes & FILE_ATTRIBUTE_DIRECTORY)) return Fail(ERROR_DIRECTORY, Loc::T("file.the_path_is_a_folder", L"The path is a folder"));
		const CString strPath = bExists ? ResolveLink(strRequestedPath, dwAttributes) : strRequestedPath;
		const DWORD dwTargetAttributes = bExists ? ::GetFileAttributesW(strPath) : INVALID_FILE_ATTRIBUTES;

		bool bInPlace = false;
		if (bExists)
		{
			Handle h(::CreateFileW(strPath, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
			BY_HANDLE_FILE_INFORMATION info;
			if (h.IsValid() && ::GetFileInformationByHandle(h.Get(), &info) && info.nNumberOfLinks > 1) bInPlace = true;
		}

		// lift attributes that block writing; restored at the end (ReplaceFile copies the original's attributes)
		const DWORD dwBlocking = FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM;
		const bool bLift = bExists && dwTargetAttributes != INVALID_FILE_ATTRIBUTES && (dwTargetAttributes & dwBlocking);
		if (bLift && !::SetFileAttributesW(strPath, dwTargetAttributes & ~dwBlocking)) return Fail(::GetLastError(), Loc::T("file.cannot_change_the_file_attributes", L"Cannot change the file attributes"));
		auto restoreAttributes = [&]() { if (bLift) ::SetFileAttributesW(strPath, dwTargetAttributes); };

		if (bInPlace)
		{
			WriteResult r = WriteInPlace(strPath, parts);
			restoreAttributes();
			return r;
		}

		CString strTemp;
		Handle hTemp;
		for (int attempt = 0; attempt < 20 && !hTemp.IsValid(); ++attempt)
		{
			strTemp.Format(_T("%s\\%s.vinatext-%lx-%llx-%d.tmp"), (LPCTSTR)FolderOf(strPath), (LPCTSTR)NameOf(strPath), ::GetCurrentProcessId(), ::GetTickCount64(), attempt);
			hTemp.Reset(::CreateFileW(strTemp, GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr));
			if (!hTemp.IsValid() && ::GetLastError() != ERROR_FILE_EXISTS) break;
		}
		if (!hTemp.IsValid())
		{
			const DWORD err = ::GetLastError();
			if (bExists && err == ERROR_ACCESS_DENIED)
			{
				// no right to create files in the folder, but maybe to write the file itself
				WriteResult r = WriteInPlace(strPath, parts);
				restoreAttributes();
				return r;
			}
			restoreAttributes();
			return Fail(err, Loc::T("file.cannot_create_a_temporary_file_next_to_the", L"Cannot create a temporary file next to the file"));
		}
		DWORD dwError = ERROR_SUCCESS;
		bool ok = WriteAll(hTemp.Get(), parts, dwError);
		if (ok && !::FlushFileBuffers(hTemp.Get())) { ok = false; dwError = ::GetLastError(); }
		if (!hTemp.Close() && ok) { ok = false; dwError = ::GetLastError(); }
		if (!ok)
		{
			::DeleteFileW(strTemp);
			restoreAttributes();
			return Fail(dwError, Loc::T("file.write_failed_the_file_on_disk_was_not_changed", L"Write failed (the file on disk was not changed)"));
		}

		WriteResult r;
		if (bExists)
		{
			if (::ReplaceFileW(strPath, strTemp, nullptr, REPLACEFILE_IGNORE_MERGE_ERRORS | REPLACEFILE_IGNORE_ACL_ERRORS, nullptr, nullptr))
			{
				r.strMethod = _T("replace");
			}
			else
			{
				const DWORD err = ::GetLastError();
				// ERROR_UNABLE_TO_MOVE_REPLACEMENT(_2): the original keeps its name and content; try a plain atomic rename
				if (::MoveFileExW(strTemp, strPath, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
				{
					r.strMethod = _T("rename");
				}
				else
				{
					::DeleteFileW(strTemp);
					restoreAttributes();
					return Fail(err, Loc::T("file.cannot_replace_the_file_the_file_on_disk_was", L"Cannot replace the file (the file on disk was not changed)"));
				}
			}
		}
		else
		{
			if (!::MoveFileExW(strTemp, strPath, MOVEFILE_WRITE_THROUGH))
			{
				const DWORD err = ::GetLastError();
				::DeleteFileW(strTemp);
				return Fail(err, Loc::T("file.cannot_create_the_file", L"Cannot create the file"));
			}
			r.strMethod = _T("create");
		}
		restoreAttributes();
		r.bOk = true;
		return r;
	}
}
