/** \file
 * \brief Clipboard for the GTK Driver.
 *
 * See Copyright Notice in "iup.h"
 */


#include <stdio.h>
#include <stdlib.h>
#include <memory.h>
#include <string.h>

#include <gtk/gtk.h>

#include "iup.h"
#include "iupcbs.h"

#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_image.h"
#include "iup_drv.h"

#include "iupgtk_drv.h"

static int gtkClipboardIsPrimary(Ihandle* ih)
{
  return iupStrEqualNoCase(iupAttribGetStr(ih, "SELECTION"), "PRIMARY");
}

static GtkClipboard* gtkClipboardGet(Ihandle* ih)
{
  GdkAtom selection = gtkClipboardIsPrimary(ih)? GDK_SELECTION_PRIMARY: GDK_SELECTION_CLIPBOARD;
  return gtk_clipboard_get_for_display(gdk_display_get_default(), selection);
}

static GdkAtom gtkClipboardGetFormatTarget(Ihandle* ih)
{
  char* format = iupAttribGetStr(ih, "FORMAT");
  if (!format)
    return NULL;
  return gdk_atom_intern(format, FALSE);
}

typedef struct {
  GdkAtom target;
  void* data;
  int size;
} gtkClipInfo;

static void gtkClipboardDataGetFunc(GtkClipboard* clipboard, GtkSelectionData* selection_data, guint info, gtkClipInfo* clip_info)
{
  gtk_selection_data_set(selection_data, clip_info->target, 8, (guchar*)(clip_info->data), clip_info->size);
  (void)info;
  (void)clipboard;
}

static void gtkClipboardDataClearFunc(GtkClipboard* clipboard, gtkClipInfo* clip_info)
{
  free(clip_info->data);
  free(clip_info);
  (void)clipboard;
}

static void gtkClipboardSetData(Ihandle* ih, GtkClipboard* clipboard, GdkAtom target, const void* value, int size)
{
  gtkClipInfo* clip_info;
  GtkTargetList* list;
  GtkTargetEntry* targets;
  gint n_targets;
  void* data;

  data = malloc(size);
  if (!data)
    return;
  memcpy(data, value, size);

  list = gtk_target_list_new (NULL, 0);
  gtk_target_list_add (list, target, 0, 0);
  targets = gtk_target_table_new_from_list (list, &n_targets);

  clip_info = malloc(sizeof(gtkClipInfo));
  if (!clip_info)
  {
    free(data);
    gtk_target_table_free(targets, n_targets);
    gtk_target_list_unref(list);
    return;
  }
  clip_info->data = data;
  clip_info->size = size;
  clip_info->target = target;

  gtk_clipboard_set_with_data (clipboard,
             targets, n_targets,
             (GtkClipboardGetFunc)gtkClipboardDataGetFunc, (GtkClipboardClearFunc)gtkClipboardDataClearFunc,
             clip_info);
  if (!gtkClipboardIsPrimary(ih))
    gtk_clipboard_store(clipboard);

  gtk_target_table_free (targets, n_targets);
  gtk_target_list_unref (list);
}

static int gtkClipboardSetFormatDataAttrib(Ihandle* ih, const char* value)
{
  int size;
  GdkAtom target;
  GtkClipboard* clipboard = gtkClipboardGet(ih);
  if (!value)
  {
    gtk_clipboard_clear(clipboard);
    return 0;
  }

  target = gtkClipboardGetFormatTarget(ih);
  if (target==NULL)
    return 0;

  size = iupAttribGetInt(ih, "FORMATDATASIZE");
  if (size <= 0)
    return 0;

  gtkClipboardSetData(ih, clipboard, target, value, size);
  return 0;
}

static int gtkClipboardSetFilesAttrib(Ihandle* ih, const char* value)
{
  GString* uri_list;
  GtkClipboard* clipboard = gtkClipboardGet(ih);
  if (!value)
  {
    gtk_clipboard_clear(clipboard);
    return 0;
  }

  uri_list = g_string_new(NULL);
  while (*value)
  {
    const char* next = strchr(value, '\n');
    int len = next? (int)(next - value): (int)strlen(value);
    if (len > 0)
    {
      char* path = g_strndup(value, len);
      gchar* uri = g_filename_to_uri(iupgtkStrConvertToFilename(path), NULL, NULL);
      if (uri)
      {
        g_string_append(uri_list, uri);
        g_string_append(uri_list, "\r\n");
        g_free(uri);
      }
      g_free(path);
    }
    if (!next)
      break;
    value = next + 1;
  }

  if (uri_list->len > 0)
    gtkClipboardSetData(ih, clipboard, gdk_atom_intern_static_string("text/uri-list"), uri_list->str, (int)uri_list->len);

  g_string_free(uri_list, TRUE);
  return 0;
}

