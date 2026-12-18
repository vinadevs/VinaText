/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

//////////////////////////////////
// path utils

namespace PathUtils
{
	HMODULE LoadEditorDll(CString strEditorDll = NULL);
	HMODULE LoadLexerDll(CString strLexerDll = NULL);
	CString	GetVinaTextPath();
	CString	GetVinaTextExePath();
	CString GetVinaTextBookmarkPath();
	CString GetVinaTextBackUpPath();
	CString	GetVinaTextAppDataPath();
	CString GetLanguageSettingFilePath(const CString & strLanguageName);
	CString	GetVinaTextPackagePath();
	CString GetSyntaxHighlightUserDataPath();
	CString GetAbsolutePath(const CString& strPath);
	CString GetDataBaseFileFilter();
	CString	GetWindowSystemPath();
	CString GetDataBaseFileFilter();
	CString GetFileExtention(const CString& strFile);
	CString GetFileNameWithoutExtension(const CString& strFileName);
	CString GetLastLevelPath(const CString& strPath);
	BOOL RenameFile(const CString& strFileOld, const CString& strFileNew);
	CString GetContainerPath(const CString&  path);
	CString GetFilenameFromPath(LPCTSTR path);
	CString GetCopyFileFromSourceFile(const CString& strDestFolder, const CString& strSourceFile, BOOL bIsCutFileOperation = FALSE);
	BOOL IsDirectory(const CString& strPath);
	// a device (NUL, CON, COM1, \.\PhysicalDrive0, a pipe ...), not a file or a folder: never opened as a document
	BOOL IsDevicePath(const CString& strPath);
	void GetAllFilesFromFolder(const CString& sDir, std::vector<CString>& vecFiles, BOOL bIncludeSubFolder = TRUE);
	void GetAllFolderFromFolder(const CString& sDir, std::vector<CString>& vecPaths, BOOL bIncludeSubFolder = TRUE);
	void GetAllPathFromFolder(const CString& sDir, std::vector<CString>& vecPaths, BOOL bIncludeSubFolder = TRUE);
	BOOL CreateNewEmptyFile(const CString& szFile);
	BOOL SaveFileTruncate(const CString& szFile, const CString& strContent);
	BOOL SaveFileAppendNoDuplicateLine(const CString& szFile, CString& strContentToAppend);
	BOOL OpenFile(const CString& szFile, CString & strContent);
	BOOL OpenFile(const CString& szFile, CStringArray& arrLine);
	BOOL OpenFileBinaryMode(const CString & strFile, std::string & str);
	char* OpenFileToBuffer(const CString&  szFile, long* lSize);
	BOOL SendToRecycleBin(HWND hParentHWND, const CString& strPath, BOOL bAllowUndo = TRUE);
	BOOL IsFileReadOnly(const CString& szFile);
	LONGLONG GetFileSize(const CString& szFile);
	char * SizeMemoryToString(uint64_t size);
	BOOL OpenFileSystem(CString szFile);
	BOOL IsBinaryFile(const CString & strFile, BINARY_FILE_TYPE BinnaryFileType = FILE_BINNARY);
	BOOL IsImageFile(const CString & strFile);
	BOOL IsPdfFile(const CString & strFile);
	BOOL IsMediaFile(const CString & strFile);
	BOOL IsOfficeFile(const CString & strFile);
}