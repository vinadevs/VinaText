/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// The tab of a prompt: toolbar, sections and context (left), the form of what is selected (middle), the finished prompt
// (right). Every change goes to the document (undo); the document tells the view, which shows it and composes the prompt
// on another thread. Nothing here talks to a network or runs anything.

#include "../../resource.h"
#include "../../ViewBase.h"
#include "PromptStudioDoc.h"
#include "PromptSectionPanel.h"
#include "DynamicFormPanel.h"
#include "PromptPreviewPanel.h"
#include "../Core/PromptComposer.h"

class CPromptStudioView;

namespace PromptStudio
{
	// everything the composer thread made of one snapshot
	struct Result
	{
		uint32_t generation = 0;
		Prompt::Format format = Prompt::Format::Markdown;
		Prompt::Composed composed;
		std::string output;
		std::vector<Prompt::Issue> issues;
		Prompt::TextCounts counts;
		double ms = 0;
	};

	// shared by a view and its tasks; a task may outlive the view
	struct Sink
	{
		HWND hWnd = nullptr;
		std::mutex mutex;
		bool closed = false;
		std::shared_ptr<Result> result;
	};
}

class CPromptStudioView : public CViewBase
{
protected:
	CPromptStudioView();
	DECLARE_DYNCREATE(CPromptStudioView)

public:
	CPromptStudioDoc* GetPromptDocument() const { return dynamic_cast<CPromptStudioDoc*>(m_pDocument); }
	void OnDocumentChanged(bool typing);
	void OnDocumentSaved() { RequestCompose(true); }
	void OnSettingsChanged();
	void SelectLastContext();
	void AddFiles(const std::vector<CString>& paths);
	CString StatusSummary() const;        // "12 sections, 3 context items"
	virtual void OnInitialUpdate();       // also "Reload"
	virtual BOOL PreTranslateMessage(MSG* pMsg);
	virtual int WatchFileSystemState();

protected:
	virtual ~CPromptStudioView();
	virtual void OnDraw(CDC*) {}

	enum ChildId { ID_TOOLBAR = 100, ID_SECTIONS, ID_FORM, ID_PREVIEW };
	enum TimerId { TIMER_COMPOSE = 1, TIMER_FILES };
	CPromptBar m_toolbar;
	CPromptSectionPanel m_sections;
	CDynamicForm m_form;
	CPromptPreviewPanel m_preview;
	float m_dpi = 1.0f;
	int m_nLeft = 0, m_nRight = 0, m_nDrag = 0;   // widths; 1 left edge, 2 right edge
	CRect m_rcLeftEdge, m_rcRightEdge;
	bool m_bInitialized = false, m_bWatching = false;
	unsigned m_nThemeGeneration = 0;
	void RecalcLayout();
	void ApplyTheme();

	// ---- what is selected
	CPromptSectionPanel::Kind m_kind = CPromptSectionPanel::Kind::Details;
	std::string m_id;
	std::map<std::string, bool> m_groups;  // groups the user opened or closed
	bool m_bShowRequired = false;          // after the first export: empty required fields are marked
	void Select(CPromptSectionPanel::Kind kind, const std::string& id);
	void UpdateSections();
	void UpdateForm();
	void UpdateErrors();
	void OnFormChange(const std::string& field, const Prompt::Json& value, bool typing);
	void GoToIssue(const Prompt::Issue& issue);

	// ---- composing
	enum class Action { None, Copy, Export, Editor };
	std::shared_ptr<PromptStudio::Sink> m_sink;
	std::shared_ptr<Prompt::ContextBuilder> m_builder;   // keeps the files it read
	std::shared_ptr<std::atomic<bool>> m_cancel;
	std::shared_ptr<PromptStudio::Result> m_result;      // the last one shown
	uint32_t m_wanted = 0;
	bool m_bRunning = false, m_bAgain = false;
	Action m_action = Action::None;                      // waits for the result
	uint64_t m_filesStamp = 0;
	void RequestCompose(bool bNow);
	void StartCompose();
	void Request(Action action);
	void Perform(Action action);
	uint64_t FilesStamp() const;

	// ---- commands
	void Execute(UINT nID);
	bool IsCommandEnabled(UINT nID) const;
	bool IsCommandChecked(UINT nID) const;
	void ShowMenu();
	void AddContextFiles();
	void InsertVariable();
	void SaveAsTemplate();
	void MoveTo(CPromptSectionPanel::Kind kind, size_t from, size_t to);
	int IndexOfSelection() const;
	HWND FocusedEdit() const;
	virtual bool TextBoxesAreDocument() const override { return true; }   // undo is the undo of the prompt
	bool ForwardToEdit(UINT message);

	afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct);
	afx_msg void OnDestroy();
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC*) { return TRUE; }
	afx_msg void OnSetFocus(CWnd* pOldWnd);
	afx_msg void OnTimer(UINT_PTR nIDEvent);
	afx_msg void OnLButtonDown(UINT nFlags, CPoint pt);
	afx_msg void OnLButtonUp(UINT nFlags, CPoint pt);
	afx_msg void OnMouseMove(UINT nFlags, CPoint pt);
	afx_msg BOOL OnSetCursor(CWnd* pWnd, UINT nHitTest, UINT message);
	afx_msg void OnDropFiles(HDROP hDropInfo);
	afx_msg LRESULT OnResult(WPARAM, LPARAM);
	afx_msg LRESULT OnTestQuery(WPARAM wParam, LPARAM lParam);
	afx_msg void OnCommandRange(UINT nID) { if (IsCommandEnabled(nID)) Execute(nID); }
	afx_msg void OnUpdateCommandRange(CCmdUI* pCmdUI);
	afx_msg void OnEditUndo();
	afx_msg void OnEditRedo();
	afx_msg void OnUpdateEditUndo(CCmdUI* pCmdUI);
	afx_msg void OnUpdateEditRedo(CCmdUI* pCmdUI);
	afx_msg void OnEditCut() { ForwardToEdit(WM_CUT); }
	afx_msg void OnEditCopy() { ForwardToEdit(WM_COPY); }
	afx_msg void OnEditPaste() { ForwardToEdit(WM_PASTE); }
	afx_msg void OnEditSelectAll();
	afx_msg void OnUpdateNeedsEdit(CCmdUI* pCmdUI) { pCmdUI->Enable(FocusedEdit() != nullptr); }
	afx_msg void OnDisableUpdate(CCmdUI* pCmdUI) { pCmdUI->Enable(FALSE); }
	afx_msg void OnUpdateIndicatorKind(CCmdUI* pCmdUI) { pCmdUI->SetText(Loc::T("prompt.prompt", L"Prompt")); pCmdUI->Enable(TRUE); }
	afx_msg void OnUpdateIndicatorCount(CCmdUI* pCmdUI) { pCmdUI->SetText(StatusSummary()); pCmdUI->Enable(TRUE); }
	afx_msg void OnUpdateIndicatorEmpty(CCmdUI* pCmdUI) { pCmdUI->SetText(_T("")); pCmdUI->Enable(TRUE); }
	afx_msg LRESULT OnLanguageChanged(WPARAM wParam, LPARAM lParam);
	DECLARE_MESSAGE_MAP()
};
