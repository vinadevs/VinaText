/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

#include <string>
#include <vector>

// Writing files without losing the previous content when something goes wrong. Used by Save, Save As,
// Save a Copy, autosave and Replace in Files. Nothing here touches a window: safe on worker threads.
namespace FileIO
{
	struct ByteSpan
	{
		const char* data;
		size_t size;
	};

	struct WriteResult
	{
		bool bOk = false;
		DWORD dwError = ERROR_SUCCESS;  // Windows error of the failing step
		CString strError;               // message for the user
		CString strMethod;              // "replace", "create", "in place" (diagnostics)
	};

	// Writes the concatenation of parts to strPath.
	// - existing file: the content goes to a temporary file in the same folder, is flushed, then replaces the
	//   original with ReplaceFileW (attributes, ACL, alternate data streams, encryption and compression of the
	//   original are kept). The original is untouched when anything fails before the replacement.
	// - symbolic link: the link target is written (the link stays a link).
	// - hard-linked file, or a folder where no new file can be created: written in place (the file identity and
	//   the other links are kept); the previous content is kept in memory and written back if the write fails.
	// - new file: temporary file, then renamed (fails if another file appeared meanwhile).
	// Read-only / hidden / system attributes of an existing file are lifted for the write and restored.
	WriteResult WriteFileSafely(const CString& strPath, const std::vector<ByteSpan>& parts);

	CString ErrorText(DWORD dwError);

	// Same file on disk: compares volume serial number and file index when both exist (catches hard links, 8.3
	// names, different spellings and mapped drives); otherwise the full paths, ignoring case.
	bool IsSameFile(const CString& strPathA, const CString& strPathB);
}
