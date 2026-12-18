/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "TemplateRepository.h"
#include "../../Localization.h"
#include <algorithm>
#include <cstdio>

namespace Prompt
{
	namespace
	{
		std::wstring Combine(const std::wstring& folder, const std::wstring& name) { return folder + (folder.empty() || folder.back() == L'\\' ? L"" : L"\\") + name; }

		// folders and files in the order of their names ("01-software-engineering" first)
		void List(const std::wstring& folder, std::vector<std::wstring>& folders, std::vector<std::wstring>& files)
		{
			WIN32_FIND_DATAW f;
			HANDLE h = ::FindFirstFileW(Combine(folder, L"*").c_str(), &f);
			if (h == INVALID_HANDLE_VALUE) return;
			do
			{
				const std::wstring name = f.cFileName;
				if (name == L"." || name == L".." || (f.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) continue;
				if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) folders.push_back(Combine(folder, name));
				else if (name.size() > 10 && _wcsicmp(name.c_str() + name.size() - 10, L".vtemplate") == 0) files.push_back(Combine(folder, name));
			} while (::FindNextFileW(h, &f));
			::FindClose(h);
			std::sort(folders.begin(), folders.end());
			std::sort(files.begin(), files.end());
		}

		EntryPtr MakeEntry(const Template& t, const std::wstring& file, bool custom)
		{
			auto e = std::make_shared<LibraryEntry>();
			e->t = t;
			e->file = file;
			e->custom = custom;
			e->searchText = Fold(t.name + "\n" + t.description + "\n" + Join(t.tags, " ") + "\n" + t.category);
			return e;
		}
	}

	void TemplateRepository::SetFolders(const std::wstring& builtIn, const std::wstring& user)
	{
		m_builtIn = builtIn;
		m_user = user;
		m_bLoaded = false;
	}

	void TemplateRepository::LoadFolder(const std::wstring& folder, bool custom, int depth, std::set<std::string>& ids)
	{
		std::vector<std::wstring> folders, files;
		List(folder, folders, files);
		for (const std::wstring& file : files)
		{
			if (m_entries.size() >= MAX_FILES) return;
			const std::string name = Narrow(file.substr(file.find_last_of(L'\\') + 1));
			std::string text, error;
			Template t;
			Problems problems;
			if (!ReadFileBytes(file, text, error, MAX_TEMPLATE_BYTES)) { m_problems.push_back({ name, error }); continue; }
			if (!TemplateFromText(text, t, problems)) { m_problems.push_back({ name, ProblemsText(problems, 3) }); continue; }
			if (!ids.insert(t.id).second) { m_problems.push_back({ name, Loc::U("prompt.another_template_already_has_the_id", L"Another template already has the id \"{1}\".", t.id)}); continue; }
			m_entries.push_back(MakeEntry(t, file, custom));
			if (std::find(m_categories.begin(), m_categories.end(), t.category) == m_categories.end()) m_categories.push_back(t.category);
		}
		if (depth < 2) for (const std::wstring& f : folders) LoadFolder(f, custom, depth + 1, ids);
	}

	void TemplateRepository::Refresh()
	{
		m_bLoaded = true;
		m_entries.clear();
		m_categories.clear();
		m_problems.clear();
		m_favorites.clear();
		m_recent.clear();
		std::set<std::string> ids;
		if (!m_builtIn.empty()) LoadFolder(m_builtIn, false, 0, ids);
		if (!m_user.empty()) LoadFolder(m_user, true, 0, ids);
		std::string text, error;
		Json j;
		if (!m_user.empty() && ReadFileBytes(Combine(m_user, L"library.json"), text, error, 1024 * 1024) && ParseJson(text, j, error) && j.is<picojson::object>())
		{
			const picojson::object& o = j.get<picojson::object>();
			if (const picojson::array* a = GetArray(o, "favorites")) for (const Json& i : *a) if (i.is<std::string>()) m_favorites.insert(i.get<std::string>());
			if (const picojson::array* a = GetArray(o, "recent")) for (const Json& i : *a) if (i.is<std::string>() && m_recent.size() < MAX_RECENT) m_recent.push_back(i.get<std::string>());
		}
	}

