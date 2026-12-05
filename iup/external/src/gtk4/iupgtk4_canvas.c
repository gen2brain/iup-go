/** \file
 * \brief Canvas Control for GTK4
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdarg.h>
#include <stdlib.h>
#include <math.h>

#include "iup.h"
#include "iupcbs.h"

#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_drv.h"
#include "iup_canvas.h"
#include "iup_key.h"

#include "iupgtk4_drv.h"

#ifdef GDK_WINDOWING_X11
#include "iupgtk4_x11.h"
#endif

#ifdef GDK_WINDOWING_WAYLAND
#include <gdk/wayland/gdkwayland.h>
#include "iupunix_wlpointer.h"
#endif


static void gtk4CanvasUpdateChildLayout(Ihandle* ih)
{
  iupGtk4Fixed* sb_win = (iupGtk4Fixed*)iupAttribGet(ih, "_IUP_EXTRAPARENT");
  GtkWidget* sb_horiz = (GtkWidget*)iupAttribGet(ih, "_IUPGTK4_SBHORIZ");
  GtkWidget* sb_vert = (GtkWidget*)iupAttribGet(ih, "_IUPGTK4_SBVERT");
  int sb_vert_width=0, sb_horiz_height=0;
  int width = ih->currentwidth;
  int height = ih->currentheight;
  int border = iupAttribGetInt(ih, "_IUPGTK4_BORDER");

  if (sb_vert && iupgtk4IsVisible(sb_vert))
    sb_vert_width = iupdrvGetScrollbarSize();
  if (sb_horiz && iupgtk4IsVisible(sb_horiz))
    sb_horiz_height = iupdrvGetScrollbarSize();

  if (sb_vert_width)
    iupgtk4NativeContainerSetBounds(GTK_WIDGET(sb_win), sb_vert,
                                     width-sb_vert_width-border, border,
                                     sb_vert_width, height-sb_horiz_height-2*border);
  if (sb_horiz_height)
    iupgtk4NativeContainerSetBounds(GTK_WIDGET(sb_win), sb_horiz,
                                     border, height-sb_horiz_height-border,
                                     width-sb_vert_width-2*border, sb_horiz_height);

  /* Canvas at (0,0) - border is drawn by container snapshot, not by offsetting canvas */
  iupgtk4FixedMove(sb_win, ih->handle, 0, 0);

  if (sb_vert)
    gtk_widget_insert_before(sb_vert, GTK_WIDGET(sb_win), NULL);
  if (sb_horiz)
    gtk_widget_insert_before(sb_horiz, GTK_WIDGET(sb_win), NULL);
}

static void gtk4CanvasUpdateContentSize(Ihandle* ih)
{
  int sb_vert_width = 0, sb_horiz_height = 0;

  if (!ih->handle || !GTK_IS_DRAWING_AREA(ih->handle))
    return;

  if (ih->data->sb)
  {
    GtkWidget* sb_vert = (GtkWidget*)iupAttribGet(ih, "_IUPGTK4_SBVERT");
    GtkWidget* sb_horiz = (GtkWidget*)iupAttribGet(ih, "_IUPGTK4_SBHORIZ");

    if (sb_vert && iupgtk4IsVisible(sb_vert))
      sb_vert_width = iupdrvGetScrollbarSize();
    if (sb_horiz && iupgtk4IsVisible(sb_horiz))
      sb_horiz_height = iupdrvGetScrollbarSize();
  }

  /* the border is drawn by the container snapshot, not part of the content size */
  /* a GtkDrawingArea has no size without content_width/height */
  gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(ih->handle), iupMAX(ih->currentwidth - sb_vert_width, 0));
  gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(ih->handle), iupMAX(ih->currentheight - sb_horiz_height, 0));
}

static gboolean gtk4CanvasDeferredScrollbarLayout(gpointer data)
{
  Ihandle* ih = (Ihandle*)data;
  iupAttribSet(ih, "_IUPGTK4_SB_LAYOUT_ID", NULL);
  gtk4CanvasUpdateContentSize(ih);
  gtk4CanvasUpdateChildLayout(ih);
  return G_SOURCE_REMOVE;
}

static void gtk4CanvasScrollbarToggled(Ihandle* ih)
{
  if (ih->data->inside_resize)
  {
    if (!iupAttribGet(ih, "_IUPGTK4_SB_LAYOUT_ID"))
      iupAttribSetInt(ih, "_IUPGTK4_SB_LAYOUT_ID", (int)g_idle_add(gtk4CanvasDeferredScrollbarLayout, ih));
  }
  else
  {
    gtk4CanvasUpdateContentSize(ih);
    gtk4CanvasUpdateChildLayout(ih);
  }
}

static void gtk4CanvasAdjustmentSetValue(Ihandle* ih, GtkAdjustment* adjustment, double value)
{
  iupAttribSet(ih, "_IUPGTK4_SETSBPOS", "1");
  gtk_adjustment_set_value(adjustment, value);
  iupAttribSet(ih, "_IUPGTK4_SETSBPOS", NULL);
}

static void gtk4CanvasAdjustHorizValueChanged(GtkAdjustment* adjustment, Ihandle* ih)
{
  double posx, posy;
  IFniff cb;

  if (iupAttribGet(ih, "_IUPGTK4_SETSBPOS"))
    return;

  cb = (IFniff)IupGetCallback(ih,"SCROLL_CB");
  posx = gtk_adjustment_get_value(adjustment);
  ih->data->posx = (float)posx;
  posy = ih->data->posy;

  if (cb)
  {
    cb(ih, IUP_SBPOSH, (float)posx, (float)posy);
    /* iupdrvDrawFlush already queues the redraw */
  }
  else
  {
    IFn cb2 = (IFn)IupGetCallback(ih,"ACTION");
    if (cb2)
      iupdrvRedrawNow(ih);
  }
}

static void gtk4CanvasAdjustVertValueChanged(GtkAdjustment* adjustment, Ihandle* ih)
{
  double posx, posy;
  IFniff cb;

  if (iupAttribGet(ih, "_IUPGTK4_SETSBPOS"))
    return;

  cb = (IFniff)IupGetCallback(ih,"SCROLL_CB");
  posy = gtk_adjustment_get_value(adjustment);
  ih->data->posy = (float)posy;
  posx = ih->data->posx;

  if (cb)
  {
    cb(ih, IUP_SBPOSV, (float)posx, (float)posy);
    /* iupdrvDrawFlush already queues the redraw */
  }
  else
  {
    IFn cb2 = (IFn)IupGetCallback(ih,"ACTION");
    if (cb2)
      iupdrvRedrawNow(ih);
  }
}

static void gtk4CanvasWheel(GtkEventControllerScroll* controller, Ihandle* ih, int horizontal, double delta)
{
  IFnfiis wcb = (IFnfiis)IupGetCallback(ih, horizontal ? "HWHEEL_CB" : "WHEEL_CB");

  if (wcb)
  {
    char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
    GdkModifierType state = gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(controller));
    GdkEvent* event = gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(controller));
    int x = 0, y = 0;
    iupgtk4ButtonKeySetStatus(state, delta > 0 ? 4 : 5, status, 0);
    if (event)
      iupgtk4EventCoords(ih->handle, event, &x, &y);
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

static gboolean gtk4CanvasScrollEvent(GtkEventControllerScroll* controller, double dx, double dy, Ihandle* ih)
{
  if (iupAttribGetBoolean(ih, "WHEELDROPFOCUS"))
  {
    Ihandle* ih_focus = IupGetFocus();
    if (iupObjectCheck(ih_focus))
      iupAttribSetClassObject(ih_focus, "SHOWDROPDOWN", "NO");
  }

  if (dy != 0)
    gtk4CanvasWheel(controller, ih, 0, -dy);
  if (dx != 0 && iupObjectCheck(ih))
    gtk4CanvasWheel(controller, ih, 1, -dx);

  return TRUE;
}

static void gtk4CanvasButtonPressed(GtkGestureClick* gesture, int n_press, double x, double y, Ihandle* ih)
{
  GtkWidget* widget = ih->handle;

  if (n_press == 1)
  {
    gtk_widget_grab_focus(widget);
  }

  (void)gesture;
  (void)x;
  (void)y;
}

