/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

namespace VirtualFile { struct File; }

class CBaseDoc : public CDocument
{
protected: // create from serialization only
	CBaseDoc();
	DECLARE_DYNCREATE(CBaseDoc)

	// Overrides
public:
	virtual BOOL OnOpenDocument(LPCTSTR lpszPathName);
	virtual BOOL OnNewDocument();
	virtual void OnCloseDocument();
	BOOL IsPreviewMode() const;
	void SetPreviewMode(BOOL bFlag);
	void PreprocessSaveFile(LPCTSTR lpszPathName);

	// an entry of an archive (VirtualFile.h): read-only, in memory, no file on the disk. The document keeps its content
	bool IsVirtual() const { return m_virtual != nullptr; }
	const std::shared_ptr<const VirtualFile::File>& GetVirtualFile() const { return m_virtual; }
	virtual void SetPathName(LPCTSTR lpszPathName, BOOL bAddToMRU = TRUE);
	virtual BOOL DoSave(LPCTSTR lpszPathName, BOOL bReplace = TRUE);
	virtual BOOL DoFileSave();
	virtual BOOL OnSaveDocument(LPCTSTR lpszPathName);
	virtual void SetModifiedFlag(BOOL bModified = TRUE);
	virtual void OnDocumentEvent(DocumentEvent deEvent);

	// Implementation
public:
	virtual ~CBaseDoc();
#ifdef _DEBUG
	virtual void AssertValid() const;
	virtual void Dump(CDumpContext& dc) const;
#endif
	DECLARE_MESSAGE_MAP()
protected:
	BOOL m_bIsPreviewMode = FALSE; // for control preview file mode
	std::shared_ptr<const VirtualFile::File> m_virtual;
};
