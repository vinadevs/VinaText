/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// Reads the context of a prompt: files and texts, whole or some lines of them. Files are only read: nothing is run,
// changed or sent. What cannot be read is reported, never left out silently.

#include "PromptDocument.h"
#include "SensitiveData.h"
#include <atomic>
#include <functional>
#include <mutex>

namespace Prompt
{
	struct LoadedContext
	{
		std::string id;                  // of the ContextItem, or "field:<id>" for a file chosen in a field
		std::string fieldId;             // when it comes from a field
		std::string label, source;       // source: the file name (never the folder)
		std::string language, lines;
		std::string text;                // what goes into the output (selected lines, redacted when wanted)
		std::string error;               // not empty: it could not be read
		uint64_t fileBytes = 0;
		size_t totalLines = 0;
		size_t tokens = 0;
		uint64_t hash = 0;               // of the selected text, before redaction
		std::vector<Finding> findings;   // in the selected text, before redaction
		bool redacted = false;
		bool missing = false;            // the file does not exist
		bool partial = false;            // some lines asked for are not there
	};

	// the text of a document that is not a text file (PDF, Word, ...); false with a reason
	using TextExtractor = std::function<bool(const std::wstring& path, std::string& text, std::string& error)>;

	class ContextBuilder
	{
	public:
		uint64_t maxFileBytes = 32ull * 1024 * 1024;
		// false: files of other computers are not touched. Opening a prompt that somebody sent must not connect anywhere
		// (Windows would sign in there); the user allows it by choosing Reload
		std::atomic<bool> allowNetwork{ true };
		TextExtractor extractor;                                  // may be empty
		std::function<bool(const std::wstring& path)> canExtract;

		// the included items in order, then the files of the fields (Options::selfContained). baseFolder: of the .vprompt file
		std::vector<LoadedContext> Load(const Document& d, const std::wstring& baseFolder, const std::atomic<bool>* cancel = nullptr);

		static bool DecodeText(const std::string& bytes, std::string& text, std::string& error);   // UTF-8, UTF-16, or the Windows code page
		static std::string LanguageOf(const std::string& fileName);                                // "a.cpp" -> "cpp"
		static std::wstring ResolvePath(const ContextItem& item, const std::wstring& baseFolder);
		static bool IsNetworkPath(const std::wstring& path);
		static std::string FileName(const std::string& path);
	private:
		struct Cached { uint64_t time = 0, size = 0; std::string text, error; size_t lines = 0; unsigned use = 0; };
		bool ReadText(const std::wstring& path, Cached& out, bool& missing);
		std::mutex m_mutex;
		std::map<std::wstring, Cached> m_cache;                   // files of the last load
		unsigned m_nUse = 0;
	};
}
