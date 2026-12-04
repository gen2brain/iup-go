/** \file
 * \brief Clipboard for the Android Driver
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <jni.h>

#include "iup.h"
#include "iupcbs.h"

#include "iup_object.h"
#include "iup_str.h"
#include "iup_attrib.h"
#include "iup_image.h"
#include "iup_drv.h"

#include "iupandroid_drv.h"
#include "iupandroid_jnimacros.h"


IUPJNI_DECLARE_CLASS_STATIC(IupClipboardHelper);

static int androidClipboardSetTextAttrib(Ihandle* ih, const char* value)
{
  (void)ih;
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = IUPJNI_FindClass(IupClipboardHelper, jni_env, "io/github/gen2brain/iupgo/IupClipboardHelper");
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "setText", "(Ljava/lang/String;)V");

  jstring j_text = value ? iupAndroid_NewStringUTF(jni_env, value) : NULL;
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, j_text);
  iupAndroid_CheckException(jni_env, "IupClipboardHelper.setText");
  if (j_text) (*jni_env)->DeleteLocalRef(jni_env, j_text);
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
  return 0;
}

static char* androidClipboardGetTextAttrib(Ihandle* ih)
{
  (void)ih;
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = IUPJNI_FindClass(IupClipboardHelper, jni_env, "io/github/gen2brain/iupgo/IupClipboardHelper");
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "getText", "()Ljava/lang/String;");

  jstring j_text = (jstring)(*jni_env)->CallStaticObjectMethod(jni_env, java_class, method_id);
  iupAndroid_CheckException(jni_env, "IupClipboardHelper.getText");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);

  if (!j_text) return NULL;

  const char* chars = iupAndroid_JStringToUtf8(jni_env, j_text);
  char* value = iupStrReturnStr(chars);
  free((char*)chars);
  (*jni_env)->DeleteLocalRef(jni_env, j_text);
  return value;
}

static char* androidClipboardGetTextAvailableAttrib(Ihandle* ih)
{
  (void)ih;
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = IUPJNI_FindClass(IupClipboardHelper, jni_env, "io/github/gen2brain/iupgo/IupClipboardHelper");
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "isTextAvailable", "()Z");

  jboolean available = (*jni_env)->CallStaticBooleanMethod(jni_env, java_class, method_id);
  iupAndroid_CheckException(jni_env, "IupClipboardHelper.isTextAvailable");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
  return iupStrReturnBoolean((int)available);
}

static int androidClipboardSetNativeImageAttrib(Ihandle* ih, const char* value)
{
  (void)ih;
  if (!value) return 0;

  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = IUPJNI_FindClass(IupClipboardHelper, jni_env, "io/github/gen2brain/iupgo/IupClipboardHelper");
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "setImage", "(Landroid/graphics/Bitmap;)Z");
  (*jni_env)->CallStaticBooleanMethod(jni_env, java_class, method_id, (jobject)value);
  iupAndroid_CheckException(jni_env, "IupClipboardHelper.setImage");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
  return 0;
}

static char* androidClipboardGetNativeImageAttrib(Ihandle* ih)
{
  (void)ih;
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = IUPJNI_FindClass(IupClipboardHelper, jni_env, "io/github/gen2brain/iupgo/IupClipboardHelper");
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "getImage", "()Landroid/graphics/Bitmap;");
  jobject bitmap = (*jni_env)->CallStaticObjectMethod(jni_env, java_class, method_id);
  iupAndroid_CheckException(jni_env, "IupClipboardHelper.getImage");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
  if (!bitmap) return NULL;

  /* NATIVEIMAGE contract: the caller owns it, so hand back a global ref */
  jobject global = (*jni_env)->NewGlobalRef(jni_env, bitmap);
  (*jni_env)->DeleteLocalRef(jni_env, bitmap);
  return (char*)global;
}

static int androidClipboardSetImageAttrib(Ihandle* ih, const char* value)
{
  void* bitmap;
  if (!value) return 0;

  bitmap = iupImageGetImage(value, ih, 0, NULL);
  if (!bitmap) return 0;

  return androidClipboardSetNativeImageAttrib(ih, (const char*)bitmap);
}

static char* androidClipboardGetImageAvailableAttrib(Ihandle* ih)
{
  (void)ih;
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = IUPJNI_FindClass(IupClipboardHelper, jni_env, "io/github/gen2brain/iupgo/IupClipboardHelper");
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "isImageAvailable", "()Z");
  jboolean available = (*jni_env)->CallStaticBooleanMethod(jni_env, java_class, method_id);
  iupAndroid_CheckException(jni_env, "IupClipboardHelper.isImageAvailable");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
  return iupStrReturnBoolean(available == JNI_TRUE);
}

static int androidClipboardSetAddFormatAttrib(Ihandle* ih, const char* value)
{
  (void)ih; (void)value;
  return 0;
}

static char* androidClipboardGetFormatAvailableAttrib(Ihandle* ih)
{
  char* format = iupAttribGetStr(ih, "FORMAT");
  if (!format)
    return NULL;

  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = IUPJNI_FindClass(IupClipboardHelper, jni_env, "io/github/gen2brain/iupgo/IupClipboardHelper");
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "isFormatAvailable", "(Ljava/lang/String;)Z");

  jstring j_mime = iupAndroid_NewStringUTF(jni_env, format);
  jboolean available = (*jni_env)->CallStaticBooleanMethod(jni_env, java_class, method_id, j_mime);
  iupAndroid_CheckException(jni_env, "IupClipboardHelper.isFormatAvailable");
  (*jni_env)->DeleteLocalRef(jni_env, j_mime);
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
  return iupStrReturnBoolean((int)available);
}

