/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// Turns a document into the finished prompt. The three exporters write the same Composed, so Markdown, JSON and plain
// text say the same thing.

#include "ContextBuilder.h"

namespace Prompt
{
	struct Block
	{
		enum class Kind { Text, Value, List, Table, Code, Heading };
		Kind kind = Kind::Text;
		std::string label;                             // empty in Text; may be empty when the text around it names it
		std::string text;                              // Text, Value (one line or more), Code
		std::string language;                          // Code
		std::vector<std::string> items;                // List; the columns of Table
		std::vector<std::vector<std::string>> rows;    // Table
	};

	struct ComposedSection { std::string id, title; std::vector<Block> blocks; };

	struct Composed
	{
		std::string title;
		std::vector<ComposedSection> sections;
		std::string notice;                            // stands before the context
		std::vector<LoadedContext> context;
		std::set<std::string> unknown, missing, circular;   // names that stayed in the text
		std::vector<std::string> emptySections;        // ids of enabled sections without any content (left out)
	};

	extern const char CONTEXT_NOTICE[];

	Composed Compose(const Document& d, std::vector<LoadedContext> context);
}
