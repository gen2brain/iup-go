/** \file
* \brief Progress bar Control for GTK4
*
* See Copyright Notice in "iup.h"
*/

#include <stdlib.h>

#include "iup.h"

#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_progressbar.h"

#include "iupgtk4_drv.h"


IUP_SDK_API void iupdrvProgressBarGetMinSize(Ihandle* ih, int* w, int* h)
{
  static int horiz_min_w = -1, horiz_min_h = -1;
  static int vert_min_w = -1, vert_min_h = -1;

  if (horiz_min_w < 0)
  {
    GtkWidget* temp_horiz = gtk_progress_bar_new();
    GtkWidget* temp_vert = gtk_progress_bar_new();

    gtk_orientable_set_orientation(GTK_ORIENTABLE(temp_horiz), GTK_ORIENTATION_HORIZONTAL);
    gtk_orientable_set_orientation(GTK_ORIENTABLE(temp_vert), GTK_ORIENTATION_VERTICAL);

    gtk_widget_measure(temp_horiz, GTK_ORIENTATION_HORIZONTAL, -1, &horiz_min_w, NULL, NULL, NULL);
    gtk_widget_measure(temp_horiz, GTK_ORIENTATION_VERTICAL, -1, &horiz_min_h, NULL, NULL, NULL);
    gtk_widget_measure(temp_vert, GTK_ORIENTATION_HORIZONTAL, -1, &vert_min_w, NULL, NULL, NULL);
    gtk_widget_measure(temp_vert, GTK_ORIENTATION_VERTICAL, -1, &vert_min_h, NULL, NULL, NULL);

    if (horiz_min_w < 1) horiz_min_w = 150;
    if (horiz_min_h < 1) horiz_min_h = 6;
    if (vert_min_w < 1) vert_min_w = 7;
    if (vert_min_h < 1) vert_min_h = 80;

    g_object_ref_sink(temp_horiz);
    g_object_unref(temp_horiz);
    g_object_ref_sink(temp_vert);
    g_object_unref(temp_vert);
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
}

static int gtk4ProgressBarTimeCb(Ihandle* timer)
{
  Ihandle* ih = (Ihandle*)iupAttribGet(timer, "_IUP_PROGRESSBAR");
  gtk_progress_bar_pulse((GtkProgressBar*)ih->handle);
  return IUP_DEFAULT;
}

static int gtk4ProgressBarSetMarqueeAttrib(Ihandle* ih, const char* value)
{
  if (!ih->data->marquee || !ih->data->timer)
    return 0;

  if (iupStrBoolean(value))
    IupSetAttribute(ih->data->timer, "RUN", "YES");
  else
    IupSetAttribute(ih->data->timer, "RUN", "NO");

  return 1;
}

static int gtk4ProgressBarSetValueAttrib(Ihandle* ih, const char* value)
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

static int gtk4ProgressBarSetBgColorAttrib(Ihandle* ih, const char* value)
{
  unsigned char r, g, b;
  char css_decl[64];
  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;
  if (!ih->handle)
    return 1;
  g_snprintf(css_decl, sizeof(css_decl), "background-color: rgb(%d,%d,%d);", r, g, b);
  iupgtk4CssSetWidgetSubRule(ih->handle, " > trough", css_decl);
  return 1;
}

static void gtk4ProgressBarApplyProgressStyle(Ihandle* ih)
{
  char decl[256];
  decl[0] = 0;
  unsigned char r, g, b;
  char* fg = iupAttribGet(ih, "FGCOLOR");
  if (fg && iupStrToRGB(fg, &r, &g, &b))
    g_snprintf(decl, sizeof(decl), "background-color: rgb(%d,%d,%d); border-color: rgb(%d,%d,%d);", r, g, b, r, g, b);
  if (ih->data->dashed)
  {
    char extra[200];
    g_snprintf(extra, sizeof(extra),
      "background-image: repeating-linear-gradient(to right,"
      " currentColor 0, currentColor 8px, transparent 8px, transparent 10px);"
      "background-color: transparent;");
    g_strlcat(decl, extra, sizeof(decl));
  }
  if (decl[0])
    iupgtk4CssSetWidgetSubRule(ih->handle, " > trough > progress", decl);
  else
    iupgtk4CssSetWidgetSubRule(ih->handle, " > trough > progress", NULL);
}

static int gtk4ProgressBarSetFgColorAttrib(Ihandle* ih, const char* value)
{
  unsigned char r, g, b;
  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;
  if (!ih->handle)
    return 1;
  iupAttribSetStr(ih, "FGCOLOR", value);
  gtk4ProgressBarApplyProgressStyle(ih);
  return 1;
}

static int gtk4ProgressBarSetDashedAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->marquee)
    return 0;
  ih->data->dashed = iupStrBoolean(value) ? 1 : 0;
  if (!ih->handle)
    return 0;
  gtk4ProgressBarApplyProgressStyle(ih);
  return 0;
}

