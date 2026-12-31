/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// No precompiled header: tests/releasecheck builds this file alone (see ReleaseCheckCore.h)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#include <algorithm>
#include <cstring>
#include "ReleaseCheckCore.h"
#include "json/picojson.h"

#pragma comment(lib, "winhttp.lib")

namespace ReleaseCheck
{
	// --------------------------------------------------------------------------------------------------- versions
	bool ParseVersion(const std::string& text, Version& version)
	{
		version = Version();
		size_t i = 0;
		if (i < text.size() && (text[i] == 'v' || text[i] == 'V')) ++i;
		if (i >= text.size()) return false;
		while (true)
		{
			if (version.count == 4) return false;
			size_t digits = 0;
			unsigned value = 0;
			while (i < text.size() && text[i] >= '0' && text[i] <= '9')
			{
				if (++digits > 6) return false;   // no overflow: at most 999999
				value = value * 10 + static_cast<unsigned>(text[i] - '0');
				++i;
			}
			if (digits == 0) return false;
			version.parts[version.count++] = value;
			if (i == text.size()) return true;
			if (text[i] != '.') return false;
			++i;
			if (i == text.size()) return false;   // "2.2."
		}
	}

	int Compare(const Version& a, const Version& b)
	{
		for (int i = 0; i < 4; ++i)
		{
			if (a.parts[i] < b.parts[i]) return -1;
			if (a.parts[i] > b.parts[i]) return 1;
		}
		return 0;
	}

	std::string ToString(const Version& version)
	{
		int n = version.count;
		while (n > 2 && version.parts[n - 1] == 0) --n;
		std::string s;
		for (int i = 0; i < n; ++i)
		{
			if (i) s += '.';
			s += std::to_string(version.parts[i]);
		}
		return s;
	}

	// --------------------------------------------------------------------------------------------------- metadata
	namespace
	{
		// picojson parses recursively: an answer nested deeper than this is refused before it is parsed
		bool NestingWithin(const std::string& json, int maxDepth)
		{
			int depth = 0;
			bool inString = false, escaped = false;
			for (const char c : json)
			{
				if (inString)
				{
					if (escaped) escaped = false;
					else if (c == '\\') escaped = true;
					else if (c == '"') inString = false;
					continue;
				}
				if (c == '"') inString = true;
				else if (c == '[' || c == '{') { if (++depth > maxDepth) return false; }
				else if (c == ']' || c == '}') --depth;
			}
			return true;
		}

		// plain text for a dialog: no control characters, no direction overrides, at most maxBytes of whole characters
		std::string PlainText(const std::string& in, size_t maxBytes)
		{
			std::string out;
			for (size_t i = 0; i < in.size(); ++i)
			{
				const unsigned char c = static_cast<unsigned char>(in[i]);
				if (c < 0x20 || c == 0x7F) { out += ' '; continue; }
				// U+202A..U+202E and U+2066..U+2069 (E2 80 AA..AE, E2 81 A6..A9): the text could be shown reversed
				if (c == 0xE2 && i + 2 < in.size())
				{
					const unsigned char c1 = static_cast<unsigned char>(in[i + 1]), c2 = static_cast<unsigned char>(in[i + 2]);
					if ((c1 == 0x80 && c2 >= 0xAA && c2 <= 0xAE) || (c1 == 0x81 && c2 >= 0xA6 && c2 <= 0xA9)) { i += 2; continue; }
				}
				out += static_cast<char>(c);
			}
			if (out.size() > maxBytes)
			{
				size_t cut = maxBytes;
				while (cut > 0 && (static_cast<unsigned char>(out[cut]) & 0xC0) == 0x80) --cut;   // not inside a character
				out.resize(cut);
			}
			const size_t first = out.find_first_not_of(' '), last = out.find_last_not_of(' ');
			return first == std::string::npos ? std::string() : out.substr(first, last - first + 1);
		}

		bool EqualsNoCase(const std::string& a, const char* b)
		{
			const size_t n = std::strlen(b);
			if (a.size() != n) return false;
			for (size_t i = 0; i < n; ++i)
			{
				char x = a[i], y = b[i];
				if (x >= 'A' && x <= 'Z') x = static_cast<char>(x - 'A' + 'a');
				if (y >= 'A' && y <= 'Z') y = static_cast<char>(y - 'A' + 'a');
				if (x != y) return false;
			}
			return true;
		}

