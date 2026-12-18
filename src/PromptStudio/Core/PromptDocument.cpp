/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "PromptDocument.h"
#include <algorithm>

namespace Prompt
{
	const char* FormatName(Format f) { return f == Format::Json ? "json" : f == Format::PlainText ? "text" : "markdown"; }
	const char* FormatExtension(Format f) { return f == Format::Json ? "json" : f == Format::PlainText ? "txt" : "md"; }
	bool FormatFromName(const std::string& s, Format& f)
	{
		for (Format i : { Format::Markdown, Format::Json, Format::PlainText }) if (s == FormatName(i)) { f = i; return true; }
		return false;
	}

	Json Section::Value(const Field& f) const
	{
		auto i = values.find(f.id);
		Json v;
		return i != values.end() && Coerce(f, i->second, v) ? v : InitialValue(f);
	}

	int Document::SectionIndex(const std::string& id) const
	{
		for (size_t i = 0; i < sections.size(); ++i) if (sections[i].id == id) return static_cast<int>(i);
		return -1;
	}

	int Document::ContextIndex(const std::string& id) const
	{
		for (size_t i = 0; i < context.size(); ++i) if (context[i].id == id) return static_cast<int>(i);
		return -1;
	}

	const Field* Document::Find(const std::string& fieldId, const Section** section) const
	{
		for (const Section& s : sections)
			if (const Field* f = FindField(s.fields, fieldId)) { if (section) *section = &s; return f; }
		return nullptr;
	}

	std::set<std::string> Document::AllNames() const
	{
		std::set<std::string> r;
		for (const Section& s : sections)
		{
			std::vector<const Field*> all;
			Flatten(s.fields, all);
			for (const Field* f : all) r.insert(f->id);
		}
		for (const Variable& v : variables) r.insert(v.name);
		return r;
	}

	std::string Document::UniqueSectionId(const std::string& wish) const
	{
		std::string id = wish;
		for (int n = 2; SectionIndex(id) >= 0; ++n) id = wish + "_" + std::to_string(n);
		return id;
	}

	void Document::AddSection(size_t at, const std::string& name)
	{
		Section s;
		s.id = UniqueSectionId(MakeName(name));
		s.title = name;
		s.custom = true;
		sections.insert(sections.begin() + static_cast<std::ptrdiff_t>((std::min)(at, sections.size())), s);
	}

	void Document::DuplicateSection(size_t index)
	{
		if (index >= sections.size()) return;
		Section s = sections[index];
		std::set<std::string> used = AllNames();
		std::map<std::string, std::string> renamed;
		std::vector<Field*> all;
		std::vector<std::vector<Field>*> open{ &s.fields };
		while (!open.empty())
		{
			std::vector<Field>* list = open.back();
			open.pop_back();
			for (Field& f : *list) { all.push_back(&f); open.push_back(&f.fields); }
		}
		for (Field* f : all)
		{
			std::string id = f->id;
			for (int n = 2; used.count(id); ++n) id = f->id + "_" + std::to_string(n);
			used.insert(id);
			renamed[f->id] = id;
		}
		for (Field* f : all)
		{
			for (Condition& c : f->visibleIf) { auto i = renamed.find(c.field); if (i != renamed.end()) c.field = i->second; }
			f->id = renamed[f->id];
		}
		Values values;
		for (const auto& v : s.values) { auto i = renamed.find(v.first); if (i != renamed.end()) values[i->second] = v.second; }
		s.values = values;
		for (const auto& r : renamed) ReplaceAll(s.body, "{{" + r.first + "}}", "{{" + r.second + "}}");
		s.id = UniqueSectionId(s.id);
		s.title += " (copy)";
		s.custom = true;
		s.required = false;
		sections.insert(sections.begin() + static_cast<std::ptrdiff_t>(index) + 1, s);
	}

	void Document::MoveSection(size_t from, size_t to)
	{
		if (from >= sections.size() || to >= sections.size() || from == to) return;
		const Section s = sections[from];
		sections.erase(sections.begin() + static_cast<std::ptrdiff_t>(from));
		sections.insert(sections.begin() + static_cast<std::ptrdiff_t>(to), s);
	}