static int gtk4ProgressBarMapMethod(Ihandle* ih)
{
  if (iupAttribGetBoolean(ih, "CIRCULAR"))
  {
    ih->handle = gtk_spinner_new();
    if (!ih->handle)
      return IUP_ERROR;

    iupgtk4AddToParent(ih);
    gtk_spinner_start(GTK_SPINNER(ih->handle));
    ih->data->marquee = 1;
    return IUP_NOERROR;
  }

  ih->handle = gtk_progress_bar_new();
  if (!ih->handle)
    return IUP_ERROR;

  iupgtk4AddToParent(ih);

  gtk_widget_realize(ih->handle);

  if (iupStrEqualNoCase(iupAttribGetStr(ih, "ORIENTATION"), "VERTICAL"))
  {
    gtk_orientable_set_orientation(GTK_ORIENTABLE(ih->handle), GTK_ORIENTATION_VERTICAL);
    gtk_progress_bar_set_inverted(GTK_PROGRESS_BAR(ih->handle), TRUE);
    iupgtk4CssSetWidgetSubRule(ih->handle, ".vertical > trough", "min-height: 0;");

    if (ih->userheight < ih->userwidth)
    {
      int tmp = ih->userheight;
      ih->userheight = ih->userwidth;
      ih->userwidth = tmp;
    }
  }
  else
  {
    gtk_orientable_set_orientation(GTK_ORIENTABLE(ih->handle), GTK_ORIENTATION_HORIZONTAL);
    iupgtk4CssSetWidgetSubRule(ih->handle, ".horizontal > trough", "min-width: 0;");
  }

  if (iupAttribGetBoolean(ih, "MARQUEE"))
  {
    gtk_progress_bar_pulse(GTK_PROGRESS_BAR(ih->handle));

    ih->data->marquee = 1;

    ih->data->timer = IupTimer();
    IupSetCallback(ih->data->timer, "ACTION_CB", (Icallback)gtk4ProgressBarTimeCb);
    IupSetAttribute(ih->data->timer, "TIME", "100");
    iupAttribSet(ih->data->timer, "_IUP_PROGRESSBAR", (char*)ih);

    gtk_progress_bar_set_pulse_step((GtkProgressBar*)ih->handle, 0.02);
  }
  else
    ih->data->marquee = 0;

  return IUP_NOERROR;
}

IUP_SDK_API void iupdrvProgressBarInitClass(Iclass* ic)
{
  ic->Map = gtk4ProgressBarMapMethod;

  iupClassRegisterAttribute(ic, "BGCOLOR", NULL, gtk4ProgressBarSetBgColorAttrib, IUPAF_SAMEASSYSTEM, "DLGBGCOLOR", IUPAF_DEFAULT);

  iupClassRegisterAttribute(ic, "FGCOLOR", NULL, gtk4ProgressBarSetFgColorAttrib, NULL, NULL, IUPAF_DEFAULT);

  iupClassRegisterAttribute(ic, "VALUE", iProgressBarGetValueAttrib, gtk4ProgressBarSetValueAttrib, NULL, NULL, IUPAF_NO_DEFAULTVALUE | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ORIENTATION", NULL, NULL, IUPAF_SAMEASSYSTEM, "HORIZONTAL", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "MARQUEE", NULL, gtk4ProgressBarSetMarqueeAttrib, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "DASHED", iProgressBarGetDashedAttrib, gtk4ProgressBarSetDashedAttrib, NULL, NULL, IUPAF_NO_INHERIT);
}