static int gtk4CanvasSetBgColorAttrib(Ihandle* ih, const char* value);

static void gtk4CanvasDraw(GtkDrawingArea* area, cairo_t* cr, int width, int height, Ihandle* ih)
{
  IFn cb = (IFn)IupGetCallback(ih,"ACTION");
  cairo_surface_t* buffer;

  buffer = (cairo_surface_t*)iupAttribGet(ih, "_IUPGTK4_CANVAS_BUFFER");
  if (buffer && !iupgtk4SurfaceMatches(buffer, GTK_WIDGET(area), width, height))
  {
    cairo_surface_destroy(buffer);
    iupAttribSet(ih, "_IUPGTK4_CANVAS_BUFFER", NULL);
    buffer = NULL;
  }

  if (buffer)
  {
    cairo_set_source_surface(cr, buffer, 0, 0);
    cairo_paint(cr);

    if (cb)
    {
      cairo_surface_destroy(buffer);
      iupAttribSet(ih, "_IUPGTK4_CANVAS_BUFFER", NULL);
    }
  }
  else if (cb && !(ih->data->inside_resize))
  {
    double x1, y1, x2, y2;
    cairo_clip_extents(cr, &x1, &y1, &x2, &y2);
    iupAttribSetStrf(ih, "CLIPRECT", "%d %d %d %d", (int)x1, (int)y1, (int)x2-1, (int)y2-1);
    iupAttribSet(ih, "CAIRO_CR", (char*)cr);

    iupAttribSetInt(ih, "_IUPGTK4_DRAW_WIDTH", width);
    iupAttribSetInt(ih, "_IUPGTK4_DRAW_HEIGHT", height);

    iupAttribSet(ih, "_IUPGTK4_IN_DRAW", "1");
    cb(ih);
    iupAttribSet(ih, "_IUPGTK4_IN_DRAW", NULL);

    iupAttribSet(ih, "CLIPRECT", NULL);
    iupAttribSet(ih, "CAIRO_CR", NULL);
  }

  (void)area;
  (void)width;
  (void)height;
}

typedef struct _iupGtk4Canvas
{
  GtkDrawingArea parent_instance;
  Ihandle* ih;
  GdkTexture* texture;
} iupGtk4Canvas;

typedef struct _iupGtk4CanvasClass
{
  GtkDrawingAreaClass parent_class;
} iupGtk4CanvasClass;

G_DEFINE_TYPE(iupGtk4Canvas, iup_gtk4_canvas, GTK_TYPE_DRAWING_AREA)

static int gtk4CanvasUpdateRetained(Ihandle* ih, iupGtk4Canvas* canvas, int width, int height)
{
  IFn cb = (IFn)IupGetCallback(ih, "ACTION");
  cairo_surface_t* buffer = (cairo_surface_t*)iupAttribGet(ih, "_IUPGTK4_CANVAS_BUFFER");
  char* update = iupAttribGet(ih, "_IUPGTK4_UPDATERECT");
  int changed = iupAttribGet(ih, "_IUPGTK4_BUFFER_CHANGED") != NULL;
  int full = changed;
  int x1 = 0, y1 = 0, x2 = width - 1, y2 = height - 1;
  GdkTexture* texture;
  GBytes* bytes;
  int stride, pixel_w, pixel_h, scale;

  if (buffer && !iupgtk4SurfaceMatches(buffer, GTK_WIDGET(canvas), width, height))
  {
    cairo_surface_destroy(buffer);
    buffer = NULL;
  }

  if (!buffer)
  {
    buffer = iupgtk4SurfaceCreate(GTK_WIDGET(canvas), width, height);
    iupAttribSet(ih, "_IUPGTK4_CANVAS_BUFFER", (char*)buffer);
    full = 1;
    changed = 0;
    update = NULL;
  }

  if (!canvas->texture ||
      gdk_texture_get_width(canvas->texture) != cairo_image_surface_get_width(buffer) ||
      gdk_texture_get_height(canvas->texture) != cairo_image_surface_get_height(buffer))
  {
    full = 1;
    update = NULL;
  }

  if (!full && !update)
    return 1;

  if (update && !iupStrToRect(update, &x1, &y1, &x2, &y2))
  {
    full = 1;
    x1 = 0; y1 = 0; x2 = width - 1; y2 = height - 1;
  }

  if (x1 < 0) x1 = 0;
  if (y1 < 0) y1 = 0;
  if (x2 > width - 1) x2 = width - 1;
  if (y2 > height - 1) y2 = height - 1;

  if (cb && (update || !changed) && x2 >= x1 && y2 >= y1)
  {
    cairo_t* buf_cr = cairo_create(buffer);
    cairo_rectangle(buf_cr, x1, y1, x2 - x1 + 1, y2 - y1 + 1);
    cairo_clip(buf_cr);
    iupAttribSetStrf(ih, "CLIPRECT", "%d %d %d %d", x1, y1, x2, y2);
    iupAttribSet(ih, "CAIRO_CR", (char*)buf_cr);
    iupAttribSet(ih, "_IUPGTK4_DRAW_DIRECT", "1");
    iupAttribSetInt(ih, "_IUPGTK4_DRAW_WIDTH", width);
    iupAttribSetInt(ih, "_IUPGTK4_DRAW_HEIGHT", height);

    iupAttribSet(ih, "_IUPGTK4_IN_DRAW", "1");
    cb(ih);
    iupAttribSet(ih, "_IUPGTK4_IN_DRAW", NULL);

    iupAttribSet(ih, "CLIPRECT", NULL);
    iupAttribSet(ih, "CAIRO_CR", NULL);
    iupAttribSet(ih, "_IUPGTK4_DRAW_DIRECT", NULL);
    cairo_destroy(buf_cr);
  }

  iupAttribSet(ih, "_IUPGTK4_UPDATERECT", NULL);
  iupAttribSet(ih, "_IUPGTK4_BUFFER_CHANGED", NULL);

  cairo_surface_flush(buffer);
  stride = cairo_image_surface_get_stride(buffer);
  pixel_w = cairo_image_surface_get_width(buffer);
  pixel_h = cairo_image_surface_get_height(buffer);
  scale = pixel_w / width;
  bytes = g_bytes_new(cairo_image_surface_get_data(buffer), (gsize)stride * pixel_h);

#if GTK_CHECK_VERSION(4, 16, 0)
  {
    GdkMemoryTextureBuilder* builder = gdk_memory_texture_builder_new();
    gdk_memory_texture_builder_set_bytes(builder, bytes);
    gdk_memory_texture_builder_set_stride(builder, stride);
    gdk_memory_texture_builder_set_width(builder, pixel_w);
    gdk_memory_texture_builder_set_height(builder, pixel_h);
    gdk_memory_texture_builder_set_format(builder, GDK_MEMORY_DEFAULT);

    if (!full)
    {
      cairo_rectangle_int_t rect = { x1 * scale, y1 * scale, (x2 - x1 + 1) * scale, (y2 - y1 + 1) * scale };
      cairo_region_t* region = cairo_region_create_rectangle(&rect);
      gdk_memory_texture_builder_set_update_texture(builder, canvas->texture);
      gdk_memory_texture_builder_set_update_region(builder, region);
      cairo_region_destroy(region);
    }

    texture = gdk_memory_texture_builder_build(builder);
    g_object_unref(builder);
  }
#else
  texture = gdk_memory_texture_new(pixel_w, pixel_h, GDK_MEMORY_DEFAULT, bytes, stride);
#endif

  g_bytes_unref(bytes);

  if (canvas->texture)
    g_object_unref(canvas->texture);
  canvas->texture = texture;

  return texture != NULL;
}

