/** \file
 * \brief Manage keys encoding and decoding.
 *
 * See Copyright Notice in "iup.h"
 */

#include <memory.h>
#include <stdio.h>
#include <string.h>

#include "iup.h"
#include "iupkey.h"
#include "iupcbs.h"

#include "iup_key.h"
#include "iup_str.h"
#include "iup_object.h"
#include "iup_drv.h"
#include "iup_focus.h"
#include "iup_attrib.h"


typedef struct _IkeyMapASCII {
  const char* name;
  unsigned char mod;
} IkeyMapASCII;

static IkeyMapASCII ikey_map_ascii[126-32+1] = {  /* from 32 to 126 (inclusive) */
  {"K_SP",                  0},
  {"K_exclam",              2}, /* NO shift */
  {"K_quotedbl",            2}, /* NO shift */
  {"K_numbersign",          2}, /* NO shift */
  {"K_dollar",              2}, /* NO shift */
  {"K_percent",             2}, /* NO shift */
  {"K_ampersand",           2}, /* NO shift */
  {"K_apostrophe",          2}, /* NO shift */
  {"K_parentleft",          2}, /* NO shift */
  {"K_parentright",         2}, /* NO shift */
  {"K_asterisk",            0}, /* when in the numeric keypad have all the modifiers */
  {"K_plus",                0},
  {"K_comma",               0},
  {"K_minus",               0},
  {"K_period",              0},
  {"K_slash",               0},
  {"K_0",                   2}, /* NO shift */
  {"K_1",                   2}, /* NO shift */
  {"K_2",                   2}, /* NO shift */
  {"K_3",                   2}, /* NO shift */
  {"K_4",                   2}, /* NO shift */
  {"K_5",                   2}, /* NO shift */
  {"K_6",                   2}, /* NO shift */
  {"K_7",                   2}, /* NO shift */
  {"K_8",                   2}, /* NO shift */
  {"K_9",                   2}, /* NO shift */
  {"K_colon",               2}, /* NO shift */
  {"K_semicolon",           2}, /* NO shift */
  {"K_less",                2}, /* NO shift */
  {"K_equal",               2}, /* NO shift */
  {"K_greater",             2}, /* NO shift */
  {"K_question",            2}, /* NO shift */
  {"K_at",                  2}, /* NO shift */
  {"K_A",                   2}, /* NO shift */
  {"K_B",                   2}, /* NO shift */
  {"K_C",                   2}, /* NO shift */
  {"K_D",                   2}, /* NO shift */
  {"K_E",                   2}, /* NO shift */
  {"K_F",                   2}, /* NO shift */
  {"K_G",                   2}, /* NO shift */
  {"K_H",                   2}, /* NO shift */
  {"K_I",                   2}, /* NO shift */
  {"K_J",                   2}, /* NO shift */
  {"K_K",                   2}, /* NO shift */
  {"K_L",                   2}, /* NO shift */
  {"K_M",                   2}, /* NO shift */
  {"K_N",                   2}, /* NO shift */
  {"K_O",                   2}, /* NO shift */
  {"K_P",                   2}, /* NO shift */
  {"K_Q",                   2}, /* NO shift */
  {"K_R",                   2}, /* NO shift */
  {"K_S",                   2}, /* NO shift */
  {"K_T",                   2}, /* NO shift */
  {"K_U",                   2}, /* NO shift */
  {"K_V",                   2}, /* NO shift */
  {"K_W",                   2}, /* NO shift */
  {"K_X",                   2}, /* NO shift */
  {"K_Y",                   2}, /* NO shift */
  {"K_Z",                   2}, /* NO shift */
  {"K_bracketleft",         2}, /* NO shift */
  {"K_backslash",           2}, /* NO shift */
  {"K_bracketright",        2}, /* NO shift */
  {"K_circum",              2}, /* NO shift */
  {"K_underscore",          2}, /* NO shift */
  {"K_grave",               2}, /* NO shift */
  {"K_a",                   1}, /* NO shift,ctrl,alt,sys */
  {"K_b",                   1}, /* NO shift,ctrl,alt,sys */
  {"K_c",                   1}, /* NO shift,ctrl,alt,sys */
  {"K_d",                   1}, /* NO shift,ctrl,alt,sys */
  {"K_e",                   1}, /* NO shift,ctrl,alt,sys */
  {"K_f",                   1}, /* NO shift,ctrl,alt,sys */
  {"K_g",                   1}, /* NO shift,ctrl,alt,sys */
  {"K_h",                   1}, /* NO shift,ctrl,alt,sys */
  {"K_i",                   1}, /* NO shift,ctrl,alt,sys */
  {"K_j",                   1}, /* NO shift,ctrl,alt,sys */
  {"K_k",                   1}, /* NO shift,ctrl,alt,sys */
  {"K_l",                   1}, /* NO shift,ctrl,alt,sys */
  {"K_m",                   1}, /* NO shift,ctrl,alt,sys */
  {"K_n",                   1}, /* NO shift,ctrl,alt,sys */
  {"K_o",                   1}, /* NO shift,ctrl,alt,sys */
  {"K_p",                   1}, /* NO shift,ctrl,alt,sys */
  {"K_q",                   1}, /* NO shift,ctrl,alt,sys */
  {"K_r",                   1}, /* NO shift,ctrl,alt,sys */
  {"K_s",                   1}, /* NO shift,ctrl,alt,sys */
  {"K_t",                   1}, /* NO shift,ctrl,alt,sys */
  {"K_u",                   1}, /* NO shift,ctrl,alt,sys */
  {"K_v",                   1}, /* NO shift,ctrl,alt,sys */
  {"K_w",                   1}, /* NO shift,ctrl,alt,sys */
  {"K_x",                   1}, /* NO shift,ctrl,alt,sys */
  {"K_y",                   1}, /* NO shift,ctrl,alt,sys */
  {"K_z",                   1}, /* NO shift,ctrl,alt,sys */
  {"K_braceleft",           2}, /* NO shift */
  {"K_bar",                 2}, /* NO shift */
  {"K_braceright",          2}, /* NO shift */
  {"K_tilde",               2}, /* NO shift */
};