	std::vector<std::string> TemplateRepository::Tags(const std::string& category)
	{
		Ensure();
		std::set<std::string> tags;
		for (const EntryPtr& e : m_entries) if (category.empty() || e->t.category == category) tags.insert(e->t.tags.begin(), e->t.tags.end());
		return std::vector<std::string>(tags.begin(), tags.end());
	}

	EntryPtr TemplateRepository::Find(const std::string& id)
	{
		Ensure();
		for (const EntryPtr& e : m_entries) if (e->t.id == id) return e;
		return nullptr;
	}

	std::vector<EntryPtr> TemplateRepository::Search(const LibraryFilter& f)
	{
		Ensure();
		std::vector<std::wstring> words;
		for (const std::string& w : Split(f.words, ' ')) if (!Trim(w).empty()) words.push_back(Fold(Trim(w)));
		std::vector<std::pair<int, EntryPtr>> found;
		auto add = [&](const EntryPtr& e)
		{
			if (!f.category.empty() && e->t.category != f.category) return;
			if (f.group == LibraryFilter::Group::Favorites && !m_favorites.count(e->t.id)) return;
			if (f.group == LibraryFilter::Group::Custom && !e->custom) return;
			if (!f.tag.empty() && std::find(e->t.tags.begin(), e->t.tags.end(), f.tag) == e->t.tags.end()) return;
			int rank = 0;
			const std::wstring name = words.empty() ? std::wstring() : Fold(e->t.name);
			for (const std::wstring& w : words)
			{
				if (e->searchText.find(w) == std::wstring::npos) return;
				if (name.find(w) == std::wstring::npos) ++rank;   // in the name counts more
			}
			found.push_back({ rank, e });
		};
		if (f.group == LibraryFilter::Group::Recent) { for (const std::string& id : m_recent) if (const EntryPtr e = Find(id)) add(e); }
		else
		{
			for (const EntryPtr& e : m_entries) add(e);
			std::stable_sort(found.begin(), found.end(), [](const std::pair<int, EntryPtr>& a, const std::pair<int, EntryPtr>& b) { return a.first < b.first; });
		}
		std::vector<EntryPtr> r;
		for (const auto& i : found) r.push_back(i.second);
		return r;
	}

	// ============================================================================================ the user's part

	bool TemplateRepository::WriteFile(const std::wstring& path, const std::string& text, std::string& error)
	{
		const std::wstring temp = path + L"." + std::to_wstring(::GetCurrentProcessId()) + L".tmp";
		HANDLE h = ::CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (h == INVALID_HANDLE_VALUE) { error = Loc::U("prompt.the_file_could_not_be_written", L"The file could not be written."); return false; }
		DWORD n = 0;
		bool ok = ::WriteFile(h, text.data(), static_cast<DWORD>(text.size()), &n, nullptr) && n == text.size() && ::FlushFileBuffers(h);
		::CloseHandle(h);
		ok = ok && ::MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
		if (!ok) { ::DeleteFileW(temp.c_str()); error = Loc::U("prompt.the_file_could_not_be_written", L"The file could not be written."); }
		return ok;
	}

	bool TemplateRepository::SaveState(std::string& error)
	{
		if (m_user.empty()) return true;
		::CreateDirectoryW(m_user.c_str(), nullptr);
		picojson::object o;
		picojson::array favorites, recent;
		for (const std::string& i : m_favorites) favorites.push_back(Json(i));
		for (const std::string& i : m_recent) recent.push_back(Json(i));
		o["favorites"] = Json(favorites);
		o["recent"] = Json(recent);
		return WriteFile(Combine(m_user, L"library.json"), PrettyJson(Json(o)), error);
	}