static void gtk4CanvasGLSnapshot(Ihandle* ih, GtkWidget* widget, GtkSnapshot* snapshot)
{
  IFn cb = (IFn)IupGetCallback(ih, "ACTION");
  int width = gtk_widget_get_width(widget);
  int height = gtk_widget_get_height(widget);
  GdkTexture* texture;

  if (width <= 0 || height <= 0)
    return;

  if (!iupAttribGet(ih, "_IUPGL_COMPOSITE_FRESH"))
  {
    iupAttribSet(ih, "_IUPGL_IN_DRAW", "1");
    iupAttribSet(ih, "_IUPGTK4_IN_DRAW", "1");
    if (cb && !(ih->data->inside_resize))
      cb(ih);
    iupAttribSet(ih, "_IUPGTK4_IN_DRAW", NULL);
    iupAttribSet(ih, "_IUPGL_IN_DRAW", NULL);
  }
  iupAttribSet(ih, "_IUPGL_COMPOSITE_FRESH", NULL);

  texture = (GdkTexture*)iupAttribGet(ih, "_IUPGL_COMPOSITE_TEXTURE");
  if (texture)
  {
    gtk_snapshot_save(snapshot);
    gtk_snapshot_translate(snapshot, &GRAPHENE_POINT_INIT(0, height));
    gtk_snapshot_scale(snapshot, 1, -1);
    gtk_snapshot_append_texture(snapshot, texture, &GRAPHENE_RECT_INIT(0, 0, width, height));
    gtk_snapshot_restore(snapshot);
  }
  else
  {
    unsigned char* px = (unsigned char*)iupAttribGet(ih, "_IUPGL_COMPOSITE_PIXELS");
    int pw = iupAttribGetInt(ih, "_IUPGL_COMPOSITE_W");
    int ph = iupAttribGetInt(ih, "_IUPGL_COMPOSITE_H");
    if (px && pw > 0 && ph > 0)
    {
      GBytes* bytes = g_bytes_new(px, (gsize)pw * ph * 4);
      texture = gdk_memory_texture_new(pw, ph, GDK_MEMORY_B8G8R8A8_PREMULTIPLIED, bytes, (gsize)pw * 4);
      g_bytes_unref(bytes);
      gtk_snapshot_append_texture(snapshot, texture, &GRAPHENE_RECT_INIT(0, 0, width, height));
      g_object_unref(texture);
    }
  }
}

static void iup_gtk4_canvas_snapshot(GtkWidget* widget, GtkSnapshot* snapshot)
{
  iupGtk4Canvas* canvas = (iupGtk4Canvas*)widget;
  Ihandle* ih = canvas->ih;
  int width, height;

  if (ih && iupAttribGet(ih, "_IUPGL_COMPOSITE"))
  {
    gtk4CanvasGLSnapshot(ih, widget, snapshot);
    return;
  }

  if (!ih || !iupAttribGet(ih, "_IUPGTK4_RETAIN"))
  {
    GTK_WIDGET_CLASS(iup_gtk4_canvas_parent_class)->snapshot(widget, snapshot);
    return;
  }

  width = gtk_widget_get_width(widget);
  height = gtk_widget_get_height(widget);
  if (width <= 0 || height <= 0)
    return;

  if (ih->data->inside_resize)
  {
    if (!canvas->texture)
      return;
  }
  else if (!gtk4CanvasUpdateRetained(ih, canvas, width, height))
    return;

  gtk_snapshot_append_texture(snapshot, canvas->texture, &GRAPHENE_RECT_INIT(0, 0, width, height));
}

static void iup_gtk4_canvas_dispose(GObject* object)
{
  iupGtk4Canvas* canvas = (iupGtk4Canvas*)object;

  g_clear_object(&canvas->texture);

  G_OBJECT_CLASS(iup_gtk4_canvas_parent_class)->dispose(object);
}

static void iup_gtk4_canvas_class_init(iupGtk4CanvasClass* klass)
{
  GTK_WIDGET_CLASS(klass)->snapshot = iup_gtk4_canvas_snapshot;
  G_OBJECT_CLASS(klass)->dispose = iup_gtk4_canvas_dispose;
}

static void iup_gtk4_canvas_init(iupGtk4Canvas* canvas)
{
  (void)canvas;
}

static int gtk4CanvasSetUpdateRectAttrib(Ihandle* ih, const char* value)
{
  int x1, y1, x2, y2;
  if (value && iupStrToRect(value, &x1, &y1, &x2, &y2))
  {
    char* pending = iupAttribGet(ih, "_IUPGTK4_UPDATERECT");
    if (pending)
    {
      int px1, py1, px2, py2;
      if (!iupStrToRect(pending, &px1, &py1, &px2, &py2))
        return 0;

      if (px1 < x1) x1 = px1;
      if (py1 < y1) y1 = py1;
      if (px2 > x2) x2 = px2;
      if (py2 > y2) y2 = py2;
    }
    iupAttribSetStrf(ih, "_IUPGTK4_UPDATERECT", "%d %d %d %d", x1, y1, x2, y2);
    iupAttribSet(ih, "_IUPGTK4_RETAIN", "1");
    gtk_widget_queue_draw(ih->handle);
  }
  else
    iupdrvPostRedraw(ih);
  return 0;
}

static void gtk4CanvasSizeAllocate(GtkDrawingArea* drawing_area, int width, int height, gpointer user_data)
{
  Ihandle* ih = (Ihandle*)user_data;
  IFnii cb;

  if (!ih->data->inside_resize)
  {
    ih->data->inside_resize = 1;

    cb = (IFnii)IupGetCallback(ih, "RESIZE_CB");
    if (cb)
    {
      cb(ih, width, height);
    }

    ih->data->inside_resize = 0;
  }

  gtk4CanvasUpdateChildLayout(ih);

  if (width > 0 && height > 0 && iupAttribGet(ih, "_IUPGTK4_PGRAB_PENDING") && ih == IupGetFocus())
  {
    const char* mode = iupStrEqual(iupAttribGet(ih, "_IUPGTK4_PGRAB_PENDING"), "LOCK") ? "LOCK" : "CONFINE";
    iupAttribSet(ih, "_IUPGTK4_PGRAB_PENDING", NULL);
    iupdrvCanvasPointerGrab(ih, mode);
  }

  (void)drawing_area;
}

static char* gtk4CanvasGetDrawSizeAttrib(Ihandle* ih)
{
  if (ih->handle && GTK_IS_WIDGET(ih->handle))
  {
    int w = gtk_widget_get_width(ih->handle);
    int h = gtk_widget_get_height(ih->handle);
    if (w > 0 && h > 0)
      return iupStrReturnIntInt(w, h, 'x');
  }
  return NULL;
}

static int gtk4CanvasCheckScroll(double min, double max, double* page, double* pos)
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

static gboolean gtk4CanvasScrollIdle(gpointer data)
{
  Ihandle* ih = (Ihandle*)data;
  char* pending_dx = iupAttribGet(ih, "_IUPGTK4_SB_PENDINGDX");
  char* pending_dy = iupAttribGet(ih, "_IUPGTK4_SB_PENDINGDY");

  iupAttribSet(ih, "_IUPGTK4_SB_IDLE", NULL);

  if (pending_dx)
  {
    char dx[50];
    iupStrCopyN(dx, sizeof(dx), pending_dx);
    iupAttribSet(ih, "_IUPGTK4_SB_PENDINGDX", NULL);
    IupSetStrAttribute(ih, "DX", dx);
  }

  if (pending_dy)
  {
    char dy[50];
    iupStrCopyN(dy, sizeof(dy), pending_dy);
    iupAttribSet(ih, "_IUPGTK4_SB_PENDINGDY", NULL);
    IupSetStrAttribute(ih, "DY", dy);
  }

  return G_SOURCE_REMOVE;
}

static int gtk4CanvasDeferScroll(Ihandle* ih, const char* name, double value)
{
  if (!iupAttribGet(ih, "_IUPGTK4_IN_DRAW"))
    return 0;

  iupAttribSetStrf(ih, name, "%g", value);

  if (!iupAttribGet(ih, "_IUPGTK4_SB_IDLE"))
    iupAttribSetInt(ih, "_IUPGTK4_SB_IDLE", (int)g_idle_add(gtk4CanvasScrollIdle, ih));

  return 1;
}

