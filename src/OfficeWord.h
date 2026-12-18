/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// Word document (.docx) -> HTML for the viewer (continuous view, like a web layout; no pagination).
// The HTML is generated here from the parsed document: no markup, style or script of the file passes through.
// Pictures and links are referenced by number (the view serves pictures and asks before opening a link).

#include "OfficeCore.h"

namespace Office
{
	namespace Word
	{
		struct Document
		{
			std::string bodyHtml;                    // the content of the page element
			std::vector<std::string> images;         // part names; <img src=".../media/<index>">
			std::vector<std::wstring> links;         // web and mail addresses; <a href=".../link/<index>">
			std::vector<std::wstring> warnings;      // content that is not shown, or shown differently
			std::wstring plainText;                  // for word counts and tests (bounded)
			double pageWidthPt = 612, pageHeightPt = 792;    // first section (points)
			double marginTopPt = 72, marginRightPt = 72, marginBottomPt = 72, marginLeftPt = 72;
			int paragraphs = 0, headings = 0, tables = 0, pictures = 0, words = 0, characters = 0;
			int pageBreaks = 0, sectionBreaks = 0, footnotes = 0, hyperlinks = 0;
			bool hasHeader = false, hasFooter = false;
		};

		bool Convert(Package& package, const CancelFlag& cancel, Document& out, Status& st);

		struct PageColors { std::string background = "#e6e6e6"; std::string text = "#202020"; std::string muted = "#6e6e6e"; };
		// the full page (the content is shown as a sheet of paper: white, as in Word, whatever the application theme)
		std::string BuildPage(const Document& doc, const PageColors& colors, const std::wstring& title);
		// Content-Security-Policy of the page: no script, no frame, no connection; pictures from the viewer only
		std::string PagePolicy();

		extern const char* const HOST;           // https://vinatext.office/
	}
}
