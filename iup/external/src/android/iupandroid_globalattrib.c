/** \file
 * \brief Android Driver iupdrvSetGlobal/iupdrvGetGlobal
 *
 * Most IUP globals (SYSTEMVERSION, SCREENSIZE, DPI, etc.) flow through the
 * iup_drvinfo.h interface in iupandroid_info.c. Only attributes that need
 * platform-specific SET semantics live here.
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdio.h>
#include <string.h>

#include <jni.h>

#include "iup.h"

#include "iup_str.h"
#include "iup_drv.h"
#include "iup_drvinfo.h"
#include "iup_strmessage.h"
#include "iup_singleinstance.h"

#include "iupandroid_drv.h"


static char* androidGetStringStatic(const char* method_name)
{
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = (*jni_env)->FindClass(jni_env, "io/github/gen2brain/iupgo/IupCommon");
  if (!java_class) return NULL;
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, method_name, "()Ljava/lang/String;");
  jstring j_string = (jstring)(*jni_env)->CallStaticObjectMethod(jni_env, java_class, method_id);
  iupAndroid_CheckException(jni_env, method_name);
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
  return iupAndroid_JStringToReturnStr(jni_env, j_string);
}

static int androidGetIntStatic(const char* method_name)
{
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = (*jni_env)->FindClass(jni_env, "io/github/gen2brain/iupgo/IupCommon");
  if (!java_class) return 0;
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, method_name, "()I");
  jint val = (*jni_env)->CallStaticIntMethod(jni_env, java_class, method_id);
  iupAndroid_CheckException(jni_env, method_name);
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
  return (int)val;
}

static char* androidGetVirtualScreen(void)
{
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = (*jni_env)->FindClass(jni_env, "io/github/gen2brain/iupgo/IupCommon");
  if (!java_class) return NULL;
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "getVirtualScreen", "()[I");
  jintArray arr = (jintArray)(*jni_env)->CallStaticObjectMethod(jni_env, java_class, method_id);
  iupAndroid_CheckException(jni_env, "getVirtualScreen");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
  if (!arr) return NULL;
  jint vals[4] = {0, 0, 0, 0};
  (*jni_env)->GetIntArrayRegion(jni_env, arr, 0, 4, vals);
  (*jni_env)->DeleteLocalRef(jni_env, arr);
  return iupStrReturnStrf("%d %d %d %d", iupAndroid_PxToDpRound(vals[0]), iupAndroid_PxToDpRound(vals[1]), iupAndroid_PxToDpRound(vals[2]), iupAndroid_PxToDpRound(vals[3]));
}

static char* androidGetMonitorsInfo(void)
{
  int monitors_count = androidGetIntStatic("getMonitorsCount");
  const char* info = androidGetStringStatic("getMonitorsInfo");
  char* str = iupStrGetMemory(monitors_count * 50);
  char* pstr = str;
  int x, y, w, h, i;

  for (i = 0; i < monitors_count && info && sscanf(info, "%d %d %d %d", &x, &y, &w, &h) == 4; i++)
  {
    pstr += snprintf(pstr, (str + monitors_count * 50) - pstr, "%d %d %d %d\n",
                     iupAndroid_PxToDpRound(x), iupAndroid_PxToDpRound(y), iupAndroid_PxToDpRound(w), iupAndroid_PxToDpRound(h));
    info = strchr(info, '\n');
    if (info) info++;
  }

  return str;
}


static void androidSetInputCallbacks(int enabled)
{
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = (*env)->FindClass(env, "io/github/gen2brain/iupgo/IupCommon");
  if (!cls) return;
  jfieldID fld = (*env)->GetStaticFieldID(env, cls, "inputCallbacksEnabled", "Z");
  if (fld) (*env)->SetStaticBooleanField(env, cls, fld, enabled ? JNI_TRUE : JNI_FALSE);
  iupAndroid_CheckException(env, "IupCommon.inputCallbacksEnabled");
  (*env)->DeleteLocalRef(env, cls);
}

static int androidSetNetwork(const char* value)
{
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = (*env)->FindClass(env, "io/github/gen2brain/iupgo/IupNetworkHelper");
  jmethodID mid;
  jboolean ret = JNI_FALSE;
  int transport = -1;

  if (!cls) return 0;

  if (iupStrEqualNoCase(value, "CELLULAR"))
    transport = 0;
  else if (iupStrEqualNoCase(value, "WIFI"))
    transport = 1;

  mid = (*env)->GetStaticMethodID(env, cls, "setNetwork", "(I)Z");
  if (mid)
    ret = (*env)->CallStaticBooleanMethod(env, cls, mid, (jint)transport);
  iupAndroid_CheckException(env, "IupNetworkHelper.setNetwork");
  (*env)->DeleteLocalRef(env, cls);
  return ret == JNI_TRUE;
}

static void androidHaptic(const char* value)
{
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = (*env)->FindClass(env, "io/github/gen2brain/iupgo/IupCommon");
  jmethodID mid;
  int kind;

  if (!cls) return;

  if (iupStrEqualNoCase(value, "LIGHT"))
    kind = 0;
  else if (iupStrEqualNoCase(value, "MEDIUM"))
    kind = 1;
  else if (iupStrEqualNoCase(value, "HEAVY"))
    kind = 2;
  else if (iupStrEqualNoCase(value, "SELECTION"))
    kind = 3;
  else
  {
    (*env)->DeleteLocalRef(env, cls);
    return;
  }

  mid = (*env)->GetStaticMethodID(env, cls, "performHaptic", "(I)V");
  if (mid)
    (*env)->CallStaticVoidMethod(env, cls, mid, (jint)kind);
  iupAndroid_CheckException(env, "IupCommon.performHaptic");
  (*env)->DeleteLocalRef(env, cls);
}

static char* androidGetNetworkHandle(void)
{
  long long handle = iupAndroid_GetNetworkHandle();
  if (!handle)
    return NULL;
  return iupStrReturnStrf("%lld", handle);
}

IUP_SDK_API int iupdrvSetGlobal(const char* name, const char* value)
{
  if (iupStrEqual(name, "LANGUAGE"))
  {
    iupStrMessageUpdateLanguage(value);
    return 1;
  }
  if (iupStrEqual(name, "SINGLEINSTANCE"))
  {
    if (iupdrvSingleInstanceSet(value))
      return 0;
    else
      return 1;
  }
  if (iupStrEqual(name, "INPUTCALLBACKS"))
  {
    androidSetInputCallbacks(iupStrBoolean(value));
    return 1;
  }
  if (iupStrEqual(name, "NETWORK"))
    return androidSetNetwork(value);
  if (iupStrEqual(name, "HAPTIC"))
  {
    androidHaptic(value);
    return 0;
  }
  return 1;
}

IUP_SDK_API char* iupdrvGetGlobal(const char* name)
{
  if (iupStrEqual(name, "APPID"))          return androidGetStringStatic("getAppId");
  if (iupStrEqual(name, "APPNAME"))        return androidGetStringStatic("getAppName");
  if (iupStrEqual(name, "VIRTUALSCREEN"))  return androidGetVirtualScreen();
  if (iupStrEqual(name, "MONITORSCOUNT"))  return iupStrReturnInt(androidGetIntStatic("getMonitorsCount"));
  if (iupStrEqual(name, "MONITORSINFO"))   return androidGetMonitorsInfo();
  if (iupStrEqual(name, "TRUECOLORCANVAS")) return iupStrReturnBoolean(iupdrvGetScreenDepth() > 8);
  if (iupStrEqual(name, "UTF8MODE"))       return iupStrReturnBoolean(1);
  if (iupStrEqual(name, "TOUCHREADY"))     return iupStrReturnBoolean(1);
  if (iupStrEqual(name, "NETWORKHANDLE"))  return androidGetNetworkHandle();
  return NULL;
}

IUP_SDK_API void iupdrvHotKeySet(const int* keys, const char** descs, int count, int* granted)
{
  int i;
  (void)keys;
  (void)descs;
  for (i = 0; i < count; i++)
    granted[i] = 0;
}
