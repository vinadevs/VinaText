/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// The archive tab: folders, tree, list, search and what is told about an entry.

#include "stdafx.h"
#include "VinaTextApp.h"
#include "ArchiveDoc.h"
#include "ArchiveView.h"
#include "AppSettings.h"
#include "IconManager.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

using Archive::Row;
using Archive::Column;
using ArchiveViewer::Job;
using ArchiveViewer::JobPtr;

namespace
{
	constexpr size_t ASYNC_ROWS = 20000;               // longer lists are made and sorted on another thread
	constexpr size_t MAX_TREE_CHILDREN = 5000;         // of one folder in the tree; the list shows all of them

	LPCTSTR FilterName(Archive::TypeFilter filter)
	{
		const LPCTSTR names[] = { Loc::T("archive.all_types", L"All types"), Loc::T("common.folders", L"Folders"), Loc::T("archive.text", L"Text"), Loc::T("archive.images", L"Images"), Loc::T("archive.documents", L"Documents"), Loc::T("archive.audio_and_video", L"Audio and video"), Loc::T("archive.archives", L"Archives"), Loc::T("common.encrypted", L"Encrypted") };
		return names[static_cast<int>(filter)];
	}

	LPCTSTR ColumnName(Column column)
	{
		const LPCTSTR names[] = { Loc::T("common.name", L"Name"), Loc::T("common.type", L"Type"), Loc::T("common.size", L"Size"), Loc::T("archive.compressed", L"Compressed"), Loc::T("archive.saved", L"Saved"), Loc::T("common.modified", L"Modified"), Loc::T("common.attributes", L"Attributes"), Loc::T("common.encrypted", L"Encrypted"), _T("CRC-32"), Loc::T("common.folder", L"Folder") };
		return names[static_cast<int>(column)];
	}

	CString Text(const std::wstring& s) { return CString(s.c_str(), static_cast<int>(s.size())); }
}

// ================================================================================================ navigation

void CArchiveView::Navigate(uint32_t folder, bool bAddToHistory, const Row* pSelect)
{
	if (!m_index || folder >= m_index->Folders().size()) return;
	const bool bSelect = pSelect != nullptr;
	const Row select = pSelect ? *pSelect : Row();
	if (m_bSearch) EndSearch();
	m_folder = folder;
	if (bAddToHistory && (m_history.empty() || m_history[m_nHistory] != folder))
	{
		if (!m_history.empty()) m_history.resize(m_nHistory + 1);
		m_history.push_back(folder);
		if (m_history.size() > 500) m_history.erase(m_history.begin());
		m_nHistory = m_history.size() - 1;
	}
	m_bSelectAfter = true;
	m_selectAfter = bSelect ? select : Row{ Archive::None32, false };   // another folder: nothing selected
	FillList();
	SyncTree();
	UpdateAddress();
	UpdateBars();
}

void CArchiveView::FillTree()
{
	m_bSyncingTree = true;
	m_tree.SetRedraw(FALSE);
	m_tree.DeleteAllItems();
	m_treeItems.clear();
	if (m_index)
	{
		const CString name(::PathFindFileName(GetArchiveDocument()->DisplayPath().c_str()));
		const int icon = IconOfName(name);
		HTREEITEM hRoot = m_tree.InsertItem(TVIF_TEXT | TVIF_PARAM | TVIF_IMAGE | TVIF_SELECTEDIMAGE, name, icon, icon, 0, 0, 0, TVI_ROOT, TVI_LAST);
		m_treeItems[0] = hRoot;
		ExpandTree(hRoot);
		m_tree.Expand(hRoot, TVE_EXPAND);
	}
	m_tree.SetRedraw(TRUE);
	m_bSyncingTree = false;
}

// the children of a folder are added when it is opened for the first time
void CArchiveView::ExpandTree(HTREEITEM hItem)
{
	if (!m_index || !hItem || m_tree.GetChildItem(hItem)) return;
	const uint32_t id = static_cast<uint32_t>(m_tree.GetItemData(hItem));
	if (id >= m_index->Folders().size()) return;
	const int icon = IconMgr.FileIconIndex(_T("folder"), TRUE, FALSE);
	m_tree.SetRedraw(FALSE);
	size_t n = 0;
	for (uint32_t child : m_index->Folders()[id].folders)
	{
		if (!AppSettingMgr.m_bArchiveShowHidden && Archive::IsHidden(*m_index, Row{ child, true })) continue;
		if (++n > MAX_TREE_CHILDREN)
		{
			m_tree.InsertItem(TVIF_TEXT | TVIF_PARAM | TVIF_IMAGE | TVIF_SELECTEDIMAGE, Loc::T("archive.more_folders_see_the_list", L"(more folders: see the list)"), icon, icon, 0, 0, static_cast<LPARAM>(id), hItem, TVI_LAST);
			break;
		}
		const Archive::Folder& f = m_index->Folders()[child];
		TVINSERTSTRUCT is = {};
		is.hParent = hItem;
		is.hInsertAfter = TVI_LAST;
		is.item.mask = TVIF_TEXT | TVIF_PARAM | TVIF_IMAGE | TVIF_SELECTEDIMAGE | TVIF_CHILDREN;
		is.item.pszText = const_cast<LPWSTR>(f.name.c_str());
		is.item.iImage = is.item.iSelectedImage = icon;
		is.item.lParam = static_cast<LPARAM>(child);
		is.item.cChildren = f.folders.empty() ? 0 : 1;
		m_treeItems[child] = m_tree.InsertItem(&is);
	}
	m_tree.SetRedraw(TRUE);
}

