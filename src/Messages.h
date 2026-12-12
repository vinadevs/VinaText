/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// Message service: every user-facing message of the application is defined once in MessageCatalog.inc (stable
// identifier, severity, presentation, title, main instruction, description, buttons, parameters) and shown through
// this service:
//   Msg::Show    modal Task Dialog (decisions, failures), result = the id of the button (IDOK, IDCANCEL, IDYES, ...)
//   Msg::Notify  non-modal notification in the corner of the main window (never takes the focus)
//   Msg::Status  status bar text
// Every message shown is also written to the diagnostic log (Log.h) with its identifier.
// Parameters: "{name}" in the texts; "{count|file|files}" chooses the singular or plural form by the number "count".
// See doc/messages.md (writing rules, terminology, presentation policy).

#include <functional>
#include <initializer_list>

namespace Msg
{
	enum class Severity { Success, Information, Question, Warning, Error, Critical };
	enum class Presentation { Dialog, Notification, Status, Log };

	struct Arg
	{
		const wchar_t* name;
		CString value;
		long long number = 0;
		bool hasNumber = false;
		Arg(const wchar_t* n, const CString& v) : name(n), value(v) {}
		Arg(const wchar_t* n, const wchar_t* v) : name(n), value(v ? v : L"") {}
		Arg(const wchar_t* n, const std::wstring& v) : name(n), value(v.c_str()) {}
		Arg(const wchar_t* n, int v) : name(n), number(v), hasNumber(true) { value.Format(L"%d", v); }
		Arg(const wchar_t* n, unsigned int v) : name(n), number(v), hasNumber(true) { value.Format(L"%u", v); }
		Arg(const wchar_t* n, long long v) : name(n), number(v), hasNumber(true) { value.Format(L"%lld", v); }
		Arg(const wchar_t* n, unsigned long long v) : name(n), number(static_cast<long long>(v)), hasNumber(true) { value.Format(L"%llu", v); }
		Arg(const wchar_t* n, size_t v, int) : name(n), number(static_cast<long long>(v)), hasNumber(true) { value.Format(L"%zu", v); }
	};
	using Args = std::initializer_list<Arg>;

	// technical details (collapsed in dialogs, written to the log)
	struct Details
	{
		CString text;            // operation, file, other facts
		DWORD win32 = 0;         // Win32 error code captured right after the failing call
		HRESULT hr = S_OK;
		Details() = default;
		explicit Details(const CString& t) : text(t) {}
		static Details Win32(DWORD error, const CString& text = CString()) { Details d(text); d.win32 = error; return d; }
		static Details HResult(HRESULT hr, const CString& text = CString()) { Details d(text); d.hr = hr; return d; }
		bool IsEmpty() const { return text.IsEmpty() && win32 == 0 && hr == S_OK; }
	};

	int Show(const char* id, Args args = {}, const Details& details = Details());
	void Notify(const char* id, Args args = {}, const Details& details = Details(), std::function<void()> action = nullptr, const CString& actionLabel = CString());
	void Status(const char* id, Args args = {});

	// formatted texts of a message (logs, inline feedback)
	CString Title(const char* id, Args args = {});
	CString Instruction(const char* id, Args args = {});
	CString Description(const char* id, Args args = {});
	bool Exists(const char* id);
	CString SystemErrorText(DWORD error);       // FormatMessage, without the trailing line break
	CString HResultText(HRESULT hr);

	// MFC framework messages (CWinApp::DoMessageBox): known prompts get catalog texts and action buttons
	int ShowFrameworkMessage(LPCTSTR text, UINT type, UINT idPrompt);

	// diagnostic log configuration from the settings (start-up and settings changes)
	void ApplyLogSettings(bool bStart);

	// main window notifications follow the window (CMainFrame calls these)
	void OnMainWindowChanged();
	void Shutdown();
	// for tests and the Output panel
	int VisibleNotifications();
}
