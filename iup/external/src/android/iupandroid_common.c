/** \file
 * \brief Android Base Functions
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <limits.h>
#include <math.h>
#include <unistd.h>

#include <jni.h>
#include <pthread.h>
#include <android/log.h>

#include "iup.h"
#include "iupcbs.h"
#include "iupkey.h"

#include "iup_object.h"
#include "iup_childtree.h"
#include "iup_key.h"
#include "iup_str.h"
#include "iup_class.h"
#include "iup_attrib.h"
#include "iup_focus.h"
#include "iup_image.h"
#include "iup_drv.h"
#include "iup_dialog.h"

#include "iupandroid_drv.h"
#include "iupandroid_jnimacros.h"
#include "iupandroid_jnicacheglobals.h"


static JavaVM* s_javaVM = NULL;
static pthread_key_t s_attachThreadKey;

/* Pre-cached from JNI_OnLoad: background-thread FindClass can't reach app classes. */
IUPJNI_DECLARE_CLASS_STATIC(IupApplication);
IUPJNI_DECLARE_CLASS_STATIC(IupPostMessage);
/* Global so iupandroid_font.c's iupdrvGetSystemFont hits a populated cache. */
IUPJNI_DECLARE_CLASS_GLOBAL(IupFontHelper);
IUPJNI_DECLARE_CLASS_GLOBAL(IupTimerHelper);

static void iupAndroid_ThreadDestroyed(void* user_data)
{
  JNIEnv* jni_env = (JNIEnv*)user_data;
  if (jni_env != NULL)
  {
    (*s_javaVM)->DetachCurrentThread(s_javaVM);
    pthread_setspecific(s_attachThreadKey, NULL);
  }
}

JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* java_vm, void* reserved)
{
  (void)reserved;

  s_javaVM = java_vm;

  if (pthread_key_create(&s_attachThreadKey, iupAndroid_ThreadDestroyed) != 0)
  {
    __android_log_print(ANDROID_LOG_ERROR, "Iup", "Error initializing pthread key");
  }

  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();

  jclass tmp;
  tmp = IUPJNI_FindClass(IupApplication, jni_env, "io/github/gen2brain/iupgo/IupApplication");
  (*jni_env)->DeleteLocalRef(jni_env, tmp);
  tmp = IUPJNI_FindClass(IupPostMessage, jni_env, "io/github/gen2brain/iupgo/IupPostMessage");
  (*jni_env)->DeleteLocalRef(jni_env, tmp);
  tmp = IUPJNI_FindClass(IupCommon, jni_env, "io/github/gen2brain/iupgo/IupCommon");
  (*jni_env)->DeleteLocalRef(jni_env, tmp);
  tmp = IUPJNI_FindClass(IupFontHelper, jni_env, "io/github/gen2brain/iupgo/IupFontHelper");
  (*jni_env)->DeleteLocalRef(jni_env, tmp);
  tmp = IUPJNI_FindClass(IupTimerHelper, jni_env, "io/github/gen2brain/iupgo/IupTimerHelper");
  (*jni_env)->DeleteLocalRef(jni_env, tmp);

  iupAndroid_OpenInit();

  return JNI_VERSION_1_6;
}

JNIEnv* iupAndroid_GetEnvThreadSafe(void)
{
  JNIEnv* jni_env = NULL;

  int get_env_stat = (*s_javaVM)->GetEnv(s_javaVM, (void**)&jni_env, JNI_VERSION_1_6);
  if (get_env_stat == JNI_EDETACHED)
  {
    jint attach_status = (*s_javaVM)->AttachCurrentThread(s_javaVM, &jni_env, NULL);
    if (attach_status != 0)
    {
      __android_log_print(ANDROID_LOG_ERROR, "Iup", "AttachCurrentThread failed");
    }

    /* destructor only fires when the TLS value is non-NULL */
    pthread_setspecific(s_attachThreadKey, (void*)jni_env);
  }
  else if (get_env_stat == JNI_EVERSION)
  {
    __android_log_print(ANDROID_LOG_ERROR, "Iup", "GetEnv version not supported");
  }

  return jni_env;
}

