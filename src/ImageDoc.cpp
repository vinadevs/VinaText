/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "VirtualFile.h"
#include "DialogBase.h"
#include "Messages.h"
#include "Log.h"
#ifndef SHARED_HANDLERS
#include "VinaTextApp.h"
#endif
#include "afxdatarecovery.h"
#include "MainFrm.h"
#include "ImageDoc.h"
#include "ImageView.h"
#include "AppUtil.h"
#include "AppSettings.h"
#include "TemporarySettings.h"
#include "FileIO.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

namespace
{
	// MFC autosave writes "<autosave folder>\<32 hex digits>.<document file name>" (same rule as the text documents)
	bool IsMfcAutosaveTarget(CDocument* pDoc, const CString& strPath)
	{
		CDataRecoveryHandler* pHandler = AfxGetApp()->GetDataRecoveryHandler();
		if (!pHandler) return false;
		CString strFolder = pHandler->GetAutosavePath();
		strFolder.TrimRight(_T("\\/"));
		const int nSlash = strPath.ReverseFind(_T('\\'));
		if (strFolder.IsEmpty() || nSlash <= 0 || strPath.Left(nSlash).CompareNoCase(strFolder) != 0) return false;
		const CString strName = strPath.Mid(nSlash + 1);
		if (strName.GetLength() < 34 || strName[32] != _T('.')) return false;
		for (int i = 0; i < 32; ++i) if (!_istxdigit(strName[i])) return false;
		return true;
	}

	bool SupportsAlpha(const GUID& container)
	{
		return container == GUID_ContainerFormatPng || container == GUID_ContainerFormatTiff || container == GUID_ContainerFormatGif
			|| container == GUID_ContainerFormatWmp || container == GUID_ContainerFormatWebp || container == GUID_ContainerFormatDds;
	}

	bool IsLossy(const GUID& container)
	{
		return container == GUID_ContainerFormatJpeg || container == GUID_ContainerFormatWmp || container == GUID_ContainerFormatHeif || container == GUID_ContainerFormatWebp;
	}

	bool HasTransparency(const Img::Pixels& p)
	{
		for (UINT y = 0; y < p.height; ++y)
		{
			const BYTE* s = p.data.get() + static_cast<size_t>(y) * p.stride;
			for (UINT x = 0; x < p.width; ++x) if (s[x * 4 + 3] != 255) return true;
		}
		return false;
	}

	Img::PixelsPtr FlattenOnWhite(const Img::Pixels& p)
	{
		std::shared_ptr<Img::Pixels> d = Img::Pixels::Create(p.width, p.height);
		if (!d) return nullptr;
		for (UINT y = 0; y < p.height; ++y)
		{
			const BYTE* s = p.data.get() + static_cast<size_t>(y) * p.stride;
			BYTE* o = d->data.get() + static_cast<size_t>(y) * d->stride;
			for (UINT x = 0; x < p.width; ++x, s += 4, o += 4) { for (int c = 0; c < 3; ++c) o[c] = static_cast<BYTE>(s[c] + 255 - s[3]); o[3] = 255; }
		}
		return d;
	}

	// quality and metadata for the lossy formats
	class CImageSaveOptionsDlg : public CDlgBase
	{
	public:
		CImageSaveOptionsDlg(const CString& strFormat, int nQuality, BOOL bKeepMetadata) : CDlgBase(IDD_IMAGE_SAVE_OPTIONS), m_strFormat(strFormat), m_nQuality(nQuality), m_bKeepMetadata(bKeepMetadata) {}
		int m_nQuality;
		BOOL m_bKeepMetadata;
	protected:
		virtual BOOL OnInitDialog()
		{
			CDlgBase::OnInitDialog();
			CString s;
			s = Loc::F("image.quality_1_smallest_file_100_best_quality", L"{1} quality (1 = smallest file, 100 = best quality):", (LPCTSTR)m_strFormat);
			SetDlgItemText(IDC_IMAGE_SAVE_NOTE, s);
			CSliderCtrl* pSlider = static_cast<CSliderCtrl*>(GetDlgItem(IDC_IMAGE_QUALITY_SLIDER));
			pSlider->SetRange(1, 100);
			pSlider->SetTicFreq(10);
			pSlider->SetPos(m_nQuality);
			CheckDlgButton(IDC_IMAGE_KEEP_METADATA, m_bKeepMetadata ? BST_CHECKED : BST_UNCHECKED);
			UpdateValue();
			return TRUE;
		}
		void UpdateValue()
		{
			CString s;
			s.Format(_T("%d"), static_cast<CSliderCtrl*>(GetDlgItem(IDC_IMAGE_QUALITY_SLIDER))->GetPos());
			SetDlgItemText(IDC_IMAGE_QUALITY_VALUE, s);
		}
		afx_msg void OnHScroll(UINT, UINT, CScrollBar*) { UpdateValue(); }
		virtual void OnOK()
		{
			m_nQuality = static_cast<CSliderCtrl*>(GetDlgItem(IDC_IMAGE_QUALITY_SLIDER))->GetPos();
			m_bKeepMetadata = IsDlgButtonChecked(IDC_IMAGE_KEEP_METADATA) == BST_CHECKED;
			CDlgBase::OnOK();
		}
		CString m_strFormat;
		DECLARE_MESSAGE_MAP()
	};
	BEGIN_MESSAGE_MAP(CImageSaveOptionsDlg, CDialog)
		ON_WM_HSCROLL()
	END_MESSAGE_MAP()
}

