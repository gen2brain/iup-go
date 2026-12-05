/** \file
 * \brief JNI bridge: IupTextHelper (ACTION, VALUECHANGED_CB, K_ANY).
 *
 * See Copyright Notice in "iup.h"
 */

#include <jni.h>
#include <stdlib.h>

#include "iup.h"
#include "iupcbs.h"
#include "iupkey.h"

#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_class.h"
#include "iup_key.h"
#include "iup_mask.h"

#include "iupandroid_drv.h"

#include <string.h>

#ifndef AMETA_SHIFT_ON
#define AMETA_SHIFT_ON  0x0001
#define AMETA_ALT_ON    0x0002
#define AMETA_CTRL_ON   0x1000
#define AMETA_META_ON   0x10000
#endif


static int androidTextIsTypedKey(int c)
{
  return (c >= K_SP && c <= K_tilde) || (c >= 0xA0 && c <= 0xFF);
}

/* AKEYCODE -> IUP key; printable keys use the typed character instead */
int iupandroidKeyToIup(int keyCode)
{
  switch (keyCode)
  {
    /* AKEYCODE_BACK (4) unmapped: belongs to Activity, not text field. */
    case 61:  return K_TAB;         /* AKEYCODE_TAB */
    case 62:  return K_SP;          /* AKEYCODE_SPACE */
    case 66:  return K_CR;          /* AKEYCODE_ENTER */
    case 67:  return K_BS;          /* AKEYCODE_DEL (backspace) */
    case 111: return K_ESC;         /* AKEYCODE_ESCAPE */
    case 112: return K_DEL;         /* AKEYCODE_FORWARD_DEL */
    case 122: return K_HOME;        /* AKEYCODE_MOVE_HOME */
    case 123: return K_END;         /* AKEYCODE_MOVE_END */
    case 124: return K_INS;         /* AKEYCODE_INSERT */
    case 92:  return K_PGUP;        /* AKEYCODE_PAGE_UP */
    case 93:  return K_PGDN;        /* AKEYCODE_PAGE_DOWN */
    case 19:  return K_UP;          /* AKEYCODE_DPAD_UP */
    case 20:  return K_DOWN;        /* AKEYCODE_DPAD_DOWN */
    case 21:  return K_LEFT;        /* AKEYCODE_DPAD_LEFT */
    case 22:  return K_RIGHT;       /* AKEYCODE_DPAD_RIGHT */
    default:  return 0;
  }
}

JNIEXPORT jint JNICALL Java_io_github_gen2brain_iupgo_IupTextHelper_dispatchAction(
    JNIEnv* jni_env, jclass cls, jlong ihandle_ptr, jint key, jint typed, jstring new_value)
{
  (void)cls;

  Ihandle* ih = (Ihandle*)ihandle_ptr;
  if (!ih || !iupObjectCheck(ih)) return -1;

  /* a typed character reaches K_ANY here unless its key event already did */
  if (iupAttribGet(ih, "_IUPANDROID_KEYTYPED"))
    iupAttribSet(ih, "_IUPANDROID_KEYTYPED", NULL);
  else if (androidTextIsTypedKey(typed))
  {
    int kret = iupKeyCallKeyCb(ih, (int)typed);
    if (kret == IUP_CLOSE) IupExitLoop();
    if (kret == IUP_IGNORE || kret == IUP_CLOSE || !iupObjectCheck(ih)) return 0;
  }

  /* same pipeline drives Text and List EDITBOX; switch callback + mask owner by class */
  int is_list = ih->iclass && ih->iclass->name && strcmp(ih->iclass->name, "list") == 0;
  const char* cb_name = is_list ? "EDIT_CB" : "ACTION";
  IFnis cb = (IFnis)IupGetCallback(ih, cb_name);
  Imask* mask = (Imask*)(is_list ? iupAndroidListGetMask(ih) : iupAndroidTextGetMask(ih));

  if (!cb && !mask) return -1;

  const char* str = new_value ? iupAndroid_JStringToUtf8(jni_env, new_value) : NULL;
  const char* effective = str ? str : "";

  if (mask && iupMaskCheck(mask, effective) == 0)
  {
    IFns fail_cb = (IFns)IupGetCallback(ih, "MASKFAIL_CB");
    if (fail_cb) fail_cb(ih, (char*)effective);
    if (str) free((char*)str);
    return 0;  /* abort: filter rejects the change */
  }

  int ret = cb ? cb(ih, (int)key, (char*)effective) : IUP_DEFAULT;
  if (str) free((char*)str);

  if (ret == IUP_IGNORE) return 0;
  if (ret == IUP_CLOSE)
  {
    IupExitLoop();
    return 0;
  }
  if (ret != 0 && key != 0 && ret != IUP_DEFAULT && ret != IUP_CONTINUE)
    return ret;
  return -1;
}


JNIEXPORT void JNICALL Java_io_github_gen2brain_iupgo_IupTextHelper_dispatchValueChanged(
    JNIEnv* jni_env, jclass cls, jlong ihandle_ptr)
{
  (void)jni_env;
  (void)cls;

  Ihandle* ih = (Ihandle*)ihandle_ptr;
  if (!ih || !iupObjectCheck(ih)) return;

  Icallback cb = IupGetCallback(ih, "VALUECHANGED_CB");
  if (cb) cb(ih);
}


