/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// A .vprompt document in a tab (see doc/dev/prompt_studio.md): the prompt, its undo history and its file. The prompt itself
// is an immutable snapshot (Prompt::DocumentPtr): a change makes a new one, so undo is the previous snapshot, and the
// background composer reads its own without a lock.

#include "../../BaseDoc.h"
#include "../Storage/PromptSerializer.h"
#include "../Storage/TemplateRepository.h"
#include "../Core/ContextBuilder.h"
#include <functional>

class CPromptStudioView;

class CPromptStudioDoc : public CBaseDoc
{
protected: // create from serialization only
	CPromptStudioDoc();
	DECLARE_DYNCREATE(CPromptStudioDoc)

public:
	virtual BOOL OnNewDocument();
	virtual BOOL OnOpenDocument(LPCTSTR lpszPathName);
	virtual BOOL OnSaveDocument(LPCTSTR lpszPathName);
	virtual BOOL DoSave(LPCTSTR lpszPathName, BOOL bReplace = TRUE);
	virtual BOOL DoFileSave();
	virtual BOOL IsModified();
	CPromptStudioView* GetPromptView() const;

	const Prompt::Document& Get() const { return *m_history[m_nCurrent].doc; }
	Prompt::DocumentPtr Snapshot() const { return m_history[m_nCurrent].doc; }
	bool IsOpenedFromFile() const { return m_bFromFile; }   // made by somebody else, maybe

	// typing: changes with the same key that follow each other at once are one step of undo
	void Change(const std::function<void(Prompt::Document&)>& edit, LPCTSTR szAction, const std::string& typing = std::string());
	bool CanUndo() const { return m_nCurrent > 0; }
	bool CanRedo() const { return m_nCurrent + 1 < m_history.size(); }
	void Undo();
	void Redo();
	size_t HistorySize() const { return m_history.size(); }

	bool Reload();                          // from the disk; false: it cannot be read (the prompt stays)
	bool IsChangedOnDisk() const;
	void UpdateFileStamp();
	std::wstring Folder() const;            // of the file; empty for a new prompt
	CString SuggestedName() const;          // a file name made of the title, without extension
	void SetSaveDocumentPath(const CString& strPath) { m_strSaveDocumentPath = strPath; }
	BOOL SaveAsDialog(bool bCopy);

	virtual ~CPromptStudioDoc();
	afx_msg void OnFileSave();
	afx_msg void OnFileSaveAs() { SaveAsDialog(false); }
	afx_msg void OnFileSaveCopyAs() { SaveAsDialog(true); }
	afx_msg void OnUpdateFileSave(CCmdUI* pCmdUI) { pCmdUI->Enable(IsModified() || GetPathName().IsEmpty()); }
	afx_msg void OnUpdateAlways(CCmdUI* pCmdUI) { pCmdUI->Enable(TRUE); }
	DECLARE_MESSAGE_MAP()
private:
	struct Step { Prompt::DocumentPtr doc; unsigned revision = 0; CString action; size_t bytes = 0; };
	std::vector<Step> m_history;
	size_t m_nCurrent = 0;
	unsigned m_nSavedRevision = 0, m_nNextRevision = 1;
	std::string m_typing;
	ULONGLONG m_nLastTyping = 0;
	bool m_bFromFile = false;
	ULONGLONG m_nFileSize = 0;
	FILETIME m_ftFile = {};
	CString m_strSaveDocumentPath;
	void ResetHistory(Prompt::Document&& d);
	void TrimHistory();
	void UpdateTitleMarker();
	bool Read(LPCTSTR lpszPathName, CString& strError);
	BOOL Write(const CString& strPath, bool bCopy, CString& strError);
};

namespace PromptStudio
{
	Prompt::TemplateRepository& Library();
	bool IsPromptFile(LPCTSTR lpszPathName);                           // .vprompt
	CDocument* Open(LPCTSTR lpszPathName);                             // in a tab; a damaged file can be opened as text instead
	CPromptStudioDoc* NewPrompt(Prompt::Document&& d);                 // a new tab
	CPromptStudioDoc* NewFromTemplate(const std::string& id);
	Prompt::Document WithDefaults(Prompt::Document&& d);               // limits and format of the settings
	void NewBlank();
	void ShowOpenDialog();                                             // one or more .vprompt files
	Prompt::Template BlankTemplate();                                  // to start the designer with
	void ShowLibrary();                                                // the template browser
	bool DesignTemplate(Prompt::Template& t, bool bNew, CWnd* pParent = nullptr);    // the designer; true: it was saved
	void AddSelection();                                               // of the active editor, to a prompt
	bool CanAddSelection();
	void OnSettingsChanged();

	// text of documents that are not text files: PDF, Word, Excel, PowerPoint. Called on worker threads
	bool CanExtract(const std::wstring& path);
	bool ExtractText(const std::wstring& path, std::string& text, std::string& error);
	LPCTSTR FileFilter();
}
