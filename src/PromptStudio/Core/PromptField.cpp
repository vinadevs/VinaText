/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "PromptField.h"
#include "../../Localization.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <regex>

namespace Prompt
{
	namespace
	{
		struct TypeInfo { const char* name; };
		const TypeInfo TYPES[FIELD_TYPES] = {
			{ "text" }, { "multiline" }, { "number" }, { "dropdown" }, { "multiselect" },
			{ "checkbox" }, { "radio" }, { "slider" }, { "date" }, { "file" }, { "folder" },
			{ "code" }, { "list" }, { "table" }, { "group" } };
		const char* const OPERATORS[] = { "equals", "notEquals", "contains", "empty", "notEmpty" };
		constexpr size_t MAX_FIELDS = 500, MAX_OPTIONS = 500, MAX_COLUMNS = 20, MAX_PATTERN = 500, MAX_PATTERN_TEXT = 2000;

		const Option* FindOption(const Field& f, const std::string& value)
		{
			for (const Option& o : f.options) if (o.value == value) return &o;
			return nullptr;
		}
	}

	const char* TypeName(FieldType t) { return TYPES[static_cast<int>(t)].name; }
	std::string TypeLabel(FieldType t)
	{
		switch (t)
		{
		case FieldType::Text: return Loc::U("prompt.type_text", L"Text");
		case FieldType::Multiline: return Loc::U("prompt.type_multiline_text", L"Multiline text");
		case FieldType::Number: return Loc::U("prompt.type_number", L"Number");
		case FieldType::Dropdown: return Loc::U("prompt.type_dropdown", L"Dropdown");
		case FieldType::MultiSelect: return Loc::U("prompt.type_multiple_selection", L"Multiple selection");
		case FieldType::Checkbox: return Loc::U("prompt.type_checkbox", L"Checkbox");
		case FieldType::Radio: return Loc::U("prompt.type_radio_button", L"Radio button");
		case FieldType::Slider: return Loc::U("prompt.type_slider", L"Slider");
		case FieldType::Date: return Loc::U("prompt.type_date", L"Date");
		case FieldType::File: return Loc::U("prompt.type_file_picker", L"File picker");
		case FieldType::Folder: return Loc::U("prompt.type_folder_picker", L"Folder picker");
		case FieldType::Code: return Loc::U("prompt.type_source_code", L"Source code");
		case FieldType::List: return Loc::U("prompt.type_editable_list", L"Editable list");
		case FieldType::Table: return Loc::U("prompt.type_editable_table", L"Editable table");
		default: return Loc::U("prompt.type_collapsible_section", L"Collapsible section");
		}
	}
	bool TypeFromName(const std::string& name, FieldType& t)
	{
		for (int i = 0; i < FIELD_TYPES; ++i) if (name == TYPES[i].name) { t = static_cast<FieldType>(i); return true; }
		return false;
	}

	void Flatten(const std::vector<Field>& fields, std::vector<const Field*>& out)
	{
		for (const Field& f : fields)
		{
			out.push_back(&f);
			Flatten(f.fields, out);
		}
	}

	const Field* FindField(const std::vector<Field>& fields, const std::string& id)
	{
		for (const Field& f : fields)
		{
			if (f.id == id) return &f;
			if (const Field* p = FindField(f.fields, id)) return p;
		}
		return nullptr;
	}

	std::string PlainText(const Json& v)
	{
		if (v.is<std::string>()) return v.get<std::string>();
		if (v.is<double>()) return Number(v.get<double>());
		if (v.is<bool>()) return v.get<bool>() ? "true" : "false";
		return std::string();
	}

	Json InitialValue(const Field& f)
	{
		Json v;
		if (!f.def.is<picojson::null>() && Coerce(f, f.def, v)) return v;
		switch (f.type)
		{
		case FieldType::Checkbox: return Json(false);
		case FieldType::Slider: return Json(f.min);
		case FieldType::MultiSelect: case FieldType::List: case FieldType::Table: return Json(picojson::array());
		default: return Json(std::string());   // a number without a default is empty, not 0
		}
	}

