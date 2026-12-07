/** \file
* \brief Tabs Control for GTK4
*
* See Copyright Notice in "iup.h"
*/

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "iup.h"
#include "iupcbs.h"

#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_drvfont.h"
#include "iup_image.h"
#include "iup_tabs.h"

#include "iupgtk4_drv.h"


IUP_SDK_API int iupdrvTabsExtraDecor(Ihandle* ih)
{
  (void)ih;
  return 0;
}

IUP_SDK_API int iupdrvTabsExtraMargin(void)
{
  return 0;
}

IUP_SDK_API int iupdrvTabsGetLineCountAttrib(Ihandle* ih)
{
  (void)ih;
  return 1;
}

IUP_SDK_API void iupdrvTabsSetCurrentTab(Ihandle* ih, int pos)
{
  iupAttribSet(ih, "_IUPGTK4_IGNORE_CHANGE", "1");
  gtk_notebook_set_current_page((GtkNotebook*)ih->handle, pos);
  iupAttribSet(ih, "_IUPGTK4_IGNORE_CHANGE", NULL);
}

IUP_SDK_API int iupdrvTabsGetCurrentTab(Ihandle* ih)
{
  return gtk_notebook_get_current_page((GtkNotebook*)ih->handle);
}

typedef struct _Igtk4TabsMetrics
{
  int measured, along_pad, along_min, header, cross_pad, cross_min, tab_cross_pad;
} Igtk4TabsMetrics;

static void gtk4TabsMeasureNotebook(GtkPositionType pos, int count, int size, int* along, int* cross, int* tab_cross)
{
  GtkWidget* notebook = gtk_notebook_new();
  GtkWidget* first = NULL;
  int i, width, height;

  g_object_ref_sink(notebook);
  gtk_notebook_set_tab_pos((GtkNotebook*)notebook, pos);
  for (i = 0; i < count; i++)
  {
    GtkWidget* label = gtk_drawing_area_new();
    gtk_widget_set_size_request(label, size, size);
    gtk_notebook_append_page((GtkNotebook*)notebook, gtk_box_new(GTK_ORIENTATION_VERTICAL, 0), label);
    if (!first)
      first = label;
  }

  gtk_widget_measure(notebook, GTK_ORIENTATION_HORIZONTAL, -1, NULL, &width, NULL, NULL);
  gtk_widget_measure(notebook, GTK_ORIENTATION_VERTICAL, -1, NULL, &height, NULL, NULL);
  if (pos == GTK_POS_TOP)
  {
    *along = width;
    *cross = height;
  }
  else
  {
    *along = height;
    *cross = width;
  }

  if (tab_cross && first && gtk_widget_get_parent(first))
  {
    gtk_widget_measure(gtk_widget_get_parent(first), pos == GTK_POS_TOP ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL, -1, NULL, tab_cross, NULL, NULL);
    *tab_cross -= size;
  }

  g_object_unref(notebook);
}

static Igtk4TabsMetrics* gtk4TabsGetMetrics(int vertical_row)
{
  static Igtk4TabsMetrics metrics[2];
  Igtk4TabsMetrics* m = &metrics[vertical_row];

  if (!m->measured)
  {
    GtkPositionType pos = vertical_row ? GTK_POS_LEFT : GTK_POS_TOP;
    int along1, along2, cross, unused;

    gtk4TabsMeasureNotebook(pos, 1, 200, &along1, &cross, &m->tab_cross_pad);
    gtk4TabsMeasureNotebook(pos, 2, 200, &along2, &unused, NULL);
    m->along_pad = along2 - along1 - 200;
    m->header = along1 - (along2 - along1);
    m->cross_pad = cross - 200;

    gtk4TabsMeasureNotebook(pos, 1, 1, &along1, &m->cross_min, NULL);
    gtk4TabsMeasureNotebook(pos, 2, 1, &along2, &unused, NULL);
    m->along_min = along2 - along1;

    m->measured = 1;
  }

  return m;
}

static int gtk4TabsGetCloseButtonSize(Ihandle* ih)
{
  Ihandle* child;
  for (child = ih->firstchild; child; child = child->brother)
  {
    GtkWidget* tab_close = (GtkWidget*)iupAttribGet(child, "_IUPGTK4_TABCLOSE");
    if (tab_close)
    {
      int width;
      gtk_widget_measure(tab_close, GTK_ORIENTATION_HORIZONTAL, -1, NULL, &width, NULL, NULL);
      return width + 2;
    }
  }
  return 0;
}

static GtkWidget* gtk4TabsFindTabBox(Ihandle* ih, const char* tab_title, const char* tab_image)
{
  Ihandle* child;
  int pos;

  for (pos = 0, child = ih->firstchild; child; child = child->brother, pos++)
  {
    char* ct = iupAttribGet(child, "TABTITLE");
    char* ci = iupAttribGet(child, "TABIMAGE");
    if (!ct) ct = iupAttribGetId(ih, "TABTITLE", pos);
    if (!ci) ci = iupAttribGetId(ih, "TABIMAGE", pos);
    if (!ct && !ci)
      ct = "     ";

    if (iupStrEqual(ct, tab_title) && iupStrEqual(ci, tab_image))
      return (GtkWidget*)iupAttribGet(child, "_IUPGTK4_TABBOX");
  }

  return NULL;
}

