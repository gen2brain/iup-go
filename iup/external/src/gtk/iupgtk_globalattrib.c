/** \file
 * \brief GTK Driver iupdrvSetGlobal
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdio.h>
#include <stdlib.h>

#include <gtk/gtk.h>

#if defined(GDK_WINDOWING_X11) && !defined(_WIN32) && !defined(__APPLE__)
#include <gdk/gdkx.h>
#define IUPGTK_HOTKEY_X11
#endif

#include "iup.h"
#include "iupcbs.h"

#include "iup_object.h"
#include "iup_str.h"
#include "iup_drv.h"
#include "iup_key.h"
#include "iup_singleinstance.h"
#include "iup_dlglist.h"

#include "iupgtk_drv.h"

#ifdef IUPGTK_HOTKEY_X11
#include "iupunix_hotkey.h"
#endif

#if GTK_CHECK_VERSION(3, 0, 0) && !defined(_WIN32) && !defined(__APPLE__)
#include <glib-unix.h>
#include "iupunix_portal.h"
#endif


static void iGdkEventFunc(GdkEvent* evt, gpointer data)
{
  switch(evt->type)
  {
  case GDK_BUTTON_PRESS:
  case GDK_2BUTTON_PRESS:
  case GDK_3BUTTON_PRESS:
  case GDK_BUTTON_RELEASE:
    {
      IFiiiis cb = (IFiiiis)IupGetFunction("GLOBALBUTTON_CB");
      if (cb)
      {
        GdkEventButton* evt_button = (GdkEventButton*)evt;
        gint win_x = 0, win_y = 0;
        int doubleclick = 0, press = 1;
        int b = IUP_BUTTON1+((evt_button->button == 8 || evt_button->button == 9) ? (int)evt_button->button - 5 : (int)evt_button->button - 1);
        char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
        int x = (int)evt_button->x;
        int y = (int)evt_button->y;

        if (evt_button->button > 3 && evt_button->button != 8 && evt_button->button != 9)
          break;

        if (evt_button->type == GDK_BUTTON_RELEASE)
          press = 0;

        if (evt_button->type == GDK_2BUTTON_PRESS)
          doubleclick = 1;

        iupgtkButtonKeySetStatus(evt_button->state, evt_button->button, status, doubleclick);

        gdk_window_get_origin(evt_button->window, &win_x, &win_y);  /* GDK window relative to screen */
        x += win_x;
        y += win_y;

        if (doubleclick)
        {
          /* Must compensate the fact that in GTK there is an extra button press event
             when occurs a double click, we compensate that completing the event
             with a button release before the double click. */
          status[5] = ' '; /* clear double click */
          cb(b, 0, x, y, status);  /* release */
          status[5] = 'D'; /* restore double click */
        }

        cb(b, press, x, y, status);
      }
      break;
    }
  case GDK_MOTION_NOTIFY:
    {
      IFiis cb = (IFiis)IupGetFunction("GLOBALMOTION_CB");
      if (cb)
      {
        GdkEventMotion* evt_motion = (GdkEventMotion*)evt;
        gint win_x = 0, win_y = 0;
        int x = (int)evt_motion->x;
        int y = (int)evt_motion->y;
        char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;

        iupgtkButtonKeySetStatus(evt_motion->state, 0, status, 0);

        if (evt_motion->is_hint)
          iupgtkWindowGetPointer(evt_motion->window, &x, &y, NULL);

        gdk_window_get_origin(evt_motion->window, &win_x, &win_y);  /* GDK window relative to screen */
        x += win_x;
        y += win_y;

        cb(x, y, status);
      }
      break;
    }
  case GDK_KEY_PRESS:
  case GDK_KEY_RELEASE:
    {
      IFii cb = (IFii)IupGetFunction("GLOBALKEYPRESS_CB");
      if (cb)
      {
        int pressed = (evt->type==GDK_KEY_PRESS)? 1: 0;
        int code = iupgtkKeyDecode((GdkEventKey*)evt);
        if (code != 0)
          cb(code, pressed);
      }
      break;
    }
  default:
    break;
  }

  (void)data;
  gtk_main_do_event(evt);
}

