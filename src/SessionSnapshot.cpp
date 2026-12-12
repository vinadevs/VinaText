/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "SessionSnapshot.h"
#include "VinaTextApp.h"
#include "MainFrm.h"
#include "ChildFrm.h"
#include "EditorDoc.h"
#include "EditorView.h"
#include "Editor.h"
#include "AppUtil.h"
#include "AppSettings.h"
#include "PathUtil.h"
#include "FileIO.h"
#include "Log.h"
#include "Messages.h"
#include "json\picojson.h"

#include <fstream>
#include <iterator>
#include <set>

namespace
{
	const wchar_t* const MANIFEST_NAME = L"session-snapshot.json";
	const wchar_t* const SNAPSHOT_EXT = L".snapshot";

	HANDLE g_hMutex = nullptr;          // owned while this process owns the snapshot
	HANDLE g_hHandOverEvent = nullptr;  // exists while this process hands the snapshot over to a new one
	bool g_bOwner = false;
	bool g_bExiting = false;            // closing (or handing over): documents closing now keep their snapshot
	bool g_bHandedOver = false;         // another process owns the snapshot now
	bool g_bRestored = false;           // Restore ran: periodic snapshots may start
	ULONGLONG g_nLastTick = 0;
	CString g_strFolder;                // <AppData>\backup\ (with the trailing backslash)

	enum class Mode { Periodic, Force, ListOnly };

	std::string ToUtf8(const CString& s) { return std::string(CW2A(s, CP_UTF8)); }
	CString FromUtf8(const std::string& s) { return CString(CA2W(s.c_str(), CP_UTF8)); }

	// one name per AppData folder: two portable copies in different folders do not share a snapshot
	CString ObjectName(LPCTSTR lpszKind)
	{
		CString strKey = g_strFolder;
		strKey.MakeLower();
		ULONGLONG h = 1469598103934665603ull;   // FNV-1a
		for (int i = 0; i < strKey.GetLength(); ++i) { h ^= static_cast<unsigned short>(strKey[i]); h *= 1099511628211ull; }
		CString strName;
		strName.Format(_T("Local\\VinaText.SessionSnapshot.%s.%016llX"), lpszKind, h);
		return strName;
	}

	CString NewSnapshotName()
	{
		GUID guid = {};
		if (FAILED(::CoCreateGuid(&guid))) { guid.Data1 = ::GetTickCount(); guid.Data2 = static_cast<USHORT>(::GetCurrentProcessId()); }
		CString strName;
		strName.Format(_T("%08lX%04X%04X%02X%02X%02X%02X%02X%02X%02X%02X%s"), guid.Data1, guid.Data2, guid.Data3,
			guid.Data4[0], guid.Data4[1], guid.Data4[2], guid.Data4[3], guid.Data4[4], guid.Data4[5], guid.Data4[6], guid.Data4[7], SNAPSHOT_EXT);
		return strName;
	}

	bool IsSnapshotName(const CString& strName)
	{
		// only names this module writes: the backup folder can hold other files (older VinaText versions)
		if (strName.GetLength() != 32 + 9 || strName.Right(9).CompareNoCase(SNAPSHOT_EXT) != 0) return false;
		for (int i = 0; i < 32; ++i) if (!_istxdigit(strName[i])) return false;
		return true;
	}

	ULONGLONG LastWriteTime(const CString& strPath)
	{
		WIN32_FILE_ATTRIBUTE_DATA data;
		if (strPath.IsEmpty() || !::GetFileAttributesExW(strPath, GetFileExInfoStandard, &data)) return 0;
		return (static_cast<ULONGLONG>(data.ftLastWriteTime.dwHighDateTime) << 32) | data.ftLastWriteTime.dwLowDateTime;
	}

	bool ReadBytes(const CString& strPath, std::string& out)
	{
		std::ifstream file(static_cast<LPCWSTR>(strPath), std::ios::binary);
		if (!file) return false;
		out.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
		return !file.bad();
	}