static int gtk4TabsKeyCount(Ihandle* ih, const char* tab_title, const char* tab_image, int* first_pos)
{
  Ihandle* child;
  int pos, count = 0;

  *first_pos = -1;
  for (pos = 0, child = ih->firstchild; child; child = child->brother, pos++)
  {
    char* ct = iupAttribGet(child, "TABTITLE");
    char* ci = iupAttribGet(child, "TABIMAGE");
    if (!ct) ct = iupAttribGetId(ih, "TABTITLE", pos);
    if (!ci) ci = iupAttribGetId(ih, "TABIMAGE", pos);
    if (!ct && !ci)
      ct = "     ";

    if (iupStrEqual(ct, tab_title) && iupStrEqual(ci, tab_image))
    {
      if (*first_pos < 0)
        *first_pos = pos;
      count++;
    }
  }

  return count;
}

static int gtk4TabsHeaderShare(Ihandle* ih, const char* tab_title, const char* tab_image, int header)
{
  Ihandle* child;
  int pos, count = 0, this_pos;

  gtk4TabsKeyCount(ih, tab_title, tab_image, &this_pos);

  for (pos = 0, child = ih->firstchild; child; child = child->brother, pos++)
  {
    char* ct = iupAttribGet(child, "TABTITLE");
    char* ci = iupAttribGet(child, "TABIMAGE");
    int first;
    if (!ct) ct = iupAttribGetId(ih, "TABTITLE", pos);
    if (!ci) ci = iupAttribGetId(ih, "TABIMAGE", pos);
    if (!ct && !ci)
      ct = "     ";

    if (gtk4TabsKeyCount(ih, ct, ci, &first) == 1)
      return this_pos == pos ? header : 0;
    count++;
  }

  if (count == 0)
    return header;
  if (header >= 0)
    return (header + count - 1) / count;
  return -((-header) / count);
}

IUP_SDK_API void iupdrvTabsGetTabSize(Ihandle* ih, const char* tab_title, const char* tab_image, int* tab_width, int* tab_height)
{
  int width = 0;
  int height = 0;
  GtkWidget* box = ih->handle ? gtk4TabsFindTabBox(ih, tab_title, tab_image) : NULL;
  GtkWidget* gizmo = NULL;

  if (box)
  {
    gizmo = gtk_widget_get_parent(box);
    if (gizmo && ih->data->orientation == ITABS_VERTICAL)
      gizmo = gtk_widget_get_parent(gizmo);
  }

  if (!gizmo)
  {
    if (tab_title)
    {
      width = iupdrvFontGetStringWidth(ih, tab_title);
      iupdrvFontGetCharSize(ih, NULL, &height);
    }

    if (tab_image)
    {
      void* img = iupImageGetImage(tab_image, ih, 0, NULL);
      if (img)
      {
        int img_w, img_h;
        iupgtk4ImageGetSize(img, &img_w, &img_h);
        iupTabsScaleImageSize(ih, img_w, img_h, &img_w, &img_h);
        width += img_w;
        if (tab_title)
          width += 2;
        if (img_h > height)
          height = img_h;
      }
    }

    if (ih->data->show_close && ih->handle)
      width += gtk4TabsGetCloseButtonSize(ih);
  }

  {
    int vertical_row = (ih->data->type == ITABS_LEFT || ih->data->type == ITABS_RIGHT);
    int vertical_text = (ih->data->orientation == ITABS_VERTICAL);
    Igtk4TabsMetrics* metrics = gtk4TabsGetMetrics(vertical_row);
    int e = iupdrvTabsExtraMargin();
    int m = 4 + e, s = 2 + 2 * e;
    int phys_w = vertical_text ? height : width;
    int phys_h = vertical_text ? width : height;
    int along, cross;

    if (gizmo)
    {
      gtk_widget_measure(gizmo, GTK_ORIENTATION_HORIZONTAL, -1, NULL, &phys_w, NULL, NULL);
      gtk_widget_measure(gizmo, GTK_ORIENTATION_VERTICAL, phys_w, NULL, &phys_h, NULL, NULL);
      along = vertical_row ? phys_h : phys_w;
      cross = (vertical_row ? phys_w : phys_h) - metrics->tab_cross_pad;
    }
    else
    {
      along = iupMAX((vertical_row ? phys_h : phys_w) + metrics->along_pad, metrics->along_min);
      cross = vertical_row ? phys_w : phys_h;
    }

    if (vertical_row && vertical_text)
      along += gtk4TabsHeaderShare(ih, tab_title, tab_image, metrics->header - 2 * m);
    else
      along += gtk4TabsHeaderShare(ih, tab_title, tab_image, metrics->header - (2 * m - s)) - s;

    cross = iupMAX(cross + metrics->cross_pad, metrics->cross_min) - (2 * m + s);
    if (!vertical_row)
      cross -= 6;

    phys_w = vertical_row ? cross : along;
    phys_h = vertical_row ? along : cross;
    width = vertical_text ? phys_h : phys_w;
    height = vertical_text ? phys_w : phys_h;
  }

  if (ih->data->orientation == ITABS_VERTICAL &&
      (ih->data->type == ITABS_LEFT || ih->data->type == ITABS_RIGHT))
  {
    if (tab_width) *tab_width = height;
    if (tab_height) *tab_height = width;
  }
  else
  {
    if (tab_width) *tab_width = width;
    if (tab_height) *tab_height = height;
  }
}

static void gtk4TabsUpdatePageFont(Ihandle* ih)
{
  Ihandle* child;
  for (child = ih->firstchild; child; child = child->brother)
  {
    GtkWidget* tab_label = (GtkWidget*)iupAttribGet(child, "_IUPGTK4_TABLABEL");
    if (tab_label)
      iupgtk4UpdateWidgetFont(ih, tab_label);
  }
}

static void gtk4TabsUpdatePageBgColor(Ihandle* ih, unsigned char r, unsigned char g, unsigned char b)
{
  Ihandle* child;

  for (child = ih->firstchild; child; child = child->brother)
  {
    GtkWidget* tab_container = (GtkWidget*)iupAttribGet(child, "_IUPTAB_CONTAINER");
    if (tab_container)
    {
      GtkWidget* tab_label = (GtkWidget*)iupAttribGet(child, "_IUPGTK4_TABLABEL");
      if (tab_label)
        iupgtk4SetBgColor(tab_label, r, g, b);
      iupgtk4SetBgColor(tab_container, r, g, b);
    }
  }
}

