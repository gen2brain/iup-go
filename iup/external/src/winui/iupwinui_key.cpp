/** \file
 * \brief WinUI Driver - Keyboard Handling
 *
 * Translates Windows virtual key codes to IUP key codes.
 *
 * See Copyright Notice in "iup.h"
 */

#include <windows.h>
#include <cstring>

extern "C" {
#include "iup.h"
#include "iupkey.h"
#include "iup_object.h"
#include "iup_drv.h"
#include "iup_key.h"
#include "iup_str.h"
}

#include "iupwinui_drv.h"
#include "../win/iupwin_keychar.h"

static int winuiKeyMap[256] = {0};
static int winuiKeyMapShift[256] = {0};
static int winui_key_initialized = 0;
static int winui_key_dispatched = 0;

IUP_DRV_API void iupwinuiKeySetDispatched(int wincode)
{
  winui_key_dispatched = wincode;
}

IUP_DRV_API int iupwinuiKeyIsDispatched(int wincode)
{
  return wincode != 0 && wincode == winui_key_dispatched;
}

static void winuiKeyInit()
{
  if (winui_key_initialized)
    return;

  memset(winuiKeyMap, 0, sizeof(winuiKeyMap));
  memset(winuiKeyMapShift, 0, sizeof(winuiKeyMapShift));

  winuiKeyMap[VK_CANCEL] = K_cPAUSE;
  winuiKeyMap[VK_ESCAPE] = K_ESC;
  winuiKeyMap[VK_PAUSE] = K_PAUSE;
  winuiKeyMap[VK_SNAPSHOT] = K_Print;
  winuiKeyMap[VK_APPS] = K_Menu;
  winuiKeyMap[VK_LWIN] = K_LSUPER;
  winuiKeyMap[VK_RWIN] = K_RSUPER;

  winuiKeyMap[VK_CAPITAL] = K_CAPS;
  winuiKeyMap[VK_NUMLOCK] = K_NUM;
  winuiKeyMap[VK_SCROLL] = K_SCROLL;

  winuiKeyMap[VK_SHIFT] = K_LSHIFT;
  winuiKeyMap[VK_CONTROL] = K_LCTRL;
  winuiKeyMap[VK_MENU] = K_LALT;

  winuiKeyMap[VK_HOME] = K_HOME;
  winuiKeyMap[VK_UP] = K_UP;
  winuiKeyMap[VK_PRIOR] = K_PGUP;
  winuiKeyMap[VK_LEFT] = K_LEFT;
  winuiKeyMap[VK_CLEAR] = K_MIDDLE;
  winuiKeyMap[VK_RIGHT] = K_RIGHT;
  winuiKeyMap[VK_END] = K_END;
  winuiKeyMap[VK_DOWN] = K_DOWN;
  winuiKeyMap[VK_NEXT] = K_PGDN;
  winuiKeyMap[VK_INSERT] = K_INS;
  winuiKeyMap[VK_DELETE] = K_DEL;
  winuiKeyMap[VK_SPACE] = K_SP;
  winuiKeyMap[VK_TAB] = K_TAB;
  winuiKeyMap[VK_RETURN] = K_CR;
  winuiKeyMap[VK_BACK] = K_BS;

  winuiKeyMap[VK_F1] = K_F1;
  winuiKeyMap[VK_F2] = K_F2;
  winuiKeyMap[VK_F3] = K_F3;
  winuiKeyMap[VK_F4] = K_F4;
  winuiKeyMap[VK_F5] = K_F5;
  winuiKeyMap[VK_F6] = K_F6;
  winuiKeyMap[VK_F7] = K_F7;
  winuiKeyMap[VK_F8] = K_F8;
  winuiKeyMap[VK_F9] = K_F9;
  winuiKeyMap[VK_F10] = K_F10;
  winuiKeyMap[VK_F11] = K_F11;
  winuiKeyMap[VK_F12] = K_F12;

  winuiKeyMap[VK_NUMPAD0] = K_KP_0;
  winuiKeyMap[VK_NUMPAD1] = K_KP_1;
  winuiKeyMap[VK_NUMPAD2] = K_KP_2;
  winuiKeyMap[VK_NUMPAD3] = K_KP_3;
  winuiKeyMap[VK_NUMPAD4] = K_KP_4;
  winuiKeyMap[VK_NUMPAD5] = K_KP_5;
  winuiKeyMap[VK_NUMPAD6] = K_KP_6;
  winuiKeyMap[VK_NUMPAD7] = K_KP_7;
  winuiKeyMap[VK_NUMPAD8] = K_KP_8;
  winuiKeyMap[VK_NUMPAD9] = K_KP_9;
  winuiKeyMap[VK_MULTIPLY] = K_KP_MULT;
  winuiKeyMap[VK_ADD] = K_KP_PLUS;
  winuiKeyMap[VK_SUBTRACT] = K_KP_MINUS;
  winuiKeyMap[VK_DIVIDE] = K_KP_DIV;

  winuiKeyMap['0'] = K_0;
  winuiKeyMap['1'] = K_1;
  winuiKeyMap['2'] = K_2;
  winuiKeyMap['3'] = K_3;
  winuiKeyMap['4'] = K_4;
  winuiKeyMap['5'] = K_5;
  winuiKeyMap['6'] = K_6;
  winuiKeyMap['7'] = K_7;
  winuiKeyMap['8'] = K_8;
  winuiKeyMap['9'] = K_9;

  winuiKeyMap['A'] = K_a;
  winuiKeyMap['B'] = K_b;
  winuiKeyMap['C'] = K_c;
  winuiKeyMap['D'] = K_d;
  winuiKeyMap['E'] = K_e;
  winuiKeyMap['F'] = K_f;
  winuiKeyMap['G'] = K_g;
  winuiKeyMap['H'] = K_h;
  winuiKeyMap['I'] = K_i;
  winuiKeyMap['J'] = K_j;
  winuiKeyMap['K'] = K_k;
  winuiKeyMap['L'] = K_l;
  winuiKeyMap['M'] = K_m;
  winuiKeyMap['N'] = K_n;
  winuiKeyMap['O'] = K_o;
  winuiKeyMap['P'] = K_p;
  winuiKeyMap['Q'] = K_q;
  winuiKeyMap['R'] = K_r;
  winuiKeyMap['S'] = K_s;
  winuiKeyMap['T'] = K_t;
  winuiKeyMap['U'] = K_u;
  winuiKeyMap['V'] = K_v;
  winuiKeyMap['W'] = K_w;
  winuiKeyMap['X'] = K_x;
  winuiKeyMap['Y'] = K_y;
  winuiKeyMap['Z'] = K_z;

  winuiKeyMapShift['A'] = K_A;
  winuiKeyMapShift['B'] = K_B;
  winuiKeyMapShift['C'] = K_C;
  winuiKeyMapShift['D'] = K_D;
  winuiKeyMapShift['E'] = K_E;
  winuiKeyMapShift['F'] = K_F;
  winuiKeyMapShift['G'] = K_G;
  winuiKeyMapShift['H'] = K_H;
  winuiKeyMapShift['I'] = K_I;
  winuiKeyMapShift['J'] = K_J;
  winuiKeyMapShift['K'] = K_K;
  winuiKeyMapShift['L'] = K_L;
  winuiKeyMapShift['M'] = K_M;
  winuiKeyMapShift['N'] = K_N;
  winuiKeyMapShift['O'] = K_O;
  winuiKeyMapShift['P'] = K_P;
  winuiKeyMapShift['Q'] = K_Q;
  winuiKeyMapShift['R'] = K_R;
  winuiKeyMapShift['S'] = K_S;
  winuiKeyMapShift['T'] = K_T;
  winuiKeyMapShift['U'] = K_U;
  winuiKeyMapShift['V'] = K_V;
  winuiKeyMapShift['W'] = K_W;
  winuiKeyMapShift['X'] = K_X;
  winuiKeyMapShift['Y'] = K_Y;
  winuiKeyMapShift['Z'] = K_Z;

  winuiKeyMap[VK_OEM_PLUS] = LOWORD(MapVirtualKeyA(VK_OEM_PLUS, MAPVK_VK_TO_CHAR));
  winuiKeyMap[VK_OEM_COMMA] = LOWORD(MapVirtualKeyA(VK_OEM_COMMA, MAPVK_VK_TO_CHAR));
  winuiKeyMap[VK_OEM_MINUS] = LOWORD(MapVirtualKeyA(VK_OEM_MINUS, MAPVK_VK_TO_CHAR));
  winuiKeyMap[VK_OEM_PERIOD] = LOWORD(MapVirtualKeyA(VK_OEM_PERIOD, MAPVK_VK_TO_CHAR));
  winuiKeyMap[VK_DECIMAL] = K_KP_DECIMAL;
  winuiKeyMap[VK_SEPARATOR] = K_KP_SEP;

  if (!winuiKeyMap[VK_OEM_1]) winuiKeyMap[VK_OEM_1] = LOWORD(MapVirtualKeyA(VK_OEM_1, MAPVK_VK_TO_CHAR));
  if (!winuiKeyMap[VK_OEM_2]) winuiKeyMap[VK_OEM_2] = LOWORD(MapVirtualKeyA(VK_OEM_2, MAPVK_VK_TO_CHAR));
  if (!winuiKeyMap[VK_OEM_3]) winuiKeyMap[VK_OEM_3] = LOWORD(MapVirtualKeyA(VK_OEM_3, MAPVK_VK_TO_CHAR));
  if (!winuiKeyMap[VK_OEM_4]) winuiKeyMap[VK_OEM_4] = LOWORD(MapVirtualKeyA(VK_OEM_4, MAPVK_VK_TO_CHAR));
  if (!winuiKeyMap[VK_OEM_5]) winuiKeyMap[VK_OEM_5] = LOWORD(MapVirtualKeyA(VK_OEM_5, MAPVK_VK_TO_CHAR));
  if (!winuiKeyMap[VK_OEM_6]) winuiKeyMap[VK_OEM_6] = LOWORD(MapVirtualKeyA(VK_OEM_6, MAPVK_VK_TO_CHAR));
  if (!winuiKeyMap[VK_OEM_7]) winuiKeyMap[VK_OEM_7] = LOWORD(MapVirtualKeyA(VK_OEM_7, MAPVK_VK_TO_CHAR));
  if (!winuiKeyMap[VK_OEM_8]) winuiKeyMap[VK_OEM_8] = LOWORD(MapVirtualKeyA(VK_OEM_8, MAPVK_VK_TO_CHAR));
  winuiKeyMap[VK_OEM_102] = LOWORD(MapVirtualKeyA(VK_OEM_102, MAPVK_VK_TO_CHAR));

  winui_key_initialized = 1;
}

