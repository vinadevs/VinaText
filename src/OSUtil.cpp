/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "Messages.h"
#include "Log.h"
#include "AppUtil.h"
#include "OSUtil.h"
#include "MainFrm.h"
#include "SessionSnapshot.h"

///////////////////////////////// OS Utils //////////////////////////////////////

LONGLONG OSUtils::StartBenchmark()
{
	LONGLONG counterBegin;
	QueryPerformanceCounter((PLARGE_INTEGER)&counterBegin);
	return counterBegin;
}

double OSUtils::StopBenchmark(LONGLONG counterBegin)
{
	LONGLONG counterEnd = 0;
	QueryPerformanceCounter((PLARGE_INTEGER)&counterEnd);
	LONGLONG freq;
	QueryPerformanceFrequency((PLARGE_INTEGER)&freq);
	double dElaspedTime = (double)(counterEnd - counterBegin) / (double)freq;
	return dElaspedTime;
}

void OSUtils::LogStopBenchmark(const wchar_t* component, LONGLONG counterBegin, const CString& strMessage)
{
	const double dMs = StopBenchmark(counterBegin) * 1000.0;
	Log::Writef(Log::Level::Info, component, _T("%s (%.1f ms)"), (LPCTSTR)strMessage, dMs);
}

void OSUtils::CreateProcessAsynchronous(const CString & lpVerb, const CString & cmd, const CString & args, const CString & cDir, BOOL show)
{
	::ShellExecute(::GetDesktopWindow(), lpVerb, cmd, args, cDir, show);
	Log::Write(Log::Level::Info, Log::Component::Tools, cmd + CSTRING_SPACE + args);
}

BOOL OSUtils::CreateWin32Process(CString strCmdLine)
{
	//	IMPORTANT NOTE: IF WE CREATE A PROCESS THAT RUN IN SILENT MODE, BE CAREFULLY WITH JOB ISSUE.
	STARTUPINFO si;
	PROCESS_INFORMATION pi;
	ZeroMemory(&si, sizeof(si));
	si.cb = sizeof(si);
	ZeroMemory(&pi, sizeof(pi));

	LPTSTR szCmdline = strCmdLine.GetBuffer(strCmdLine.GetLength() + 1);
	BOOL bRet = CreateProcessW(NULL,   // No module name (use command line)
		szCmdline,      // Command line
		NULL,           // Process handle not inheritable
		NULL,           // Thread handle not inheritable
		FALSE,          // Set handle inheritance to FALSE
		0,              // No creation flags.
		NULL,           // Use parent's environment block
		NULL,           // Use parent's starting directory.
		&si,            // Pointer to STARTUPINFO structure
		&pi);          // Pointer to PROCESS_INFORMATION structure
	strCmdLine.ReleaseBuffer();
	if (!bRet)
	{
		DWORD nCode = ::GetLastError();
		TRACE("CreateProcess Failed code: %d\n", nCode);
		Log::Write(Log::Level::Error, Log::Component::Tools, _T("Failed to run ") + strCmdLine);
		return FALSE;
	}
	DELETE_WIN32_HANDLE(pi.hProcess);
	DELETE_WIN32_HANDLE(pi.hThread);
	Log::Write(Log::Level::Info, Log::Component::Tools, strCmdLine);
	return TRUE;
}

CString OSUtils::SystemProgramCommand(const CString& strFileName)
{
	TCHAR szSystem[MAX_PATH] = {};
	const UINT n = ::GetSystemDirectory(szSystem, MAX_PATH);
	if (n == 0 || n >= MAX_PATH) return strFileName;
	CString strPath = szSystem;
	strPath += strFileName.CompareNoCase(_T("powershell.exe")) == 0 ? _T("\\WindowsPowerShell\\v1.0\\powershell.exe") : _T("\\") + strFileName;
	return _T("\"") + strPath + _T("\"");
}

CString OSUtils::SystemErrorText(DWORD dwError)
{
	LPTSTR buffer = nullptr;
	::FormatMessage(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, dwError, 0,
		reinterpret_cast<LPTSTR>(&buffer), 0, nullptr);
	CString s = buffer ? buffer : _T("");
	if (buffer) ::LocalFree(buffer);
	return s.Trim();
}