static void gtk4TabsSetLabelFgColor(Ihandle* child, GtkWidget* tab_label, unsigned char r, unsigned char g, unsigned char b)
{
  iupStrToRGB(iupAttribGet(child, "TABFORECOLOR"), &r, &g, &b);
  iupgtk4SetFgColor(tab_label, r, g, b);
}

static void gtk4TabsUpdatePageFgColor(Ihandle* ih, unsigned char r, unsigned char g, unsigned char b)
{
  Ihandle* child;

  for (child = ih->firstchild; child; child = child->brother)
  {
    GtkWidget* tab_label = (GtkWidget*)iupAttribGet(child, "_IUPGTK4_TABLABEL");
    if (tab_label)
      gtk4TabsSetLabelFgColor(child, tab_label, r, g, b);
  }
}

static void gtk4TabsUpdatePagePadding(Ihandle* ih)
{
  Ihandle* child;

  for (child = ih->firstchild; child; child = child->brother)
  {
    GtkWidget* tab_label = (GtkWidget*)iupAttribGet(child, "_IUPGTK4_TABLABEL");
    if (tab_label)
    {
      iupgtk4SetMargin(tab_label, ih->data->horiz_padding, ih->data->vert_padding);
    }
  }
}

static int gtk4TabsSetTabPaddingAttrib(Ihandle* ih, const char* value)
{
  iupStrToIntInt(value, &ih->data->horiz_padding, &ih->data->vert_padding, 'x');

  if (ih->handle)
  {
    gtk4TabsUpdatePagePadding(ih);
    return 0;
  }
  else
    return 1; /* store until not mapped, when mapped will be set again */
}

static void gtk4TabsUpdateTabType(Ihandle* ih)
{
  int iup2gtk[4] = {GTK_POS_TOP, GTK_POS_BOTTOM, GTK_POS_LEFT, GTK_POS_RIGHT};
  gtk_notebook_set_tab_pos((GtkNotebook*)ih->handle, iup2gtk[ih->data->type]);
}

static int gtk4TabsSetTabTypeAttrib(Ihandle* ih, const char* value)
{
  if(iupStrEqualNoCase(value, "BOTTOM"))
    ih->data->type = ITABS_BOTTOM;
  else if(iupStrEqualNoCase(value, "LEFT"))
    ih->data->type = ITABS_LEFT;
  else if(iupStrEqualNoCase(value, "RIGHT"))
    ih->data->type = ITABS_RIGHT;
  else
    ih->data->type = ITABS_TOP;

  if (ih->handle)
    gtk4TabsUpdateTabType(ih);  /* for this to work must be updated in map */

  return 0;
}

static int gtk4TabsSetTabOrientationAttrib(Ihandle* ih, const char* value)
{
  if (ih->handle) /* allow to set only before mapping */
    return 0;

  if(iupStrEqualNoCase(value, "VERTICAL"))
    ih->data->orientation = ITABS_VERTICAL;
  else
    ih->data->orientation = ITABS_HORIZONTAL;

  return 0;
}

static int gtk4TabsSetTabTitleAttrib(Ihandle* ih, int pos, const char* value)
{
  Ihandle* child = IupGetChild(ih, pos);
  if (child)
  {
    iupAttribSetStr(child, "TABTITLE", value);

    if (value)
    {
      GtkWidget* tab_label = (GtkWidget*)iupAttribGet(child, "_IUPGTK4_TABLABEL");
      GtkWidget* box = (GtkWidget*)iupAttribGet(child, "_IUPGTK4_TABBOX");
      if (!tab_label && box)
      {
        unsigned char r, g, b;

        tab_label = gtk_label_new(NULL);
        gtk_box_insert_child_after(GTK_BOX(box), tab_label, (GtkWidget*)iupAttribGet(child, "_IUPGTK4_TABIMAGE"));

        iupgtk4UpdateWidgetFont(ih, tab_label);
        iupStrToRGB(IupGetAttribute(ih, "FGCOLOR"), &r, &g, &b);
        gtk4TabsSetLabelFgColor(child, tab_label, r, g, b);
        iupgtk4SetMargin(tab_label, ih->data->horiz_padding, ih->data->vert_padding);
        iupAttribSet(child, "_IUPGTK4_TABLABEL", (char*)tab_label);
      }
      if (tab_label)
      {
        GtkWidget* tab_page = (GtkWidget*)iupAttribGet(child, "_IUPTAB_PAGE");
        iupgtk4SetMnemonicTitle(ih, (GtkLabel*)tab_label, value);
        gtk_notebook_set_menu_label_text((GtkNotebook*)ih->handle, tab_page, gtk_label_get_text((GtkLabel*)tab_label));
      }
    }
  }

  return 0;
}

static void gtk4TabsApplyTabImage(Ihandle* ih, GtkImage* tab_image, GdkPaintable* paintable)
{
  if (!paintable)
  {
    gtk_image_set_from_paintable(tab_image, NULL);
    gtk_image_set_pixel_size(tab_image, -1);
    return;
  }

  {
    GdkPaintable* shown = iupgtk4ImageNewPaintable(paintable);
    int raw_w = gdk_paintable_get_intrinsic_width(shown);
    int raw_h = gdk_paintable_get_intrinsic_height(shown);
    int box_w, box_h, side;
    gtk_image_set_from_paintable(tab_image, shown);
    g_object_unref(shown);
    if (raw_w <= 0 || raw_h <= 0)
      return;
    iupTabsScaleImageSize(ih, raw_w, raw_h, &box_w, &box_h);
    side = box_w > box_h ? box_w : box_h;
    if (side != raw_w || side != raw_h)
      gtk_image_set_pixel_size(tab_image, side);
    else
      gtk_image_set_pixel_size(tab_image, -1);
  }
}

