/** \file
 * \brief Canvas Control
 *
 * See Copyright Notice in "iup.h"
 */

#include <gtk/gtk.h>

#ifdef GDK_WINDOWING_X11
#include <gdk/gdkx.h>
#if !GTK_CHECK_VERSION(3, 0, 0)
#define GDK_IS_X11_WINDOW(w) TRUE
#endif
#endif

#ifdef GDK_WINDOWING_WAYLAND
#include <gdk/gdkwayland.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <memory.h>
#include <stdarg.h>
#include <limits.h>
#include <math.h>

#include "iup.h"
#include "iupcbs.h"

#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_drv.h"
#include "iup_drvinfo.h"
#include "iup_canvas.h"
#include "iup_key.h"

#include "iupgtk_drv.h"

#ifdef GDK_WINDOWING_WAYLAND
#include "iupunix_wlpointer.h"
#endif

#if defined(GDK_WINDOWING_X11) && defined(IUPX11_USE_DLOPEN)
#include "iupunix_x11.h"
#endif


static void gtkCanvasUpdateChildLayout(Ihandle* ih)
{
  GtkContainer* sb_win = (GtkContainer*)iupAttribGet(ih, "_IUP_EXTRAPARENT");
  GtkWidget* sb_horiz = (GtkWidget*)iupAttribGet(ih, "_IUPGTK_SBHORIZ");
  GtkWidget* sb_vert = (GtkWidget*)iupAttribGet(ih, "_IUPGTK_SBVERT");
  int sb_vert_width=0, sb_horiz_height=0;
  int width = ih->currentwidth;
  int height = ih->currentheight;
  int border = iupAttribGetInt(ih, "_IUPGTK_BORDER");

  if (sb_vert && iupgtkIsVisible(sb_vert))
    sb_vert_width = iupdrvGetScrollbarSize();
  if (sb_horiz && iupgtkIsVisible(sb_horiz))
    sb_horiz_height = iupdrvGetScrollbarSize();

  if (sb_vert_width)
    iupgtkSetPosSize(sb_win, sb_vert, width-sb_vert_width-border, border, sb_vert_width, height-sb_horiz_height-2*border);
  if (sb_horiz_height)
    iupgtkSetPosSize(sb_win, sb_horiz, border, height-sb_horiz_height-border, width-sb_vert_width-2*border, sb_horiz_height);

  iupgtkSetPosSize(sb_win, ih->handle, border, border, width-sb_vert_width-2*border, height-sb_horiz_height-2*border);
}

static gboolean gtkCanvasDeferredChildLayout(gpointer data)
{
  Ihandle* ih = (Ihandle*)data;
  iupAttribSet(ih, "_IUPGTK_SB_LAYOUT_ID", NULL);
  gtkCanvasUpdateChildLayout(ih);
  return FALSE;
}

static void gtkCanvasScrollbarToggled(Ihandle* ih)
{
  if (ih->data->inside_resize)
  {
    if (!iupAttribGet(ih, "_IUPGTK_SB_LAYOUT_ID"))
      iupAttribSetInt(ih, "_IUPGTK_SB_LAYOUT_ID", (int)g_idle_add(gtkCanvasDeferredChildLayout, ih));
  }
  else
    gtkCanvasUpdateChildLayout(ih);
}

static int gtkCanvasScroll2Iup(GtkScrollType scroll, int vert)
{
  switch(scroll)
  {
    case GTK_SCROLL_STEP_UP:
      return IUP_SBUP;
    case GTK_SCROLL_STEP_DOWN:
      return IUP_SBDN;
    case GTK_SCROLL_PAGE_UP:
      return IUP_SBPGUP;
    case GTK_SCROLL_PAGE_DOWN:
      return IUP_SBPGDN;
    case GTK_SCROLL_STEP_LEFT:
      return IUP_SBLEFT;
    case GTK_SCROLL_STEP_RIGHT:
      return IUP_SBRIGHT;
    case GTK_SCROLL_PAGE_LEFT:
      return IUP_SBPGLEFT;
    case GTK_SCROLL_PAGE_RIGHT:
      return IUP_SBPGRIGHT;
    case GTK_SCROLL_STEP_BACKWARD:
      return vert? IUP_SBUP: IUP_SBLEFT;
    case GTK_SCROLL_STEP_FORWARD:
      return vert? IUP_SBDN: IUP_SBRIGHT;
    case GTK_SCROLL_PAGE_BACKWARD:
      return vert? IUP_SBPGUP: IUP_SBPGLEFT;
    case GTK_SCROLL_PAGE_FORWARD:
      return vert? IUP_SBPGDN: IUP_SBPGRIGHT;
    case GTK_SCROLL_JUMP:
    case GTK_SCROLL_START:
    case GTK_SCROLL_END:
      return vert? IUP_SBPOSV: IUP_SBPOSH;
    case GTK_SCROLL_NONE:
      return -1;
  }

  /* No IUP_SBDRAGV or IUP_SBDRAGH support in GTK */

  return -1;
}

static gboolean gtkCanvasScrollHorizChangeValue(GtkRange* range, GtkScrollType scroll, double value, Ihandle* ih)
{
  int op = gtkCanvasScroll2Iup(scroll, 0);
  iupAttribSetInt(ih, "_IUPGTK_SBOP", op);
  (void)range;
  (void)value;
  return FALSE;
}

static void gtkCanvasAdjustHorizValueChanged(GtkAdjustment* adjustment, Ihandle* ih)
{
  double posx, posy, xmin, xmax, dx;
  IFniff scroll_cb;

  posx = gtk_adjustment_get_value(adjustment);
  if (ih->data->posx==posx)
    return;

  xmin = iupAttribGetDouble(ih, "XMIN");
  xmax = iupAttribGetDouble(ih, "XMAX");
  dx = iupAttribGetDouble(ih, "DX");
  if (posx < xmin) posx = xmin;
  if (posx > xmax-dx) posx = xmax-dx;
  ih->data->posx = posx;

  posy = ih->data->posy;

  if (iupAttribGet(ih, "_IUPGTK_SETSBPOS"))
    return;

  scroll_cb = (IFniff)IupGetCallback(ih,"SCROLL_CB");
  if (scroll_cb)
  {
    int op = IUP_SBPOSH;
    char* sbop = iupAttribGet(ih, "_IUPGTK_SBOP");
    if (sbop) iupStrToInt(sbop, &op);
    if (op == -1)
      return;

    scroll_cb(ih, op, (float)posx, (float)posy);

    iupAttribSet(ih, "_IUPGTK_SBOP", NULL);
  }
  else
  {
    IFn cb = (IFn)IupGetCallback(ih,"ACTION");
    if (cb)
    {
      /* REDRAW Now (since 3.24) - to allow a full native redraw process */
      iupdrvRedrawNow(ih);
    }
  }
}

static gboolean gtkCanvasScrollVertChangeValue(GtkRange* range, GtkScrollType scroll, double value, Ihandle* ih)
{
  int op = gtkCanvasScroll2Iup(scroll, 1);
  iupAttribSetInt(ih, "_IUPGTK_SBOP", op);
  (void)range;
  (void)value;
  return FALSE;
}

static void gtkCanvasAdjustVertValueChanged(GtkAdjustment* adjustment, Ihandle* ih)
{
  double posx, posy, ymin, ymax, dy;
  IFniff scroll_cb;

  posy = gtk_adjustment_get_value(adjustment);
  if (ih->data->posy==posy)
    return;

  ymin = iupAttribGetDouble(ih, "YMIN");
  ymax = iupAttribGetDouble(ih, "YMAX");
  dy = iupAttribGetDouble(ih, "DY");

  if (posy < ymin) posy = ymin;
  if (posy > ymax-dy) posy = ymax-dy;
  ih->data->posy = posy;

  posx = ih->data->posx;

  if (iupAttribGet(ih, "_IUPGTK_SETSBPOS"))
    return;

  scroll_cb = (IFniff)IupGetCallback(ih,"SCROLL_CB");
  if (scroll_cb)
  {
    int op = IUP_SBPOSV;
    char* sbop = iupAttribGet(ih, "_IUPGTK_SBOP");
    if (sbop) iupStrToInt(sbop, &op);
    if (op == -1)
      return;

    scroll_cb(ih, op, (float)posx, (float)posy);

    iupAttribSet(ih, "_IUPGTK_SBOP", NULL);
  }
  else
  {
    IFn cb = (IFn)IupGetCallback(ih,"ACTION");
    if (cb)
    {
      /* REDRAW Now (since 3.24) - to allow a full native redraw process */
      iupdrvRedrawNow(ih);
    }
  }
}

