/** \file
* \brief Tabs Control
*
* See Copyright Notice in "iup.h"
*/

#include <gtk/gtk.h>

#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <memory.h>
#include <stdarg.h>

#include "iup.h"
#include "iupcbs.h"

#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_drvfont.h"
#include "iup_image.h"
#include "iup_tabs.h"

#include "iupgtk_drv.h"


IUP_SDK_API int iupdrvTabsExtraDecor(Ihandle* ih)
{
  (void)ih;
  return 0;
}

IUP_SDK_API int iupdrvTabsExtraMargin(void)
{
#if GTK_CHECK_VERSION(3, 0, 0)
  return 2;  /* notebook frame border + header border */
#else
  return 0;
#endif
}

IUP_SDK_API int iupdrvTabsGetLineCountAttrib(Ihandle* ih)
{
  (void)ih;
  return 1;
}

IUP_SDK_API void iupdrvTabsSetCurrentTab(Ihandle* ih, int pos)
{
  iupAttribSet(ih, "_IUPGTK_IGNORE_CHANGE", "1");
  gtk_notebook_set_current_page((GtkNotebook*)ih->handle, pos);
  iupAttribSet(ih, "_IUPGTK_IGNORE_CHANGE", NULL);
}

IUP_SDK_API int iupdrvTabsGetCurrentTab(Ihandle* ih)
{
  return gtk_notebook_get_current_page((GtkNotebook*)ih->handle);
}

static void gtkTabsUpdatePageFont(Ihandle* ih)
{
  Ihandle* child;
  for (child = ih->firstchild; child; child = child->brother)
  {
    GtkWidget* tab_label = (GtkWidget*)iupAttribGet(child, "_IUPGTK_TABLABEL");
    if (tab_label)
      iupgtkUpdateWidgetFont(ih, tab_label);
  }
}

static void gtkTabsUpdatePageBgColor(Ihandle* ih, unsigned char r, unsigned char g, unsigned char b)
{
  Ihandle* child;

  for (child = ih->firstchild; child; child = child->brother)
  {
    GtkWidget* tab_container = (GtkWidget*)iupAttribGet(child, "_IUPTAB_CONTAINER");
    if (tab_container)
    {
      iupgtkSetBgColor(tab_container, r, g, b);
    }
  }
}

static void gtkTabsSetLabelFgColor(Ihandle* child, GtkWidget* tab_label, unsigned char r, unsigned char g, unsigned char b)
{
  iupStrToRGB(iupAttribGet(child, "TABFORECOLOR"), &r, &g, &b);
  iupgtkSetFgColor(tab_label, r, g, b);
}

static void gtkTabsUpdatePageFgColor(Ihandle* ih, unsigned char r, unsigned char g, unsigned char b)
{
  Ihandle* child;

  for (child = ih->firstchild; child; child = child->brother)
  {
    GtkWidget* tab_label = (GtkWidget*)iupAttribGet(child, "_IUPGTK_TABLABEL");
    if (tab_label)
      gtkTabsSetLabelFgColor(child, tab_label, r, g, b);
  }
}

static void gtkTabsApplyLabelPadding(Ihandle* ih, GtkWidget* tab_label)
{
#if GTK_CHECK_VERSION(3, 4, 0)
  iupgtkSetMargin(tab_label, ih->data->horiz_padding, ih->data->vert_padding, 1);
#else
  gtk_misc_set_padding((GtkMisc*)tab_label, ih->data->horiz_padding, ih->data->vert_padding);
#endif
}

static void gtkTabsUpdatePagePadding(Ihandle* ih)
{
  Ihandle* child;

  for (child = ih->firstchild; child; child = child->brother)
  {
    GtkWidget* tab_label = (GtkWidget*)iupAttribGet(child, "_IUPGTK_TABLABEL");
    if (tab_label)
      gtkTabsApplyLabelPadding(ih, tab_label);
  }
}


/* ------------------------------------------------------------------------- */
/* gtkTabs - Sets and Gets accessors                                         */
/* ------------------------------------------------------------------------- */


static int gtkTabsSetTabPaddingAttrib(Ihandle* ih, const char* value)
{
  iupStrToIntInt(value, &ih->data->horiz_padding, &ih->data->vert_padding, 'x');

  if (ih->handle)
  {
    gtkTabsUpdatePagePadding(ih);
    return 0;
  }
  else
    return 1; /* store until not mapped, when mapped will be set again */
}

static void gtkTabsUpdateTabType(Ihandle* ih)
{
  int iup2gtk[4] = {GTK_POS_TOP, GTK_POS_BOTTOM, GTK_POS_LEFT, GTK_POS_RIGHT};
  gtk_notebook_set_tab_pos((GtkNotebook*)ih->handle, iup2gtk[ih->data->type]);
}

static int gtkTabsSetTabTypeAttrib(Ihandle* ih, const char* value)
{
  if(iupStrEqualNoCase(value, "BOTTOM"))
    ih->data->type = ITABS_BOTTOM;
  else if(iupStrEqualNoCase(value, "LEFT"))
    ih->data->type = ITABS_LEFT;
  else if(iupStrEqualNoCase(value, "RIGHT"))
    ih->data->type = ITABS_RIGHT;
  else /* "TOP" */
    ih->data->type = ITABS_TOP;

  if (ih->handle)
    gtkTabsUpdateTabType(ih);  /* for this to work must be updated in map */

  return 0;
}

