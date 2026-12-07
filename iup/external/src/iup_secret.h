/** \file
 * \brief Secret Control - System Keyring
 *
 * See Copyright Notice in "iup.h"
 */

#ifndef __IUP_SECRET_H
#define __IUP_SECRET_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/** \addtogroup drv
 * @{ */

enum { IUP_SECRET_STORE, IUP_SECRET_RETRIEVE, IUP_SECRET_REMOVE, IUP_SECRET_MASTER };
enum { IUP_SECRET_OK, IUP_SECRET_NOTFOUND, IUP_SECRET_LOCKED, IUP_SECRET_UNSUPPORTED, IUP_SECRET_FAILED };

#define IUP_SECRET_MASTERSIZE 32

typedef struct _IsecretRequest IsecretRequest;

struct _IsecretRequest
{
  int type;
  char* service;
  char* account;
  unsigned char* data;
  int size;
  int status;
  char message[256];
  void* owner;
  IsecretRequest* next;
};

/* Completes the request, called once per request, from any thread. */
IUP_SDK_API void iupSecretDone(IsecretRequest* req, int status, const char* message);
IUP_SDK_API void iupSecretWipe(void* data, size_t size);

IUP_SDK_API void iupSecretSHA256(const unsigned char* data, size_t size, unsigned char digest[32]);
IUP_SDK_API int iupSecretHKDF(const unsigned char* key, size_t key_size, const char* info, unsigned char* out, size_t out_size);

IUP_SDK_API int iupdrvSecretIsAvailable(void);
/* Runs the request on a worker of the driver and calls iupSecretDone when it is finished. */
IUP_SDK_API void iupdrvSecretStart(IsecretRequest* req);

/** @} */

#ifdef __cplusplus
}
#endif

#endif
