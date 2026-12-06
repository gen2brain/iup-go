/** \file
 * \brief GTK4 Base Functions
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>

#include "iup.h"
#include "iupcbs.h"

#include "iup_object.h"
#include "iup_childtree.h"
#include "iup_key.h"
#include "iup_str.h"
#include "iup_class.h"
#include "iup_attrib.h"
#include "iup_image.h"
#include "iup_drv.h"
#include "iup_drvinfo.h"
#include "iup_dialog.h"
#include "iup_dlglist.h"
#include "iup_markup.h"

#include "iupgtk4_drv.h"
#include "iupgtk4_x11.h"


typedef struct _iupGtk4Fixed
{
  GtkFixed parent_instance;
  Ihandle* ih;
  int last_width;
  int last_height;
  int draw_border;
} iupGtk4Fixed;

typedef struct _iupGtk4FixedClass
{
  GtkFixedClass parent_class;
} iupGtk4FixedClass;

G_DEFINE_TYPE(iupGtk4Fixed, iup_gtk4_fixed, GTK_TYPE_FIXED)

static void iup_gtk4_fixed_snapshot(GtkWidget* widget, GtkSnapshot* snapshot)
{
  iupGtk4Fixed* fixed = (iupGtk4Fixed*)widget;

  if (fixed->draw_border)
  {
    int width = gtk_widget_get_width(widget);
    int height = gtk_widget_get_height(widget);

    if (width > 0 && height > 0)
    {
      GskRoundedRect rect;
      float border_width[4] = {1.0f, 1.0f, 1.0f, 1.0f};
      GdkRGBA border_color[4];
      GdkRGBA gray = {0.6f, 0.6f, 0.6f, 1.0f};

      border_color[0] = border_color[1] = border_color[2] = border_color[3] = gray;
      gsk_rounded_rect_init_from_rect(&rect, &GRAPHENE_RECT_INIT(0, 0, width, height), 0);
      gtk_snapshot_append_border(snapshot, &rect, border_width, border_color);
    }
  }

  GTK_WIDGET_CLASS(iup_gtk4_fixed_parent_class)->snapshot(widget, snapshot);
}

static void iup_gtk4_fixed_class_init(iupGtk4FixedClass* klass)
{
  GtkWidgetClass* widget_class = GTK_WIDGET_CLASS(klass);

  widget_class->snapshot = iup_gtk4_fixed_snapshot;
}

static void iup_gtk4_fixed_layout_allocate(GtkWidget* widget, int width, int height, int baseline)
{
  GtkWidget* child;
  iupGtk4Fixed* fixed = (iupGtk4Fixed*)widget;

  /* only a dialog ih has the data the resize path reads */
  if (fixed->ih && iupStrEqual(fixed->ih->iclass->name, "dialog") &&
      (fixed->last_width != width || fixed->last_height != height))
  {
    fixed->last_width = width;
    fixed->last_height = height;

    extern void gtk4DialogSizeAllocate(GtkWidget* widget, int width, int height, int baseline, Ihandle* ih);
    gtk4DialogSizeAllocate(widget, width, height, baseline, fixed->ih);
  }

  (void)baseline;

  for (child = gtk_widget_get_first_child(widget); child != NULL; child = gtk_widget_get_next_sibling(child))
  {
    if (GTK_IS_POPOVER(child))
      gtk_popover_present(GTK_POPOVER(child));
  }

  for (child = gtk_widget_get_first_child(widget); child != NULL; child = gtk_widget_get_next_sibling(child))
  {
    int child_x, child_y;
    int child_width, child_height;

    if (!gtk_widget_get_visible(child))
      continue;

    if (GTK_IS_NATIVE(child))
      continue;

    child_x = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(child), "_iup_x"));
    child_y = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(child), "_iup_y"));
    child_width = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(child), "_iup_width"));
    child_height = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(child), "_iup_height"));

    if (child_width <= 0 || child_height <= 0)
    {
      GtkRequisition child_req;
      gtk_widget_get_preferred_size(child, &child_req, NULL);
      if (child_width <= 0) child_width = child_req.width;
      if (child_height <= 0) child_height = child_req.height;
    }

    /* VISIBLELINES widgets may be smaller than GTK's scrolled window minimum */
    {
      const char* visiblelines_set = (const char*)g_object_get_data(G_OBJECT(child), "iup-visiblelines-set");
      if (!visiblelines_set)
      {
        int min_w, min_h;
        gtk_widget_measure(child, GTK_ORIENTATION_HORIZONTAL, -1, &min_w, NULL, NULL, NULL);
        gtk_widget_measure(child, GTK_ORIENTATION_VERTICAL, -1, &min_h, NULL, NULL, NULL);

        if (child_width < min_w) child_width = min_w;
        if (child_height < min_h) child_height = min_h;
      }
    }

    gtk_widget_allocate(child, child_width, child_height, -1, gsk_transform_translate(NULL, &GRAPHENE_POINT_INIT(child_x, child_y)));
  }
}