static int gtkTabsSetTabOrientationAttrib(Ihandle* ih, const char* value)
{
  if (ih->handle) /* allow to set only before mapping */
    return 0;

  if(iupStrEqualNoCase(value, "VERTICAL"))
    ih->data->orientation = ITABS_VERTICAL;
  else  /* HORIZONTAL */
    ih->data->orientation = ITABS_HORIZONTAL;

  return 0;
}

static void gtkTabsUpdateScrollable(Ihandle* ih)
{
  int horizontal = ih->data->type == ITABS_TOP || ih->data->type == ITABS_BOTTOM;
  int current = horizontal ? ih->currentwidth : ih->currentheight;
  int shrunk = current < (horizontal ? ih->naturalwidth : ih->naturalheight);

  if (!ih->handle || current <= 0)
    return;

  if (!shrunk)
  {
    int size;
#if GTK_CHECK_VERSION(3, 0, 0)
    gtk_notebook_set_scrollable((GtkNotebook*)ih->handle, FALSE);
    if (horizontal)
      gtk_widget_get_preferred_width(ih->handle, &size, NULL);
    else
      gtk_widget_get_preferred_height(ih->handle, &size, NULL);
#else
    GtkRequisition requisition;
    gtk_notebook_set_scrollable((GtkNotebook*)ih->handle, FALSE);
    GTK_WIDGET_GET_CLASS(ih->handle)->size_request(ih->handle, &requisition);
    size = horizontal ? requisition.width : requisition.height;
#endif
    shrunk = size > current;
  }

  gtk_notebook_set_scrollable((GtkNotebook*)ih->handle, shrunk);
}

static int gtkTabsSetTabTitleAttrib(Ihandle* ih, int pos, const char* value)
{
  Ihandle* child = IupGetChild(ih, pos);
  if (child)
  {
    iupAttribSetStr(child, "TABTITLE", value);

    if (value)
    {
      GtkWidget* tab_label = (GtkWidget*)iupAttribGet(child, "_IUPGTK_TABLABEL");
      GtkWidget* box = (GtkWidget*)iupAttribGet(child, "_IUPGTK_TABBOX");
      if (!tab_label && box)
      {
        unsigned char r, g, b;

        tab_label = gtk_label_new(NULL);
        if (ih->data->orientation == ITABS_VERTICAL)
          gtk_label_set_angle((GtkLabel*)tab_label, 90);
        gtk_box_pack_start((GtkBox*)box, tab_label, FALSE, FALSE, 0);
        gtk_box_reorder_child((GtkBox*)box, tab_label, iupAttribGet(child, "_IUPGTK_TABIMAGE") ? 1 : 0);

        iupgtkUpdateWidgetFont(ih, tab_label);
        iupStrToRGB(IupGetAttribute(ih, "FGCOLOR"), &r, &g, &b);
        gtkTabsSetLabelFgColor(child, tab_label, r, g, b);
        gtkTabsApplyLabelPadding(ih, tab_label);
        gtk_widget_show(tab_label);
        iupAttribSet(child, "_IUPGTK_TABLABEL", (char*)tab_label);
      }
      if (tab_label)
      {
        GtkWidget* tab_page = (GtkWidget*)iupAttribGet(child, "_IUPTAB_PAGE");
        iupgtkSetMnemonicTitle(ih, (GtkLabel*)tab_label, value);
        gtk_notebook_set_menu_label_text((GtkNotebook*)ih->handle, tab_page, gtk_label_get_text((GtkLabel*)tab_label));
        gtkTabsUpdateScrollable(ih);
      }
    }
  }

  return 0;
}

static void gtkTabsApplyTabImage(Ihandle* ih, GtkImage* tab_image, GdkPixbuf* pixbuf)
{
  if (!pixbuf)
  {
    iupgtkImageSetPixbuf(tab_image, NULL);
    return;
  }

  {
    int scale = iupgtkPixbufGetScale(pixbuf);
    int raw_w, raw_h, box_w, box_h;
    iupgtkPixbufGetSize(pixbuf, &raw_w, &raw_h);
    iupTabsScaleImageSize(ih, raw_w, raw_h, &box_w, &box_h);
    if (box_w != raw_w || box_h != raw_h)
    {
      GdkPixbuf* scaled = gdk_pixbuf_scale_simple(pixbuf, box_w * scale, box_h * scale, GDK_INTERP_BILINEAR);
      iupgtkPixbufSetScale(scaled, scale);
      iupgtkImageSetPixbuf(tab_image, scaled);
      if (scaled) g_object_unref(scaled);
    }
    else
      iupgtkImageSetPixbuf(tab_image, pixbuf);
  }
}

