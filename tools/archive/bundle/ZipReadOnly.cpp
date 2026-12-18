// ZipReadOnly.cpp: part of VinaText (MIT license), not of 7-Zip.
// The zip handler of 7-Zip always implements IOutArchive. VinaText never writes archives: the writing half
// (ZipHandlerOut, ZipOut, ZipUpdate and the encoders) is not linked, and these methods refuse.

#include "StdAfx.h"

#include "../../Archive/Zip/ZipHandler.h"

namespace NArchive {
namespace NZip {

Z7_COM7F_IMF(CHandler::GetFileTimeType(UInt32 *timeType))
{
  *timeType = NFileTimeType::kDOS;
  return S_OK;
}

Z7_COM7F_IMF(CHandler::UpdateItems(ISequentialOutStream * /* outStream */, UInt32 /* numItems */,
    IArchiveUpdateCallback * /* callback */))
{
  return E_NOTIMPL;
}

Z7_COM7F_IMF(CHandler::SetProperties(const wchar_t * const * /* names */, const PROPVARIANT * /* values */, UInt32 /* numProps */))
{
  InitMethodProps();
  return S_OK;
}

}}
