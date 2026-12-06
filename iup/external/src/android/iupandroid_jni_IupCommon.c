/** \file
 * \brief JNI bridge: IupCommon (Java -> C generic Ihandle/attrib/callback access).
 *
 * See Copyright Notice in "iup.h"
 */

#include <jni.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "iup.h"
#include "iupcbs.h"

#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_drvinfo.h"
#include "iup_key.h"

#include "iupandroid_drv.h"

/* AMETA_* mirrors android.view.KeyEvent meta flags. */
#define AMETA_SHIFT_ON  0x0001
#define AMETA_ALT_ON    0x0002
#define AMETA_CTRL_ON   0x1000
#define AMETA_META_ON   0x10000

static void androidGlobalFillStatus(char* status, int meta_state, int button_state)
{
  memcpy(status, IUPKEY_STATUS_INIT, IUPKEY_STATUS_SIZE);
  if (meta_state & AMETA_SHIFT_ON) iupKEY_SETSHIFT(status);
  if (meta_state & AMETA_CTRL_ON)  iupKEY_SETCONTROL(status);
  if (meta_state & AMETA_ALT_ON)   iupKEY_SETALT(status);
  if (meta_state & AMETA_META_ON)  iupKEY_SETSYS(status);
  if (button_state & 1)  iupKEY_SETBUTTON1(status);
  if (button_state & 2)  iupKEY_SETBUTTON2(status);
  if (button_state & 4)  iupKEY_SETBUTTON3(status);
  if (button_state & 8)  iupKEY_SETBUTTON4(status);
  if (button_state & 16) iupKEY_SETBUTTON5(status);
}

JNIEXPORT void JNICALL Java_io_github_gen2brain_iupgo_IupCommon_dispatchGlobalButton(JNIEnv* env, jclass cls, jint button, jint pressed, jint x, jint y, jint meta_state)
{
  (void)env; (void)cls;
  IFiiiis cb = (IFiiiis)IupGetFunction("GLOBALBUTTON_CB");
  if (!cb) return;
  char status[IUPKEY_STATUS_SIZE];
  androidGlobalFillStatus(status, meta_state, pressed ? (1 << (button - IUP_BUTTON1)) : 0);
  cb(button, pressed, iupAndroid_PxToDpRound(x), iupAndroid_PxToDpRound(y), status);
}

JNIEXPORT void JNICALL Java_io_github_gen2brain_iupgo_IupCommon_dispatchGlobalMotion(JNIEnv* env, jclass cls, jint x, jint y, jint meta_state, jint button_state)
{
  (void)env; (void)cls;
  IFiis cb = (IFiis)IupGetFunction("GLOBALMOTION_CB");
  if (!cb) return;
  char status[IUPKEY_STATUS_SIZE];
  androidGlobalFillStatus(status, meta_state, button_state);
  cb(iupAndroid_PxToDpRound(x), iupAndroid_PxToDpRound(y), status);
}

JNIEXPORT void JNICALL Java_io_github_gen2brain_iupgo_IupCommon_dispatchGlobalKey(JNIEnv* env, jclass cls, jint keycode, jint unicode, jint meta_state, jint pressed)
{
  (void)env; (void)cls;
  IFii cb = (IFii)IupGetFunction("GLOBALKEYPRESS_CB");
  if (!cb) return;
  int code = iupandroidKeyDecode(keycode, unicode, meta_state);
  if (code != 0) cb(code, pressed);
}


JNIEXPORT void JNICALL Java_io_github_gen2brain_iupgo_IupCommon_dispatchFocus(JNIEnv* jni_env, jclass cls, jlong ihandle_ptr, jboolean has_focus)
{
  Ihandle* ih = (Ihandle*)(intptr_t)ihandle_ptr;
  (void)jni_env; (void)cls;

  iupandroidFocusInOutEvent(ih, has_focus ? 1 : 0);
}