static int gtk4CanvasSetDXAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->sb & IUP_SB_HORIZ)
  {
    double xmin, xmax, linex;
    double dx;
    int value_changed;
    GtkAdjustment* sb_horiz_adjust;
    GtkWidget* sb_horiz = (GtkWidget*)iupAttribGet(ih, "_IUPGTK4_SBHORIZ");
    if (!sb_horiz) return 1;

    if (!iupStrToDoubleDef(value, &dx, 0.1))
      return 1;

    if (gtk4CanvasDeferScroll(ih, "_IUPGTK4_SB_PENDINGDX", dx))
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

    sb_horiz_adjust = gtk_scrollbar_get_adjustment(GTK_SCROLLBAR(sb_horiz));

    if (dx >= (xmax-xmin))
    {
      if (iupAttribGetBoolean(ih, "XAUTOHIDE"))
      {
        if (iupgtk4IsVisible(sb_horiz))
        {
          if (iupdrvIsVisible(ih))
            iupAttribSet(ih, "SB_RESIZE", "YES");
          gtk_widget_set_visible(sb_horiz, FALSE);
          gtk4CanvasScrollbarToggled(ih);
        }

        iupAttribSet(ih, "XHIDDEN", "YES");
      }
      else
        gtk_widget_set_sensitive(sb_horiz, FALSE);

      ih->data->posx = xmin;
      gtk4CanvasAdjustmentSetValue(ih, sb_horiz_adjust, xmin);
    }
    else
    {
      if (!iupgtk4IsVisible(sb_horiz))
      {
        if (iupdrvIsVisible(ih))
          iupAttribSet(ih, "SB_RESIZE", "YES");
        gtk_widget_set_visible(sb_horiz, TRUE);
        gtk4CanvasScrollbarToggled(ih);
      }
      gtk_widget_set_sensitive(sb_horiz, TRUE);

      double page_size = dx;
      double dvalue = gtk_adjustment_get_value(sb_horiz_adjust);
      value_changed = gtk4CanvasCheckScroll(xmin, xmax, &page_size, &dvalue);
      gtk_adjustment_configure(sb_horiz_adjust, dvalue, xmin, xmax, linex, page_size, dx);

      iupAttribSet(ih, "XHIDDEN", "NO");

      (void)value_changed;
    }
  }
  return 1;
}

static int gtk4CanvasSetDYAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->sb & IUP_SB_VERT)
  {
    double ymin, ymax, liney;
    double dy;
    int value_changed;
    GtkAdjustment* sb_vert_adjust;
    GtkWidget* sb_vert = (GtkWidget*)iupAttribGet(ih, "_IUPGTK4_SBVERT");
    if (!sb_vert) return 1;

    if (!iupStrToDoubleDef(value, &dy, 0.1))
      return 1;

    if (gtk4CanvasDeferScroll(ih, "_IUPGTK4_SB_PENDINGDY", dy))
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

    sb_vert_adjust = gtk_scrollbar_get_adjustment(GTK_SCROLLBAR(sb_vert));

    if (dy >= (ymax-ymin))
    {
      if (iupAttribGetBoolean(ih, "YAUTOHIDE"))
      {
        if (iupgtk4IsVisible(sb_vert))
        {
          if (iupdrvIsVisible(ih))
            iupAttribSet(ih, "SB_RESIZE", "YES");
          gtk_widget_set_visible(sb_vert, FALSE);
          gtk4CanvasScrollbarToggled(ih);
        }

        iupAttribSet(ih, "YHIDDEN", "YES");
      }
      else
        gtk_widget_set_sensitive(sb_vert, FALSE);

      ih->data->posy = ymin;
      gtk4CanvasAdjustmentSetValue(ih, sb_vert_adjust, ymin);
    }
    else
    {
      if (!iupgtk4IsVisible(sb_vert))
      {
        if (iupdrvIsVisible(ih))
          iupAttribSet(ih, "SB_RESIZE", "YES");
        gtk_widget_set_visible(sb_vert, TRUE);
        gtk4CanvasScrollbarToggled(ih);
      }
      gtk_widget_set_sensitive(sb_vert, TRUE);

      double page_size = dy;
      double dvalue = gtk_adjustment_get_value(sb_vert_adjust);
      value_changed = gtk4CanvasCheckScroll(ymin, ymax, &page_size, &dvalue);
      gtk_adjustment_configure(sb_vert_adjust, dvalue, ymin, ymax, liney, page_size, dy);

      iupAttribSet(ih, "YHIDDEN", "NO");

      (void)value_changed;
    }
  }
  return 1;
}

static int gtk4CanvasSetPosXAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->sb & IUP_SB_HORIZ)
  {
    GtkWidget* sb_horiz = (GtkWidget*)iupAttribGet(ih, "_IUPGTK4_SBHORIZ");
    if (sb_horiz)
    {
      double xmin, xmax, dx, posx;
      GtkAdjustment* sb_horiz_adjust;

      if (!iupStrToDoubleDef(value, &posx, 0.0))
        return 1;

      xmin = iupAttribGetDouble(ih, "XMIN");
      xmax = iupAttribGetDouble(ih, "XMAX");
      dx = iupAttribGetDouble(ih, "DX");

      if (posx < xmin) posx = xmin;
      if (posx > (xmax - dx)) posx = xmax - dx;

      ih->data->posx = (float)posx;

    sb_horiz_adjust = gtk_scrollbar_get_adjustment(GTK_SCROLLBAR(sb_horiz));
      gtk4CanvasAdjustmentSetValue(ih, sb_horiz_adjust, posx);
    }
  }

  return 1;
}

static int gtk4CanvasSetPosYAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->sb & IUP_SB_VERT)
  {
    GtkWidget* sb_vert = (GtkWidget*)iupAttribGet(ih, "_IUPGTK4_SBVERT");
    if (sb_vert)
    {
      double ymin, ymax, dy, posy;
      GtkAdjustment* sb_vert_adjust;

      if (!iupStrToDoubleDef(value, &posy, 0.0))
        return 1;

      ymin = iupAttribGetDouble(ih, "YMIN");
      ymax = iupAttribGetDouble(ih, "YMAX");
      dy = iupAttribGetDouble(ih, "DY");

      if (posy < ymin) posy = ymin;
      if (posy > (ymax - dy)) posy = ymax - dy;

      ih->data->posy = (float)posy;

      sb_vert_adjust = gtk_scrollbar_get_adjustment(GTK_SCROLLBAR(sb_vert));
      gtk4CanvasAdjustmentSetValue(ih, sb_vert_adjust, posy);
    }
  }

  return 1;
}

static int gtk4CanvasSetBgColorAttrib(Ihandle* ih, const char* value)
{
  unsigned char r, g, b;

  if (!value)
    value = iupAttribGetStr(ih, "BGCOLOR");

  if (!value)
    value = IupGetGlobal("DLGBGCOLOR");

  if (iupStrToRGB(value, &r, &g, &b))
  {
    iupgtk4SetBgColor(ih->handle, r, g, b);
    return 1;
  }

  return 0;
}


static void gtk4CanvasLayoutUpdateMethod(Ihandle* ih)
{
  if (!ih->handle || !GTK_IS_DRAWING_AREA(ih->handle))
    return;

  gtk4CanvasUpdateContentSize(ih);

  iupdrvBaseLayoutUpdateMethod(ih);

  if (ih->data->sb)
    gtk4CanvasUpdateChildLayout(ih);
}

static void gtk4CanvasFireGesture(Ihandle* ih, int gesture, int state, int x, int y, double v1, double v2)
{
  IFniiiidd cb = (IFniiiidd)IupGetCallback(ih, "GESTURE_CB");
  if (cb && cb(ih, gesture, state, x, y, v1, v2) == IUP_CLOSE)
    IupExitLoop();
}

