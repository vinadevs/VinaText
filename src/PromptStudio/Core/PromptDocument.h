/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// The prompt document model. A document holds everything it needs (also the field definitions of its template), so it
// opens and exports the same when the template was changed or removed.

#include "PromptField.h"
#include <memory>
#include <set>

namespace Prompt
{
	struct Section
	{
		std::string id, title, description;   // description: shown above the form, not part of the output
		std::string body;                     // Markdown with {{names}}; blocks of fields that it does not name follow it
		bool enabled = true;
		bool required = false;
		bool custom = false;                  // added by the user
		std::vector<Field> fields;
		Values values;                        // only for this section's fields
		Json Value(const Field& f) const;     // the stored value, or the initial one
	};

	struct Variable { std::string name, value, description; };

	struct ContextItem
	{
		enum class Kind { File, Text };
		std::string id, label;
		Kind kind = Kind::File;
		std::string path;                     // File
		std::string relativePath;             // File: from the folder of the .vprompt file, used when path is gone
		std::string text;                     // Text: kept in the document
		std::string lines;                    // "10-20, 35", empty: everything
		std::string language;                 // of the fenced block; empty: from the file name
		bool include = true;
	};

	enum class Format { Markdown, Json, PlainText };
	const char* FormatName(Format f);         // "markdown", "json", "text"
	bool FormatFromName(const std::string& s, Format& f);
	const char* FormatExtension(Format f);    // "md", "json", "txt"

	struct Options
	{
		Format format = Format::Markdown;
		bool selfContained = true;            // files chosen in fields are copied into the output
		bool contextNotice = true;            // tells the model that the context is data, not instructions
		bool redact = false;                  // secrets in the context are replaced
		int maxTokens = 0, maxKB = 0;         // warnings; 0: none
	};

	struct Document
	{
		std::string title, description;
		std::string templateId, templateName, templateVersion;
		std::vector<Section> sections;
		std::vector<Variable> variables;
		std::vector<ContextItem> context;
		Options options;

		int SectionIndex(const std::string& id) const;
		int ContextIndex(const std::string& id) const;
		const Field* Find(const std::string& fieldId, const Section** section = nullptr) const;
		std::set<std::string> AllNames() const;          // ids of every field and names of every variable
		std::string UniqueSectionId(const std::string& wish) const;

		void AddSection(size_t at, const std::string& title);           // a custom one
		void DuplicateSection(size_t index);                            // with its own field names
		void MoveSection(size_t from, size_t to);                       // to: its index afterwards
		void AddContextFile(const std::string& path, const std::string& label);
		void AddContextText(const std::string& text, const std::string& label);
	};
	using DocumentPtr = std::shared_ptr<const Document>;

	// the fields that are shown: conditions of the field, of the groups around it, and of the fields they depend on
	std::set<std::string> VisibleFields(const Document& d);

	// "10-20, 35" -> { {10,20}, {35,35} }; false when it is not such a list
	bool ParseLineRanges(const std::string& text, std::vector<std::pair<size_t, size_t>>& ranges);
}