	std::vector<std::string> ListItems(const Json& v)
	{
		std::vector<std::string> r;
		if (v.is<picojson::array>())
			for (const Json& i : v.get<picojson::array>()) { const std::string s = Trim(PlainText(i)); if (!s.empty()) r.push_back(s); }
		return r;
	}

	std::vector<std::vector<std::string>> TableRows(const Json& v, size_t columns)
	{
		std::vector<std::vector<std::string>> r;
		if (!v.is<picojson::array>()) return r;
		for (const Json& row : v.get<picojson::array>())
		{
			if (!row.is<picojson::array>()) continue;
			std::vector<std::string> cells;
			bool any = false;
			for (const Json& c : row.get<picojson::array>()) { cells.push_back(Trim(PlainText(c))); any = any || !cells.back().empty(); }
			cells.resize(columns);
			if (any) r.push_back(cells);
		}
		return r;
	}

	bool IsEmpty(const Field& f, const Json& v)
	{
		switch (f.type)
		{
		case FieldType::Checkbox: return !v.is<bool>() || !v.get<bool>();
		case FieldType::MultiSelect: case FieldType::List: return ListItems(v).empty();
		case FieldType::Table: return TableRows(v, f.columns.size()).empty();
		case FieldType::Group: return false;
		default: return Trim(PlainText(v)).empty();
		}
	}

	bool Coerce(const Field& f, const Json& in, Json& out)
	{
		switch (f.type)
		{
		case FieldType::Checkbox:
			if (!in.is<bool>()) return false;
			out = in;
			return true;
		case FieldType::Number:
			if (in.is<double>()) out = in;
			else if (in.is<std::string>())
			{
				const std::string s = Trim(in.get<std::string>());
				char* end = nullptr;
				const double d = std::strtod(s.c_str(), &end);
				if (!s.empty() && end && !*end && std::isfinite(d)) out = Json(d);
				else out = Json(s);   // kept as it was typed: the check says what is wrong
			}
			else return false;
			return true;
		case FieldType::Slider:
			if (!in.is<double>()) return false;
			out = Json((std::max)(f.min, (std::min)(f.max, in.get<double>())));
			return true;
		case FieldType::MultiSelect: case FieldType::List:
		{
			if (!in.is<picojson::array>()) return false;
			picojson::array a;
			for (const Json& i : in.get<picojson::array>())
			{
				if (i.is<picojson::array>() || i.is<picojson::object>() || i.is<picojson::null>()) return false;
				a.push_back(Json(PlainText(i)));
			}
			out = Json(a);
			return true;
		}
		case FieldType::Table:
		{
			if (!in.is<picojson::array>()) return false;
			picojson::array rows;
			for (const Json& r : in.get<picojson::array>())
			{
				if (!r.is<picojson::array>()) return false;
				picojson::array cells;
				for (const Json& c : r.get<picojson::array>())
				{
					if (c.is<picojson::array>() || c.is<picojson::object>()) return false;
					cells.push_back(Json(PlainText(c)));
				}
				cells.resize(f.columns.size(), Json(std::string()));
				rows.push_back(Json(cells));
			}
			out = Json(rows);
			return true;
		}
		case FieldType::Group: return false;
		default:
			if (in.is<picojson::array>() || in.is<picojson::object>() || in.is<picojson::null>()) return false;
			out = Json(PlainText(in));
			return true;
		}
	}

	std::string ValueText(const Field& f, const Json& v)
	{
		switch (f.type)
		{
		case FieldType::Checkbox: return v.is<bool>() && v.get<bool>() ? "Yes" : "No";
		case FieldType::Dropdown: case FieldType::Radio:
		{
			const std::string s = PlainText(v);
			const Option* o = FindOption(f, s);
			return o ? o->label : s;
		}
		case FieldType::MultiSelect:
		{
			std::vector<std::string> labels;
			for (const std::string& s : ListItems(v)) { const Option* o = FindOption(f, s); labels.push_back(o ? o->label : s); }
			return Join(labels, ", ");
		}
		case FieldType::List: return Join(ListItems(v), ", ");
		case FieldType::Table:
		{
			std::vector<std::string> rows;
			for (const auto& r : TableRows(v, f.columns.size())) rows.push_back(Join(r, " | "));
			return Join(rows, "; ");
		}
		default: return ToLf(PlainText(v));
		}
	}

