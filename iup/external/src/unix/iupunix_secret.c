/** \file
 * \brief Secret (Secret Service and Secret portal over D-Bus)
 *
 * See Copyright Notice in "iup.h"
 */

#define _GNU_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <limits.h>
#include <pthread.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <errno.h>
#include <time.h>

#ifdef IUPDBUS_USE_DLOPEN
#include "iupunix_dbus.h"
#else
#include <dbus/dbus.h>
#endif

#include "iup.h"

#include "iup_str.h"
#include "iup_secret.h"

#define SECRET_NAME        "org.freedesktop.secrets"
#define SECRET_PATH        "/org/freedesktop/secrets"
#define SECRET_SERVICE     "org.freedesktop.Secret.Service"
#define SECRET_COLLECTION  "org.freedesktop.Secret.Collection"
#define SECRET_ITEM        "org.freedesktop.Secret.Item"
#define SECRET_PROMPT      "org.freedesktop.Secret.Prompt"
#define SECRET_SESSION     "org.freedesktop.Secret.Session"
#define PORTAL_NAME        "org.freedesktop.portal.Desktop"
#define PORTAL_PATH        "/org/freedesktop/portal/desktop"
#define PORTAL_SECRET      "org.freedesktop.portal.Secret"
#define PORTAL_REQUEST     "org.freedesktop.portal.Request"
#define DBUS_NAME          "org.freedesktop.DBus"
#define DBUS_PATH          "/org/freedesktop/DBus"
#define DBUS_PEER          "org.freedesktop.DBus.Peer"
#define DBUS_PROPERTIES    "org.freedesktop.DBus.Properties"

#define ERR_NO_METHOD      "org.freedesktop.DBus.Error.UnknownMethod"
#define ERR_NO_SUCH        "org.freedesktop.DBus.Error.UnknownObject"
#define ERR_NO_SERVICE     "org.freedesktop.DBus.Error.ServiceUnknown"
#define ERR_NO_OWNER       "org.freedesktop.DBus.Error.NameHasNoOwner"
#define ERR_DENIED         "org.freedesktop.DBus.Error.AccessDenied"
#define ERR_IS_LOCKED      "org.freedesktop.Secret.Error.IsLocked"
#define ERR_NO_OBJECT      "org.freedesktop.Secret.Error.NoSuchObject"
#define ERR_NO_SESSION     "org.freedesktop.Secret.Error.NoSession"

#define SECRET_LOST        100
#define SECRET_RETRIES     4
#define DBUS_NO_TIMEOUT    INT_MAX
#define PORTAL_TIMEOUT     10000
#define PORTAL_MAX         65536

typedef struct _IunixSecretPaths
{
  char** path;
  int count;
} IunixSecretPaths;

typedef struct _IunixSecret
{
  DBusConnection* bus;
  char* session;
  char* owner;
  int sandboxed;
  char error_name[128];
  char message[256];
} IunixSecret;


static int unixSecretFail(IunixSecret* s, int status, const char* message)
{
  iupStrCopyN(s->message, sizeof(s->message), message);
  return status;
}

static int unixSecretError(IunixSecret* s, const char* name)
{
  return strcmp(s->error_name, name) == 0;
}

static char* unixSecretPrintf(const char* format, ...)
{
  va_list args;
  char* str;
  int len;

  va_start(args, format);
  len = vsnprintf(NULL, 0, format, args);
  va_end(args);
  if (len < 0)
    return NULL;

  str = (char*)malloc((size_t)len + 1);
  if (!str)
    return NULL;

  va_start(args, format);
  vsnprintf(str, (size_t)len + 1, format, args);
  va_end(args);
  return str;
}

static DBusMessage* unixSecretSend(IunixSecret* s, DBusMessage* msg)
{
  DBusError error;
  DBusMessage* reply;

  s->error_name[0] = 0;
  if (!msg)
  {
    unixSecretFail(s, IUP_SECRET_FAILED, "out of memory");
    return NULL;
  }

  dbus_error_init(&error);
  reply = dbus_connection_send_with_reply_and_block(s->bus, msg, DBUS_NO_TIMEOUT, &error);
  dbus_message_unref(msg);

  if (dbus_error_is_set(&error))
  {
    iupStrCopyN(s->error_name, sizeof(s->error_name), error.name ? error.name : "");
    iupStrCopyN(s->message, sizeof(s->message), error.message ? error.message : s->error_name);
    if (s->session && error.message && strstr(error.message, s->session))
      iupStrCopyN(s->error_name, sizeof(s->error_name), ERR_NO_SESSION);
    dbus_error_free(&error);
    if (reply)
      dbus_message_unref(reply);
    return NULL;
  }

  if (!reply)
    unixSecretFail(s, IUP_SECRET_FAILED, "no reply from the keyring");
  return reply;
}

static int unixSecretFailed(IunixSecret* s)
{
  if (unixSecretError(s, ERR_NO_SERVICE) || unixSecretError(s, ERR_NO_OWNER) || unixSecretError(s, ERR_DENIED))
    return IUP_SECRET_UNSUPPORTED;
  if (unixSecretError(s, ERR_NO_SESSION))
    return SECRET_LOST;
  return IUP_SECRET_FAILED;
}

static DBusMessage* unixSecretMethod(const char* path, const char* iface, const char* member)
{
  return dbus_message_new_method_call(SECRET_NAME, path, iface, member);
}

static int unixSecretArg(DBusMessage* msg, int index, int type, void* value)
{
  DBusMessageIter iter;
  int i;

  if (!dbus_message_iter_init(msg, &iter))
    return 0;
  for (i = 0; i < index; i++)
  {
    if (!dbus_message_iter_next(&iter))
      return 0;
  }
  if (dbus_message_iter_get_arg_type(&iter) != type)
    return 0;
  dbus_message_iter_get_basic(&iter, value);
  return 1;
}

static char* unixSecretPathArg(DBusMessage* msg, int index)
{
  const char* path = NULL;
  if (!unixSecretArg(msg, index, DBUS_TYPE_OBJECT_PATH, &path))
    return NULL;
  return iupStrDup(path);
}

static int unixSecretNoPath(const char* path)
{
  return !path || strcmp(path, "/") == 0;
}