IMPLEMENT_DYNCREATE(CImageDoc, CBaseDoc)

BEGIN_MESSAGE_MAP(CImageDoc, CBaseDoc)
	ON_COMMAND(ID_FILE_SAVE, OnFileSave)
	ON_COMMAND(ID_FILE_SAVE_AS, OnFileSaveAs)
	ON_COMMAND(ID_FILE_SAVE_A_COPY_AS, OnFileSaveCopyAs)
	ON_UPDATE_COMMAND_UI(ID_FILE_SAVE, OnUpdateFileSave)
	ON_UPDATE_COMMAND_UI(ID_FILE_SAVE_AS, OnUpdateFileSaveAs)
	ON_UPDATE_COMMAND_UI(ID_FILE_SAVE_A_COPY_AS, OnUpdateFileSaveAs)
END_MESSAGE_MAP()

CImageDoc::CImageDoc() {}

CImageDoc::~CImageDoc() {}

// --------------------------------------------------------------------------------------------- opening

bool CImageDoc::Probe(const CString& strPath, CString& strError)
{
	Img::ImageInfo info;
	std::wstring error;
	if (!Img::Probe(static_cast<LPCWSTR>(strPath), info, error))
	{
		strError = error.c_str();
		return false;
	}
	m_info = info;
	return true;
}

BOOL CImageDoc::OnOpenDocument(LPCTSTR lpszPathName)
{
	// the header is checked before the tab exists: a file that is not a readable image leaves no empty tab.
	// (CDocument::OnOpenDocument is not used: it would open the file denying writes and serialize nothing)
	TemporarySettings.m_bIsReloadByPreviewMode = FALSE;
	CString strError;
	{
		CWaitCursor wait;
		if (!Probe(lpszPathName, strError))
		{
			Msg::Show("Image.Open.Failed", { { L"file", lpszPathName }, { L"reason", strError } });
			return FALSE;
		}
	}
	m_history.clear();
	m_nCurrent = 0;
	m_strPathName = lpszPathName;   // the view decodes from here (SetPathName follows in the template)
	UpdateFileStamp();
	SetModifiedFlag(FALSE);
	return TRUE;
}

void CImageDoc::SetDecoded(const Img::DecodeResult& result)
{
	m_info = result.info;
	ResetHistory(result.pixels);
}

void CImageDoc::ResetHistory(Img::PixelsPtr pixels)
{
	m_history.clear();
	Snapshot s;
	s.pixels = pixels;
	s.revision = m_nNextRevision++;
	m_history.push_back(s);
	m_nCurrent = 0;
	m_nSavedRevision = s.revision;
	UpdateTitleMarker();
}

void CImageDoc::UpdateFileStamp()
{
	if (const VirtualFile::FilePtr entry = VirtualFile::Find(GetPathName()))   // an archive entry: nothing on the disk to ask
	{
		m_ftFile = entry->modified;
		m_nFileSize = entry->size;
		return;
	}
	WIN32_FILE_ATTRIBUTE_DATA a;
	if (::GetFileAttributesExW(Img::LongPath(static_cast<LPCWSTR>(GetPathName())).c_str(), GetFileExInfoStandard, &a))
	{
		m_ftFile = a.ftLastWriteTime;
		m_nFileSize = (static_cast<ULONGLONG>(a.nFileSizeHigh) << 32) | a.nFileSizeLow;
	}
}