static void gtkCanvasWheel(Ihandle* ih, int horizontal, double delta, int x, int y, guint state)
{
  IFnfiis wcb = (IFnfiis)IupGetCallback(ih, horizontal ? "HWHEEL_CB" : "WHEEL_CB");

  if (wcb)
  {
    char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
    iupgtkButtonKeySetStatus(state, delta > 0 ? 4 : 5, status, 0);
    wcb(ih, (float)delta, x, y, status);
  }
  else
  {
    IFniff scb = (IFniff)IupGetCallback(ih, "SCROLL_CB");
    int op;

    if (!horizontal)
    {
      double posy = ih->data->posy;
      posy -= delta*iupAttribGetDouble(ih, "DY")/10.0;
      IupSetDouble(ih, "POSY", posy);
      op = delta > 0 ? IUP_SBUP : IUP_SBDN;
    }
    else
    {
      double posx = ih->data->posx;
      posx -= delta*iupAttribGetDouble(ih, "DX")/10.0;
      IupSetDouble(ih, "POSX", posx);
      op = delta > 0 ? IUP_SBLEFT : IUP_SBRIGHT;
    }

    if (scb)
      scb(ih, op, (float)ih->data->posx, (float)ih->data->posy);
  }
}

static gboolean gtkCanvasScrollEvent(GtkWidget* widget, GdkEventScroll* evt, Ihandle* ih)
{
  /* occurs only for the mouse wheel. Not related to the scrollbars */
  if (iupAttribGetBoolean(ih, "WHEELDROPFOCUS"))
  {
    Ihandle* ih_focus = IupGetFocus();
    if (iupObjectCheck(ih_focus))
      iupAttribSetClassObject(ih_focus, "SHOWDROPDOWN", "NO");
  }

  switch (evt->direction)
  {
  case GDK_SCROLL_UP:
    gtkCanvasWheel(ih, 0, 1, (int)evt->x, (int)evt->y, evt->state);
    break;
  case GDK_SCROLL_DOWN:
    gtkCanvasWheel(ih, 0, -1, (int)evt->x, (int)evt->y, evt->state);
    break;
  case GDK_SCROLL_LEFT:
    gtkCanvasWheel(ih, 1, 1, (int)evt->x, (int)evt->y, evt->state);
    break;
  case GDK_SCROLL_RIGHT:
    gtkCanvasWheel(ih, 1, -1, (int)evt->x, (int)evt->y, evt->state);
    break;
#if GTK_CHECK_VERSION(3, 4, 0)
  case GDK_SCROLL_SMOOTH:
    {
      gdouble dx = 0, dy = 0;
      gdk_event_get_scroll_deltas((GdkEvent*)evt, &dx, &dy);
      if (dy != 0)
        gtkCanvasWheel(ih, 0, -dy, (int)evt->x, (int)evt->y, evt->state);
      if (dx != 0 && iupObjectCheck(ih))
        gtkCanvasWheel(ih, 1, -dx, (int)evt->x, (int)evt->y, evt->state);
    }
    break;
#endif
  default:
    break;
  }
  (void)widget;
  return TRUE;
}

static gboolean gtkCanvasButtonEvent(GtkWidget* widget, GdkEventButton* evt, Ihandle* ih)
{
  /* canvas returns TRUE so start the drag ourselves; skip the grab, it conflicts with the drag */
  int dragsource = iupAttribGetBoolean(ih, "DRAGSOURCE");

  if (evt->type == GDK_BUTTON_PRESS)
  {
    if (dragsource && evt->button == 1)
    {
      iupAttribSetInt(ih, "_IUPGTK_DRAGX", (int)evt->x);
      iupAttribSetInt(ih, "_IUPGTK_DRAGY", (int)evt->y);
      iupAttribSet(ih, "_IUPGTK_DRAGPRESSED", "1");
    }
    else
      gtk_grab_add(widget);

    /* Force focus on canvas click */
    if (iupAttribGetBoolean(ih, "CANFOCUS"))
      gtk_widget_grab_focus(ih->handle);
  }
  else  /* GDK_BUTTON_RELEASE */
  {
    if (dragsource)
      iupAttribSet(ih, "_IUPGTK_DRAGPRESSED", NULL);
    else
      gtk_grab_remove(widget);
  }

  iupgtkButtonEvent(widget, evt, ih);

  return TRUE; /* stop other handlers from being invoked */
}

static void gtkCanvasRelMotion(Ihandle* ih, double dx, double dy)
{
  IFndds cb = (IFndds)IupGetCallback(ih, "RELMOTION_CB");
  if (cb)
  {
    char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
    GdkModifierType mask = 0;
    GdkWindow* window = gtk_widget_get_window(ih->handle);
    if (window)
      iupgtkWindowGetPointer(window, NULL, NULL, &mask);
    iupgtkButtonKeySetStatus(mask, 0, status, 0);
    if (cb(ih, dx, dy, status) == IUP_CLOSE)
      IupExitLoop();
  }
}

#ifdef GDK_WINDOWING_X11
static void gtkCanvasX11WarpCenter(Ihandle* ih, int* cx, int* cy)
{
  GtkAllocation allocation;
  GdkWindow* window = gtk_widget_get_window(ih->handle);
  gtk_widget_get_allocation(ih->handle, &allocation);
  *cx = allocation.width / 2;
  *cy = allocation.height / 2;
  XWarpPointer(GDK_WINDOW_XDISPLAY(window), None, GDK_WINDOW_XID(window), 0, 0, 0, 0, *cx, *cy);
}
#endif

static gboolean gtkCanvasMotionNotifyEvent(GtkWidget* widget, GdkEventMotion* evt, Ihandle* ih)
{
#ifdef GDK_WINDOWING_X11
  if (iupStrEqual(iupAttribGet(ih, "_IUPGTK_PGRAB_X11"), "LOCK"))
  {
    GtkAllocation allocation;
    double dx, dy;
    int cx, cy;
    gtk_widget_get_allocation(ih->handle, &allocation);
    dx = evt->x - allocation.width / 2;
    dy = evt->y - allocation.height / 2;
    if (dx != 0 || dy != 0)
    {
      gtkCanvasRelMotion(ih, dx, dy);
      if (iupObjectCheck(ih) && iupAttribGet(ih, "_IUPGTK_PGRAB_X11"))
        gtkCanvasX11WarpCenter(ih, &cx, &cy);
    }
    return FALSE;
  }
#endif

  iupgtkMotionNotifyEvent(widget, evt, ih);

  if ((evt->state & GDK_BUTTON1_MASK) && iupAttribGet(ih, "_IUPGTK_DRAGPRESSED"))
  {
    int x0 = iupAttribGetInt(ih, "_IUPGTK_DRAGX");
    int y0 = iupAttribGetInt(ih, "_IUPGTK_DRAGY");
    if (gtk_drag_check_threshold(widget, x0, y0, (int)evt->x, (int)evt->y))
    {
      GtkTargetList* targetlist = (GtkTargetList*)iupAttribGet(ih, "_IUPGTK_DRAG_TARGETLIST");
      iupAttribSet(ih, "_IUPGTK_DRAGPRESSED", NULL);
      if (targetlist)
      {
        GdkDragAction actions = iupAttribGetBoolean(ih, "DRAGSOURCEMOVE")? GDK_ACTION_MOVE|GDK_ACTION_COPY: GDK_ACTION_COPY;
#if GTK_CHECK_VERSION(3, 10, 0)
        gtk_drag_begin_with_coordinates(widget, targetlist, actions, 1, (GdkEvent*)evt, (int)evt->x, (int)evt->y);
#else
        gtk_drag_begin(widget, targetlist, actions, 1, (GdkEvent*)evt);
#endif
      }
    }
  }

  return TRUE; /* stop other handlers from being invoked */
}

gboolean gtkCanvasFocusOutEvent(GtkWidget* widget, GdkEventFocus* evt, Ihandle* ih)
{
  if (widget == gtk_grab_get_current())
    gtk_grab_remove(widget);

  return iupgtkFocusInOutEvent(widget, evt, ih);
}

static int gtkCanvasSetBgColorAttrib(Ihandle* ih, const char* value);

