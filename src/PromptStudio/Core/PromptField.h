/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// A field of a prompt: what the form shows, what it accepts, and how it is stored (JSON).

#include "PromptText.h"
#pragma warning(push)
#pragma warning(disable: 4244 4267 4702 4706 4996)
#include "../../../include/json/picojson.h"
#pragma warning(pop)
#include <map>

namespace Prompt
{
	using Json = picojson::value;
	using Values = std::map<std::string, Json>;   // field id -> value

	enum class FieldType { Text, Multiline, Number, Dropdown, MultiSelect, Checkbox, Radio, Slider, Date, File, Folder, Code, List, Table, Group };
	constexpr int FIELD_TYPES = static_cast<int>(FieldType::Group) + 1;
	const char* TypeName(FieldType t);            // "text", "multiline", ... as in the files
	std::string TypeLabel(FieldType t);           // for people, in the language of the application: "Text", "Multiline text", ...
	bool TypeFromName(const std::string& name, FieldType& t);

	struct Option { std::string value, label; };

	// the field is shown only when every condition is true
	struct Condition
	{
		std::string field;
		std::string op;       // equals, notEquals, contains, empty, notEmpty
		std::string value;
	};

	struct Field
	{
		std::string id, label, tooltip, placeholder;
		FieldType type = FieldType::Text;
		bool required = false;
		Json def;                             // default value (null: none)
		std::vector<Option> options;          // Dropdown, MultiSelect, Radio
		bool hasMin = false, hasMax = false;  // Number, Slider
		double min = 0, max = 100, step = 1;
		int minLength = 0, maxLength = 0;     // texts; 0: no limit
		std::string pattern, patternMessage;  // Text: the whole value must match (ECMAScript)
		int minItems = 0, maxItems = 0;       // List, Table, MultiSelect; 0: no limit
		std::vector<std::string> columns;     // Table
		std::string language;                 // Code: of the fenced block
		std::vector<Condition> visibleIf;
		std::vector<Field> fields;            // Group
		bool collapsed = false;               // Group: closed at first
		bool IsBlock() const { return type == FieldType::Multiline || type == FieldType::Code || type == FieldType::List || type == FieldType::Table; }
		bool HasOptions() const { return type == FieldType::Dropdown || type == FieldType::MultiSelect || type == FieldType::Radio; }
	};

	// all fields, also those inside groups, in order
	void Flatten(const std::vector<Field>& fields, std::vector<const Field*>& out);
	const Field* FindField(const std::vector<Field>& fields, const std::string& id);

	Json InitialValue(const Field& f);                    // the default, or the empty value of the type
	bool IsEmpty(const Field& f, const Json& v);
	bool Coerce(const Field& f, const Json& in, Json& out);   // a value of the right shape; false: it was not one
	std::string PlainText(const Json& v);                     // a text, number or yes/no value as text
	std::string ValueText(const Field& f, const Json& v);     // on one line where possible: lists "a, b", options by label
	std::vector<std::string> ListItems(const Json& v);        // not empty ones
	std::vector<std::vector<std::string>> TableRows(const Json& v, size_t columns);   // rows with at least one cell

	// why a value is not accepted; "" when it is (an empty value is accepted here: see Field::required)
	std::string CheckValue(const Field& f, const Json& v);

	// ---- JSON
	struct Problem { std::string where, what; };
	using Problems = std::vector<Problem>;
	Json ToJson(const Field& f);
	bool FieldFromJson(const Json& j, Field& f, const std::string& where, Problems& problems, int depth = 0);

	// reading with a type check; the default when the key is missing
	std::string GetText(const picojson::object& o, const char* key, const std::string& def = std::string());
	double GetNumber(const picojson::object& o, const char* key, double def);
	bool GetBool(const picojson::object& o, const char* key, bool def);
	const picojson::array* GetArray(const picojson::object& o, const char* key);
	bool ParseJson(const std::string& text, Json& out, std::string& error);   // the whole text, with a limited depth
	std::string PrettyJson(const Json& j);                                    // two spaces, UTF-8 as it is, stable order
	std::string JsonString(const std::string& s);                             // with quotes and escapes
}
