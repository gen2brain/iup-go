/** \file
 * \brief Clipboard change notification, shared by the Win32 and WinUI drivers
 *
 * See Copyright Notice in "iup.h"
 */

#include <windows.h>

#include <string.h>

#include "iup.h"
#include "iupcbs.h"

#include "iup_drv.h"


static HWND win_clipboard_hwnd = NULL;

static LRESULT CALLBACK winClipboardWatchWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
  if (msg == WM_CLIPBOARDUPDATE)
  {
    IFidle cb = (IFidle)IupGetFunction("CLIPBOARDCHANGED_CB");
    if (cb && cb() == IUP_CLOSE)
      IupExitLoop();
    return 0;
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}

IUP_SDK_API void iupdrvSetClipboardChangedFunction(Icallback func)
{
  if (func && !win_clipboard_hwnd)
  {
    HINSTANCE hInstance = GetModuleHandle(NULL);
    WNDCLASSW wc;
    memset(&wc, 0, sizeof(WNDCLASSW));
    wc.lpfnWndProc = winClipboardWatchWndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = L"IupClipboardWatchWindow";
    RegisterClassW(&wc);

    win_clipboard_hwnd = CreateWindowW(L"IupClipboardWatchWindow", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, hInstance, NULL);
    if (win_clipboard_hwnd && !AddClipboardFormatListener(win_clipboard_hwnd))
    {
      DestroyWindow(win_clipboard_hwnd);
      win_clipboard_hwnd = NULL;
    }
  }
  else if (!func && win_clipboard_hwnd)
  {
    RemoveClipboardFormatListener(win_clipboard_hwnd);
    DestroyWindow(win_clipboard_hwnd);
    win_clipboard_hwnd = NULL;
  }
}