	template <typename F> void ForEachEditorDoc(F f)
	{
		CWinApp* pApp = AfxGetApp();
		POSITION posTemplate = pApp->GetFirstDocTemplatePosition();
		while (posTemplate)
		{
			CDocTemplate* pTemplate = pApp->GetNextDocTemplate(posTemplate);
			POSITION posDoc = pTemplate ? pTemplate->GetFirstDocPosition() : nullptr;
			while (posDoc)
			{
				CEditorDoc* pDoc = DYNAMIC_DOWNCAST(CEditorDoc, pTemplate->GetNextDoc(posDoc));
				if (pDoc) f(pDoc);
			}
		}
	}

	CString TitleOf(CDocument* pDoc)
	{
		CString strTitle = pDoc->GetTitle();
		strTitle.Replace(_T("*"), _T(""));
		return strTitle.Trim();
	}

	bool WriteSnapshot(CEditorDoc* pDoc, CEditorView* pView, CEditorCtrl* pEditor)
	{
		if (pDoc->m_strSnapshotFile.IsEmpty()) pDoc->m_strSnapshotFile = NewSnapshotName();
		const char* pText = reinterpret_cast<const char*>(pEditor->DoCommand(SCI_GETCHARACTERPOINTER));
		const size_t nText = static_cast<size_t>(pEditor->DoCommand(SCI_GETLENGTH));
		const FileIO::WriteResult result = FileIO::WriteFileSafely(g_strFolder + pDoc->m_strSnapshotFile, { { pText ? pText : "", pText ? nText : 0 } });
		if (!result.bOk)
		{
			Log::Writef(Log::Level::Error, Log::Component::Backup, _T("Unable to keep the unsaved changes of %s - %s"), (LPCTSTR)TitleOf(pDoc), (LPCTSTR)result.strError);
			return false;
		}
		pDoc->m_bSnapshotWritten = true;
		pDoc->m_nSnapshotGeneration = pView->GetModificationCounter();
		pDoc->m_nSnapshotTick = ::GetTickCount64();
		pDoc->m_nSnapshotDiskTime = LastWriteTime(pDoc->GetPathName());
		return true;
	}

	void DropSnapshot(CEditorDoc* pDoc)
	{
		if (!pDoc->m_strSnapshotFile.IsEmpty()) ::DeleteFileW(g_strFolder + pDoc->m_strSnapshotFile);
		pDoc->m_strSnapshotFile.Empty();
		pDoc->m_bSnapshotWritten = false;
	}

	bool WriteManifest(const picojson::array& docs)
	{
		const CString strPath = g_strFolder + MANIFEST_NAME;
		if (docs.empty())
		{
			return ::DeleteFileW(strPath) || ::GetLastError() == ERROR_FILE_NOT_FOUND;
		}
		picojson::object root;
		root["version"] = picojson::value(1.0);
		root["documents"] = picojson::value(docs);
		const std::string text = picojson::value(root).serialize(true);
		const FileIO::WriteResult result = FileIO::WriteFileSafely(strPath, { { text.data(), text.size() } });
		if (!result.bOk) Log::Writef(Log::Level::Error, Log::Component::Backup, _T("Unable to write %s - %s"), (LPCTSTR)strPath, (LPCTSTR)result.strError);
		return result.bOk;
	}

