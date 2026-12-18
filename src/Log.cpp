/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "Log.h"
#include <condition_variable>
#include <thread>
#include <shlobj.h>
#include <shellapi.h>

#pragma comment(lib, "version.lib")

namespace Log
{
	namespace
	{
		constexpr size_t FILE_QUEUE_LIMIT = 100000;      // records waiting for the file writer
		constexpr DWORD FILE_RETRY_MS = 30000;            // after a file failure

		struct State
		{
			std::mutex mutex;
			Config config;
			std::deque<Record> history;
			std::vector<Record> pending;
			unsigned long long seq = 0;
			Stats stats;
			std::condition_variable cv;
			std::thread writer;
			bool stop = false;
			bool flushRequested = false;
			HWND listener = nullptr;
			UINT listenerMessage = 0;
			std::atomic<bool> posted{ false };
			std::atomic<int> minLevel{ static_cast<int>(Level::Info) };
			bool started = false;
		};

		State& S()
		{
			static State* s = new State();   // never destroyed: logging from static destructors stays safe
			return *s;
		}

		std::wstring Sanitize(const std::wstring& in)
		{
			// line breaks are normalized, other control characters removed: a message can not forge log lines
			std::wstring out;
			out.reserve(in.size());
			for (size_t i = 0; i < in.size(); ++i)
			{
				const wchar_t c = in[i];
				if (c == L'\r') { if (i + 1 < in.size() && in[i + 1] == L'\n') continue; out += L'\n'; continue; }
				if (c == L'\n' || c == L'\t' || c >= 0x20) { if (c != 0x7F && !(c >= 0x200E && c <= 0x200F) && !(c >= 0x202A && c <= 0x202E)) out += c; }
			}
			// the path of an archive entry ("D:\\a.zip|3-17\\main.cpp", VirtualFile.h): what is in an archive is not logged
			for (size_t bar = out.find(L'|'); bar != std::wstring::npos; bar = out.find(L'|', bar + 1))
			{
				size_t end = bar + 1;
				while (end < out.size() && (iswdigit(out[end]) || out[end] == L'-')) ++end;
				if (end == bar + 1 || end >= out.size() || out[end] != L'\\') continue;
				size_t from = out.rfind(L":\\", bar);
				if (from != std::wstring::npos && from > 0) --from;
				else from = out.rfind(L"\\\\", bar);
				if (from == std::wstring::npos) from = bar;
				size_t to = out.find_first_of(L"\n\"", end);
				if (to == std::wstring::npos) to = out.size();
				out.replace(from, to - from, L"(archive entry)");
				bar = from;
			}
			// and the form that is shown to the user ("D:\\a.zip!/src/main.cpp")
			for (size_t mark = out.find(L"!/"); mark != std::wstring::npos; mark = out.find(L"!/", mark + 1))
			{
				const size_t line = out.rfind(L'\n', mark);
				size_t from = out.rfind(L":\\", mark);
				if (from != std::wstring::npos && from > 0) --from;
				else from = out.rfind(L"\\\\", mark);
				if (from == std::wstring::npos || (line != std::wstring::npos && from < line)) continue;
				size_t to = out.find_first_of(L"\n\"", mark);
				if (to == std::wstring::npos) to = out.size();
				out.replace(from, to - from, L"(archive entry)");
				mark = from;
			}
			while (!out.empty() && (out.back() == L'\n' || out.back() == L' ')) out.pop_back();
			size_t start = 0;
			while (start < out.size() && out[start] == L'\n') ++start;
			return out.substr(start);
		}

