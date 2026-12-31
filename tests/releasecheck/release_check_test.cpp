// Unit tests of the release check core (src/ReleaseCheckCore.cpp), built and run by tests/releasecheck/run.py.
// argv[1]: the port of the mock GitHub server of run.py on 127.0.0.1 (the request tests); no live GitHub.
#include <windows.h>
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>
#include "ReleaseCheckCore.h"

using namespace ReleaseCheck;

static int g_failed = 0, g_passed = 0;
static void Check(bool ok, const char* name, const std::string& detail = std::string())
{
	if (ok) ++g_passed; else ++g_failed;
	std::printf("%s %s%s%s\n", ok ? "ok  " : "FAIL", name, detail.empty() ? "" : "  ", detail.c_str());
}

static std::string Release(const std::string& tag, const std::string& extra = std::string(), bool draft = false, bool pre = false,
	const std::string& url = std::string(), const std::string& date = "2026-12-26T01:01:00Z")
{
	return "{\"tag_name\":\"" + tag + "\",\"name\":\"VinaText " + tag + "\",\"html_url\":\"" +
		(url.empty() ? "https://github.com/vinadevs/VinaText/releases/tag/" + tag : url) + "\",\"published_at\":\"" + date +
		"\",\"draft\":" + (draft ? "true" : "false") + ",\"prerelease\":" + (pre ? "true" : "false") + extra + "}";
}

static void Versions()
{
	Version a, b;
	struct { const char* text; bool ok; const char* norm; } cases[] = {
		{ "v2.2", true, "2.2" }, { "2.2", true, "2.2" }, { "V2.2.0", true, "2.2" }, { "2.2.0.0", true, "2.2" }, { "v2", true, "2" },
		{ "2.10.1", true, "2.10.1" }, { "v1.16", true, "1.16" }, { "999999.1", true, "999999.1" },
		{ "v.12", false, "" }, { "", false, "" }, { "v", false, "" }, { "2.2-beta", false, "" }, { "2..2", false, "" }, { "2.2.", false, "" },
		{ ".2", false, "" }, { " 2.2", false, "" }, { "2.2 ", false, "" }, { "1.2.3.4.5", false, "" }, { "1000000.0", false, "" },
		{ "4294967296.1", false, "" }, { "99999999999999999999", false, "" }, { "-1.0", false, "" }, { "2,2", false, "" }, { "vv2", false, "" },
		{ "\xEF\xBC\x92.2", false, "" },   // a full-width digit
	};
	for (const auto& c : cases)
	{
		const bool ok = ParseVersion(c.text, a);
		Check(ok == c.ok && (!ok || ToString(a) == c.norm), (std::string("version \"") + c.text + "\" " + (c.ok ? "-> " + std::string(c.norm) : "refused")).c_str(), ok ? ToString(a) : "refused");
	}
	struct { const char* x; const char* y; int sign; } order[] = {
		{ "2.2.0", "2.1.0", 1 }, { "2.10.0", "2.9.0", 1 }, { "2.1.0", "2.1", 0 }, { "2.0.0", "2.1.0", -1 }, { "v2.2", "2.2", 0 },
		{ "1.16", "1.9", 1 }, { "2.2", "1.16", 1 }, { "3", "2.99.99", 1 }, { "2.2.0.1", "2.2", 1 }, { "999999", "999998.999999", 1 },
	};
	for (const auto& o : order)
	{
		ParseVersion(o.x, a); ParseVersion(o.y, b);
		const int c = Compare(a, b);
		Check((c > 0) - (c < 0) == o.sign, (std::string("compare ") + o.x + (o.sign > 0 ? " > " : o.sign < 0 ? " < " : " == ") + o.y).c_str());
		const int r = Compare(b, a);
		Check((r > 0) - (r < 0) == -o.sign, (std::string("compare reversed ") + o.y + " / " + o.x).c_str());
	}
}