static int gtk4TabsSetTabImageAttrib(Ihandle* ih, int pos, const char* value)
{
  Ihandle* child = IupGetChild(ih, pos);
  if (child)
  {
    GtkWidget* tab_image;
    GdkPaintable* paintable;

    iupAttribSetStr(child, "TABIMAGE", value);

    tab_image = (GtkWidget*)iupAttribGet(child, "_IUPGTK4_TABIMAGE");
    paintable = value ? (GdkPaintable*)iupImageGetImage(value, ih, 0, NULL) : NULL;
    if (paintable)
    {
      GtkWidget* box = (GtkWidget*)iupAttribGet(child, "_IUPGTK4_TABBOX");
      if (!tab_image && box)
      {
        tab_image = gtk_image_new();
        gtk_box_prepend(GTK_BOX(box), tab_image);
        iupAttribSet(child, "_IUPGTK4_TABIMAGE", (char*)tab_image);
      }
      if (tab_image)
        gtk4TabsApplyTabImage(ih, (GtkImage*)tab_image, paintable);
    }
    else if (tab_image)
    {
      gtk_box_remove(GTK_BOX(gtk_widget_get_parent(tab_image)), tab_image);
      iupAttribSet(child, "_IUPGTK4_TABIMAGE", NULL);
    }
  }
  return 1;
}

static int gtk4TabsSetTabVisibleAttrib(Ihandle* ih, int pos, const char* value)
{
  Ihandle* child = IupGetChild(ih, pos);
  if (child)
  {
    GtkWidget* tab_page = (GtkWidget*)iupAttribGet(child, "_IUPTAB_PAGE");
    int nested = iupAttribGet(ih, "_IUPGTK4_IGNORE_CHANGE") != NULL;
    if (!nested) iupAttribSet(ih, "_IUPGTK4_IGNORE_CHANGE", "1");
    gtk_widget_set_visible(tab_page, iupStrBoolean(value));
    if (!nested) iupAttribSet(ih, "_IUPGTK4_IGNORE_CHANGE", NULL);
  }
  return 0;
}

IUP_SDK_API int iupdrvTabsIsTabVisible(Ihandle* child, int pos)
{
  GtkWidget* tab_page = (GtkWidget*)iupAttribGet(child, "_IUPTAB_PAGE");
  (void)pos;
  if (!tab_page || !GTK_IS_WIDGET(tab_page))
    return 0;
  return gtk_widget_get_visible(tab_page);
}

static int gtk4TabsSetFontAttrib(Ihandle* ih, const char* value)
{
  if (!iupdrvSetFontAttrib(ih, value))
    return 0;
  if (ih->handle)
    gtk4TabsUpdatePageFont(ih);
  return 1;
}

static int gtk4TabsSetFgColorAttrib(Ihandle* ih, const char* value)
{
  unsigned char r, g, b;
  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;

  iupgtk4SetFgColor(ih->handle, r, g, b);
  gtk4TabsUpdatePageFgColor(ih, r, g, b);

  return 1;
}

static int gtk4TabsSetBgColorAttrib(Ihandle* ih, const char* value)
{
  unsigned char r, g, b;
  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;

  iupgtk4SetBgColor(ih->handle, r, g, b);
  gtk4TabsUpdatePageBgColor(ih, r, g, b);

  return 1;
}

static int gtk4TabsSetTabTipAttrib(Ihandle* ih, int pos, const char* value)
{
  Ihandle* child = IupGetChild(ih, pos);
  if (child)
  {
    GtkWidget* tab_label = (GtkWidget*)iupAttribGet(child, "_IUPGTK4_TABLABEL");
    if (tab_label)
    {
      if (value)
        gtk_widget_set_tooltip_text(tab_label, iupgtk4StrConvertToSystem(value));
      else
        gtk_widget_set_tooltip_text(tab_label, NULL);
    }
  }

  return 0;
}

static int gtk4TabsSetAllowReorderAttrib(Ihandle* ih, const char* value)
{
  if (ih->handle)
  {
    Ihandle* child;
    gboolean reorderable = iupStrBoolean(value);

    for (child = ih->firstchild; child; child = child->brother)
    {
      GtkWidget* tab_page = (GtkWidget*)iupAttribGet(child, "_IUPTAB_PAGE");
      if (tab_page)
        gtk_notebook_set_tab_reorderable((GtkNotebook*)ih->handle, tab_page, reorderable);
    }
  }
  return 1;
}

static void gtk4TabsPageReordered(GtkNotebook* notebook, GtkWidget* child_page, guint new_pos, Ihandle* ih)
{
  Ihandle* child;
  int old_pos = -1;
  int i = 0;

  if (iupAttribGet(ih, "_IUPTABS_REORDERING"))
    return;

  for (child = ih->firstchild; child; child = child->brother, i++)
  {
    GtkWidget* tab_page = (GtkWidget*)iupAttribGet(child, "_IUPTAB_PAGE");
    if (tab_page == child_page)
    {
      old_pos = i;
      break;
    }
  }

  if (old_pos < 0 || old_pos == (int)new_pos)
    return;

  IFnii cb = (IFnii)IupGetCallback(ih, "REORDER_CB");
  if (cb && cb(ih, old_pos, (int)new_pos) == IUP_IGNORE)
  {
    iupAttribSet(ih, "_IUPTABS_REORDERING", "1");
    gtk_notebook_reorder_child(notebook, child_page, old_pos);
    iupAttribSet(ih, "_IUPTABS_REORDERING", NULL);
    return;
  }

  if (child)
  {
    Ihandle* ref_child;
    if (old_pos < (int)new_pos)
      ref_child = IupGetChild(ih, (int)new_pos + 1);
    else
      ref_child = IupGetChild(ih, (int)new_pos);
    iupAttribSet(ih, "_IUPTABS_REORDERING", "1");
    IupReparent(child, ih, ref_child);
    iupAttribSet(ih, "_IUPTABS_REORDERING", NULL);
  }

  (void)notebook;
}