static void unixSecretFreePaths(IunixSecretPaths* list)
{
  int i;
  for (i = 0; i < list->count; i++)
    free(list->path[i]);
  free(list->path);
  list->path = NULL;
  list->count = 0;
}

static int unixSecretAddPath(IunixSecretPaths* list, const char* path)
{
  char** grown = (char**)realloc(list->path, (size_t)(list->count + 1) * sizeof(char*));
  if (!grown)
    return 0;
  list->path = grown;
  list->path[list->count] = iupStrDup(path);
  if (!list->path[list->count])
    return 0;
  list->count++;
  return 1;
}

static int unixSecretReadPaths(DBusMessageIter* iter, IunixSecretPaths* list)
{
  DBusMessageIter sub;

  if (dbus_message_iter_get_arg_type(iter) != DBUS_TYPE_ARRAY)
    return 0;
  dbus_message_iter_recurse(iter, &sub);
  while (dbus_message_iter_get_arg_type(&sub) == DBUS_TYPE_OBJECT_PATH)
  {
    const char* path = NULL;
    dbus_message_iter_get_basic(&sub, &path);
    if (!unixSecretAddPath(list, path))
      return 0;
    dbus_message_iter_next(&sub);
  }
  return dbus_message_iter_get_arg_type(&sub) == DBUS_TYPE_INVALID;
}

static void unixSecretAppendBytes(DBusMessageIter* iter, const unsigned char* data, int size)
{
  DBusMessageIter sub;
  int i;
  dbus_message_iter_open_container(iter, DBUS_TYPE_ARRAY, "y", &sub);
  for (i = 0; i < size; i++)
    dbus_message_iter_append_basic(&sub, DBUS_TYPE_BYTE, &data[i]);
  dbus_message_iter_close_container(iter, &sub);
}

static void unixSecretAppendAttributes(DBusMessageIter* iter, const char** attrs)
{
  DBusMessageIter array;
  int i;
  dbus_message_iter_open_container(iter, DBUS_TYPE_ARRAY, "{ss}", &array);
  for (i = 0; attrs[i]; i += 2)
  {
    DBusMessageIter entry;
    dbus_message_iter_open_container(&array, DBUS_TYPE_DICT_ENTRY, NULL, &entry);
    dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &attrs[i]);
    dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &attrs[i + 1]);
    dbus_message_iter_close_container(&array, &entry);
  }
  dbus_message_iter_close_container(iter, &array);
}

static int unixSecretIsUTF8(const unsigned char* data, int size)
{
  int i = 0;
  while (i < size)
  {
    unsigned int c = data[i++], min;
    int n, k;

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

    if (i + n > size)
      return 0;
    for (k = 0; k < n; k++)
    {
      if ((data[i + k] & 0xC0) != 0x80)
        return 0;
      c = (c << 6) | (data[i + k] & 0x3F);
    }
    i += n;

    if (c < min || c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF))
      return 0;
  }
  return 1;
}

static char* unixSecretOwner(IunixSecret* s, const char* name)
{
  DBusMessage* msg = dbus_message_new_method_call(DBUS_NAME, DBUS_PATH, DBUS_NAME, "GetNameOwner");
  DBusMessage* reply;
  const char* owner = NULL;
  char* copy = NULL;

  if (msg)
    dbus_message_append_args(msg, DBUS_TYPE_STRING, &name, DBUS_TYPE_INVALID);
  reply = unixSecretSend(s, msg);
  if (!reply)
    return NULL;
  if (unixSecretArg(reply, 0, DBUS_TYPE_STRING, &owner))
    copy = iupStrDup(owner);
  dbus_message_unref(reply);
  return copy;
}

static int unixSecretAddMatch(IunixSecret* s, const char* rule)
{
  DBusError error;
  dbus_error_init(&error);
  dbus_bus_add_match(s->bus, rule, &error);
  if (dbus_error_is_set(&error))
  {
    unixSecretFail(s, IUP_SECRET_FAILED, error.message ? error.message : "AddMatch failed");
    dbus_error_free(&error);
    return 0;
  }
  return 1;
}

static int unixSecretWait(IunixSecret* s, const char* rule, const char* sender, const char* iface, const char* member, const char* path, DBusMessage** signal)
{
  *signal = NULL;

  for (;;)
  {
    DBusMessage* msg;

    while ((msg = dbus_connection_pop_message(s->bus)) != NULL)
    {
      if (dbus_message_is_signal(msg, iface, member))
      {
        const char* from = dbus_message_get_path(msg);
        const char* origin = dbus_message_get_sender(msg);
        if (from && strcmp(from, path) == 0 && origin && sender && strcmp(origin, sender) == 0)
        {
          *signal = msg;
          break;
        }
      }
      dbus_message_unref(msg);
    }

    if (*signal)
      break;

    if (!dbus_connection_read_write(s->bus, -1))
      break;
  }

  if (dbus_connection_get_is_connected(s->bus))
    dbus_bus_remove_match(s->bus, rule, NULL);

  if (!*signal)
    return unixSecretFail(s, IUP_SECRET_FAILED, "the connection to the session bus was lost");
  return IUP_SECRET_OK;
}

