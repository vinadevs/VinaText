/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// no precompiled header: tests/settings builds this file alone
#include <windows.h>
#include "SettingsSchema.h"
#include "Localization.h"
#include "json\picojson.h"
#include <algorithm>
#include <cwctype>
#include <locale.h>

#undef min
#undef max

namespace Settings
{
	const int FILE_VERSION = 2;
	const char* const FILE_ROOT = "VinaText Setting";
	const char* const EXPORT_ROOT = "VinaText Settings Export";

	const std::vector<Def>& Schema()
	{
		// id, type, default, category, section, name, description, keywords, min, max, choices, flags, scale, parent
		static const std::vector<Def> schema = {
			{ "WarningForFileNotExist", Type::Bool, L"1", L"General", L"Messages", L"Warn when a file does not exist", L"Shows a message when you open a file that cannot be found.", L"missing confirmation", 0, 0, L"", 0, 1, "" },
			{ "NotifyInformation", Type::Bool, L"1", L"General", L"Notifications", L"Show information notifications", L"Warnings and errors are always shown.", L"message popup toast", 0, 0, L"", 0, 1, "" },
			{ "NotifySuccess", Type::Bool, L"1", L"General", L"Notifications", L"Show success notifications", L"Confirms finished actions, for example saved settings.", L"message popup toast", 0, 0, L"", 0, 1, "" },
			{ "NotificationSeconds", Type::Int, L"6", L"General", L"Notifications", L"Display time (seconds)", L"How long a notification stays visible.", L"duration timeout", 2, 60, L"", 0, 1, "" },
			{ "NotificationMax", Type::Int, L"3", L"General", L"Notifications", L"Maximum visible notifications", L"More notifications wait until there is room.", L"limit", 1, 10, L"", 0, 1, "" },
			{ "NotificationGroup", Type::Bool, L"1", L"General", L"Notifications", L"Group repeated notifications", L"Shows the same notification once, with a counter.", L"merge", 0, 0, L"", 0, 1, "" },
			{ "RecentFileLimit", Type::Int, L"16", L"General", L"Recent files", L"Recently closed files to remember", L"Number of closed files you can reopen.", L"history", 1, 16, L"", 0, 1, "" },
			{ "AddHostPathToRecentList", Type::Bool, L"1", L"General", L"Recent files", L"Add host applications to the recent list", L"Remembers programs that were opened inside VinaText.", L"history embedded", 0, 0, L"", 0, 1, "" },
			{ "UseInitialFilePickerPath", Type::Bool, L"0", L"General", L"Default folder", L"Open file dialogs in a fixed folder", L"Uses the folder below instead of the last used folder.", L"startup directory browse", 0, 0, L"", 0, 1, "" },
			{ "InitialFilePickerPath", Type::Folder, L"C:\\", L"General", L"Default folder", L"Default folder", L"The folder that file dialogs open first.", L"startup directory browse", 0, 0, L"", Machine, 1, "UseInitialFilePickerPath" },
			{ "CheckForUpdates", Type::Bool, L"1", L"General", L"Software updates", L"Check for new versions automatically", L"Once a day, VinaText asks GitHub for its latest release and tells you when a newer version is out. Nothing is downloaded or installed.", L"update upgrade release github version new notify", 0, 0, L"", 0, 1, "" },
			{ "UpdateLastAttempt", Type::Text, L"", L"General", L"Software updates", L"Last check attempt", L"", L"", 0, 0, L"", Runtime | Machine, 1, "" },
			{ "UpdateLastSuccess", Type::Text, L"", L"General", L"Software updates", L"Last successful check", L"", L"", 0, 0, L"", Runtime | Machine, 1, "" },
			{ "UpdateNotBefore", Type::Text, L"", L"General", L"Software updates", L"Next check allowed by GitHub", L"", L"", 0, 0, L"", Runtime | Machine, 1, "" },
			{ "UpdateSkippedVersion", Type::Text, L"", L"General", L"Software updates", L"Skipped version", L"", L"", 0, 0, L"", Runtime, 1, "" },
			{ "DisplayLanguage", Type::Enum, L"en-US", L"Language", L"Application language", L"Display language", L"The change is applied at once: open documents, terminals and playback stay as they are.", L"language locale translation localization english vietnamese chinese japanese korean spanish french german russian", 0, 0, L"", Dynamic, 1, "" },
			{ "EditorFontName", Type::Font, L"Courier New", L"Text Editor", L"Font", L"Font family", L"The font of the text editor.", L"typeface typography text", 0, 0, L"", 0, 1, "" },
			{ "EditorFontPointSize", Type::Int, L"12", L"Text Editor", L"Font", L"Font size", L"Size in points.", L"typography text", 4, 72, L"", Slider, 1, "" },
			{ "EditorFontIsBold", Type::Bool, L"0", L"Text Editor", L"Font", L"Bold", L"Uses bold text in the editor.", L"font weight typography", 0, 0, L"", 0, 1, "" },
			{ "EditorFontIsStalic", Type::Bool, L"0", L"Text Editor", L"Font", L"Italic", L"Uses italic text in the editor.", L"font style typography", 0, 0, L"", 0, 1, "" },
			{ "EditorFontIsUnderline", Type::Bool, L"0", L"Text Editor", L"Font", L"Underline", L"Underlines text in the editor.", L"font style typography", 0, 0, L"", 0, 1, "" },
			{ "EditorFontColor", Type::Color, L"RGB(0,0,0)", L"Text Editor", L"Font", L"Font color", L"", L"", 0, 0, L"", Hidden, 1, "" },
			{ "LineSpaceAbove", Type::Int, L"0", L"Text Editor", L"Font", L"Space above lines", L"Extra pixels above each line.", L"line spacing height", 0, 50, L"", 0, 1, "" },
			{ "LineSpaceBelow", Type::Int, L"0", L"Text Editor", L"Font", L"Space below lines", L"Extra pixels below each line.", L"line spacing height", 0, 50, L"", 0, 1, "" },
			{ "DrawCaretLineFrame", Type::Bool, L"1", L"Text Editor", L"Display", L"Frame the current line", L"Draws a frame around the current line. When off, the whole line is shaded.", L"highlight caret cursor", 0, 0, L"", 0, 1, "" },
			{ "EnableUrlHighlight", Type::Bool, L"1", L"Text Editor", L"Display", L"Highlight web links", L"Marks web addresses in the text.", L"url hyperlink", 0, 0, L"", 0, 1, "" },
			{ "LongLineColumnLimitation", Type::Int, L"80", L"Text Editor", L"Display", L"Long line marker column", L"The column where the long line marker is drawn.", L"ruler edge limit", 1, 2000, L"", 0, 1, "" },
			{ "IndicatorStyle", Type::Enum, L"1", L"Text Editor", L"Display", L"Occurrence highlight style", L"How other occurrences of the selected word are marked.", L"indicator selection", 0, 0, L"0=Outlined box|1=Filled box", 0, 1, "" },
			{ "RenderIndicatorAction", Type::Enum, L"1", L"Text Editor", L"Display", L"Highlight occurrences on", L"The click that marks other occurrences of a word.", L"indicator selection mouse", 0, 0, L"0=Single click|1=Double click", 0, 1, "" },
			{ "MinimapEnabled", Type::Bool, L"1", L"Text Editor", L"Minimap", L"Show the minimap", L"A small picture of the whole file next to the text. Click or drag it to move through the file.", L"overview map scroll document outline", 0, 0, L"", 0, 1, "" },
			{ "MinimapSide", Type::Enum, L"0", L"Text Editor", L"Minimap", L"Position", L"Which side of the editor the minimap is on.", L"left right side", 0, 0, L"0=Right|1=Left", 0, 1, "MinimapEnabled" },
			{ "MinimapRenderMode", Type::Enum, L"0", L"Text Editor", L"Minimap", L"Draw text as", L"Tiny characters, or simple blocks (faster for very large files).", L"render characters blocks", 0, 0, L"0=Characters|1=Blocks", 0, 1, "MinimapEnabled" },
			{ "MinimapSizeMode", Type::Enum, L"0", L"Text Editor", L"Minimap", L"Size", L"Proportional: lines keep their size and the minimap scrolls with long files. Fit: long files are shrunk to fit. Fill: every file fills the height.", L"scale fit fill proportional", 0, 0, L"0=Proportional|1=Fit|2=Fill", 0, 1, "MinimapEnabled" },
			{ "MinimapScale", Type::Int, L"1", L"Text Editor", L"Minimap", L"Scale", L"The size of the characters: 1, 2 or 3.", L"zoom size", 1, 3, L"", 0, 1, "MinimapEnabled" },
			{ "MinimapMaxColumns", Type::Int, L"120", L"Text Editor", L"Minimap", L"Most columns shown", L"Longer lines are cut.", L"width characters line length", 20, 400, L"", 0, 1, "MinimapEnabled" },
			{ "MinimapViewportVisibility", Type::Enum, L"0", L"Text Editor", L"Minimap: Visible area", L"Show the visible area", L"The shaded box that marks the part of the file shown in the editor.", L"slider viewport box", 0, 0, L"0=Always|1=Only with the mouse over the minimap", 0, 1, "MinimapEnabled" },
			{ "MinimapViewportOpacity", Type::Int, L"18", L"Text Editor", L"Minimap: Visible area", L"Shade strength (%)", L"How strongly the visible area is shaded. It is a little stronger under the mouse and while you drag it.", L"opacity transparency slider viewport", 5, 80, L"", Slider, 1, "MinimapEnabled" },
			{ "MinimapViewportBorder", Type::Bool, L"0", L"Text Editor", L"Minimap: Visible area", L"Draw a border around it", L"A thin frame around the visible area, in the theme accent color.", L"slider viewport frame outline", 0, 0, L"", 0, 1, "MinimapEnabled" },
			{ "MinimapClickAction", Type::Enum, L"0", L"Text Editor", L"Minimap: Visible area", L"Clicking the minimap", L"What happens when you click the minimap outside the visible area. Dragging always moves the visible area.", L"navigation jump scroll", 0, 0, L"0=Shows that line in the middle|1=Scrolls one page toward it", 0, 1, "MinimapEnabled" },
			{ "MinimapShowHoverLine", Type::Bool, L"1", L"Text Editor", L"Minimap: Visible area", L"Show the line number under the mouse", L"A small label with the line number that a click would take you to.", L"hover tooltip", 0, 0, L"", 0, 1, "MinimapEnabled" },
			{ "MinimapShowSearch", Type::Bool, L"1", L"Text Editor", L"Minimap: Markers", L"Search matches", L"Matches of a search and the other occurrences of the selected word.", L"find highlight occurrences", 0, 0, L"", 0, 1, "MinimapEnabled" },
			{ "MinimapShowBookmarks", Type::Bool, L"1", L"Text Editor", L"Minimap: Markers", L"Bookmarks", L"Lines with a bookmark are shaded.", L"marker", 0, 0, L"", 0, 1, "MinimapEnabled" },
			{ "MinimapShowModified", Type::Bool, L"1", L"Text Editor", L"Minimap: Markers", L"Changed lines", L"Lines changed since the file was opened: not saved yet, or saved.", L"modified unsaved saved changes edits", 0, 0, L"", 0, 1, "MinimapEnabled" },
			{ "MinimapShowDiagnostics", Type::Bool, L"1", L"Text Editor", L"Minimap: Markers", L"Spelling mistakes", L"Words marked by the spell checker.", L"diagnostics errors warnings problems spell", 0, 0, L"", 0, 1, "MinimapEnabled" },
			{ "MinimapShowSeparator", Type::Bool, L"1", L"Text Editor", L"Minimap: Colors", L"Line between the text and the minimap", L"A thin line where the text ends and the minimap starts.", L"separator border divider", 0, 0, L"", 0, 1, "MinimapEnabled" },
			{ "MinimapCustomColors", Type::Bool, L"0", L"Text Editor", L"Minimap: Colors", L"Use my own colors", L"When off, the minimap uses the editor and application theme colors.", L"theme override custom", 0, 0, L"", 0, 1, "MinimapEnabled" },
			{ "MinimapBackgroundColor", Type::Color, L"RGB(30,30,30)", L"Text Editor", L"Minimap: Colors", L"Background", L"Used when \"Use my own colors\" is on.", L"", 0, 0, L"", 0, 1, "MinimapCustomColors" },
			{ "MinimapViewportColor", Type::Color, L"RGB(121,121,121)", L"Text Editor", L"Minimap: Colors", L"Visible area", L"The shade of the visible area. Used when \"Use my own colors\" is on.", L"slider viewport", 0, 0, L"", 0, 1, "MinimapCustomColors" },
			{ "MinimapViewportBorderColor", Type::Color, L"RGB(0,120,212)", L"Text Editor", L"Minimap: Colors", L"Visible area border", L"Used when \"Use my own colors\" and the border are on.", L"slider viewport frame", 0, 0, L"", 0, 1, "MinimapCustomColors" },
			{ "MinimapSeparatorColor", Type::Color, L"RGB(64,64,64)", L"Text Editor", L"Minimap: Colors", L"Separator line", L"Used when \"Use my own colors\" is on.", L"border divider", 0, 0, L"", 0, 1, "MinimapCustomColors" },
			{ "MinimapAutoSimplify", Type::Bool, L"1", L"Text Editor", L"Minimap: Large files", L"Use blocks for long files", L"Draws blocks instead of characters for files with many lines.", L"performance simplify large", 0, 0, L"", 0, 1, "MinimapEnabled" },
			{ "MinimapBlockModeLines", Type::Int, L"100000", L"Text Editor", L"Minimap: Large files", L"Long file (lines)", L"Files with more lines than this use blocks.", L"performance threshold simplify", 1000, 100000000, L"", 0, 1, "MinimapAutoSimplify" },
			{ "MinimapDisableAboveMB", Type::Int, L"0", L"Text Editor", L"Minimap: Large files", L"Hide for files larger than (MB)", L"0: never hidden. The minimap only reads the lines it shows, so it stays fast for large files.", L"performance threshold disable size", 0, 100000, L"", 0, 1, "MinimapEnabled" },
			{ "EnableCaretBlink", Type::Bool, L"0", L"Text Editor", L"Cursor", L"Blinking cursor", L"Makes the text cursor blink.", L"caret", 0, 0, L"", 0, 1, "" },
			{ "EnableMultipleCursor", Type::Bool, L"1", L"Text Editor", L"Cursor", L"Multiple cursors", L"Allows several cursors and selections at once.", L"caret multi selection", 0, 0, L"", 0, 1, "" },
			{ "MultiCursorCtrlClick", Type::Enum, L"0", L"Text Editor", L"Cursor", L"Add a cursor with", L"The mouse shortcut that adds a cursor.", L"caret multi selection modifier", 0, 0, L"0=Alt+Click|1=Ctrl+Click", 0, 1, "EnableMultipleCursor" },
			{ "ColumnSelectionMode", Type::Bool, L"0", L"Text Editor", L"Cursor", L"Column selection mode", L"Dragging the mouse selects a rectangle of text.", L"block rectangular", 0, 0, L"", 0, 1, "" },
			{ "OccurrenceSelectionMatchCase", Type::Bool, L"1", L"Text Editor", L"Cursor", L"Match case when selecting occurrences", L"Used by Select Next, Previous and All Occurrences.", L"multi selection", 0, 0, L"", 0, 1, "" },
			{ "MultiCursorPasteSpread", Type::Bool, L"1", L"Text Editor", L"Cursor", L"Paste one line at each cursor", L"When the number of copied lines equals the number of cursors.", L"multi clipboard", 0, 0, L"", 0, 1, "EnableMultipleCursor" },
			{ "EnableAutoComplete", Type::Bool, L"0", L"Text Editor", L"Autocomplete", L"Suggest while typing", L"Shows suggestions as you type.", L"completion intellisense", 0, 0, L"", 0, 1, "" },
			{ "AutoCompleteIgnoreCase", Type::Bool, L"1", L"Text Editor", L"Autocomplete", L"Ignore case", L"Suggestions match upper and lower case letters.", L"completion", 0, 0, L"", 0, 1, "" },
			{ "AutoCompleteIgnoreNumbers", Type::Bool, L"1", L"Text Editor", L"Autocomplete", L"Ignore numbers", L"Numbers are not suggested.", L"completion", 0, 0, L"", 0, 1, "" },
			{ "EnableProcessIndentationTab", Type::Bool, L"1", L"Text Editor", L"Indentation", L"Automatic indentation", L"Keeps the indentation when you start a new line.", L"auto indent", 0, 0, L"", 0, 1, "" },
			{ "UseCustomEditorTabSettings", Type::Bool, L"0", L"Text Editor", L"Indentation", L"Use my indentation for every file", L"When off, the indentation of the file or its language is used.", L"tab spaces override", 0, 0, L"", 0, 1, "" },
			{ "EditorTabSpace", Type::Enum, L"1", L"Text Editor", L"Indentation", L"Indent with", L"Tab characters or spaces.", L"tab spaces", 0, 0, L"1=Tabs|2=Spaces", 0, 1, "UseCustomEditorTabSettings" },
			{ "EditorTabWidth", Type::Int, L"4", L"Text Editor", L"Indentation", L"Indentation width", L"Number of columns of one indentation level.", L"tab size spaces", 1, 32, L"", 0, 1, "UseCustomEditorTabSettings" },
			{ "PageAlignmentWidth", Type::Int, L"78", L"Text Editor", L"Alignment", L"Page width for alignment", L"The line length used by the Alignment commands.", L"center justify wrap", 10, 1000, L"", 0, 1, "" },
			{ "EnableSynchronizeScrolling", Type::Bool, L"0", L"Text Editor", L"Scrolling", L"Synchronize scrolling", L"Scrolls split views of text together.", L"split compare", 0, 0, L"", 0, 1, "" },
			{ "CaretBlinkColor", Type::Color, L"RGB(235,245,0)", L"Text Editor", L"Display", L"Cursor color", L"", L"", 0, 0, L"", Hidden, 1, "" },
			{ "IndicatorColor", Type::Color, L"RGB(20,135,226)", L"Text Editor", L"Display", L"Occurrence highlight color", L"", L"", 0, 0, L"", Hidden, 1, "" },
			{ "EnableShowHideFoldingMargin", Type::Bool, L"0", L"Text Editor", L"Folding", L"Show and hide the folding margin", L"", L"", 0, 0, L"", Hidden, 1, "" },
			{ "LanguageSpellCheck", Type::Enum, L"en-US", L"Text Editor", L"Spelling", L"Spell checking language", L"The language of Document > Edit > Spelling > Check Spelling. The list shows the languages installed in Windows (Settings > Time & language > Language & region).", L"spelling spell check dictionary language", 0, 0, L"", Dynamic, 1, "" },
			{ "EditorZoomFactor", Type::Int, L"0", L"Text Editor", L"Display", L"Zoom", L"", L"", -50, 100, L"", Runtime, 1, "" },
			{ "ApplicationThemeColor", Type::Color, L"RGB(255,255,255)", L"Appearance", L"Theme", L"Background color", L"The background of the active theme (kept for older versions).", L"", 0, 0, L"", Runtime, 1, "" },
			{ "ThemeMode", Type::Enum, L"0", L"Appearance", L"Theme", L"Color mode", L"Light, dark, or the same as Windows (Windows Settings > Personalization > Colors). When Windows high contrast is on, VinaText uses its colors.", L"dark mode light theme system follow windows", 0, 0, L"0=Light|1=Dark|2=Same as Windows", 0, 1, "" },
			{ "LightTheme", Type::Enum, L"vinatext-light", L"Appearance", L"Theme", L"Light theme", L"The theme of light mode. Only light themes are listed.", L"color scheme appearance", 0, 0, L"", Dynamic, 1, "" },
			{ "DarkTheme", Type::Enum, L"vinatext-dark", L"Appearance", L"Theme", L"Dark theme", L"The theme of dark mode. Only dark themes are listed.", L"color scheme appearance night", 0, 0, L"", Dynamic, 1, "" },
			{ "CustomAccentColor", Type::Bool, L"0", L"Appearance", L"Theme", L"Use my accent color", L"When off, the accent color of the theme is used.", L"highlight selection color", 0, 0, L"", 0, 1, "" },
			{ "AccentColor", Type::Color, L"RGB(0,120,212)", L"Appearance", L"Theme", L"Accent color", L"Selected items, default buttons and focus.", L"highlight selection color", 0, 0, L"", 0, 1, "CustomAccentColor" },
			{ "SyncSyntaxTheme", Type::Bool, L"1", L"Appearance", L"Theme", L"Editor colors follow the theme", L"The editor uses the code colors that come with the theme. Turn off to choose the editor color scheme yourself.", L"syntax highlighting sync", 0, 0, L"", 0, 1, "" },
			{ "SyntaxThemeId", Type::Enum, L"", L"Appearance", L"Theme", L"Editor color scheme", L"The colors of the code in the editor. Used when the theme has no code colors of its own, or when \"Editor colors follow the theme\" is off.", L"syntax highlighting theme", 0, 0, L"", Dynamic, 1, "" },
			{ "ThemeSettingsVersion", Type::Int, L"1", L"Appearance", L"Theme", L"Theme settings version", L"", L"", 0, 100, L"", Runtime, 1, "" },
			{ "ActiveTabColor", Type::Enum, L"RGB(230,230,230)", L"Appearance", L"Document tabs", L"Active tab color", L"The color of the tab you are working in.", L"mdi document", 0, 0, L"RGB(230,230,230)=Gray|RGB(166,226,46)=Green|RGB(230,219,116)=Yellow", 0, 1, "" },
			{ "IconTheme", Type::Enum, L"fluent-regular", L"Appearance", L"Icons and toolbars", L"Icon style", L"The icons of menus and toolbars.", L"icons theme", 0, 0, L"", Dynamic, 1, "" },
			{ "FileIconMode", Type::Enum, L"0", L"Appearance", L"Icons and toolbars", L"File icons", L"The icons of files and folders.", L"explorer tabs", 0, 0, L"0=Material (color)|1=Single color|2=Windows system icons|3=None", 0, 1, "" },
			{ "ToolbarIconSize", Type::Enum, L"16", L"Appearance", L"Icons and toolbars", L"Toolbar icon size", L"The size of toolbar icons.", L"icons", 0, 0, L"16=Small (16 px)|20=Medium (20 px)|24=Large (24 px)", 0, 1, "" },
			{ "ShowToolbarTooltips", Type::Bool, L"1", L"Appearance", L"Icons and toolbars", L"Show toolbar tooltips", L"Shows a short help text when the mouse is over a button.", L"hint", 0, 0, L"", 0, 1, "" },
			{ "CustomIconColor", Type::Bool, L"0", L"Appearance", L"Icons and toolbars", L"Use my icon color", L"When off, icons follow the background.", L"icons accent", 0, 0, L"", 0, 1, "" },
			{ "IconColor", Type::ColorInt, L"2368548", L"Appearance", L"Icons and toolbars", L"Icon color", L"The color of single-color icons.", L"icons accent", 0, 0, L"", 0, 1, "CustomIconColor" },
			{ "FolderMarginStyle", Type::Enum, L"3", L"Appearance", L"Folding margin", L"Folding symbols", L"The symbols that fold and unfold code.", L"folder tree", 0, 0, L"0=Arrows|1=Plus and minus|2=Circles|3=Boxes", 0, 1, "" },
			{ "EnableHightLightFolder", Type::Bool, L"1", L"Appearance", L"Folding margin", L"Highlight the current fold", L"Marks the block that contains the cursor.", L"folder", 0, 0, L"", 0, 1, "" },
			{ "DrawFoldingLineUnderLineStyle", Type::Bool, L"0", L"Appearance", L"Folding margin", L"Underline folded blocks", L"Draws a line below folded code.", L"folder", 0, 0, L"", 0, 1, "" },
			{ "UseFolderMarginClassic", Type::Bool, L"0", L"Appearance", L"Folding margin", L"Classic folding margin", L"Uses the old dark folding margin.", L"folder", 0, 0, L"", 0, 1, "" },
			{ "IconSettingsVersion", Type::Int, L"1", L"Appearance", L"Icons", L"Icon settings version", L"", L"", 0, 100, L"", Runtime, 1, "" },
			{ "UseLegacySyntaxEngine", Type::Bool, L"0", L"Languages and Syntax", L"Compatibility", L"Use the old syntax highlighting", L"Use this only if a language looks wrong with the new highlighting.", L"lexer legacy", 0, 0, L"", 0, 1, "" },
			{ "RecentLanguages", Type::Text, L"", L"Languages and Syntax", L"Languages", L"Recent languages", L"", L"", 0, 0, L"", Runtime, 1, "" },
			{ "DefaultFileEOL", Type::Enum, L"0", L"Files and Encoding", L"New files", L"Default line endings", L"The line endings of new files.", L"eol newline crlf", 0, 0, L"0=Windows (CR LF)|2=Unix (LF)|1=Macintosh (CR)", 0, 1, "" },
			{ "EnableAutoDetectCodePage", Type::Bool, L"1", L"Files and Encoding", L"Opening", L"Detect the encoding", L"Guesses the encoding of files without a byte order mark.", L"charset code page utf-8", 0, 0, L"", 0, 1, "" },
			{ "BinaryFileExtensionList", Type::Text, L"tga dds eot swf jar zip pyc pyo exe dll obj o a lib so dylib ncb sdf suo pdb idb .DS_Store class psd db lnk doc docx ppt pptx xlsx o 7z tar ios mdb sqlite xls lib pyd pptm opendb bin", L"Files and Encoding", L"Opening", L"Binary file extensions", L"Files with these extensions are not opened as text. Separate them with spaces.", L"type", 0, 0, L"", 0, 1, "" },
			{ "AutoAddNewLineAtTheEOF", Type::Bool, L"0", L"Files and Encoding", L"Saving", L"End files with a new line", L"Adds a line ending at the end of the file when you save.", L"final newline eof", 0, 0, L"", 0, 1, "" },
			{ "DetectFileChangeFromOutSide", Type::Bool, L"1", L"Files and Encoding", L"Changes by other programs", L"Detect changes by other programs", L"Reloads or asks when another program changes an open text file.", L"external modification reload watch", 0, 0, L"", 0, 1, "" },
			{ "DisplayMessageBoxForFileChange", Type::Bool, L"0", L"Files and Encoding", L"Changes by other programs", L"Show a message for each change", L"When off, changes are only written to the Output panel.", L"external modification notify", 0, 0, L"", 0, 1, "DetectFileChangeFromOutSide" },
			{ "EnableAutoSearchWhenTyping", Type::Bool, L"1", L"Search and Navigation", L"Find", L"Search while typing", L"Finds matches as you type in the search box (Ctrl+F).", L"incremental", 0, 0, L"", 0, 1, "" },
			{ "AskBeforeReplaceInFiles", Type::Bool, L"1", L"Search and Navigation", L"Replace", L"Confirm before replacing in files", L"Asks before many files are changed.", L"confirmation", 0, 0, L"", 0, 1, "" },
			{ "DialogComboboxLimitSave", Type::Enum, L"30", L"Search and Navigation", L"History", L"Search history size", L"Number of search texts to remember.", L"recent limit", 0, 0, L"10=10|20=20|30=30|40=40", 0, 1, "" },
			{ "EnablePathNavigation", Type::Bool, L"1", L"Search and Navigation", L"Navigation", L"Navigate while typing a path", L"Shows matching folders in the path search window.", L"go to path", 0, 0, L"", 0, 1, "" },
			{ "SaveDataBookmarkWindow", Type::Bool, L"1", L"Search and Navigation", L"Bookmarks", L"Remember bookmarks", L"Keeps the content of the Bookmarks panel after you close VinaText.", L"save", 0, 0, L"", 0, 1, "" },
			{ "KeepPreviousEditorState", Type::Bool, L"1", L"Workspace", L"Documents", L"Remember the position in each file", L"Reopens a file at the line where you left it.", L"session restore caret", 0, 0, L"", 0, 1, "" },
			{ "RevealExplorerWhenSwitchFile", Type::Bool, L"0", L"Workspace", L"Document tabs", L"Show the file in Explorer when switching tabs", L"Selects the file of the active tab in File Explorer.", L"reveal tree", 0, 0, L"", 0, 1, "" },
			{ "RevealExplorerWhenDlbClkFile", Type::Bool, L"1", L"Workspace", L"Document tabs", L"Show the file in Explorer on tab double-click", L"Selects the file in File Explorer.", L"reveal tree", 0, 0, L"", 0, 1, "" },
			{ "EnablePreviewFile", Type::Bool, L"0", L"Workspace", L"File Explorer", L"Preview files", L"Opens a file in a preview when you select it.", L"tree", 0, 0, L"", 0, 1, "" },
			{ "FilePreviewSizeLimit", Type::Int, L"10000000", L"Workspace", L"File Explorer", L"Preview size limit (bytes)", L"Larger files are not previewed.", L"tree maximum", 0, 2000000000, L"", 0, 1, "EnablePreviewFile" },
			{ "UseWin10ExplorerStyle", Type::Bool, L"0", L"Workspace", L"File Explorer", L"Windows Explorer tree style", L"Uses the tree style of Windows Explorer.", L"look", 0, 0, L"", Restart, 1, "" },
			{ "ExplorerExpandLimitLevel", Type::Int, L"50", L"Workspace", L"File Explorer", L"Folder levels to expand", L"The most levels that Expand All Subfolders opens.", L"tree maximum", 1, 1000, L"", 0, 1, "" },
			{ "ExplorerHoverDetails", Type::Bool, L"1", L"Workspace", L"File Explorer", L"Show details on hover", L"When the mouse rests on a file, folder or drive, a card shows its type, size, dates and other details.", L"tooltip tree hover information card", 0, 0, L"", 0, 1, "" },
			{ "ExplorerExpandLimitFileOpen", Type::Int, L"20", L"Workspace", L"File Explorer", L"Files to open at once", L"The most files that Open All Files in Folder opens.", L"tree maximum limit", 1, 1000, L"", 0, 1, "" },
			{ "ExplorerAllowOpen", Type::Bool, L"1", L"Workspace", L"File Explorer: Allowed actions", L"Open files", L"Double-click or Enter opens the file.", L"tree double click launch", 0, 0, L"", 0, 1, "" },
			{ "ExplorerAllowRename", Type::Bool, L"1", L"Workspace", L"File Explorer: Allowed actions", L"Rename", L"Files and folders can be renamed in the tree.", L"tree edit label", 0, 0, L"", 0, 1, "" },
			{ "ExplorerAllowCreate", Type::Bool, L"1", L"Workspace", L"File Explorer: Allowed actions", L"Create files and folders", L"New files and folders can be made in the tree.", L"tree new folder file", 0, 0, L"", 0, 1, "" },
			{ "ExplorerAllowDelete", Type::Bool, L"1", L"Workspace", L"File Explorer: Allowed actions", L"Delete", L"Files and folders can be deleted from the tree.", L"tree remove", 0, 0, L"", 0, 1, "" },
			{ "ExplorerAllowDragDrop", Type::Bool, L"1", L"Workspace", L"File Explorer: Allowed actions", L"Drag and drop", L"Files and folders can be moved or copied by dragging them.", L"tree move copy", 0, 0, L"", 0, 1, "" },
			{ "ExplorerAllowProperties", Type::Bool, L"1", L"Workspace", L"File Explorer: Allowed actions", L"Show properties", L"The Windows properties of a file or folder can be opened from the tree.", L"tree details", 0, 0, L"", 0, 1, "" },
			{ "ExplorerShowFiles", Type::Bool, L"1", L"Workspace", L"File Explorer: Show", L"Files", L"When off, the tree shows folders only.", L"tree folders only", 0, 0, L"", 0, 1, "" },
			{ "ExplorerShowRootFolder", Type::Bool, L"1", L"Workspace", L"File Explorer: Show", L"Root folder", L"Shows the folder the tree starts from as its top item.", L"tree workspace top", 0, 0, L"", 0, 1, "" },
			{ "ExplorerMarkSharedFolders", Type::Bool, L"1", L"Workspace", L"File Explorer: Show", L"Mark shared folders", L"Shared folders get their own icon.", L"tree network share icon", 0, 0, L"", 0, 1, "" },
			{ "ExplorerShowDriveLabels", Type::Bool, L"1", L"Workspace", L"File Explorer: Show", L"Drive labels", L"Shows the name of each drive next to its letter.", L"tree volume name", 0, 0, L"", 0, 1, "" },
			{ "ExplorerNetworkItems", Type::Enum, L"0", L"Workspace", L"File Explorer: Show", L"Network items", L"Which items the Network part of the tree lists.", L"tree printers shares", 0, 0, L"0=All network items|1=Network shares only|2=Network printers only", 0, 1, "ExplorerShowNetwork" },
			{ "ExplorerShowDesktop", Type::Bool, L"1", L"Workspace", L"File Explorer: Top-level items", L"Desktop", L"", L"tree system shortcut", 0, 0, L"", 0, 1, "" },
			{ "ExplorerShowMyComputer", Type::Bool, L"1", L"Workspace", L"File Explorer: Top-level items", L"This PC (drives)", L"", L"tree my computer system", 0, 0, L"", 0, 1, "" },
			{ "ExplorerShowMyDocuments", Type::Bool, L"1", L"Workspace", L"File Explorer: Top-level items", L"Documents", L"", L"tree my documents system", 0, 0, L"", 0, 1, "" },
			{ "ExplorerShowUserFolder", Type::Bool, L"1", L"Workspace", L"File Explorer: Top-level items", L"Your user folder", L"", L"tree home profile system", 0, 0, L"", 0, 1, "" },
			{ "ExplorerShowNetwork", Type::Bool, L"0", L"Workspace", L"File Explorer: Top-level items", L"Network", L"Browsing a large network can be slow.", L"tree computers shares system", 0, 0, L"", 0, 1, "" },
			{ "ExplorerHideRemovableDrives", Type::Bool, L"0", L"Workspace", L"File Explorer: Hide drives", L"Removable drives", L"USB drives and memory cards.", L"tree usb", 0, 0, L"", 0, 1, "" },
			{ "ExplorerHideFixedDrives", Type::Bool, L"0", L"Workspace", L"File Explorer: Hide drives", L"Fixed drives", L"Hard disks inside the computer.", L"tree disk", 0, 0, L"", 0, 1, "" },
			{ "ExplorerHideNetworkDrives", Type::Bool, L"0", L"Workspace", L"File Explorer: Hide drives", L"Network drives", L"", L"tree mapped remote", 0, 0, L"", 0, 1, "" },
			{ "ExplorerHideCDDrives", Type::Bool, L"1", L"Workspace", L"File Explorer: Hide drives", L"CD and DVD drives", L"", L"tree cdrom optical", 0, 0, L"", 0, 1, "" },
			{ "ExplorerHideRAMDisks", Type::Bool, L"0", L"Workspace", L"File Explorer: Hide drives", L"RAM disks", L"", L"tree memory", 0, 0, L"", 0, 1, "" },
			{ "ExplorerHideFileHidden", Type::Bool, L"0", L"Workspace", L"File Explorer: Hide files", L"Hidden files", L"", L"tree attribute hidden", 0, 0, L"", 0, 1, "" },
			{ "ExplorerHideFileSystem", Type::Bool, L"1", L"Workspace", L"File Explorer: Hide files", L"System files", L"", L"tree attribute system", 0, 0, L"", 0, 1, "" },
			{ "ExplorerHideFileTemporary", Type::Bool, L"0", L"Workspace", L"File Explorer: Hide files", L"Temporary files", L"", L"tree attribute temporary", 0, 0, L"", 0, 1, "" },
			{ "ExplorerHideFileOffline", Type::Bool, L"1", L"Workspace", L"File Explorer: Hide files", L"Offline files", L"", L"tree attribute offline", 0, 0, L"", 0, 1, "" },
			{ "ExplorerHideFileReadOnly", Type::Bool, L"0", L"Workspace", L"File Explorer: Hide files", L"Read-only files", L"", L"tree attribute readonly", 0, 0, L"", 0, 1, "" },
			{ "ExplorerHideFileArchive", Type::Bool, L"0", L"Workspace", L"File Explorer: Hide files", L"Ready for archiving files", L"", L"tree attribute archive", 0, 0, L"", 0, 1, "" },
			{ "ExplorerHideFileCompressed", Type::Bool, L"0", L"Workspace", L"File Explorer: Hide files", L"Compressed files", L"", L"tree attribute compressed", 0, 0, L"", 0, 1, "" },
			{ "ExplorerHideFileEncrypted", Type::Bool, L"0", L"Workspace", L"File Explorer: Hide files", L"Encrypted files", L"", L"tree attribute encrypted", 0, 0, L"", 0, 1, "" },
			{ "ExplorerHideFileReparsePoint", Type::Bool, L"0", L"Workspace", L"File Explorer: Hide files", L"Links (reparse points) files", L"", L"tree attribute reparsepoint", 0, 0, L"", 0, 1, "" },
			{ "ExplorerHideFileSparse", Type::Bool, L"0", L"Workspace", L"File Explorer: Hide files", L"Sparse files", L"", L"tree attribute sparse", 0, 0, L"", 0, 1, "" },
			{ "ExplorerHideFolderHidden", Type::Bool, L"0", L"Workspace", L"File Explorer: Hide folders", L"Hidden folders", L"", L"tree attribute hidden", 0, 0, L"", 0, 1, "" },
			{ "ExplorerHideFolderSystem", Type::Bool, L"1", L"Workspace", L"File Explorer: Hide folders", L"System folders", L"", L"tree attribute system", 0, 0, L"", 0, 1, "" },
			{ "ExplorerHideFolderTemporary", Type::Bool, L"0", L"Workspace", L"File Explorer: Hide folders", L"Temporary folders", L"", L"tree attribute temporary", 0, 0, L"", 0, 1, "" },
			{ "ExplorerHideFolderOffline", Type::Bool, L"1", L"Workspace", L"File Explorer: Hide folders", L"Offline folders", L"", L"tree attribute offline", 0, 0, L"", 0, 1, "" },
			{ "ExplorerHideFolderReadOnly", Type::Bool, L"0", L"Workspace", L"File Explorer: Hide folders", L"Read-only folders", L"", L"tree attribute readonly", 0, 0, L"", 0, 1, "" },
			{ "ExplorerHideFolderArchive", Type::Bool, L"0", L"Workspace", L"File Explorer: Hide folders", L"Ready for archiving folders", L"", L"tree attribute archive", 0, 0, L"", 0, 1, "" },
			{ "ExplorerHideFolderCompressed", Type::Bool, L"0", L"Workspace", L"File Explorer: Hide folders", L"Compressed folders", L"", L"tree attribute compressed", 0, 0, L"", 0, 1, "" },
			{ "ExplorerHideFolderEncrypted", Type::Bool, L"0", L"Workspace", L"File Explorer: Hide folders", L"Encrypted folders", L"", L"tree attribute encrypted", 0, 0, L"", 0, 1, "" },
			{ "ExplorerHideFolderReparsePoint", Type::Bool, L"0", L"Workspace", L"File Explorer: Hide folders", L"Links (reparse points) folders", L"", L"tree attribute reparsepoint", 0, 0, L"", 0, 1, "" },
			{ "ExplorerHideFolderSparse", Type::Bool, L"0", L"Workspace", L"File Explorer: Hide folders", L"Sparse folders", L"", L"tree attribute sparse", 0, 0, L"", 0, 1, "" },
			{ "DefaultToolbarTerminal", Type::Enum, L"0", L"Viewers and Tools", L"Terminal", L"Default terminal", L"The terminal opened from the toolbar.", L"console shell cmd", 0, 0, L"0=Command Prompt|1=PowerShell|2=Windows Subsystem for Linux (WSL)", 0, 1, "" },
			{ "TerminalScrollbackLines", Type::Int, L"10000", L"Viewers and Tools", L"Terminal", L"Scrollback lines", L"Output lines a terminal tab keeps above the screen. 0 keeps none.", L"history buffer console", 0, 100000, L"", 0, 1, "" },
			{ "PdfDefaultZoom", Type::Enum, L"0", L"Viewers and Tools", L"PDF viewer", L"Default PDF zoom", L"The zoom of a PDF file when it opens.", L"scale", 0, 0, L"0=Fit width|1=Fit page|2=Actual size", 0, 1, "" },
			{ "PdfShowSidebar", Type::Bool, L"1", L"Viewers and Tools", L"PDF viewer", L"Show the PDF sidebar", L"Shows thumbnails and bookmarks.", L"panel", 0, 0, L"", 0, 1, "" },
			{ "PdfPageSpacing", Type::Int, L"12", L"Viewers and Tools", L"PDF viewer", L"Space between PDF pages", L"In pixels.", L"gap", 0, 64, L"", 0, 1, "" },
			{ "PdfViewerWheelScrollFactor", Type::Double, L"0.08", L"Viewers and Tools", L"PDF viewer", L"PDF scroll speed", L"Higher values scroll faster with the mouse wheel.", L"mouse", 0.001, 0.1, L"", 0, 100, "" },
			{ "PdfSearchMatchCase", Type::Bool, L"0", L"Viewers and Tools", L"PDF viewer", L"Match case in PDF search", L"The state of Match Case when you open the search.", L"find", 0, 0, L"", 0, 1, "" },
			{ "OfficeOpenInViewer", Type::Bool, L"1", L"Office Viewer", L"General", L"Open Word, Excel and PowerPoint files in VinaText", L"Shows .docx, .xlsx and .pptx files read-only in a tab. Windows file associations are not changed.", L"docx xlsx pptx office document", 0, 0, L"", 0, 1, "" },
			{ "OfficeMaxFileSizeMB", Type::Int, L"256", L"Office Viewer", L"General", L"Largest document to open (MB)", L"Larger files are not opened.", L"limit size", 1, 512, L"", 0, 1, "OfficeOpenInViewer" },
			{ "OfficeLargeFileMB", Type::Int, L"50", L"Office Viewer", L"General", L"Large document notice (MB)", L"A notice tells that some actions on documents above this size can take a moment.", L"warning size", 1, 512, L"", 0, 1, "OfficeOpenInViewer" },
			{ "OfficeCacheMB", Type::Int, L"128", L"Office Viewer", L"General", L"Memory for slide thumbnails (MB)", L"Thumbnails beyond this are drawn again when you scroll to them.", L"cache memory", 16, 1024, L"", 0, 1, "OfficeOpenInViewer" },
			{ "OfficeWordZoom", Type::Int, L"100", L"Office Viewer", L"Word documents", L"Zoom (percent)", L"The zoom of a Word document when it opens.", L"scale docx", 50, 300, L"", 0, 1, "OfficeOpenInViewer" },
			{ "OfficeExcelZoom", Type::Int, L"100", L"Office Viewer", L"Excel workbooks", L"Zoom (percent)", L"The zoom of a workbook when it opens.", L"scale xlsx", 50, 400, L"", 0, 1, "OfficeOpenInViewer" },
			{ "OfficeShowFormulaBar", Type::Bool, L"1", L"Office Viewer", L"Excel workbooks", L"Show the formula bar", L"The address and the formula or value of the selected cell.", L"xlsx cell", 0, 0, L"", 0, 1, "OfficeOpenInViewer" },
			{ "OfficeShowGridLines", Type::Bool, L"1", L"Office Viewer", L"Excel workbooks", L"Show grid lines", L"Sheets saved without grid lines are shown without them.", L"xlsx lines", 0, 0, L"", 0, 1, "OfficeOpenInViewer" },
			{ "OfficeShowThumbnails", Type::Bool, L"1", L"Office Viewer", L"PowerPoint presentations", L"Show slide thumbnails", L"", L"pptx sidebar", 0, 0, L"", 0, 1, "OfficeOpenInViewer" },
			{ "OfficeShowNotes", Type::Bool, L"0", L"Office Viewer", L"PowerPoint presentations", L"Show speaker notes", L"", L"pptx notes", 0, 0, L"", 0, 1, "OfficeOpenInViewer" },
			{ "ArchiveOpenInViewer", Type::Bool, L"1", L"Archive Viewer", L"General", L"Open ZIP, RAR and 7z files in VinaText", L"Shows the files in an archive read-only in a tab. Windows file associations are not changed.", L"zip rar 7z open compressed", 0, 0, L"", 0, 1, "" },
			{ "ArchiveShowTree", Type::Bool, L"1", L"Archive Viewer", L"View", L"Show the folder tree", L"", L"sidebar folders", 0, 0, L"", 0, 1, "ArchiveOpenInViewer" },
			{ "ArchiveShowPreview", Type::Bool, L"1", L"Archive Viewer", L"View", L"Show the preview pane", L"Text and images of the selected entry. Only that entry is decompressed.", L"content", 0, 0, L"", 0, 1, "ArchiveOpenInViewer" },
			{ "ArchiveSortColumn", Type::Enum, L"0", L"Archive Viewer", L"View", L"Sort by", L"The order when an archive opens.", L"order column", 0, 0, L"0=Name|1=Type|2=Size|3=Compressed size|4=Saved|5=Modified|6=Attributes|7=Encrypted|8=CRC-32", 0, 1, "ArchiveOpenInViewer" },
			{ "ArchiveSortDescending", Type::Bool, L"0", L"Archive Viewer", L"View", L"Sort in descending order", L"", L"order reverse", 0, 0, L"", 0, 1, "ArchiveOpenInViewer" },
			{ "ArchiveShowHidden", Type::Bool, L"1", L"Archive Viewer", L"View", L"Show hidden entries", L"Entries that the archive marks as hidden or as system files.", L"system dot", 0, 0, L"", 0, 1, "ArchiveOpenInViewer" },
			{ "ArchiveShowCompressed", Type::Bool, L"1", L"Archive Viewer", L"View", L"Show the compressed size", L"", L"column packed", 0, 0, L"", 0, 1, "ArchiveOpenInViewer" },
			{ "ArchiveShowRatio", Type::Bool, L"1", L"Archive Viewer", L"View", L"Show how much space is saved", L"", L"column ratio percent", 0, 0, L"", 0, 1, "ArchiveOpenInViewer" },
			{ "ArchiveRestoreFolder", Type::Bool, L"1", L"Archive Viewer", L"View", L"Return to the last folder", L"When an archive is opened again while VinaText runs. The folder is not saved on the disk.", L"remember", 0, 0, L"", 0, 1, "ArchiveOpenInViewer" },
			{ "ArchiveMaxPreviewMB", Type::Int, L"64", L"Archive Viewer", L"Limits", L"Largest entry to open (MB)", L"Larger entries are not decompressed. Audio and video have their own limit.", L"size memory", 1, 1024, L"", 0, 1, "ArchiveOpenInViewer" },
			{ "ArchiveMaxMediaMB", Type::Int, L"1024", L"Archive Viewer", L"Limits", L"Largest audio or video entry (MB)", L"They are decompressed to a private temporary file that is deleted when the tab is closed.", L"size disk temporary", 1, 8192, L"", 0, 1, "ArchiveOpenInViewer" },
			{ "ArchiveNestedDepth", Type::Int, L"3", L"Archive Viewer", L"Limits", L"Archives inside archives", L"How many levels can be opened. 0 does not open archives inside an archive.", L"nested depth", 0, 5, L"", 0, 1, "ArchiveOpenInViewer" },
			{ "ArchiveLargeEntries", Type::Int, L"100000", L"Archive Viewer", L"Limits", L"Large archive notice (entries)", L"A notice tells that some actions on archives with more entries can take a moment. 0 turns it off.", L"warning count", 0, 5000000, L"", 0, 1, "ArchiveOpenInViewer" },
			{ "ArchiveMemoryCacheMB", Type::Int, L"128", L"Archive Viewer", L"Temporary data", L"Memory for recently opened entries (MB)", L"Going back to an entry does not decompress it again. Encrypted entries are never kept.", L"cache", 0, 1024, L"", 0, 1, "ArchiveOpenInViewer" },
			{ "ArchiveDiskCacheMB", Type::Int, L"1024", L"Archive Viewer", L"Temporary data", L"Disk space for recent audio and video (MB)", L"Deleted when VinaText closes.", L"cache temporary", 0, 16384, L"", 0, 1, "ArchiveOpenInViewer" },
			{ "PromptFormat", Type::Enum, L"0", L"Prompt Studio", L"Output", L"Format of blank prompts", L"Templates have their own. It can be changed above the preview of every prompt.", L"markdown json text export", 0, 0, L"0=Markdown|1=JSON|2=Plain text", 0, 1, "" },
			{ "PromptConfirmProblems", Type::Bool, L"1", L"Prompt Studio", L"Output", L"Ask before copying or exporting a prompt with errors", L"Also when the prompt may contain passwords, keys or other sensitive data.", L"confirm validation warning", 0, 0, L"", 0, 1, "" },
			{ "PromptShowPreview", Type::Bool, L"1", L"Prompt Studio", L"View", L"Show the preview of the finished prompt", L"", L"panel", 0, 0, L"", 0, 1, "" },
			{ "PromptSectionsWidth", Type::Int, L"230", L"Prompt Studio", L"View", L"Width of the section list (pixels)", L"", L"panel size", 140, 600, L"", 0, 1, "" },
			{ "PromptPreviewWidth", Type::Int, L"460", L"Prompt Studio", L"View", L"Width of the preview (pixels)", L"", L"panel size", 140, 2000, L"", 0, 1, "PromptShowPreview" },
			{ "PromptMaxTokens", Type::Int, L"100000", L"Prompt Studio", L"Size and context", L"New prompts: warn above this number of tokens", L"VinaText estimates the number; a model counts in its own way. Nothing is cut. 0 turns the warning off.", L"limit budget length", 0, 10000000, L"", 0, 1, "" },
			{ "PromptMaxKB", Type::Int, L"1024", L"Prompt Studio", L"Size and context", L"New prompts: warn above this size (KB)", L"Nothing is cut. 0 turns the warning off.", L"limit file", 0, 1048576, L"", 0, 1, "" },
			{ "PromptFileMB", Type::Int, L"20", L"Prompt Studio", L"Size and context", L"Largest context file (MB)", L"Larger files are not read. The prompt shows an error for them.", L"limit", 1, 200, L"", 0, 1, "" },
			{ "PromptRedact", Type::Bool, L"0", L"Prompt Studio", L"Size and context", L"New prompts: replace sensitive data in the context", L"Keys, passwords, card numbers and e-mail addresses in known forms. Files are not changed. Check the result yourself.", L"redact secret password privacy", 0, 0, L"", 0, 1, "" },
			{ "MarkdownLivePreview", Type::Bool, L"1", L"Markdown", L"General", L"Update the preview while typing", L"When off, the preview changes when you save or press F5.", L"live refresh", 0, 0, L"", 0, 1, "" },
			{ "MarkdownPreviewDelay", Type::Int, L"250", L"Markdown", L"General", L"Update delay (ms)", L"How long the preview waits after the last change.", L"debounce live", 50, 3000, L"", 0, 1, "MarkdownLivePreview" },
			{ "MarkdownSyncScroll", Type::Bool, L"1", L"Markdown", L"General", L"Synchronize scrolling", L"The preview follows the part of the source you scroll to.", L"scroll sync", 0, 0, L"", 0, 1, "" },
			{ "MarkdownFontFamily", Type::Font, L"Segoe UI", L"Markdown", L"Appearance", L"Text font", L"The font of the preview text.", L"typeface", 0, 0, L"", 0, 1, "" },
			{ "MarkdownFontSize", Type::Int, L"16", L"Markdown", L"Appearance", L"Text size (pixels)", L"", L"font", 8, 48, L"", 0, 1, "" },
			{ "MarkdownCodeFontFamily", Type::Font, L"Cascadia Mono", L"Markdown", L"Appearance", L"Code font", L"The font of code blocks and inline code.", L"monospace typeface", 0, 0, L"", 0, 1, "" },
			{ "MarkdownCodeFontSize", Type::Int, L"14", L"Markdown", L"Appearance", L"Code size (pixels)", L"", L"font", 8, 48, L"", 0, 1, "" },
			{ "MarkdownLineHeight", Type::Int, L"160", L"Markdown", L"Appearance", L"Line height (percent)", L"", L"spacing", 100, 300, L"", 0, 1, "" },
			{ "MarkdownMaxWidth", Type::Int, L"980", L"Markdown", L"Appearance", L"Maximum text width (pixels)", L"0 uses the whole width of the window.", L"column", 0, 4000, L"", 0, 1, "" },
			{ "MarkdownTables", Type::Bool, L"1", L"Markdown", L"Rendering", L"Tables", L"GitHub tables.", L"gfm", 0, 0, L"", 0, 1, "" },
			{ "MarkdownStrikethrough", Type::Bool, L"1", L"Markdown", L"Rendering", L"Strikethrough", L"~~text~~", L"gfm", 0, 0, L"", 0, 1, "" },
			{ "MarkdownTaskLists", Type::Bool, L"1", L"Markdown", L"Rendering", L"Task lists", L"- [ ] and - [x] items.", L"gfm checkbox", 0, 0, L"", 0, 1, "" },
			{ "MarkdownAutolinks", Type::Bool, L"1", L"Markdown", L"Rendering", L"Link web and email addresses", L"www.example.com and name@example.com become links.", L"gfm autolink", 0, 0, L"", 0, 1, "" },
			{ "MarkdownAlerts", Type::Bool, L"1", L"Markdown", L"Rendering", L"Alerts", L"> [!NOTE], > [!WARNING] and the other GitHub alerts.", L"gfm callout admonition", 0, 0, L"", 0, 1, "" },
			{ "MarkdownHighlightCode", Type::Bool, L"1", L"Markdown", L"Rendering", L"Highlight code blocks", L"Uses the syntax colors of the editor.", L"syntax", 0, 0, L"", 0, 1, "" },
			{ "MarkdownAllowRawHtml", Type::Bool, L"0", L"Markdown", L"Security", L"Show HTML written in the document", L"Safe tags only: scripts, forms, frames and event attributes are always removed. When off, HTML is shown as text.", L"raw html tags", 0, 0, L"", 0, 1, "" },
			{ "MarkdownAllowRemoteImages", Type::Bool, L"0", L"Markdown", L"Security", L"Load images from the internet", L"Remote images can tell their server that you opened the document. When off, they are shown as links.", L"remote tracking privacy", 0, 0, L"", 0, 1, "" },
			{ "MarkdownLocalResources", Type::Enum, L"0", L"Markdown", L"Security", L"Local images", L"Which image files on this computer the preview may show. Network folders are never used.", L"files privacy", 0, 0, L"0=The folder of the document and its subfolders|1=Any folder on this computer|2=None", 0, 1, "" },
			{ "CompareLayout", Type::Enum, L"0", L"Text Compare", L"View", L"Default view", L"How new comparisons show the two texts. The toolbar of a comparison switches it.", L"side by side unified inline", 0, 0, L"0=Side by side|1=Unified (one pane with - and + lines)", 0, 1, "" },
			{ "CompareUnchanged", Type::Enum, L"1", L"Text Compare", L"View", L"Unchanged lines", L"What new comparisons show of the lines that did not change. Collapsed sections expand with a double-click.", L"collapse context fold hide", 0, 0, L"0=Show all lines|1=Show changes with context|2=Show changes only", 0, 1, "" },
			{ "CompareContextLines", Type::Int, L"3", L"Text Compare", L"View", L"Context lines", L"Unchanged lines shown above and below each difference.", L"context collapse", 0, 99, L"", 0, 1, "" },
			{ "CompareOverview", Type::Bool, L"1", L"Text Compare", L"View", L"Show the difference ruler", L"A strip at the right that shows where the differences are. Click it to scroll there.", L"overview minimap ruler", 0, 0, L"", 0, 1, "" },
			{ "CompareSyntax", Type::Bool, L"1", L"Text Compare", L"View", L"Syntax highlighting", L"Colors the text as the editor does. Files larger than the large file threshold are shown without it.", L"syntax colors lexer", 0, 0, L"", 0, 1, "" },
			{ "CompareAutoRefresh", Type::Bool, L"0", L"Text Compare", L"View", L"Compare again when a source changes", L"When off, a comparison is a snapshot: it says that a source changed, and Refresh (F5) compares again.", L"refresh outdated snapshot live", 0, 0, L"", 0, 1, "" },
			{ "CompareInline", Type::Enum, L"0", L"Text Compare", L"Comparison", L"Changes within lines", L"What is highlighted in a modified line.", L"inline word character intraline", 0, 0, L"0=Changed words|1=Changed characters|2=Off (whole lines only)", 0, 1, "" },
			{ "CompareAlgorithm", Type::Enum, L"0", L"Text Compare", L"Comparison", L"Line alignment", L"Patience aligns lines that occur once in each text first (functions, headings stay together), then uses Myers in between. Myers alone finds the fewest changed lines.", L"diff algorithm myers patience histogram", 0, 0, L"0=Patience, then Myers|1=Myers", 0, 1, "" },
			{ "CompareIgnoreLeading", Type::Bool, L"0", L"Text Compare", L"Default options", L"Ignore leading whitespace", L"Indentation is not compared.", L"whitespace indent", 0, 0, L"", 0, 1, "" },
			{ "CompareIgnoreTrailing", Type::Bool, L"0", L"Text Compare", L"Default options", L"Ignore trailing whitespace", L"Spaces and tabs at the end of lines are not compared.", L"whitespace", 0, 0, L"", 0, 1, "" },
			{ "CompareIgnoreWsChanges", Type::Bool, L"0", L"Text Compare", L"Default options", L"Ignore whitespace changes", L"Any run of spaces and tabs equals any other, and trailing whitespace is ignored (as git diff -b).", L"whitespace amount", 0, 0, L"", 0, 1, "" },
			{ "CompareIgnoreAllWs", Type::Bool, L"0", L"Text Compare", L"Default options", L"Ignore all whitespace", L"Spaces and tabs are not compared at all (as git diff -w).", L"whitespace", 0, 0, L"", 0, 1, "" },
			{ "CompareIgnoreBlank", Type::Bool, L"0", L"Text Compare", L"Default options", L"Ignore blank lines", L"Empty and whitespace-only lines never make a difference.", L"empty lines", 0, 0, L"", 0, 1, "" },
			{ "CompareIgnoreCase", Type::Bool, L"0", L"Text Compare", L"Default options", L"Ignore case", L"Uppercase and lowercase letters are equal.", L"case sensitive", 0, 0, L"", 0, 1, "" },
			{ "CompareIgnoreEol", Type::Bool, L"0", L"Text Compare", L"Default options", L"Ignore line endings", L"CR LF, LF, CR and a missing final line ending are equal.", L"crlf lf eol newline", 0, 0, L"", 0, 1, "" },
			{ "CompareMaxFileMB", Type::Int, L"64", L"Text Compare", L"Limits", L"Largest file to compare (MB)", L"Larger files are not read.", L"size limit memory", 1, 1024, L"", 0, 1, "" },
			{ "ImageDefaultZoom", Type::Enum, L"0", L"Viewers and Tools", L"Image viewer", L"Default image zoom", L"The zoom of an image when it opens.", L"scale", 0, 0, L"0=Fit window (small images at 100%)|1=Fit window|2=Actual size (100%)", 0, 1, "" },
			{ "ImageRememberZoom", Type::Bool, L"0", L"Viewers and Tools", L"Image viewer", L"Keep the zoom for the next image", L"Keeps zoom and position when you move to another image.", L"", 0, 0, L"", 0, 1, "" },
			{ "ImageSortOrder", Type::Enum, L"0", L"Viewers and Tools", L"Image viewer", L"Sort images by", L"The order of images in a folder.", L"", 0, 0, L"0=Name|1=Date modified|2=Date created|3=Size|4=Type", 0, 1, "" },
			{ "ImageSortDescending", Type::Bool, L"0", L"Viewers and Tools", L"Image viewer", L"Reverse image order", L"Sorts images from last to first.", L"descending", 0, 0, L"", 0, 1, "" },
			{ "ImageMouseWheel", Type::Enum, L"0", L"Viewers and Tools", L"Image viewer", L"Mouse wheel in images", L"Ctrl+wheel always zooms.", L"scroll", 0, 0, L"0=Zoom|1=Previous or next image", 0, 1, "" },
			{ "ImageBackground", Type::Enum, L"0", L"Viewers and Tools", L"Image viewer", L"Image background", L"The area around the image.", L"color", 0, 0, L"0=Theme|1=Dark|2=Light|3=Gray|4=Custom color", 0, 1, "" },
			{ "ImageBackgroundColor", Type::ColorInt, L"2105376", L"Viewers and Tools", L"Image viewer", L"Custom image background", L"Used when the background is Custom color.", L"color", 0, 0, L"", 0, 1, "" },
			{ "ImageCheckerboard", Type::Bool, L"1", L"Viewers and Tools", L"Image viewer", L"Checkerboard behind transparent images", L"Shows which parts are transparent.", L"alpha", 0, 0, L"", 0, 1, "" },
			{ "ImageShowFilmstrip", Type::Bool, L"1", L"Viewers and Tools", L"Image viewer", L"Show the filmstrip", L"Shows small pictures of the images in the folder.", L"thumbnails", 0, 0, L"", 0, 1, "" },
			{ "ImageThumbnailSize", Type::Int, L"64", L"Viewers and Tools", L"Image viewer", L"Filmstrip picture size", L"Height in pixels.", L"thumbnails", 40, 160, L"", Slider, 1, "" },
			{ "ImageShowInfoPanel", Type::Bool, L"0", L"Viewers and Tools", L"Image viewer", L"Show image information", L"Shows the information panel.", L"metadata exif", 0, 0, L"", 0, 1, "" },
			{ "ImageShowZoomText", Type::Bool, L"1", L"Viewers and Tools", L"Image viewer", L"Show the zoom percentage", L"Shows the zoom over the image for a moment.", L"", 0, 0, L"", 0, 1, "" },
			{ "ImageScalingQuality", Type::Enum, L"0", L"Viewers and Tools", L"Image viewer", L"Scaling quality", L"How images are enlarged and reduced.", L"interpolation smooth", 0, 0, L"0=High quality|1=Linear|2=Nearest neighbor (pixel art)", 0, 1, "" },
			{ "ImageShowPixels", Type::Bool, L"1", L"Viewers and Tools", L"Image viewer", L"Show pixels from 400%", L"Shows sharp pixels when you zoom in far.", L"pixel art", 0, 0, L"", 0, 1, "" },
			{ "ImageSlideshowInterval", Type::Int, L"3", L"Viewers and Tools", L"Image slideshow", L"Slideshow interval (seconds)", L"How long each image is shown.", L"time", 1, 60, L"", 0, 1, "" },
			{ "ImageSlideshowRandom", Type::Bool, L"0", L"Viewers and Tools", L"Image slideshow", L"Random slideshow order", L"Shows images in random order.", L"shuffle", 0, 0, L"", 0, 1, "" },
			{ "ImageSlideshowLoop", Type::Bool, L"1", L"Viewers and Tools", L"Image slideshow", L"Repeat the slideshow", L"Starts again after the last image.", L"loop", 0, 0, L"", 0, 1, "" },
			{ "ImageSlideshowFullscreen", Type::Bool, L"1", L"Viewers and Tools", L"Image slideshow", L"Full screen slideshow", L"Shows the slideshow on the full screen.", L"", 0, 0, L"", 0, 1, "" },
			{ "ImageDefaultSaveFormat", Type::Enum, L"0", L"Viewers and Tools", L"Image editing", L"Fallback image format", L"Used when the original format cannot be saved.", L"save", 0, 0, L"0=PNG|1=JPEG|2=BMP|3=TIFF", 0, 1, "" },
			{ "ImageJpegQuality", Type::Int, L"90", L"Viewers and Tools", L"Image editing", L"JPEG quality", L"Higher values give better images and larger files.", L"save compression", 1, 100, L"", Slider, 1, "" },
			{ "ImagePreserveMetadata", Type::Bool, L"1", L"Viewers and Tools", L"Image editing", L"Keep camera information", L"Keeps EXIF and GPS data when you save. Turn off for privacy.", L"metadata", 0, 0, L"", 0, 1, "" },
			{ "ImageConfirmDelete", Type::Bool, L"1", L"Viewers and Tools", L"Image files", L"Confirm before deleting an image", L"", L"confirmation", 0, 0, L"", 0, 1, "" },
			{ "ImagePreferRecycleBin", Type::Bool, L"1", L"Viewers and Tools", L"Image files", L"Delete images to the Recycle Bin", L"When off, images are deleted permanently after a confirmation.", L"", 0, 0, L"", 0, 1, "" },
			{ "ImageAutoReload", Type::Bool, L"1", L"Viewers and Tools", L"Image files", L"Reload images changed by other programs", L"Images with unsaved edits are never reloaded without asking.", L"external", 0, 0, L"", 0, 1, "" },
			{ "OutputLevelFilter", Type::Enum, L"2", L"Viewers and Tools", L"Output panel", L"Messages to show", L"The least important messages shown in the Output panel.", L"log level filter", 0, 0, L"0=All levels|1=Debug and above|2=Information and above|3=Warnings and errors|4=Errors only|5=Critical only", 0, 1, "" },
			{ "OutputShowTime", Type::Bool, L"1", L"Viewers and Tools", L"Output panel", L"Show the time column", L"", L"log", 0, 0, L"", 0, 1, "" },
			{ "OutputShowComponent", Type::Bool, L"1", L"Viewers and Tools", L"Output panel", L"Show the component column", L"", L"log", 0, 0, L"", 0, 1, "" },
			{ "OutputShowThread", Type::Bool, L"0", L"Viewers and Tools", L"Output panel", L"Show the thread column", L"", L"log", 0, 0, L"", 0, 1, "" },
			{ "OutputAutoScroll", Type::Bool, L"1", L"Viewers and Tools", L"Output panel", L"Scroll to new messages", L"", L"log", 0, 0, L"", 0, 1, "" },
			{ "AutoSaveFileWhenCloseApp", Type::Bool, L"1", L"Backup and Recovery", L"Closing VinaText", L"Remember unsaved changes when VinaText closes", L"VinaText closes without asking and reopens your unsaved documents, changes included, the next time it starts. Your files change only when you save them. When off, VinaText asks whether to save.", L"auto save session snapshot backup recovery notepad++", 0, 0, L"", 0, 1, "" },
			{ "ImageBackupBeforeOverwrite", Type::Bool, L"0", L"Backup and Recovery", L"Images", L"Keep a .bak copy before overwriting an image", L"Writes a copy of the old image next to the new one.", L"", 0, 0, L"", 0, 1, "" },
			{ "SnapshotIntervalSeconds", Type::Int, L"7", L"Backup and Recovery", L"Closing VinaText", L"Back up unsaved changes every (seconds)", L"Also keeps your unsaved changes if VinaText or Windows stops unexpectedly. 0 keeps them only when VinaText closes.", L"auto save periodic backup crash recovery interval", 0, 3600, L"", 0, 1, "AutoSaveFileWhenCloseApp" },
			{ "CheckFileSizeBeforeOpen", Type::Bool, L"1", L"Performance", L"Large files", L"Open big files in large file mode", L"Turns off highlighting and wrapping so big files stay fast.", L"speed", 0, 0, L"", 0, 1, "" },
			{ "LargeFileThresholdMB", Type::Int, L"64", L"Performance", L"Large files", L"Large file size (MB)", L"Files of this size or more use large file mode. Higher values keep more features but are slower.", L"threshold limit", 1, 1900, L"", 0, 1, "CheckFileSizeBeforeOpen" },
			{ "MaxMultipleSelections", Type::Int, L"10000", L"Performance", L"Editor", L"Maximum number of cursors", L"Higher values can make the editor slow.", L"multi selection limit", 100, 1000000, L"", 0, 1, "" },
			{ "PdfPrefetch", Type::Bool, L"1", L"Performance", L"PDF viewer", L"Prepare nearby PDF pages", L"Faster scrolling, uses more processor time.", L"prefetch background", 0, 0, L"", 0, 1, "" },
			{ "PdfPageCacheMB", Type::Int, L"128", L"Performance", L"PDF viewer", L"PDF page memory (MB)", L"Higher values make scrolling back faster but use more memory.", L"cache", 16, 2048, L"", 0, 1, "" },
			{ "PdfThumbnailCacheMB", Type::Int, L"32", L"Performance", L"PDF viewer", L"PDF thumbnail memory (MB)", L"", L"cache", 4, 512, L"", 0, 1, "" },
			{ "ImagePrefetch", Type::Bool, L"1", L"Performance", L"Image viewer", L"Prepare the next and previous images", L"Faster browsing, uses more processor time.", L"prefetch background", 0, 0, L"", 0, 1, "" },
			{ "ImageMaxDecodeMB", Type::Int, L"1024", L"Performance", L"Image viewer", L"Maximum memory for one image (MB)", L"Larger images are opened smaller and read-only.", L"limit", 128, 8192, L"", 0, 1, "" },
			{ "ImageCacheMB", Type::Int, L"256", L"Performance", L"Image viewer", L"Image memory (MB)", L"Higher values make browsing faster but use more memory.", L"cache", 32, 4096, L"", 0, 1, "" },
			{ "ImageThumbnailCacheMB", Type::Int, L"48", L"Performance", L"Image viewer", L"Image thumbnail memory (MB)", L"", L"cache", 8, 1024, L"", 0, 1, "" },
			{ "ImageUndoMemoryMB", Type::Int, L"512", L"Performance", L"Image viewer", L"Image undo memory (MB)", L"The most memory used by the edit history of one image.", L"history", 64, 8192, L"", 0, 1, "" },
			{ "UseInstallPathAsAppDataPath", Type::Bool, L"1", L"Advanced", L"Settings storage", L"Keep settings in the program folder", L"An existing AppData folder in the program folder is used until you delete it.", L"portable location", 0, 0, L"", Restart|Machine, 1, "" },
			{ "LogToFile", Type::Bool, L"1", L"Advanced", L"Diagnostic log", L"Write log files", L"Log files stay on this computer. Nothing is sent.", L"debug", 0, 0, L"", 0, 1, "" },
			{ "LogFileLevel", Type::Enum, L"2", L"Advanced", L"Diagnostic log", L"Log file detail", L"The least important messages written to the file.", L"level verbosity", 0, 0, L"0=Trace and above|1=Debug and above|2=Information and above|3=Warnings and errors|4=Errors only|5=Critical only", 0, 1, "LogToFile" },
			{ "LogDirectory", Type::Folder, L"", L"Advanced", L"Diagnostic log", L"Log folder", L"Leave empty to use the default folder.", L"path location", 0, 0, L"", Machine, 1, "LogToFile" },
			{ "LogFileMB", Type::Int, L"10", L"Advanced", L"Diagnostic log", L"Maximum log file size (MB)", L"", L"rotation", 1, 200, L"", 0, 1, "LogToFile" },
			{ "LogFileCount", Type::Int, L"5", L"Advanced", L"Diagnostic log", L"Log files to keep", L"", L"rotation", 1, 50, L"", 0, 1, "LogToFile" },
			{ "LogRetentionDays", Type::Int, L"30", L"Advanced", L"Diagnostic log", L"Delete logs older than (days)", L"0 means never.", L"retention", 0, 3650, L"", 0, 1, "LogToFile" },
			{ "LogHistoryRecords", Type::Int, L"10000", L"Advanced", L"Diagnostic log", L"Messages kept in memory", L"Higher values use more memory.", L"history output", 1000, 200000, L"", 0, 1, "" },
			{ "LogDebug", Type::Bool, L"0", L"Advanced", L"Troubleshooting", L"Record debug messages", L"More detail for finding problems.", L"diagnostics", 0, 0, L"", 0, 1, "" },
			{ "LogTrace", Type::Bool, L"0", L"Advanced", L"Troubleshooting", L"Record trace messages", L"The most detail. VinaText can become slower.", L"diagnostics", 0, 0, L"", 0, 1, "" },
			{ "LogRedactPaths", Type::Bool, L"0", L"Advanced", L"Troubleshooting", L"Hide folder names in saved messages", L"Protects private folder names when you save the Output panel to a file.", L"privacy", 0, 0, L"", 0, 1, "" },
			{ "CrashCaptureEnabled", Type::Bool, L"1", L"Crash Reporting", L"Capture", L"Capture crash reports on this computer", L"When VinaText stops because of a fatal error, a diagnostic report is saved on this computer. Nothing is sent anywhere. Takes effect after VinaText restarts.", L"crashpad crash dump minidump diagnostics", 0, 0, L"", Restart, 1, "" },
			{ "CrashIncludeAnnotations", Type::Bool, L"1", L"Crash Reporting", L"Capture", L"Record which part of VinaText was in use", L"Adds the active viewer and recent high-level events (never file names or text) to each report.", L"annotations component events breadcrumbs", 0, 0, L"", 0, 1, "CrashCaptureEnabled" },
			{ "CrashShowWarning", Type::Bool, L"1", L"Crash Reporting", L"Notifications", L"Show a warning after a crash", L"Opens the VinaText crash warning right after a crash, where you can review the report and report it on GitHub.", L"dialog reporter popup", 0, 0, L"", 0, 1, "CrashCaptureEnabled" },
			{ "CrashNotifyUnreviewed", Type::Bool, L"1", L"Crash Reporting", L"Notifications", L"Tell me about crash reports I have not reviewed", L"Shown when VinaText starts.", L"startup reminder", 0, 0, L"", 0, 1, "CrashCaptureEnabled" },
			{ "CrashMaxReports", Type::Int, L"20", L"Crash Reporting", L"Storage", L"Maximum number of reports", L"The oldest reports are deleted first. The newest report is always kept.", L"retention limit count", 1, 200, L"", 0, 1, "" },
			{ "CrashRetentionDays", Type::Int, L"30", L"Crash Reporting", L"Storage", L"Keep reports for (days)", L"", L"retention age days", 1, 365, L"", 0, 1, "" },
			{ "CrashMaxStorageMB", Type::Int, L"200", L"Crash Reporting", L"Storage", L"Maximum storage (MB)", L"", L"retention size disk megabytes", 10, 4096, L"", 0, 1, "" },
		};
		return schema;
	}