static void Metadata()
{
	ReleaseInfo info;
	Check(ParseRelease(Release("v2.3"), info) == ParseResult::Ok && info.version == "2.3" && info.tag == "v2.3" && info.name == "VinaText v2.3"
		&& info.published == 1798246860, "metadata: a valid release", info.version + " " + std::to_string(info.published));
	Check(ParseRelease("{\"tag_name\":\"v2.3\",\"html_url\":\"https://github.com/vinadevs/VinaText/releases/tag/v2.3\",\"draft\":false,\"prerelease\":false,"
		"\"published_at\":\"2026-12-26T01:01:00Z\",\"name\":null,\"assets\":[{\"browser_download_url\":\"https://x/y.exe\"}],\"body\":\"<script>alert(1)</script>\"}", info) == ParseResult::Ok
		&& info.name == "v2.3", "metadata: no name (the tag is shown), assets and body ignored");
	Check(ParseRelease(Release("v2.3", "", true), info) == ParseResult::Draft, "metadata: a draft is refused");
	Check(ParseRelease(Release("v2.3", "", false, true), info) == ParseResult::Prerelease, "metadata: a prerelease is refused");
	Check(ParseRelease("{\"html_url\":\"https://github.com/vinadevs/VinaText/releases/tag/v2.3\",\"draft\":false,\"prerelease\":false}", info) == ParseResult::MissingField, "metadata: no tag_name");
	Check(ParseRelease("{\"tag_name\":\"v2.3\",\"draft\":false,\"prerelease\":false}", info) == ParseResult::MissingField, "metadata: no html_url");
	Check(ParseRelease("{\"tag_name\":\"v2.3\",\"html_url\":\"https://github.com/vinadevs/VinaText/releases/tag/v2.3\",\"prerelease\":false}", info) == ParseResult::MissingField, "metadata: no draft flag");
	Check(ParseRelease("{\"tag_name\":2.3,\"html_url\":\"https://github.com/vinadevs/VinaText/releases/tag/v2.3\",\"draft\":false,\"prerelease\":false}", info) == ParseResult::MissingField, "metadata: tag_name not a string");
	Check(ParseRelease("{\"tag_name\":\"v2.3\",\"html_url\":\"https://github.com/vinadevs/VinaText/releases/tag/v2.3\",\"draft\":\"false\",\"prerelease\":false}", info) == ParseResult::MissingField, "metadata: draft not a boolean");
	for (const char* bad : { "", "{", "[]", "null", "\"v2.3\"", "{\"tag_name\":\"v2.3\"", "{nope}", "<html>rate limited</html>" })
		Check(ParseRelease(bad, info) == ParseResult::NotJson, (std::string("metadata: not JSON: ") + bad).c_str());
	Check(ParseRelease(std::string(200000, '[') + std::string(200000, ']'), info) == ParseResult::NotJson, "metadata: nesting 200000 deep is refused (no stack overflow)");
	Check(ParseRelease("{\"a\":" + std::string(65, '[') + std::string(65, ']') + "}", info) == ParseResult::NotJson, "metadata: nesting 66 deep is refused");
	Check(ParseRelease("{\"x\":\"[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[\"," + Release("v2.3").substr(1), info) == ParseResult::Ok, "metadata: brackets inside strings are text");
	Check(ParseRelease(Release("v.12"), info) == ParseResult::BadVersion, "metadata: the tag v.12 is not a version");
	Check(ParseRelease(Release("nightly"), info) == ParseResult::BadVersion, "metadata: the tag nightly is not a version");
	Check(ParseRelease(Release("v2.3", "", false, false, "https://evil.example/vinadevs/VinaText/releases/tag/v2.3"), info) == ParseResult::BadUrl, "metadata: another host is refused");
	Check(ParseRelease(Release("v2.3", "", false, false, "https://github.com/someone/VinaText/releases/tag/v2.3"), info) == ParseResult::BadUrl, "metadata: another repository is refused");
	Check(ParseRelease(Release("v2.3", "", false, false, "https://github.com/vinadevs/VinaText/releases/tag/v2.4"), info) == ParseResult::BadUrl, "metadata: a page of another tag is refused");
	Check(ParseRelease(Release("v2.3", "", false, false, "https://github.com/vinadevs/VinaText/releases/tag/v2.3", "2026-02-30T00:00:00Z"), info) == ParseResult::BadDate, "metadata: 30 February is refused");
	for (const char* d : { "", "2026-12-26", "2026-12-26T01:01:00", "2026-12-26T01:01:00+07:00", "2026-13-01T00:00:00Z", "1999-12-31T00:00:00Z", "2026-12-26T25:00:00Z", "2025-02-29T00:00:00Z" })
		Check(ParseRelease(Release("v2.3", "", false, false, "", d), info) == ParseResult::BadDate, (std::string("metadata: date refused: ") + d).c_str());
	Check(ParseRelease(Release("v2.3", "", false, false, "", "2028-02-29T23:59:59Z"), info) == ParseResult::Ok, "metadata: 29 February of a leap year");
	// the name is shown as plain text: control characters and direction overrides removed, length bounded
	const std::string nasty = "{\"tag_name\":\"v2.3\",\"html_url\":\"https://github.com/vinadevs/VinaText/releases/tag/v2.3\",\"draft\":false,\"prerelease\":false,"
		"\"published_at\":\"2026-12-26T01:01:00Z\",\"name\":\"<b>New</b>\\u0007\\r\\n\\u202Eexe.txt\\u2066 " + std::string(400, 'x') + "\"}";
	Check(ParseRelease(nasty, info) == ParseResult::Ok && info.name.find('\a') == std::string::npos && info.name.find('\n') == std::string::npos
		&& info.name.find("\xE2\x80\xAE") == std::string::npos && info.name.find("\xE2\x81\xA6") == std::string::npos && info.name.size() <= 200
		&& info.name.compare(0, 10, "<b>New</b>") == 0, "metadata: the name is plain text, bounded", std::to_string(info.name.size()));
}

