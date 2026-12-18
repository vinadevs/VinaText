/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "PromptSerializer.h"
#include "../../Localization.h"
#include <algorithm>

namespace Prompt
{
	static const char FORMAT[] = "vinatext-prompt";

	std::string DocumentToText(const Document& d)
	{
		picojson::object o, options;
		auto text = [](picojson::object& to, const char* key, const std::string& s) { if (!s.empty()) to[key] = Json(s); };
		o["format"] = Json(std::string(FORMAT));
		o["formatVersion"] = Json(static_cast<double>(DOCUMENT_FORMAT_VERSION));
		o["title"] = Json(d.title);
		text(o, "description", d.description);
		if (!d.templateId.empty())
		{
			picojson::object t;
			t["id"] = Json(d.templateId);
			t["name"] = Json(d.templateName);
			t["version"] = Json(d.templateVersion);
			o["template"] = Json(t);
		}
		picojson::array sections, variables, context;
		for (const Section& s : d.sections) sections.push_back(SectionToJson(s, true));
		for (const Variable& v : d.variables)
		{
			picojson::object p;
			p["name"] = Json(v.name);
			p["value"] = Json(v.value);
			text(p, "description", v.description);
			variables.push_back(Json(p));
		}
		for (const ContextItem& c : d.context)
		{
			picojson::object p;
			p["id"] = Json(c.id);
			p["kind"] = Json(std::string(c.kind == ContextItem::Kind::File ? "file" : "text"));
			text(p, "label", c.label); text(p, "path", c.path); text(p, "relativePath", c.relativePath); text(p, "text", c.text);
			text(p, "lines", c.lines); text(p, "language", c.language);
			if (!c.include) p["include"] = Json(false);
			context.push_back(Json(p));
		}
		o["sections"] = Json(sections);
		o["variables"] = Json(variables);
		o["context"] = Json(context);
		options["format"] = Json(std::string(FormatName(d.options.format)));
		options["selfContained"] = Json(d.options.selfContained);
		options["contextNotice"] = Json(d.options.contextNotice);
		options["redactSensitiveData"] = Json(d.options.redact);
		options["maxTokens"] = Json(static_cast<double>(d.options.maxTokens));
		options["maxKB"] = Json(static_cast<double>(d.options.maxKB));
		o["options"] = Json(options);
		return PrettyJson(Json(o));
	}

	bool DocumentFromText(const std::string& s, Document& d, std::string& error)
	{
		d = Document();
		Json j;
		if (s.size() > MAX_DOCUMENT_BYTES) { error = Loc::U("prompt.the_file_is_too_large_for_a_prompt", L"The file is too large for a prompt."); return false; }
		if (!ParseJson(s, j, error)) return false;
		if (!j.is<picojson::object>() || GetText(j.get<picojson::object>(), "format") != FORMAT) { error = Loc::U("prompt.this_is_not_a_vinatext_prompt", L"This is not a VinaText prompt."); return false; }
		const picojson::object& o = j.get<picojson::object>();
		const double version = GetNumber(o, "formatVersion", 0);
		if (version > DOCUMENT_FORMAT_VERSION) { error = Loc::U("prompt.this_prompt_was_saved_by_a_newer_version_of", L"This prompt was saved by a newer version of VinaText."); return false; }
		if (version < 1) { error = Loc::U("prompt.the_version_of_the_format_is_missing_2", L"The version of the format is missing."); return false; }
		d.title = GetText(o, "title");
		d.description = GetText(o, "description");
		auto t = o.find("template");
		if (t != o.end() && t->second.is<picojson::object>())
		{
			const picojson::object& p = t->second.get<picojson::object>();
			d.templateId = GetText(p, "id");
			d.templateName = GetText(p, "name");
			d.templateVersion = GetText(p, "version");
		}
		Problems problems;
		if (const picojson::array* a = GetArray(o, "sections"))
			for (size_t i = 0; i < a->size(); ++i)
			{
				Section section;
				SectionFromJson((*a)[i], section, "sections[" + std::to_string(i) + "]", problems, true);
				d.sections.push_back(section);
			}
		else problems.push_back({ "", Loc::U("prompt.sections_is_missing", L"\"sections\" is missing")});
		if (const picojson::array* a = GetArray(o, "variables"))
			for (const Json& i : *a)
			{
				if (!i.is<picojson::object>()) { problems.push_back({ "variables", Loc::U("prompt.a_variable_must_be_an_object", L"a variable must be an object")}); continue; }
				const picojson::object& p = i.get<picojson::object>();
				d.variables.push_back({ GetText(p, "name"), GetText(p, "value"), GetText(p, "description") });
			}
		if (const picojson::array* a = GetArray(o, "context"))
			for (const Json& i : *a)
			{
				if (!i.is<picojson::object>()) { problems.push_back({ "context", Loc::U("prompt.an_item_must_be_an_object", L"an item must be an object")}); continue; }
				const picojson::object& p = i.get<picojson::object>();
				ContextItem c;
				const std::string kind = GetText(p, "kind", "file");
				if (kind != "file" && kind != "text") { problems.push_back({ "context", Loc::U("prompt.unknown_kind", L"unknown kind \"{1}\"", kind)}); continue; }
				c.kind = kind == "file" ? ContextItem::Kind::File : ContextItem::Kind::Text;
				c.id = GetText(p, "id");
				c.label = GetText(p, "label"); c.path = GetText(p, "path"); c.relativePath = GetText(p, "relativePath"); c.text = ToLf(GetText(p, "text"));
				c.lines = GetText(p, "lines"); c.language = GetText(p, "language");
				c.include = GetBool(p, "include", true);
				if (c.id.empty() || d.ContextIndex(c.id) >= 0) { problems.push_back({ "context", Loc::U("prompt.an_item_has_no_id_of_its_own", L"an item has no id of its own")}); continue; }
				d.context.push_back(c);
			}
		auto p = o.find("options");
		if (p != o.end() && p->second.is<picojson::object>())
		{
			const picojson::object& q = p->second.get<picojson::object>();
			FormatFromName(GetText(q, "format"), d.options.format);
			d.options.selfContained = GetBool(q, "selfContained", true);
			d.options.contextNotice = GetBool(q, "contextNotice", true);
			d.options.redact = GetBool(q, "redactSensitiveData", false);
			d.options.maxTokens = static_cast<int>((std::max)(0.0, (std::min)(1e9, GetNumber(q, "maxTokens", 0))));
			d.options.maxKB = static_cast<int>((std::max)(0.0, (std::min)(1e7, GetNumber(q, "maxKB", 0))));
		}
		std::set<std::string> ids;
		for (const Section& i : d.sections) if (!ids.insert(i.id).second) problems.push_back({ i.id, Loc::U("prompt.two_sections_have_this_id", L"two sections have this id")});
		if (problems.empty()) return true;
		error = Loc::U("prompt.the_file_is_damaged", L"The file is damaged:\n{1}", ProblemsText(problems, 5));
		return false;
	}

	void UpdateRelativePaths(Document& d, const std::wstring& folder)
	{
		std::wstring base = folder;
		if (!base.empty() && base.back() != L'\\') base += L'\\';
		const std::wstring key = Fold(Narrow(base));
		for (ContextItem& c : d.context)
		{
			if (c.kind != ContextItem::Kind::File || base.empty()) continue;
			const std::wstring path = Widen(c.path);
			c.relativePath = path.size() > base.size() && Fold(Narrow(path.substr(0, base.size()))) == key ? Narrow(path.substr(base.size())) : std::string();
		}
	}
}
