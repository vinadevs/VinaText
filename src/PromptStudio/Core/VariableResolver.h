/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// {{name}} in a text: the value of a variable or of a field, or a built-in one (title, today). "\{{" writes "{{" itself.
// Values may use other names. A name that has no value stays in the text as it is and is reported: nothing is guessed.
// Source code and context are never resolved: "{{ }}" in them belongs to them.

#include "PromptDocument.h"

namespace Prompt
{
	class VariableResolver
	{
	public:
		explicit VariableResolver(const Document& d);
		std::string Resolve(const std::string& text);

		std::set<std::string> unknown;    // names that nothing defines
		std::set<std::string> missing;    // names of variables or required fields without a value
		std::set<std::string> circular;   // names that use themselves

		const std::set<std::string>& Visible() const { return m_visible; }
		static std::vector<std::string> Names(const std::string& text);   // the names used in a text, each once
		static bool IsBuiltIn(const std::string& name);
	private:
		std::string Expand(const std::string& text, std::vector<std::string>& stack);
		bool Value(const std::string& name, std::vector<std::string>& stack, std::string& value);
		const Document& m_doc;
		std::set<std::string> m_visible;
		size_t m_nExpanded = 0;           // a small text must not grow into gigabytes
	};
}
