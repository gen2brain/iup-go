/** \file
 * \brief Android Secret (Android Keystore and app-private preferences)
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <jni.h>

#include "iup.h"
#include "iup_str.h"
#include "iup_secret.h"

#include "iupandroid_drv.h"
#include "iupandroid_jnimacros.h"

IUPJNI_DECLARE_CLASS_STATIC(IupSecretHelper);

static jclass androidSecretClass(JNIEnv* jni_env)
{
  return IUPJNI_FindClass(IupSecretHelper, jni_env, "io/github/gen2brain/iupgo/IupSecretHelper");
}

static int androidSecretResult(JNIEnv* jni_env, jobjectArray result, IsecretRequest* req, char* message, size_t size)
{
  jobject status_obj, data_obj, message_obj;
  jclass integer_cls;
  jmethodID int_value;
  int status;

  if (!result || (*jni_env)->GetArrayLength(jni_env, result) != 3)
  {
    iupStrCopyN(message, size, "IupSecretHelper failed");
    return IUP_SECRET_FAILED;
  }

  status_obj = (*jni_env)->GetObjectArrayElement(jni_env, result, 0);
  data_obj = (*jni_env)->GetObjectArrayElement(jni_env, result, 1);
  message_obj = (*jni_env)->GetObjectArrayElement(jni_env, result, 2);

  integer_cls = (*jni_env)->GetObjectClass(jni_env, status_obj);
  int_value = (*jni_env)->GetMethodID(jni_env, integer_cls, "intValue", "()I");
  status = (*jni_env)->CallIntMethod(jni_env, status_obj, int_value);
  (*jni_env)->DeleteLocalRef(jni_env, integer_cls);

  if (message_obj)
  {
    char* text = iupAndroid_JStringToUtf8(jni_env, (jstring)message_obj);
    iupStrCopyN(message, size, text ? text : "");
    free(text);
  }

  if (status == IUP_SECRET_OK && data_obj)
  {
    jsize length = (*jni_env)->GetArrayLength(jni_env, (jbyteArray)data_obj);
    req->data = (unsigned char*)malloc(length > 0 ? (size_t)length : 1);
    if (!req->data)
    {
      iupStrCopyN(message, size, "out of memory");
      status = IUP_SECRET_FAILED;
    }
    else
    {
      jbyte* bytes = (*jni_env)->GetByteArrayElements(jni_env, (jbyteArray)data_obj, NULL);
      if (length > 0 && bytes)
        memcpy(req->data, bytes, (size_t)length);
      req->size = (int)length;
      if (bytes)
      {
        iupSecretWipe(bytes, (size_t)length);
        (*jni_env)->ReleaseByteArrayElements(jni_env, (jbyteArray)data_obj, bytes, 0);
      }
    }
  }

  (*jni_env)->DeleteLocalRef(jni_env, status_obj);
  if (data_obj)
    (*jni_env)->DeleteLocalRef(jni_env, data_obj);
  if (message_obj)
    (*jni_env)->DeleteLocalRef(jni_env, message_obj);

  return status;
}

static void* androidSecretThread(void* arg)
{
  IsecretRequest* req = (IsecretRequest*)arg;
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidSecretClass(jni_env);
  jstring j_service = iupAndroid_NewStringUTF(jni_env, req->service);
  jstring j_account = req->account ? iupAndroid_NewStringUTF(jni_env, req->account) : NULL;
  jobjectArray result = NULL;
  jmethodID m;
  char message[256];
  int status;

  message[0] = 0;

  if (cls && j_service && (!req->account || j_account) && !(*jni_env)->ExceptionCheck(jni_env))
  {
    switch (req->type)
    {
    case IUP_SECRET_STORE:
      {
        jbyteArray j_data = (*jni_env)->NewByteArray(jni_env, req->size);
        m = (*jni_env)->GetStaticMethodID(jni_env, cls, "store", "(Ljava/lang/String;Ljava/lang/String;[B)[Ljava/lang/Object;");
        if (j_data && m)
        {
          if (req->size > 0)
            (*jni_env)->SetByteArrayRegion(jni_env, j_data, 0, req->size, (const jbyte*)req->data);
          result = (jobjectArray)(*jni_env)->CallStaticObjectMethod(jni_env, cls, m, j_service, j_account, j_data);
        }
        if (j_data)
          (*jni_env)->DeleteLocalRef(jni_env, j_data);
      }
      break;
    case IUP_SECRET_RETRIEVE:
      m = (*jni_env)->GetStaticMethodID(jni_env, cls, "retrieve", "(Ljava/lang/String;Ljava/lang/String;)[Ljava/lang/Object;");
      if (m)
        result = (jobjectArray)(*jni_env)->CallStaticObjectMethod(jni_env, cls, m, j_service, j_account);
      break;
    case IUP_SECRET_REMOVE:
      m = (*jni_env)->GetStaticMethodID(jni_env, cls, "remove", "(Ljava/lang/String;Ljava/lang/String;)[Ljava/lang/Object;");
      if (m)
        result = (jobjectArray)(*jni_env)->CallStaticObjectMethod(jni_env, cls, m, j_service, j_account);
      break;
    default:
      m = (*jni_env)->GetStaticMethodID(jni_env, cls, "master", "(Ljava/lang/String;)[Ljava/lang/Object;");
      if (m)
        result = (jobjectArray)(*jni_env)->CallStaticObjectMethod(jni_env, cls, m, j_service);
      break;
    }
  }
  iupAndroid_CheckException(jni_env, "IupSecretHelper");

  status = androidSecretResult(jni_env, result, req, message, sizeof(message));

  if (result)
    (*jni_env)->DeleteLocalRef(jni_env, result);
  if (j_account)
    (*jni_env)->DeleteLocalRef(jni_env, j_account);
  if (j_service)
    (*jni_env)->DeleteLocalRef(jni_env, j_service);
  if (cls)
    (*jni_env)->DeleteLocalRef(jni_env, cls);

  if (status != IUP_SECRET_OK && req->type != IUP_SECRET_STORE && req->data)
  {
    iupSecretWipe(req->data, (size_t)req->size);
    free(req->data);
    req->data = NULL;
    req->size = 0;
  }

  iupSecretDone(req, status, status == IUP_SECRET_OK ? NULL : message);
  return NULL;
}

IUP_SDK_API int iupdrvSecretIsAvailable(void)
{
  return 1;
}

IUP_SDK_API void iupdrvSecretStart(IsecretRequest* req)
{
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidSecretClass(jni_env);
  pthread_attr_t attr;
  pthread_t thread;
  int started;

  if (!cls)
  {
    iupSecretDone(req, IUP_SECRET_UNSUPPORTED, "IupSecretHelper is missing");
    return;
  }
  (*jni_env)->DeleteLocalRef(jni_env, cls);

  pthread_attr_init(&attr);
  pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
  started = pthread_create(&thread, &attr, androidSecretThread, req) == 0;
  pthread_attr_destroy(&attr);

  if (!started)
    iupSecretDone(req, IUP_SECRET_FAILED, "could not start a thread");
}
