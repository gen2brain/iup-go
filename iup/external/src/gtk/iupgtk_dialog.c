/** \file
 * \brief IupDialog class
 *
 * See Copyright Notice in "iup.h"
 */

#include <gtk/gtk.h>

#ifdef GDK_WINDOWING_X11
#include <gdk/gdkx.h>
#endif

#ifdef GDK_WINDOWING_WAYLAND
#include <gdk/gdkwayland.h>
#endif

#include <stdlib.h>
#include <string.h>
#include <memory.h>
#include <stdarg.h>
#include <limits.h>
#include <stdint.h>
#include <time.h>

#include "iup.h"
#include "iupcbs.h"

#include "iup_class.h"
#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_drv.h"
#include "iup_globalattrib.h"
#include "iup_drvinfo.h"
#include "iup_str.h"
#define _IUPDLG_PRIVATE
#include "iup_dialog.h"
#include "iup_image.h"

#include "iupgtk_drv.h"


static void gtkDialogSetMinMax(Ihandle* ih, int min_w, int min_h, int max_w, int max_h, const char* resize_inc);

/****************************************************************
                     Utilities
****************************************************************/

static gboolean gtkDialogChildDestroyEvent(GtkWidget* widget, Ihandle* ih)
{
  (void)widget;

  if (iupObjectCheck(ih))
    IupDestroy(ih);

  return FALSE;
}

IUP_SDK_API void iupdrvDialogSetParent(Ihandle* ih, InativeHandle* parent)
{
  GtkWindow* old_transient = gtk_window_get_transient_for((GtkWindow*)ih->handle);
  if (old_transient)
    g_signal_handlers_disconnect_by_func(old_transient, gtkDialogChildDestroyEvent, ih);

  gtk_window_set_transient_for((GtkWindow*)ih->handle, (GtkWindow*)parent);
  g_signal_connect(G_OBJECT(parent), "destroy", G_CALLBACK(gtkDialogChildDestroyEvent), ih);
}

IUP_SDK_API int iupdrvDialogIsVisible(Ihandle* ih)
{
  return iupdrvIsVisible(ih);
}

IUP_SDK_API void iupdrvDialogGetSize(Ihandle* ih, InativeHandle* handle, int* w, int* h)
{
  int width, height;
  int border = 0, caption = 0, menu;
  int decorheight;

  if (!handle)
    handle = ih->handle;

  gtk_window_get_size((GtkWindow*)handle, &width, &height);

  if (ih)
    iupdrvDialogGetDecoration(ih, &border, &caption, &menu);

  decorheight = 2*border + caption;

#if GTK_CHECK_VERSION(3, 0, 0)
  {
    GtkStyleContext* context = gtk_widget_get_style_context(GTK_WIDGET(handle));
    if (gtk_style_context_has_class(context, "csd"))
      decorheight = caption;
  }
#endif

  if (w) *w = width + 2*border;
  if (h) *h = height + decorheight;
}

IUP_SDK_API void iupdrvDialogSetVisible(Ihandle* ih, int visible)
{
  if (visible)
  {
    GtkWidget* focus_widget = gtk_window_get_focus((GtkWindow*)ih->handle);

    gtk_widget_show(ih->handle);

    /* GTK focuses its own first widget on the first show, a selectable label selects all its text */
    if (!focus_widget)
    {
      focus_widget = gtk_window_get_focus((GtkWindow*)ih->handle);
      if (focus_widget && GTK_IS_LABEL(focus_widget) && gtk_label_get_selectable(GTK_LABEL(focus_widget)))
        gtk_label_select_region(GTK_LABEL(focus_widget), 0, 0);
    }
#ifdef GDK_WINDOWING_QUARTZ
    /* quartz recreates the NSWindow when the decorations change, which drops the keep-above level */
    if (iupAttribGetBoolean(ih, "TOPMOST"))
      gtk_window_set_keep_above((GtkWindow*)ih->handle, TRUE);
#endif
  }
  else
    gtk_widget_hide(ih->handle);
}

IUP_SDK_API void iupdrvDialogGetPosition(Ihandle* ih, InativeHandle* handle, int* x, int* y)
{
  if (!handle)
    handle = ih->handle;

  if (iupgtkIsVisible(handle))
  {
    gint gx, gy;
    gtk_window_get_position((GtkWindow*)handle, &gx, &gy);
    if (x) *x = gx;
    if (y) *y = gy;
    iupdrvAddScreenOffset(x, y, -1);
  }
  else if (ih)
  {
    if (x) *x = iupAttribGetInt(ih, "_IUPGTK_OLD_X");
    if (y) *y = iupAttribGetInt(ih, "_IUPGTK_OLD_Y");
  }
}

IUP_SDK_API void iupdrvDialogSetPosition(Ihandle* ih, int x, int y)
{
#ifdef GDK_WINDOWING_QUARTZ
  /* the quartz backend places the client area at the gtk_window_move position */
  int border, caption, menu;
  iupdrvDialogGetDecoration(ih, &border, &caption, &menu);
  x += border;
  y += border + caption;
#endif
  gtk_window_move((GtkWindow*)ih->handle, x, y);
}

static int gtkDialogGetMenuSize(Ihandle* ih)
{
  if (!ih->data->menu)
    return 0;

  if (ih->data->menu->handle && iupgtkMenuShellShowsMenubar())
  {
    GtkRequisition req;
#if GTK_CHECK_VERSION(3, 0, 0)
    gtk_widget_get_preferred_size((GtkWidget*)ih->data->menu->handle, &req, NULL);
#else
    gtk_widget_size_request((GtkWidget*)ih->data->menu->handle, &req);
#endif
    if (req.height == 0)
      return 0;
  }

  return iupdrvMenuGetMenuBarSize(ih->data->menu);
}

#define iupABS(_x) ((_x)<0? -(_x): (_x))

static int gtkDialogIsStateFixedSize(Ihandle* ih)
{
  GdkWindow* window = iupgtkGetWindow(ih->handle);
  GdkWindowState state = window ? gdk_window_get_state(window) : 0;
#if GTK_CHECK_VERSION(3, 10, 0)
  return (state & (GDK_WINDOW_STATE_MAXIMIZED | GDK_WINDOW_STATE_FULLSCREEN | GDK_WINDOW_STATE_TILED)) != 0;
#else
  return (state & (GDK_WINDOW_STATE_MAXIMIZED | GDK_WINDOW_STATE_FULLSCREEN)) != 0;
#endif
}

/* Get CSD shadow margin (the part of window outside visible frame) */
static int gtkDialogGetCSDShadowMargin(Ihandle* ih)
{
#if GTK_CHECK_VERSION(3, 0, 0)
  GtkStyleContext* context = gtk_widget_get_style_context(ih->handle);
  if (gtk_style_context_has_class(context, "csd") && gtk_window_get_decorated((GtkWindow*)ih->handle))
  {
    /* GTK3 CSD shadow margin is typically 26 pixels (Adwaita theme) */
    static int measured = -1;
    GtkWidget* child = gtk_bin_get_child(GTK_BIN(ih->handle));

    if (child && gtk_widget_get_allocated_width(child) > 1 && !gtkDialogIsStateFixedSize(ih))
    {
      int shadow = (gtk_widget_get_allocated_width(ih->handle) - gtk_widget_get_allocated_width(child)) / 2;
      if (shadow >= 0)
        measured = shadow;
    }

    return measured >= 0 ? measured : 26;
  }
#endif
  return 0;
}

static void gtkDialogGetWindowDecor(Ihandle* ih, int* win_border, int* win_caption)
{
  GdkWindow* window = iupgtkGetWindow(ih->handle);

  *win_border = 0;
  *win_caption = 0;

  if (!window)
    return;

#if GTK_CHECK_VERSION(3, 0, 0)
  {
    GtkStyleContext* context = gtk_widget_get_style_context(ih->handle);
    if (gtk_style_context_has_class(context, "csd"))
    {
      static int cached_border = -1;
      static int cached_caption = -1;

      if (cached_border >= 0 && cached_caption >= 0)
      {
        *win_border = cached_border;
        *win_caption = cached_caption;
        return;
      }

      GtkAllocation window_alloc, child_alloc;
      GtkWidget* child = gtk_bin_get_child(GTK_BIN(ih->handle));

      gtk_widget_get_allocation(ih->handle, &window_alloc);
      if (child && gtk_widget_get_allocated_width(child) > 0 && gtk_widget_get_allocated_height(child) > 0)
        gtk_widget_get_allocation(child, &child_alloc);
      else
        return;

      *win_caption = window_alloc.height - child_alloc.height;
      if (*win_caption < 0) *win_caption = 0;

      *win_border = (window_alloc.width - child_alloc.width) / 2;
      if (*win_border < 0) *win_border = 0;

      if (*win_caption > 0)
      {
        cached_border = *win_border;
        cached_caption = *win_caption;
      }
      return;
    }
  }
#endif

  {
    int x, y, frame_x, frame_y;
    gdk_window_get_origin(window, &x, &y);
    gdk_window_get_root_origin(window, &frame_x, &frame_y);
    *win_border = iupABS(x - frame_x);
    *win_caption = iupABS(y - frame_y) - *win_border;
  }
}

