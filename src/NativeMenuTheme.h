#pragma once
/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// The Windows menus of the main window in the theme colors.
//
// The menu bar and the drop-down menus of VinaText are standard Windows menus (CWnd::SetMenu), which Windows draws
// itself. Windows has no public way to color them, so this uses what Notepad++ and other editors use:
//  - the menu bar: the undocumented WM_UAHDRAWMENU / WM_UAHDRAWMENUITEM messages, sent to the window before
//    Windows draws the bar, let the window paint it in the theme colors;
//  - drop-down and shortcut menus: the undocumented uxtheme functions SetPreferredAppMode (ordinal 135) and
//    FlushMenuThemes (ordinal 136) switch them to the Windows dark style (Windows 10 1903 and later).
// When a function is missing (older Windows) nothing happens and Windows draws its normal light menus.
namespace NativeMenuTheme
{
	// drop-down and shortcut menus of the whole process: dark or light
	void SetMenusDark(bool dark);
	// true when Windows draws the drop-down and shortcut menus dark (SetMenusDark(true) worked)
	bool MenusDark();
	// the background of the dark Windows menus (menu icons are colored for it)
	constexpr COLORREF DARK_MENU_BACKGROUND = RGB(43, 43, 43);

	// call first in the window procedure of a window with a menu bar. true: the message was handled (result set).
	// bEnabled false: Windows draws the bar (other looks, Windows high contrast)
	bool HandleMessage(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam, LRESULT& result, bool bEnabled);

	// call after the window handled WM_NCPAINT or WM_NCACTIVATE: Windows draws a light line below the menu bar
	void PaintLineBelowMenuBar(HWND hWnd);

	// the scroll bars of the main window (editor, panels, viewers, floating panes): the Windows dark style or the
	// normal one. Windows made later get it too (a hook on this thread). Dialogs are themed by DialogTheme.
	void SetScrollBarsDark(bool dark);
	void EndScrollBarTheme(); // removes the hook (when the main window closes)
}
