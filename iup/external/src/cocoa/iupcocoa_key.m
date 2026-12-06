/** \file
 * \brief macOS Driver keyboard mapping
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdio.h>

#include "iup.h"
#include "iupkey.h"

#include "iup_object.h"
#include "iup_key.h"
#include "iup_str.h"
#include "iup_menu.h"
#include "iup_canvas.h"

#include "iupcocoa_drv.h"
#include "iupcocoa_keycodes.h"

#ifdef GNUSTEP
#import <GNUstepGUI/GSDisplayServer.h>
#include "iupunix_x11.h"
#endif


typedef struct _Imac2iupkey
{
  int maccode;
  int iupcode;
} Imac2iupkey;

static Imac2iupkey s_macKeyMap[] = {
  {kVK_Escape, K_ESC},
  {kVK_Home, K_HOME},
  {kVK_UpArrow, K_UP},
  {kVK_PageUp, K_PGUP},
  {kVK_LeftArrow, K_LEFT},
  {kVK_RightArrow, K_RIGHT},
  {kVK_End, K_END},
  {kVK_DownArrow, K_DOWN},
  {kVK_PageDown, K_PGDN},
  {kVK_ForwardDelete, K_DEL},
  {kVK_Space, K_SP},
  {kVK_Tab, K_TAB},
  {kVK_Return, K_CR},
  {kVK_Delete, K_BS},

  {kVK_Shift, K_LSHIFT},
  {kVK_CapsLock, K_CAPS},
  {kVK_Option, K_LALT},
  {kVK_Control, K_LCTRL},
  {kVK_RightShift, K_RSHIFT},
  {kVK_RightOption, K_RALT},
  {kVK_RightControl, K_RCTRL},

  {kVK_Help, K_HELP},

  {kVK_ANSI_1, K_1},
  {kVK_ANSI_2, K_2},
  {kVK_ANSI_3, K_3},
  {kVK_ANSI_4, K_4},
  {kVK_ANSI_5, K_5},
  {kVK_ANSI_6, K_6},
  {kVK_ANSI_7, K_7},
  {kVK_ANSI_8, K_8},
  {kVK_ANSI_9, K_9},
  {kVK_ANSI_0, K_0},

  {kVK_ANSI_A, K_a},
  {kVK_ANSI_B, K_b},
  {kVK_ANSI_C, K_c},
  {kVK_ANSI_D, K_d},
  {kVK_ANSI_E, K_e},
  {kVK_ANSI_F, K_f},
  {kVK_ANSI_G, K_g},
  {kVK_ANSI_H, K_h},
  {kVK_ANSI_I, K_i},
  {kVK_ANSI_J, K_j},
  {kVK_ANSI_K, K_k},
  {kVK_ANSI_L, K_l},
  {kVK_ANSI_M, K_m},
  {kVK_ANSI_N, K_n},
  {kVK_ANSI_O, K_o},
  {kVK_ANSI_P, K_p},
  {kVK_ANSI_Q, K_q},
  {kVK_ANSI_R, K_r},
  {kVK_ANSI_S, K_s},
  {kVK_ANSI_T, K_t},
  {kVK_ANSI_U, K_u},
  {kVK_ANSI_V, K_v},
  {kVK_ANSI_W, K_w},
  {kVK_ANSI_X, K_x},
  {kVK_ANSI_Y, K_y},
  {kVK_ANSI_Z, K_z},

  {kVK_F1, K_F1},
  {kVK_F2, K_F2},
  {kVK_F3, K_F3},
  {kVK_F4, K_F4},
  {kVK_F5, K_F5},
  {kVK_F6, K_F6},
  {kVK_F7, K_F7},
  {kVK_F8, K_F8},
  {kVK_F9, K_F9},
  {kVK_F10, K_F10},
  {kVK_F11, K_F11},
  {kVK_F12, K_F12},
  {kVK_F13, K_F13},
  {kVK_F14, K_F14},
  {kVK_F15, K_F15},
  {kVK_F16, K_F16},
  {kVK_F17, K_F17},
  {kVK_F18, K_F18},
  {kVK_F19, K_F19},
  {kVK_F20, K_F20},

  {kVK_ANSI_Semicolon, K_semicolon},
  {kVK_ANSI_Equal, K_equal},
  {kVK_ANSI_Comma, K_comma},
  {kVK_ANSI_Minus, K_minus},
  {kVK_ANSI_Period, K_period},
  {kVK_ANSI_Slash, K_slash},
  {kVK_ANSI_Grave, K_grave},
  {kVK_ANSI_LeftBracket, K_bracketleft},
  {kVK_ANSI_Backslash, K_backslash},
  {kVK_ANSI_RightBracket, K_bracketright},
  {kVK_ANSI_Quote, K_apostrophe},

  {kVK_ANSI_Keypad0, K_KP_0},
  {kVK_ANSI_Keypad1, K_KP_1},
  {kVK_ANSI_Keypad2, K_KP_2},
  {kVK_ANSI_Keypad3, K_KP_3},
  {kVK_ANSI_Keypad4, K_KP_4},
  {kVK_ANSI_Keypad5, K_KP_5},
  {kVK_ANSI_Keypad6, K_KP_6},
  {kVK_ANSI_Keypad7, K_KP_7},
  {kVK_ANSI_Keypad8, K_KP_8},
  {kVK_ANSI_Keypad9, K_KP_9},
  {kVK_ANSI_KeypadMultiply, K_KP_MULT},
  {kVK_ANSI_KeypadPlus, K_KP_PLUS},
  {kVK_ANSI_KeypadMinus, K_KP_MINUS},
  {kVK_ANSI_KeypadDecimal, K_KP_DECIMAL},
  {kVK_ANSI_KeypadDivide, K_KP_DIV},
  {kVK_ANSI_KeypadClear, K_CLEAR},
  {kVK_ANSI_KeypadEquals, K_KP_EQUAL},
  {kVK_ANSI_KeypadEnter, K_KP_CR},

  {kVK_JIS_KeypadComma, K_KP_SEP}
};

IUP_DRV_API int iupcocoaKeyMacCode(int iup_code)
{
  int i;
  if (iup_code >= 'A' && iup_code <= 'Z')
    iup_code = iup_code - 'A' + 'a';
  for (i = 0; i < (int)(sizeof(s_macKeyMap) / sizeof(s_macKeyMap[0])); i++)
  {
    if (s_macKeyMap[i].iupcode == iup_code)
      return s_macKeyMap[i].maccode;
  }
  return -1;
}

static int iupObjectIsNativeContainer(Ihandle* ih)
{
  if (ih->iclass->childtype != IUP_CHILDNONE &&
      ih->iclass->nativetype != IUP_TYPEVOID)
    return 1;
  else
    return 0;
}

static int cocoaKeyIsUnicodeChar(int code)
{
  return code >= 0xA0 && code <= 0x10FFFF && (code < 0xF700 || code > 0xF8FF) && (code < 0xFF00 || code > 0xFFFF);
}

static int cocoaKeyUnicodeChar(NSString* chars)
{
  NSUInteger length = [chars length];
  int code;

  if (length == 1)
    code = [chars characterAtIndex:0];
  else if (length == 2)
  {
    unichar high = [chars characterAtIndex:0];
    unichar low = [chars characterAtIndex:1];
    if (high < 0xD800 || high > 0xDBFF || low < 0xDC00 || low > 0xDFFF)
      return 0;
    code = 0x10000 + ((high - 0xD800) << 10) + (low - 0xDC00);
  }
  else
    return 0;

  return cocoaKeyIsUnicodeChar(code) ? code : 0;
}

static int cocoaKeyApplyModifiers(int iup_key, int has_shift, int has_ctrl, int has_alt, int has_sys, int has_caps)
{
  int is_letter = (iup_key >= K_a && iup_key <= K_z);

  if (has_caps && is_letter)
    has_shift = !has_shift;

  if (has_ctrl || has_alt || has_sys)
  {
    if (iup_key >= K_a && iup_key <= K_z)
      iup_key = iup_toupper(iup_key);
    else if (iup_key == K_ccedilla)
      iup_key = K_Ccedilla;
  }

  if (has_shift &&
      ((iup_key < K_exclam || iup_key > K_tilde) ||
       (has_ctrl || has_alt || has_sys)))
  {
    iup_key = iup_XkeyShift(iup_key);
  }

  if (has_ctrl)
    iup_key = iup_XkeyCtrl(iup_key);
  if (has_alt)
    iup_key = iup_XkeyAlt(iup_key);
  if (has_sys)
    iup_key = iup_XkeySys(iup_key);

  return iup_key;
}

#ifdef GNUSTEP
/* GNUstep reports X11 keycodes, not Cocoa virtual key codes, so the table above does not apply */
static int cocoaKeyDecodeCharacter(NSEvent* ns_event)
{
  NSString* chars = [ns_event charactersIgnoringModifiers];
  unichar ch;

  if ([chars length] == 0)
    return 0;

  ch = [chars characterAtIndex:0];

  if (ch >= NSF1FunctionKey && ch <= NSF20FunctionKey)
    return K_F1 + (int)(ch - NSF1FunctionKey);

  if ([ns_event modifierFlags] & NSEventModifierFlagNumericPad)
  {
    if (ch >= '0' && ch <= '9')
      return K_KP_0 + (int)(ch - '0');

    switch (ch)
    {
      case '*':  return K_KP_MULT;
      case '+':  return K_KP_PLUS;
      case '-':  return K_KP_MINUS;
      case '.':  return K_KP_DECIMAL;
      case ',':  return K_KP_SEP;
      case '/':  return K_KP_DIV;
      case '=':  return K_KP_EQUAL;
      case 0x0D:
      case 0x03: return K_KP_CR;
    }
  }

  switch (ch)
  {
    case NSUpArrowFunctionKey:     return K_UP;
    case NSDownArrowFunctionKey:   return K_DOWN;
    case NSLeftArrowFunctionKey:   return K_LEFT;
    case NSRightArrowFunctionKey:  return K_RIGHT;
    case NSHomeFunctionKey:        return K_HOME;
    case NSEndFunctionKey:         return K_END;
    case NSPageUpFunctionKey:      return K_PGUP;
    case NSPageDownFunctionKey:    return K_PGDN;
    case NSInsertFunctionKey:      return K_INS;
    case NSDeleteFunctionKey:      return K_DEL;
    case NSPrintScreenFunctionKey: return K_Print;
    case NSMenuFunctionKey:        return K_Menu;
    case NSHelpFunctionKey:        return K_HELP;
    case 0x1B:                     return K_ESC;
    case 0x09:
    case 0x19:                     return K_TAB;
    case 0x0D:
    case 0x03:                     return K_CR;
    case 0x7F:                     return K_BS;
  }

  if (ch >= K_SP && ch <= K_tilde)
    return (int)ch;

  return 0;
}
#endif