JNIEXPORT jboolean JNICALL Java_io_github_gen2brain_iupgo_IupTextHelper_dispatchKAny(
    JNIEnv* jni_env, jclass cls, jlong ihandle_ptr, jint android_key_code, jint meta_state, jint unicode_char)
{
  (void)jni_env;
  (void)cls;

  Ihandle* ih = (Ihandle*)ihandle_ptr;
  if (!ih || !iupObjectCheck(ih)) return JNI_FALSE;
  iupAttribSet(ih, "_IUPANDROID_KEYTYPED", NULL);

  int iup_key = iupandroidKeyToIup(android_key_code);
  if (iup_key)
  {
    if (meta_state & AMETA_SHIFT_ON) iup_key = iup_XkeyShift(iup_key);
    if (meta_state & AMETA_CTRL_ON) iup_key = iup_XkeyCtrl(iup_key);
    if (meta_state & AMETA_ALT_ON) iup_key = iup_XkeyAlt(iup_key);
  }
  else if (!(meta_state & (AMETA_ALT_ON | AMETA_CTRL_ON | AMETA_META_ON)) && androidTextIsTypedKey(unicode_char))
    iup_key = (int)unicode_char;
  if (iup_key == 0) return JNI_FALSE;

  /* Android meta_state bit 1 == META_SHIFT_ON. */
  int shift = (meta_state & 0x01) ? 1 : 0;

  int kany_consumed = 0;
  int ret = iupKeyCallKeyCb(ih, iup_key);
  if (ret == IUP_CLOSE) IupExitLoop();
  if (ret == IUP_IGNORE) kany_consumed = 1;
  if (!iupObjectCheck(ih)) return JNI_TRUE;
  if (!kany_consumed && androidTextIsTypedKey(iup_key))
    iupAttribSet(ih, "_IUPANDROID_KEYTYPED", "1");

  if (!kany_consumed && iupKeyProcessNavigation(ih, iup_key, shift))
    return JNI_TRUE;

  return kany_consumed ? JNI_TRUE : JNI_FALSE;
}


JNIEXPORT jint JNICALL Java_io_github_gen2brain_iupgo_IupTextHelper_dispatchSpin(
    JNIEnv* jni_env, jclass cls, jlong ihandle_ptr, jint current, jint direction)
{
  (void)jni_env;
  (void)cls;

  Ihandle* ih = (Ihandle*)ihandle_ptr;
  if (!ih || !iupObjectCheck(ih)) return 0x80000000;

  int inc = iupAttribGet(ih, "SPININC") ? iupAttribGetInt(ih, "SPININC") : 1;
  if (inc <= 0) inc = 1;
  int min = iupAttribGet(ih, "SPINMIN") ? iupAttribGetInt(ih, "SPINMIN") : 0;
  int max = iupAttribGet(ih, "SPINMAX") ? iupAttribGetInt(ih, "SPINMAX") : 100;
  int wrap = iupAttribGetBoolean(ih, "SPINWRAP");
  int automatic = iupAttribGetBoolean(ih, "SPINAUTO");

  if (!automatic)
    current = iupAttribGet(ih, "_IUPANDROID_SPIN_VALUE") ? iupAttribGetInt(ih, "_IUPANDROID_SPIN_VALUE") : min;

  int next = current + direction * inc;
  if (next < min) next = wrap ? max : min;
  if (next > max) next = wrap ? min : max;

  IFni cb = (IFni)IupGetCallback(ih, "SPIN_CB");
  if (cb)
  {
    int ret = cb(ih, next);
    if (ret == IUP_IGNORE) return 0x80000000;
    if (ret == IUP_CLOSE) { IupExitLoop(); return 0x80000000; }
  }

  iupAttribSetInt(ih, "_IUPANDROID_SPIN_VALUE", next);

  /* SPINAUTO=NO: SPIN_CB owns the text; suppress auto-write. */
  if (!automatic) return 0x80000000;
  return next;
}


JNIEXPORT void JNICALL Java_io_github_gen2brain_iupgo_IupTextHelper_dispatchLinkClick(
    JNIEnv* jni_env, jclass cls, jlong ihandle_ptr, jstring url)
{
  (void)cls;
  Ihandle* ih = (Ihandle*)ihandle_ptr;
  if (!ih || !iupObjectCheck(ih) || !url) return;

  const char* utf = iupAndroid_JStringToUtf8(jni_env, url);
  IFns cb = (IFns)IupGetCallback(ih, "LINK_CB");
  if (cb)
  {
    int ret = cb(ih, (char*)utf);
    if (ret == IUP_CLOSE) IupExitLoop();
    else if (ret == IUP_DEFAULT) iupAndroid_TextOpenLink(ih, utf);
  }
  else
    iupAndroid_TextOpenLink(ih, utf);
  free((char*)utf);
}


JNIEXPORT void JNICALL Java_io_github_gen2brain_iupgo_IupTextHelper_dispatchCaret(
    JNIEnv* jni_env, jclass cls, jlong ihandle_ptr, jint pos)
{
  (void)jni_env;
  (void)cls;
  Ihandle* ih = (Ihandle*)ihandle_ptr;
  if (!ih || !iupObjectCheck(ih)) return;

  IFniii cb = (IFniii)IupGetCallback(ih, "CARET_CB");
  if (!cb) return;

  int lin = 1, col = (int)pos + 1;
  if (IupClassMatch(ih, "text"))
    IupTextConvertPosToLinCol(ih, (int)pos, &lin, &col);
  if (cb(ih, lin, col, (int)pos) == IUP_CLOSE) IupExitLoop();
}
