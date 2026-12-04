/** \file
 * \brief Clipboard for the GTK4 Driver.
 *
 * See Copyright Notice in "iup.h"
 */


#include <stdio.h>
#include <stdlib.h>
#include <memory.h>
#include <string.h>

#include "iup.h"
#include "iupcbs.h"

#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_image.h"
#include "iup_drv.h"

#include "iupgtk4_drv.h"


static const char* gtk4ClipboardGetFormatMimeType(Ihandle* ih)
{
  char* format = iupAttribGetStr(ih, "FORMAT");
  if (!format)
    return NULL;
  return format;
}

typedef struct {
  const char* mime_type;
  void* data;
  int size;
} gtk4ClipInfo;

static void gtk4ClipboardDataClearFunc(gpointer user_data)
{
  gtk4ClipInfo* clip_info = (gtk4ClipInfo*)user_data;
  free(clip_info->data);
  free(clip_info);
}

static GdkClipboard* gtk4ClipboardGet(Ihandle* ih)
{
  GdkDisplay* display = gdk_display_get_default();
  if (iupStrEqualNoCase(iupAttribGetStr(ih, "SELECTION"), "PRIMARY"))
    return gdk_display_get_primary_clipboard(display);
  return gdk_display_get_clipboard(display);
}

static int gtk4ClipboardSetFormatDataAttrib(Ihandle* ih, const char* value)
{
  gtk4ClipInfo* clip_info;
  int size;
  const char* mime_type;
  void* data;
  GdkClipboard* clipboard = gtk4ClipboardGet(ih);

  if (!value)
  {
    gdk_clipboard_set_content(clipboard, NULL);
    return 0;
  }

  mime_type = gtk4ClipboardGetFormatMimeType(ih);
  if (mime_type==NULL)
    return 0;

  size = iupAttribGetInt(ih, "FORMATDATASIZE");
  if (size <= 0)
    return 0;

  data = malloc(size);
  if (!data)
    return 0;
  memcpy(data, value, size);

  clip_info = malloc(sizeof(gtk4ClipInfo));
  if (!clip_info)
  {
    free(data);
    return 0;
  }
  clip_info->data = data;
  clip_info->size = size;
  clip_info->mime_type = mime_type;

  GBytes* bytes = g_bytes_new_with_free_func(data, size, gtk4ClipboardDataClearFunc, clip_info);
  GdkContentProvider* provider = gdk_content_provider_new_for_bytes(mime_type, bytes);
  g_bytes_unref(bytes);

  gdk_clipboard_set_content(clipboard, provider);

  g_object_unref(provider);

  return 0;
}

typedef struct {
  GInputStream* stream;
  GError* error;
  GMainLoop* loop;
  const char* mime_type;
} gtk4ClipboardReadData;

static void gtk4ClipboardReadCallback(GObject* source, GAsyncResult* result, gpointer user_data)
{
  gtk4ClipboardReadData* read_data = (gtk4ClipboardReadData*)user_data;

  read_data->stream = gdk_clipboard_read_finish(GDK_CLIPBOARD(source), result, &read_data->mime_type, &read_data->error);

  g_main_loop_quit(read_data->loop);
}

static void gtk4ClipboardWriteFinished(GObject* source, GAsyncResult* result, gpointer user_data)
{
  gboolean* done = (gboolean*)user_data;
  GError* error = NULL;
  gdk_content_provider_write_mime_type_finish(GDK_CONTENT_PROVIDER(source), result, &error);
  if (error)
    g_error_free(error);
  *done = TRUE;
}