	std::string CheckValue(const Field& f, const Json& v)
	{
		if (f.type == FieldType::Group || IsEmpty(f, v)) return std::string();
		const std::string text = PlainText(v);
		switch (f.type)
		{
		case FieldType::Number: case FieldType::Slider:
			if (!v.is<double>()) return Loc::U("prompt.enter_a_number", L"Enter a number.");
			if (f.hasMin && v.get<double>() < f.min) return Loc::U("prompt.enter_or_more", L"Enter {1} or more.", Number(f.min));
			if (f.hasMax && v.get<double>() > f.max) return Loc::U("prompt.enter_or_less", L"Enter {1} or less.", Number(f.max));
			return std::string();
		case FieldType::Date: return IsDate(text) ? std::string() : Loc::U("prompt.enter_a_date_as_yyyy_mm_dd", L"Enter a date as YYYY-MM-DD.");
		case FieldType::Dropdown: case FieldType::Radio: return FindOption(f, text) ? std::string() : Loc::U("prompt.choose_one_of_the_values_in_the_list", L"Choose one of the values in the list.");
		case FieldType::MultiSelect:
			for (const std::string& s : ListItems(v)) if (!FindOption(f, s)) return Loc::U("prompt.is_not_one_of_the_choices", L"\"{1}\" is not one of the choices.", s);
			break;
		default: break;
		}
		if (f.type == FieldType::MultiSelect || f.type == FieldType::List || f.type == FieldType::Table)
		{
			const int n = static_cast<int>(f.type == FieldType::Table ? TableRows(v, f.columns.size()).size() : ListItems(v).size());
			if (f.minItems && n < f.minItems) return Loc::U("prompt.enter_at_least_items", L"Enter at least {1} {1|item|items}.", f.minItems);
			if (f.maxItems && n > f.maxItems) return Loc::U("prompt.enter_at_most_items", L"Enter at most {1} {1|item|items}.", f.maxItems);
			return std::string();
		}
		const int length = static_cast<int>(CountCharacters(text));
		if (f.minLength && length < f.minLength) return Loc::U("prompt.enter_at_least_characters", L"Enter at least {1} {1|character|characters}.", f.minLength);
		if (f.maxLength && length > f.maxLength) return Loc::U("prompt.enter_at_most_characters", L"Enter at most {1} {1|character|characters}.", f.maxLength);
		if (f.type == FieldType::Text && !f.pattern.empty())
		{
			// a template is untrusted: the expression is short, the text is short, and the library gives up on its own
			bool match = false;
			try { match = text.size() <= MAX_PATTERN_TEXT && std::regex_match(Widen(text), std::wregex(Widen(f.pattern), std::regex::ECMAScript)); }
			catch (const std::regex_error&) { return Loc::U("prompt.this_value_could_not_be_checked_the_rule_of", L"This value could not be checked: the rule of the template is too complex."); }
			if (!match) return f.patternMessage.empty() ? Loc::U("prompt.this_value_does_not_have_the_expected_form", L"This value does not have the expected form.") : f.patternMessage;
		}
		return std::string();
	}

	// ============================================================================================ JSON

	std::string GetText(const picojson::object& o, const char* key, const std::string& def)
	{
		auto i = o.find(key);
		return i != o.end() && i->second.is<std::string>() ? i->second.get<std::string>() : def;
	}
	double GetNumber(const picojson::object& o, const char* key, double def)
	{
		auto i = o.find(key);
		return i != o.end() && i->second.is<double>() ? i->second.get<double>() : def;
	}
	bool GetBool(const picojson::object& o, const char* key, bool def)
	{
		auto i = o.find(key);
		return i != o.end() && i->second.is<bool>() ? i->second.get<bool>() : def;
	}
	const picojson::array* GetArray(const picojson::object& o, const char* key)
	{
		auto i = o.find(key);
		return i != o.end() && i->second.is<picojson::array>() ? &i->second.get<picojson::array>() : nullptr;
	}

