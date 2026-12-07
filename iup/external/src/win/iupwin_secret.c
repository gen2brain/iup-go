/** \file
 * \brief Secret (Windows Credential Manager)
 *
 * See Copyright Notice in "iup.h"
 */

#include <windows.h>
#include <wincred.h>
#include <ntsecapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "iup.h"

#include "iup_str.h"
#include "iup_secret.h"

#define CRED_MAX_BLOB   (5 * 512)
#define CRED_MAX_TARGET 32767
#define CRED_MAX_USER   512
#define CHUNK_MAGIC     "secret-go chunks"
#define CHUNK_MAGIC_LEN 17
#define CHUNK_GEN       8
#define CHUNK_HEADER    (CHUNK_MAGIC_LEN + 4 + 8 + 32 + CHUNK_GEN)
#define CHUNK_MAX       (1 << 16)
#define PREFIX_MASTER   ":master:"
#define PREFIX_CHUNK    ":chunk:"

typedef struct _IwinSecretFold
{
  unsigned int lo, hi, step;
} IwinSecretFold;

static const IwinSecretFold winSecretFoldTable[] = {
  {0x00C0, 0x00D6, 1}, {0x00D8, 0x00DE, 1}, {0x0100, 0x012E, 2}, {0x0131, 0x0132, 1}, {0x0134, 0x0136, 2},
  {0x0139, 0x0147, 2}, {0x014A, 0x0178, 2}, {0x0179, 0x0181, 2}, {0x0182, 0x0186, 2}, {0x0187, 0x0189, 2},
  {0x018A, 0x018B, 1}, {0x018E, 0x0191, 1}, {0x0193, 0x0194, 1}, {0x0196, 0x0198, 1}, {0x019C, 0x019D, 1},
  {0x019F, 0x01A0, 1}, {0x01A2, 0x01A6, 2}, {0x01A7, 0x01A9, 2}, {0x01AC, 0x01AE, 2}, {0x01AF, 0x01B1, 2},
  {0x01B2, 0x01B3, 1}, {0x01B5, 0x01B7, 2}, {0x01B8, 0x01B8, 1}, {0x01BC, 0x01BC, 1}, {0x01C4, 0x01C5, 1},
  {0x01C7, 0x01C8, 1}, {0x01CA, 0x01CB, 1}, {0x01CD, 0x01DB, 2}, {0x01DE, 0x01EE, 2}, {0x01F1, 0x01F2, 1},
  {0x01F4, 0x01F6, 2}, {0x01F7, 0x01F8, 1}, {0x01FA, 0x0232, 2}, {0x023A, 0x023B, 1}, {0x023D, 0x023E, 1},
  {0x0241, 0x0243, 2}, {0x0244, 0x0246, 1}, {0x0248, 0x024E, 2}, {0x0370, 0x0372, 2}, {0x0376, 0x0376, 1},
  {0x037F, 0x037F, 1}, {0x0386, 0x0388, 2}, {0x0389, 0x038A, 1}, {0x038C, 0x038E, 2}, {0x038F, 0x0391, 2},
  {0x0392, 0x03A1, 1}, {0x03A3, 0x03AB, 1}, {0x03B9, 0x03B9, 1}, {0x03BC, 0x03BC, 1}, {0x03C3, 0x03C3, 1},
  {0x03CF, 0x03D1, 1}, {0x03D5, 0x03D6, 1}, {0x03D8, 0x03F0, 2}, {0x03F1, 0x03F1, 1}, {0x03F4, 0x03F5, 1},
  {0x03F7, 0x03F9, 2}, {0x03FA, 0x03FA, 1}, {0x03FD, 0x042F, 1}, {0x0460, 0x0480, 2}, {0x048A, 0x04C0, 2},
  {0x04C1, 0x04CD, 2}, {0x04D0, 0x052E, 2}, {0x0531, 0x0556, 1}, {0x10A0, 0x10C5, 1}, {0x10C7, 0x10C7, 1},
  {0x10CD, 0x10CD, 1}, {0x13A0, 0x13F5, 1}, {0x1C80, 0x1C87, 1}, {0x1C89, 0x1C89, 1}, {0x1C90, 0x1CBA, 1},
  {0x1CBD, 0x1CBF, 1}, {0x1E00, 0x1E94, 2}, {0x1E9B, 0x1E9B, 1}, {0x1E9E, 0x1EFE, 2}, {0x1F08, 0x1F0F, 1},
  {0x1F18, 0x1F1D, 1}, {0x1F28, 0x1F2F, 1}, {0x1F38, 0x1F3F, 1}, {0x1F48, 0x1F4D, 1}, {0x1F59, 0x1F5F, 2},
  {0x1F68, 0x1F6F, 1}, {0x1F88, 0x1F8F, 1}, {0x1F98, 0x1F9F, 1}, {0x1FA8, 0x1FAF, 1}, {0x1FB8, 0x1FBC, 1},
  {0x1FBE, 0x1FBE, 1}, {0x1FC8, 0x1FCC, 1}, {0x1FD3, 0x1FD3, 1}, {0x1FD8, 0x1FDB, 1}, {0x1FE3, 0x1FE3, 1},
  {0x1FE8, 0x1FEC, 1}, {0x1FF8, 0x1FFC, 1}, {0x2126, 0x2126, 1}, {0x212A, 0x212B, 1}, {0x2132, 0x2132, 1},
  {0x2160, 0x216F, 1}, {0x2183, 0x2183, 1}, {0x24B6, 0x24CF, 1}, {0x2C00, 0x2C2F, 1}, {0x2C60, 0x2C62, 2},
  {0x2C63, 0x2C64, 1}, {0x2C67, 0x2C6D, 2}, {0x2C6E, 0x2C70, 1}, {0x2C72, 0x2C72, 1}, {0x2C75, 0x2C75, 1},
  {0x2C7E, 0x2C80, 1}, {0x2C82, 0x2CE2, 2}, {0x2CEB, 0x2CED, 2}, {0x2CF2, 0x2CF2, 1}, {0xA640, 0xA64A, 2},
  {0xA64B, 0xA64C, 1}, {0xA64E, 0xA66C, 2}, {0xA680, 0xA69A, 2}, {0xA722, 0xA72E, 2}, {0xA732, 0xA76E, 2},
  {0xA779, 0xA77D, 2}, {0xA77E, 0xA786, 2}, {0xA78B, 0xA78D, 2}, {0xA790, 0xA792, 2}, {0xA796, 0xA7AA, 2},
  {0xA7AB, 0xA7AE, 1}, {0xA7B0, 0xA7B4, 1}, {0xA7B6, 0xA7C4, 2}, {0xA7C5, 0xA7C7, 1}, {0xA7C9, 0xA7CB, 2},
  {0xA7CC, 0xA7DC, 2}, {0xA7F5, 0xA7F5, 1}, {0xFB06, 0xFB06, 1}, {0xFF21, 0xFF3A, 1}, {0x10400, 0x10427, 1},
  {0x104B0, 0x104D3, 1}, {0x10570, 0x1057A, 1}, {0x1057C, 0x1058A, 1}, {0x1058C, 0x10592, 1}, {0x10594, 0x10595, 1},
  {0x10C80, 0x10CB2, 1}, {0x10D50, 0x10D65, 1}, {0x118A0, 0x118BF, 1}, {0x16E40, 0x16E5F, 1}, {0x16EA0, 0x16EB8, 1},
  {0x1E900, 0x1E921, 1}
};

