/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

#include "PromptText.h"

namespace Prompt
{
	// An estimate: every model counts with a tokenizer of its own, and none is part of VinaText. It is always shown as an
	// estimate ("about 1,200 tokens"); for usual text expect the real count to differ by up to a quarter.
	size_t EstimateTokens(const std::string& utf8);

	struct TextCounts { size_t characters = 0, words = 0, tokens = 0, bytes = 0; };
	TextCounts Count(const std::string& utf8);
}