static void Urls()
{
	const char* good[] = { "https://github.com/vinadevs/VinaText/releases/tag/v2.3", "HTTPS://GitHub.com/vinadevs/vinatext/releases/tag/v2.3", "https://github.com:443/vinadevs/VinaText/releases/tag/v2.3" };
	for (const char* u : good) Check(IsOfficialReleaseUrl(u, "v2.3"), (std::string("url allowed: ") + u).c_str());
	const char* bad[] = {
		"http://github.com/vinadevs/VinaText/releases/tag/v2.3", "javascript:alert(1)", "file:///C:/Windows/System32/calc.exe",
		"https://github.com.evil.example/vinadevs/VinaText/releases/tag/v2.3", "https://evil.example/github.com/vinadevs/VinaText/releases/tag/v2.3",
		"https://github.com@evil.example/vinadevs/VinaText/releases/tag/v2.3", "https://user@github.com/vinadevs/VinaText/releases/tag/v2.3",
		"https://github.com:8443/vinadevs/VinaText/releases/tag/v2.3", "https://gist.github.com/vinadevs/VinaText/releases/tag/v2.3",
		"https://github.com/vinadevs/VinaText/releases/tag/v2.3?x=1", "https://github.com/vinadevs/VinaText/releases/tag/v2.3#x",
		"https://github.com/vinadevs/VinaText/releases/tag/v2.3/", "https://github.com/vinadevs/VinaText/releases/download/v2.3/VinaText-Setup-x64-2.3.exe",
		"https://github.com/vinadevs/VinaText/releases/tag/../../../evil/x", "https://github.com/vinadevs/VinaText/releases/tag/%2e%2e",
		"https://github.com/vinadevs/VinaText/releases/tag/v2.3\\..\\x", "https://github.com/vinadevs/VinaText/releases/tag/v2.3 ",
		"https://github.com/vinadevs/VinaText/releases/tag/v2.4", "https://github.com/vinadevs/VinaTextX/releases/tag/v2.3",
		"https://github.com//vinadevs/VinaText/releases/tag/v2.3", "https://github.com", "https://", "", "https://github.com/vinadevs/VinaText/releases/tag/v2.3\"&calc",
	};
	for (const char* u : bad) Check(!IsOfficialReleaseUrl(u, "v2.3"), (std::string("url refused: ") + u).c_str());
	Check(!IsOfficialReleaseUrl("https://github.com/vinadevs/VinaText/releases/tag/..", ".."), "url refused: the tag ..");
	Check(!IsOfficialReleaseUrl("https://github.com/vinadevs/VinaText/releases/tag/a&b", "a&b"), "url refused: a tag with &");
	Check(!IsOfficialReleaseUrl("https://github.com/vinadevs/VinaText/releases/tag/" + std::string(300, 'v'), std::string(300, 'v')), "url refused: too long");
}