static const char* ikey_map_ext[256];

void iupKeyInit(void)
{
  memset((void*)ikey_map_ext, 0, 256*sizeof(char*));

  ikey_map_ext[0x0B] = "K_MIDDLE";
  ikey_map_ext[0x13] = "K_PAUSE";
  ikey_map_ext[0x14] = "K_SCROLL";
  ikey_map_ext[0x1B] = "K_ESC";
  ikey_map_ext[0x50] = "K_HOME";
  ikey_map_ext[0x51] = "K_LEFT";
  ikey_map_ext[0x52] = "K_UP";
  ikey_map_ext[0x53] = "K_RIGHT";
  ikey_map_ext[0x54] = "K_DOWN";
  ikey_map_ext[0x55] = "K_PGUP";
  ikey_map_ext[0x56] = "K_PGDN";
  ikey_map_ext[0x57] = "K_END";
  ikey_map_ext[0x8D] = "K_KP_CR";
  ikey_map_ext[0x95] = "K_KP_HOME";
  ikey_map_ext[0x96] = "K_KP_LEFT";
  ikey_map_ext[0x97] = "K_KP_UP";
  ikey_map_ext[0x98] = "K_KP_RIGHT";
  ikey_map_ext[0x99] = "K_KP_DOWN";
  ikey_map_ext[0x9A] = "K_KP_PGUP";
  ikey_map_ext[0x9B] = "K_KP_PGDN";
  ikey_map_ext[0x9C] = "K_KP_END";
  ikey_map_ext[0x9D] = "K_KP_MIDDLE";
  ikey_map_ext[0x9E] = "K_KP_INS";
  ikey_map_ext[0x9F] = "K_KP_DEL";
  ikey_map_ext[0xAA] = "K_KP_MULT";
  ikey_map_ext[0xAB] = "K_KP_PLUS";
  ikey_map_ext[0xAC] = "K_KP_SEP";
  ikey_map_ext[0xAD] = "K_KP_MINUS";
  ikey_map_ext[0xAE] = "K_KP_DECIMAL";
  ikey_map_ext[0xAF] = "K_KP_DIV";
  ikey_map_ext[0xB0] = "K_KP_0";
  ikey_map_ext[0xB1] = "K_KP_1";
  ikey_map_ext[0xB2] = "K_KP_2";
  ikey_map_ext[0xB3] = "K_KP_3";
  ikey_map_ext[0xB4] = "K_KP_4";
  ikey_map_ext[0xB5] = "K_KP_5";
  ikey_map_ext[0xB6] = "K_KP_6";
  ikey_map_ext[0xB7] = "K_KP_7";
  ikey_map_ext[0xB8] = "K_KP_8";
  ikey_map_ext[0xB9] = "K_KP_9";
  ikey_map_ext[0xBD] = "K_KP_EQUAL";
  ikey_map_ext[0x61] = "K_Print";
  ikey_map_ext[0x63] = "K_INS";
  ikey_map_ext[0x67] = "K_Menu";
  ikey_map_ext[0x7F] = "K_NUM";

  ikey_map_ext[0xBE] = "K_F1";
  ikey_map_ext[0xBF] = "K_F2";
  ikey_map_ext[0xC0] = "K_F3";
  ikey_map_ext[0xC1] = "K_F4";
  ikey_map_ext[0xC2] = "K_F5";
  ikey_map_ext[0xC3] = "K_F6";
  ikey_map_ext[0xC4] = "K_F7";
  ikey_map_ext[0xC5] = "K_F8";
  ikey_map_ext[0xC6] = "K_F9";
  ikey_map_ext[0xC7] = "K_F10";
  ikey_map_ext[0xC8] = "K_F11";
  ikey_map_ext[0xC9] = "K_F12";

  ikey_map_ext[0xE1] = "K_LSHIFT";
  ikey_map_ext[0xE2] = "K_RSHIFT";
  ikey_map_ext[0xE3] = "K_LCTRL";
  ikey_map_ext[0xE4] = "K_RCTRL";
  ikey_map_ext[0xE5] = "K_CAPS";
  ikey_map_ext[0xE9] = "K_LALT";
  ikey_map_ext[0xEA] = "K_RALT";
  ikey_map_ext[0xEB] = "K_LSUPER";
  ikey_map_ext[0xEC] = "K_RSUPER";

  ikey_map_ext[0xFF] = "K_DEL";
}