static int gtkTabsSetTabImageAttrib(Ihandle* ih, int pos, const char* value)
{
  Ihandle* child = IupGetChild(ih, pos);
  if (child)
  {
    GtkWidget* tab_image;
    GdkPixbuf* pixbuf;

    iupAttribSetStr(child, "TABIMAGE", value);

    tab_image = (GtkWidget*)iupAttribGet(child, "_IUPGTK_TABIMAGE");
    pixbuf = value ? iupImageGetImage(value, ih, 0, NULL) : NULL;
    if (pixbuf)
    {
      GtkWidget* box = (GtkWidget*)iupAttribGet(child, "_IUPGTK_TABBOX");
      if (!tab_image && box)
      {
        tab_image = gtk_image_new();
        gtk_box_pack_start((GtkBox*)box, tab_image, FALSE, FALSE, 0);
        gtk_box_reorder_child((GtkBox*)box, tab_image, 0);
        gtk_widget_show(tab_image);
        iupAttribSet(child, "_IUPGTK_TABIMAGE", (char*)tab_image);
      }
      if (tab_image)
        gtkTabsApplyTabImage(ih, (GtkImage*)tab_image, pixbuf);
    }
    else if (tab_image)
    {
      gtk_widget_destroy(tab_image);
      iupAttribSet(child, "_IUPGTK_TABIMAGE", NULL);
    }
    gtkTabsUpdateScrollable(ih);
  }
  return 1;
}

static int gtkTabsSetTabVisibleAttrib(Ihandle* ih, int pos, const char* value)
{
  Ihandle* child = IupGetChild(ih, pos);
  if (child)
  {
    GtkWidget* tab_page = (GtkWidget*)iupAttribGet(child, "_IUPTAB_PAGE");
    int nested = iupAttribGet(ih, "_IUPGTK_IGNORE_CHANGE") != NULL;
    if (!nested) iupAttribSet(ih, "_IUPGTK_IGNORE_CHANGE", "1");
    if (iupStrBoolean(value))
      gtk_widget_show(tab_page);
    else
      gtk_widget_hide(tab_page);
    if (!nested) iupAttribSet(ih, "_IUPGTK_IGNORE_CHANGE", NULL);
  }
  return 0;
}

IUP_SDK_API int iupdrvTabsIsTabVisible(Ihandle* child, int pos)
{
  GtkWidget* tab_page = (GtkWidget*)iupAttribGet(child, "_IUPTAB_PAGE");
  (void)pos;
  return iupgtkIsVisible(tab_page);
}

static int gtkTabsSetFontAttrib(Ihandle* ih, const char* value)
{
  if (!iupdrvSetFontAttrib(ih, value))
    return 0;
  if (ih->handle)
    gtkTabsUpdatePageFont(ih);
  return 1;
}

static int gtkTabsSetFgColorAttrib(Ihandle* ih, const char* value)
{
  unsigned char r, g, b;
  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;

  iupgtkSetFgColor(ih->handle, r, g, b);
  gtkTabsUpdatePageFgColor(ih, r, g, b);

  return 1;
}

static int gtkTabsSetBgColorAttrib(Ihandle* ih, const char* value)
{
  unsigned char r, g, b;
  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;

  iupgtkSetBgColor(ih->handle, r, g, b);
  gtkTabsUpdatePageBgColor(ih, r, g, b);

  return 1;
}

static int gtkTabsSetAllowReorderAttrib(Ihandle* ih, const char* value)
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


/* ------------------------------------------------------------------------- */
/* gtkTabs - Callbacks                                                       */
/* ------------------------------------------------------------------------- */

static void gtkTabsPageReordered(GtkNotebook* notebook, GtkWidget* child_page, guint new_pos, Ihandle* ih)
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

static Ihandle* gtkTabsGetPageChild(Ihandle* ih, GtkWidget* page)
{
  Ihandle* child;
  for (child = ih->firstchild; child; child = child->brother)
  {
    if ((GtkWidget*)iupAttribGet(child, "_IUPTAB_PAGE") == page)
      return child;
  }
  return NULL;
}

