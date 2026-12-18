/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

//////////////////////////////////
// operation system utils

#include "AppSettings.h"

class CMainFrame;

namespace OSUtils
{
	CString     GetGUIDGlobal();
	tm *        GetCurrentTimeEx();
	CString     DateToCStringABDHMSY(tm * time, BOOL bDisableSpecialChar = FALSE);
	LONGLONG    StartBenchmark();
	double	    StopBenchmark(LONGLONG counterBegin);
	void	    LogStopBenchmark(const wchar_t* component, LONGLONG counterBegin, const CString& strMessage); // "message (N ms)" in the log
	void	    CreateProcessAsynchronous(const CString& lpVerb, const CString& cmd, const CString& args, const CString& cDir, BOOL show = FALSE);
	BOOL		CreateWin32Process(CString strCmdLine);
	// "cmd.exe", "powershell.exe", "wsl.exe"...: the quoted full path in the system folder (not searched elsewhere)
	CString		SystemProgramCommand(const CString& strFileName);
	CString		SystemErrorText(DWORD dwError);
	// the start of the command that runs a PowerShell or Python script ("...py.exe" ), empty for other files: Windows often
	// opens these scripts in an editor
	CString		ScriptInterpreter(const CString& strFile);
	// runs a file in a new console window, in its own folder; the window waits for a key at the end
	bool		RunFileInConsole(const CString& strFile, bool bAdmin);
	// runs every line as a command, in one console window that stays open (a single Windows program: without a console)
	bool		RunCommandLines(const CString& strLines, const CString& strFolder);
	void		PatseClipboardToCMD(HWND hCMD);
	CString		GetRegistryAppPath(const CString& strEXEName);
	void        DeleteRegistryKey(const CString& lpSubKey);
	void		OpenFileInWebBrowser(const CString & strEXEName, const CString & strFilePath);
	void	    UseAdministrationHandler();
	void	    RestartApplication();
}