static const char* iKeyBaseCodeToName(int code, unsigned char* mod)
{
  *mod = 0;  /* all modifiers */
  if (code == K_BS)
    return "K_BS";
  if (code == K_TAB)
    return "K_TAB";
  if (code == K_CR)
    return "K_CR";
  if (code < 32 || code==127)
    return NULL;
  if (code <= 126)
  {
    *mod = ikey_map_ascii[code-32].mod;
    return ikey_map_ascii[code-32].name;
  }
  if (code <= 0xFFFF && ((0xFF00&code) == 0xFF00))
  {
    if (ikey_map_ext[0x00FF&code])
    {
      if ((code >= K_LSHIFT && code <= K_RSUPER) ||
           code == K_NUM || code == K_SCROLL)
        *mod = 1;  /* NO shift,ctrl,alt,sys */
      return ikey_map_ext[0x00FF&code];
    }
  }
  if (code == K_ccedilla)
  {
    *mod = 1; /* NO shift,ctrl,alt,sys */
    return "K_ccedilla";
  }
  if (code == K_Ccedilla)
  {
    *mod = 2; /* NO shift */
    return "K_Ccedilla";
  }
  if (code == K_acute)
  {
    *mod = 1; /* NO shift,ctrl,alt,sys */
    return "K_acute";
  }
  if (code == K_diaeresis)
  {
    *mod = 1; /* NO shift,ctrl,alt,sys */
    return "K_diaeresis";
  }
  return NULL;
}

#define iStrUpper(_c)  (((_c) >= 'a' && (_c) <= 'z')? ((_c) - 'a') + 'A': (_c))

