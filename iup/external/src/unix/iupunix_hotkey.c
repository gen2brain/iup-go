/** \file
 * \brief X11 system-wide hot keys, shared by the X11 drivers
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdlib.h>
#include <dlfcn.h>

#include "iup.h"
#include "iupkey.h"

#include "iup_drv.h"

#include "iupunix_hotkey.h"


#define IUNIX_HOTKEY_MAX 64


typedef int (*IunixXErrorHandler)(void*, void*);

static void* iunix_hotkey_x11 = NULL;
static int (*iunix_XGrabKey)(void*, int, unsigned int, unsigned long, int, int, int) = NULL;
static int (*iunix_XUngrabKey)(void*, int, unsigned int, unsigned long) = NULL;
static unsigned char (*iunix_XKeysymToKeycode)(void*, unsigned long) = NULL;
static int (*iunix_XSync)(void*, int) = NULL;
static IunixXErrorHandler (*iunix_XSetErrorHandler)(IunixXErrorHandler) = NULL;
static unsigned long (*iunix_XDefaultRootWindow)(void*) = NULL;

static struct
{
  unsigned int keycode;
  unsigned int mods;
  int key;
} iunix_hotkeys[IUNIX_HOTKEY_MAX];
static int iunix_hotkey_count = 0;
static int iunix_hotkey_error = 0;

static const unsigned int iunix_lock_variants[4] = { 0, IUNIX_LOCKMASK, IUNIX_MOD2MASK, IUNIX_LOCKMASK | IUNIX_MOD2MASK };

static int iunixHotKeyOpen(void)
{
  if (iunix_hotkey_x11)
    return 1;

  iunix_hotkey_x11 = dlopen("libX11.so.6", RTLD_LAZY | RTLD_LOCAL);
  if (!iunix_hotkey_x11)
    iunix_hotkey_x11 = dlopen("libX11.so", RTLD_LAZY | RTLD_LOCAL);
  if (!iunix_hotkey_x11)
    return 0;

  iunix_XGrabKey = (int (*)(void*, int, unsigned int, unsigned long, int, int, int))dlsym(iunix_hotkey_x11, "XGrabKey");
  iunix_XUngrabKey = (int (*)(void*, int, unsigned int, unsigned long))dlsym(iunix_hotkey_x11, "XUngrabKey");
  iunix_XKeysymToKeycode = (unsigned char (*)(void*, unsigned long))dlsym(iunix_hotkey_x11, "XKeysymToKeycode");
  iunix_XSync = (int (*)(void*, int))dlsym(iunix_hotkey_x11, "XSync");
  iunix_XSetErrorHandler = (IunixXErrorHandler (*)(IunixXErrorHandler))dlsym(iunix_hotkey_x11, "XSetErrorHandler");
  iunix_XDefaultRootWindow = (unsigned long (*)(void*))dlsym(iunix_hotkey_x11, "XDefaultRootWindow");

  if (!iunix_XGrabKey || !iunix_XUngrabKey || !iunix_XKeysymToKeycode || !iunix_XSync || !iunix_XSetErrorHandler || !iunix_XDefaultRootWindow)
  {
    dlclose(iunix_hotkey_x11);
    iunix_hotkey_x11 = NULL;
    return 0;
  }
  return 1;
}

static unsigned long iunixHotKeySym(int base)
{
  static const struct { int code; unsigned long sym; } keys[] = {
    { K_ESC, 0xff1b }, { K_TAB, 0xff09 }, { K_SP, 0x20 }, { K_CR, 0xff0d }, { K_BS, 0xff08 },
    { K_DEL, 0xffff }, { K_INS, 0xff63 }, { K_HOME, 0xff50 }, { K_END, 0xff57 }, { K_PGUP, 0xff55 },
    { K_PGDN, 0xff56 }, { K_LEFT, 0xff51 }, { K_RIGHT, 0xff53 }, { K_UP, 0xff52 }, { K_DOWN, 0xff54 } };
  int i;

  if (base >= K_F1 && base <= K_F20)
    return 0xffbe + (base - K_F1);

  for (i = 0; i < (int)(sizeof(keys) / sizeof(keys[0])); i++)
  {
    if (keys[i].code == base)
      return keys[i].sym;
  }

  if (base >= 'A' && base <= 'Z')
    return (unsigned long)(base - 'A' + 'a');
  if (base > K_SP && base < 127)
    return (unsigned long)base;

  return 0;
}

static int iunixHotKeyErrorHandler(void* display, void* error)
{
  (void)display;
  (void)error;
  iunix_hotkey_error = 1;
  return 0;
}

int iupUnixHotKeyGrab(void* display, unsigned long root, int key)
{
  unsigned long sym = iunixHotKeySym(iup_XkeyBase(key));
  unsigned int keycode, mods = 0;
  IunixXErrorHandler old_handler;
  int i;

  if (!display || !sym || iunix_hotkey_count >= IUNIX_HOTKEY_MAX || !iunixHotKeyOpen())
    return 0;

  keycode = iunix_XKeysymToKeycode(display, sym);
  if (!keycode)
    return 0;

  if (!root)
    root = iunix_XDefaultRootWindow(display);

  if (iup_isCtrlXkey(key)) mods |= IUNIX_CONTROLMASK;
  if (iup_isAltXkey(key)) mods |= IUNIX_MOD1MASK;
  if (iup_isShiftXkey(key)) mods |= IUNIX_SHIFTMASK;
  if (iup_isSysXkey(key)) mods |= IUNIX_MOD4MASK;

  iunix_XSync(display, 0);
  iunix_hotkey_error = 0;
  old_handler = iunix_XSetErrorHandler(iunixHotKeyErrorHandler);
  for (i = 0; i < 4; i++)
    iunix_XGrabKey(display, (int)keycode, mods | iunix_lock_variants[i], root, 1, 1, 1);
  iunix_XSync(display, 0);
  iunix_XSetErrorHandler(old_handler);

  if (iunix_hotkey_error)
  {
    for (i = 0; i < 4; i++)
      iunix_XUngrabKey(display, (int)keycode, mods | iunix_lock_variants[i], root);
    iunix_XSync(display, 0);
    return 0;
  }

  iunix_hotkeys[iunix_hotkey_count].keycode = keycode;
  iunix_hotkeys[iunix_hotkey_count].mods = mods;
  iunix_hotkeys[iunix_hotkey_count].key = key;
  iunix_hotkey_count++;
  return 1;
}

void iupUnixHotKeyUngrabAll(void* display, unsigned long root)
{
  int h, i;

  if (display && iunix_hotkey_x11)
  {
    if (!root)
      root = iunix_XDefaultRootWindow(display);
    for (h = 0; h < iunix_hotkey_count; h++)
    {
      for (i = 0; i < 4; i++)
        iunix_XUngrabKey(display, (int)iunix_hotkeys[h].keycode, iunix_hotkeys[h].mods | iunix_lock_variants[i], root);
    }
    iunix_XSync(display, 0);
  }
  iunix_hotkey_count = 0;
}

int iupUnixHotKeyPress(unsigned int keycode, unsigned int state)
{
  unsigned int mods = state & (IUNIX_SHIFTMASK | IUNIX_CONTROLMASK | IUNIX_MOD1MASK | IUNIX_MOD4MASK);
  int h;

  for (h = 0; h < iunix_hotkey_count; h++)
  {
    if (iunix_hotkeys[h].keycode == keycode && iunix_hotkeys[h].mods == mods)
    {
      iupHotKeyCall(iunix_hotkeys[h].key);
      return 1;
    }
  }
  return 0;
}
