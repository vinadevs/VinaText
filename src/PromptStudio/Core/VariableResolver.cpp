/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "VariableResolver.h"
#include <algorithm>

namespace Prompt
{
	namespace
	{
		constexpr size_t MAX_DEPTH = 16, MAX_EXPANDED = 64u * 1024 * 1024;

		// the next "{{name}}" from at; false when there is none. escaped: it was "\{{"
		bool NextName(const std::string& s, size_t at, size_t& begin, size_t& end, std::string& name, bool& escaped)
		{
			for (size_t p = at; (p = s.find("{{", p)) != std::string::npos; p += 2)
			{
				if (p > 0 && p > at && s[p - 1] == '\\') { begin = p - 1; end = p + 2; name.clear(); escaped = true; return true; }
				const size_t q = s.find("}}", p + 2);
				if (q == std::string::npos) return false;
				const std::string n = Trim(s.substr(p + 2, (std::min)(q - p - 2, static_cast<size_t>(200))));
				if (!IsName(n)) continue;
				begin = p; end = q + 2; name = n; escaped = false;
				return true;
			}
			return false;
		}
	}

	VariableResolver::VariableResolver(const Document& d) : m_doc(d), m_visible(VisibleFields(d)) {}

	bool VariableResolver::IsBuiltIn(const std::string& name) { return name == "title" || name == "today"; }

	std::vector<std::string> VariableResolver::Names(const std::string& text)
	{
		std::vector<std::string> r;
		size_t at = 0, begin = 0, end = 0;
		std::string name;
		bool escaped = false;
		while (NextName(text, at, begin, end, name, escaped))
		{
			if (!escaped && std::find(r.begin(), r.end(), name) == r.end()) r.push_back(name);
			at = end;
		}
		return r;
	}

	bool VariableResolver::Value(const std::string& name, std::vector<std::string>& stack, std::string& value)
	{
		for (const Variable& v : m_doc.variables)
		{
			if (v.name != name) continue;
			if (Trim(v.value).empty()) { missing.insert(name); return false; }
			value = Expand(ToLf(v.value), stack);
			return true;
		}
		const Section* section = nullptr;
		if (const Field* f = m_doc.Find(name, &section))
		{
			if (f->type == FieldType::Group) { unknown.insert(name); return false; }
			if (!m_visible.count(name)) { value = "(not applicable)"; return true; }
			const Json v = section->Value(*f);
			if (IsEmpty(*f, v) && f->type != FieldType::Checkbox)
			{
				if (f->required) { missing.insert(name); return false; }
				value = "(not specified)";
				return true;
			}
			value = ValueText(*f, v);
			if (f->type != FieldType::Code) value = Expand(value, stack);
			return true;
		}
		if (name == "title") { value = m_doc.title; return true; }
		if (name == "today") { value = Today(); return true; }
		unknown.insert(name);
		return false;
	}

	std::string VariableResolver::Expand(const std::string& text, std::vector<std::string>& stack)
	{
		std::string r;
		size_t at = 0, begin = 0, end = 0;
		std::string name;
		bool escaped = false;
		while (NextName(text, at, begin, end, name, escaped))
		{
			r.append(text, at, begin - at);
			std::string value;
			if (escaped) r += "{{";
			else if (std::find(stack.begin(), stack.end(), name) != stack.end()) { circular.insert(name); r.append(text, begin, end - begin); }
			else if (stack.size() >= MAX_DEPTH || m_nExpanded > MAX_EXPANDED) { circular.insert(name); r.append(text, begin, end - begin); }
			else
			{
				stack.push_back(name);
				if (Value(name, stack, value)) { r += value; m_nExpanded += value.size(); }
				else r.append(text, begin, end - begin);
				stack.pop_back();
			}
			at = end;
		}
		return r.append(text, at, std::string::npos);
	}

	std::string VariableResolver::Resolve(const std::string& text)
	{
		std::vector<std::string> stack;
		return Expand(text, stack);
	}
}
