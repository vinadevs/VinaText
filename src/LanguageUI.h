/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// The application side of Localization.h: the language of the settings, and every open window in the new language when
// it changes (Settings > Language). Documents, undo history, selections, scroll positions, terminals and playback are
// not touched: only texts of the application are replaced, and painted texts are painted again.

namespace LanguageUI
{
	void Start();                        // after the settings were loaded, before the first window
	// the language of the settings, now: false when its file cannot be used (VinaText stays in English; problem says why)
	bool Apply(CString* problem = nullptr);

	BOOL LoadMenu(CMenu& menu, UINT id); // CMenu::LoadMenu in the current language

	// windows that keep texts of their own get this message (SendMessage) after the language changed, children before
	// their parents. Windows texts, buttons, list headers, tabs, tooltips and hints are already in the new language.
	UINT ChangedMessage();
	int ButtonWidth(CWnd& control);          // what the text of a button or a label needs, in pixels; 0 for other controls
	extern const UINT WM_CHANGED;        // the same, for ON_REGISTERED_MESSAGE
	// only while ChangedMessage is handled: a text of the old language -> the new one. Other texts come back unchanged.
	const wchar_t* Translated(const wchar_t* text);
	inline void Retext(LPCTSTR& text) { if (text) text = Translated(text); }
	inline void Retext(CString& text) { const wchar_t* p = Translated(text); if (p != static_cast<LPCTSTR>(text)) text = CString(p); }
	template <typename Items> void RetextItems(Items& items) { for (auto& i : items) { Retext(i.szText); Retext(i.szTip); } }
}