	// Brings the snapshots and the list up to date. Returns the titles of the documents whose changes are not kept.
	std::vector<CString> Sync(Mode mode)
	{
		std::vector<CString> notKept;
		if (!g_bOwner || g_bHandedOver) return notKept;
		const ULONGLONG nNow = ::GetTickCount64();
		CDocument* pActive = AppUtils::GetMDIActiveDocument();
		picojson::array docs;
		bool bChanged = mode == Mode::Force || mode == Mode::ListOnly;
		ForEachEditorDoc([&](CEditorDoc* pDoc)
		{
			CEditorView* pView = pDoc->GetEditorView();
			CEditorCtrl* pEditor = pView ? pView->GetEditorCtrl() : nullptr;
			if (!pEditor) return;
			if (!pDoc->IsModified())
			{
				if (pDoc->m_bSnapshotWritten || !pDoc->m_strSnapshotFile.IsEmpty()) { DropSnapshot(pDoc); bChanged = true; }
				return;
			}
			bool bWrite = !pDoc->m_bSnapshotWritten || pDoc->m_nSnapshotGeneration != pView->GetModificationCounter();
			if (bWrite && mode == Mode::Periodic && pDoc->m_bSnapshotWritten)
			{
				// big documents are written less often while they are being edited (one second per MB)
				const ULONGLONG nMB = static_cast<ULONGLONG>(pEditor->DoCommand(SCI_GETLENGTH)) >> 20;
				if (nNow - pDoc->m_nSnapshotTick < nMB * 1000) bWrite = false;
			}
			if (bWrite && mode != Mode::ListOnly)
			{
				if (WriteSnapshot(pDoc, pView, pEditor)) bChanged = true;
				else notKept.push_back(TitleOf(pDoc));
			}
			else if (bWrite && mode == Mode::ListOnly && !pDoc->m_bSnapshotWritten)
			{
				return; // not written yet: the next periodic snapshot writes it
			}
			if (!pDoc->m_bSnapshotWritten) return;
			picojson::object entry;
			entry["file"] = picojson::value(ToUtf8(pDoc->m_strSnapshotFile));
			entry["path"] = picojson::value(ToUtf8(pDoc->GetPathName()));
			entry["title"] = picojson::value(ToUtf8(TitleOf(pDoc)));
			entry["untitled"] = picojson::value(static_cast<double>(pDoc->GetPathName().IsEmpty() ? pDoc->m_nUntitledNumber : 0));
			entry["eol"] = picojson::value(static_cast<double>(pEditor->DoCommand(SCI_GETEOLMODE)));
			entry["anchor"] = picojson::value(static_cast<double>(pEditor->DoCommand(SCI_GETANCHOR)));
			entry["caret"] = picojson::value(static_cast<double>(pEditor->DoCommand(SCI_GETCURRENTPOS)));
			entry["firstLine"] = picojson::value(static_cast<double>(pEditor->DoCommand(SCI_GETFIRSTVISIBLELINE)));
			entry["diskTime"] = picojson::value(std::to_string(pDoc->m_nSnapshotDiskTime));
			entry["active"] = picojson::value(pDoc == pActive);
			docs.push_back(picojson::value(entry));
		});
		if (bChanged) WriteManifest(docs);
		return notKept;
	}

	void DeleteSnapshotFiles(const std::set<CString>& keep)
	{
		WIN32_FIND_DATAW data;
		HANDLE hFind = ::FindFirstFileW(g_strFolder + _T("*") + SNAPSHOT_EXT, &data);
		if (hFind == INVALID_HANDLE_VALUE) return;
		do
		{
			CString strName(data.cFileName);
			CString strKey(strName); strKey.MakeLower();
			if (IsSnapshotName(strName) && keep.find(strKey) == keep.end()) ::DeleteFileW(g_strFolder + strName);
		} while (::FindNextFileW(hFind, &data));
		::FindClose(hFind);
	}

	CEditorDoc* NewEditorDocument()
	{
		CVinaTextApp* pApp = AppUtils::GetVinaTextApp();
		if (!pApp || !pApp->m_pEditorDocTemplate) return nullptr;
		return DYNAMIC_DOWNCAST(CEditorDoc, pApp->m_pEditorDocTemplate->OpenNewDocument(nullptr, FALSE, TRUE));
	}

	// a text document opened empty at startup (no session, or only folders on the command line)
	bool IsPristineUntitled(CEditorDoc* pDoc)
	{
		CEditorCtrl* pEditor = pDoc->GetEditorCtrl();
		return pEditor && pDoc->GetPathName().IsEmpty() && !pDoc->IsModified() && pEditor->DoCommand(SCI_GETLENGTH) == 0;
	}
}

