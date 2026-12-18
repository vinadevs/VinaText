/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "SensitiveData.h"
#include "../../Localization.h"
#include <algorithm>
#include <cstring>
#include <map>

// Plain scanning, one pass for each kind: regular expressions are slow and can exhaust the stack on long lines.
namespace Prompt
{
	namespace
	{
		bool Digit(char c) { return c >= '0' && c <= '9'; }
		bool Alnum(char c) { return Digit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
		bool TokenChar(char c) { return Alnum(c) || c == '_' || c == '-'; }

		struct Prefix { const char* text; size_t least; const char* kind; };
		const Prefix PREFIXES[] = {
			{ "AKIA", 16, "AWS access key" }, { "ASIA", 16, "AWS access key" }, { "ghp_", 30, "GitHub token" }, { "gho_", 30, "GitHub token" }, { "ghs_", 30, "GitHub token" },
			{ "ghu_", 30, "GitHub token" }, { "github_pat_", 30, "GitHub token" }, { "glpat-", 18, "GitLab token" }, { "xoxb-", 20, "Slack token" }, { "xoxp-", 20, "Slack token" },
			{ "sk-", 20, "API key" }, { "sk_live_", 16, "API key" }, { "rk_live_", 16, "API key" }, { "AIza", 30, "API key" }, { "npm_", 30, "API key" }, { "hf_", 30, "API key" } };

		void Prefixes(const std::string& s, std::vector<Finding>& out)
		{
			for (const Prefix& p : PREFIXES)
			{
				const size_t n = std::strlen(p.text);
				for (size_t i = 0; (i = s.find(p.text, i)) != std::string::npos;)
				{
					size_t e = i + n;
					while (e < s.size() && TokenChar(s[e])) ++e;
					if ((i == 0 || !TokenChar(s[i - 1])) && e - i - n >= p.least) out.push_back({ p.kind, i, e - i });
					i = e;
				}
			}
		}

		void PrivateKeys(const std::string& s, std::vector<Finding>& out)
		{
			for (size_t i = 0; (i = s.find("-----BEGIN ", i)) != std::string::npos;)
			{
				const size_t line = s.find('\n', i), key = s.find("PRIVATE KEY", i);
				if (key == std::string::npos || key > line) { i += 11; continue; }
				const size_t last = s.find("-----END ", key);
				size_t e = last == std::string::npos ? s.size() : s.find('\n', last);
				if (e == std::string::npos) e = s.size();
				while (e > i && (s[e - 1] == '\r' || s[e - 1] == '\n')) --e;
				out.push_back({ "private key", i, e - i });
				i = e;
			}
		}

		// header.payload.signature, each base64url; the header starts with {"
		void WebTokens(const std::string& s, std::vector<Finding>& out)
		{
			for (size_t i = 0; (i = s.find("eyJ", i)) != std::string::npos;)
			{
				size_t e = i, dots = 0, part = 0;
				bool ok = i == 0 || !TokenChar(s[i - 1]);
				for (; e < s.size() && (TokenChar(s[e]) || (s[e] == '.' && dots < 2)); ++e)
				{
					if (s[e] == '.') { ok = ok && part >= 8; ++dots; part = 0; }
					else ++part;
				}
				if (ok && dots == 2 && part >= 8) out.push_back({ "access token (JWT)", i, e - i });
				i = (std::max)(e, i + 3);
			}
		}

		// name = value, name: value, "name": "value", --name value is not looked for
		void Assignments(const std::string& s, const std::string& lower, std::vector<Finding>& out)
		{
			struct Name { const char* text; const char* kind; };
			static const Name names[] = { { "password", "password" }, { "passwd", "password" }, { "pwd", "password" }, { "passphrase", "password" }, { "secret", "secret" }, { "api_key", "API key" },
				{ "apikey", "API key" }, { "api-key", "API key" }, { "access_key", "API key" }, { "accountkey", "API key" }, { "auth_token", "token" }, { "access_token", "token" }, { "authorization", "token" } };
			for (const Name& n : names)
			{
				const size_t length = std::strlen(n.text);
				for (size_t i = 0; (i = lower.find(n.text, i)) != std::string::npos; i += length)
				{
					size_t p = i + length;
					while (p < s.size() && (TokenChar(s[p]))) ++p;   // secret_key, password2
					if (p < s.size() && (s[p] == '"' || s[p] == '\'')) ++p;
					while (p < s.size() && (s[p] == ' ' || s[p] == '\t')) ++p;
					if (p >= s.size() || (s[p] != '=' && s[p] != ':')) continue;
					++p;
					if (p < s.size() && (s[p] == '=' || s[p] == ':')) continue;   // a comparison, a scope
					while (p < s.size() && (s[p] == ' ' || s[p] == '\t')) ++p;
					if (p >= s.size()) continue;
					const char quote = s[p] == '"' || s[p] == '\'' ? s[p] : '\0';
					if (quote) ++p;
					if (lower.compare(p, 7, "bearer ") == 0) p += 7;
					size_t e = p;
					while (e < s.size() && s[e] != '\r' && s[e] != '\n' && (quote ? s[e] != quote : (s[e] != ' ' && s[e] != '\t' && s[e] != ';' && s[e] != ',' && s[e] != '&' && s[e] != '<'))) ++e;
					const std::string v = s.substr(p, e - p);
					// placeholders, variables and code are not secrets
					if (v.size() < 4 || v.size() > 4096 || v.find_first_of("(){}[]$%") != std::string::npos || v.find_first_not_of("*xX.") == std::string::npos) continue;
					if (!quote && (v == "null" || v == "true" || v == "false" || v == "none" || v == "None" || v == "string" || v == "nullptr")) continue;
					out.push_back({ n.kind, p, e - p });
				}
			}
		}

		// scheme://user:password@host
		void Addresses(const std::string& s, std::vector<Finding>& out)
		{
			for (size_t i = 0; (i = s.find("://", i)) != std::string::npos; i += 3)
			{
				size_t colon = 0;
				for (size_t e = i + 3; e < s.size() && e < i + 300 && s[e] > ' ' && s[e] != '/' && s[e] != '"' && s[e] != '\''; ++e)
				{
					if (s[e] == ':' && !colon) colon = e;
					if (s[e] == '@') { if (colon && e > colon + 1 && s[colon + 1] != '{' && s[colon + 1] != '$' && s[colon + 1] != '<') out.push_back({ "password", colon + 1, e - colon - 1 }); break; }
				}
			}
		}

		void Emails(const std::string& s, std::vector<Finding>& out)
		{
			for (size_t i = 0; (i = s.find('@', i)) != std::string::npos; ++i)
			{
				size_t a = i, b = i + 1, dot = 0;
				while (a > 0 && i - a < 64 && (Alnum(s[a - 1]) || std::strchr("._%+-", s[a - 1]))) --a;
				while (a < i && !Alnum(s[a])) ++a;
				while (b < s.size() && b - i < 255 && (Alnum(s[b]) || s[b] == '-' || s[b] == '.')) { if (s[b] == '.') dot = b; ++b; }
				while (b > i + 1 && !Alnum(s[b - 1])) --b;
				if (dot >= b) { dot = s.rfind('.', b - 1); if (dot != std::string::npos && dot <= i) dot = 0; }
				if (a == i || dot == 0 || dot == std::string::npos || dot <= i + 1 || b - dot < 3) continue;
				if (std::any_of(s.begin() + static_cast<std::ptrdiff_t>(dot) + 1, s.begin() + static_cast<std::ptrdiff_t>(b), Digit)) continue;
				out.push_back({ "e-mail address", a, b - a });
			}
		}

		// 13 to 19 digits, also in groups, that pass the checksum of card numbers
		void Cards(const std::string& s, std::vector<Finding>& out)
		{
			for (size_t i = 0; i < s.size();)
			{
				if (!Digit(s[i]) || (i > 0 && (Alnum(s[i - 1]) || s[i - 1] == '.' || s[i - 1] == '-'))) { ++i; continue; }
				std::string digits;
				size_t e = i, last = i;
				char separator = 0;
				for (; e < s.size() && digits.size() < 24; ++e)
				{
					if (Digit(s[e])) { digits += s[e]; last = e + 1; continue; }
					if ((s[e] != ' ' && s[e] != '-') || (separator && s[e] != separator) || e + 1 >= s.size() || !Digit(s[e + 1])) break;
					separator = s[e];
				}
				const bool whole = last >= s.size() || !(Alnum(s[last]) || s[last] == '.');
				if (whole && digits.size() >= 13 && digits.size() <= 19 && digits[0] >= '3' && digits[0] <= '6' && digits.find_first_not_of(digits[0]) != std::string::npos)
				{
					int sum = 0;
					for (size_t k = 0; k < digits.size(); ++k)
					{
						int d = digits[digits.size() - 1 - k] - '0';
						if (k % 2) { d *= 2; if (d > 9) d -= 9; }
						sum += d;
					}
					if (sum % 10 == 0) out.push_back({ "card number", i, last - i });
				}
				i = (std::max)(last, i + 1);
			}
		}
	}

