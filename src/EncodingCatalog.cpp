/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "EncodingCatalog.h"

namespace EncodingCatalog
{
	const std::vector<Encoding>& UnicodeReload()
	{
		static const std::vector<Encoding> list =
		{
			{ CP_ACP, false, _T("ANSI"), nullptr },
			{ CP_UTF8, false, _T("UTF-8"), nullptr },
			{ 1200, false, _T("UTF-16 LE"), nullptr },
			{ 1201, false, _T("UTF-16 BE"), nullptr },
			{ 12000, false, _T("UTF-32 LE"), nullptr },
			{ 12001, false, _T("UTF-32 BE"), nullptr },
		};
		return list;
	}

	const std::vector<Encoding>& UnicodeConvert()
	{
		static const std::vector<Encoding> list =
		{
			{ CP_ACP, false, _T("ANSI"), nullptr },
			{ CP_UTF8, false, _T("UTF-8"), nullptr },
			{ CP_UTF8, true, _T("UTF-8 BOM"), nullptr },
			{ 1200, true, _T("UTF-16 LE BOM"), nullptr },
			{ 1201, true, _T("UTF-16 BE BOM"), nullptr },
			{ 12000, true, _T("UTF-32 LE BOM"), nullptr },
			{ 12001, true, _T("UTF-32 BE BOM"), nullptr },
		};
		return list;
	}

	const std::vector<Encoding>& CharacterSets()
	{
		// Windows code pages; Windows has no separate converter for Shift-JIS / TIS-620 / GB2312-80 strictly:
		// the names say which Windows code page is used
		static const std::vector<Encoding> list =
		{
			{ 1252, false, _T("Windows-1252"), _T("Western European") },
			{ 28591, false, _T("ISO-8859-1"), _T("Western European") },
			{ 28605, false, _T("ISO-8859-15"), _T("Western European") },
			{ 437, false, _T("OEM 437 (US)"), _T("Western European") },
			{ 850, false, _T("OEM 850"), _T("Western European") },
			{ 10000, false, _T("Mac Roman"), _T("Western European") },
			{ 1250, false, _T("Windows-1250"), _T("Central European") },
			{ 28592, false, _T("ISO-8859-2"), _T("Central European") },
			{ 852, false, _T("OEM 852"), _T("Central European") },
			{ 1251, false, _T("Windows-1251"), _T("Cyrillic") },
			{ 28595, false, _T("ISO-8859-5"), _T("Cyrillic") },
			{ 20866, false, _T("KOI8-R"), _T("Cyrillic") },
			{ 21866, false, _T("KOI8-U"), _T("Cyrillic") },
			{ 866, false, _T("OEM 866"), _T("Cyrillic") },
			{ 1253, false, _T("Windows-1253"), _T("Greek") },
			{ 28597, false, _T("ISO-8859-7"), _T("Greek") },
			{ 1254, false, _T("Windows-1254"), _T("Turkish") },
			{ 28599, false, _T("ISO-8859-9"), _T("Turkish") },
			{ 1257, false, _T("Windows-1257"), _T("Baltic") },
			{ 28603, false, _T("ISO-8859-13"), _T("Baltic") },
			{ 1255, false, _T("Windows-1255"), _T("Hebrew") },
			{ 28598, false, _T("ISO-8859-8"), _T("Hebrew") },
			{ 1256, false, _T("Windows-1256"), _T("Arabic") },
			{ 28596, false, _T("ISO-8859-6"), _T("Arabic") },
			{ 1258, false, _T("Windows-1258"), _T("Vietnamese") },
			{ 874, false, _T("Windows-874 (TIS-620)"), _T("Thai") },
			{ 932, false, _T("Shift-JIS (Windows-932)"), _T("Japanese") },
			{ 20932, false, _T("EUC-JP"), _T("Japanese") },
			{ 50220, false, _T("ISO-2022-JP"), _T("Japanese") },
			{ 936, false, _T("GBK (Windows-936)"), _T("Chinese Simplified") },
			{ 54936, false, _T("GB18030"), _T("Chinese Simplified") },
			{ 20936, false, _T("GB2312"), _T("Chinese Simplified") },
			{ 950, false, _T("Big5 (Windows-950)"), _T("Chinese Traditional") },
			{ 949, false, _T("Windows-949 (Korean)"), _T("Korean") },
			{ 51949, false, _T("EUC-KR"), _T("Korean") },
			{ 20127, false, _T("US-ASCII"), _T("Other") },
		};
		return list;
	}

	bool IsUnicode(int nCodePage)
	{
		return nCodePage == CP_UTF8 || nCodePage == 1200 || nCodePage == 1201 || nCodePage == 12000 || nCodePage == 12001 || nCodePage < 0;
	}

	bool IsAvailable(int nCodePage)
	{
		if (IsUnicode(nCodePage) || nCodePage == CP_ACP) return true;
		return ::IsValidCodePage(static_cast<UINT>(nCodePage)) != FALSE;
	}

	int ResolveAnsi(int nCodePage)
	{
		if (nCodePage != CP_ACP) return nCodePage;
		const UINT acp = ::GetACP();
		return acp == CP_UTF8 ? 1252 : static_cast<int>(acp);
	}

	CString DisplayName(int nCodePage, bool bBOM)
	{
		const CString strBOM = bBOM ? _T(" BOM") : _T("");
		switch (nCodePage)
		{
		case -1:
		case CP_UTF8: return _T("UTF-8") + strBOM;
		case 1200: return _T("UTF-16 LE") + strBOM;
		case 1201: return _T("UTF-16 BE") + strBOM;
		case 12000: return _T("UTF-32 LE") + strBOM;
		case 12001: return _T("UTF-32 BE") + strBOM;
		case CP_ACP: return _T("ANSI (") + DisplayName(ResolveAnsi(CP_ACP), false) + _T(")");
		default: break;
		}
		for (const auto& e : CharacterSets())
		{
			if (e.nCodePage == nCodePage) return e.szName;
		}
		CString strName;
		strName.Format(_T("Code page %d"), nCodePage);
		return strName;
	}

	void FillCharacterSetMenu(CMenu* pMenu, UINT firstId)
	{
		if (!pMenu) return;
		while (pMenu->GetMenuItemCount() > 0) pMenu->RemoveMenu(0, MF_BYPOSITION);
		const auto& sets = CharacterSets();
		CString strGroup;
		CMenu* pGroup = nullptr;
		for (size_t i = 0; i < sets.size(); ++i)
		{
			if (!pGroup || strGroup != sets[i].szGroup)
			{
				strGroup = sets[i].szGroup;
				CMenu group;
				group.CreatePopupMenu();
				pMenu->AppendMenu(MF_POPUP | MF_STRING, reinterpret_cast<UINT_PTR>(group.GetSafeHmenu()), strGroup);
				pGroup = CMenu::FromHandle(group.Detach());
			}
			pGroup->AppendMenu(MF_STRING | (IsAvailable(sets[i].nCodePage) ? 0 : MF_GRAYED), firstId + static_cast<UINT>(i), sets[i].szName);
		}
	}
}