static gboolean gtkTabsChangeIdle(gpointer data)
{
  Ihandle* ih = (Ihandle*)data;
  IFnnn cb = (IFnnn)IupGetCallback(ih, "TABCHANGE_CB");
  int prev_pos = iupAttribGetInt(ih, "_IUPGTK_TABCHANGE_PREV");
  int pos = iupdrvTabsGetCurrentTab(ih);

  iupAttribSet(ih, "_IUPGTK_TABCHANGE_ID", NULL);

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

static void gtkTabsSwitchPage(GtkNotebook* notebook, void* page, int pos, Ihandle* ih)
{
  int prev_pos = iupdrvTabsGetCurrentTab(ih);

  Ihandle* child = gtkTabsGetPageChild(ih, (GtkWidget*)page);
  Ihandle* prev_child = IupGetChild(ih, prev_pos);

  GtkWidget* tab_container = (GtkWidget*)iupAttribGet(child, "_IUPTAB_CONTAINER");
  GtkWidget* prev_tab_container = (GtkWidget*)iupAttribGet(prev_child, "_IUPTAB_CONTAINER");

  if (tab_container) gtk_widget_show(tab_container);   /* show new page, if any */

  /* while a tab is being removed prev_child is another tab, hiding it would blank the wrong page */
  if (iupAttribGet(ih, "_IUPGTK_IGNORE_SWITCHPAGE"))
    return;

  if (prev_tab_container) gtk_widget_hide(prev_tab_container);  /* hide previous page, if any */

  if (iupAttribGet(ih, "_IUPGTK_IGNORE_CHANGE"))
    return;

  if (!IupGetCallback(ih, "TABCHANGE_CB") && !IupGetCallback(ih, "TABCHANGEPOS_CB"))
    return;

  if (!iupAttribGet(ih, "_IUPGTK_TABCHANGE_ID"))
  {
    iupAttribSetInt(ih, "_IUPGTK_TABCHANGE_PREV", prev_pos);
    iupAttribSetInt(ih, "_IUPGTK_TABCHANGE_ID", (int)g_idle_add(gtkTabsChangeIdle, ih));
  }

  (void)notebook;
  (void)pos;
}

static gboolean gtkTabsButtonPressEvent(GtkWidget* widget, GdkEventButton* evt, Ihandle* child)
{
  Ihandle* ih = IupGetParent(child);
  IFni cb = (IFni)IupGetCallback(ih, "RIGHTCLICK_CB");

  if (evt->type == GDK_BUTTON_PRESS && evt->button == 3 && cb)
  {
    GtkWidget* tab_page = (GtkWidget*)iupAttribGet(child, "_IUPTAB_PAGE");
    int pos = gtk_notebook_page_num((GtkNotebook*)ih->handle, tab_page);
    cb(ih, pos);
  }

  (void)widget;

  return iupgtkButtonEvent(widget, evt, ih);
}

static void gtkTabsCloseButtonClicked(GtkButton* widget, Ihandle* child)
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
      gtk_widget_hide(tab_page);
  }

  (void)widget;
}

/* ------------------------------------------------------------------------- */
/* gtkTabs - Methods and Init Class                                          */
/* ------------------------------------------------------------------------- */
static void gtkTabsChildAddedMethod(Ihandle* ih, Ihandle* child)
{
  if (iupAttribGet(ih, "_IUPTABS_REORDERING"))
    return;

  /* make sure it has at least one name */
  if (!iupAttribGetHandleName(child))
    iupAttribSetHandleName(child);

  if (ih->handle)
  {
    GtkWidget* evtBox, *tab_page, *tab_container, *box = NULL;
    GtkWidget* tab_label = NULL, *tab_image = NULL, *tab_close = NULL;
    char* tabtitle, *tabimage;
    int pos;
    unsigned char r, g, b;

    pos = IupGetChildPos(ih, child);

    /* Can not hide the tab_page,
       or the tab will be automatically hidden.
       So create a secondary container to hide its child instead. */
#if GTK_CHECK_VERSION(3, 0, 0)
    tab_page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
#else
    tab_page = gtk_vbox_new(FALSE, 0);
#endif
    gtk_widget_show(tab_page);

    tab_container = gtk_fixed_new(); /* can not use iupgtkNativeContainerNew here in GTK3 */
    gtk_widget_show(tab_container);

    gtk_container_add((GtkContainer*)tab_page, tab_container);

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
      iupgtkSetMnemonicTitle(ih, (GtkLabel*)tab_label, tabtitle);

      if (ih->data->orientation == ITABS_VERTICAL)
        gtk_label_set_angle((GtkLabel*)tab_label, 90);
    }

    if (tabimage)
    {
      GdkPixbuf* pixbuf = iupImageGetImage(tabimage, ih, 0, NULL);

      tab_image = gtk_image_new();

      if (pixbuf)
        gtkTabsApplyTabImage(ih, (GtkImage*)tab_image, pixbuf);
    }

    if(ih->data->show_close)
    {
#if GTK_CHECK_VERSION(3, 10, 0)
      GtkWidget* image = gtk_image_new_from_icon_name("window-close", GTK_ICON_SIZE_MENU);
#else
      GtkWidget* image = gtk_image_new_from_stock(GTK_STOCK_CLOSE, GTK_ICON_SIZE_MENU);
#endif

      tab_close = gtk_button_new();
      gtk_button_set_image((GtkButton*)tab_close, image);
      gtk_button_set_relief((GtkButton*)tab_close, GTK_RELIEF_NONE);
#if GTK_CHECK_VERSION(3, 20, 0)
      gtk_widget_set_focus_on_click(tab_close, FALSE);
#else
      gtk_button_set_focus_on_click(GTK_BUTTON(tab_close), FALSE);
#endif
      iupgtkSetCanFocus(tab_close, FALSE);

      g_signal_connect(G_OBJECT(tab_close), "clicked", G_CALLBACK(gtkTabsCloseButtonClicked), child);
    }

    iupAttribSet(ih, "_IUPGTK_IGNORE_CHANGE", "1");

#if GTK_CHECK_VERSION(3, 0, 0)
    if (ih->data->orientation == ITABS_VERTICAL)
      box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    else
      box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);