	std::vector<Finding> FindSensitive(const std::string& text, size_t most)
	{
		std::vector<Finding> all;
		PrivateKeys(text, all);
		Prefixes(text, all);
		WebTokens(text, all);
		Assignments(text, Lower(text), all);
		Addresses(text, all);
		Emails(text, all);
		Cards(text, all);
		std::stable_sort(all.begin(), all.end(), [](const Finding& a, const Finding& b) { return a.offset != b.offset ? a.offset < b.offset : a.length > b.length; });
		std::vector<Finding> r;
		for (const Finding& f : all)
		{
			if (!r.empty() && f.offset < r.back().offset + r.back().length)
			{
				// overlapping: one finding that covers both
				const size_t end = (std::max)(r.back().offset + r.back().length, f.offset + f.length);
				r.back().length = end - r.back().offset;
				continue;
			}
			if (r.size() >= most) break;
			r.push_back(f);
		}
		return r;
	}

	std::string Redact(const std::string& text, const std::vector<Finding>& findings)
	{
		std::string r;
		size_t at = 0;
		for (const Finding& f : findings)
		{
			r.append(text, at, f.offset - at);
			r += std::string("[REDACTED: ") + f.kind + "]";
			// the lines after a key keep their numbers
			r.append(static_cast<size_t>(std::count(text.begin() + static_cast<std::ptrdiff_t>(f.offset), text.begin() + static_cast<std::ptrdiff_t>(f.offset + f.length), '\n')), '\n');
			at = f.offset + f.length;
		}
		return r.append(text, at, std::string::npos);
	}

