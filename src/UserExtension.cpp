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
#include "OSUtil.h"
#include "SyntaxEngine.h"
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

	enum class Target { Program, Console, Folder };
	typedef std::vector<std::pair<CString, CString>> Values; // token, value

	bool Uses(const CString& text, const Values& values)
	{
		for (const auto& v : values)
			if (text.Find(v.first) != -1) return true;
		return false;
	}

	// One pass over the user's text: what a value holds is never taken for a variable. In a command a value is one argument:
	// put in quotes, unless the user's text has them open already; quotes and the backslashes before them are escaped as
	// programs read them. In a console a quote is doubled instead: cmd.exe then still sees the value inside quotes and runs
	// nothing of it; a line break would end the command there, so it becomes a space.
	CString Substitute(const CString& text, const Values& values, Target target)
	{
		CString out;
		bool open = false;
		for (int i = 0; i < text.GetLength();)
		{
			const std::pair<CString, CString>* found = nullptr;
			if (text[i] == _T('$'))
				for (const auto& v : values)
					if (_tcsncmp(static_cast<LPCTSTR>(text) + i, v.first, v.first.GetLength()) == 0) { found = &v; break; }
			if (!found)
			{
				if (text[i] == _T('"')) open = !open;
				out += text[i++];
				continue;
			}
			i += found->first.GetLength();
			CString value = found->second;
			if (target == Target::Folder) { out += value; continue; }
			if (target == Target::Console)
			{
				value.Replace(_T("\r\n"), _T(" "));
				value.Replace(_T('\n'), _T(' '));
				value.Replace(_T('\r'), _T(' '));
			}
			if (!open) out += _T('"');
			int slashes = 0;
			for (int k = 0; k < value.GetLength(); ++k)
			{
				const TCHAR c = value[k];
				if (c == _T('"'))
				{
					for (; slashes > 0; --slashes) out += _T('\\');
					out += target == Target::Console ? _T('"') : _T('\\');
				}
				slashes = c == _T('\\') ? slashes + 1 : 0;
				out += c;
			}
			const bool quoteFollows = !open || (i < text.GetLength() && text[i] == _T('"'));
			for (; quoteFollows && slashes > 0; --slashes) out += _T('\\');
			if (!open) out += _T('"');
		}
		return out;
	}

	CString ProgramOf(const CString& command)
	{
		const bool quoted = command[0] == _T('"');
		int end = quoted ? command.Find(_T('"'), 1) : command.Find(_T(' '));
		if (end == -1) end = command.GetLength();
		return command.Mid(quoted ? 1 : 0, quoted ? end - 1 : end);
	}

	CString Shortened(const CString& text)
	{
		return text.GetLength() <= 300 ? text : text.Left(300) + _T("...");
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
			{ _T("$(VAR_FILE_PATH)"), Loc::Item{ "extensions.full_path_of_the_file", L"Full path of the file" }, false },
			{ _T("$(VAR_FILE_NAME)"), Loc::Item{ "extensions.name_of_the_file", L"Name of the file" }, false },
			{ _T("$(VAR_FILE_EXT)"), Loc::Item{ "extensions.extension_of_the_file", L"Extension of the file" }, false },
			{ _T("$(VAR_FILE_DIR)"), Loc::Item{ "extensions.folder_of_the_file", L"Folder of the file" }, false },
			{ _T("$(VAR_EDIT_LINE_NUMBER)"), Loc::Item{ "extensions.line_number_at_the_caret", L"Line number at the caret" }, true },
			{ _T("$(VAR_EDIT_POSITION)"), Loc::Item{ "extensions.caret_position", L"Caret position" }, true },
			{ _T("$(VAR_EDIT_SELECTED_TEXT)"), Loc::Item{ "extensions.selected_text", L"Selected text" }, true },
			{ _T("$(VAR_EDIT_ALL_TEXT)"), Loc::Item{ "extensions.all_text_of_the_file", L"All text of the file" }, true } };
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
		// Windows runs a batch file with cmd.exe, so its arguments need the quotes of a console too
		const CString type = CString(::PathFindExtension(ProgramOf(command))).MakeLower();
		const Target target = ext.keepConsole || type == _T(".bat") || type == _T(".cmd") ? Target::Console : Target::Program;
		const CString dir = saved ? PathUtils::GetContainerPath(path) : CString();
		const Values file = {
			{ _T("$(VAR_FILE_PATH)"), path },
			{ _T("$(VAR_FILE_NAME)"), ::PathFindFileName(path) },
			{ _T("$(VAR_FILE_EXT)"), PathUtils::GetFileExtention(path) },
			{ _T("$(VAR_FILE_DIR)"), dir } };
		if (!saved && (Uses(command, file) || Uses(folder, file))) return false;
		Values values = file;
		CString line, position, selected, all;
		auto* pEditorDoc = dynamic_cast<CEditorDoc*>(pDoc);
		if (CEditorCtrl* pEditor = pEditorDoc ? pEditorDoc->GetEditorCtrl() : nullptr)
		{
			line.Format(_T("%d"), pEditor->GetCurrentLine());
			position.Format(_T("%d"), pEditor->GetCurrentPosition());
			selected = pEditor->GetSelectedText();
			if (command.Find(_T("$(VAR_EDIT_ALL_TEXT)")) != -1 || command.Find(_T("$(ALL_TEXT)")) != -1) pEditor->GetText(all);
		}
		values.push_back({ _T("$(VAR_EDIT_LINE_NUMBER)"), line });
		values.push_back({ _T("$(VAR_EDIT_POSITION)"), position });
		values.push_back({ _T("$(VAR_EDIT_SELECTED_TEXT)"), selected });
		values.push_back({ _T("$(VAR_EDIT_ALL_TEXT)"), all });
		values.push_back({ _T("$(ALL_TEXT)"), all }); // the name of older versions
		command = Substitute(command, values, target);
		// the folder is a path, never quoted; the path of the file means its folder
		const Values places = { { _T("$(VAR_FILE_PATH)"), dir }, file[1], file[2], file[3] };
		folder = Substitute(folder, places, Target::Folder);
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
		command = OSUtils::ScriptInterpreter(ProgramOf(command)) + command; // CreateProcess starts only programs and batch files
		CString line = ext.keepConsole ? OSUtils::SystemProgramCommand(_T("cmd.exe")) + _T(" /s /k \"") + command + _T("\"") : command;
		STARTUPINFO si = { sizeof(si) };
		PROCESS_INFORMATION pi = {};
		// cmd.exe cuts a longer command off; Windows refuses it for programs (32,767)
		const bool tooLong = ext.keepConsole && line.GetLength() > 8191;
		const BOOL ok = !tooLong && ::CreateProcess(nullptr, line.GetBuffer(), nullptr, nullptr, FALSE,
			ext.keepConsole ? CREATE_NEW_CONSOLE : 0, nullptr, folder, &si, &pi);
		line.ReleaseBuffer();
		if (!ok)
		{
			const DWORD error = tooLong ? ERROR_FILENAME_EXCED_RANGE : ::GetLastError();
			// the command with its variables, not their values: they hold text of the document, and messages are logged too
			Log::Write(Log::Level::Error, Log::Component::Extensions, _T("Unable to run the extension \"") + ext.name + _T("\": ") + ext.command);
			Msg::Show("Extension.Run.Failed", { { L"name", ext.name }, { L"reason", error == ERROR_FILENAME_EXCED_RANGE ? CString(Loc::T("extensions.the_command_is_too_long_with_the_text_of", L"The command is too long with the text of its variables.")) : OSUtils::SystemErrorText(error) }, { L"command", Shortened(ext.command) } });
			return false;
		}
		::CloseHandle(pi.hThread);
		::CloseHandle(pi.hProcess);
		Log::Write(Log::Level::Info, Log::Component::Extensions, _T("Ran the extension \"") + ext.name + _T("\": ") + ext.command);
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
		const CString copy = path + _T(".damaged"); // saving new extensions must not lose the old ones
		::CopyFile(path, copy, FALSE);
		Log::Write(Log::Level::Warning, Log::Component::Extensions, _T("The user extensions could not be read. The file is kept as ") + copy);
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
	if (!Syntax::WriteTextFileAtomic(FilePath(), text)) return false; // the old file stays when the disk is full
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
	note = Loc::F("extensions.imported_user_extension_s_from_into", L"Imported {1} user extension(s) from {2} into {3}.", static_cast<int>(items.size()), legacy.GetString(), FilePath().GetString());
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
		text.Replace(_T('\t'), _T(' ')); // a tab starts the shortcut column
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