static void iup_gtk4_fixed_layout_measure(GtkWidget* widget, GtkOrientation orientation, int for_size,
                                           int* minimum, int* natural,
                                           int* minimum_baseline, int* natural_baseline)
{
  GtkWidget* child;
  int max_size = 0;
  iupGtk4Fixed* fixed = (iupGtk4Fixed*)widget;

  (void)for_size;

  if (fixed->ih && (iupStrEqual(fixed->ih->iclass->name, "dialog") || fixed->ih->iclass->nativetype == IUP_TYPECANVAS))
  {
    *minimum = 1;
    *natural = 1;
    if (minimum_baseline) *minimum_baseline = -1;
    if (natural_baseline) *natural_baseline = -1;
    return;
  }

  for (child = gtk_widget_get_first_child(widget); child != NULL; child = gtk_widget_get_next_sibling(child))
  {
    if (!gtk_widget_get_visible(child))
      continue;

    if (GTK_IS_NATIVE(child))
      continue;

    if (G_TYPE_CHECK_INSTANCE_TYPE(child, iup_gtk4_fixed_get_type()))
      continue;

    int child_pos, child_size;
    int child_min, child_nat;

    gtk_widget_measure(child, orientation, -1, &child_min, &child_nat, NULL, NULL);

    if (orientation == GTK_ORIENTATION_HORIZONTAL)
    {
      child_pos = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(child), "_iup_x"));
      child_size = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(child), "_iup_width"));
    }
    else
    {
      child_pos = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(child), "_iup_y"));
      child_size = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(child), "_iup_height"));
    }

    if (child_size <= 0)
      child_size = child_nat;

    const char* visiblelines_set = (const char*)g_object_get_data(G_OBJECT(child), "iup-visiblelines-set");
    if (!visiblelines_set && child_size < child_min)
      child_size = child_min;

    int extent = child_pos + child_size;
    if (extent > max_size)
      max_size = extent;
  }

  *minimum = max_size;
  *natural = max_size;
  if (minimum_baseline) *minimum_baseline = -1;
  if (natural_baseline) *natural_baseline = -1;
}

static void iup_gtk4_fixed_init(iupGtk4Fixed* fixed)
{
  GtkLayoutManager* layout;

  fixed->ih = NULL;
  fixed->last_width = 0;
  fixed->last_height = 0;
  fixed->draw_border = 0;

  layout = gtk_custom_layout_new(
    (GtkCustomRequestModeFunc)NULL,
    (GtkCustomMeasureFunc)iup_gtk4_fixed_layout_measure,
    (GtkCustomAllocateFunc)iup_gtk4_fixed_layout_allocate
  );
  gtk_widget_set_layout_manager(GTK_WIDGET(fixed), layout);
}

static void iup_gtk4_fixed_put(iupGtk4Fixed* fixed, GtkWidget* widget, int x, int y)
{
  gtk_widget_set_parent(widget, GTK_WIDGET(fixed));

  g_object_set_data(G_OBJECT(widget), "_iup_x", GINT_TO_POINTER(x));
  g_object_set_data(G_OBJECT(widget), "_iup_y", GINT_TO_POINTER(y));
}

static void iup_gtk4_fixed_move(iupGtk4Fixed* fixed, GtkWidget* widget, int x, int y, int width, int height)
{
  (void)fixed;

  g_object_set_data(G_OBJECT(widget), "_iup_x", GINT_TO_POINTER(x));
  g_object_set_data(G_OBJECT(widget), "_iup_y", GINT_TO_POINTER(y));
  g_object_set_data(G_OBJECT(widget), "_iup_width", GINT_TO_POINTER(width));
  g_object_set_data(G_OBJECT(widget), "_iup_height", GINT_TO_POINTER(height));

  gtk_widget_queue_allocate(GTK_WIDGET(fixed));
}

IUP_DRV_API GtkWidget* iupgtk4NativeContainerNew(void)
{
  return g_object_new(iup_gtk4_fixed_get_type(), NULL);
}

IUP_DRV_API void iupgtk4NativeContainerSetIhandle(GtkWidget* container, Ihandle* ih)
{
  iupGtk4Fixed* fixed = (iupGtk4Fixed*)container;
  fixed->ih = ih;
}

IUP_DRV_API void iupgtk4NativeContainerAdd(GtkWidget* container, GtkWidget* widget)
{
  iup_gtk4_fixed_put((iupGtk4Fixed*)container, widget, 0, 0);
}

IUP_DRV_API void iupgtk4NativeContainerMove(GtkWidget* container, GtkWidget* widget, int x, int y)
{
  iup_gtk4_fixed_move((iupGtk4Fixed*)container, widget, x, y, 0, 0);
}

IUP_DRV_API void iupgtk4NativeContainerSetBounds(GtkWidget* container, GtkWidget* widget, int x, int y, int width, int height)
{
  iup_gtk4_fixed_move((iupGtk4Fixed*)container, widget, x, y, width, height);
}

IUP_DRV_API void iupgtk4FixedMove(iupGtk4Fixed* fixed, GtkWidget* widget, int x, int y)
{
  iup_gtk4_fixed_move(fixed, widget, x, y, 0, 0);
}

IUP_DRV_API void iupgtk4NativeContainerSetBorder(GtkWidget* container, int enable)
{
  if (G_TYPE_CHECK_INSTANCE_TYPE(container, iup_gtk4_fixed_get_type()))
  {
    iupGtk4Fixed* fixed = (iupGtk4Fixed*)container;
    fixed->draw_border = enable;
    gtk_widget_queue_draw(container);
  }
}

static int gtk4IsFixed(GtkWidget* widget)
{
  return G_TYPE_CHECK_INSTANCE_TYPE(widget, iup_gtk4_fixed_get_type());
}

static GtkWidget* gtk4GetNativeParent(Ihandle* ih)
{
  GtkWidget* widget = iupChildTreeGetNativeParentHandle(ih);
  int step = 0;

  if (widget && G_TYPE_CHECK_INSTANCE_TYPE(widget, GTK_TYPE_BOX))
  {
    Ihandle* dialog = ih->parent;
    while (dialog && !iupStrEqual(dialog->iclass->name, "dialog"))
      dialog = dialog->parent;

    if (dialog)
    {
      GtkWidget* menu_box = (GtkWidget*)iupAttribGet(dialog, "_IUPGTK4_MENU_BOX");
      if (menu_box == widget)
      {
        GtkWidget* inner_parent = (GtkWidget*)iupAttribGet(dialog, "_IUPGTK4_INNER_PARENT");
        return inner_parent;
      }
    }
  }

  while (widget && !gtk4IsFixed(widget))
  {
    step++;
    widget = gtk_widget_get_parent(widget);
  }

  return widget;
}

IUP_DRV_API const char* iupgtk4GetWidgetClassName(GtkWidget* widget)
{
  return G_OBJECT_TYPE_NAME(widget);
}

