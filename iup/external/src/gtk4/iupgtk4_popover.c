/** \file
 * \brief IupPopover control for GTK4
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdlib.h>

#include "iup.h"
#include "iupcbs.h"

#include "iup_object.h"
#include "iup_layout.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_class.h"
#include "iup_popover.h"

#include "iupgtk4_drv.h"


static void gtk4PopoverClosedCb(GtkPopover* popover, Ihandle* ih)
{
  IFni show_cb;

  (void)popover;

  show_cb = (IFni)IupGetCallback(ih, "SHOW_CB");
  if (show_cb)
    show_cb(ih, IUP_HIDE);
}

static void gtk4PopoverAnchorDestroyCb(GtkWidget* anchor, Ihandle* ih)
{
  (void)anchor;

  iupAttribSet(ih, "_IUPGTK4_POPOVER_ANCHOR", NULL);

  if (ih->handle && gtk_widget_get_parent((GtkWidget*)ih->handle))
    gtk_widget_unparent((GtkWidget*)ih->handle);
}

static int gtk4PopoverSetVisibleAttrib(Ihandle* ih, const char* value)
{
  GtkPopover* popover;

  if (iupStrBoolean(value))
  {
    Ihandle* anchor = (Ihandle*)iupAttribGet(ih, "_IUP_POPOVER_ANCHOR");
    int ax, ay, aw, ah;
    GtkWidget* anchor_widget = (GtkWidget*)iupPopoverGetAnchorHandle(ih, &ax, &ay, &aw, &ah);
    if (!anchor_widget)
      return 0;

    if (!ih->handle)
    {
      if (IupMap(ih) == IUP_ERROR)
        return 0;
    }

    popover = (GtkPopover*)ih->handle;

    {
      int show_arrow = iupAttribGetBoolean(ih, "ARROW");
      gtk_popover_set_has_arrow(popover, show_arrow);
    }

    /* Layout the child before computing offsets (need popover size) */
    if (ih->firstchild && ih->firstchild->handle)
    {
      iupLayoutCompute(ih);
      iupLayoutUpdate(ih->firstchild);
    }

    {
      int position = iupPopoverGetPosition(ih);
      GtkPositionType gtk_pos;
      GtkAlign align = GTK_ALIGN_CENTER;

      switch (position)
      {
      case IUP_POPOVER_TOP:
      case IUP_POPOVER_TOPLEFT:
      case IUP_POPOVER_TOPRIGHT:
        gtk_pos = GTK_POS_TOP;
        break;
      case IUP_POPOVER_LEFT:
      case IUP_POPOVER_LEFTTOP:
      case IUP_POPOVER_LEFTBOTTOM:
        gtk_pos = GTK_POS_LEFT;
        break;
      case IUP_POPOVER_RIGHT:
      case IUP_POPOVER_RIGHTTOP:
      case IUP_POPOVER_RIGHTBOTTOM:
        gtk_pos = GTK_POS_RIGHT;
        break;
      default:
        gtk_pos = GTK_POS_BOTTOM;
        break;
      }

      switch (position)
      {
      case IUP_POPOVER_BOTTOMLEFT:
      case IUP_POPOVER_TOPLEFT:
      case IUP_POPOVER_LEFTTOP:
      case IUP_POPOVER_RIGHTTOP:
        align = GTK_ALIGN_START;
        break;
      case IUP_POPOVER_BOTTOMRIGHT:
      case IUP_POPOVER_TOPRIGHT:
      case IUP_POPOVER_LEFTBOTTOM:
      case IUP_POPOVER_RIGHTBOTTOM:
        align = GTK_ALIGN_END;
        break;
      }

      if (gtk_pos == GTK_POS_TOP || gtk_pos == GTK_POS_BOTTOM)
      {
        gtk_widget_set_halign(GTK_WIDGET(popover), align);
        gtk_widget_set_valign(GTK_WIDGET(popover), GTK_ALIGN_CENTER);
      }
      else
      {
        gtk_widget_set_halign(GTK_WIDGET(popover), GTK_ALIGN_CENTER);
        gtk_widget_set_valign(GTK_WIDGET(popover), align);
      }

      gtk_popover_set_position(popover, gtk_pos);

      {
        int offsetx = iupAttribGetInt(ih, "OFFSETX");
        int offsety = iupAttribGetInt(ih, "OFFSETY");

        int is_area = (anchor_widget != (GtkWidget*)anchor->handle) || iupAttribGet(ih, "ANCHORRECT") != NULL;

        if (offsetx != 0 || offsety != 0 || is_area)
        {
          GdkRectangle pointing_to;

          if (!is_area)
          {
            aw = gtk_widget_get_width(anchor_widget);
            ah = gtk_widget_get_height(anchor_widget);
          }

          pointing_to.x = ax + offsetx;
          pointing_to.y = ay + offsety;
          pointing_to.width = aw;
          pointing_to.height = ah;

          if (gtk_pos == GTK_POS_TOP || gtk_pos == GTK_POS_BOTTOM)
          {
            if (align == GTK_ALIGN_END)
              pointing_to.x += aw - 1;
            if (align != GTK_ALIGN_CENTER)
              pointing_to.width = 1;
          }
          else
          {
            if (align == GTK_ALIGN_END)
              pointing_to.y += ah - 1;
            if (align != GTK_ALIGN_CENTER)
              pointing_to.height = 1;
          }

          gtk_popover_set_pointing_to(popover, &pointing_to);
        }
        else
          gtk_popover_set_pointing_to(popover, NULL);
      }
    }

    gtk_popover_popup(popover);

    {
      IFni show_cb = (IFni)IupGetCallback(ih, "SHOW_CB");
      if (show_cb)
        show_cb(ih, IUP_SHOW);
    }
  }
  else
  {
    if (ih->handle)
    {
      popover = (GtkPopover*)ih->handle;
      gtk_popover_popdown(popover);
    }
  }

  return 0;
}