#define iKeyMakeXName(_name, _prefix, _base_name) \
{                                                 \
  iupStrCopyN(_name, sizeof(_name), _prefix);     \
  (_name)[3] = iStrUpper((_base_name)[2]);            \
  iupStrCopyN((_name)+4, sizeof(_name)-4, (_base_name)+3); \
}

#define iKeyReturnXName(_prefix, _base_name) \
{                                            \
  static char name[30];                      \
  iKeyMakeXName(name, _prefix, _base_name);  \
  return name;                               \
}

IUP_SDK_API char* iupKeyCodeToName(int code)
{
  unsigned char mod = 0;
  const char* base_name;

  base_name = iKeyBaseCodeToName(iup_XkeyBase(code), &mod);
  if (!base_name)
  {
    static char code_name[30];
    snprintf(code_name, sizeof(code_name), "K_0x%X", iup_XkeyBase(code));
    base_name = code_name;
  }

  if (iup_XkeyBase(code)==code)  /* no modifiers */
    return (char*)base_name;

  if (iup_isShiftXkey(code) && mod==0)
    iKeyReturnXName("K_s", base_name);

  if (mod==1)
    return (char*)base_name;

  if (iup_isCtrlXkey(code))
    iKeyReturnXName("K_c", base_name);
  if (iup_isAltXkey(code))
    iKeyReturnXName("K_m", base_name);
  if (iup_isSysXkey(code))
    iKeyReturnXName("K_y", base_name);

  return (char*)base_name;
}

static int iKeyDescriptionKey(const char* name)
{
  static const struct { const char* name; int code; } keys[] = {
    { "Esc", K_ESC }, { "Tab", K_TAB }, { "Space", K_SP }, { "Enter", K_CR }, { "Backspace", K_BS },
    { "Del", K_DEL }, { "Ins", K_INS }, { "Home", K_HOME }, { "End", K_END }, { "PgUp", K_PGUP },
    { "PgDn", K_PGDN }, { "Left", K_LEFT }, { "Right", K_RIGHT }, { "Up", K_UP }, { "Down", K_DOWN } };
  int i, fn;

  if (name[0] > K_SP && name[0] < 127 && !name[1])
    return name[0];

  if ((name[0] == 'F' || name[0] == 'f') && iupStrToInt(name + 1, &fn) && fn >= 1 && fn <= 20)
    return K_F1 + (fn - 1);

  for (i = 0; i < (int)(sizeof(keys) / sizeof(keys[0])); i++)
  {
    if (iupStrEqualNoCase(name, keys[i].name))
      return keys[i].code;
  }

  return 0;
}

IUP_SDK_API int iupKeyDescriptionToCode(const char* desc)
{
  const char* p = desc;
  int code, ctrl = 0, shift = 0, alt = 0, sys = 0;

  if (!p)
    return 0;

  for (;;)
  {
    char token[16];
    const char* plus = strchr(p, '+');
    int len = plus ? (int)(plus - p) : 0;

    if (!plus || !plus[1])
      break;
    if (len <= 0 || len >= (int)sizeof(token))
      return 0;
    memcpy(token, p, len);
    token[len] = 0;

    if (iupStrEqualNoCase(token, "Ctrl")) ctrl = 1;
    else if (iupStrEqualNoCase(token, "Shift")) shift = 1;
    else if (iupStrEqualNoCase(token, "Alt")) alt = 1;
    else if (iupStrEqualNoCase(token, "Sys")) sys = 1;
    else return 0;

    p = plus + 1;
  }

  code = iKeyDescriptionKey(p);
  if (!code || (code < 127 && !(ctrl || shift || alt || sys)))
    return 0;

  if ((code >= K_a && code <= K_z) || (code >= K_A && code <= K_Z))
  {
    code = (ctrl || shift || alt || sys) ? iup_toupper(code) : iup_tolower(code);
    if (shift && (ctrl || alt || sys))
      code = iup_XkeyShift(code);
  }
  else if (shift)
    code = iup_XkeyShift(code);

  if (ctrl) code = iup_XkeyCtrl(code);
  if (alt) code = iup_XkeyAlt(code);
  if (sys) code = iup_XkeySys(code);
  return code;
}