static int unixSecretPrompt(IunixSecret* s, const char* prompt, char** result)
{
  const char* window = "";
  DBusMessage* msg;
  DBusMessage* reply;
  DBusMessage* signal;
  DBusMessageIter iter, variant;
  dbus_bool_t dismissed = TRUE;
  char* rule;
  int status;

  if (result)
    *result = NULL;

  if (unixSecretNoPath(prompt))
    return IUP_SECRET_OK;

  rule = unixSecretPrintf("type='signal',sender='" SECRET_NAME "',interface='" SECRET_PROMPT "',member='Completed',path='%s'", prompt);
  if (!rule)
    return unixSecretFail(s, IUP_SECRET_FAILED, "out of memory");
  if (!unixSecretAddMatch(s, rule))
  {
    free(rule);
    return IUP_SECRET_FAILED;
  }

  msg = unixSecretMethod(prompt, SECRET_PROMPT, "Prompt");
  if (msg)
    dbus_message_append_args(msg, DBUS_TYPE_STRING, &window, DBUS_TYPE_INVALID);
  reply = unixSecretSend(s, msg);
  if (!reply)
  {
    dbus_bus_remove_match(s->bus, rule, NULL);
    free(rule);
    return unixSecretFailed(s);
  }
  dbus_message_unref(reply);

  status = unixSecretWait(s, rule, s->owner, SECRET_PROMPT, "Completed", prompt, &signal);
  free(rule);
  if (status != IUP_SECRET_OK)
    return status;

  if (dbus_message_iter_init(signal, &iter) && dbus_message_iter_get_arg_type(&iter) == DBUS_TYPE_BOOLEAN)
  {
    dbus_message_iter_get_basic(&iter, &dismissed);
    if (result && dbus_message_iter_next(&iter) && dbus_message_iter_get_arg_type(&iter) == DBUS_TYPE_VARIANT)
    {
      dbus_message_iter_recurse(&iter, &variant);
      if (dbus_message_iter_get_arg_type(&variant) == DBUS_TYPE_OBJECT_PATH)
      {
        const char* path = NULL;
        dbus_message_iter_get_basic(&variant, &path);
        *result = iupStrDup(path);
      }
    }
  }
  dbus_message_unref(signal);

  if (dismissed)
    return unixSecretFail(s, IUP_SECRET_LOCKED, "the keyring is locked");
  return IUP_SECRET_OK;
}

static int unixSecretUnlock(IunixSecret* s, IunixSecretPaths* objects)
{
  DBusMessage* msg = unixSecretMethod(SECRET_PATH, SECRET_SERVICE, "Unlock");
  DBusMessage* reply;
  DBusMessageIter iter, array;
  char* prompt;
  int i, status;

  if (msg)
  {
    dbus_message_iter_init_append(msg, &iter);
    dbus_message_iter_open_container(&iter, DBUS_TYPE_ARRAY, "o", &array);
    for (i = 0; i < objects->count; i++)
      dbus_message_iter_append_basic(&array, DBUS_TYPE_OBJECT_PATH, &objects->path[i]);
    dbus_message_iter_close_container(&iter, &array);
  }

  reply = unixSecretSend(s, msg);
  if (!reply)
    return unixSecretFailed(s);

  prompt = unixSecretPathArg(reply, 1);
  dbus_message_unref(reply);
  if (!prompt)
    return unixSecretFail(s, IUP_SECRET_FAILED, "unexpected Unlock reply");

  status = unixSecretPrompt(s, prompt, NULL);
  free(prompt);
  return status;
}

static int unixSecretUnlockOne(IunixSecret* s, const char* object)
{
  IunixSecretPaths list = { NULL, 0 };
  int status;
  if (!unixSecretAddPath(&list, object))
    return unixSecretFail(s, IUP_SECRET_FAILED, "out of memory");
  status = unixSecretUnlock(s, &list);
  unixSecretFreePaths(&list);
  return status;
}

static int unixSecretSearch(IunixSecret* s, const char** attrs, IunixSecretPaths* unlocked, IunixSecretPaths* locked)
{
  DBusMessage* msg = unixSecretMethod(SECRET_PATH, SECRET_SERVICE, "SearchItems");
  DBusMessage* reply;
  DBusMessageIter iter;
  int ok;

  if (msg)
  {
    dbus_message_iter_init_append(msg, &iter);
    unixSecretAppendAttributes(&iter, attrs);
  }

  reply = unixSecretSend(s, msg);
  if (!reply)
    return unixSecretFailed(s);

  ok = dbus_message_iter_init(reply, &iter) && unixSecretReadPaths(&iter, unlocked) &&
       dbus_message_iter_next(&iter) && unixSecretReadPaths(&iter, locked);
  dbus_message_unref(reply);

  if (!ok)
  {
    unixSecretFreePaths(unlocked);
    unixSecretFreePaths(locked);
    return unixSecretFail(s, IUP_SECRET_FAILED, "unexpected SearchItems reply");
  }
  return IUP_SECRET_OK;
}

static int unixSecretFind(IunixSecret* s, const char** attrs, int all, IunixSecretPaths* items)
{
  IunixSecretPaths locked = { NULL, 0 };
  int status, i;

  status = unixSecretSearch(s, attrs, items, &locked);
  if (status != IUP_SECRET_OK)
    return status;

  if (items->count == 0 && locked.count == 0)
    return unixSecretFail(s, IUP_SECRET_NOTFOUND, "not found");

  if (locked.count > 0 && (all || items->count == 0))
  {
    status = unixSecretUnlock(s, &locked);
    if (status != IUP_SECRET_OK)
    {
      unixSecretFreePaths(&locked);
      unixSecretFreePaths(items);
      return status;
    }
  }

  for (i = 0; i < locked.count; i++)
  {
    if (!unixSecretAddPath(items, locked.path[i]))
    {
      unixSecretFreePaths(&locked);
      unixSecretFreePaths(items);
      return unixSecretFail(s, IUP_SECRET_FAILED, "out of memory");
    }
  }
  unixSecretFreePaths(&locked);
  return IUP_SECRET_OK;
}

static int unixSecretCollection(IunixSecret* s, char** path)
{
  DBusMessage* msg = unixSecretMethod(SECRET_PATH, SECRET_SERVICE, "ReadAlias");
  DBusMessage* reply;
  const char* alias = "default";

  *path = NULL;
  if (msg)
    dbus_message_append_args(msg, DBUS_TYPE_STRING, &alias, DBUS_TYPE_INVALID);
  reply = unixSecretSend(s, msg);
  if (!reply)
    return unixSecretFailed(s);

  *path = unixSecretPathArg(reply, 0);
  dbus_message_unref(reply);

  if (unixSecretNoPath(*path))
  {
    free(*path);
    *path = NULL;
    return unixSecretFail(s, IUP_SECRET_UNSUPPORTED, "no default collection");
  }
  return IUP_SECRET_OK;
}

static int unixSecretErase(IunixSecret* s, const char* item)
{
  DBusMessage* reply = unixSecretSend(s, unixSecretMethod(item, SECRET_ITEM, "Delete"));
  char* prompt;
  int status;

  if (!reply)
  {
    if (unixSecretError(s, ERR_NO_OBJECT))
      return IUP_SECRET_OK;
    return unixSecretFailed(s);
  }

  prompt = unixSecretPathArg(reply, 0);
  dbus_message_unref(reply);

  status = unixSecretPrompt(s, prompt, NULL);
  free(prompt);
  return status;
}

