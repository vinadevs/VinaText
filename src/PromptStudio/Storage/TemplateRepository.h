/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// The template library: the built-in templates (a folder for each category, read only) and the user's own.
//   <Packages>\prompt-templates\<category>\*.vtemplate
//   <AppData>\prompt-templates\*.vtemplate          custom and imported ones
//   <AppData>\prompt-templates\library.json         favorites and recently used
// A file put into either folder is found at the next start or Refresh: no code knows a template by name.

#include "../Core/PromptTemplate.h"

namespace Prompt
{
	struct LibraryEntry
	{
		Template t;
		std::wstring file;
		bool custom = false;
		std::wstring searchText;   // folded: name, description, tags, category
	};
	using EntryPtr = std::shared_ptr<const LibraryEntry>;

	struct LibraryFilter
	{
		enum class Group { All, Favorites, Recent, Custom };
		Group group = Group::All;
		std::string category;      // empty: every one
		std::string tag;
		std::string words;         // every word must be found
	};

	class TemplateRepository
	{
	public:
		void SetFolders(const std::wstring& builtIn, const std::wstring& user);
		void Refresh();                                     // reads the folders again
		const std::vector<EntryPtr>& All() { Ensure(); return m_entries; }
		const std::vector<std::string>& Categories() { Ensure(); return m_categories; }
		std::vector<std::string> Tags(const std::string& category);
		EntryPtr Find(const std::string& id);
		std::vector<EntryPtr> Search(const LibraryFilter& filter);   // best matches first; recent ones by time
		const Problems& LoadProblems() { Ensure(); return m_problems; }   // files that were not loaded, and why

		bool IsFavorite(const std::string& id) { Ensure(); return m_favorites.count(id) != 0; }
		void SetFavorite(const std::string& id, bool on);
		void MarkUsed(const std::string& id);
		const std::vector<std::string>& Recent() { Ensure(); return m_recent; }

		// a custom template; an existing custom one with the same id is replaced. t.id is made unique when it is a built-in one's
		bool Save(Template& t, std::string& error);
		bool Remove(const std::string& id, std::string& error);      // custom ones only
		bool Import(const std::wstring& file, Template& imported, std::string& error, bool replace);   // error "exists": ask, then replace
		bool Export(const std::string& id, const std::wstring& file, std::string& error);

		static bool WriteFile(const std::wstring& path, const std::string& text, std::string& error);   // through a temporary file
		static constexpr size_t MAX_RECENT = 20, MAX_FILES = 5000;
	private:
		void Ensure() { if (!m_bLoaded) Refresh(); }
		void LoadFolder(const std::wstring& folder, bool custom, int depth, std::set<std::string>& ids);
		bool SaveState(std::string& error);
		std::wstring FileFor(const Template& t) const;
		std::wstring m_builtIn, m_user;
		bool m_bLoaded = false;
		std::vector<EntryPtr> m_entries;
		std::vector<std::string> m_categories;
		Problems m_problems;
		std::set<std::string> m_favorites;
		std::vector<std::string> m_recent;                  // newest first
	};
}
