/** \file
 * \brief WinUI Driver - Clipboard
 *
 * See Copyright Notice in "iup.h"
 */

#include <windows.h>

#include <cstdlib>
#include <cstring>

extern "C" {
#include "iup.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_class.h"
#include "iup_image.h"
}

#include "iupwinui_drv.h"
#include "../win/iupwin_clipboardfiles.h"

#include <winrt/Windows.ApplicationModel.DataTransfer.h>
#include <winrt/Windows.Storage.Streams.h>

using namespace winrt;
using namespace Windows::ApplicationModel::DataTransfer;
using namespace Windows::Foundation;
using namespace Windows::Storage::Streams;
using namespace Microsoft::UI::Xaml::Media::Imaging;


typedef struct _APMFILEHEADER
{
  WORD  key1,
        key2,
        hmf,
        bleft, btop, bright, bbottom,
        inch,
        reserved1,
        reserved2,
        checksum;
} APMFILEHEADER;

static WORD winuiAPMChecksum(APMFILEHEADER* papm)
{
  WORD* pw = reinterpret_cast<WORD*>(papm);
  WORD  wSum = 0;
  int   i;

  for (i = 0; i < 10; i++)
    wSum ^= *pw++;

  return wSum;
}

static void winuiWritePlaceableFile(HANDLE hFile, unsigned char* buffer, DWORD dwSize, LONG mm, LONG xExt, LONG yExt)
{
  DWORD nBytesWrite;
  APMFILEHEADER APMHeader;
  int w = xExt, h = yExt;

  if (mm == MM_ANISOTROPIC || mm == MM_ISOTROPIC)
  {
    int res = 30;
    w = xExt / res;
    h = yExt / res;
  }

  APMHeader.key1 = 0xCDD7;
  APMHeader.key2 = 0x9AC6;
  APMHeader.hmf = 0;
  APMHeader.bleft = 0;
  APMHeader.btop = 0;
  APMHeader.bright = static_cast<short>(w);
  APMHeader.bbottom = static_cast<short>(h);
  APMHeader.inch = 100;
  APMHeader.reserved1 = 0;
  APMHeader.reserved2 = 0;
  APMHeader.checksum = winuiAPMChecksum(&APMHeader);

  WriteFile(hFile, reinterpret_cast<LPSTR>(&APMHeader), sizeof(APMFILEHEADER), &nBytesWrite, nullptr);
  WriteFile(hFile, buffer, dwSize, &nBytesWrite, nullptr);
}

static UINT winuiClipboardGetFormatId(Ihandle* ih)
{
  char* format = iupAttribGetStr(ih, "FORMAT");
  if (!format)
    return 0;
  std::wstring wformat = iupwinuiStringToWString(format);
  return RegisterClipboardFormatW(wformat.c_str());
}

static int winuiClipboardIsAvailable(UINT format_id)
{
  int check;
  OpenClipboard(GetForegroundWindow());
  check = IsClipboardFormatAvailable(format_id);
  CloseClipboard();
  return check;
}

/************************** Text **************************/

static int winuiClipboardSetTextAttrib(Ihandle* ih, const char* value)
{
  (void)ih;

  DataPackage dataPackage;

  if (!value)
  {
    dataPackage.SetText(L"");
  }
  else
  {
    char* dos_str = iupStrToDos(value);
    dataPackage.SetText(iupwinuiStringToHString(dos_str));
    if (dos_str != value)
      free(dos_str);
  }

  Clipboard::SetContent(dataPackage);
  try { Clipboard::Flush(); } catch (...) {}
  return 0;
}

static char* winuiClipboardGetTextAttrib(Ihandle* ih)
{
  HANDLE hHandle;
  char* str;

  (void)ih;

  if (!OpenClipboard(GetForegroundWindow()))
    return nullptr;

  hHandle = GetClipboardData(CF_UNICODETEXT);
  if (!hHandle)
  {
    CloseClipboard();
    return nullptr;
  }

  str = iupwinuiHStringToString(hstring(static_cast<wchar_t*>(GlobalLock(hHandle))));
  GlobalUnlock(hHandle);
  CloseClipboard();

  if (str)
    iupStrToUnix(str);

  return str;
}

static char* winuiClipboardGetTextAvailableAttrib(Ihandle* ih)
{
  (void)ih;

  DataPackageView content = Clipboard::GetContent();
  int available = content.Contains(StandardDataFormats::Text()) ? 1 : 0;

  return iupStrReturnBoolean(available);
}