static int unixSecretSessionGone(IunixSecret* s)
{
  DBusMessage* msg = dbus_message_new_method_call(SECRET_NAME, s->session, DBUS_PROPERTIES, "GetAll");
  DBusMessage* reply;
  const char* iface = SECRET_SESSION;

  if (msg)
    dbus_message_append_args(msg, DBUS_TYPE_STRING, &iface, DBUS_TYPE_INVALID);
  reply = unixSecretSend(s, msg);
  if (reply)
  {
    dbus_message_unref(reply);
    return 0;
  }
  return unixSecretError(s, ERR_NO_OBJECT) || unixSecretError(s, ERR_NO_METHOD) || unixSecretError(s, ERR_NO_SUCH) || unixSecretError(s, ERR_NO_SESSION);
}

static DBusMessage* unixSecretCreateMessage(IunixSecret* s, const char* collection, const char** attrs, const char* label, const unsigned char* data, int size, int replace)
{
  DBusMessage* msg = dbus_message_new_method_call(SECRET_NAME, collection, SECRET_COLLECTION, "CreateItem");
  DBusMessageIter iter, props, entry, variant, secret;
  const char* content_type = unixSecretIsUTF8(data, size) ? "text/plain" : "application/octet-stream";
  const char* session = s->session;
  const char* label_key = SECRET_ITEM ".Label";
  const char* attrs_key = SECRET_ITEM ".Attributes";
  dbus_bool_t replace_flag = replace ? TRUE : FALSE;

  if (!msg)
    return NULL;

  dbus_message_iter_init_append(msg, &iter);
  dbus_message_iter_open_container(&iter, DBUS_TYPE_ARRAY, "{sv}", &props);

  dbus_message_iter_open_container(&props, DBUS_TYPE_DICT_ENTRY, NULL, &entry);
  dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &label_key);
  dbus_message_iter_open_container(&entry, DBUS_TYPE_VARIANT, "s", &variant);
  dbus_message_iter_append_basic(&variant, DBUS_TYPE_STRING, &label);
  dbus_message_iter_close_container(&entry, &variant);
  dbus_message_iter_close_container(&props, &entry);

  dbus_message_iter_open_container(&props, DBUS_TYPE_DICT_ENTRY, NULL, &entry);
  dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &attrs_key);
  dbus_message_iter_open_container(&entry, DBUS_TYPE_VARIANT, "a{ss}", &variant);
  unixSecretAppendAttributes(&variant, attrs);
  dbus_message_iter_close_container(&entry, &variant);
  dbus_message_iter_close_container(&props, &entry);

  dbus_message_iter_close_container(&iter, &props);

  dbus_message_iter_open_container(&iter, DBUS_TYPE_STRUCT, NULL, &secret);
  dbus_message_iter_append_basic(&secret, DBUS_TYPE_OBJECT_PATH, &session);
  unixSecretAppendBytes(&secret, NULL, 0);
  unixSecretAppendBytes(&secret, data, size);
  dbus_message_iter_append_basic(&secret, DBUS_TYPE_STRING, &content_type);
  dbus_message_iter_close_container(&iter, &secret);

  dbus_message_iter_append_basic(&iter, DBUS_TYPE_BOOLEAN, &replace_flag);
  return msg;
}

static int unixSecretCreate(IunixSecret* s, const char** attrs, const char* label, const unsigned char* data, int size, int replace, char** made)
{
  DBusMessage* reply = NULL;
  char* collection;
  char* prompt;
  int status, attempt;

  *made = NULL;

  if (!s->session)
    return unixSecretFail(s, IUP_SECRET_UNSUPPORTED, "no access to the Secret Service");

  status = unixSecretCollection(s, &collection);
  if (status != IUP_SECRET_OK)
    return status;

  for (attempt = 0; attempt < 2; attempt++)
  {
    reply = unixSecretSend(s, unixSecretCreateMessage(s, collection, attrs, label, data, size, replace));
    if (reply)
      break;
    if (attempt == 0 && unixSecretError(s, ERR_IS_LOCKED))
    {
      status = unixSecretUnlockOne(s, collection);
      if (status != IUP_SECRET_OK)
      {
        free(collection);
        return status;
      }
      continue;
    }
    free(collection);
    return unixSecretFailed(s);
  }
  free(collection);

  if (!reply)
    return unixSecretFail(s, IUP_SECRET_LOCKED, "the keyring is locked");

  *made = unixSecretPathArg(reply, 0);
  prompt = unixSecretPathArg(reply, 1);
  dbus_message_unref(reply);
  if (!prompt)
  {
    free(*made);
    *made = NULL;
    return unixSecretFail(s, IUP_SECRET_FAILED, "unexpected CreateItem reply");
  }

  if (unixSecretNoPath(prompt))
  {
    free(prompt);
    return IUP_SECRET_OK;
  }

  free(*made);
  status = unixSecretPrompt(s, prompt, made);
  free(prompt);

  if (status == IUP_SECRET_LOCKED && unixSecretSessionGone(s))
  {
    if (!replace && !unixSecretNoPath(*made))
      unixSecretErase(s, *made);
    free(*made);
    *made = NULL;
    return SECRET_LOST;
  }

  if (status != IUP_SECRET_OK)
  {
    free(*made);
    *made = NULL;
    return status;
  }

  if (unixSecretNoPath(*made))
  {
    free(*made);
    *made = NULL;
    return unixSecretFail(s, IUP_SECRET_FAILED, "unexpected CreateItem prompt result");
  }
  return IUP_SECRET_OK;
}

