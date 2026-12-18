/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// Read-only archive document (.zip .rar .7z, see doc/dev/archive_viewer.md): a file on the disk, or an archive inside
// another one (then its path is that of an archive entry, VirtualFile.h). It is never written, locked or modified.

#include "BaseDoc.h"
#include "VirtualFile.h"
#include <functional>

class CArchiveView;

class CArchiveDoc : public CBaseDoc
{
protected: // create from serialization only
	CArchiveDoc();
	DECLARE_DYNCREATE(CArchiveDoc)

public:
	virtual BOOL OnOpenDocument(LPCTSTR lpszPathName);
	virtual BOOL OnSaveDocument(LPCTSTR) { return FALSE; }   // never writes
	virtual BOOL DoSave(LPCTSTR, BOOL = TRUE) { return FALSE; }
	virtual BOOL DoFileSave() { return FALSE; }
	virtual BOOL IsModified() { return FALSE; }
	virtual BOOL SaveModified() { return TRUE; }               // nothing to save: never asks
	virtual void SetModifiedFlag(BOOL = TRUE) { CBaseDoc::SetModifiedFlag(FALSE); }
	virtual void OnCloseDocument();

	CArchiveView* GetArchiveView() const;
	std::wstring ArchivePath() const { return std::wstring(GetPathName()); }
	std::wstring DisplayPath() const { return VirtualFile::DisplayPath(GetPathName()); }   // "D:\a.zip", "D:\a.zip!/b.zip"
	uint32_t Depth() const { return m_virtual ? m_virtual->depth : 0; }                     // 0: a file on the disk
	const VirtualFile::BudgetPtr& Budget();

	virtual ~CArchiveDoc();
	DECLARE_MESSAGE_MAP()
private:
	VirtualFile::BudgetPtr m_budget;   // everything decompressed from archives inside this one
};

namespace ArchiveViewer
{
	// the settings (never above the hard limits of the engine)
	bool ShouldOpen(const CString& strPath);        // .zip .rar .7z, and the setting is on
	Archive::Limits CurrentLimits();
	void ApplyCacheLimits();
	void OnSettingsChanged();                       // every archive tab takes the new settings and theme

	// decompression, sorting and searching run on threads of their own; tasks watch their cancel flag
	void Submit(std::function<void()> task);
	int RunningTasks();
	void Shutdown();                                // VinaText ends: waits for the tasks, deletes the temporary files
	uint32_t NextGeneration();                      // of a loaded archive: part of the paths of its entries

	// opens a decompressed entry in the viewer of its type; nullptr: not opened (the user was told why)
	CDocument* OpenEntry(const VirtualFile::FilePtr& file);

	// archives and their entries are read-only: true for every command that would change, save, rename, move, delete or
	// run something. Asked by the main window and by the views before any handler sees the command
	bool IsReadOnlyDocument(CDocument* pDoc);
	bool IsBlockedCommand(CDocument* pDoc, UINT nID);
	bool FilterCommand(CDocument* pDoc, UINT nID, int nCode, void* pExtra);   // true: handled (refused)

	CString EntryInformation(const VirtualFile::File& file);
	void ShowInformation(CWnd* pParent, LPCTSTR szTitle, const CString& strText);
}