#if GTK_CHECK_VERSION(3, 0, 0)
static gboolean gtkCanvasDraw(GtkWidget* widget, cairo_t* cr, Ihandle* ih)
#else
static gboolean gtkCanvasExposeEvent(GtkWidget* widget, GdkEventExpose* evt, Ihandle* ih)
#endif
{
  IFn cb = (IFn)IupGetCallback(ih,"ACTION");

#if GTK_CHECK_VERSION(3, 0, 0)
  if (iupAttribGet(ih, "_IUPGL_COMPOSITE"))
  {
    unsigned char* px;
    int pw, ph;

    iupAttribSet(ih, "_IUPGL_IN_DRAW", "1");
    if (cb && !(ih->data->inside_resize))
      cb(ih);
    iupAttribSet(ih, "_IUPGL_IN_DRAW", NULL);

    px = (unsigned char*)iupAttribGet(ih, "_IUPGL_COMPOSITE_PIXELS");
    pw = iupAttribGetInt(ih, "_IUPGL_COMPOSITE_W");
    ph = iupAttribGetInt(ih, "_IUPGL_COMPOSITE_H");
    if (px && pw > 0 && ph > 0)
    {
      cairo_surface_t* s = cairo_image_surface_create_for_data(px, CAIRO_FORMAT_ARGB32, pw, ph, cairo_format_stride_for_width(CAIRO_FORMAT_ARGB32, pw));
      cairo_save(cr);
      cairo_set_source_surface(cr, s, 0, 0);
      cairo_paint(cr);
      cairo_restore(cr);
      cairo_surface_destroy(s);
    }
    (void)widget;
    return FALSE;
  }

  /* a buffer painted outside ACTION (SCROLL_CB) is reused until the next ACTION */
  if (iupAttribGet(ih, "_IUPGTK3_BUFFER_DIRTY"))
  {
    cairo_surface_t* buffer = (cairo_surface_t*)iupAttribGet(ih, "_IUPGTK3_CANVAS_BUFFER");

    if (buffer)
    {
      GdkRectangle rect;
      gdk_cairo_get_clip_rectangle(cr, &rect);

      double scale_x = 1, scale_y = 1;
      int buf_w, buf_h;

      cairo_surface_get_device_scale(buffer, &scale_x, &scale_y);
      buf_w = iupRound(cairo_image_surface_get_width(buffer) / scale_x);
      buf_h = iupRound(cairo_image_surface_get_height(buffer) / scale_y);

      if (buf_w == rect.width && buf_h == rect.height)
      {
        cairo_set_source_surface(cr, buffer, 0, 0);
        cairo_paint(cr);
        return TRUE;
      }
    }
  }
#else
  if (iupAttribGet(ih, "_IUPGL_COMPOSITE"))
  {
    unsigned char* px;
    int pw, ph;
    cairo_t* cr = gdk_cairo_create(evt->window);

    iupAttribSet(ih, "_IUPGL_IN_DRAW", "1");
    if (cb && !(ih->data->inside_resize))
      cb(ih);
    iupAttribSet(ih, "_IUPGL_IN_DRAW", NULL);

    px = (unsigned char*)iupAttribGet(ih, "_IUPGL_COMPOSITE_PIXELS");
    pw = iupAttribGetInt(ih, "_IUPGL_COMPOSITE_W");
    ph = iupAttribGetInt(ih, "_IUPGL_COMPOSITE_H");
    if (px && pw > 0 && ph > 0)
    {
      cairo_surface_t* s = cairo_image_surface_create_for_data(px, CAIRO_FORMAT_ARGB32, pw, ph, cairo_format_stride_for_width(CAIRO_FORMAT_ARGB32, pw));
      cairo_set_source_surface(cr, s, 0, 0);
      cairo_paint(cr);
      cairo_surface_destroy(s);
    }
    cairo_destroy(cr);
    (void)widget;
    return FALSE;
  }
#endif

  if (cb && !(ih->data->inside_resize))
  {
    /* IMPORTANT: this will not fully work at the first time because the GTK internal double buffer already started.
                  On the first time, the canvas will be configured correctly but after calling the application callback,
                  GTK will overwrite its contents with the BGCOLOR. */
    if (!iupAttribGet(ih, "_IUPGTK_NO_BGCOLOR"))
      gtkCanvasSetBgColorAttrib(ih, iupAttribGetStr(ih, "BGCOLOR"));  /* reset to update window attributes */

#if GTK_CHECK_VERSION(3, 0, 0)
    {
      GdkRectangle rect;
      GdkEvent* event = gtk_get_current_event();

      if (event && event->type == GDK_EXPOSE && event->expose.region &&
          event->expose.window == gtk_widget_get_window(widget) &&
          gdk_window_has_native(event->expose.window))
      {
        cairo_region_get_extents(event->expose.region, &rect);
        gdk_cairo_region(cr, event->expose.region);
        cairo_clip(cr);
      }
      else
        gdk_cairo_get_clip_rectangle(cr, &rect);

      if (event)
        gdk_event_free(event);

      iupAttribSetStrf(ih, "CLIPRECT", "%d %d %d %d", rect.x, rect.y, rect.x+rect.width-1, rect.y+rect.height-1);
      iupAttribSet(ih, "CAIRO_CR", (char*)cr);
      iupAttribSet(ih, "_IUPGTK3_BUFFER_DIRTY", NULL);
    }
#else
    iupAttribSetStrf(ih, "CLIPRECT", "%d %d %d %d", evt->area.x, evt->area.y, evt->area.x+evt->area.width-1, evt->area.y+evt->area.height-1);
#endif

    cb(ih);

    iupAttribSet(ih, "CLIPRECT", NULL);
    iupAttribSet(ih, "CAIRO_CR", NULL);
  }
#if GTK_CHECK_VERSION(3, 0, 0)
  else if (!cb)
  {
    unsigned char r = 255, g = 255, b = 255;
    char* bgcolor = IupGetAttribute(ih, "BGCOLOR");
    if (!bgcolor || !iupStrToRGB(bgcolor, &r, &g, &b))
      iupStrToRGB(IupGetGlobal("DLGBGCOLOR"), &r, &g, &b);
    cairo_set_source_rgb(cr, r/255.0, g/255.0, b/255.0);
    cairo_paint(cr);
  }
#endif

  (void)widget;
  return FALSE;
}

#if GTK_CHECK_VERSION(3, 0, 0)
static gboolean gtkCanvasBorderDraw(GtkWidget* widget, cairo_t* cr, void* user)
#else
static gboolean gtkCanvasBorderExposeEvent(GtkWidget* widget, GdkEventExpose* evt, void* user)
#endif
{
#if GTK_CHECK_VERSION(3, 0, 0)
  GtkStyleContext* context = gtk_widget_get_style_context (widget);
  GtkAllocation allocation;
  gtk_widget_get_allocation(widget, &allocation);
  gtk_style_context_save (context);
  gtk_style_context_add_class(context, GTK_STYLE_CLASS_FRAME);
  gtk_render_frame (context, cr, 0, 0, allocation.width, allocation.height);
  gtk_style_context_restore (context);
#else
  GdkWindow* window = iupgtkGetWindow(widget);
  GtkStyle* style = gtk_widget_get_style(widget);
  GtkAllocation allocation;
  gtk_widget_get_allocation(widget, &allocation);
  gtk_paint_shadow(style, window, GTK_STATE_NORMAL, GTK_SHADOW_IN,
	                  &evt->area, widget, "scrolled_window",
	                  allocation.x, allocation.y, allocation.width, allocation.height);
#endif
  (void)user;
  return FALSE;
}

static int gtkCanvasSetUpdateRectAttrib(Ihandle* ih, const char* value)
{
  int x1, y1, x2, y2;
  if (value && iupStrToRect(value, &x1, &y1, &x2, &y2))
    gtk_widget_queue_draw_area(ih->handle, x1, y1, x2 - x1 + 1, y2 - y1 + 1);
  else
    iupdrvPostRedraw(ih);
  return 0;
}

static void gtkCanvasLayoutUpdateMethod(Ihandle* ih)
{
  iupdrvBaseLayoutUpdateMethod(ih);

  /* Force GdkWindow size update when not visible,
     so when mapped before show GDK returns the correct value. */
  if (!iupdrvIsVisible(ih))
  {
    GdkWindow* window = iupgtkGetWindow(ih->handle);
    if (window)
      gdk_window_resize(window, ih->currentwidth, ih->currentheight);
  }

  gtkCanvasUpdateChildLayout(ih);
}

static void gtkCanvasSizeAllocate(GtkWidget* widget, GdkRectangle* allocation, Ihandle* ih)
{
  IFnii cb = (IFnii)IupGetCallback(ih, "RESIZE_CB");
  if (cb && !(ih->data->inside_resize))
  {
    ih->data->inside_resize = 1;  /* avoid recursion */
    cb(ih, allocation->width, allocation->height);
    ih->data->inside_resize = 0;
  }

  (void)widget;
}

static void gtkCanvasAdjustmentSetValue(Ihandle* ih, GtkAdjustment* adjustment, double value)
{
  iupAttribSet(ih, "_IUPGTK_SETSBPOS", "1");
  gtk_adjustment_set_value(adjustment, value);
  iupAttribSet(ih, "_IUPGTK_SETSBPOS", NULL);
}

static int gtkCanvasCheckScroll(double min, double max, double* page, double* pos)
{
  double old_pos = *pos;
  double range = max-min;
  if (*page > range) *page = range;
  if (*page <= 0) *page = range/10.;

  if (*pos < min) *pos = min;
  if (*pos > (max - *page)) *pos = max - *page;

  if (old_pos == *pos)
    return 0;
  else
    return 1;
}