#else
    if (ih->data->orientation == ITABS_VERTICAL)
      box = gtk_vbox_new(FALSE, 2);
    else
      box = gtk_hbox_new(FALSE, 2);
#endif
    gtk_widget_show(box);

    /* RIGHTCLICK_CB will not work without the eventbox */
    evtBox = gtk_event_box_new();
#if GTK_CHECK_VERSION(2, 2, 0) && !GTK_CHECK_VERSION(3, 0, 0)
    gtk_event_box_set_visible_window((GtkEventBox*)evtBox, FALSE);
#endif
    gtk_widget_add_events(evtBox, GDK_BUTTON_PRESS_MASK);
    g_signal_connect(G_OBJECT(evtBox), "button-press-event", G_CALLBACK(gtkTabsButtonPressEvent), child);

    if (tab_image)
      gtk_container_add((GtkContainer*)box, tab_image);
    if (tab_label)
      gtk_container_add((GtkContainer*)box, tab_label);
    if (tab_close)
      gtk_container_add((GtkContainer*)box, tab_close);

    gtk_container_add((GtkContainer*)evtBox, box);
    gtk_notebook_insert_page((GtkNotebook*)ih->handle, tab_page, evtBox, pos);
    if (tab_label)
      gtk_notebook_set_menu_label_text((GtkNotebook*)ih->handle, tab_page, gtk_label_get_text((GtkLabel*)tab_label));

    gtk_widget_realize(tab_page);

    iupAttribSet(child, "_IUPGTK_TABBOX", (char*)box);
    iupAttribSet(child, "_IUPGTK_TABCLOSE", (char*)tab_close);
    iupAttribSet(child, "_IUPGTK_TABIMAGE", (char*)tab_image);  /* store it even if its NULL */
    iupAttribSet(child, "_IUPGTK_TABLABEL", (char*)tab_label);
    iupAttribSet(child, "_IUPTAB_CONTAINER", (char*)tab_container);
    iupAttribSet(child, "_IUPTAB_PAGE", (char*)tab_page);

    char* allow_reorder = iupAttribGet(ih, "ALLOWREORDER");
    if (iupStrBoolean(allow_reorder))
      gtk_notebook_set_tab_reorderable((GtkNotebook*)ih->handle, tab_page, TRUE);

    iupStrToRGB(IupGetAttribute(ih, "BGCOLOR"), &r, &g, &b);
    iupgtkSetBgColor(tab_container, r, g, b);

    if (tabtitle)
    {
      iupgtkUpdateWidgetFont(ih, tab_label);

      iupTabsGetTabForeColor(ih, child, pos);
      iupStrToRGB(IupGetAttribute(ih, "FGCOLOR"), &r, &g, &b);
      gtkTabsSetLabelFgColor(child, tab_label, r, g, b);

      gtk_widget_show(tab_label);
      gtk_widget_realize(tab_label);
    }

    if (tabimage)
    {
      gtk_widget_show(tab_image);
      gtk_widget_realize(tab_image);
    }

    if (ih->data->show_close)
    {
      gtk_widget_show(tab_close);
      gtk_widget_realize(tab_close);
    }

    iupAttribSet(ih, "_IUPGTK_IGNORE_CHANGE", NULL);

    if (pos != iupdrvTabsGetCurrentTab(ih))
      gtk_widget_hide(tab_container);
  }
}

static void gtkTabsChildRemovedMethod(Ihandle* ih, Ihandle* child, int pos)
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
          iupAttribSet(ih, "_IUPGTK_IGNORE_SWITCHPAGE", "1");

        iupTabsCheckCurrentTab(ih, pos, 1);

        iupAttribSet(ih, "_IUPGTK_IGNORE_CHANGE", "1");
        gtk_notebook_remove_page((GtkNotebook*)ih->handle, page_num);
        iupAttribSet(ih, "_IUPGTK_IGNORE_CHANGE", NULL);
      }
    }
  }

  child->handle = NULL;

  iupAttribSet(child, "_IUPGTK_TABCLOSE", NULL);
  iupAttribSet(child, "_IUPGTK_TABBOX", NULL);
  iupAttribSet(child, "_IUPGTK_TABIMAGE", NULL);
  iupAttribSet(child, "_IUPGTK_TABLABEL", NULL);
  iupAttribSet(child, "_IUPTAB_CONTAINER", NULL);
  iupAttribSet(child, "_IUPTAB_PAGE", NULL);

  iupAttribSet(ih, "_IUPGTK_IGNORE_SWITCHPAGE", NULL);
}

static int gtkTabsGetCloseButtonSize(Ihandle* ih)
{
  Ihandle* child;
  for (child = ih->firstchild; child; child = child->brother)
  {
    GtkWidget* tab_close = (GtkWidget*)iupAttribGet(child, "_IUPGTK_TABCLOSE");
    if (tab_close)
    {
      GtkRequisition requisition;
#if GTK_CHECK_VERSION(3, 0, 0)
      gtk_widget_get_preferred_size(tab_close, NULL, &requisition);
#else
      gtk_widget_size_request(tab_close, &requisition);
#endif
      return requisition.width + 2;
    }
  }
  return 0;
}

