/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// The template designer: the parts of a template in a tree, the properties of the selected part as a form, and what the
// template looks like, as a form that can be filled in and as the prompt it makes.

#include "../../DialogBase.h"
#include "../Core/PromptTemplate.h"
#include "DynamicFormPanel.h"

class CTemplateDesigner : public CDlgBase
{
public:
	CTemplateDesigner(const Prompt::Template& t, bool bNew, CWnd* pParent);
	Prompt::Template m_template;                      // after IDOK: what was saved
protected:
	// a part of the template: {} the template itself, {s} a section, {s, f, ...} a field and the groups around it
	using Path = std::vector<int>;
	struct State { Prompt::Template t; Path path; };
	bool m_bNew, m_bUpdating = false;
	CTreeCtrl m_tree;
	CDynamicForm m_form, m_preview;
	CEdit m_output;
	CStatic m_problems;
	std::vector<Path> m_nodes;                        // of the tree items (their data is the index)
	Path m_path;
	std::string m_saved;                              // the template as text, to see whether it changed
	std::vector<State> m_undo;
	std::string m_typing;                             // changes of one field by typing are one step
	std::map<std::string, CString> m_errors;          // values typed that cannot be taken yet
	Prompt::Document m_sample;                        // what was typed into the preview
	std::map<std::string, bool> m_groups;             // closed and opened groups of the preview

	virtual BOOL OnInitDialog();
	virtual void DoDataExchange(CDataExchange* pDX);
	virtual void ApplyTheme();
	virtual void OnOK() {}                            // Enter in a field must not close the dialog
	virtual void OnCancel();

	Prompt::Section* SectionAt(const Path& path);
	std::vector<Prompt::Field>* ListAt(const Path& path);   // the fields the field is one of
	Prompt::Field* FieldAt(const Path& path);
	std::set<std::string> Names() const;
	std::string NewFieldId(const std::string& wish) const;
	void Remember(const std::string& typing = std::string());
	void FillTree();
	void UpdateLabels();
	void ShowProperties();
	void UpdatePreview();
	void UpdateButtons();
	void Structure(const Path& select);               // after parts were added, moved or removed
	void OnProperty(const std::string& id, const Prompt::Json& value, bool typing);
	bool TemplateProperty(const std::string& id, const Prompt::Json& value);
	bool SectionProperty(Prompt::Section& s, const std::string& id, const Prompt::Json& value);
	bool FieldProperty(Prompt::Field& f, const std::string& id, const Prompt::Json& value);
	void RenameName(const std::string& from, const std::string& to);   // in texts and conditions
	void AddField(Prompt::FieldType type);
	void Move(int nBy);
	afx_msg void OnTreeChanged(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnAddSection();
	afx_msg void OnAddField();
	afx_msg void OnDuplicate();
	afx_msg void OnDeletePart();
	afx_msg void OnUp() { Move(-1); }
	afx_msg void OnDown() { Move(1); }
	afx_msg void OnUndoPart();
	afx_msg void OnPreviewKind();
	afx_msg void OnSaveTemplate();
	afx_msg void OnExport();
	afx_msg LRESULT OnTestQuery(WPARAM wParam, LPARAM lParam);
	DECLARE_MESSAGE_MAP()
};