IUP_SDK_API void iupdrvDialogGetDecoration(Ihandle* ih, int* border, int* caption, int* menu)
{
  static int native_border = 0;
  static int native_caption = 0;
  static int native_measured = 0;
  int has_csd = 0;

  int has_titlebar = iupAttribGetBoolean(ih, "RESIZE")  ||
                     iupAttribGetBoolean(ih, "MAXBOX")  ||
                     iupAttribGetBoolean(ih, "MINBOX")  ||
                     iupAttribGetBoolean(ih, "MENUBOX") ||
                     iupAttribGet(ih, "TITLE");

  int has_border = has_titlebar ||
                   iupAttribGetBoolean(ih, "RESIZE") ||
                   iupAttribGetBoolean(ih, "BORDER");

  *menu = gtkDialogGetMenuSize(ih);

  if (iupAttribGetBoolean(ih, "HIDETITLEBAR"))
  {
    *border = 0;
    *caption = 0;
    return;
  }

#if GTK_CHECK_VERSION(3, 0, 0)
  if (ih->handle)
  {
    GtkStyleContext* context = gtk_widget_get_style_context(ih->handle);
    if (gtk_style_context_has_class(context, "csd"))
      has_csd = 1;
  }

  /* CSD shadows sit outside the visible frame: border 0, caption is the titlebar height */
  if (has_csd && ih->handle && iupdrvIsVisible(ih))
  {
    int win_border = 0, win_caption = 0;
    GdkWindow* window = iupgtkGetWindow(ih->handle);

    if (window && (gdk_window_get_state(window) & GDK_WINDOW_STATE_FULLSCREEN))
    {
      *border = 0;
      *caption = 0;
      return;
    }

    gtkDialogGetWindowDecor(ih, &win_border, &win_caption);

    if (win_caption > 0)
    {
      int titlebar_only = win_caption - 2*win_border;
      if (titlebar_only < 0) titlebar_only = 0;

      *border = 0;
      *caption = titlebar_only;
      return;
    }
  }
#endif

  if (!has_csd && ih->handle && iupdrvIsVisible(ih))
  {
    int win_border = 0, win_caption = 0;
    gtkDialogGetWindowDecor(ih, &win_border, &win_caption);

    if (win_border >= 0 && win_border < 100 && win_caption >= 0 && win_caption < 200)
    {
      *border = has_border ? win_border : 0;
      *caption = has_titlebar ? win_caption : 0;

      if (win_caption > 0 && has_titlebar)
      {
        native_border = win_border;
        native_caption = win_caption;
        native_measured = 1;
      }
      return;
    }
  }

  if (has_csd)
  {
    /* CSD styling always means a headerbar, and shadows stay outside IUP's model */
    *border = 0;
    *caption = (native_caption > 0) ? native_caption : 37;
  }
  else
  {
    *border = 0;
    if (has_border)
      *border = native_measured ? native_border : 5;

    *caption = 0;
    if (has_titlebar)
      *caption = native_measured ? native_caption : 20;
  }
}

IUP_SDK_API int iupdrvDialogSetPlacement(Ihandle* ih)
{
  char* placement;
  int old_state = ih->data->show_state;
  ih->data->show_state = IUP_SHOW;

  if (iupAttribGetBoolean(ih, "FULLSCREEN"))
  {
    gtk_window_fullscreen((GtkWindow*)ih->handle);
    return 1;
  }

  placement = iupAttribGet(ih, "PLACEMENT");
  if (!placement)
  {
    GdkWindow* window = iupgtkGetWindow(ih->handle);
    int restore = window && (gdk_window_get_state(window) & (GDK_WINDOW_STATE_MAXIMIZED | GDK_WINDOW_STATE_ICONIFIED));

    if (old_state == IUP_MAXIMIZE || old_state == IUP_MINIMIZE)
      ih->data->show_state = IUP_RESTORE;

    if (!window || (gdk_window_get_state(window) & GDK_WINDOW_STATE_MAXIMIZED))
      gtk_window_unmaximize((GtkWindow*)ih->handle);
    gtk_window_deiconify((GtkWindow*)ih->handle);

#if GTK_CHECK_VERSION(3, 0, 0) && defined(GDK_WINDOWING_X11)
    if (window && GDK_IS_X11_WINDOW(window) && (gdk_window_get_state(window) & GDK_WINDOW_STATE_ICONIFIED))
      gtk_window_present_with_time((GtkWindow*)ih->handle, gdk_x11_get_server_time(window));
#endif

    if (iupAttribGetBoolean(ih, "CUSTOMFRAMESIMULATE") && iupDialogCustomFrameRestore(ih))
    {
      ih->data->show_state = IUP_RESTORE;
      return 1;
    }

    return restore;
  }

  if (iupAttribGetBoolean(ih, "CUSTOMFRAMESIMULATE") && iupStrEqualNoCase(placement, "MAXIMIZED"))
  {
    iupDialogCustomFrameMaximize(ih);
    iupAttribSet(ih, "PLACEMENT", NULL); /* reset to NORMAL */
    ih->data->show_state = IUP_MAXIMIZE;
    return 1;
  }

  if (iupStrEqualNoCase(placement, "MINIMIZED"))
  {
    ih->data->show_state = IUP_MINIMIZE;
    gtk_window_iconify((GtkWindow*)ih->handle);
  }
  else if (iupStrEqualNoCase(placement, "MAXIMIZED"))
  {
    ih->data->show_state = IUP_MAXIMIZE;
    gtk_window_maximize((GtkWindow*)ih->handle);
  }
  else if (iupStrEqualNoCase(placement, "FULL"))
  {
    int width, height, x, y;
    int border, caption, menu;
    iupdrvDialogGetDecoration(ih, &border, &caption, &menu);

#ifdef GDK_WINDOWING_QUARTZ
    /* macOS keeps windows below the menu bar, FULL fills the visible area */
    x = 0;
    y = 0;
    iupdrvGetScreenSize(&width, &height);
    width -= 2 * border;
    height -= 2 * border + caption;
    iupdrvAddScreenOffset(&x, &y, 1);
#else
    /* position the decoration outside the screen */
    x = -(border);
    y = -(border+caption+menu);

    /* the dialog client area will cover the task bar */
    iupdrvGetFullSize(&width, &height);

    height += menu; /* menu is inside the client area. */
#endif

    /* set the new size and position */
    gtk_window_resize((GtkWindow*)ih->handle, width, height);
    iupdrvDialogSetPosition(ih, x, y);

    /* the queued resize sends its own position, move again when it arrives */
    iupAttribSetInt(ih, "_IUPGTK_FULL_X", x);
    iupAttribSetInt(ih, "_IUPGTK_FULL_Y", y);
    iupAttribSetInt(ih, "_IUPGTK_FULL_W", width);
    iupAttribSetInt(ih, "_IUPGTK_FULL_H", height);

    if (old_state == IUP_MAXIMIZE || old_state == IUP_MINIMIZE)
      ih->data->show_state = IUP_RESTORE;
  }

  iupAttribSet(ih, "PLACEMENT", NULL); /* reset to NORMAL */
  return 1;
}

/****************************************************************
                     Callbacks and Events
****************************************************************/

IUP_DRV_API gboolean iupgtkDialogDeleteEvent(GtkWidget* widget, GdkEvent* evt, Ihandle* ih)
{
  Icallback cb;
  (void)widget;
  (void)evt;

  /* even when ACTIVE=NO the dialog gets this evt */
  if (!iupdrvIsActive(ih))
    return TRUE;

  cb = IupGetCallback(ih, "CLOSE_CB");
  if (cb)
  {
    int ret = cb(ih);
    if (ret == IUP_IGNORE)
      return TRUE;
    if (ret == IUP_CLOSE)
      IupExitLoop();
  }

  /* Detach virtual table models before hiding dialog to prevent expensive GTK operations */
  iupgtkTableDetachVirtualModels(ih);

  IupHide(ih); /* default: close the window */

  return TRUE; /* do not propagate */
}