static int cocoaKeyDecode(NSEvent* ns_event, int mac_key_code)
{
  int iup_base_key = 0;

#ifdef GNUSTEP
  /* a flagsChanged event has no characters to decode, and the modifier is already resolved */
  if ([ns_event type] == NSEventTypeFlagsChanged)
  {
    switch (mac_key_code)
    {
      case kVK_Shift:    return K_LSHIFT;
      case kVK_Control:  return K_LCTRL;
      case kVK_Option:   return K_LALT;
      case kVK_CapsLock: return K_CAPS;
      default:           return 0;
    }
  }

  /* the keycode is an X11 one here, so every kVK_ comparison below would match the wrong key */
  switch (iupKeyScanCodeFromEvdev((int)[ns_event keyCode] - 8))
  {
    case 0xE05B: return K_LSUPER;
    case 0xE05C: return K_RSUPER;
    default: break;
  }
  iup_base_key = cocoaKeyDecodeCharacter(ns_event);
#else
  const size_t array_length = sizeof(s_macKeyMap) / sizeof(s_macKeyMap[0]);
  size_t i;

  if (mac_key_code == kVK_Shift)
    return K_LSHIFT;
  if (mac_key_code == kVK_RightShift)
    return K_RSHIFT;
  if (mac_key_code == kVK_Control)
    return K_LCTRL;
  if (mac_key_code == kVK_RightControl)
    return K_RCTRL;
  if (mac_key_code == kVK_Option)
    return K_LALT;
  if (mac_key_code == kVK_RightOption)
    return K_RALT;
  if (mac_key_code == kVK_Command)
    return K_LSUPER;
  if (mac_key_code == kVK_RightCommand)
    return K_RSUPER;
  if (mac_key_code == kVK_ContextualMenu)
    return K_Menu;
  if (mac_key_code == kVK_CapsLock)
    return K_CAPS;

  for (i = 0; i < array_length; i++)
  {
    if (s_macKeyMap[i].maccode == mac_key_code)
    {
      iup_base_key = s_macKeyMap[i].iupcode;
      break;
    }
  }
#endif

  if (([ns_event type] == NSEventTypeKeyDown || [ns_event type] == NSEventTypeKeyUp) &&
      !([ns_event modifierFlags] & (NSEventModifierFlagControl | NSEventModifierFlagCommand)))
  {
#ifdef GNUSTEP
    int code = cocoaKeyUnicodeChar([ns_event characters]);
    if (!code)
      code = cocoaKeyUnicodeChar([ns_event charactersIgnoringModifiers]);
#else
    int code = cocoaKeyUnicodeChar([ns_event charactersIgnoringModifiers]);
#endif
    if (code)
      iup_base_key = code;
  }
#ifdef GNUSTEP
  else if (([ns_event type] == NSEventTypeKeyDown || [ns_event type] == NSEventTypeKeyUp) &&
           (iup_base_key == 0 || iup_base_key > 0xFF) && iup_base_key < 0xFF00 && [ns_event window] && iupX11Open())
  {
    Display* display = (Display*)[GSServerForWindow([ns_event window]) serverDevice];
    unsigned long latin = iupX11KeycodeLatinKeysym(display, [ns_event keyCode]);
    if (latin)
      iup_base_key = (int)latin;
  }
#endif

  if (iup_base_key == 0)
    return 0;

  int has_shift = ([ns_event modifierFlags] & NSEventModifierFlagShift) != 0;
  int has_ctrl = ([ns_event modifierFlags] & NSEventModifierFlagControl) != 0;
  int has_alt = ([ns_event modifierFlags] & NSEventModifierFlagOption) != 0;
  int has_sys = ([ns_event modifierFlags] & NSEventModifierFlagCommand) != 0;
  int has_caps = ([ns_event modifierFlags] & NSEventModifierFlagCapsLock) != 0;

  int iup_result_key = iup_base_key;

  /* space is left out of the printable range so Shift+Space stays distinguishable from Space */
  if ((iup_base_key >= K_exclam && iup_base_key <= K_tilde) &&
      ([ns_event type] == NSEventTypeKeyDown || [ns_event type] == NSEventTypeKeyUp) &&
      !(has_ctrl || has_alt || has_sys))
  {
    NSString* chars = [ns_event characters];
    if ([chars length] > 0)
    {
      unichar ch = [chars characterAtIndex:0];
      if (ch >= K_SP && ch <= K_tilde)
      {
        iup_result_key = (int)ch;
      }
    }
  }
  else
  {
    iup_result_key = cocoaKeyApplyModifiers(iup_result_key, has_shift, has_ctrl, has_alt, has_sys, has_caps);
  }

  return iup_result_key;
}

