/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "PromptValidator.h"
#include "../../Localization.h"
#include "PromptTemplate.h"
#include "VariableResolver.h"
#include <algorithm>

namespace Prompt
{
	namespace
	{
		std::string Thousands(size_t n)
		{
			std::string s = std::to_string(n);
			for (size_t i = s.size(); i > 3; i -= 3) s.insert(i - 3, ",");
			return s;
		}
	}

	size_t CountIssues(const std::vector<Issue>& issues, Severity s)
	{
		return static_cast<size_t>(std::count_if(issues.begin(), issues.end(), [s](const Issue& i) { return i.severity == s; }));
	}

	std::vector<Issue> Validate(const Document& d, const Composed& c, const std::string& output)
	{
		std::vector<Issue> r;
		auto add = [&r](Severity s, Check k, const std::string& section, const std::string& field, const std::string& context, const std::string& message) { r.push_back({ s, k, section, field, context, message }); };

		Problems problems;
		CheckSections(d.sections, d.variables, problems, nullptr);
		for (const Problem& p : problems) add(Severity::Error, Check::InvalidTemplate, "", "", "", Loc::U("prompt.the_definition_of_this_prompt_has_a_mistake", L"The definition of this prompt has a mistake: {1}.", p.what));

		const std::set<std::string> visible = VisibleFields(d);
		std::map<std::wstring, std::string> titles;
		for (const Section& s : d.sections)
		{
			if (!s.enabled)
			{
				if (s.required) add(Severity::Warning, Check::EmptySection, s.id, "", "", Loc::U("prompt.the_required_section_is_turned_off", L"The required section \"{1}\" is turned off.", s.title));
				continue;
			}
			const std::wstring key = Fold(Trim(s.title));
			if (!titles.insert({ key, s.id }).second) add(Severity::Warning, Check::DuplicateSection, s.id, "", "", Loc::U("prompt.two_sections_have_the_title", L"Two sections have the title \"{1}\".", s.title));
			std::vector<const Field*> all;
			Flatten(s.fields, all);
			for (const Field* f : all)
			{
				if (!visible.count(f->id) || f->type == FieldType::Group) continue;
				const Json v = s.Value(*f);
				if (IsEmpty(*f, v))
				{
					if (f->required) add(Severity::Error, Check::RequiredField, s.id, f->id, "", Loc::U("prompt.is_required", L"\"{1}\" is required.", f->label));
					continue;
				}
				const std::string e = CheckValue(*f, v);
				if (!e.empty()) add(Severity::Error, Check::InvalidValue, s.id, f->id, "", "\"" + f->label + "\": " + e /* the text of CheckValue */);
				if (f->type == FieldType::Folder) add(Severity::Information, Check::PathOnly, s.id, f->id, "", Loc::U("prompt.gives_the_model_only_the_name_of_a_folder", L"\"{1}\" gives the model only the name of a folder. Add the files it needs as context.", f->label));
				if (f->type == FieldType::File && !d.options.selfContained) add(Severity::Warning, Check::PathOnly, s.id, f->id, "", Loc::U("prompt.gives_the_model_only_the_name_of_a_file", L"\"{1}\" gives the model only the name of a file. Turn on \"Self-contained\" to include its content.", f->label));
				if (f->type != FieldType::File && f->type != FieldType::Folder)
				{
					const std::vector<Finding> found = FindSensitive(ValueText(*f, v), 100);
					if (!found.empty()) add(Severity::Warning, Check::Sensitive, s.id, f->id, "", Loc::U("prompt.may_contain_sensitive_data", L"\"{1}\" may contain sensitive data ({2}).", f->label, DescribeFindings(found)));
				}
			}
			if (std::find(c.emptySections.begin(), c.emptySections.end(), s.id) != c.emptySections.end())
				add(s.required ? Severity::Error : Severity::Information, Check::EmptySection, s.id, "", "", s.required ? Loc::U("prompt.the_required_section_is_empty", L"The required section \"{1}\" is empty.", s.title) : Loc::U("prompt.the_section_is_empty_and_is_left_out", L"The section \"{1}\" is empty and is left out.", s.title));
			for (const std::string& n : VariableResolver::Names(s.title + "\n" + s.body))
				if (c.unknown.count(n)) add(Severity::Error, Check::UnresolvedVariable, s.id, "", "", Loc::U("prompt.is_not_a_variable_or_a_field_of_this", L"{1} is not a variable or a field of this prompt.", "{{" + n + "}}"));
			const std::vector<Finding> found = FindSensitive(s.body, 100);
			if (!found.empty()) add(Severity::Warning, Check::Sensitive, s.id, "", "", Loc::U("prompt.the_text_of_may_contain_sensitive_data", L"The text of \"{1}\" may contain sensitive data ({2}).", s.title, DescribeFindings(found)));
		}
		auto reported = [&r](const std::string& n) { return std::any_of(r.begin(), r.end(), [&](const Issue& i) { return i.check == Check::UnresolvedVariable && i.message.find("{{" + n + "}}") != std::string::npos; }); };
		for (const std::string& n : c.unknown) if (!reported(n)) add(Severity::Warning, Check::UnresolvedVariable, "", "", "", Loc::U("prompt.in_a_value_is_not_a_variable_or_a", L"{1} in a value is not a variable or a field of this prompt. It stays in the text.", "{{" + n + "}}"));
		for (const std::string& n : c.circular) add(Severity::Error, Check::UnresolvedVariable, "", "", "", Loc::U("prompt.uses_itself", L"{1} uses itself.", "{{" + n + "}}"));
		for (const Variable& v : d.variables)
		{
			if (c.missing.count(v.name)) add(Severity::Error, Check::UnresolvedVariable, "", "", "", Loc::U("prompt.the_variable_has_no_value", L"The variable {1} has no value.", "{{" + v.name + "}}"));
			const std::vector<Finding> found = FindSensitive(v.value, 100);
			if (!found.empty()) add(Severity::Warning, Check::Sensitive, "", "", "", Loc::U("prompt.the_variable_may_contain_sensitive_data", L"The variable {1} may contain sensitive data ({2}).", "{{" + v.name + "}}", DescribeFindings(found)));
		}

		std::map<uint64_t, std::string> seen;
		for (const LoadedContext& x : c.context)
		{
			const Section* owner = nullptr;
			if (!x.fieldId.empty()) d.Find(x.fieldId, &owner);
			const std::string section = owner ? owner->id : "", item = x.fieldId.empty() ? x.id : "";
			if (!x.error.empty()) { add(Severity::Error, Check::MissingContext, section, x.fieldId, item, Loc::U("prompt.the_context_is_not_in_the_output", L"The context \"{1}\" is not in the output: {2}", x.label, x.error)); continue; }
			if (x.partial) add(Severity::Warning, Check::PartialContext, section, x.fieldId, item, Loc::U("prompt.has_only_lines", L"\"{1}\" has only {2} {2|line|lines}: some of the lines {3} do not exist.", x.label, Loc::Arg(static_cast<long long>(x.totalLines), Loc::Wide(Thousands(x.totalLines))), x.lines));
			if (Trim(x.text).empty()) add(Severity::Warning, Check::MissingContext, section, x.fieldId, item, Loc::U("prompt.the_context_is_empty", L"The context \"{1}\" is empty.", x.label));
			else
			{
				auto i = seen.insert({ x.hash, x.label });
				if (!i.second) add(Severity::Warning, Check::DuplicateContext, section, x.fieldId, item, Loc::U("prompt.has_the_same_content_as", L"\"{1}\" has the same content as \"{2}\".", x.label, i.first->second));
			}
			if (!x.findings.empty())
			{
				if (x.redacted) add(Severity::Information, Check::Sensitive, section, x.fieldId, item, Loc::U("prompt.sensitive_data_in_was_replaced_check_that", L"Sensitive data in \"{1}\" was replaced ({2}). Check that nothing else is confidential.", x.label, DescribeFindings(x.findings)));
				else add(Severity::Warning, Check::Sensitive, section, x.fieldId, item, Loc::U("prompt.may_contain_sensitive_data", L"\"{1}\" may contain sensitive data ({2}).", x.label, DescribeFindings(x.findings)));
			}
		}

		const size_t tokens = EstimateTokens(output);
		if (d.options.maxTokens > 0 && tokens > static_cast<size_t>(d.options.maxTokens))
			add(Severity::Warning, Check::TooLarge, "", "", "", Loc::U("prompt.the_prompt_has_about_tokens", L"The prompt has about {1} {1|token|tokens} (an estimate). The limit is {2}. Nothing was cut.", Loc::Arg(static_cast<long long>(tokens), Loc::Wide(Thousands(tokens))), Thousands(static_cast<size_t>(d.options.maxTokens))));
		if (d.options.maxKB > 0 && output.size() > static_cast<size_t>(d.options.maxKB) * 1024)
			add(Severity::Warning, Check::TooLarge, "", "", "", Loc::U("prompt.the_prompt_is_kb_the_limit_is_kb_nothing", L"The prompt is {1} KB. The limit is {2} KB. Nothing was cut.", Thousands((output.size() + 1023) / 1024), Thousands(static_cast<size_t>(d.options.maxKB))));
		std::stable_sort(r.begin(), r.end(), [](const Issue& a, const Issue& b) { return a.severity < b.severity; });
		return r;
	}
}
