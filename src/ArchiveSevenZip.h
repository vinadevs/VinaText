/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// The part of the 7-Zip COM interface that VinaText uses to read archives: declarations only, written from the
// documented binary interface (CPP/7zip/Archive/IArchive.h). The code behind it is in VinaTextArchive.dll, built from the
// unchanged 7-Zip source (see tools/archive/README.md). The interface for writing archives is left out on purpose.
// The RAR decompression code of the DLL was developed using the source code of unRAR (Alexander Roshal). It may not be
// used to develop a RAR (WinRAR) compatible archiver (license/License-7-Zip.txt).

#include <windows.h>
#include <oaidl.h>
#include <propidl.h>

namespace SevenZip
{
	constexpr GUID InterfaceId(unsigned char group, unsigned char id) { return GUID{ 0x23170F69, 0x40C1, 0x278A, { 0, 0, 0, group, 0, id, 0, 0 } }; }
	constexpr GUID FormatId(unsigned char id) { return GUID{ 0x23170F69, 0x40C1, 0x278A, { 0x10, 0, 0, 1, 0x10, id, 0, 0 } }; }

	constexpr unsigned char FormatZip = 0x01, FormatRar = 0x03, Format7z = 0x07, FormatRar5 = 0xCC;

	// property ids (PropID.h)
	enum : PROPID
	{
		kPath = 3, kName = 4, kIsDir = 6, kSize = 7, kPackSize = 8, kAttrib = 9, kCTime = 10, kMTime = 12, kSolid = 13, kEncrypted = 15,
		kSplitBefore = 16, kSplitAfter = 17, kCRC = 19, kMethod = 22, kComment = 28, kIsVolume = 35, kNumVolumes = 39, kPosixAttrib = 53,
		kSymLink = 54, kError = 55, kIsAltStream = 63, kErrorFlags = 71, kWarningFlags = 72, kWarning = 73, kTotalPhySize = 79,
		kVolumeIndex = 80, kHardLink = 90, kCopyLink = 95
	};

	enum ErrorFlag : unsigned
	{
		IsNotArc = 1, HeadersError = 2, EncryptedHeadersError = 4, UnavailableStart = 8, UnconfirmedStart = 16, UnexpectedEnd = 32,
		DataAfterEnd = 64, UnsupportedMethodFlag = 128, UnsupportedFeature = 256, DataErrorFlag = 512, CrcErrorFlag = 1024
	};

	enum OperationResult : int { OpOk = 0, OpUnsupportedMethod, OpDataError, OpCrcError, OpUnavailable, OpUnexpectedEnd, OpDataAfterEnd, OpIsNotArc, OpHeadersError, OpWrongPassword };
	enum AskMode : int { AskExtract = 0, AskTest, AskSkip, AskReadExternal };

	struct __declspec(novtable) ISequentialInStream : IUnknown
	{
		static constexpr GUID Id() { return InterfaceId(3, 1); }
		virtual HRESULT __stdcall Read(void* data, unsigned size, unsigned* processed) = 0;
	};
	struct __declspec(novtable) IInStream : ISequentialInStream
	{
		static constexpr GUID Id() { return InterfaceId(3, 3); }
		virtual HRESULT __stdcall Seek(long long offset, unsigned origin, unsigned long long* position) = 0;
	};
	struct __declspec(novtable) IStreamGetSize : IUnknown
	{
		static constexpr GUID Id() { return InterfaceId(3, 6); }
		virtual HRESULT __stdcall GetSize(unsigned long long* size) = 0;
	};
	struct __declspec(novtable) ISequentialOutStream : IUnknown
	{
		static constexpr GUID Id() { return InterfaceId(3, 2); }
		virtual HRESULT __stdcall Write(const void* data, unsigned size, unsigned* processed) = 0;
	};
	struct __declspec(novtable) IProgress : IUnknown
	{
		static constexpr GUID Id() { return InterfaceId(0, 5); }
		virtual HRESULT __stdcall SetTotal(unsigned long long total) = 0;
		virtual HRESULT __stdcall SetCompleted(const unsigned long long* completed) = 0;
	};
	struct __declspec(novtable) IArchiveOpenCallback : IUnknown
	{
		static constexpr GUID Id() { return InterfaceId(6, 0x10); }
		virtual HRESULT __stdcall SetTotal(const unsigned long long* files, const unsigned long long* bytes) = 0;
		virtual HRESULT __stdcall SetCompleted(const unsigned long long* files, const unsigned long long* bytes) = 0;
	};
	struct __declspec(novtable) IArchiveOpenVolumeCallback : IUnknown
	{
		static constexpr GUID Id() { return InterfaceId(6, 0x30); }
		virtual HRESULT __stdcall GetProperty(PROPID propID, PROPVARIANT* value) = 0;
		virtual HRESULT __stdcall GetStream(const wchar_t* name, IInStream** stream) = 0;
	};
	struct __declspec(novtable) IArchiveExtractCallback : IProgress
	{
		static constexpr GUID Id() { return InterfaceId(6, 0x20); }
		virtual HRESULT __stdcall GetStream(unsigned index, ISequentialOutStream** stream, int askMode) = 0;
		virtual HRESULT __stdcall PrepareOperation(int askMode) = 0;
		virtual HRESULT __stdcall SetOperationResult(int result) = 0;
	};
	struct __declspec(novtable) IArchiveRequestMemoryUseCallback : IUnknown
	{
		static constexpr GUID Id() { return InterfaceId(6, 0x09); }
		virtual HRESULT __stdcall RequestMemoryUse(unsigned flags, unsigned indexType, unsigned index, const wchar_t* path,
			unsigned long long required, unsigned long long* allowed, unsigned* answer) = 0;
	};
	struct __declspec(novtable) ICryptoGetTextPassword : IUnknown
	{
		static constexpr GUID Id() { return InterfaceId(5, 0x10); }
		virtual HRESULT __stdcall CryptoGetTextPassword(BSTR* password) = 0;
	};
	struct __declspec(novtable) IInArchive : IUnknown
	{
		static constexpr GUID Id() { return InterfaceId(6, 0x60); }
		virtual HRESULT __stdcall Open(IInStream* stream, const unsigned long long* maxCheckStartPosition, IArchiveOpenCallback* callback) = 0;
		virtual HRESULT __stdcall Close() = 0;
		virtual HRESULT __stdcall GetNumberOfItems(unsigned* count) = 0;
		virtual HRESULT __stdcall GetProperty(unsigned index, PROPID propID, PROPVARIANT* value) = 0;
		virtual HRESULT __stdcall Extract(const unsigned* indices, unsigned count, int testMode, IArchiveExtractCallback* callback) = 0;
		virtual HRESULT __stdcall GetArchiveProperty(PROPID propID, PROPVARIANT* value) = 0;
		virtual HRESULT __stdcall GetNumberOfProperties(unsigned* count) = 0;
		virtual HRESULT __stdcall GetPropertyInfo(unsigned index, BSTR* name, PROPID* propID, VARTYPE* type) = 0;
		virtual HRESULT __stdcall GetNumberOfArchiveProperties(unsigned* count) = 0;
		virtual HRESULT __stdcall GetArchivePropertyInfo(unsigned index, BSTR* name, PROPID* propID, VARTYPE* type) = 0;
	};

	using CreateObjectFn = HRESULT(__stdcall*)(const GUID* classId, const GUID* interfaceId, void** object);
	using GetNumberOfFormatsFn = HRESULT(__stdcall*)(unsigned* count);
}