IUP_SDK_API int iupKeyCallKeyCb(Ihandle* ih, int code)
{
  char* name = iupKeyCodeToName(code);
  for (; ih; ih = ih->parent)
  {
    IFni cb = NULL;
    if (name)
      cb = (IFni)IupGetCallback(ih, name);
    if (!cb)
      cb = (IFni)IupGetCallback(ih, "K_ANY");

    if (cb)
    {
      int ret = cb(ih, code);
      if (ret != IUP_CONTINUE)
        return ret;
    }
  }
  return IUP_DEFAULT;
}

IUP_SDK_API int iupKeyCallKeyPressCb(Ihandle* ih, int code, int press)
{
  IFnii cb = (IFnii)IupGetCallback(ih, "KEYPRESS_CB");
  if (cb) return cb(ih, code, press);
  return IUP_DEFAULT;
}

static int ikey_scancode = 0;

IUP_SDK_API void iupKeySetScanCode(int scancode)
{
  ikey_scancode = scancode;
}

IUP_SDK_API int iupKeyGetScanCode(void)
{
  return ikey_scancode;
}

IUP_SDK_API int iupKeyScanCodeFromEvdev(int code)
{
  if (code > 0 && code <= 88)
    return code;  /* evdev codes 1 to 88 are the XT set 1 codes */

  switch (code)
  {
  case 89: return 0x73;     /* RO */
  case 92: return 0x79;     /* HENKAN */
  case 93: return 0x70;     /* KATAKANAHIRAGANA */
  case 94: return 0x7B;     /* MUHENKAN */
  case 96: return 0xE01C;   /* KPENTER */
  case 97: return 0xE01D;   /* RIGHTCTRL */
  case 98: return 0xE035;   /* KPSLASH */
  case 99: return 0xE037;   /* SYSRQ */
  case 100: return 0xE038;  /* RIGHTALT */
  case 102: return 0xE047;  /* HOME */
  case 103: return 0xE048;  /* UP */
  case 104: return 0xE049;  /* PAGEUP */
  case 105: return 0xE04B;  /* LEFT */
  case 106: return 0xE04D;  /* RIGHT */
  case 107: return 0xE04F;  /* END */
  case 108: return 0xE050;  /* DOWN */
  case 109: return 0xE051;  /* PAGEDOWN */
  case 110: return 0xE052;  /* INSERT */
  case 111: return 0xE053;  /* DELETE */
  case 113: return 0xE020;  /* MUTE */
  case 114: return 0xE02E;  /* VOLUMEDOWN */
  case 115: return 0xE030;  /* VOLUMEUP */
  case 116: return 0xE05E;  /* POWER */
  case 117: return 0x59;    /* KPEQUAL */
  case 119: return 0xE046;  /* PAUSE */
  case 121: return 0x7E;    /* KPCOMMA */
  case 124: return 0x7D;    /* YEN */
  case 125: return 0xE05B;  /* LEFTMETA */
  case 126: return 0xE05C;  /* RIGHTMETA */
  case 127: return 0xE05D;  /* COMPOSE */
  default: break;
  }

  if (code >= 183 && code <= 193)
    return 0x64 + (code - 183);  /* F13 to F23 */
  if (code == 194)
    return 0x76;  /* F24 */
  return 0;
}