static char* gtk4ClipboardGetFormatDataAttrib(Ihandle* ih)
{
  const char* mime_type;
  GdkClipboard* clipboard = gtk4ClipboardGet(ih);
  void* data;
  gsize size = 0;

  mime_type = gtk4ClipboardGetFormatMimeType(ih);
  if (mime_type==NULL)
    return NULL;

  if (gdk_clipboard_is_local(clipboard))
  {
    /* a local provider's async write needs the main loop a nested read would block */
    GdkContentProvider* content = gdk_clipboard_get_content(clipboard);
    if (content)
    {
      GOutputStream* mem_stream = g_memory_output_stream_new_resizable();
      gboolean write_done = FALSE;

      gdk_content_provider_write_mime_type_async(content, mime_type, mem_stream, G_PRIORITY_DEFAULT, NULL, gtk4ClipboardWriteFinished, &write_done);

      while (!write_done)
        g_main_context_iteration(NULL, TRUE);

      g_output_stream_close(mem_stream, NULL, NULL);

      size = g_memory_output_stream_get_data_size(G_MEMORY_OUTPUT_STREAM(mem_stream));
      gpointer mem_data = g_memory_output_stream_steal_data(G_MEMORY_OUTPUT_STREAM(mem_stream));
      g_object_unref(mem_stream);

      if (size <= 0 || !mem_data)
        return NULL;

      if (size > (gsize)INT_MAX)
      {
        g_free(mem_data);
        return NULL;
      }

      data = iupStrGetMemory((int)size + 1);
      memcpy(data, mem_data, size);
      g_free(mem_data);

      iupAttribSetInt(ih, "FORMATDATASIZE", (int)size);
      return data;
    }
  }

  {
    const char* mime_types[2];
    gtk4ClipboardReadData read_data;
    GInputStream* stream;
    GError* error = NULL;

    mime_types[0] = mime_type;
    mime_types[1] = NULL;

    read_data.stream = NULL;
    read_data.error = NULL;
    read_data.loop = g_main_loop_new(NULL, FALSE);
    read_data.mime_type = NULL;

    gdk_clipboard_read_async(clipboard, mime_types, G_PRIORITY_DEFAULT, NULL, gtk4ClipboardReadCallback, &read_data);

    g_main_loop_run(read_data.loop);
    g_main_loop_unref(read_data.loop);

    stream = read_data.stream;
    error = read_data.error;

    if (!stream || error)
    {
      if (error)
        g_error_free(error);
      return NULL;
    }

    {
      GOutputStream* mem_stream = g_memory_output_stream_new_resizable();
      g_output_stream_splice(mem_stream, stream, G_OUTPUT_STREAM_SPLICE_CLOSE_SOURCE | G_OUTPUT_STREAM_SPLICE_CLOSE_TARGET, NULL, &error);

      if (error)
      {
        g_error_free(error);
        g_object_unref(stream);
        g_object_unref(mem_stream);
        return NULL;
      }

      size = g_memory_output_stream_get_data_size(G_MEMORY_OUTPUT_STREAM(mem_stream));
      gpointer mem_data = g_memory_output_stream_steal_data(G_MEMORY_OUTPUT_STREAM(mem_stream));

      g_object_unref(stream);
      g_object_unref(mem_stream);

      if (size <= 0 || !mem_data)
        return NULL;

      if (size > (gsize)INT_MAX)
      {
        g_free(mem_data);
        return NULL;
      }

      data = iupStrGetMemory((int)size + 1);
      memcpy(data, mem_data, size);
      g_free(mem_data);

      iupAttribSetInt(ih, "FORMATDATASIZE", (int)size);
      return data;
    }
  }
}

static char* gtk4ClipboardGetFormatDataStringAttrib(Ihandle* ih)
{
  char* data = gtk4ClipboardGetFormatDataAttrib(ih);
  int size = iupAttribGetInt(ih, "FORMATDATASIZE");
  if (data)
    data[size] = 0;  /* add terminator */
  return iupStrReturnStr(iupgtk4StrConvertFromSystem(data));
}

