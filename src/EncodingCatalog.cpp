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
			{ CP_ACP, false, _T("ANSI"), {} },
			{ CP_UTF8, false, _T("UTF-8"), {} },
			{ 1200, false, _T("UTF-16 LE"), {} },
			{ 1201, false, _T("UTF-16 BE"), {} },
			{ 12000, false, _T("UTF-32 LE"), {} },
			{ 12001, false, _T("UTF-32 BE"), {} },
		};
		return list;
	}

	const std::vector<Encoding>& UnicodeConvert()
	{
		static const std::vector<Encoding> list =
		{
			{ CP_ACP, false, _T("ANSI"), {} },
			{ CP_UTF8, false, _T("UTF-8"), {} },
			{ CP_UTF8, true, _T("UTF-8 BOM"), {} },
			{ 1200, true, _T("UTF-16 LE BOM"), {} },
			{ 1201, true, _T("UTF-16 BE BOM"), {} },
			{ 12000, true, _T("UTF-32 LE BOM"), {} },
			{ 12001, true, _T("UTF-32 BE BOM"), {} },
		};
		return list;
	}

	const std::vector<Encoding>& CharacterSets()
	{
		// Windows code pages; Windows has no separate converter for Shift-JIS / TIS-620 / GB2312-80 strictly:
		// the names say which Windows code page is used
		static const std::vector<Encoding> list =
		{
			{ 1252, false, _T("Windows-1252"), Loc::Item{ "editor.western_european", L"Western European" } },
			{ 28591, false, _T("ISO-8859-1"), Loc::Item{ "editor.western_european", L"Western European" } },
			{ 28605, false, _T("ISO-8859-15"), Loc::Item{ "editor.western_european", L"Western European" } },
			{ 437, false, _T("OEM 437 (US)"), Loc::Item{ "editor.western_european", L"Western European" } },
			{ 850, false, _T("OEM 850"), Loc::Item{ "editor.western_european", L"Western European" } },
			{ 10000, false, _T("Mac Roman"), Loc::Item{ "editor.western_european", L"Western European" } },
			{ 1250, false, _T("Windows-1250"), Loc::Item{ "editor.central_european", L"Central European" } },
			{ 28592, false, _T("ISO-8859-2"), Loc::Item{ "editor.central_european", L"Central European" } },
			{ 852, false, _T("OEM 852"), Loc::Item{ "editor.central_european", L"Central European" } },
			{ 1251, false, _T("Windows-1251"), Loc::Item{ "editor.cyrillic", L"Cyrillic" } },
			{ 28595, false, _T("ISO-8859-5"), Loc::Item{ "editor.cyrillic", L"Cyrillic" } },
			{ 20866, false, _T("KOI8-R"), Loc::Item{ "editor.cyrillic", L"Cyrillic" } },
			{ 21866, false, _T("KOI8-U"), Loc::Item{ "editor.cyrillic", L"Cyrillic" } },
			{ 866, false, _T("OEM 866"), Loc::Item{ "editor.cyrillic", L"Cyrillic" } },
			{ 1253, false, _T("Windows-1253"), Loc::Item{ "editor.greek", L"Greek" } },
			{ 28597, false, _T("ISO-8859-7"), Loc::Item{ "editor.greek", L"Greek" } },
			{ 1254, false, _T("Windows-1254"), Loc::Item{ "editor.turkish", L"Turkish" } },
			{ 28599, false, _T("ISO-8859-9"), Loc::Item{ "editor.turkish", L"Turkish" } },
			{ 1257, false, _T("Windows-1257"), Loc::Item{ "editor.baltic", L"Baltic" } },
			{ 28603, false, _T("ISO-8859-13"), Loc::Item{ "editor.baltic", L"Baltic" } },
			{ 1255, false, _T("Windows-1255"), Loc::Item{ "editor.hebrew", L"Hebrew" } },
			{ 28598, false, _T("ISO-8859-8"), Loc::Item{ "editor.hebrew", L"Hebrew" } },
			{ 1256, false, _T("Windows-1256"), Loc::Item{ "editor.arabic", L"Arabic" } },
			{ 28596, false, _T("ISO-8859-6"), Loc::Item{ "editor.arabic", L"Arabic" } },
			{ 1258, false, _T("Windows-1258"), Loc::Item{ "editor.vietnamese", L"Vietnamese" } },
			{ 874, false, _T("Windows-874 (TIS-620)"), Loc::Item{ "editor.thai", L"Thai" } },
			{ 932, false, _T("Shift-JIS (Windows-932)"), Loc::Item{ "editor.japanese", L"Japanese" } },
			{ 20932, false, _T("EUC-JP"), Loc::Item{ "editor.japanese", L"Japanese" } },
			{ 50220, false, _T("ISO-2022-JP"), Loc::Item{ "editor.japanese", L"Japanese" } },
			{ 936, false, _T("GBK (Windows-936)"), Loc::Item{ "editor.chinese_simplified", L"Chinese Simplified" } },
			{ 54936, false, _T("GB18030"), Loc::Item{ "editor.chinese_simplified", L"Chinese Simplified" } },
			{ 20936, false, _T("GB2312"), Loc::Item{ "editor.chinese_simplified", L"Chinese Simplified" } },
			{ 950, false, _T("Big5 (Windows-950)"), Loc::Item{ "editor.chinese_traditional", L"Chinese Traditional" } },
			{ 949, false, _T("Windows-949 (Korean)"), Loc::Item{ "editor.korean", L"Korean" } },
			{ 51949, false, _T("EUC-KR"), Loc::Item{ "editor.korean", L"Korean" } },
			{ 20127, false, _T("US-ASCII"), Loc::Item{ "editor.other", L"Other" } },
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
		strName = Loc::F("editor.code_page_2", L"Code page {1}", nCodePage);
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
			if (!pGroup || strGroup != sets[i].szGroup.Get())
			{
				strGroup = sets[i].szGroup.Get();
				CMenu group;
				group.CreatePopupMenu();
				pMenu->AppendMenu(MF_POPUP | MF_STRING, reinterpret_cast<UINT_PTR>(group.GetSafeHmenu()), strGroup);
				pGroup = CMenu::FromHandle(group.Detach());
			}
			pGroup->AppendMenu(MF_STRING | (IsAvailable(sets[i].nCodePage) ? 0 : MF_GRAYED), firstId + static_cast<UINT>(i), sets[i].szName);
		}
	}
}