IUP_SDK_API int iupKeyScanCodeFromMac(int code)
{
  static const unsigned short map[128] = {
    0x1E, 0x1F, 0x20, 0x21, 0x23, 0x22, 0x2C, 0x2D, 0x2E, 0x2F, 0x56, 0x30, 0x10, 0x11, 0x12, 0x13,
    0x15, 0x14, 0x02, 0x03, 0x04, 0x05, 0x07, 0x06, 0x0D, 0x0A, 0x08, 0x0C, 0x09, 0x0B, 0x1B, 0x18,
    0x16, 0x1A, 0x17, 0x19, 0x1C, 0x26, 0x24, 0x28, 0x25, 0x27, 0x2B, 0x33, 0x35, 0x31, 0x32, 0x34,
    0x0F, 0x39, 0x29, 0x0E, 0, 0x01, 0xE05C, 0xE05B, 0x2A, 0x3A, 0x38, 0x1D, 0x36, 0xE038, 0xE01D, 0,
    0x68, 0x53, 0, 0x37, 0, 0x4E, 0, 0x45, 0xE030, 0xE02E, 0xE020, 0xE035, 0xE01C, 0, 0x4A, 0x69,
    0x6A, 0x59, 0x52, 0x4F, 0x50, 0x51, 0x4B, 0x4C, 0x4D, 0x47, 0x6B, 0x48, 0x49, 0x7D, 0x73, 0x7E,
    0x3F, 0x40, 0x41, 0x3D, 0x42, 0x43, 0x7B, 0x57, 0x70, 0x64, 0x67, 0x65, 0, 0x44, 0xE05D, 0x58,
    0, 0x66, 0xE052, 0xE047, 0xE049, 0xE053, 0x3E, 0xE04F, 0x3C, 0xE051, 0x3B, 0xE04B, 0xE04D, 0xE050, 0xE048, 0
  };
  if (code < 0 || code >= 128)
    return 0;
  return map[code];
}

IUP_SDK_API int iupKeyScanCodeFromHid(int usage)
{
  static const unsigned short map[0xE8] = {
    0, 0, 0, 0, 0x1E, 0x30, 0x2E, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26,
    0x32, 0x31, 0x18, 0x19, 0x10, 0x13, 0x1F, 0x14, 0x16, 0x2F, 0x11, 0x2D, 0x15, 0x2C, 0x02, 0x03,
    0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x1C, 0x01, 0x0E, 0x0F, 0x39, 0x0C, 0x0D, 0x1A,
    0x1B, 0x2B, 0x2B, 0x27, 0x28, 0x29, 0x33, 0x34, 0x35, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E, 0x3F, 0x40,
    0x41, 0x42, 0x43, 0x44, 0x57, 0x58, 0xE037, 0x46, 0xE046, 0xE052, 0xE047, 0xE049, 0xE053, 0xE04F, 0xE051, 0xE04D,
    0xE04B, 0xE050, 0xE048, 0x45, 0xE035, 0x37, 0x4A, 0x4E, 0xE01C, 0x4F, 0x50, 0x51, 0x4B, 0x4C, 0x4D, 0x47,
    0x48, 0x49, 0x52, 0x53, 0x56, 0xE05D, 0xE05E, 0x59, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6A, 0x6B,
    0x6C, 0x6D, 0x6E, 0x76, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xE020,
    0xE030, 0xE02E, 0, 0, 0, 0x7E, 0, 0x73, 0x70, 0x7D, 0x79, 0x7B, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0x1D, 0x2A, 0x38, 0xE05B, 0xE01D, 0x36, 0xE038, 0xE05C
  };
  if (usage < 0 || usage >= 0xE8)
    return 0;
  return map[usage];
}

IUP_SDK_API int iupKeyScanCodeFromWin(int scancode, int extended)
{
  scancode &= 0xFF;
  if (scancode == 0x45)
    return extended ? 0x45 : 0xE046;
  return extended ? 0xE000 | scancode : scancode;
}

IUP_SDK_API int iupKeyCallTextInputCb(Ihandle* ih, const char* value)
{
  IFns cb = (IFns)IupGetCallback(ih, "TEXTINPUT_CB");
  if (cb)
    return cb(ih, (char*)value);
  return IUP_DEFAULT;
}

static void iupKeyActivate(Ihandle* ih)
{
  if (ih->handle && iupdrvIsActive(ih))
    iupdrvActivate(ih);
}