static Ihandle* gtk4TabsGetPageChild(Ihandle* ih, GtkWidget* page)
{
  Ihandle* child;
  for (child = ih->firstchild; child; child = child->brother)
  {
    if ((GtkWidget*)iupAttribGet(child, "_IUPTAB_PAGE") == page)
      return child;
  }
  return NULL;
}

static gboolean gtk4TabsChangeIdle(gpointer data)
{
  Ihandle* ih = (Ihandle*)data;
  IFnnn cb = (IFnnn)IupGetCallback(ih, "TABCHANGE_CB");
  int prev_pos = iupAttribGetInt(ih, "_IUPGTK4_TABCHANGE_PREV");
  int pos = iupdrvTabsGetCurrentTab(ih);

  iupAttribSet(ih, "_IUPGTK4_TABCHANGE_ID", NULL);

  if (pos == prev_pos)
    return G_SOURCE_REMOVE;

  if (cb)
    cb(ih, IupGetChild(ih, pos), IupGetChild(ih, prev_pos));
  else
  {
    IFnii cb2 = (IFnii)IupGetCallback(ih, "TABCHANGEPOS_CB");
    if (cb2)
      cb2(ih, pos, prev_pos);
  }

  return G_SOURCE_REMOVE;
}

static void gtk4TabsSwitchPage(GtkNotebook* notebook, GtkWidget* page, guint page_num, Ihandle* ih)
{
  int prev_pos = iupdrvTabsGetCurrentTab(ih);

  Ihandle* child = gtk4TabsGetPageChild(ih, page);
  Ihandle* prev_child = IupGetChild(ih, prev_pos);

  GtkWidget* tab_container = (GtkWidget*)iupAttribGet(child, "_IUPTAB_CONTAINER");
  GtkWidget* prev_tab_container = (GtkWidget*)iupAttribGet(prev_child, "_IUPTAB_CONTAINER");

  if (tab_container) gtk_widget_set_visible(tab_container, TRUE);

  /* while a tab is being removed prev_child is another tab, hiding it would blank the wrong page */
  if (iupAttribGet(ih, "_IUPGTK4_IGNORE_SWITCHPAGE"))
    return;

  if (prev_tab_container) gtk_widget_set_visible(prev_tab_container, FALSE);

  if (iupAttribGet(ih, "_IUPGTK4_IGNORE_CHANGE"))
    return;

  if (!IupGetCallback(ih, "TABCHANGE_CB") && !IupGetCallback(ih, "TABCHANGEPOS_CB"))
    return;

  if (!iupAttribGet(ih, "_IUPGTK4_TABCHANGE_ID"))
  {
    iupAttribSetInt(ih, "_IUPGTK4_TABCHANGE_PREV", prev_pos);
    iupAttribSetInt(ih, "_IUPGTK4_TABCHANGE_ID", (int)g_idle_add(gtk4TabsChangeIdle, ih));
  }

  (void)notebook;
  (void)page_num;
}

static void gtk4TabsButtonPressed(GtkGestureClick* gesture, int n_press, double x, double y, Ihandle* child)
{
  Ihandle* ih = IupGetParent(child);
  IFni cb = (IFni)IupGetCallback(ih, "RIGHTCLICK_CB");
  guint button = gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(gesture));

  if (n_press == 1 && button == 3 && cb)
  {
    GtkWidget* tab_page = (GtkWidget*)iupAttribGet(child, "_IUPTAB_PAGE");
    int pos = gtk_notebook_page_num((GtkNotebook*)ih->handle, tab_page);
    cb(ih, pos);
  }

  iupgtk4ButtonPressed(gesture, n_press, x, y, ih);
}

static void gtk4TabsCloseButtonClicked(GtkButton* widget, Ihandle* child)
{
  /* Close tab child */
  GtkWidget* tab_page = (GtkWidget*)iupAttribGet(child, "_IUPTAB_PAGE");
  if (tab_page)
  {
    Ihandle* ih = IupGetParent(child);
    int pos = gtk_notebook_page_num((GtkNotebook*)ih->handle, tab_page);
    int ret = IUP_DEFAULT;
    IFni cb = (IFni)IupGetCallback(ih, "TABCLOSE_CB");
    if (cb)
      ret = cb(ih, pos);

    if (ret == IUP_CONTINUE) /* destroy tab and children */
    {
      IupDestroy(child);
      IupRefreshChildren(ih);
    }
    else if (ret == IUP_DEFAULT) /* hide tab and children */
      gtk_widget_set_visible(tab_page, FALSE);
  }

  (void)widget;
}