CString OSUtils::ScriptInterpreter(const CString& strFile)
{
	const CString strExt = CString(::PathFindExtension(strFile)).MakeLower();
	if (strExt == _T(".ps1")) return SystemProgramCommand(_T("powershell.exe")) + _T(" -File ");
	if (strExt != _T(".py") && strExt != _T(".pyw")) return CString();
	for (LPCTSTR szProgram : { _T("py.exe"), _T("python.exe") })
	{
		TCHAR szPath[MAX_PATH] = {};
		const DWORD n = ::SearchPath(nullptr, szProgram, nullptr, MAX_PATH, szPath, nullptr);
		if (n > 0 && n < MAX_PATH) return _T("\"") + CString(szPath) + _T("\" ");
	}
	return CString();
}

bool OSUtils::RunFileInConsole(const CString& strFile, bool bAdmin)
{
	// pushd: an elevated console starts in the system folder, and cmd.exe cannot start in a network folder
	const CString strName = ::PathFindFileName(strFile);
	const CString strFolder = strFile.Left(strFile.GetLength() - strName.GetLength());
	const CString strParameters = _T("/s /c \"pushd \"") + strFolder + _T("\" & ") + ScriptInterpreter(strFile) + _T("\"") + strFile + _T("\" & pause\"");
	CString strShell = SystemProgramCommand(_T("cmd.exe"));
	strShell.Trim(_T('"'));
	SHELLEXECUTEINFO info = { sizeof(info) };
	info.fMask = SEE_MASK_FLAG_NO_UI | SEE_MASK_NOASYNC;
	info.hwnd = AfxGetMainWnd()->GetSafeHwnd();
	info.lpVerb = bAdmin ? _T("runas") : _T("open");
	info.lpFile = strShell;
	info.lpParameters = strParameters;
	info.nShow = SW_SHOWNORMAL;
	if (::ShellExecuteEx(&info))
	{
		Log::Write(Log::Level::Info, Log::Component::Tools, (bAdmin ? _T("Ran as administrator: ") : _T("Ran: ")) + strFile);
		return true;
	}
	const DWORD dwError = ::GetLastError();
	if (dwError != ERROR_CANCELLED) Msg::Show("Tools.Run.Failed", { { L"what", strName }, { L"reason", SystemErrorText(dwError) } }); // cancelled: No in the Windows question
	return false;
}

namespace
{
	// the first word of a command is a Windows program (not a console program, a script or a command of cmd.exe)
	bool StartsWindowsProgram(const CString& strCommand)
	{
		CString strProgram = strCommand;
		if (strProgram[0] == _T('"'))
		{
			const int nEnd = strProgram.Find(_T('"'), 1);
			strProgram = nEnd == -1 ? strProgram.Mid(1) : strProgram.Mid(1, nEnd - 1);
		}
		else
		{
			const int nEnd = strProgram.FindOneOf(_T(" \t"));
			if (nEnd != -1) strProgram = strProgram.Left(nEnd);
		}
		TCHAR szPath[MAX_PATH] = {};
		LPTSTR szFile = nullptr;
		const DWORD n = ::SearchPath(nullptr, strProgram, _T(".exe"), MAX_PATH, szPath, &szFile);
		if (n == 0 || n >= MAX_PATH) return false;
		SHFILEINFO info = {};
		return HIWORD(::SHGetFileInfo(szPath, 0, &info, sizeof(info), SHGFI_EXETYPE)) != 0;
	}
}