IUP_DRV_API int iupwinuiKeyEvent(Ihandle* ih, int wincode, int extended, int press)
{
  int result, code;

  if (!ih->iclass->is_interactive)
    return 1;

  code = iupwinuiKeyDecode(wincode, extended);
  if (code == 0)
    return 1;

  if (!press || iupwinuiKeyIsDispatched(wincode))
    return 1;

  result = iupKeyCallKeyCb(ih, code);
  if (result == IUP_CLOSE)
  {
    IupExitLoop();
    return 1;
  }
  if (result == IUP_IGNORE)
    return 0;

  if (!iupObjectCheck(ih))
    return 1;

  if (ih->iclass->nativetype == IUP_TYPECANVAS)
  {
    result = iupKeyCallKeyPressCb(ih, code, 1);
    if (result == IUP_CLOSE)
    {
      IupExitLoop();
      return 1;
    }
    if (result == IUP_IGNORE)
      return 0;
  }

  if ((GetKeyState(VK_MENU) & 0x8000) && wincode < 128)
  {
    if (iupKeyProcessMnemonic(ih, wincode))
      return 0;
  }

  if (iupKeyProcessNavigation(ih, code, (GetKeyState(VK_SHIFT) & 0x8000)))
    return 0;

  return 1;
}

static int winuiKeyPadCode(int wincode, int extended)
{
  if (wincode == VK_RETURN)
    return extended? K_KP_CR: 0;

  if (extended)
    return 0;

  switch (wincode)
  {
  case VK_HOME:   return K_KP_HOME;
  case VK_LEFT:   return K_KP_LEFT;
  case VK_UP:     return K_KP_UP;
  case VK_RIGHT:  return K_KP_RIGHT;
  case VK_DOWN:   return K_KP_DOWN;
  case VK_PRIOR:  return K_KP_PGUP;
  case VK_NEXT:   return K_KP_PGDN;
  case VK_END:    return K_KP_END;
  case VK_CLEAR:  return K_KP_MIDDLE;
  case VK_INSERT: return K_KP_INS;
  case VK_DELETE: return K_KP_DEL;
  }

  return 0;
}