static bool cocoaKeyIsMenuAccel(Ihandle* ih, int code)
{
  Ihandle* dialog = IupGetDialog(ih);
  Ihandle* menu = dialog ? IupGetAttributeHandle(dialog, "MENU") : NULL;

  if (!menu)
    return false;
  if (iupMenuFindAccel(menu, code))
    return true;
  if (iup_isSysXkey(code))
  {
    int ctrl = iup_XkeyCtrl(iup_XkeyBase(code));
    if (iup_isShiftXkey(code)) ctrl = iup_XkeyShift(ctrl);
    if (iup_isAltXkey(code)) ctrl = iup_XkeyAlt(ctrl);
    return iupMenuFindAccel(menu, ctrl) != NULL;
  }
  return false;
}

static NSMenuItem* cocoaKeyFindMenuItem(NSMenu* menu, NSString* chars, NSEventModifierFlags flags)
{
  const NSEventModifierFlags modifiers = NSEventModifierFlagCommand | NSEventModifierFlagShift | NSEventModifierFlagOption | NSEventModifierFlagControl;

  for (NSMenuItem* item in [menu itemArray])
  {
    NSString* key_equivalent;
    NSEventModifierFlags mask;

    if ([item hasSubmenu])
    {
      NSMenuItem* found = cocoaKeyFindMenuItem([item submenu], chars, flags);
      if (found)
        return found;
      continue;
    }

    key_equivalent = [item keyEquivalent];
    if ([key_equivalent length] == 0)
      continue;
#ifndef GNUSTEP
    if ([item isHidden])
      continue;
#endif

    mask = [item keyEquivalentModifierMask] & modifiers;
    if (![[key_equivalent lowercaseString] isEqualToString:key_equivalent])
      mask |= NSEventModifierFlagShift;

    if (mask == (flags & modifiers) && [[key_equivalent lowercaseString] isEqualToString:chars])
      return item;
  }
  return nil;
}

