/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// The .vprompt file: JSON, UTF-8. See doc/dev/prompt_studio.md.

#include "../Core/PromptTemplate.h"

namespace Prompt
{
	constexpr int DOCUMENT_FORMAT_VERSION = 1;
	constexpr size_t MAX_DOCUMENT_BYTES = 256u * 1024 * 1024;

	std::string DocumentToText(const Document& d);
	// false: the file is not used at all, error says why. A document that is damaged only in part is not opened either:
	// saving it again would lose what could not be read
	bool DocumentFromText(const std::string& text, Document& d, std::string& error);

	// paths of context files relative to the folder of the .vprompt file (for files in it or below it)
	void UpdateRelativePaths(Document& d, const std::wstring& folder);
}
