/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "ArchiveCore.h"
#include "Localization.h"
#include <shlwapi.h>
#include <algorithm>
#include <cwctype>
#include <initializer_list>

#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "user32.lib")

namespace Archive
{
	const wchar_t* ErrorText(Error error)
	{
		switch (error)
		{
		case Error::None: return Loc::T("archive.no_error", L"No error.");
		case Error::NotFound: return Loc::T("archive.the_file_does_not_exist", L"The file does not exist.");
		case Error::AccessDenied: return Loc::T("archive.the_file_cannot_be_read_access_is_denied_or", L"The file cannot be read: access is denied, or another program has locked it.");
		case Error::ReadFailed: return Loc::T("archive.the_file_could_not_be_read", L"The file could not be read.");
		case Error::BackendMissing: return Loc::T("archive.the_archive_component_vinatextarchive_dll_is", L"The archive component (VinaTextArchive.dll) is missing or damaged. Install VinaText again.");
		case Error::Empty: return Loc::T("archive.the_file_is_empty_0_bytes", L"The file is empty (0 bytes).");
		case Error::NotArchive: return Loc::T("archive.the_file_is_not_a_zip_rar_or_7z", L"The file is not a ZIP, RAR or 7z archive.");
		case Error::UnsupportedVersion: return Loc::T("archive.the_archive_uses_a_feature_this_viewer_does", L"The archive uses a feature this viewer does not support. It is not necessarily damaged.");
		case Error::UnsupportedMethod: return Loc::T("archive.the_entry_uses_a_compression_or_encryption", L"The entry uses a compression or encryption method this viewer does not support. It is not necessarily damaged.");
		case Error::Corrupt: return Loc::T("archive.the_archive_is_damaged", L"The archive is damaged.");
		case Error::Truncated: return Loc::T("archive.the_archive_is_incomplete_the_file_ends_too", L"The archive is incomplete: the file ends too early.");
		case Error::PasswordRequired: return Loc::T("archive.a_password_is_required", L"A password is required.");
		case Error::WrongPassword: return Loc::T("archive.the_password_is_wrong", L"The password is wrong.");
		case Error::VolumeMissing: return Loc::T("archive.another_part_of_this_multi_volume_archive_is", L"Another part of this multi-volume archive is missing. All parts must be in the same folder.");
		case Error::Changed: return Loc::T("archive.the_archive_was_changed_by_another_program", L"The archive was changed by another program. Refresh it first.");
		case Error::LimitExceeded: return Loc::T("archive.a_safety_limit_was_reached", L"A safety limit was reached.");
		case Error::EntryNotFound: return Loc::T("archive.the_entry_is_no_longer_in_the_archive", L"The entry is no longer in the archive.");
		case Error::Cancelled: return Loc::T("common.cancelled", L"Cancelled.");
		case Error::OutOfMemory: return Loc::T("archive.there_is_not_enough_memory", L"There is not enough memory.");
		case Error::TempFailed: return Loc::T("archive.the_temporary_file_could_not_be_written", L"The temporary file could not be written.");
		}
		return Loc::T("archive.unknown_error", L"Unknown error.");
	}

	// ----------------------------------------------------------------------------------------------- kinds

	Kind DetectKind(const void* head, size_t size)
	{
		const uint8_t* p = static_cast<const uint8_t*>(head);
		auto is = [&](std::initializer_list<int> signature)
		{
			if (size < signature.size()) return false;
			size_t i = 0;
			for (int b : signature) if (p[i++] != b) return false;
			return true;
		};
		if (is({ 'P', 'K', 3, 4 }) || is({ 'P', 'K', 5, 6 }) || is({ 'P', 'K', 7, 8 }) || is({ 'P', 'K', 6, 6 }) || is({ 'P', 'K', '0', '0', 'P', 'K' })) return Kind::Zip;
		if (is({ 'R', 'a', 'r', '!', 0x1A, 7, 1, 0 })) return Kind::Rar5;
		if (is({ 'R', 'a', 'r', '!', 0x1A, 7, 0 })) return Kind::Rar4;
		if (is({ '7', 'z', 0xBC, 0xAF, 0x27, 0x1C })) return Kind::SevenZip;
		return Kind::Unknown;
	}

	std::wstring Lower(std::wstring s)
	{
		if (!s.empty()) ::CharLowerBuffW(&s[0], static_cast<DWORD>(s.size()));
		return s;
	}

	std::wstring ExtensionOf(const std::wstring& name)
	{
		const size_t dot = name.find_last_of(L'.');
		const size_t slash = name.find_last_of(L"/\\");
		if (dot == std::wstring::npos || dot + 1 >= name.size() || name.size() - dot > 16) return std::wstring();
		if (slash != std::wstring::npos && dot < slash) return std::wstring();
		return Lower(name.substr(dot));
	}