static gboolean gtkDialogConfigureEvent(GtkWidget* widget, GdkEventConfigure* evt, Ihandle* ih)
{
  int old_width, old_height, old_x, old_y;
  gint x, y;

  if (evt->window != gtk_widget_get_window(widget))
    return FALSE;

  if (ih->data->menu && ih->data->menu->handle)
  {
    if (evt->width > 0)
      gtk_widget_set_size_request(ih->data->menu->handle, evt->width, -1);
  }

  if (iupAttribGet(ih, "_IUPGTK_FULL_W") &&
      evt->width == iupAttribGetInt(ih, "_IUPGTK_FULL_W") && evt->height == iupAttribGetInt(ih, "_IUPGTK_FULL_H"))
  {
    iupdrvDialogSetPosition(ih, iupAttribGetInt(ih, "_IUPGTK_FULL_X"), iupAttribGetInt(ih, "_IUPGTK_FULL_Y"));
    iupAttribSet(ih, "_IUPGTK_FULL_X", NULL);
    iupAttribSet(ih, "_IUPGTK_FULL_Y", NULL);
    iupAttribSet(ih, "_IUPGTK_FULL_W", NULL);
    iupAttribSet(ih, "_IUPGTK_FULL_H", NULL);
  }

  if (ih->data->ignore_resize)
    return FALSE;

  old_width = iupAttribGetInt(ih, "_IUPGTK_OLD_WIDTH");
  old_height = iupAttribGetInt(ih, "_IUPGTK_OLD_HEIGHT");

  if (evt->width != old_width || evt->height != old_height)
  {
    IFnii cb;
    int border, caption, menu;
    int client_width, client_height;
    int has_csd = 0;
    int laid_out_width = ih->currentwidth, laid_out_height = ih->currentheight;

    iupAttribSetInt(ih, "_IUPGTK_OLD_WIDTH", evt->width);
    iupAttribSetInt(ih, "_IUPGTK_OLD_HEIGHT", evt->height);

    iupdrvDialogGetDecoration(ih, &border, &caption, &menu);

#if GTK_CHECK_VERSION(3, 0, 0)
    {
      GtkStyleContext* context = gtk_widget_get_style_context(ih->handle);
      if (gtk_style_context_has_class(context, "csd"))
        has_csd = 1;
    }
#endif

    if (has_csd)
    {
      /* CSD: shadows are OUTSIDE the visible frame, IUP doesn't care about them.
         We normalize evt to always be the visible frame (window geometry). */
      int visible_width, visible_height;
      int shadow_margin = gtkDialogGetCSDShadowMargin(ih);

      /* evt includes the CSD shadows unless the window is maximized, fullscreen or tiled */
      {
        if (gtkDialogIsStateFixedSize(ih))
        {
          visible_width = evt->width;
          visible_height = evt->height;
        }
        else
        {
          visible_width = evt->width - 2*shadow_margin;
          visible_height = evt->height - 2*shadow_margin;
        }
      }

      ih->currentwidth = visible_width;
      ih->currentheight = visible_height;

      /* Client = visible frame - titlebar (caption is inside visible frame for CSD) */
      client_width = visible_width;
      client_height = visible_height - caption;
      if (client_width < 0) client_width = 0;
      if (client_height < 0) client_height = 0;
    }
    else
    {
      /* SSD: evt is client area size */
      client_width = evt->width;
      client_height = evt->height;

      ih->currentwidth = client_width + 2*border;
      ih->currentheight = client_height + 2*border + caption;
    }

    iupAttribSetInt(ih, "_IUPGTK_SIZED_WIDTH", ih->currentwidth);
    iupAttribSetInt(ih, "_IUPGTK_SIZED_HEIGHT", ih->currentheight);

    cb = (IFnii)IupGetCallback(ih, "RESIZE_CB");
    if (!cb || cb(ih, client_width, client_height - menu) != IUP_IGNORE)
    {
      ih->data->ignore_resize = 1;
      if (ih->currentwidth != laid_out_width || ih->currentheight != laid_out_height ||
          (iupAttribGet(ih, "_IUPGTK_OLD_CAPTION") &&
           (border != iupAttribGetInt(ih, "_IUPGTK_OLD_BORDER") || caption != iupAttribGetInt(ih, "_IUPGTK_OLD_CAPTION"))))
        IupRefresh(ih);
      iupAttribSetInt(ih, "_IUPGTK_OLD_BORDER", border);
      iupAttribSetInt(ih, "_IUPGTK_OLD_CAPTION", caption);

      /* GetDecoration returns estimates on the first ConfigureEvent after gtk_widget_show */
      {
        int new_border, new_caption, new_menu;
        iupdrvDialogGetDecoration(ih, &new_border, &new_caption, &new_menu);
        if (new_border != border || new_caption != caption)
        {
          if (has_csd)
          {
            ih->currentwidth = client_width;
            ih->currentheight = client_height + new_caption;
          }
          else
          {
            ih->currentwidth = client_width + 2*new_border;
            ih->currentheight = client_height + 2*new_border + new_caption;
          }
          iupAttribSetInt(ih, "_IUPGTK_SIZED_WIDTH", ih->currentwidth);
          iupAttribSetInt(ih, "_IUPGTK_SIZED_HEIGHT", ih->currentheight);
          IupRefresh(ih);
        }
      }

      ih->data->ignore_resize = 0;

      if ((ih->userwidth > 0 || ih->userheight > 0) && !gtkDialogIsStateFixedSize(ih))
      {
        int sized_border, sized_caption, cur_border, cur_caption, cur_menu;
        sized_border = iupAttribGetInt(ih, "_IUPGTK_SIZED_BORDER");
        sized_caption = iupAttribGetInt(ih, "_IUPGTK_SIZED_CAPTION");
        iupdrvDialogGetDecoration(ih, &cur_border, &cur_caption, &cur_menu);
        if (cur_border != sized_border || cur_caption != sized_caption)
        {
          ih->currentwidth = 0;
          ih->currentheight = 0;
          IupRefresh(ih);
        }
      }
    }

    if (!gtkDialogIsStateFixedSize(ih))
      iupDialogUpdateClientSize(ih);

#if !GTK_CHECK_VERSION(3, 0, 0)
    if (iupAttribGetBoolean(ih, "BACKIMAGEZOOM") && iupAttribGet(ih, "_IUPGTK_BACKGROUND_IMAGE"))
    {
      char* background = iupAttribGet(ih, "BACKGROUND");
      if (background)
        IupSetAttribute(ih, "BACKGROUND", background);
    }
#endif
  }

  old_x = iupAttribGetInt(ih, "_IUPGTK_OLD_X");
  old_y = iupAttribGetInt(ih, "_IUPGTK_OLD_Y");
  iupdrvDialogGetPosition(ih, NULL, &x, &y);

  if (x != old_x || y != old_y)
  {
    IFnii cb;
    iupAttribSetInt(ih, "_IUPGTK_OLD_X", x);
    iupAttribSetInt(ih, "_IUPGTK_OLD_Y", y);

    cb = (IFnii)IupGetCallback(ih, "MOVE_CB");
    if (cb)
      cb(ih, x, y);
  }

  return FALSE;
}

static gboolean gtkDialogWindowStateEvent(GtkWidget* widget, GdkEventWindowState* evt, Ihandle* ih)
{
  int state = -1;
  (void)widget;

  iupAttribSet(ih, "MAXIMIZED", (evt->new_window_state & GDK_WINDOW_STATE_MAXIMIZED) ? "Yes" : NULL);
  iupAttribSet(ih, "MINIMIZED", (evt->new_window_state & GDK_WINDOW_STATE_ICONIFIED) ? "Yes" : NULL);

  if ((evt->changed_mask & GDK_WINDOW_STATE_MAXIMIZED) &&
      (evt->new_window_state & GDK_WINDOW_STATE_MAXIMIZED) &&
      !(evt->new_window_state & GDK_WINDOW_STATE_WITHDRAWN))
    state = IUP_MAXIMIZE;
  else if ((evt->changed_mask & GDK_WINDOW_STATE_ICONIFIED) &&
           (evt->new_window_state & GDK_WINDOW_STATE_ICONIFIED) &&
           !(evt->new_window_state & GDK_WINDOW_STATE_WITHDRAWN))
    state = IUP_MINIMIZE;
  else if ((evt->changed_mask & GDK_WINDOW_STATE_ICONIFIED) &&
           (evt->new_window_state & GDK_WINDOW_STATE_MAXIMIZED) &&
           !(evt->new_window_state & GDK_WINDOW_STATE_WITHDRAWN))
    state = IUP_MAXIMIZE;
  else if (((evt->changed_mask & GDK_WINDOW_STATE_MAXIMIZED) &&
            !(evt->new_window_state & GDK_WINDOW_STATE_MAXIMIZED) &&
            !(evt->new_window_state & GDK_WINDOW_STATE_WITHDRAWN) &&
            !(evt->new_window_state & GDK_WINDOW_STATE_ICONIFIED))
            ||
           ((evt->changed_mask & GDK_WINDOW_STATE_ICONIFIED) &&
            !(evt->new_window_state & GDK_WINDOW_STATE_ICONIFIED) &&
            !(evt->new_window_state & GDK_WINDOW_STATE_WITHDRAWN) &&
            !(evt->new_window_state & GDK_WINDOW_STATE_MAXIMIZED)))
    state = IUP_RESTORE;

  if (state < 0)
    return FALSE;

  if (ih->data->show_state != state)
  {
    IFni cb;
    ih->data->show_state = state;

    cb = (IFni)IupGetCallback(ih, "SHOW_CB");
    if (cb && cb(ih, state) == IUP_CLOSE)
      IupExitLoop();
  }

  return FALSE;
}