	bool ParseJson(const std::string& text, Json& out, std::string& error)
	{
		const std::ptrdiff_t bom = text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
		if (!IsValidUtf8(text)) { error = Loc::U("prompt.the_file_is_not_utf_8_text", L"The file is not UTF-8 text."); return false; }
		std::string e;
		auto end = picojson::parse(out, text.begin() + bom, text.end(), &e);
		if (!e.empty()) { error = Loc::U("prompt.the_file_is_not_valid_json", L"The file is not valid JSON ({1}).", Trim(e)); return false; }
		for (; end != text.end(); ++end)
			if (*end != ' ' && *end != '\t' && *end != '\r' && *end != '\n') { error = Loc::U("prompt.the_file_is_not_valid_json_there_is_text", L"The file is not valid JSON (there is text after the end)."); return false; }
		return true;
	}

	std::string JsonString(const std::string& s)
	{
		std::string r = "\"";
		for (unsigned char c : s)
		{
			switch (c)
			{
			case '"': r += "\\\""; break;
			case '\\': r += "\\\\"; break;
			case '\n': r += "\\n"; break;
			case '\r': r += "\\r"; break;
			case '\t': r += "\\t"; break;
			default:
				if (c < 32 || c == 127) { char b[8]; std::snprintf(b, sizeof(b), "\\u%04x", c); r += b; }
				else r += static_cast<char>(c);
			}
		}
		return r + "\"";
	}

	static void Pretty(const Json& j, size_t indent, std::string& out)
	{
		const std::string pad((indent + 1) * 2, ' '), end(indent * 2, ' ');
		if (j.is<picojson::array>())
		{
			const auto& a = j.get<picojson::array>();
			if (a.empty()) { out += "[]"; return; }
			const bool simple = a.size() <= 12 && std::all_of(a.begin(), a.end(), [](const Json& i)
				{ return !i.is<picojson::array>() && !i.is<picojson::object>() && (!i.is<std::string>() || i.get<std::string>().size() < 30); });
			out += simple ? "[" : "[\n";
			for (size_t i = 0; i < a.size(); ++i)
			{
				if (!simple) out += pad;
				Pretty(a[i], indent + 1, out);
				if (i + 1 < a.size()) out += simple ? ", " : ",";
				if (!simple) out += "\n";
			}
			out += simple ? "]" : end + "]";
		}
		else if (j.is<picojson::object>())
		{
			const auto& o = j.get<picojson::object>();
			if (o.empty()) { out += "{}"; return; }
			out += "{\n";
			size_t n = 0;
			for (const auto& p : o)
			{
				out += pad + JsonString(p.first) + ": ";
				Pretty(p.second, indent + 1, out);
				out += ++n < o.size() ? ",\n" : "\n";
			}
			out += end + "}";
		}
		else if (j.is<std::string>()) out += JsonString(j.get<std::string>());
		else if (j.is<double>()) out += Number(j.get<double>());
		else out += j.serialize();
	}
	std::string PrettyJson(const Json& j) { std::string s; Pretty(j, 0, s); return s + "\n"; }

