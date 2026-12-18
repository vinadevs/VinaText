/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "FindPathWorker.h"
#include "PathUtil.h"

CFindPathWorker::CFindPathWorker(CString strFolder,
	CString strSearchTarget,
	CString strSearchFilter,
	BOOL bMatchCase,
	BOOL bSearchFileOnly,
	BOOL bSearchWithSize,
	BOOL bSearchWitheModifiedDate,
	BOOL bSearchWitheCreatedDate,
	BOOL bSearchInSubdirectory,
	BOOL bSearchWithoutMatchName,
	double dMinFileSize,
	double dMaxFileSize,
	CTime StartModifiedDate,
	CTime EndModifiedDate,
	CTime StartCreatedDate,
	CTime EndCreatedDate)
	: m_strFolder(strFolder), m_strSearchTarget(strSearchTarget), m_bMatchCase(bMatchCase), m_bSearchFileOnly(bSearchFileOnly),
	m_bSearchWithSize(bSearchWithSize), m_bSearchWitheModifiedDate(bSearchWitheModifiedDate), m_bSearchWitheCreatedDate(bSearchWitheCreatedDate),
	m_bSearchInSubdirectory(bSearchInSubdirectory), m_bSearchWithoutMatchName(bSearchWithoutMatchName),
	m_dMinFileSize(dMinFileSize), m_dMaxFileSize(dMaxFileSize),
	m_StartModifiedDate(StartModifiedDate), m_EndModifiedDate(EndModifiedDate), m_StartCreatedDate(StartCreatedDate), m_EndCreatedDate(EndCreatedDate),
	m_Filter(strSearchFilter)
{
	m_strSearchTargetLower = m_strSearchTarget;
	m_strSearchTargetLower.MakeLower();
	NormalizeFolder();
}

CFindPathWorker::CFindPathWorker(CString strFolder)
	: m_strFolder(strFolder)
{
	NormalizeFolder();
}

// backslashes, no trailing backslash except after a drive ("C:\"), as the Path Result window shows locations
void CFindPathWorker::NormalizeFolder()
{
	m_strFolder.Replace(_T('/'), _T('\\'));
	while (m_strFolder.GetLength() > 3 && m_strFolder.Right(1) == _T("\\")) m_strFolder.Truncate(m_strFolder.GetLength() - 1);
	if (m_strFolder.GetLength() == 2 && m_strFolder[1] == _T(':')) m_strFolder += _T("\\");
}

namespace
{
	// FindFirstFileEx accepts paths longer than MAX_PATH with the \\?\ prefix
	CString ListPattern(const CString& strFolder)
	{
		CString strPattern = strFolder;
		if (strPattern.Right(1) != _T("\\")) strPattern += _T("\\");
		strPattern += _T("*");
		if (strPattern.GetLength() >= MAX_PATH - 12 && strPattern.Left(4) != _T("\\\\?\\"))
		{
			if (strPattern.Left(2) == _T("\\\\")) strPattern = _T("\\\\?\\UNC\\") + strPattern.Mid(2);
			else strPattern = _T("\\\\?\\") + strPattern;
		}
		return strPattern;
	}

	CString JoinPath(const CString& strFolder, const CString& strName)
	{
		return strFolder.Right(1) == _T("\\") ? strFolder + strName : strFolder + _T("\\") + strName;
	}

	// the entries of one folder, without "." and ".."; false: the folder can't be read
	template <typename F>
	bool ForEachEntry(const CString& strFolder, F&& onEntry)
	{
		WIN32_FIND_DATAW fd;
		HANDLE hFind = ::FindFirstFileExW(ListPattern(strFolder), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
		if (hFind == INVALID_HANDLE_VALUE) return false;
		do
		{
			if (fd.cFileName[0] == L'.' && (fd.cFileName[1] == 0 || (fd.cFileName[1] == L'.' && fd.cFileName[2] == 0))) continue;
			CFindPathWorker::Entry entry;
			entry.strName = fd.cFileName;
			entry.dwAttributes = fd.dwFileAttributes;
			entry.ullSize = (static_cast<ULONGLONG>(fd.nFileSizeHigh) << 32) | fd.nFileSizeLow;
			entry.ftCreated = fd.ftCreationTime;
			entry.ftModified = fd.ftLastWriteTime;
			if (!onEntry(entry)) break;
		} while (::FindNextFileW(hFind, &fd));
		::FindClose(hFind);
		return true;
	}

	CString SizeText(ULONGLONG ullSize)
	{
		std::unique_ptr<char, decltype(&free)> text(PathUtils::SizeMemoryToString(ullSize), &free);
		return CString(text.get());
	}

	// a FILETIME (UTC) as a local CTime; false when it is not a valid time
	bool LocalTime(const FILETIME& ft, CTime& time)
	{
		if (ft.dwHighDateTime == 0 && ft.dwLowDateTime == 0) return false;
		SYSTEMTIME utc, local;
		if (!::FileTimeToSystemTime(&ft, &utc) || !::SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local)) return false;
		if (local.wYear < 1971 || local.wYear > 3000) return false;
		time = CTime(local);
		return true;
	}
}