typedef struct _IwinSecretBuffer
{
  char* data;
  size_t len, cap;
} IwinSecretBuffer;


static int winSecretAppend(IwinSecretBuffer* b, const char* data, size_t len)
{
  if (b->len + len + 1 > b->cap)
  {
    size_t cap = (b->len + len + 1) * 2;
    char* grown = (char*)realloc(b->data, cap);
    if (!grown)
      return 0;
    b->data = grown;
    b->cap = cap;
  }
  memcpy(b->data + b->len, data, len);
  b->len += len;
  b->data[b->len] = 0;
  return 1;
}

static int winSecretEscaped(unsigned int r)
{
  int lo = 0, hi = (int)(sizeof(winSecretFoldTable) / sizeof(winSecretFoldTable[0])) - 1;

  while (lo <= hi)
  {
    int mid = (lo + hi) / 2;
    const IwinSecretFold* f = &winSecretFoldTable[mid];
    if (r < f->lo)
      hi = mid - 1;
    else if (r > f->hi)
      lo = mid + 1;
    else
      return (r - f->lo) % f->step == 0;
  }
  return 0;
}

static int winSecretFold(IwinSecretBuffer* b, const char* str, int escape_separator)
{
  const unsigned char* p = (const unsigned char*)str;

  while (*p)
  {
    const unsigned char* start = p;
    unsigned int r = *p++;
    char text[16];

    if (r >= 0xF0)
    {
      r = ((r & 0x07) << 18) | ((p[0] & 0x3F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F);
      p += 3;
    }
    else if (r >= 0xE0)
    {
      r = ((r & 0x0F) << 12) | ((p[0] & 0x3F) << 6) | (p[1] & 0x3F);
      p += 2;
    }
    else if (r >= 0xC0)
    {
      r = ((r & 0x1F) << 6) | (p[0] & 0x3F);
      p += 1;
    }

    if (escape_separator && (r == '\\' || r == ':'))
    {
      text[0] = '\\';
      text[1] = (char)r;
      if (!winSecretAppend(b, text, 2))
        return 0;
    }
    else if (r == '^')
    {
      if (!winSecretAppend(b, "^^", 2))
        return 0;
    }
    else if (r >= 'A' && r <= 'Z')
    {
      text[0] = '^';
      text[1] = (char)(r + 'a' - 'A');
      if (!winSecretAppend(b, text, 2))
        return 0;
    }
    else if (winSecretEscaped(r))
    {
      int n = snprintf(text, sizeof(text), "^{%x}", r);
      if (!winSecretAppend(b, text, (size_t)n))
        return 0;
    }
    else if (!winSecretAppend(b, (const char*)start, (size_t)(p - start)))
      return 0;
  }
  return 1;
}

static WCHAR* winSecretWide(const char* str)
{
  int n = MultiByteToWideChar(CP_UTF8, 0, str, -1, NULL, 0);
  WCHAR* wstr;
  if (n <= 0)
    return NULL;
  wstr = (WCHAR*)malloc((size_t)n * sizeof(WCHAR));
  if (wstr)
    MultiByteToWideChar(CP_UTF8, 0, str, -1, wstr, n);
  return wstr;
}

static char* winSecretUTF8(const WCHAR* wstr)
{
  int n = WideCharToMultiByte(CP_UTF8, 0, wstr, -1, NULL, 0, NULL, NULL);
  char* str;
  if (n <= 0)
    return NULL;
  str = (char*)malloc((size_t)n);
  if (str)
    WideCharToMultiByte(CP_UTF8, 0, wstr, -1, str, n, NULL, NULL);
  return str;
}

static int winSecretStatus(DWORD error, char* message, size_t size)
{
  WCHAR* text = NULL;

  if (error == ERROR_NOT_FOUND)
  {
    iupStrCopyN(message, size, "not found");
    return IUP_SECRET_NOTFOUND;
  }

  if (FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, error, 0, (LPWSTR)&text, 0, NULL) && text)
  {
    char* utf8 = winSecretUTF8(text);
    size_t len;
    iupStrCopyN(message, size, utf8 ? utf8 : "Credential Manager error");
    free(utf8);
    LocalFree(text);
    len = strlen(message);
    while (len > 0 && (message[len - 1] == '\n' || message[len - 1] == '\r' || message[len - 1] == ' '))
      message[--len] = 0;
  }
  else
    snprintf(message, size, "Credential Manager error %lu", (unsigned long)error);

  if (error == ERROR_NO_SUCH_LOGON_SESSION)
    return IUP_SECRET_UNSUPPORTED;
  return IUP_SECRET_FAILED;
}