IUP_DRV_API int iupwinuiKeyIsExtended(int code)
{
  switch (iup_XkeyBase(code))
  {
  case K_HOME:
  case K_LEFT:
  case K_UP:
  case K_RIGHT:
  case K_DOWN:
  case K_PGUP:
  case K_PGDN:
  case K_END:
  case K_INS:
  case K_DEL:
  case K_KP_CR:
  case K_KP_DIV:
  case K_RCTRL:
  case K_RALT:
  case K_NUM:
  case K_Print:
    return 1;
  }

  return 0;
}

IUP_DRV_API int iupwinuiKeyDecode(int keyval, int extended)
{
  int iupcode;
  int has_shift, has_ctrl, has_alt, has_sys;

  winuiKeyInit();

  if (keyval < 0 || keyval > 255)
    return 0;

  has_shift = GetKeyState(VK_SHIFT) & 0x8000;
  has_ctrl = GetKeyState(VK_CONTROL) & 0x8000;
  has_alt = GetKeyState(VK_MENU) & 0x8000;
  has_sys = (GetKeyState(VK_LWIN) & 0x8000) || (GetKeyState(VK_RWIN) & 0x8000);

  iupcode = winuiKeyPadCode(keyval, extended);
  if (!iupcode)
  {
    int cp = iupwinKeyCharFromVirtualKey(keyval);
    if (iupwinKeyIsUnicodeChar(cp))
      iupcode = cp;
  }

  if (iupcode)
    { }
  else if (keyval == VK_SHIFT && (GetKeyState(VK_RSHIFT) & 0x8000))
    iupcode = K_RSHIFT;
  else if (keyval == VK_CONTROL && (GetKeyState(VK_RCONTROL) & 0x8000))
    iupcode = K_RCTRL;
  else if (keyval == VK_MENU && (GetKeyState(VK_RMENU) & 0x8000))
    iupcode = K_RALT;
  else if (has_shift && winuiKeyMapShift[keyval])
    iupcode = winuiKeyMapShift[keyval];
  else
    iupcode = winuiKeyMap[keyval];

  if (!iupcode)
    iupcode = keyval;

  if (has_ctrl || has_alt || has_sys)
  {
    if (iupcode >= K_a && iupcode <= K_z)
      iupcode = iup_toupper(iupcode);
  }

  if (has_shift)
  {
    if ((iupcode < K_exclam || iupcode > K_tilde) || (has_ctrl || has_alt || has_sys))
      iupcode = iup_XkeyShift(iupcode);
  }

  if (has_ctrl)
    iupcode = iup_XkeyCtrl(iupcode);

  if (has_alt)
    iupcode = iup_XkeyAlt(iupcode);

  if (has_sys)
    iupcode = iup_XkeySys(iupcode);

  return iupcode;
}