	const std::vector<Category>& Categories()
	{
		static const std::vector<Category> categories = {
			{ L"General", L"Messages, recent files and other general behavior.", "settings.general" },
			{ L"Language", L"The language of the menus, dialogs, messages and viewers of VinaText. Your documents are never translated.", "settings.programming" },
			{ L"Text Editor", L"Font, display, cursor and indentation of the text editor.", "settings.editor" },
			{ L"Appearance", L"Theme, colors, icons and toolbars.", "app.syntax" },
			{ L"Languages and Syntax", L"Programming languages and syntax highlighting.", "settings.programming" },
			{ L"Files and Encoding", L"How files are opened, saved and watched.", "file.open" },
			{ L"Search and Navigation", L"Find, replace, bookmarks and navigation.", "pane.search" },
			{ L"Workspace", L"Documents, tabs and File Explorer.", "settings.explorer" },
			{ L"Keyboard Shortcuts", L"Every menu command and its shortcut. Shortcuts cannot be changed in this version.", "help.keyboard" },
			{ L"Viewers and Tools", L"Image viewer, PDF viewer, terminal and Output panel.", "image.adjust" },
			{ L"Markdown", L"The Markdown preview: what it shows, how it looks and what it may load.", "file.open" },
			{ L"Office Viewer", L"Word, Excel and PowerPoint documents shown read-only. Nothing in them is run and the files are never changed.", "file.open" },
			{ L"Archive Viewer", L"ZIP, RAR and 7z archives shown read-only. Archives are never changed, and nothing in them is run.", "file.open" },
			{ L"Prompt Studio", L"Prompts for AI models, written from templates. VinaText makes a file; it sends nothing to anyone.", "prompt.new" },
			{ L"Text Compare", L"Comparisons of two texts: how they are shown and what they ignore by default.", "window.splitVertical" },
			{ L"Backup and Recovery", L"How unsaved work is protected.", "file.save" },
			{ L"Performance", L"Speed and memory limits. The default values suit most computers.", "tools.systemInfo" },
			{ L"Crash Reporting", L"Diagnostic reports saved when VinaText stops unexpectedly. They stay on this computer unless you share them.", "help.reportIssue" },
			{ L"Advanced", L"Settings storage, logs and troubleshooting. Most people never need these.", "settings.icons" },
		};
		return categories;
	}

