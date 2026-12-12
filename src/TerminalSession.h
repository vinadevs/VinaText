/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// One shell process running in a Windows pseudoconsole (ConPTY, Windows 10 1809 and later).
//
//  - the shell and everything it starts are in a job object: closing the session ends them (no orphans), unless a
//    process breaks away from the job on purpose (CREATE_BREAKAWAY_FROM_JOB)
//  - a reader thread drains the pseudoconsole output into a buffer and posts one message to the window when the
//    buffer stops being empty (not one per read); when the window falls behind by MaxPending bytes the reader waits
//    (backpressure: nothing is dropped, ConPTY then slows the shell down)
//  - a writer thread sends the keyboard input, so a full input pipe never blocks the UI thread
//  - a thread-pool wait reports the end of the shell process
//
// Shutdown order (Stop, also from the destructor), every wait bounded:
//   1. no more messages to the window, stop watching the process
//   2. end the job (the shell and its children): the pseudoconsole then has no client left
//   3. stop the writer thread and close the input pipe
//   4. close the pseudoconsole while the reader still drains the output (ClosePseudoConsole can wait for the
//      output to be read: closing it with nobody reading is the classic ConPTY deadlock); done on a helper thread
//      with a time limit
//   5. the reader sees the end of the output pipe and stops (cancelled after a time limit if it does not)
//   6. the remaining handles close (RAII)

#include <windows.h>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <string>

namespace Terminal
{
	class UniqueHandle
	{
	public:
		UniqueHandle() = default;
		explicit UniqueHandle(HANDLE h) : m_h(h) {}
		~UniqueHandle() { Reset(); }
		UniqueHandle(const UniqueHandle&) = delete;
		UniqueHandle& operator=(const UniqueHandle&) = delete;
		UniqueHandle(UniqueHandle&& o) noexcept : m_h(o.Release()) {}
		UniqueHandle& operator=(UniqueHandle&& o) noexcept { if (this != &o) Reset(o.Release()); return *this; }
		HANDLE Get() const { return m_h; }
		HANDLE* Put() { Reset(); return &m_h; }
		HANDLE Release() { HANDLE h = m_h; m_h = nullptr; return h; }
		void Reset(HANDLE h = nullptr) { if (m_h && m_h != INVALID_HANDLE_VALUE) ::CloseHandle(m_h); m_h = h; }
		explicit operator bool() const { return m_h && m_h != INVALID_HANDLE_VALUE; }
	private:
		HANDLE m_h = nullptr;
	};

	class Session
	{
	public:
		static const size_t MaxPending = 8 * 1024 * 1024;  // output bytes waiting for the window before the reader waits

		struct Options
		{
			std::wstring program;        // full path of the program (no search through the current folder)
			std::wstring arguments;      // the rest of the command line
			std::wstring workingFolder;  // empty: the folder of VinaText
			short cols = 80;
			short rows = 25;
		};

		// whether this Windows has the pseudoconsole functions (Windows 10 1809+)
		static bool IsSupported();
		// the full path of a program of the system folder (cmd.exe, wsl.exe...), or of powershell.exe; empty if missing
		static std::wstring SystemProgram(const std::wstring& fileName);

		// messages go to hwnd: msgOutput when output waits (TakeOutput), msgExit when the shell ended
		Session(HWND hwnd, UINT msgOutput, UINT msgExit);
		~Session();
		Session(const Session&) = delete;
		Session& operator=(const Session&) = delete;

		// 0 when the shell runs, else a Win32 error code (nothing is left behind on failure)
		DWORD Start(const Options& options);
		void Stop();

		void Write(const std::string& bytes);           // queued, written by the writer thread
		bool Resize(short cols, short rows);            // false when the size did not change or the session is not running
		size_t TakeOutput(std::string& out, size_t maxBytes);  // appends up to maxBytes of the waiting output
		bool HasOutput();

		bool IsRunning() const { return m_bStarted && !m_bExited; }
		bool HasExited() const { return m_bExited; }
		DWORD ExitCode() const { return m_exitCode; }
		DWORD ProcessId() const { return m_processId; }
		short Cols() const { return m_cols; }
		short Rows() const { return m_rows; }
		unsigned long long BytesRead() const { return m_nBytesRead; }

	private:
		static unsigned __stdcall ReaderThread(void* p);
		static unsigned __stdcall WriterThread(void* p);
		static void CALLBACK OnProcessExit(void* p, BOOLEAN timedOut);
		void ReadLoop();
		void WriteLoop();
		void Cleanup();  // the shutdown order above

		HWND m_hwnd;
		UINT m_msgOutput, m_msgExit;
		void* m_hpc = nullptr;                    // HPCON
		UniqueHandle m_inputWrite, m_outputRead;
		UniqueHandle m_process, m_job;
		UniqueHandle m_readerThread, m_writerThread;
		HANDLE m_waitHandle = nullptr;
		DWORD m_processId = 0;
		std::atomic<bool> m_bStarted{ false };
		std::atomic<bool> m_bExited{ false };
		std::atomic<bool> m_bStopping{ false };
		std::atomic<DWORD> m_exitCode{ STILL_ACTIVE };
		short m_cols = 0, m_rows = 0;

		std::mutex m_outputLock;
		std::condition_variable m_outputDrained;
		std::string m_output;
		bool m_bNotified = false;  // a message is on its way to the window
		std::atomic<unsigned long long> m_nBytesRead{ 0 };

		std::mutex m_inputLock;
		std::condition_variable m_inputReady;
		std::deque<std::string> m_input;
		bool m_bWriterStop = false;
	};
}
