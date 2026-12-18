#pragma once
/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// The crash reporter's dialogs in the colors of VinaText's theme. VinaText writes the dialog colors of its current
// theme to <crash report folder>\reporter-theme.ini (CrashReporting::ThemeChanged, at start and on every theme change)
// and posts kThemeChangedMessage to open reporter windows. Without that file, or in Windows high contrast mode, the
// dialogs keep the Windows colors.
//
// The drawing follows VinaText's DialogTheme (src/DialogTheme.cpp): rounded buttons and check boxes, group box frame,
// list and edit colors, dark scroll bars and title bar in dark themes.

#include <windows.h>
#include <string>

namespace ReporterTheme
{
	// the crash report folder that holds reporter-theme.ini
	void SetFolder(const std::wstring& folder);

	// call from WM_INITDIALOG: the dialog follows the theme and the language of VinaText from now on (also when they
	// change while it is open). resource: the id of the dialog template.
	// bannerUntil: a control id; the crash warning's white content area ends above that control and a footer band
	// holds it and the controls below (0: a plain dialog)
	void Attach(HWND dlg, unsigned resource, int bannerUntil = 0);

	// sent to a dialog after its template texts changed to another language
	const UINT kLanguageChanged = WM_APP + 77;

	// a label shown in the warning color (for example "Crash report: Not generated")
	void SetWarning(HWND control, bool warning);
}
