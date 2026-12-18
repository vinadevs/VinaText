/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// Built without the precompiled header (no MFC): see MarkdownResource.h.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <string>
#include <vector>
#include "MarkdownResource.h"
#include "Localization.h"

namespace Markdown
{
	namespace
	{
		std::wstring Lower(std::wstring s)
		{
			if (!s.empty()) ::CharLowerBuffW(&s[0], static_cast<DWORD>(s.size()));
			return s;
		}

		bool StartsWithNoCase(const std::wstring& s, const std::wstring& prefix)
		{
			return s.size() >= prefix.size() && ::CompareStringOrdinal(s.c_str(), static_cast<int>(prefix.size()), prefix.c_str(), static_cast<int>(prefix.size()), TRUE) == CSTR_EQUAL;
		}

		int HexValue(char c)
		{
			if (c >= '0' && c <= '9') return c - '0';
			if (c >= 'a' && c <= 'f') return c - 'a' + 10;
			if (c >= 'A' && c <= 'F') return c - 'A' + 10;
			return -1;
		}

		std::string Decode(const std::string& s)
		{
			std::string out;
			out.reserve(s.size());
			for (size_t i = 0; i < s.size(); ++i)
			{
				if (s[i] == '%' && i + 2 < s.size() && HexValue(s[i + 1]) >= 0 && HexValue(s[i + 2]) >= 0)
				{
					out += static_cast<char>(HexValue(s[i + 1]) * 16 + HexValue(s[i + 2]));
					i += 2;
				}
				else out += s[i];
			}
			return out;
		}

		std::wstring FullPath(const std::wstring& path)
		{
			if (path.empty()) return std::wstring();
			const DWORD n = ::GetFullPathNameW(path.c_str(), 0, nullptr, nullptr);
			if (n == 0 || n > 32768) return std::wstring();
			std::wstring out(n, L'\0');
			const DWORD m = ::GetFullPathNameW(path.c_str(), n, &out[0], nullptr);
			if (m == 0 || m >= n) return std::wstring();
			out.resize(m);
			return out;
		}

		bool IsDevicePath(const std::wstring& p)
		{
			return StartsWithNoCase(p, L"\\\\?\\") || StartsWithNoCase(p, L"\\\\.\\") || StartsWithNoCase(p, L"\\??\\");
		}

		bool IsUnc(const std::wstring& p) { return p.size() >= 2 && p[0] == L'\\' && p[1] == L'\\'; }

		// path names a file inside folder (or the folder itself when bAllowSelf)
		bool IsInside(const std::wstring& path, const std::wstring& folder)
		{
			if (folder.empty()) return false;
			std::wstring f = folder;
			if (f.back() != L'\\') f += L'\\';
			return StartsWithNoCase(path, f);
		}

		// the path with links and junctions followed ("\\?\" removed); empty when it can not be opened
		std::wstring FinalPath(const std::wstring& path)
		{
			HANDLE h = ::CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
			if (h == INVALID_HANDLE_VALUE) return std::wstring();
			std::vector<wchar_t> buffer(33000);
			const DWORD n = ::GetFinalPathNameByHandleW(h, buffer.data(), static_cast<DWORD>(buffer.size()), FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
			::CloseHandle(h);
			if (n == 0 || n >= buffer.size()) return std::wstring();
			std::wstring s(buffer.data(), n);
			if (StartsWithNoCase(s, L"\\\\?\\UNC\\")) s = L"\\\\" + s.substr(8);
			else if (StartsWithNoCase(s, L"\\\\?\\")) s = s.substr(4);
			return s;
		}

		bool IsRemoteDrive(const std::wstring& path)
		{
			if (IsUnc(path)) return true;
			if (path.size() < 3 || path[1] != L':') return true;
			const wchar_t root[4] = { path[0], L':', L'\\', 0 };
			const UINT type = ::GetDriveTypeW(root);
			return type == DRIVE_REMOTE || type == DRIVE_NO_ROOT_DIR || type == DRIVE_UNKNOWN;
		}

		bool Allowed(const std::wstring& path, const std::wstring& folder, LocalPolicy policy, std::string& reason)
		{
			if (IsDevicePath(path)) { reason = Loc::U("markdown.device_path", L"device path"); return false; }
			const bool inside = IsInside(path, folder);
			if (policy == LocalPolicy::DocumentFolder && !inside) { reason = Loc::U("markdown.outside_the_folder_of_the_document", L"outside the folder of the document"); return false; }
			if (policy == LocalPolicy::AnyLocal && !inside && IsRemoteDrive(path)) { reason = Loc::U("markdown.network_location", L"network location"); return false; }
			return true;
		}
	}

