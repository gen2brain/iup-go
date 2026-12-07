/** \file
 * \brief Secret Control - System Keyring
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "iup.h"
#include "iupcbs.h"

#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_stdcontrols.h"
#include "iup_thread.h"
#include "iup_secret.h"


typedef struct _Isecret
{
  void* mutex;
  Ihandle* ih;
  IsecretRequest* queue;
  IsecretRequest* running;
  IsecretRequest* done;
} Isecret;

static const char* iSecretRequestNames[] = { "STORE", "RETRIEVE", "REMOVE", "MASTER" };
static const char* iSecretStatusNames[] = { "OK", "NOTFOUND", "LOCKED", "UNSUPPORTED", "FAILED" };

IUP_SDK_API void iupSecretWipe(void* data, size_t size)
{
  volatile unsigned char* p = (volatile unsigned char*)data;
  while (size--)
    *p++ = 0;
}

static void iSecretFreeRequest(IsecretRequest* req)
{
  if (req->data)
  {
    iupSecretWipe(req->data, (size_t)req->size);
    free(req->data);
  }
  free(req->service);
  free(req->account);
  free(req);
}

static void iSecretFreeList(IsecretRequest* req)
{
  while (req)
  {
    IsecretRequest* next = req->next;
    iSecretFreeRequest(req);
    req = next;
  }
}

static void iSecretFree(Isecret* s)
{
  iupdrvMutexDestroy(s->mutex);
  free(s);
}

IUP_SDK_API void iupSecretDone(IsecretRequest* req, int status, const char* message)
{
  Isecret* s = (Isecret*)req->owner;
  int orphan;

  req->status = status;
  if (message)
    snprintf(req->message, sizeof(req->message), "%s", message);
  else
    req->message[0] = 0;

  iupdrvMutexLock(s->mutex);
  orphan = s->ih == NULL;
  if (!orphan)
  {
    IsecretRequest** last = &s->done;
    while (*last)
      last = &(*last)->next;
    req->next = NULL;
    *last = req;
    IupPostMessage(s->ih, NULL, 0, 0, NULL);
  }
  iupdrvMutexUnlock(s->mutex);

  if (orphan)
  {
    iSecretFreeRequest(req);
    iSecretFree(s);
  }
}

static int iSecretIsUTF8(const char* str)
{
  const unsigned char* p = (const unsigned char*)str;

  while (*p)
  {
    unsigned int c = *p++, min;
    int n, i;

    if (c < 0x80)
      continue;
    else if ((c & 0xE0) == 0xC0)
    {
      n = 1; c &= 0x1F; min = 0x80;
    }
    else if ((c & 0xF0) == 0xE0)
    {
      n = 2; c &= 0x0F; min = 0x800;
    }
    else if ((c & 0xF8) == 0xF0)
    {
      n = 3; c &= 0x07; min = 0x10000;
    }
    else
      return 0;

    for (i = 0; i < n; i++)
    {
      if ((p[i] & 0xC0) != 0x80)
        return 0;
      c = (c << 6) | (p[i] & 0x3F);
    }
    p += n;

    if (c < min || c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF))
      return 0;
  }

  return 1;
}

static int iSecretCheckName(const char* name)
{
  return name && *name && iSecretIsUTF8(name);
}

static void iSecretStartNext(Isecret* s)
{
  IsecretRequest* req;

  if (s->running || !s->queue)
    return;

  req = s->queue;
  s->queue = req->next;
  req->next = NULL;
  s->running = req;

  if (!iSecretCheckName(req->service) || (req->account && !iSecretIsUTF8(req->account)))
  {
    iupSecretDone(req, IUP_SECRET_FAILED, req->type == IUP_SECRET_MASTER ? "the application name must be UTF-8 and not empty" : "SERVICE and ACCOUNT must be UTF-8, SERVICE not empty");
    return;
  }

  iupdrvSecretStart(req);
}

static int iSecretPostMessage(Ihandle* ih, const char* str, int i, double d, void* p)
{
  Isecret* s = (Isecret*)iupAttribGet(ih, "_IUP_SECRET");
  IsecretRequest* req;
  (void)str; (void)i; (void)d; (void)p;

  if (!s)
    return IUP_DEFAULT;

  iupdrvMutexLock(s->mutex);
  req = s->done;
  if (req)
    s->done = req->next;
  iupdrvMutexUnlock(s->mutex);

  if (!req)
    return IUP_DEFAULT;

  if (s->running == req)
    s->running = NULL;

  {
    IFnssVi cb = (IFnssVi)IupGetCallback(ih, "SECRET_CB");
    int has_data = req->status == IUP_SECRET_OK && (req->type == IUP_SECRET_RETRIEVE || req->type == IUP_SECRET_MASTER);
    int ret = IUP_DEFAULT;

    if (req->status == IUP_SECRET_FAILED)
      iupAttribSetStr(ih, "ERRORMESSAGE", req->message);

    if (cb)
      ret = cb(ih, (char*)iSecretRequestNames[req->type], (char*)iSecretStatusNames[req->status], has_data ? (req->data ? (void*)req->data : (void*)"") : NULL, has_data ? req->size : 0);

    iSecretFreeRequest(req);

    if (ret == IUP_CLOSE)
      IupExitLoop();
  }

  if (iupObjectCheck(ih) && iupAttribGet(ih, "_IUP_SECRET") == (char*)s)
    iSecretStartNext(s);

  return IUP_DEFAULT;
}

static void iSecretRequest(Ihandle* ih, int type, const unsigned char* data, int size)
{
  Isecret* s = (Isecret*)iupAttribGet(ih, "_IUP_SECRET");
  IsecretRequest* req;
  IsecretRequest** last;

  if (!s)
    return;

  req = (IsecretRequest*)calloc(1, sizeof(IsecretRequest));
  if (!req)
    return;

  req->type = type;
  req->owner = s;

  if (type == IUP_SECRET_MASTER)
    req->service = iupStrDup((const char*)data);
  else
  {
    req->service = iupStrDup(iupAttribGet(ih, "SERVICE"));
    req->account = iupStrDup(iupAttribGet(ih, "ACCOUNT"));
    if (!req->account)
      req->account = iupStrDup("");
  }

  if (type == IUP_SECRET_STORE && size > 0)
  {
    req->data = (unsigned char*)malloc((size_t)size);
    if (!req->data)
    {
      iSecretFreeRequest(req);
      return;
    }
    memcpy(req->data, data, (size_t)size);
    req->size = size;
  }

  last = &s->queue;
  while (*last)
    last = &(*last)->next;
  *last = req;

  iSecretStartNext(s);
}

static int iSecretSetStoreAttrib(Ihandle* ih, const char* value)
{
  int size = 0;

  if (value)
  {
    if (!iupStrToInt(iupAttribGet(ih, "STORESIZE"), &size))
      size = (int)strlen(value);
    else if (size < 0)
      size = 0;
  }

  iupAttribSet(ih, "STORESIZE", NULL);
  iSecretRequest(ih, IUP_SECRET_STORE, (const unsigned char*)value, size);
  return 0;
}

static int iSecretSetRetrieveAttrib(Ihandle* ih, const char* value)
{
  if (iupStrBoolean(value))
    iSecretRequest(ih, IUP_SECRET_RETRIEVE, NULL, 0);
  return 0;
}

static int iSecretSetRemoveAttrib(Ihandle* ih, const char* value)
{
  if (iupStrBoolean(value))
    iSecretRequest(ih, IUP_SECRET_REMOVE, NULL, 0);
  return 0;
}

static int iSecretSetMasterAttrib(Ihandle* ih, const char* value)
{
  iSecretRequest(ih, IUP_SECRET_MASTER, (const unsigned char*)value, 0);
  return 0;
}

static char* iSecretGetAvailableAttrib(Ihandle* ih)
{
  (void)ih;
  return iupStrReturnBoolean(iupdrvSecretIsAvailable());
}

static int iSecretCreateMethod(Ihandle* ih, void** params)
{
  Isecret* s = (Isecret*)calloc(1, sizeof(Isecret));
  (void)params;

  if (!s)
    return IUP_ERROR;

  s->mutex = iupdrvMutexCreate();
  if (!s->mutex)
  {
    free(s);
    return IUP_ERROR;
  }

  s->ih = ih;
  iupAttribSet(ih, "_IUP_SECRET", (char*)s);
  IupSetCallback(ih, "POSTMESSAGE_CB", (Icallback)iSecretPostMessage);
  return IUP_NOERROR;
}

static void iSecretDestroyMethod(Ihandle* ih)
{
  Isecret* s = (Isecret*)iupAttribGet(ih, "_IUP_SECRET");
  IsecretRequest* done;
  int running;

  if (!s)
    return;

  iupAttribSet(ih, "_IUP_SECRET", NULL);

  iupdrvMutexLock(s->mutex);
  s->ih = NULL;
  done = s->done;
  s->done = NULL;
  running = s->running != NULL && s->running != done;
  iupdrvMutexUnlock(s->mutex);

  iSecretFreeList(done);
  iSecretFreeList(s->queue);
  s->queue = NULL;

  if (!running)
    iSecretFree(s);
}

/******************************************************************************/