static int gtk4ClipboardSetFormatDataStringAttrib(Ihandle* ih, const char* value)
{
  if (value)
  {
    int len = (int)strlen(value);
    char* wstr = iupgtk4StrConvertToSystemLen(value, &len);
    iupAttribSetInt(ih, "FORMATDATASIZE", len + 1);  /* include terminator */
    return gtk4ClipboardSetFormatDataAttrib(ih, wstr);
  }
  else
    return gtk4ClipboardSetFormatDataAttrib(ih, NULL);
}

static int gtk4ClipboardSetTextAttrib(Ihandle* ih, const char* value)
{
  GdkClipboard* clipboard = gtk4ClipboardGet(ih);

  if (!value)
  {
    gdk_clipboard_set_content(clipboard, NULL);
    return 0;
  }

  gdk_clipboard_set_text(clipboard, iupgtk4StrConvertToSystem(value));

  return 0;
}

typedef struct {
  char* text;
  GMainLoop* loop;
} gtk4ClipboardTextData;

static void text_ready_cb(GObject* source, GAsyncResult* result, gpointer user_data)
{
  gtk4ClipboardTextData* data = (gtk4ClipboardTextData*)user_data;
  GError* error = NULL;
  data->text = gdk_clipboard_read_text_finish(GDK_CLIPBOARD(source), result, &error);
  if (error)
    g_error_free(error);
  g_main_loop_quit(data->loop);
}

static char* gtk4ClipboardGetTextAttrib(Ihandle* ih)
{
  GdkClipboard* clipboard = gtk4ClipboardGet(ih);
  gtk4ClipboardTextData data;

  data.text = NULL;
  data.loop = g_main_loop_new(NULL, FALSE);

  gdk_clipboard_read_text_async(clipboard, NULL, text_ready_cb, &data);
  g_main_loop_run(data.loop);
  g_main_loop_unref(data.loop);

  if (data.text)
  {
    char* result = iupStrReturnStr(iupgtk4StrConvertFromSystem(data.text));
    g_free(data.text);
    return result;
  }
  return NULL;
}

static int gtk4ClipboardSetImageAttrib(Ihandle* ih, const char* value)
{
  GdkTexture* texture;
  GdkClipboard* clipboard = gtk4ClipboardGet(ih);

  if (!value)
  {
    gdk_clipboard_set_content(clipboard, NULL);
    return 0;
  }

  texture = (GdkTexture*)iupImageGetImage(value, ih, 0, NULL);
  if (texture)
    gdk_clipboard_set_texture(clipboard, texture);

  return 0;
}

static int gtk4ClipboardSetNativeImageAttrib(Ihandle* ih, const char* value)
{
  GdkClipboard* clipboard = gtk4ClipboardGet(ih);

  if (!value)
  {
    gdk_clipboard_set_content(clipboard, NULL);
    return 0;
  }

  gdk_clipboard_set_texture(clipboard, (GdkTexture*)value);

  return 0;
}

typedef struct {
  GdkTexture* texture;
  GMainLoop* loop;
} gtk4ClipboardTextureData;

static void texture_ready_cb(GObject* source, GAsyncResult* result, gpointer user_data)
{
  gtk4ClipboardTextureData* data = (gtk4ClipboardTextureData*)user_data;
  GError* error = NULL;
  data->texture = gdk_clipboard_read_texture_finish(GDK_CLIPBOARD(source), result, &error);
  if (error)
    g_error_free(error);
  g_main_loop_quit(data->loop);
}

static char* gtk4ClipboardGetNativeImageAttrib(Ihandle* ih)
{
  GdkClipboard* clipboard = gtk4ClipboardGet(ih);
  gtk4ClipboardTextureData data;

  data.texture = NULL;
  data.loop = g_main_loop_new(NULL, FALSE);

  gdk_clipboard_read_texture_async(clipboard, NULL, texture_ready_cb, &data);
  g_main_loop_run(data.loop);
  g_main_loop_unref(data.loop);

  return (char*)data.texture;
}