void iupAndroid_CheckException(JNIEnv* jni_env, const char* tag)
{
  if (!(*jni_env)->ExceptionCheck(jni_env))
    return;
  __android_log_print(ANDROID_LOG_ERROR, "Iup", "JNI exception in %s", tag ? tag : "<no tag>");
  (*jni_env)->ExceptionDescribe(jni_env);
  (*jni_env)->ExceptionClear(jni_env);
}

void iupAndroid_RetainIhandle(JNIEnv* jni_env, jobject native_widget, Ihandle* ih)
{
  if (ih)
  {
    ih->handle = (*jni_env)->NewGlobalRef(jni_env, native_widget);
  }
}

void iupAndroid_ReleaseIhandle(JNIEnv* jni_env, Ihandle* ih)
{
  if (ih && ih->handle)
  {
    (*jni_env)->DeleteGlobalRef(jni_env, ih->handle);
    ih->handle = NULL;
  }
}

/* IupApplication singleton, cached as a global ref; returns a fresh LocalRef. */
jobject iupAndroid_GetApplication(JNIEnv* jni_env)
{
  static jobject s_applicationObject = NULL;
  jobject ret_object = NULL;

  if (s_applicationObject == NULL)
  {
    IUPJNI_DECLARE_METHOD_ID_STATIC(IupApplication_getIupApplication);
    jclass java_class;
    jmethodID method_id;

    java_class = IUPJNI_FindClass(IupApplication, jni_env, "io/github/gen2brain/iupgo/IupApplication");
    method_id = IUPJNI_GetStaticMethodID(IupApplication_getIupApplication, jni_env, java_class, "getIupApplication", "()Lio/github/gen2brain/iupgo/IupApplication;");
    ret_object = (*jni_env)->CallStaticObjectMethod(jni_env, java_class, method_id);
    iupAndroid_CheckException(jni_env, "IupApplication.getIupApplication");

    s_applicationObject = (*jni_env)->NewGlobalRef(jni_env, ret_object);
    (*jni_env)->DeleteLocalRef(jni_env, java_class);
  }
  else
  {
    ret_object = (*jni_env)->NewLocalRef(jni_env, s_applicationObject);
  }

  return ret_object;
}

/* not cached: current Activity changes over the app lifetime (back, new Intent, etc) */
jobject iupAndroid_GetCurrentActivity(JNIEnv* jni_env)
{
  IUPJNI_DECLARE_METHOD_ID_STATIC(IupApplication_getCurrentActivity);
  jclass java_class;
  jmethodID method_id;
  jobject ret_object = NULL;

  jobject application_object = iupAndroid_GetApplication(jni_env);

  java_class = IUPJNI_FindClass(IupApplication, jni_env, "io/github/gen2brain/iupgo/IupApplication");
  method_id = IUPJNI_GetMethodID(IupApplication_getCurrentActivity, jni_env, java_class, "getCurrentActivity", "()Landroid/app/Activity;");
  ret_object = (*jni_env)->CallObjectMethod(jni_env, application_object, method_id);
  iupAndroid_CheckException(jni_env, "IupApplication.getCurrentActivity");

  (*jni_env)->DeleteLocalRef(jni_env, java_class);
  (*jni_env)->DeleteLocalRef(jni_env, application_object);

  return ret_object;
}

void iupAndroid_AddWidgetToParent(JNIEnv* jni_env, Ihandle* ih)
{
  jclass java_class;
  jmethodID method_id;

  jobject parent_native_handle = iupChildTreeGetNativeParentHandle(ih);
  jobject child_handle = ih->handle;

  java_class = IUPJNI_FindClass(IupCommon, jni_env, "io/github/gen2brain/iupgo/IupCommon");
  method_id = IUPJNI_GetStaticMethodID(IupCommon_addWidgetToParent, jni_env, java_class, "addWidgetToParent", "(Ljava/lang/Object;Ljava/lang/Object;)V");
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, parent_native_handle, child_handle);
  iupAndroid_CheckException(jni_env, "IupCommon.addWidgetToParent");

  method_id = IUPJNI_GetStaticMethodID(IupCommon_attachFocusListener, jni_env, java_class, "attachFocusListener", "(Ljava/lang/Object;J)V");
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, child_handle, (jlong)(intptr_t)ih);
  iupAndroid_CheckException(jni_env, "IupCommon.attachFocusListener");

  (*jni_env)->DeleteLocalRef(jni_env, java_class);
}