static int gtkCanvasSetDXAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->sb & IUP_SB_HORIZ)
  {
    double xmin, xmax, linex;
    double dx;
    int value_changed;
    GtkAdjustment* sb_horiz_adjust;
    GtkWidget* sb_horiz = (GtkWidget*)iupAttribGet(ih, "_IUPGTK_SBHORIZ");
    if (!sb_horiz) return 1;

    if (!iupStrToDoubleDef(value, &dx, 0.1))
      return 1;

    iupAttribSet(ih, "SB_RESIZE", NULL);

    xmin = iupAttribGetDouble(ih, "XMIN");
    xmax = iupAttribGetDouble(ih, "XMAX");

    if (!iupAttribGet(ih,"LINEX"))
    {
      linex = dx/10;
      if (linex==0)
        linex = 1;
    }
    else
      linex = iupAttribGetDouble(ih,"LINEX");

    sb_horiz_adjust = gtk_range_get_adjustment(GTK_RANGE(sb_horiz));

    if (dx >= (xmax-xmin))
    {
      if (iupAttribGetBoolean(ih, "XAUTOHIDE"))
      {
        if (iupgtkIsVisible(sb_horiz))
        {
          if (iupdrvIsVisible(ih))
            iupAttribSet(ih, "SB_RESIZE", "YES");
          gtk_widget_hide(sb_horiz);
          gtkCanvasScrollbarToggled(ih);
        }

        iupAttribSet(ih, "XHIDDEN", "YES");
      }
      else
        gtk_widget_set_sensitive(sb_horiz, FALSE);

      ih->data->posx = xmin;
      gtkCanvasAdjustmentSetValue(ih, sb_horiz_adjust, xmin);
    }
    else
    {
      if (!iupgtkIsVisible(sb_horiz))
      {
        if (iupdrvIsVisible(ih))
          iupAttribSet(ih, "SB_RESIZE", "YES");
        gtk_widget_show(sb_horiz);
        gtkCanvasScrollbarToggled(ih);
      }
      gtk_widget_set_sensitive(sb_horiz, TRUE);

    {
      double page_size = dx;
      double dvalue = gtk_adjustment_get_value(sb_horiz_adjust);
      value_changed = gtkCanvasCheckScroll(xmin, xmax, &page_size, &dvalue);
      gtk_adjustment_configure(sb_horiz_adjust, dvalue, xmin, xmax, linex, page_size, dx);
    }
      iupAttribSet(ih, "XHIDDEN", "NO");

      if (value_changed)
      {
#if GTK_CHECK_VERSION(3, 18, 0)
        g_signal_emit_by_name(sb_horiz_adjust, "value-changed");
#else
        gtk_adjustment_value_changed(sb_horiz_adjust);
#endif
      }
    }
  }
  return 1;
}

static int gtkCanvasSetDYAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->sb & IUP_SB_VERT)
  {
    double ymin, ymax, liney;
    double dy;
    int value_changed;
    GtkAdjustment* sb_vert_adjust;
    GtkWidget* sb_vert = (GtkWidget*)iupAttribGet(ih, "_IUPGTK_SBVERT");
    if (!sb_vert) return 1;

    if (!iupStrToDoubleDef(value, &dy, 0.1))
      return 1;

    iupAttribSet(ih, "SB_RESIZE", NULL);

    ymin = iupAttribGetDouble(ih, "YMIN");
    ymax = iupAttribGetDouble(ih, "YMAX");

    if (!iupAttribGet(ih,"LINEY"))
    {
      liney = dy/10;
      if (liney==0)
        liney = 1;
    }
    else
      liney = iupAttribGetDouble(ih,"LINEY");

    sb_vert_adjust = gtk_range_get_adjustment(GTK_RANGE(sb_vert));

    if (dy >= (ymax-ymin))
    {
      if (iupAttribGetBoolean(ih, "YAUTOHIDE"))
      {
        if (iupgtkIsVisible(sb_vert))
        {
          if (iupdrvIsVisible(ih))
            iupAttribSet(ih, "SB_RESIZE", "YES");
          gtk_widget_hide(sb_vert);
          gtkCanvasScrollbarToggled(ih);
        }

        iupAttribSet(ih, "YHIDDEN", "YES");
      }
      else
        gtk_widget_set_sensitive(sb_vert, FALSE);

      ih->data->posy = ymin;
      gtkCanvasAdjustmentSetValue(ih, sb_vert_adjust, ymin);
    }
    else
    {
      if (!iupgtkIsVisible(sb_vert))
      {
        if (iupdrvIsVisible(ih))
          iupAttribSet(ih, "SB_RESIZE", "YES");
        gtk_widget_show(sb_vert);
        gtkCanvasScrollbarToggled(ih);
      }
      gtk_widget_set_sensitive(sb_vert, TRUE);

    {
      double page_size = dy;
      double dvalue = gtk_adjustment_get_value(sb_vert_adjust);
      value_changed = gtkCanvasCheckScroll(ymin, ymax, &page_size, &dvalue);
      gtk_adjustment_configure(sb_vert_adjust, dvalue, ymin, ymax, liney, page_size, dy);
    }
      iupAttribSet(ih, "YHIDDEN", "NO");

      if (value_changed)
      {
#if GTK_CHECK_VERSION(3, 18, 0)
        g_signal_emit_by_name(sb_vert_adjust, "value-changed");
#else
        gtk_adjustment_value_changed(sb_vert_adjust);
#endif
      }
    }
  }
  return 1;
}

static int gtkCanvasSetPosXAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->sb & IUP_SB_HORIZ)
  {
    double posx, xmin, xmax, dx;
    GtkAdjustment* sb_horiz_adjust;
    GtkWidget* sb_horiz = (GtkWidget*)iupAttribGet(ih, "_IUPGTK_SBHORIZ");
    if (!sb_horiz) return 1;

    if (!iupStrToDouble(value, &posx))
      return 1;

    xmin = iupAttribGetDouble(ih, "XMIN");
    xmax = iupAttribGetDouble(ih, "XMAX");
    dx = iupAttribGetDouble(ih, "DX");

    if (dx >= xmax - xmin)
      return 0;

    if (posx < xmin) posx = xmin;
    if (posx > (xmax - dx)) posx = xmax - dx;
    ih->data->posx = posx;

    sb_horiz_adjust = gtk_range_get_adjustment(GTK_RANGE(sb_horiz));
    gtkCanvasAdjustmentSetValue(ih, sb_horiz_adjust, posx);
  }
  return 1;
}

static int gtkCanvasSetPosYAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->sb & IUP_SB_VERT)
  {
    double posy, ymin, ymax, dy;
    GtkAdjustment* sb_vert_adjust;
    GtkWidget* sb_vert = (GtkWidget*)iupAttribGet(ih, "_IUPGTK_SBVERT");
    if (!sb_vert) return 1;

    if (!iupStrToDouble(value, &posy))
      return 1;

    ymin = iupAttribGetDouble(ih, "YMIN");
    ymax = iupAttribGetDouble(ih, "YMAX");
    dy = iupAttribGetDouble(ih, "DY");

    if (dy >= ymax - ymin)
      return 0;

    if (posy < ymin) posy = ymin;
    if (posy > (ymax - dy)) posy = ymax - dy;
    ih->data->posy = posy;

    sb_vert_adjust = gtk_range_get_adjustment(GTK_RANGE(sb_vert));
    gtkCanvasAdjustmentSetValue(ih, sb_vert_adjust, posy);
  }
  return 1;
}

static int gtkCanvasSetBgColorAttrib(Ihandle* ih, const char* value)
{
  GtkWidget* sb_win = (GtkWidget*)iupAttribGet(ih, "_IUP_EXTRAPARENT");

  if (!IupGetCallback(ih, "ACTION"))
  {
    unsigned char r, g, b;

    /* ignore given value, must use only from parent for the scrollbars */
    char* parent_value = iupBaseNativeParentGetBgColor(ih);

    if (iupStrToRGB(parent_value, &r, &g, &b) && iupStrBoolean(IupGetGlobal("SB_BGCOLOR")))
    {
      GtkWidget* sb;

      iupgtkSetBgColor(sb_win, r, g, b);

      sb = (GtkWidget*)iupAttribGet(ih, "_IUPGTK_SBHORIZ");
      if (sb) iupgtkSetBgColor(sb, r, g, b);
      sb = (GtkWidget*)iupAttribGet(ih, "_IUPGTK_SBVERT");
      if (sb) iupgtkSetBgColor(sb, r, g, b);
    }

#if !GTK_CHECK_VERSION(3, 14, 0)
    gtk_widget_set_double_buffered(ih->handle, TRUE);
    gtk_widget_set_double_buffered(sb_win, TRUE);
#endif

    return iupdrvBaseSetBgColorAttrib(ih, value);
  }
  else
  {
#if !GTK_CHECK_VERSION(3, 14, 0)
    /* disable automatic double buffering if not a container or an OpenGL canvas */
    if (ih->iclass->childtype != IUP_CHILDNONE && (!iupAttribGet(ih, "_IUP_GLCONTROLDATA") || IupClassMatch(ih, "glbackgroundbox")))
    {
      gtk_widget_set_double_buffered(ih->handle, TRUE);
      gtk_widget_set_double_buffered(sb_win, TRUE);
    }
    else
    {
      gtk_widget_set_double_buffered(ih->handle, FALSE);
      gtk_widget_set_double_buffered(sb_win, FALSE);

      gdk_window_set_back_pixmap(iupgtkGetWindow(ih->handle), NULL, FALSE);
    }
#endif

    iupAttribSet(ih, "_IUPGTK_NO_BGCOLOR", "1");
    return 1;
  }
}

static char* gtkCanvasGetDrawSizeAttrib(Ihandle* ih)
{
  GdkWindow* window = iupgtkGetWindow(ih->handle);
  if (window)
  {
    int w, h;
    w = gdk_window_get_width(window);
    h = gdk_window_get_height(window);
    return iupStrReturnIntInt(w, h, 'x');
  }
  else
    return NULL;
}