static void iupSetFontSizeChildren(Ihandle* ih, int inc)
{
  /* if FONT is set at a child,
     then it will not inherit the value set at the dialog.
     Must be manually increased or decreased. */
  Ihandle* child = ih->firstchild;
  while (child)
  {
    if (child->iclass->childtype == IUP_CHILDNONE &&  /* only for non-containers */
        iupTableGet(child->attrib, "FONT"))  /* FONT must be defined */
    {
      int new_size;
      int size = IupGetInt(child, "FONTSIZE");

      if (inc)
      {
        new_size = (size * 11) / 10; /* 10% increase */
        if (new_size == size) new_size++;
        inc = 1;
      }
      else
      {
        new_size = (size * 9) / 10; /* 10% decrease */
        if (new_size == size) new_size--;
        inc = 0;
      }

      IupSetInt(child, "FONTSIZE", new_size);
    }

    iupSetFontSizeChildren(child, inc);

    child = child->brother;
  }
}

IUP_SDK_API int iupKeyProcessNavigation(Ihandle* ih, int code, int shift)
{
  /* this is called after K_ANY is processed,
     so the user may change its behavior */

  if (iup_XkeyBase(code) == K_TAB && iup_isCtrlXkey(code))
  {
    int is_multiline = iupAttribGetInt(ih, "_IUP_MULTILINE_TEXT");
    if (is_multiline)
    {
      if (shift || iup_isShiftXkey(code))
        IupPreviousField(ih);
      else
        IupNextField(ih);
      return 1;
    }
  }
  else if (code == K_TAB || code == K_sTAB)
  {
    int is_multiline = iupAttribGetInt(ih, "_IUP_MULTILINE_TEXT");
    if (!is_multiline)
    {
      if (code == K_sTAB || shift)
        IupPreviousField(ih);
      else
        IupNextField(ih);
      return 1;
    }
  }
  else if (code == K_UP || code == K_DOWN)
  {
    int is_button = (IupClassMatch(ih, "button") ||
                     IupClassMatch(ih, "flatbutton") ||
                     IupClassMatch(ih, "toggle"));
    if (is_button)
    {
      if (code == K_UP)
        iupFocusPrevious(ih);
      else
        iupFocusNext(ih);
      return 1;
    }
  }
  else if (code==K_ESC)
  {
    Ihandle* elem = ih;
    Ihandle* bt;

    for (; elem; elem = elem->parent)
    {
      if (IupClassMatch(elem, "popover") && iupAttribGetBoolean(elem, "AUTOHIDE") && IupGetInt(elem, "VISIBLE"))
      {
        IupSetAttribute(elem, "VISIBLE", "NO");
        return 1;
      }
    }

    bt = IupGetAttributeHandle(IupGetDialog(ih), "DEFAULTESC");
    if (iupObjectCheck(bt) && (IupClassMatch(bt, "button") || IupClassMatch(bt, "flatbutton")))
    {
      iupKeyActivate(bt);
      return 1;
    }
  }
  else if (code==K_CR || code==K_cCR)
  {
    int is_multiline = iupAttribGetInt(ih, "_IUP_MULTILINE_TEXT");
    /* when in a multiline accept Ctrl+Enter */
    /* when in a button does nothing because must activate the button itself. */
    if (((code == K_CR && !is_multiline) || (code == K_cCR && is_multiline)) && !(IupClassMatch(ih, "button") || IupClassMatch(ih, "flatbutton")))
    {
      Ihandle* bt = IupGetAttributeHandle(IupGetDialog(ih), "DEFAULTENTER");
      if (iupObjectCheck(bt) && (IupClassMatch(bt, "button") || IupClassMatch(bt, "flatbutton")))
      {
        iupKeyActivate(bt);
        return 1;
      }
    }
  }
  else if (iup_isCtrlXkey(code) && (iup_XkeyBase(code) == K_plus || iup_XkeyBase(code) == K_minus || iup_XkeyBase(code) == K_equal))
  {
    /* Ctrl+'+' */
    if (iupStrBoolean(IupGetGlobal("GLOBALLAYOUTRESIZEKEY")))
    {
      int new_size;
      Ihandle* dialog = IupGetDialog(ih);
      int size = IupGetInt(dialog, "FONTSIZE");
      int inc;

      if (iup_XkeyBase(code) == K_plus || iup_XkeyBase(code) == K_equal)
      {
        new_size = (size * 11) / 10; /* 10% increase */
        if (new_size == size) new_size++;
        inc = 1;
      }
      else
      {
        new_size = (size * 9) / 10; /* 10% decrease */
        if (new_size == size) new_size--;
        inc = 0;
      }

      IupSetInt(dialog, "FONTSIZE", new_size);
      iupSetFontSizeChildren(dialog, inc);

      IupRefresh(ih);
    }
  }

  return 0;
}