static int winSecretWrite(const char* name, const char* user, const unsigned char* blob, int size, char* message, size_t message_size)
{
  CREDENTIALW cred;
  WCHAR* target = winSecretWide(name);
  WCHAR* wuser = winSecretWide(user);
  WCHAR empty = 0;
  int status = IUP_SECRET_OK;

  if (!target || !wuser)
  {
    free(target);
    free(wuser);
    iupStrCopyN(message, message_size, "out of memory");
    return IUP_SECRET_FAILED;
  }

  memset(&cred, 0, sizeof(cred));
  cred.Type = CRED_TYPE_GENERIC;
  cred.TargetName = target;
  cred.Persist = CRED_PERSIST_LOCAL_MACHINE;
  cred.UserName = wcslen(wuser) > CRED_MAX_USER ? &empty : wuser;
  cred.CredentialBlobSize = (DWORD)size;
  cred.CredentialBlob = size > 0 ? (LPBYTE)blob : NULL;

  if (!CredWriteW(&cred, 0))
    status = winSecretStatus(GetLastError(), message, message_size);

  free(target);
  free(wuser);
  return status;
}

static int winSecretRead(const char* name, unsigned char** blob, int* size, char* message, size_t message_size)
{
  PCREDENTIALW cred = NULL;
  WCHAR* target = winSecretWide(name);
  unsigned char* out;

  if (!target)
  {
    iupStrCopyN(message, message_size, "out of memory");
    return IUP_SECRET_FAILED;
  }

  if (!CredReadW(target, CRED_TYPE_GENERIC, 0, &cred))
  {
    DWORD error = GetLastError();
    free(target);
    return winSecretStatus(error, message, message_size);
  }
  free(target);

  out = (unsigned char*)malloc(cred->CredentialBlobSize > 0 ? cred->CredentialBlobSize : 1);
  if (!out)
  {
    CredFree(cred);
    iupStrCopyN(message, message_size, "out of memory");
    return IUP_SECRET_FAILED;
  }
  if (cred->CredentialBlobSize > 0 && cred->CredentialBlob)
    memcpy(out, cred->CredentialBlob, cred->CredentialBlobSize);
  *size = cred->CredentialBlob ? (int)cred->CredentialBlobSize : 0;
  *blob = out;

  if (cred->CredentialBlob)
    iupSecretWipe(cred->CredentialBlob, cred->CredentialBlobSize);
  CredFree(cred);
  return IUP_SECRET_OK;
}