static int androidClipboardSetFormatDataStringAttrib(Ihandle* ih, const char* value)
{
  char* format = iupAttribGetStr(ih, "FORMAT");
  if (!format)
    return 0;

  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = IUPJNI_FindClass(IupClipboardHelper, jni_env, "io/github/gen2brain/iupgo/IupClipboardHelper");
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "setFormatData", "(Ljava/lang/String;Ljava/lang/String;)V");

  jstring j_mime = iupAndroid_NewStringUTF(jni_env, format);
  jstring j_text = value ? iupAndroid_NewStringUTF(jni_env, value) : NULL;
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, j_mime, j_text);
  iupAndroid_CheckException(jni_env, "IupClipboardHelper.setFormatData");
  if (j_text) (*jni_env)->DeleteLocalRef(jni_env, j_text);
  (*jni_env)->DeleteLocalRef(jni_env, j_mime);
  (*jni_env)->DeleteLocalRef(jni_env, java_class);

  if (value)
    iupAttribSetInt(ih, "FORMATDATASIZE", (int)strlen(value) + 1);
  return 0;
}

static char* androidClipboardGetFormatDataStringAttrib(Ihandle* ih)
{
  char* format = iupAttribGetStr(ih, "FORMAT");
  if (!format)
    return NULL;

  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = IUPJNI_FindClass(IupClipboardHelper, jni_env, "io/github/gen2brain/iupgo/IupClipboardHelper");
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "getFormatData", "(Ljava/lang/String;)Ljava/lang/String;");

  jstring j_mime = iupAndroid_NewStringUTF(jni_env, format);
  jstring j_text = (jstring)(*jni_env)->CallStaticObjectMethod(jni_env, java_class, method_id, j_mime);
  iupAndroid_CheckException(jni_env, "IupClipboardHelper.getFormatData");
  (*jni_env)->DeleteLocalRef(jni_env, j_mime);
  (*jni_env)->DeleteLocalRef(jni_env, java_class);

  if (!j_text)
  {
    iupAttribSetInt(ih, "FORMATDATASIZE", 0);
    return NULL;
  }

  const char* chars = iupAndroid_JStringToUtf8(jni_env, j_text);
  char* value = iupStrReturnStr(chars);
  iupAttribSetInt(ih, "FORMATDATASIZE", (int)strlen(chars) + 1);
  free((char*)chars);
  (*jni_env)->DeleteLocalRef(jni_env, j_text);
  return value;
}

static int android_clipboard_watch = 0;

JNIEXPORT void JNICALL Java_io_github_gen2brain_iupgo_IupClipboardHelper_dispatchClipboardChanged(JNIEnv* jni_env, jclass cls)
{
  IFidle cb = (IFidle)IupGetFunction("CLIPBOARDCHANGED_CB");
  (void)jni_env; (void)cls;
  if (cb && cb() == IUP_CLOSE)
    IupExitLoop();
}

IUP_SDK_API void iupdrvSetClipboardChangedFunction(Icallback func)
{
  JNIEnv* jni_env;
  jclass java_class;
  jmethodID method_id;
  int enable = func != NULL;

  if (enable == android_clipboard_watch)
    return;
  android_clipboard_watch = enable;

  jni_env = iupAndroid_GetEnvThreadSafe();
  java_class = IUPJNI_FindClass(IupClipboardHelper, jni_env, "io/github/gen2brain/iupgo/IupClipboardHelper");
  method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "setWatch", "(Z)V");
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, (jboolean)(enable ? JNI_TRUE : JNI_FALSE));
  iupAndroid_CheckException(jni_env, "IupClipboardHelper.setWatch");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
}

Ihandle* IupClipboard(void)
{
  return IupCreate("clipboard");
}

Iclass* iupClipboardNewClass(void)
{
  Iclass* ic = iupClassNew(NULL);

  ic->name = "clipboard";
  ic->format = NULL;
  ic->nativetype = IUP_TYPEOTHER;
  ic->childtype = IUP_CHILDNONE;
  ic->is_interactive = 0;

  ic->New = iupClipboardNewClass;

  iupClassRegisterAttribute(ic, "TEXT", androidClipboardGetTextAttrib, androidClipboardSetTextAttrib, NULL, NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TEXTAVAILABLE", androidClipboardGetTextAvailableAttrib, NULL, NULL, NULL, IUPAF_READONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  /* custom FORMAT strings ride a ClipData custom MIME on a text item; image and binary FORMATDATA would need a ContentProvider */
  iupClassRegisterAttribute(ic, "NATIVEIMAGE", androidClipboardGetNativeImageAttrib, androidClipboardSetNativeImageAttrib, NULL, NULL, IUPAF_NO_STRING|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "IMAGE", NULL, androidClipboardSetImageAttrib, NULL, NULL, IUPAF_IHANDLENAME|IUPAF_WRITEONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "IMAGEAVAILABLE", androidClipboardGetImageAvailableAttrib, NULL, NULL, NULL, IUPAF_READONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FILES", NULL, NULL, NULL, NULL, IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FILESAVAILABLE", NULL, NULL, NULL, NULL, IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ADDFORMAT", NULL, androidClipboardSetAddFormatAttrib, NULL, NULL, IUPAF_WRITEONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FORMAT", NULL, NULL, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FORMATAVAILABLE", androidClipboardGetFormatAvailableAttrib, NULL, NULL, NULL, IUPAF_READONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FORMATDATA", NULL, NULL, NULL, NULL, IUPAF_NOT_SUPPORTED|IUPAF_NO_STRING|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FORMATDATASTRING", androidClipboardGetFormatDataStringAttrib, androidClipboardSetFormatDataStringAttrib, NULL, NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FORMATDATASIZE", NULL, NULL, NULL, NULL, IUPAF_NO_INHERIT);

  return ic;
}
