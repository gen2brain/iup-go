/** \file
 * \brief Clipboard file lists (CF_HDROP), shared by the Win32 and WinUI drivers
 *
 * See Copyright Notice in "iup.h"
 */

#include <windows.h>
#include <shlobj.h>

#include <stdlib.h>
#include <string.h>

#include "iup.h"

#include "iupwin_clipboardfiles.h"


static int winClipboardIsAbsolutePath(const WCHAR* path, int len)
{
  if (len >= 3 && ((path[0] >= L'A' && path[0] <= L'Z') || (path[0] >= L'a' && path[0] <= L'z')) && path[1] == L':' && (path[2] == L'\\' || path[2] == L'/'))
    return 1;
  return len >= 2 && path[0] == L'\\' && path[1] == L'\\';
}

void iupwinClipboardSetFiles(const WCHAR* files)
{
  HGLOBAL hGlobal;
  DROPFILES* drop_files;
  WCHAR* dst;
  const WCHAR* p;
  size_t size = sizeof(DROPFILES) + (wcslen(files) + 2) * sizeof(WCHAR);
  int count = 0;

  hGlobal = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, size);
  if (!hGlobal)
    return;

  drop_files = (DROPFILES*)GlobalLock(hGlobal);
  drop_files->pFiles = sizeof(DROPFILES);
  drop_files->fWide = TRUE;
  dst = (WCHAR*)((BYTE*)drop_files + sizeof(DROPFILES));

  p = files;
  while (*p)
  {
    const WCHAR* next = wcschr(p, L'\n');
    int len = next ? (int)(next - p) : (int)wcslen(p);
    if (winClipboardIsAbsolutePath(p, len))
    {
      int i;
      for (i = 0; i < len; i++)
        *dst++ = (p[i] == L'/') ? L'\\' : p[i];
      *dst++ = 0;
      count++;
    }
    if (!next)
      break;
    p = next + 1;
  }
  *dst = 0;
  GlobalUnlock(hGlobal);

  if (count == 0 || !OpenClipboard(NULL))
  {
    GlobalFree(hGlobal);
    return;
  }

  EmptyClipboard();
  if (!SetClipboardData(CF_HDROP, hGlobal))
    GlobalFree(hGlobal);
  CloseClipboard();
}

WCHAR* iupwinClipboardGetFiles(void)
{
  HDROP hDrop;
  UINT i, count;
  size_t size = 0, len = 0;
  WCHAR* files;

  if (!OpenClipboard(NULL))
    return NULL;

  hDrop = (HDROP)GetClipboardData(CF_HDROP);
  if (!hDrop)
  {
    CloseClipboard();
    return NULL;
  }

  count = DragQueryFileW(hDrop, 0xFFFFFFFF, NULL, 0);
  for (i = 0; i < count; i++)
    size += DragQueryFileW(hDrop, i, NULL, 0) + 1;

  files = (WCHAR*)malloc((size + 1) * sizeof(WCHAR));
  if (!files || count == 0)
  {
    free(files);
    CloseClipboard();
    return NULL;
  }

  for (i = 0; i < count; i++)
  {
    UINT n = DragQueryFileW(hDrop, i, NULL, 0);
    if (len > 0)
      files[len++] = L'\n';
    DragQueryFileW(hDrop, i, files + len, n + 1);
    len += n;
  }
  files[len] = 0;

  CloseClipboard();
  return files;
}

int iupwinClipboardFilesAvailable(void)
{
  return IsClipboardFormatAvailable(CF_HDROP) ? 1 : 0;
}