#if GTK_CHECK_VERSION(3, 0, 0)
static void gtkSetAccentColor(const char* value)
{
  static GtkCssProvider* provider = NULL;
  unsigned char r, g, b;
  char* css = NULL;

  if (iupStrToRGB(value, &r, &g, &b))
    css = g_strdup_printf(
      "progressbar progress { background-image: none; background-color: rgb(%d,%d,%d); border-color: rgb(%d,%d,%d); }\n"
      "switch:checked { background-image: none; background-color: rgb(%d,%d,%d); border-color: rgb(%d,%d,%d); }\n"
      "switch:checked slider { border-color: rgb(%d,%d,%d); }\n",
      r, g, b, r, g, b, r, g, b, r, g, b, r, g, b);

  if (!provider)
  {
    if (!css)
      return;
    provider = gtk_css_provider_new();
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(provider), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
  }

  gtk_css_provider_load_from_data(provider, css ? css : "", -1, NULL);
  g_free(css);
}
#else
static void gtkUpdateAccentTree(Ihandle* ih)
{
  for (; ih; ih = ih->brother)
  {
    if (ih->handle && IupClassMatch(ih, "progressbar"))
      iupgtkProgressBarUpdateColors(ih);
    if (ih->firstchild)
      gtkUpdateAccentTree(ih->firstchild);
  }
}

static void gtkSetAccentColor(const char* value)
{
  Ihandle* dialog;
  (void)value;
  for (dialog = iupDlgListFirst(); dialog; dialog = iupDlgListNext())
  {
    gtkUpdateAccentTree(dialog->firstchild);
    IupRedraw(dialog, 1);
  }
}
#endif

IUP_SDK_API int iupdrvSetGlobal(const char* name, const char* value)
{
  if (iupStrEqual(name, "ACCENTCOLOR"))
  {
    gtkSetAccentColor(value);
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
    if (iupStrBoolean(value))
      gdk_event_handler_set(iGdkEventFunc, NULL, NULL);
    else
      gdk_event_handler_set((GdkEventFunc)gtk_main_do_event, NULL, NULL);
    return 1;
  }
  if (iupStrEqual(name, "UTF8MODE"))
  {
    iupgtkStrSetUTF8Mode(iupStrBoolean(value));
    return 1;
  }
  if (iupStrEqual(name, "UTF8AUTOCONVERT"))
  {
    iupgtkStrSetUTF8Mode(!iupStrBoolean(value));
    return 0;
  }
  if (iupStrEqual(name, "SHOWMENUIMAGES"))
  {
#if !GTK_CHECK_VERSION(3, 10, 0)  /* GtkImageMenuItem and gtk-menu-images unused since 3.10 */
    /* make sure the type is realized */
    g_type_class_unref (g_type_class_ref (GTK_TYPE_IMAGE_MENU_ITEM));

    if (iupStrBoolean(value))
      g_object_set (gtk_settings_get_default (), "gtk-menu-images", TRUE, NULL);
    else
      g_object_set (gtk_settings_get_default (), "gtk-menu-images", FALSE, NULL);
#else
    (void)value;
#endif
  }
  return 1;
}

