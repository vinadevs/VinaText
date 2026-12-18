/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "PromptExporter.h"

namespace Prompt
{
	namespace
	{
		std::string Underlined(std::string s, char c)
		{
			ReplaceAll(s, "\n", " ");
			return s + "\n" + std::string(CountCharacters(s), c) + "\n";
		}

		// headings and bold marks of the text go; lists and everything else read well as they are
		std::string Plain(const std::string& markdown)
		{
			std::string o;
			bool fence = false;
			for (std::string line : Lines(markdown))
			{
				const std::string t = Trim(line);
				if (t.compare(0, 3, "```") == 0) { fence = !fence; continue; }
				if (!fence)
				{
					const size_t hashes = t.find_first_not_of('#');
					if (hashes != std::string::npos && hashes >= 1 && hashes <= 6 && t[hashes] == ' ') line = t.substr(hashes + 1) + ":";
					// only pairs: "2 ** 3" stays
					for (size_t a = 0; (a = line.find("**", a)) != std::string::npos;)
					{
						const size_t b = line.find("**", a + 2);
						if (b == std::string::npos) break;
						if (b == a + 2 || line[a + 2] == ' ' || line[b - 1] == ' ') { a = b; continue; }
						line = line.substr(0, a) + line.substr(a + 2, b - a - 2) + line.substr(b + 2);
						a = b - 2;
					}
				}
				o += line + "\n";
			}
			return o;
		}

		std::string Indented(const std::string& text)
		{
			std::string o;
			for (const std::string& l : Lines(text)) o += (l.empty() ? "" : "    ") + l + "\n";
			return o;
		}
	}

	std::string ExportPlainText(const Composed& c)
	{
		std::string o;
		if (!c.title.empty()) o += Underlined(c.title, '=');
		for (const ComposedSection& s : c.sections)
		{
			o += "\n" + Underlined(s.title, '-');
			bool value = true;
			for (const Block& b : s.blocks)
			{
				const bool line = b.kind == Block::Kind::Value && b.text.find('\n') == std::string::npos && !b.label.empty();
				if (!(line && value)) o += "\n";
				value = line;
				const std::string label = b.label.empty() ? std::string() : b.label + ":\n";
				switch (b.kind)
				{
				case Block::Kind::Text: o += Plain(b.text); break;
				case Block::Kind::Heading: o += "[" + b.label + "]\n"; break;
				case Block::Kind::Value: o += line ? b.label + ": " + b.text + "\n" : label + b.text + "\n"; break;
				case Block::Kind::List: o += label; for (std::string i : b.items) { ReplaceAll(i, "\n", "\n  "); o += "- " + i + "\n"; } break;
				case Block::Kind::Code: o += label + Indented(b.text); break;
				case Block::Kind::Table:
					o += label;
					for (const auto& r : b.rows)
					{
						std::vector<std::string> cells;
						for (size_t i = 0; i < r.size() && i < b.items.size(); ++i) if (!r[i].empty()) { std::string t = r[i]; ReplaceAll(t, "\n", " "); cells.push_back(b.items[i] + ": " + t); }
						o += "- " + Join(cells, "; ") + "\n";
					}
					break;
				}
			}
		}
		if (!c.context.empty())
		{
			o += "\n" + Underlined("Reference context", '-');
			if (!c.notice.empty()) o += "\n" + c.notice + "\n";
			// a mark that is in no item: the content cannot end its own block
			std::string mark = "=====";
			auto inText = [&] { for (const LoadedContext& x : c.context) if (x.text.find(mark + " END OF CONTEXT") != std::string::npos) return true; return false; };
			while (inText()) mark += "=";
			size_t n = 0;
			for (const LoadedContext& x : c.context)
			{
				const std::string source = ContextSource(x), number = std::to_string(++n);
				std::string label = x.label;
				ReplaceAll(label, "\n", " ");
				o += "\n" + mark + " CONTEXT " + number + ": " + label + (source.empty() || source == x.label ? "" : " (" + source + ")") + " " + mark + "\n";
				if (x.error.empty()) o += x.text + (x.text.empty() || x.text.back() != '\n' ? "\n" : "");
				else o += "[This item could not be included: " + x.error + "]\n";
				o += mark + " END OF CONTEXT " + number + " " + mark + "\n";
			}
		}
		return Trim(o) + "\n";
	}
}
