/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "CommandLine.h"
#include "CommandLine.h"

#pragma warning (disable:4312)

CCommandLineInfoEx::CCommandLineInfoEx()
{
}

CCommandLineInfoEx::~CCommandLineInfoEx()
{
}

void CCommandLineInfoEx::ParseParam(const TCHAR* pszParam, BOOL bFlag, BOOL bLast)
{
	CString strParam(pszParam);
	if (bFlag)
	{
		if (strParam == _T("moveFileToNewInstance"))
		{
			m_cmdOption = VINATEXT_CMD_OPTION::VINATEXT_CMD_MOVE_TO_NEW_WINDOW;
			return;
		}
		else if (strParam == _T("openWithAdminRight"))
		{
			m_cmdOption = VINATEXT_CMD_OPTION::VINATEXT_CMD_REOPEN_WITH_ADMIN_RIGHT;
			return;
		}
		else if (strParam == _T("restartApplication"))
		{
			m_cmdOption = VINATEXT_CMD_OPTION::VINATEXT_CMD_RESTART_APP;
			return;
		}
		else if (strParam.CompareNoCase(_T("safeMode")) == 0)
		{
			m_cmdOption = VINATEXT_CMD_OPTION::VINATEXT_CMD_SAFE_MODE;
			return;
		}
	}
	else if (m_nShellCommand != FilePrintTo && !strParam.IsEmpty())
	{
		m_vecFileNames.push_back(strParam);
	}
	CCommandLineInfo::ParseParam(pszParam, bFlag, bLast);
}

////////////////////////////////////////////////////////////////////////

BOOL CConsoleHepler::m_bOutToNamedPipe = FALSE;
CString CConsoleHepler::m_strPipeName = PIPE_CMD_OUTPUT_CONSOLE
HANDLE CConsoleHepler::m_hNamedPipe = INVALID_HANDLE_VALUE;
BOOL CConsoleHepler::m_bConsoleReady = FALSE;

CConsoleHepler::CConsoleHepler()
{
}

CConsoleHepler::~CConsoleHepler()
{
	Close();
}

void CConsoleHepler::SetOutputToNamedPipe(BOOL bOutToNamedPipe)
{
	m_bOutToNamedPipe = bOutToNamedPipe;
}

BOOL CConsoleHepler::Open()
{
	if (m_bConsoleReady ||   // The console is already Open and Ready
		m_bOutToNamedPipe)  // Or the output goes to a named pipe
		return TRUE;

	// Standard output
	if (!m_bOutToNamedPipe)
	{
		FreeConsole(); // This is done to prevent "Access denied" error

		BOOL bConsoleExists = FALSE;

		if (AttachConsole(ATTACH_PARENT_PROCESS))
		{
			bConsoleExists = TRUE;
		}
		else if (AllocConsole()) // If still it's not possible to attach the console to the parent console (or there is no parent console) try to alloc our own new console
		{
			bConsoleExists = TRUE;
		}

		// Now we have a console, try to redirect GUI stdout to it
		if (bConsoleExists)
		{
			if (RedirectStdOut())
				m_bConsoleReady = TRUE;
			else
				m_bConsoleReady = FALSE;
		}
		else
			m_bConsoleReady = FALSE;

		if (m_bConsoleReady)
			_tsetlocale(LC_ALL, _T(""));  // Set Console output to the System's locale settings
	}

	return m_bConsoleReady;
}

BOOL CConsoleHepler::Close()
{
	if (!m_bOutToNamedPipe)
	{
		m_bConsoleReady = FALSE;
		return FreeConsole();
	}
	return TRUE;
}

void CConsoleHepler::Write(LPCTSTR szText)
{
	CString stText(szText);

	if (m_bConsoleReady)
	{
		if (!m_bOutToNamedPipe) // stdout
		{
			int nCharCnt;
			HANDLE std_out = GetStdHandle(STD_OUTPUT_HANDLE);
			WriteConsole(std_out, (const char*)(LPCTSTR)stText, (DWORD)stText.GetLength(), (LPDWORD)&nCharCnt, NULL);
		}
		else // named pipe
		{
			WriteNamedPipe(szText);
		}
	}
}

void CConsoleHepler::WriteLine(LPCTSTR szText)
{
	CString stNewLine(szText);
	stNewLine += _T("\n");

	if (m_bConsoleReady)
	{
		Write(stNewLine);
	}
}

BOOL CConsoleHepler::RedirectStdOut()
{
	int osfh = _open_osfhandle((intptr_t)GetStdHandle(STD_OUTPUT_HANDLE), 8); // 8 = Append mode
	if ((HANDLE)osfh != INVALID_HANDLE_VALUE)
	{
		*stdout = *_tfdopen(osfh, _T("a"));	// Open in append mode
		return TRUE;
	}
	else
	{
		return FALSE;
	}
}

void CConsoleHepler::SetNamedPipeName(const CString& stPipeName)
{
	m_strPipeName = stPipeName;
}

BOOL CConsoleHepler::WriteNamedPipe(const CString& stMsg)
{
	if (m_hNamedPipe == INVALID_HANDLE_VALUE) return FALSE;
	// one message: the text and its terminating zero, at most 4096 bytes (the size of the pipe buffer)
	CStringA sMsgA(stMsg);
	const DWORD nBytes = static_cast<DWORD>((std::min)(sMsgA.GetLength(), 4095)) + 1;
	std::string message(sMsgA.GetString(), nBytes - 1);
	message.push_back('\0');
	DWORD dwWritten = 0;
	if (!::WriteFile(m_hNamedPipe, message.data(), nBytes, &dwWritten, nullptr))
	{
		return FALSE;
	}
	::FlushFileBuffers(m_hNamedPipe);
	return TRUE;
}

void CConsoleHepler::CloseNamedPipe()
{
	if (m_hNamedPipe != INVALID_HANDLE_VALUE)
	{
		::DisconnectNamedPipe(m_hNamedPipe);
		::CloseHandle(m_hNamedPipe);
		m_hNamedPipe = INVALID_HANDLE_VALUE;
	}
}

BOOL CConsoleHepler::IsOutputToNamedPipe()
{
	return m_bOutToNamedPipe;
}

void CConsoleHepler::CreateNamedPipe()
{
	if (m_strPipeName.IsEmpty() || m_hNamedPipe != INVALID_HANDLE_VALUE)
	{
		return;
	}

	// the server end of the pipe: one client, messages of up to 4096 bytes
	m_hNamedPipe = ::CreateNamedPipe(m_strPipeName, PIPE_ACCESS_DUPLEX, PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1, 4096, 4096, 1, nullptr);
	if (m_hNamedPipe == INVALID_HANDLE_VALUE)
	{
		return;
	}

	// blocks until a client connects (a client that connected first is fine too)
	if (!::ConnectNamedPipe(m_hNamedPipe, nullptr) && ::GetLastError() != ERROR_PIPE_CONNECTED)
	{
		::CloseHandle(m_hNamedPipe);
		m_hNamedPipe = INVALID_HANDLE_VALUE;
		return;
	}

	m_bConsoleReady = TRUE;

}