IUP_SDK_API char* iupdrvGetGlobal(const char* name)
{
  if (iupStrEqual(name, "GLOBALMENU"))
    return iupStrReturnBoolean(iupgtkMenuShellShowsMenubar());
  if (iupStrEqual(name, "VIRTUALSCREEN"))
  {
    int x = 0;
    int y = 0;
    int w, h;

#if GTK_CHECK_VERSION(3, 22, 0)
    GdkDisplay* display = gdk_display_get_default();
    GdkMonitor* monitor = gdk_display_get_primary_monitor(display);
    if (!monitor)
       monitor = gdk_display_get_monitor(display, 0);
    GdkRectangle rect;
    gdk_monitor_get_geometry(monitor, &rect);
    x = rect.x;
    y = rect.y;
    w = rect.width;
    h = rect.height;
#elif GTK_CHECK_VERSION(3, 0, 0)
    GdkScreen* screen = gdk_screen_get_default();
    w = gdk_screen_get_width(screen);
    h = gdk_screen_get_height(screen);
    GdkRectangle rect;
#if GTK_CHECK_VERSION(2, 20, 0)
    gint monitor_num = gdk_screen_get_primary_monitor(screen);
#else
    gint monitor_num = gdk_screen_get_monitor_at_point(screen, 0, 0);
#endif
    gdk_screen_get_monitor_geometry(screen, monitor_num, &rect);
    x = rect.x;
    y = rect.y;
#else
    GdkScreen* screen = gdk_screen_get_default();
    w = gdk_screen_get_width(screen);
    h = gdk_screen_get_height(screen);
    GdkWindow* root = gdk_screen_get_root_window(gdk_screen_get_default());
    gdk_window_get_root_origin(root, &x, &y);
#endif

    return iupStrReturnStrf("%d %d %d %d", x, y, w, h);
  }
  if (iupStrEqual(name, "MONITORSINFO"))
  {
    int i;
#if GTK_CHECK_VERSION(3, 22, 0)
    GdkDisplay* display = gdk_display_get_default();
    int monitors_count = gdk_display_get_n_monitors(display);
#else
    GdkScreen* screen = gdk_screen_get_default();
    int monitors_count = gdk_screen_get_n_monitors(screen);
#endif
    char* str = iupStrGetMemory(monitors_count * 50);
    char* pstr = str;
    GdkRectangle rect;

    for (i = 0; i < monitors_count; i++)
    {
#if GTK_CHECK_VERSION(3, 22, 0)
      GdkMonitor* monitor = gdk_display_get_monitor(display, i);
      gdk_monitor_get_geometry(monitor, &rect);
#else
      gdk_screen_get_monitor_geometry(screen, i, &rect);
#endif
      pstr += snprintf(pstr, (str + monitors_count * 50) - pstr, "%d %d %d %d\n", rect.x, rect.y, rect.width, rect.height);
    }

    return str;
  }
  if (iupStrEqual(name, "MONITORSCOUNT"))
  {
#if GTK_CHECK_VERSION(3, 22, 0)
    GdkDisplay* display = gdk_display_get_default();
    int monitors_count = gdk_display_get_n_monitors(display);
#else
    GdkScreen* screen = gdk_screen_get_default();
    int monitors_count = gdk_screen_get_n_monitors(screen);
#endif
    return iupStrReturnInt(monitors_count);
  }
  if (iupStrEqual(name, "TRUECOLORCANVAS"))
  {
#if GTK_CHECK_VERSION(3, 22, 0)
    GdkVisual* visual = gdk_screen_get_system_visual(gdk_screen_get_default());
    return iupStrReturnBoolean(gdk_visual_get_depth(visual) > 8);
#else
    return iupStrReturnBoolean(gdk_visual_get_best_depth() > 8);
#endif
  }
  if (iupStrEqual(name, "UTF8MODE"))
  {
    return iupStrReturnBoolean(iupgtkStrGetUTF8Mode());
  }
  if (iupStrEqual(name, "UTF8AUTOCONVERT"))
  {
    return iupStrReturnBoolean(!iupgtkStrGetUTF8Mode());
  }
#ifndef WIN32
#endif
#if !GTK_CHECK_VERSION(3, 10, 0)
  if (iupStrEqual(name, "SHOWMENUIMAGES"))
  {
    gboolean menu_images;
    g_object_get (gtk_settings_get_default (), "gtk-menu-images", &menu_images, NULL);
    return iupStrReturnBoolean(menu_images);
  }
#endif
  if (iupStrEqual(name, "OVERLAYSCROLLBAR"))
  {
#if GTK_CHECK_VERSION(3, 16, 0)
    gboolean overlay_scrolling;
    g_object_get(gtk_settings_get_default(), "gtk-overlay-scrolling", &overlay_scrolling, NULL);
    return iupStrReturnBoolean(overlay_scrolling);
#else
    return "NO";  /* GTK < 3.16 doesn't have overlay scrollbars */
#endif
  }
  if (iupStrEqual(name, "SANDBOX"))
  {
    if (getenv("FLATPAK_ID"))
      return "FLATPAK";
    if (getenv("SNAP"))
      return "SNAP";
    if (getenv("APPIMAGE"))
      return "APPIMAGE";
    return NULL;
  }
  return NULL;
}