	Kind KindFromPath(const std::wstring& path)
	{
		const std::wstring e = ExtensionOf(path);
		return e == L".zip" ? Kind::Zip : e == L".rar" ? Kind::Rar5 : e == L".7z" ? Kind::SevenZip : Kind::Unknown;
	}

	const wchar_t* KindName(Kind kind)
	{
		switch (kind)
		{
		case Kind::Zip: return Loc::T("archive.zip_archive", L"ZIP archive");
		case Kind::Rar4: return Loc::T("archive.rar_archive_version_4", L"RAR archive (version 4)");
		case Kind::Rar5: return Loc::T("archive.rar_archive_version_5", L"RAR archive (version 5)");
		case Kind::SevenZip: return Loc::T("archive.7z_archive", L"7z archive");
		default: return Loc::T("archive.archive", L"Archive");
		}
	}

	namespace
	{
		uint64_t Le64(const uint8_t* p)
		{
			uint64_t v = 0;
			for (int i = 7; i >= 0; --i) v = (v << 8) | p[i];
			return v;
		}

		// the number format and the few records of a packed 7z header (DOC/7zFormat.txt of the 7-Zip source)
		struct HeaderReader
		{
			const uint8_t* p;
			const uint8_t* end;
			bool ok;
			uint8_t Byte() { if (p >= end) { ok = false; return 0; } return *p++; }
			uint64_t Number()
			{
				const uint8_t first = Byte();
				uint8_t mask = 0x80;
				uint64_t value = 0;
				for (int i = 0; i < 8; ++i)
				{
					if ((first & mask) == 0)
					{
						const uint64_t high = first & (mask - 1u);
						return value + (high << (8 * i));
					}
					value |= static_cast<uint64_t>(Byte()) << (8 * i);
					mask = static_cast<uint8_t>(mask >> 1);
				}
				return value;
			}
			void Skip(uint64_t n) { if (n > static_cast<uint64_t>(end - p)) { ok = false; p = end; } else p += n; }
			void Digests(uint64_t count)
			{
				uint64_t defined = count;
				if (Byte() == 0)
				{
					defined = 0;
					uint8_t b = 0, mask = 0;
					for (uint64_t i = 0; i < count && ok; ++i)
					{
						if (mask == 0) { b = Byte(); mask = 0x80; }
						if (b & mask) ++defined;
						mask = static_cast<uint8_t>(mask >> 1);
					}
				}
				Skip(defined * 4);
			}
		};
	}

	SevenZipStart ReadSevenZipStart(const uint8_t* h)
	{
		SevenZipStart s;
		if (DetectKind(h, 32) != Kind::SevenZip) return s;
		s.headerOffset = Le64(h + 12);
		s.headerSize = Le64(h + 20);
		s.valid = true;
		return s;
	}

	bool SevenZipHeaderUnpackSize(const uint8_t* header, size_t size, uint64_t& unpackSize)
	{
		unpackSize = 0;
		if (size == 0) return true;
		HeaderReader r{ header, header + size, true };
		const uint64_t type = r.Number();
		if (type == 1) return r.ok;          // a plain header
		if (type != 0x17) return false;      // neither a header nor an encoded one
		uint64_t id = r.Number();
		if (id == 6)                         // pack info
		{
			r.Number();
			const uint64_t numPack = r.Number();
			if (numPack > 64) return false;
			for (id = r.Number(); r.ok && id != 0; id = r.Number())
			{
				if (id == 9) { for (uint64_t i = 0; i < numPack; ++i) r.Number(); }
				else if (id == 10) r.Digests(numPack);
				else return false;
			}
			id = r.Number();
		}
		if (!r.ok || id != 7) return false;  // unpack info
		if (r.Number() != 11) return false;  // folders
		const uint64_t numFolders = r.Number();
		if (numFolders > 64 || r.Byte() != 0) return false;   // external definitions are not used in a header
		std::vector<uint64_t> outStreams;
		for (uint64_t f = 0; f < numFolders && r.ok; ++f)
		{
			const uint64_t coders = r.Number();
			if (coders == 0 || coders > 32) return false;
			uint64_t in = 0, out = 0;
			for (uint64_t c = 0; c < coders && r.ok; ++c)
			{
				const uint8_t main = r.Byte();
				if (main & 0xC0) return false;
				r.Skip(main & 0xF);
				uint64_t ci = 1, co = 1;
				if (main & 0x10)
				{
					ci = r.Number(); co = r.Number();
					if (ci > 32 || co > 32) return false;
				}
				if (main & 0x20) r.Skip(r.Number());
				in += ci;
				out += co;
			}
			if (out == 0 || in + 1 < out) return false;
			for (uint64_t b = 0; b + 1 < out && r.ok; ++b) { r.Number(); r.Number(); }
			const uint64_t packed = in - (out - 1);
			if (packed > 1) for (uint64_t i = 0; i < packed && r.ok; ++i) r.Number();
			outStreams.push_back(out);
		}
		if (!r.ok || r.Number() != 12) return false;   // sizes of the coders
		for (uint64_t streams : outStreams)
		{
			uint64_t biggest = 0;
			for (uint64_t o = 0; o < streams; ++o) biggest = (std::max)(biggest, r.Number());
			if (!r.ok || biggest > (1ull << 60)) return false;
			unpackSize += biggest;
		}
		return r.ok;
	}