static const unsigned int iSecretK[64] = {
  0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
  0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
  0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
  0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
  0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
  0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
  0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
  0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
};

typedef struct _IsecretSHA256
{
  unsigned int h[8];
  unsigned char block[64];
  size_t used;
  unsigned long long total;
} IsecretSHA256;

#define iSecretROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

static void iSecretSHA256Block(IsecretSHA256* c, const unsigned char* p)
{
  unsigned int w[64], a, b, d, e, f, g, h, cc;
  int i;

  for (i = 0; i < 16; i++)
    w[i] = ((unsigned int)p[4 * i] << 24) | ((unsigned int)p[4 * i + 1] << 16) | ((unsigned int)p[4 * i + 2] << 8) | (unsigned int)p[4 * i + 3];
  for (i = 16; i < 64; i++)
  {
    unsigned int s0 = iSecretROR(w[i - 15], 7) ^ iSecretROR(w[i - 15], 18) ^ (w[i - 15] >> 3);
    unsigned int s1 = iSecretROR(w[i - 2], 17) ^ iSecretROR(w[i - 2], 19) ^ (w[i - 2] >> 10);
    w[i] = w[i - 16] + s0 + w[i - 7] + s1;
  }

  a = c->h[0]; b = c->h[1]; cc = c->h[2]; d = c->h[3];
  e = c->h[4]; f = c->h[5]; g = c->h[6]; h = c->h[7];

  for (i = 0; i < 64; i++)
  {
    unsigned int t1 = h + (iSecretROR(e, 6) ^ iSecretROR(e, 11) ^ iSecretROR(e, 25)) + ((e & f) ^ (~e & g)) + iSecretK[i] + w[i];
    unsigned int t2 = (iSecretROR(a, 2) ^ iSecretROR(a, 13) ^ iSecretROR(a, 22)) + ((a & b) ^ (a & cc) ^ (b & cc));
    h = g; g = f; f = e; e = d + t1;
    d = cc; cc = b; b = a; a = t1 + t2;
  }

  c->h[0] += a; c->h[1] += b; c->h[2] += cc; c->h[3] += d;
  c->h[4] += e; c->h[5] += f; c->h[6] += g; c->h[7] += h;

  iupSecretWipe(w, sizeof(w));
}