static bool cocoaKeyIsAppMenuKey(NSEvent* ns_event)
{
  NSMenuItem* item;
  NSString* chars;

  if ([ns_event type] != NSEventTypeKeyDown || !([ns_event modifierFlags] & NSEventModifierFlagCommand))
    return false;

  chars = [[ns_event charactersIgnoringModifiers] lowercaseString];
  if ([chars length] == 0)
    return false;

  item = cocoaKeyFindMenuItem([NSApp mainMenu], chars, [ns_event modifierFlags]);
  return item && [item action] && [NSApp targetForAction:[item action] to:[item target] from:item];
}

static bool cocoaKeyDownProcess(Ihandle* ih, NSEvent* ns_event, int mac_key_code);

static NSTimeInterval consumed_timestamp = -1;
static int consumed_key_code = -1;
static NSTimeInterval seen_timestamp = -1;
static int seen_key_code = -1;
static bool seen_result = false;
static bool key_cb_called = false;

IUP_DRV_API bool iupcocoaKeyEventConsumed(NSEvent* ns_event)
{
  return ns_event && [ns_event type] == NSEventTypeKeyDown &&
         [ns_event timestamp] == consumed_timestamp && [ns_event keyCode] == consumed_key_code;
}

bool iupCocoaKeyDownEvent(Ihandle* ih, NSEvent* ns_event, int mac_key_code)
{
  bool result;

  if ([ns_event timestamp] == consumed_timestamp && mac_key_code == consumed_key_code)
    return true;
  if ([ns_event timestamp] == seen_timestamp && mac_key_code == seen_key_code)
    return seen_result;

  key_cb_called = false;
  result = cocoaKeyDownProcess(ih, ns_event, mac_key_code);
  if (key_cb_called)
  {
    seen_timestamp = [ns_event timestamp];
    seen_key_code = mac_key_code;
    seen_result = result;
  }
  if (!result)
    return false;

  consumed_timestamp = [ns_event timestamp];
  consumed_key_code = mac_key_code;
  return true;
}