/* GTK has no 2-finger 2D pan gesture; derive it from the zoom gesture's bounding-box center */
static void gtk4CanvasZoomBegin(GtkGesture* gesture, GdkEventSequence* seq, Ihandle* ih)
{
  double cx = 0, cy = 0;
  (void)seq;
  gtk_gesture_get_bounding_box_center(gesture, &cx, &cy);
  iupAttribSetDouble(ih, "_IUPGTK_GESTURE_CX0", cx);
  iupAttribSetDouble(ih, "_IUPGTK_GESTURE_CY0", cy);
  iupAttribSetDouble(ih, "_IUPGTK_GESTURE_CX", cx);
  iupAttribSetDouble(ih, "_IUPGTK_GESTURE_CY", cy);
  iupAttribSetDouble(ih, "_IUPGTK_GESTURE_SCALE", 1.0);
  gtk4CanvasFireGesture(ih, IUP_GESTURE_PINCH, IUP_GESTURE_BEGIN, (int)cx, (int)cy, 1.0, 0);
  gtk4CanvasFireGesture(ih, IUP_GESTURE_PAN, IUP_GESTURE_BEGIN, (int)cx, (int)cy, 0, 0);
}

static void gtk4CanvasZoomUpdate(GtkGesture* gesture, GdkEventSequence* seq, Ihandle* ih)
{
  double cx = 0, cy = 0, scale, dx, dy;
  (void)seq;
  gtk_gesture_get_bounding_box_center(gesture, &cx, &cy);
  scale = gtk_gesture_zoom_get_scale_delta(GTK_GESTURE_ZOOM(gesture));
  dx = cx - iupAttribGetDouble(ih, "_IUPGTK_GESTURE_CX0");
  dy = cy - iupAttribGetDouble(ih, "_IUPGTK_GESTURE_CY0");
  iupAttribSetDouble(ih, "_IUPGTK_GESTURE_CX", cx);
  iupAttribSetDouble(ih, "_IUPGTK_GESTURE_CY", cy);
  iupAttribSetDouble(ih, "_IUPGTK_GESTURE_SCALE", scale);
  gtk4CanvasFireGesture(ih, IUP_GESTURE_PINCH, IUP_GESTURE_CHANGED, (int)cx, (int)cy, scale, 0);
  gtk4CanvasFireGesture(ih, IUP_GESTURE_PAN, IUP_GESTURE_CHANGED, (int)cx, (int)cy, dx, dy);
}

static void gtk4CanvasZoomEnd(GtkGesture* gesture, GdkEventSequence* seq, Ihandle* ih)
{
  int x = (int)iupAttribGetDouble(ih, "_IUPGTK_GESTURE_CX");
  int y = (int)iupAttribGetDouble(ih, "_IUPGTK_GESTURE_CY");
  double scale = iupAttribGetDouble(ih, "_IUPGTK_GESTURE_SCALE");
  double dx = x - (int)iupAttribGetDouble(ih, "_IUPGTK_GESTURE_CX0");
  double dy = y - (int)iupAttribGetDouble(ih, "_IUPGTK_GESTURE_CY0");
  int state = gtk_gesture_is_recognized(gesture) ? IUP_GESTURE_END : IUP_GESTURE_CANCEL;
  (void)seq;
  gtk4CanvasFireGesture(ih, IUP_GESTURE_PINCH, state, x, y, scale, 0);
  gtk4CanvasFireGesture(ih, IUP_GESTURE_PAN, state, x, y, dx, dy);
}

static void gtk4CanvasRotateBegin(GtkGesture* gesture, GdkEventSequence* seq, Ihandle* ih)
{
  double cx = 0, cy = 0;
  (void)seq;
  gtk_gesture_get_bounding_box_center(gesture, &cx, &cy);
  iupAttribSetDouble(ih, "_IUPGTK_GESTURE_ANGLE", 0);
  gtk4CanvasFireGesture(ih, IUP_GESTURE_ROTATE, IUP_GESTURE_BEGIN, (int)cx, (int)cy, 0, 0);
}

static void gtk4CanvasRotateUpdate(GtkGesture* gesture, GdkEventSequence* seq, Ihandle* ih)
{
  double cx = 0, cy = 0, deg;
  (void)seq;
  gtk_gesture_get_bounding_box_center(gesture, &cx, &cy);
  deg = gtk_gesture_rotate_get_angle_delta(GTK_GESTURE_ROTATE(gesture)) * 180.0 / G_PI;
  iupAttribSetDouble(ih, "_IUPGTK_GESTURE_ANGLE", deg);
  gtk4CanvasFireGesture(ih, IUP_GESTURE_ROTATE, IUP_GESTURE_CHANGED, (int)cx, (int)cy, deg, 0);
}

static void gtk4CanvasRotateEnd(GtkGesture* gesture, GdkEventSequence* seq, Ihandle* ih)
{
  int x = (int)iupAttribGetDouble(ih, "_IUPGTK_GESTURE_CX");
  int y = (int)iupAttribGetDouble(ih, "_IUPGTK_GESTURE_CY");
  double deg = iupAttribGetDouble(ih, "_IUPGTK_GESTURE_ANGLE");
  int state = gtk_gesture_is_recognized(gesture) ? IUP_GESTURE_END : IUP_GESTURE_CANCEL;
  (void)seq;
  gtk4CanvasFireGesture(ih, IUP_GESTURE_ROTATE, state, x, y, deg, 0);
}

#define IUPGTK_SWIPE_MIN_VELOCITY 50.0

static int gtk4CanvasMoved(Ihandle* ih, int x, int y)
{
  int threshold = 8;
  g_object_get(gtk_widget_get_settings(ih->handle), "gtk-dnd-drag-threshold", &threshold, NULL);
  return abs(x - iupAttribGetInt(ih, "_IUPGTK_SWIPE_X")) >= threshold || abs(y - iupAttribGetInt(ih, "_IUPGTK_SWIPE_Y")) >= threshold;
}

static void gtk4CanvasSwipeBegin(GtkGesture* gesture, GdkEventSequence* seq, Ihandle* ih)
{
  double x = 0, y = 0;
  gtk_gesture_get_point(gesture, seq, &x, &y);
  iupAttribSetInt(ih, "_IUPGTK_SWIPE_X", (int)x);
  iupAttribSetInt(ih, "_IUPGTK_SWIPE_Y", (int)y);
  iupAttribSet(ih, "_IUPGTK_LONGPRESSED", NULL);
}

/* GtkGestureSwipe reports every release, a click included */
static void gtk4CanvasSwipe(GtkGestureSwipe* gesture, double vx, double vy, Ihandle* ih)
{
  double x = 0, y = 0;
  double min_velocity = IUPGTK_SWIPE_MIN_VELOCITY * gtk_widget_get_scale_factor(ih->handle);
  int dir;

  if (iupAttribGet(ih, "_IUPGTK_LONGPRESSED"))
    return;

  gtk_gesture_get_point(GTK_GESTURE(gesture), gtk_gesture_get_last_updated_sequence(GTK_GESTURE(gesture)), &x, &y);
  if (!gtk4CanvasMoved(ih, (int)x, (int)y))
    return;
  if (fabs(vx) < min_velocity && fabs(vy) < min_velocity)
    return;

  if (fabs(vx) > fabs(vy)) dir = vx > 0 ? IUP_GESTURE_SWIPE_RIGHT : IUP_GESTURE_SWIPE_LEFT;
  else                     dir = vy > 0 ? IUP_GESTURE_SWIPE_DOWN : IUP_GESTURE_SWIPE_UP;
  gtk4CanvasFireGesture(ih, IUP_GESTURE_SWIPE, IUP_GESTURE_END, (int)x, (int)y, dir, 0);
}

static void gtk4CanvasLongPress(GtkGestureLongPress* gesture, double x, double y, Ihandle* ih)
{
  (void)gesture;
  iupAttribSet(ih, "_IUPGTK_LONGPRESSED", "1");
  gtk4CanvasFireGesture(ih, IUP_GESTURE_LONGPRESS, IUP_GESTURE_END, (int)x, (int)y, 0, 0);
}

static void gtk4CanvasTap(GtkGestureClick* gesture, int n_press, double x, double y, Ihandle* ih)
{
  (void)gesture;
  if (iupAttribGet(ih, "_IUPGTK_LONGPRESSED") || gtk4CanvasMoved(ih, (int)x, (int)y))
    return;
  gtk4CanvasFireGesture(ih, IUP_GESTURE_TAP, IUP_GESTURE_END, (int)x, (int)y, (double)n_press, 0);
}