void iupAndroid_RemoveFromParent(JNIEnv* jni_env, Ihandle* ih)
{
  jclass java_class = IUPJNI_FindClass(IupCommon, jni_env, "io/github/gen2brain/iupgo/IupCommon");
  jmethodID method_id = IUPJNI_GetStaticMethodID(IupCommon_removeWidgetFromParent, jni_env, java_class, "removeWidgetFromParent", "(J)V");
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, (jlong)(intptr_t)ih);
  iupAndroid_CheckException(jni_env, "IupCommon.removeWidgetFromParent");

  (*jni_env)->DeleteLocalRef(jni_env, java_class);
}

float iupAndroid_GetDisplayDensity(void)
{
  static float cached = 0.0f;
  if (cached > 0.0f)
    return cached;

  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = IUPJNI_FindClass(IupCommon, jni_env, "io/github/gen2brain/iupgo/IupCommon");
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "getDisplayDensity", "()F");
  jfloat density = (*jni_env)->CallStaticFloatMethod(jni_env, java_class, method_id);
  iupAndroid_CheckException(jni_env, "IupCommon.getDisplayDensity");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);

  cached = (float)density;
  if (cached <= 0.0f) cached = 1.0f;
  return cached;
}

int iupAndroid_DpToPx(int dp)
{
  return (int)lroundf((float)dp * iupAndroid_GetDisplayDensity());
}

int iupAndroid_PxToDp(float px)
{
  return (int)ceilf(px / iupAndroid_GetDisplayDensity() - 0.001f);  /* float noise on exact multiples */
}

int iupAndroid_PxToDpRound(float px)
{
  return (int)lroundf(px / iupAndroid_GetDisplayDensity());
}

void iupAndroid_DpToPxRect(int x, int y, int w, int h, int* px_x, int* px_y, int* px_w, int* px_h)
{
  *px_x = iupAndroid_DpToPx(x);
  *px_y = iupAndroid_DpToPx(y);
  *px_w = iupAndroid_DpToPx(x + w) - *px_x;
  *px_h = iupAndroid_DpToPx(y + h) - *px_y;
}

/* Cached empty-MaterialButton size, pairs with IupFontHelper.measureButtonText. */
void iupAndroid_GetButtonBorderSize(int* w, int* h)
{
  static int cached_w = -1;
  static int cached_h = -1;

  if (cached_w < 0)
  {
    JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
    jclass java_class = IUPJNI_FindClass(IupFontHelper, jni_env, "io/github/gen2brain/iupgo/IupFontHelper");
    jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "getButtonBorderSize", "()Landroid/graphics/Rect;");
    jobject j_rect = (*jni_env)->CallStaticObjectMethod(jni_env, java_class, method_id);
    iupAndroid_CheckException(jni_env, "IupFontHelper.getButtonBorderSize");

    jclass rect_class = (*jni_env)->GetObjectClass(jni_env, j_rect);
    jmethodID width_id = (*jni_env)->GetMethodID(jni_env, rect_class, "width", "()I");
    jmethodID height_id = (*jni_env)->GetMethodID(jni_env, rect_class, "height", "()I");
    cached_w = iupAndroid_PxToDp((int)(*jni_env)->CallIntMethod(jni_env, j_rect, width_id));
    cached_h = iupAndroid_PxToDp((int)(*jni_env)->CallIntMethod(jni_env, j_rect, height_id));

    (*jni_env)->DeleteLocalRef(jni_env, rect_class);
    (*jni_env)->DeleteLocalRef(jni_env, j_rect);
    (*jni_env)->DeleteLocalRef(jni_env, java_class);
  }

  if (w) *w = cached_w;
  if (h) *h = cached_h;
}

