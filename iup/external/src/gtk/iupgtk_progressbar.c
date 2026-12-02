/** \file
* \brief Progress bar Control
*
* See Copyright Notice in "iup.h"
*/

#undef GTK_DISABLE_DEPRECATED /* gtk_progress_bar_set_bar_style and gtk_progress_set_activity_mode are deprecated */
#include <gtk/gtk.h>

#include <stdlib.h>
#include <string.h>
#include <memory.h>
#include <stdarg.h>

#include "iup.h"

#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_progressbar.h"
#include "iup_globalattrib.h"

#include "iupgtk_drv.h"


IUP_SDK_API void iupdrvProgressBarGetMinSize(Ihandle* ih, int* w, int* h)
{
#if GTK_CHECK_VERSION(3, 0, 0)
  static int horiz_min_w = -1, horiz_min_h = -1;
  static int vert_min_w = -1, vert_min_h = -1;

  if (horiz_min_w < 0)
  {
    GtkWidget* temp_window = gtk_offscreen_window_new();
    GtkWidget* temp_horiz = gtk_progress_bar_new();
    GtkWidget* temp_vert = gtk_progress_bar_new();
    GtkRequisition horiz_req, vert_req;

    gtk_orientable_set_orientation(GTK_ORIENTABLE(temp_horiz), GTK_ORIENTATION_HORIZONTAL);
    gtk_orientable_set_orientation(GTK_ORIENTABLE(temp_vert), GTK_ORIENTATION_VERTICAL);

    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_box_pack_start(GTK_BOX(box), temp_horiz, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), temp_vert, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(temp_window), box);

    gtk_widget_show_all(temp_window);
    gtk_widget_realize(temp_window);

    gtk_widget_get_preferred_size(temp_horiz, NULL, &horiz_req);
    gtk_widget_get_preferred_size(temp_vert, NULL, &vert_req);

    horiz_min_w = horiz_req.width;
    horiz_min_h = horiz_req.height;
    vert_min_w = vert_req.width;
    vert_min_h = vert_req.height;

    if (horiz_min_w < 1) horiz_min_w = 150;
    if (horiz_min_h < 1) horiz_min_h = 6;
    if (vert_min_w < 1) vert_min_w = 7;
    if (vert_min_h < 1) vert_min_h = 80;

    gtk_widget_destroy(temp_window);
  }

  if (iupStrEqualNoCase(iupAttribGetStr(ih, "ORIENTATION"), "VERTICAL"))
  {
    *w = vert_min_w;
    *h = vert_min_h;
  }
  else
  {
    *w = horiz_min_w;
    *h = horiz_min_h;
  }
#else
  if (iupStrEqualNoCase(iupAttribGetStr(ih, "ORIENTATION"), "VERTICAL"))
  {
    *w = 7;
    *h = 80;
  }
  else
  {
    *w = 150;
    *h = 6;
  }
#endif
}

static void gtkProgressBarApplyColors(Ihandle* ih)
{
  unsigned char r, g, b;
  char* bg = iupAttribGet(ih, "BGCOLOR");
  char* fg = iupAttribGet(ih, "FGCOLOR");

#if GTK_CHECK_VERSION(3, 0, 0)
  GtkCssProvider* provider;
  GString* css = g_string_new(NULL);

  if (bg && iupStrToRGB(bg, &r, &g, &b))
    g_string_append_printf(css, "trough { background-image: none; background-color: rgb(%d,%d,%d); }\n", r, g, b);
  if (ih->data->dashed)
    g_string_append(css,
      "progress { background-color: transparent; background-image:"
      " repeating-linear-gradient(to right, currentColor 0, currentColor 8px, transparent 8px, transparent 10px); }\n");
  else if (fg && iupStrToRGB(fg, &r, &g, &b))
    g_string_append_printf(css, "progress { background-image: none; background-color: rgb(%d,%d,%d); border-color: rgb(%d,%d,%d); }\n", r, g, b, r, g, b);

  provider = (GtkCssProvider*)g_object_get_data(G_OBJECT(ih->handle), "_IUPGTK_PBAR_CSS");
  if (!provider)
  {
    provider = gtk_css_provider_new();
    gtk_style_context_add_provider(gtk_widget_get_style_context(ih->handle), GTK_STYLE_PROVIDER(provider),GTK_STYLE_PROVIDER_PRIORITY_USER);
    g_object_set_data_full(G_OBJECT(ih->handle), "_IUPGTK_PBAR_CSS", provider, g_object_unref);
  }
  gtk_css_provider_load_from_data(provider, css->str, -1, NULL);
  g_string_free(css, TRUE);
#else
  GdkColor color;
  if (bg && iupStrToRGB(bg, &r, &g, &b))
  {
    iupgdkColorSetRGB(&color, r, g, b);
    gtk_widget_modify_bg(ih->handle, GTK_STATE_NORMAL, &color);
  }
  if (!fg && iupGlobalDefaultColorChanged("ACCENTCOLOR"))
    fg = IupGetGlobal("ACCENTCOLOR");
  if (fg && iupStrToRGB(fg, &r, &g, &b))
  {
    iupgdkColorSetRGB(&color, r, g, b);
    gtk_widget_modify_bg(ih->handle, GTK_STATE_PRELIGHT, &color);
  }
#endif
}