#ifdef IUPGTK_HOTKEY_X11
static int gtk_hotkey_filter = 0;

static GdkFilterReturn gtkHotKeyFilter(GdkXEvent* xevent, GdkEvent* event, gpointer data)
{
  XEvent* xev = (XEvent*)xevent;
  (void)event;
  (void)data;
  if (xev->type == KeyPress && iupUnixHotKeyPress(xev->xkey.keycode, xev->xkey.state))
    return GDK_FILTER_REMOVE;
  return GDK_FILTER_CONTINUE;
}

static Display* gtkHotKeyDisplay(void)
{
  GdkDisplay* display = gdk_display_get_default();
#if GTK_CHECK_VERSION(3, 0, 0)
  if (!display || !GDK_IS_X11_DISPLAY(display))
    return NULL;
#else
  if (!display)
    return NULL;
#endif
  return GDK_DISPLAY_XDISPLAY(display);
}
#endif

#ifdef IUPGTK_HOTKEY_X11
static int gtkHotKeyRegister(int key)
{
  Display* xdisplay = gtkHotKeyDisplay();
  if (!xdisplay || !iupUnixHotKeyGrab(xdisplay, gdk_x11_get_default_root_xwindow(), key))
    return 0;
  if (!gtk_hotkey_filter)
  {
    gdk_window_add_filter(gdk_get_default_root_window(), gtkHotKeyFilter, NULL);
    gtk_hotkey_filter = 1;
  }
  return 1;
}
#endif

static void gtkHotKeyUnregisterAll(void)
{
#ifdef IUPGTK_HOTKEY_X11
  Display* xdisplay = gtkHotKeyDisplay();
  if (xdisplay)
    iupUnixHotKeyUngrabAll(xdisplay, gdk_x11_get_default_root_xwindow());
  if (gtk_hotkey_filter)
  {
    gdk_window_remove_filter(gdk_get_default_root_window(), gtkHotKeyFilter, NULL);
    gtk_hotkey_filter = 0;
  }
#endif
}

#if GTK_CHECK_VERSION(3, 0, 0) && !defined(_WIN32) && !defined(__APPLE__)
static guint gtk_hotkey_portal_source = 0;

static gboolean gtkHotKeyPortalWatch(gint fd, GIOCondition condition, gpointer data)
{
  (void)fd;
  (void)condition;
  (void)data;

  if (!iupUnixPortalHotKeysDispatch())
  {
    gtk_hotkey_portal_source = 0;
    return G_SOURCE_REMOVE;
  }
  return G_SOURCE_CONTINUE;
}
#endif

IUP_SDK_API void iupdrvHotKeySet(const int* keys, const char** descs, int count, int* granted)
{
  int i;

  gtkHotKeyUnregisterAll();
  for (i = 0; i < count; i++)
    granted[i] = 0;

#ifdef IUPGTK_HOTKEY_X11
  if (gtkHotKeyDisplay())
  {
    for (i = 0; i < count; i++)
      granted[i] = gtkHotKeyRegister(keys[i]);
    return;
  }
#endif

#if GTK_CHECK_VERSION(3, 0, 0) && !defined(_WIN32) && !defined(__APPLE__)
  {
    int fd = iupUnixPortalHotKeysSet(keys, descs, count);
    if (fd >= 0 && !gtk_hotkey_portal_source)
      gtk_hotkey_portal_source = g_unix_fd_add(fd, G_IO_IN | G_IO_HUP | G_IO_ERR, gtkHotKeyPortalWatch, NULL);
  }
#else
  (void)descs;
#endif
}
