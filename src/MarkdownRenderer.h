/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// Markdown to HTML for the Markdown Preview (MarkdownPreview.h).
//
// No MFC and no window: the renderer runs on a worker thread and in the unit tests (tests/markdown).
//
//   Render()        Markdown (UTF-8) -> sanitized HTML body, heading outline, source lines of blocks
//   ClassifyUrl()   the security policy of link and image addresses
//   SanitizeHtml()  raw HTML written in the Markdown (only when the setting allows it)
//   BuildCss()      the page style from semantic theme colors and the appearance settings
//   BuildPage()     the HTML document (Content Security Policy, style, body)
//
// Parser: MD4C 0.5.2 (include/md4c, MIT): CommonMark with the GitHub tables, strikethrough, task lists and
// autolinks extensions. The HTML is produced here (not by md4c-html) to add the source line of every block,
// heading anchors, GitHub alerts, the image and link policy and code highlighting with the Lexilla lexers of the
// text editor (VinaTextLexer.dll).

#include <map>
#include <memory>
#include <string>
#include <vector>
#include <cstdint>

namespace Scintilla { class ILexer5; }

namespace Markdown
{
	// ---------------------------------------------------------------- code highlighting

	struct HighlightStyle
	{
		int fore = -1;       // 0x00BBGGRR or -1 (not set)
		int back = -1;
		int bold = -1;       // 1 / 0 / -1 (not set)
		int italic = -1;
		int underline = -1;
	};

	// one language as the text editor styles it: lexer, keywords, properties and the colors of its styles
	struct HighlightLanguage
	{
		std::string id;
		std::string lexer;                                  // Lexilla lexer name
		std::map<int, std::string> keywords;                // keyword sets 0..8
		std::map<std::string, std::string> properties;      // lexer properties
		std::map<int, HighlightStyle> styles;               // style number -> colors of the active syntax theme
	};

	using CreateLexerFn = Scintilla::ILexer5* (__stdcall*)(const char* name);

	// an immutable snapshot (made on the UI thread from the syntax engine) shared with the render worker
	struct HighlightSet
	{
		CreateLexerFn createLexer = nullptr;
		std::vector<HighlightLanguage> languages;
		std::map<std::string, int> lookup;                  // lower case fence name / alias / extension -> language
		int editorFore = -1, editorBack = -1;               // default colors of the syntax theme
		const HighlightLanguage* Find(const std::string& fenceLanguage, int* pIndex = nullptr) const;
	};

	// HTML of a code block: <span class="hl{lang}-{style}"> runs, every character escaped. false: unknown language
	// or no lexer (the caller writes plain escaped text). usedStyles receives the styles that appear.
	bool HighlightCode(const HighlightSet& set, int languageIndex, const std::string& code, std::string& html,
		std::map<int, std::vector<int>>& usedStyles);
	// CSS rules of the used styles
	std::string HighlightCss(const HighlightSet& set, const std::map<int, std::vector<int>>& usedStyles);

	// ---------------------------------------------------------------- addresses

	enum class UrlKind
	{
		Anchor,          // #heading
		Relative,        // docs/setup.md, ../images/logo.png
		Web,             // http:, https:
		Mail,            // mailto:
		LocalAbsolute,   // C:\..., \\server\share\..., file:
		Data,            // data:image/png;base64,...  (images only)
		Unsafe,          // javascript:, vbscript:, other schemes, control characters
	};
	UrlKind ClassifyUrl(const std::string& url);
	bool IsSafeDataImage(const std::string& url);     // data:image/(png|jpeg|gif|webp|bmp|svg+xml|x-icon)
	std::string PercentEncodePath(const std::string& utf8);   // for the resource and link addresses of the preview
	std::string PercentDecode(const std::string& s);

	// ---------------------------------------------------------------- rendering

	enum class ImageMode
	{
		Preview,     // local images go through the restricted resource address (resolved and checked by the host)
		Export,      // relative images keep their address, absolute local paths are removed (no private paths)
	};