bool CImageDoc::IsChangedOnDisk() const
{
	WIN32_FILE_ATTRIBUTE_DATA a;
	if (!::GetFileAttributesExW(Img::LongPath(static_cast<LPCWSTR>(m_strPathName)).c_str(), GetFileExInfoStandard, &a)) return false;
	const ULONGLONG size = (static_cast<ULONGLONG>(a.nFileSizeHigh) << 32) | a.nFileSizeLow;
	return ::CompareFileTime(&a.ftLastWriteTime, &m_ftFile) != 0 || size != m_nFileSize;
}

bool CImageDoc::Navigate(const CString& strPath)
{
	if (IsModified() && !SaveModified()) return false;
	if (!PathFileExists(strPath)) return false;
	// no message box here: a file that can not be decoded shows its error in the viewer (slideshows go on)
	CString strError;
	if (!Probe(strPath, strError)) m_info = Img::ImageInfo();
	m_history.clear();
	m_nCurrent = 0;
	SetPathName(strPath, FALSE);
	UpdateFileStamp();
	SetModifiedFlag(FALSE);
	UpdateTitleMarker();
	return true;
}

CImageView* CImageDoc::GetImageView() const
{
	POSITION pos = GetFirstViewPosition();
	return pos ? dynamic_cast<CImageView*>(GetNextView(pos)) : nullptr;
}

void CImageDoc::ReloadPreviewDocument(const CString& strFilePath)
{
	if (!PathFileExists(strFilePath)) return;
	if (IsModified() && !SaveModified()) return;
	CString strError;
	if (!Probe(strFilePath, strError))
	{
		Msg::Show("Image.Open.Failed", { { L"file", strFilePath }, { L"reason", strError } });
		return;
	}
	m_history.clear();
	m_nCurrent = 0;
	SetPathName(strFilePath);
	UpdateFileStamp();
	TemporarySettings.m_bIsReloadByPreviewMode = TRUE;
	if (CImageView* pView = GetImageView()) pView->UpdatePreviewFileContent();
	TemporarySettings.m_bIsReloadByPreviewMode = FALSE;
}

void CImageDoc::SetSaveDocumentPath(const CString& strSaveDocumentPath)
{
	m_strSaveDocumentPath = strSaveDocumentPath;
}

// ----------------------------------------------------------------------------------------------- history

BOOL CImageDoc::IsModified()
{
	return !m_history.empty() && m_history[m_nCurrent].revision != m_nSavedRevision;
}

BOOL CImageDoc::SaveModified()
{
	CImageView* pView = GetImageView();
	if (pView && pView->HasPendingEdit())
	{
		const int answer = Msg::Show("Image.Edit.PendingApply", { { L"file", PathFindFileName(GetPathName()) } });
		if (answer == IDCANCEL) return FALSE;
		if (answer == IDYES) pView->ApplyPendingEdit();
		else pView->CancelPendingEdit();
	}
	return CBaseDoc::SaveModified();
}

void CImageDoc::UpdateTitleMarker()
{
	const BOOL bModified = IsModified();
	CString strTitle = GetTitle();
	const bool bMarked = strTitle.Right(1) == _T("*");
	if (bModified && !bMarked) AppUtils::UpdateModifiedDocumentTitle(this, TRUE);
	else if (!bModified && bMarked) AppUtils::UpdateModifiedDocumentTitle(this, FALSE);
	SetModifiedFlag(bModified);
}

void CImageDoc::Commit(Img::PixelsPtr pixels, LPCTSTR szAction)
{
	if (!pixels) return;
	m_history.resize(m_nCurrent + 1);   // the redo branch is dropped
	Snapshot s;
	s.pixels = pixels;
	s.revision = m_nNextRevision++;
	s.action = szAction;
	m_history.push_back(s);
	m_nCurrent = m_history.size() - 1;
	TrimHistory();
	if (IsPreviewMode()) SetPreviewMode(FALSE);
	UpdateTitleMarker();
}

void CImageDoc::Undo()
{
	if (!CanUndo()) return;
	--m_nCurrent;
	UpdateTitleMarker();
}

void CImageDoc::Redo()
{
	if (!CanRedo()) return;
	++m_nCurrent;
	UpdateTitleMarker();
}