HTREEITEM CArchiveView::TreeItemOf(uint32_t folder, bool bCreate)
{
	auto it = m_treeItems.find(folder);
	if (it != m_treeItems.end()) return it->second;
	if (!bCreate || folder == 0 || !m_index) return nullptr;
	// from the root down (a path has at most Limits::maxPathDepth folders)
	HTREEITEM hParent = TreeItemOf(m_index->Folders()[folder].parent, true);
	if (!hParent) return nullptr;
	ExpandTree(hParent);
	it = m_treeItems.find(folder);
	return it != m_treeItems.end() ? it->second : nullptr;
}

void CArchiveView::SyncTree()
{
	if (!m_index || !m_tree.GetSafeHwnd()) return;
	m_bSyncingTree = true;
	if (HTREEITEM hItem = TreeItemOf(m_folder, true))
	{
		m_tree.SelectItem(hItem);
		m_tree.EnsureVisible(hItem);
	}
	m_bSyncingTree = false;
}

void CArchiveView::OnTreeExpanding(NMHDR* pNMHDR, LRESULT* pResult)
{
	const NMTREEVIEW* p = reinterpret_cast<NMTREEVIEW*>(pNMHDR);
	if (p->action & TVE_EXPAND) ExpandTree(p->itemNew.hItem);
	*pResult = 0;
}

void CArchiveView::OnTreeSelChanged(NMHDR* pNMHDR, LRESULT* pResult)
{
	const NMTREEVIEW* p = reinterpret_cast<NMTREEVIEW*>(pNMHDR);
	*pResult = 0;
	if (m_bSyncingTree || !m_index || !p->itemNew.hItem) return;
	const uint32_t id = static_cast<uint32_t>(p->itemNew.lParam);
	if (id != m_folder || m_bSearch) Navigate(id, true);
}

void CArchiveView::UpdateAddress()
{
	std::vector<CArchiveBar::Item> items;
	if (m_index)
	{
		std::vector<uint32_t> path;
		for (uint32_t f = m_folder; f != Archive::None32; f = m_index->Folders()[f].parent) path.insert(path.begin(), f);
		for (size_t i = 0; i < path.size(); ++i)
		{
			if (i) items.push_back({ 0, CArchiveBar::Arrow, nullptr, _T("›"), _T("") });
			const CString name = i ? Text(m_index->Folders()[path[i]].name) : CString(::PathFindFileName(GetArchiveDocument()->DisplayPath().c_str()));
			items.push_back({ ArchiveViewer::CRUMB_FLAG | path[i], CArchiveBar::Crumb, nullptr, name, _T("") });
		}
	}
	m_address.Set(std::move(items));
}

// ================================================================================================ list

void CArchiveView::BuildColumns()
{
	m_list.SetRedraw(FALSE);
	while (m_list.DeleteColumn(0)) {}
	m_columns = { Column::Name };
	if (m_bSearch) m_columns.push_back(Column::Location);
	m_columns.push_back(Column::Type);
	m_columns.push_back(Column::Size);
	if (AppSettingMgr.m_bArchiveShowCompressed) m_columns.push_back(Column::Packed);
	if (AppSettingMgr.m_bArchiveShowRatio) m_columns.push_back(Column::Ratio);
	for (Column c : { Column::Modified, Column::Attributes, Column::Encrypted, Column::Crc }) m_columns.push_back(c);
	static const int widths[] = { 260, 130, 90, 95, 60, 125, 75, 75, 80, 200 };
	for (size_t i = 0; i < m_columns.size(); ++i)
	{
		const bool bRight = m_columns[i] == Column::Size || m_columns[i] == Column::Packed || m_columns[i] == Column::Ratio;
		m_list.InsertColumn(static_cast<int>(i), ColumnName(m_columns[i]), bRight ? LVCFMT_RIGHT : LVCFMT_LEFT, static_cast<int>(widths[static_cast<int>(m_columns[i])] * m_dpi));
	}
	m_list.SetRedraw(TRUE);
	ShowSortArrow();
}