static void Schedule()
{
	const int64_t now = 1800000000;
	ScheduleState s;
	Check(AutomaticCheckDue(now, s), "schedule: never checked: due");
	s.lastAttempt = now - 3600;
	Check(!AutomaticCheckDue(now, s) && SecondsUntilDue(now, s) == kInterval - 3600, "schedule: an attempt an hour ago: not due, due in 23 hours", std::to_string(SecondsUntilDue(now, s)));
	s.lastAttempt = now - kInterval;
	Check(AutomaticCheckDue(now, s), "schedule: 24 hours after the last attempt: due");
	s.lastAttempt = now - 60; s.lastSuccess = now - 10 * kInterval;
	Check(!AutomaticCheckDue(now, s), "schedule: a failed attempt a minute ago counts (no request at each restart)");
	s = ScheduleState(); s.lastAttempt = now + 3 * kInterval;
	Check(AutomaticCheckDue(now, s), "schedule: last attempt in the future (clock set back): due");
	s = ScheduleState(); s.lastAttempt = now - 2 * kInterval; s.notBefore = now + 600;
	Check(!AutomaticCheckDue(now, s) && SecondsUntilDue(now, s) == 600, "schedule: GitHub asked to wait 10 minutes: not due", std::to_string(SecondsUntilDue(now, s)));
	s.notBefore = now + 5 * kInterval;
	Check(AutomaticCheckDue(now, s), "schedule: a wait of 5 days (clock change) is ignored");
	Check(RateLimitWait(now, "120", "", "") == now + 120, "rate limit: Retry-After 120");
	Check(RateLimitWait(now, "", "0", std::to_string(now + 900)) == now + 900, "rate limit: X-RateLimit-Reset when none is left");
	Check(RateLimitWait(now, "5", "", "") == now + 60, "rate limit: at least a minute");
	Check(RateLimitWait(now, "99999999", "", "") == now + kInterval, "rate limit: at most a day");
	Check(RateLimitWait(now, "abc", "", "") == now + 60, "rate limit: a Retry-After that is not a number");
	Check(RateLimitWait(now, "", "0", "999999999999999999999") == now + 60, "rate limit: a reset time that is too long");
}

static void Outcomes()
{
	FetchResult f;
	f.status = FetchStatus::Ok;
	f.body = Release("v2.3");
	Check(Evaluate(f, "2.2").outcome == Outcome::NewerAvailable, "outcome: 2.3 published, 2.2 installed: newer");
	f.body = Release("v2.2");
	Check(Evaluate(f, "2.2").outcome == Outcome::UpToDate, "outcome: the same version: up to date");
	f.body = Release("v2.2.0");
	Check(Evaluate(f, "2.2").outcome == Outcome::UpToDate, "outcome: v2.2.0 and 2.2: up to date");
	f.body = Release("v2.1");
	Check(Evaluate(f, "2.2").outcome == Outcome::UpToDate, "outcome: an older release: never newer");
	f.body = Release("v2.10");
	Check(Evaluate(f, "2.9").outcome == Outcome::NewerAvailable, "outcome: 2.10 is newer than 2.9");
	f.body = Release("v2.3", "", false, true);
	Check(Evaluate(f, "2.2").outcome == Outcome::NoRelease, "outcome: a prerelease is not offered");
	f.body = Release("v2.3");
	Check(Evaluate(f, "nonsense").outcome == Outcome::Failed, "outcome: the program's version unreadable: failed, not newer");
	f.body = "{";
	Check(Evaluate(f, "2.2").outcome == Outcome::Failed, "outcome: invalid JSON: failed");
	f = FetchResult(); f.status = FetchStatus::NotFound;
	Check(Evaluate(f, "2.2").outcome == Outcome::NoRelease, "outcome: 404 (no release published): no release");
	f.status = FetchStatus::Offline;
	Check(Evaluate(f, "2.2").outcome == Outcome::Failed, "outcome: offline: failed");
}