	// the kinds are English in the prompt ([REDACTED: API key]): it is text for the model. People read them here.
	static std::string KindText(const std::string& kind, int n)
	{
		if (kind == "AWS access key") return Loc::U("prompt.found_aws_access_key", L"{1} {1|AWS access key|AWS access keys}", n);
		if (kind == "GitHub token") return Loc::U("prompt.found_github_token", L"{1} {1|GitHub token|GitHub tokens}", n);
		if (kind == "GitLab token") return Loc::U("prompt.found_gitlab_token", L"{1} {1|GitLab token|GitLab tokens}", n);
		if (kind == "Slack token") return Loc::U("prompt.found_slack_token", L"{1} {1|Slack token|Slack tokens}", n);
		if (kind == "API key") return Loc::U("prompt.found_api_key", L"{1} {1|API key|API keys}", n);
		if (kind == "private key") return Loc::U("prompt.found_private_key", L"{1} {1|private key|private keys}", n);
		if (kind == "access token (JWT)") return Loc::U("prompt.found_access_token_jwt", L"{1} {1|access token (JWT)|access tokens (JWT)}", n);
		if (kind == "card number") return Loc::U("prompt.found_card_number", L"{1} {1|card number|card numbers}", n);
		if (kind == "e-mail address") return Loc::U("prompt.found_e_mail_address", L"{1} {1|e-mail address|e-mail addresses}", n);
		if (kind == "password") return Loc::U("prompt.found_password", L"{1} {1|password|passwords}", n);
		if (kind == "secret") return Loc::U("prompt.found_secret", L"{1} {1|secret|secrets}", n);
		if (kind == "token") return Loc::U("prompt.found_token", L"{1} {1|token|tokens}", n);
		return std::to_string(n) + " " + kind;
	}

	std::string DescribeFindings(const std::vector<Finding>& findings)
	{
		std::vector<std::pair<std::string, int>> kinds;
		for (const Finding& f : findings)
		{
			auto i = std::find_if(kinds.begin(), kinds.end(), [&](const std::pair<std::string, int>& k) { return k.first == f.kind; });
			if (i == kinds.end()) kinds.push_back({ f.kind, 1 });
			else ++i->second;
		}
		std::vector<std::string> parts;
		for (const auto& k : kinds)
		{
			parts.push_back(KindText(k.first, k.second));
		}
		return Join(parts, ", ");
	}
}