namespace SessionSnapshot
{
	void Startup()
	{
		g_strFolder = PathUtils::GetVinaTextBackUpPath();
		if (g_strFolder.IsEmpty()) return;
		g_hMutex = ::CreateMutexW(nullptr, FALSE, ObjectName(_T("Owner")));
		if (!g_hMutex) return;
		DWORD dwWait = ::WaitForSingleObject(g_hMutex, 0);
		if (dwWait == WAIT_TIMEOUT)
		{
			// the owner is handing the snapshot over to this process (restart, reopen as administrator)
			HANDLE hHandOver = ::OpenEventW(SYNCHRONIZE, FALSE, ObjectName(_T("HandOver")));
			if (hHandOver)
			{
				::CloseHandle(hHandOver);
				dwWait = ::WaitForSingleObject(g_hMutex, 15000);
			}
		}
		g_bOwner = dwWait == WAIT_OBJECT_0 || dwWait == WAIT_ABANDONED;
		if (!g_bOwner)
		{
			::CloseHandle(g_hMutex);
			g_hMutex = nullptr;
			Log::Write(Log::Level::Info, Log::Component::Backup, _T("Another VinaText window keeps the unsaved changes; this one asks before closing."));
		}
	}

	bool IsOwner() { return g_bOwner && !g_bHandedOver; }
	bool IsExiting() { return g_bExiting; }

