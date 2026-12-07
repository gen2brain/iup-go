/** \file
 * \brief Secret (Keychain Services)
 *
 * See Copyright Notice in "iup.h"
 */

#import <Foundation/Foundation.h>
#import <Security/Security.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "iup.h"

#include "iup_str.h"
#include "iup_secret.h"

#define SECRET_ATTEMPTS 8

static dispatch_queue_t cocoa_secret_queue = NULL;


static int cocoaSecretStatus(OSStatus status, char* message, size_t size)
{
  CFStringRef text;

  if (status == errSecSuccess)
    return IUP_SECRET_OK;
  if (status == errSecItemNotFound)
  {
    iupStrCopyN(message, size, "not found");
    return IUP_SECRET_NOTFOUND;
  }

  text = SecCopyErrorMessageString(status, NULL);
  if (!text || !CFStringGetCString(text, message, (CFIndex)size, kCFStringEncodingUTF8))
    snprintf(message, size, "keychain error %d", (int)status);
  if (text)
    CFRelease(text);

  switch (status)
  {
  case errSecUserCanceled:
  case errSecAuthFailed:
  case errSecInteractionNotAllowed:
    return IUP_SECRET_LOCKED;
  case errSecNoSuchKeychain:
  case errSecNoDefaultKeychain:
  case errSecNotAvailable:
    return IUP_SECRET_UNSUPPORTED;
  default:
    return IUP_SECRET_FAILED;
  }
}

static CFDataRef cocoaSecretData(const unsigned char* data, int size)
{
  static const UInt8 empty = 0;
  if (size <= 0)
    return CFDataCreateWithBytesNoCopy(kCFAllocatorDefault, &empty, 0, kCFAllocatorNull);
  return CFDataCreate(kCFAllocatorDefault, data, size);
}

static CFMutableDictionaryRef cocoaSecretItem(const char* service, const char* account)
{
  CFMutableDictionaryRef query = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
  CFStringRef svce = CFStringCreateWithCString(kCFAllocatorDefault, service, kCFStringEncodingUTF8);
  CFStringRef acct = CFStringCreateWithCString(kCFAllocatorDefault, account, kCFStringEncodingUTF8);

  CFDictionarySetValue(query, kSecClass, kSecClassGenericPassword);
  if (svce)
  {
    CFDictionarySetValue(query, kSecAttrService, svce);
    CFRelease(svce);
  }
  if (acct)
  {
    CFDictionarySetValue(query, kSecAttrAccount, acct);
    CFRelease(acct);
  }
  return query;
}

static OSStatus cocoaSecretAdd(const char* service, const char* account, const unsigned char* data, int size, const char* label)
{
  CFMutableDictionaryRef query = cocoaSecretItem(service, account);
  CFDataRef value = cocoaSecretData(data, size);
  OSStatus status;

  CFDictionarySetValue(query, kSecValueData, value);
  if (label)
  {
    CFStringRef text = CFStringCreateWithCString(kCFAllocatorDefault, label, kCFStringEncodingUTF8);
    CFDictionarySetValue(query, kSecAttrDescription, CFSTR("master secret"));
    if (text)
    {
      CFDictionarySetValue(query, kSecAttrLabel, text);
      CFRelease(text);
    }
  }

  status = SecItemAdd(query, NULL);
  CFRelease(value);
  CFRelease(query);
  return status;
}

static OSStatus cocoaSecretUpdate(const char* service, const char* account, const unsigned char* data, int size)
{
  CFMutableDictionaryRef query = cocoaSecretItem(service, account);
  CFMutableDictionaryRef change = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
  CFDataRef value = cocoaSecretData(data, size);
  OSStatus status;

  CFDictionarySetValue(change, kSecValueData, value);
  status = SecItemUpdate(query, change);
  CFRelease(value);
  CFRelease(change);
  CFRelease(query);
  return status;
}

static OSStatus cocoaSecretFind(const char* service, const char* account, unsigned char** data, int* size)
{
  CFMutableDictionaryRef query = cocoaSecretItem(service, account);
  CFTypeRef result = NULL;
  OSStatus status;

  CFDictionarySetValue(query, kSecReturnData, kCFBooleanTrue);
  CFDictionarySetValue(query, kSecMatchLimit, kSecMatchLimitOne);
  status = SecItemCopyMatching(query, &result);
  CFRelease(query);

  if (status != errSecSuccess)
    return status;

  *size = 0;
  if (result && CFGetTypeID(result) == CFDataGetTypeID())
    *size = (int)CFDataGetLength((CFDataRef)result);

  *data = (unsigned char*)malloc(*size > 0 ? (size_t)*size : 1);
  if (*data && *size > 0)
    memcpy(*data, CFDataGetBytePtr((CFDataRef)result), (size_t)*size);
  if (result)
    CFRelease(result);

  if (!*data)
  {
    *size = 0;
    return errSecAllocate;
  }
  return errSecSuccess;
}