	const wchar_t* Def::Name() const { return Loc::T(("setting." + std::string(id) + ".name").c_str(), name); }
	const wchar_t* Def::Description() const { return *description ? Loc::T(("setting." + std::string(id) + ".description").c_str(), description) : description; }
	const wchar_t* SectionText(const wchar_t* section) { return Loc::T(("settings.section." + Loc::Slug(section)).c_str(), section); }
	const wchar_t* Def::Section() const { return SectionText(section); }
	const wchar_t* Def::CategoryName() const { return CategoryText(category); }
	const wchar_t* Category::Name() const { return Loc::T(("settings.category." + Loc::Slug(name) + ".name").c_str(), name); }
	const wchar_t* Category::Description() const { return Loc::T(("settings.category." + Loc::Slug(name) + ".description").c_str(), description); }
	const wchar_t* CategoryText(const std::wstring& name)
	{
		for (const Category& c : Categories()) if (name == c.name) return c.Name();
		return L"";
	}

	std::vector<Choice> Def::Choices() const
	{
		std::vector<Choice> out;
		std::wstring s = choices;
		while (!s.empty())
		{
			const size_t bar = s.find(L'|');
			const std::wstring item = s.substr(0, bar);
			const size_t eq = item.find(L'=');
			if (eq != std::wstring::npos)
			{
				const std::wstring value = item.substr(0, eq);
				out.push_back({ value, Loc::T(("setting." + std::string(id) + ".choice." + Loc::Slug(value.c_str())).c_str(), item.substr(eq + 1).c_str()) });
			}
			s = bar == std::wstring::npos ? std::wstring() : s.substr(bar + 1);
		}
		return out;
	}

