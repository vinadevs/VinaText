/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "TokenEstimator.h"
#include <cmath>

namespace Prompt
{
	// Usual tokenizers keep short common words whole, cut long ones into pieces of about four letters, numbers into groups
	// of three digits, and give most punctuation and most Chinese, Japanese and Korean characters a token each.
	size_t EstimateTokens(const std::string& s)
	{
		double tokens = 0;
		size_t letters = 0, accents = 0, digits = 0, blanks = 0, same = 0;
		uint32_t last = 0;
		auto flush = [&]
		{
			if (letters + accents) tokens += letters + accents <= 6 ? 1 : 1 + (letters + accents - 6) / 4.0;
			tokens += accents * 0.4;
			tokens += std::ceil(digits / 3.0);
			if (blanks > 1) tokens += std::ceil(blanks / 12.0);   // one blank belongs to the next word
			letters = accents = digits = blanks = 0;
		};
		for (size_t i = 0; i < s.size();)
		{
			const uint32_t c = NextCodePoint(s, i);
			const bool letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
			const bool accent = c >= 0xC0 && c < 0x2000;
			const bool digit = c >= '0' && c <= '9';
			const bool blank = c == ' ' || c == '\t';
			if ((letter || accent) ? digits + blanks > 0 : digit ? letters + accents + blanks > 0 : blank ? letters + accents + digits > 0 : true) flush();
			if (letter) ++letters;
			else if (accent) ++accents;
			else if (digit) ++digits;
			else if (blank) ++blanks;
			else if (c == '\r') {}
			else
			{
				same = c == last ? same + 1 : 0;
				if (c >= 0x10000) tokens += 2;
				else if (c >= 0x2E80) tokens += 1;
				else if (same % 4 == 0) tokens += 1;   // "====" is one
			}
			last = c;
		}
		flush();
		return static_cast<size_t>(std::ceil(tokens));
	}

	TextCounts Count(const std::string& s)
	{
		TextCounts c;
		c.bytes = s.size();
		c.characters = CountCharacters(s);
		c.words = CountWords(s);
		c.tokens = EstimateTokens(s);
		return c;
	}
}