static bool cocoaKeyDownProcess(Ihandle* ih, NSEvent* ns_event, int mac_key_code)
{
  int result;
  int iup_key_code;

  if (!ih->iclass->is_interactive)
  {
    return false;
  }

  iup_key_code = cocoaKeyDecode(ns_event, mac_key_code);

  if (iup_key_code == 0)
  {
    return false;
  }

  if (!iupCanvasKeyboardGrabActive(ih) && (cocoaKeyIsMenuAccel(ih, iup_key_code) || cocoaKeyIsAppMenuKey(ns_event)))
  {
    return false;
  }

  if (iupObjectIsNativeContainer(ih))
  {
    NSWindow* win = (NSWindow*)IupGetDialog(ih)->handle;
    if (win)
    {
      NSResponder* first_responder = [win firstResponder];
      if (first_responder && [first_responder isKindOfClass:[NSView class]])
      {
        Ihandle* focused_ih = (Ihandle*)objc_getAssociatedObject(first_responder, IHANDLE_ASSOCIATED_OBJ_KEY);
        if (iupObjectCheck(focused_ih) && focused_ih != ih)
        {
          /* the event is for the container, but a child with its own K_ANY must see it first */
          if (IupGetCallback(focused_ih, "K_ANY") != NULL)
          {
            return false;
          }
        }
      }
    }
  }

  result = iupKeyCallKeyCb(ih, iup_key_code);
  key_cb_called = true;
  if (result == IUP_CLOSE)
  {
    IupExitLoop();
    return true;
  }
  else if (result == IUP_IGNORE)
  {
    return true;
  }

  if (iupObjectCheck(ih))
  {
    if (ih->iclass->nativetype == IUP_TYPECANVAS)
    {
      result = iupKeyCallKeyPressCb(ih, iup_key_code, 1);
      if (result == IUP_CLOSE)
      {
        IupExitLoop();
        return true;
      }
      else if (result == IUP_IGNORE)
      {
        return true;
      }
    }

    int has_shift = ([ns_event modifierFlags] & NSEventModifierFlagShift) ? 1 : 0;
    BOOL nav_result = iupKeyProcessNavigation(ih, iup_key_code, has_shift);

    if (nav_result)
      return true;

    if (iup_key_code == K_F1)
    {
      Icallback cb = IupGetCallback(ih, "HELP_CB");
      if (cb)
      {
        if (cb(ih) == IUP_CLOSE)
          IupExitLoop();
      }
    }
  }

  return false;
}

