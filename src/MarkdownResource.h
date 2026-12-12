/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// Local files of the Markdown preview: the images the page asks for and the files its links point to.
// No MFC (unit tested on its own). Every path is resolved, canonicalized and checked before a file is opened:
//   - relative addresses are relative to the folder of the document; without a folder (unsaved document) nothing resolves
//   - device paths (\\?\, \\.\), alternate data streams, wildcards and network paths outside the document folder are refused
//   - the final path (links and junctions followed) must still satisfy the policy
//   - images: known image extensions only, a size limit, regular files only

#include <string>

namespace Markdown
{
	enum class LocalPolicy { DocumentFolder = 0, AnyLocal = 1, None = 2 };

	struct LocalPath
	{
		bool ok = false;
		bool missing = false;     // allowed, but there is no such file
		bool directory = false;
		std::wstring path;        // canonical path
		std::string fragment;     // "#part" of a link, without '#'
		std::string reason;       // why not (for the log: never contains file contents)
	};

	// a relative or local address (UTF-8, already percent decoded) -> path; bImage: only image files
	LocalPath ResolveLocalPath(const std::wstring& documentFolder, const std::string& address, LocalPolicy policy, bool bImage);

	struct LoadedFile
	{
		int status = 404;         // 200, 403 (not allowed), 404 (missing), 413 (too large)
		std::string data;
		std::wstring contentType;
		std::string reason;
	};

	LoadedFile LoadImageFile(const std::wstring& documentFolder, const std::string& address, LocalPolicy policy, size_t maxBytes);

	bool IsImageExtension(const std::wstring& path);
	std::wstring ImageContentType(const std::wstring& path);
	std::wstring Utf8ToWide(const std::string& s);
	std::string WideToUtf8(const std::wstring& s);
}
