/** \file
 * \brief Canvas pointer confine and lock, shared by the Win32 and WinUI drivers
 *
 * See Copyright Notice in "iup.h"
 */

#include <windows.h>

#include <stdlib.h>
#include <string.h>

#include "iup.h"
#include "iupcbs.h"

#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_drv.h"
#include "iup_classbase.h"
#include "iup_canvas.h"
#include "iup_key.h"

#include "iupwin_pointergrab.h"


static Ihandle* win_pgrab_ih = NULL;
static HWND win_pgrab_hwnd = NULL;

static void winPointerGrabRelMotion(Ihandle* ih, double dx, double dy)
{
  IFndds cb = (IFndds)IupGetCallback(ih, "RELMOTION_CB");
  if (cb)
  {
    char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
    if (GetKeyState(VK_SHIFT) & 0x8000) iupKEY_SETSHIFT(status);
    if (GetKeyState(VK_CONTROL) & 0x8000) iupKEY_SETCONTROL(status);
    if (GetKeyState(VK_LBUTTON) & 0x8000) iupKEY_SETBUTTON1(status);
    if (GetKeyState(VK_MBUTTON) & 0x8000) iupKEY_SETBUTTON2(status);
    if (GetKeyState(VK_RBUTTON) & 0x8000) iupKEY_SETBUTTON3(status);
    if (GetKeyState(VK_MENU) & 0x8000) iupKEY_SETALT(status);
    if ((GetKeyState(VK_LWIN) & 0x8000) || (GetKeyState(VK_RWIN) & 0x8000)) iupKEY_SETSYS(status);
    if (cb(ih, dx, dy, status) == IUP_CLOSE)
      IupExitLoop();
  }
}

static LRESULT CALLBACK winPointerGrabWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
  if (msg == WM_INPUT)
  {
    RAWINPUT raw;
    UINT size = sizeof(raw);

    if (GetRawInputData((HRAWINPUT)lp, RID_INPUT, &raw, &size, sizeof(RAWINPUTHEADER)) != (UINT)-1 &&
        raw.header.dwType == RIM_TYPEMOUSE && !(raw.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE) &&
        (raw.data.mouse.lLastX != 0 || raw.data.mouse.lLastY != 0) &&
        win_pgrab_ih && iupObjectCheck(win_pgrab_ih))
      winPointerGrabRelMotion(win_pgrab_ih, (double)raw.data.mouse.lLastX, (double)raw.data.mouse.lLastY);
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}

static void winPointerGrabRawInput(HWND hwnd)
{
  RAWINPUTDEVICE device;
  device.usUsagePage = 0x01;
  device.usUsage = 0x02;
  device.dwFlags = hwnd ? RIDEV_INPUTSINK : RIDEV_REMOVE;
  device.hwndTarget = hwnd;
  RegisterRawInputDevices(&device, 1, sizeof(device));
}

void iupwinPointerGrabStop(Ihandle* ih)
{
  if (!ih || ih != win_pgrab_ih)
    return;

  ClipCursor(NULL);

  if (win_pgrab_hwnd)
  {
    winPointerGrabRawInput(NULL);
    DestroyWindow(win_pgrab_hwnd);
    win_pgrab_hwnd = NULL;
  }

  win_pgrab_ih = NULL;
}

static int winPointerGrabStart(Ihandle* ih, const RECT* screen_rect, int lock)
{
  RECT clip = *screen_rect;

  iupwinPointerGrabStop(win_pgrab_ih);

  if (lock)
  {
    HINSTANCE hInstance = GetModuleHandle(NULL);
    WNDCLASSW wc;
    memset(&wc, 0, sizeof(WNDCLASSW));
    wc.lpfnWndProc = winPointerGrabWndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = L"IupPointerGrabWindow";
    RegisterClassW(&wc);

    win_pgrab_hwnd = CreateWindowW(L"IupPointerGrabWindow", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, hInstance, NULL);
    if (!win_pgrab_hwnd)
      return 0;
    winPointerGrabRawInput(win_pgrab_hwnd);

    clip.left = (screen_rect->left + screen_rect->right) / 2;
    clip.top = (screen_rect->top + screen_rect->bottom) / 2;
    clip.right = clip.left + 1;
    clip.bottom = clip.top + 1;
    SetCursorPos(clip.left, clip.top);
  }

  if (!ClipCursor(&clip))
  {
    if (win_pgrab_hwnd)
    {
      winPointerGrabRawInput(NULL);
      DestroyWindow(win_pgrab_hwnd);
      win_pgrab_hwnd = NULL;
    }
    return 0;
  }

  win_pgrab_ih = ih;
  return 1;
}

IUP_SDK_API void iupdrvCanvasPointerGrab(Ihandle* ih, const char* mode)
{
  RECT rect;
  int x = 0, y = 0;
  int lock = iupStrEqual(mode, "LOCK");

  if (!mode)
  {
    if (iupAttribGet(ih, "_IUPCANVAS_PGRAB_ACTIVE"))
    {
      iupwinPointerGrabStop(ih);
      if (iupAttribGet(ih, "_IUPWIN_PGRAB_HIDDEN"))
      {
        iupAttribSet(ih, "_IUPWIN_PGRAB_HIDDEN", NULL);
        iupdrvBaseSetCursorAttrib(ih, iupAttribGetStr(ih, "CURSOR"));
      }
      iupCanvasPointerGrabChanged(ih, NULL);
    }
    return;
  }

  iupdrvClientToScreen(ih, &x, &y);
  rect.left = x;
  rect.top = y;
  rect.right = x + ih->currentwidth;
  rect.bottom = y + ih->currentheight;

  if (!winPointerGrabStart(ih, &rect, lock))
  {
    iupCanvasPointerGrabChanged(ih, NULL);
    return;
  }

  if (lock)
  {
    iupAttribSet(ih, "_IUPWIN_PGRAB_HIDDEN", "1");
    iupdrvBaseSetCursorAttrib(ih, "NONE");
  }
  iupCanvasPointerGrabChanged(ih, mode);
}
