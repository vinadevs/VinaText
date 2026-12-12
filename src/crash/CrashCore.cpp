/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "CrashCore.h"

#include <dbghelp.h>
#include <sddl.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <algorithm>
#include <cwctype>
#include <ctime>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>

#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "version.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")

namespace Crash
{
	// =================================================================================================================
	// helpers

	std::string ToUtf8(const std::wstring& text)
	{
		if (text.empty()) return std::string();
		const int n = ::WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
		std::string out(static_cast<size_t>(n), '\0');
		::WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), &out[0], n, nullptr, nullptr);
		return out;
	}

	std::wstring FromUtf8(const std::string& text)
	{
		if (text.empty()) return std::wstring();
		const int n = ::MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
		std::wstring out(static_cast<size_t>(n), L'\0');
		::MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), &out[0], n);
		return out;
	}

	std::wstring Hex(uint64_t value, int digits)
	{
		wchar_t buf[32];
		if (digits > 0) swprintf_s(buf, L"0x%0*llX", digits, static_cast<unsigned long long>(value));
		else swprintf_s(buf, L"0x%llX", static_cast<unsigned long long>(value));
		return buf;
	}

	bool IsUuid(const std::wstring& text)
	{
		if (text.size() != 36) return false;
		for (size_t i = 0; i < text.size(); ++i)
		{
			const wchar_t c = text[i];
			if (i == 8 || i == 13 || i == 18 || i == 23) { if (c != L'-') return false; }
			else if (!iswxdigit(c)) return false;
		}
		return true;
	}

	std::wstring FileVersionOf(const std::wstring& path, bool product)
	{
		DWORD dummy = 0;
		const DWORD size = ::GetFileVersionInfoSizeW(path.c_str(), &dummy);
		if (size == 0) return std::wstring();
		std::vector<BYTE> data(size);
		if (!::GetFileVersionInfoW(path.c_str(), 0, size, data.data())) return std::wstring();
		if (product)
		{
			// the ProductVersion string ("2.0") is what the About dialog and the releases use
			struct LangCp { WORD lang; WORD cp; }* tr = nullptr;
			UINT len = 0;
			if (::VerQueryValueW(data.data(), L"\\VarFileInfo\\Translation", reinterpret_cast<void**>(&tr), &len) && len >= sizeof(LangCp))
			{
				wchar_t key[64];
				swprintf_s(key, L"\\StringFileInfo\\%04x%04x\\ProductVersion", tr->lang, tr->cp);
				wchar_t* value = nullptr;
				if (::VerQueryValueW(data.data(), key, reinterpret_cast<void**>(&value), &len) && value && len > 0) return std::wstring(value);
			}
		}
		VS_FIXEDFILEINFO* info = nullptr;
		UINT len = 0;
		if (!::VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&info), &len) || !info) return std::wstring();
		wchar_t buf[64];
		swprintf_s(buf, L"%u.%u.%u.%u", HIWORD(info->dwFileVersionMS), LOWORD(info->dwFileVersionMS), HIWORD(info->dwFileVersionLS), LOWORD(info->dwFileVersionLS));
		return buf;
	}

	bool WriteFileAtomically(const std::wstring& path, const std::string& bytes)
	{
		const std::wstring temp = path + L".tmp";
		HANDLE h = ::CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (h == INVALID_HANDLE_VALUE) return false;
		DWORD written = 0;
		const BOOL ok = bytes.empty() || ::WriteFile(h, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr);
		::FlushFileBuffers(h);
		::CloseHandle(h);
		if (!ok || written != bytes.size()) { ::DeleteFileW(temp.c_str()); return false; }
		if (!::MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) { ::DeleteFileW(temp.c_str()); return false; }
		return true;
	}

	// =================================================================================================================
	// paths

	std::wstring ModuleDirectory(HMODULE module)
	{
		std::wstring path(MAX_PATH, L'\0');
		for (;;)
		{
			const DWORD n = ::GetModuleFileNameW(module, &path[0], static_cast<DWORD>(path.size()));
			if (n == 0) return std::wstring();
			if (n < path.size()) { path.resize(n); break; }
			path.resize(path.size() * 2);
		}
		const size_t slash = path.find_last_of(L"\\/");
		return slash == std::wstring::npos ? std::wstring() : path.substr(0, slash + 1);
	}

	bool IsDirectoryWritable(const std::wstring& directory)
	{
		if (directory.empty()) return false;
		wchar_t name[64];
		swprintf_s(name, L"write-test-%lu-%llu.tmp", ::GetCurrentProcessId(), static_cast<unsigned long long>(::GetTickCount64()));
		std::wstring probe = directory;
		if (probe.back() != L'\\') probe += L'\\';
		probe += name;
		HANDLE h = ::CreateFileW(probe.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
		if (h == INVALID_HANDLE_VALUE) return false;
		::CloseHandle(h);
		return true;
	}

	bool CreatePrivateDirectory(const std::wstring& directory)
	{
		if (directory.empty()) return false;
		const DWORD attributes = ::GetFileAttributesW(directory.c_str());
		if (attributes != INVALID_FILE_ATTRIBUTES) return (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
		// parents with their normal permissions, the folder itself for the current user and SYSTEM only
		std::wstring parent = directory;
		while (!parent.empty() && (parent.back() == L'\\' || parent.back() == L'/')) parent.pop_back();
		const size_t slash = parent.find_last_of(L"\\/");
		if (slash != std::wstring::npos)
		{
			const std::wstring up = parent.substr(0, slash);
			if (::GetFileAttributesW(up.c_str()) == INVALID_FILE_ATTRIBUTES)
			{
				const int rc = ::SHCreateDirectoryExW(nullptr, up.c_str(), nullptr);
				if (rc != ERROR_SUCCESS && rc != ERROR_ALREADY_EXISTS && rc != ERROR_FILE_EXISTS) return false;
			}
		}
		bool created = false;
		HANDLE token = nullptr;
		if (::OpenProcessToken(::GetCurrentProcess(), TOKEN_QUERY, &token))
		{
			DWORD len = 0;
			::GetTokenInformation(token, TokenUser, nullptr, 0, &len);
			std::vector<BYTE> buf(len);
			LPWSTR sid = nullptr;
			if (len && ::GetTokenInformation(token, TokenUser, buf.data(), len, &len)
				&& ::ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(buf.data())->User.Sid, &sid))
			{
				const std::wstring sddl = std::wstring(L"D:P(A;OICI;FA;;;") + sid + L")(A;OICI;FA;;;SY)";
				PSECURITY_DESCRIPTOR sd = nullptr;
				if (::ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl.c_str(), SDDL_REVISION_1, &sd, nullptr))
				{
					SECURITY_ATTRIBUTES sa = { sizeof(sa), sd, FALSE };
					created = ::CreateDirectoryW(directory.c_str(), &sa) != FALSE || ::GetLastError() == ERROR_ALREADY_EXISTS;
					::LocalFree(sd);
				}
				::LocalFree(sid);
			}
			::CloseHandle(token);
		}
		if (!created) created = ::CreateDirectoryW(directory.c_str(), nullptr) != FALSE || ::GetLastError() == ERROR_ALREADY_EXISTS;
		return created;
	}

	std::wstring ResolveDatabaseDirectory(const std::wstring& exeDirectory, const std::wstring& localAppData, bool* portable)
	{
		if (portable) *portable = false;
		std::wstring exe = exeDirectory;
		if (!exe.empty() && exe.back() != L'\\') exe += L'\\';
		if (!exe.empty())
		{
			const std::wstring appData = exe + L"AppData";
			const DWORD a = ::GetFileAttributesW(appData.c_str());
			if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY))
			{
				const std::wstring reports = appData + L"\\CrashReports";
				const DWORD r = ::GetFileAttributesW(reports.c_str());
				const bool exists = r != INVALID_FILE_ATTRIBUTES && (r & FILE_ATTRIBUTE_DIRECTORY);
				if (exists ? IsDirectoryWritable(reports) : IsDirectoryWritable(appData))
				{
					if (portable) *portable = true;
					return reports;
				}
				// portable folder on read-only media: the per-user folder below
			}
		}
		std::wstring local = localAppData;
		if (local.empty())
		{
			PWSTR path = nullptr;
			if (SUCCEEDED(::SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &path)) && path) local = path;
			::CoTaskMemFree(path);
		}
		if (local.empty()) return std::wstring();
		if (local.back() == L'\\') local.pop_back();
		return local + L"\\VinaText\\CrashReports";
	}

	bool IsSafeAbsolutePath(const std::wstring& path)
	{
		if (path.size() < 3 || path.size() > 32000) return false;
		const bool drive = iswalpha(path[0]) && path[1] == L':' && (path[2] == L'\\' || path[2] == L'/');
		const bool unc = path[0] == L'\\' && path[1] == L'\\' && path[2] != L'?' && path[2] != L'.';
		if (!drive && !unc) return false;
		for (wchar_t c : path)
			if (c < 32 || c == L'"' || c == L'<' || c == L'>' || c == L'|' || c == L'*' || c == L'?') return false;
		std::wstring norm = path;
		std::replace(norm.begin(), norm.end(), L'/', L'\\');
		norm += L'\\';
		if (norm.find(L"\\..\\") != std::wstring::npos || norm.find(L"\\.\\") != std::wstring::npos) return false;
		return true;
	}

	std::wstring QuoteArgument(const std::wstring& argument)
	{
		if (!argument.empty() && argument.find_first_of(L" \t\n\v\"") == std::wstring::npos) return argument;
		std::wstring out = L"\"";
		for (size_t i = 0;; ++i)
		{
			size_t backslashes = 0;
			while (i < argument.size() && argument[i] == L'\\') { ++i; ++backslashes; }
			if (i == argument.size()) { out.append(backslashes * 2, L'\\'); break; }
			if (argument[i] == L'"') { out.append(backslashes * 2 + 1, L'\\'); out += L'"'; }
			else { out.append(backslashes, L'\\'); out += argument[i]; }
		}
		out += L'"';
		return out;
	}

	std::wstring BuildRestartCommandLine(const std::wstring& exeDirectory, bool safeMode)
	{
		std::wstring dir = exeDirectory;
		if (!dir.empty() && dir.back() != L'\\') dir += L'\\';
		const std::wstring exe = dir + kAppExe;
		if (!IsSafeAbsolutePath(exe)) return std::wstring();
		// nothing of the crashed process's own command line is reused (it could contain anything)
		std::wstring cmd = QuoteArgument(exe);
		if (safeMode) cmd += L" /safeMode";
		return cmd;
	}

	// =================================================================================================================
	// minidump

	namespace
	{
		class Reader
		{
		public:
			Reader(const uint8_t* d, size_t n) : m_data(d), m_size(n) {}
			bool Has(uint64_t offset, uint64_t length) const { return offset <= m_size && length <= m_size - offset; }
			template <typename T> bool Get(uint64_t offset, T* out) const
			{
				if (!Has(offset, sizeof(T))) return false;
				memcpy(out, m_data + offset, sizeof(T));
				return true;
			}
			bool Utf16(RVA rva, std::wstring* out) const    // MINIDUMP_STRING
			{
				uint32_t bytes = 0;
				if (!Get(rva, &bytes) || bytes % 2 || bytes > 64 * 1024 || !Has(uint64_t(rva) + 4, bytes)) return false;
				out->assign(reinterpret_cast<const wchar_t*>(m_data + rva + 4), bytes / 2);
				return true;
			}
			bool Utf8(RVA rva, std::string* out) const      // MinidumpUTF8String / MinidumpByteArray
			{
				uint32_t bytes = 0;
				if (!Get(rva, &bytes) || bytes > 64 * 1024 || !Has(uint64_t(rva) + 4, bytes)) return false;
				out->assign(reinterpret_cast<const char*>(m_data + rva + 4), bytes);
				return true;
			}
		private:
			const uint8_t* m_data;
			size_t m_size;
		};

		constexpr uint32_t kStreamCrashpadInfo = 0x43500001;

		void ReadDictionary(const Reader& r, const MINIDUMP_LOCATION_DESCRIPTOR& loc, std::map<std::string, std::string>& out)
		{
			if (loc.DataSize < 4) return;
			uint32_t count = 0;
			if (!r.Get(loc.Rva, &count) || count > 1024) return;
			for (uint32_t i = 0; i < count; ++i)
			{
				RVA k = 0, v = 0;
				if (!r.Get(uint64_t(loc.Rva) + 4 + i * 8ull, &k) || !r.Get(uint64_t(loc.Rva) + 8 + i * 8ull, &v)) return;
				std::string key, value;
				if (r.Utf8(k, &key) && r.Utf8(v, &value)) out[key] = value;
			}
		}

		void ReadAnnotationObjects(const Reader& r, const MINIDUMP_LOCATION_DESCRIPTOR& loc, std::map<std::string, std::string>& out)
		{
			if (loc.DataSize < 4) return;
			uint32_t count = 0;
			if (!r.Get(loc.Rva, &count) || count > 1024) return;
			for (uint32_t i = 0; i < count; ++i)
			{
				const uint64_t at = uint64_t(loc.Rva) + 4 + i * 12ull;
				RVA name = 0, value = 0;
				uint16_t type = 0;
				if (!r.Get(at, &name) || !r.Get(at + 4, &type) || !r.Get(at + 8, &value)) return;
				if (type != 1) continue;    // crashpad::Annotation::Type::kString
				std::string key, text;
				if (r.Utf8(name, &key) && r.Utf8(value, &text))
				{
					while (!text.empty() && text.back() == '\0') text.pop_back();
					out[key] = text;
				}
			}
		}

		void ReadCrashpadInfo(const Reader& r, const MINIDUMP_LOCATION_DESCRIPTOR& loc, MinidumpInfo& info)
		{
			// MinidumpCrashpadInfo: version, report_id, client_id, simple_annotations (36), module_list (44)
			if (loc.DataSize < 52) return;
			MINIDUMP_LOCATION_DESCRIPTOR simple = {}, modules = {};
			if (!r.Get(uint64_t(loc.Rva) + 36, &simple) || !r.Get(uint64_t(loc.Rva) + 44, &modules)) return;
			ReadDictionary(r, simple, info.annotations);
			if (modules.DataSize < 4) return;
			uint32_t count = 0;
			if (!r.Get(modules.Rva, &count) || count > 4096) return;
			for (uint32_t i = 0; i < count; ++i)
			{
				// MinidumpModuleCrashpadInfoLink: module index, location
				MINIDUMP_LOCATION_DESCRIPTOR link = {};
				if (!r.Get(uint64_t(modules.Rva) + 4 + i * 12ull + 4, &link) || link.DataSize < 28) continue;
				// MinidumpModuleCrashpadInfo: version, list_annotations (4), simple_annotations (12), annotation_objects (20)
				MINIDUMP_LOCATION_DESCRIPTOR moduleSimple = {}, objects = {};
				if (r.Get(uint64_t(link.Rva) + 12, &moduleSimple)) ReadDictionary(r, moduleSimple, info.annotations);
				if (r.Get(uint64_t(link.Rva) + 20, &objects)) ReadAnnotationObjects(r, objects, info.annotations);
			}
		}

		std::wstring FileName(const std::wstring& path)
		{
			const size_t slash = path.find_last_of(L"\\/");
			return slash == std::wstring::npos ? path : path.substr(slash + 1);
		}
	}

	const ModuleInfo* MinidumpInfo::ModuleAt(uint64_t address) const
	{
		for (const auto& m : modules)
			if (address >= m.base && address - m.base < m.size) return &m;
		return nullptr;
	}

	MinidumpInfo ParseMinidump(const uint8_t* data, size_t size)
	{
		MinidumpInfo info;
		const Reader r(data, size);
		MINIDUMP_HEADER header = {};
		if (!r.Get(0, &header) || header.Signature != MINIDUMP_SIGNATURE || LOWORD(header.Version) != MINIDUMP_VERSION || header.NumberOfStreams == 0)
		{
			info.error = L"not a minidump";
			return info;
		}
		if (header.NumberOfStreams > 4096 || !r.Has(header.StreamDirectoryRva, uint64_t(header.NumberOfStreams) * sizeof(MINIDUMP_DIRECTORY)))
		{
			info.error = L"the stream directory is damaged";
			return info;
		}
		info.timeDateStamp = header.TimeDateStamp;
		for (uint32_t i = 0; i < header.NumberOfStreams; ++i)
		{
			MINIDUMP_DIRECTORY dir = {};
			r.Get(uint64_t(header.StreamDirectoryRva) + i * sizeof(MINIDUMP_DIRECTORY), &dir);
			if (!r.Has(dir.Location.Rva, dir.Location.DataSize)) continue;
			switch (dir.StreamType)
			{
			case ExceptionStream:
			{
				MINIDUMP_EXCEPTION_STREAM ex = {};
				if (dir.Location.DataSize < sizeof(ex) || !r.Get(dir.Location.Rva, &ex)) break;
				info.hasException = true;
				info.exceptionThread = ex.ThreadId;
				info.exceptionCode = ex.ExceptionRecord.ExceptionCode;
				info.exceptionFlags = ex.ExceptionRecord.ExceptionFlags;
				info.exceptionAddress = ex.ExceptionRecord.ExceptionAddress;
				const uint32_t n = std::min<uint32_t>(ex.ExceptionRecord.NumberParameters, EXCEPTION_MAXIMUM_PARAMETERS);
				info.exceptionParameters.assign(ex.ExceptionRecord.ExceptionInformation, ex.ExceptionRecord.ExceptionInformation + n);
				break;
			}
			case SystemInfoStream:
			{
				MINIDUMP_SYSTEM_INFO si = {};
				if (dir.Location.DataSize < sizeof(si) || !r.Get(dir.Location.Rva, &si)) break;
				info.hasSystem = true;
				info.processorArchitecture = si.ProcessorArchitecture;
				info.osMajor = si.MajorVersion;
				info.osMinor = si.MinorVersion;
				info.osBuild = si.BuildNumber;
				info.productType = si.ProductType;
				break;
			}
			case MiscInfoStream:
			{
				MINIDUMP_MISC_INFO mi = {};
				if (dir.Location.DataSize < sizeof(mi) || !r.Get(dir.Location.Rva, &mi)) break;
				if (mi.Flags1 & MINIDUMP_MISC1_PROCESS_ID) { info.hasProcess = true; info.processId = mi.ProcessId; }
				if (mi.Flags1 & MINIDUMP_MISC1_PROCESS_TIMES) info.processCreateTime = mi.ProcessCreateTime;
				break;
			}
			case ModuleListStream:
			{
				uint32_t count = 0;
				if (!r.Get(dir.Location.Rva, &count) || count > 4096) break;
				for (uint32_t m = 0; m < count; ++m)
				{
					MINIDUMP_MODULE mod = {};
					if (!r.Get(uint64_t(dir.Location.Rva) + 4 + m * uint64_t(sizeof(MINIDUMP_MODULE)), &mod)) break;
					ModuleInfo mi;
					mi.base = mod.BaseOfImage;
					mi.size = mod.SizeOfImage;
					mi.timeDateStamp = mod.TimeDateStamp;
					std::wstring path;
					if (r.Utf16(mod.ModuleNameRva, &path)) mi.name = FileName(path);
					if (mod.VersionInfo.dwSignature == VS_FFI_SIGNATURE && (mod.VersionInfo.dwFileVersionMS || mod.VersionInfo.dwFileVersionLS))
					{
						wchar_t v[64];
						swprintf_s(v, L"%u.%u.%u.%u", HIWORD(mod.VersionInfo.dwFileVersionMS), LOWORD(mod.VersionInfo.dwFileVersionMS),
							HIWORD(mod.VersionInfo.dwFileVersionLS), LOWORD(mod.VersionInfo.dwFileVersionLS));
						mi.version = v;
					}
					info.modules.push_back(mi);
				}
				break;
			}
			case kStreamCrashpadInfo:
				ReadCrashpadInfo(r, dir.Location, info);
				break;
			default:
				break;
			}
		}
		info.valid = true;
		if (!info.hasException) info.error = L"the dump has no exception record";
		return info;
	}

	MinidumpInfo ParseMinidumpFile(const std::wstring& path)
	{
		MinidumpInfo info;
		HANDLE h = ::CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
		if (h == INVALID_HANDLE_VALUE)
		{
			info.error = L"the dump file cannot be opened";
			return info;
		}
		LARGE_INTEGER size = {};
		::GetFileSizeEx(h, &size);
		// a minidump of VinaText is a few MB; a huge file is not read into memory
		if (size.QuadPart <= 0 || size.QuadPart > 512ll * 1024 * 1024)
		{
			::CloseHandle(h);
			info.error = size.QuadPart <= 0 ? L"the dump file is empty" : L"the dump file is too large";
			return info;
		}
		// read, not mapped: a mapped file that shrinks raises an in-page error instead of a short read
		std::vector<uint8_t> data(static_cast<size_t>(size.QuadPart));
		size_t total = 0;
		while (total < data.size())
		{
			DWORD read = 0;
			const DWORD chunk = static_cast<DWORD>(std::min<size_t>(data.size() - total, 16u << 20));
			if (!::ReadFile(h, data.data() + total, chunk, &read, nullptr) || read == 0) break;
			total += read;
		}
		::CloseHandle(h);
		if (total != data.size())
		{
			info.error = L"the dump file is incomplete";
			return info;
		}
		return ParseMinidump(data.data(), data.size());
	}

	// =================================================================================================================
	// summary

	std::wstring ExceptionCategory(uint32_t code)
	{
		switch (code)
		{
		case EXCEPTION_ACCESS_VIOLATION: return L"Access violation";
		case EXCEPTION_ILLEGAL_INSTRUCTION: return L"Illegal instruction";
		case EXCEPTION_PRIV_INSTRUCTION: return L"Privileged instruction";
		case EXCEPTION_INT_DIVIDE_BY_ZERO: return L"Integer division by zero";
		case EXCEPTION_INT_OVERFLOW: return L"Integer overflow";
		case EXCEPTION_STACK_OVERFLOW: return L"Stack overflow";
		case EXCEPTION_IN_PAGE_ERROR: return L"In-page I/O error";
		case EXCEPTION_ARRAY_BOUNDS_EXCEEDED: return L"Array bounds exceeded";
		case EXCEPTION_DATATYPE_MISALIGNMENT: return L"Data misalignment";
		case EXCEPTION_BREAKPOINT: return L"Breakpoint";
		case EXCEPTION_FLT_DIVIDE_BY_ZERO: case EXCEPTION_FLT_INVALID_OPERATION: case EXCEPTION_FLT_OVERFLOW:
		case EXCEPTION_FLT_UNDERFLOW: case EXCEPTION_FLT_STACK_CHECK: case EXCEPTION_FLT_INEXACT_RESULT: case EXCEPTION_FLT_DENORMAL_OPERAND:
			return L"Floating-point exception";
		case 0xC0000374: return L"Heap corruption";
		case 0xC0000409: return L"Fail-fast (security check)";
		case 0xC0000602: return L"Fail-fast";
		case 0xC0000142: return L"DLL initialization failed";
		case 0xC0000135: return L"Required DLL not found";
		case kCodeCppException: return L"Unhandled C++ exception";
		case kCodeAbort: return L"Abort";
		case kCodeTerminate: return L"std::terminate";
		case kCodePureCall: return L"Pure virtual function call";
		case kCodeInvalidParameter: return L"Invalid CRT parameter";
		case 0xFFFF7001: return L"Crash (no dump: handler not available)";
		case 0xFFFF7002: return L"Crash (no dump: snapshot failed)";
		case 0xFFFF7003: return L"Crash (no dump: handler not connected)";
		default: return L"Exception " + Hex(code, 8);
		}
	}

	bool IsCrashExitCode(DWORD code)
	{
		if (code == 0xC000013A) return false;                     // STATUS_CONTROL_C_EXIT (console close, Ctrl+C)
		if ((code & 0xF0000000) == 0xC0000000) return true;       // NTSTATUS errors: exceptions, fail-fast, heap corruption
		switch (code)
		{
		case kCodeAbort: case kCodeTerminate: case kCodePureCall: case kCodeInvalidParameter: case kCodeCppException:
		case EXCEPTION_BREAKPOINT: case 0xFFFF7001: case 0xFFFF7002: case 0xFFFF7003:
			return true;
		default:
			return false;   // 0 normal exit, 1 Task Manager / taskkill /F, 0x40010004 debugger or shutdown termination
		}
	}

	std::wstring WindowsName(uint32_t major, uint32_t minor, uint32_t build, uint8_t productType)
	{
		const bool server = productType != 0 && productType != VER_NT_WORKSTATION;
		std::wstring name;
		if (major == 10 && minor == 0) name = server ? L"Windows Server" : (build >= 22000 ? L"Windows 11" : L"Windows 10");
		else if (major == 6 && minor == 3) name = server ? L"Windows Server 2012 R2" : L"Windows 8.1";
		else if (major == 6 && minor == 2) name = server ? L"Windows Server 2012" : L"Windows 8";
		else if (major == 6 && minor == 1) name = server ? L"Windows Server 2008 R2" : L"Windows 7";
		else name = L"Windows";
		wchar_t v[64];
		swprintf_s(v, L" (%u.%u build %u)", major, minor, build);
		return name + v;
	}

	std::wstring FormatUptime(int64_t s)
	{
		if (s < 0) return std::wstring();
		wchar_t buf[64];
		if (s < 60) swprintf_s(buf, L"%lld s", static_cast<long long>(s));
		else if (s < 3600) swprintf_s(buf, L"%lld min %lld s", static_cast<long long>(s / 60), static_cast<long long>(s % 60));
		else swprintf_s(buf, L"%lld h %lld min", static_cast<long long>(s / 3600), static_cast<long long>((s % 3600) / 60));
		return buf;
	}

	std::wstring FormatUtc(int64_t t)
	{
		if (t <= 0) return std::wstring();
		const time_t tt = static_cast<time_t>(t);
		tm g = {};
		if (gmtime_s(&g, &tt) != 0) return std::wstring();
		wchar_t buf[32];
		wcsftime(buf, 32, L"%Y-%m-%dT%H:%M:%SZ", &g);
		return buf;
	}

	std::wstring Signature(const std::wstring& version, const std::wstring& code, const std::wstring& module, const std::wstring& offset)
	{
		// FNV-1a over facts that do not change with ASLR or with the user
		std::wstring lowerModule = module;
		std::transform(lowerModule.begin(), lowerModule.end(), lowerModule.begin(), towlower);
		const std::string key = ToUtf8(version + L"|" + code + L"|" + lowerModule + L"|" + offset);
		uint64_t h = 1469598103934665603ull;
		for (unsigned char c : key) { h ^= c; h *= 1099511628211ull; }
		wchar_t buf[32];
		swprintf_s(buf, L"VTC-%012llX", static_cast<unsigned long long>(h & 0xFFFFFFFFFFFFull));
		return buf;
	}

	namespace
	{
		// approved annotation values: short, printable, already free of paths (they are written by VinaText);
		// anything else is dropped instead of being shown
		std::wstring Approved(const std::map<std::string, std::string>& a, const char* key, size_t maxLen = 64, wchar_t extra = 0)
		{
			const auto it = a.find(key);
			if (it == a.end()) return std::wstring();
			std::wstring v = FromUtf8(it->second);
			if (v.size() > maxLen) v.resize(maxLen);
			for (wchar_t c : v)
				if (!(iswalnum(c) || c == L' ' || c == L'.' || c == L'-' || c == L'_' || c == L'+' || c == L'/' || c == L'(' || c == L')' || c == L':' || (extra && c == extra)))
					return std::wstring();
			return v;
		}

		std::wstring ArchitectureName(uint16_t a)
		{
			switch (a)
			{
			case PROCESSOR_ARCHITECTURE_AMD64: return L"x64";
			case PROCESSOR_ARCHITECTURE_INTEL: return L"x86";
			case PROCESSOR_ARCHITECTURE_ARM64: return L"ARM64";
			default: return std::wstring();
			}
		}
	}

	Summary BuildSummary(const MinidumpInfo& dump, const std::wstring& reportId)
	{
		Summary s;
		s.reportId = reportId;
		s.dumpStatus = dump.valid && dump.hasException ? DumpStatus::Valid : DumpStatus::Invalid;
		if (s.dumpStatus != DumpStatus::Valid) s.dumpProblem = dump.error.empty() ? L"the dump cannot be read" : dump.error;
		const auto& a = dump.annotations;
		const std::wstring product = Approved(a, "prod");
		if (!product.empty()) s.application = product;
		s.version = Approved(a, "ver");
		s.build = Approved(a, "vt_build");
		s.configuration = Approved(a, "vt_config");
		s.commit = Approved(a, "vt_commit");
		s.architecture = Approved(a, "vt_arch");
		if (s.architecture.empty() && dump.hasSystem) s.architecture = ArchitectureName(dump.processorArchitecture);
		s.component = Approved(a, "vt_component");
		s.phase = Approved(a, "vt_phase");
		const std::wstring events = Approved(a, "vt_events", 1024, L';');
		for (size_t start = 0; start < events.size();)
		{
			size_t end = events.find(L';', start);
			if (end == std::wstring::npos) end = events.size();
			if (end > start) s.events.push_back(events.substr(start, end - start));
			start = end + 1;
		}
		if (dump.hasSystem) s.windows = WindowsName(dump.osMajor, dump.osMinor, dump.osBuild, dump.productType);
		s.crashTime = FormatUtc(dump.timeDateStamp);
		if (dump.processCreateTime && dump.timeDateStamp >= dump.processCreateTime)
			s.uptime = FormatUptime(int64_t(dump.timeDateStamp) - dump.processCreateTime);
		if (dump.hasException)
		{
			s.exceptionCode = Hex(dump.exceptionCode, 8);
			s.category = ExceptionCategory(dump.exceptionCode);
			const auto& p = dump.exceptionParameters;
			uint64_t blame = dump.exceptionAddress;
			if (dump.exceptionCode == EXCEPTION_ACCESS_VIOLATION && p.size() >= 2)
			{
				const wchar_t* what = p[0] == 0 ? L"reading" : p[0] == 1 ? L"writing" : p[0] == 8 ? L"executing" : L"accessing";
				s.detail = std::wstring(what) + (p[1] < 0x10000 ? L" a null or near-null address" : L" an invalid address");
			}
			else if (dump.exceptionCode == kCodeCppException && p.size() >= 4 && p[3])
			{
				// x64: the 4th parameter is the image base of the module that threw
				blame = p[3];
				s.detail = L"thrown by the module below";
			}
			if (const ModuleInfo* m = dump.ModuleAt(blame))
			{
				s.faultModule = m->name;
				s.faultModuleVersion = m->version;
				if (dump.exceptionCode != kCodeCppException) s.faultOffset = Hex(blame - m->base);
			}
			else if (blame) s.faultModule = L"(not in a loaded module)";
		}
		s.signature = Signature(s.version, s.exceptionCode, s.faultModule, s.faultOffset);
		return s;
	}

	Summary BuildSummaryWithoutDump(DWORD exitCode, const std::wstring& version, const std::wstring& problem)
	{
		Summary s;
		s.dumpStatus = DumpStatus::Missing;
		s.dumpProblem = problem;
		s.version = version;
		s.exceptionCode = Hex(exitCode, 8);
		s.category = ExceptionCategory(exitCode);
#if defined(_M_X64)
		s.architecture = L"x64";
#elif defined(_M_ARM64)
		s.architecture = L"ARM64";
#else
		s.architecture = L"x86";
#endif
		// the operating system of this computer (the crashed process ran here)
		typedef LONG(WINAPI* RtlGetVersionFn)(OSVERSIONINFOEXW*);
		OSVERSIONINFOEXW v = { sizeof(v) };
		if (HMODULE ntdll = ::GetModuleHandleW(L"ntdll.dll"))
			if (auto fn = reinterpret_cast<RtlGetVersionFn>(::GetProcAddress(ntdll, "RtlGetVersion")))
				if (fn(&v) == 0) s.windows = WindowsName(v.dwMajorVersion, v.dwMinorVersion, v.dwBuildNumber, v.wProductType);
		s.crashTime = FormatUtc(static_cast<int64_t>(time(nullptr)));
		s.signature = Signature(s.version, s.exceptionCode, s.faultModule, s.faultOffset);
		return s;
	}

	namespace
	{
		std::wstring OrNone(const std::wstring& v) { return v.empty() ? L"(not available)" : v; }

		std::wstring DumpStatusText(const Summary& s)
		{
			switch (s.dumpStatus)
			{
			case DumpStatus::Valid: return L"Saved on this computer";
			case DumpStatus::Invalid: return L"Damaged: " + s.dumpProblem;
			default: return L"Not generated" + (s.dumpProblem.empty() ? std::wstring() : L": " + s.dumpProblem);
			}
		}

		std::string JsonString(const std::wstring& v)
		{
			std::string out = "\"";
			for (unsigned char c : ToUtf8(v))
			{
				switch (c)
				{
				case '"': out += "\\\""; break;
				case '\\': out += "\\\\"; break;
				case '\n': out += "\\n"; break;
				case '\r': out += "\\r"; break;
				case '\t': out += "\\t"; break;
				default:
					if (c < 0x20) { char b[8]; sprintf_s(b, "\\u%04x", c); out += b; }
					else out += static_cast<char>(c);
				}
			}
			return out + "\"";
		}
	}

	std::wstring SummaryText(const Summary& s)
	{
		std::wostringstream o;
		o << L"VinaText crash report\r\n";
		o << L"=====================\r\n\r\n";
		o << L"Application\r\n";
		o << L"  Name:            " << s.application << L"\r\n";
		o << L"  Version:         " << OrNone(s.version) << L"\r\n";
		o << L"  File version:    " << OrNone(s.build) << L"\r\n";
		o << L"  Configuration:   " << OrNone(s.configuration) << L"\r\n";
		o << L"  Source revision: " << OrNone(s.commit) << L"\r\n";
		o << L"  Architecture:    " << OrNone(s.architecture) << L"\r\n\r\n";
		o << L"System\r\n";
		o << L"  Windows:         " << OrNone(s.windows) << L"\r\n\r\n";
		o << L"Crash\r\n";
		o << L"  Time (UTC):      " << OrNone(s.crashTime) << L"\r\n";
		o << L"  Exception:       " << OrNone(s.category) << (s.exceptionCode.empty() ? L"" : L" (" + s.exceptionCode + L")") << L"\r\n";
		if (!s.detail.empty()) o << L"  Detail:          " << s.detail << L"\r\n";
		o << L"  Faulting module: " << OrNone(s.faultModule) << (s.faultModuleVersion.empty() ? L"" : L" " + s.faultModuleVersion) << L"\r\n";
		o << L"  Module offset:   " << OrNone(s.faultOffset) << L"\r\n";
		o << L"  Uptime:          " << OrNone(s.uptime) << L"\r\n";
		o << L"  Phase:           " << OrNone(s.phase) << L"\r\n";
		o << L"  Component:       " << OrNone(s.component) << L"\r\n";
		o << L"  Signature:       " << s.signature << L"\r\n";
		o << L"  Report ID:       " << OrNone(s.reportId) << L"\r\n";
		o << L"  Crash dump:      " << DumpStatusText(s) << L"\r\n";
		if (!s.events.empty())
		{
			o << L"\r\nRecent events (oldest first)\r\n";
			for (const auto& e : s.events) o << L"  " << e << L"\r\n";
		}
		return o.str();
	}

	std::string SummaryJson(const Summary& s)
	{
		std::ostringstream o;
		auto field = [&](const char* name, const std::wstring& value, bool last = false)
		{
			o << "  \"" << name << "\": " << JsonString(value) << (last ? "\n" : ",\n");
		};
		o << "{\n";
		o << "  \"$schema\": \"" << kJsonSchema << "\",\n";
		o << "  \"schemaVersion\": 1,\n";
		field("reportId", s.reportId);
		field("dumpStatus", s.dumpStatus == DumpStatus::Valid ? L"valid" : s.dumpStatus == DumpStatus::Invalid ? L"invalid" : L"missing");
		field("dumpProblem", s.dumpProblem);
		field("application", s.application);
		field("version", s.version);
		field("fileVersion", s.build);
		field("configuration", s.configuration);
		field("sourceRevision", s.commit);
		field("architecture", s.architecture);
		field("windows", s.windows);
		field("crashTimeUtc", s.crashTime);
		field("exceptionCode", s.exceptionCode);
		field("exceptionCategory", s.category);
		field("exceptionDetail", s.detail);
		field("faultingModule", s.faultModule);
		field("faultingModuleVersion", s.faultModuleVersion);
		field("moduleOffset", s.faultOffset);
		field("uptime", s.uptime);
		field("phase", s.phase);
		field("component", s.component);
		field("signature", s.signature);
		o << "  \"recentEvents\": [";
		for (size_t i = 0; i < s.events.size(); ++i) o << (i ? ", " : "") << JsonString(s.events[i]);
		o << "]\n}\n";
		return o.str();
	}

	std::wstring IssueTitle(const Summary& s)
	{
		std::wstring module = s.faultModule.empty() ? L"unknown module" : s.faultModule;
		return L"[Crash] VinaText " + (s.version.empty() ? L"(unknown version)" : s.version) + L" - " +
			(s.category.empty() ? L"unknown error" : s.category) + L" - " + module;
	}

	std::wstring IssueBody(const Summary& s, const std::wstring& extraLog)
	{
		std::wstring body = L"### Crash description\r\n\r\n(What were you doing when VinaText stopped?)\r\n\r\n"
			L"### Steps to reproduce\r\n\r\n1. \r\n\r\n### Diagnostic summary\r\n\r\n```\r\n" + SummaryText(s) + L"```\r\n";
		if (!extraLog.empty()) body += L"\r\n### Recent log lines (sanitized)\r\n\r\n```\r\n" + extraLog + L"\r\n```\r\n";
		body += L"\r\n_The crash dump stays on my computer. It was not attached because it can contain private data._\r\n";
		return body;
	}

	std::string UrlEncode(const std::string& utf8)
	{
		static const char* hex = "0123456789ABCDEF";
		std::string out;
		out.reserve(utf8.size() * 3);
		for (unsigned char c : utf8)
		{
			if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') out += static_cast<char>(c);
			else { out += '%'; out += hex[c >> 4]; out += hex[c & 15]; }
		}
		return out;
	}

	std::wstring IssueUrl(const Summary& s, const std::wstring& extraLog, size_t maxUrl, bool* shortened)
	{
		if (shortened) *shortened = false;
		auto build = [&](const std::wstring& summary)
		{
			std::string q = ToUtf8(std::wstring(kRepositoryUrl)) + "/issues/new?template=" + UrlEncode(ToUtf8(kIssueTemplate));
			auto add = [&](const char* name, const std::wstring& value) { if (!value.empty()) q += std::string("&") + name + "=" + UrlEncode(ToUtf8(value)); };
			add("title", IssueTitle(s));
			add("version", s.version);
			add("windows", s.windows);
			add("architecture", s.architecture);
			add("exception", s.category + (s.exceptionCode.empty() ? L"" : L" (" + s.exceptionCode + L")"));
			add("module", s.faultModule + (s.faultOffset.empty() ? L"" : L" + " + s.faultOffset));
			add("signature", s.signature);
			add("summary", summary);
			return FromUtf8(q);
		};
		std::wstring summary = SummaryText(s);
		if (!extraLog.empty()) summary += L"\r\nRecent log lines (sanitized)\r\n" + extraLog + L"\r\n";
		std::wstring url = build(summary);
		if (url.size() <= maxUrl) return url;
		if (shortened) *shortened = true;
		// drop the end of the summary until it fits (the user can still copy the whole text)
		const std::wstring note = L"\r\n... (shortened, use Copy Diagnostic Summary for the full text)";
		size_t keep = summary.size();
		while (keep > 0)
		{
			keep = keep * 3 / 4;
			url = build(summary.substr(0, keep) + note);
			if (url.size() <= maxUrl) return url;
		}
		return build(note);
	}

	std::wstring IssueSearchUrl(const Summary& s)
	{
		return std::wstring(kRepositoryUrl) + L"/issues?q=" + FromUtf8(UrlEncode(ToUtf8(L"is:issue \"" + s.signature + L"\"")));
	}

	// =================================================================================================================
	// sanitizer

	SanitizeContext SanitizeContext::FromSystem()
	{
		SanitizeContext c;
		auto add = [&](const std::wstring& v) { if (v.size() >= 3) c.secrets.push_back(v); };
		wchar_t buf[512];
		DWORD n = _countof(buf);
		if (::GetUserNameW(buf, &n)) add(buf);
		n = _countof(buf);
		if (::GetComputerNameExW(ComputerNameDnsHostname, buf, &n)) add(buf);
		n = _countof(buf);
		if (::GetComputerNameW(buf, &n)) add(buf);
		n = _countof(buf);
		if (::GetComputerNameExW(ComputerNameDnsDomain, buf, &n)) add(buf);
		for (const wchar_t* var : { L"USERPROFILE", L"USERNAME", L"USERDOMAIN", L"COMPUTERNAME", L"HOMEPATH", L"ONEDRIVE" })
			if (::GetEnvironmentVariableW(var, buf, _countof(buf)) && buf[0]) add(buf);
		// longest first: a profile folder is replaced before the user name inside it
		std::sort(c.secrets.begin(), c.secrets.end(), [](const std::wstring& x, const std::wstring& y) { return x.size() > y.size(); });
		return c;
	}

	std::wstring Sanitize(const std::wstring& text, const SanitizeContext& context)
	{
		std::wstring out = text;
		static const std::wregex rules[] = {
			std::wregex(LR"((password|passwd|pwd|token|secret|api[_-]?key|authorization)(\s*[:=]\s*)\S+)", std::regex::icase),
			std::wregex(LR"([A-Za-z]:[\\/][^\s"'<>|]*)"),                 // drive paths
			std::wregex(LR"(\\\\[^\s"'<>|\\]+\\[^\s"'<>|]*)"),            // UNC paths
			std::wregex(LR"([A-Za-z0-9._%+\-]+@[A-Za-z0-9\-]+(\.[A-Za-z0-9\-]+)+)"),
			std::wregex(LR"(\b\d{1,3}(\.\d{1,3}){3}\b)"),
			std::wregex(LR"([A-Za-z0-9+/_\-]{32,}={0,2})"),                // long tokens and keys
		};
		static const wchar_t* replacements[] = { L"$1$2<redacted>", L"<path>", L"<path>", L"<email>", L"<ip>", L"<secret>" };
		for (size_t i = 0; i < _countof(rules); ++i) out = std::regex_replace(out, rules[i], replacements[i]);
		for (const auto& secret : context.secrets)
		{
			if (secret.empty()) continue;
			for (size_t pos = 0;;)
			{
				const auto it = std::search(out.begin() + pos, out.end(), secret.begin(), secret.end(),
					[](wchar_t a, wchar_t b) { return towlower(a) == towlower(b); });
				if (it == out.end()) break;
				pos = static_cast<size_t>(it - out.begin());
				out.replace(pos, secret.size(), L"<redacted>");
				pos += 10;
			}
		}
		return out;
	}

	std::wstring RecentLogLines(const std::wstring& logDirectory, size_t maxLines, const SanitizeContext& context)
	{
		if (logDirectory.empty() || maxLines == 0) return std::wstring();
		WIN32_FIND_DATAW fd = {};
		std::wstring dir = logDirectory;
		if (dir.back() != L'\\') dir += L'\\';
		HANDLE find = ::FindFirstFileW((dir + L"*.log").c_str(), &fd);
		if (find == INVALID_HANDLE_VALUE) return std::wstring();
		std::wstring newest;
		FILETIME newestTime = {};
		do
		{
			if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
			if (newest.empty() || ::CompareFileTime(&fd.ftLastWriteTime, &newestTime) > 0) { newest = fd.cFileName; newestTime = fd.ftLastWriteTime; }
		} while (::FindNextFileW(find, &fd));
		::FindClose(find);
		if (newest.empty()) return std::wstring();
		HANDLE h = ::CreateFileW((dir + newest).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
		if (h == INVALID_HANDLE_VALUE) return std::wstring();
		LARGE_INTEGER size = {};
		::GetFileSizeEx(h, &size);
		const LONGLONG tail = std::min<LONGLONG>(size.QuadPart, 64 * 1024);
		LARGE_INTEGER at; at.QuadPart = size.QuadPart - tail;
		::SetFilePointerEx(h, at, nullptr, FILE_BEGIN);
		std::string bytes(static_cast<size_t>(tail), '\0');
		DWORD read = 0;
		if (tail > 0) ::ReadFile(h, &bytes[0], static_cast<DWORD>(tail), &read, nullptr);
		::CloseHandle(h);
		bytes.resize(read);
		std::wstring text = FromUtf8(bytes);
		std::vector<std::wstring> lines;
		std::wstringstream ss(text);
		for (std::wstring line; std::getline(ss, line);)
		{
			if (!line.empty() && line.back() == L'\r') line.pop_back();
			if (!line.empty()) lines.push_back(line);
		}
		if (at.QuadPart > 0 && !lines.empty()) lines.erase(lines.begin());   // the first line may be cut
		std::wstring out;
		const size_t first = lines.size() > maxLines ? lines.size() - maxLines : 0;
		for (size_t i = first; i < lines.size(); ++i)
		{
			std::wstring line = lines[i];
			if (line.size() > 300) line = line.substr(0, 300) + L"...";
			out += Sanitize(line, context);
			if (i + 1 < lines.size()) out += L"\r\n";
		}
		return out;
	}

	// =================================================================================================================
	// review states

	const wchar_t* ReviewName(Review r)
	{
		switch (r)
		{
		case Review::Reviewed: return L"Reviewed";
		case Review::PageOpened: return L"Reporting page opened";
		case Review::MarkedReported: return L"Marked as reported";
		default: return L"Not reviewed";
		}
	}

	bool CanTransition(Review from, Review to)
	{
		if (from == to) return true;
		if (from == Review::MarkedReported) return false;
		return static_cast<int>(to) > static_cast<int>(from);
	}

	namespace
	{
		const char* ReviewKey(Review r)
		{
			switch (r)
			{
			case Review::Reviewed: return "reviewed";
			case Review::PageOpened: return "reportingPageOpened";
			case Review::MarkedReported: return "markedReported";
			default: return "unreviewed";
			}
		}
	}

	ReviewStore::ReviewStore(const std::wstring& databaseDirectory)
	{
		m_path = databaseDirectory;
		if (!m_path.empty() && m_path.back() != L'\\') m_path += L'\\';
		m_path += kReviewFile;
	}

	bool ReviewStore::Load()
	{
		m_states.clear();
		std::ifstream in(m_path.c_str(), std::ios::binary);
		if (!in) return false;
		std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
		// the file is written by Save() only: {"schemaVersion":1,"reports":{"<uuid>":"<state>",...}}
		const size_t reports = text.find("\"reports\"");
		if (reports == std::string::npos) return false;
		size_t pos = text.find('{', reports);
		while (pos != std::string::npos)
		{
			const size_t k1 = text.find('"', pos + 1);
			if (k1 == std::string::npos) break;
			const size_t k2 = text.find('"', k1 + 1);
			const size_t v1 = k2 == std::string::npos ? k2 : text.find('"', k2 + 1);
			const size_t v2 = v1 == std::string::npos ? v1 : text.find('"', v1 + 1);
			if (v2 == std::string::npos) break;
			const std::wstring id = FromUtf8(text.substr(k1 + 1, k2 - k1 - 1));
			const std::string state = text.substr(v1 + 1, v2 - v1 - 1);
			if (IsUuid(id))
			{
				for (Review r : { Review::Unreviewed, Review::Reviewed, Review::PageOpened, Review::MarkedReported })
					if (state == ReviewKey(r)) m_states[id] = r;
			}
			pos = v2 + 1;
		}
		return true;
	}

	bool ReviewStore::Save() const
	{
		std::string out = "{\n  \"schemaVersion\": 1,\n  \"reports\": {";
		bool first = true;
		for (const auto& s : m_states)
		{
			out += first ? "\n" : ",\n";
			out += "    \"" + ToUtf8(s.first) + "\": \"" + ReviewKey(s.second) + "\"";
			first = false;
		}
		out += "\n  }\n}\n";
		return WriteFileAtomically(m_path, out);
	}

	Review ReviewStore::Get(const std::wstring& id) const
	{
		const auto it = m_states.find(id);
		return it == m_states.end() ? Review::Unreviewed : it->second;
	}

	bool ReviewStore::Set(const std::wstring& id, Review r)
	{
		if (!IsUuid(id) || !CanTransition(Get(id), r)) return false;
		m_states[id] = r;
		return true;
	}

	void ReviewStore::Remove(const std::wstring& id) { m_states.erase(id); }

	void ReviewStore::Retain(const std::vector<std::wstring>& existing)
	{
		const std::set<std::wstring> keep(existing.begin(), existing.end());
		for (auto it = m_states.begin(); it != m_states.end();)
			it = keep.count(it->first) ? std::next(it) : m_states.erase(it);
	}

	// =================================================================================================================
	// retention

	std::vector<std::wstring> SelectForDeletion(std::vector<StoredReport> reports, int64_t now, const RetentionPolicy& policy,
		const std::vector<std::wstring>& protectedIds)
	{
		std::vector<std::wstring> out;
		if (reports.empty()) return out;
		std::sort(reports.begin(), reports.end(), [](const StoredReport& a, const StoredReport& b)
			{ return a.created != b.created ? a.created > b.created : a.id > b.id; });   // newest first
		const std::set<std::wstring> keep(protectedIds.begin(), protectedIds.end());
		std::vector<bool> remove(reports.size(), false);
		const int64_t maxAge = int64_t((std::max)(policy.maxDays, 1)) * 86400;
		for (size_t i = 1; i < reports.size(); ++i)     // [0] is the newest report: always kept
			if (now - reports[i].created > maxAge) remove[i] = true;
		int kept = 0;
		uint64_t bytes = 0;
		for (size_t i = 0; i < reports.size(); ++i)
		{
			if (remove[i]) continue;
			const bool locked = i == 0 || keep.count(reports[i].id);
			if (!locked && (kept >= (std::max)(policy.maxReports, 1) || bytes + reports[i].bytes > policy.maxBytes)) { remove[i] = true; continue; }
			++kept;
			bytes += reports[i].bytes;
		}
		for (size_t i = reports.size(); i-- > 0;)        // oldest first
			if (remove[i] && !keep.count(reports[i].id)) out.push_back(reports[i].id);
		return out;
	}
}
