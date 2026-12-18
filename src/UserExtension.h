/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once
#include <vector>

// User extensions: commands of the user's own that Tools > Extensions lists and runs.
// They are made in Tools > Extensions > Manage Extensions... and kept in AppData\user-extensions.json.
// A command can use variables of the active document ($(VAR_FILE_PATH), $(VAR_EDIT_SELECTED_TEXT)...).

const UINT USER_EXTENSIONS_MAX = 30; // the menu ids USER_EXTENSION_ID_1..30

namespace UserExtensions
{
	struct Extension
	{
		CString name;
		CString command;      // the program and its arguments
		CString startIn;      // the working folder; empty: the folder of the active file (or the user's folder)
		bool keepConsole = false; // runs in a console window that stays open after the command ends
		bool saveFirst = false;   // saves the active document before running
	};

	struct Variable
	{
		LPCTSTR token;
		Loc::Item label;
		bool editor;          // needs an editor (text) document
	};
	const std::vector<Variable>& Variables();

	// the command and the folder with the variables of the active document.
	// false: a file variable is used and the active document is not saved to a file (the variables stay as they are)
	bool Expand(const Extension& ext, CString& command, CString& folder);

	// saves first when asked, then runs; shows a message when it cannot
	bool Run(const Extension& ext);
}

class CUserExtension final
{
public:
	// the extensions of AppData\user-extensions.json; the first time, those of the old
	// Packages\extension-packages\user-extensions.dat are imported
	void Load();
	bool Save(const std::vector<UserExtensions::Extension>& items);
	const std::vector<UserExtensions::Extension>& Items() const { return m_Items; }
	static CString FilePath();

	// the extensions after the Manage Extensions... item of pExtensionsMenu
	void BuildMenu(CMenu* pExtensionsMenu);
	void InvokeCommand(UINT nIDExtension);

private:
	bool ImportLegacy();
	std::vector<UserExtensions::Extension> m_Items;
	std::vector<UINT> m_MenuIds;
};