	uint64_t MethodMemory(const std::wstring& method)
	{
		// parts are separated by spaces ("BCJ2 LZMA:26 LZMA:20:lc0:lp2"), parameters by ':'
		uint64_t biggest = 0;
		size_t start = 0;
		const std::wstring m = Lower(method);
		auto startsWith = [](const std::wstring& s, const wchar_t* prefix) { return s.compare(0, wcslen(prefix), prefix) == 0; };
		while (start < m.size())
		{
			size_t end = m.find(L' ', start);
			if (end == std::wstring::npos) end = m.size();
			const std::wstring part = m.substr(start, end - start);
			start = end + 1;
			size_t colon = part.find(L':');
			if (colon == std::wstring::npos || colon == 0) continue;
			const bool ppmd = startsWith(part, L"ppmd");
			if (!ppmd && !startsWith(part, L"lzma") && !startsWith(part, L"xz") && !startsWith(part, L"zstd") && !startsWith(part, L"v") && !startsWith(part, L"m") && !startsWith(part, L"rar")) continue;
			while (colon != std::wstring::npos)
			{
				const size_t next = part.find(L':', colon + 1);
				std::wstring value = part.substr(colon + 1, next == std::wstring::npos ? std::wstring::npos : next - colon - 1);
				colon = next;
				if (startsWith(value, L"mem")) value = value.substr(3);
				else if (ppmd) continue;          // "o32": the order
				if (value.empty() || !iswdigit(value[0])) continue;
				wchar_t* stop = nullptr;
				const uint64_t n = (std::min)(wcstoull(value.c_str(), &stop, 10), 1ull << 40);
				uint64_t bytes = 0;
				if (*stop == 0) bytes = n < 48 ? 1ull << n : n;
				else if (*stop == L'k') bytes = n << 10;
				else if (*stop == L'm') bytes = n << 20;
				else if (*stop == L'g') bytes = n << 30;
				else if (*stop == L'b') bytes = n;
				biggest = (std::max)(biggest, bytes);
				if (!ppmd) break;                 // the first parameter is the dictionary
			}
		}
		return biggest;
	}

	// ----------------------------------------------------------------------------------------------- names

	namespace
	{
		bool IsDirectionCharacter(wchar_t c)
		{
			return (c >= 0x202A && c <= 0x202E) || (c >= 0x2066 && c <= 0x2069) || c == 0x200E || c == 0x200F || c == 0x061C;
		}

		bool IsReservedDeviceName(const std::wstring& component)
		{
			std::wstring base = Lower(component.substr(0, component.find(L'.')));
			while (!base.empty() && base.back() == L' ') base.pop_back();
			static const wchar_t* const names[] = { L"con", L"prn", L"aux", L"nul", L"conin$", L"conout$" };
			for (const wchar_t* n : names) if (base == n) return true;
			return base.size() == 4 && (base.compare(0, 3, L"com") == 0 || base.compare(0, 3, L"lpt") == 0)
				&& ((base[3] >= L'0' && base[3] <= L'9') || base[3] == 0xB9 || base[3] == 0xB2 || base[3] == 0xB3);
		}
	}

	SafeName MakeDisplayName(const std::wstring& component)
	{
		SafeName s;
		s.text = component;
		for (wchar_t& c : s.text)
		{
			// a name must not look like another one ("exe.txt" written right to left) nor break the list
			if (c < 0x20 || c == 0x7F || (c >= 0x80 && c < 0xA0) || IsDirectionCharacter(c) || c == 0x2028 || c == 0x2029) { c = 0xFFFD; s.flags |= NameControl; }
		}
		if (component == L"..") s.flags |= NameTraversal;
		if (component.size() >= 2 && component[1] == L':' && iswalpha(component[0])) s.flags |= NameAbsolute;
		else if (component.find(L':') != std::wstring::npos) s.flags |= NameStream;
		if (IsReservedDeviceName(component)) s.flags |= NameReserved;
		if (!component.empty() && component != L".." && (component.back() == L' ' || component.back() == L'.')) s.flags |= NameTrailing;
		if (s.text.empty()) s.text = Loc::T("archive.no_name", L"(no name)");
		return s;
	}