static void gtkDialogShellShowsMenubarChanged(GtkSettings* settings, GParamSpec* pspec, Ihandle* ih)
{
  (void)settings;
  (void)pspec;

  if (iupObjectCheck(ih) && ih->data->menu && ih->data->menu->handle)
  {
    gtk_widget_queue_resize((GtkWidget*)ih->data->menu->handle);
    IupRefresh(ih);
  }
}

static void gtkDialogThemeChanged(GtkSettings* settings, GParamSpec* pspec, Ihandle* ih)
{
  (void)settings;
  (void)pspec;

  if (!iupObjectCheck(ih))
    return;

  iupgtkSetGlobalColors();

  iupGlobalNotifyThemeChanged();
}

/****************************************************************
                     Idialog Methods
****************************************************************/

static void gtkDialogSetChildrenPositionMethod(Ihandle* ih, int x, int y)
{
  if (ih->firstchild)
  {
    char* offset = iupAttribGet(ih, "CHILDOFFSET");
    int menu_size;

    x = 0;
    y = 0;

    if (offset) iupStrToIntInt(offset, &x, &y, 'x');

    menu_size = gtkDialogGetMenuSize(ih);
    y += menu_size;

    iupBaseSetPosition(ih->firstchild, x, y);
  }
}

static void* gtkDialogGetInnerNativeContainerHandleMethod(Ihandle* ih, Ihandle* child)
{
  (void)child;
  return iupAttribGet(ih, "_IUP_GTK_INNER_PARENT");
}

#if GTK_CHECK_VERSION(3, 10, 0)
static void gtkDialogFindHeaderBar(GtkWidget* widget, gpointer data)
{
  if (GTK_IS_HEADER_BAR(widget))
    *(GtkWidget**)data = widget;
}

static void gtkDialogSetTitleBarButtons(Ihandle* ih)
{
  GtkWidget* bar = NULL;
  gchar* layout = NULL;
  GString* filtered;
  const char* p;
  int first = 1;

  gtk_container_forall(GTK_CONTAINER(ih->handle), gtkDialogFindHeaderBar, &bar);
  if (!bar)
    return;

  g_object_get(gtk_widget_get_settings(ih->handle), "gtk-decoration-layout", &layout, NULL);

  filtered = g_string_new(NULL);
  for (p = layout ? layout : "menu:close"; *p; )
  {
    size_t len = strcspn(p, ",:");

    if (len > 0 &&
        !(len == 8 && strncmp(p, "minimize", len) == 0 && !iupAttribGetBoolean(ih, "MINBOX")) &&
        !(len == 8 && strncmp(p, "maximize", len) == 0 && !iupAttribGetBoolean(ih, "MAXBOX")) &&
        !(len == 5 && strncmp(p, "close", len) == 0 && !iupAttribGetBoolean(ih, "MENUBOX")))
    {
      if (!first)
        g_string_append_c(filtered, ',');
      g_string_append_len(filtered, p, (gssize)len);
      first = 0;
    }

    p += len;
    if (*p == ':')
    {
      g_string_append_c(filtered, ':');
      first = 1;
    }
    if (*p)
      p++;
  }

  gtk_header_bar_set_decoration_layout(GTK_HEADER_BAR(bar), filtered->str);

  g_string_free(filtered, TRUE);
  g_free(layout);
}
#endif