static char* gtkClipboardGetFilesAttrib(Ihandle* ih)
{
  GString* files;
  char* ret = NULL;
  int i;
  GtkClipboard* clipboard = gtkClipboardGet(ih);
  gchar** uris = gtk_clipboard_wait_for_uris(clipboard);
  if (!uris)
    return NULL;

  files = g_string_new(NULL);
  for (i = 0; uris[i]; i++)
  {
    gchar* filename = g_filename_from_uri(uris[i], NULL, NULL);
    if (filename)
    {
      if (files->len > 0)
        g_string_append_c(files, '\n');
      g_string_append(files, iupgtkStrConvertFromFilename(filename));
      g_free(filename);
    }
  }

  if (files->len > 0)
    ret = iupStrReturnStr(files->str);

  g_string_free(files, TRUE);
  g_strfreev(uris);
  return ret;
}

static char* gtkClipboardGetFilesAvailableAttrib(Ihandle* ih)
{
  GtkClipboard* clipboard = gtkClipboardGet(ih);
  return iupStrReturnBoolean(gtk_clipboard_wait_is_uris_available(clipboard));
}

static char* gtkClipboardGetFormatDataAttrib(Ihandle* ih)
{
  int size, format;
  void* data, *clip_data;
  GtkSelectionData* selection_data;
  GtkClipboard* clipboard = gtkClipboardGet(ih);
  GdkAtom target = gtkClipboardGetFormatTarget(ih);
  if (target==NULL)
    return NULL;

  selection_data = gtk_clipboard_wait_for_contents(clipboard, target);
  if (!selection_data)
    return NULL;

  clip_data = (void*)gtk_selection_data_get_data(selection_data);
  size = gtk_selection_data_get_length(selection_data);
  format = gtk_selection_data_get_format(selection_data);

  if (size <= 0 || format != 8 || !clip_data)
  {
    gtk_selection_data_free(selection_data);
    return NULL;
  }

  data = iupStrGetMemory(size+1); /* reserve room for terminator */
  memcpy(data, clip_data, size);

  gtk_selection_data_free(selection_data);

  iupAttribSetInt(ih, "FORMATDATASIZE", size);
  return data;
}

static char* gtkClipboardGetFormatDataStringAttrib(Ihandle* ih)
{
  char* data = gtkClipboardGetFormatDataAttrib(ih);
  if (!data)
    return NULL;

  int size = iupAttribGetInt(ih, "FORMATDATASIZE");
  data[size] = 0;  /* add terminator */
  return iupStrReturnStr(iupgtkStrConvertFromSystem(data));
}

static int gtkClipboardSetFormatDataStringAttrib(Ihandle* ih, const char* value)
{
  if (value)
  {
    int len = (int)strlen(value);
    char* wstr = iupgtkStrConvertToSystemLen(value, &len);
    iupAttribSetInt(ih, "FORMATDATASIZE", len + 1);  /* include terminator */
    return gtkClipboardSetFormatDataAttrib(ih, wstr);
  }
  else
    return gtkClipboardSetFormatDataAttrib(ih, NULL);
}

static int gtkClipboardSetTextAttrib(Ihandle* ih, const char* value)
{
  GtkClipboard* clipboard = gtkClipboardGet(ih);
  if (!value)
  {
    gtk_clipboard_clear(clipboard);
    return 0;
  }
  gtk_clipboard_set_text(clipboard, iupgtkStrConvertToSystem(value), -1);
  return 0;
}

static char* gtkClipboardGetTextAttrib(Ihandle* ih)
{
  GtkClipboard* clipboard = gtkClipboardGet(ih);
  gchar* text = gtk_clipboard_wait_for_text(clipboard);
  char* value = iupStrReturnStr(iupgtkStrConvertFromSystem(text));
  g_free(text);
  return value;
}

static int gtkClipboardSetImageAttrib(Ihandle* ih, const char* value)
{
  GdkPixbuf* pixbuf;
  GtkClipboard* clipboard = gtkClipboardGet(ih);
  if (!value)
  {
    gtk_clipboard_clear(clipboard);
    return 0;
  }

  pixbuf = (GdkPixbuf*)iupImageGetImage(value, ih, 0, NULL);
  if (pixbuf)
    gtk_clipboard_set_image (clipboard, pixbuf);
  return 0;
}

static int gtkClipboardSetNativeImageAttrib(Ihandle* ih, const char* value)
{
  GtkClipboard* clipboard = gtkClipboardGet(ih);

  if (!value)
  {
    gtk_clipboard_clear(clipboard);
    return 0;
  }

  gtk_clipboard_set_image (clipboard, (GdkPixbuf*)value);
  return 0;
}