IUP_SDK_API char* iupAndroid_JStringToUtf8(JNIEnv* jni_env, jstring j_string)
{
  jsize len, i;
  jchar* units;
  unsigned char* str;
  unsigned char* d;

  if (j_string == NULL)
    return NULL;

  len = (*jni_env)->GetStringLength(jni_env, j_string);
  units = (jchar*)malloc((len + 1) * sizeof(jchar));
  str = (unsigned char*)malloc(len * 3 + 1);
  if (!units || !str)
  {
    free(units);
    free(str);
    return NULL;
  }
  (*jni_env)->GetStringRegion(jni_env, j_string, 0, len, units);

  d = str;
  for (i = 0; i < len; i++)
  {
    unsigned int c = units[i];
    if (c >= 0xD800 && c <= 0xDBFF && i + 1 < len && units[i + 1] >= 0xDC00 && units[i + 1] <= 0xDFFF)
    {
      c = 0x10000 + ((c - 0xD800) << 10) + (units[i + 1] - 0xDC00);
      i++;
    }
    else if (c >= 0xD800 && c <= 0xDFFF)
      c = 0xFFFD;

    if (c < 0x80)
      *d++ = (unsigned char)c;
    else if (c < 0x800)
    {
      *d++ = (unsigned char)(0xC0 | (c >> 6));
      *d++ = (unsigned char)(0x80 | (c & 0x3F));
    }
    else if (c < 0x10000)
    {
      *d++ = (unsigned char)(0xE0 | (c >> 12));
      *d++ = (unsigned char)(0x80 | ((c >> 6) & 0x3F));
      *d++ = (unsigned char)(0x80 | (c & 0x3F));
    }
    else
    {
      *d++ = (unsigned char)(0xF0 | (c >> 18));
      *d++ = (unsigned char)(0x80 | ((c >> 12) & 0x3F));
      *d++ = (unsigned char)(0x80 | ((c >> 6) & 0x3F));
      *d++ = (unsigned char)(0x80 | (c & 0x3F));
    }
  }
  *d = 0;
  free(units);
  return (char*)str;
}

char* iupAndroid_JStringToReturnStr(JNIEnv* jni_env, jstring j_string)
{
  char* value = NULL;
  char* c_string;

  if (j_string == NULL)
    return NULL;

  c_string = iupAndroid_JStringToUtf8(jni_env, j_string);
  if (c_string != NULL)
  {
    value = iupStrReturnStr(c_string);
    free(c_string);
  }
  (*jni_env)->DeleteLocalRef(jni_env, j_string);
  return value;
}

static int androidUtf8SequenceLength(const unsigned char* s)
{
  unsigned char c = s[0];
  int len, i;

  if (c < 0x80)
    return 1;
  if (c >= 0xC2 && c <= 0xDF)
    len = 2;
  else if (c >= 0xE0 && c <= 0xEF)
    len = 3;
  else if (c >= 0xF0 && c <= 0xF4)
    len = 4;
  else
    return 0;

  for (i = 1; i < len; i++)
  {
    if ((s[i] & 0xC0) != 0x80)
      return 0;
  }

  if ((c == 0xE0 && s[1] < 0xA0) || (c == 0xED && s[1] > 0x9F) ||
      (c == 0xF0 && s[1] < 0x90) || (c == 0xF4 && s[1] > 0x8F))
    return 0;

  return len;
}

IUP_SDK_API jstring iupAndroid_NewStringUTF(JNIEnv* jni_env, const char* str)
{
  const unsigned char* s = (const unsigned char*)str;
  jstring j_string;
  char* valid;
  char* d;

  if (!str)
    return NULL;

  while (*s)
  {
    int len = androidUtf8SequenceLength(s);
    if (!len)
      break;
    s += len;
  }

  if (!*s)
    return (*jni_env)->NewStringUTF(jni_env, str);

  valid = (char*)malloc(strlen(str) * 3 + 1);
  if (!valid)
    return (*jni_env)->NewStringUTF(jni_env, "");

  s = (const unsigned char*)str;
  d = valid;
  while (*s)
  {
    int len = androidUtf8SequenceLength(s);
    if (len)
    {
      memcpy(d, s, len);
      d += len;
      s += len;
    }
    else
    {
      memcpy(d, "\xef\xbf\xbd", 3);
      d += 3;
      s++;
    }
  }
  *d = 0;

  j_string = (*jni_env)->NewStringUTF(jni_env, valid);
  free(valid);
  return j_string;
}

IUP_SDK_API void iupdrvActivate(Ihandle* ih)
{
  if (!ih || !ih->handle) return;
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = IUPJNI_FindClass(IupCommon, jni_env, "io/github/gen2brain/iupgo/IupCommon");
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "performClick", "(Ljava/lang/Object;)V");
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, (jobject)ih->handle);
  iupAndroid_CheckException(jni_env, "IupCommon.performClick");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
}