#if GTK_CHECK_VERSION(3, 0, 0)
typedef struct _IgtkTabsMetrics
{
  int measured, along_pad, along_min, header, cross_pad, cross_min;
} IgtkTabsMetrics;

static void gtkTabsMeasureNotebook(GtkPositionType pos, int count, int size, int* along, int* cross)
{
  GtkWidget* window = gtk_offscreen_window_new();
  GtkWidget* notebook = gtk_notebook_new();
  int i, width, height;

  gtk_notebook_set_tab_pos((GtkNotebook*)notebook, pos);
  for (i = 0; i < count; i++)
  {
    GtkWidget* label = gtk_drawing_area_new();
    gtk_widget_set_size_request(label, size, size);
    gtk_notebook_append_page((GtkNotebook*)notebook, gtk_box_new(GTK_ORIENTATION_VERTICAL, 0), label);
  }
  gtk_container_add((GtkContainer*)window, notebook);
  gtk_widget_show_all(window);

  gtk_widget_get_preferred_width(notebook, &width, NULL);
  gtk_widget_get_preferred_height(notebook, &height, NULL);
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

  gtk_widget_destroy(window);
}

static IgtkTabsMetrics* gtkTabsGetMetrics(int vertical_row)
{
  static IgtkTabsMetrics metrics[2];
  IgtkTabsMetrics* m = &metrics[vertical_row];

  if (!m->measured)
  {
    GtkPositionType pos = vertical_row ? GTK_POS_LEFT : GTK_POS_TOP;
    int along1, along2, cross, unused;

    gtkTabsMeasureNotebook(pos, 1, 200, &along1, &cross);
    gtkTabsMeasureNotebook(pos, 2, 200, &along2, &unused);
    m->along_pad = along2 - along1 - 200;
    m->header = along1 - (along2 - along1);
    m->cross_pad = cross - 200;

    gtkTabsMeasureNotebook(pos, 1, 1, &along1, &m->cross_min);
    gtkTabsMeasureNotebook(pos, 2, 1, &along2, &unused);
    m->along_min = along2 - along1;

    m->measured = 1;
  }

  return m;
}
#endif

