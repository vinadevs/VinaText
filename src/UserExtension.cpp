/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "MenuUtils.h"
#include "Messages.h"
#include "Log.h"
#include "Resource.h"
#include "UserExtension.h"
#include "AppUtil.h"
#include "PathUtil.h"
#include "EditorDoc.h"
#include "EditorView.h"
#include "json\picojson.h"

namespace
{
	const UINT MENU_IDS[USER_EXTENSIONS_MAX] = {
		USER_EXTENSION_ID_1, USER_EXTENSION_ID_2, USER_EXTENSION_ID_3, USER_EXTENSION_ID_4, USER_EXTENSION_ID_5,
		USER_EXTENSION_ID_6, USER_EXTENSION_ID_7, USER_EXTENSION_ID_8, USER_EXTENSION_ID_9, USER_EXTENSION_ID_10,
		USER_EXTENSION_ID_11, USER_EXTENSION_ID_12, USER_EXTENSION_ID_13, USER_EXTENSION_ID_14, USER_EXTENSION_ID_15,
		USER_EXTENSION_ID_16, USER_EXTENSION_ID_17, USER_EXTENSION_ID_18, USER_EXTENSION_ID_19, USER_EXTENSION_ID_20,
		USER_EXTENSION_ID_21, USER_EXTENSION_ID_22, USER_EXTENSION_ID_23, USER_EXTENSION_ID_24, USER_EXTENSION_ID_25,
		USER_EXTENSION_ID_26, USER_EXTENSION_ID_27, USER_EXTENSION_ID_28, USER_EXTENSION_ID_29, USER_EXTENSION_ID_30 };

	std::string ToUtf8(const CString& s) { return std::string(CT2CA(s, CP_UTF8)); }
	CString FromUtf8(const std::string& s) { return CString(CA2T(s.c_str(), CP_UTF8)); }

	CString SystemErrorText(DWORD code)
	{
		LPTSTR buffer = nullptr;
		::FormatMessage(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, code, 0,
			reinterpret_cast<LPTSTR>(&buffer), 0, nullptr);
		CString s = buffer ? buffer : _T("");
		if (buffer) ::LocalFree(buffer);
		return s.Trim();
	}

	bool UsesFileVariables(const CString& text)
	{
		for (const auto& v : UserExtensions::Variables())
			if (text.Find(v.token) != -1) return true;
		return text.Find(_T("$(ALL_TEXT)")) != -1;
	}

	// replaces every token: quoted, unless the user already put it in quotes; quotes inside the value are escaped
	void ReplaceToken(CString& text, LPCTSTR token, const CString& value, bool quote)
	{
		CString escaped = value;
		if (quote) escaped.Replace(_T("\""), _T("\\\""));
		const int len = static_cast<int>(_tcslen(token));
		for (int at = text.Find(token); at != -1; at = text.Find(token, at))
		{
			const bool quoted = !quote || (at > 0 && text[at - 1] == _T('"'));
			const CString insert = quoted ? escaped : _T("\"") + escaped + _T("\"");
			text = text.Left(at) + insert + text.Mid(at + len);
			at += insert.GetLength();
		}
	}

	CString UserFolder()
	{
		TCHAR path[MAX_PATH] = {};
		return ::GetEnvironmentVariable(_T("USERPROFILE"), path, MAX_PATH) ? CString(path) : PathUtils::GetWindowSystemPath();
	}
}

namespace UserExtensions
{
	const std::vector<Variable>& Variables()
	{
		static const std::vector<Variable> list = {
			{ _T("$(VAR_FILE_PATH)"), _T("Full path of the file"), false },
			{ _T("$(VAR_FILE_NAME)"), _T("Name of the file"), false },
			{ _T("$(VAR_FILE_EXT)"), _T("Extension of the file"), false },
			{ _T("$(VAR_FILE_DIR)"), _T("Folder of the file"), false },
			{ _T("$(VAR_EDIT_LINE_NUMBER)"), _T("Line number at the caret"), true },
			{ _T("$(VAR_EDIT_POSITION)"), _T("Caret position"), true },
			{ _T("$(VAR_EDIT_SELECTED_TEXT)"), _T("Selected text"), true },
			{ _T("$(VAR_EDIT_ALL_TEXT)"), _T("All text of the file"), true } };
		return list;
	}