size_t CImageDoc::HistoryBytes() const
{
	size_t n = 0;
	for (size_t i = 0; i < m_history.size(); ++i)
	{
		if (i == m_nCurrent || !m_history[i].pixels) continue;
		bool bShared = false;   // the same buffer can appear twice (counted once)
		for (size_t k = 0; k < i && !bShared; ++k) bShared = m_history[k].pixels == m_history[i].pixels;
		if (!bShared && m_history[i].pixels != m_history[m_nCurrent].pixels) n += m_history[i].pixels->Bytes();
	}
	return n;
}

void CImageDoc::TrimHistory()
{
	const size_t limit = static_cast<size_t>((std::max)(64, AppSettingMgr.m_nImageUndoMemoryMB)) * 1024 * 1024;
	// the oldest snapshots go first; the current one always stays
	while (m_history.size() > 1 && m_nCurrent > 0 && HistoryBytes() > limit)
	{
		m_history.erase(m_history.begin());
		--m_nCurrent;
	}
}

// ------------------------------------------------------------------------------------------------ saving

BOOL CImageDoc::OnSaveDocument(LPCTSTR lpszPathName)
{
	const CString strPath(lpszPathName);
	CString strError;
	if (IsMfcAutosaveTarget(this, strPath))
	{
		// autosave copy: the document keeps its path and its save point
		const float q = AppSettingMgr.m_nImageJpegQuality / 100.0f;
		const BOOL bOk = SaveImage(strPath, SAVE_COPY, q, false, strError);
		if (!bOk) Log::Writef(Log::Level::Error, Log::Component::FileIO, _T("%s - %s"), (LPCTSTR)strPath, (LPCTSTR)strError);
		return bOk;
	}
	// MFC's "save changes?" prompt and Save All arrive here
	m_bSaveCancelled = false;
	if (!Img::EncoderForPath(static_cast<LPCWSTR>(strPath)))
	{
		return DoSaveAsDialog(SAVE_AS);   // no encoder for this format (WebP, AVIF, RAW...)
	}
	const BOOL bOk = SaveImage(strPath, SAVE_OVERWRITE, AppSettingMgr.m_nImageJpegQuality / 100.0f, AppSettingMgr.m_bImagePreserveMetadata != FALSE, strError);
	if (!bOk && !m_bSaveCancelled && !strError.IsEmpty())
		Msg::Show("Image.Save.Failed", { { L"file", strPath }, { L"reason", strError } });
	return bOk;
}