static void gtk4TabsUpdateShowClose(Ihandle* ih, Ihandle* child, int show)
{
  GtkWidget* tab_close = (GtkWidget*)iupAttribGet(child, "_IUPGTK4_TABCLOSE");
  GtkWidget* tab_page = (GtkWidget*)iupAttribGet(child, "_IUPTAB_PAGE");
  if (!tab_page) return;

  if (show)
  {
    if (!tab_close)
    {
      GtkWidget* image = gtk_image_new_from_icon_name("window-close-symbolic");
      GtkWidget* box = (GtkWidget*)iupAttribGet(child, "_IUPGTK4_TABBOX");

      gtk_image_set_icon_size(GTK_IMAGE(image), GTK_ICON_SIZE_NORMAL);

      tab_close = gtk_button_new();
      gtk_button_set_child(GTK_BUTTON(tab_close), image);
      gtk_button_set_has_frame(GTK_BUTTON(tab_close), FALSE);
      gtk_widget_set_can_focus(tab_close, FALSE);

      g_signal_connect(G_OBJECT(tab_close), "clicked", G_CALLBACK(gtk4TabsCloseButtonClicked), child);

      if (box)
        gtk_box_append(GTK_BOX(box), tab_close);

      gtk_widget_set_visible(tab_close, TRUE);
      gtk_widget_realize(tab_close);

      iupAttribSet(child, "_IUPGTK4_TABCLOSE", (char*)tab_close);
    }
  }
  else
  {
    if (tab_close)
    {
      gtk_box_remove(GTK_BOX(gtk_widget_get_parent(tab_close)), tab_close);

      iupAttribSet(child, "_IUPGTK4_TABCLOSE", NULL);
    }
  }
}

static int gtk4TabsSetShowCloseAttrib(Ihandle* ih, int pos, const char* value)
{
  if (pos == IUP_INVALID_ID)
  {
    ih->data->show_close = iupStrBoolean(value);

    if (ih->handle)
    {
      int i, count = IupGetChildCount(ih);
      for (i = 0; i < count; i++)
      {
        Ihandle* child = IupGetChild(ih, i);
        if (!child) continue;

        char* child_show_close = iupAttribGet(child, "SHOWCLOSE");
        if (!child_show_close)
          gtk4TabsUpdateShowClose(ih, child, ih->data->show_close);
      }
    }

    return 1;
  }
  else
  {
    Ihandle* child = IupGetChild(ih, pos);
    if (child)
      iupAttribSetStr(child, "SHOWCLOSE", value);

    if (ih->handle && child)
      gtk4TabsUpdateShowClose(ih, child, iupStrBoolean(value));

    return 0;
  }
}

static void gtk4TabsRotatedMeasure(GtkWidget* widget, GtkOrientation orientation, int for_size, int* minimum, int* natural, int* minimum_baseline, int* natural_baseline)
{
  GtkWidget* child = gtk_widget_get_first_child(widget);
  GtkOrientation swapped = orientation == GTK_ORIENTATION_HORIZONTAL ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL;

  (void)for_size;

  *minimum = 0;
  *natural = 0;
  if (child && gtk_widget_should_layout(child))
    gtk_widget_measure(child, swapped, -1, minimum, natural, NULL, NULL);

  if (minimum_baseline) *minimum_baseline = -1;
  if (natural_baseline) *natural_baseline = -1;
}

static void gtk4TabsRotatedAllocate(GtkWidget* widget, int width, int height, int baseline)
{
  GtkWidget* child = gtk_widget_get_first_child(widget);
  GskTransform* transform;

  (void)baseline;

  if (!child || !gtk_widget_should_layout(child))
    return;

  if (GPOINTER_TO_INT(g_object_get_data(G_OBJECT(widget), "iup-tab-angle")) < 0)
    transform = gsk_transform_rotate(gsk_transform_translate(NULL, &GRAPHENE_POINT_INIT(0, height)), -90);
  else
    transform = gsk_transform_rotate(gsk_transform_translate(NULL, &GRAPHENE_POINT_INIT(width, 0)), 90);

  gtk_widget_allocate(child, height, width, -1, transform);
}