static char* gtkCanvasGetDrawableAttrib(Ihandle* ih)
{
  return (char*)iupgtkGetWindow(ih->handle);
}

#if GTK_CHECK_VERSION(3, 14, 0)

static void gtkCanvasFireGesture(Ihandle* ih, int gesture, int state, int x, int y, double v1, double v2)
{
  IFniiiidd cb = (IFniiiidd)IupGetCallback(ih, "GESTURE_CB");
  if (cb && cb(ih, gesture, state, x, y, v1, v2) == IUP_CLOSE)
    IupExitLoop();
}

/* GTK has no 2-finger 2D pan gesture; derive it from the zoom gesture's bounding-box center */
static void gtkCanvasZoomBegin(GtkGesture* gesture, GdkEventSequence* seq, Ihandle* ih)
{
  gdouble cx = 0, cy = 0;
  (void)seq;
  gtk_gesture_get_bounding_box_center(gesture, &cx, &cy);
  iupAttribSetDouble(ih, "_IUPGTK_GESTURE_CX0", cx);
  iupAttribSetDouble(ih, "_IUPGTK_GESTURE_CY0", cy);
  iupAttribSetDouble(ih, "_IUPGTK_GESTURE_CX", cx);
  iupAttribSetDouble(ih, "_IUPGTK_GESTURE_CY", cy);
  iupAttribSetDouble(ih, "_IUPGTK_GESTURE_SCALE", 1.0);
  gtkCanvasFireGesture(ih, IUP_GESTURE_PINCH, IUP_GESTURE_BEGIN, (int)cx, (int)cy, 1.0, 0);
  gtkCanvasFireGesture(ih, IUP_GESTURE_PAN, IUP_GESTURE_BEGIN, (int)cx, (int)cy, 0, 0);
}

static void gtkCanvasZoomUpdate(GtkGesture* gesture, GdkEventSequence* seq, Ihandle* ih)
{
  gdouble cx = 0, cy = 0;
  double scale, dx, dy;
  (void)seq;
  gtk_gesture_get_bounding_box_center(gesture, &cx, &cy);
  scale = gtk_gesture_zoom_get_scale_delta(GTK_GESTURE_ZOOM(gesture));
  dx = cx - iupAttribGetDouble(ih, "_IUPGTK_GESTURE_CX0");
  dy = cy - iupAttribGetDouble(ih, "_IUPGTK_GESTURE_CY0");
  iupAttribSetDouble(ih, "_IUPGTK_GESTURE_CX", cx);
  iupAttribSetDouble(ih, "_IUPGTK_GESTURE_CY", cy);
  iupAttribSetDouble(ih, "_IUPGTK_GESTURE_SCALE", scale);
  gtkCanvasFireGesture(ih, IUP_GESTURE_PINCH, IUP_GESTURE_CHANGED, (int)cx, (int)cy, scale, 0);
  gtkCanvasFireGesture(ih, IUP_GESTURE_PAN, IUP_GESTURE_CHANGED, (int)cx, (int)cy, dx, dy);
}

static void gtkCanvasZoomEnd(GtkGesture* gesture, GdkEventSequence* seq, Ihandle* ih)
{
  int x = (int)iupAttribGetDouble(ih, "_IUPGTK_GESTURE_CX");
  int y = (int)iupAttribGetDouble(ih, "_IUPGTK_GESTURE_CY");
  double scale = iupAttribGetDouble(ih, "_IUPGTK_GESTURE_SCALE");
  double dx = x - (int)iupAttribGetDouble(ih, "_IUPGTK_GESTURE_CX0");
  double dy = y - (int)iupAttribGetDouble(ih, "_IUPGTK_GESTURE_CY0");
  int state = gtk_gesture_is_recognized(gesture) ? IUP_GESTURE_END : IUP_GESTURE_CANCEL;
  (void)seq;
  gtkCanvasFireGesture(ih, IUP_GESTURE_PINCH, state, x, y, scale, 0);
  gtkCanvasFireGesture(ih, IUP_GESTURE_PAN, state, x, y, dx, dy);
}

static void gtkCanvasRotateBegin(GtkGesture* gesture, GdkEventSequence* seq, Ihandle* ih)
{
  gdouble cx = 0, cy = 0;
  (void)seq;
  gtk_gesture_get_bounding_box_center(gesture, &cx, &cy);
  iupAttribSetDouble(ih, "_IUPGTK_GESTURE_ANGLE", 0);
  gtkCanvasFireGesture(ih, IUP_GESTURE_ROTATE, IUP_GESTURE_BEGIN, (int)cx, (int)cy, 0, 0);
}

static void gtkCanvasRotateUpdate(GtkGesture* gesture, GdkEventSequence* seq, Ihandle* ih)
{
  gdouble cx = 0, cy = 0;
  double deg;
  (void)seq;
  gtk_gesture_get_bounding_box_center(gesture, &cx, &cy);
  deg = gtk_gesture_rotate_get_angle_delta(GTK_GESTURE_ROTATE(gesture)) * 180.0 / G_PI;
  iupAttribSetDouble(ih, "_IUPGTK_GESTURE_ANGLE", deg);
  gtkCanvasFireGesture(ih, IUP_GESTURE_ROTATE, IUP_GESTURE_CHANGED, (int)cx, (int)cy, deg, 0);
}

static void gtkCanvasRotateEnd(GtkGesture* gesture, GdkEventSequence* seq, Ihandle* ih)
{
  int x = (int)iupAttribGetDouble(ih, "_IUPGTK_GESTURE_CX");
  int y = (int)iupAttribGetDouble(ih, "_IUPGTK_GESTURE_CY");
  double deg = iupAttribGetDouble(ih, "_IUPGTK_GESTURE_ANGLE");
  int state = gtk_gesture_is_recognized(gesture) ? IUP_GESTURE_END : IUP_GESTURE_CANCEL;
  (void)seq;
  gtkCanvasFireGesture(ih, IUP_GESTURE_ROTATE, state, x, y, deg, 0);
}

#define IUPGTK_SWIPE_MIN_VELOCITY 50.0

static int gtkCanvasMoved(Ihandle* ih, int x, int y)
{
  int threshold = 8;
  g_object_get(gtk_widget_get_settings(ih->handle), "gtk-dnd-drag-threshold", &threshold, NULL);
  return abs(x - iupAttribGetInt(ih, "_IUPGTK_SWIPE_X")) >= threshold || abs(y - iupAttribGetInt(ih, "_IUPGTK_SWIPE_Y")) >= threshold;
}

static void gtkCanvasSwipeBegin(GtkGesture* gesture, GdkEventSequence* seq, Ihandle* ih)
{
  gdouble x = 0, y = 0;
  gtk_gesture_get_point(gesture, seq, &x, &y);
  iupAttribSetInt(ih, "_IUPGTK_SWIPE_X", (int)x);
  iupAttribSetInt(ih, "_IUPGTK_SWIPE_Y", (int)y);
  iupAttribSet(ih, "_IUPGTK_LONGPRESSED", NULL);
}

/* GtkGestureSwipe reports every release, a click included */
static void gtkCanvasSwipe(GtkGestureSwipe* gesture, gdouble vx, gdouble vy, Ihandle* ih)
{
  gdouble x = 0, y = 0;
  gdouble min_velocity = IUPGTK_SWIPE_MIN_VELOCITY * gtk_widget_get_scale_factor(ih->handle);
  int dir;

  if (iupAttribGet(ih, "_IUPGTK_LONGPRESSED"))
    return;

  gtk_gesture_get_point(GTK_GESTURE(gesture), gtk_gesture_get_last_updated_sequence(GTK_GESTURE(gesture)), &x, &y);
  if (!gtkCanvasMoved(ih, (int)x, (int)y))
    return;
  if (fabs(vx) < min_velocity && fabs(vy) < min_velocity)
    return;

  if (fabs(vx) > fabs(vy)) dir = vx > 0 ? IUP_GESTURE_SWIPE_RIGHT : IUP_GESTURE_SWIPE_LEFT;
  else                     dir = vy > 0 ? IUP_GESTURE_SWIPE_DOWN : IUP_GESTURE_SWIPE_UP;
  gtkCanvasFireGesture(ih, IUP_GESTURE_SWIPE, IUP_GESTURE_END, (int)x, (int)y, dir, 0);
}

static void gtkCanvasLongPress(GtkGestureLongPress* gesture, gdouble x, gdouble y, Ihandle* ih)
{
  (void)gesture;
  iupAttribSet(ih, "_IUPGTK_LONGPRESSED", "1");
  gtkCanvasFireGesture(ih, IUP_GESTURE_LONGPRESS, IUP_GESTURE_END, (int)x, (int)y, 0, 0);
}

static void gtkCanvasTap(GtkGestureMultiPress* gesture, gint n_press, gdouble x, gdouble y, Ihandle* ih)
{
  (void)gesture;
  if (iupAttribGet(ih, "_IUPGTK_LONGPRESSED") || gtkCanvasMoved(ih, (int)x, (int)y))
    return;
  gtkCanvasFireGesture(ih, IUP_GESTURE_TAP, IUP_GESTURE_END, (int)x, (int)y, (double)n_press, 0);
}

