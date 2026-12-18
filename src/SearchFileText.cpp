/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "SearchFileText.h"
#include "AppSettings.h"
#include "Textfile.h"
#include <shlwapi.h>

namespace SearchFileText
{
	namespace
	{
		bool IsValidUtf8(const char* data, size_t length)
		{
			if (length == 0) return true;
			if (length > INT_MAX) return false;
			return ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, data, static_cast<int>(length), nullptr, 0) > 0;
		}

		bool WideToUtf8(const wchar_t* data, size_t length, std::string& utf8)
		{
			utf8.clear();
			if (length == 0) return true;
			if (length > INT_MAX) return false;
			const int nBytes = ::WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, data, static_cast<int>(length), nullptr, 0, nullptr, nullptr);
			if (nBytes <= 0) return false; // unpaired surrogate
			utf8.resize(nBytes);
			::WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, data, static_cast<int>(length), &utf8[0], nBytes, nullptr, nullptr);
			return true;
		}

		bool Utf8ToWide(const std::string& utf8, std::wstring& wide)
		{
			wide.clear();
			if (utf8.empty()) return true;
			if (utf8.size() > INT_MAX) return false;
			const int nChars = ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
			if (nChars <= 0) return false;
			wide.resize(nChars);
			::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), static_cast<int>(utf8.size()), &wide[0], nChars);
			return true;
		}

		bool TryCodePage(const std::string& bytes, UINT codePage, FileText& file)
		{
			const int n = static_cast<int>(bytes.size());
			const int nChars = ::MultiByteToWideChar(codePage, MB_ERR_INVALID_CHARS, bytes.data(), n, nullptr, 0);
			if (nChars <= 0) return false;
			std::wstring wide(nChars, L'\0');
			::MultiByteToWideChar(codePage, MB_ERR_INVALID_CHARS, bytes.data(), n, &wide[0], nChars);
			BOOL bUsedDefault = FALSE;
			const int nBack = ::WideCharToMultiByte(codePage, WC_NO_BEST_FIT_CHARS, wide.data(), nChars, nullptr, 0, nullptr, &bUsedDefault);
			if (nBack <= 0 || bUsedDefault) return false;
			std::string back(nBack, '\0');
			::WideCharToMultiByte(codePage, WC_NO_BEST_FIT_CHARS, wide.data(), nChars, &back[0], nBack, nullptr, &bUsedDefault);
			if (bUsedDefault || back != bytes) return false;
			if (!WideToUtf8(wide.data(), wide.size(), file.utf8)) return false;
			file.encoding = TextEncoding::Ansi;
			file.codePage = codePage;
			return true;
		}

		LoadStatus Decode(const std::string& bytes, FileText& file, bool bGuessLegacyEncoding)
		{
			const unsigned char* p = reinterpret_cast<const unsigned char*>(bytes.data());
			const size_t n = bytes.size();
			if (n >= 3 && p[0] == 0xEF && p[1] == 0xBB && p[2] == 0xBF)
			{
				file.encoding = TextEncoding::Utf8Bom;
				if (memchr(bytes.data() + 3, 0, n - 3)) return LoadStatus::Binary;
				if (!IsValidUtf8(bytes.data() + 3, n - 3)) return LoadStatus::Undecodable;
				file.utf8.assign(bytes, 3, std::string::npos);
				return LoadStatus::Ok;
			}
			if (n >= 2 && ((p[0] == 0xFF && p[1] == 0xFE) || (p[0] == 0xFE && p[1] == 0xFF)))
			{
				const bool bBigEndian = p[0] == 0xFE;
				file.encoding = bBigEndian ? TextEncoding::Utf16BE : TextEncoding::Utf16LE;
				if ((n - 2) % 2 != 0) return LoadStatus::Undecodable;
				std::wstring wide((n - 2) / 2, L'\0');
				for (size_t i = 0; i < wide.size(); ++i)
				{
					const unsigned char a = p[2 + 2 * i], b = p[3 + 2 * i];
					wide[i] = static_cast<wchar_t>(bBigEndian ? ((a << 8) | b) : ((b << 8) | a));
					if (wide[i] == L'\0') return LoadStatus::Binary;
				}
				return WideToUtf8(wide.data(), wide.size(), file.utf8) ? LoadStatus::Ok : LoadStatus::Undecodable;
			}
			if (memchr(bytes.data(), 0, n)) return LoadStatus::Binary;
			if (IsValidUtf8(bytes.data(), n))
			{
				file.encoding = TextEncoding::Utf8;
				file.utf8 = bytes;
				return LoadStatus::Ok;
			}
			// legacy code page, chosen like the editor does when it opens the file (uchardet when the automatic
			// detection is enabled, then the system code page); accepted only when it converts back to the same bytes
			if (n > INT_MAX) return LoadStatus::TooLarge;
			std::vector<UINT> candidates;
			if (AppSettingMgr.m_bEnableAutoDetectCodePage)
			{
				std::vector<char> copy(bytes.begin(), bytes.end());
				CString strName;
				const int nGuess = TextFile().GuessCodepage(copy.data(), copy.size(), strName);
				file.strDetectedCharset = strName;
				if (nGuess > 0 && nGuess != CP_UTF8 && nGuess != 1200 && nGuess != 1201) candidates.push_back(static_cast<UINT>(nGuess));
			}
			if (::GetACP() != CP_UTF8) candidates.push_back(::GetACP());
			if (bGuessLegacyEncoding) candidates.push_back(1252);
			for (const UINT codePage : candidates)
			{
				if (TryCodePage(bytes, codePage, file)) return LoadStatus::Ok;
			}
			return LoadStatus::Undecodable;
		}

		bool Encode(const FileText& file, const std::string& utf8, std::string& bytes)
		{
			bytes.clear();
			if (file.encoding == TextEncoding::Utf8 || file.encoding == TextEncoding::Utf8Bom)
			{
				if (!IsValidUtf8(utf8.data(), utf8.size())) return false;
				if (file.encoding == TextEncoding::Utf8Bom) bytes = "\xEF\xBB\xBF";
				bytes += utf8;
				return true;
			}
			std::wstring wide;
			if (!Utf8ToWide(utf8, wide)) return false;
			if (file.encoding == TextEncoding::Ansi)
			{
				if (wide.empty()) return true;
				BOOL bUsedDefault = FALSE;
				const int nBytes = ::WideCharToMultiByte(file.codePage, WC_NO_BEST_FIT_CHARS, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, &bUsedDefault);
				if (nBytes <= 0 || bUsedDefault) return false; // a character the code page cannot store
				bytes.resize(nBytes);
				::WideCharToMultiByte(file.codePage, WC_NO_BEST_FIT_CHARS, wide.data(), static_cast<int>(wide.size()), &bytes[0], nBytes, nullptr, &bUsedDefault);
				return !bUsedDefault;
			}
			const bool bBigEndian = file.encoding == TextEncoding::Utf16BE;
			bytes.reserve(2 + wide.size() * 2);
			bytes += bBigEndian ? "\xFE\xFF" : "\xFF\xFE";
			for (const wchar_t c : wide)
			{
				const char lo = static_cast<char>(c & 0xFF), hi = static_cast<char>((c >> 8) & 0xFF);
				if (bBigEndian) { bytes += hi; bytes += lo; }
				else { bytes += lo; bytes += hi; }
			}
			return true;
		}

		bool WriteAll(HANDLE hFile, const std::string& bytes)
		{
			size_t written = 0;
			while (written < bytes.size())
			{
				const DWORD chunk = static_cast<DWORD>((std::min)(bytes.size() - written, static_cast<size_t>(1 << 24)));
				DWORD done = 0;
				if (!::WriteFile(hFile, bytes.data() + written, chunk, &done, nullptr) || done != chunk) return false;
				written += done;
			}
			return true;
		}

		bool IsVersionControlFolder(const wchar_t* name)
		{
			return _wcsicmp(name, L".git") == 0 || _wcsicmp(name, L".svn") == 0 || _wcsicmp(name, L".hg") == 0;
		}

		void EnumerateFolder(const std::wstring& folder, bool bRecursive, const FileFilter& filter,
			const std::atomic<bool>& bCancel, std::vector<CString>& files)
		{
			WIN32_FIND_DATAW fd;
			const std::wstring pattern = folder + L"\\*";
			HANDLE hFind = ::FindFirstFileExW(pattern.c_str(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
			if (hFind == INVALID_HANDLE_VALUE) return;
			std::vector<std::wstring> subFolders;
			do
			{
				if (bCancel) break;
				if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
				const std::wstring path = folder + L"\\" + fd.cFileName;
				if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
				{
					if (!bRecursive) continue;
					if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue; // symbolic links / junctions: no loops
					if (IsVersionControlFolder(fd.cFileName) || filter.ExcludeFolder(fd.cFileName)) continue;
					subFolders.push_back(path);
				}
				else
				{
					const CString strPath(path.c_str());
					if (filter.MatchFile(strPath)) files.push_back(strPath);
				}
			} while (::FindNextFileW(hFind, &fd));
			::FindClose(hFind);
			for (const auto& sub : subFolders)
			{
				if (bCancel) return;
				EnumerateFolder(sub, bRecursive, filter, bCancel, files);
			}
		}
	}

	LoadStatus Load(const CString& strPath, FileText& file, ULONGLONG maxBytes, bool bGuessLegacyEncoding)
	{
		file = FileText();
		HANDLE hFile = ::CreateFileW(strPath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
			OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
		if (hFile == INVALID_HANDLE_VALUE)
		{
			const DWORD err = ::GetLastError();
			return (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND) ? LoadStatus::NotFound : LoadStatus::ReadFailed;
		}
		BY_HANDLE_FILE_INFORMATION info;
		if (!::GetFileInformationByHandle(hFile, &info))
		{
			::CloseHandle(hFile);
			return LoadStatus::ReadFailed;
		}
		file.size = (static_cast<ULONGLONG>(info.nFileSizeHigh) << 32) | info.nFileSizeLow;
		file.lastWrite = info.ftLastWriteTime;
		if (file.size > maxBytes)
		{
			::CloseHandle(hFile);
			return LoadStatus::TooLarge;
		}
		std::string bytes(static_cast<size_t>(file.size), '\0');
		size_t done = 0;
		bool bOk = true;
		while (done < bytes.size())
		{
			const DWORD chunk = static_cast<DWORD>((std::min)(bytes.size() - done, static_cast<size_t>(1 << 24)));
			DWORD read = 0;
			if (!::ReadFile(hFile, &bytes[done], chunk, &read, nullptr) || read == 0) { bOk = false; break; }
			done += read;
		}
		::CloseHandle(hFile);
		if (!bOk) return LoadStatus::ReadFailed;
		return Decode(bytes, file, bGuessLegacyEncoding);
	}

	SaveStatus Save(const CString& strPath, const FileText& file, const std::string& utf8)
	{
		std::string bytes;
		if (!Encode(file, utf8, bytes)) return SaveStatus::Unencodable;

		WIN32_FILE_ATTRIBUTE_DATA now;
		if (!::GetFileAttributesExW(strPath, GetFileExInfoStandard, &now)) return SaveStatus::WriteFailed;
		if (now.dwFileAttributes & FILE_ATTRIBUTE_READONLY) return SaveStatus::ReadOnly;
		const ULONGLONG nowSize = (static_cast<ULONGLONG>(now.nFileSizeHigh) << 32) | now.nFileSizeLow;
		if (nowSize != file.size || ::CompareFileTime(&now.ftLastWriteTime, &file.lastWrite) != 0) return SaveStatus::ChangedOnDisk;

		CString strTemp;
		strTemp.Format(_T("%s.vinatext-%08lx%08llx.tmp"), (LPCTSTR)strPath, ::GetCurrentThreadId(), ::GetTickCount64());
		HANDLE hTemp = ::CreateFileW(strTemp, GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (hTemp == INVALID_HANDLE_VALUE) return SaveStatus::WriteFailed;
		const bool bWritten = WriteAll(hTemp, bytes) && ::FlushFileBuffers(hTemp);
		::CloseHandle(hTemp);
		if (!bWritten)
		{
			::DeleteFileW(strTemp);
			return SaveStatus::WriteFailed;
		}
		// ReplaceFile keeps the attributes, security and creation time of the original file
		if (!::ReplaceFileW(strPath, strTemp, nullptr, REPLACEFILE_IGNORE_MERGE_ERRORS, nullptr, nullptr))
		{
			if (!::MoveFileExW(strTemp, strPath, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
			{
				::DeleteFileW(strTemp);
				return SaveStatus::WriteFailed;
			}
		}
		return SaveStatus::Ok;
	}

	CString Describe(LoadStatus status)
	{
		switch (status)
		{
		case LoadStatus::Ok: return _T("ok");
		case LoadStatus::NotFound: return Loc::T("search.file_not_found", L"file not found");
		case LoadStatus::ReadFailed: return Loc::T("search.cannot_be_read", L"cannot be read");
		case LoadStatus::Binary: return Loc::T("search.binary_file", L"binary file");
		case LoadStatus::TooLarge: return Loc::T("search.file_too_large", L"file too large");
		case LoadStatus::Undecodable: return Loc::T("search.unknown_text_encoding", L"unknown text encoding");
		}
		return _T("error");
	}

	CString Describe(SaveStatus status)
	{
		switch (status)
		{
		case SaveStatus::Ok: return _T("ok");
		case SaveStatus::ChangedOnDisk: return Loc::T("search.changed_on_disk_during_the_replacement_not", L"changed on disk during the replacement, not written");
		case SaveStatus::ReadOnly: return _T("read-only");
		case SaveStatus::Unencodable: return Loc::T("search.replacement_text_cannot_be_stored_in_the", L"replacement text cannot be stored in the encoding of the file");
		case SaveStatus::WriteFailed: return Loc::T("search.cannot_be_written", L"cannot be written");
		}
		return _T("error");
	}

	FileFilter::FileFilter(const CString& strPatterns)
	{
		int nStart = 0;
		CString strAll = strPatterns;
		strAll.Replace(_T(','), _T(';'));
		while (nStart >= 0)
		{
			CString strPattern = strAll.Tokenize(_T(";"), nStart);
			if (nStart < 0) break;
			strPattern.Trim();
			if (strPattern.IsEmpty()) continue;
			if (strPattern[0] == _T('!'))
			{
				strPattern = strPattern.Mid(1).Trim();
				if (!strPattern.IsEmpty()) m_excludes.push_back(strPattern);
			}
			else if (strPattern == _T("*") || strPattern == _T("*.*"))
			{
				m_includes.clear();
				m_bAllFiles = true;
				break;
			}
			else
			{
				m_includes.push_back(strPattern);
				m_bAllFiles = false;
			}
		}
		if (m_bAllFiles) m_includes.clear();
		// keep the exclusions written after a "*.*"
		while (nStart >= 0)
		{
			CString strPattern = strAll.Tokenize(_T(";"), nStart);
			if (nStart < 0) break;
			strPattern.Trim();
			if (strPattern.GetLength() > 1 && strPattern[0] == _T('!')) m_excludes.push_back(strPattern.Mid(1).Trim());
		}
	}

	bool FileFilter::MatchFile(const CString& strPath) const
	{
		const LPCWSTR szName = ::PathFindFileNameW(strPath);
		for (const auto& strExclude : m_excludes)
		{
			if (::PathMatchSpecW(szName, strExclude)) return false;
		}
		if (m_bAllFiles) return true;
		for (const auto& strInclude : m_includes)
		{
			if (::PathMatchSpecW(szName, strInclude)) return true;
		}
		return false;
	}

	bool FileFilter::ExcludeFolder(const CString& strFolderName) const
	{
		for (const auto& strExclude : m_excludes)
		{
			if (::PathMatchSpecW(strFolderName, strExclude)) return true;
		}
		return false;
	}

	void EnumerateFiles(const CString& strFolder, bool bRecursive, const FileFilter& filter,
		const std::atomic<bool>& bCancel, std::vector<CString>& files)
	{
		std::wstring folder(strFolder);
		while (folder.size() > 3 && (folder.back() == L'\\' || folder.back() == L'/')) folder.pop_back();
		if (folder.size() == 3 && folder.back() == L'\\') folder.pop_back(); // "C:\" -> "C:"
		EnumerateFolder(folder, bRecursive, filter, bCancel, files);
	}

	CString PathKey(const CString& strPath)
	{
		wchar_t buffer[4096];
		const DWORD n = ::GetFullPathNameW(strPath, _countof(buffer), buffer, nullptr);
		CString strKey = (n > 0 && n < _countof(buffer)) ? CString(buffer, n) : strPath;
		strKey.Replace(_T('/'), _T('\\'));
		strKey.MakeLower();
		return strKey;
	}

	std::string ToUtf8(const CString& strText)
	{
		std::string utf8;
		WideToUtf8(strText.GetString(), strText.GetLength(), utf8);
		return utf8;
	}

	CString FromUtf8(const std::string& utf8)
	{
		std::wstring wide;
		if (!Utf8ToWide(utf8, wide)) return CString();
		return CString(wide.c_str(), static_cast<int>(wide.size()));
	}

	void WaitForThread(HANDLE hThread, const std::function<void()>& onTick)
	{
		bool bQuit = false;
		int nQuitCode = 0;
		ULONGLONG lastTick = 0;
		for (;;)
		{
			const DWORD r = ::MsgWaitForMultipleObjects(1, &hThread, FALSE, 100, QS_ALLINPUT);
			if (r == WAIT_OBJECT_0 || r == WAIT_FAILED) break;
			MSG msg;
			while (::PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE))
			{
				if (msg.message == WM_QUIT)
				{
					bQuit = true;
					nQuitCode = static_cast<int>(msg.wParam);
					continue;
				}
				if (!AfxPreTranslateMessage(&msg))
				{
					::TranslateMessage(&msg);
					::DispatchMessage(&msg);
				}
				if (::WaitForSingleObject(hThread, 0) == WAIT_OBJECT_0) break;
			}
			const ULONGLONG now = ::GetTickCount64();
			if (onTick && now - lastTick >= 100)
			{
				lastTick = now;
				onTick();
			}
		}
		if (bQuit) ::PostQuitMessage(nQuitCode);
	}
}
