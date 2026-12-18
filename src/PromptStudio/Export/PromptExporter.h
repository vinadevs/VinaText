/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// The three forms of a finished prompt. UTF-8, lines end with LF (the caller writes the line ends the user prefers).

#include "../Core/PromptComposer.h"

namespace Prompt
{
	std::string ExportMarkdown(const Composed& c);    // MarkdownExporter.cpp
	std::string ExportJson(const Composed& c);        // JsonExporter.cpp
	std::string ExportPlainText(const Composed& c);   // PlainTextExporter.cpp
	inline std::string Export(const Composed& c, Format f) { return f == Format::Json ? ExportJson(c) : f == Format::PlainText ? ExportPlainText(c) : ExportMarkdown(c); }

	// "src/main.cpp, lines 10-20"
	std::string ContextSource(const LoadedContext& c);
}