/* the canvas button handlers return TRUE, which skips the bubble phase; target runs before them */
static void gtkCanvasKeepGesture(Ihandle* ih, const char* name, GtkGesture* gesture)
{
  gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(gesture), GTK_PHASE_TARGET);
  g_object_set_data_full(G_OBJECT(ih->handle), name, gesture, g_object_unref);
}

static void gtkCanvasSetupGestures(Ihandle* ih)
{
  GtkGesture* zoom = gtk_gesture_zoom_new(ih->handle);
  g_signal_connect(zoom, "begin",  G_CALLBACK(gtkCanvasZoomBegin),  ih);
  g_signal_connect(zoom, "update", G_CALLBACK(gtkCanvasZoomUpdate), ih);
  g_signal_connect(zoom, "end",    G_CALLBACK(gtkCanvasZoomEnd),    ih);
  gtkCanvasKeepGesture(ih, "_IUPGTK_GESTURE_ZOOM", zoom);

  GtkGesture* rotate = gtk_gesture_rotate_new(ih->handle);
  g_signal_connect(rotate, "begin",  G_CALLBACK(gtkCanvasRotateBegin),  ih);
  g_signal_connect(rotate, "update", G_CALLBACK(gtkCanvasRotateUpdate), ih);
  g_signal_connect(rotate, "end",    G_CALLBACK(gtkCanvasRotateEnd),    ih);
  gtkCanvasKeepGesture(ih, "_IUPGTK_GESTURE_ROTATE", rotate);

  GtkGesture* swipe = gtk_gesture_swipe_new(ih->handle);
  g_signal_connect(swipe, "begin", G_CALLBACK(gtkCanvasSwipeBegin), ih);
  g_signal_connect(swipe, "swipe", G_CALLBACK(gtkCanvasSwipe), ih);
  gtkCanvasKeepGesture(ih, "_IUPGTK_GESTURE_SWIPE", swipe);

  GtkGesture* longp = gtk_gesture_long_press_new(ih->handle);
  g_signal_connect(longp, "pressed", G_CALLBACK(gtkCanvasLongPress), ih);
  gtkCanvasKeepGesture(ih, "_IUPGTK_GESTURE_LONGPRESS", longp);

  GtkGesture* tap = gtk_gesture_multi_press_new(ih->handle);
  g_signal_connect(tap, "released", G_CALLBACK(gtkCanvasTap), ih);
  gtkCanvasKeepGesture(ih, "_IUPGTK_GESTURE_TAP", tap);
}

#define IUPGTK_MAX_TOUCH 10
typedef struct { GdkEventSequence* seq; int x, y; } IgtkTouchPoint;
typedef struct { IgtkTouchPoint pts[IUPGTK_MAX_TOUCH]; } IgtkTouchState;

static int gtkCanvasTouchSlot(IgtkTouchState* ts, GdkEventSequence* seq, int add)
{
  int i, freeslot = -1;
  for (i = 0; i < IUPGTK_MAX_TOUCH; i++)
  {
    if (ts->pts[i].seq == seq) return i;
    if (!ts->pts[i].seq && freeslot < 0) freeslot = i;
  }
  if (add && freeslot >= 0) { ts->pts[freeslot].seq = seq; return freeslot; }
  return -1;
}

static gboolean gtkCanvasTouchEvent(GtkWidget* widget, GdkEvent* event, Ihandle* ih)
{
  GdkEventTouch* te = (GdkEventTouch*)event;
  IFniiis single_cb = (IFniiis)IupGetCallback(ih, "TOUCH_CB");
  IFniIIII multi_cb = (IFniIIII)IupGetCallback(ih, "MULTITOUCH_CB");
  IgtkTouchState* ts;
  int slot, x, y, primary;
  char st;
  (void)widget;

  if (te->type != GDK_TOUCH_BEGIN && te->type != GDK_TOUCH_UPDATE && te->type != GDK_TOUCH_END && te->type != GDK_TOUCH_CANCEL)
    return FALSE;
  if ((!single_cb && !multi_cb) || !iupAttribGetBoolean(ih, "TOUCH"))
    return FALSE;

  ts = (IgtkTouchState*)iupAttribGet(ih, "_IUPGTK_TOUCH_STATE");
  if (!ts) { ts = (IgtkTouchState*)calloc(1, sizeof(IgtkTouchState)); iupAttribSet(ih, "_IUPGTK_TOUCH_STATE", (char*)ts); }

  slot = gtkCanvasTouchSlot(ts, te->sequence, te->type == GDK_TOUCH_BEGIN);
  if (slot < 0) return FALSE;
  x = (int)te->x; y = (int)te->y;
  ts->pts[slot].x = x; ts->pts[slot].y = y;
  primary = te->emulating_pointer;
  st = (te->type == GDK_TOUCH_BEGIN)? 'D' : ((te->type == GDK_TOUCH_UPDATE)? 'M' : 'U');

  if (single_cb)
  {
    const char* str;
    if (st == 'D') str = primary? "DOWN-PRIMARY" : "DOWN";
    else if (st == 'U') str = primary? "UP-PRIMARY" : "UP";
    else str = primary? "MOVE-PRIMARY" : "MOVE";
    if (single_cb(ih, slot, x, y, (char*)str) == IUP_CLOSE) IupExitLoop();
  }

  if (multi_cb)
  {
    int ids[IUPGTK_MAX_TOUCH], xs[IUPGTK_MAX_TOUCH], ys[IUPGTK_MAX_TOUCH], states[IUPGTK_MAX_TOUCH], n = 0, i;
    for (i = 0; i < IUPGTK_MAX_TOUCH; i++)
    {
      if (!ts->pts[i].seq) continue;
      ids[n] = i; xs[n] = ts->pts[i].x; ys[n] = ts->pts[i].y;
      states[n] = (i == slot)? st : 'M';
      n++;
    }
    if (multi_cb(ih, n, ids, xs, ys, states) == IUP_CLOSE) IupExitLoop();
  }

  if (te->type == GDK_TOUCH_END || te->type == GDK_TOUCH_CANCEL) ts->pts[slot].seq = NULL;
  return TRUE;
}

#endif  /* GTK_CHECK_VERSION(3, 14, 0) */