IUP_DRV_API void iupgtk4UpdateMnemonic(Ihandle* ih)
{
  GtkLabel* label = (GtkLabel*)iupAttribGet(ih, "_IUPGTK4_LABELMNEMONIC");
  if (label) gtk_label_set_mnemonic_widget(label, ih->handle);
}

IUP_SDK_API void iupdrvActivate(Ihandle* ih)
{
  gtk_widget_activate(ih->handle);
}

IUP_SDK_API void iupdrvReparent(Ihandle* ih)
{
  GtkWidget* old_parent;
  GtkWidget* new_parent = gtk4GetNativeParent(ih);
  GtkWidget* widget;
  GtkWidget* extraparent;

  if (!ih->handle || !GTK_IS_WIDGET(ih->handle))
  {
    return;
  }

  extraparent = (GtkWidget*)iupAttribGet(ih, "_IUP_EXTRAPARENT");
  if (extraparent && GTK_IS_WIDGET(extraparent))
    widget = extraparent;
  else
    widget = ih->handle;

  if (!new_parent || !GTK_IS_WIDGET(new_parent))
  {
    return;
  }

  old_parent = gtk_widget_get_parent(widget);

  if (old_parent != new_parent)
  {
    if (old_parent)
    {
      g_object_ref(widget);
      gtk_widget_unparent(widget);
    }
    gtk_widget_set_parent(widget, new_parent);
    gtk_widget_realize(widget);

    if (old_parent)
    {
      g_object_unref(widget);
    }
  }
}

IUP_DRV_API void iupgtk4AddToParent(Ihandle* ih)
{
  GtkWidget* parent = gtk4GetNativeParent(ih);
  GtkWidget* widget = (GtkWidget*)iupAttribGet(ih, "_IUP_EXTRAPARENT");
  if (!widget) widget = ih->handle;

  iupgtk4NativeContainerAdd(parent, widget);
}

IUP_DRV_API void iupgtk4SetPosSize(GtkWidget* parent, GtkWidget* widget, int x, int y, int width, int height)
{
  if (width > 0 && height > 0)
    iupgtk4NativeContainerSetBounds(parent, widget, x, y, width, height);
  else
    iupgtk4NativeContainerMove(parent, widget, x, y);
}

IUP_SDK_API void iupdrvBaseLayoutUpdateMethod(Ihandle* ih)
{
  GtkWidget* parent = gtk4GetNativeParent(ih);
  GtkWidget* widget = (GtkWidget*)iupAttribGet(ih, "_IUP_EXTRAPARENT");
  if (!widget) widget = ih->handle;

  int visiblelines = iupAttribGetInt(ih, "VISIBLELINES");
  if (visiblelines > 0)
  {
    if (GTK_IS_FIXED(widget))
    {
      GtkWidget* entry = (GtkWidget*)iupAttribGet(ih, "_IUPGTK4_ENTRY");
      GtkWidget* scrolled_window = (GtkWidget*)iupAttribGet(ih, "_IUPGTK4_SCROLLED_WINDOW");

      if (entry && scrolled_window)
      {
        int entry_height = iupAttribGetInt(ih, "_IUPGTK4_ENTRY_HEIGHT");

        gtk_widget_set_size_request(entry, ih->currentwidth, entry_height);

        int sw_width, sw_height;
        gtk_widget_get_size_request(scrolled_window, &sw_width, &sw_height);
        gtk_widget_set_size_request(scrolled_window, ih->currentwidth, sw_height);
      }
    }
  }

  iupgtk4SetPosSize(parent, widget, ih->x, ih->y, ih->currentwidth, ih->currentheight);
}

IUP_SDK_API void iupdrvBaseUnMapMethod(Ihandle* ih)
{
  GtkWidget* widget = (GtkWidget*)iupAttribGet(ih, "_IUP_EXTRAPARENT");
  if (!widget) widget = ih->handle;

  if (!widget)
    return;

  GtkWidget* parent = NULL;
  if (GTK_IS_WIDGET(widget))
    parent = gtk_widget_get_parent(widget);

  if (!parent && GTK_IS_WIDGET(widget) && !GTK_IS_WINDOW(widget))
    return;

  if (GTK_IS_WIDGET(widget))
    gtk_widget_set_visible(widget, FALSE);

  if (GTK_IS_WIDGET(widget))
    gtk_widget_unrealize(widget);

  if (GTK_IS_WIDGET(widget) && parent)
    gtk_widget_unparent(widget);
}

IUP_SDK_API void iupdrvPostRedraw(Ihandle* ih)
{
  if (iupAttribGet(ih, "_IUPGTK4_RETAIN"))
    iupAttribSet(ih, "_IUPGTK4_UPDATERECT", "ALL");
  gtk_widget_queue_draw(ih->handle);
}

IUP_SDK_API void iupdrvRedrawNow(Ihandle* ih)
{
  iupdrvPostRedraw(ih);
}

IUP_DRV_API GtkWidget* iupgtk4NativeGetContent(GtkNative* native)
{
#ifdef GDK_WINDOWING_X11
  if (iupgtk4X11IsBackend())
    return GTK_WIDGET(native);
#endif

  if (GTK_IS_WINDOW(native))
  {
    GtkWidget* child = gtk_window_get_child(GTK_WINDOW(native));
    if (child)
      return child;
  }

  return GTK_WIDGET(native);
}

#ifdef GDK_WINDOWING_X11
static void gtk4NativeGetScreenOffset(GtkNative* native, double* dx, double* dy)
{
  *dx = 0;
  *dy = 0;

  if (iupgtk4X11IsBackend())
  {
    GdkSurface* surface = gtk_native_get_surface(native);
    if (surface)
    {
      double native_x, native_y;
      int win_x = 0, win_y = 0;
      gtk_native_get_surface_transform(native, &native_x, &native_y);
      iupgtk4X11GetWindowPosition(surface, &win_x, &win_y);
      *dx = native_x + win_x;
      *dy = native_y + win_y;
    }
  }
}
#endif