BOOL CImageDoc::SaveImage(const CString& strPath, SaveMode mode, float quality, bool bKeepMetadata, CString& strError)
{
	// 1. image data
	Img::PixelsPtr pixels = Pixels();
	if (!pixels) { strError = Loc::T("image.the_image_is_not_loaded", L"The image is not loaded."); return FALSE; }
	if (m_info.reduced) { strError = Loc::T("image.only_a_reduced_preview_of_this_image_is_in", L"Only a reduced preview of this image is in memory (decoding memory limit): saving it would lose resolution."); return FALSE; }
	// 2. destination format
	const Img::Codec* pCodec = Img::EncoderForPath(static_cast<LPCWSTR>(strPath));
	if (!pCodec) { strError = Loc::T("image.no_encoder_is_installed_for_this_file_type", L"No encoder is installed for this file type."); return FALSE; }
	const bool bAutosave = IsMfcAutosaveTarget(this, strPath);
	const bool bSameFile = FileIO::IsSameFile(strPath, GetPathName());
	if (!bAutosave)
	{
		// 3. external modification of the file being replaced
		if (mode == SAVE_OVERWRITE && bSameFile && IsChangedOnDisk())
		{
			if (IDYES != Msg::Show("File.Save.OverwriteChanged", { { L"file", strPath } })) { m_bSaveCancelled = true; return FALSE; }
		}
		// properties the target format can not keep
		if (bSameFile && m_info.frameCount > 1 && !m_info.animated)
		{
			if (IDYES != Msg::Show("Image.Save.DropPages", { { L"file", strPath }, { L"count", static_cast<unsigned>(m_info.frameCount) }, { L"page", static_cast<unsigned>(m_info.frame + 1) } })) { m_bSaveCancelled = true; return FALSE; }
		}
		if (m_info.animated)
		{
			if (IDYES != Msg::Show("Image.Save.DropAnimation", { { L"file", PathFindFileName(strPath) }, { L"count", static_cast<unsigned>(m_info.frameCount) } })) { m_bSaveCancelled = true; return FALSE; }
		}
	}
	if (!SupportsAlpha(pCodec->container) && HasTransparency(*pixels))
	{
		if (!bAutosave)
		{
			if (IDYES != Msg::Show("Image.Save.NoTransparency", { { L"format", pCodec->name } })) { m_bSaveCancelled = true; return FALSE; }
		}
		pixels = FlattenOnWhite(*pixels);
		if (!pixels) { strError = Loc::T("image.not_enough_memory", L"Not enough memory."); return FALSE; }
	}

	CWaitCursor wait;
	auto startMeasureTime = OSUtils::StartBenchmark();
	// 4-5. encode in memory and verify (decoded again)
	Img::EncodeOptions options;
	options.quality = quality;
	options.bKeepMetadata = bKeepMetadata;
	options.strMetadataSource = static_cast<LPCWSTR>(GetPathName());
	std::vector<BYTE> bytes;
	std::wstring error;
	if (!Img::Encode(*pixels, pCodec->container, options, bytes, error)) { strError = error.c_str(); return FALSE; }
	// backup of the previous version
	if (!bAutosave && mode != SAVE_COPY && AppSettingMgr.m_bImageBackupBeforeOverwrite && PathFileExists(strPath))
	{
		const CString strBackup = strPath + _T(".bak");
		if (!::CopyFileW(Img::LongPath(static_cast<LPCWSTR>(strPath)).c_str(), Img::LongPath(static_cast<LPCWSTR>(strBackup)).c_str(), FALSE))
		{
			strError = Loc::F("image.the_backup_copy_could_not_be_written", L"The backup copy could not be written: {1}", FileIO::ErrorText(::GetLastError()));
			return FALSE;
		}
	}
	// 6. temporary file + replace (the original stays intact when anything fails)
	const FileIO::WriteResult result = FileIO::WriteFileSafely(strPath, { { reinterpret_cast<const char*>(bytes.data()), bytes.size() } });
	if (!result.bOk) { strError = result.strError; return FALSE; }
	if (bAutosave) return TRUE;
	// 7. state
	if (mode != SAVE_COPY)
	{
		if (!bSameFile) SetPathName(strPath, TRUE);
		m_nSavedRevision = m_history[m_nCurrent].revision;
		m_info.container = pCodec->container;
		m_info.format = pCodec->name;
		m_info.orientation = 1;
		m_info.frameCount = 1;
		m_info.frame = 0;
		m_info.animated = false;
		UpdateFileStamp();
		UpdateTitleMarker();
		if (CImageView* pView = GetImageView()) pView->OnDocumentSaved();
	}
	CString strMsg;
	strMsg = Loc::F("image.saved", L"Saved {1} ({2}, {3})", (LPCTSTR)strPath, pCodec->name.c_str(), Img::FormatBytes(bytes.size()).c_str());
	OSUtils::LogStopBenchmark(Log::Component::Image, startMeasureTime, strMsg);
	return TRUE;
}