static char* gtkClipboardGetNativeImageAttrib(Ihandle* ih)
{
  GtkClipboard* clipboard = gtkClipboardGet(ih);
  return (char*)gtk_clipboard_wait_for_image (clipboard);
}

static char* gtkClipboardGetTextAvailableAttrib(Ihandle* ih)
{
  GtkClipboard* clipboard = gtkClipboardGet(ih);
  return iupStrReturnBoolean (gtk_clipboard_wait_is_text_available(clipboard));
}

static char* gtkClipboardGetImageAvailableAttrib(Ihandle* ih)
{
  GtkClipboard* clipboard = gtkClipboardGet(ih);
  return iupStrReturnBoolean (gtk_clipboard_wait_is_image_available(clipboard));
}

static char* gtkClipboardGetFormatAvailableAttrib(Ihandle* ih)
{
  GtkClipboard* clipboard = gtkClipboardGet(ih);
  GdkAtom target = gtkClipboardGetFormatTarget(ih);
  if (target==NULL)
    return NULL;

  return iupStrReturnBoolean (gtk_clipboard_wait_is_target_available(clipboard, target));
}

static int gtkClipboardSetAddFormatAttrib(Ihandle* ih, const char* value)
{
  if (value)
    gdk_atom_intern(value, FALSE);  /* not exactly register but done for completion */

  (void)ih;
  return 0;
}

static gulong gtk_clipboard_owner_change_id = 0;

static void gtkClipboardOwnerChange(GtkClipboard* clipboard, GdkEvent* evt, gpointer user_data)
{
  IFidle cb = (IFidle)IupGetFunction("CLIPBOARDCHANGED_CB");
  if (cb && cb() == IUP_CLOSE)
    IupExitLoop();

  (void)clipboard;
  (void)evt;
  (void)user_data;
}

IUP_SDK_API void iupdrvSetClipboardChangedFunction(Icallback func)
{
  GdkDisplay* display = gdk_display_get_default();
  GtkClipboard* clipboard;
  if (!display)
    return;

  clipboard = gtk_clipboard_get_for_display(display, GDK_SELECTION_CLIPBOARD);
  if (func && !gtk_clipboard_owner_change_id)
    gtk_clipboard_owner_change_id = g_signal_connect(clipboard, "owner-change", G_CALLBACK(gtkClipboardOwnerChange), NULL);
  else if (!func && gtk_clipboard_owner_change_id)
  {
    g_signal_handler_disconnect(clipboard, gtk_clipboard_owner_change_id);
    gtk_clipboard_owner_change_id = 0;
  }
}

/******************************************************************************/

IUP_API Ihandle* IupClipboard(void)
{
  return IupCreate("clipboard");
}

Iclass* iupClipboardNewClass(void)
{
  Iclass* ic = iupClassNew(NULL);

  ic->name = "clipboard";
  ic->format = NULL;  /* no parameters */
  ic->nativetype = IUP_TYPEOTHER;
  ic->childtype = IUP_CHILDNONE;
  ic->is_interactive = 0;

  ic->New = iupClipboardNewClass;

  /* Attribute functions */
  iupClassRegisterAttribute(ic, "TEXT", gtkClipboardGetTextAttrib, gtkClipboardSetTextAttrib, NULL, NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TEXTAVAILABLE", gtkClipboardGetTextAvailableAttrib, NULL, NULL, NULL, IUPAF_READONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "NATIVEIMAGE", gtkClipboardGetNativeImageAttrib, gtkClipboardSetNativeImageAttrib, NULL, NULL, IUPAF_NO_STRING|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "IMAGE", NULL, gtkClipboardSetImageAttrib, NULL, NULL, IUPAF_IHANDLENAME|IUPAF_WRITEONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "IMAGEAVAILABLE", gtkClipboardGetImageAvailableAttrib, NULL, NULL, NULL, IUPAF_READONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "FILES", gtkClipboardGetFilesAttrib, gtkClipboardSetFilesAttrib, NULL, NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FILESAVAILABLE", gtkClipboardGetFilesAvailableAttrib, NULL, NULL, NULL, IUPAF_READONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "ADDFORMAT", NULL, gtkClipboardSetAddFormatAttrib, NULL, NULL, IUPAF_WRITEONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FORMAT", NULL, NULL, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FORMATAVAILABLE", gtkClipboardGetFormatAvailableAttrib, NULL, NULL, NULL, IUPAF_READONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FORMATDATA", gtkClipboardGetFormatDataAttrib, gtkClipboardSetFormatDataAttrib, NULL, NULL, IUPAF_NO_STRING | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FORMATDATASTRING", gtkClipboardGetFormatDataStringAttrib, gtkClipboardSetFormatDataStringAttrib, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FORMATDATASIZE", NULL, NULL, NULL, NULL, IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "SELECTION", NULL, NULL, "CLIPBOARD", NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  return ic;
}
