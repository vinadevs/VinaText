/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "PromptTemplate.h"
#include "../../Localization.h"
#include "VariableResolver.h"
#include <algorithm>
#include <functional>

namespace Prompt
{
	namespace
	{
		const char FORMAT[] = "vinatext-prompt-template";
		constexpr size_t MAX_SECTIONS = 100, MAX_SECTION_FIELDS = 500;
	}

	Json SectionToJson(const Section& s, bool withState)
	{
		picojson::object o;
		o["id"] = Json(s.id);
		o["title"] = Json(s.title);
		if (!s.description.empty()) o["description"] = Json(s.description);
		if (!s.body.empty()) o["body"] = Json(s.body);
		if (s.required) o["required"] = Json(true);
		if (!s.enabled) o["enabled"] = Json(false);
		if (!s.fields.empty()) { picojson::array a; for (const Field& f : s.fields) a.push_back(ToJson(f)); o["fields"] = Json(a); }
		if (withState)
		{
			if (s.custom) o["custom"] = Json(true);
			if (!s.values.empty()) { picojson::object v; for (const auto& i : s.values) v[i.first] = i.second; o["values"] = Json(v); }
		}
		return Json(o);
	}

	bool SectionFromJson(const Json& j, Section& s, const std::string& where, Problems& problems, bool withState)
	{
		const size_t before = problems.size();
		if (!j.is<picojson::object>()) { problems.push_back({ where, Loc::U("prompt.a_section_must_be_an_object", L"a section must be an object")}); return false; }
		const picojson::object& o = j.get<picojson::object>();
		s = Section();
		s.id = GetText(o, "id");
		s.title = GetText(o, "title");
		s.description = GetText(o, "description");
		s.body = ToLf(GetText(o, "body"));
		s.required = GetBool(o, "required", false);
		s.enabled = GetBool(o, "enabled", true);
		if (!IsName(s.id)) problems.push_back({ where, Loc::U("prompt.id_is_missing_or_has_characters_other_than", L"\"id\" is missing or has characters other than letters, digits, _ - .")});
		if (Trim(s.title).empty()) problems.push_back({ where, Loc::U("prompt.title_is_missing", L"\"title\" is missing")});
		if (o.count("fields") && !GetArray(o, "fields")) problems.push_back({ where, Loc::U("prompt.fields_must_be_a_list", L"\"fields\" must be a list")});
		if (const picojson::array* a = GetArray(o, "fields"))
		{
			if (a->size() > MAX_SECTION_FIELDS) problems.push_back({ where, Loc::U("prompt.too_many_fields", L"too many fields")});
			else for (size_t i = 0; i < a->size(); ++i)
			{
				Field f;
				if (FieldFromJson((*a)[i], f, where + ".fields[" + std::to_string(i) + "]", problems)) s.fields.push_back(f);
			}
		}
		if (withState)
		{
			s.custom = GetBool(o, "custom", false);
			auto v = o.find("values");
			if (v != o.end() && v->second.is<picojson::object>())
			{
				for (const auto& i : v->second.get<picojson::object>())
				{
					const Field* f = FindField(s.fields, i.first);
					Json value;
					if (f && Coerce(*f, i.second, value)) s.values[i.first] = value;
					else problems.push_back({ where + ".values." + i.first, f ? Loc::U("prompt.the_value_does_not_have_the_right_type", L"the value does not have the right type") : Loc::U("prompt.there_is_no_field_with_this_name", L"there is no field with this name") });
				}
			}
		}
		return problems.size() == before;
	}