static void gtk4CanvasSetupGestures(Ihandle* ih)
{
  GtkGesture* zoom = gtk_gesture_zoom_new();
  g_signal_connect(zoom, "begin",  G_CALLBACK(gtk4CanvasZoomBegin),  ih);
  g_signal_connect(zoom, "update", G_CALLBACK(gtk4CanvasZoomUpdate), ih);
  g_signal_connect(zoom, "end",    G_CALLBACK(gtk4CanvasZoomEnd),    ih);
  gtk_widget_add_controller(ih->handle, GTK_EVENT_CONTROLLER(zoom));

  GtkGesture* rotate = gtk_gesture_rotate_new();
  g_signal_connect(rotate, "begin",  G_CALLBACK(gtk4CanvasRotateBegin),  ih);
  g_signal_connect(rotate, "update", G_CALLBACK(gtk4CanvasRotateUpdate), ih);
  g_signal_connect(rotate, "end",    G_CALLBACK(gtk4CanvasRotateEnd),    ih);
  gtk_widget_add_controller(ih->handle, GTK_EVENT_CONTROLLER(rotate));

  GtkGesture* swipe = gtk_gesture_swipe_new();
  g_signal_connect(swipe, "begin", G_CALLBACK(gtk4CanvasSwipeBegin), ih);
  g_signal_connect(swipe, "swipe", G_CALLBACK(gtk4CanvasSwipe), ih);
  gtk_widget_add_controller(ih->handle, GTK_EVENT_CONTROLLER(swipe));

  GtkGesture* longp = gtk_gesture_long_press_new();
  g_signal_connect(longp, "pressed", G_CALLBACK(gtk4CanvasLongPress), ih);
  gtk_widget_add_controller(ih->handle, GTK_EVENT_CONTROLLER(longp));

  GtkGesture* tap = gtk_gesture_click_new();
  g_signal_connect(tap, "released", G_CALLBACK(gtk4CanvasTap), ih);
  gtk_widget_add_controller(ih->handle, GTK_EVENT_CONTROLLER(tap));
}

#define IUPGTK_MAX_TOUCH 10
typedef struct { GdkEventSequence* seq; int x, y; } IgtkTouchPoint;
typedef struct { IgtkTouchPoint pts[IUPGTK_MAX_TOUCH]; } IgtkTouchState;

static int gtk4CanvasTouchSlot(IgtkTouchState* ts, GdkEventSequence* seq, int add)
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

static gboolean gtk4CanvasTouchEvent(GtkEventControllerLegacy* controller, GdkEvent* event, Ihandle* ih)
{
  GdkEventType type = gdk_event_get_event_type(event);
  IFniiis single_cb = (IFniiis)IupGetCallback(ih, "TOUCH_CB");
  IFniIIII multi_cb = (IFniIIII)IupGetCallback(ih, "MULTITOUCH_CB");
  IgtkTouchState* ts;
  int slot, x, y, primary;
  char st;
  (void)controller;

  if (type != GDK_TOUCH_BEGIN && type != GDK_TOUCH_UPDATE && type != GDK_TOUCH_END && type != GDK_TOUCH_CANCEL)
    return FALSE;
  if ((!single_cb && !multi_cb) || !iupAttribGetBoolean(ih, "TOUCH"))
    return FALSE;

  ts = (IgtkTouchState*)iupAttribGet(ih, "_IUPGTK_TOUCH_STATE");
  if (!ts) { ts = (IgtkTouchState*)calloc(1, sizeof(IgtkTouchState)); iupAttribSet(ih, "_IUPGTK_TOUCH_STATE", (char*)ts); }

  slot = gtk4CanvasTouchSlot(ts, gdk_event_get_event_sequence(event), type == GDK_TOUCH_BEGIN);
  if (slot < 0) return FALSE;
  iupgtk4EventCoords(ih->handle, event, &x, &y);
  ts->pts[slot].x = x; ts->pts[slot].y = y;
  primary = gdk_touch_event_get_emulating_pointer(event)? 1 : 0;
  st = (type == GDK_TOUCH_BEGIN)? 'D' : ((type == GDK_TOUCH_UPDATE)? 'M' : 'U');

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

  if (type == GDK_TOUCH_END || type == GDK_TOUCH_CANCEL) ts->pts[slot].seq = NULL;
  return TRUE;
}

static int gtk4CanvasMapMethod(Ihandle* ih)
{
  GtkWidget* sb_win;

  if (!ih->parent)
    return IUP_ERROR;

  ih->data->sb = iupBaseGetScrollbar(ih);

  ih->handle = g_object_new(iup_gtk4_canvas_get_type(), NULL);

  if (!ih->handle)
      return IUP_ERROR;

  ((iupGtk4Canvas*)ih->handle)->ih = ih;

  sb_win = iupgtk4NativeContainerNew();
  if (!sb_win)
    return IUP_ERROR;

  iupgtk4NativeContainerAdd(sb_win, ih->handle);
  iupgtk4NativeContainerSetIhandle(sb_win, ih);

  iupAttribSet(ih, "_IUP_EXTRAPARENT", (char*)sb_win);

  iupgtk4AddToParent(ih);

  gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(ih->handle), (GtkDrawingAreaDrawFunc)gtk4CanvasDraw, ih, NULL);

  iupgtk4SetupFocusEvents(ih->handle, ih);
  iupgtk4SetupKeyEvents(ih->handle, ih);
  iupgtk4SetupEnterLeaveEvents(ih->handle, ih);

  GtkEventController* scroll_controller = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_BOTH_AXES);
  gtk_widget_add_controller(ih->handle, scroll_controller);
  g_signal_connect(scroll_controller, "scroll", G_CALLBACK(gtk4CanvasScrollEvent), ih);

  gtk4CanvasSetupGestures(ih);

  {
    GtkEventController* touch = gtk_event_controller_legacy_new();
    g_signal_connect(touch, "event", G_CALLBACK(gtk4CanvasTouchEvent), ih);
    gtk_widget_add_controller(ih->handle, touch);
  }

  iupgtk4SetupButtonEvents(ih->handle, ih);
  iupgtk4SetupMotionEvents(ih->handle, ih);

  {
    GtkGesture* click_gesture = gtk_gesture_click_new();
    gtk_widget_add_controller(ih->handle, GTK_EVENT_CONTROLLER(click_gesture));
    g_signal_connect(click_gesture, "pressed", G_CALLBACK(gtk4CanvasButtonPressed), ih);
  }

  g_signal_connect(G_OBJECT(ih->handle), "resize", G_CALLBACK(gtk4CanvasSizeAllocate), ih);

  if (ih->iclass->is_interactive)
  {
    if (iupAttribGetBoolean(ih, "CANFOCUS"))
      iupgtk4SetCanFocus(ih->handle, 1);
  }

  if (iupAttribGetBoolean(ih, "BORDER"))
  {
    iupAttribSetInt(ih, "_IUPGTK4_BORDER", 1);
    iupgtk4NativeContainerSetBorder(sb_win, 1);
  }

  gtk_widget_realize(sb_win);

  if (ih->data->sb & IUP_SB_HORIZ)
  {
    GtkAdjustment* sb_horiz_adjust = gtk_adjustment_new(0.0, 0.0, 100.0, 1.0, 10.0, 10.0);

    GtkWidget* sb_horiz = gtk_scrollbar_new(GTK_ORIENTATION_HORIZONTAL, sb_horiz_adjust);
    iupgtk4NativeContainerAdd(sb_win, sb_horiz);
    gtk_widget_set_visible(sb_horiz, TRUE);

    g_signal_connect(G_OBJECT(sb_horiz_adjust), "value-changed", G_CALLBACK(gtk4CanvasAdjustHorizValueChanged), ih);

    gtk_widget_realize(sb_horiz);

    iupAttribSet(ih, "_IUPGTK4_SBHORIZ", (char*)sb_horiz);
  }

  if (ih->data->sb & IUP_SB_VERT)
  {
    GtkAdjustment* sb_vert_adjust = gtk_adjustment_new(0.0, 0.0, 100.0, 1.0, 10.0, 10.0);

    GtkWidget* sb_vert = gtk_scrollbar_new(GTK_ORIENTATION_VERTICAL, sb_vert_adjust);
    iupgtk4NativeContainerAdd(sb_win, sb_vert);
    gtk_widget_set_visible(sb_vert, TRUE);

    g_signal_connect(G_OBJECT(sb_vert_adjust), "value-changed", G_CALLBACK(gtk4CanvasAdjustVertValueChanged), ih);

    gtk_widget_realize(sb_vert);

    iupAttribSet(ih, "_IUPGTK4_SBVERT", (char*)sb_vert);
  }

  gtk_widget_realize(ih->handle);

  /* on Wayland the wl_surface is not usable by EGL until a content size is set */
  {
    int init_width = ih->userwidth > 0 ? ih->userwidth : (ih->naturalwidth > 0 ? ih->naturalwidth : 1);
    int init_height = ih->userheight > 0 ? ih->userheight : (ih->naturalheight > 0 ? ih->naturalheight : 1);

    gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(ih->handle), init_width);
    gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(ih->handle), init_height);
  }

  if (IupGetCallback(ih, "DROPFILES_CB"))
    iupAttribSet(ih, "DROPFILESTARGET", "YES");

  iupgtk4UpdateMnemonic(ih);

  gtk4CanvasSetBgColorAttrib(ih, iupAttribGetStr(ih, "BGCOLOR"));

  gtk4CanvasSetDXAttrib(ih, NULL);
  gtk4CanvasSetDYAttrib(ih, NULL);

  return IUP_NOERROR;
}