static int unixSecretRead(IunixSecret* s, const char* item, unsigned char** data, int* size)
{
  DBusMessageIter iter, secret, bytes;
  DBusMessage* reply = NULL;
  const char* session = s->session;
  int attempt, count = 0;
  unsigned char* out;

  for (attempt = 0; attempt < 2; attempt++)
  {
    DBusMessage* msg = unixSecretMethod(item, SECRET_ITEM, "GetSecret");
    if (msg)
      dbus_message_append_args(msg, DBUS_TYPE_OBJECT_PATH, &session, DBUS_TYPE_INVALID);
    reply = unixSecretSend(s, msg);
    if (reply)
      break;

    if (attempt == 0 && unixSecretError(s, ERR_IS_LOCKED))
    {
      int status = unixSecretUnlockOne(s, item);
      if (status != IUP_SECRET_OK)
        return status;
      continue;
    }
    if (unixSecretError(s, ERR_NO_OBJECT))
      return unixSecretFail(s, IUP_SECRET_NOTFOUND, "not found");
    return unixSecretFailed(s);
  }

  if (!reply)
    return unixSecretFail(s, IUP_SECRET_LOCKED, "the keyring is locked");

  if (!dbus_message_iter_init(reply, &iter) || dbus_message_iter_get_arg_type(&iter) != DBUS_TYPE_STRUCT)
  {
    dbus_message_unref(reply);
    return unixSecretFail(s, IUP_SECRET_FAILED, "unexpected GetSecret reply");
  }

  dbus_message_iter_recurse(&iter, &secret);
  if (!dbus_message_iter_next(&secret) || !dbus_message_iter_next(&secret) || dbus_message_iter_get_arg_type(&secret) != DBUS_TYPE_ARRAY)
  {
    dbus_message_unref(reply);
    return unixSecretFail(s, IUP_SECRET_FAILED, "unexpected GetSecret reply");
  }

  dbus_message_iter_recurse(&secret, &bytes);
  while (dbus_message_iter_get_arg_type(&bytes) == DBUS_TYPE_BYTE)
  {
    count++;
    dbus_message_iter_next(&bytes);
  }

  out = (unsigned char*)malloc(count > 0 ? (size_t)count : 1);
  if (!out)
  {
    dbus_message_unref(reply);
    return unixSecretFail(s, IUP_SECRET_FAILED, "out of memory");
  }

  count = 0;
  dbus_message_iter_recurse(&secret, &bytes);
  while (dbus_message_iter_get_arg_type(&bytes) == DBUS_TYPE_BYTE)
  {
    dbus_message_iter_get_basic(&bytes, &out[count++]);
    dbus_message_iter_next(&bytes);
  }
  dbus_message_unref(reply);

  *data = out;
  *size = count;
  return IUP_SECRET_OK;
}

static int unixSecretCreated(IunixSecret* s, const char* item, dbus_uint64_t* created)
{
  DBusMessage* msg = dbus_message_new_method_call(SECRET_NAME, item, DBUS_PROPERTIES, "Get");
  DBusMessage* reply;
  DBusMessageIter iter, variant;
  const char* iface = SECRET_ITEM;
  const char* name = "Created";
  int ok = 0;

  if (msg)
    dbus_message_append_args(msg, DBUS_TYPE_STRING, &iface, DBUS_TYPE_STRING, &name, DBUS_TYPE_INVALID);
  reply = unixSecretSend(s, msg);
  if (!reply)
  {
    if (unixSecretError(s, ERR_NO_OBJECT) || unixSecretError(s, ERR_NO_METHOD) || unixSecretError(s, ERR_NO_SUCH))
      return unixSecretFail(s, IUP_SECRET_NOTFOUND, "not found");
    return unixSecretFailed(s);
  }

  if (dbus_message_iter_init(reply, &iter) && dbus_message_iter_get_arg_type(&iter) == DBUS_TYPE_VARIANT)
  {
    dbus_message_iter_recurse(&iter, &variant);
    if (dbus_message_iter_get_arg_type(&variant) == DBUS_TYPE_UINT64)
    {
      dbus_message_iter_get_basic(&variant, created);
      ok = 1;
    }
  }
  dbus_message_unref(reply);

  if (!ok)
    return unixSecretFail(s, IUP_SECRET_FAILED, "unexpected Created property");
  return IUP_SECRET_OK;
}

static int unixSecretOldest(IunixSecret* s, IunixSecretPaths* items, char** oldest)
{
  dbus_uint64_t best = 0;
  int i, found = -1;

  *oldest = NULL;

  for (i = 0; i < items->count; i++)
  {
    dbus_uint64_t created = 0;
    int status;

    if (items->count == 1)
    {
      found = 0;
      break;
    }

    status = unixSecretCreated(s, items->path[i], &created);
    if (status == IUP_SECRET_NOTFOUND)
      continue;
    if (status != IUP_SECRET_OK)
      return status;

    if (found < 0 || created < best ||
        (created == best && (strlen(items->path[i]) < strlen(items->path[found]) ||
                             (strlen(items->path[i]) == strlen(items->path[found]) && strcmp(items->path[i], items->path[found]) < 0))))
    {
      best = created;
      found = i;
    }
  }

  if (found < 0)
    return unixSecretFail(s, IUP_SECRET_NOTFOUND, "not found");

  *oldest = iupStrDup(items->path[found]);
  if (!*oldest)
    return unixSecretFail(s, IUP_SECRET_FAILED, "out of memory");
  return IUP_SECRET_OK;
}

static void unixSecretSettle(IunixSecret* s, const char* item)
{
  dbus_uint64_t created = 0;
  struct timespec now;
  long long wait_ms;

  if (unixSecretNoPath(item) || unixSecretCreated(s, item, &created) != IUP_SECRET_OK)
    return;

  clock_gettime(CLOCK_REALTIME, &now);
  wait_ms = ((long long)created + 1 - (long long)now.tv_sec) * 1000 - now.tv_nsec / 1000000 + 50;
  if (wait_ms > 0 && wait_ms <= 2000)
  {
    struct timespec ts;
    ts.tv_sec = (time_t)(wait_ms / 1000);
    ts.tv_nsec = (long)(wait_ms % 1000) * 1000000;
    while (nanosleep(&ts, &ts) == -1 && errno == EINTR)
      ;
  }
}

static int unixSecretSandboxed(void)
{
  FILE* file;
  char line[1024];
  int found = 0;

  if (access("/.flatpak-info", F_OK) == 0)
    return 1;

  file = fopen("/proc/self/cgroup", "r");
  if (!file)
    return 0;

  while (!found && fgets(line, sizeof(line), file))
  {
    char* first = strchr(line, ':');
    char* second = first ? strchr(first + 1, ':') : NULL;
    if (!second || !strstr(second + 1, "/snap."))
      continue;
    *second = 0;
    if (first[1] == 0 || strcmp(first + 1, "freezer") == 0 || strcmp(first + 1, "name=systemd") == 0)
      found = 1;
  }

  fclose(file);
  return found;
}