		bool SafeTag(const std::string& tag)
		{
			if (tag.empty() || tag.size() > 64 || tag.find("..") != std::string::npos) return false;
			for (const char c : tag)
				if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_')) return false;
			return true;
		}

		// days since 1970-01-01 of a date of the proleptic Gregorian calendar (H. Hinnant's days_from_civil)
		int64_t DaysFromCivil(int64_t y, unsigned m, unsigned d)
		{
			y -= m <= 2;
			const int64_t era = (y >= 0 ? y : y - 399) / 400;
			const unsigned yoe = static_cast<unsigned>(y - era * 400);
			const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
			const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
			return era * 146097 + static_cast<int64_t>(doe) - 719468;
		}
	}

	bool ParseIsoTime(const std::string& t, int64_t& seconds)
	{
		// "2026-12-26T01:01:00Z"
		if (t.size() != 20 || t[4] != '-' || t[7] != '-' || t[10] != 'T' || t[13] != ':' || t[16] != ':' || t[19] != 'Z') return false;
		auto num = [&](size_t at, size_t n, int& v) -> bool
		{
			v = 0;
			for (size_t i = at; i < at + n; ++i) { if (t[i] < '0' || t[i] > '9') return false; v = v * 10 + (t[i] - '0'); }
			return true;
		};
		int y, mo, d, h, mi, s;
		if (!num(0, 4, y) || !num(5, 2, mo) || !num(8, 2, d) || !num(11, 2, h) || !num(14, 2, mi) || !num(17, 2, s)) return false;
		static const int days[] = { 31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
		if (y < 2000 || y > 2200 || mo < 1 || mo > 12 || d < 1 || d > days[mo - 1] || h > 23 || mi > 59 || s > 60) return false;
		const bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
		if (mo == 2 && d == 29 && !leap) return false;
		seconds = DaysFromCivil(y, static_cast<unsigned>(mo), static_cast<unsigned>(d)) * 86400 + h * 3600 + mi * 60 + (std::min)(s, 59);
		return true;
	}

	bool IsOfficialReleaseUrl(const std::string& url, const std::string& tag)
	{
		if (url.size() > 300 || !SafeTag(tag)) return false;
		for (const char c : url)
		{
			const unsigned char u = static_cast<unsigned char>(c);
			if (u <= 0x20 || u >= 0x7F || c == '\\' || c == '%' || c == '?' || c == '#' || c == '@') return false;
		}
		const std::string scheme = "https://";
		if (url.size() < scheme.size() || !EqualsNoCase(url.substr(0, scheme.size()), "https://")) return false;
		const size_t slash = url.find('/', scheme.size());
		if (slash == std::string::npos) return false;
		const std::string host = url.substr(scheme.size(), slash - scheme.size());
		if (!EqualsNoCase(host, "github.com") && !EqualsNoCase(host, "github.com:443")) return false;
		// /vinadevs/VinaText/releases/tag/<tag>, nothing more
		std::string path = url.substr(slash + 1);
		std::string seg[5];
		for (int i = 0; i < 5; ++i)
		{
			const size_t next = path.find('/');
			if (i < 4) { if (next == std::string::npos) return false; seg[i] = path.substr(0, next); path = path.substr(next + 1); }
			else { if (next != std::string::npos) return false; seg[i] = path; }
		}
		return EqualsNoCase(seg[0], kOwner) && EqualsNoCase(seg[1], kRepository) && seg[2] == "releases" && seg[3] == "tag" && seg[4] == tag;
	}

	ParseResult ParseRelease(const std::string& json, ReleaseInfo& info)
	{
		info = ReleaseInfo();
		if (!NestingWithin(json, 64)) return ParseResult::NotJson;
		picojson::value root;
		const std::string error = picojson::parse(root, json);
		if (!error.empty() || !root.is<picojson::object>()) return ParseResult::NotJson;
		const picojson::object& o = root.get<picojson::object>();
		auto text = [&](const char* key, std::string& out) -> bool
		{
			const auto it = o.find(key);
			if (it == o.end() || !it->second.is<std::string>()) return false;
			out = it->second.get<std::string>();
			return true;
		};
		auto flag = [&](const char* key, bool& out) -> bool
		{
			const auto it = o.find(key);
			if (it == o.end() || !it->second.is<bool>()) return false;
			out = it->second.get<bool>();
			return true;
		};
		bool draft = false, prerelease = false;
		if (!text("tag_name", info.tag) || !text("html_url", info.url) || !flag("draft", draft) || !flag("prerelease", prerelease)) return ParseResult::MissingField;
		if (draft) return ParseResult::Draft;
		if (prerelease) return ParseResult::Prerelease;
		Version v;
		if (!ParseVersion(info.tag, v)) return ParseResult::BadVersion;
		info.version = ToString(v);
		if (!IsOfficialReleaseUrl(info.url, info.tag)) return ParseResult::BadUrl;
		if (!text("published_at", info.publishedAt) || !ParseIsoTime(info.publishedAt, info.published)) return ParseResult::BadDate;
		std::string name;
		if (text("name", name)) info.name = PlainText(name, 200);
		if (info.name.empty()) info.name = info.tag;
		return ParseResult::Ok;
	}

	const char* ToString(ParseResult r)
	{
		switch (r)
		{
		case ParseResult::Ok: return "ok";
		case ParseResult::NotJson: return "not a JSON object";
		case ParseResult::MissingField: return "a required field is missing";
		case ParseResult::Draft: return "draft release";
		case ParseResult::Prerelease: return "prerelease";
		case ParseResult::BadVersion: return "the tag is not a version";
		case ParseResult::BadUrl: return "the release URL is not the official release page";
		case ParseResult::BadDate: return "the publication date is not valid";
		}
		return "?";
	}

	// --------------------------------------------------------------------------------------------------- schedule
	namespace
	{
		ScheduleState Sane(int64_t now, const ScheduleState& state)
		{
			ScheduleState s = state;
			if (s.lastAttempt > now) s.lastAttempt = 0;                 // in the future: the clock was set back
			if (s.notBefore - now > kInterval) s.notBefore = 0;         // farther than GitHub ever asks
			return s;
		}
	}

	bool AutomaticCheckDue(int64_t now, const ScheduleState& state)
	{
		return SecondsUntilDue(now, state) == 0;
	}

	int64_t SecondsUntilDue(int64_t now, const ScheduleState& state)
	{
		const ScheduleState s = Sane(now, state);
		int64_t wait = 0;
		if (s.lastAttempt > 0) wait = (std::max)(wait, s.lastAttempt + kInterval - now);
		if (s.notBefore > now) wait = (std::max)(wait, s.notBefore - now);
		return (std::max)(wait, static_cast<int64_t>(0));
	}

	int64_t RateLimitWait(int64_t now, const std::string& retryAfter, const std::string& remaining, const std::string& reset)
	{
		auto number = [](const std::string& s, int64_t& v) -> bool
		{
			if (s.empty() || s.size() > 12) return false;
			v = 0;
			for (const char c : s) { if (c < '0' || c > '9') return false; v = v * 10 + (c - '0'); }
			return true;
		};
		int64_t wait = 60, v = 0;
		if (number(retryAfter, v)) wait = v;
		else if (remaining == "0" && number(reset, v)) wait = v - now;
		return now + (std::min)((std::max)(wait, static_cast<int64_t>(60)), kInterval);
	}

	// --------------------------------------------------------------------------------------------------- request
	bool Cancellation::Keep(int slot, void* handle)
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		if (m_cancelled.load())
		{
			if (handle) ::WinHttpCloseHandle(handle);
			return false;
		}
		m_handles[slot] = handle;
		return true;
	}

