/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "PromptExporter.h"

// Written by hand, not through picojson: the order of the keys matters to the reader (title, sections, then context).
namespace Prompt
{
	namespace
	{
		std::string Strings(const std::vector<std::string>& v)
		{
			std::string o = "[";
			for (size_t i = 0; i < v.size(); ++i) o += (i ? ", " : "") + JsonString(v[i]);
			return o + "]";
		}
		std::string BlockJson(const Block& b)
		{
			const std::string label = b.label.empty() ? std::string() : "\"label\": " + JsonString(b.label) + ", ";
			switch (b.kind)
			{
			case Block::Kind::Text: return "{ \"type\": \"text\", \"text\": " + JsonString(b.text) + " }";
			case Block::Kind::Heading: return "{ \"type\": \"heading\", \"text\": " + JsonString(b.label) + " }";
			case Block::Kind::Value: return "{ \"type\": \"value\", " + label + "\"value\": " + JsonString(b.text) + " }";
			case Block::Kind::List: return "{ \"type\": \"list\", " + label + "\"items\": " + Strings(b.items) + " }";
			case Block::Kind::Code: return "{ \"type\": \"code\", " + label + (b.language.empty() ? "" : "\"language\": " + JsonString(b.language) + ", ") + "\"code\": " + JsonString(b.text) + " }";
			case Block::Kind::Table:
			{
				std::string o = "{ \"type\": \"table\", " + label + "\"columns\": " + Strings(b.items) + ", \"rows\": [";
				for (size_t i = 0; i < b.rows.size(); ++i) o += (i ? ", " : "") + Strings(b.rows[i]);
				return o + "] }";
			}
			}
			return "{}";
		}
	}

	std::string ExportJson(const Composed& c)
	{
		std::string o = "{\n  \"title\": " + JsonString(c.title) + ",\n  \"sections\": [";
		for (size_t i = 0; i < c.sections.size(); ++i)
		{
			const ComposedSection& s = c.sections[i];
			o += std::string(i ? "," : "") + "\n    {\n      \"id\": " + JsonString(s.id) + ",\n      \"title\": " + JsonString(s.title) + ",\n      \"content\": [";
			for (size_t k = 0; k < s.blocks.size(); ++k) o += std::string(k ? "," : "") + "\n        " + BlockJson(s.blocks[k]);
			o += "\n      ]\n    }";
		}
		o += c.sections.empty() ? "]" : "\n  ]";
		if (!c.context.empty())
		{
			o += ",\n  \"reference_context\": {\n";
			if (!c.notice.empty()) o += "    \"notice\": " + JsonString(c.notice) + ",\n";
			o += "    \"items\": [";
			for (size_t i = 0; i < c.context.size(); ++i)
			{
				const LoadedContext& x = c.context[i];
				o += std::string(i ? "," : "") + "\n      {\n        \"label\": " + JsonString(x.label);
				if (!x.source.empty()) o += ",\n        \"source\": " + JsonString(x.source);
				if (!x.lines.empty()) o += ",\n        \"lines\": " + JsonString(x.lines);
				if (!x.language.empty()) o += ",\n        \"language\": " + JsonString(x.language);
				o += x.error.empty() ? ",\n        \"content\": " + JsonString(x.text) : ",\n        \"error\": " + JsonString("This item could not be included: " + x.error);
				o += "\n      }";
			}
			o += "\n    ]\n  }";
		}
		return o + "\n}\n";
	}
}