static int gtkDialogMapMethod(Ihandle* ih)
{
  int decorations = 0;
  int functions = 0;
  InativeHandle* parent;
  GtkWidget* inner_parent;
  int has_titlebar = 0;

  ih->handle = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  if (!ih->handle)
    return IUP_ERROR;

  parent = iupDialogGetNativeParent(ih);
  if (parent)
  {
    gtk_window_set_transient_for((GtkWindow*)ih->handle, (GtkWindow*)parent);
    g_signal_connect(G_OBJECT(parent), "destroy", G_CALLBACK(gtkDialogChildDestroyEvent), ih);
  }

  g_signal_connect(G_OBJECT(ih->handle), "focus-in-event",     G_CALLBACK(iupgtkFocusInOutEvent), ih);
  g_signal_connect(G_OBJECT(ih->handle), "focus-out-event",    G_CALLBACK(iupgtkFocusInOutEvent), ih);
  g_signal_connect(G_OBJECT(ih->handle), "enter-notify-event", G_CALLBACK(iupgtkEnterLeaveEvent), ih);
  g_signal_connect(G_OBJECT(ih->handle), "leave-notify-event", G_CALLBACK(iupgtkEnterLeaveEvent), ih);
  g_signal_connect(G_OBJECT(ih->handle), "show-help",          G_CALLBACK(iupgtkShowHelp), ih);
  g_signal_connect(G_OBJECT(ih->handle), "key-press-event",    G_CALLBACK(iupgtkKeyPressEvent), ih);
  g_signal_connect(G_OBJECT(ih->handle), "configure-event",    G_CALLBACK(gtkDialogConfigureEvent), ih);
  g_signal_connect(G_OBJECT(ih->handle), "window-state-event", G_CALLBACK(gtkDialogWindowStateEvent), ih);
  g_signal_connect(G_OBJECT(ih->handle), "delete-event",       G_CALLBACK(iupgtkDialogDeleteEvent), ih);

  gtk_window_set_default_size((GtkWindow*)ih->handle, 100, 100);

  if (iupAttribGetBoolean(ih, "DIALOGHINT"))
    gtk_window_set_type_hint(GTK_WINDOW(ih->handle), GDK_WINDOW_TYPE_HINT_DIALOG);

  if (iupAttribGetBoolean(ih, "CUSTOMFRAME"))
  {
#if GTK_CHECK_VERSION(3, 10, 0)
    iupDialogCustomFrameSimulateCheckCallbacks(ih);
    iupAttribSet(ih, "HIDETITLEBAR", "Yes");
#else
    IupSetAttribute(ih, "CUSTOMFRAMESIMULATE", "Yes");
#endif
  }

  if (iupAttribGetBoolean(ih, "CUSTOMFRAMESIMULATE"))
  {
    iupDialogCustomFrameSimulateCheckCallbacks(ih);

    g_signal_connect(G_OBJECT(ih->handle), "button-press-event", G_CALLBACK(iupgtkButtonEvent), ih);
    g_signal_connect(G_OBJECT(ih->handle), "button-release-event", G_CALLBACK(iupgtkButtonEvent), ih);
    g_signal_connect(G_OBJECT(ih->handle), "motion-notify-event", G_CALLBACK(iupgtkMotionNotifyEvent), ih);

    gtk_widget_add_events(ih->handle, GDK_POINTER_MOTION_MASK | GDK_POINTER_MOTION_HINT_MASK |
                                      GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_BUTTON_MOTION_MASK);
  }

  if (iupAttribGetBoolean(ih, "HIDETITLEBAR"))
  {
#if GTK_CHECK_VERSION(3, 10, 0)
    gtk_window_set_titlebar(GTK_WINDOW(ih->handle), gtk_fixed_new());
#endif
    gtk_window_set_decorated(GTK_WINDOW(ih->handle), FALSE);
  }

  /* the GtkViewport clips content on Wayland CSD */
  {
    GtkWidget* content = ih->handle;

#if !GTK_CHECK_VERSION(3, 0, 0)
    if (!iupAttribGet(ih, "OPACITYIMAGE"))
#endif
    {
      GtkWidget* viewport = gtk_viewport_new(NULL, NULL);
      gtk_viewport_set_shadow_type(GTK_VIEWPORT(viewport), GTK_SHADOW_NONE);
      gtk_container_add((GtkContainer*)ih->handle, viewport);
      gtk_widget_show(viewport);
      content = viewport;
    }

    inner_parent = iupgtkNativeContainerNew(0);
    gtk_container_add((GtkContainer*)content, inner_parent);
    gtk_widget_show(inner_parent);

    iupAttribSet(ih, "_IUP_GTK_INNER_PARENT", (char*)inner_parent);
  }

  /* the ARGB visual has to be selected before the window is realized */
  if (iupAttribGet(ih, "OPACITYIMAGE"))
  {
#if GTK_CHECK_VERSION(3, 0, 0)
    GdkVisual* visual = gdk_screen_get_rgba_visual(gtk_widget_get_screen(ih->handle));
    if (visual)
      gtk_widget_set_visual(ih->handle, visual);
#else
    GdkColormap* colormap = gdk_screen_get_rgba_colormap(gtk_widget_get_screen(ih->handle));
    if (colormap)
      gtk_widget_set_colormap(ih->handle, colormap);
#endif
  }

  if (!g_get_prgname())
  {
    char* exe_title = iupStrFileGetTitle(iupdrvExeFileName());
    if (exe_title)
    {
      g_set_prgname(exe_title);
      free(exe_title);
    }
  }

  gtk_widget_realize(ih->handle);

  if (iupAttribGet(ih, "TITLE"))
    has_titlebar = 1;
  if (iupAttribGetBoolean(ih, "RESIZE"))
  {
    functions   |= GDK_FUNC_RESIZE;
    decorations |= GDK_DECOR_RESIZEH;
    decorations |= GDK_DECOR_BORDER;
  }
  else
    iupAttribSet(ih, "MAXBOX", "NO");
  if (iupAttribGetBoolean(ih, "MENUBOX"))
  {
    functions   |= GDK_FUNC_CLOSE;
    decorations |= GDK_DECOR_MENU;
    has_titlebar = 1;
  }
  if (iupAttribGetBoolean(ih, "MAXBOX"))
  {
    functions   |= GDK_FUNC_MAXIMIZE;
    decorations |= GDK_DECOR_MAXIMIZE;
    has_titlebar = 1;
  }
  if (iupAttribGetBoolean(ih, "MINBOX"))
  {
    functions   |= GDK_FUNC_MINIMIZE;
    decorations |= GDK_DECOR_MINIMIZE;
    has_titlebar = 1;
  }
  if (has_titlebar)
  {
    functions   |= GDK_FUNC_MOVE;
    decorations |= GDK_DECOR_TITLE;
    gtk_window_set_title((GtkWindow*)ih->handle, "");
  }
  if (iupAttribGetBoolean(ih, "BORDER") || has_titlebar)
    decorations |= GDK_DECOR_BORDER;

  if (decorations == 0)
    gtk_window_set_decorated((GtkWindow*)ih->handle, FALSE);
  else if (!iupAttribGetBoolean(ih, "HIDETITLEBAR"))
  {
    GdkWindow* window = iupgtkGetWindow(ih->handle);
    if (window)
    {
#if GTK_CHECK_VERSION(3, 0, 0) && defined(GDK_WINDOWING_WAYLAND)
      if (!GDK_IS_WAYLAND_WINDOW(window))
#endif
      {
        gdk_window_set_decorations(window, (GdkWMDecoration)decorations);
        gdk_window_set_functions(window, (GdkWMFunction)functions);
      }
    }
  }

#if GTK_CHECK_VERSION(3, 10, 0)
  if (gtk_style_context_has_class(gtk_widget_get_style_context(ih->handle), "csd") &&
      (!iupAttribGetBoolean(ih, "MENUBOX") || !iupAttribGetBoolean(ih, "MAXBOX") || !iupAttribGetBoolean(ih, "MINBOX")))
    gtkDialogSetTitleBarButtons(ih);
#endif

  if (IupGetCallback(ih, "DROPFILES_CB"))
    iupAttribSet(ih, "DROPFILESTARGET", "YES");

  gtkDialogSetMinMax(ih, 1, 1, 65535, 65535, NULL); /* MINSIZE and MAXSIZE default values */

  /* Ignore VISIBLE before mapping */
  iupAttribSet(ih, "VISIBLE", NULL);

  if (iupStrBoolean(IupGetGlobal("INPUTCALLBACKS")))
    gtk_widget_add_events(ih->handle, GDK_POINTER_MOTION_MASK|GDK_BUTTON_PRESS_MASK|GDK_BUTTON_RELEASE_MASK|GDK_BUTTON_MOTION_MASK);

  {
    GtkSettings* settings = gtk_settings_get_default();
    gulong handler_id;

    handler_id = g_signal_connect(G_OBJECT(settings), "notify::gtk-theme-name", G_CALLBACK(gtkDialogThemeChanged), ih);
    iupAttribSet(ih, "_IUPGTK_THEME_HANDLER1", (char*)(uintptr_t)handler_id);

    handler_id = g_signal_connect(G_OBJECT(settings), "notify::gtk-application-prefer-dark-theme", G_CALLBACK(gtkDialogThemeChanged), ih);
    iupAttribSet(ih, "_IUPGTK_THEME_HANDLER2", (char*)(uintptr_t)handler_id);

    if (g_object_class_find_property(G_OBJECT_GET_CLASS(settings), "gtk-shell-shows-menubar"))
    {
      handler_id = g_signal_connect(G_OBJECT(settings), "notify::gtk-shell-shows-menubar", G_CALLBACK(gtkDialogShellShowsMenubarChanged), ih);
      iupAttribSet(ih, "_IUPGTK_THEME_HANDLER3", (char*)(uintptr_t)handler_id);
    }
  }

  return IUP_NOERROR;
}

static void gtkDialogUnMapMethod(Ihandle* ih)
{
  GtkWidget* inner_parent, *parent;

  if (ih->data->menu)
  {
    ih->data->menu->handle = NULL; /* the dialog will destroy the native menu */
    IupDestroy(ih->data->menu);
    ih->data->menu = NULL;
  }

  {
    gulong handler_id;
    GtkSettings* settings = gtk_settings_get_default();

    handler_id = (gulong)(uintptr_t)iupAttribGet(ih, "_IUPGTK_THEME_HANDLER1");
    if (handler_id != 0)
      g_signal_handler_disconnect(G_OBJECT(settings), handler_id);

    handler_id = (gulong)(uintptr_t)iupAttribGet(ih, "_IUPGTK_THEME_HANDLER2");
    if (handler_id != 0)
      g_signal_handler_disconnect(G_OBJECT(settings), handler_id);

    handler_id = (gulong)(uintptr_t)iupAttribGet(ih, "_IUPGTK_THEME_HANDLER3");
    if (handler_id != 0)
      g_signal_handler_disconnect(G_OBJECT(settings), handler_id);
  }

  /* disconnect signal handlers */
  g_signal_handlers_disconnect_by_data(G_OBJECT(ih->handle), ih);
  parent = iupDialogGetNativeParent(ih);
  if (parent)
    g_signal_handlers_disconnect_by_func(G_OBJECT(parent), gtkDialogChildDestroyEvent, ih);

  {
    GtkWidget* viewport = gtk_bin_get_child((GtkBin*)ih->handle);
    if (viewport)
    {
      gtk_widget_unrealize(viewport);
      gtk_widget_destroy(viewport);
    }
  }

  gtk_widget_unrealize(ih->handle);
  gtk_widget_destroy(ih->handle);
}

static void gtkDialogLayoutUpdateMethod(Ihandle* ih)
{
  int border, caption, menu;
  int width, height;
  int decorheight;
  int has_csd = 0;

  if (ih->data->ignore_resize || iupAttribGet(ih, "_IUPGTK_FS_STYLE") || gtkDialogIsStateFixedSize(ih))
    return;

  ih->data->ignore_resize = 1;

  iupdrvDialogGetDecoration(ih, &border, &caption, &menu);

  decorheight = 2*border + caption;

#if GTK_CHECK_VERSION(3, 0, 0)
  {
    GtkStyleContext* context = gtk_widget_get_style_context(ih->handle);
    if (gtk_style_context_has_class(context, "csd"))
    {
      /* gtk_window_resize expects the client area, current includes the titlebar for CSD */
      iupdrvDialogGetDecoration(ih, &border, &caption, &menu);
      decorheight = caption;
      has_csd = 1;
    }
  }
#endif

  width = ih->currentwidth - 2*border;
  height = ih->currentheight - decorheight;

  if (width <= 0) width = 1;
  if (height <= 0) height = 1;

  iupAttribSetInt(ih, "_IUPGTK_SIZED_BORDER", border);
  iupAttribSetInt(ih, "_IUPGTK_SIZED_CAPTION", caption);

  if (ih->currentwidth != iupAttribGetInt(ih, "_IUPGTK_SIZED_WIDTH") || ih->currentheight != iupAttribGetInt(ih, "_IUPGTK_SIZED_HEIGHT"))
  {
    gtk_window_resize((GtkWindow*)ih->handle, width, height);
    iupAttribSetInt(ih, "_IUPGTK_SIZED_WIDTH", ih->currentwidth);
    iupAttribSetInt(ih, "_IUPGTK_SIZED_HEIGHT", ih->currentheight);
  }

  if (!iupAttribGetBoolean(ih, "RESIZE"))
  {
    GdkGeometry geometry;
    int hint_width = width, hint_height = height;

    if (has_csd)
    {
      int shadow = gtkDialogGetCSDShadowMargin(ih);
      hint_width = width + 2*shadow;
      hint_height = height + caption + 2*shadow;
    }

    geometry.min_width = hint_width;
    geometry.min_height = hint_height;
    geometry.max_width = hint_width;
    geometry.max_height = hint_height;

    gtk_window_set_geometry_hints((GtkWindow*)ih->handle, ih->handle, &geometry, (GdkWindowHints)(GDK_HINT_MIN_SIZE | GDK_HINT_MAX_SIZE));
  }

  ih->data->ignore_resize = 0;
}