static int gtkCanvasMapMethod(Ihandle* ih)
{
  GtkWidget* sb_win;
#if !GTK_CHECK_VERSION(3, 0, 0)
  void* visual;
#endif

  if (!ih->parent)
    return IUP_ERROR;

  ih->data->sb = iupBaseGetScrollbar(ih);

#if !GTK_CHECK_VERSION(3, 0, 0)
  visual = (void*)IupGetAttribute(ih, "VISUAL");   /* defined by the OpenGL Canvas in X11 or NULL */
  if (visual)
    iupgtkPushVisualAndColormap(visual, (void*)iupAttribGet(ih, "COLORMAP"));
#endif

  /* canvas is also a container */
  /* use a window to be a full native container */
#if GTK_CHECK_VERSION(3, 0, 0)
  if (iupAttribGet(ih, "_IUP_GLCONTROLDATA") && !IupClassMatch(ih, "glbackgroundbox"))
#else
  if (iupAttribGet(ih, "_IUP_GLCONTROLDATA"))
#endif
    iupgtkNativeContainerSetGLCanvas(1);

  ih->handle = iupgtkNativeContainerNew(1);

  iupgtkNativeContainerSetGLCanvas(0);

#if !GTK_CHECK_VERSION(3, 0, 0)
  if (visual)
    gtk_widget_pop_colormap();
#endif

  if (!ih->handle)
      return IUP_ERROR;

  sb_win = iupgtkNativeContainerNew(0);
  if (!sb_win)
    return IUP_ERROR;

  iupgtkNativeContainerAdd(sb_win, ih->handle);

  gtk_widget_show(sb_win);

  iupAttribSet(ih, "_IUP_EXTRAPARENT", (char*)sb_win);

  /* the application intends to draw on the widget */
  gtk_widget_set_app_paintable(ih->handle, TRUE);

  /* add to the parent, all GTK controls must call this. */
  iupgtkAddToParent(ih);

  g_signal_connect(G_OBJECT(ih->handle), "focus-in-event",     G_CALLBACK(iupgtkFocusInOutEvent), ih);
  g_signal_connect(G_OBJECT(ih->handle), "focus-out-event",    G_CALLBACK(gtkCanvasFocusOutEvent), ih);
  g_signal_connect(G_OBJECT(ih->handle), "key-press-event",    G_CALLBACK(iupgtkKeyPressEvent),   ih);
  g_signal_connect(G_OBJECT(ih->handle), "key-release-event",  G_CALLBACK(iupgtkKeyReleaseEvent), ih);
  g_signal_connect(G_OBJECT(ih->handle), "enter-notify-event", G_CALLBACK(iupgtkEnterLeaveEvent), ih);
  g_signal_connect(G_OBJECT(ih->handle), "leave-notify-event", G_CALLBACK(iupgtkEnterLeaveEvent), ih);
  g_signal_connect(G_OBJECT(ih->handle), "show-help",          G_CALLBACK(iupgtkShowHelp),        ih);

#if GTK_CHECK_VERSION(3, 0, 0)
  g_signal_connect(G_OBJECT(ih->handle), "draw",               G_CALLBACK(gtkCanvasDraw), ih);
#else
  g_signal_connect(G_OBJECT(ih->handle), "expose-event",       G_CALLBACK(gtkCanvasExposeEvent), ih);
#endif
  g_signal_connect(G_OBJECT(ih->handle), "button-press-event", G_CALLBACK(gtkCanvasButtonEvent), ih);
  g_signal_connect(G_OBJECT(ih->handle), "button-release-event",G_CALLBACK(gtkCanvasButtonEvent), ih);
  g_signal_connect(G_OBJECT(ih->handle), "motion-notify-event", G_CALLBACK(gtkCanvasMotionNotifyEvent), ih);
  g_signal_connect(G_OBJECT(ih->handle), "scroll-event",G_CALLBACK(gtkCanvasScrollEvent), ih);

  g_signal_connect(G_OBJECT(ih->handle), "size-allocate", G_CALLBACK(gtkCanvasSizeAllocate), ih);

#if GTK_CHECK_VERSION(3, 14, 0)
  gtkCanvasSetupGestures(ih);
  g_signal_connect(G_OBJECT(ih->handle), "touch-event", G_CALLBACK(gtkCanvasTouchEvent), ih);
#endif

  /* To receive mouse events on a drawing area, you will need to enable them. */
  gtk_widget_add_events(ih->handle, GDK_EXPOSURE_MASK|
    GDK_POINTER_MOTION_MASK|GDK_POINTER_MOTION_HINT_MASK|
    GDK_BUTTON_PRESS_MASK|GDK_BUTTON_RELEASE_MASK|GDK_BUTTON_MOTION_MASK|
    GDK_KEY_PRESS_MASK | GDK_KEY_RELEASE_MASK |
    GDK_SCROLL_MASK |  /* Added for GTK3, but it seems to work ok for GTK2 */
#if GTK_CHECK_VERSION(3, 4, 0)
    GDK_SMOOTH_SCROLL_MASK |
#endif
#if GTK_CHECK_VERSION(3, 14, 0)
    GDK_TOUCH_MASK |
#endif
    GDK_ENTER_NOTIFY_MASK | GDK_LEAVE_NOTIFY_MASK |
    GDK_FOCUS_CHANGE_MASK|GDK_STRUCTURE_MASK);

  /* To receive keyboard events, you will need to set the GTK_CAN_FOCUS flag on the drawing area. */
  if (ih->iclass->is_interactive)
  {
    if (iupAttribGetBoolean(ih, "CANFOCUS"))
      iupgtkSetCanFocus(ih->handle, 1);
  }

  if (iupAttribGetBoolean(ih, "BORDER"))
  {
    iupAttribSetInt(ih, "_IUPGTK_BORDER", 1);
#if GTK_CHECK_VERSION(3, 0, 0)
    g_signal_connect(G_OBJECT(sb_win), "draw", G_CALLBACK(gtkCanvasBorderDraw), NULL);
#else
    g_signal_connect(G_OBJECT(sb_win), "expose-event", G_CALLBACK(gtkCanvasBorderExposeEvent), NULL);
#endif
  }

  gtk_widget_realize(sb_win);

  if (ih->data->sb & IUP_SB_HORIZ)
  {
#if GTK_CHECK_VERSION(3, 0, 0)
    GtkWidget* sb_horiz = gtk_scrollbar_new(GTK_ORIENTATION_HORIZONTAL, NULL);
#else
    GtkWidget* sb_horiz = gtk_hscrollbar_new(NULL);
#endif
    iupgtkNativeContainerAdd(sb_win, sb_horiz);
    gtk_widget_show(sb_horiz);
    gtk_widget_realize(sb_horiz);

    g_signal_connect(G_OBJECT(sb_horiz), "change-value",G_CALLBACK(gtkCanvasScrollHorizChangeValue), ih);
    g_signal_connect(G_OBJECT(gtk_range_get_adjustment(GTK_RANGE(sb_horiz))), "value-changed",G_CALLBACK(gtkCanvasAdjustHorizValueChanged), ih);

    iupAttribSet(ih, "_IUPGTK_SBHORIZ", (char*)sb_horiz);
  }

  if (ih->data->sb & IUP_SB_VERT)
  {
#if GTK_CHECK_VERSION(3, 0, 0)
    GtkWidget* sb_vert = gtk_scrollbar_new(GTK_ORIENTATION_VERTICAL, NULL);
#else
    GtkWidget* sb_vert = gtk_vscrollbar_new(NULL);
#endif
    iupgtkNativeContainerAdd(sb_win, sb_vert);
    gtk_widget_show(sb_vert);
    gtk_widget_realize(sb_vert);

    g_signal_connect(G_OBJECT(sb_vert), "change-value",G_CALLBACK(gtkCanvasScrollVertChangeValue), ih);
    g_signal_connect(G_OBJECT(gtk_range_get_adjustment(GTK_RANGE(sb_vert))), "value-changed",G_CALLBACK(gtkCanvasAdjustVertValueChanged), ih);
    iupAttribSet(ih, "_IUPGTK_SBVERT", (char*)sb_vert);
  }

  gtk_widget_realize(ih->handle);

  /* configure for DRAG&DROP */
  if (IupGetCallback(ih, "DROPFILES_CB"))
    iupAttribSet(ih, "DROPFILESTARGET", "YES");

  /* update a mnemonic in a label if necessary */
  iupgtkUpdateMnemonic(ih);

  /* force the update of BGCOLOR here, to let derived classes ignore it if ACTION is defined */
  gtkCanvasSetBgColorAttrib(ih, iupAttribGetStr(ih, "BGCOLOR"));

  gtkCanvasSetDXAttrib(ih, NULL);
  gtkCanvasSetDYAttrib(ih, NULL);

  return IUP_NOERROR;
}

static gboolean gtkCanvasGrabBroken(GtkWidget* widget, GdkEventGrabBroken* evt, Ihandle* ih)
{
  if (iupAttribGet(ih, "_IUPCANVAS_GRAB_ACTIVE") && evt->keyboard)
    iupdrvCanvasKeyboardGrab(ih, 0);
  (void)widget;
  return FALSE;
}

static int gtkCanvasKeyboardUngrab(Ihandle* ih)
{
  GtkWidget* toplevel = (GtkWidget*)iupAttribGet(ih, "_IUPGTK_GRAB_TOPLEVEL");
  gulong id = (gulong)iupAttribGetInt(ih, "_IUPGTK_GRAB_BROKEN_ID");

  if (!toplevel)
    return 0;

  if (id)
    g_signal_handler_disconnect(toplevel, id);
  iupAttribSet(ih, "_IUPGTK_GRAB_BROKEN_ID", NULL);
  iupAttribSet(ih, "_IUPGTK_GRAB_TOPLEVEL", NULL);

#if GTK_CHECK_VERSION(3, 20, 0)
  gdk_seat_ungrab(gdk_display_get_default_seat(gtk_widget_get_display(toplevel)));
#else
  gdk_keyboard_ungrab(GDK_CURRENT_TIME);
#endif
  return 1;
}

IUP_SDK_API void iupdrvCanvasKeyboardGrab(Ihandle* ih, int grab)
{
  GtkWidget* toplevel;
  GdkWindow* window;
  GdkGrabStatus status;

  if (!grab)
  {
    if (gtkCanvasKeyboardUngrab(ih))
      iupCanvasKeyboardGrabChanged(ih, 0);
    return;
  }

  toplevel = gtk_widget_get_toplevel(ih->handle);
  window = toplevel ? gtk_widget_get_window(toplevel) : NULL;
  if (!window)
  {
    iupCanvasKeyboardGrabChanged(ih, 0);
    return;
  }

#if GTK_CHECK_VERSION(3, 20, 0)
  status = gdk_seat_grab(gdk_display_get_default_seat(gdk_window_get_display(window)), window,
                         GDK_SEAT_CAPABILITY_KEYBOARD, TRUE, NULL, NULL, NULL, NULL);
#else
  status = gdk_keyboard_grab(window, TRUE, GDK_CURRENT_TIME);
#endif

  if (status != GDK_GRAB_SUCCESS)
  {
    iupCanvasKeyboardGrabChanged(ih, 0);
    return;
  }

  iupAttribSet(ih, "_IUPGTK_GRAB_TOPLEVEL", (char*)toplevel);
  iupAttribSetInt(ih, "_IUPGTK_GRAB_BROKEN_ID", (int)g_signal_connect(toplevel, "grab-broken-event", G_CALLBACK(gtkCanvasGrabBroken), ih));
  iupCanvasKeyboardGrabChanged(ih, 1);
}