void CArchiveView::ShowSortArrow()
{
	CHeaderCtrl* pHeader = m_list.GetHeaderCtrl();
	if (!pHeader) return;
	for (size_t i = 0; i < m_columns.size(); ++i)
	{
		HDITEM hd = { HDI_FORMAT };
		pHeader->GetItem(static_cast<int>(i), &hd);
		hd.fmt &= ~(HDF_SORTUP | HDF_SORTDOWN);
		if (m_columns[i] == m_sort.column) hd.fmt |= m_sort.descending ? HDF_SORTDOWN : HDF_SORTUP;
		pHeader->SetItem(static_cast<int>(i), &hd);
	}
}

void CArchiveView::FillList()
{
	if (!m_index) return;
	CancelJob(m_listJob);
	const Archive::IndexPtr index = m_index;
	const bool bHidden = AppSettingMgr.m_bArchiveShowHidden != FALSE;
	const Archive::SortOrder sort = m_sort;
	const bool bSearch = m_bSearch;
	const uint32_t folder = m_folder;
	Archive::Query query = m_query;
	query.scope = folder;
	query.includeHidden = bHidden;
	const Archive::Folder& f = index->Folders()[folder];
	const size_t n = bSearch ? index->Entries().size() + index->Folders().size() : f.folders.size() + f.files.size();
	auto work = [index, bHidden, sort, bSearch, folder, query](const Archive::CancelFlag& cancel, bool& bTruncated)
	{
		std::vector<Row> rows;
		if (bSearch)
		{
			Archive::SearchResult r = Archive::Search(*index, query, cancel);
			bTruncated = r.truncated;
			rows.swap(r.rows);
		}
		else rows = Archive::ListFolder(*index, folder, bHidden);
		Archive::SortRows(*index, rows, sort, cancel);
		return rows;
	};
	if (n <= ASYNC_ROWS)
	{
		bool bTruncated = false;
		std::vector<Row> rows = work(nullptr, bTruncated);
		SetRows(std::move(rows), bTruncated);
		return;
	}
	const JobPtr job = std::make_shared<Job>();
	job->what = bSearch ? Loc::T("archive.searching", L"Searching...") : Loc::T("archive.sorting", L"Sorting...");
	m_listJob = job;
	const std::shared_ptr<ArchiveViewer::Sink> sink = m_sink;
	ArchiveViewer::Submit([sink, job, work]()
	{
		bool bTruncated = false;
		auto rows = std::make_shared<std::vector<Row>>(work(job->cancel, bTruncated));
		sink->Post([job, rows, bTruncated](CArchiveView& v)
		{
			if (v.m_listJob != job) return;   // another folder, order or search since
			v.m_listJob.reset();
			v.SetRows(std::move(*rows), bTruncated);
			v.UpdateBars();
		});
	});
	UpdateStatus();
}

