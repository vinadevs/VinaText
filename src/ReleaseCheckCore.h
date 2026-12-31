/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// Release check, the part without MFC and without user interface (tests/releasecheck builds it alone):
//   versions     "v2.2", "2.10.1": numeric parts compared as numbers
//   metadata     the answer of GET /repos/vinadevs/VinaText/releases/latest, validated field by field
//   release URL  only https://github.com/vinadevs/VinaText/releases/tag/<tag> may be opened
//   schedule     when an automatic check is due (24 hours, clock changes, GitHub's rate limits)
//   request      one HTTPS GET with WinHTTP: bounded time and size, no redirects, cancellable from another thread
// Nothing is downloaded but this metadata, nothing is installed. See doc/dev/release_checker.md.

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>

namespace ReleaseCheck
{
	constexpr const char* kOwner = "vinadevs";
	constexpr const char* kRepository = "VinaText";
	constexpr const wchar_t* kApiUrl = L"https://api.github.com/repos/vinadevs/VinaText/releases/latest";

	// ------------------------------------------------------------------------------------------------- versions
	struct Version
	{
		unsigned parts[4] = { 0, 0, 0, 0 };
		int count = 0;   // 1 to 4 parts were given
	};
	// "2", "2.2", "v2.2.0", "V2.10.1.3": an optional v, then 1 to 4 numbers of at most 6 digits separated by dots;
	// anything else ("v.12", "2.2-beta", "2..2", " 2.2", "2.2.") is refused
	bool ParseVersion(const std::string& text, Version& version);
	int Compare(const Version& a, const Version& b);   // <0, 0, >0; missing parts are 0 (2.1 == 2.1.0)
	std::string ToString(const Version& version);       // the parts given, trailing zero parts beyond two removed

	// ------------------------------------------------------------------------------------------------- metadata
	struct ReleaseInfo
	{
		std::string tag;          // tag_name, as published ("v2.2")
		std::string version;      // normalized ("2.2")
		std::string name;         // name, plain text (control characters removed, at most 200 characters)
		std::string url;          // html_url, checked by IsOfficialReleaseUrl
		std::string publishedAt;  // published_at, "2026-12-26T01:01:00Z"
		int64_t published = 0;    // the same, seconds since 1970 (UTC)
	};
	enum class ParseResult { Ok, NotJson, MissingField, Draft, Prerelease, BadVersion, BadUrl, BadDate };
	ParseResult ParseRelease(const std::string& json, ReleaseInfo& info);
	const char* ToString(ParseResult result);

	// https, host github.com (no user, no port other than 443), path /vinadevs/VinaText/releases/tag/<tag>, no query,
	// no fragment, no escapes, no dot segments; the tag of the path must be the tag of the release
	bool IsOfficialReleaseUrl(const std::string& url, const std::string& tag);
	bool ParseIsoTime(const std::string& text, int64_t& seconds);   // "YYYY-MM-DDThh:mm:ssZ" only

	// ------------------------------------------------------------------------------------------------- schedule
	constexpr int64_t kInterval = 24 * 3600;   // automatic checks
	struct ScheduleState
	{
		int64_t lastAttempt = 0;   // 0: never
		int64_t lastSuccess = 0;
		int64_t notBefore = 0;     // GitHub asked to wait until then (rate limit)
	};
	// an automatic check is due when the last attempt is 24 hours old; a last attempt in the future (the clock was set
	// back) counts as none, a wait asked by GitHub is kept unless it is more than a day away (a clock change again)
	bool AutomaticCheckDue(int64_t now, const ScheduleState& state);
	int64_t SecondsUntilDue(int64_t now, const ScheduleState& state);   // 0 when due

	// ------------------------------------------------------------------------------------------------- request
	struct Limits
	{
		int resolveMs = 5000, connectMs = 5000, sendMs = 5000, receiveMs = 5000;
		int deadlineMs = 10000;            // the whole request, whatever the separate timeouts
		size_t maxBytes = 1024 * 1024;     // counted while reading, not taken from Content-Length
	};

	// a request that another thread can cancel: Cancel closes the WinHTTP handles, which ends a blocked call at once
	class Cancellation
	{
	public:
		void Cancel();
		bool Cancelled() const { return m_cancelled.load(); }
		// the request keeps its WinHTTP handles here, so that both threads close each one once; false: cancelled
		bool Keep(int slot, void* handle);   // 0 connection, 1 request (the session is shared, see SharedSession)
		void CloseAll();
	private:
		std::atomic<bool> m_cancelled{ false };
		std::mutex m_mutex;
		void* m_handles[2] = { nullptr, nullptr };
	};

	// One WinHTTP session for the whole process, opened by the first request: WinHTTP keeps a handle for every session
	// that ever sent a request, even after it is closed (measured: +1 handle per session), so a session per check
	// would grow without limit. A session is a handle, not a connection: keep-alive is off, no connection stays open
	// between checks. CloseSharedSession at exit, when no request runs any more.
	void CloseSharedSession();

	enum class FetchStatus { Ok, Offline, Timeout, Cancelled, Certificate, Redirect, RateLimited, NotFound, HttpError, TooLarge, BadEndpoint, Failed };
	struct FetchResult
	{
		FetchStatus status = FetchStatus::Failed;
		unsigned long win32 = 0;     // the WinHTTP error, when there is one
		int http = 0;                // the status code, when an answer came
		std::string body;            // the answer (Ok only)
		int64_t notBefore = 0;       // RateLimited: GitHub's Retry-After or X-RateLimit-Reset, seconds since 1970
	};
	const char* ToString(FetchStatus status);

	// the endpoint: kApiUrl, or for tests an http(s) URL on 127.0.0.1 or localhost (anything else is BadEndpoint)
	bool IsAllowedEndpoint(const std::wstring& url, bool allowLoopback);
	FetchResult Fetch(const std::wstring& url, const std::wstring& userAgent, Cancellation& cancel, const Limits& limits, bool allowLoopback, int64_t now);

	// the wait GitHub asks for after a 403 or 429: Retry-After (seconds), else X-RateLimit-Reset when no request is
	// left; at least 60 seconds, at most a day
	int64_t RateLimitWait(int64_t now, const std::string& retryAfter, const std::string& remaining, const std::string& reset);

	// ------------------------------------------------------------------------------------------------- outcome
	enum class Outcome { NewerAvailable, UpToDate, NoRelease, Failed };
	struct CheckResult
	{
		Outcome outcome = Outcome::Failed;
		FetchStatus fetch = FetchStatus::Failed;
		ParseResult parse = ParseResult::Ok;
		ReleaseInfo release;
		int http = 0;
		unsigned long win32 = 0;
		int64_t notBefore = 0;
	};
	// the release of the answer against the version of the program; never "newer" for an older or equal release
	CheckResult Evaluate(const FetchResult& fetched, const std::string& currentVersion);
}
