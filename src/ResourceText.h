/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// The texts of the resource files (menus, dialog templates, string tables) in the current language. The .rc files have
// the English texts once; nothing is duplicated per language. tools/localization/extract_strings.py reads the .rc file
// and writes the table below (src/ResourceStrings.inc): which item of which resource has which key.
// A text is replaced only where the resource still has the English text of the table. No MFC: the crash reporter uses
// this file too (src/CrashReporter/ReporterStrings.inc).

#include <windows.h>
#include <string>

namespace ResourceText
{
	struct Entry
	{
		char kind;              // 'm' menu, 'd' dialog, 's' string
		unsigned resource;      // the id of the menu, dialog or string
		int index;              // menu: the number of the item with a text, in the order of the .rc file; dialog: the number
		                        // of the control, -1 the caption
		const char* key;
		const wchar_t* english;
	};
	void SetTable(const Entry* entries, size_t count);

	void ApplyMenu(HMENU hMenu, unsigned resource);          // right after LoadMenu
	// right after the dialog was created (its controls are still in the order of the template). A dialog whose texts need
	// more room becomes wider. The dialog is remembered: Reapply changes it when the language changes.
	void ApplyDialog(HWND hDlg, unsigned resource);
	bool Reapply(HWND hDlg, const char* oldLanguage);        // false: not a dialog of the table
	// DrawText with DT_WORDBREAK breaks a line after any letter that is not ASCII when the code page of Windows is UTF-8
	// or an East Asian one (in the middle of a Russian, Vietnamese or French word). This flag, for DT_WORDBREAK, keeps words together; 0 for Chinese and
	// Japanese texts, which have no spaces.
	UINT WrapFlag(const wchar_t* text);
	const wchar_t* String(unsigned id);                      // null: not in the table
}