/****************************************************************************
                                   Attributes
****************************************************************************/

static void gtkDialogSetMinMax(Ihandle* ih, int min_w, int min_h, int max_w, int max_h, const char* resize_inc)
{
  GdkGeometry geometry;
  GdkWindowHints hints;
  int inc_w = 0, inc_h = 0;
  int border = 0, caption = 0, menu = 0;
  int decorwidth = 0, decorheight = 0;
  int has_csd = 0;

  iupdrvDialogGetDecoration(ih, &border, &caption, &menu);

#if GTK_CHECK_VERSION(3, 0, 0)
  {
    GtkStyleContext* context = gtk_widget_get_style_context(ih->handle);
    if (gtk_style_context_has_class(context, "csd"))
      has_csd = 1;
  }
#endif

  if (has_csd)
  {
    int shadow = gtkDialogGetCSDShadowMargin(ih);
    decorwidth = -2*shadow;
    decorheight = -2*shadow;
  }
  else
  {
    decorwidth = 2*border;
    decorheight = 2*border + caption;
  }

  geometry.min_width = 1;
  if (min_w > decorwidth)
    geometry.min_width = min_w - decorwidth;

  geometry.min_height = 1;
  if (min_h > decorheight)
    geometry.min_height = min_h - decorheight;

  geometry.max_width = 65535;
  if (max_w > decorwidth && max_w > geometry.min_width)
    geometry.max_width = max_w - decorwidth;

  geometry.max_height = 65535;
  if (max_h > decorheight && max_h > geometry.min_height)
    geometry.max_height = max_h - decorheight;

  hints = (GdkWindowHints)(GDK_HINT_MIN_SIZE | GDK_HINT_MAX_SIZE);

  if (iupStrToIntInt(resize_inc, &inc_w, &inc_h, 'x') && (inc_w > 1 || inc_h > 1))
  {
    geometry.base_width = geometry.min_width;
    geometry.base_height = geometry.min_height;
    geometry.width_inc = inc_w > 1? inc_w: 1;
    geometry.height_inc = inc_h > 1? inc_h: 1;
    hints = (GdkWindowHints)(hints | GDK_HINT_BASE_SIZE | GDK_HINT_RESIZE_INC);
  }

  /* a geometry widget makes GTK drop the base and increment hints */
  gtk_window_set_geometry_hints((GtkWindow*)ih->handle, NULL, &geometry, hints);
}

static int gtkDialogSetResizeIncAttrib(Ihandle* ih, const char* value)
{
  int min_w = 1, min_h = 1;
  int max_w = 65535, max_h = 65535;

  if (!ih->handle)
    return 1;

  iupStrToIntInt(iupAttribGet(ih, "MINSIZE"), &min_w, &min_h, 'x');
  iupStrToIntInt(iupAttribGet(ih, "MAXSIZE"), &max_w, &max_h, 'x');

  gtkDialogSetMinMax(ih, min_w, min_h, max_w, max_h, value);

  return 1;
}

static int gtkDialogSetMinSizeAttrib(Ihandle* ih, const char* value)
{
  int min_w = 1, min_h = 1;
  int max_w = 65535, max_h = 65535;
  iupStrToIntInt(value, &min_w, &min_h, 'x');

  /* if MAXSIZE also set, must be also updated here */
  iupStrToIntInt(iupAttribGet(ih, "MAXSIZE"), &max_w, &max_h, 'x');

  gtkDialogSetMinMax(ih, min_w, min_h, max_w, max_h, iupAttribGet(ih, "RESIZEINC"));

  return iupBaseSetMinSizeAttrib(ih, value);
}

static int gtkDialogSetMaxSizeAttrib(Ihandle* ih, const char* value)
{
  int min_w = 1, min_h = 1;
  int max_w = 65535, max_h = 65535;
  iupStrToIntInt(value, &max_w, &max_h, 'x');

  /* if MINSIZE also set, must be also updated here */
  iupStrToIntInt(iupAttribGet(ih, "MINSIZE"), &min_w, &min_h, 'x');

  gtkDialogSetMinMax(ih, min_w, min_h, max_w, max_h, iupAttribGet(ih, "RESIZEINC"));

  return iupBaseSetMaxSizeAttrib(ih, value);
}

static int gtkDialogSetTitleAttrib(Ihandle* ih, const char* value)
{
  if (!value)
    value = "";
  gtk_window_set_title((GtkWindow*)ih->handle, iupgtkStrConvertToSystem(value));

  if (iupAttribGetBoolean(ih, "CUSTOMFRAME") || iupAttribGetBoolean(ih, "CUSTOMFRAMESIMULATE"))
    return 0;

  return 1;
}

static char* gtkDialogGetActiveWindowAttrib(Ihandle* ih)
{
  return iupStrReturnBoolean(gtk_window_is_active((GtkWindow*)ih->handle));
}

static char* gtkDialogGetClientSizeAttrib(Ihandle* ih)
{
  if (ih->handle)
  {
    int width, height;
    gtk_window_get_size((GtkWindow*)ih->handle, &width, &height);
    height -= gtkDialogGetMenuSize(ih);
    return iupStrReturnIntInt(width, height, 'x');
  }
  else
    return iupDialogGetClientSizeAttrib(ih);
}

static char* gtkDialogGetClientOffsetAttrib(Ihandle* ih)
{
  /* remove the menu because it is placed inside the client area */
  return iupStrReturnIntInt(0, -gtkDialogGetMenuSize(ih), 'x');
}

static int gtkDialogSetFullScreenAttrib(Ihandle* ih, const char* value)
{
  if (iupStrBoolean(value))
  {
    if (!iupAttribGet(ih, "_IUPGTK_FS_STYLE"))
    {
      /* save the previous decoration attributes */
      /* during fullscreen these attributes can be consulted by the application */
      iupAttribSetStr(ih, "_IUPGTK_FS_MAXBOX", iupAttribGet(ih, "MAXBOX"));
      iupAttribSetStr(ih, "_IUPGTK_FS_MINBOX", iupAttribGet(ih, "MINBOX"));
      iupAttribSetStr(ih, "_IUPGTK_FS_MENUBOX",iupAttribGet(ih, "MENUBOX"));
      iupAttribSetStr(ih, "_IUPGTK_FS_RESIZE", iupAttribGet(ih, "RESIZE"));
      iupAttribSetStr(ih, "_IUPGTK_FS_BORDER", iupAttribGet(ih, "BORDER"));
      iupAttribSetStr(ih, "_IUPGTK_FS_TITLE",  iupAttribGet(ih, "TITLE"));
      iupAttribSetInt(ih, "_IUPGTK_FS_WIDTH", ih->currentwidth);
      iupAttribSetInt(ih, "_IUPGTK_FS_HEIGHT", ih->currentheight);

      /* remove the decorations attributes */
      iupAttribSet(ih, "MAXBOX", "NO");
      iupAttribSet(ih, "MINBOX", "NO");
      iupAttribSet(ih, "MENUBOX", "NO");
      IupSetAttribute(ih, "TITLE", NULL);  /* must use IupSetAttribute to update the native implementation */
      iupAttribSet(ih, "RESIZE", "NO");
      iupAttribSet(ih, "BORDER", "NO");

      if (iupdrvIsVisible(ih))
        gtk_window_fullscreen((GtkWindow*)ih->handle);

      iupAttribSet(ih, "_IUPGTK_FS_STYLE", "YES");
    }
  }
  else
  {
    char* fs_style = iupAttribGet(ih, "_IUPGTK_FS_STYLE");
    if (fs_style)
    {
      iupAttribSet(ih, "_IUPGTK_FS_STYLE", NULL);

      /* restore the decorations attributes */
      iupAttribSetStr(ih, "MAXBOX", iupAttribGet(ih, "_IUPGTK_FS_MAXBOX"));
      iupAttribSetStr(ih, "MINBOX", iupAttribGet(ih, "_IUPGTK_FS_MINBOX"));
      iupAttribSetStr(ih, "MENUBOX",iupAttribGet(ih, "_IUPGTK_FS_MENUBOX"));
      IupSetStrAttribute(ih, "TITLE", iupAttribGet(ih, "_IUPGTK_FS_TITLE"));  /* must use IupSetStrAttribute to update the native implementation */
      iupAttribSetStr(ih, "RESIZE", iupAttribGet(ih, "_IUPGTK_FS_RESIZE"));
      iupAttribSetStr(ih, "BORDER", iupAttribGet(ih, "_IUPGTK_FS_BORDER"));

      if (iupdrvIsVisible(ih))
        gtk_window_unfullscreen((GtkWindow*)ih->handle);

      if (iupAttribGetInt(ih, "_IUPGTK_FS_WIDTH") > 0)
      {
        ih->currentwidth = iupAttribGetInt(ih, "_IUPGTK_FS_WIDTH");
        ih->currentheight = iupAttribGetInt(ih, "_IUPGTK_FS_HEIGHT");
      }
      iupAttribSet(ih, "_IUPGTK_FS_WIDTH", NULL);
      iupAttribSet(ih, "_IUPGTK_FS_HEIGHT", NULL);

      /* remove auxiliar attributes */
      iupAttribSet(ih, "_IUPGTK_FS_MAXBOX", NULL);
      iupAttribSet(ih, "_IUPGTK_FS_MINBOX", NULL);
      iupAttribSet(ih, "_IUPGTK_FS_MENUBOX",NULL);
      iupAttribSet(ih, "_IUPGTK_FS_RESIZE", NULL);
      iupAttribSet(ih, "_IUPGTK_FS_BORDER", NULL);
      iupAttribSet(ih, "_IUPGTK_FS_TITLE",  NULL);
    }
  }
  return 1;
}