static int winSecretErase(const char* name, char* message, size_t message_size)
{
  WCHAR* target = winSecretWide(name);
  int status = IUP_SECRET_OK;

  if (!target)
  {
    iupStrCopyN(message, message_size, "out of memory");
    return IUP_SECRET_FAILED;
  }

  if (!CredDeleteW(target, CRED_TYPE_GENERIC, 0))
    status = winSecretStatus(GetLastError(), message, message_size);

  free(target);
  return status;
}

static void winSecretGeneration(const unsigned char* head, char* gen)
{
  int i;
  for (i = 0; i < CHUNK_GEN; i++)
    snprintf(gen + 2 * i, 3, "%02x", head[CHUNK_HEADER - CHUNK_GEN + i]);
}

static char* winSecretChunkName(const char* name, const char* gen, int index)
{
  size_t len = strlen(PREFIX_CHUNK) + strlen(name) + strlen(gen) + 16;
  char* chunk = (char*)malloc(len);
  if (chunk)
    snprintf(chunk, len, PREFIX_CHUNK "%s:%s:%d", name, gen, index);
  return chunk;
}

static int winSecretChunks(const unsigned char* blob, int size)
{
  unsigned int n;

  if (size != CHUNK_HEADER || memcmp(blob, CHUNK_MAGIC, CHUNK_MAGIC_LEN) != 0)
    return 0;

  n = (unsigned int)blob[CHUNK_MAGIC_LEN] | ((unsigned int)blob[CHUNK_MAGIC_LEN + 1] << 8) |
      ((unsigned int)blob[CHUNK_MAGIC_LEN + 2] << 16) | ((unsigned int)blob[CHUNK_MAGIC_LEN + 3] << 24);
  if (n == 0 || n > CHUNK_MAX)
    return 0;
  return (int)n;
}