IUP_SDK_API void iupdrvReparent(Ihandle* ih)
{
  if (!ih || !ih->handle) return;
  /* native-parent resolution skips TYPE_VOID and uses per-child inner containers (Tabs) */
  jobject parent_handle = (jobject)iupChildTreeGetNativeParentHandle(ih);
  if (!parent_handle || (intptr_t)parent_handle == -1) return;
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = IUPJNI_FindClass(IupCommon, jni_env, "io/github/gen2brain/iupgo/IupCommon");
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "reparentTo", "(JLjava/lang/Object;)V");
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, (jlong)(intptr_t)ih, parent_handle);
  iupAndroid_CheckException(jni_env, "IupCommon.reparentTo");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
}

IUP_SDK_API void iupdrvBaseLayoutUpdateMethod(Ihandle* ih)
{
  jobject child_handle = ih->handle;
  int x, y, w, h;
  iupAndroid_DpToPxRect(ih->x, ih->y, ih->currentwidth, ih->currentheight, &x, &y, &w, &h);

  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = IUPJNI_FindClass(IupCommon, jni_env, "io/github/gen2brain/iupgo/IupCommon");
  jmethodID method_id = IUPJNI_GetStaticMethodID(IupCommon_setWidgetPosition, jni_env, java_class, "setWidgetPosition", "(Ljava/lang/Object;IIII)V");
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, child_handle, (jint)x, (jint)y, (jint)w, (jint)h);
  iupAndroid_CheckException(jni_env, "IupCommon.setWidgetPosition");

  (*jni_env)->DeleteLocalRef(jni_env, java_class);
}

IUP_SDK_API void iupdrvBaseUnMapMethod(Ihandle* ih)
{
  if (!ih || !ih->handle) return;
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  iupAndroid_RemoveFromParent(jni_env, ih);
  iupAndroid_ReleaseIhandle(jni_env, ih);
}

static void androidCommonGetObjectScreenLocation(jobject widget, int* sx, int* sy)
{
  *sx = 0;
  *sy = 0;
  if (!widget) return;

  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = IUPJNI_FindClass(IupCommon, jni_env, "io/github/gen2brain/iupgo/IupCommon");
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "getScreenLocation", "(Ljava/lang/Object;)[I");
  jintArray arr = (jintArray)(*jni_env)->CallStaticObjectMethod(jni_env, java_class, method_id, widget);
  iupAndroid_CheckException(jni_env, "IupCommon.getScreenLocation");
  if (arr)
  {
    jint vals[2];
    (*jni_env)->GetIntArrayRegion(jni_env, arr, 0, 2, vals);
    *sx = iupAndroid_PxToDpRound((int)vals[0]);
    *sy = iupAndroid_PxToDpRound((int)vals[1]);
    (*jni_env)->DeleteLocalRef(jni_env, arr);
  }
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
}

static void androidCommonGetViewScreenLocation(Ihandle* ih, int* sx, int* sy)
{
  androidCommonGetObjectScreenLocation(iupAndroid_RealNativeHandle(ih), sx, sy);
}

IUP_SDK_API void iupAndroid_ViewToScreen(jobject view, int* x, int* y)
{
  int sx, sy;
  androidCommonGetObjectScreenLocation(view, &sx, &sy);
  *x += sx;
  *y += sy;
}

IUP_SDK_API void iupdrvScreenToClient(Ihandle* ih, int* x, int* y)
{
  int sx, sy;
  androidCommonGetViewScreenLocation(ih, &sx, &sy);
  if (x) *x -= sx;
  if (y) *y -= sy;
}

IUP_SDK_API void iupdrvClientToScreen(Ihandle* ih, int* x, int* y)
{
  int sx, sy;
  androidCommonGetViewScreenLocation(ih, &sx, &sy);
  if (x) *x += sx;
  if (y) *y += sy;
}

IUP_SDK_API int iupdrvBaseSetZorderAttrib(Ihandle* ih, const char* value)
{
  (void)ih;
  (void)value;
  return 0;
}

IUP_SDK_API void iupdrvSetVisible(Ihandle* ih, int enable)
{
  jobject widget = iupAndroid_RealNativeHandle(ih);
  if (!widget) return;
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = IUPJNI_FindClass(IupCommon, jni_env, "io/github/gen2brain/iupgo/IupCommon");
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "setViewVisible", "(Ljava/lang/Object;Z)V");
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, widget, (jboolean)(enable ? JNI_TRUE : JNI_FALSE));
  iupAndroid_CheckException(jni_env, "IupCommon.setViewVisible");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
}

