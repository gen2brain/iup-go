/** \file
 * \brief Android Driver keyboard mapping
 *
 * See Copyright Notice in "iup.h"
 */

#include <android/input.h>

#include "iup.h"
#include "iupkey.h"

#include "iup_drv.h"
#include "iup_drvinfo.h"


/* Subset of android.view.KeyEvent KEYCODE_* values needed for IUP mapping. */
#define AKEYCODE_HOME          3
#define AKEYCODE_0             7
#define AKEYCODE_DPAD_UP       19
#define AKEYCODE_DPAD_DOWN     20
#define AKEYCODE_DPAD_LEFT     21
#define AKEYCODE_DPAD_RIGHT    22
#define AKEYCODE_A             29
#define AKEYCODE_TAB           61
#define AKEYCODE_SPACE         62
#define AKEYCODE_ENTER         66
#define AKEYCODE_DEL           67   /* backspace */
#define AKEYCODE_MENU          82
#define AKEYCODE_PAGE_UP       92
#define AKEYCODE_PAGE_DOWN     93
#define AKEYCODE_ESCAPE        111
#define AKEYCODE_FORWARD_DEL   112
#define AKEYCODE_CAPS_LOCK     115
#define AKEYCODE_SCROLL_LOCK   116
#define AKEYCODE_SYSRQ         120  /* print screen */
#define AKEYCODE_BREAK         121  /* pause */
#define AKEYCODE_MOVE_HOME     122
#define AKEYCODE_MOVE_END      123
#define AKEYCODE_INSERT        124
#define AKEYCODE_F1            131
#define AKEYCODE_NUM_LOCK      143
#define AKEYCODE_NUMPAD_0      144
#define AKEYCODE_NUMPAD_DIVIDE 154
#define AKEYCODE_NUMPAD_MULTIPLY 155
#define AKEYCODE_NUMPAD_SUBTRACT 156
#define AKEYCODE_NUMPAD_ADD    157
#define AKEYCODE_NUMPAD_DOT    158
#define AKEYCODE_NUMPAD_COMMA  159
#define AKEYCODE_NUMPAD_ENTER  160
#define AKEYCODE_NUMPAD_EQUALS 161

/* android.view.KeyEvent META_* flags. */
#define AMETA_SHIFT_ON  0x0001
#define AMETA_ALT_ON    0x0002
#define AMETA_CTRL_ON   0x1000
#define AMETA_META_ON   0x10000

IUP_SDK_API void iupdrvKeyEncode(int key, unsigned int* keyval, unsigned int* state)
{
  int base = iup_XkeyBase(key);
  unsigned int kv = 0;
  unsigned int s = 0;

  if (base >= K_a && base <= K_z)
    kv = AKEYCODE_A + (base - K_a);
  else if (base >= K_A && base <= K_Z)
    kv = AKEYCODE_A + (base - K_A);
  else if (base >= K_0 && base <= K_9)
    kv = AKEYCODE_0 + (base - K_0);
  else if (base >= K_F1 && base <= K_F12)
    kv = AKEYCODE_F1 + (base - K_F1);
  else if (base >= K_KP_0 && base <= K_KP_9)
    kv = AKEYCODE_NUMPAD_0 + (base - K_KP_0);
  else
  {
    switch (base)
    {
      case K_SP:     kv = AKEYCODE_SPACE;        break;
      case K_BS:     kv = AKEYCODE_DEL;          break;
      case K_TAB:    kv = AKEYCODE_TAB;          break;
      case K_CR:     kv = AKEYCODE_ENTER;        break;
      case K_ESC:    kv = AKEYCODE_ESCAPE;       break;
      case K_HOME:   kv = AKEYCODE_MOVE_HOME;    break;
      case K_END:    kv = AKEYCODE_MOVE_END;     break;
      case K_LEFT:   kv = AKEYCODE_DPAD_LEFT;    break;
      case K_UP:     kv = AKEYCODE_DPAD_UP;      break;
      case K_RIGHT:  kv = AKEYCODE_DPAD_RIGHT;   break;
      case K_DOWN:   kv = AKEYCODE_DPAD_DOWN;    break;
      case K_PGUP:   kv = AKEYCODE_PAGE_UP;      break;
      case K_PGDN:   kv = AKEYCODE_PAGE_DOWN;    break;
      case K_INS:    kv = AKEYCODE_INSERT;       break;
      case K_DEL:    kv = AKEYCODE_FORWARD_DEL;  break;
      case K_PAUSE:  kv = AKEYCODE_BREAK;        break;
      case K_Print:  kv = AKEYCODE_SYSRQ;        break;
      case K_Menu:   kv = AKEYCODE_MENU;         break;
      case K_NUM:    kv = AKEYCODE_NUM_LOCK;     break;
      case K_CAPS:   kv = AKEYCODE_CAPS_LOCK;    break;
      case K_SCROLL: kv = AKEYCODE_SCROLL_LOCK;  break;
      case K_KP_DIV:     kv = AKEYCODE_NUMPAD_DIVIDE;   break;
      case K_KP_MULT:    kv = AKEYCODE_NUMPAD_MULTIPLY; break;
      case K_KP_MINUS:   kv = AKEYCODE_NUMPAD_SUBTRACT; break;
      case K_KP_PLUS:    kv = AKEYCODE_NUMPAD_ADD;      break;
      case K_KP_DECIMAL: kv = AKEYCODE_NUMPAD_DOT;      break;
      case K_KP_SEP:     kv = AKEYCODE_NUMPAD_COMMA;    break;
      case K_KP_CR:      kv = AKEYCODE_NUMPAD_ENTER;    break;
      case K_KP_EQUAL:   kv = AKEYCODE_NUMPAD_EQUALS;   break;
      default:       kv = 0;                     break;
    }
  }

  if (iup_isShiftXkey(key)) s |= AMETA_SHIFT_ON;
  if (iup_isCtrlXkey(key))  s |= AMETA_CTRL_ON;
  if (iup_isAltXkey(key))   s |= AMETA_ALT_ON;
  if (iup_isSysXkey(key))   s |= AMETA_META_ON;

  if (keyval) *keyval = kv;
  if (state)  *state = s;
}