IUP_SDK_API void iupdrvScreenToClient(Ihandle* ih, int* x, int* y)
{
  GtkNative* native = gtk_widget_get_native(ih->handle);
  if (native)
  {
    graphene_rect_t bounds;

#ifdef GDK_WINDOWING_X11
    {
      double dx, dy;
      gtk4NativeGetScreenOffset(native, &dx, &dy);
      *x -= (int)dx;
      *y -= (int)dy;
    }
#endif

    if (gtk_widget_compute_bounds(ih->handle, iupgtk4NativeGetContent(native), &bounds))
    {
      *x -= (int)bounds.origin.x;
      *y -= (int)bounds.origin.y;
    }
  }
}

IUP_SDK_API void iupdrvClientToScreen(Ihandle* ih, int* x, int* y)
{
  GtkNative* native = gtk_widget_get_native(ih->handle);
  if (native)
  {
    graphene_rect_t bounds;

    if (gtk_widget_compute_bounds(ih->handle, iupgtk4NativeGetContent(native), &bounds))
    {
      *x += (int)bounds.origin.x;
      *y += (int)bounds.origin.y;
    }

#ifdef GDK_WINDOWING_X11
    {
      double dx, dy;
      gtk4NativeGetScreenOffset(native, &dx, &dy);
      *x += (int)dx;
      *y += (int)dy;
    }
#endif
  }
}

IUP_DRV_API char* iupgtk4StrEscapeUnderline(const char* str)
{
  int count = 0;
  const char* p;
  char* out, *q;

  for (p = str; *p; p++)
    if (*p == '_')
      count++;

  if (!count)
    return NULL;

  out = (char*)malloc(strlen(str) + count + 1);
  for (p = str, q = out; *p; p++)
  {
    *q++ = *p;
    if (*p == '_')
      *q++ = '_';
  }
  *q = 0;
  return out;
}

IUP_DRV_API int iupgtk4SetMnemonicTitle(Ihandle* ih, GtkLabel* label, const char* value)
{
  char c = '_';
  char* str;
  char* escaped;
  const char* source;

  if (!value)
    value = "";

  escaped = strchr(value, '&') ? iupgtk4StrEscapeUnderline(value) : NULL;
  source = escaped ? escaped : value;
  str = iupStrProcessMnemonic(source, &c, 1);
  if (str != source)
  {
    gtk_label_set_text_with_mnemonic(label, iupgtk4StrConvertToSystem(str));
    free(str);
    free(escaped);
    return 1;
  }
  else
  {
    if (iupAttribGetBoolean(ih, "MARKUP"))
    {
      char* pango = iupMarkupToPango(str);
      gtk_label_set_markup(label, iupgtk4StrConvertToSystem(pango));
      free(pango);
    }
    else
    {
      gtk_label_set_text(label, iupgtk4StrConvertToSystem(str));
    }
  }
  return 0;
}

IUP_SDK_API int iupdrvBaseSetZorderAttrib(Ihandle* ih, const char* value)
{
  (void)ih;
  (void)value;
  return 0;
}

IUP_SDK_API void iupdrvSetVisible(Ihandle* ih, int enable)
{
  GtkWidget* container = (GtkWidget*)iupAttribGet(ih, "_IUP_EXTRAPARENT");

  if (!ih->handle || !GTK_IS_WIDGET(ih->handle))
    return;

  gtk_widget_set_visible(ih->handle, enable);
  if (container && GTK_IS_WIDGET(container))
    gtk_widget_set_visible(container, enable);
}

IUP_SDK_API int iupdrvIsVisible(Ihandle* ih)
{
  if (!ih->handle || !GTK_IS_WIDGET(ih->handle))
    return 0;

  GtkWidget* widget = (GtkWidget*)ih->handle;
  while (widget)
  {
    if (!gtk_widget_get_visible(widget))
      return 0;
    widget = gtk_widget_get_parent(widget);
  }
  return 1;
}

IUP_SDK_API int iupdrvIsActive(Ihandle* ih)
{
  if (!ih->handle || !GTK_IS_WIDGET(ih->handle))
    return 0;

  return gtk_widget_is_sensitive(ih->handle);
}

static void gtk4UnsetFocusInside(GtkWidget* widget, int save)
{
  GtkRoot* root = gtk_widget_get_root(widget);
  GtkWidget* focus = root ? gtk_root_get_focus(root) : NULL;

  if (focus && (focus == widget || gtk_widget_is_ancestor(focus, widget)))
  {
    if (save)
      g_object_set_data_full(G_OBJECT(root), "iup-inactive-focus", g_object_ref(focus), g_object_unref);
    gtk_root_set_focus(root, NULL);
  }
}

static void gtk4RestoreFocus(GtkWidget* widget)
{
  GtkRoot* root = gtk_widget_get_root(widget);
  GtkWidget* focus;

  if (!root)
    return;

  focus = (GtkWidget*)g_object_steal_data(G_OBJECT(root), "iup-inactive-focus");
  if (!focus)
    return;

  if (!gtk_root_get_focus(root) && gtk_widget_get_root(focus) == root &&
      gtk_widget_is_sensitive(focus) && gtk_widget_get_visible(focus))
  {
    if (GTK_IS_TEXT(focus))
      gtk_text_grab_focus_without_selecting(GTK_TEXT(focus));
    else
      gtk_widget_grab_focus(focus);
  }

  g_object_unref(focus);
}

IUP_SDK_API void iupdrvSetActive(Ihandle* ih, int enable)
{
  GtkWidget* container = (GtkWidget*)iupAttribGet(ih, "_IUP_EXTRAPARENT");
  int is_dialog = ih->iclass->nativetype == IUP_TYPEDIALOG;

  if (!ih->handle || !GTK_IS_WIDGET(ih->handle))
    return;

  if (!enable)
    gtk4UnsetFocusInside(container && GTK_IS_WIDGET(container) ? container : ih->handle, is_dialog);

  if (container && GTK_IS_WIDGET(container))
    gtk_widget_set_sensitive(container, enable);
  gtk_widget_set_sensitive(ih->handle, enable);

  if (enable && is_dialog)
    gtk4RestoreFocus(ih->handle);
}