bool iupCocoaKeyUpEvent(Ihandle* ih, NSEvent* ns_event, int mac_key_code)
{
  int result;
  int iup_key_code;

  if (!ih->iclass->is_interactive)
    return false;

  if (ih->iclass->nativetype == IUP_TYPECANVAS)
  {
    iup_key_code = cocoaKeyDecode(ns_event, mac_key_code);
    if (iup_key_code == 0)
      return false;

    result = iupKeyCallKeyPressCb(ih, iup_key_code, 0);
    if (result == IUP_CLOSE)
    {
      IupExitLoop();
      return true;
    }
    else if (result == IUP_IGNORE)
    {
      return true;
    }
  }

  return false;
}

IUP_DRV_API int iupcocoaKeyDecodeEvent(NSEvent* ns_event, int mac_key_code)
{
  return cocoaKeyDecode(ns_event, mac_key_code);
}

IUP_DRV_API bool iupcocoaKeyEvent(Ihandle* ih, NSEvent* ns_event, int mac_key_code, bool is_pressed)
{
#ifdef GNUSTEP
  iupKeySetScanCode(iupKeyScanCodeFromEvdev((int)[ns_event keyCode] - 8));
#else
  iupKeySetScanCode(iupKeyScanCodeFromMac(mac_key_code));
#endif
  if (is_pressed && iupCanvasKeyboardGrabActive(ih))
  {
    int code = cocoaKeyDecode(ns_event, mac_key_code);
    bool menu_key = (code && cocoaKeyIsMenuAccel(ih, code)) || cocoaKeyIsAppMenuKey(ns_event);
    if (iupCocoaKeyDownEvent(ih, ns_event, mac_key_code))
      return true;
    return menu_key;
  }

  return is_pressed ? iupCocoaKeyDownEvent(ih, ns_event, mac_key_code)
                    : iupCocoaKeyUpEvent(ih, ns_event, mac_key_code);
}

IUP_DRV_API bool iupcocoaModifierEvent(Ihandle* ih, NSEvent* ns_event, int mac_key_code)
{
  bool is_pressed = false;
  NSEventModifierFlags flags = [ns_event modifierFlags];

#ifdef GNUSTEP
  /* only the flag bit that changed since the last event identifies the modifier */
  {
    static NSEventModifierFlags s_previous_flags = 0;
    NSEventModifierFlags changed = flags ^ s_previous_flags;

    s_previous_flags = flags;

    if (changed & NSEventModifierFlagShift)
      mac_key_code = kVK_Shift;
    else if (changed & NSEventModifierFlagControl)
      mac_key_code = kVK_Control;
    else if (changed & NSEventModifierFlagOption)
      mac_key_code = kVK_Option;
    else if (changed & NSEventModifierFlagCapsLock)
      mac_key_code = kVK_CapsLock;
    else
      return false;
  }
#endif

  switch (mac_key_code)
  {
    case kVK_Shift:
    case kVK_RightShift:
      is_pressed = (flags & NSEventModifierFlagShift) != 0;
      break;
    case kVK_Control:
    case kVK_RightControl:
      is_pressed = (flags & NSEventModifierFlagControl) != 0;
      break;
    case kVK_Option:
    case kVK_RightOption:
      is_pressed = (flags & NSEventModifierFlagOption) != 0;
      break;
    case kVK_CapsLock:
      is_pressed = (flags & NSEventModifierFlagCapsLock) != 0;
      break;
    case kVK_Function:
      is_pressed = (flags & NSEventModifierFlagFunction) != 0;
      break;
    case kVK_Command:
    case kVK_RightCommand:
      is_pressed = (flags & NSEventModifierFlagCommand) != 0;
      break;
    default:
      return false;
  }

  return iupcocoaKeyEvent(ih, ns_event, mac_key_code, is_pressed);
}