bool OSUtils::RunCommandLines(const CString& strLines, const CString& strFolder)
{
	CString strAll, strLast;
	int nCommands = 0;
	bool bContinued = false;
	for (int nPos = 0; nPos >= 0 && nPos <= strLines.GetLength();)
	{
		int nEnd = strLines.Find(_T('\n'), nPos);
		if (nEnd == -1) nEnd = strLines.GetLength();
		CString strLine = strLines.Mid(nPos, nEnd - nPos);
		strLine.Trim();
		nPos = nEnd + 1;
		if (strLine.IsEmpty()) { bContinued = false; continue; }
		if (!bContinued) { if (nCommands++) strAll += _T(" & "); }
		else strAll += _T(' ');
		bContinued = strLine.Right(1) == _T("^"); // the command goes on in the next line
		if (bContinued) strLine.Truncate(strLine.GetLength() - 1);
		strAll += strLine;
	}
	if (strAll.IsEmpty()) return false;

	TCHAR szUser[MAX_PATH] = {};
	::GetEnvironmentVariable(_T("USERPROFILE"), szUser, MAX_PATH);
	const CString strStartIn = strFolder.IsEmpty() ? CString(szUser) : strFolder;
	const bool bWindowsProgram = nCommands == 1 && strAll.FindOneOf(_T("&|<>%")) == -1 && StartsWindowsProgram(strAll);
	CString strCommand = bWindowsProgram ? strAll : SystemProgramCommand(_T("cmd.exe")) + _T(" /s /k \"") + strAll + _T("\"");
	STARTUPINFO si = { sizeof(si) };
	PROCESS_INFORMATION pi = {};
	DWORD dwError = ERROR_SUCCESS;
	if (!bWindowsProgram && strCommand.GetLength() > 8191) dwError = ERROR_FILENAME_EXCED_RANGE; // cmd.exe would cut it off
	else
	{
		const BOOL bRan = ::CreateProcess(nullptr, strCommand.GetBuffer(), nullptr, nullptr, FALSE, bWindowsProgram ? 0 : CREATE_NEW_CONSOLE,
			nullptr, strStartIn.IsEmpty() ? nullptr : static_cast<LPCTSTR>(strStartIn), &si, &pi);
		if (!bRan) dwError = ::GetLastError();
		strCommand.ReleaseBuffer();
	}
	if (dwError != ERROR_SUCCESS)
	{
		Msg::Show("Tools.Run.Failed", { { L"what", CString(Loc::T("run.the_selected_text", L"the selected text")) }, { L"reason", SystemErrorText(dwError) } });
		return false;
	}
	::CloseHandle(pi.hThread);
	::CloseHandle(pi.hProcess);
	Log::Writef(Log::Level::Info, Log::Component::Tools, _T("Ran the selected text (%d command(s))"), nCommands); // not the text: it can hold a password
	return true;
}


#define CMD_PATSE_COMMAND 0xfff1
void OSUtils::PatseClipboardToCMD(HWND hCMD)
{
	if (hCMD)
	{
		SendMessage(hCMD, WM_COMMAND, CMD_PATSE_COMMAND, 0);
	}
}

CString OSUtils::GetRegistryAppPath(const CString & strEXEName)
{
	CString strFullPath = _T("");
	TCHAR valData[MAX_PATH] = { '\0' };
	DWORD valDataLen = MAX_PATH * sizeof(TCHAR);
	DWORD valType;
	HKEY hKey2Check = NULL;
	CString strAppEntry = _T("SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths\\");
	strAppEntry += strEXEName;
	::RegOpenKeyEx(HKEY_LOCAL_MACHINE, strAppEntry, 0, KEY_READ, &hKey2Check);
	::RegQueryValueEx(hKey2Check, _T(""), nullptr, &valType, reinterpret_cast<LPBYTE>(valData), &valDataLen);
	if (hKey2Check && valData[0] != '\0')
	{
		strFullPath = valData;
	}
	::RegCloseKey(hKey2Check);
	return strFullPath;
}

void OSUtils::DeleteRegistryKey(const CString& lpSubKey)
{
	HKEY hKey;
	LONG result = RegOpenKeyEx(HKEY_CURRENT_USER, _T("Software"), 0, KEY_WRITE, &hKey);
	if (result == ERROR_SUCCESS)
	{
		result = RegDeleteTree(hKey, lpSubKey);
		if (result != ERROR_SUCCESS)
		{
			assert(FALSE);
		}
		RegCloseKey(hKey);
	}
	else
	{
		assert(FALSE);
	}
}