IUP_DRV_API void iupgtkProgressBarUpdateColors(Ihandle* ih)
{
  gtkProgressBarApplyColors(ih);
}

static int gtkProgressBarTimeCb(Ihandle* timer)
{
  Ihandle* ih = (Ihandle*)iupAttribGet(timer, "_IUP_PROGRESSBAR");
  gtk_progress_bar_pulse((GtkProgressBar*)ih->handle);
  return IUP_DEFAULT;
}

static int gtkProgressBarSetMarqueeAttrib(Ihandle* ih, const char* value)
{
  if (!ih->data->marquee || !ih->data->timer)
    return 0;

  if (iupStrBoolean(value))
    IupSetAttribute(ih->data->timer, "RUN", "YES");
  else
    IupSetAttribute(ih->data->timer, "RUN", "NO");

  return 1;
}

static int gtkProgressBarSetValueAttrib(Ihandle* ih, const char* value)
{
  GtkProgressBar* pbar = (GtkProgressBar*)ih->handle;

  if (ih->data->marquee)
    return 0;

  if (!value)
    ih->data->value = 0;
  else
    iupStrToDouble(value, &(ih->data->value));

  iProgressBarCropValue(ih);

  {
    double range = ih->data->vmax - ih->data->vmin;
    if (range != 0)
      gtk_progress_bar_set_fraction(pbar, (ih->data->value - ih->data->vmin) / range);
    else
      gtk_progress_bar_set_fraction(pbar, 0);
  }

  return 0;
}

#if GTK_CHECK_VERSION(3, 0, 0)
static int gtkProgressBarSetDashedAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->marquee)
    return 0;
  ih->data->dashed = iupStrBoolean(value) ? 1 : 0;
  if (ih->handle) gtkProgressBarApplyColors(ih);
  return 0;
}
#else
static int gtkProgressBarSetDashedAttrib(Ihandle* ih, const char* value)
{
  GtkProgressBar* pbar = (GtkProgressBar*)ih->handle;

  if (ih->data->marquee)
    return 0;

  /* gtk_progress_bar_set_bar_style is deprecated, but we still use it in GTK2 */
  if (iupStrBoolean(value))
  {
    ih->data->dashed = 1;
    gtk_progress_bar_set_bar_style(pbar, GTK_PROGRESS_DISCRETE);
  }
  else /* Default */
  {
    ih->data->dashed = 0;
    gtk_progress_bar_set_bar_style(pbar, GTK_PROGRESS_CONTINUOUS);
  }

  return 0;
}
#endif

