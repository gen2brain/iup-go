/** \file
 * \brief Secret (Haiku Key Store)
 *
 * See Copyright Notice in "iup.h"
 */

#include <KeyStore.h>

#include <pthread.h>
#include <unistd.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "iup.h"
#include "iup_str.h"
#include "iup_secret.h"


static int haikuSecretStatus(status_t status, char* message, size_t size)
{
  switch (status)
  {
  case B_OK:
    return IUP_SECRET_OK;
  case B_ENTRY_NOT_FOUND:
    iupStrCopyN(message, size, "not found");
    return IUP_SECRET_NOTFOUND;
  case B_NOT_ALLOWED:
  case B_CANCELED:
    iupStrCopyN(message, size, strerror(status));
    return IUP_SECRET_LOCKED;
  default:
    iupStrCopyN(message, size, strerror(status));
    return IUP_SECRET_FAILED;
  }
}

static status_t haikuSecretGet(BKeyStore& store, const char* identifier, const char* secondary, BKey& key)
{
  return store.GetKey(B_KEY_TYPE_GENERIC, identifier, secondary, false, key);
}

static status_t haikuSecretCopy(const BKey& key, unsigned char** data, int* size)
{
  size_t length = key.DataLength();
  *data = (unsigned char*)malloc(length > 0 ? length : 1);
  if (!*data)
    return B_NO_MEMORY;
  if (length > 0)
    memcpy(*data, key.Data(), length);
  *size = (int)length;
  return B_OK;
}

static status_t haikuSecretPut(BKeyStore& store, const char* identifier, const char* secondary, const unsigned char* data, int size)
{
  BKey existing;
  status_t status = haikuSecretGet(store, identifier, secondary, existing);
  bool removed = false;
  if (status == B_OK)
  {
    status = store.RemoveKey(existing);
    removed = status == B_OK;
  }
  if (status != B_OK && status != B_ENTRY_NOT_FOUND)
    return status;

  BKey key(B_KEY_PURPOSE_GENERIC, identifier, secondary, (const uint8*)data, (size_t)size);
  status = store.AddKey(key);
  if (status != B_OK && removed)
    store.AddKey(existing);
  return status;
}

static int haikuSecretMaster(BKeyStore& store, IsecretRequest* req, char* message, size_t size)
{
  status_t status = B_ERROR;
  int i;

  for (i = 0; i < 8; i++)
  {
    unsigned char fresh[IUP_SECRET_MASTERSIZE];
    BKey key;

    status = haikuSecretGet(store, "", req->service, key);
    if (status == B_OK)
    {
      if (key.DataLength() != IUP_SECRET_MASTERSIZE)
      {
        snprintf(message, size, "the stored master secret of \"%.200s\" has %d bytes", req->service, (int)key.DataLength());
        return IUP_SECRET_FAILED;
      }
      return haikuSecretStatus(haikuSecretCopy(key, &req->data, &req->size), message, size);
    }
    if (status != B_ENTRY_NOT_FOUND)
      return haikuSecretStatus(status, message, size);

    if (getentropy(fresh, sizeof(fresh)) != 0)
    {
      iupStrCopyN(message, size, "no random source");
      return IUP_SECRET_FAILED;
    }

    BKey created(B_KEY_PURPOSE_GENERIC, "", req->service, fresh, sizeof(fresh));
    status = store.AddKey(created);
    if (status == B_OK)
      status = haikuSecretCopy(created, &req->data, &req->size);
    iupSecretWipe(fresh, sizeof(fresh));
    if (status != B_NAME_IN_USE)
      break;
  }

  return haikuSecretStatus(status, message, size);
}

static pthread_mutex_t haiku_secret_mutex = PTHREAD_MUTEX_INITIALIZER;

static void* haikuSecretThread(void* arg)
{
  IsecretRequest* req = (IsecretRequest*)arg;
  BKeyStore store;
  char message[256];
  int status;

  message[0] = 0;

  pthread_mutex_lock(&haiku_secret_mutex);

  switch (req->type)
  {
  case IUP_SECRET_STORE:
    if (req->size <= 0)
    {
      iupStrCopyN(message, sizeof(message), "the key store cannot hold an empty secret");
      status = IUP_SECRET_FAILED;
    }
    else
      status = haikuSecretStatus(haikuSecretPut(store, req->service, req->account, req->data, req->size), message, sizeof(message));
    break;
  case IUP_SECRET_RETRIEVE:
    {
      BKey key;
      status_t result = haikuSecretGet(store, req->service, req->account, key);
      if (result == B_OK)
        result = haikuSecretCopy(key, &req->data, &req->size);
      status = haikuSecretStatus(result, message, sizeof(message));
    }
    break;
  case IUP_SECRET_REMOVE:
    {
      BKey key;
      status_t result = haikuSecretGet(store, req->service, req->account, key);
      if (result == B_OK)
        result = store.RemoveKey(key);
      status = haikuSecretStatus(result, message, sizeof(message));
    }
    break;
  default:
    status = haikuSecretMaster(store, req, message, sizeof(message));
    break;
  }

  pthread_mutex_unlock(&haiku_secret_mutex);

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

extern "C" IUP_SDK_API int iupdrvSecretIsAvailable(void)
{
  return 1;
}

extern "C" IUP_SDK_API void iupdrvSecretStart(IsecretRequest* req)
{
  pthread_attr_t attr;
  pthread_t thread;
  int started;

  pthread_attr_init(&attr);
  pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
  started = pthread_create(&thread, &attr, haikuSecretThread, req) == 0;
  pthread_attr_destroy(&attr);

  if (!started)
    iupSecretDone(req, IUP_SECRET_FAILED, "could not start a thread");
}