	std::vector<std::wstring> SplitPath(const std::wstring& path, uint32_t maxDepth, bool& absolute)
	{
		std::vector<std::wstring> parts;
		absolute = !path.empty() && (path[0] == L'/' || path[0] == L'\\');
		size_t start = 0;
		while (start <= path.size())
		{
			size_t end = path.find_first_of(L"/\\", start);
			if (end == std::wstring::npos) end = path.size();
			if (parts.size() >= maxDepth)
			{
				// a hostile depth: the rest stays in one name
				std::wstring rest = path.substr(start);
				while (!rest.empty() && (rest.back() == L'/' || rest.back() == L'\\')) rest.pop_back();
				if (!rest.empty()) parts.push_back(rest);
				break;
			}
			const std::wstring part = path.substr(start, end - start);
			if (!part.empty() && part != L".") parts.push_back(part);
			start = end + 1;
		}
		return parts;
	}

	std::wstring FormatCount(uint64_t n)
	{
		std::wstring s = std::to_wstring(n);
		for (int i = static_cast<int>(s.size()) - 3; i > 0; i -= 3) s.insert(static_cast<size_t>(i), L",");
		return s;
	}

	std::wstring FormatSize(uint64_t bytes)
	{
		if (bytes < 1024) return Loc::W("common.bytes", L"{1} {1|byte|bytes}", Loc::Arg(bytes, FormatCount(bytes)));
		static const wchar_t* const units[] = { L"KB", L"MB", L"GB", L"TB", L"PB", L"EB" };
		double v = static_cast<double>(bytes) / 1024.0;
		int u = 0;
		while (v >= 1023.95 && u < 5) { v /= 1024.0; ++u; }
		wchar_t text[48];
		swprintf_s(text, L"%s %s", Loc::Decimal(v, v < 10 ? 2 : v < 100 ? 1 : 0).c_str(), units[u]);
		return text;
	}