IUP_DRV_API void iupgtk4ColorSetRGB(GdkRGBA* color, unsigned char r, unsigned char g, unsigned char b)
{
  color->red = iupgtk4ColorToDouble(r);
  color->green = iupgtk4ColorToDouble(g);
  color->blue = iupgtk4ColorToDouble(b);
  color->alpha = 1.0;
}

IUP_DRV_API void iupgtk4SetBgColor(InativeHandle* handle, unsigned char r, unsigned char g, unsigned char b)
{
  int is_txt = 0;

  if (GTK_IS_TEXT_VIEW(handle) || GTK_IS_ENTRY(handle))
    is_txt = 1;

  iupgtk4CssSetWidgetBgColor(handle, r, g, b, is_txt);
}

IUP_DRV_API void iupgtk4SetFgColor(InativeHandle* handle, unsigned char r, unsigned char g, unsigned char b)
{
  iupgtk4CssSetWidgetFgColor(handle, r, g, b);
}

IUP_SDK_API int iupdrvBaseSetBgColorAttrib(Ihandle* ih, const char* value)
{
  unsigned char r, g, b;
  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;

  iupgtk4SetBgColor(ih->handle, r, g, b);
  return 1;
}

IUP_SDK_API int iupdrvBaseSetFgColorAttrib(Ihandle* ih, const char* value)
{
  unsigned char r, g, b;
  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;

  iupgtk4SetFgColor(ih->handle, r, g, b);
  return 1;
}

static GdkCursor* gtk4GetCursor(const char* name)
{
  static struct {
    const char* iupname;
    const char* sysname;
  } table[] = {
    { "NONE",      "none"},
    { "NULL",      "none"},
    { "ARROW",     "default"},
    { "BUSY",      "wait"},
    { "CROSS",     "crosshair"},
    { "HAND",      "pointer"},
    { "HELP",      "help"},
    { "IUP",       "help"},
    { "MOVE",      "move"},
    { "PEN",       "pencil"},
    { "RESIZE_N",  "n-resize"},
    { "RESIZE_S",  "s-resize"},
    { "RESIZE_NS", "ns-resize"},
    { "SPLITTER_HORIZ", "ns-resize"},
    { "RESIZE_W",  "w-resize"},
    { "RESIZE_E",  "e-resize"},
    { "RESIZE_WE", "ew-resize"},
    { "SPLITTER_VERT", "ew-resize"},
    { "RESIZE_NE", "ne-resize"},
    { "RESIZE_SE", "se-resize"},
    { "RESIZE_NW", "nw-resize"},
    { "RESIZE_SW", "sw-resize"},
    { "TEXT",      "text"},
    { "UPARROW",   "default"}
  };

  GdkCursor* cur;
  int i, count = sizeof(table) / sizeof(table[0]);

  for (i = 0; i < count; i++)
  {
    if (iupStrEqualNoCase(name, table[i].iupname))
      return gdk_cursor_new_from_name(table[i].sysname, NULL);
  }

  cur = iupImageGetCursor(name);
  if (cur && iupImageGetImageFromName(name))
    g_object_ref(cur);

  return cur;
}

IUP_SDK_API int iupdrvBaseSetCursorAttrib(Ihandle* ih, const char* value)
{
  GdkCursor* cur = gtk4GetCursor(value);

  gtk_widget_set_cursor(ih->handle, cur);

  if (cur)
    g_object_unref(cur);

  return 1;
}

IUP_SDK_API int iupdrvGetScrollbarSize(void)
{
  static int size = 0;

  if (size == 0)
  {
    GtkWidget* sb = gtk_scrollbar_new(GTK_ORIENTATION_VERTICAL, NULL);
    int min_width, nat_width;

    gtk_widget_measure(sb, GTK_ORIENTATION_HORIZONTAL, -1, &min_width, &nat_width, NULL, NULL);
    size = nat_width;

    g_object_ref_sink(sb);
    g_object_unref(sb);
  }

  return size;
}

IUP_SDK_API void iupdrvBaseRegisterCommonAttrib(Iclass* ic)
{
  iupClassRegisterAttribute(ic, iupgtk4GetNativeFontIdName(), iupgtk4GetFontIdAttrib, NULL, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT | IUPAF_NO_STRING);
  iupClassRegisterAttribute(ic, "PANGOFONTDESC", iupgtk4GetPangoFontDescAttrib, NULL, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT | IUPAF_NO_STRING);
  iupClassRegisterAttribute(ic, "PANGOLAYOUT", iupgtk4GetPangoLayoutAttrib, NULL, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT | IUPAF_NO_STRING);
}

IUP_SDK_API void iupdrvBaseRegisterVisualAttrib(Iclass* ic)
{
  iupClassRegisterAttribute(ic, "TIPMARKUP", NULL, NULL, IUPAF_SAMEASSYSTEM, NULL, IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "TIPICON", NULL, NULL, IUPAF_SAMEASSYSTEM, NULL, IUPAF_DEFAULT);
}

IUP_SDK_API void iupdrvWarpPointer(int x, int y)
{
  iupdrvAddScreenOffset(&x, &y, 1);
#ifdef GDK_WINDOWING_X11
  if (iupgtk4X11IsBackend() && iupgtk4X11WarpPointer(x, y))
    return;
#endif
  (void)x;
  (void)y;
}

IUP_SDK_API void iupdrvSendKey(int key, int press)
{
  (void)key;
  (void)press;
}

IUP_SDK_API void iupdrvSendMouse(int x, int y, int bt, int status)
{
  (void)x;
  (void)y;
  (void)bt;
  (void)status;
}

