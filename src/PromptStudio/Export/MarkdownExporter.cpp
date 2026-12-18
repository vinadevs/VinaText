/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "PromptExporter.h"
#include <algorithm>

namespace Prompt
{
	namespace
	{
		// a fence longer than any run of backticks in the text: the content cannot end its own block
		std::string Fenced(const std::string& text, const std::string& language)
		{
			size_t longest = 0, run = 0;
			for (char c : text) { run = c == '`' ? run + 1 : 0; longest = (std::max)(longest, run); }
			const std::string fence((std::max)(static_cast<size_t>(3), longest + 1), '`');
			return fence + language + "\n" + text + (text.empty() || text.back() != '\n' ? "\n" : "") + fence + "\n";
		}
		std::string OneLine(std::string s) { ReplaceAll(s, "\n", " "); return Trim(s); }
		std::string Cell(std::string s) { ReplaceAll(s, "|", "\\|"); ReplaceAll(s, "\n", "<br>"); return s; }

		void Write(const Block& b, bool previousIsValue, std::string& o)
		{
			const bool inlineValue = b.kind == Block::Kind::Value && b.text.find('\n') == std::string::npos && !b.label.empty();
			if (!(inlineValue && previousIsValue)) o += "\n";   // values in a row make one list
			switch (b.kind)
			{
			case Block::Kind::Text: o += b.text + "\n"; return;
			case Block::Kind::Heading: o += "### " + OneLine(b.label) + "\n"; return;
			case Block::Kind::Value:
				if (inlineValue) o += "- **" + b.label + ":** " + b.text + "\n";
				else o += (b.label.empty() ? "" : "**" + b.label + ":**\n\n") + b.text + "\n";
				return;
			default: break;
			}
			if (!b.label.empty()) o += "**" + b.label + ":**\n\n";
			if (b.kind == Block::Kind::List) for (std::string i : b.items) { ReplaceAll(i, "\n", "\n  "); o += "- " + i + "\n"; }
			else if (b.kind == Block::Kind::Code) o += Fenced(b.text, b.language);
			else if (b.kind == Block::Kind::Table)
			{
				o += "|";
				for (const std::string& i : b.items) o += " " + Cell(i) + " |";
				o += "\n|";
				for (size_t i = 0; i < b.items.size(); ++i) o += " --- |";
				o += "\n";
				for (const auto& r : b.rows) { o += "|"; for (const std::string& i : r) o += " " + Cell(i) + " |"; o += "\n"; }
			}
		}
	}

	std::string ContextSource(const LoadedContext& c)
	{
		std::string s = c.source;
		if (!c.lines.empty()) s += (s.empty() ? "lines " : ", lines ") + c.lines;
		return s;
	}

	std::string ExportMarkdown(const Composed& c)
	{
		std::string o;
		if (!c.title.empty()) o += "# " + OneLine(c.title) + "\n";
		for (const ComposedSection& s : c.sections)
		{
			o += "\n## " + OneLine(s.title) + "\n";
			bool value = false;
			for (const Block& b : s.blocks)
			{
				Write(b, value, o);
				value = b.kind == Block::Kind::Value && b.text.find('\n') == std::string::npos && !b.label.empty();
			}
		}
		if (!c.context.empty())
		{
			o += "\n## Reference context\n";
			if (!c.notice.empty()) o += "\n" + c.notice + "\n";
			size_t n = 0;
			for (const LoadedContext& x : c.context)
			{
				o += "\n### Context " + std::to_string(++n) + ": " + OneLine(x.label) + "\n\n";
				const std::string source = ContextSource(x);
				if (!source.empty()) o += "Source: " + source + "\n\n";
				o += x.error.empty() ? Fenced(x.text, x.language) : "[This item could not be included: " + x.error + "]\n";
			}
		}
		return Trim(o) + "\n";
	}
}