	const Def* Find(const std::string& id)
	{
		static const std::map<std::string, const Def*> index = [] { std::map<std::string, const Def*> m; for (const Def& d : Schema()) m[d.id] = &d; return m; }();
		const auto it = index.find(id);
		return it == index.end() ? nullptr : it->second;
	}

	Values Defaults()
	{
		Values v;
		for (const Def& d : Schema()) v[d.id] = d.def;
		return v;
	}

	namespace
	{
		std::wstring Trim(const std::wstring& s)
		{
			const wchar_t* ws = L" \t\r\n";
			const size_t a = s.find_first_not_of(ws);
			return a == std::wstring::npos ? std::wstring() : s.substr(a, s.find_last_not_of(ws) - a + 1);
		}

		bool ParseInt(const std::wstring& text, long long& n)
		{
			const std::wstring s = Trim(text);
			if (s.empty() || s.size() > 12) return false;
			wchar_t* end = nullptr;
			n = wcstoll(s.c_str(), &end, 10);
			return *end == 0;
		}

		// the decimal point does not depend on the system
		_locale_t CLocale()
		{
			static const _locale_t c = _create_locale(LC_NUMERIC, "C");
			return c;
		}

		bool ParseDouble(const std::wstring& text, double& d)
		{
			std::wstring s = Trim(text);
			std::replace(s.begin(), s.end(), L',', L'.');
			if (s.empty() || s.find_first_not_of(L"0123456789.-+eE") != std::wstring::npos) return false;
			wchar_t* end = nullptr;
			d = _wcstod_l(s.c_str(), &end, CLocale());
			return *end == 0;
		}