/************************** Image **************************/

static char* winuiClipboardGetImageAvailableAttrib(Ihandle* ih)
{
  (void)ih;

  DataPackageView content = Clipboard::GetContent();
  int available = content.Contains(StandardDataFormats::Bitmap()) ? 1 : 0;

  return iupStrReturnBoolean(available);
}

static int winuiClipboardSetImageAttrib(Ihandle* ih, const char* value)
{
  if (!value)
  {
    DataPackage dataPackage;
    Clipboard::SetContent(dataPackage);
    return 0;
  }

  void* handle = iupImageGetImage(value, ih, 0, nullptr);
  WriteableBitmap bitmap = winuiGetBitmapFromHandle(handle);
  if (!bitmap)
    return 0;

  IRandomAccessStream stream = winuiBitmapToPngStream(bitmap, 0, 0);
  if (!stream)
    return 0;

  RandomAccessStreamReference streamRef = RandomAccessStreamReference::CreateFromStream(stream);

  DataPackage dataPackage;
  dataPackage.SetBitmap(streamRef);
  Clipboard::SetContent(dataPackage);
  try { Clipboard::Flush(); } catch (...) {}

  return 0;
}

/************************** Native Image **************************/

static HANDLE winuiCopyHandle(HANDLE hHandle)
{
  void* src_data, *dst_data;
  HANDLE hNewHandle;
  SIZE_T size = GlobalSize(hHandle);
  if (size == 0)
    return nullptr;
  hNewHandle = GlobalAlloc(GMEM_MOVEABLE, size);
  if (!hNewHandle)
    return nullptr;

  src_data = GlobalLock(hHandle);
  dst_data = GlobalLock(hNewHandle);
  CopyMemory(dst_data, src_data, size);
  GlobalUnlock(hHandle);
  GlobalUnlock(hNewHandle);

  return hNewHandle;
}

static int winuiClipboardSetNativeImageAttrib(Ihandle* ih, const char* value)
{
  if (!OpenClipboard(GetForegroundWindow()))
    return 0;

  if (!value)
  {
    EmptyClipboard();
    CloseClipboard();
    return 0;
  }

  SetClipboardData(CF_DIB, const_cast<char*>(value));
  CloseClipboard();

  (void)ih;
  return 0;
}

static char* winuiClipboardGetNativeImageAttrib(Ihandle* ih)
{
  HANDLE hHandle;

  if (!OpenClipboard(GetForegroundWindow()))
    return nullptr;

  hHandle = GetClipboardData(CF_DIB);
  if (!hHandle)
  {
    CloseClipboard();
    return nullptr;
  }

  hHandle = winuiCopyHandle(hHandle);
  CloseClipboard();

  (void)ih;
  return static_cast<char*>(hHandle);
}

/************************** Metafiles **************************/

static char* winuiClipboardGetWMFAvailableAttrib(Ihandle* ih)
{
  (void)ih;
  return iupStrReturnBoolean(winuiClipboardIsAvailable(CF_METAFILEPICT));
}

static char* winuiClipboardGetEMFAvailableAttrib(Ihandle* ih)
{
  (void)ih;
  return iupStrReturnBoolean(winuiClipboardIsAvailable(CF_ENHMETAFILE));
}