IUP_SDK_API int iupdrvIsVisible(Ihandle* ih)
{
  if (ih && ih->iclass->nativetype == IUP_TYPEDIALOG)
    return iupdrvDialogIsVisible(ih);

  jobject widget = iupAndroid_RealNativeHandle(ih);
  if (!widget) return 0;
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = IUPJNI_FindClass(IupCommon, jni_env, "io/github/gen2brain/iupgo/IupCommon");
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "isViewVisible", "(Ljava/lang/Object;)Z");
  jboolean vis = (*jni_env)->CallStaticBooleanMethod(jni_env, java_class, method_id, widget);
  iupAndroid_CheckException(jni_env, "IupCommon.isViewVisible");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
  return vis ? 1 : 0;
}

jobject iupAndroid_RealNativeHandle(Ihandle* ih)
{
  if (!ih || !ih->handle) return NULL;
  if ((intptr_t)ih->handle == -1) return NULL;
  return (jobject)ih->handle;
}

IUP_SDK_API int iupdrvIsActive(Ihandle* ih)
{
  jobject widget = iupAndroid_RealNativeHandle(ih);
  if (!widget) return 1;

  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = IUPJNI_FindClass(IupCommon, jni_env, "io/github/gen2brain/iupgo/IupCommon");
  jmethodID method_id = IUPJNI_GetStaticMethodID(IupCommon_isActive, jni_env, java_class, "isActive", "(Ljava/lang/Object;)Z");
  jboolean ret_val = (*jni_env)->CallStaticBooleanMethod(jni_env, java_class, method_id, widget);
  iupAndroid_CheckException(jni_env, "IupCommon.isActive");

  (*jni_env)->DeleteLocalRef(jni_env, java_class);

  return ret_val;
}

IUP_SDK_API void iupdrvSetActive(Ihandle* ih, int enable)
{
  jobject widget = iupAndroid_RealNativeHandle(ih);
  if (!widget) return;

  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = IUPJNI_FindClass(IupCommon, jni_env, "io/github/gen2brain/iupgo/IupCommon");
  jmethodID method_id = IUPJNI_GetStaticMethodID(IupCommon_setActive, jni_env, java_class, "setActive", "(Ljava/lang/Object;Z)V");
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, widget, (jboolean)enable);
  iupAndroid_CheckException(jni_env, "IupCommon.setActive");

  (*jni_env)->DeleteLocalRef(jni_env, java_class);
}

IUP_SDK_API int iupdrvBaseSetBgColorAttrib(Ihandle* ih, const char* value)
{
  (void)ih;
  (void)value;
  return 1;
}

IUP_SDK_API int iupdrvBaseSetFgColorAttrib(Ihandle* ih, const char* value)
{
  (void)ih;
  (void)value;
  return 1;
}

IUP_SDK_API int iupdrvBaseSetCursorAttrib(Ihandle* ih, const char* value)
{
  (void)ih;
  (void)value;
  return 0;
}

IUP_SDK_API int iupdrvGetScrollbarSize(void)
{
  return 0;
}

IUP_SDK_API void iupdrvSetAccessibleTitle(Ihandle* ih, const char* title)
{
  jobject widget = iupAndroid_RealNativeHandle(ih);
  if (!widget) return;

  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = IUPJNI_FindClass(IupCommon, jni_env, "io/github/gen2brain/iupgo/IupCommon");
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "setAccessibleTitle", "(Ljava/lang/Object;Ljava/lang/String;)V");
  jstring j_title = title ? iupAndroid_NewStringUTF(jni_env, title) : NULL;
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, widget, j_title);
  iupAndroid_CheckException(jni_env, "IupCommon.setAccessibleTitle");
  if (j_title) (*jni_env)->DeleteLocalRef(jni_env, j_title);
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
}