	std::wstring Utf8ToWide(const std::string& s)
	{
		if (s.empty()) return std::wstring();
		const int n = ::MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
		std::wstring out(n > 0 ? n : 0, L'\0');
		if (n > 0) ::MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &out[0], n);
		return out;
	}

	std::string WideToUtf8(const std::wstring& s)
	{
		if (s.empty()) return std::string();
		const int n = ::WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
		std::string out(n > 0 ? n : 0, '\0');
		if (n > 0) ::WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &out[0], n, nullptr, nullptr);
		return out;
	}

	bool IsImageExtension(const std::wstring& path)
	{
		return !ImageContentType(path).empty();
	}

	std::wstring ImageContentType(const std::wstring& path)
	{
		const size_t dot = path.find_last_of(L".\\/");
		if (dot == std::wstring::npos || path[dot] != L'.') return std::wstring();
		const std::wstring ext = Lower(path.substr(dot + 1));
		if (ext == L"png" || ext == L"apng") return L"image/png";
		if (ext == L"jpg" || ext == L"jpeg" || ext == L"jfif") return L"image/jpeg";
		if (ext == L"gif") return L"image/gif";
		if (ext == L"bmp") return L"image/bmp";
		if (ext == L"webp") return L"image/webp";
		if (ext == L"svg") return L"image/svg+xml";
		if (ext == L"ico") return L"image/x-icon";
		if (ext == L"avif") return L"image/avif";
		return std::wstring();
	}

	LocalPath ResolveLocalPath(const std::wstring& documentFolder, const std::string& address, LocalPolicy policy, bool bImage)
	{
		LocalPath r;
		if (policy == LocalPolicy::None) { r.reason = Loc::U("markdown.local_files_are_turned_off", L"local files are turned off"); return r; }
		std::string a = address;
		while (!a.empty() && (a.front() == ' ' || a.front() == '\t')) a.erase(0, 1);
		while (!a.empty() && (a.back() == ' ' || a.back() == '\t')) a.pop_back();
		if (a.empty()) { r.reason = Loc::U("markdown.empty_address", L"empty address"); return r; }
		for (unsigned char c : a) if (c < 0x20 || c == 0x7F) { r.reason = Loc::U("markdown.control_character", L"control character"); return r; }

		bool relative = true;
		if (a.size() >= 5 && _strnicmp(a.c_str(), "file:", 5) == 0)
		{
			a.erase(0, 5);
			if (a.compare(0, 11, "//localhost") == 0) a.erase(0, 11);
			if (a.compare(0, 3, "///") == 0) a.erase(0, 3);
			else if (a.compare(0, 2, "//") == 0) { r.reason = Loc::U("markdown.network_location", L"network location"); return r; }
			else if (a.compare(0, 1, "/") == 0) a.erase(0, 1);
			relative = false;
		}
		// the fragment (links) and the query (never part of a local file name)
		const size_t hash = a.find('#');
		if (hash != std::string::npos) { r.fragment = Decode(a.substr(hash + 1)); a.resize(hash); }
		const size_t query = a.find('?');
		if (query != std::string::npos) a.resize(query);
		std::wstring p = Utf8ToWide(Decode(a));
		for (auto& c : p) if (c == L'/') c = L'\\';
		if (p.find(L'\0') != std::wstring::npos) { r.reason = Loc::U("markdown.invalid_name", L"invalid name"); return r; }
		if (p.size() >= 2 && p[1] == L':') relative = false;
		else if (IsUnc(p)) relative = false;
		if (p.find_first_of(L"*?\"<>|") != std::wstring::npos) { r.reason = Loc::U("markdown.invalid_name", L"invalid name"); return r; }
		const size_t colon = p.find(L':');
		if (colon != std::wstring::npos && (relative || colon != 1 || p.find(L':', colon + 1) != std::wstring::npos)) { r.reason = Loc::U("markdown.alternate_data_stream", L"alternate data stream"); return r; }

		const std::wstring folder = FullPath(documentFolder);
		if (relative)
		{
			if (folder.empty()) { r.reason = Loc::U("markdown.the_document_is_not_saved_in_a_folder", L"the document is not saved in a folder"); return r; }
			while (!p.empty() && p.front() == L'\\') p.erase(0, 1);
			if (p.empty()) { r.reason = Loc::U("markdown.empty_address", L"empty address"); return r; }
			p = folder + (folder.back() == L'\\' ? L"" : L"\\") + p;
		}
		const std::wstring full = FullPath(p);
		if (full.empty()) { r.reason = Loc::U("markdown.invalid_path", L"invalid path"); return r; }
		if (!Allowed(full, folder, policy, r.reason)) return r;
		if (bImage && !IsImageExtension(full)) { r.reason = Loc::U("markdown.not_an_image_file", L"not an image file"); return r; }
		r.path = full;
		const DWORD attributes = ::GetFileAttributesW(full.c_str());
		if (attributes == INVALID_FILE_ATTRIBUTES) { r.missing = true; r.reason = Loc::U("markdown.no_such_file", L"no such file"); return r; }
		r.directory = (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
		if (bImage && r.directory) { r.reason = Loc::U("markdown.a_folder", L"a folder"); return r; }
		// links and junctions: the place they lead to must be allowed too
		const std::wstring final = FinalPath(full);
		if (final.empty()) { r.reason = Loc::U("markdown.can_not_be_opened", L"cannot be opened"); return r; }
		const std::wstring finalFolder = folder.empty() ? std::wstring() : FinalPath(folder);
		if (!Allowed(final, finalFolder.empty() ? folder : finalFolder, policy, r.reason)) { r.reason += " (link target)"; return r; }
		r.ok = true;
		return r;
	}

	LoadedFile LoadImageFile(const std::wstring& documentFolder, const std::string& address, LocalPolicy policy, size_t maxBytes)
	{
		LoadedFile f;
		const LocalPath p = ResolveLocalPath(documentFolder, address, policy, true);
		if (!p.ok) { f.status = p.missing ? 404 : 403; f.reason = p.reason; return f; }
		HANDLE h = ::CreateFileW(p.path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
		if (h == INVALID_HANDLE_VALUE) { f.status = 404; f.reason = Loc::U("markdown.can_not_be_opened", L"cannot be opened"); return f; }
		LARGE_INTEGER size = {};
		if (::GetFileType(h) != FILE_TYPE_DISK || !::GetFileSizeEx(h, &size)) { ::CloseHandle(h); f.status = 403; f.reason = Loc::U("markdown.not_a_file", L"not a file"); return f; }
		if (size.QuadPart > static_cast<LONGLONG>(maxBytes)) { ::CloseHandle(h); f.status = 413; f.reason = Loc::U("markdown.too_large", L"too large"); return f; }
		f.data.resize(static_cast<size_t>(size.QuadPart));
		size_t done = 0;
		while (done < f.data.size())
		{
			DWORD read = 0;
			const DWORD want = static_cast<DWORD>((std::min)(f.data.size() - done, static_cast<size_t>(1u << 20)));
			if (!::ReadFile(h, &f.data[done], want, &read, nullptr) || read == 0) break;
			done += read;
		}
		::CloseHandle(h);
		f.data.resize(done);
		f.status = 200;
		f.contentType = ImageContentType(p.path);
		return f;
	}
}