static int gtkDialogSetTopMostAttrib(Ihandle* ih, const char* value)
{
  if (iupStrBoolean(value))
    gtk_window_set_keep_above((GtkWindow*)ih->handle, TRUE);
  else
    gtk_window_set_keep_above((GtkWindow*)ih->handle, FALSE);
  return 1;
}

static int gtkDialogSetTaskBarButtonAttrib(Ihandle* ih, const char* value)
{
  gtk_window_set_skip_taskbar_hint((GtkWindow*)ih->handle, iupStrEqualNoCase(value, "HIDE"));
  return 1;
}

static int gtkDialogSetOpacityAttrib(Ihandle* ih, const char* value)
{
  int opacity;
  if (!iupStrToInt(value, &opacity))
    return 0;

#if GTK_CHECK_VERSION(3, 8, 0)
  gtk_widget_set_opacity(ih->handle, (double)opacity/255.0);
#else
  gtk_window_set_opacity((GtkWindow*)ih->handle, (double)opacity/255.0);
#endif
  return 1;
}

#if GTK_CHECK_VERSION(3, 0, 0)
static gboolean gtkDialogOpacityImageDraw(GtkWidget* widget, cairo_t* cr, Ihandle* ih)
{
  GdkPixbuf* pixbuf = (GdkPixbuf*)iupAttribGet(ih, "_IUPGTK_OPACITY_IMAGE");
  if (pixbuf)
  {
    gdk_cairo_set_source_pixbuf(cr, pixbuf, 0, 0);
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    cairo_paint(cr);
  }

  (void)widget;
  return FALSE;
}
#else
static gboolean gtkDialogOpacityImageExpose(GtkWidget* widget, GdkEventExpose* evt, Ihandle* ih)
{
  GdkPixbuf* pixbuf = (GdkPixbuf*)iupAttribGet(ih, "_IUPGTK_OPACITY_IMAGE");
  if (pixbuf)
  {
    cairo_t* cr = gdk_cairo_create(gtk_widget_get_window(widget));
    gdk_cairo_region(cr, evt->region);
    cairo_clip(cr);
    gdk_cairo_set_source_pixbuf(cr, pixbuf, 0, 0);
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    cairo_paint(cr);
    cairo_destroy(cr);
  }

  return FALSE;
}
#endif

static int gtkDialogSetOpacityImageAttrib(Ihandle* ih, const char* value)
{
  GdkPixbuf* pixbuf;

  if (!value)
  {
    iupAttribSet(ih, "_IUPGTK_OPACITY_IMAGE", NULL);
    gtk_widget_queue_draw(ih->handle);
    return 0;
  }

  pixbuf = iupImageGetImage(value, ih, 0, NULL);
  if (!pixbuf)
    return 0;

  iupAttribSet(ih, "_IUPGTK_OPACITY_IMAGE", (char*)pixbuf);

  if (!iupAttribGet(ih, "_IUPGTK_OPACITY_DRAW_HANDLER"))
  {
#if GTK_CHECK_VERSION(3, 0, 0)
    gulong handler_id = g_signal_connect(G_OBJECT(ih->handle), "draw", G_CALLBACK(gtkDialogOpacityImageDraw), ih);
#else
    gulong handler_id = g_signal_connect(G_OBJECT(ih->handle), "expose-event", G_CALLBACK(gtkDialogOpacityImageExpose), ih);
#endif
    iupAttribSet(ih, "_IUPGTK_OPACITY_DRAW_HANDLER", (char*)(uintptr_t)handler_id);
    gtk_widget_set_app_paintable(ih->handle, TRUE);
  }

  gtk_widget_queue_draw(ih->handle);
  return 1;
}

static int gtkDialogSetShapeImageAttrib(Ihandle* ih, const char* value)
{
  GdkPixbuf* pixbuf = iupImageGetImage(value, ih, 0, NULL);
  if (pixbuf)
  {
#if GTK_CHECK_VERSION(3, 0, 0)
    GdkWindow* window = iupgtkGetWindow(ih->handle);
    if (window)
    {
      cairo_region_t* shape;

      cairo_surface_t* surface = gdk_cairo_surface_create_from_pixbuf(pixbuf, 0, window);

      shape = gdk_cairo_region_create_from_surface(surface);
      cairo_surface_destroy(surface);

      gtk_widget_shape_combine_region(ih->handle, shape);
      cairo_region_destroy(shape);
    }
#else
    GdkBitmap* mask = NULL;
    gdk_pixbuf_render_pixmap_and_mask(pixbuf, NULL, &mask, 255);
    if (mask)
    {
      gtk_widget_shape_combine_mask(ih->handle, mask, 0, 0);
      g_object_unref(mask);
    }
#endif
    return 1;
  }
  return 0;
}

static int gtkDialogSetIconAttrib(Ihandle* ih, const char* value)
{
  if (!value)
    gtk_window_set_icon((GtkWindow*)ih->handle, NULL);
  else
  {
    GdkPixbuf* icon = (GdkPixbuf*)iupImageGetIcon(value);
    if (icon)
      gtk_window_set_icon((GtkWindow*)ih->handle, icon);
  }
  return 1;
}

#if GTK_CHECK_VERSION(3, 0, 0)
static gboolean gtkDialogBackgroundDraw(GtkWidget* widget, cairo_t* cr, Ihandle* ih)
{
  GdkPixbuf* pixbuf = (GdkPixbuf*)iupAttribGet(ih, "_IUPGTK_BACKGROUND_IMAGE");
  if (pixbuf)
  {
    cairo_surface_t* surface = gdk_cairo_surface_create_from_pixbuf(pixbuf, 0, gtk_widget_get_window(widget));

    cairo_set_source_surface(cr, surface, 0, 0);

    if (iupAttribGetBoolean(ih, "BACKIMAGEZOOM"))
    {
      int img_w = gdk_pixbuf_get_width(pixbuf);
      int img_h = gdk_pixbuf_get_height(pixbuf);
      GtkAllocation allocation;
      cairo_matrix_t matrix;
      gtk_widget_get_allocation(widget, &allocation);
      cairo_matrix_init_scale(&matrix, (double)img_w / allocation.width, (double)img_h / allocation.height);
      cairo_pattern_set_matrix(cairo_get_source(cr), &matrix);
    }
    else
      cairo_pattern_set_extend(cairo_get_source(cr), CAIRO_EXTEND_REPEAT);

    cairo_paint(cr);

    cairo_surface_destroy(surface);
  }

  return FALSE;
}
#endif