	void CheckSections(const std::vector<Section>& sections, const std::vector<Variable>& variables, Problems& problems, Problems* warnings)
	{
		std::set<std::string> ids, names;
		std::map<std::string, std::vector<std::string>> depends;
		for (const Variable& v : variables)
		{
			if (!IsName(v.name)) problems.push_back({ "variables", Loc::U("prompt.is_not_a_valid_name_letters_digits", L"\"{1}\" is not a valid name (letters, digits, _ - .)", v.name)});
			else if (!names.insert(v.name).second) problems.push_back({ "variables", Loc::U("prompt.the_name_is_used_twice", L"the name \"{1}\" is used twice", v.name)});
		}
		for (const Section& s : sections)
		{
			if (!ids.insert(s.id).second) problems.push_back({ s.id, Loc::U("prompt.two_sections_have_the_id", L"two sections have the id \"{1}\"", s.id)});
			std::vector<const Field*> all;
			Flatten(s.fields, all);
			for (const Field* f : all)
			{
				if (!names.insert(f->id).second) problems.push_back({ s.id + "." + f->id, Loc::U("prompt.the_name_is_used_twice", L"the name \"{1}\" is used twice", f->id)});
				for (const Condition& c : f->visibleIf) depends[f->id].push_back(c.field);
			}
		}
		for (const auto& d : depends)
			for (const std::string& on : d.second)
				if (!names.count(on)) problems.push_back({ d.first, Loc::U("prompt.visibleif_names_the_unknown_field", L"\"visibleIf\" names the unknown field \"{1}\"", on)});
		std::map<std::string, int> state;
		std::function<bool(const std::string&)> circle = [&](const std::string& n)
		{
			int& st = state[n];
			if (st == 1) return true;
			if (st == 2) return false;
			st = 1;
			auto d = depends.find(n);
			if (d != depends.end()) for (const std::string& on : d->second) if (circle(on)) return true;
			state[n] = 2;
			return false;
		};
		for (const auto& d : depends) if (circle(d.first)) { problems.push_back({ d.first, Loc::U("prompt.the_conditions_of_the_fields_depend_on_each", L"the conditions of the fields depend on each other in a circle")}); break; }
		if (warnings)
			for (const Section& s : sections)
				for (const std::string& n : VariableResolver::Names(s.body))
					if (!names.count(n) && !VariableResolver::IsBuiltIn(n)) warnings->push_back({ s.id, Loc::U("prompt.the_text_uses_the_unknown_name", L"the text uses the unknown name {1}", "{{" + n + "}}")});
	}

	void CheckTemplate(const Template& t, Problems& problems, Problems* warnings)
	{
		if (t.id.empty() || t.id.size() > 160 || t.id.find_first_of("\\:*?\"<>|") != std::string::npos || t.id.find("..") != std::string::npos) problems.push_back({ "id", Loc::U("prompt.the_id_is_missing_or_has_characters_that_are", L"the id is missing or has characters that are not allowed")});
		if (Trim(t.name).empty()) problems.push_back({ "name", Loc::U("prompt.the_name_is_missing", L"the name is missing")});
		if (Trim(t.category).empty()) problems.push_back({ "category", Loc::U("prompt.the_category_is_missing", L"the category is missing")});
		if (t.sections.empty() || t.sections.size() > MAX_SECTIONS) problems.push_back({ "sections", Loc::U("prompt.a_template_needs_1_to_100_sections", L"a template needs 1 to 100 sections")});
		CheckSections(t.sections, t.variables, problems, warnings);
	}

	std::string TemplateToText(const Template& t)
	{
		picojson::object o;
		o["format"] = Json(std::string(FORMAT));
		o["formatVersion"] = Json(static_cast<double>(TEMPLATE_FORMAT_VERSION));
		o["id"] = Json(t.id);
		o["version"] = Json(t.version);
		o["name"] = Json(t.name);
		o["category"] = Json(t.category);
		if (!t.description.empty()) o["description"] = Json(t.description);
		if (!t.author.empty()) o["author"] = Json(t.author);
		if (t.format != Format::Markdown) o["outputFormat"] = Json(std::string(FormatName(t.format)));
		picojson::array tags, variables, sections;
		for (const std::string& s : t.tags) tags.push_back(Json(s));
		for (const Variable& v : t.variables)
		{
			picojson::object p;
			p["name"] = Json(v.name);
			p["value"] = Json(v.value);
			if (!v.description.empty()) p["description"] = Json(v.description);
			variables.push_back(Json(p));
		}
		for (const Section& s : t.sections) sections.push_back(SectionToJson(s, false));
		o["tags"] = Json(tags);
		if (!variables.empty()) o["variables"] = Json(variables);
		o["sections"] = Json(sections);
		return PrettyJson(Json(o));
	}