IUP_SDK_API void iupdrvTabsGetTabSize(Ihandle* ih, const char* tab_title, const char* tab_image, int* tab_width, int* tab_height)
{
  int width = 0;
  int height = 0;
  int text_width = 0;
  int text_height = 0;

  if (tab_title)
  {
    text_width = iupdrvFontGetStringWidth(ih, tab_title);
    iupdrvFontGetCharSize(ih, NULL, &text_height);
    width = text_width;
    height = text_height;
  }

  if (tab_image)
  {
    void* img = iupImageGetImage(tab_image, ih, 0, NULL);
    if (img)
    {
      int img_w, img_h;
      iupgtkPixbufGetSize((GdkPixbuf*)img, &img_w, &img_h);
      iupTabsScaleImageSize(ih, img_w, img_h, &img_w, &img_h);
      width += img_w;
      if (tab_title)
        width += 2;
      if (img_h > height)
        height = img_h;
    }
  }

  if (ih->data->show_close && ih->handle)
    width += gtkTabsGetCloseButtonSize(ih);

#if GTK_CHECK_VERSION(3, 0, 0)
  if (ih->handle)
  {
    GtkNotebook* notebook = (GtkNotebook*)ih->handle;
    GtkWidget* page = gtk_notebook_get_nth_page(notebook, 0);
    GtkWidget* evtbox = page ? gtk_notebook_get_tab_label(notebook, page) : NULL;
    if (evtbox)
    {
      GtkRequisition req;
      int our_w, our_h;
      Ihandle* first = ih->firstchild;
      char* ft = first ? iupAttribGet(first, "TABTITLE") : NULL;
      if (!ft && first) ft = iupAttribGetId(ih, "TABTITLE", 0);
      if (!ft) ft = "     ";

      gtk_widget_get_preferred_size(evtbox, NULL, &req);
      our_w = iupdrvFontGetStringWidth(ih, ft);
      iupdrvFontGetCharSize(ih, NULL, &our_h);

      if (ih->data->orientation == ITABS_VERTICAL)
      {
        int req_w = req.width;
        req.width = req.height;
        req.height = req_w;
      }

      width += req.width - our_w - ((ih->data->show_close) ? gtkTabsGetCloseButtonSize(ih) : 0);
      height += req.height - our_h;
    }
  }

  {
    int vertical_row = (ih->data->type == ITABS_LEFT || ih->data->type == ITABS_RIGHT);
    int vertical_text = (ih->data->orientation == ITABS_VERTICAL);
    IgtkTabsMetrics* metrics = gtkTabsGetMetrics(vertical_row);
    int e = iupdrvTabsExtraMargin();
    int m = 4 + e, s = 2 + 2 * e;
    int phys_w = vertical_text ? height : width;
    int phys_h = vertical_text ? width : height;
    int along = vertical_row ? phys_h : phys_w;
    int cross = vertical_row ? phys_w : phys_h;

    along = iupMAX(along + metrics->along_pad, metrics->along_min);
    if (vertical_row && vertical_text)
      along += iupMAX(0, metrics->header - 2 * m);
    else
      along += iupMAX(0, metrics->header - (2 * m - s)) - s;

    cross = iupMAX(cross + metrics->cross_pad, metrics->cross_min) - (2 * m + s);
    if (!vertical_row)
      cross -= 6;

    phys_w = vertical_row ? cross : along;
    phys_h = vertical_row ? along : cross;
    width = vertical_text ? phys_h : phys_w;
    height = vertical_text ? phys_w : phys_h;
  }
#else
  if (ih->handle)
  {
    GtkStyle* style = gtk_widget_get_style(GTK_WIDGET(ih->handle));
    gint tab_curvature = 1, focus_width = 1, tab_overlap = 2;
    gtk_widget_style_get(GTK_WIDGET(ih->handle), "tab-curvature", &tab_curvature, "focus-line-width", &focus_width, "tab-overlap", &tab_overlap, NULL);
    width += 2 * style->xthickness + 2 * (tab_curvature + focus_width + gtk_notebook_get_tab_hborder((GtkNotebook*)ih->handle)) - tab_overlap;
    height += 2 * style->ythickness + 2 * (gtk_notebook_get_tab_vborder((GtkNotebook*)ih->handle) + focus_width);
  }
  else
  {
    width += 10;
    height += 10;
  }
#endif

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

IUP_SDK_API void iupdrvTabsSetTabForeColor(Ihandle* ih, int pos, const char* color)
{
  Ihandle* child = IupGetChild(ih, pos);
  GtkWidget* tab_label = child ? (GtkWidget*)iupAttribGet(child, "_IUPGTK_TABLABEL") : NULL;
  unsigned char r, g, b;
  if (!tab_label)
    return;
  if (!iupStrToRGB(color, &r, &g, &b))
    iupStrToRGB(IupGetAttribute(ih, "FGCOLOR"), &r, &g, &b);
  iupgtkSetFgColor(tab_label, r, g, b);
}

static void gtkTabsLayoutUpdateMethod(Ihandle* ih)
{
  gtkTabsUpdateScrollable(ih);
  iupTabsUpdateEmptyVisible(ih);
  iupdrvBaseLayoutUpdateMethod(ih);
}

static int gtkTabsMapMethod(Ihandle* ih)
{
  ih->handle = gtk_notebook_new();
  if (!ih->handle)
    return IUP_ERROR;

  gtkTabsUpdateTabType(ih);

  /* add to the parent, all GTK controls must call this. */
  iupgtkAddToParent(ih);

  gtk_widget_add_events(ih->handle, GDK_ENTER_NOTIFY_MASK|GDK_LEAVE_NOTIFY_MASK);

  g_signal_connect(G_OBJECT(ih->handle), "enter-notify-event",  G_CALLBACK(iupgtkEnterLeaveEvent), ih);
  g_signal_connect(G_OBJECT(ih->handle), "leave-notify-event",  G_CALLBACK(iupgtkEnterLeaveEvent), ih);
  g_signal_connect(G_OBJECT(ih->handle), "focus-in-event",      G_CALLBACK(iupgtkFocusInOutEvent), ih);
  g_signal_connect(G_OBJECT(ih->handle), "focus-out-event",     G_CALLBACK(iupgtkFocusInOutEvent), ih);
  g_signal_connect(G_OBJECT(ih->handle), "key-press-event",     G_CALLBACK(iupgtkKeyPressEvent),   ih);
  g_signal_connect(G_OBJECT(ih->handle), "show-help",           G_CALLBACK(iupgtkShowHelp),        ih);

  g_signal_connect(G_OBJECT(ih->handle), "switch-page",         G_CALLBACK(gtkTabsSwitchPage), ih);
  g_signal_connect(G_OBJECT(ih->handle), "page-reordered",      G_CALLBACK(gtkTabsPageReordered), ih);

  gtk_widget_realize(ih->handle);

  /* Create pages and tabs */
  if (ih->firstchild)
  {
    Ihandle* child;
    Ihandle* current_child = (Ihandle*)iupAttribGet(ih, "_IUPTABS_VALUE_HANDLE");

    for (child = ih->firstchild; child; child = child->brother)
      gtkTabsChildAddedMethod(ih, child);

    if (current_child)
    {
      IupSetAttribute(ih, "VALUE_HANDLE", (char*)current_child);

      /* current value is now given by the native system */
      iupAttribSet(ih, "_IUPTABS_VALUE_HANDLE", NULL);
    }

  }

  return IUP_NOERROR;
}

static int gtkTabsSetTabTipAttrib(Ihandle* ih, int pos, const char* value)
{
  Ihandle* child = IupGetChild(ih, pos);
  if (child)
  {
    GtkWidget* tab_label = (GtkWidget*)iupAttribGet(child, "_IUPGTK_TABLABEL");
    if (tab_label)
    {
      if (value)
        gtk_widget_set_tooltip_text(tab_label, iupgtkStrConvertToSystem(value));
      else
        gtk_widget_set_tooltip_text(tab_label, NULL);
    }
  }

  return 0;
}

static int gtkTabsSetShowCloseAttrib(Ihandle* ih, int pos, const char* value)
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
          gtkTabsSetShowCloseAttrib(ih, i, value);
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
    {
      GtkWidget* tab_close = (GtkWidget*)iupAttribGet(child, "_IUPGTK_TABCLOSE");

      if (iupStrBoolean(value))
      {
        if (!tab_close)
        {
          GtkWidget* box;

#if GTK_CHECK_VERSION(3, 10, 0)
          GtkWidget* image = gtk_image_new_from_icon_name("window-close", GTK_ICON_SIZE_MENU);
#else
          GtkWidget* image = gtk_image_new_from_stock(GTK_STOCK_CLOSE, GTK_ICON_SIZE_MENU);
#endif

          tab_close = gtk_button_new();
          gtk_button_set_image((GtkButton*)tab_close, image);
          gtk_button_set_relief((GtkButton*)tab_close, GTK_RELIEF_NONE);
#if GTK_CHECK_VERSION(3, 20, 0)
          gtk_widget_set_focus_on_click(tab_close, FALSE);
#else
          gtk_button_set_focus_on_click(GTK_BUTTON(tab_close), FALSE);
#endif
          iupgtkSetCanFocus(tab_close, FALSE);

          g_signal_connect(G_OBJECT(tab_close), "clicked", G_CALLBACK(gtkTabsCloseButtonClicked), child);

          box = (GtkWidget*)iupAttribGet(child, "_IUPGTK_TABBOX");
          if (box)
            gtk_container_add((GtkContainer*)box, tab_close);

          gtk_widget_show(tab_close);
          iupAttribSet(child, "_IUPGTK_TABCLOSE", (char*)tab_close);
        }
      }
      else
      {
        if (tab_close)
        {
          gtk_widget_destroy(tab_close);
          iupAttribSet(child, "_IUPGTK_TABCLOSE", NULL);
        }
      }
    }

    return 0;
  }
}