static void gtk4TabsChildAddedMethod(Ihandle* ih, Ihandle* child)
{
  if (iupAttribGet(ih, "_IUPTABS_REORDERING"))
    return;

  /* make sure it has at least one name */
  if (!iupAttribGetHandleName(child))
    iupAttribSetHandleName(child);

  if (ih->handle)
  {
    GtkWidget* tab_page, *tab_container, *box, *tab_widget;
    GtkWidget* tab_label = NULL, *tab_image = NULL, *tab_close = NULL;
    char* tabtitle, *tabimage;
    int pos;
    unsigned char r, g, b;

    pos = IupGetChildPos(ih, child);

    /* Can not hide the tab_page, or the tab will be automatically hidden.
       So create a secondary container to hide its child instead. */
    tab_page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_visible(tab_page, TRUE);

    tab_container = iupgtk4NativeContainerNew();
    gtk_widget_set_visible(tab_container, TRUE);
    gtk_widget_set_hexpand(tab_container, TRUE);
    gtk_widget_set_vexpand(tab_container, TRUE);
    gtk_box_append(GTK_BOX(tab_page), tab_container);

    tabtitle = iupAttribGet(child, "TABTITLE");
    if (!tabtitle)
    {
      tabtitle = iupAttribGetId(ih, "TABTITLE", pos);
      if (tabtitle)
        iupAttribSetStr(child, "TABTITLE", tabtitle);
    }
    tabimage = iupAttribGet(child, "TABIMAGE");
    if (!tabimage)
    {
      tabimage = iupAttribGetId(ih, "TABIMAGE", pos);
      if (tabimage)
        iupAttribSetStr(child, "TABIMAGE", tabimage);
    }
    if (!tabtitle && !tabimage)
      tabtitle = "     ";

    if (tabtitle)
    {
      tab_label = gtk_label_new(NULL);
      iupgtk4SetMnemonicTitle(ih, (GtkLabel*)tab_label, tabtitle);
    }

    if (tabimage)
    {
      GdkPaintable* paintable = (GdkPaintable*)iupImageGetImage(tabimage, ih, 0, NULL);

      tab_image = gtk_image_new();

      if (paintable)
        gtk4TabsApplyTabImage(ih, (GtkImage*)tab_image, paintable);
    }

    if(ih->data->show_close)
    {
      GtkWidget* image = gtk_image_new_from_icon_name("window-close-symbolic");
      gtk_image_set_icon_size(GTK_IMAGE(image), GTK_ICON_SIZE_NORMAL);

      tab_close = gtk_button_new();
      gtk_button_set_child(GTK_BUTTON(tab_close), image);
      gtk_button_set_has_frame(GTK_BUTTON(tab_close), FALSE);

      gtk_widget_set_can_focus(tab_close, FALSE);

      g_signal_connect(G_OBJECT(tab_close), "clicked", G_CALLBACK(gtk4TabsCloseButtonClicked), child);
    }

    iupAttribSet(ih, "_IUPGTK4_IGNORE_CHANGE", "1");

    box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);

    if (tab_image)
      gtk_box_append(GTK_BOX(box), tab_image);
    if (tab_label)
      gtk_box_append(GTK_BOX(box), tab_label);
    if (tab_close)
      gtk_box_append(GTK_BOX(box), tab_close);

    if (ih->data->orientation == ITABS_VERTICAL)
    {
      tab_widget = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
      gtk_widget_set_layout_manager(tab_widget, gtk_custom_layout_new(NULL, gtk4TabsRotatedMeasure, gtk4TabsRotatedAllocate));
      g_object_set_data(G_OBJECT(tab_widget), "iup-tab-angle", GINT_TO_POINTER(ih->data->type == ITABS_LEFT ? -90 : 90));
      gtk_box_append(GTK_BOX(tab_widget), box);
    }
    else
      tab_widget = box;

    GtkGesture* gesture = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(gesture), 0); /* all buttons */
    gtk_widget_add_controller(tab_widget, GTK_EVENT_CONTROLLER(gesture));
    g_signal_connect(gesture, "pressed", G_CALLBACK(gtk4TabsButtonPressed), child);

    gtk_notebook_insert_page((GtkNotebook*)ih->handle, tab_page, tab_widget, pos);

    if (tab_label)
      gtk_label_set_mnemonic_widget((GtkLabel*)tab_label, tab_widget);

    if (tab_label)
      gtk_notebook_set_menu_label_text((GtkNotebook*)ih->handle, tab_page, gtk_label_get_text((GtkLabel*)tab_label));

    gtk_widget_realize(tab_page);

    iupAttribSet(child, "_IUPGTK4_TABBOX", (char*)box);
    iupAttribSet(child, "_IUPGTK4_TABCLOSE", (char*)tab_close);
    iupAttribSet(child, "_IUPGTK4_TABIMAGE", (char*)tab_image);  /* store it even if its NULL */
    iupAttribSet(child, "_IUPGTK4_TABLABEL", (char*)tab_label);
    iupAttribSet(child, "_IUPTAB_CONTAINER", (char*)tab_container);
    iupAttribSet(child, "_IUPTAB_PAGE", (char*)tab_page);

    char* allow_reorder = iupAttribGet(ih, "ALLOWREORDER");
    if (iupStrBoolean(allow_reorder))
      gtk_notebook_set_tab_reorderable((GtkNotebook*)ih->handle, tab_page, TRUE);

    iupStrToRGB(IupGetAttribute(ih, "BGCOLOR"), &r, &g, &b);
    iupgtk4SetBgColor(tab_container, r, g, b);

    if (tabtitle)
    {
      iupgtk4UpdateWidgetFont(ih, tab_label);

      iupTabsGetTabForeColor(ih, child, pos);
      iupStrToRGB(IupGetAttribute(ih, "FGCOLOR"), &r, &g, &b);
      gtk4TabsSetLabelFgColor(child, tab_label, r, g, b);

      gtk_widget_set_visible(tab_label, TRUE);
      gtk_widget_realize(tab_label);
    }

    if (tabimage)
    {
      gtk_widget_set_visible(tab_image, TRUE);
      gtk_widget_realize(tab_image);
    }

    if (ih->data->show_close)
    {
      gtk_widget_set_visible(tab_close, TRUE);
      gtk_widget_realize(tab_close);
    }

    iupAttribSet(ih, "_IUPGTK4_IGNORE_CHANGE", NULL);

    if (pos != iupdrvTabsGetCurrentTab(ih))
      gtk_widget_set_visible(tab_container, FALSE);
  }
}

static void gtk4TabsChildRemovedMethod(Ihandle* ih, Ihandle* child, int pos)
{
  if (iupAttribGet(ih, "_IUPTABS_REORDERING"))
    return;

  if (ih->handle && GTK_IS_WIDGET(ih->handle))
  {
    GtkWidget* tab_page = (GtkWidget*)iupAttribGet(child, "_IUPTAB_PAGE");

    if (tab_page && GTK_IS_WIDGET(tab_page))
    {
      int page_num = gtk_notebook_page_num((GtkNotebook*)ih->handle, tab_page);

      if (page_num != -1)
      {
        if (iupdrvTabsGetCurrentTab(ih) == page_num)
          iupAttribSet(ih, "_IUPGTK4_IGNORE_SWITCHPAGE", "1");

        iupTabsCheckCurrentTab(ih, pos, 1);

        iupAttribSet(ih, "_IUPGTK4_IGNORE_CHANGE", "1");
        gtk_notebook_remove_page((GtkNotebook*)ih->handle, page_num);
        iupAttribSet(ih, "_IUPGTK4_IGNORE_CHANGE", NULL);
      }
    }
  }

  child->handle = NULL;

  iupAttribSet(child, "_IUPGTK4_TABCLOSE", NULL);
  iupAttribSet(child, "_IUPGTK4_TABBOX", NULL);
  iupAttribSet(child, "_IUPGTK4_TABIMAGE", NULL);
  iupAttribSet(child, "_IUPGTK4_TABLABEL", NULL);
  iupAttribSet(child, "_IUPTAB_CONTAINER", NULL);
  iupAttribSet(child, "_IUPTAB_PAGE", NULL);

  iupAttribSet(ih, "_IUPGTK4_IGNORE_SWITCHPAGE", NULL);
}