static int winuiClipboardSetSaveEMFAttrib(Ihandle* ih, const char* value)
{
  HENHMETAFILE Handle;
  DWORD dwSize, nBytesWrite;
  unsigned char* buffer;
  HANDLE hFile;
  (void)ih;

  OpenClipboard(GetForegroundWindow());
  Handle = static_cast<HENHMETAFILE>(GetClipboardData(CF_ENHMETAFILE));
  if (Handle == nullptr)
  {
    CloseClipboard();
    return 0;
  }

  dwSize = GetEnhMetaFileBits(Handle, 0, nullptr);

  buffer = static_cast<unsigned char*>(malloc(dwSize));

  GetEnhMetaFileBits(Handle, dwSize, buffer);

  std::wstring wpath = iupwinuiStringToWString(value);
  hFile = CreateFileW(wpath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
  if (hFile != INVALID_HANDLE_VALUE)
  {
    WriteFile(hFile, buffer, dwSize, &nBytesWrite, nullptr);
    CloseHandle(hFile);
  }

  free(buffer);

  CloseClipboard();
  return 0;
}

static int winuiClipboardSetSaveWMFAttrib(Ihandle* ih, const char* value)
{
  DWORD dwSize;
  unsigned char* buffer;
  METAFILEPICT* lpMFP;
  HANDLE Handle;
  HANDLE hFile;
  (void)ih;

  OpenClipboard(GetForegroundWindow());
  Handle = GetClipboardData(CF_METAFILEPICT);
  if (Handle == nullptr)
  {
    CloseClipboard();
    return 0;
  }

  lpMFP = static_cast<METAFILEPICT*>(GlobalLock(Handle));

  dwSize = GetMetaFileBitsEx(lpMFP->hMF, 0, nullptr);

  buffer = static_cast<unsigned char*>(malloc(dwSize));

  GetMetaFileBitsEx(lpMFP->hMF, dwSize, buffer);

  std::wstring wpath = iupwinuiStringToWString(value);
  hFile = CreateFileW(wpath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
  if (hFile != INVALID_HANDLE_VALUE)
  {
    winuiWritePlaceableFile(hFile, buffer, dwSize, lpMFP->mm, lpMFP->xExt, lpMFP->yExt);
    CloseHandle(hFile);
  }

  GlobalUnlock(Handle);
  free(buffer);

  CloseClipboard();
  return 0;
}

/************************** Custom Format **************************/

static int winuiClipboardSetFilesAttrib(Ihandle* ih, const char* value)
{
  (void)ih;

  if (!value)
  {
    if (OpenClipboard(nullptr))
    {
      EmptyClipboard();
      CloseClipboard();
    }
    return 0;
  }

  iupwinClipboardSetFiles(iupwinuiStringToHString(value).c_str());
  return 0;
}

static char* winuiClipboardGetFilesAttrib(Ihandle* ih)
{
  WCHAR* files = iupwinClipboardGetFiles();
  char* ret;
  (void)ih;

  if (!files)
    return nullptr;

  ret = iupwinuiHStringToString(winrt::hstring(files));
  free(files);
  return ret;
}

static char* winuiClipboardGetFilesAvailableAttrib(Ihandle* ih)
{
  (void)ih;
  return iupStrReturnBoolean(iupwinClipboardFilesAvailable());
}

static int winuiClipboardSetAddFormatAttrib(Ihandle* ih, const char* value)
{
  if (value)
  {
    std::wstring wformat = iupwinuiStringToWString(value);
    RegisterClipboardFormatW(wformat.c_str());
  }

  (void)ih;
  return 0;
}

static char* winuiClipboardGetFormatAvailableAttrib(Ihandle* ih)
{
  UINT format_id = winuiClipboardGetFormatId(ih);
  if (format_id == 0)
    return nullptr;

  return iupStrReturnBoolean(winuiClipboardIsAvailable(format_id));
}

static int winuiClipboardSetFormatDataAttrib(Ihandle* ih, const char* value)
{
  HANDLE hHandle;
  void* data;
  int size;
  UINT format_id;

  if (!OpenClipboard(GetForegroundWindow()))
    return 0;

  if (!value)
  {
    EmptyClipboard();
    CloseClipboard();
    return 0;
  }

  size = iupAttribGetInt(ih, "FORMATDATASIZE");
  if (size <= 0)
  {
    CloseClipboard();
    return 0;
  }

  format_id = winuiClipboardGetFormatId(ih);
  if (format_id == 0)
  {
    CloseClipboard();
    return 0;
  }

  hHandle = GlobalAlloc(GMEM_MOVEABLE, size);
  if (!hHandle)
  {
    CloseClipboard();
    return 0;
  }

  data = GlobalLock(hHandle);
  CopyMemory(data, value, size);
  GlobalUnlock(hHandle);

  SetClipboardData(format_id, hHandle);
  CloseClipboard();

  return 0;
}

static char* winuiClipboardGetFormatDataAttrib(Ihandle* ih)
{
  HANDLE hHandle;
  char* data;
  UINT format_id;
  int size;

  if (!OpenClipboard(GetForegroundWindow()))
    return nullptr;

  format_id = winuiClipboardGetFormatId(ih);
  if (format_id == 0)
  {
    CloseClipboard();
    return nullptr;
  }

  hHandle = GetClipboardData(format_id);
  if (!hHandle)
  {
    CloseClipboard();
    return nullptr;
  }

  size = static_cast<int>(GlobalSize(hHandle));
  if (size == 0)
  {
    CloseClipboard();
    return nullptr;
  }
  data = iupStrGetMemory(size + 1);

  CopyMemory(data, static_cast<char*>(GlobalLock(hHandle)), size);
  GlobalUnlock(hHandle);

  CloseClipboard();

  iupAttribSetInt(ih, "FORMATDATASIZE", size);
  return data;
}

static int winuiClipboardSetFormatDataStringAttrib(Ihandle* ih, const char* value)
{
  if (value)
  {
    std::wstring wstr = iupwinuiStringToWString(value);
    int wlen = static_cast<int>(wstr.length());
    iupAttribSetInt(ih, "FORMATDATASIZE", static_cast<int>(sizeof(wchar_t) * (wlen + 1)));
    return winuiClipboardSetFormatDataAttrib(ih, reinterpret_cast<const char*>(wstr.c_str()));
  }
  else
    return winuiClipboardSetFormatDataAttrib(ih, nullptr);
}

static char* winuiClipboardGetFormatDataStringAttrib(Ihandle* ih)
{
  char* rawData = winuiClipboardGetFormatDataAttrib(ih);
  if (!rawData)
    return nullptr;

  int size = iupAttribGetInt(ih, "FORMATDATASIZE");
  auto* wdata = reinterpret_cast<wchar_t*>(rawData);
  int wcharCount = size / static_cast<int>(sizeof(wchar_t));

  if (wcharCount > 0 && wdata[wcharCount - 1] == 0)
    wcharCount--;

  if (wcharCount == 0)
    return nullptr;

  int len = WideCharToMultiByte(CP_UTF8, 0, wdata, wcharCount, nullptr, 0, nullptr, nullptr);
  if (len <= 0)
    return nullptr;

  char* str = iupStrGetMemory(len + 1);
  WideCharToMultiByte(CP_UTF8, 0, wdata, wcharCount, str, len, nullptr, nullptr);
  str[len] = 0;
  return str;
}

/******************************************************************************/

extern "C" Ihandle* IupClipboard(void)
{
  return IupCreate("clipboard");
}

extern "C" Iclass* iupClipboardNewClass(void)
{
  Iclass* ic = iupClassNew(nullptr);

  ic->name = const_cast<char*>("clipboard");
  ic->format = nullptr;
  ic->nativetype = IUP_TYPEOTHER;
  ic->childtype = IUP_CHILDNONE;
  ic->is_interactive = 0;

  ic->New = iupClipboardNewClass;

  iupClassRegisterAttribute(ic, "TEXT", winuiClipboardGetTextAttrib, winuiClipboardSetTextAttrib, nullptr, nullptr, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TEXTAVAILABLE", winuiClipboardGetTextAvailableAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "NATIVEIMAGE", winuiClipboardGetNativeImageAttrib, winuiClipboardSetNativeImageAttrib, nullptr, nullptr, IUPAF_NO_STRING|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "IMAGE", nullptr, winuiClipboardSetImageAttrib, nullptr, nullptr, IUPAF_IHANDLENAME|IUPAF_WRITEONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "IMAGEAVAILABLE", winuiClipboardGetImageAvailableAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "WMFAVAILABLE", winuiClipboardGetWMFAvailableAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "EMFAVAILABLE", winuiClipboardGetEMFAvailableAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SAVEEMF", nullptr, winuiClipboardSetSaveEMFAttrib, nullptr, nullptr, IUPAF_WRITEONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SAVEWMF", nullptr, winuiClipboardSetSaveWMFAttrib, nullptr, nullptr, IUPAF_WRITEONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "FILES", winuiClipboardGetFilesAttrib, winuiClipboardSetFilesAttrib, nullptr, nullptr, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FILESAVAILABLE", winuiClipboardGetFilesAvailableAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "ADDFORMAT", nullptr, winuiClipboardSetAddFormatAttrib, nullptr, nullptr, IUPAF_WRITEONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FORMAT", nullptr, nullptr, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FORMATAVAILABLE", winuiClipboardGetFormatAvailableAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FORMATDATA", winuiClipboardGetFormatDataAttrib, winuiClipboardSetFormatDataAttrib, nullptr, nullptr, IUPAF_NO_STRING|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FORMATDATASTRING", winuiClipboardGetFormatDataStringAttrib, winuiClipboardSetFormatDataStringAttrib, nullptr, nullptr, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FORMATDATASIZE", nullptr, nullptr, nullptr, nullptr, IUPAF_NO_INHERIT);

  return ic;
}