	void TemplateRepository::SetFavorite(const std::string& id, bool on)
	{
		Ensure();
		if (on ? !m_favorites.insert(id).second : !m_favorites.erase(id)) return;
		std::string ignored;
		SaveState(ignored);
	}

	void TemplateRepository::MarkUsed(const std::string& id)
	{
		Ensure();
		m_recent.erase(std::remove(m_recent.begin(), m_recent.end(), id), m_recent.end());
		m_recent.insert(m_recent.begin(), id);
		if (m_recent.size() > MAX_RECENT) m_recent.resize(MAX_RECENT);
		std::string ignored;
		SaveState(ignored);
	}

	// the name of the file comes from the id, with safe characters only; two ids never share a file
	std::wstring TemplateRepository::FileFor(const Template& t) const
	{
		char hash[20];
		std::snprintf(hash, sizeof(hash), "%08x", static_cast<unsigned>(Hash(t.id)));
		return Combine(m_user, Widen(MakeName(t.name) + "-" + hash + ".vtemplate"));
	}

	bool TemplateRepository::Save(Template& t, std::string& error)
	{
		Ensure();
		if (m_user.empty()) { error = Loc::U("prompt.there_is_no_folder_for_custom_templates", L"There is no folder for custom templates."); return false; }
		const std::string wish = t.id.compare(0, 7, "custom/") == 0 ? t.id.substr(7) : t.id;
		for (int n = 2; ; ++n)
		{
			const EntryPtr e = Find(t.id);
			if (!e || e->custom) break;
			t.id = "custom/" + wish + "-" + std::to_string(n);
		}
		Problems problems;
		CheckTemplate(t, problems, nullptr);
		Template again;
		const std::string text = TemplateToText(t);
		if (problems.empty()) TemplateFromText(text, again, problems);   // what is written can be read
		if (!problems.empty()) { error = ProblemsText(problems, 5); return false; }
		::CreateDirectoryW(m_user.c_str(), nullptr);
		const EntryPtr old = Find(t.id);
		const std::wstring file = FileFor(t);
		if (!WriteFile(file, text, error)) return false;
		if (old && _wcsicmp(old->file.c_str(), file.c_str()) != 0) ::DeleteFileW(old->file.c_str());   // it was renamed
		Refresh();
		return true;
	}

	bool TemplateRepository::Remove(const std::string& id, std::string& error)
	{
		const EntryPtr e = Find(id);
		if (!e || !e->custom) { error = Loc::U("prompt.only_custom_templates_can_be_deleted", L"Only custom templates can be deleted."); return false; }
		if (!::DeleteFileW(e->file.c_str())) { error = Loc::U("prompt.the_file_could_not_be_deleted", L"The file could not be deleted."); return false; }
		m_favorites.erase(id);
		m_recent.erase(std::remove(m_recent.begin(), m_recent.end(), id), m_recent.end());
		SaveState(error);
		error.clear();
		Refresh();
		return true;
	}

	bool TemplateRepository::Import(const std::wstring& file, Template& t, std::string& error, bool replace)
	{
		std::string text;
		Problems problems;
		if (!ReadFileBytes(file, text, error, MAX_TEMPLATE_BYTES)) return false;
		if (!TemplateFromText(text, t, problems)) { error = ProblemsText(problems, 5); return false; }
		const EntryPtr e = Find(t.id);
		if (e && e->custom && !replace) { error = Loc::U("prompt.exists", L"exists"); return false; }
		return Save(t, error);
	}

	bool TemplateRepository::Export(const std::string& id, const std::wstring& file, std::string& error)
	{
		const EntryPtr e = Find(id);
		if (!e) { error = Loc::U("prompt.the_template_does_not_exist", L"The template does not exist."); return false; }
		return WriteFile(file, TemplateToText(e->t), error);
	}
}