static void gtkTabsUnMapMethod(Ihandle* ih)
{
  int change_id = iupAttribGetInt(ih, "_IUPGTK_TABCHANGE_ID");
  if (change_id)
  {
    g_source_remove(change_id);
    iupAttribSet(ih, "_IUPGTK_TABCHANGE_ID", NULL);
  }

  iupdrvBaseUnMapMethod(ih);
}

IUP_SDK_API void iupdrvTabsInitClass(Iclass* ic)
{
  /* Driver Dependent Class functions */
  ic->Map = gtkTabsMapMethod;
  ic->UnMap = gtkTabsUnMapMethod;
  ic->LayoutUpdate = gtkTabsLayoutUpdateMethod;
  ic->ChildAdded     = gtkTabsChildAddedMethod;
  ic->ChildRemoved   = gtkTabsChildRemovedMethod;

  /* Driver Dependent Attribute functions */

  iupClassRegisterCallback(ic, "TABCLOSE_CB", "i");

  /* Common */
  iupClassRegisterAttribute(ic, "FONT", NULL, gtkTabsSetFontAttrib, IUPAF_SAMEASSYSTEM, "DEFAULTFONT", IUPAF_NOT_MAPPED);  /* inherited */

  /* Visual */
  iupClassRegisterAttribute(ic, "BGCOLOR", NULL, gtkTabsSetBgColorAttrib, IUPAF_SAMEASSYSTEM, "DLGBGCOLOR", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "FGCOLOR", NULL, gtkTabsSetFgColorAttrib, IUPAF_SAMEASSYSTEM, "DLGFGCOLOR", IUPAF_DEFAULT);
  /* IupTabs only */
  iupClassRegisterAttribute(ic, "TABTYPE", iupTabsGetTabTypeAttrib, gtkTabsSetTabTypeAttrib, IUPAF_SAMEASSYSTEM, "TOP", IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TABORIENTATION", iupTabsGetTabOrientationAttrib, gtkTabsSetTabOrientationAttrib, IUPAF_SAMEASSYSTEM, "HORIZONTAL", IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ALLOWREORDER", NULL, gtkTabsSetAllowReorderAttrib, IUPAF_SAMEASSYSTEM, "NO", IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "TABTITLE", iupTabsGetTitleAttrib, gtkTabsSetTabTitleAttrib, IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "TABTIP", NULL, gtkTabsSetTabTipAttrib, IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "TABIMAGE", NULL, gtkTabsSetTabImageAttrib, IUPAF_IHANDLENAME|IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "TABVISIBLE", iupTabsGetTabVisibleAttrib, gtkTabsSetTabVisibleAttrib, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TABPADDING", iupTabsGetTabPaddingAttrib, gtkTabsSetTabPaddingAttrib, IUPAF_SAMEASSYSTEM, "0x0", IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "SHOWCLOSE", NULL, gtkTabsSetShowCloseAttrib, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  /* NOT supported */
  iupClassRegisterAttribute(ic, "MULTILINE", NULL, NULL, NULL, NULL, IUPAF_NOT_SUPPORTED);
}
