/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// Finds what probably should not be given to an AI service: keys, tokens, passwords, card numbers, e-mail addresses.
// Known forms only: a text without findings can still be confidential, and the interface says so.

#include "PromptText.h"

namespace Prompt
{
	struct Finding
	{
		const char* kind;      // "private key", "password", "e-mail address", ...
		size_t offset, length; // bytes
	};
	std::vector<Finding> FindSensitive(const std::string& text, size_t most = 10000);   // in order, not overlapping
	std::string Redact(const std::string& text, const std::vector<Finding>& findings);  // "[REDACTED: password]"
	std::string DescribeFindings(const std::vector<Finding>& findings);                 // "2 passwords, 1 e-mail address"; never the values
}