static int gtkDialogSetBackgroundAttrib(Ihandle* ih, const char* value)
{
  unsigned char r, g, b;
  if (iupStrToRGB(value, &r, &g, &b))
  {
#if GTK_CHECK_VERSION(3, 0, 0)
    iupgtkSetBgColor(ih->handle, r, g, b);

    if (iupAttribGet(ih, "_IUPGTK_BACKGROUND_IMAGE"))
    {
      GtkWidget* viewport = gtk_bin_get_child((GtkBin*)ih->handle);
      gulong handler_id = (gulong)(uintptr_t)iupAttribGet(ih, "_IUPGTK_BG_DRAW_HANDLER");
      if (handler_id)
        g_signal_handler_disconnect(G_OBJECT(viewport), handler_id);

      iupAttribSet(ih, "_IUPGTK_BACKGROUND_IMAGE", NULL);
      iupAttribSet(ih, "_IUPGTK_BG_DRAW_HANDLER", NULL);
    }
#else
    {
      GtkWidget* viewport = gtk_bin_get_child((GtkBin*)ih->handle);

      gtk_widget_set_style(viewport, NULL);

      iupgtkSetBgColor(ih->handle, r, g, b);
      iupgtkSetBgColor((InativeHandle*)viewport, r, g, b);

      iupAttribSet(ih, "_IUPGTK_BACKGROUND_IMAGE", NULL);
    }
#endif
    return 1;
  }
  else
  {
    GdkPixbuf* pixbuf = iupImageGetImage(value, ih, 0, NULL);
    if (pixbuf)
    {
#if GTK_CHECK_VERSION(3, 0, 0)
      GtkWidget* viewport = gtk_bin_get_child((GtkBin*)ih->handle);
      gulong handler_id;

      iupAttribSet(ih, "_IUPGTK_BACKGROUND_IMAGE", (char*)pixbuf);

      handler_id = (gulong)(uintptr_t)iupAttribGet(ih, "_IUPGTK_BG_DRAW_HANDLER");
      if (!handler_id)
      {
        handler_id = g_signal_connect(G_OBJECT(viewport), "draw", G_CALLBACK(gtkDialogBackgroundDraw), ih);
        iupAttribSet(ih, "_IUPGTK_BG_DRAW_HANDLER", (char*)(uintptr_t)handler_id);
      }

      gtk_widget_queue_draw(viewport);
#else
      GtkWidget* viewport = gtk_bin_get_child((GtkBin*)ih->handle);
      GdkPixmap* pixmap;
      GtkStyle* style = gtk_style_copy(gtk_widget_get_style(viewport));

      if (iupAttribGetBoolean(ih, "BACKIMAGEZOOM"))
      {
        GdkPixbuf* scaled;
        scaled = gdk_pixbuf_scale_simple(pixbuf, ih->currentwidth, ih->currentheight, GDK_INTERP_BILINEAR);
        gdk_pixbuf_render_pixmap_and_mask(scaled, &pixmap, NULL, 255);
        g_object_unref(scaled);
      }
      else
        gdk_pixbuf_render_pixmap_and_mask(pixbuf, &pixmap, NULL, 255);

      style->bg_pixmap[GTK_STATE_NORMAL] = pixmap;
      gtk_widget_set_style(viewport, style);

      iupAttribSet(ih, "_IUPGTK_BACKGROUND_IMAGE", (char*)pixbuf);
#endif
      return 1;
    }
  }

  return 0;
}

static int gtkDialogSetMenuBarKeyAttrib(Ihandle* ih, const char* value)
{
  GtkSettings* settings = gtk_widget_get_settings(ih->handle);
  if (settings)
    g_object_set(settings, "gtk-menu-bar-accel", (!value || iupStrBoolean(value)) ? "F10" : "", NULL);
  return 1;
}

static int gtkDialogSetHideTitleBarAttrib(Ihandle* ih, const char* value)
{
  if (iupdrvIsVisible(ih))
  {
    iupAttribSet(ih, "_IUPGTK_OLD_WIDTH", NULL);
    iupAttribSet(ih, "_IUPGTK_OLD_HEIGHT", NULL);
  }
  gtk_window_set_decorated(GTK_WINDOW(ih->handle), !iupStrBoolean(value));
  return 1;
}

static int gtkDialogSetBackImageZoomAttrib(Ihandle* ih, const char* value)
{
  (void)value;
#if GTK_CHECK_VERSION(3, 0, 0)
  if (iupAttribGet(ih, "_IUPGTK_BACKGROUND_IMAGE"))
  {
    GtkWidget* viewport = gtk_bin_get_child((GtkBin*)ih->handle);
    gtk_widget_queue_draw(viewport);
  }
#endif
  return 1;
}

static int gtkDialogSetBringFrontAttrib(Ihandle* ih, const char* value)
{
  if (iupStrBoolean(value))
    gtk_window_present(GTK_WINDOW(ih->handle));
  return 0;
}

/****************************************************************************************************************/

IUP_SDK_API void iupdrvDialogInitClass(Iclass* ic)
{
  /* Driver Dependent Class methods */
  ic->Map = gtkDialogMapMethod;
  ic->UnMap = gtkDialogUnMapMethod;
  ic->LayoutUpdate = gtkDialogLayoutUpdateMethod;
  ic->GetInnerNativeContainerHandle = gtkDialogGetInnerNativeContainerHandleMethod;
  ic->SetChildrenPosition = gtkDialogSetChildrenPositionMethod;


  /* Driver Dependent Attribute functions */
  iupClassRegisterAttribute(ic, iupgtkGetNativeWindowHandleName(), iupgtkGetNativeWindowHandleAttrib, NULL, NULL, NULL, IUPAF_NO_INHERIT|IUPAF_NO_STRING);

  /* Visual */
  iupClassRegisterAttribute(ic, "BGCOLOR", NULL, iupdrvBaseSetBgColorAttrib, "DLGBGCOLOR", NULL, IUPAF_DEFAULT);

  /* Base Container */
  iupClassRegisterAttribute(ic, "CLIENTSIZE", gtkDialogGetClientSizeAttrib, iupDialogSetClientSizeAttrib, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_SAVE | IUPAF_NO_DEFAULTVALUE | IUPAF_NO_INHERIT);  /* dialog is the only not read-only */
  iupClassRegisterAttribute(ic, "CLIENTOFFSET", gtkDialogGetClientOffsetAttrib, NULL, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_DEFAULTVALUE | IUPAF_READONLY | IUPAF_NO_INHERIT);

  /* Special */
  iupClassRegisterAttribute(ic, "TITLE", NULL, gtkDialogSetTitleAttrib, NULL, NULL, IUPAF_NO_DEFAULTVALUE|IUPAF_NO_INHERIT);

  /* IupDialog only */
  iupClassRegisterAttribute(ic, "BACKGROUND", NULL, gtkDialogSetBackgroundAttrib, IUPAF_SAMEASSYSTEM, "DLGBGCOLOR", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "BACKIMAGEZOOM", NULL, gtkDialogSetBackImageZoomAttrib, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ICON", NULL, gtkDialogSetIconAttrib, NULL, NULL, IUPAF_IHANDLENAME|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FULLSCREEN", NULL, gtkDialogSetFullScreenAttrib, NULL, NULL, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "MINSIZE", NULL, gtkDialogSetMinSizeAttrib, IUPAF_SAMEASSYSTEM, "1x1", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "MAXSIZE", NULL, gtkDialogSetMaxSizeAttrib, IUPAF_SAMEASSYSTEM, "65535x65535", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "RESIZEINC", NULL, gtkDialogSetResizeIncAttrib, NULL, NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SAVEUNDER", NULL, NULL, NULL, NULL, IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);  /* saveunder not supported in GTK */

  iupClassRegisterAttribute(ic, "ACTIVEWINDOW", gtkDialogGetActiveWindowAttrib, NULL, NULL, NULL, IUPAF_READONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TOPMOST", NULL, gtkDialogSetTopMostAttrib, NULL, NULL, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "DIALOGHINT", NULL, NULL, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TASKBARBUTTON", NULL, gtkDialogSetTaskBarButtonAttrib, IUPAF_SAMEASSYSTEM, NULL, IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "OPACITY", NULL, gtkDialogSetOpacityAttrib, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "OPACITYIMAGE", NULL, gtkDialogSetOpacityImageAttrib, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SHAPEIMAGE", NULL, gtkDialogSetShapeImageAttrib, NULL, NULL, IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "CUSTOMFRAME", NULL, NULL, IUPAF_SAMEASSYSTEM, NULL, IUPAF_DEFAULT);

  iupClassRegisterAttribute(ic, "HIDETITLEBAR", NULL, gtkDialogSetHideTitleBarAttrib, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "MENUBARKEY", NULL, gtkDialogSetMenuBarKeyAttrib, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "BRINGFRONT", NULL, gtkDialogSetBringFrontAttrib, NULL, NULL, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);

  /* Not Supported */
  iupClassRegisterAttribute(ic, "COMPOSITED", NULL, NULL, NULL, NULL, IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CONTROL", NULL, NULL, NULL, NULL, IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "HELPBUTTON", NULL, NULL, NULL, NULL, IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TOOLBOX", NULL, NULL, NULL, NULL, IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
}
