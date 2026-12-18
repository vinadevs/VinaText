/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

#include <vector>

// Encodings offered by the Encoding menu and shown in the status bar.
// Conversion is done by Windows (MultiByteToWideChar / WideCharToMultiByte) and by the editor for UTF-16/32:
// a code page is only offered when Windows can convert it (IsValidCodePage).
namespace EncodingCatalog
{
	// command ids (Encoding menu)
	constexpr UINT ID_RELOAD_FIRST = 37000;          // + index in CharacterSets(): reload with character set
	constexpr UINT ID_CONVERT_FIRST = 37100;         // + index in CharacterSets(): convert to character set
	constexpr UINT ID_RELOAD_UNICODE_FIRST = 37200;  // + index in UnicodeReload()
	constexpr UINT ID_CONVERT_UNICODE_FIRST = 37210; // + index in UnicodeConvert()
	constexpr UINT ID_SAVE_COPY_AS = 37220;
	constexpr UINT ID_RELOAD_CHARSET_PLACEHOLDER = 37221;
	constexpr UINT ID_CONVERT_CHARSET_PLACEHOLDER = 37222;
	constexpr UINT ID_RELOAD_FROM_DISK = 37223;

	struct Encoding
	{
		int nCodePage;      // CP_ACP (= ANSI), 65001, 1200, 1201, 12000, 12001 or a Windows code page
		bool bBOM;          // conversion target with a byte order mark
		LPCTSTR szName;
		Loc::Item szGroup;    // Character Sets submenu
	};

	const std::vector<Encoding>& UnicodeReload();   // ANSI, UTF-8, UTF-16 LE/BE, UTF-32 LE/BE
	const std::vector<Encoding>& UnicodeConvert();  // ANSI, UTF-8, UTF-8 BOM, UTF-16 LE/BE BOM, UTF-32 LE/BE BOM
	const std::vector<Encoding>& CharacterSets();   // legacy code pages, by region

	bool IsAvailable(int nCodePage);
	// "ANSI" means the system code page, or Windows-1252 when Windows uses UTF-8 as its code page
	int ResolveAnsi(int nCodePage);
	bool IsUnicode(int nCodePage);
	// "UTF-8 BOM", "UTF-16 LE BOM", "Windows-1252", "Shift-JIS (932)", "Code page 20127"...
	CString DisplayName(int nCodePage, bool bBOM);

	// Fills a submenu with the character sets, one popup per region (ids: firstId + index).
	void FillCharacterSetMenu(CMenu* pMenu, UINT firstId);
}