JNIEXPORT jboolean JNICALL Java_io_github_gen2brain_iupgo_IupCommon_dispatchKeyDown(JNIEnv* jni_env, jclass cls, jlong ihandle_ptr, jint key_code, jint meta_state)
{
  Ihandle* ih = (Ihandle*)(intptr_t)ihandle_ptr;
  int code, ret;
  (void)jni_env; (void)cls;

  if (!ih || !iupObjectCheck(ih))
    return JNI_FALSE;

  code = iupandroidKeyToIup((int)key_code);
  if (!code)
    return JNI_FALSE;
  if (meta_state & 0x0001) code = iup_XkeyShift(code);
  if (meta_state & 0x1000) code = iup_XkeyCtrl(code);
  if (meta_state & 0x0002) code = iup_XkeyAlt(code);

  ret = iupKeyCallKeyCb(ih, code);
  if (ret == IUP_CLOSE) { IupExitLoop(); return JNI_TRUE; }
  if (ret == IUP_IGNORE || !iupObjectCheck(ih)) return JNI_TRUE;

  return iupKeyProcessNavigation(ih, code, (meta_state & 0x0001) ? 1 : 0) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_io_github_gen2brain_iupgo_IupCommon_RetainIhandle(JNIEnv* jni_env, jclass cls, jobject the_widget, jlong ihandle_ptr)
{
  (void)cls;
  iupAndroid_RetainIhandle(jni_env, the_widget, (Ihandle*)(intptr_t)ihandle_ptr);
}

JNIEXPORT void JNICALL Java_io_github_gen2brain_iupgo_IupCommon_ReleaseIhandle(JNIEnv* jni_env, jclass cls, jlong ihandle_ptr)
{
  (void)cls;
  iupAndroid_ReleaseIhandle(jni_env, (Ihandle*)(intptr_t)ihandle_ptr);
}

JNIEXPORT jobject JNICALL Java_io_github_gen2brain_iupgo_IupCommon_GetObjectFromIhandle(JNIEnv* jni_env, jclass cls, jlong ihandle_ptr)
{
  (void)jni_env;
  (void)cls;
  Ihandle* ih = (Ihandle*)(intptr_t)ihandle_ptr;
  if (!ih || !iupObjectCheck(ih)) return NULL;
  return iupAndroid_RealNativeHandle(ih);
}

JNIEXPORT jstring JNICALL Java_io_github_gen2brain_iupgo_IupCommon_nativeIupAttribGet(JNIEnv* jni_env, jclass cls, jlong ihandle_ptr, jstring j_key_string)
{
  (void)cls;
  Ihandle* ih = (Ihandle*)(intptr_t)ihandle_ptr;
  if (!ih || j_key_string == NULL)
    return NULL;

  const char* key_string = iupAndroid_JStringToUtf8(jni_env, j_key_string);
  char* value_string = iupAttribGet(ih, key_string);
  free((char*)key_string);

  if (value_string != NULL && *value_string != 0)
    return iupAndroid_NewStringUTF(jni_env, value_string);
  return NULL;
}

JNIEXPORT void JNICALL Java_io_github_gen2brain_iupgo_IupCommon_nativeIupAttribSet(JNIEnv* jni_env, jclass cls, jlong ihandle_ptr, jstring j_key_string, jstring j_value_string)
{
  (void)cls;
  Ihandle* ih = (Ihandle*)(intptr_t)ihandle_ptr;
  if (!ih || j_key_string == NULL)
    return;

  const char* key_string = iupAndroid_JStringToUtf8(jni_env, j_key_string);
  const char* value_string = j_value_string ? iupAndroid_JStringToUtf8(jni_env, j_value_string) : NULL;

  iupAttribSet(ih, key_string, value_string);

  if (value_string != NULL)
    free((char*)value_string);
  free((char*)key_string);
}

JNIEXPORT jint JNICALL Java_io_github_gen2brain_iupgo_IupCommon_nativeIupAttribGetInt(JNIEnv* jni_env, jclass cls, jlong ihandle_ptr, jstring j_key_string)
{
  (void)cls;
  Ihandle* ih = (Ihandle*)(intptr_t)ihandle_ptr;
  if (!ih || j_key_string == NULL)
    return 0;

  const char* key_string = iupAndroid_JStringToUtf8(jni_env, j_key_string);
  int value_int = iupAttribGetInt(ih, key_string);
  free((char*)key_string);

  return (jint)value_int;
}

JNIEXPORT void JNICALL Java_io_github_gen2brain_iupgo_IupCommon_nativeIupAttribSetInt(JNIEnv* jni_env, jclass cls, jlong ihandle_ptr, jstring j_key_string, jint j_value_int)
{
  (void)cls;
  Ihandle* ih = (Ihandle*)(intptr_t)ihandle_ptr;
  if (!ih || j_key_string == NULL)
    return;

  const char* key_string = iupAndroid_JStringToUtf8(jni_env, j_key_string);
  iupAttribSetInt(ih, key_string, (int)j_value_int);
  free((char*)key_string);
}

/* -15 signals "no callback registered"; IUP returns -4..0, user codes are >= 0. */
JNIEXPORT jint JNICALL Java_io_github_gen2brain_iupgo_IupCommon_HandleIupCallback(JNIEnv* jni_env, jclass cls, jlong ihandle_ptr, jstring j_key_string)
{
  (void)cls;
  int ret_val = -15;

  Ihandle* ih = (Ihandle*)(intptr_t)ihandle_ptr;
  if (!ih || !iupObjectCheck(ih) || j_key_string == NULL)
    return ret_val;

  const char* key_string = iupAndroid_JStringToUtf8(jni_env, j_key_string);
  Icallback callback_function = IupGetCallback(ih, key_string);
  free((char*)key_string);

  if (callback_function)
  {
    ret_val = callback_function(ih);
    if (ret_val == IUP_CLOSE)
      IupExitLoop();
  }

  return ret_val;
}

JNIEXPORT jint JNICALL Java_io_github_gen2brain_iupgo_IupCommon_HandleIupCallbackInt(JNIEnv* jni_env, jclass cls, jlong ihandle_ptr, jstring j_key_string, jint arg)
{
  (void)cls;
  int ret_val = -15;

  Ihandle* ih = (Ihandle*)(intptr_t)ihandle_ptr;
  if (!ih || !iupObjectCheck(ih) || j_key_string == NULL)
    return ret_val;

  const char* key_string = iupAndroid_JStringToUtf8(jni_env, j_key_string);
  IFni callback_function = (IFni)IupGetCallback(ih, key_string);
  free((char*)key_string);

  if (callback_function)
  {
    ret_val = callback_function(ih, (int)arg);
    if (ret_val == IUP_CLOSE)
      IupExitLoop();
  }

  return ret_val;
}

JNIEXPORT jint JNICALL Java_io_github_gen2brain_iupgo_IupCommon_DoResize(JNIEnv* jni_env, jclass cls, jlong ihandle_ptr, jint x, jint y, jint width, jint height)
{
  (void)jni_env;
  (void)cls;
  (void)x;
  (void)y;

  Ihandle* ih = (Ihandle*)(intptr_t)ihandle_ptr;
  if (!ih || !iupObjectCheck(ih)) return IUP_DEFAULT;

  int ret = IUP_DEFAULT;
  IFnii cb = (IFnii)IupGetCallback(ih, "RESIZE_CB");

  /* a canvas is sized by the layout, only the dialog takes its size from Android */
  if (ih->iclass->nativetype != IUP_TYPEDIALOG)
    return cb ? cb(ih, ih->currentwidth, ih->currentheight) : ret;

  int w = iupAndroid_PxToDpRound((float)width);
  int h = iupAndroid_PxToDpRound((float)height);
  if (cb)
    ret = cb(ih, w, h);
  /* SHRINK=YES would otherwise squeeze content into the viewport; let it overflow so NestedScrollView pans. */
  if (ih->firstchild && ih->firstchild->naturalheight > h) h = ih->firstchild->naturalheight;
  ih->currentwidth = w;
  ih->currentheight = h;
  iupAttribSetInt(ih, "_IUPANDROID_VIEW_W", w);
  iupAttribSetInt(ih, "_IUPANDROID_VIEW_H", iupAndroid_PxToDpRound((float)height));
  if (ret != IUP_IGNORE)
    IupRefresh(ih);
  return ret;
}