	static std::string ContextId(const Document& d)
	{
		for (size_t n = d.context.size() + 1;; ++n) { const std::string id = "context_" + std::to_string(n); if (d.ContextIndex(id) < 0) return id; }
	}

	void Document::AddContextFile(const std::string& path, const std::string& label)
	{
		ContextItem c;
		c.id = ContextId(*this);
		c.path = path;
		c.label = label;
		context.push_back(c);
	}

	void Document::AddContextText(const std::string& text, const std::string& label)
	{
		ContextItem c;
		c.id = ContextId(*this);
		c.kind = ContextItem::Kind::Text;
		c.text = ToLf(text);
		c.label = label;
		context.push_back(c);
	}

	// ============================================================================================ conditions

	namespace
	{
		struct Visibility
		{
			const Document& d;
			std::map<std::string, std::pair<const Field*, const Section*>> fields;
			std::map<std::string, std::string> group;   // field -> the group it is in
			std::map<std::string, int> state;           // 1 being looked at, 2 visible, 3 hidden

			explicit Visibility(const Document& doc) : d(doc) { for (const Section& s : d.sections) Add(s, s.fields, std::string()); }
			void Add(const Section& s, const std::vector<Field>& list, const std::string& parent)
			{
				for (const Field& f : list)
				{
					if (!fields.insert({ f.id, { &f, &s } }).second) continue;
					if (!parent.empty()) group[f.id] = parent;
					Add(s, f.fields, f.id);
				}
			}
			bool Holds(const Condition& c)
			{
				std::string value;
				bool empty = true;
				std::vector<std::string> items;
				auto i = fields.find(c.field);
				if (i != fields.end())
				{
					if (!Visible(c.field)) return false;   // what depends on a hidden field is hidden too
					const Json v = i->second.second->Value(*i->second.first);
					value = PlainText(v);
					items = ListItems(v);
					empty = IsEmpty(*i->second.first, v);
				}
				else
				{
					for (const Variable& v : d.variables) if (v.name == c.field) { value = v.value; empty = Trim(value).empty(); }
				}
				const bool in = std::find(items.begin(), items.end(), c.value) != items.end();
				if (c.op == "empty") return empty;
				if (c.op == "notEmpty") return !empty;
				if (c.op == "contains") return in || (!c.value.empty() && Fold(value).find(Fold(c.value)) != std::wstring::npos);
				const bool same = items.empty() ? value == c.value : in;
				return c.op == "notEquals" ? !same : same;
			}
			bool Visible(const std::string& id)
			{
				int& s = state[id];
				if (s == 1 || s == 2) return true;   // 1: conditions in a circle; the validator reports them
				if (s == 3) return false;
				s = 1;
				const Field* f = fields[id].first;
				bool r = true;
				auto g = group.find(id);
				if (g != group.end()) r = Visible(g->second);
				for (size_t i = 0; r && f && i < f->visibleIf.size(); ++i) r = Holds(f->visibleIf[i]);
				state[id] = r ? 2 : 3;
				return r;
			}
		};
	}

	std::set<std::string> VisibleFields(const Document& d)
	{
		Visibility v(d);
		std::vector<std::string> ids;
		for (const auto& f : v.fields) ids.push_back(f.first);
		std::set<std::string> r;
		for (const std::string& id : ids) if (v.Visible(id)) r.insert(id);
		return r;
	}

	bool ParseLineRanges(const std::string& text, std::vector<std::pair<size_t, size_t>>& ranges)
	{
		ranges.clear();
		auto number = [](const std::string& s, size_t& n)
		{
			const std::string t = Trim(s);
			if (t.empty() || t.size() > 9 || t.find_first_not_of("0123456789") != std::string::npos) return false;
			n = static_cast<size_t>(std::stoul(t));
			return n > 0;
		};
		for (const std::string& part : Split(text, ','))
		{
			if (Trim(part).empty()) continue;
			const size_t dash = part.find('-');
			size_t a = 0, b = 0;
			if (!number(part.substr(0, dash), a)) return false;
			if (dash == std::string::npos) b = a;
			else if (!number(part.substr(dash + 1), b) || b < a) return false;
			ranges.push_back({ a, b });
		}
		return true;
	}
}
