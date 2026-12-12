/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// A console program with predictable output for the terminal integration tests (tests/terminal/run.py).
// usage: vtfixture <mode> [arguments]
//   echo            reads lines (ReadConsoleW: UTF-16, any language) and prints "GOT:<line>" until "quit"
//   colors          SGR 16/256/true-color samples
//   unicode         Vietnamese, Japanese, Chinese, Korean, emoji and combining characters
//   flood <n>       n numbered lines as fast as possible, then "FLOOD-DONE"
//   progress        a progress bar redrawn in place with CR, then "PROGRESS-DONE"
//   altscreen       draws on the alternate screen, waits for a line, leaves it, prints "ALT-DONE"
//   size            prints "SIZE <cols>x<rows>" now and after every resize, until "quit"
//   waitint         prints "READY", waits for Ctrl+C, prints "INTERRUPTED" and exits with 130
//   spawn           starts "vtfixture sleep", prints "CHILD <pid>", then sleeps
//   sleep           sleeps for a minute
//   exitcode <n>    exits with code n
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <string>

static HANDLE out;

static void Write(const std::string& s)
{
	DWORD n = 0;
	WriteFile(out, s.data(), static_cast<DWORD>(s.size()), &n, nullptr);
}

static std::string Utf8(const std::wstring& w)
{
	if (w.empty()) return std::string();
	int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
	std::string s(n, '\0');
	WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), &s[0], n, nullptr, nullptr);
	return s;
}

static bool ReadLine(std::wstring& line)
{
	line.clear();
	HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
	wchar_t buf[512];
	DWORD n = 0;
	if (!ReadConsoleW(in, buf, 511, &n, nullptr) || n == 0) return false;
	line.assign(buf, n);
	while (!line.empty() && (line.back() == L'\r' || line.back() == L'\n')) line.pop_back();
	return true;
}

static volatile LONG g_interrupted = 0;
static BOOL WINAPI CtrlHandler(DWORD type)
{
	if (type == CTRL_C_EVENT) { InterlockedExchange(&g_interrupted, 1); return TRUE; }
	return FALSE;
}

static void PrintSize()
{
	CONSOLE_SCREEN_BUFFER_INFO info;
	if (GetConsoleScreenBufferInfo(out, &info))
	{
		char buf[64];
		sprintf_s(buf, "SIZE %dx%d\r\n", info.srWindow.Right - info.srWindow.Left + 1, info.srWindow.Bottom - info.srWindow.Top + 1);
		Write(buf);
	}
}

int wmain(int argc, wchar_t** argv)
{
	out = GetStdHandle(STD_OUTPUT_HANDLE);
	SetConsoleOutputCP(CP_UTF8);
	DWORD mode = 0;
	GetConsoleMode(out, &mode);
	SetConsoleMode(out, mode | ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
	const std::wstring what = argc > 1 ? argv[1] : L"";

	if (what == L"echo")
	{
		Write("ECHO-READY\r\n");
		std::wstring line;
		while (ReadLine(line))
		{
			if (line == L"quit") break;
			Write("GOT:" + Utf8(line) + "\r\n");
		}
		return 0;
	}
	if (what == L"colors")
	{
		Write("\x1b[31mRED\x1b[0m \x1b[1;32mBOLDGREEN\x1b[0m \x1b[38;5;208mORANGE256\x1b[0m \x1b[38;2;10;20;30mTRUE\x1b[0m \x1b[44mBLUEBG\x1b[0m\r\nCOLORS-DONE\r\n");
		return 0;
	}
	if (what == L"unicode")
	{
		Write(Utf8(L"VI:Ti\x1EBFng Vi\x1EC7t c\x00F3 d\x1EA5u\r\nJA:\x65E5\x672C\x8A9E\r\nZH:\x4E2D\x6587\r\nKO:\xD55C\xAD6D\xC5B4\r\n"));
		Write(Utf8(L"EMOJI:\xD83D\xDE00!\r\nCOMB:e\x0301|\r\nUNICODE-DONE\r\n"));
		return 0;
	}
	if (what == L"flood")
	{
		const int n = argc > 2 ? _wtoi(argv[2]) : 10000;
		std::string chunk;
		char line[128];
		for (int i = 1; i <= n; ++i)
		{
			sprintf_s(line, "L%07d abcdefghijklmnopqrstuvwxyz0123456789\r\n", i);
			chunk += line;
			if (chunk.size() > 32768) { Write(chunk); chunk.clear(); }
		}
		Write(chunk + "FLOOD-DONE\r\n");
		return 0;
	}
	if (what == L"progress")
	{
		for (int i = 0; i <= 100; i += 5)
		{
			char buf[96];
			sprintf_s(buf, "\r[%-20s] %3d%%", std::string(i / 5, '#').c_str(), i);
			Write(buf);
			Sleep(5);
		}
		Write("\r\nPROGRESS-DONE\r\n");
		return 0;
	}
	if (what == L"altscreen")
	{
		Write("BEFORE-ALT\r\n\x1b[?1049h\x1b[H\x1b[2JALT-SCREEN-TEXT\r\n");
		std::wstring line;
		ReadLine(line);
		Write("\x1b[?1049lALT-DONE\r\n");
		return 0;
	}
	if (what == L"size")
	{
		PrintSize();
		HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
		DWORD inMode = 0;
		GetConsoleMode(in, &inMode);
		SetConsoleMode(in, (inMode | ENABLE_WINDOW_INPUT) & ~ENABLE_LINE_INPUT & ~ENABLE_ECHO_INPUT);
		for (;;)
		{
			INPUT_RECORD rec;
			DWORD n = 0;
			if (!ReadConsoleInputW(in, &rec, 1, &n) || n == 0) break;
			if (rec.EventType == WINDOW_BUFFER_SIZE_EVENT) PrintSize();
			if (rec.EventType == KEY_EVENT && rec.Event.KeyEvent.bKeyDown && rec.Event.KeyEvent.uChar.UnicodeChar == L'q') break;
		}
		return 0;
	}
	if (what == L"waitint")
	{
		SetConsoleCtrlHandler(CtrlHandler, TRUE);
		Write("READY\r\n");
		for (int i = 0; i < 1000 && !g_interrupted; ++i) Sleep(10);
		Write(g_interrupted ? "INTERRUPTED\r\n" : "TIMEOUT\r\n");
		return g_interrupted ? 130 : 1;
	}
	if (what == L"spawn")
	{
		wchar_t self[MAX_PATH];
		GetModuleFileNameW(nullptr, self, MAX_PATH);
		std::wstring cmd = L"\"" + std::wstring(self) + L"\" sleep";
		STARTUPINFOW si = { sizeof(si) };
		PROCESS_INFORMATION pi = {};
		if (!CreateProcessW(self, &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) { Write("SPAWN-FAILED\r\n"); return 2; }
		char buf[64];
		sprintf_s(buf, "CHILD %lu\r\n", pi.dwProcessId);
		Write(buf);
		CloseHandle(pi.hThread);
		CloseHandle(pi.hProcess);
		Sleep(60000);
		return 0;
	}
	if (what == L"sleep") { Sleep(60000); return 0; }
	if (what == L"exitcode") return argc > 2 ? _wtoi(argv[2]) : 0;
	Write("unknown mode\r\n");
	return 3;
}