static int gtkCanvasPointerUngrab(Ihandle* ih)
{
  int released = 0;

#ifdef GDK_WINDOWING_X11
  if (iupAttribGet(ih, "_IUPGTK_PGRAB_X11"))
  {
    XUngrabPointer(GDK_WINDOW_XDISPLAY(gtk_widget_get_window(ih->handle)), CurrentTime);
    iupAttribSet(ih, "_IUPGTK_PGRAB_X11", NULL);
    released = 1;
  }
#endif
#ifdef GDK_WINDOWING_WAYLAND
  if (iupAttribGet(ih, "_IUPGTK_PGRAB_WAYLAND"))
  {
    iupUnixWlPointerRelease(ih);
    iupAttribSet(ih, "_IUPGTK_PGRAB_WAYLAND", NULL);
    released = 1;
  }
#endif

  if (iupAttribGet(ih, "_IUPGTK_PGRAB_HIDDEN"))
  {
    iupAttribSet(ih, "_IUPGTK_PGRAB_HIDDEN", NULL);
    iupdrvBaseSetCursorAttrib(ih, iupAttribGetStr(ih, "CURSOR"));
  }

  return released;
}

IUP_SDK_API void iupdrvCanvasPointerGrab(Ihandle* ih, const char* mode)
{
  GdkWindow* window = gtk_widget_get_window(ih->handle);
  int lock = iupStrEqual(mode, "LOCK");

  if (!mode)
  {
    if (gtkCanvasPointerUngrab(ih) && iupAttribGet(ih, "_IUPCANVAS_PGRAB_ACTIVE"))
      iupCanvasPointerGrabChanged(ih, NULL);
    return;
  }

  if (!window)
  {
    iupCanvasPointerGrabChanged(ih, NULL);
    return;
  }

#ifdef GDK_WINDOWING_X11
  if (GDK_IS_X11_WINDOW(window)
#ifdef IUPX11_USE_DLOPEN
      && iupX11Open() && XGrabPointer && XUngrabPointer && XWarpPointer
#endif
     )
  {
    Display* xdisplay = GDK_WINDOW_XDISPLAY(window);
    Window xwindow = GDK_WINDOW_XID(window);

    if (XGrabPointer(xdisplay, xwindow, True, ButtonPressMask | ButtonReleaseMask | PointerMotionMask,
                     GrabModeAsync, GrabModeAsync, xwindow, None, CurrentTime) != GrabSuccess)
    {
      iupCanvasPointerGrabChanged(ih, NULL);
      return;
    }

    iupAttribSet(ih, "_IUPGTK_PGRAB_X11", lock ? "LOCK" : "CONFINE");
    if (lock)
    {
      int cx, cy;
      iupAttribSet(ih, "_IUPGTK_PGRAB_HIDDEN", "1");
      iupdrvBaseSetCursorAttrib(ih, "NONE");
      gtkCanvasX11WarpCenter(ih, &cx, &cy);
    }
    iupCanvasPointerGrabChanged(ih, mode);
    return;
  }
#endif

#ifdef GDK_WINDOWING_WAYLAND
  if (GDK_IS_WAYLAND_WINDOW(window))
  {
    GtkWidget* toplevel = gtk_widget_get_toplevel(ih->handle);
    GdkDisplay* display = gdk_window_get_display(window);
    GdkDevice* pointer = gdk_seat_get_pointer(gdk_display_get_default_seat(display));
    GtkAllocation allocation;
    int x = 0, y = 0;

    gtk_widget_get_allocation(ih->handle, &allocation);
    gtk_widget_translate_coordinates(ih->handle, toplevel, 0, 0, &x, &y);

    if (pointer && iupUnixWlPointerGrab(ih, gdk_wayland_display_get_wl_display(display),
                                        gdk_wayland_window_get_wl_surface(gtk_widget_get_window(toplevel)),
                                        gdk_wayland_device_get_wl_pointer(pointer),
                                        x, y, allocation.width, allocation.height, lock, gtkCanvasRelMotion))
    {
      iupAttribSet(ih, "_IUPGTK_PGRAB_WAYLAND", "1");
      if (lock)
      {
        iupAttribSet(ih, "_IUPGTK_PGRAB_HIDDEN", "1");
        iupdrvBaseSetCursorAttrib(ih, "NONE");
      }
      return;
    }
  }
#endif

  iupCanvasPointerGrabChanged(ih, NULL);
}

static void gtkCanvasUnMapMethod(Ihandle* ih)
{
  if (gtkCanvasPointerUngrab(ih))
    iupAttribSet(ih, "_IUPCANVAS_PGRAB_ACTIVE", NULL);

  if (gtkCanvasKeyboardUngrab(ih))
    iupAttribSet(ih, "_IUPCANVAS_GRAB_ACTIVE", NULL);

  int sb_layout_id = iupAttribGetInt(ih, "_IUPGTK_SB_LAYOUT_ID");
  if (sb_layout_id)
  {
    g_source_remove(sb_layout_id);
    iupAttribSet(ih, "_IUPGTK_SB_LAYOUT_ID", NULL);
  }

#if GTK_CHECK_VERSION(3, 0, 0)
  cairo_surface_t* buffer = (cairo_surface_t*)iupAttribGet(ih, "_IUPGTK3_CANVAS_BUFFER");
  if (buffer)
  {
    cairo_surface_destroy(buffer);
    iupAttribSet(ih, "_IUPGTK3_CANVAS_BUFFER", NULL);
  }
#endif

#if GTK_CHECK_VERSION(3, 14, 0)
  {
    IgtkTouchState* ts = (IgtkTouchState*)iupAttribGet(ih, "_IUPGTK_TOUCH_STATE");
    if (ts) { free(ts); iupAttribSet(ih, "_IUPGTK_TOUCH_STATE", NULL); }
  }
#endif

  iupdrvBaseUnMapMethod(ih);
}

IUP_SDK_API void iupdrvCanvasInitClass(Iclass* ic)
{
  /* Driver Dependent Class functions */
  ic->Map = gtkCanvasMapMethod;
  ic->UnMap = gtkCanvasUnMapMethod;
  ic->LayoutUpdate = gtkCanvasLayoutUpdateMethod;

#if GTK_CHECK_VERSION(3, 14, 0)
  iupClassRegisterCallback(ic, "GESTURE_CB", "iiiidd");
  iupClassRegisterCallback(ic, "TOUCH_CB", "iiis");
  iupClassRegisterCallback(ic, "MULTITOUCH_CB", "iIIII");
  iupClassRegisterAttribute(ic, "TOUCH", NULL, NULL, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NO_INHERIT);
#endif

  /* Driver Dependent Attribute functions */

  /* Visual */
  iupClassRegisterAttribute(ic, "BGCOLOR", NULL, gtkCanvasSetBgColorAttrib, IUPAF_SAMEASSYSTEM, "DLGBGCOLOR", IUPAF_DEFAULT);

  /* IupCanvas only */
  iupClassRegisterAttribute(ic, "DRAWSIZE", gtkCanvasGetDrawSizeAttrib, NULL, NULL, NULL, IUPAF_READONLY|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "DX", NULL, gtkCanvasSetDXAttrib, NULL, NULL, IUPAF_NO_INHERIT);  /* force new default value */
  iupClassRegisterAttribute(ic, "DY", NULL, gtkCanvasSetDYAttrib, NULL, NULL, IUPAF_NO_INHERIT);  /* force new default value */
  iupClassRegisterAttribute(ic, "POSX", iupCanvasGetPosXAttrib, gtkCanvasSetPosXAttrib, "0", NULL, IUPAF_NO_INHERIT);  /* force new default value */
  iupClassRegisterAttribute(ic, "POSY", iupCanvasGetPosYAttrib, gtkCanvasSetPosYAttrib, "0", NULL, IUPAF_NO_INHERIT);  /* force new default value */

  iupClassRegisterAttribute(ic, "DRAWABLE", gtkCanvasGetDrawableAttrib, NULL, NULL, NULL, IUPAF_NO_STRING);
  iupClassRegisterAttribute(ic, "CAIRO_CR", NULL, NULL, NULL, NULL, IUPAF_NO_STRING);
  iupClassRegisterAttribute(ic, "UPDATERECT", NULL, gtkCanvasSetUpdateRectAttrib, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);

  /* IupCanvas Windows or X only */
  iupClassRegisterAttribute(ic, iupgtkGetNativeWindowHandleName(), iupgtkGetNativeWindowHandleAttrib, NULL, NULL, NULL, IUPAF_NO_STRING | IUPAF_NO_INHERIT);
  if (iupdrvGetDisplay())
    iupClassRegisterAttribute(ic, "XDISPLAY", (IattribGetFunc)iupdrvGetDisplay, NULL, NULL, NULL, IUPAF_READONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT|IUPAF_NO_STRING);

  /* Not Supported */
  iupClassRegisterAttribute(ic, "BACKINGSTORE", NULL, NULL, "YES", NULL, IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
#if !GTK_CHECK_VERSION(3, 14, 0)
  iupClassRegisterAttribute(ic, "TOUCH", NULL, NULL, NULL, NULL, IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
#endif
  iupClassRegisterAttribute(ic, "SCROLLVISIBLE", NULL, NULL, NULL, NULL, IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
}