static int unixSecretRandom(unsigned char* data, size_t size)
{
  return getentropy(data, size) == 0;
}

static int unixSecretReadSeed(IunixSecret* s, int fd, unsigned char* seed, int* seed_size)
{
  struct timespec start, now;
  int total = 0;

  clock_gettime(CLOCK_MONOTONIC, &start);

  while (total < PORTAL_MAX)
  {
    struct pollfd pfd;
    long long elapsed;
    ssize_t n;
    int ready;

    clock_gettime(CLOCK_MONOTONIC, &now);
    elapsed = (long long)(now.tv_sec - start.tv_sec) * 1000 + (now.tv_nsec - start.tv_nsec) / 1000000;
    if (elapsed >= PORTAL_TIMEOUT)
      return unixSecretFail(s, IUP_SECRET_FAILED, "the portal did not send the secret in time");

    pfd.fd = fd;
    pfd.events = POLLIN;
    pfd.revents = 0;
    ready = poll(&pfd, 1, (int)(PORTAL_TIMEOUT - elapsed));
    if (ready < 0 && errno == EINTR)
      continue;
    if (ready < 0)
      return unixSecretFail(s, IUP_SECRET_FAILED, "could not read the portal secret");
    if (ready == 0)
      continue;

    n = read(fd, seed + total, (size_t)(PORTAL_MAX - total));
    if (n < 0 && errno == EINTR)
      continue;
    if (n < 0)
      return unixSecretFail(s, IUP_SECRET_FAILED, "could not read the portal secret");
    if (n == 0)
      break;
    total += (int)n;
  }

  if (total < 16)
  {
    char text[64];
    snprintf(text, sizeof(text), "the portal sent %d bytes", total);
    return unixSecretFail(s, IUP_SECRET_FAILED, text);
  }

  *seed_size = total;
  return IUP_SECRET_OK;
}

static int unixSecretPortal(IunixSecret* s, unsigned char* seed, int* seed_size)
{
  const char* rule = "type='signal',sender='" PORTAL_NAME "',interface='" PORTAL_REQUEST "',member='Response'";
  unsigned char token_bytes[8];
  char token[32];
  const char* token_key = "handle_token";
  const char* token_value = token;
  char* portal;
  char* request;
  DBusMessage* msg;
  DBusMessage* reply;
  DBusMessage* signal;
  dbus_uint32_t code = 2;
  int fds[2], status;

  if (!unixSecretRandom(token_bytes, sizeof(token_bytes)))
    return unixSecretFail(s, IUP_SECRET_FAILED, "no random source");
  snprintf(token, sizeof(token), "iupsecret%02x%02x%02x%02x%02x%02x%02x%02x", token_bytes[0], token_bytes[1], token_bytes[2], token_bytes[3], token_bytes[4], token_bytes[5], token_bytes[6], token_bytes[7]);

  portal = unixSecretOwner(s, PORTAL_NAME);
  if (!portal)
    return unixSecretFailed(s) == IUP_SECRET_FAILED ? IUP_SECRET_FAILED : IUP_SECRET_UNSUPPORTED;

  if (!unixSecretAddMatch(s, rule))
  {
    free(portal);
    return IUP_SECRET_FAILED;
  }

  if (pipe2(fds, O_CLOEXEC) != 0)
  {
    dbus_bus_remove_match(s->bus, rule, NULL);
    free(portal);
    return unixSecretFail(s, IUP_SECRET_FAILED, "pipe failed");
  }

  msg = dbus_message_new_method_call(PORTAL_NAME, PORTAL_PATH, PORTAL_SECRET, "RetrieveSecret");
  if (msg)
  {
    DBusMessageIter iter, options, entry, variant;
    dbus_message_iter_init_append(msg, &iter);
    dbus_message_iter_append_basic(&iter, DBUS_TYPE_UNIX_FD, &fds[1]);
    dbus_message_iter_open_container(&iter, DBUS_TYPE_ARRAY, "{sv}", &options);
    dbus_message_iter_open_container(&options, DBUS_TYPE_DICT_ENTRY, NULL, &entry);
    dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &token_key);
    dbus_message_iter_open_container(&entry, DBUS_TYPE_VARIANT, "s", &variant);
    dbus_message_iter_append_basic(&variant, DBUS_TYPE_STRING, &token_value);
    dbus_message_iter_close_container(&entry, &variant);
    dbus_message_iter_close_container(&options, &entry);
    dbus_message_iter_close_container(&iter, &options);
  }

  reply = unixSecretSend(s, msg);
  close(fds[1]);

  if (!reply)
  {
    close(fds[0]);
    dbus_bus_remove_match(s->bus, rule, NULL);
    free(portal);
    if (strncmp(s->error_name, "org.freedesktop.DBus.Error.", 27) == 0)
      return IUP_SECRET_UNSUPPORTED;
    return IUP_SECRET_FAILED;
  }

  request = unixSecretPathArg(reply, 0);
  dbus_message_unref(reply);
  if (!request)
  {
    close(fds[0]);
    dbus_bus_remove_match(s->bus, rule, NULL);
    free(portal);
    return unixSecretFail(s, IUP_SECRET_FAILED, "unexpected RetrieveSecret reply");
  }

  status = unixSecretWait(s, rule, portal, PORTAL_REQUEST, "Response", request, &signal);
  free(request);
  free(portal);
  if (status != IUP_SECRET_OK)
  {
    close(fds[0]);
    return status;
  }
  if (!unixSecretArg(signal, 0, DBUS_TYPE_UINT32, &code))
    code = 2;
  dbus_message_unref(signal);

  if (code == 1)
  {
    close(fds[0]);
    return unixSecretFail(s, IUP_SECRET_LOCKED, "the portal request was cancelled");
  }
  if (code != 0)
  {
    close(fds[0]);
    return unixSecretFail(s, IUP_SECRET_FAILED, "the portal could not retrieve the secret");
  }

  status = unixSecretReadSeed(s, fds[0], seed, seed_size);
  close(fds[0]);
  return status;
}