static int android_lock_state = 0;

void iupandroidKeySetLockState(int meta_state)
{
  android_lock_state = meta_state & (AMETA_CAPS_LOCK_ON | AMETA_NUM_LOCK_ON | AMETA_SCROLL_LOCK_ON);
}

IUP_SDK_API void iupdrvGetLockKeyState(char* key)
{
  key[0] = (android_lock_state & AMETA_CAPS_LOCK_ON) ? 'C' : ' ';
  key[1] = (android_lock_state & AMETA_NUM_LOCK_ON) ? 'N' : ' ';
  key[2] = (android_lock_state & AMETA_SCROLL_LOCK_ON) ? 'S' : ' ';
  key[3] = 0;
}

int iupandroidKeyDecode(int keycode, int unicode, int meta_state)
{
  int code = 0;

  if (!(meta_state & (AMETA_CTRL_ON | AMETA_META_ON)) &&
      unicode >= 0xA0 && unicode <= 0x10FFFF && (unicode < 0xFF00 || unicode > 0xFFFF))
    code = unicode;
  else if (keycode >= AKEYCODE_A && keycode < AKEYCODE_A + 26)
    code = K_a + (keycode - AKEYCODE_A);
  else if (keycode >= AKEYCODE_0 && keycode < AKEYCODE_0 + 10)
    code = K_0 + (keycode - AKEYCODE_0);
  else if (keycode >= AKEYCODE_F1 && keycode < AKEYCODE_F1 + 12)
    code = K_F1 + (keycode - AKEYCODE_F1);
  else if (keycode >= AKEYCODE_NUMPAD_0 && keycode < AKEYCODE_NUMPAD_0 + 10)
    code = K_KP_0 + (keycode - AKEYCODE_NUMPAD_0);
  else
  {
    switch (keycode)
    {
      case AKEYCODE_SPACE:        code = K_SP;     break;
      case AKEYCODE_DEL:          code = K_BS;     break;
      case AKEYCODE_TAB:          code = K_TAB;    break;
      case AKEYCODE_ENTER:        code = K_CR;     break;
      case AKEYCODE_ESCAPE:       code = K_ESC;    break;
      case AKEYCODE_MOVE_HOME:    code = K_HOME;   break;
      case AKEYCODE_MOVE_END:     code = K_END;    break;
      case AKEYCODE_DPAD_LEFT:    code = K_LEFT;   break;
      case AKEYCODE_DPAD_UP:      code = K_UP;     break;
      case AKEYCODE_DPAD_RIGHT:   code = K_RIGHT;  break;
      case AKEYCODE_DPAD_DOWN:    code = K_DOWN;   break;
      case AKEYCODE_PAGE_UP:      code = K_PGUP;   break;
      case AKEYCODE_PAGE_DOWN:    code = K_PGDN;   break;
      case AKEYCODE_INSERT:       code = K_INS;    break;
      case AKEYCODE_FORWARD_DEL:  code = K_DEL;    break;
      case AKEYCODE_BREAK:        code = K_PAUSE;  break;
      case AKEYCODE_SYSRQ:        code = K_Print;  break;
      case AKEYCODE_MENU:         code = K_Menu;   break;
      case AKEYCODE_META_LEFT:    code = K_LSUPER; break;
      case AKEYCODE_META_RIGHT:   code = K_RSUPER; break;
      case AKEYCODE_NUM_LOCK:     code = K_NUM;    break;
      case AKEYCODE_NUMPAD_DIVIDE:   code = K_KP_DIV;     break;
      case AKEYCODE_NUMPAD_MULTIPLY: code = K_KP_MULT;    break;
      case AKEYCODE_NUMPAD_SUBTRACT: code = K_KP_MINUS;   break;
      case AKEYCODE_NUMPAD_ADD:      code = K_KP_PLUS;    break;
      case AKEYCODE_NUMPAD_DOT:      code = K_KP_DECIMAL; break;
      case AKEYCODE_NUMPAD_COMMA:    code = K_KP_SEP;     break;
      case AKEYCODE_NUMPAD_ENTER:    code = K_KP_CR;      break;
      case AKEYCODE_NUMPAD_EQUALS:   code = K_KP_EQUAL;   break;
      case AKEYCODE_CAPS_LOCK:    code = K_CAPS;   break;
      case AKEYCODE_SCROLL_LOCK:  code = K_SCROLL; break;
      default:                    return 0;
    }
  }

  if (meta_state & AMETA_SHIFT_ON) code = iup_XkeyShift(code);
  if (meta_state & AMETA_CTRL_ON)  code = iup_XkeyCtrl(code);
  if (meta_state & AMETA_ALT_ON)   code = iup_XkeyAlt(code);
  if (meta_state & AMETA_META_ON)  code = iup_XkeySys(code);

  return code;
}
