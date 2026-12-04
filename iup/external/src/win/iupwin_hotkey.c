/** \file
 * \brief System-wide hot keys, shared by the Win32 and WinUI drivers
 *
 * See Copyright Notice in "iup.h"
 */

#include <windows.h>

#include <string.h>

#include "iup.h"
#include "iupkey.h"

#include "iup_drv.h"


#define IWIN_HOTKEY_MAX 64

static HWND win_hotkey_hwnd = NULL;
static int win_hotkey_codes[IWIN_HOTKEY_MAX];
static int win_hotkey_count = 0;

static LRESULT CALLBACK winHotKeyWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
  if (msg == WM_HOTKEY)
  {
    int id = (int)wp;
    if (id >= 1 && id <= win_hotkey_count)
      iupHotKeyCall(win_hotkey_codes[id - 1]);
    return 0;
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}

static UINT winHotKeyVirtualKey(int base)
{
  static const struct { int code; UINT vk; } keys[] = {
    { K_ESC, VK_ESCAPE }, { K_TAB, VK_TAB }, { K_SP, VK_SPACE }, { K_CR, VK_RETURN }, { K_BS, VK_BACK },
    { K_DEL, VK_DELETE }, { K_INS, VK_INSERT }, { K_HOME, VK_HOME }, { K_END, VK_END }, { K_PGUP, VK_PRIOR },
    { K_PGDN, VK_NEXT }, { K_LEFT, VK_LEFT }, { K_RIGHT, VK_RIGHT }, { K_UP, VK_UP }, { K_DOWN, VK_DOWN } };
  int i;

  if (base >= K_F1 && base <= K_F20)
    return VK_F1 + (base - K_F1);

  for (i = 0; i < (int)(sizeof(keys) / sizeof(keys[0])); i++)
  {
    if (keys[i].code == base)
      return keys[i].vk;
  }

  if (base >= 'a' && base <= 'z')
    return (UINT)(base - 'a' + 'A');
  if ((base >= 'A' && base <= 'Z') || (base >= '0' && base <= '9'))
    return (UINT)base;

  if (base > K_SP && base < 127)
  {
    SHORT ret = VkKeyScanW((WCHAR)base);
    if (ret != -1)
      return LOBYTE(ret);
  }

  return 0;
}

static int winHotKeyRegister(int key)
{
  UINT vk = winHotKeyVirtualKey(iup_XkeyBase(key));
  UINT mods = MOD_NOREPEAT;

  if (!vk || win_hotkey_count >= IWIN_HOTKEY_MAX)
    return 0;

  if (!win_hotkey_hwnd)
  {
    HINSTANCE hInstance = GetModuleHandle(NULL);
    WNDCLASSW wc;
    memset(&wc, 0, sizeof(WNDCLASSW));
    wc.lpfnWndProc = winHotKeyWndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = L"IupHotKeyWindow";
    RegisterClassW(&wc);

    win_hotkey_hwnd = CreateWindowW(L"IupHotKeyWindow", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, hInstance, NULL);
    if (!win_hotkey_hwnd)
      return 0;
  }

  if (iup_isCtrlXkey(key)) mods |= MOD_CONTROL;
  if (iup_isAltXkey(key)) mods |= MOD_ALT;
  if (iup_isShiftXkey(key)) mods |= MOD_SHIFT;
  if (iup_isSysXkey(key)) mods |= MOD_WIN;

  if (!RegisterHotKey(win_hotkey_hwnd, win_hotkey_count + 1, mods, vk))
    return 0;

  win_hotkey_codes[win_hotkey_count] = key;
  win_hotkey_count++;
  return 1;
}

static void winHotKeyUnregisterAll(void)
{
  int i;

  if (!win_hotkey_hwnd)
    return;

  for (i = 1; i <= win_hotkey_count; i++)
    UnregisterHotKey(win_hotkey_hwnd, i);
  win_hotkey_count = 0;

  DestroyWindow(win_hotkey_hwnd);
  win_hotkey_hwnd = NULL;
}

IUP_SDK_API void iupdrvHotKeySet(const int* keys, const char** descs, int count, int* granted)
{
  int i;
  (void)descs;
  winHotKeyUnregisterAll();
  for (i = 0; i < count; i++)
    granted[i] = winHotKeyRegister(keys[i]);
}