	bool Expand(const Extension& ext, CString& command, CString& folder)
	{
		command = ext.command;
		folder = ext.startIn;
		CDocument* pDoc = AppUtils::GetMDIActiveDocument();
		const CString path = pDoc ? pDoc->GetPathName() : CString();
		const bool saved = !path.IsEmpty() && ::PathFileExists(path);
		if (folder.IsEmpty()) folder = saved ? _T("$(VAR_FILE_DIR)") : UserFolder();
		if (!UsesFileVariables(command) && !UsesFileVariables(folder)) return true;
		if (!saved) return false;

		const CString dir = PathUtils::GetContainerPath(path);
		ReplaceToken(command, _T("$(VAR_FILE_PATH)"), path, true);
		ReplaceToken(command, _T("$(VAR_FILE_NAME)"), ::PathFindFileName(path), true);
		ReplaceToken(command, _T("$(VAR_FILE_EXT)"), PathUtils::GetFileExtention(path), true);
		ReplaceToken(command, _T("$(VAR_FILE_DIR)"), dir, true);
		CString line, position, selected, all;
		auto* pEditorDoc = dynamic_cast<CEditorDoc*>(pDoc);
		if (CEditorCtrl* pEditor = pEditorDoc ? pEditorDoc->GetEditorCtrl() : nullptr)
		{
			line.Format(_T("%d"), pEditor->GetCurrentLine());
			position.Format(_T("%d"), pEditor->GetCurrentPosition());
			selected = pEditor->GetSelectedText();
			if (command.Find(_T("$(VAR_EDIT_ALL_TEXT)")) != -1 || command.Find(_T("$(ALL_TEXT)")) != -1) pEditor->GetText(all);
		}
		ReplaceToken(command, _T("$(VAR_EDIT_LINE_NUMBER)"), line, true);
		ReplaceToken(command, _T("$(VAR_EDIT_POSITION)"), position, true);
		ReplaceToken(command, _T("$(VAR_EDIT_SELECTED_TEXT)"), selected, true);
		ReplaceToken(command, _T("$(VAR_EDIT_ALL_TEXT)"), all, true);
		ReplaceToken(command, _T("$(ALL_TEXT)"), all, true); // the name of older versions
		// the folder is a path, never quoted
		ReplaceToken(folder, _T("$(VAR_FILE_DIR)"), dir, false);
		ReplaceToken(folder, _T("$(VAR_FILE_PATH)"), dir, false);
		return true;
	}

	bool Run(const Extension& ext)
	{
		if (CString(ext.command).Trim().IsEmpty()) return false;
		CDocument* pDoc = AppUtils::GetMDIActiveDocument();
		if (ext.saveFirst && pDoc && pDoc->IsModified() && !pDoc->GetPathName().IsEmpty())
		{
			AfxGetMainWnd()->SendMessage(WM_COMMAND, ID_FILE_SAVE);
			if (pDoc->IsModified()) return false; // the save failed or was cancelled
		}
		CString command, folder;
		if (!Expand(ext, command, folder))
		{
			Msg::Show("Extension.NoFilePath");
			return false;
		}
		if (!::PathIsDirectory(folder))
		{
			Msg::Show("Extension.Folder.NotFound", { { L"name", ext.name }, { L"folder", folder } });
			return false;
		}
		CString line = ext.keepConsole ? _T("cmd.exe /s /k \"") + command + _T("\"") : command;
		STARTUPINFO si = { sizeof(si) };
		PROCESS_INFORMATION pi = {};
		const BOOL ok = ::CreateProcess(nullptr, line.GetBuffer(), nullptr, nullptr, FALSE,
			ext.keepConsole ? CREATE_NEW_CONSOLE : 0, nullptr, folder, &si, &pi);
		line.ReleaseBuffer();
		if (!ok)
		{
			const DWORD error = ::GetLastError();
			Log::Write(Log::Level::Error, Log::Component::Extensions, _T("Unable to run the extension \"") + ext.name + _T("\": ") + command);
			Msg::Show("Extension.Run.Failed", { { L"name", ext.name }, { L"reason", SystemErrorText(error) }, { L"command", command } });
			return false;
		}
		::CloseHandle(pi.hThread);
		::CloseHandle(pi.hProcess);
		Log::Write(Log::Level::Info, Log::Component::Extensions, _T("Ran the extension \"") + ext.name + _T("\": ") + command);
		return true;
	}
}

using UserExtensions::Extension;

CString CUserExtension::FilePath()
{
	return PathUtils::GetVinaTextAppDataPath() + _T("user-extensions.json");
}

void CUserExtension::Load()
{
	m_Items.clear();
	const CString path = FilePath();
	if (!::PathFileExists(path))
	{
		ImportLegacy();
		return;
	}
	std::string text;
	PathUtils::OpenFileBinaryMode(path, text);
	if (text.compare(0, 3, "\xEF\xBB\xBF") == 0) text.erase(0, 3);
	picojson::value root;
	const std::string error = picojson::parse(root, text);
	if (!error.empty() || !root.is<picojson::object>() || !root.get("extensions").is<picojson::array>())
	{
		Log::Write(Log::Level::Warning, Log::Component::Extensions, _T("The user extensions could not be read: ") + path);
		return;
	}
	for (const picojson::value& v : root.get("extensions").get<picojson::array>())
	{
		if (!v.is<picojson::object>() || m_Items.size() >= USER_EXTENSIONS_MAX) continue;
		Extension ext;
		auto text_of = [&](const char* key) { const picojson::value& x = v.get(key); return x.is<std::string>() ? FromUtf8(x.get<std::string>()) : CString(); };
		auto flag_of = [&](const char* key) { const picojson::value& x = v.get(key); return x.is<bool>() && x.get<bool>(); };
		ext.name = text_of("name");
		ext.command = text_of("command");
		ext.startIn = text_of("startIn");
		ext.keepConsole = flag_of("keepConsole");
		ext.saveFirst = flag_of("saveFirst");
		if (!ext.name.IsEmpty() && !ext.command.IsEmpty()) m_Items.push_back(ext);
	}
}