static int unixSecretOpenSession(IunixSecret* s)
{
  DBusMessage* msg = unixSecretMethod(SECRET_PATH, SECRET_SERVICE, "OpenSession");
  DBusMessage* reply;
  const char* algorithm = "plain";
  const char* empty = "";

  free(s->session);
  s->session = NULL;

  if (msg)
  {
    DBusMessageIter iter, variant;
    dbus_message_iter_init_append(msg, &iter);
    dbus_message_iter_append_basic(&iter, DBUS_TYPE_STRING, &algorithm);
    dbus_message_iter_open_container(&iter, DBUS_TYPE_VARIANT, "s", &variant);
    dbus_message_iter_append_basic(&variant, DBUS_TYPE_STRING, &empty);
    dbus_message_iter_close_container(&iter, &variant);
  }

  reply = unixSecretSend(s, msg);
  if (!reply)
    return unixSecretFailed(s);

  s->session = unixSecretPathArg(reply, 1);
  dbus_message_unref(reply);
  if (!s->session)
    return unixSecretFail(s, IUP_SECRET_FAILED, "unexpected OpenSession reply");
  return IUP_SECRET_OK;
}

static int unixSecretConnect(IunixSecret* s)
{
  DBusError error;
  DBusMessage* reply;
  int status;

  s->sandboxed = unixSecretSandboxed();

  dbus_error_init(&error);
  s->bus = dbus_bus_get_private(DBUS_BUS_SESSION, &error);
  if (dbus_error_is_set(&error) || !s->bus)
  {
    unixSecretFail(s, IUP_SECRET_UNSUPPORTED, error.message ? error.message : "no session bus");
    dbus_error_free(&error);
    s->bus = NULL;
    return IUP_SECRET_UNSUPPORTED;
  }
  dbus_connection_set_exit_on_disconnect(s->bus, FALSE);

  reply = unixSecretSend(s, unixSecretMethod(SECRET_PATH, DBUS_PEER, "Ping"));
  if (reply)
  {
    dbus_message_unref(reply);
    s->owner = unixSecretOwner(s, SECRET_NAME);
    status = s->owner ? unixSecretOpenSession(s) : unixSecretFailed(s);
  }
  else
    status = unixSecretFailed(s);

  if (status != IUP_SECRET_OK)
  {
    if (unixSecretError(s, ERR_DENIED))
      s->sandboxed = 1;
    if (status == IUP_SECRET_UNSUPPORTED && s->sandboxed)
      return IUP_SECRET_OK;
  }
  return status;
}

static void unixSecretDisconnect(IunixSecret* s)
{
  if (s->bus)
  {
    if (s->session)
    {
      DBusMessage* reply = unixSecretSend(s, dbus_message_new_method_call(SECRET_NAME, s->session, SECRET_SESSION, "Close"));
      if (reply)
        dbus_message_unref(reply);
    }

    dbus_connection_close(s->bus);
    dbus_connection_unref(s->bus);
    s->bus = NULL;
  }

  free(s->session);
  free(s->owner);
  s->session = NULL;
  s->owner = NULL;
}

static int unixSecretStore(IunixSecret* s, IsecretRequest* req)
{
  const char* attrs[] = { "service", req->service, "username", req->account, NULL };
  char* label = unixSecretPrintf("Password for '%s' on '%s'", req->account, req->service);
  char* made = NULL;
  int status;

  if (!label)
    return unixSecretFail(s, IUP_SECRET_FAILED, "out of memory");

  status = unixSecretCreate(s, attrs, label, req->data, req->size, 1, &made);
  free(made);
  free(label);
  return status;
}

static int unixSecretRetrieve(IunixSecret* s, IsecretRequest* req)
{
  const char* attrs[] = { "service", req->service, "username", req->account, NULL };
  IunixSecretPaths items = { NULL, 0 };
  int status;

  if (!s->session)
    return unixSecretFail(s, IUP_SECRET_UNSUPPORTED, "no access to the Secret Service");

  status = unixSecretFind(s, attrs, 0, &items);
  if (status != IUP_SECRET_OK)
    return status;

  status = unixSecretRead(s, items.path[0], &req->data, &req->size);
  unixSecretFreePaths(&items);
  return status;
}

static int unixSecretRemove(IunixSecret* s, IsecretRequest* req)
{
  const char* attrs[] = { "service", req->service, "username", req->account, NULL };
  IunixSecretPaths items = { NULL, 0 };
  int status, i;

  if (!s->session)
    return unixSecretFail(s, IUP_SECRET_UNSUPPORTED, "no access to the Secret Service");

  status = unixSecretFind(s, attrs, 1, &items);
  if (status != IUP_SECRET_OK)
    return status;

  for (i = 0; i < items.count && status == IUP_SECRET_OK; i++)
    status = unixSecretErase(s, items.path[i]);
  unixSecretFreePaths(&items);
  return status;
}

static int unixSecretMasterItem(IunixSecret* s, IsecretRequest* req)
{
  const char* attrs[] = { "master-secret", req->service, NULL };
  IunixSecretPaths items = { NULL, 0 };
  char* mine = NULL;
  char* oldest = NULL;
  unsigned char* value = NULL;
  int size = 0, status;

  if (!s->session)
    return unixSecretFail(s, IUP_SECRET_UNSUPPORTED, "no access to the Secret Service");

  status = unixSecretFind(s, attrs, 1, &items);
  if (status == IUP_SECRET_NOTFOUND)
  {
    unsigned char fresh[IUP_SECRET_MASTERSIZE];
    char* label;

    if (!unixSecretRandom(fresh, sizeof(fresh)))
      return unixSecretFail(s, IUP_SECRET_FAILED, "no random source");

    label = unixSecretPrintf("Master secret of '%s'", req->service);
    if (!label)
    {
      iupSecretWipe(fresh, sizeof(fresh));
      return unixSecretFail(s, IUP_SECRET_FAILED, "out of memory");
    }

    status = unixSecretCreate(s, attrs, label, fresh, (int)sizeof(fresh), 0, &mine);
    iupSecretWipe(fresh, sizeof(fresh));
    free(label);
    if (status != IUP_SECRET_OK)
      return status;

    unixSecretSettle(s, mine);
    status = unixSecretFind(s, attrs, 1, &items);
  }
  if (status != IUP_SECRET_OK)
  {
    free(mine);
    return status;
  }

  status = unixSecretOldest(s, &items, &oldest);
  unixSecretFreePaths(&items);
  if (status == IUP_SECRET_OK)
    status = unixSecretRead(s, oldest, &value, &size);

  if (status == IUP_SECRET_OK && size != IUP_SECRET_MASTERSIZE)
  {
    char text[300];
    iupSecretWipe(value, (size_t)size);
    free(value);
    value = NULL;
    snprintf(text, sizeof(text), "the stored master secret of \"%.200s\" has %d bytes", req->service, size);
    status = unixSecretFail(s, IUP_SECRET_FAILED, text);
  }

  if (status == IUP_SECRET_OK && !unixSecretNoPath(mine) && strcmp(mine, oldest) != 0)
    unixSecretErase(s, mine);

  free(mine);
  free(oldest);

  if (status == IUP_SECRET_OK)
  {
    req->data = value;
    req->size = size;
  }
  return status;
}