static char* gtk4ClipboardGetTextAvailableAttrib(Ihandle* ih)
{
  GdkClipboard* clipboard = gtk4ClipboardGet(ih);
  GdkContentFormats* formats = gdk_clipboard_get_formats(clipboard);

  return iupStrReturnBoolean(gdk_content_formats_contain_gtype(formats, G_TYPE_STRING));
}

static char* gtk4ClipboardGetImageAvailableAttrib(Ihandle* ih)
{
  GdkClipboard* clipboard = gtk4ClipboardGet(ih);
  GdkContentFormats* formats = gdk_clipboard_get_formats(clipboard);

  return iupStrReturnBoolean(gdk_content_formats_contain_gtype(formats, GDK_TYPE_TEXTURE));
}

static char* gtk4ClipboardGetFormatAvailableAttrib(Ihandle* ih)
{
  GdkClipboard* clipboard = gtk4ClipboardGet(ih);
  const char* mime_type = gtk4ClipboardGetFormatMimeType(ih);
  GdkContentFormats* formats;

  if (mime_type==NULL)
    return NULL;

  formats = gdk_clipboard_get_formats(clipboard);
  return iupStrReturnBoolean(gdk_content_formats_contain_mime_type(formats, mime_type));
}

static int gtk4ClipboardSetFilesAttrib(Ihandle* ih, const char* value)
{
  GSList* files = NULL;
  GValue gvalue = G_VALUE_INIT;
  GdkClipboard* clipboard = gtk4ClipboardGet(ih);

  if (!value)
  {
    gdk_clipboard_set_content(clipboard, NULL);
    return 0;
  }

  while (*value)
  {
    const char* next = strchr(value, '\n');
    int len = next? (int)(next - value): (int)strlen(value);
    if (len > 0)
    {
      char* path = g_strndup(value, len);
      char* filename = iupgtk4StrConvertToFilename(path);
      if (g_path_is_absolute(filename))
        files = g_slist_prepend(files, g_file_new_for_path(filename));
      g_free(path);
    }
    if (!next)
      break;
    value = next + 1;
  }

  if (!files)
    return 0;

  files = g_slist_reverse(files);
  g_value_init(&gvalue, GDK_TYPE_FILE_LIST);
  g_value_set_boxed(&gvalue, files);
  gdk_clipboard_set_value(clipboard, &gvalue);
  g_value_unset(&gvalue);
  g_slist_free_full(files, g_object_unref);
  return 0;
}

typedef struct {
  GSList* files;
  gboolean done;
} gtk4ClipboardFilesData;

static void files_ready_cb(GObject* source, GAsyncResult* result, gpointer user_data)
{
  gtk4ClipboardFilesData* data = (gtk4ClipboardFilesData*)user_data;
  const GValue* gvalue = gdk_clipboard_read_value_finish(GDK_CLIPBOARD(source), result, NULL);
  if (gvalue)
    data->files = g_slist_copy_deep((GSList*)g_value_get_boxed(gvalue), (GCopyFunc)g_object_ref, NULL);
  data->done = TRUE;
}

static char* gtk4ClipboardGetFilesAttrib(Ihandle* ih)
{
  GdkClipboard* clipboard = gtk4ClipboardGet(ih);
  gtk4ClipboardFilesData data;
  GString* str;
  GSList* l;
  char* ret = NULL;

  data.files = NULL;
  data.done = FALSE;

  gdk_clipboard_read_value_async(clipboard, GDK_TYPE_FILE_LIST, G_PRIORITY_DEFAULT, NULL, files_ready_cb, &data);
  while (!data.done)
    g_main_context_iteration(NULL, TRUE);

  if (!data.files)
    return NULL;

  str = g_string_new(NULL);
  for (l = data.files; l; l = l->next)
  {
    char* filename = g_file_get_path(G_FILE(l->data));
    if (filename)
    {
      if (str->len > 0)
        g_string_append_c(str, '\n');
      g_string_append(str, iupgtk4StrConvertFromFilename(filename));
      g_free(filename);
    }
  }

  if (str->len > 0)
    ret = iupStrReturnStr(str->str);

  g_string_free(str, TRUE);
  g_slist_free_full(data.files, g_object_unref);
  return ret;
}