IUP_DRV_API void iupwinuiButtonKeySetStatus(int modifiers, int button, char* status, int doubleclick)
{
  if (modifiers & MK_SHIFT)
    iupKEY_SETSHIFT(status);

  if (modifiers & MK_CONTROL)
    iupKEY_SETCONTROL(status);

  if (modifiers & MK_LBUTTON)
    iupKEY_SETBUTTON1(status);

  if (modifiers & MK_MBUTTON)
    iupKEY_SETBUTTON2(status);

  if (modifiers & MK_RBUTTON)
    iupKEY_SETBUTTON3(status);

  if (doubleclick)
    iupKEY_SETDOUBLE(status);

  if (GetKeyState(VK_MENU) & 0x8000)
    iupKEY_SETALT(status);

  if ((GetKeyState(VK_LWIN) & 0x8000) || (GetKeyState(VK_RWIN) & 0x8000))
    iupKEY_SETSYS(status);

  if (modifiers & MK_XBUTTON1)
    iupKEY_SETBUTTON4(status);

  if (modifiers & MK_XBUTTON2)
    iupKEY_SETBUTTON5(status);

  (void)button;
}

extern "C" IUP_SDK_API void iupdrvKeyEncode(int key, unsigned int* keyval, unsigned int* state)
{
  int i, iupcode;

  winuiKeyInit();

  iupcode = iup_XkeyBase(key);
  *keyval = 0;
  *state = 0;

  switch (iupcode)
  {
  case K_KP_CR:     iupcode = K_CR; break;
  case K_KP_HOME:   iupcode = K_HOME; break;
  case K_KP_LEFT:   iupcode = K_LEFT; break;
  case K_KP_UP:     iupcode = K_UP; break;
  case K_KP_RIGHT:  iupcode = K_RIGHT; break;
  case K_KP_DOWN:   iupcode = K_DOWN; break;
  case K_KP_PGUP:   iupcode = K_PGUP; break;
  case K_KP_PGDN:   iupcode = K_PGDN; break;
  case K_KP_END:    iupcode = K_END; break;
  case K_KP_MIDDLE: iupcode = K_MIDDLE; break;
  case K_KP_INS:    iupcode = K_INS; break;
  case K_KP_DEL:    iupcode = K_DEL; break;
  }

  if (iupwinKeyIsUnicodeChar(iupcode))
  {
    int shift = 0;
    *keyval = (unsigned int)iupwinKeyCharToVirtualKey(iupcode, &shift);
    if (*keyval)
    {
      if (shift)
        key = iup_XkeyShift(key);
      iupcode = 0;
    }
  }

  for (i = 0; iupcode && i < 256; i++)
  {
    if (winuiKeyMap[i] == iupcode)
    {
      *keyval = i;
      break;
    }
    if (winuiKeyMapShift[i] == iupcode)
    {
      *keyval = i;
      key = iup_XkeyShift(key);
      break;
    }
  }

  if (iup_isShiftXkey(key))
    *state = VK_SHIFT;
  else if (iup_isCtrlXkey(key))
    *state = VK_CONTROL;
  else if (iup_isAltXkey(key))
    *state = VK_MENU;
  else if (iup_isSysXkey(key))
    *state = VK_LWIN;
}