static int winSecretPart(const char* suffix, char* gen)
{
  const char* colon = strchr(suffix, ':');
  const char* p;

  if (!colon || colon - suffix != 2 * CHUNK_GEN || !colon[1])
    return 0;
  for (p = suffix; p < colon; p++)
  {
    if (!((*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'f')))
      return 0;
  }
  for (p = colon + 1; *p; p++)
  {
    if (*p < '0' || *p > '9')
      return 0;
  }
  memcpy(gen, suffix, 2 * CHUNK_GEN);
  gen[2 * CHUNK_GEN] = 0;
  return 1;
}

static int winSecretSweep(const char* name, const char* keep, char* message, size_t message_size)
{
  size_t prefix_len = strlen(PREFIX_CHUNK) + strlen(name) + 1;
  char* prefix = (char*)malloc(prefix_len + 2);
  WCHAR* filter;
  PCREDENTIALW* creds = NULL;
  DWORD count = 0, i;
  int status = IUP_SECRET_OK;

  if (!prefix)
  {
    iupStrCopyN(message, message_size, "out of memory");
    return IUP_SECRET_FAILED;
  }
  snprintf(prefix, prefix_len + 2, PREFIX_CHUNK "%s:*", name);
  filter = winSecretWide(prefix);
  prefix[prefix_len] = 0;

  if (!filter)
  {
    free(prefix);
    iupStrCopyN(message, message_size, "out of memory");
    return IUP_SECRET_FAILED;
  }

  if (!CredEnumerateW(filter, 0, &count, &creds))
  {
    DWORD error = GetLastError();
    free(filter);
    free(prefix);
    if (error == ERROR_NOT_FOUND)
      return IUP_SECRET_OK;
    return winSecretStatus(error, message, message_size);
  }
  free(filter);

  for (i = 0; i < count && status == IUP_SECRET_OK; i++)
  {
    char* target = winSecretUTF8(creds[i]->TargetName);
    char gen[2 * CHUNK_GEN + 1];

    if (target && strncmp(target, prefix, prefix_len) == 0 && winSecretPart(target + prefix_len, gen) && (!keep || strcmp(gen, keep) != 0))
    {
      status = winSecretErase(target, message, message_size);
      if (status == IUP_SECRET_NOTFOUND)
        status = IUP_SECRET_OK;
    }
    free(target);
  }

  CredFree(creds);
  free(prefix);
  return status;
}

static int winSecretStore(const char* name, const char* user, const unsigned char* data, int size, char* message, size_t message_size)
{
  unsigned char head[CHUNK_HEADER];
  char gen[2 * CHUNK_GEN + 1];
  long long total = size;
  int n, i, status;

  if (size <= CRED_MAX_BLOB && !winSecretChunks(data, size))
  {
    status = winSecretWrite(name, user, data, size, message, message_size);
    if (status != IUP_SECRET_OK)
      return status;
    return winSecretSweep(name, NULL, message, message_size);
  }

  if (total > (long long)CHUNK_MAX * CRED_MAX_BLOB)
  {
    iupStrCopyN(message, message_size, "the secret is too large");
    return IUP_SECRET_FAILED;
  }
  n = (int)((total + CRED_MAX_BLOB - 1) / CRED_MAX_BLOB);
  if (n < 1)
    n = 1;

  memcpy(head, CHUNK_MAGIC, CHUNK_MAGIC_LEN);
  for (i = 0; i < 4; i++)
    head[CHUNK_MAGIC_LEN + i] = (unsigned char)((unsigned int)n >> (8 * i));
  for (i = 0; i < 8; i++)
    head[CHUNK_MAGIC_LEN + 4 + i] = (unsigned char)((unsigned long long)total >> (8 * i));
  iupSecretSHA256(data, (size_t)size, head + CHUNK_MAGIC_LEN + 12);
  if (!RtlGenRandom(head + CHUNK_HEADER - CHUNK_GEN, CHUNK_GEN))
  {
    iupStrCopyN(message, message_size, "no random source");
    return IUP_SECRET_FAILED;
  }
  winSecretGeneration(head, gen);

  for (i = 0; i < n; i++)
  {
    char* chunk = winSecretChunkName(name, gen, i);
    int part = size - i * CRED_MAX_BLOB < CRED_MAX_BLOB ? size - i * CRED_MAX_BLOB : CRED_MAX_BLOB;
    if (!chunk)
    {
      iupStrCopyN(message, message_size, "out of memory");
      return IUP_SECRET_FAILED;
    }
    status = winSecretWrite(chunk, user, data + i * CRED_MAX_BLOB, part, message, message_size);
    free(chunk);
    if (status != IUP_SECRET_OK)
      return status;
  }

  status = winSecretWrite(name, user, head, CHUNK_HEADER, message, message_size);
  if (status != IUP_SECRET_OK)
    return status;
  return winSecretSweep(name, gen, message, message_size);
}