static char* gtk4ClipboardGetFilesAvailableAttrib(Ihandle* ih)
{
  GdkClipboard* clipboard = gtk4ClipboardGet(ih);
  GdkContentFormats* formats = gdk_clipboard_get_formats(clipboard);

  return iupStrReturnBoolean(gdk_content_formats_contain_gtype(formats, GDK_TYPE_FILE_LIST));
}

static int gtk4ClipboardSetAddFormatAttrib(Ihandle* ih, const char* value)
{
  (void)ih;
  (void)value;
  return 0;
}

static gulong gtk4_clipboard_changed_id = 0;

static void gtk4ClipboardChanged(GdkClipboard* clipboard, gpointer user_data)
{
  IFidle cb = (IFidle)IupGetFunction("CLIPBOARDCHANGED_CB");
  if (cb && cb() == IUP_CLOSE)
    IupExitLoop();

  (void)clipboard;
  (void)user_data;
}

IUP_SDK_API void iupdrvSetClipboardChangedFunction(Icallback func)
{
  GdkDisplay* display = gdk_display_get_default();
  GdkClipboard* clipboard;
  if (!display)
    return;

  clipboard = gdk_display_get_clipboard(display);
  if (func && !gtk4_clipboard_changed_id)
    gtk4_clipboard_changed_id = g_signal_connect(clipboard, "changed", G_CALLBACK(gtk4ClipboardChanged), NULL);
  else if (!func && gtk4_clipboard_changed_id)
  {
    g_signal_handler_disconnect(clipboard, gtk4_clipboard_changed_id);
    gtk4_clipboard_changed_id = 0;
  }
}

IUP_API Ihandle* IupClipboard(void)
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

  iupClassRegisterAttribute(ic, "TEXT", gtk4ClipboardGetTextAttrib, gtk4ClipboardSetTextAttrib, NULL, NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TEXTAVAILABLE", gtk4ClipboardGetTextAvailableAttrib, NULL, NULL, NULL, IUPAF_READONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "NATIVEIMAGE", gtk4ClipboardGetNativeImageAttrib, gtk4ClipboardSetNativeImageAttrib, NULL, NULL, IUPAF_NO_STRING|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "IMAGE", NULL, gtk4ClipboardSetImageAttrib, NULL, NULL, IUPAF_IHANDLENAME|IUPAF_WRITEONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "IMAGEAVAILABLE", gtk4ClipboardGetImageAvailableAttrib, NULL, NULL, NULL, IUPAF_READONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "FILES", gtk4ClipboardGetFilesAttrib, gtk4ClipboardSetFilesAttrib, NULL, NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FILESAVAILABLE", gtk4ClipboardGetFilesAvailableAttrib, NULL, NULL, NULL, IUPAF_READONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "ADDFORMAT", NULL, gtk4ClipboardSetAddFormatAttrib, NULL, NULL, IUPAF_WRITEONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FORMAT", NULL, NULL, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FORMATAVAILABLE", gtk4ClipboardGetFormatAvailableAttrib, NULL, NULL, NULL, IUPAF_READONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FORMATDATA", gtk4ClipboardGetFormatDataAttrib, gtk4ClipboardSetFormatDataAttrib, NULL, NULL, IUPAF_NO_STRING | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FORMATDATASTRING", gtk4ClipboardGetFormatDataStringAttrib, gtk4ClipboardSetFormatDataStringAttrib, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FORMATDATASIZE", NULL, NULL, NULL, NULL, IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "SELECTION", NULL, NULL, "CLIPBOARD", NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  return ic;
}