#if GTK_CHECK_VERSION(3, 20, 0)
static void gtkProgressBarSpinnerCheckIcon(GtkWidget* spinner)
{
  GtkIconTheme* theme = gtk_icon_theme_get_for_screen(gtk_widget_get_screen(spinner));
  GtkIconInfo* info = gtk_icon_theme_lookup_icon(theme, "process-working-symbolic", 48, GTK_ICON_LOOKUP_USE_BUILTIN);
  const char* filename = info ? gtk_icon_info_get_filename(info) : NULL;

  if (!filename || !g_str_has_suffix(filename, ".svg"))
  {
    GtkCssProvider* provider = gtk_css_provider_new();
    gtk_css_provider_load_from_data(provider, "spinner { -gtk-icon-source: builtin; }", -1, NULL);
    gtk_style_context_add_provider(gtk_widget_get_style_context(spinner), GTK_STYLE_PROVIDER(provider), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(provider);
  }

  if (info)
    g_object_unref(info);
}
#endif

static int gtkProgressBarMapMethod(Ihandle* ih)
{
  if (iupAttribGetBoolean(ih, "CIRCULAR"))
  {
    ih->handle = gtk_spinner_new();
    if (!ih->handle)
      return IUP_ERROR;

#if GTK_CHECK_VERSION(3, 20, 0)
    gtkProgressBarSpinnerCheckIcon(ih->handle);
#endif

    iupgtkAddToParent(ih);
    gtk_widget_realize(ih->handle);
    gtk_spinner_start(GTK_SPINNER(ih->handle));
    ih->data->marquee = 1;
    return IUP_NOERROR;
  }

  ih->handle = gtk_progress_bar_new();
  if (!ih->handle)
    return IUP_ERROR;

  /* add to the parent, all GTK controls must call this. */
  iupgtkAddToParent(ih);

  gtk_widget_realize(ih->handle);

  if (iupStrEqualNoCase(iupAttribGetStr(ih, "ORIENTATION"), "VERTICAL"))
  {
#if GTK_CHECK_VERSION(3, 0, 0)
    gtk_orientable_set_orientation(GTK_ORIENTABLE(ih->handle), GTK_ORIENTATION_VERTICAL);
    gtk_progress_bar_set_inverted(GTK_PROGRESS_BAR(ih->handle), TRUE);
#else
    gtk_progress_bar_set_orientation(GTK_PROGRESS_BAR(ih->handle), GTK_PROGRESS_BOTTOM_TO_TOP);
#endif

    if (ih->userheight < ih->userwidth)
    {
      int tmp = ih->userheight;
      ih->userheight = ih->userwidth;
      ih->userwidth = tmp;
    }
  }
  else
  {
#if GTK_CHECK_VERSION(3, 0, 0)
    gtk_orientable_set_orientation(GTK_ORIENTABLE(ih->handle), GTK_ORIENTATION_HORIZONTAL);
#else
    gtk_progress_bar_set_orientation((GtkProgressBar*)ih->handle, GTK_PROGRESS_LEFT_TO_RIGHT);
#endif
  }

  if (iupAttribGetBoolean(ih, "MARQUEE"))
  {
#if GTK_CHECK_VERSION(3, 0, 0)
    gtk_progress_bar_pulse(GTK_PROGRESS_BAR(ih->handle));
#else
    gtk_progress_set_activity_mode((GtkProgress*)ih->handle, TRUE);
#endif

    ih->data->marquee = 1;

    ih->data->timer = IupTimer();
    IupSetCallback(ih->data->timer, "ACTION_CB", (Icallback)gtkProgressBarTimeCb);
    IupSetAttribute(ih->data->timer, "TIME", "100");
    iupAttribSet(ih->data->timer, "_IUP_PROGRESSBAR", (char*)ih);

    gtk_progress_bar_set_pulse_step((GtkProgressBar*)ih->handle, 0.02);
  }
  else
    ih->data->marquee = 0;

#if GTK_CHECK_VERSION(3, 20, 0)
  {
    int vertical = iupStrEqualNoCase(iupAttribGetStr(ih, "ORIENTATION"), "VERTICAL");
    GtkCssProvider* provider = gtk_css_provider_new();
    gtk_css_provider_load_from_data(provider, vertical ? "trough { min-height: 1px; }" : "trough { min-width: 1px; }", -1, NULL);
    gtk_style_context_add_provider(gtk_widget_get_style_context(ih->handle), GTK_STYLE_PROVIDER(provider), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(provider);
  }
#endif

  return IUP_NOERROR;
}

static int gtkProgressBarSetBgColorAttrib(Ihandle* ih, const char* value)
{
  unsigned char r, g, b;
  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;
  iupAttribSetStr(ih, "BGCOLOR", value);
  if (ih->handle) gtkProgressBarApplyColors(ih);
  return 1;
}

static int gtkProgressBarSetFgColorAttrib(Ihandle* ih, const char* value)
{
  unsigned char r, g, b;
  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;
  iupAttribSetStr(ih, "FGCOLOR", value);
  if (ih->handle) gtkProgressBarApplyColors(ih);
  return 1;
}

IUP_SDK_API void iupdrvProgressBarInitClass(Iclass* ic)
{
  /* Driver Dependent Class functions */
  ic->Map = gtkProgressBarMapMethod;

  /* Driver Dependent Attribute functions */

  /* Visual */
  iupClassRegisterAttribute(ic, "BGCOLOR", NULL, gtkProgressBarSetBgColorAttrib, IUPAF_SAMEASSYSTEM, "DLGBGCOLOR", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "FGCOLOR", NULL, gtkProgressBarSetFgColorAttrib, NULL, NULL, IUPAF_DEFAULT);

  /* IupProgressBar only */
  iupClassRegisterAttribute(ic, "VALUE",  iProgressBarGetValueAttrib,  gtkProgressBarSetValueAttrib,  NULL, NULL, IUPAF_NO_DEFAULTVALUE|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ORIENTATION", NULL, NULL, IUPAF_SAMEASSYSTEM, "HORIZONTAL", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "MARQUEE",     NULL, gtkProgressBarSetMarqueeAttrib, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "DASHED", iProgressBarGetDashedAttrib, gtkProgressBarSetDashedAttrib, NULL, NULL, IUPAF_NO_INHERIT);
}