BOOL CImageDoc::DoSaveAsDialog(SaveMode mode)
{
	if (!HasPixels()) return FALSE;
	CString strTitle = GetTitle();
	strTitle.Replace(_T("*"), _T(""));
	CString strFolder = m_strSaveDocumentPath;
	if (strFolder.IsEmpty())
	{
		if (AppSettingMgr.m_bUseInitialFilePickerPath) strFolder = AppSettingMgr.m_strInitialFilePickerPath;
		else strFolder = PathUtils::GetContainerPath(GetPathName());
	}
	m_strSaveDocumentPath.Empty();
	// preferred format: the file's own format when it can be written, otherwise the setting
	const Img::Codec* pOwn = Img::EncoderForContainer(m_info.container);
	GUID preferred = pOwn ? pOwn->container : GUID_ContainerFormatPng;
	if (!pOwn)
	{
		static const GUID defaults[] = { GUID_ContainerFormatPng, GUID_ContainerFormatJpeg, GUID_ContainerFormatBmp, GUID_ContainerFormatTiff };
		const int n = AppSettingMgr.m_nImageDefaultSaveFormat;
		preferred = defaults[(n >= 0 && n < 4) ? n : 0];
	}
	int nIndex = 1;
	const CString strFilter(Img::SaveFilter(preferred, nIndex).c_str());
	const Img::Codec* pPreferred = Img::EncoderForContainer(preferred);
	CString strName = strTitle;
	if (!pOwn && pPreferred && !pPreferred->extensions.empty())
	{
		PathRemoveExtension(strName.GetBuffer(strName.GetLength() + 1));
		strName.ReleaseBuffer();
		strName += pPreferred->extensions.front().c_str();
	}
	CFileDialog dlg(FALSE, pPreferred && !pPreferred->extensions.empty() ? pPreferred->extensions.front().c_str() + 1 : _T("png"), strName,
		OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR, strFilter, AfxGetMainWnd());
	dlg.m_ofn.nFilterIndex = nIndex;
	dlg.m_ofn.lpstrInitialDir = strFolder;
	dlg.m_ofn.lpstrTitle = mode == SAVE_COPY ? Loc::T("image.save_a_copy_as_2", L"Save a Copy As") : Loc::T("image.save_image_as", L"Save Image As");
	if (dlg.DoModal() != IDOK) return FALSE;
	CString strPath = dlg.GetPathName();
	if (strPath.IsEmpty()) return FALSE;
	const Img::Codec* pCodec = Img::EncoderForPath(static_cast<LPCWSTR>(strPath));
	if (!pCodec)
	{
		// the extension typed does not match an encoder: the one of the selected filter is added
		const auto& encoders = Img::Encoders();
		const DWORD i = dlg.m_ofn.nFilterIndex;
		if (i >= 1 && i <= encoders.size() && !encoders[i - 1].extensions.empty()) { strPath += encoders[i - 1].extensions.front().c_str(); pCodec = &encoders[i - 1]; }
	}
	if (!pCodec) { Msg::Show("Image.Save.NoEncoder"); return FALSE; }
	// another open document with that file: it would show stale content
	if (mode != SAVE_COPY && !FileIO::IsSameFile(strPath, GetPathName())) AppUtils::CloseDocumentByFilePath(strPath);

	int nQuality = AppSettingMgr.m_nImageJpegQuality;
	BOOL bKeep = AppSettingMgr.m_bImagePreserveMetadata;
	if (IsLossy(pCodec->container))
	{
		CImageSaveOptionsDlg opt(pCodec->name.c_str(), nQuality, bKeep);
		if (opt.DoModal() != IDOK) return FALSE;
		nQuality = opt.m_nQuality;
		bKeep = opt.m_bKeepMetadata;
	}
	CString strError;
	m_bSaveCancelled = false;
	if (!SaveImage(strPath, mode, nQuality / 100.0f, bKeep != FALSE, strError))
	{
		if (!m_bSaveCancelled && !strError.IsEmpty())
			Msg::Show("Image.SaveAs.Failed", { { L"file", strPath }, { L"reason", strError } });
		return FALSE;
	}
	if (mode != SAVE_COPY) AppUtils::GetMainFrame()->RevealInExplorerWindow(strPath);
	return TRUE;
}

void CImageDoc::OnFileSave()
{
	if (!IsModified())
	{
		Log::Writef(Log::Level::Info, Log::Component::FileIO, _T("The file has no changes to save."));
		return;
	}
	if (!PathFileExists(GetPathName()) || !Img::EncoderForPath(static_cast<LPCWSTR>(GetPathName())))
	{
		DoSaveAsDialog(SAVE_AS);
		return;
	}
	const DWORD attributes = ::GetFileAttributesW(Img::LongPath(static_cast<LPCWSTR>(GetPathName())).c_str());
	if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_READONLY))
	{
		// a read-only file is not replaced silently
		if (IDYES == Msg::Show("Image.Save.ReadOnly", { { L"file", GetPathName() } })) DoSaveAsDialog(SAVE_AS);
		return;
	}
	OnSaveDocument(GetPathName());
}

void CImageDoc::OnFileSaveAs() { DoSaveAsDialog(SAVE_AS); }
void CImageDoc::OnFileSaveCopyAs() { DoSaveAsDialog(SAVE_COPY); }
void CImageDoc::OnFileSaveAll() { AppUtils::SaveAllModifiedDocuments(); }
void CImageDoc::OnUpdateFileSave(CCmdUI* pCmdUI) { pCmdUI->Enable(IsModified() && !m_info.reduced); }
void CImageDoc::OnUpdateFileSaveAs(CCmdUI* pCmdUI) { pCmdUI->Enable(HasPixels() && !m_info.reduced); }

#ifdef _DEBUG
void CImageDoc::AssertValid() const { CBaseDoc::AssertValid(); }
void CImageDoc::Dump(CDumpContext& dc) const { CBaseDoc::Dump(dc); }
#endif