static int iKeyMnemonicIsVisible(Ihandle* ih)
{
  if (ih->iclass->nativetype != IUP_TYPEVOID && ih->handle)
    return IupGetInt(ih, "VISIBLE");
  return !iupStrFalse(iupAttribGet(ih, "VISIBLE"));
}

static int iKeyMnemonicIsShown(Ihandle* ih, Ihandle* dialog)
{
  for (; ih && ih != dialog; ih = ih->parent)
  {
    if (!iKeyMnemonicIsVisible(ih))
      return 0;

    if (ih->parent && IupClassMatch(ih->parent, "tabs") &&
        (Ihandle*)IupGetAttribute(ih->parent, "VALUE_HANDLE") != ih)
      return 0;
  }
  return 1;
}

static int iKeyMnemonicMatch(Ihandle* ih, const char* attrib, int code)
{
  int mnemonic = 0;

  if (iupAttribGet(ih, attrib))
    return 1;

  iupStrToInt(iupAttribGet(ih, "_IUP_MNEMONIC"), &mnemonic);
  return mnemonic == code;
}

static Ihandle* iKeyFindMnemonic(Ihandle* dialog, Ihandle* ih, const char* attrib, int code)
{
  Ihandle* child;

  for (child = ih->firstchild; child; child = child->brother)
  {
    Ihandle* found;

    if (iKeyMnemonicMatch(child, attrib, code) && IupGetInt(child, "ACTIVE") && iKeyMnemonicIsShown(child, dialog))
      return child;

    found = iKeyFindMnemonic(dialog, child, attrib, code);
    if (found)
      return found;
  }

  return NULL;
}

IUP_SDK_API int iupKeyProcessMnemonic(Ihandle* ih, int code)
{
  Ihandle* ih_mnemonic, *dialog = IupGetDialog(ih);
  char attrib[16] = "_IUP_MNEMONIC_ ";

  if (!dialog)
    return 0;

  code = iup_toupper(code);
  attrib[14] = (char)code;

  ih_mnemonic = iKeyFindMnemonic(dialog, dialog, attrib, code);
  if (ih_mnemonic)
  {
    if (IupClassMatch(ih_mnemonic, "label"))
    {
      Ihandle* ih_next = iupFocusNextInteractive(ih_mnemonic);
      if (ih_next)
      {
        if (IupClassMatch(ih_next, "button") ||
            IupClassMatch(ih_next, "flatbutton") ||
            IupClassMatch(ih_next, "toggle"))
          iupKeyActivate(ih_next);
        else
          IupSetFocus(ih_next);
      }
    }
    else if (IupClassMatch(ih_mnemonic, "tabs"))
      IupSetAttribute(ih_mnemonic, "VALUEPOS", iupAttribGet(ih_mnemonic, attrib));
    else /* button or toggle */
      iupKeyActivate(ih_mnemonic);

    return 1;
  }

  return 0;
}

IUP_SDK_API void iupKeySetMnemonic(Ihandle* ih, int code, int pos)
{
  code = iup_toupper(code);

  if (IupClassMatch(ih, "tabs"))
  {
    char attrib[16] = "_IUP_MNEMONIC_ ";
    int c;

    for (c = 33; c < 127; c++)
    {
      int old_pos = -1;
      attrib[14] = (char)c;
      if (iupStrToInt(iupAttribGet(ih, attrib), &old_pos) && old_pos == pos)
        iupAttribSet(ih, attrib, NULL);
    }

    if (code)
    {
      attrib[14] = (char)code;
      iupAttribSetInt(ih, attrib, pos);
    }
  }
  else if (code)
    iupAttribSetInt(ih, "_IUP_MNEMONIC", code);
  else
    iupAttribSet(ih, "_IUP_MNEMONIC", NULL);
}