static int cocoaSecretStore(IsecretRequest* req, char* message, size_t size)
{
  OSStatus status = errSecSuccess;
  int i;

  for (i = 0; i < SECRET_ATTEMPTS; i++)
  {
    status = cocoaSecretAdd(req->service, req->account, req->data, req->size, NULL);
    if (status != errSecDuplicateItem)
      break;

    status = cocoaSecretUpdate(req->service, req->account, req->data, req->size);
    if (status != errSecItemNotFound)
      break;
  }
  return cocoaSecretStatus(status, message, size);
}

static int cocoaSecretMaster(IsecretRequest* req, char* message, size_t size)
{
  OSStatus status = errSecSuccess;
  int i;

  for (i = 0; i < SECRET_ATTEMPTS; i++)
  {
    unsigned char fresh[IUP_SECRET_MASTERSIZE];

    status = cocoaSecretFind("", req->service, &req->data, &req->size);
    if (status == errSecSuccess)
    {
      if (req->size != IUP_SECRET_MASTERSIZE)
      {
        snprintf(message, size, "the stored master secret of \"%.200s\" has %d bytes", req->service, req->size);
        return IUP_SECRET_FAILED;
      }
      return IUP_SECRET_OK;
    }
    if (status != errSecItemNotFound)
      return cocoaSecretStatus(status, message, size);

    if (SecRandomCopyBytes(kSecRandomDefault, sizeof(fresh), fresh) != errSecSuccess)
    {
      iupStrCopyN(message, size, "no random source");
      return IUP_SECRET_FAILED;
    }

    status = cocoaSecretAdd("", req->service, fresh, (int)sizeof(fresh), req->service);
    if (status == errSecSuccess)
    {
      req->data = (unsigned char*)malloc(sizeof(fresh));
      if (!req->data)
      {
        iupSecretWipe(fresh, sizeof(fresh));
        iupStrCopyN(message, size, "out of memory");
        return IUP_SECRET_FAILED;
      }
      memcpy(req->data, fresh, sizeof(fresh));
      req->size = (int)sizeof(fresh);
      iupSecretWipe(fresh, sizeof(fresh));
      return IUP_SECRET_OK;
    }
    iupSecretWipe(fresh, sizeof(fresh));

    if (status != errSecDuplicateItem)
      break;
  }
  return cocoaSecretStatus(status, message, size);
}

static void cocoaSecretRun(IsecretRequest* req)
{
  char message[256];
  int status;

  message[0] = 0;

  switch (req->type)
  {
  case IUP_SECRET_STORE:
    status = cocoaSecretStore(req, message, sizeof(message));
    break;
  case IUP_SECRET_RETRIEVE:
    status = cocoaSecretStatus(cocoaSecretFind(req->service, req->account, &req->data, &req->size), message, sizeof(message));
    break;
  case IUP_SECRET_REMOVE:
    {
      CFMutableDictionaryRef query = cocoaSecretItem(req->service, req->account);
      status = cocoaSecretStatus(SecItemDelete(query), message, sizeof(message));
      CFRelease(query);
    }
    break;
  default:
    status = cocoaSecretMaster(req, message, sizeof(message));
    break;
  }

  if (status != IUP_SECRET_OK && req->type != IUP_SECRET_STORE && req->data)
  {
    iupSecretWipe(req->data, (size_t)req->size);
    free(req->data);
    req->data = NULL;
    req->size = 0;
  }

  iupSecretDone(req, status, status == IUP_SECRET_OK ? NULL : message);
}

IUP_SDK_API int iupdrvSecretIsAvailable(void)
{
  return 1;
}

IUP_SDK_API void iupdrvSecretStart(IsecretRequest* req)
{
  if (!cocoa_secret_queue)
    cocoa_secret_queue = dispatch_queue_create("iup.secret", DISPATCH_QUEUE_SERIAL);

  dispatch_async(cocoa_secret_queue, ^{
    @autoreleasepool {
      cocoaSecretRun(req);
    }
  });
}