void OSUtils::OpenFileInWebBrowser(const CString& strEXEName, const CString& strFilePath)
{
	if (strEXEName.Find(_T("MicrosoftEdge")) != -1)
	{
		::ShellExecute(NULL, _T("open"), strFilePath, NULL, NULL, SW_SHOW);
	}
	else
	{
		CString strAppPath = OSUtils::GetRegistryAppPath(strEXEName);
		if (strAppPath.IsEmpty())
		{
			int nAnwser = Msg::Show("Application.Browser.NotInstalled", { { L"browser", strEXEName } });
			if (IDYES == nAnwser)
			{
				::ShellExecute(NULL, _T("open"), strFilePath, NULL, NULL, SW_SHOW);
			}
		}
		else
		{
			::ShellExecute(NULL, TEXT("open"), strAppPath, ESCAPSE_STRING_WITH_QUOTE(strFilePath), NULL, SW_SHOWNORMAL);
		}
	}
}

CString OSUtils::GetGUIDGlobal()
{
	CString strListID(L"ERROR_GUIID");
	RPC_WSTR guidStr;
	GUID guid;
	HRESULT hr = CoCreateGuid(&guid);
	if (hr == S_OK)
	{
		if (UuidToString(&guid, &guidStr) == RPC_S_OK)
		{
			strListID = (LPTSTR)guidStr;
			RpcStringFree(&guidStr);
		}
	}
	return strListID;
}

tm* OSUtils::GetCurrentTimeEx()
{
	auto now = std::chrono::system_clock::now();
	std::time_t now_c = std::chrono::system_clock::to_time_t(now);
	struct tm* currentDate = std::localtime(&now_c);
	return currentDate;
}

CString OSUtils::DateToCStringABDHMSY(tm * time, BOOL bDisableSpecialChar)
{
	const int BUFFER_SIZE = 256;
	char* lOutString = new char[BUFFER_SIZE];
	if (bDisableSpecialChar)
	{
		strftime(lOutString, BUFFER_SIZE, "%a %b %d %H-%M-%S %Y", time);
	}
	else
	{
		strftime(lOutString, BUFFER_SIZE, "%a %b %d %H:%M:%S %Y", time);
	}
	CString strTime(lOutString);
	DELETE_POINTER_CPP_ARRAY(lOutString)
	return strTime;
}

#define SUCCESS_SHELL_EXEC_RET 32
void OSUtils::UseAdministrationHandler()
{
	if (IDYES == Msg::Show("Application.Elevate.Ask"))
	{
		CString strPathVinaTextExe = PathUtils::GetVinaTextExePath();
		if (PathFileExists(strPathVinaTextExe))
		{
			// the unsaved changes (also the one that could not be saved) and the open tabs go to the new process
			if (!SessionSnapshot::PrepareHandOver()) return;
			const intptr_t bRet = reinterpret_cast<intptr_t>(::ShellExecute(AppUtils::GetMainFrame()->GetSafeHwnd(), TEXT("runas"), strPathVinaTextExe, _T(" -openWithAdminRight "), NULL, SW_SHOW));
			if (bRet > SUCCESS_SHELL_EXEC_RET)
			{
				SessionSnapshot::CompleteHandOver();
				AppUtils::GetMainFrame()->DestroyWindow();
			}
			else
			{
				SessionSnapshot::CancelHandOver();
				if (bRet != SE_ERR_ACCESSDENIED) Msg::Show("Application.Elevate.Failed"); // access denied: the UAC prompt was declined
			}
		}
		else
		{
			CString strMsg; strMsg.Format(_T("[Path Error] \"%s\" does not exist...\n"), strPathVinaTextExe);
			Log::Write(Log::Level::Info, Log::Component::Tools, strMsg);
		}
	} 
}

void OSUtils::RestartApplication()
{
	CString strPathVinaTextExe = PathUtils::GetVinaTextExePath();
	if (PathFileExists(strPathVinaTextExe))
	{
		if (!SessionSnapshot::PrepareHandOver()) return;
		const BOOL bRet = OSUtils::CreateWin32Process(strPathVinaTextExe + _T(" -restartApplication "));
		if (!bRet)
		{
			SessionSnapshot::CancelHandOver();
			Msg::Show("Application.Restart.Failed");
		}
		else
		{
			SessionSnapshot::CompleteHandOver();
			AppUtils::GetMainFrame()->DestroyWindow();
		}
	}
	else
	{
		CString strMsg; strMsg.Format(_T("[Path Error] \"%s\" does not exist...\n"), strPathVinaTextExe);
		Log::Write(Log::Level::Info, Log::Component::Tools, strMsg);
	}
}