IUP_DRV_API void iupgtk4ClearSizeStyleCSS(GtkWidget* widget)
{
  iupgtk4CssClearWidgetStyle(widget);
}

IUP_DRV_API void iupgtk4SetMargin(GtkWidget* widget, int horiz_padding, int vert_padding)
{
  iupgtk4CssSetWidgetPadding(widget, horiz_padding, vert_padding);
}

IUP_DRV_API GdkSurface* iupgtk4GetSurface(GtkWidget* widget)
{
  GtkNative* native;

  if (!widget)
    return NULL;

  native = gtk_widget_get_native(widget);
  if (!native)
    return NULL;

  return gtk_native_get_surface(native);
}

IUP_DRV_API void iupgtk4SurfaceGetPointer(GdkSurface* surface, double* x, double* y, GdkModifierType* mask)
{
  GdkDevice* device;

  if (!surface)
    return;

  device = gdk_seat_get_pointer(gdk_display_get_default_seat(gdk_surface_get_display(surface)));
  gdk_surface_get_device_position(surface, device, x, y, mask);
}

IUP_DRV_API int iupgtk4MeasureDarkMode(void)
{
  GtkWidget* temp_window;
  GdkRGBA fg;
  double fg_lum;
  int is_dark;

  /* a dark theme has a light foreground */
  temp_window = gtk_window_new();
  gtk_widget_realize(temp_window);

  gtk_widget_get_color(temp_window, &fg);

  fg_lum = 0.2126 * fg.red + 0.7152 * fg.green + 0.0722 * fg.blue;
  is_dark = (fg_lum > 0.5) ? 1 : 0;

  gtk_window_destroy(GTK_WINDOW(temp_window));

  return is_dark;
}

IUP_SDK_API void iupdrvSleep(int time)
{
  g_usleep(time*1000);
}

IUP_SDK_API unsigned int iupdrvGetTickCount(void)
{
  return (unsigned int)(g_get_monotonic_time() / 1000);
}

IUP_SDK_API void iupdrvSetAccessibleTitle(Ihandle* ih, const char* title)
{
  GtkWidget* widget = (GtkWidget*)iupAttribGet(ih, "_IUP_EXTRAPARENT");
  if (!widget)
    widget = (GtkWidget*)ih->handle;

  if (!widget || !GTK_IS_WIDGET(widget))
    return;

  if (!title || title[0] == 0)
    gtk_accessible_update_property(GTK_ACCESSIBLE(widget), GTK_ACCESSIBLE_PROPERTY_LABEL, "", -1);
  else
    gtk_accessible_update_property(GTK_ACCESSIBLE(widget), GTK_ACCESSIBLE_PROPERTY_LABEL, title, -1);
}

IUP_SDK_API void iupdrvSetAccessibleDescription(Ihandle* ih, const char* description)
{
  GtkWidget* widget = (GtkWidget*)iupAttribGet(ih, "_IUP_EXTRAPARENT");
  if (!widget)
    widget = (GtkWidget*)ih->handle;

  if (!widget || !GTK_IS_WIDGET(widget))
    return;

  if (!description || description[0] == 0)
    gtk_accessible_update_property(GTK_ACCESSIBLE(widget), GTK_ACCESSIBLE_PROPERTY_DESCRIPTION, "", -1);
  else
    gtk_accessible_update_property(GTK_ACCESSIBLE(widget), GTK_ACCESSIBLE_PROPERTY_DESCRIPTION, description, -1);
}

IUP_DRV_API int iupgtk4IsVisible(GtkWidget* widget)
{
  if (!widget || !GTK_IS_WIDGET(widget))
    return 0;

  return gtk_widget_get_visible(widget) && gtk_widget_get_child_visible(widget);
}

static void gtk4EnterNotify(GtkEventControllerMotion* controller, double x, double y, Ihandle* ih)
{
  Icallback cb;
  (void)controller;
  (void)x;
  (void)y;

  if (!iupObjectCheck(ih))
    return;

  cb = IupGetCallback(ih, "ENTERWINDOW_CB");
  if (cb)
    cb(ih);
}

static void gtk4LeaveNotify(GtkEventControllerMotion* controller, Ihandle* ih)
{
  Icallback cb;
  (void)controller;

  if (!iupObjectCheck(ih))
    return;

  cb = IupGetCallback(ih, "LEAVEWINDOW_CB");
  if (cb)
    cb(ih);
}

IUP_DRV_API void iupgtk4SetupEnterLeaveEvents(GtkWidget* widget, Ihandle* ih)
{
  GtkEventController* motion_controller = gtk_event_controller_motion_new();
  gtk_widget_add_controller(widget, motion_controller);
  g_signal_connect(motion_controller, "enter", G_CALLBACK(gtk4EnterNotify), ih);
  g_signal_connect(motion_controller, "leave", G_CALLBACK(gtk4LeaveNotify), ih);
}

static int gtk4MapButton(int button)
{
  return (button == 8 || button == 9) ? button - 4 : button;
}

IUP_DRV_API void iupgtk4ButtonPressed(GtkGestureClick* gesture, int n_press, double x, double y, Ihandle* ih)
{
  IFniiiis cb = (IFniiiis)IupGetCallback(ih, "BUTTON_CB");
  if (cb)
  {
    int button = gtk4MapButton(gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(gesture)));
    int b = IUP_BUTTON1 + (button - 1);
    int doubleclick = (n_press == 2) ? 1 : 0;
    char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
    GdkModifierType state = gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(gesture));

    iupgtk4ButtonKeySetStatus(state, button, status, doubleclick);

    int ret = cb(ih, b, 1, (int)x, (int)y, status);
    if (ret == IUP_CLOSE)
      IupExitLoop();
    else if (ret == IUP_IGNORE)
    {
      gtk_gesture_set_state(GTK_GESTURE(gesture), GTK_EVENT_SEQUENCE_CLAIMED);
    }
  }
}