CString CFindPathWorker::FormatTime(const FILETIME& ft)
{
	// the format of the Path Result window
	SYSTEMTIME utc, local;
	if (!::FileTimeToSystemTime(&ft, &utc) || !::SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local)) return CString();
	TCHAR bufTime[256] = {}, bufDate[256] = {};
	::GetTimeFormat(LOCALE_USER_DEFAULT, 0, &local, nullptr, bufTime, _countof(bufTime));
	::GetDateFormat(LOCALE_USER_DEFAULT, 0, &local, nullptr, bufDate, _countof(bufDate));
	return Loc::F("search.time_and_date", L"{1} - Date: {2}", bufTime, bufDate);
}

void CFindPathWorker::SetCurrentPath(const CString& strPath)
{
	CSingleLock lock(&m_csPath, TRUE);
	m_strCurrentPath = strPath;
}

CString CFindPathWorker::GetCurrentPath() const
{
	CSingleLock lock(&m_csPath, TRUE);
	return m_strCurrentPath;
}

bool CFindPathWorker::Matches(const Entry& entry) const
{
	const bool folder = entry.IsFolder();
	if (folder && m_bSearchFileOnly) return false;
	// the filter (for example *.cpp;*.h or !*.obj) applies to the names of files and folders alike: *.* finds both
	if (!m_Filter.MatchFile(entry.strName)) return false;
	if (!m_bSearchWithoutMatchName)
	{
		if (m_bMatchCase)
		{
			if (entry.strName.Find(m_strSearchTarget) < 0) return false;
		}
		else
		{
			CString strLower = entry.strName;
			strLower.MakeLower();
			if (strLower.Find(m_strSearchTargetLower) < 0) return false;
		}
	}
	if (m_bSearchWithSize)
	{
		// a folder has no size of its own: a size condition finds files only
		if (folder) return false;
		const double size = static_cast<double>(entry.ullSize);
		if (size < m_dMinFileSize) return false;
		if (m_dMaxFileSize >= 0 && size > m_dMaxFileSize) return false;
	}
	if (m_bSearchWitheModifiedDate)
	{
		CTime t;
		if (!LocalTime(entry.ftModified, t) || t < m_StartModifiedDate || t > m_EndModifiedDate) return false;
	}
	if (m_bSearchWitheCreatedDate)
	{
		CTime t;
		if (!LocalTime(entry.ftCreated, t) || t < m_StartCreatedDate || t > m_EndCreatedDate) return false;
	}
	return true;
}

void CFindPathWorker::AddResult(const CString& strFolder, const Entry& entry)
{
	PATH_RESULT_DATA data;
	data._strPathName = entry.strName;
	data._strLocation = strFolder;
	data._strPathType = entry.IsFolder() ? Loc::T("common.folder", L"Folder") : Loc::T("common.file", L"File");
	if (!entry.IsFolder()) data._strPathSize = SizeText(entry.ullSize);
	data._strReadOnly = (entry.dwAttributes & FILE_ATTRIBUTE_READONLY) ? Loc::T("common.yes", L"Yes") : _T("No");
	data._strPathCreatedTime = FormatTime(entry.ftCreated);
	data._strPathModifiedTime = FormatTime(entry.ftModified);
	m_pathResultDataList.push_back(std::move(data));
}

void CFindPathWorker::ListFolder(const CString& strFolder, int nDepth)
{
	if (m_bCancel) return;
	SetCurrentPath(strFolder);
	std::vector<CString> subFolders;
	ForEachEntry(strFolder, [&](const Entry& entry)
	{
		if (m_bCancel) return false;
		++m_nChecked;
		if (Matches(entry))
		{
			AddResult(strFolder, entry);
			++m_nFound;
		}
		// symbolic links and junctions to folders are not entered (they can loop back), nor excluded folders
		if (entry.IsFolder() && !(entry.dwAttributes & FILE_ATTRIBUTE_REPARSE_POINT) && !m_Filter.ExcludeFolder(entry.strName))
		{
			subFolders.push_back(JoinPath(strFolder, entry.strName));
		}
		return true;
	});
	if (!m_bSearchInSubdirectory || nDepth > 512) return;
	for (const auto& strSub : subFolders)
	{
		if (m_bCancel) return;
		ListFolder(strSub, nDepth + 1);
	}
}

void CFindPathWorker::FindPathWithCondition()
{
	m_nFindProgress = -1;
	ListFolder(m_strFolder, 0);
	m_nTotalSearch = m_nChecked;
	m_nFindProgress = 100;
}

void CFindPathWorker::FindAllFiles()
{
	ForEachEntry(m_strFolder, [&](const Entry& entry)
	{
		++m_nTotalSearch;
		if (!entry.IsFolder()) AddResult(m_strFolder, entry);
		return true;
	});
}

void CFindPathWorker::FindAllFolders()
{
	ForEachEntry(m_strFolder, [&](const Entry& entry)
	{
		++m_nTotalSearch;
		if (entry.IsFolder()) AddResult(m_strFolder, entry);
		return true;
	});
}