	void Cancellation::CloseAll()
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		for (int i = 1; i >= 0; --i)   // request, connection
			if (m_handles[i]) { ::WinHttpCloseHandle(m_handles[i]); m_handles[i] = nullptr; }
	}

	namespace
	{
		std::mutex g_sessionMutex;
		HINTERNET g_session = nullptr;
		bool g_sessionLoopback = false;

		HINTERNET SharedSession(const std::wstring& userAgent, bool loopback, DWORD& error)
		{
			std::lock_guard<std::mutex> lock(g_sessionMutex);
			if (g_session && g_sessionLoopback != loopback) { ::WinHttpCloseHandle(g_session); g_session = nullptr; }   // tests only
			if (g_session) return g_session;
			// no proxy for the test server on this computer; the system proxy settings for GitHub
			g_session = ::WinHttpOpen(userAgent.c_str(), loopback ? WINHTTP_ACCESS_TYPE_NO_PROXY : WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
				WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
			if (!g_session) { error = ::GetLastError(); return nullptr; }
			g_sessionLoopback = loopback;
			DWORD protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
#ifdef WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3
			protocols |= WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3;
#endif
			if (!::WinHttpSetOption(g_session, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof(protocols)))
			{
				protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;   // a Windows that does not know TLS 1.3 here
				::WinHttpSetOption(g_session, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof(protocols));
			}
			return g_session;
		}
	}

	void CloseSharedSession()
	{
		std::lock_guard<std::mutex> lock(g_sessionMutex);
		if (g_session) { ::WinHttpCloseHandle(g_session); g_session = nullptr; }
	}

	void Cancellation::Cancel()
	{
		m_cancelled.store(true);
		CloseAll();   // a blocked WinHttpSendRequest, WinHttpReceiveResponse or WinHttpReadData returns at once
	}

	const char* ToString(FetchStatus s)
	{
		switch (s)
		{
		case FetchStatus::Ok: return "ok";
		case FetchStatus::Offline: return "no connection";
		case FetchStatus::Timeout: return "timed out";
		case FetchStatus::Cancelled: return "cancelled";
		case FetchStatus::Certificate: return "certificate not valid";
		case FetchStatus::Redirect: return "redirected";
		case FetchStatus::RateLimited: return "rate limited";
		case FetchStatus::NotFound: return "no release";
		case FetchStatus::HttpError: return "HTTP error";
		case FetchStatus::TooLarge: return "answer too large";
		case FetchStatus::BadEndpoint: return "endpoint not allowed";
		case FetchStatus::Failed: return "failed";
		}
		return "?";
	}

	namespace
	{
		struct Url
		{
			bool secure = false;
			std::wstring host, path;
			INTERNET_PORT port = 0;
		};

		bool Crack(const std::wstring& text, Url& url)
		{
			URL_COMPONENTS c = { sizeof(c) };
			c.dwHostNameLength = c.dwUrlPathLength = c.dwExtraInfoLength = c.dwSchemeLength = c.dwUserNameLength = static_cast<DWORD>(-1);
			if (!::WinHttpCrackUrl(text.c_str(), static_cast<DWORD>(text.size()), 0, &c)) return false;
			if (c.dwUserNameLength) return false;
			url.secure = c.nScheme == INTERNET_SCHEME_HTTPS;
			if (!url.secure && c.nScheme != INTERNET_SCHEME_HTTP) return false;
			url.host.assign(c.lpszHostName, c.dwHostNameLength);
			url.path.assign(c.lpszUrlPath, c.dwUrlPathLength);
			if (c.dwExtraInfoLength) url.path.append(c.lpszExtraInfo, c.dwExtraInfoLength);
			url.port = c.nPort;
			return true;
		}

		std::string Header(HINTERNET request, const wchar_t* name)
		{
			wchar_t buffer[128] = {};
			DWORD size = sizeof(buffer);
			if (!::WinHttpQueryHeaders(request, WINHTTP_QUERY_CUSTOM, name, buffer, &size, WINHTTP_NO_HEADER_INDEX)) return std::string();
			std::string s;
			for (const wchar_t* p = buffer; *p && s.size() < 32; ++p) s += *p >= 0x20 && *p < 0x7F ? static_cast<char>(*p) : '?';
			return s;
		}

		FetchStatus FromError(DWORD e)
		{
			switch (e)
			{
			case ERROR_WINHTTP_NAME_NOT_RESOLVED:
			case ERROR_WINHTTP_CANNOT_CONNECT:
			case ERROR_WINHTTP_CONNECTION_ERROR:
				return FetchStatus::Offline;
			case ERROR_WINHTTP_TIMEOUT: return FetchStatus::Timeout;
			case ERROR_WINHTTP_OPERATION_CANCELLED: return FetchStatus::Cancelled;
			case ERROR_WINHTTP_SECURE_FAILURE:
			case ERROR_WINHTTP_SECURE_INVALID_CA:
			case ERROR_WINHTTP_SECURE_INVALID_CERT:
			case ERROR_WINHTTP_SECURE_CERT_CN_INVALID:
			case ERROR_WINHTTP_SECURE_CERT_DATE_INVALID:
			case ERROR_WINHTTP_SECURE_CERT_REVOKED:
			case ERROR_WINHTTP_SECURE_CERT_REV_FAILED:
			case ERROR_WINHTTP_SECURE_CERT_WRONG_USAGE:
			case ERROR_WINHTTP_SECURE_CHANNEL_ERROR:
				return FetchStatus::Certificate;
			case ERROR_WINHTTP_REDIRECT_FAILED: return FetchStatus::Redirect;
			}
			return FetchStatus::Failed;
		}

		// the deadline of the whole request, on a thread pool timer: it cancels the request when the time is up
		struct Deadline
		{
			Cancellation& cancel;
			std::atomic<bool> hit{ false };
			PTP_TIMER timer = nullptr;
			Deadline(Cancellation& c, int ms) : cancel(c)
			{
				timer = ::CreateThreadpoolTimer([](PTP_CALLBACK_INSTANCE, PVOID context, PTP_TIMER)
				{
					Deadline* d = static_cast<Deadline*>(context);
					d->hit.store(true);
					d->cancel.Cancel();
				}, this, nullptr);
				if (timer)
				{
					ULARGE_INTEGER due;
					due.QuadPart = static_cast<ULONGLONG>(-static_cast<LONGLONG>(ms) * 10000);   // relative, 100 ns units
					FILETIME ft = { due.LowPart, due.HighPart };
					::SetThreadpoolTimer(timer, &ft, 0, 0);
				}
			}
			~Deadline()
			{
				if (!timer) return;
				::SetThreadpoolTimer(timer, nullptr, 0, 0);
				::WaitForThreadpoolTimerCallbacks(timer, TRUE);
				::CloseThreadpoolTimer(timer);
			}
		};
	}

	bool IsAllowedEndpoint(const std::wstring& text, bool allowLoopback)
	{
		if (text == kApiUrl) return true;
		if (!allowLoopback) return false;
		Url url;
		if (!Crack(text, url)) return false;
		return _wcsicmp(url.host.c_str(), L"127.0.0.1") == 0 || _wcsicmp(url.host.c_str(), L"localhost") == 0;
	}

	FetchResult Fetch(const std::wstring& text, const std::wstring& userAgent, Cancellation& cancel, const Limits& limits, bool allowLoopback, int64_t now)
	{
		FetchResult result;
		Url url;
		if (!IsAllowedEndpoint(text, allowLoopback) || !Crack(text, url)) { result.status = FetchStatus::BadEndpoint; return result; }
		const bool loopback = text != kApiUrl;
		Deadline deadline(cancel, limits.deadlineMs);
		auto fail = [&](DWORD error) -> FetchResult&
		{
			result.win32 = error;
			result.status = deadline.hit.load() ? FetchStatus::Timeout : cancel.Cancelled() ? FetchStatus::Cancelled : FromError(error);
			result.body.clear();
			cancel.CloseAll();
			return result;
		};

		if (cancel.Cancelled()) return fail(ERROR_WINHTTP_OPERATION_CANCELLED);
		DWORD error = 0;
		HINTERNET session = SharedSession(userAgent, loopback, error);
		if (!session) return fail(error);
		HINTERNET connection = ::WinHttpConnect(session, url.host.c_str(), url.port, 0);
		if (!connection) return fail(::GetLastError());
		if (!cancel.Keep(0, connection)) return fail(ERROR_WINHTTP_OPERATION_CANCELLED);
		static LPCWSTR accept[] = { L"application/vnd.github+json", nullptr };
		HINTERNET request = ::WinHttpOpenRequest(connection, L"GET", url.path.c_str(), nullptr, WINHTTP_NO_REFERER, accept,
			(url.secure ? WINHTTP_FLAG_SECURE : 0) | WINHTTP_FLAG_REFRESH);
		if (!request) return fail(::GetLastError());
		if (!cancel.Keep(1, request)) return fail(ERROR_WINHTTP_OPERATION_CANCELLED);
		::WinHttpSetTimeouts(request, limits.resolveMs, limits.connectMs, limits.sendMs, limits.receiveMs);
		DWORD wait = static_cast<DWORD>(limits.receiveMs);   // the wait for the headers has its own timeout (90 s by default)
		::WinHttpSetOption(request, WINHTTP_OPTION_RECEIVE_RESPONSE_TIMEOUT, &wait, sizeof(wait));
		// no redirects (the address is fixed), no cookies, no connection kept open, never the Windows credentials
		DWORD option = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
		::WinHttpSetOption(request, WINHTTP_OPTION_REDIRECT_POLICY, &option, sizeof(option));
		option = WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_KEEP_ALIVE;
		::WinHttpSetOption(request, WINHTTP_OPTION_DISABLE_FEATURE, &option, sizeof(option));
		option = WINHTTP_AUTOLOGON_SECURITY_LEVEL_HIGH;
		::WinHttpSetOption(request, WINHTTP_OPTION_AUTOLOGON_POLICY, &option, sizeof(option));

		const wchar_t* headers = L"X-GitHub-Api-Version: 2022-11-28\r\n";
		if (!::WinHttpSendRequest(request, headers, static_cast<DWORD>(-1L), WINHTTP_NO_REQUEST_DATA, 0, 0, 0)) return fail(::GetLastError());
		if (!::WinHttpReceiveResponse(request, nullptr)) return fail(::GetLastError());

		DWORD code = 0, size = sizeof(code);
		if (!::WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &size, WINHTTP_NO_HEADER_INDEX))
			return fail(::GetLastError());
		result.http = static_cast<int>(code);
		if (code != 200)
		{
			if (code >= 300 && code < 400) result.status = FetchStatus::Redirect;
			else if (code == 404) result.status = FetchStatus::NotFound;
			else
			{
				const std::string retryAfter = Header(request, L"Retry-After"), remaining = Header(request, L"X-RateLimit-Remaining");
				if (code == 429 || (code == 403 && (!retryAfter.empty() || remaining == "0")))
				{
					result.status = FetchStatus::RateLimited;
					result.notBefore = RateLimitWait(now, retryAfter, remaining, Header(request, L"X-RateLimit-Reset"));
				}
				else result.status = FetchStatus::HttpError;
			}
			cancel.CloseAll();
			return result;
		}
		DWORD length = 0;
		size = sizeof(length);
		if (::WinHttpQueryHeaders(request, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &length, &size, WINHTTP_NO_HEADER_INDEX)
			&& length > limits.maxBytes)
		{
			result.status = FetchStatus::TooLarge;
			cancel.CloseAll();
			return result;
		}
		char buffer[16384];
		while (true)
		{
			DWORD read = 0;
			if (!::WinHttpReadData(request, buffer, sizeof(buffer), &read)) return fail(::GetLastError());
			if (read == 0) break;
			if (result.body.size() + read > limits.maxBytes)
			{
				result.status = FetchStatus::TooLarge;
				result.body.clear();
				cancel.CloseAll();
				return result;
			}
			result.body.append(buffer, read);
		}
		cancel.CloseAll();
		if (deadline.hit.load()) { result.status = FetchStatus::Timeout; result.body.clear(); return result; }
		result.status = FetchStatus::Ok;
		return result;
	}

	// --------------------------------------------------------------------------------------------------- outcome
	CheckResult Evaluate(const FetchResult& fetched, const std::string& currentVersion)
	{
		CheckResult r;
		r.fetch = fetched.status;
		r.http = fetched.http;
		r.win32 = fetched.win32;
		r.notBefore = fetched.notBefore;
		if (fetched.status == FetchStatus::NotFound) { r.outcome = Outcome::NoRelease; return r; }
		if (fetched.status != FetchStatus::Ok) return r;
		r.parse = ParseRelease(fetched.body, r.release);
		if (r.parse == ParseResult::Draft || r.parse == ParseResult::Prerelease) { r.outcome = Outcome::NoRelease; return r; }
		if (r.parse != ParseResult::Ok) return r;
		Version current, latest;
		if (!ParseVersion(currentVersion, current) || !ParseVersion(r.release.tag, latest)) { r.parse = ParseResult::BadVersion; return r; }
		r.outcome = Compare(latest, current) > 0 ? Outcome::NewerAvailable : Outcome::UpToDate;
		return r;
	}
}