static void Requests(const std::wstring& base)
{
	const std::wstring ua = L"VinaText/2.2 (release check)";
	auto get = [&](const wchar_t* path, Limits limits = Limits()) -> FetchResult
	{
		Cancellation c;
		return Fetch(base + path, ua, c, limits, true, 1800000000);
	};
	auto ms = [](std::chrono::steady_clock::time_point t) { return static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t).count()); };
	Check(!IsAllowedEndpoint(base + L"/latest", false), "endpoint: the test server is refused without the test switch");
	Check(!IsAllowedEndpoint(L"https://evil.example/repos/vinadevs/VinaText/releases/latest", true), "endpoint: another host is refused even with the test switch");
	Check(IsAllowedEndpoint(kApiUrl, false), "endpoint: the GitHub API is allowed");
	{
		Cancellation c;
		Check(Fetch(L"https://api.github.com.evil.example/x", ua, c, Limits(), false, 0).status == FetchStatus::BadEndpoint, "request: no request to another endpoint");
	}
	FetchResult r = get(L"/latest-newer");
	Check(r.status == FetchStatus::Ok && r.http == 200 && Evaluate(r, "2.2").outcome == Outcome::NewerAvailable, "request: 200 with a newer release", ToString(r.status));
	r = get(L"/latest-same");
	Check(r.status == FetchStatus::Ok && Evaluate(r, "2.2").outcome == Outcome::UpToDate, "request: the same release");
	r = get(L"/notfound");
	Check(r.status == FetchStatus::NotFound && r.http == 404, "request: 404", ToString(r.status));
	r = get(L"/redirect");
	Check(r.status == FetchStatus::Redirect && r.http == 302, "request: a redirect is not followed", ToString(r.status) + std::string(" ") + std::to_string(r.http));
	r = get(L"/rate429");
	Check(r.status == FetchStatus::RateLimited && r.notBefore == 1800000000 + 120, "request: 429 with Retry-After", std::to_string(r.notBefore - 1800000000));
	r = get(L"/rate403");
	Check(r.status == FetchStatus::RateLimited && r.notBefore == 1800000000 + 300, "request: 403 with no request left", std::to_string(r.notBefore - 1800000000));
	r = get(L"/forbidden");
	Check(r.status == FetchStatus::HttpError && r.http == 403, "request: 403 without rate limit headers", ToString(r.status));
	r = get(L"/unavailable");
	Check(r.status == FetchStatus::HttpError && r.http == 503, "request: 503", ToString(r.status));
	r = get(L"/huge-declared");
	Check(r.status == FetchStatus::TooLarge && r.body.empty(), "request: Content-Length over 1 MB", ToString(r.status));
	r = get(L"/huge-undeclared");
	Check(r.status == FetchStatus::TooLarge && r.body.empty(), "request: 2 MB without Content-Length, counted while read", ToString(r.status));
	r = get(L"/understated");
	Check(r.status != FetchStatus::Ok || r.body.size() <= Limits().maxBytes, "request: a Content-Length smaller than the answer: never more than 1 MB kept", ToString(r.status));
	r = get(L"/deep");
	Check(r.status == FetchStatus::Ok && Evaluate(r, "2.2").outcome == Outcome::Failed, "request: 900 KB of nested brackets: refused, no crash", ToString(r.status));
	r = get(L"/badurl");
	Check(r.status == FetchStatus::Ok && Evaluate(r, "2.2").parse == ParseResult::BadUrl && Evaluate(r, "2.2").outcome == Outcome::Failed, "request: a release page of another site is refused");
	r = get(L"/truncated");
	Check(r.status != FetchStatus::Ok || Evaluate(r, "2.2").outcome == Outcome::Failed, "request: an answer cut in the middle", ToString(r.status));

	Limits quick;
	quick.receiveMs = 1500; quick.deadlineMs = 3000;
	auto t = std::chrono::steady_clock::now();
	r = get(L"/hang", quick);
	long long took = ms(t);
	Check(r.status == FetchStatus::Timeout && took < 3500, "request: a server that never answers: ended by the 3 s deadline (WinHTTP's own timeouts are coarse)", ToString(r.status) + std::string(" ") + std::to_string(took) + " ms");
	quick.receiveMs = 5000; quick.deadlineMs = 2000;
	t = std::chrono::steady_clock::now();
	r = get(L"/drip", quick);   // one byte a second: each read is quick, the whole is not
	took = ms(t);
	Check(r.status == FetchStatus::Timeout && took >= 1800 && took < 3000, "request: the deadline ends a slow answer", ToString(r.status) + std::string(" ") + std::to_string(took) + " ms");
	{
		Cancellation c;
		Limits slow;
		std::thread canceller([&] { std::this_thread::sleep_for(std::chrono::milliseconds(400)); c.Cancel(); });
		t = std::chrono::steady_clock::now();
		r = Fetch(base + L"/hang", ua, c, slow, true, 0);
		took = ms(t);
		canceller.join();
		Check(r.status == FetchStatus::Cancelled && took < 1500, "request: cancelled from another thread while waiting", ToString(r.status) + std::string(" ") + std::to_string(took) + " ms");
	}
	{
		Cancellation c;
		c.Cancel();
		r = Fetch(base + L"/latest-newer", ua, c, Limits(), true, 0);
		Check(r.status == FetchStatus::Cancelled, "request: cancelled before it starts: no request", ToString(r.status));
	}
	{
		// a port where nothing listens
		Cancellation c;
		r = Fetch(L"http://127.0.0.1:9/latest", ua, c, Limits(), true, 0);
		Check(r.status == FetchStatus::Offline, "request: connection refused: offline", ToString(r.status) + std::string(" ") + std::to_string(r.win32));
	}
	// many requests: no handle growth
	DWORD handlesBefore = 0, handlesAfter = 0;
	::GetProcessHandleCount(::GetCurrentProcess(), &handlesBefore);
	int ok = 0;
	for (int i = 0; i < 200; ++i) { r = get(i % 2 ? L"/latest-newer" : L"/notfound"); ok += r.status == FetchStatus::Ok || r.status == FetchStatus::NotFound; }
	::GetProcessHandleCount(::GetCurrentProcess(), &handlesAfter);
	Check(ok == 200 && handlesAfter <= handlesBefore + 8, "request: 200 requests, handles do not grow", std::to_string(handlesBefore) + " -> " + std::to_string(handlesAfter));
	for (int i = 0; i < 50; ++i)
	{
		Cancellation c;
		std::thread th([&] { std::this_thread::sleep_for(std::chrono::milliseconds(i % 7 * 20)); c.Cancel(); });
		r = Fetch(base + L"/hang", ua, c, Limits(), true, 0);
		th.join();
		if (r.status != FetchStatus::Cancelled) { Check(false, "request: repeated cancellation", ToString(r.status)); break; }
	}
	::GetProcessHandleCount(::GetCurrentProcess(), &handlesAfter);
	Check(handlesAfter <= handlesBefore + 8, "request: 50 cancellations, handles do not grow", std::to_string(handlesBefore) + " -> " + std::to_string(handlesAfter));
}

int wmain(int argc, wchar_t** argv)
{
	Versions();
	Metadata();
	Urls();
	Schedule();
	Outcomes();
	if (argc > 1) Requests(std::wstring(L"http://127.0.0.1:") + argv[1]);
	std::printf("%d passed, %d failed\n", g_passed, g_failed);
	return g_failed ? 1 : 0;
}