static char* gtk4PopoverGetVisibleAttrib(Ihandle* ih)
{
  GtkPopover* popover;

  if (!ih->handle)
    return "NO";

  popover = (GtkPopover*)ih->handle;
  if (!GTK_IS_WIDGET(popover))
    return "NO";

  return iupStrReturnBoolean(gtk_widget_get_visible(GTK_WIDGET(popover)));
}

static void gtk4PopoverLayoutUpdateMethod(Ihandle* ih)
{
  if (ih->firstchild)
  {
    ih->iclass->SetChildrenPosition(ih, 0, 0);
    iupLayoutUpdate(ih->firstchild);
  }
}

static void* gtk4PopoverGetInnerNativeContainerHandleMethod(Ihandle* ih, Ihandle* child)
{
  (void)child;
  return iupAttribGet(ih, "_IUP_GTK4_INNER_PARENT");
}

static int gtk4PopoverMapMethod(Ihandle* ih)
{
  GtkWidget* popover;
  GtkWidget* inner_parent;
  GtkWidget* anchor_widget;
  int ax, ay, aw, ah;

  /* GTK4 popover must be parented before children can be mapped/realized */
  anchor_widget = (GtkWidget*)iupPopoverGetAnchorHandle(ih, &ax, &ay, &aw, &ah);
  if (!anchor_widget || !GTK_IS_WIDGET(anchor_widget))
    return IUP_ERROR;

  popover = gtk_popover_new();
  if (!popover)
    return IUP_ERROR;

  g_object_ref_sink(popover);
  ih->handle = popover;

  {
    int autohide = iupAttribGetBoolean(ih, "AUTOHIDE");
    gtk_popover_set_autohide(GTK_POPOVER(popover), autohide);
  }

  gtk_widget_set_parent(popover, anchor_widget);

  inner_parent = iupgtk4NativeContainerNew();
  if (!inner_parent)
  {
    gtk_widget_unparent(popover);
    g_object_unref(popover);
    ih->handle = NULL;
    return IUP_ERROR;
  }

  iupgtk4NativeContainerSetIhandle(inner_parent, ih);
  gtk_popover_set_child(GTK_POPOVER(popover), inner_parent);
  iupAttribSet(ih, "_IUP_GTK4_INNER_PARENT", (char*)inner_parent);

  g_signal_connect(G_OBJECT(popover), "closed", G_CALLBACK(gtk4PopoverClosedCb), ih);

  /* Connect to anchor's destroy signal to unparent popover before anchor is finalized */
  g_signal_connect(G_OBJECT(anchor_widget), "destroy", G_CALLBACK(gtk4PopoverAnchorDestroyCb), ih);
  iupAttribSet(ih, "_IUPGTK4_POPOVER_ANCHOR", (char*)anchor_widget);

  return IUP_NOERROR;
}

static void gtk4PopoverUnMapMethod(Ihandle* ih)
{
  GtkWidget* popover = (GtkWidget*)ih->handle;
  GtkWidget* anchor = (GtkWidget*)iupAttribGet(ih, "_IUPGTK4_POPOVER_ANCHOR");

  if (anchor)
  {
    g_signal_handlers_disconnect_by_func(anchor, gtk4PopoverAnchorDestroyCb, ih);
    iupAttribSet(ih, "_IUPGTK4_POPOVER_ANCHOR", NULL);
  }

  if (popover)
  {
    if (gtk_widget_get_parent(popover))
      gtk_widget_unparent(popover);
    g_object_unref(popover);
  }

  ih->handle = NULL;
}

IUP_SDK_API void iupdrvPopoverInitClass(Iclass* ic)
{
  ic->Map = gtk4PopoverMapMethod;
  ic->UnMap = gtk4PopoverUnMapMethod;
  ic->LayoutUpdate = gtk4PopoverLayoutUpdateMethod;
  ic->GetInnerNativeContainerHandle = gtk4PopoverGetInnerNativeContainerHandleMethod;

  /* Override VISIBLE attribute, NOT_MAPPED because setter handles mapping */
  iupClassRegisterAttribute(ic, "VISIBLE", gtk4PopoverGetVisibleAttrib, gtk4PopoverSetVisibleAttrib, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
}