		std::wstring Number(double d)
		{
			wchar_t sz[64] = {};
			_swprintf_s_l(sz, 64, L"%.10g", CLocale(), d);
			return sz;
		}

		std::wstring Wide(const std::string& s)
		{
			if (s.empty()) return std::wstring();
			// older versions wrote the system code page, not UTF-8
			UINT cp = CP_UTF8;
			int n = MultiByteToWideChar(cp, MB_ERR_INVALID_CHARS, s.data(), static_cast<int>(s.size()), nullptr, 0);
			if (n <= 0) { cp = CP_ACP; n = MultiByteToWideChar(cp, 0, s.data(), static_cast<int>(s.size()), nullptr, 0); }
			if (n <= 0) return std::wstring();
			std::wstring w(static_cast<size_t>(n), 0);
			MultiByteToWideChar(cp, 0, s.data(), static_cast<int>(s.size()), &w[0], n);
			return w;
		}

		std::string Utf8(const std::wstring& w)
		{
			if (w.empty()) return std::string();
			const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
			std::string s(static_cast<size_t>(n), 0);
			WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), &s[0], n, nullptr, nullptr);
			return s;
		}

		std::wstring Lower(std::wstring s)
		{
			std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) { return static_cast<wchar_t>(towlower(c)); });
			return s;
		}

		std::wstring RangeText(const Def& def)
		{
			return Loc::W("settings.enter_a_number_from_to", L"Enter a number from {1} to {2}.", Number(def.min * def.scale), Number(def.max * def.scale));
		}

		std::string ScalarText(const picojson::value& v)
		{
			if (v.is<std::string>()) return v.get<std::string>();
			if (v.is<bool>()) return v.get<bool>() ? "1" : "0";
			return v.to_str();
		}
	}

	bool ParseColor(const std::wstring& text, unsigned long& color)
	{
		const std::wstring s = Trim(text);
		int r = 0, g = 0, b = 0;
		wchar_t end = 0;
		if (swscanf_s(s.c_str(), L"RGB( %d , %d , %d %c", &r, &g, &b, &end, 1) == 4 && end == L')')
		{
			if (r < 0 || g < 0 || b < 0 || r > 255 || g > 255 || b > 255) return false;
			color = RGB(r, g, b);
			return true;
		}
		long long n = 0;
		if (!ParseInt(s, n) || n < 0 || n > 0xFFFFFF) return false;
		color = static_cast<unsigned long>(n);
		return true;
	}

	std::wstring FormatColor(Type type, unsigned long color)
	{
		if (type == Type::ColorInt) return std::to_wstring(color);
		wchar_t sz[40];
		swprintf_s(sz, L"RGB(%d,%d,%d)", GetRValue(color), GetGValue(color), GetBValue(color));
		return sz;
	}

	std::wstring ToShown(const Def& def, const std::wstring& stored)
	{
		double d = 0;
		if (def.type != Type::Double || !ParseDouble(stored, d)) return stored;
		return Number(d * def.scale);
	}

	std::wstring FromShown(const Def& def, const std::wstring& shown)
	{
		double d = 0;
		if (def.type != Type::Double || !ParseDouble(shown, d)) return shown;
		return Number(d / def.scale);
	}

	bool Validate(const Def& def, const std::wstring& input, std::wstring& canonical, std::wstring& error)
	{
		error.clear();
		switch (def.type)
		{
		case Type::Bool:
		{
			const std::wstring s = Lower(Trim(input));
			if (s == L"1" || s == L"true") canonical = L"1";
			else if (s == L"0" || s == L"false") canonical = L"0";
			else { error = Loc::T("settings.this_setting_is_either_on_or_off", L"This setting is either on or off."); return false; }
			return true;
		}
		case Type::Int:
		{
			long long n = 0;
			if (!ParseInt(input, n) || n < def.min || n > def.max) { error = RangeText(def); return false; }
			canonical = std::to_wstring(n);
			return true;
		}
		case Type::Double:
		{
			double d = 0;
			if (!ParseDouble(input, d) || !(d >= def.min - 1e-9 && d <= def.max + 1e-9)) { error = RangeText(def); return false; }
			canonical = Number(d);
			return true;
		}
		case Type::Color:
		case Type::ColorInt:
		{
			unsigned long c = 0;
			if (!ParseColor(input, c)) { error = Loc::T("settings.this_is_not_a_valid_color", L"This is not a valid color."); return false; }
			canonical = FormatColor(def.type, c);
			return true;
		}
		case Type::Enum:
		{
			std::wstring s = Trim(input);
			if (def.Is(Dynamic)) { canonical = s; return true; }
			unsigned long c = 0;
			if (wcsncmp(def.def, L"RGB", 3) == 0 && ParseColor(s, c)) s = FormatColor(Type::Color, c);
			for (const Choice& ch : def.Choices())
				if (ch.value == s) { canonical = s; return true; }
			error = Loc::T("settings.choose_one_of_the_listed_values", L"Choose one of the listed values.");
			return false;
		}
		case Type::Font:
			canonical = Trim(input);
			if (canonical.empty() || canonical.size() > 31) { error = Loc::T("settings.choose_a_font", L"Choose a font."); return false; }
			return true;
		case Type::Folder:
		case Type::File:
			canonical = Trim(input);
			if (canonical.find_first_of(L"<>|?*\"") != std::wstring::npos) { error = Loc::T("settings.a_path_cannot_contain_or_quotation_marks", L"A path cannot contain < > | ? * or quotation marks."); return false; }
			return true;
		default:
			canonical = Trim(input);
			if (canonical.size() > 32000) { error = Loc::T("settings.the_text_is_too_long", L"The text is too long."); return false; }
			return true;
		}
	}

	std::wstring DisplayValue(const Def& def, const std::wstring& value)
	{
		if (def.type == Type::Bool) return value == L"1" ? Loc::T("settings.on", L"On") : Loc::T("settings.off", L"Off");
		if (def.type == Type::Enum)
			for (const Choice& c : def.Choices()) if (c.value == value) return c.label;
		unsigned long c = 0;
		if (def.type == Type::ColorInt && ParseColor(value, c)) return FormatColor(Type::Color, c);
		return value.empty() ? std::wstring(Loc::T("settings.default", L"(default)")) : ToShown(def, value);
	}

	ParseResult Parse(const std::string& raw, Document& out, std::wstring& error, bool bImport)
	{
		out = Document();
		std::string text = raw;
		if (text.compare(0, 3, "\xEF\xBB\xBF") == 0) text.erase(0, 3);
		picojson::value json;
		std::string message;
		const char* begin = text.c_str();
		picojson::parse(json, begin, begin + text.size(), &message);
		if (!message.empty() || !json.is<picojson::object>())
		{
			error = Loc::T("settings.the_file_is_damaged_or_is_not_a_settings_file", L"The file is damaged or is not a settings file.");
			return ParseResult::Malformed;
		}
		const picojson::object& root = json.get<picojson::object>();
		auto it = root.find(FILE_ROOT);
		if (it == root.end() && bImport) it = root.find(EXPORT_ROOT);
		if (it == root.end() || !it->second.is<picojson::object>())
		{
			error = Loc::T("settings.the_file_does_not_contain_vinatext_settings", L"The file does not contain VinaText settings.");
			return ParseResult::WrongFile;
		}
		const picojson::object& object = it->second.get<picojson::object>();
		const auto version = object.find("SettingsVersion");
		if (version != object.end()) out.version = atoi(ScalarText(version->second).c_str());
		if (bImport && out.version > FILE_VERSION)
		{
			error = Loc::T("settings.the_file_was_made_by_a_newer_version_of_vinat", L"The file was made by a newer version of VinaText.");
			return ParseResult::NewerVersion;
		}
		for (const auto& kv : object)
		{
			if (kv.first == "SettingsVersion") continue;
			if (kv.first == "AntiVirusProgram" || kv.first == "AntiVirusArgument" || kv.first == "LanguageTranslateTo" || kv.first == "LanguageTranslateFrom" || kv.first == "ApplicationLanguage") continue; // removed features: not kept in the file
			const Def* def = Find(kv.first);
			if (!def) { out.unknown[kv.first] = ScalarText(kv.second); continue; }
			if (bImport && (def->Is(Runtime) || def->Is(Machine))) continue;
			std::wstring canonical, why;
			const std::wstring value = Wide(ScalarText(kv.second));
			if (Validate(*def, value, canonical, why)) out.values[kv.first] = canonical;
			else out.issues.push_back({ kv.first, std::wstring(def->name) + L": \"" + value.substr(0, 60) + L"\". " + why });
		}
		return ParseResult::Ok;
	}

	std::string Serialize(const Values& values, const std::map<std::string, std::string>& unknown, const char* root)
	{
		picojson::object object;
		for (const auto& u : unknown) object[u.first] = picojson::value(u.second);
		for (const auto& v : values) object[v.first] = picojson::value(Utf8(v.second));
		object["SettingsVersion"] = picojson::value(std::to_string(FILE_VERSION));
		picojson::object file;
		file[root] = picojson::value(object);
		return picojson::value(file).serialize(true);
	}

	std::string SerializeExport(const Values& values)
	{
		Values shared;
		for (const auto& v : values)
		{
			const Def* def = Find(v.first);
			if (def && !def->Is(Runtime) && !def->Is(Machine)) shared.insert(v);
		}
		return Serialize(shared, {}, EXPORT_ROOT);
	}

	Values MergeWithDefaults(const Values& values)
	{
		Values v = Defaults();
		for (const auto& kv : values) if (Find(kv.first)) v[kv.first] = kv.second;
		return v;
	}

	std::vector<std::string> Changed(const Values& from, const Values& to)
	{
		std::vector<std::string> ids;
		for (const Def& d : Schema())
		{
			const auto a = from.find(d.id), b = to.find(d.id);
			if (b != to.end() && (a == from.end() || a->second != b->second)) ids.push_back(d.id);
		}
		return ids;
	}

	bool ReadTextFile(const std::wstring& path, std::string& text, unsigned long& error)
	{
		text.clear();
		error = 0;
		HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
		if (h == INVALID_HANDLE_VALUE) { error = GetLastError(); return false; }
		LARGE_INTEGER size = {};
		bool ok = GetFileSizeEx(h, &size) != FALSE;
		if (!ok) error = GetLastError();
		else if (size.QuadPart > 16 * 1024 * 1024) { ok = false; error = ERROR_FILE_TOO_LARGE; }
		else if (size.QuadPart > 0)
		{
			text.resize(static_cast<size_t>(size.QuadPart));
			DWORD read = 0;
			ok = ReadFile(h, &text[0], static_cast<DWORD>(text.size()), &read, nullptr) && read == text.size();
			if (!ok) { error = GetLastError(); if (!error) error = ERROR_READ_FAULT; }
		}
		CloseHandle(h);
		return ok;
	}

	bool WriteTextFile(const std::wstring& path, const std::string& text, bool bKeepBackup, unsigned long& error)
	{
		error = 0;
		const std::wstring temp = path + L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
		HANDLE h = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (h == INVALID_HANDLE_VALUE) { error = GetLastError(); return false; }
		DWORD written = 0;
		bool ok = WriteFile(h, text.data(), static_cast<DWORD>(text.size()), &written, nullptr) && written == text.size() && FlushFileBuffers(h);
		if (!ok) { error = GetLastError(); if (!error) error = ERROR_WRITE_FAULT; }
		CloseHandle(h);
		const std::wstring backup = path + L".bak";
		if (ok)
		{
			if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES)
				ok = MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_WRITE_THROUGH) != FALSE;
			else
				ok = ReplaceFileW(path.c_str(), temp.c_str(), bKeepBackup ? backup.c_str() : nullptr, REPLACEFILE_IGNORE_MERGE_ERRORS, nullptr, nullptr) != FALSE;
			if (!ok) error = GetLastError();
		}
		if (!ok) DeleteFileW(temp.c_str());
		return ok;
	}

	std::wstring SearchText(const Def& def)
	{
		// the texts as shown, and the English ones: both find the setting
		std::wstring s = std::wstring(def.Name()) + L"\n" + def.Description() + L"\n" + def.CategoryName() + L"\n" + def.Section() + L"\n" + def.keywords;
		if (def.Name() != def.name) s += std::wstring(L"\n") + def.name + L"\n" + def.description;
		return s;
	}

	bool Matches(const std::wstring& query, const std::wstring& text)
	{
		const std::wstring hay = Lower(text), q = Lower(query);
		size_t pos = 0;
		bool any = false;
		while (pos < q.size())
		{
			const size_t start = q.find_first_not_of(L" \t", pos);
			if (start == std::wstring::npos) break;
			const size_t end = q.find_first_of(L" \t", start);
			const std::wstring word = q.substr(start, end == std::wstring::npos ? end : end - start);
			if (hay.find(word) == std::wstring::npos) return false;
			any = true;
			pos = end == std::wstring::npos ? q.size() : end;
		}
		return any;
	}
}