	std::wstring FormatTime(const FILETIME& t)
	{
		if (t.dwLowDateTime == 0 && t.dwHighDateTime == 0) return std::wstring();
		SYSTEMTIME utc, local;
		if (!::FileTimeToSystemTime(&t, &utc) || !::SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local)) return std::wstring();
		wchar_t text[48];
		swprintf_s(text, L"%04u-%02u-%02u %02u:%02u", local.wYear, local.wMonth, local.wDay, local.wHour, local.wMinute);
		return text;
	}

	std::wstring FormatAttributes(uint32_t a)
	{
		std::wstring s;
		if (a & FILE_ATTRIBUTE_DIRECTORY) s += L'D';
		if (a & FILE_ATTRIBUTE_READONLY) s += L'R';
		if (a & FILE_ATTRIBUTE_HIDDEN) s += L'H';
		if (a & FILE_ATTRIBUTE_SYSTEM) s += L'S';
		if (a & FILE_ATTRIBUTE_ARCHIVE) s += L'A';
		return s;
	}

	Content ContentFromName(const std::wstring& name)
	{
		const std::wstring e = ExtensionOf(name) + L" ";
		auto in = [&](const wchar_t* list) { return e.size() > 1 && wcsstr(list, e.c_str()) != nullptr; };
		if (in(L".md .markdown .mdown .mkd .mdwn ")) return Content::Markdown;
		if (in(L".pdf ")) return Content::Pdf;
		if (in(L".docx .dotx ")) return Content::Word;
		if (in(L".xlsx .xltx ")) return Content::Excel;
		if (in(L".pptx .potx .ppsx ")) return Content::PowerPoint;
		if (in(L".zip .rar .7z ")) return Content::Archive;
		if (in(L".png .jpg .jpeg .jpe .jfif .bmp .dib .gif .tif .tiff .ico .webp .heic .heif .avif .jxr .wdp .dds ")) return Content::Image;
		if (in(L".mp3 .wav .wma .aac .m4a .flac .mid .midi .ogg .opus ")) return Content::Audio;
		if (in(L".mp4 .avi .wmv .mkv .mov .m4v .mpg .mpeg .flv .webm .3gp ")) return Content::Video;
		// programs and files Windows would run: only their properties are shown
		if (in(L".exe .dll .msi .msix .msixbundle .appx .appxbundle .sys .ocx .cpl .scr .com .drv .efi .lnk .url .jar .apk .msp .mst .gadget .application .appref-ms .scf .pif .chm .iso .img .vhd .vhdx ")) return Content::Executable;
		if (in(L".doc .xls .ppt .docm .xlsm .pptm .dot .xlt .pot .xlsb .bin .dat .obj .lib .pdb .o .a .so .dylib .class .pyc .ttf .otf .woff .woff2 .eot .psd .ai .db .sqlite .gz .bz2 .xz .tar .tgz .zst .cab .arj .lzh .z .wim .dmg .rpm .deb ")) return Content::Other;
		return Content::Text;   // decided by the bytes (LooksBinary)
	}

	const wchar_t* ContentName(Content content)
	{
		switch (content)
		{
		case Content::Folder: return Loc::T("common.folder", L"Folder");
		case Content::Text: return Loc::T("archive.text", L"Text");
		case Content::Markdown: return Loc::T("archive.markdown_document", L"Markdown document");
		case Content::Image: return Loc::T("archive.image", L"Image");
		case Content::Pdf: return Loc::T("archive.pdf_document", L"PDF document");
		case Content::Word: return Loc::T("archive.word_document", L"Word document");
		case Content::Excel: return Loc::T("archive.excel_workbook", L"Excel workbook");
		case Content::PowerPoint: return Loc::T("archive.powerpoint_presentation", L"PowerPoint presentation");
		case Content::Audio: return Loc::T("archive.audio", L"Audio");
		case Content::Video: return Loc::T("archive.video", L"Video");
		case Content::Archive: return Loc::T("archive.archive", L"Archive");
		case Content::Executable: return Loc::T("archive.program_or_installer", L"Program or installer");
		default: return Loc::T("common.file", L"File");
		}
	}

	std::wstring DecodeText(const void* data, size_t size, size_t maxBytes)
	{
		const uint8_t* p = static_cast<const uint8_t*>(data);
		const bool cut = size > maxBytes;
		size_t n = (std::min)(size, maxBytes);
		std::wstring text;
		if (n >= 2 && ((p[0] == 0xFF && p[1] == 0xFE) || (p[0] == 0xFE && p[1] == 0xFF)))
		{
			const int low = p[0] == 0xFF ? 0 : 1;
			text.reserve(n / 2);
			for (size_t i = 2; i + 1 < n; i += 2) text += static_cast<wchar_t>(p[i + low] | (p[i + 1 - low] << 8));
		}
		else
		{
			if (n >= 3 && p[0] == 0xEF && p[1] == 0xBB && p[2] == 0xBF) { p += 3; n -= 3; }
			// the cut may be in the middle of a character
			size_t whole = n;
			if (cut) for (int i = 0; i < 4 && whole > 0 && (p[whole - 1] & 0x80); ++i) { --whole; if ((p[whole] & 0xC0) == 0xC0) break; }
			UINT codePage = CP_UTF8;
			DWORD flags = MB_ERR_INVALID_CHARS;
			int length = whole ? ::MultiByteToWideChar(codePage, flags, reinterpret_cast<const char*>(p), static_cast<int>(whole), nullptr, 0) : 0;
			if (whole && length == 0)
			{
				codePage = CP_ACP;
				flags = 0;
				whole = n;
				length = ::MultiByteToWideChar(codePage, flags, reinterpret_cast<const char*>(p), static_cast<int>(whole), nullptr, 0);
			}
			if (length > 0)
			{
				text.resize(length);
				::MultiByteToWideChar(codePage, flags, reinterpret_cast<const char*>(p), static_cast<int>(whole), &text[0], length);
			}
		}
		std::wstring out;
		out.reserve(text.size() + text.size() / 16 + 64);
		for (size_t i = 0; i < text.size(); ++i)
		{
			const wchar_t c = text[i];
			if (c == L'\r') { out += L"\r\n"; if (i + 1 < text.size() && text[i + 1] == L'\n') ++i; }
			else if (c == L'\n') out += L"\r\n";
			else out += c < 32 && c != L'\t' ? L' ' : c;
		}
		if (cut) out += Loc::T("archive.the_preview_shows_the_beginning_open_the", L"\r\n\r\n(The preview shows the beginning. Open the entry in a tab to see all of it.)");
		return out;
	}

	bool LooksBinary(const void* data, size_t size)
	{
		const uint8_t* p = static_cast<const uint8_t*>(data);
		const size_t n = (std::min)(size, static_cast<size_t>(8192));
		if (n == 0) return false;
		if (n >= 2 && ((p[0] == 0xFF && p[1] == 0xFE) || (p[0] == 0xFE && p[1] == 0xFF))) return false;   // UTF-16
		size_t zeroEven = 0, zeroOdd = 0, control = 0;
		for (size_t i = 0; i < n; ++i)
		{
			if (p[i] == 0) ((i & 1) ? zeroOdd : zeroEven)++;
			else if (p[i] < 32 && p[i] != 9 && p[i] != 10 && p[i] != 13 && p[i] != 12 && p[i] != 27) ++control;
		}
		const size_t units = n / 2;
		if (units >= 2 && ((zeroOdd * 10 >= units * 7 && zeroEven * 20 <= units) || (zeroEven * 10 >= units * 7 && zeroOdd * 20 <= units))) return false;   // UTF-16 without BOM
		return zeroEven + zeroOdd > 0 || control * 10 > n;
	}

	// ----------------------------------------------------------------------------------------------- index

	Index::Index()
	{
		m_folders.emplace_back();
		m_methods.emplace_back();
		m_methodIds[std::wstring()] = 0;
	}

	uint32_t Index::ChildFolder(uint32_t parent, const std::wstring& name)
	{
		const std::wstring key = std::to_wstring(parent) + L"/" + name;
		const auto it = m_folderIds.find(key);
		if (it != m_folderIds.end()) return it->second;
		const uint32_t id = static_cast<uint32_t>(m_folders.size());
		m_folders.emplace_back();
		m_folders.back().name = name;
		m_folders.back().parent = parent;
		m_folders[parent].folders.push_back(id);
		m_folderIds[key] = id;
		return id;
	}

	void Index::Add(const RawEntry& raw, const Limits& limits)
	{
		const uint32_t position = static_cast<uint32_t>(m_entries.size());
		bool absolute = false;
		std::vector<std::wstring> parts = SplitPath(raw.path.size() > limits.maxPathLength ? raw.path.substr(0, limits.maxPathLength) : raw.path, limits.maxPathDepth, absolute);
		if (parts.empty()) parts.push_back(std::wstring());
		uint32_t nameFlags = absolute ? static_cast<uint32_t>(NameAbsolute) : 0u;
		for (std::wstring& part : parts)
		{
			SafeName s = MakeDisplayName(part);
			nameFlags |= s.flags;
			part.swap(s.text);
		}
		uint32_t folder = 0;
		for (size_t i = 0; i + 1 < parts.size(); ++i) folder = ChildFolder(folder, parts[i]);

		Entry e = raw.entry;
		e.name = parts.back();
		e.parent = folder;
		e.nameFlags = nameFlags;
		if (nameFlags & (NameTraversal | NameAbsolute | NameReserved | NameControl | NameStream)) e.flags |= UnsafeName;
		if (raw.isFolder) e.flags |= IsFolder;
		const auto it = m_methodIds.find(raw.method);
		if (it != m_methodIds.end()) e.method = it->second;
		else if (m_methods.size() < 0xFFFF)
		{
			e.method = static_cast<uint16_t>(m_methods.size());
			m_methods.push_back(raw.method);
			m_methodIds[raw.method] = e.method;
		}
		if (e.Has(Encrypted) && !raw.isFolder) ++props.encryptedEntries;
		if (e.index != position) m_bIdentity = false;
		if (raw.isFolder)
		{
			const uint32_t id = ChildFolder(folder, e.name);
			if (m_folders[id].entry == None32) m_folders[id].entry = position;   // listed twice: the first one counts
		}
		else m_folders[folder].files.push_back(position);
		m_entries.push_back(std::move(e));
	}

	void Index::Finish()
	{
		if (!m_bIdentity) for (uint32_t i = 0; i < m_entries.size(); ++i) m_positions.emplace(m_entries[i].index, i);
		auto add = [](uint64_t a, uint64_t b) { return a + b < a ? UINT64_MAX : a + b; };   // hostile sizes: no overflow
		// a child always has a higher id than its parent: one pass backwards adds everything up (no recursion)
		for (size_t i = m_folders.size(); i-- > 0;)
		{
			Folder& f = m_folders[i];
			f.totalFiles += static_cast<uint32_t>(f.files.size());
			f.totalFolders += static_cast<uint32_t>(f.folders.size());
			for (uint32_t file : f.files) if (m_entries[file].Has(HasSize)) f.totalSize = add(f.totalSize, m_entries[file].size);
			if (i > 0)
			{
				Folder& p = m_folders[f.parent];
				p.totalFiles += f.totalFiles;
				p.totalFolders += f.totalFolders;
				p.totalSize = add(p.totalSize, f.totalSize);
			}
		}
		for (Folder& f : m_folders)
		{
			std::stable_sort(f.folders.begin(), f.folders.end(), [this](uint32_t a, uint32_t b) { return ::StrCmpLogicalW(m_folders[a].name.c_str(), m_folders[b].name.c_str()) < 0; });
			f.folders.shrink_to_fit();
			f.files.shrink_to_fit();
		}
		m_entries.shrink_to_fit();
	}

	uint32_t Index::PositionOf(uint32_t archiveIndex) const
	{
		if (m_bIdentity) return archiveIndex < m_entries.size() ? archiveIndex : None32;
		const auto it = m_positions.find(archiveIndex);
		return it == m_positions.end() ? None32 : it->second;
	}

	std::wstring Index::FolderPath(uint32_t folder) const
	{
		std::vector<const std::wstring*> parts;
		while (folder != 0 && folder < m_folders.size()) { parts.push_back(&m_folders[folder].name); folder = m_folders[folder].parent; }
		std::wstring path;
		for (size_t i = parts.size(); i-- > 0;) { path += *parts[i]; if (i) path += L'/'; }
		return path;
	}

	std::wstring Index::PathOf(const Entry& e) const
	{
		const std::wstring folder = FolderPath(e.parent);
		return folder.empty() ? e.name : folder + L"/" + e.name;
	}

	uint32_t Index::FindFolder(const std::wstring& path) const
	{
		uint32_t id = 0;
		size_t start = 0;
		while (start < path.size())
		{
			size_t end = path.find(L'/', start);
			if (end == std::wstring::npos) end = path.size();
			if (end > start)
			{
				const auto it = m_folderIds.find(std::to_wstring(id) + L"/" + path.substr(start, end - start));
				if (it == m_folderIds.end()) return None32;
				id = it->second;
			}
			start = end + 1;
		}
		return id;
	}

	bool Index::IsInside(uint32_t folder, uint32_t ancestor) const
	{
		for (; folder < m_folders.size(); folder = m_folders[folder].parent)
		{
			if (folder == ancestor) return true;
		}
		return false;
	}

	size_t Index::MemoryBytes() const
	{
		size_t n = m_entries.capacity() * sizeof(Entry) + m_folders.capacity() * sizeof(Folder) + m_folderIds.size() * 96 + m_positions.size() * 24;
		for (const Entry& e : m_entries) n += (e.name.capacity() > 7 ? e.name.capacity() * 2 : 0) + (e.extra.capacity() > 7 ? e.extra.capacity() * 2 : 0);
		for (const Folder& f : m_folders) n += (f.files.capacity() + f.folders.capacity()) * 4;
		return n;
	}

	// ------------------------------------------------------------------------------------------ rows, sort, search

	int Ratio(const Entry& e)
	{
		if (!e.Has(HasSize | HasPacked) || e.size == 0 || e.Has(IsFolder)) return -1;
		if (e.packed >= e.size) return 0;
		return static_cast<int>(100.0 - 100.0 * static_cast<double>(e.packed) / static_cast<double>(e.size) + 0.5);
	}

	bool IsHidden(const Index& index, const Row& row)
	{
		const uint32_t position = row.folder ? index.Folders()[row.id].entry : row.id;
		const std::wstring& name = row.folder ? index.Folders()[row.id].name : index.At(row.id).name;
		if (name.size() > 1 && name[0] == L'.' && name != L"..") return true;   // hidden on Unix
		if (position == None32) return false;
		const Entry& e = index.At(position);
		return e.Has(HasAttributes) && (e.attributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) != 0;
	}

	std::vector<Row> ListFolder(const Index& index, uint32_t folder, bool includeHidden)
	{
		std::vector<Row> rows;
		if (folder >= index.Folders().size()) return rows;
		const Folder& f = index.Folders()[folder];
		rows.reserve(f.folders.size() + f.files.size());
		auto add = [&](uint32_t id, bool isFolder)
		{
			Row r;
			r.id = id;
			r.folder = isFolder;
			if (includeHidden || !IsHidden(index, r)) rows.push_back(r);
		};
		for (uint32_t id : f.folders) add(id, true);
		for (uint32_t id : f.files) add(id, false);
		return rows;
	}

	namespace { struct SortCancelled {}; }

	bool SortRows(const Index& index, std::vector<Row>& rows, SortOrder order, const CancelFlag& cancel)
	{
		const auto& folders = index.Folders();
		auto entryOf = [&](const Row& r) -> const Entry* { return r.folder ? (folders[r.id].entry == None32 ? nullptr : &index.At(folders[r.id].entry)) : &index.At(r.id); };
		auto nameOf = [&](const Row& r) -> const std::wstring& { return r.folder ? folders[r.id].name : index.At(r.id).name; };
		auto parentOf = [&](const Row& r) { return r.folder ? folders[r.id].parent : index.At(r.id).parent; };
		// the path of a folder is slow to make: once for each
		std::unordered_map<uint32_t, std::wstring> places;
		if (order.column == Column::Location) for (const Row& r : rows) { const uint32_t p = parentOf(r); if (!places.count(p)) places.emplace(p, index.FolderPath(p)); }
		auto capped = [](uint64_t v) { return static_cast<long long>((std::min)(v, static_cast<uint64_t>(INT64_MAX))); };
		auto number = [&](const Row& r) -> long long
		{
			const Entry* e = entryOf(r);
			if (order.column == Column::Size && r.folder) return capped(folders[r.id].totalSize);
			if (!e) return -1;
			switch (order.column)
			{
			case Column::Size: return e->Has(HasSize) ? capped(e->size) : -1;
			case Column::Packed: return !r.folder && e->Has(HasPacked) ? capped(e->packed) : -1;
			case Column::Ratio: return r.folder ? -1 : Ratio(*e);
			case Column::Modified: return e->Has(HasTime) ? capped((static_cast<uint64_t>(e->modified.dwHighDateTime) << 32) | e->modified.dwLowDateTime) : -1;
			case Column::Attributes: return e->Has(HasAttributes) ? static_cast<long long>(e->attributes & 0xFFFF) : -1;
			case Column::Encrypted: return e->Has(Encrypted) ? 1 : 0;
			case Column::Crc: return e->Has(HasCrc) ? static_cast<long long>(e->crc) : -1;
			default: return 0;
			}
		};
		unsigned checks = 0;
		auto less = [&](const Row& a, const Row& b) -> bool
		{
			if ((++checks & 0xFFF) == 0 && IsCancelled(cancel)) throw SortCancelled();
			if (a.folder != b.folder) return a.folder;   // folders first in both directions
			int c = 0;
			if (order.column == Column::Type) c = ExtensionOf(nameOf(a)).compare(ExtensionOf(nameOf(b)));
			else if (order.column == Column::Location) c = ::StrCmpLogicalW(places[parentOf(a)].c_str(), places[parentOf(b)].c_str());
			else if (order.column != Column::Name) { const long long x = number(a), y = number(b); c = x < y ? -1 : x > y ? 1 : 0; }
			if (c == 0)
			{
				const int n = ::StrCmpLogicalW(nameOf(a).c_str(), nameOf(b).c_str());
				if (order.column == Column::Name) c = n;
				else if (n) return n < 0;   // equal values: always by name, ascending
			}
			if (c == 0) return a.id < b.id;
			return order.descending ? c > 0 : c < 0;
		};
		try { std::sort(rows.begin(), rows.end(), less); }
		catch (const SortCancelled&) { return false; }
		return true;
	}

	bool WildcardMatch(const wchar_t* pattern, const wchar_t* text)
	{
		// one back-track point, no recursion: hostile names cannot make it slow
		const wchar_t* star = nullptr;
		const wchar_t* mark = nullptr;
		while (*text)
		{
			if (*pattern == L'*') { star = ++pattern; mark = text; }
			else if (*pattern == L'?' || *pattern == *text) { ++pattern; ++text; }
			else if (star) { pattern = star; text = ++mark; }
			else return false;
		}
		while (*pattern == L'*') ++pattern;
		return *pattern == 0;
	}

	SearchResult Search(const Index& index, const Query& query, const CancelFlag& cancel)
	{
		SearchResult result;
		std::wstring text = query.text;
		for (wchar_t& c : text) if (c == L'\\') c = L'/';
		if (!query.matchCase) text = Lower(text);
		const bool wildcard = text.find_first_of(L"*?") != std::wstring::npos;
		const bool path = text.find(L'/') != std::wstring::npos;
		auto matches = [&](std::wstring s)
		{
			if (text.empty()) return true;
			if (!query.matchCase) s = Lower(std::move(s));
			return wildcard ? WildcardMatch(text.c_str(), s.c_str()) : s.find(text) != std::wstring::npos;
		};
		auto wanted = [&](const Row& r)
		{
			if (query.filter == TypeFilter::All) return true;
			if (r.folder) return query.filter == TypeFilter::Folders;
			const Entry& e = index.At(r.id);
			const Content c = ContentFromName(e.name);
			switch (query.filter)
			{
			case TypeFilter::Text: return c == Content::Text || c == Content::Markdown;
			case TypeFilter::Images: return c == Content::Image;
			case TypeFilter::Documents: return c == Content::Pdf || c == Content::Word || c == Content::Excel || c == Content::PowerPoint || c == Content::Markdown;
			case TypeFilter::Media: return c == Content::Audio || c == Content::Video;
			case TypeFilter::Archives: return c == Content::Archive;
			case TypeFilter::Encrypted: return e.Has(Encrypted);
			default: return false;
			}
		};
		// the folders in scope: a child has a higher id than its parent, one pass is enough
		const auto& folders = index.Folders();
		std::vector<bool> inScope(folders.size(), query.wholeArchive);
		if (!query.wholeArchive)
		{
			if (query.scope >= folders.size()) return result;
			inScope[query.scope] = true;
			for (size_t i = static_cast<size_t>(query.scope) + 1; i < folders.size(); ++i) inScope[i] = inScope[folders[i].parent];
		}
		std::unordered_map<uint32_t, std::wstring> paths;
		auto pathOfFolder = [&](uint32_t id) -> const std::wstring&
		{
			auto it = paths.find(id);
			if (it == paths.end()) it = paths.emplace(id, index.FolderPath(id)).first;
			return it->second;
		};
		auto visit = [&](uint32_t id, bool folder, uint32_t parent, const std::wstring& name)
		{
			Row r;
			r.id = id;
			r.folder = folder;
			if (!wanted(r) || (!query.includeHidden && IsHidden(index, r))) return true;
			if (!(path ? matches(parent == 0 ? name : pathOfFolder(parent) + L"/" + name) : matches(name))) return true;
			if (result.rows.size() >= query.maxResults) { result.truncated = true; return false; }
			result.rows.push_back(r);
			return true;
		};
		for (uint32_t i = 1; i < folders.size(); ++i)
		{
			if ((i & 1023) == 0 && IsCancelled(cancel)) { result.cancelled = true; return result; }
			if (inScope[folders[i].parent] && !visit(i, true, folders[i].parent, folders[i].name)) return result;
		}
		const auto& entries = index.Entries();
		for (uint32_t i = 0; i < entries.size(); ++i)
		{
			if ((i & 1023) == 0 && IsCancelled(cancel)) { result.cancelled = true; return result; }
			const Entry& e = entries[i];
			if (e.Has(IsFolder) || !inScope[e.parent]) continue;
			if (!visit(i, false, e.parent, e.name)) return result;
		}
		return result;
	}
}