static int winSecretAssemble(const char* name, const unsigned char* head, int n, unsigned char** data, int* size, char* message, size_t message_size)
{
  unsigned long long total = 0;
  unsigned char digest[32];
  char gen[2 * CHUNK_GEN + 1];
  unsigned char* out;
  int i, filled = 0;

  for (i = 0; i < 8; i++)
    total |= (unsigned long long)head[CHUNK_MAGIC_LEN + 4 + i] << (8 * i);
  if (total > (unsigned long long)n * CRED_MAX_BLOB)
  {
    iupStrCopyN(message, message_size, "the stored secret is damaged");
    return IUP_SECRET_FAILED;
  }

  out = (unsigned char*)malloc(total > 0 ? (size_t)total : 1);
  if (!out)
  {
    iupStrCopyN(message, message_size, "out of memory");
    return IUP_SECRET_FAILED;
  }

  winSecretGeneration(head, gen);

  for (i = 0; i < n; i++)
  {
    char* chunk = winSecretChunkName(name, gen, i);
    unsigned char* part = NULL;
    int part_size = 0, status;

    if (!chunk)
    {
      iupSecretWipe(out, (size_t)filled);
      free(out);
      iupStrCopyN(message, message_size, "out of memory");
      return IUP_SECRET_FAILED;
    }
    status = winSecretRead(chunk, &part, &part_size, message, message_size);
    free(chunk);

    if (status != IUP_SECRET_OK || (unsigned long long)filled + (unsigned long long)part_size > total)
    {
      if (part)
      {
        iupSecretWipe(part, (size_t)part_size);
        free(part);
      }
      iupSecretWipe(out, (size_t)filled);
      free(out);
      snprintf(message, message_size, "the stored secret is damaged: part %d", i);
      return IUP_SECRET_FAILED;
    }

    memcpy(out + filled, part, (size_t)part_size);
    filled += part_size;
    iupSecretWipe(part, (size_t)part_size);
    free(part);
  }

  iupSecretSHA256(out, (size_t)filled, digest);
  if ((unsigned long long)filled != total || memcmp(digest, head + CHUNK_MAGIC_LEN + 12, 32) != 0)
  {
    iupSecretWipe(out, (size_t)filled);
    free(out);
    iupStrCopyN(message, message_size, "the stored secret is damaged");
    return IUP_SECRET_FAILED;
  }

  *data = out;
  *size = filled;
  return IUP_SECRET_OK;
}

static int winSecretLoad(const char* name, unsigned char** data, int* size, char* message, size_t message_size)
{
  unsigned char* head = NULL;
  int head_size = 0, n, status;

  status = winSecretRead(name, &head, &head_size, message, message_size);
  if (status != IUP_SECRET_OK)
    return status;

  n = winSecretChunks(head, head_size);
  if (!n)
  {
    *data = head;
    *size = head_size;
    return IUP_SECRET_OK;
  }

  status = winSecretAssemble(name, head, n, data, size, message, message_size);
  iupSecretWipe(head, (size_t)head_size);
  free(head);
  return status;
}

static char* winSecretTarget(const char* service, const char* account)
{
  IwinSecretBuffer b = { NULL, 0, 0 };

  if (!winSecretFold(&b, service, 1) || !winSecretAppend(&b, ":", 1) || !winSecretFold(&b, account, 0))
  {
    free(b.data);
    return NULL;
  }
  return b.data;
}