IUP_DRV_API void iupgtk4ButtonReleased(GtkGestureClick* gesture, int n_press, double x, double y, Ihandle* ih)
{
  IFniiiis cb = (IFniiiis)IupGetCallback(ih, "BUTTON_CB");
  if (cb)
  {
    int button = gtk4MapButton(gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(gesture)));
    int b = IUP_BUTTON1 + (button - 1);
    char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
    GdkModifierType state = gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(gesture));

    iupgtk4ButtonKeySetStatus(state, button, status, 0);

    int ret = cb(ih, b, 0, (int)x, (int)y, status);
    if (ret == IUP_CLOSE)
      IupExitLoop();
    else if (ret == IUP_IGNORE)
      gtk_gesture_set_state(GTK_GESTURE(gesture), GTK_EVENT_SEQUENCE_CLAIMED);
  }

  (void)n_press;
}

static void gtk4MotionNotify(GtkEventControllerMotion* controller, double x, double y, Ihandle* ih)
{
  IFniis cb;

  if (iupStrEqual(iupAttribGet(ih, "_IUPGTK4_PGRAB_X11"), "LOCK"))
  {
    iupgtk4CanvasLockMotion(ih, x, y);
    return;
  }

  cb = (IFniis)IupGetCallback(ih, "MOTION_CB");
  if (cb)
  {
    char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
    GdkModifierType state = gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(controller));

    iupgtk4ButtonKeySetStatus(state, 0, status, 0);

    cb(ih, (int)x, (int)y, status);
  }
}

IUP_DRV_API void iupgtk4SetupButtonEvents(GtkWidget* widget, Ihandle* ih)
{
  GtkGesture* click_gesture = gtk_gesture_click_new();
  gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click_gesture), 0);
  gtk_widget_add_controller(widget, GTK_EVENT_CONTROLLER(click_gesture));

  g_signal_connect(click_gesture, "pressed", G_CALLBACK(iupgtk4ButtonPressed), ih);
  g_signal_connect(click_gesture, "released", G_CALLBACK(iupgtk4ButtonReleased), ih);
}

/* GTK4 events carry surface coordinates; translate to the widget */
IUP_DRV_API void iupgtk4EventCoords(GtkWidget* widget, GdkEvent* event, int* ox, int* oy)
{
  double sx = 0, sy = 0;
  GtkNative* native = gtk_widget_get_native(widget);
  if ((!gdk_event_get_position(event, &sx, &sy) || sx != sx || sy != sy) && native)
    iupgtk4SurfaceGetPointer(gtk_native_get_surface(native), &sx, &sy, NULL);
  *ox = (int)sx; *oy = (int)sy;
  if (native)
  {
    double nx = 0, ny = 0;
    graphene_point_t in, out;
    gtk_native_get_surface_transform(native, &nx, &ny);
    in.x = (float)(sx - nx); in.y = (float)(sy - ny);
    if (gtk_widget_compute_point(GTK_WIDGET(native), widget, &in, &out)) { *ox = (int)out.x; *oy = (int)out.y; }
  }
}

static gboolean gtk4ButtonReleaseEvent(GtkEventControllerLegacy* controller, GdkEvent* event, Ihandle* ih)
{
  IFniiiis cb = (IFniiiis)IupGetCallback(ih, "BUTTON_CB");
  if (cb && gdk_event_get_event_type(event) == GDK_BUTTON_RELEASE)
  {
    int button = gtk4MapButton((int)gdk_button_event_get_button(event));
    char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
    int x, y;

    iupgtk4EventCoords(ih->handle, event, &x, &y);
    iupgtk4ButtonKeySetStatus(gdk_event_get_modifier_state(event), button, status, 0);

    if (cb(ih, IUP_BUTTON1 + (button - 1), 0, x, y, status) == IUP_CLOSE)
      IupExitLoop();
  }

  (void)controller;
  return FALSE;
}

/* the inner GtkText of an entry claims the click, so the release comes from the raw event */
IUP_DRV_API void iupgtk4SetupEntryButtonEvents(GtkWidget* widget, Ihandle* ih)
{
  GtkGesture* click_gesture = gtk_gesture_click_new();
  GtkEventController* legacy = gtk_event_controller_legacy_new();

  gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click_gesture), 0);
  gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(click_gesture), GTK_PHASE_CAPTURE);
  gtk_widget_add_controller(widget, GTK_EVENT_CONTROLLER(click_gesture));
  g_signal_connect(click_gesture, "pressed", G_CALLBACK(iupgtk4ButtonPressed), ih);

  gtk_event_controller_set_propagation_phase(legacy, GTK_PHASE_CAPTURE);
  gtk_widget_add_controller(widget, legacy);
  g_signal_connect(legacy, "event", G_CALLBACK(gtk4ButtonReleaseEvent), ih);
}

IUP_DRV_API void iupgtk4SetupMotionEvents(GtkWidget* widget, Ihandle* ih)
{
  GtkEventController* motion = gtk_event_controller_motion_new();
  gtk_widget_add_controller(widget, motion);

  g_signal_connect(motion, "motion", G_CALLBACK(gtk4MotionNotify), ih);
}

IUP_DRV_API char* iupgtk4StrConvertToSystemLen(const char* str, int* len)
{
  (void)len;
  return (char*)str;
}

IUP_DRV_API char* iupgtk4StrConvertFromFilename(const char* str)
{
  return (char*)str;
}

IUP_DRV_API char* iupgtk4StrConvertToFilename(const char* str)
{
  return (char*)str;
}

IUP_DRV_API const char* iupgtk4GetNativeFontIdName(void)
{
  return "PANGOFONTDESC";
}

IUP_DRV_API GtkWindow* iupgtk4GetTransientFor(Ihandle* ih)
{
  InativeHandle* parent = iupDialogGetNativeParent(ih);
  if (parent)
    return (GtkWindow*)parent;

  {
    Ihandle* ih_focus = IupGetFocus();
    if (ih_focus)
    {
      Ihandle* dlg = IupGetDialog(ih_focus);
      if (dlg && dlg->handle)
        return (GtkWindow*)dlg->handle;
    }
  }

  {
    Ihandle* dlg_iter = iupDlgListFirst();
    while (dlg_iter)
    {
      if (dlg_iter->handle && dlg_iter != ih && iupdrvIsVisible(dlg_iter))
        return (GtkWindow*)dlg_iter->handle;
      dlg_iter = iupDlgListNext();
    }
  }

  return NULL;
}