	void Restore()
	{
		g_bRestored = true;
		if (!IsOwner()) return;
		std::set<CString> kept;
		std::string text;
		picojson::value root;
		const CString strManifest = g_strFolder + MANIFEST_NAME;
		if (!ReadBytes(strManifest, text) || !picojson::parse(root, text).empty() || !root.is<picojson::object>()
			|| !root.get("documents").is<picojson::array>())
		{
			if (PathFileExists(strManifest)) Log::Writef(Log::Level::Error, Log::Component::Backup, _T("%s is not valid; nothing was restored"), (LPCTSTR)strManifest);
			else DeleteSnapshotFiles(kept);
			return;
		}

		// an empty untitled document opened at startup gives its number back, and closes if anything is restored
		std::vector<CEditorDoc*> pristine;
		ForEachEditorDoc([&](CEditorDoc* pDoc) { if (IsPristineUntitled(pDoc)) { pristine.push_back(pDoc); pDoc->ReleaseUntitledNumber(); } });

		CDocument* pActive = nullptr;
		int nRestored = 0;
		for (const picojson::value& item : root.get("documents").get<picojson::array>())
		{
			if (!item.is<picojson::object>()) continue;
			auto Str = [&](const char* key) { const picojson::value& v = item.get(key); return v.is<std::string>() ? FromUtf8(v.get<std::string>()) : CString(); };
			auto Num = [&](const char* key) { const picojson::value& v = item.get(key); return v.is<double>() ? static_cast<long long>(v.get<double>()) : 0ll; };
			const CString strFile = Str("file"), strPath = Str("path");
			if (!IsSnapshotName(strFile)) continue;
			std::string content;
			if (!ReadBytes(g_strFolder + strFile, content))
			{
				Log::Writef(Log::Level::Error, Log::Component::Backup, _T("The unsaved changes of %s could not be read (%s)"), (LPCTSTR)Str("title"), (LPCTSTR)(g_strFolder + strFile));
				continue;
			}
			CString strKey(strFile); strKey.MakeLower();
			kept.insert(strKey); // never deleted below, even if the document can not be opened

			CEditorDoc* pDoc = nullptr;
			bool bOnDisk = false;
			if (!strPath.IsEmpty())
			{
				if (PathFileExists(strPath))
				{
					CDocument* pOpened = AppUtils::CreateDocumentFromFile(strPath);
					pDoc = DYNAMIC_DOWNCAST(CEditorDoc, pOpened);
					bOnDisk = pDoc != nullptr;
					if (pOpened && !pDoc) continue; // the file now opens in another viewer: the snapshot stays on disk
				}
				if (!pDoc)
				{
					// the file was deleted or its drive is missing: the changes come back in a tab for that path,
					// and saving creates the file again
					pDoc = NewEditorDocument();
					if (pDoc) pDoc->SetPathName(strPath, FALSE);
				}
			}
			else
			{
				pDoc = NewEditorDocument();
				if (pDoc) pDoc->SetUntitledNumber(static_cast<int>(Num("untitled")));
			}
			CEditorView* pView = pDoc ? pDoc->GetEditorView() : nullptr;
			CEditorCtrl* pEditor = pView ? pView->GetEditorCtrl() : nullptr;
			if (!pEditor)
			{
				Log::Writef(Log::Level::Error, Log::Component::Backup, _T("The unsaved changes of %s could not be reopened (%s)"), (LPCTSTR)Str("title"), (LPCTSTR)(g_strFolder + strFile));
				continue;
			}

			const bool bReadOnly = pEditor->DoCommand(SCI_GETREADONLY) != 0;
			if (bReadOnly) pEditor->DoCommand(SCI_SETREADONLY, 0);
			pEditor->DoCommand(SCI_TARGETWHOLEDOCUMENT);
			pEditor->DoCommand(SCI_REPLACETARGET, content.size(), reinterpret_cast<LPARAM>(content.data()));
			if (bReadOnly) pEditor->DoCommand(SCI_SETREADONLY, 1);
			const long long eol = Num("eol");
			if (eol >= SC_EOL_CRLF && eol <= SC_EOL_LF) pEditor->SetEOLFile(static_cast<int>(eol));
			const long long nLength = static_cast<long long>(pEditor->DoCommand(SCI_GETLENGTH));
			auto Clamp = [&](long long n) { return static_cast<WPARAM>(n < 0 ? 0 : (n > nLength ? nLength : n)); };
			pEditor->DoCommand(SCI_SETSEL, Clamp(Num("anchor")), static_cast<LPARAM>(Clamp(Num("caret"))));
			pEditor->DoCommand(SCI_SETFIRSTVISIBLELINE, static_cast<WPARAM>((std::max)(0ll, Num("firstLine"))));
			AppUtils::UpdateModifiedDocumentTitle(pDoc, TRUE);
			// the tab shows the "*" now: MFC (UpdateFrameCounts) renames only the frames of visible views, and the
			// main window is not shown yet at startup, so a tab opened before (the previous session) kept its title
			POSITION posView = pDoc->GetFirstViewPosition();
			while (posView)
			{
				CView* pDocView = pDoc->GetNextView(posView);
				if (CChildFrame* pChild = pDocView ? DYNAMIC_DOWNCAST(CChildFrame, pDocView->GetParentFrame()) : nullptr)
				{
					pChild->OnUpdateFrameTitle(TRUE);
				}
			}

			// the document keeps this snapshot: nothing is written again until the text changes
			pDoc->m_strSnapshotFile = strFile;
			pDoc->m_bSnapshotWritten = true;
			pDoc->m_nSnapshotGeneration = pView->GetModificationCounter();
			pDoc->m_nSnapshotTick = ::GetTickCount64();
			pDoc->m_nSnapshotDiskTime = LastWriteTime(strPath);
			++nRestored;
			if (item.get("active").is<bool>() && item.get("active").get<bool>()) pActive = pDoc;

			const CString strDiskTime = Str("diskTime");
			if (bOnDisk && !strDiskTime.IsEmpty() && _wcstoui64(strDiskTime, nullptr, 10) != pDoc->m_nSnapshotDiskTime)
			{
				Msg::Show("File.Restore.ChangedOnDisk", { { L"file", strPath } });
			}
		}

		for (CEditorDoc* pDoc : pristine)
		{
			if (nRestored > 0) pDoc->OnCloseDocument();
			else pDoc->AssignUntitledTitle();
		}
		if (pActive) AppUtils::SetActiveDocument(pActive);
		DeleteSnapshotFiles(kept);
		Sync(Mode::ListOnly);
		Log::Writef(Log::Level::Info, Log::Component::Backup, _T("Reopened %d document(s) with unsaved changes."), nRestored);
	}

