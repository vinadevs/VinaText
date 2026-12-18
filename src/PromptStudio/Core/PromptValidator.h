/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// What is wrong, or may be wrong, with a prompt before it is given to a model.

#include "PromptComposer.h"
#include "TokenEstimator.h"

namespace Prompt
{
	enum class Severity { Error, Warning, Information };
	enum class Check { RequiredField, EmptySection, UnresolvedVariable, InvalidValue, MissingContext, DuplicateSection, DuplicateContext, InvalidTemplate, TooLarge, Sensitive, PathOnly, PartialContext };

	struct Issue
	{
		Severity severity;
		Check check;
		std::string section, field, context;   // ids of where it is; may be empty
		std::string message;
	};

	// output: the text that will be exported (its size is checked)
	std::vector<Issue> Validate(const Document& d, const Composed& c, const std::string& output);
	size_t CountIssues(const std::vector<Issue>& issues, Severity s);
}