static DWORD WINAPI winSecretThread(LPVOID arg)
{
  IsecretRequest* req = (IsecretRequest*)arg;
  char message[256];
  char* name = NULL;
  HANDLE mutex;
  int status = IUP_SECRET_OK;

  message[0] = 0;

  if (req->type == IUP_SECRET_MASTER)
  {
    IwinSecretBuffer b = { NULL, 0, 0 };
    if (winSecretAppend(&b, PREFIX_MASTER, strlen(PREFIX_MASTER)) && winSecretFold(&b, req->service, 0))
      name = b.data;
    else
      free(b.data);
  }
  else
    name = winSecretTarget(req->service, req->account);

  if (!name)
  {
    iupSecretDone(req, IUP_SECRET_FAILED, "out of memory");
    return 0;
  }

  if (req->type != IUP_SECRET_MASTER && strlen(name) > CRED_MAX_TARGET / 4)
  {
    free(name);
    iupSecretDone(req, IUP_SECRET_FAILED, "SERVICE and ACCOUNT are too long");
    return 0;
  }

  mutex = CreateMutexW(NULL, FALSE, L"Local\\secret-go");
  if (!mutex || WaitForSingleObject(mutex, INFINITE) == WAIT_FAILED)
  {
    status = winSecretStatus(GetLastError(), message, sizeof(message));
    if (status == IUP_SECRET_OK || status == IUP_SECRET_NOTFOUND)
      status = IUP_SECRET_FAILED;
    if (mutex)
      CloseHandle(mutex);
    free(name);
    iupSecretDone(req, status, message);
    return 0;
  }

  switch (req->type)
  {
  case IUP_SECRET_STORE:
    status = winSecretStore(name, req->account, req->data, req->size, message, sizeof(message));
    break;
  case IUP_SECRET_RETRIEVE:
    status = winSecretLoad(name, &req->data, &req->size, message, sizeof(message));
    break;
  case IUP_SECRET_REMOVE:
    {
      int swept;
      status = winSecretErase(name, message, sizeof(message));
      if (status == IUP_SECRET_OK || status == IUP_SECRET_NOTFOUND)
      {
        swept = winSecretSweep(name, NULL, message, sizeof(message));
        if (swept != IUP_SECRET_OK)
          status = swept;
      }
    }
    break;
  default:
    status = winSecretRead(name, &req->data, &req->size, message, sizeof(message));
    if (status == IUP_SECRET_OK && req->size != IUP_SECRET_MASTERSIZE)
    {
      snprintf(message, sizeof(message), "the stored master secret of \"%.200s\" has %d bytes", req->service, req->size);
      status = IUP_SECRET_FAILED;
    }
    else if (status == IUP_SECRET_NOTFOUND)
    {
      req->data = (unsigned char*)malloc(IUP_SECRET_MASTERSIZE);
      if (!req->data)
      {
        iupStrCopyN(message, sizeof(message), "out of memory");
        status = IUP_SECRET_FAILED;
      }
      else if (!RtlGenRandom(req->data, IUP_SECRET_MASTERSIZE))
      {
        iupStrCopyN(message, sizeof(message), "no random source");
        status = IUP_SECRET_FAILED;
      }
      else
      {
        req->size = IUP_SECRET_MASTERSIZE;
        status = winSecretWrite(name, req->service, req->data, req->size, message, sizeof(message));
      }
    }
    break;
  }

  ReleaseMutex(mutex);
  CloseHandle(mutex);
  free(name);

  if (status != IUP_SECRET_OK && req->type != IUP_SECRET_STORE && req->data)
  {
    iupSecretWipe(req->data, (size_t)req->size);
    free(req->data);
    req->data = NULL;
    req->size = 0;
  }

  iupSecretDone(req, status, status == IUP_SECRET_OK ? NULL : message);
  return 0;
}

IUP_SDK_API int iupdrvSecretIsAvailable(void)
{
  PCREDENTIALW* creds = NULL;
  DWORD count = 0;

  if (CredEnumerateW(L":master:*", 0, &count, &creds))
  {
    CredFree(creds);
    return 1;
  }
  return GetLastError() == ERROR_NOT_FOUND;
}

IUP_SDK_API void iupdrvSecretStart(IsecretRequest* req)
{
  HANDLE thread = CreateThread(NULL, 0, winSecretThread, req, 0, NULL);
  if (!thread)
  {
    iupSecretDone(req, IUP_SECRET_FAILED, "could not start a thread");
    return;
  }
  CloseHandle(thread);
}