	bool TemplateFromText(const std::string& text, Template& t, Problems& problems, Problems* warnings)
	{
		const size_t before = problems.size();
		t = Template();
		Json j;
		std::string error;
		if (text.size() > MAX_TEMPLATE_BYTES) { problems.push_back({ "", Loc::U("prompt.the_file_is_too_large_for_a_template", L"The file is too large for a template.")}); return false; }
		if (!ParseJson(text, j, error)) { problems.push_back({ "", error }); return false; }
		if (!j.is<picojson::object>() || GetText(j.get<picojson::object>(), "format") != FORMAT) { problems.push_back({ "", Loc::U("prompt.this_is_not_a_vinatext_prompt_template", L"This is not a VinaText prompt template.")}); return false; }
		const picojson::object& o = j.get<picojson::object>();
		const double version = GetNumber(o, "formatVersion", 0);
		if (version > TEMPLATE_FORMAT_VERSION) { problems.push_back({ "formatVersion", Loc::U("prompt.this_template_was_made_by_a_newer_version_of", L"This template was made by a newer version of VinaText.")}); return false; }
		if (version < 1) { problems.push_back({ "formatVersion", Loc::U("prompt.the_version_of_the_format_is_missing", L"the version of the format is missing")}); return false; }
		t.id = GetText(o, "id");
		t.version = GetText(o, "version", "1.0");
		t.name = GetText(o, "name");
		t.category = GetText(o, "category");
		t.description = GetText(o, "description");
		t.author = GetText(o, "author");
		if (o.count("outputFormat") && !FormatFromName(GetText(o, "outputFormat"), t.format)) problems.push_back({ "outputFormat", Loc::U("prompt.use_markdown_json_or_text", L"use markdown, json or text")});
		if (const picojson::array* a = GetArray(o, "tags")) for (const Json& i : *a) if (i.is<std::string>() && !Trim(i.get<std::string>()).empty()) t.tags.push_back(Trim(i.get<std::string>()));
		if (const picojson::array* a = GetArray(o, "variables"))
			for (const Json& i : *a)
			{
				if (!i.is<picojson::object>()) { problems.push_back({ "variables", Loc::U("prompt.a_variable_must_be_an_object", L"a variable must be an object")}); continue; }
				const picojson::object& p = i.get<picojson::object>();
				t.variables.push_back({ GetText(p, "name"), GetText(p, "value"), GetText(p, "description") });
			}
		const picojson::array* sections = GetArray(o, "sections");
		if (!sections) problems.push_back({ "sections", Loc::U("prompt.sections_is_missing", L"\"sections\" is missing")});
		else for (size_t i = 0; i < sections->size() && i <= MAX_SECTIONS; ++i)
		{
			Section s;
			SectionFromJson((*sections)[i], s, "sections[" + std::to_string(i) + "]", problems, false);
			t.sections.push_back(s);
		}
		if (problems.size() == before) CheckTemplate(t, problems, warnings);
		return problems.size() == before;
	}

	std::string ProblemsText(const Problems& problems, size_t most)
	{
		std::string r;
		for (size_t i = 0; i < problems.size() && i < most; ++i)
		{
			if (i) r += "\n";
			r += (problems[i].where.empty() ? "" : problems[i].where + ": ") + problems[i].what;
		}
		if (problems.size() > most) r += "\n" + Loc::U("prompt.and_more", L"... and {1} more", problems.size() - most);
		return r;
	}

	Document NewDocument(const Template& t)
	{
		Document d;
		d.title = t.name;
		d.templateId = t.id;
		d.templateName = t.name;
		d.templateVersion = t.version;
		d.variables = t.variables;
		d.sections = t.sections;
		d.options.format = t.format;
		for (Section& s : d.sections) s.values.clear();
		return d;
	}

	Document BlankDocument()
	{
		Document d;
		d.title = "New prompt";
		for (const char* title : { "Role", "Task", "Constraints", "Output format" }) d.AddSection(d.sections.size(), title);
		return d;
	}

	Template TemplateFromDocument(const Document& d)
	{
		Template t;
		t.id = "custom/" + MakeName(d.title);
		t.name = d.title;
		t.category = "Custom";
		t.description = d.description;
		t.variables = d.variables;
		t.sections = d.sections;
		t.format = d.options.format;
		for (Section& s : t.sections)
		{
			std::vector<std::vector<Field>*> open{ &s.fields };
			while (!open.empty())
			{
				std::vector<Field>* list = open.back();
				open.pop_back();
				for (Field& f : *list)
				{
					auto v = s.values.find(f.id);
					// a value the field does not accept cannot be its default
					// (and a path of this computer does not belong into a template)
					if (f.type == FieldType::File || f.type == FieldType::Folder) f.def = Json();
					else if (v != s.values.end()) f.def = IsEmpty(f, v->second) || !CheckValue(f, v->second).empty() ? Json() : v->second;
					open.push_back(&f.fields);
				}
			}
			s.values.clear();
			s.custom = false;
		}
		return t;
	}
}