static int gtk4TabsMapMethod(Ihandle* ih)
{
  ih->handle = gtk_notebook_new();
  if (!ih->handle)
    return IUP_ERROR;

  /* keep GTK4 from expanding the notebook past its natural size */
  gtk_widget_set_hexpand(ih->handle, FALSE);
  gtk_widget_set_vexpand(ih->handle, FALSE);
  gtk_widget_set_halign(ih->handle, GTK_ALIGN_FILL);
  gtk_widget_set_valign(ih->handle, GTK_ALIGN_FILL);

  gtk_notebook_set_scrollable((GtkNotebook*)ih->handle, TRUE);

  gtk4TabsUpdateTabType(ih);

  /* add to the parent, all GTK controls must call this. */
  iupgtk4AddToParent(ih);

  iupgtk4SetupEnterLeaveEvents(ih->handle, ih);
  iupgtk4SetupFocusEvents(ih->handle, ih);
  iupgtk4SetupKeyEvents(ih->handle, ih);

  g_signal_connect(G_OBJECT(ih->handle), "switch-page", G_CALLBACK(gtk4TabsSwitchPage), ih);
  g_signal_connect(G_OBJECT(ih->handle), "page-reordered", G_CALLBACK(gtk4TabsPageReordered), ih);

  gtk_widget_realize(ih->handle);

  /* Create pages and tabs */
  if (ih->firstchild)
  {
    Ihandle* child;
    Ihandle* current_child = (Ihandle*)iupAttribGet(ih, "_IUPTABS_VALUE_HANDLE");

    for (child = ih->firstchild; child; child = child->brother)
      gtk4TabsChildAddedMethod(ih, child);

    if (current_child)
    {
      IupSetAttribute(ih, "VALUE_HANDLE", (char*)current_child);

      /* current value is now given by the native system */
      iupAttribSet(ih, "_IUPTABS_VALUE_HANDLE", NULL);
    }
  }

  return IUP_NOERROR;
}

IUP_SDK_API void iupdrvTabsSetTabForeColor(Ihandle* ih, int pos, const char* color)
{
  Ihandle* child = IupGetChild(ih, pos);
  GtkWidget* tab_label = child ? (GtkWidget*)iupAttribGet(child, "_IUPGTK4_TABLABEL") : NULL;
  unsigned char r, g, b;
  if (!tab_label)
    return;
  if (!iupStrToRGB(color, &r, &g, &b))
    iupStrToRGB(IupGetAttribute(ih, "FGCOLOR"), &r, &g, &b);
  iupgtk4SetFgColor(tab_label, r, g, b);
}

static void gtk4TabsUnMapMethod(Ihandle* ih)
{
  int change_id = iupAttribGetInt(ih, "_IUPGTK4_TABCHANGE_ID");
  if (change_id)
  {
    g_source_remove(change_id);
    iupAttribSet(ih, "_IUPGTK4_TABCHANGE_ID", NULL);
  }

  iupdrvBaseUnMapMethod(ih);
}

IUP_SDK_API void iupdrvTabsInitClass(Iclass* ic)
{
  ic->Map = gtk4TabsMapMethod;
  ic->UnMap = gtk4TabsUnMapMethod;
  ic->ChildAdded     = gtk4TabsChildAddedMethod;
  ic->ChildRemoved   = gtk4TabsChildRemovedMethod;

  iupClassRegisterCallback(ic, "TABCLOSE_CB", "i");

  iupClassRegisterAttribute(ic, "FONT", NULL, gtk4TabsSetFontAttrib, IUPAF_SAMEASSYSTEM, "DEFAULTFONT", IUPAF_NOT_MAPPED);  /* inherited */

  iupClassRegisterAttribute(ic, "BGCOLOR", NULL, gtk4TabsSetBgColorAttrib, IUPAF_SAMEASSYSTEM, "DLGBGCOLOR", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "FGCOLOR", NULL, gtk4TabsSetFgColorAttrib, IUPAF_SAMEASSYSTEM, "DLGFGCOLOR", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "TABTYPE", iupTabsGetTabTypeAttrib, gtk4TabsSetTabTypeAttrib, IUPAF_SAMEASSYSTEM, "TOP", IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TABORIENTATION", iupTabsGetTabOrientationAttrib, gtk4TabsSetTabOrientationAttrib, IUPAF_SAMEASSYSTEM, "HORIZONTAL", IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ALLOWREORDER", NULL, gtk4TabsSetAllowReorderAttrib, IUPAF_SAMEASSYSTEM, "NO", IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "TABTITLE", iupTabsGetTitleAttrib, gtk4TabsSetTabTitleAttrib, IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "TABTIP", NULL, gtk4TabsSetTabTipAttrib, IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "TABIMAGE", NULL, gtk4TabsSetTabImageAttrib, IUPAF_IHANDLENAME|IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "TABVISIBLE", iupTabsGetTabVisibleAttrib, gtk4TabsSetTabVisibleAttrib, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TABPADDING", iupTabsGetTabPaddingAttrib, gtk4TabsSetTabPaddingAttrib, IUPAF_SAMEASSYSTEM, "0x0", IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "SHOWCLOSE", NULL, gtk4TabsSetShowCloseAttrib, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "MULTILINE", NULL, NULL, NULL, NULL, IUPAF_NOT_SUPPORTED);
}