	Json ToJson(const Field& f)
	{
		picojson::object o;
		auto text = [&o](const char* key, const std::string& s) { if (!s.empty()) o[key] = Json(s); };
		auto number = [&o](const char* key, int n) { if (n) o[key] = Json(static_cast<double>(n)); };
		o["id"] = Json(f.id);
		o["type"] = Json(std::string(TypeName(f.type)));
		text("label", f.label); text("tooltip", f.tooltip); text("placeholder", f.placeholder);
		text("pattern", f.pattern); text("patternMessage", f.patternMessage); text("language", f.language);
		if (f.required) o["required"] = Json(true);
		if (f.collapsed) o["collapsed"] = Json(true);
		if (!f.def.is<picojson::null>()) o["default"] = f.def;
		if (f.hasMin) o["min"] = Json(f.min);
		if (f.hasMax) o["max"] = Json(f.max);
		if (f.step != 1) o["step"] = Json(f.step);
		number("minLength", f.minLength); number("maxLength", f.maxLength); number("minItems", f.minItems); number("maxItems", f.maxItems);
		if (!f.options.empty())
		{
			picojson::array a;
			for (const Option& i : f.options)
			{
				if (i.label == i.value) { a.push_back(Json(i.value)); continue; }
				picojson::object p;
				p["value"] = Json(i.value);
				p["label"] = Json(i.label);
				a.push_back(Json(p));
			}
			o["options"] = Json(a);
		}
		if (!f.columns.empty()) { picojson::array a; for (const std::string& c : f.columns) a.push_back(Json(c)); o["columns"] = Json(a); }
		if (!f.visibleIf.empty())
		{
			picojson::array a;
			for (const Condition& c : f.visibleIf)
			{
				picojson::object p;
				p["field"] = Json(c.field);
				p["op"] = Json(c.op);
				if (!c.value.empty()) p["value"] = Json(c.value);
				a.push_back(Json(p));
			}
			o["visibleIf"] = Json(a);
		}
		if (f.type == FieldType::Group) { picojson::array a; for (const Field& i : f.fields) a.push_back(ToJson(i)); o["fields"] = Json(a); }
		return Json(o);
	}