IUP_SDK_API void iupdrvSetAccessibleDescription(Ihandle* ih, const char* description)
{
  jobject widget = iupAndroid_RealNativeHandle(ih);
  if (!widget) return;

  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = IUPJNI_FindClass(IupCommon, jni_env, "io/github/gen2brain/iupgo/IupCommon");
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "setAccessibleDescription", "(Ljava/lang/Object;Ljava/lang/String;)V");
  jstring j_desc = description ? iupAndroid_NewStringUTF(jni_env, description) : NULL;
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, widget, j_desc);
  iupAndroid_CheckException(jni_env, "IupCommon.setAccessibleDescription");
  if (j_desc) (*jni_env)->DeleteLocalRef(jni_env, j_desc);
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
}

IUP_SDK_API void iupdrvBaseRegisterCommonAttrib(Iclass* ic)
{
  (void)ic;
}

IUP_SDK_API void iupdrvBaseRegisterVisualAttrib(Iclass* ic)
{
  (void)ic;
}

IUP_SDK_API void iupdrvPostRedraw(Ihandle* ih)
{
  if (!ih) return;
  jobject widget = iupAndroid_RealNativeHandle(ih);
  if (!widget) return;
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = IUPJNI_FindClass(IupCommon, jni_env, "io/github/gen2brain/iupgo/IupCommon");
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "postInvalidate", "(Ljava/lang/Object;)V");
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, widget);
  iupAndroid_CheckException(jni_env, "IupCommon.postInvalidate");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
}

IUP_SDK_API void iupdrvRedrawNow(Ihandle* ih)
{
  if (!ih) return;
  jobject widget = iupAndroid_RealNativeHandle(ih);
  if (!widget) return;
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = IUPJNI_FindClass(IupCommon, jni_env, "io/github/gen2brain/iupgo/IupCommon");
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "invalidateNow", "(Ljava/lang/Object;)V");
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, widget);
  iupAndroid_CheckException(jni_env, "IupCommon.invalidateNow");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
}

IUP_SDK_API void iupdrvSendKey(int key, int press)
{
  unsigned int keyval = 0, state = 0;
  iupdrvKeyEncode(key, &keyval, &state);
  if (!keyval) return;

  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = IUPJNI_FindClass(IupCommon, jni_env, "io/github/gen2brain/iupgo/IupCommon");
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "sendKey", "(III)V");
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, (jint)keyval, (jint)state, (jint)press);
  iupAndroid_CheckException(jni_env, "IupCommon.sendKey");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
}

IUP_SDK_API void iupdrvSendMouse(int x, int y, int bt, int status)
{
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = IUPJNI_FindClass(IupCommon, jni_env, "io/github/gen2brain/iupgo/IupCommon");
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "sendMouse", "(IIII)V");
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, (jint)iupAndroid_DpToPx(x), (jint)iupAndroid_DpToPx(y), (jint)bt, (jint)status);
  iupAndroid_CheckException(jni_env, "IupCommon.sendMouse");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
}

IUP_SDK_API void iupdrvSleep(int time)
{
  if (time > 0) usleep((useconds_t)time * 1000);
}

IUP_SDK_API unsigned int iupdrvGetTickCount(void)
{
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (unsigned int)((unsigned long long)ts.tv_sec * 1000 + (unsigned long long)ts.tv_nsec / 1000000);
}

IUP_SDK_API void iupdrvWarpPointer(int x, int y)
{
  (void)x;
  (void)y;
}

void IupPostMessage(Ihandle* ih, const char* s, int i, double d, void* p)
{
  IUPJNI_DECLARE_METHOD_ID_STATIC(IupPostMessage_postMessage);

  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jobject app_context = iupAndroid_GetApplication(jni_env);
  jclass java_class = IUPJNI_FindClass(IupPostMessage, jni_env, "io/github/gen2brain/iupgo/IupPostMessage");
  jmethodID method_id = IUPJNI_GetStaticMethodID(IupPostMessage_postMessage, jni_env, java_class, "postMessage", "(Landroid/content/Context;JJLjava/lang/String;JD)V");

  jstring j_string = (s && *s) ? iupAndroid_NewStringUTF(jni_env, s) : NULL;
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, app_context, (jlong)(intptr_t)ih, (jlong)(intptr_t)p, j_string, (jlong)i, (jdouble)d);
  iupAndroid_CheckException(jni_env, "IupPostMessage.postMessage");

  if (j_string) (*jni_env)->DeleteLocalRef(jni_env, j_string);
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
  (*jni_env)->DeleteLocalRef(jni_env, app_context);
}