static int unixSecretMaster(IunixSecret* s, IsecretRequest* req)
{
  unsigned char* seed;
  int seed_size = 0, status;

  if (!s->sandboxed)
    return unixSecretMasterItem(s, req);

  seed = (unsigned char*)malloc(PORTAL_MAX);
  req->data = (unsigned char*)malloc(IUP_SECRET_MASTERSIZE);
  if (!seed || !req->data)
  {
    free(seed);
    return unixSecretFail(s, IUP_SECRET_FAILED, "out of memory");
  }

  status = unixSecretPortal(s, seed, &seed_size);
  if (status == IUP_SECRET_OK)
  {
    if (iupSecretHKDF(seed, (size_t)seed_size, req->service, req->data, IUP_SECRET_MASTERSIZE))
      req->size = IUP_SECRET_MASTERSIZE;
    else
      status = unixSecretFail(s, IUP_SECRET_FAILED, "out of memory");
  }

  iupSecretWipe(seed, PORTAL_MAX);
  free(seed);
  return status;
}

static int unixSecretRun(IunixSecret* s, IsecretRequest* req)
{
  switch (req->type)
  {
  case IUP_SECRET_STORE:
    return unixSecretStore(s, req);
  case IUP_SECRET_RETRIEVE:
    return unixSecretRetrieve(s, req);
  case IUP_SECRET_REMOVE:
    return unixSecretRemove(s, req);
  default:
    return unixSecretMaster(s, req);
  }
}

static void* unixSecretThread(void* arg)
{
  IsecretRequest* req = (IsecretRequest*)arg;
  IunixSecret s;
  int status, retry;

  memset(&s, 0, sizeof(s));

  status = unixSecretConnect(&s);
  for (retry = 0; status == IUP_SECRET_OK && retry <= SECRET_RETRIES; retry++)
  {
    status = unixSecretRun(&s, req);
    if (status != SECRET_LOST || retry == SECRET_RETRIES)
      break;

    if (req->type != IUP_SECRET_STORE && req->data)
    {
      iupSecretWipe(req->data, (size_t)req->size);
      free(req->data);
      req->data = NULL;
      req->size = 0;
    }
    status = unixSecretOpenSession(&s);
  }

  if (status == SECRET_LOST)
    status = unixSecretFail(&s, IUP_SECRET_FAILED, "the Secret Service session was lost");

  unixSecretDisconnect(&s);

  if (status != IUP_SECRET_OK && req->type != IUP_SECRET_STORE && req->data)
  {
    iupSecretWipe(req->data, (size_t)req->size);
    free(req->data);
    req->data = NULL;
    req->size = 0;
  }

  iupSecretDone(req, status, status == IUP_SECRET_OK ? NULL : s.message);
  return NULL;
}

static int unixSecretLoad(void)
{
#ifdef IUPDBUS_USE_DLOPEN
  return iupDBusOpen() && iupdbus_connection_pop_message && iupdbus_bus_get_private && iupdbus_message_get_sender;
#else
  return 1;
#endif
}

IUP_SDK_API int iupdrvSecretIsAvailable(void)
{
  DBusError error;
  DBusConnection* bus;
  int available, sandboxed;

  if (!unixSecretLoad())
    return 0;

  dbus_error_init(&error);
  bus = dbus_bus_get(DBUS_BUS_SESSION, &error);
  if (dbus_error_is_set(&error) || !bus)
  {
    dbus_error_free(&error);
    return 0;
  }

  sandboxed = unixSecretSandboxed();
  available = dbus_bus_name_has_owner(bus, sandboxed ? PORTAL_NAME : SECRET_NAME, NULL);
  if (!available && !sandboxed)
  {
    DBusMessage* reply;
    DBusMessage* msg = dbus_message_new_method_call(DBUS_NAME, DBUS_PATH, DBUS_NAME, "ListActivatableNames");
    dbus_error_init(&error);
    reply = msg ? dbus_connection_send_with_reply_and_block(bus, msg, -1, &error) : NULL;
    if (msg)
      dbus_message_unref(msg);
    if (dbus_error_is_set(&error))
      dbus_error_free(&error);
    if (reply)
    {
      DBusMessageIter iter, array;
      if (dbus_message_iter_init(reply, &iter) && dbus_message_iter_get_arg_type(&iter) == DBUS_TYPE_ARRAY)
      {
        dbus_message_iter_recurse(&iter, &array);
        while (!available && dbus_message_iter_get_arg_type(&array) == DBUS_TYPE_STRING)
        {
          const char* name = NULL;
          dbus_message_iter_get_basic(&array, &name);
          if (name && strcmp(name, SECRET_NAME) == 0)
            available = 1;
          dbus_message_iter_next(&array);
        }
      }
      dbus_message_unref(reply);
    }
  }

  dbus_connection_unref(bus);
  return available;
}

IUP_SDK_API void iupdrvSecretStart(IsecretRequest* req)
{
  pthread_attr_t attr;
  pthread_t thread;
  int started;

  if (!unixSecretLoad())
  {
    iupSecretDone(req, IUP_SECRET_UNSUPPORTED, "libdbus-1 is not available");
    return;
  }

  pthread_attr_init(&attr);
  pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
  started = pthread_create(&thread, &attr, unixSecretThread, req) == 0;
  pthread_attr_destroy(&attr);

  if (!started)
    iupSecretDone(req, IUP_SECRET_FAILED, "could not start a thread");
}
