/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

#include "SearchEngine.h"
#include "SearchFileText.h"
#include <atomic>

// Finds files and folders by name, type, size and dates (Search File window), and lists the files or folders of one
// folder (File Explorer). FindPathWithCondition runs on a worker thread: the UI thread may read the progress and
// request a stop; nothing else is shared while it runs.
//
// Everything about an entry comes from the folder listing (FindFirstFileEx): no file is opened, so locked files are
// found with their real size, and a large folder is searched quickly. Paths longer than MAX_PATH work. Symbolic links
// and junctions to folders are listed but not entered (no loops).
class CFindPathWorker
{
public:
	CFindPathWorker(CString strFolder,
		CString strSearchTarget,
		CString strSearchFilter,
		BOOL bMatchCase,
		BOOL bSearchFileOnly,
		BOOL bSearchWithSize,
		BOOL bSearchWitheModifiedDate,
		BOOL bSearchWitheCreatedDate,
		BOOL bSearchInSubdirectory,
		BOOL bSearchWithoutMatchName,
		double dMinFileSize,      // bytes
		double dMaxFileSize,      // bytes; below 0: no upper limit
		CTime StartModifiedDate,
		CTime EndModifiedDate,
		CTime StartCreatedDate,
		CTime EndCreatedDate);

	CFindPathWorker(CString strFolder);

	~CFindPathWorker() = default;

	void FindPathWithCondition();
	void FindAllFiles();      // the files of the folder (not its subfolders)
	void FindAllFolders();    // the folders of the folder (not their subfolders)

	// progress: below 0, the amount of work is not known (the folders are listed and searched in one pass)
	int GetCurrentFindProgress() const { return m_nFindProgress; }
	CString GetCurrentPath() const;                // the folder being listed
	int GetCheckedCount() const { return m_nChecked; }
	int GetFoundCount() const { return m_nFound; }
	void RequestCancel() { m_bCancel = true; }
	bool IsCancelled() const { return m_bCancel; }

	// results
	PATH_RESULT_DATA_LIST m_pathResultDataList;
	int m_nTotalSearch = 0;   // paths checked
	std::atomic<int> m_nFindProgress{ -1 };

	// the conditions of a found entry, without its path (also used by the unit tests)
	struct Entry
	{
		CString strName;
		DWORD dwAttributes = 0;
		ULONGLONG ullSize = 0;
		FILETIME ftCreated = {};
		FILETIME ftModified = {};
		bool IsFolder() const { return (dwAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0; }
	};
	bool Matches(const Entry& entry) const;

private:
	void NormalizeFolder();
	void ListFolder(const CString& strFolder, int nDepth);
	void AddResult(const CString& strFolder, const Entry& entry);
	void SetCurrentPath(const CString& strPath);
	static CString FormatTime(const FILETIME& ft);

	CString m_strFolder;
	CString m_strSearchTarget;
	CString m_strSearchTargetLower;
	BOOL m_bMatchCase = FALSE;
	BOOL m_bSearchFileOnly = FALSE;
	BOOL m_bSearchWithSize = FALSE;
	BOOL m_bSearchWitheModifiedDate = FALSE;
	BOOL m_bSearchWitheCreatedDate = FALSE;
	BOOL m_bSearchInSubdirectory = TRUE;
	BOOL m_bSearchWithoutMatchName = FALSE;
	double m_dMinFileSize = 0;
	double m_dMaxFileSize = -1;
	CTime m_StartModifiedDate;
	CTime m_EndModifiedDate;
	CTime m_StartCreatedDate;
	CTime m_EndCreatedDate;
	SearchFileText::FileFilter m_Filter;
	std::atomic<bool> m_bCancel{ false };
	std::atomic<int> m_nChecked{ 0 };
	std::atomic<int> m_nFound{ 0 };
	mutable CCriticalSection m_csPath;
	CString m_strCurrentPath;
};