IUP_DRV_API void iupcocoaButtonKeySetStatus(NSEvent* ns_event, char* out_status)
{
  NSEventModifierFlags flags = [ns_event modifierFlags];

  if (flags & NSEventModifierFlagShift)
    iupKEY_SETSHIFT(out_status);
  if (flags & NSEventModifierFlagControl)
    iupKEY_SETCONTROL(out_status);
  if (flags & NSEventModifierFlagOption)
    iupKEY_SETALT(out_status);
  if (flags & NSEventModifierFlagCommand)
    iupKEY_SETSYS(out_status);

  NSEventType event_type = [ns_event type];
  if (event_type == NSEventTypeLeftMouseDown ||
      event_type == NSEventTypeRightMouseDown ||
      event_type == NSEventTypeOtherMouseDown)
  {
    if ([ns_event clickCount] == 2)
      iupKEY_SETDOUBLE(out_status);
  }

#ifdef GNUSTEP
  /* +[NSEvent pressedMouseButtons] returns 0 on GNUstep, so infer the button from the event type */
  if (event_type == NSEventTypeLeftMouseDown || event_type == NSEventTypeLeftMouseDragged)
    iupKEY_SETBUTTON1(out_status);
  else if (event_type == NSEventTypeRightMouseDown || event_type == NSEventTypeRightMouseDragged)
    iupKEY_SETBUTTON3(out_status);
  else if (event_type == NSEventTypeOtherMouseDown || event_type == NSEventTypeOtherMouseDragged)
  {
    NSInteger btn = [ns_event buttonNumber];
    if (btn == 2)      iupKEY_SETBUTTON2(out_status);
    else if (btn == 4) iupKEY_SETBUTTON4(out_status);
    else if (btn == 5) iupKEY_SETBUTTON5(out_status);
  }
#else
  NSUInteger pressed_buttons = [NSEvent pressedMouseButtons];

  if (pressed_buttons & (1 << 0))
    iupKEY_SETBUTTON1(out_status);
  if (pressed_buttons & (1 << 1))
    iupKEY_SETBUTTON3(out_status);
  if (pressed_buttons & (1 << 2))
    iupKEY_SETBUTTON2(out_status);
  if (pressed_buttons & (1 << 3))
    iupKEY_SETBUTTON4(out_status);
  if (pressed_buttons & (1 << 4))
    iupKEY_SETBUTTON5(out_status);
#endif
}

#ifndef GNUSTEP
IUP_DRV_API int iupcocoaKeyDecode(CGEventRef event)
{
  CGKeyCode mac_key_code = (CGKeyCode)CGEventGetIntegerValueField(event, kCGKeyboardEventKeycode);
  CGEventFlags flags = CGEventGetFlags(event);
  int iup_base_key = 0;
  const size_t array_length = sizeof(s_macKeyMap) / sizeof(s_macKeyMap[0]);
  size_t i;

  /* only the virtual key code and flags are available here, not the character */

  for (i = 0; i < array_length; i++)
  {
    if (s_macKeyMap[i].maccode == mac_key_code)
    {
      iup_base_key = s_macKeyMap[i].iupcode;
      break;
    }
  }

  if (iup_base_key == 0)
    return 0;

  return cocoaKeyApplyModifiers(iup_base_key,
      (flags & kCGEventFlagMaskShift) != 0,
      (flags & kCGEventFlagMaskControl) != 0,
      (flags & kCGEventFlagMaskAlternate) != 0,
      (flags & kCGEventFlagMaskCommand) != 0,
      (flags & kCGEventFlagMaskAlphaShift) != 0);
}
#endif /* !GNUSTEP */

IUP_SDK_API void iupdrvKeyEncode(int code, unsigned int* maccode, unsigned int* state)
{
  int i;
  int iup_base_key = iup_XkeyBase(code);
  const size_t array_length = sizeof(s_macKeyMap) / sizeof(s_macKeyMap[0]);

  *maccode = IUPCOCOA_NOKEYCODE;
  *state = 0;

  for (i = 0; i < array_length; i++)
  {
    if (s_macKeyMap[i].iupcode == iup_base_key)
    {
      *maccode = s_macKeyMap[i].maccode;
      break;
    }
  }

  if (*maccode == IUPCOCOA_NOKEYCODE && !cocoaKeyIsUnicodeChar(iup_base_key))
    return;

  if (iup_isShiftXkey(code))
    *state |= NSEventModifierFlagShift;
  if (iup_isCtrlXkey(code))
    *state |= NSEventModifierFlagControl;
  if (iup_isAltXkey(code))
    *state |= NSEventModifierFlagOption;
  if (iup_isSysXkey(code))
    *state |= NSEventModifierFlagCommand;
}