	void Tick()
	{
		if (!IsOwner() || g_bExiting || !g_bRestored) return;
		if (!AppSettingMgr.m_bAutoSaveFileWhenCloseApp || AppSettingMgr.m_nSnapshotIntervalSeconds <= 0) return;
		const ULONGLONG nNow = ::GetTickCount64();
		if (nNow - g_nLastTick < static_cast<ULONGLONG>(AppSettingMgr.m_nSnapshotIntervalSeconds) * 1000) return;
		g_nLastTick = nNow;
		Sync(Mode::Periodic);
	}

	std::vector<CString> SaveForExit()
	{
		if (!IsOwner()) return {};
		g_bExiting = true;
		return Sync(Mode::Force);
	}

	void CancelExit()
	{
		g_bExiting = false;
	}

	void Forget(CEditorDoc* pDoc)
	{
		if (!pDoc || !IsOwner() || g_bExiting) return;
		if (pDoc->m_strSnapshotFile.IsEmpty() && !pDoc->m_bSnapshotWritten) return;
		DropSnapshot(pDoc);
		Sync(Mode::ListOnly);
	}

	void Clear()
	{
		if (!IsOwner()) return;
		ForEachEditorDoc([](CEditorDoc* pDoc) { pDoc->m_strSnapshotFile.Empty(); pDoc->m_bSnapshotWritten = false; });
		DeleteSnapshotFiles({});
		WriteManifest({});
	}

	bool PrepareHandOver()
	{
		if (!IsOwner())
		{
			// nothing can be handed over: the usual save questions (this also saves the open tabs)
			return AfxGetApp()->SaveAllModified() != FALSE;
		}
		const std::vector<CString> notKept = SaveForExit();
		if (!notKept.empty() && IDYES != Msg::Show("Application.Exit.BackupFailed", { { L"count", static_cast<int>(notKept.size()) } }))
		{
			CancelExit();
			return false;
		}
		// other modified documents (images) can not be kept: asked one by one
		CWinApp* pApp = AfxGetApp();
		POSITION posTemplate = pApp->GetFirstDocTemplatePosition();
		while (posTemplate)
		{
			CDocTemplate* pTemplate = pApp->GetNextDocTemplate(posTemplate);
			POSITION posDoc = pTemplate ? pTemplate->GetFirstDocPosition() : nullptr;
			while (posDoc)
			{
				CDocument* pDoc = pTemplate->GetNextDoc(posDoc);
				if (pDoc && !pDoc->IsKindOf(RUNTIME_CLASS(CEditorDoc)) && pDoc->IsModified() && !pDoc->SaveModified())
				{
					CancelExit();
					return false;
				}
			}
		}
		CVinaTextApp* pVinaText = AppUtils::GetVinaTextApp();
		CMainFrame* pFrame = AppUtils::GetMainFrame();
		if (pVinaText) pVinaText->SaveRecentFilesData();
		if (pVinaText && pFrame) pFrame->SaveMDIState(pVinaText->GetRegSectionPath());
		if (!g_hHandOverEvent) g_hHandOverEvent = ::CreateEventW(nullptr, TRUE, FALSE, ObjectName(_T("HandOver")));
		return true;
	}

	void CancelHandOver()
	{
		CancelExit();
		if (g_hHandOverEvent) { ::CloseHandle(g_hHandOverEvent); g_hHandOverEvent = nullptr; }
	}

	void CompleteHandOver()
	{
		if (!IsOwner()) return;
		g_bHandedOver = true;
		::ReleaseMutex(g_hMutex);
		::CloseHandle(g_hMutex);
		g_hMutex = nullptr;
		// the hand-over event stays until this process exits: the new process may check it a moment later
	}
}