	bool FieldFromJson(const Json& j, Field& f, const std::string& where, Problems& problems, int depth)
	{
		const size_t before = problems.size();
		auto bad = [&](const std::string& what) { problems.push_back({ where, what }); };
		if (!j.is<picojson::object>()) { bad(Loc::U("prompt.a_field_must_be_an_object", L"a field must be an object")); return false; }
		const picojson::object& o = j.get<picojson::object>();
		f = Field();
		f.id = GetText(o, "id");
		if (!IsName(f.id)) bad(Loc::U("prompt.id_is_missing_or_has_characters_other_than", L"\"id\" is missing or has characters other than letters, digits, _ - ."));
		const std::string type = GetText(o, "type");
		if (!TypeFromName(type, f.type)) { bad(type.empty() ? Loc::U("prompt.type_is_missing", L"\"type\" is missing") : Loc::U("prompt.unknown_field_type", L"unknown field type \"{1}\"", type)); return false; }
		f.label = GetText(o, "label", f.id);
		f.tooltip = GetText(o, "tooltip"); f.placeholder = GetText(o, "placeholder"); f.language = GetText(o, "language");
		f.pattern = GetText(o, "pattern"); f.patternMessage = GetText(o, "patternMessage");
		f.required = GetBool(o, "required", false);
		f.collapsed = GetBool(o, "collapsed", false);
		f.hasMin = o.count("min") && o.at("min").is<double>();
		f.hasMax = o.count("max") && o.at("max").is<double>();
		f.min = GetNumber(o, "min", 0); f.max = GetNumber(o, "max", 100); f.step = GetNumber(o, "step", 1);
		auto count = [&](const char* key) { return static_cast<int>((std::max)(0.0, (std::min)(1e9, GetNumber(o, key, 0)))); };
		f.minLength = count("minLength"); f.maxLength = count("maxLength"); f.minItems = count("minItems"); f.maxItems = count("maxItems");
		if (f.type == FieldType::Slider) f.hasMin = f.hasMax = true;
		if (f.hasMin && f.hasMax && f.min >= f.max) bad(Loc::U("prompt.min_must_be_less_than_max", L"\"min\" must be less than \"max\""));
		if (!(f.step > 0)) bad(Loc::U("prompt.step_must_be_more_than_0", L"\"step\" must be more than 0"));
		if (f.maxLength && f.minLength > f.maxLength) bad(Loc::U("prompt.minlength_is_more_than_maxlength", L"\"minLength\" is more than \"maxLength\""));
		if (f.maxItems && f.minItems > f.maxItems) bad(Loc::U("prompt.minitems_is_more_than_maxitems", L"\"minItems\" is more than \"maxItems\""));
		if (f.pattern.size() > MAX_PATTERN) bad(Loc::U("prompt.pattern_is_too_long", L"\"pattern\" is too long"));
		else if (!f.pattern.empty())
		{
			try { std::wregex r(Widen(f.pattern), std::regex::ECMAScript); }
			catch (const std::regex_error&) { bad(Loc::U("prompt.pattern_is_not_a_valid_regular_expression", L"\"pattern\" is not a valid regular expression")); }
		}
		if (const picojson::array* a = GetArray(o, "options"))
		{
			for (const Json& i : *a)
			{
				Option p;
				if (i.is<std::string>()) p.value = p.label = i.get<std::string>();
				else if (i.is<picojson::object>()) { p.value = GetText(i.get<picojson::object>(), "value"); p.label = GetText(i.get<picojson::object>(), "label", p.value); }
				if (p.value.empty()) { bad(Loc::U("prompt.an_option_has_no_value", L"an option has no value")); continue; }
				if (FindOption(f, p.value)) { bad(Loc::U("prompt.the_option_appears_twice", L"the option \"{1}\" appears twice", p.value)); continue; }
				f.options.push_back(p);
			}
		}
		if (f.HasOptions() && f.options.empty()) bad(Loc::U("prompt.options_is_missing", L"\"options\" is missing"));
		if (f.options.size() > MAX_OPTIONS) bad(Loc::U("prompt.too_many_options", L"too many options"));
		if (const picojson::array* a = GetArray(o, "columns"))
		{
			for (const Json& c : *a)
			{
				if (c.is<std::string>() && !Trim(c.get<std::string>()).empty()) f.columns.push_back(c.get<std::string>());
				else bad(Loc::U("prompt.a_column_has_no_name", L"a column has no name"));
			}
		}
		if (f.type == FieldType::Table && (f.columns.empty() || f.columns.size() > MAX_COLUMNS)) bad(Loc::U("prompt.a_table_needs_1_to_20_columns", L"a table needs 1 to 20 \"columns\""));
		auto conditions = o.find("visibleIf");
		if (conditions != o.end())
		{
			const picojson::array list = conditions->second.is<picojson::array>() ? conditions->second.get<picojson::array>() : picojson::array(1, conditions->second);
			for (const Json& i : list)
			{
				if (!i.is<picojson::object>()) { bad(Loc::U("prompt.visibleif_must_be_an_object_or_a_list_of", L"\"visibleIf\" must be an object or a list of objects")); continue; }
				const picojson::object& p = i.get<picojson::object>();
				Condition c;
				c.field = GetText(p, "field");
				c.op = GetText(p, "op", "equals");
				if (p.count("value")) c.value = PlainText(p.at("value"));
				if (c.field.empty()) bad(Loc::U("prompt.visibleif_has_no_field", L"\"visibleIf\" has no \"field\""));
				if (std::none_of(std::begin(OPERATORS), std::end(OPERATORS), [&](const char* s) { return c.op == s; })) bad(Loc::U("prompt.unknown_operator_in_visibleif", L"unknown operator \"{1}\" in \"visibleIf\"", c.op));
				f.visibleIf.push_back(c);
			}
		}
		if (f.type == FieldType::Group)
		{
			if (depth >= 3) { bad(Loc::U("prompt.sections_are_nested_too_deeply", L"sections are nested too deeply")); return false; }
			const picojson::array* a = GetArray(o, "fields");
			if (!a || a->size() > MAX_FIELDS) bad(Loc::U("prompt.a_section_needs_fields", L"a section needs \"fields\""));
			else for (size_t i = 0; i < a->size(); ++i)
			{
				Field child;
				if (FieldFromJson((*a)[i], child, where + ".fields[" + std::to_string(i) + "]", problems, depth + 1)) f.fields.push_back(child);
			}
		}
		auto d = o.find("default");
		if (d != o.end() && !d->second.is<picojson::null>())
		{
			Json v;
			if (f.type == FieldType::Group || !Coerce(f, d->second, v)) bad(Loc::U("prompt.default_does_not_have_the_right_type", L"\"default\" does not have the right type"));
			else
			{
				f.def = v;
				const std::string e = problems.size() == before ? CheckValue(f, v) : std::string();
				if (!e.empty()) bad(Loc::U("prompt.default_is_not_accepted_by_the_field", L"\"default\" is not accepted by the field: {1}", e));
			}
		}
		return problems.size() == before;
	}
}