static void gtk4CanvasPauseWindowShortcuts(Ihandle* ih, int pause)
{
  Ihandle* dialog = IupGetDialog(ih);
  GtkWidget* window = dialog ? (GtkWidget*)dialog->handle : NULL;
  GListModel* controllers;
  guint i, n;

  if (!window)
    return;

  controllers = gtk_widget_observe_controllers(window);
  n = g_list_model_get_n_items(controllers);
  for (i = 0; i < n; i++)
  {
    GtkEventController* ctrl = g_list_model_get_item(controllers, i);
    if (GTK_IS_SHORTCUT_CONTROLLER(ctrl))
    {
      if (pause && gtk_event_controller_get_propagation_phase(ctrl) == GTK_PHASE_CAPTURE)
      {
        g_object_set_data(G_OBJECT(ctrl), "_IUPGTK4_GRAB_PAUSED", GINT_TO_POINTER(1));
        gtk_event_controller_set_propagation_phase(ctrl, GTK_PHASE_NONE);
      }
      else if (!pause && g_object_get_data(G_OBJECT(ctrl), "_IUPGTK4_GRAB_PAUSED"))
      {
        g_object_set_data(G_OBJECT(ctrl), "_IUPGTK4_GRAB_PAUSED", NULL);
        gtk_event_controller_set_propagation_phase(ctrl, GTK_PHASE_CAPTURE);
      }
    }
    g_object_unref(ctrl);
  }
  g_object_unref(controllers);
}

static void gtk4CanvasKeyboardGrabChanged(Ihandle* ih, int granted)
{
  gtk4CanvasPauseWindowShortcuts(ih, granted);
  iupCanvasKeyboardGrabChanged(ih, granted);
}

static int gtk4CanvasGetShortcutsInhibited(GObject* object)
{
  gboolean inhibited = FALSE;
  g_object_get(object, "shortcuts-inhibited", &inhibited, NULL);
  return inhibited ? 1 : 0;
}

static void gtk4CanvasShortcutsInhibited(GObject* object, GParamSpec* pspec, Ihandle* ih)
{
  int inhibited = gtk4CanvasGetShortcutsInhibited(object);
  if (inhibited != (iupAttribGet(ih, "_IUPCANVAS_GRAB_ACTIVE") != NULL))
    gtk4CanvasKeyboardGrabChanged(ih, inhibited);
  (void)pspec;
}

static int gtk4CanvasKeyboardUngrab(Ihandle* ih)
{
  GdkSurface* surface = (GdkSurface*)iupAttribGet(ih, "_IUPGTK4_GRAB_SURFACE");
  gulong id = (gulong)iupAttribGetInt(ih, "_IUPGTK4_GRAB_NOTIFY_ID");

  if (!surface)
    return 0;

  if (id)
    g_signal_handler_disconnect(surface, id);
  iupAttribSet(ih, "_IUPGTK4_GRAB_NOTIFY_ID", NULL);
  iupAttribSet(ih, "_IUPGTK4_GRAB_SURFACE", NULL);

  gdk_toplevel_restore_system_shortcuts(GDK_TOPLEVEL(surface));
  return 1;
}

IUP_SDK_API void iupdrvCanvasKeyboardGrab(Ihandle* ih, int grab)
{
  GtkNative* native;
  GdkSurface* surface;

  if (!grab)
  {
    if (gtk4CanvasKeyboardUngrab(ih) && iupAttribGet(ih, "_IUPCANVAS_GRAB_ACTIVE"))
      gtk4CanvasKeyboardGrabChanged(ih, 0);
    return;
  }

  native = gtk_widget_get_native(ih->handle);
  surface = native ? gtk_native_get_surface(native) : NULL;
  if (!surface || !GDK_IS_TOPLEVEL(surface))
  {
    gtk4CanvasKeyboardGrabChanged(ih, 0);
    return;
  }

  iupAttribSet(ih, "_IUPGTK4_GRAB_SURFACE", (char*)surface);
  iupAttribSetInt(ih, "_IUPGTK4_GRAB_NOTIFY_ID", (int)g_signal_connect(surface, "notify::shortcuts-inhibited", G_CALLBACK(gtk4CanvasShortcutsInhibited), ih));
  gdk_toplevel_inhibit_system_shortcuts(GDK_TOPLEVEL(surface), NULL);

  if (gtk4CanvasGetShortcutsInhibited(G_OBJECT(surface)) && !iupAttribGet(ih, "_IUPCANVAS_GRAB_ACTIVE"))
    gtk4CanvasKeyboardGrabChanged(ih, 1);
}

static void gtk4CanvasRelMotion(Ihandle* ih, double dx, double dy)
{
  IFndds cb = (IFndds)IupGetCallback(ih, "RELMOTION_CB");
  if (cb)
  {
    char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
    GdkDevice* pointer = gdk_seat_get_pointer(gdk_display_get_default_seat(gtk_widget_get_display(ih->handle)));
    GdkModifierType state = pointer ? gdk_device_get_modifier_state(pointer) : 0;
    iupgtk4ButtonKeySetStatus(state, 0, status, 0);
    if (cb(ih, dx, dy, status) == IUP_CLOSE)
      IupExitLoop();
  }
}

static GdkSurface* gtk4CanvasGetSurfaceRect(Ihandle* ih, int* x, int* y, int* width, int* height)
{
  GtkNative* native = gtk_widget_get_native(ih->handle);
  graphene_point_t origin = GRAPHENE_POINT_INIT(0, 0), point;
  double tx = 0, ty = 0;

  if (!native || !gtk_widget_compute_point(ih->handle, GTK_WIDGET(native), &origin, &point))
    return NULL;

  gtk_native_get_surface_transform(native, &tx, &ty);
  *x = (int)(point.x + tx);
  *y = (int)(point.y + ty);
  *width = gtk_widget_get_width(ih->handle);
  *height = gtk_widget_get_height(ih->handle);
  return gtk_native_get_surface(native);
}

IUP_DRV_API void iupgtk4CanvasLockMotion(Ihandle* ih, double x, double y)
{
  int sx, sy, width, height;
  GdkSurface* surface = gtk4CanvasGetSurfaceRect(ih, &sx, &sy, &width, &height);
  double dx = x - width / 2, dy = y - height / 2;

  if (!surface || (dx == 0 && dy == 0))
    return;

  gtk4CanvasRelMotion(ih, dx, dy);

#ifdef GDK_WINDOWING_X11
  if (iupObjectCheck(ih) && iupAttribGet(ih, "_IUPGTK4_PGRAB_X11"))
    iupgtk4X11WarpPointerInSurface(surface, sx + width / 2, sy + height / 2);
#endif
}