#ifdef GDK_WINDOWING_WIN32
#include <gdk/win32/gdkwin32.h>

IUP_DRV_API int iupgtk4Win32MoveWindow(void* hwnd, int x, int y)
{
  if (!hwnd)
    return 0;

  SetWindowPos((HWND)hwnd, NULL, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
  return 1;
}

static HWND gtk4Win32GetFrameOffset(GtkWidget* widget, int* dx, int* dy)
{
  GdkSurface* surface = iupgtk4GetSurface(widget);
  double sx = 0, sy = 0;
  int scale;

  if (!surface || !GDK_IS_WIN32_SURFACE(surface))
    return NULL;

  gtk_native_get_surface_transform(GTK_NATIVE(widget), &sx, &sy);
  scale = gdk_surface_get_scale_factor(surface);
  *dx = (int)(sx * scale);
  *dy = (int)(sy * scale);

  return gdk_win32_surface_get_handle(surface);
}

IUP_DRV_API int iupgtk4Win32SetWindowPosition(GtkWidget* widget, int x, int y)
{
  int dx, dy;
  HWND hwnd = gtk4Win32GetFrameOffset(widget, &dx, &dy);
  if (!hwnd)
    return 0;

  SetWindowPos(hwnd, NULL, x - dx, y - dy, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
  return 1;
}

IUP_DRV_API int iupgtk4Win32GetWindowPosition(GtkWidget* widget, int* x, int* y)
{
  RECT rect;
  int dx, dy;
  HWND hwnd = gtk4Win32GetFrameOffset(widget, &dx, &dy);
  if (!hwnd || !GetWindowRect(hwnd, &rect))
    return 0;

  *x = rect.left + dx;
  *y = rect.top + dy;
  return 1;
}

/* GDK does not resize a mapped window from the default size on Windows */
IUP_DRV_API int iupgtk4Win32ResizeWindow(GtkWidget* widget, int width, int height)
{
  GdkSurface* surface;
  HWND hwnd;
  RECT window_rect;
  int alloc_width, alloc_height;

  if (!widget || width <= 0 || height <= 0)
    return 0;

  surface = iupgtk4GetSurface(widget);
  if (!surface || !GDK_IS_WIN32_SURFACE(surface))
    return 0;

  hwnd = gdk_win32_surface_get_handle(surface);
  if (!hwnd || !GetWindowRect(hwnd, &window_rect))
    return 0;

  alloc_width = gtk_widget_get_width(widget);
  alloc_height = gtk_widget_get_height(widget);
  if (alloc_width <= 0 || alloc_height <= 0)
    return 0;

  if (alloc_width == width && alloc_height == height)
    return 1;

  /* the frame and the invisible border GTK draws around the content keep their size */
  width += (window_rect.right - window_rect.left) - alloc_width;
  height += (window_rect.bottom - window_rect.top) - alloc_height;

  SetWindowPos(hwnd, NULL, 0, 0, width, height, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
  return 1;
}

IUP_DRV_API int iupgtk4Win32HideFromTaskbar(void* hwnd)
{
  LONG_PTR exstyle;

  if (!hwnd)
    return 0;

  exstyle = GetWindowLongPtr((HWND)hwnd, GWL_EXSTYLE);
  exstyle |= WS_EX_TOOLWINDOW;
  exstyle &= ~WS_EX_APPWINDOW;
  SetWindowLongPtr((HWND)hwnd, GWL_EXSTYLE, exstyle);

  return 1;
}

#endif

#ifdef GDK_WINDOWING_MACOS
#include <gdk/macos/gdkmacos.h>
#include <objc/runtime.h>
#include <objc/message.h>

typedef struct { double x; double y; } IupNSPoint;
typedef struct { IupNSPoint origin; IupNSPoint size; } IupNSRect;

IUP_DRV_API int iupgtk4MacosMoveWindow(void* nswindow, int x, int y)
{
  SEL sel_setFrameOrigin;
  SEL sel_screen;
  SEL sel_frame;
  id screen;
  IupNSPoint origin;

  if (!nswindow)
    return 0;

  sel_setFrameOrigin = sel_registerName("setFrameOrigin:");
  sel_screen = sel_registerName("screen");
  sel_frame = sel_registerName("frame");

  screen = ((id (*)(id, SEL))objc_msgSend)((id)nswindow, sel_screen);
  if (screen)
  {
    IupNSRect screen_frame = ((IupNSRect (*)(id, SEL))objc_msgSend)(screen, sel_frame);
    origin.x = (double)x;
    origin.y = screen_frame.size.y - (double)y;
  }
  else
  {
    origin.x = (double)x;
    origin.y = (double)y;
  }

  ((void (*)(id, SEL, IupNSPoint))objc_msgSend)((id)nswindow, sel_setFrameOrigin, origin);

  return 1;
}

IUP_DRV_API int iupgtk4MacosHideFromTaskbar(void* nswindow)
{
  SEL sel_setLevel;
  SEL sel_setCollectionBehavior;
  long popup_level = 101;
  unsigned long behavior;

  if (!nswindow)
    return 0;

  sel_setLevel = sel_registerName("setLevel:");
  sel_setCollectionBehavior = sel_registerName("setCollectionBehavior:");

  ((void (*)(id, SEL, long))objc_msgSend)((id)nswindow, sel_setLevel, popup_level);

  behavior = (1 << 7) | (1 << 9);
  ((void (*)(id, SEL, unsigned long))objc_msgSend)((id)nswindow, sel_setCollectionBehavior, behavior);

  return 1;
}
#endif