static void iSecretSHA256Init(IsecretSHA256* c)
{
  static const unsigned int h0[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
  memcpy(c->h, h0, sizeof(h0));
  c->used = 0;
  c->total = 0;
}

static void iSecretSHA256Update(IsecretSHA256* c, const unsigned char* data, size_t size)
{
  c->total += size;
  while (size > 0)
  {
    size_t n = 64 - c->used;
    if (n > size)
      n = size;
    memcpy(c->block + c->used, data, n);
    c->used += n;
    data += n;
    size -= n;
    if (c->used == 64)
    {
      iSecretSHA256Block(c, c->block);
      c->used = 0;
    }
  }
}

static void iSecretSHA256Final(IsecretSHA256* c, unsigned char digest[32])
{
  unsigned long long bits = c->total * 8;
  unsigned char pad = 0x80, zero = 0, len[8];
  int i;

  iSecretSHA256Update(c, &pad, 1);
  while (c->used != 56)
    iSecretSHA256Update(c, &zero, 1);
  for (i = 0; i < 8; i++)
    len[i] = (unsigned char)(bits >> (56 - 8 * i));
  iSecretSHA256Update(c, len, 8);

  for (i = 0; i < 8; i++)
  {
    digest[4 * i] = (unsigned char)(c->h[i] >> 24);
    digest[4 * i + 1] = (unsigned char)(c->h[i] >> 16);
    digest[4 * i + 2] = (unsigned char)(c->h[i] >> 8);
    digest[4 * i + 3] = (unsigned char)c->h[i];
  }

  iupSecretWipe(c, sizeof(IsecretSHA256));
}

IUP_SDK_API void iupSecretSHA256(const unsigned char* data, size_t size, unsigned char digest[32])
{
  IsecretSHA256 c;
  iSecretSHA256Init(&c);
  iSecretSHA256Update(&c, data, size);
  iSecretSHA256Final(&c, digest);
}

static void iSecretHMAC(const unsigned char* key, size_t key_size, const unsigned char* data, size_t size, const unsigned char* data2, size_t size2, unsigned char mac[32])
{
  unsigned char k[64], pad[64], inner[32];
  IsecretSHA256 c;
  int i;

  memset(k, 0, sizeof(k));
  if (key_size > 64)
    iupSecretSHA256(key, key_size, k);
  else if (key_size > 0)
    memcpy(k, key, key_size);

  for (i = 0; i < 64; i++)
    pad[i] = k[i] ^ 0x36;
  iSecretSHA256Init(&c);
  iSecretSHA256Update(&c, pad, 64);
  iSecretSHA256Update(&c, data, size);
  if (size2)
    iSecretSHA256Update(&c, data2, size2);
  iSecretSHA256Final(&c, inner);

  for (i = 0; i < 64; i++)
    pad[i] = k[i] ^ 0x5c;
  iSecretSHA256Init(&c);
  iSecretSHA256Update(&c, pad, 64);
  iSecretSHA256Update(&c, inner, 32);
  iSecretSHA256Final(&c, mac);

  iupSecretWipe(k, sizeof(k));
  iupSecretWipe(pad, sizeof(pad));
  iupSecretWipe(inner, sizeof(inner));
}

IUP_SDK_API int iupSecretHKDF(const unsigned char* key, size_t key_size, const char* info, unsigned char* out, size_t out_size)
{
  unsigned char salt[32], prk[32], t[32];
  size_t info_size = strlen(info), t_size = 0, done = 0;
  unsigned char counter = 1;
  unsigned char* msg = (unsigned char*)malloc(32 + info_size + 1);

  if (!msg || out_size > 255 * 32)
  {
    free(msg);
    return 0;
  }

  memset(salt, 0, sizeof(salt));
  iSecretHMAC(salt, sizeof(salt), key, key_size, NULL, 0, prk);

  while (done < out_size)
  {
    size_t n;
    memcpy(msg, t, t_size);
    memcpy(msg + t_size, info, info_size);
    msg[t_size + info_size] = counter++;
    iSecretHMAC(prk, sizeof(prk), msg, t_size + info_size + 1, NULL, 0, t);
    t_size = 32;
    n = out_size - done < 32 ? out_size - done : 32;
    memcpy(out + done, t, n);
    done += n;
  }

  iupSecretWipe(msg, 32 + info_size + 1);
  free(msg);
  iupSecretWipe(prk, sizeof(prk));
  iupSecretWipe(t, sizeof(t));
  return 1;
}

/******************************************************************************/

IUP_API Ihandle* IupSecret(void)
{
  return IupCreate("secret");
}

Iclass* iupSecretNewClass(void)
{
  Iclass* ic = iupClassNew(NULL);

  ic->name = "secret";
  ic->format = NULL;
  ic->nativetype = IUP_TYPEOTHER;
  ic->childtype = IUP_CHILDNONE;
  ic->is_interactive = 0;

  ic->New = iupSecretNewClass;
  ic->Create = iSecretCreateMethod;
  ic->Destroy = iSecretDestroyMethod;

  iupClassRegisterCallback(ic, "SECRET_CB", "ssVi");

  iupClassRegisterAttribute(ic, "SERVICE", NULL, NULL, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ACCOUNT", NULL, NULL, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "STORESIZE", NULL, NULL, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "STORE", NULL, iSecretSetStoreAttrib, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT | IUPAF_NO_STRING);
  iupClassRegisterAttribute(ic, "RETRIEVE", NULL, iSecretSetRetrieveAttrib, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "REMOVE", NULL, iSecretSetRemoveAttrib, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "MASTER", NULL, iSecretSetMasterAttrib, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "AVAILABLE", iSecretGetAvailableAttrib, NULL, NULL, NULL, IUPAF_READONLY | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ERRORMESSAGE", NULL, NULL, NULL, NULL, IUPAF_READONLY | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);

  return ic;
}