void CArchiveView::SetRows(std::vector<Row>&& rows, bool bTruncated)
{
	Row keep;
	bool bKeep = false;
	if (m_bSelectAfter) { keep = m_selectAfter; bKeep = keep.id != Archive::None32; }
	else if (const Row* pRow = CurrentRow()) { keep = *pRow; bKeep = true; }
	m_bSelectAfter = false;
	m_list.SetItemState(-1, 0, LVIS_SELECTED | LVIS_FOCUSED);
	m_list.SetItemCountEx(0);
	m_rows = std::move(rows);
	m_bTruncated = bTruncated;
	m_list.SetItemCountEx(static_cast<int>(m_rows.size()), 0);
	int nSelect = -1;
	if (bKeep) for (size_t i = 0; i < m_rows.size(); ++i) if (m_rows[i] == keep) { nSelect = static_cast<int>(i); break; }
	if (nSelect >= 0)
	{
		m_list.SetItemState(nSelect, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
		m_list.EnsureVisible(nSelect, FALSE);
	}
	else if (!m_rows.empty()) m_list.SetItemState(0, LVIS_FOCUSED, LVIS_FOCUSED);
	m_list.Invalidate(FALSE);
	SetTimer(ArchiveViewer::TIMER_PREVIEW, 120, nullptr);
	UpdateStatus();
}

void CArchiveView::RefreshIcons()
{
	m_iconCache.clear();
	if (!m_index || !m_tree.GetSafeHwnd()) return;
	const int folder = IconMgr.FileIconIndex(_T("folder"), TRUE, FALSE);
	for (const auto& item : m_treeItems)
	{
		const int icon = item.first == 0 ? IconOfName(m_tree.GetItemText(item.second)) : folder;
		if (item.second) m_tree.SetItemImage(item.second, icon, icon);
	}
	m_list.Invalidate(FALSE);
}

int CArchiveView::IconOfName(const CString& name)
{
	auto it = m_iconCache.find(name);
	if (it != m_iconCache.end()) return it->second;
	int icon = IconMgr.FileIconIndex(name, FALSE, FALSE);
	if (icon < 0)
	{
		// the icon Windows shows for the extension (nothing is looked up on the disk)
		SHFILEINFO sfi = {};
		const CString ext(Archive::ExtensionOf(std::wstring(name)).c_str());
		HIMAGELIST hSystem = reinterpret_cast<HIMAGELIST>(::SHGetFileInfo(_T("file") + ext, FILE_ATTRIBUTE_NORMAL, &sfi, sizeof(sfi), SHGFI_USEFILEATTRIBUTES | SHGFI_SYSICONINDEX | SHGFI_SMALLICON));
		icon = hSystem ? IconMgr.FileImageListIndexForSystemIcon(sfi.iIcon, hSystem) : 0;
	}
	if (m_iconCache.size() > 5000) m_iconCache.clear();
	m_iconCache[name] = icon;
	return icon;
}

int CArchiveView::IconOf(const Row& row)
{
	return row.folder ? IconMgr.FileIconIndex(_T("folder"), TRUE, FALSE) : IconOfName(Text(m_index->At(row.id).name));
}

CString CArchiveView::CellText(const Row& row, Column column) const
{
	CString s;
	if (row.folder)
	{
		const Archive::Folder& f = m_index->Folders()[row.id];
		const Archive::Entry* e = f.entry != Archive::None32 ? &m_index->At(f.entry) : nullptr;
		switch (column)
		{
		case Column::Name: return Text(f.name);
		case Column::Type: return Loc::T("common.folder", L"Folder");
		case Column::Modified: if (e && e->Has(Archive::HasTime)) s = Text(Archive::FormatTime(e->modified)); break;
		case Column::Attributes: if (e && e->Has(Archive::HasAttributes)) s = Text(Archive::FormatAttributes(e->attributes)); break;
		case Column::Location: if (f.parent != Archive::None32) s = Text(m_index->FolderPath(f.parent)); break;
		}
		return s;
	}
	const Archive::Entry& e = m_index->At(row.id);
	switch (column)
	{
	case Column::Name: return Text(e.name);
	case Column::Type:
	{
		if (e.Has(Archive::Link)) return Loc::T("archive.link", L"Link");
		if (e.Has(Archive::Special)) return Loc::T("archive.special_entry", L"Special entry");
		const Archive::Content content = Archive::ContentFromName(e.name);
		if (content == Archive::Content::Text || content == Archive::Content::Other)
		{
			s = Text(Archive::ExtensionOf(e.name));
			s.TrimLeft(_T('.'));
			if (!s.IsEmpty() && s.GetLength() <= 12) return Loc::F("archive.file", L"{1} file", s.MakeUpper());
		}
		return Archive::ContentName(content);
	}
	case Column::Size: return e.Has(Archive::HasSize) ? Text(Archive::FormatSize(e.size)) : CString(Loc::T("common.unknown", L"Unknown"));
	// solid archives: the entries share their compressed data, so there is no number for one of them
	case Column::Packed: return e.Has(Archive::HasPacked) ? Text(Archive::FormatSize(e.packed)) : CString(_T("—"));
	case Column::Ratio: { const int r = Archive::Ratio(e); if (r >= 0) s.Format(_T("%d%%"), r); else s = _T("—"); return s; }
	case Column::Modified: if (e.Has(Archive::HasTime)) s = Text(Archive::FormatTime(e.modified)); return s;
	case Column::Attributes: if (e.Has(Archive::HasAttributes)) s = Text(Archive::FormatAttributes(e.attributes)); return s;
	case Column::Encrypted: return e.Has(Archive::Encrypted) ? Loc::T("common.yes", L"Yes") : _T("");
	case Column::Crc: if (e.Has(Archive::HasCrc)) s.Format(_T("%08X"), e.crc); return s;
	case Column::Location: return Text(m_index->FolderPath(e.parent));
	}
	return s;
}

void CArchiveView::OnGetDispInfo(NMHDR* pNMHDR, LRESULT* pResult)
{
	LVITEM& item = reinterpret_cast<NMLVDISPINFO*>(pNMHDR)->item;
	*pResult = 0;
	if (!m_index || item.iItem < 0 || item.iItem >= static_cast<int>(m_rows.size())) return;
	const Row& row = m_rows[item.iItem];
	if ((item.mask & LVIF_TEXT) && item.iSubItem < static_cast<int>(m_columns.size()) && item.cchTextMax > 0)
		_tcsncpy_s(item.pszText, item.cchTextMax, CellText(row, m_columns[item.iSubItem]), _TRUNCATE);
	if (item.mask & LVIF_IMAGE) item.iImage = IconOf(row);
}

// typing the first letters of a name
void CArchiveView::OnFindItem(NMHDR* pNMHDR, LRESULT* pResult)
{
	const NMLVFINDITEM* p = reinterpret_cast<NMLVFINDITEM*>(pNMHDR);
	*pResult = -1;
	const int n = static_cast<int>(m_rows.size());
	if (!m_index || !(p->lvfi.flags & (LVFI_STRING | LVFI_PARTIAL)) || !p->lvfi.psz || n == 0) return;
	const size_t length = wcslen(p->lvfi.psz);
	const int start = (std::max)(0, p->iStart);
	for (int k = 0; k < n; ++k)
	{
		const int i = (start + k) % n;
		const std::wstring& name = m_rows[i].folder ? m_index->Folders()[m_rows[i].id].name : m_index->At(m_rows[i].id).name;
		if (_wcsnicmp(name.c_str(), p->lvfi.psz, length) == 0) { *pResult = i; return; }
	}
}

int CArchiveView::FocusedRow() const
{
	const int i = m_list.GetNextItem(-1, LVNI_FOCUSED | LVNI_SELECTED);
	return i >= 0 && i < static_cast<int>(m_rows.size()) ? i : -1;
}

const Row* CArchiveView::CurrentRow() const
{
	if (!m_list.GetSafeHwnd()) return nullptr;
	int i = FocusedRow();
	if (i < 0) i = m_list.GetNextItem(-1, LVNI_SELECTED);
	return i >= 0 && i < static_cast<int>(m_rows.size()) ? &m_rows[i] : nullptr;
}

std::vector<Row> CArchiveView::SelectedRows() const
{
	std::vector<Row> out;
	for (int i = m_list.GetNextItem(-1, LVNI_SELECTED); i >= 0 && i < static_cast<int>(m_rows.size()); i = m_list.GetNextItem(i, LVNI_SELECTED)) out.push_back(m_rows[i]);
	return out;
}

void CArchiveView::OnItemChanged(NMHDR*, LRESULT* pResult)
{
	*pResult = 0;
	SetTimer(ArchiveViewer::TIMER_PREVIEW, 120, nullptr);   // once, also for a large selection
}

void CArchiveView::OnItemActivate(NMHDR*, LRESULT* pResult)
{
	*pResult = 0;
	Execute(ID_ARCHIVE_OPEN);
}

void CArchiveView::OnColumnClick(NMHDR* pNMHDR, LRESULT* pResult)
{
	const int i = reinterpret_cast<NMLISTVIEW*>(pNMHDR)->iSubItem;
	*pResult = 0;
	if (i < 0 || i >= static_cast<int>(m_columns.size())) return;
	if (m_sort.column == m_columns[i]) m_sort.descending = !m_sort.descending;
	else { m_sort.column = m_columns[i]; m_sort.descending = false; }
	ShowSortArrow();   // the widths the user made are kept
	FillList();
}

void CArchiveView::OnSettingsChanged()
{
	if (!m_list.GetSafeHwnd()) return;
	ApplyTheme();
	BuildColumns();
	if (m_state == State::Ready && m_index)
	{
		FillTree();
		FillList();
		SyncTree();
	}
	UpdateMessage();
}

// ================================================================================================ search

void CArchiveView::ApplySearch()
{
	CString s;
	m_search.GetWindowText(s);
	m_query.text = std::wstring(s);
	if (s.IsEmpty() && m_query.filter == Archive::TypeFilter::All)
	{
		if (m_bSearch) { EndSearch(); FillList(); }
		return;
	}
	if (!m_bSearch)
	{
		m_bSearch = true;
		BuildColumns();
		RecalcLayout();
	}
	UpdateBars();
	FillList();
}

void CArchiveView::EndSearch()
{
	if (!m_bSearch) return;
	m_bSearch = false;
	m_query.filter = Archive::TypeFilter::All;
	m_query.text.clear();
	m_search.SetWindowText(_T(""));
	KillTimer(ArchiveViewer::TIMER_SEARCH);   // started by the line above
	BuildColumns();
	RecalcLayout();
	UpdateBars();
}

void CArchiveView::ShowTypeMenu()
{
	CMenu menu;
	menu.CreatePopupMenu();
	for (int i = 0; i <= static_cast<int>(Archive::TypeFilter::Encrypted); ++i)
		menu.AppendMenu(MF_STRING | (static_cast<int>(m_query.filter) == i ? MF_CHECKED : 0), i + 1, FilterName(static_cast<Archive::TypeFilter>(i)));
	CPoint pt(0, 0);
	for (const auto& item : m_options.m_items) if (item.nID == ID_ARCHIVE_SEARCH_TYPE) pt = CPoint(item.rect.left, item.rect.bottom);
	m_options.ClientToScreen(&pt);
	const int cmd = menu.TrackPopupMenu(TPM_RETURNCMD | TPM_LEFTALIGN, pt.x, pt.y, this);
	if (cmd > 0) { m_query.filter = static_cast<Archive::TypeFilter>(cmd - 1); ApplySearch(); }
}

// ================================================================================================ menus

void CArchiveView::ShowMenu(CPoint ptScreen, bool bTree)
{
	if (m_state != State::Ready) return;
	const Row* pRow = bTree ? nullptr : CurrentRow();
	const bool bFolder = bTree || (pRow && pRow->folder);
	CMenu menu;
	menu.CreatePopupMenu();
	auto add = [&](UINT nID, LPCTSTR text) { menu.AppendMenu(MF_STRING | (IsCommandEnabled(nID) ? 0 : MF_GRAYED) | (IsCommandChecked(nID) ? MF_CHECKED : 0), nID, text); };
	auto line = [&]() { if (menu.GetMenuItemCount()) menu.AppendMenu(MF_SEPARATOR); };
	if (pRow && !pRow->folder)
	{
		add(ID_ARCHIVE_OPEN_TAB, Loc::T("archive.open_in_read_only_tab", L"&Open in Read-only Tab\tEnter"));
		add(ID_ARCHIVE_PREVIEW, Loc::T("archive.preview_2", L"&Preview\tSpace"));
	}
	else if (pRow) add(ID_ARCHIVE_OPEN, Loc::T("archive.open_folder", L"&Open Folder\tEnter"));
	if (m_bSearch && pRow) add(ID_ARCHIVE_GO_TO_ENTRY, Loc::T("archive.show_in_its_folder", L"&Show in Its Folder"));
	if (bFolder)
	{
		add(ID_ARCHIVE_EXPAND, Loc::T("archive.expand", L"&Expand"));
		add(ID_ARCHIVE_COLLAPSE, Loc::T("archive.collapse", L"Co&llapse"));
	}
	if (pRow)
	{
		line();
		add(ID_ARCHIVE_COPY_NAME, Loc::T("archive.copy_name", L"Copy &Name\tCtrl+C"));
		add(ID_ARCHIVE_COPY_PATH, pRow->folder ? Loc::T("archive.copy_folder_path", L"Copy &Folder Path\tCtrl+Shift+C") : Loc::T("archive.copy_internal_path", L"Copy &Internal Path\tCtrl+Shift+C"));
		add(ID_ARCHIVE_COPY_INFO, Loc::T("archive.copy_file_information", L"Copy File In&formation"));
	}
	line();
	add(ID_ARCHIVE_REFRESH, Loc::T("archive.refresh", L"&Refresh\tF5"));
	if (pRow) add(ID_ARCHIVE_PROPERTIES, Loc::T("archive.properties", L"P&roperties\tAlt+Enter"));
	add(ID_ARCHIVE_PROPERTIES_ARCHIVE, Loc::T("archive.archive_properties_2", L"&Archive Properties"));
	const UINT nCommand = menu.TrackPopupMenu(TPM_RETURNCMD | TPM_LEFTALIGN | TPM_RIGHTBUTTON, ptScreen.x, ptScreen.y, this);
	if (nCommand) Execute(nCommand);
}

void CArchiveView::OnContextMenu(CWnd* pWnd, CPoint pt)
{
	const bool bKeyboard = pt.x == -1 && pt.y == -1;
	CRect rc;
	if (pWnd == &m_tree)
	{
		m_tree.GetWindowRect(&rc);
		if (bKeyboard) pt = rc.TopLeft() + CPoint(40, 40);
		else
		{
			CPoint ptTree = pt;
			m_tree.ScreenToClient(&ptTree);
			if (HTREEITEM hItem = m_tree.HitTest(ptTree)) m_tree.SelectItem(hItem);
		}
		m_list.SetItemState(-1, 0, LVIS_SELECTED);   // the commands are about the folder of the tree
		ShowMenu(pt, true);
	}
	else if (pWnd == &m_list || pWnd == m_list.GetHeaderCtrl())
	{
		if (bKeyboard)
		{
			m_list.GetWindowRect(&rc);
			pt = rc.TopLeft() + CPoint(40, 40);
			const int i = FocusedRow();
			if (i >= 0 && m_list.GetItemRect(i, &rc, LVIR_LABEL)) { pt = CPoint(rc.left + 10, rc.bottom); m_list.ClientToScreen(&pt); }
		}
		ShowMenu(pt, false);
	}
}

// ================================================================================================ information

CString CArchiveView::StatusSummary() const
{
	if (!m_index) return CString();
	CString s;
	s = Loc::F("archive.files_folders", L"{1} {1|file|files}, {2} {2|folder|folders}", Loc::Arg(m_index->FileCount(), Archive::FormatCount(m_index->FileCount())), Loc::Arg(m_index->FolderCount(), Archive::FormatCount(m_index->FolderCount())));
	return s;
}

CString CArchiveView::ArchiveInformation() const
{
	CString s;
	if (!m_index) return s;
	const Archive::Properties& p = m_index->props;
	auto add = [&s](LPCTSTR label, const std::wstring& value) { if (!value.empty()) s.AppendFormat(_T("%s: %s\r\n"), label, value.c_str()); };
	const std::wstring display = GetArchiveDocument()->DisplayPath();
	add(Loc::T("common.name", L"Name"), ::PathFindFileName(display.c_str()));
	add(Loc::T("common.location", L"Location"), display);
	add(Loc::T("archive.format", L"Format"), Archive::KindName(p.kind));
	add(Loc::T("archive.size_of_the_archive", L"Size of the archive"), Archive::FormatSize(p.fileSize));
	add(Loc::T("common.files", L"Files"), Archive::FormatCount(m_index->FileCount()));
	add(Loc::T("common.folders", L"Folders"), Archive::FormatCount(m_index->FolderCount()));
	add(Loc::T("archive.size_of_the_files", L"Size of the files"), Loc::F("archive.as_the_archive_says_not_checked", L"{1} (as the archive says, not checked)", Archive::FormatSize(m_index->TotalSize())));
	add(Loc::T("archive.compression", L"Compression"), p.method);
	add(Loc::T("archive.solid", L"Solid"), p.solidKnown ? (p.solid ? Loc::T("archive.yes_opening_an_entry_may_need_the_entries", L"Yes (opening an entry may need the entries before it)") : Loc::T("common.no", L"No")) : Loc::T("archive.not_known", L"Not known"));
	add(Loc::T("archive.encrypted_entries", L"Encrypted entries"), Archive::FormatCount(p.encryptedEntries));
	add(Loc::T("archive.file_names_encrypted", L"File names encrypted"), p.headersEncrypted ? Loc::T("common.yes", L"Yes") : Loc::T("common.no", L"No"));
	if (p.multiVolume) add(Loc::T("archive.parts_read", L"Parts read"), std::to_wstring(p.volumes));
	if (GetArchiveDocument()->Depth()) add(Loc::T("archive.inside_another_archive", L"Inside another archive"), Loc::F("archive.level", L"Level {1}", std::to_wstring(GetArchiveDocument()->Depth())));
	add(Loc::T("archive.access", L"Access"), Loc::T("archive.read_only_vinatext_never_changes_an_archive", L"Read-only. VinaText never changes an archive"));
	add(Loc::T("archive.preview", L"Preview"), Loc::T("archive.text_markdown_images_pdf_word_excel", L"Text, Markdown, images, PDF, Word, Excel, PowerPoint, audio, video, and archives inside the archive"));
	if (!p.comment.empty()) s += Loc::F("archive.comment", L"\r\nComment\r\n{1}\r\n", Text(p.comment.substr(0, 20000)));
	if (!p.warnings.empty())
	{
		s += Loc::T("archive.warnings", L"\r\nWarnings\r\n");
		for (const auto& w : p.warnings) s += Text(w) + _T("\r\n");
	}
	return s;
}

CString CArchiveView::ShortInformation(const Row& row) const
{
	CString s;
	if (row.folder)
	{
		const Archive::Folder& f = m_index->Folders()[row.id];
		s = Loc::T("common.folder", L"Folder") + CString(_T("\n")) + Loc::F("archive.files_folders", L"{1} {1|file|files}, {2} {2|folder|folders}", Loc::Arg(f.totalFiles, Archive::FormatCount(f.totalFiles)), Loc::Arg(f.totalFolders, Archive::FormatCount(f.totalFolders)))
			+ _T("\n") + Text(Archive::FormatSize(f.totalSize));
		return s;
	}
	s = CellText(row, Column::Type) + _T("   ") + CellText(row, Column::Size);
	const CString strTime = CellText(row, Column::Modified);
	if (!strTime.IsEmpty()) s += _T("\n") + strTime;
	if (m_index->At(row.id).Has(Archive::Encrypted)) s += CString(_T("   ")) + Loc::T("common.encrypted", L"Encrypted");
	return s;
}

CString CArchiveView::RowInformation(const Row& row) const
{
	CString s;
	auto add = [&s](LPCTSTR label, const CString& value) { if (!value.IsEmpty()) s.AppendFormat(_T("%s: %s\r\n"), label, (LPCTSTR)value); };
	auto bytes = [](uint64_t n) { return Text(Loc::F("archive.bytes", L"{1} ({2} bytes)", Archive::FormatSize(n), Archive::FormatCount(n))); };
	if (row.folder)
	{
		const Archive::Folder& f = m_index->Folders()[row.id];
		add(Loc::T("common.name", L"Name"), Text(f.name));
		add(Loc::T("archive.path_in_archive", L"Path in archive"), Text(m_index->FolderPath(row.id)) + _T("/"));
		add(Loc::T("common.type", L"Type"), Loc::T("common.folder", L"Folder"));
		add(Loc::T("common.files", L"Files"), Text(Archive::FormatCount(f.totalFiles)));
		add(Loc::T("common.folders", L"Folders"), Text(Archive::FormatCount(f.totalFolders)));
		add(Loc::T("archive.size_of_the_files", L"Size of the files"), Text(Archive::FormatSize(f.totalSize)));
		add(Loc::T("common.modified", L"Modified"), CellText(row, Column::Modified));
		if (f.entry == Archive::None32) add(Loc::T("archive.note", L"Note"), Loc::T("archive.the_archive_has_no_entry_for_this_folder_it", L"The archive has no entry for this folder; it is known from the paths of the files in it"));
		return s;
	}
	const Archive::Entry& e = m_index->At(row.id);
	add(Loc::T("common.name", L"Name"), Text(e.name));
	add(Loc::T("archive.path_in_archive", L"Path in archive"), Text(m_index->PathOf(e)));
	add(Loc::T("common.type", L"Type"), CellText(row, Column::Type));
	add(Loc::T("common.size", L"Size"), e.Has(Archive::HasSize) ? bytes(e.size) : CString(Loc::T("archive.not_stored_in_the_archive", L"Not stored in the archive")));
	add(Loc::T("archive.compressed_size", L"Compressed size"), e.Has(Archive::HasPacked) ? bytes(e.packed) : CString(Loc::T("archive.not_available_for_one_entry_compressed", L"Not available for one entry (compressed together with others)")));
	if (Archive::Ratio(e) >= 0) add(Loc::T("archive.saved", L"Saved"), CellText(row, Column::Ratio));
	add(Loc::T("archive.method", L"Method"), Text(m_index->MethodOf(e)));
	add(Loc::T("common.modified", L"Modified"), CellText(row, Column::Modified));
	if (e.Has(Archive::HasCreated)) add(Loc::T("common.created", L"Created"), Text(Archive::FormatTime(e.created)));
	add(Loc::T("common.attributes", L"Attributes"), CellText(row, Column::Attributes));
	add(Loc::T("common.encrypted", L"Encrypted"), e.Has(Archive::Encrypted) ? Loc::T("common.yes", L"Yes") : Loc::T("common.no", L"No"));
	if (e.Has(Archive::HasCrc)) add(Loc::T("archive.checksum_crc_32", L"Checksum (CRC-32)"), CString(m_verified.count(e.index) ? Loc::F("archive.crc_checked", L"{1} (checked: the content matches)", CellText(row, Column::Crc)) : Loc::F("archive.crc_not_checked", L"{1} (as the archive says, not checked)", CellText(row, Column::Crc))));
	if (e.Has(Archive::Link)) add(Loc::T("archive.link_to", L"Link to"), Loc::F("archive.link_target", L"{1} (never followed)", e.extra.empty() ? CString(Loc::T("archive.not_shown", L"Not shown")) : Text(e.extra)));
	if (e.Has(Archive::UnsafeName)) add(Loc::T("archive.note", L"Note"), Loc::T("archive.the_name_would_not_be_safe_as_a_file", L"The name would not be safe as a file name in Windows. VinaText only shows it"));
	return s;
}

void CArchiveView::UpdateStatus()
{
	if (!m_status.GetSafeHwnd()) return;
	CString s;
	const JobPtr job = m_openJob ? m_openJob : (m_listJob ? m_listJob : m_previewJob);
	if (m_state == State::Loading)
	{
		s = Loc::T("archive.reading_the_archive", L"Reading the archive...");
		if (m_loadJob && m_loadJob->done) s += _T(" ") + Loc::F("archive.entry_count", L"{1} {1|entry|entries}", Loc::Arg(m_loadJob->done, Archive::FormatCount(m_loadJob->done)));
	}
	else if (m_state != State::Ready || !m_index) s = Loc::T("archive.not_opened", L"Not opened");
	else if (job && !job->what.IsEmpty())
	{
		s = job->what;
		const uint64_t done = job->done, total = job->total;
		if (total && done) s.AppendFormat(_T("   %d%%"), static_cast<int>((std::min)(100.0, done * 100.0 / total)));
	}
	else
	{
		const UINT nSelected = m_list.GetSelectedCount();
		const Loc::Arg rows(m_rows.size(), Archive::FormatCount(m_rows.size()));
		if (m_bSearch) s = m_bTruncated ? Loc::F("archive.first_results", L"First {1} {1|result|results}", rows) : Loc::F("archive.result_count", L"{1} {1|result|results}", rows);
		else s = Loc::F("archive.item_count", L"{1} {1|item|items}", rows);
		if (nSelected)
		{
			uint64_t total = 0;
			if (nSelected <= ASYNC_ROWS) for (const Row& r : SelectedRows()) total += r.folder ? m_index->Folders()[r.id].totalSize : m_index->At(r.id).size;
			s += _T("   ") + Loc::F("archive.selected_count", L"{1} selected", Loc::Arg(nSelected, Archive::FormatCount(nSelected)));
			if (total) s += _T(", ") + Text(Archive::FormatSize(total));
		}
	}
	CString strRight = Loc::T("common.read_only", L"Read-only");
	if (m_index && m_state == State::Ready) strRight = Archive::KindName(m_index->props.kind) + CString(_T("   ")) + StatusSummary() + (m_index->props.solid ? CString(_T("   ")) + Loc::T("archive.solid", L"Solid") : CString()) + _T("   ") + strRight;
	if (m_status.m_items.empty() || m_status.m_items[0].text != s)
	{
		std::vector<CArchiveBar::Item> items;
		items.push_back({ 0, CArchiveBar::Text, nullptr, s, _T("") });
		m_status.Set(std::move(items));
	}
	m_status.SetRight(strRight);
}
