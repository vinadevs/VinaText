/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// A prompt template (.vtemplate, JSON): sections with fields. Templates are data: nothing in one is run, and a file that
// breaks the rules of the schema is not loaded.

#include "PromptDocument.h"

namespace Prompt
{
	struct Template
	{
		std::string id;                  // "software-engineering/code-review"
		std::string version = "1.0";
		std::string name, category, description, author;
		std::vector<std::string> tags;
		std::vector<Variable> variables; // value: the default
		std::vector<Section> sections;   // without values
		Format format = Format::Markdown;
	};

	constexpr int TEMPLATE_FORMAT_VERSION = 1;
	constexpr size_t MAX_TEMPLATE_BYTES = 2 * 1024 * 1024;

	std::string TemplateToText(const Template& t);
	// false: problems says why. warnings: it can be used, but something in it looks wrong
	bool TemplateFromText(const std::string& text, Template& t, Problems& problems, Problems* warnings = nullptr);
	void CheckTemplate(const Template& t, Problems& problems, Problems* warnings);
	std::string ProblemsText(const Problems& problems, size_t most = 10);   // a line for each

	Document NewDocument(const Template& t);
	Document BlankDocument();
	Template TemplateFromDocument(const Document& d);   // its values become the defaults; the context is not part of it

	// shared with the .vprompt format
	Json SectionToJson(const Section& s, bool withState);
	bool SectionFromJson(const Json& j, Section& s, const std::string& where, Problems& problems, bool withState);
	void CheckSections(const std::vector<Section>& sections, const std::vector<Variable>& variables, Problems& problems, Problems* warnings);
}