		std::string Utf8(const std::wstring& w)
		{
			const int n = ::WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
			std::string s(n > 0 ? n : 0, '\0');
			if (n > 0) ::WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), &s[0], n, nullptr, nullptr);
			return s;
		}

		std::wstring DefaultDirectory()
		{
			wchar_t path[MAX_PATH] = {};
			if (FAILED(::SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, path))) return L"";
			return std::wstring(path) + L"\\VinaText\\logs";
		}

		std::wstring AppVersion()
		{
			wchar_t exe[MAX_PATH] = {};
			::GetModuleFileNameW(nullptr, exe, MAX_PATH);
			DWORD dummy = 0;
			const DWORD size = ::GetFileVersionInfoSizeW(exe, &dummy);
			std::vector<BYTE> data(size);
			VS_FIXEDFILEINFO* info = nullptr;
			UINT len = 0;
			if (size && ::GetFileVersionInfoW(exe, 0, size, data.data()) && ::VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&info), &len) && info)
			{
				wchar_t s[64];
				swprintf_s(s, L"%u.%u.%u.%u", HIWORD(info->dwFileVersionMS), LOWORD(info->dwFileVersionMS), HIWORD(info->dwFileVersionLS), LOWORD(info->dwFileVersionLS));
				return s;
			}
			return L"unknown";
		}

		std::wstring OsVersion()
		{
			// RtlGetVersion reports the real version (GetVersionEx is capped by the manifest)
			typedef LONG(WINAPI* RtlGetVersionFn)(OSVERSIONINFOW*);
			OSVERSIONINFOW v = { sizeof(v) };
			if (HMODULE ntdll = ::GetModuleHandleW(L"ntdll.dll"))
				if (auto fn = reinterpret_cast<RtlGetVersionFn>(::GetProcAddress(ntdll, "RtlGetVersion"))) fn(&v);
			wchar_t s[64];
			swprintf_s(s, L"Windows %lu.%lu build %lu", v.dwMajorVersion, v.dwMinorVersion, v.dwBuildNumber);
			return s;
		}

		// ------------------------------------------------------------------------------------------ file writer

		struct FileWriter
		{
			HANDLE file = INVALID_HANDLE_VALUE;
			std::wstring directory, path;
			unsigned long long size = 0;
			DWORD failedAt = 0;
			bool failing = false;
			unsigned long long droppedWritten = 0;

			void Close() { if (file != INVALID_HANDLE_VALUE) { ::FlushFileBuffers(file); ::CloseHandle(file); file = INVALID_HANDLE_VALUE; } }

			std::wstring Name(int index) const
			{
				if (index == 0) return directory + L"\\vinatext.log";
				return directory + L"\\vinatext." + std::to_wstring(index) + L".log";
			}

			void Prune(const Config& c)
			{
				// files beyond the count, and files older than the retention
				for (int i = (std::max)(1, c.maxFiles); i < 100; ++i)
				{
					if (!::DeleteFileW(Name(i).c_str()) && ::GetLastError() == ERROR_FILE_NOT_FOUND && i > c.maxFiles + 5) break;
				}
				if (c.retentionDays <= 0) return;
				FILETIME now;
				::GetSystemTimeAsFileTime(&now);
				const unsigned long long limit = static_cast<unsigned long long>(c.retentionDays) * 24 * 3600 * 10000000ull;
				for (int i = 1; i < c.maxFiles; ++i)
				{
					WIN32_FILE_ATTRIBUTE_DATA a;
					if (!::GetFileAttributesExW(Name(i).c_str(), GetFileExInfoStandard, &a)) continue;
					const unsigned long long t = (static_cast<unsigned long long>(a.ftLastWriteTime.dwHighDateTime) << 32) | a.ftLastWriteTime.dwLowDateTime;
					const unsigned long long n = (static_cast<unsigned long long>(now.dwHighDateTime) << 32) | now.dwLowDateTime;
					if (n > t && n - t > limit) ::DeleteFileW(Name(i).c_str());
				}
			}

			bool Open(const Config& c)
			{
				directory = c.directory.empty() ? DefaultDirectory() : c.directory;
				if (directory.empty()) return false;
				const int rc = ::SHCreateDirectoryExW(nullptr, directory.c_str(), nullptr);
				if (rc != ERROR_SUCCESS && rc != ERROR_ALREADY_EXISTS && rc != ERROR_FILE_EXISTS) return false;
				Prune(c);
				path = Name(0);
				file = ::CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
				if (file == INVALID_HANDLE_VALUE) return false;
				LARGE_INTEGER li = {};
				::GetFileSizeEx(file, &li);
				size = static_cast<unsigned long long>(li.QuadPart);
				return true;
			}

			void Rotate(const Config& c)
			{
				Close();
				const int n = (std::max)(1, c.maxFiles);
				::DeleteFileW(Name(n - 1).c_str());
				for (int i = n - 2; i >= 0; --i) ::MoveFileExW(Name(i).c_str(), Name(i + 1).c_str(), MOVEFILE_REPLACE_EXISTING);
				Open(c);
			}

			// returns false when the file can not be written (the caller counts the records as dropped)
			bool Write(const std::vector<Record>& records, const Config& c, unsigned long long dropped, bool bFlush)
			{
				if (records.empty() && dropped == droppedWritten) { if (bFlush && file != INVALID_HANDLE_VALUE) ::FlushFileBuffers(file); return true; }
				if (failing && ::GetTickCount() - failedAt < FILE_RETRY_MS) return false;
				if (file == INVALID_HANDLE_VALUE && !Open(c)) { failing = true; failedAt = ::GetTickCount(); return false; }
				std::string buffer;
				if (dropped != droppedWritten)
				{
					Record r;
					::GetSystemTimeAsFileTime(&r.utc);
					r.level = Level::Warning;
					r.component = Component::Diagnostics;
					r.message = std::to_wstring(dropped - droppedWritten) + L" log records were not written to this file because the log queue was full.";
					buffer += Utf8(FormatRecord(r, true)) + "\r\n";
					droppedWritten = dropped;
				}
				bool bImportant = bFlush;
				for (const Record& r : records)
				{
					buffer += Utf8(FormatRecord(r, true)) + "\r\n";
					if (r.level >= Level::Error) bImportant = true;
					if (buffer.size() > (1 << 20)) { if (!Put(buffer, c)) return false; buffer.clear(); }
				}
				if (!buffer.empty() && !Put(buffer, c)) return false;
				if (bImportant) ::FlushFileBuffers(file);   // errors reach the disk at once
				failing = false;
				return true;
			}

			bool Put(const std::string& data, const Config& c)
			{
				if (size + data.size() > c.maxFileBytes && size > 0) Rotate(c);
				if (file == INVALID_HANDLE_VALUE) { failing = true; failedAt = ::GetTickCount(); return false; }
				DWORD written = 0;
				if (!::WriteFile(file, data.data(), static_cast<DWORD>(data.size()), &written, nullptr) || written != data.size())
				{
					// disk full, removed drive, ...: the file is closed and tried again later (no recursive logging)
					Close();
					failing = true;
					failedAt = ::GetTickCount();
					return false;
				}
				size += written;
				return true;
			}
		};

		void WriterLoop()
		{
			State& s = S();
			FileWriter w;
			for (;;)
			{
				std::vector<Record> batch;
				Config config;
				bool bFlush = false, bStop = false;
				unsigned long long dropped = 0;
				{
					std::unique_lock<std::mutex> lock(s.mutex);
					s.cv.wait_for(lock, std::chrono::milliseconds(500), [&]() { return s.stop || s.flushRequested || s.pending.size() >= 512; });
					batch.swap(s.pending);
					config = s.config;
					bFlush = s.flushRequested || s.stop;
					bStop = s.stop;
					s.flushRequested = false;
					dropped = s.stats.dropped;
				}
				if (config.fileEnabled)
				{
					if (w.directory != (config.directory.empty() ? DefaultDirectory() : config.directory)) w.Close();
					if (!w.Write(batch, config, dropped, bFlush))
					{
						std::lock_guard<std::mutex> lock(s.mutex);
						s.stats.dropped += batch.size();
						s.stats.fileFailing = true;
					}
					else
					{
						std::lock_guard<std::mutex> lock(s.mutex);
						s.stats.fileFailing = false;
					}
				}
				else w.Close();
				if (bStop) break;
			}
			w.Close();
		}
	}

	// ------------------------------------------------------------------------------------------------ API

	const wchar_t* LevelName(Level l)
	{
		static const wchar_t* names[] = { L"Trace", L"Debug", L"Information", L"Warning", L"Error", L"Critical" };
		return names[static_cast<int>(l)];
	}

	const wchar_t* LevelTag(Level l)
	{
		static const wchar_t* tags[] = { L"TRACE", L"DEBUG", L"INFO", L"WARN", L"ERROR", L"CRIT" };
		return tags[static_cast<int>(l)];
	}

	std::wstring FormatLocalTime(const FILETIME& utc, bool bDate)
	{
		FILETIME local;
		SYSTEMTIME st;
		::FileTimeToLocalFileTime(&utc, &local);
		::FileTimeToSystemTime(&local, &st);
		wchar_t s[64];
		if (bDate) swprintf_s(s, L"%04u-%02u-%02u %02u:%02u:%02u.%03u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
		else swprintf_s(s, L"%02u:%02u:%02u.%03u", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
		return s;
	}

	std::wstring FormatRecord(const Record& r, bool bUtc)
	{
		wchar_t t[64];
		if (bUtc)
		{
			SYSTEMTIME st;
			::FileTimeToSystemTime(&r.utc, &st);
			swprintf_s(t, L"%04u-%02u-%02uT%02u:%02u:%02u.%03uZ", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
		}
		else wcscpy_s(t, FormatLocalTime(r.utc, true).c_str());
		std::wstring line = std::wstring(t) + L" [" + LevelTag(r.level) + L"] [" + r.component + L"]";
		if (!r.event.empty()) line += L" [" + r.event + L"]";
		std::wstring msg = r.message;
		// continuation lines are indented: they can not be mistaken for records
		size_t p = 0;
		while ((p = msg.find(L'\n', p)) != std::wstring::npos) { msg.replace(p, 1, L"\r\n    | "); p += 8; }
		line += L" " + msg;
		if (r.code) { wchar_t c[48]; swprintf_s(c, (r.code < 0 || r.code > 0xFFFF) ? L" (code 0x%08llX)" : L" (code %lld)", r.code); line += c; }
		if (bUtc) line += L" {tid " + std::to_wstring(r.thread) + L"}";
		return line;
	}

	void Start(const Config& config)
	{
		State& s = S();
		{
			std::lock_guard<std::mutex> lock(s.mutex);
			if (s.started) return;
			s.config = config;
			s.minLevel = static_cast<int>(config.minLevel);
			s.started = true;
			s.stop = false;
		}
		s.writer = std::thread(WriterLoop);
		Write(Level::Info, Component::Application, L"VinaText " + AppVersion() + L" started (" + OsVersion() + L", process " + std::to_wstring(::GetCurrentProcessId()) + L").", L"Application.Started");
	}

	void Configure(const Config& config)
	{
		State& s = S();
		std::lock_guard<std::mutex> lock(s.mutex);
		s.config = config;
		s.minLevel = static_cast<int>(config.minLevel);
		while (s.history.size() > (std::max)(static_cast<size_t>(100), config.historyRecords)) s.history.pop_front();
	}

	void Shutdown()
	{
		State& s = S();
		{
			std::lock_guard<std::mutex> lock(s.mutex);
			if (!s.started) return;
			s.listener = nullptr;
		}
		Write(Level::Info, Component::Application, L"VinaText closed.", L"Application.Closed");
		{
			std::lock_guard<std::mutex> lock(s.mutex);
			s.stop = true;
		}
		s.cv.notify_all();
		if (s.writer.joinable()) s.writer.join();
		std::lock_guard<std::mutex> lock(s.mutex);
		s.started = false;
	}

	bool IsEnabled(Level level)
	{
		return static_cast<int>(level) >= S().minLevel.load();
	}

	void Write(Level level, const wchar_t* component, const std::wstring& message, const wchar_t* event, long long code)
	{
		State& s = S();
		if (static_cast<int>(level) < s.minLevel.load() && level < Level::Error) return;
		Record r;
		::GetSystemTimeAsFileTime(&r.utc);
		r.level = level;
		r.component = component ? component : Component::Application;
		if (event) r.event = event;
		r.message = Sanitize(message);
		if (r.message.empty()) return;
		r.thread = ::GetCurrentThreadId();
		r.code = code;
		HWND hListener = nullptr;
		UINT listenerMessage = 0;
		bool bWake = false;
		{
			std::lock_guard<std::mutex> lock(s.mutex);
			r.seq = ++s.seq;
			++s.stats.total;
			++s.stats.counts[static_cast<int>(level)];
			if (s.started && s.config.fileEnabled && level >= s.config.fileMinLevel)
			{
				if (s.pending.size() >= FILE_QUEUE_LIMIT)
				{
					// overflow: routine records go first, errors stay
					auto it = std::find_if(s.pending.begin(), s.pending.end(), [](const Record& x) { return x.level < Level::Warning; });
					if (it != s.pending.end()) s.pending.erase(it); else s.pending.erase(s.pending.begin());
					++s.stats.dropped;
				}
				s.pending.push_back(r);
				bWake = level >= Level::Error || s.pending.size() >= 512;
			}
			s.history.push_back(std::move(r));
			const size_t limit = (std::max)(static_cast<size_t>(100), s.config.historyRecords);
			while (s.history.size() > limit) s.history.pop_front();
			s.stats.retained = s.history.size();
			hListener = s.listener;
			listenerMessage = s.listenerMessage;
		}
		if (bWake) s.cv.notify_one();
		if (hListener && !s.posted.exchange(true)) ::PostMessage(hListener, listenerMessage, 0, 0);
	}

	void Writef(Level level, const wchar_t* component, const wchar_t* format, ...)
	{
		if (static_cast<int>(level) < S().minLevel.load() && level < Level::Error) return;
		va_list args;
		va_start(args, format);
		CString s;
		s.FormatV(format, args);
		va_end(args);
		Write(level, component, static_cast<LPCWSTR>(s));
	}

	void SetListener(HWND hWnd, UINT message)
	{
		State& s = S();
		std::lock_guard<std::mutex> lock(s.mutex);
		s.listener = hWnd;
		s.listenerMessage = message;
		s.posted = false;
	}

	void ListenerDone()
	{
		S().posted = false;
	}

	size_t Read(unsigned long long afterSeq, std::vector<Record>& out, size_t maxRecords)
	{
		State& s = S();
		std::lock_guard<std::mutex> lock(s.mutex);
		// history is ordered by sequence: binary search for the first newer record
		auto it = std::upper_bound(s.history.begin(), s.history.end(), afterSeq, [](unsigned long long v, const Record& r) { return v < r.seq; });
		const size_t n = (std::min)(maxRecords, static_cast<size_t>(s.history.end() - it));
		out.insert(out.end(), it, it + n);
		return n;
	}

	Stats GetStats()
	{
		State& s = S();
		std::lock_guard<std::mutex> lock(s.mutex);
		return s.stats;
	}

	std::wstring Directory()
	{
		State& s = S();
		std::lock_guard<std::mutex> lock(s.mutex);
		return s.config.directory.empty() ? DefaultDirectory() : s.config.directory;
	}

	void Flush()
	{
		State& s = S();
		{
			std::lock_guard<std::mutex> lock(s.mutex);
			s.flushRequested = true;
		}
		s.cv.notify_one();
	}

	void DeleteFiles()
	{
		State& s = S();
		Config c;
		{
			std::lock_guard<std::mutex> lock(s.mutex);
			c = s.config;
			c.fileEnabled = false;
			std::swap(s.config, c);   // the writer closes the current file
		}
		Flush();
		::Sleep(600);
		const std::wstring dir = Directory();
		::DeleteFileW((dir + L"\\vinatext.log").c_str());
		for (int i = 1; i < 100; ++i) ::DeleteFileW((dir + L"\\vinatext." + std::to_wstring(i) + L".log").c_str());
		std::lock_guard<std::mutex> lock(s.mutex);
		std::swap(s.config, c);
	}
}