bool CUserExtension::Save(const std::vector<Extension>& items)
{
	picojson::array list;
	for (const Extension& ext : items)
	{
		picojson::object o;
		o["name"] = picojson::value(ToUtf8(ext.name));
		o["command"] = picojson::value(ToUtf8(ext.command));
		if (!ext.startIn.IsEmpty()) o["startIn"] = picojson::value(ToUtf8(ext.startIn));
		o["keepConsole"] = picojson::value(ext.keepConsole);
		o["saveFirst"] = picojson::value(ext.saveFirst);
		list.push_back(picojson::value(o));
	}
	picojson::object root;
	root["version"] = picojson::value(1.0);
	root["extensions"] = picojson::value(list);
	const std::string text = picojson::value(root).serialize(true);
	CFile file;
	if (!file.Open(FilePath(), CFile::modeCreate | CFile::modeWrite | CFile::typeBinary)) return false;
	file.Write(text.data(), static_cast<UINT>(text.size()));
	file.Close();
	m_Items = items;
	return true;
}

// the text file of older versions: EXTENSION_BEGIN / Extension_Name: / Extension_CMD: /
// Extension_Run_From_Directory: / Extension_Keep_Console: Yes / EXTENSION_END
bool CUserExtension::ImportLegacy()
{
	const CString legacy = PathUtils::GetVinaTextPackagePath() + _T("extension-packages\\user-extensions.dat");
	CStdioFile file;
	if (!::PathFileExists(legacy) || !file.Open(legacy, CFile::modeRead | CFile::shareDenyWrite)) return false;
	std::vector<Extension> items;
	Extension ext;
	bool inside = false;
	CString line;
	while (file.ReadString(line))
	{
		line.Trim();
		auto value = [&]() { return line.Mid(line.Find(_T(':')) + 1).Trim(); };
		if (line.Find(_T("EXTENSION_BEGIN")) == 0) { inside = true; ext = Extension(); }
		else if (line.Find(_T("EXTENSION_END")) == 0)
		{
			if (inside && !ext.name.IsEmpty() && !ext.command.IsEmpty() && items.size() < USER_EXTENSIONS_MAX) items.push_back(ext);
			inside = false;
		}
		else if (!inside) continue;
		else if (line.Find(_T("Extension_Name:")) == 0) ext.name = value();
		else if (line.Find(_T("Extension_CMD:")) == 0) ext.command = value();
		else if (line.Find(_T("Extension_Run_From_Directory:")) == 0) ext.startIn = value();
		else if (line.Find(_T("Extension_Keep_Console:")) == 0) ext.keepConsole = value().CompareNoCase(_T("Yes")) == 0;
	}
	file.Close();
	if (!Save(items)) return false;
	CString note;
	note.Format(_T("Imported %d user extension(s) from %s into %s."), static_cast<int>(items.size()), legacy.GetString(), FilePath().GetString());
	Log::Write(Log::Level::Info, Log::Component::Extensions, note);
	return true;
}

void CUserExtension::BuildMenu(CMenu* pExtensionsMenu)
{
	if (!pExtensionsMenu) return;
	for (UINT id : m_MenuIds) pExtensionsMenu->DeleteMenu(id, MF_BYCOMMAND);
	m_MenuIds.clear();
	MenuUtils::Tidy(pExtensionsMenu); // the separator before the extensions
	for (size_t i = 0; i < m_Items.size() && i < USER_EXTENSIONS_MAX; ++i)
	{
		if (i == 0) pExtensionsMenu->AppendMenu(MF_SEPARATOR, 0, _T(""));
		CString text = m_Items[i].name;
		text.Replace(_T("&"), _T("&&"));
		pExtensionsMenu->AppendMenu(MF_STRING, MENU_IDS[i], text);
		m_MenuIds.push_back(MENU_IDS[i]);
	}
}

void CUserExtension::InvokeCommand(UINT nIDExtension)
{
	for (size_t i = 0; i < m_MenuIds.size() && i < m_Items.size(); ++i)
	{
		if (m_MenuIds[i] == nIDExtension)
		{
			UserExtensions::Run(m_Items[i]);
			return;
		}
	}
	Msg::Show("Extension.Data.NotFound");
}