	struct Options
	{
		bool tables = true, strikethrough = true, taskLists = true, autolinks = true;   // GitHub extensions
		bool alerts = true;            // > [!NOTE] ... GitHub alerts
		bool headingAnchors = true;    // id on headings
		bool allowRawHtml = false;     // raw HTML is shown as text unless allowed; when allowed it is sanitized
		bool allowRemoteImages = false;
		bool highlight = true;
		bool sourceLines = true;       // data-line="N" (1-based source line) on blocks, for scroll synchronization
		ImageMode imageMode = ImageMode::Preview;
		std::string resourcePrefix = "https://vinatext.md/res/";   // + percent encoded original address
		std::string linkPrefix = "https://vinatext.md/link/";       // relative and local links (the host opens them)
		size_t maxHighlightBytes = 512 * 1024;   // larger code blocks are not highlighted
	};

	struct Heading
	{
		int level = 1;
		std::string text;     // plain text
		std::string id;       // anchor
		int line = 0;         // 1-based source line, 0 unknown
	};

	struct Result
	{
		std::string body;                 // HTML of the document content
		std::string codeCss;              // highlighting rules of the languages used
		std::vector<Heading> outline;
		int blockedImages = 0;            // remote images not loaded
		int blockedLinks = 0;             // unsafe addresses removed
		int codeBlocks = 0, highlightedBlocks = 0;
		bool ok = true;
	};

	Result Render(const std::string& markdown, const Options& options, const HighlightSet* highlight);

	// GitHub style anchor: lower case, letters, digits, '-' and '_' kept, spaces become '-'; used: duplicates get -1, -2
	std::string Slugify(const std::string& text, std::map<std::string, int>& used);

	// raw HTML: allowed elements and attributes only, addresses checked like Markdown addresses, script, style,
	// iframe, object, embed, form... removed with their content, comments removed
	std::string SanitizeHtml(const std::string& html, const Options& options);

	std::string EscapeHtml(const std::string& text);
	// a JavaScript string literal (for the scripts the preview runs in its page)
	std::string JsonString(const std::string& text);

	// ---------------------------------------------------------------- page

	struct ThemeColors
	{
		bool dark = false;
		int background = 0xFFFFFF, text = 0x1F2328, secondaryText = 0x59636E, heading = 0x1F2328;
		int link = 0xDA6909, border = 0xDEDBD1, rule = 0xDEDBD1, tableHeader = 0xF8F6F6, tableStripe = 0xFAF9F9;
		int quoteText = 0x6E6559, quoteBorder = 0xDEDBD1, inlineCodeBack = 0xEFEBEB, inlineCodeText = 0x1F2328;
		int codeBack = 0xFAF8F6, codeText = 0x1F2328, taskAccent = 0xDA6909;
		int findBack = 0x4EE4FF, findCurrentBack = 0x2B98FF, findText = 0x000000;
		int scrollbarThumb = 0xC4C0BB, scrollbarTrack = 0xFFFFFF, selection = 0xFFDDB6;
	};

	struct Appearance
	{
		std::string fontFamily = "Segoe UI";
		int fontSizePx = 16;
		std::string codeFontFamily = "Cascadia Mono, Consolas";
		int codeFontSizePx = 14;
		int lineHeightPercent = 160;
		int maxWidthPx = 980;      // 0 = full width
	};

	std::string ColorCss(int bgr);     // #rrggbb
	std::string BuildCss(const ThemeColors& theme, const Appearance& appearance);
	// Content-Security-Policy: no script, no frame, no form, no plugin; images from the resource address, data:
	// images and, when allowed, https: images
	std::string BuildCsp(const Options& options);
	// the HTML document: <style id="vt-style"> (theme), <style id="vt-code"> (highlighting), <article id="vt-content">
	std::string BuildPage(const std::string& title, const std::string& css, const std::string& codeCss, const std::string& body, const std::string& csp);
}