static int gtk4CanvasPointerUngrab(Ihandle* ih)
{
  int released = 0;

#ifdef GDK_WINDOWING_X11
  if (iupAttribGet(ih, "_IUPGTK4_PGRAB_X11"))
  {
    iupgtk4X11PointerUngrab();
    iupAttribSet(ih, "_IUPGTK4_PGRAB_X11", NULL);
    released = 1;
  }
#endif
#ifdef GDK_WINDOWING_WAYLAND
  if (iupAttribGet(ih, "_IUPGTK4_PGRAB_WAYLAND"))
  {
    iupUnixWlPointerRelease(ih);
    iupAttribSet(ih, "_IUPGTK4_PGRAB_WAYLAND", NULL);
    released = 1;
  }
#endif

  if (iupAttribGet(ih, "_IUPGTK4_PGRAB_HIDDEN"))
  {
    iupAttribSet(ih, "_IUPGTK4_PGRAB_HIDDEN", NULL);
    iupdrvBaseSetCursorAttrib(ih, iupAttribGetStr(ih, "CURSOR"));
  }

  return released;
}

IUP_SDK_API void iupdrvCanvasPointerGrab(Ihandle* ih, const char* mode)
{
  int lock = iupStrEqual(mode, "LOCK");
  int x, y, width, height;
  GdkSurface* surface;

  if (!mode)
  {
    iupAttribSet(ih, "_IUPGTK4_PGRAB_PENDING", NULL);
    if (gtk4CanvasPointerUngrab(ih) && iupAttribGet(ih, "_IUPCANVAS_PGRAB_ACTIVE"))
      iupCanvasPointerGrabChanged(ih, NULL);
    return;
  }

  surface = gtk4CanvasGetSurfaceRect(ih, &x, &y, &width, &height);
  if (!surface)
  {
    iupCanvasPointerGrabChanged(ih, NULL);
    return;
  }

  if (width <= 0 || height <= 0)
  {
    iupAttribSet(ih, "_IUPGTK4_PGRAB_PENDING", lock ? "LOCK" : "CONFINE");
    return;
  }

#ifdef GDK_WINDOWING_X11
  if (iupgtk4X11IsSurface(surface))
  {
    if (!iupgtk4X11PointerGrab(surface, x, y, width, height))
    {
      iupCanvasPointerGrabChanged(ih, NULL);
      return;
    }

    iupAttribSet(ih, "_IUPGTK4_PGRAB_X11", lock ? "LOCK" : "CONFINE");
    if (lock)
    {
      iupAttribSet(ih, "_IUPGTK4_PGRAB_HIDDEN", "1");
      iupdrvBaseSetCursorAttrib(ih, "NONE");
      iupgtk4X11WarpPointerInSurface(surface, x + width / 2, y + height / 2);
    }
    iupCanvasPointerGrabChanged(ih, mode);
    return;
  }
#endif

#ifdef GDK_WINDOWING_WAYLAND
  if (GDK_IS_WAYLAND_SURFACE(surface))
  {
    GdkDisplay* display = gdk_surface_get_display(surface);
    GdkDevice* pointer = gdk_seat_get_pointer(gdk_display_get_default_seat(display));

    if (pointer && iupUnixWlPointerGrab(ih, gdk_wayland_display_get_wl_display(display), gdk_wayland_surface_get_wl_surface(surface),
                                        gdk_wayland_device_get_wl_pointer(pointer), x, y, width, height, lock, gtk4CanvasRelMotion))
    {
      iupAttribSet(ih, "_IUPGTK4_PGRAB_WAYLAND", "1");
      if (lock)
      {
        iupAttribSet(ih, "_IUPGTK4_PGRAB_HIDDEN", "1");
        iupdrvBaseSetCursorAttrib(ih, "NONE");
      }
      return;
    }
  }
#endif

  iupCanvasPointerGrabChanged(ih, NULL);
}

static void gtk4CanvasUnMapMethod(Ihandle* ih)
{
  if (gtk4CanvasPointerUngrab(ih))
    iupAttribSet(ih, "_IUPCANVAS_PGRAB_ACTIVE", NULL);

  if (gtk4CanvasKeyboardUngrab(ih))
    iupAttribSet(ih, "_IUPCANVAS_GRAB_ACTIVE", NULL);

  int sb_layout_id = iupAttribGetInt(ih, "_IUPGTK4_SB_LAYOUT_ID");
  if (sb_layout_id)
  {
    g_source_remove(sb_layout_id);
    iupAttribSet(ih, "_IUPGTK4_SB_LAYOUT_ID", NULL);
  }

  cairo_surface_t* buffer = (cairo_surface_t*)iupAttribGet(ih, "_IUPGTK4_CANVAS_BUFFER");
  if (buffer)
  {
    cairo_surface_destroy(buffer);
    iupAttribSet(ih, "_IUPGTK4_CANVAS_BUFFER", NULL);
  }

  ((iupGtk4Canvas*)ih->handle)->ih = NULL;

  {
    int idle_id = iupAttribGetInt(ih, "_IUPGTK4_SB_IDLE");
    if (idle_id)
    {
      g_source_remove((guint)idle_id);
      iupAttribSet(ih, "_IUPGTK4_SB_IDLE", NULL);
    }
  }

  {
    IgtkTouchState* ts = (IgtkTouchState*)iupAttribGet(ih, "_IUPGTK_TOUCH_STATE");
    if (ts) { free(ts); iupAttribSet(ih, "_IUPGTK_TOUCH_STATE", NULL); }
  }

  iupdrvBaseUnMapMethod(ih);
}

IUP_SDK_API void iupdrvCanvasInitClass(Iclass* ic)
{
  ic->Map = gtk4CanvasMapMethod;
  ic->UnMap = gtk4CanvasUnMapMethod;
  ic->LayoutUpdate = gtk4CanvasLayoutUpdateMethod;

  iupClassRegisterCallback(ic, "GESTURE_CB", "iiiidd");
  iupClassRegisterCallback(ic, "TOUCH_CB", "iiis");
  iupClassRegisterCallback(ic, "MULTITOUCH_CB", "iIIII");

  iupClassRegisterAttribute(ic, "TOUCH", NULL, NULL, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "BGCOLOR", NULL, gtk4CanvasSetBgColorAttrib, IUPAF_SAMEASSYSTEM, "DLGBGCOLOR", IUPAF_DEFAULT);

  iupClassRegisterAttribute(ic, "DX", NULL, gtk4CanvasSetDXAttrib, NULL, NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "DY", NULL, gtk4CanvasSetDYAttrib, NULL, NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "POSX", iupCanvasGetPosXAttrib, gtk4CanvasSetPosXAttrib, NULL, NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "POSY", iupCanvasGetPosYAttrib, gtk4CanvasSetPosYAttrib, NULL, NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "DRAWSIZE", gtk4CanvasGetDrawSizeAttrib, NULL, NULL, NULL, IUPAF_READONLY|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "CURSOR", NULL, iupdrvBaseSetCursorAttrib, IUPAF_SAMEASSYSTEM, "ARROW", IUPAF_IHANDLENAME|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "DRAWCOLOR", NULL, NULL, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "DRAWLINEWIDTH", NULL, NULL, "1", NULL, IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "XMIN", NULL, NULL, "0.0", NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "XMAX", NULL, NULL, "1.0", NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "YMIN", NULL, NULL, "0.0", NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "YMAX", NULL, NULL, "1.0", NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "LINEX", NULL, NULL, NULL, NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "LINEY", NULL, NULL, NULL, NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "XAUTOHIDE", NULL, NULL, "YES", NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "YAUTOHIDE", NULL, NULL, "YES", NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, iupgtk4GetNativeWindowHandleName(), iupgtk4GetNativeWindowHandleAttrib, NULL, NULL, NULL, IUPAF_NO_STRING|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "CAIRO_CR", NULL, NULL, NULL, NULL, IUPAF_NO_STRING);
  iupClassRegisterAttribute(ic, "CLIPRECT", NULL, NULL, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "UPDATERECT", NULL, gtk4CanvasSetUpdateRectAttrib, NULL, NULL, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "BACKINGSTORE", NULL, NULL, "YES", NULL, IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SCROLLVISIBLE", NULL, NULL, NULL, NULL, IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
}
