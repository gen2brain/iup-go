/** \file
 * \brief Canvas keyboard grab with a low-level keyboard hook, shared by the Win32 and WinUI drivers
 *
 * See Copyright Notice in "iup.h"
 */

#include <windows.h>

#include "iup.h"
#include "iupcbs.h"

#include "iup_object.h"
#include "iup_key.h"

#include "iupwin_keyboardgrab.h"


static HHOOK win_grab_hook = NULL;
static Ihandle* win_grab_ih = NULL;
static HWND win_grab_dialog = NULL;
static IwinKeyDecodeFunc win_grab_decode = NULL;

static DWORD winKeyboardGrabGenericKey(DWORD vk)
{
  switch (vk)
  {
  case VK_LSHIFT: case VK_RSHIFT: return VK_SHIFT;
  case VK_LCONTROL: case VK_RCONTROL: return VK_CONTROL;
  case VK_LMENU: case VK_RMENU: return VK_MENU;
  }
  return vk;
}

static void winKeyboardGrabSetState(DWORD vk, int press)
{
  BYTE state[256];
  DWORD generic = winKeyboardGrabGenericKey(vk);

  if (!GetKeyboardState(state))
    return;

  state[vk] = (BYTE)((state[vk] & 0x01) | (press ? 0x80 : 0));
  if (generic == VK_SHIFT)
    state[VK_SHIFT] = (BYTE)((state[VK_LSHIFT] | state[VK_RSHIFT]) & 0x80);
  else if (generic == VK_CONTROL)
    state[VK_CONTROL] = (BYTE)((state[VK_LCONTROL] | state[VK_RCONTROL]) & 0x80);
  else if (generic == VK_MENU)
    state[VK_MENU] = (BYTE)((state[VK_LMENU] | state[VK_RMENU]) & 0x80);

  SetKeyboardState(state);
}

static void winKeyboardGrabDeliver(Ihandle* ih, KBDLLHOOKSTRUCT* k, int press)
{
  int extended = (k->flags & LLKHF_EXTENDED) ? 1 : 0;
  int code = win_grab_decode((int)winKeyboardGrabGenericKey(k->vkCode), extended);
  if (code == 0)
    return;

  iupKeySetScanCode(extended ? 0xE000 | (int)k->scanCode : (int)k->scanCode);

  if (press)
  {
    int result = iupKeyCallKeyCb(ih, code);
    if (result == IUP_CLOSE)
    {
      IupExitLoop();
      return;
    }
    if (result == IUP_IGNORE || !iupObjectCheck(ih))
      return;
  }

  if (iupKeyCallKeyPressCb(ih, code, press) == IUP_CLOSE)
    IupExitLoop();
}

static LRESULT CALLBACK winKeyboardGrabProc(int nCode, WPARAM wParam, LPARAM lParam)
{
  if (nCode == HC_ACTION && win_grab_ih && iupObjectCheck(win_grab_ih) && GetForegroundWindow() == win_grab_dialog)
  {
    KBDLLHOOKSTRUCT* k = (KBDLLHOOKSTRUCT*)lParam;
    int press = (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN);

    if (k->vkCode != VK_CAPITAL && k->vkCode != VK_NUMLOCK && k->vkCode != VK_SCROLL)
    {
      winKeyboardGrabSetState(k->vkCode, press);
      winKeyboardGrabDeliver(win_grab_ih, k, press);
      return 1;
    }
  }

  return CallNextHookEx(win_grab_hook, nCode, wParam, lParam);
}

int iupwinKeyboardGrabStart(Ihandle* ih, HWND dialog, IwinKeyDecodeFunc decode)
{
  if (!win_grab_hook)
    win_grab_hook = SetWindowsHookExW(WH_KEYBOARD_LL, winKeyboardGrabProc, GetModuleHandleW(NULL), 0);
  if (!win_grab_hook)
    return 0;

  win_grab_ih = ih;
  win_grab_dialog = dialog;
  win_grab_decode = decode;
  return 1;
}

void iupwinKeyboardGrabStop(Ihandle* ih)
{
  if (ih != win_grab_ih)
    return;

  win_grab_ih = NULL;
  win_grab_dialog = NULL;

  if (win_grab_hook)
  {
    UnhookWindowsHookEx(win_grab_hook);
    win_grab_hook = NULL;
  }
}
