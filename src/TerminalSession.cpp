/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "TerminalSession.h"
#include "TerminalEngine.h"

#include <process.h>
#include <algorithm>
#include <vector>

#ifndef PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE
#define PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE 0x00020016
#endif

namespace Terminal
{
	namespace
	{
		// the pseudoconsole functions are looked up at run time: VinaText still starts on Windows without them
		typedef HRESULT(WINAPI* CreatePseudoConsoleFn)(COORD, HANDLE, HANDLE, DWORD, void**);
		typedef HRESULT(WINAPI* ResizePseudoConsoleFn)(void*, COORD);
		typedef void(WINAPI* ClosePseudoConsoleFn)(void*);

		struct ConPtyApi
		{
			CreatePseudoConsoleFn create = nullptr;
			ResizePseudoConsoleFn resize = nullptr;
			ClosePseudoConsoleFn close = nullptr;
			bool ok = false;
			ConPtyApi()
			{
				if (HMODULE kernel = ::GetModuleHandleW(L"kernel32.dll"))
				{
					create = reinterpret_cast<CreatePseudoConsoleFn>(::GetProcAddress(kernel, "CreatePseudoConsole"));
					resize = reinterpret_cast<ResizePseudoConsoleFn>(::GetProcAddress(kernel, "ResizePseudoConsole"));
					close = reinterpret_cast<ClosePseudoConsoleFn>(::GetProcAddress(kernel, "ClosePseudoConsole"));
				}
				ok = create && resize && close;
			}
		};

		const ConPtyApi& Api()
		{
			static const ConPtyApi api;
			return api;
		}

		// ClosePseudoConsole runs here: it can wait for its output to be read, and the UI thread must not wait long
		unsigned __stdcall ClosePseudoConsoleThread(void* hpc)
		{
			Api().close(hpc);
			return 0;
		}

		// waits for a thread; when it does not end, its blocking I/O is cancelled (again and again) until it does
		void JoinThread(UniqueHandle& thread, DWORD firstWait)
		{
			if (!thread) return;
			if (::WaitForSingleObject(thread.Get(), firstWait) == WAIT_TIMEOUT)
			{
				for (int i = 0; i < 20 && ::WaitForSingleObject(thread.Get(), 0) == WAIT_TIMEOUT; ++i)
				{
					::CancelSynchronousIo(thread.Get());
					::WaitForSingleObject(thread.Get(), 100);
				}
				::WaitForSingleObject(thread.Get(), INFINITE);  // the thread uses the session: it must end before it goes
			}
			thread.Reset();
		}
	}

	bool Session::IsSupported()
	{
		return Api().ok;
	}

	std::wstring Session::SystemProgram(const std::wstring& fileName)
	{
		wchar_t dir[MAX_PATH] = {};
		const UINT n = ::GetSystemDirectoryW(dir, MAX_PATH);
		if (n == 0 || n >= MAX_PATH) return std::wstring();
		std::wstring path = dir;
		std::wstring lower = fileName;
		std::transform(lower.begin(), lower.end(), lower.begin(), ::towlower);
		if (lower == L"powershell.exe") path += L"\\WindowsPowerShell\\v1.0\\powershell.exe";
		else path += L"\\" + fileName;
		return ::GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES ? std::wstring() : path;
	}

	Session::Session(HWND hwnd, UINT msgOutput, UINT msgExit)
		: m_hwnd(hwnd), m_msgOutput(msgOutput), m_msgExit(msgExit)
	{
	}

	Session::~Session()
	{
		Stop();
	}

