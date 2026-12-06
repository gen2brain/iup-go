/** \file
 * \brief Characters of the keyboard layout, shared by the Win32 and WinUI drivers
 *
 * See Copyright Notice in "iup.h"
 */

#include <windows.h>

#include "iupwin_keychar.h"


int iupwinKeyIsUnicodeChar(int code)
{
  return code >= 0xA0 && code <= 0x10FFFF && (code < 0xFF00 || code > 0xFFFF);
}

int iupwinKeyCharFromVirtualKey(int vk)
{
  BYTE state[256];
  WCHAR buf[4];
  HKL layout = GetKeyboardLayout(0);
  int count;

  if (!GetKeyboardState(state))
    return 0;

  if (((state[VK_CONTROL] & 0x80) && !(state[VK_MENU] & 0x80)) || (state[VK_LWIN] & 0x80) || (state[VK_RWIN] & 0x80))
    return 0;

  if (!(state[VK_CONTROL] & 0x80))
  {
    state[VK_CONTROL] = state[VK_LCONTROL] = state[VK_RCONTROL] = 0;
    state[VK_MENU] = state[VK_LMENU] = state[VK_RMENU] = 0;
  }

  count = ToUnicodeEx((UINT)vk, MapVirtualKeyEx((UINT)vk, MAPVK_VK_TO_VSC, layout), state, buf, 4, 0x4, layout);
  if (count == 1)
    return buf[0];
  if (count == 2 && IS_HIGH_SURROGATE(buf[0]) && IS_LOW_SURROGATE(buf[1]))
    return 0x10000 + ((buf[0] - 0xD800) << 10) + (buf[1] - 0xDC00);
  return 0;
}

int iupwinKeyCharToVirtualKey(int code, int* shift)
{
  SHORT scan;

  if (code > 0xFFFF)
    return 0;

  scan = VkKeyScanExW((WCHAR)code, GetKeyboardLayout(0));
  if (scan == -1)
    return 0;

  *shift = (HIBYTE(scan) & 1) != 0;
  return LOBYTE(scan);
}