	DWORD Session::Start(const Options& options)
	{
		if (m_bStarted || m_bStopping) return ERROR_ALREADY_INITIALIZED;
		const ConPtyApi& api = Api();
		if (!api.ok) return ERROR_NOT_SUPPORTED;
		if (options.program.empty() || ::GetFileAttributesW(options.program.c_str()) == INVALID_FILE_ATTRIBUTES) return ERROR_FILE_NOT_FOUND;
		m_cols = (std::max)(options.cols, static_cast<short>(1));
		m_rows = (std::max)(options.rows, static_cast<short>(1));

		UniqueHandle inputRead, outputWrite;
		if (!::CreatePipe(inputRead.Put(), m_inputWrite.Put(), nullptr, 0) || !::CreatePipe(m_outputRead.Put(), outputWrite.Put(), nullptr, 0))
		{
			const DWORD error = ::GetLastError();
			Cleanup();
			return error ? error : ERROR_GEN_FAILURE;
		}
		const HRESULT hr = api.create(COORD{ m_cols, m_rows }, inputRead.Get(), outputWrite.Get(), 0, &m_hpc);
		if (FAILED(hr))
		{
			m_hpc = nullptr;
			Cleanup();
			return HRESULT_FACILITY(hr) == FACILITY_WIN32 ? HRESULT_CODE(hr) : ERROR_GEN_FAILURE;
		}
		// the pseudoconsole keeps its own copies of its ends of the pipes
		inputRead.Reset();
		outputWrite.Reset();

		// the job: the shell and every process it starts end with the session
		m_job.Reset(::CreateJobObjectW(nullptr, nullptr));
		if (m_job)
		{
			JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = {};
			limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_BREAKAWAY_OK;
			if (!::SetInformationJobObject(m_job.Get(), JobObjectExtendedLimitInformation, &limits, sizeof(limits))) m_job.Reset();
		}

		SIZE_T size = 0;
		::InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
		std::vector<BYTE> attributeBuffer(size);
		LPPROC_THREAD_ATTRIBUTE_LIST attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attributeBuffer.data());
		if (!::InitializeProcThreadAttributeList(attributes, 1, 0, &size))
		{
			const DWORD error = ::GetLastError();
			Cleanup();
			return error;
		}
		if (!::UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE, m_hpc, sizeof(m_hpc), nullptr, nullptr))
		{
			const DWORD error = ::GetLastError();
			::DeleteProcThreadAttributeList(attributes);
			Cleanup();
			return error;
		}
		STARTUPINFOEXW si = {};
		si.StartupInfo.cb = sizeof(si);
		// standard handles given as none: otherwise a child of a process whose own output is redirected (a pipe)
		// would write there instead of to the pseudoconsole
		si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
		si.StartupInfo.hStdInput = si.StartupInfo.hStdOutput = si.StartupInfo.hStdError = nullptr;
		si.lpAttributeList = attributes;
		std::wstring commandLine = BuildCommandLine(options.program, options.arguments);
		std::vector<wchar_t> commandBuffer(commandLine.begin(), commandLine.end());
		commandBuffer.push_back(L'\0');
		const wchar_t* folder = nullptr;
		if (!options.workingFolder.empty())
		{
			const DWORD attributesOfFolder = ::GetFileAttributesW(options.workingFolder.c_str());
			if (attributesOfFolder != INVALID_FILE_ATTRIBUTES && (attributesOfFolder & FILE_ATTRIBUTE_DIRECTORY)) folder = options.workingFolder.c_str();
		}
		// "ignore Ctrl+C" passes from a process to its children: when VinaText itself was started with it (by a
		// process group leader, some launchers, Git Bash...), Ctrl+C would do nothing in the shell. Normal Ctrl+C
		// handling is restored here (VinaText has no console of its own: this changes nothing else for it)
		::SetConsoleCtrlHandler(nullptr, FALSE);
		PROCESS_INFORMATION pi = {};
		// the program is given with its full path: the current folder is never searched for it
		const BOOL created = ::CreateProcessW(options.program.c_str(), commandBuffer.data(), nullptr, nullptr, FALSE,
			EXTENDED_STARTUPINFO_PRESENT | CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT, nullptr, folder, &si.StartupInfo, &pi);
		const DWORD createError = created ? 0 : ::GetLastError();
		::DeleteProcThreadAttributeList(attributes);
		if (!created)
		{
			Cleanup();
			return createError ? createError : ERROR_GEN_FAILURE;
		}
		UniqueHandle mainThread(pi.hThread);
		m_process.Reset(pi.hProcess);
		m_processId = pi.dwProcessId;
		// in the job before its first instruction: nothing it starts can escape it by accident
		if (m_job && !::AssignProcessToJobObject(m_job.Get(), pi.hProcess)) m_job.Reset();
		::ResumeThread(mainThread.Get());
		m_bStarted = true;

		m_readerThread.Reset(reinterpret_cast<HANDLE>(_beginthreadex(nullptr, 0, &Session::ReaderThread, this, 0, nullptr)));
		m_writerThread.Reset(reinterpret_cast<HANDLE>(_beginthreadex(nullptr, 0, &Session::WriterThread, this, 0, nullptr)));
		if (!m_readerThread || !m_writerThread ||
			!::RegisterWaitForSingleObject(&m_waitHandle, m_process.Get(), &Session::OnProcessExit, this, INFINITE, WT_EXECUTEONLYONCE))
		{
			const DWORD error = ::GetLastError();
			m_waitHandle = nullptr;
			Stop();
			return error ? error : ERROR_GEN_FAILURE;
		}
		return 0;
	}

	void Session::Stop()
	{
		if (m_bStopping.exchange(true)) return;
		Cleanup();
	}

	void Session::Cleanup()
	{
		m_bStopping = true;
		// 1. no more messages, no more process watching (waits for a running callback)
		if (m_waitHandle)
		{
			::UnregisterWaitEx(m_waitHandle, INVALID_HANDLE_VALUE);
			m_waitHandle = nullptr;
		}
		// 2. the shell and its children
		if (m_job) ::TerminateJobObject(m_job.Get(), 1);
		else if (m_process && !m_bExited) ::TerminateProcess(m_process.Get(), 1);
		// 3. the writer
		{
			std::lock_guard<std::mutex> lock(m_inputLock);
			m_bWriterStop = true;
			m_input.clear();
		}
		m_inputReady.notify_all();
		JoinThread(m_writerThread, 2000);
		m_inputWrite.Reset();
		// 4. the pseudoconsole, while the reader drains (it no longer waits for room: m_bStopping)
		m_outputDrained.notify_all();
		if (m_hpc)
		{
			UniqueHandle closer(reinterpret_cast<HANDLE>(_beginthreadex(nullptr, 0, &ClosePseudoConsoleThread, m_hpc, 0, nullptr)));
			if (!closer) Api().close(m_hpc);
			else if (::WaitForSingleObject(closer.Get(), 3000) == WAIT_TIMEOUT)
			{
				// it finishes on its own later (it uses nothing of this session)
			}
			m_hpc = nullptr;
		}
		// 5. the reader ends with the output pipe
		JoinThread(m_readerThread, 3000);
		m_outputRead.Reset();
		// 6. the rest
		if (m_process)
		{
			DWORD code = 0;
			if (::GetExitCodeProcess(m_process.Get(), &code) && code != STILL_ACTIVE && !m_bExited) m_exitCode = code;
		}
		m_process.Reset();
		m_job.Reset();
		{
			std::lock_guard<std::mutex> lock(m_outputLock);
			m_output.clear();
			m_output.shrink_to_fit();
		}
	}

	unsigned __stdcall Session::ReaderThread(void* p)
	{
		static_cast<Session*>(p)->ReadLoop();
		return 0;
	}

	unsigned __stdcall Session::WriterThread(void* p)
	{
		static_cast<Session*>(p)->WriteLoop();
		return 0;
	}

	void Session::ReadLoop()
	{
		std::vector<char> buffer(64 * 1024);
		for (;;)
		{
			DWORD read = 0;
			if (!::ReadFile(m_outputRead.Get(), buffer.data(), static_cast<DWORD>(buffer.size()), &read, nullptr) || read == 0) break;
			m_nBytesRead += read;
			bool post = false;
			{
				std::unique_lock<std::mutex> lock(m_outputLock);
				// backpressure: wait while the window is far behind (while stopping, the output is read and dropped)
				m_outputDrained.wait(lock, [this] { return m_output.size() < MaxPending || m_bStopping; });
				if (!m_bStopping)
				{
					m_output.append(buffer.data(), read);
					if (!m_bNotified) { m_bNotified = true; post = true; }
				}
			}
			if (post && !m_bStopping) ::PostMessageW(m_hwnd, m_msgOutput, 0, 0);
		}
	}

	void Session::WriteLoop()
	{
		for (;;)
		{
			std::string chunk;
			{
				std::unique_lock<std::mutex> lock(m_inputLock);
				m_inputReady.wait(lock, [this] { return m_bWriterStop || !m_input.empty(); });
				if (m_bWriterStop) return;
				chunk = std::move(m_input.front());
				m_input.pop_front();
			}
			const char* data = chunk.data();
			size_t left = chunk.size();
			while (left > 0)
			{
				DWORD written = 0;
				if (!::WriteFile(m_inputWrite.Get(), data, static_cast<DWORD>((std::min)(left, static_cast<size_t>(64 * 1024))), &written, nullptr)) return;
				data += written;
				left -= written;
			}
		}
	}

	void CALLBACK Session::OnProcessExit(void* p, BOOLEAN)
	{
		Session* session = static_cast<Session*>(p);
		DWORD code = 0;
		if (!::GetExitCodeProcess(session->m_process.Get(), &code)) code = static_cast<DWORD>(-1);
		session->m_exitCode = code;
		session->m_bExited = true;
		if (!session->m_bStopping) ::PostMessageW(session->m_hwnd, session->m_msgExit, static_cast<WPARAM>(code), 0);
	}

	void Session::Write(const std::string& bytes)
	{
		if (bytes.empty() || !m_bStarted || m_bStopping) return;
		{
			std::lock_guard<std::mutex> lock(m_inputLock);
			m_input.push_back(bytes);
		}
		m_inputReady.notify_one();
	}

	bool Session::Resize(short cols, short rows)
	{
		cols = (std::max)(cols, static_cast<short>(1));
		rows = (std::max)(rows, static_cast<short>(1));
		if (!m_hpc || m_bStopping || (cols == m_cols && rows == m_rows)) return false;
		if (FAILED(Api().resize(m_hpc, COORD{ cols, rows }))) return false;
		m_cols = cols;
		m_rows = rows;
		return true;
	}

	size_t Session::TakeOutput(std::string& out, size_t maxBytes)
	{
		bool more = false;
		size_t n = 0;
		{
			std::lock_guard<std::mutex> lock(m_outputLock);
			n = (std::min)(m_output.size(), maxBytes);
			if (n == m_output.size()) { out.append(m_output); m_output.clear(); }
			else { out.append(m_output, 0, n); m_output.erase(0, n); }
			more = !m_output.empty();
			m_bNotified = more;  // the rest gets its own message
		}
		m_outputDrained.notify_all();
		if (more && !m_bStopping) ::PostMessageW(m_hwnd, m_msgOutput, 0, 0);
		return n;
	}

	bool Session::HasOutput()
	{
		std::lock_guard<std::mutex> lock(m_outputLock);
		return !m_output.empty();
	}
}
