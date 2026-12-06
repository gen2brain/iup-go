/** \file
 * \brief IupPopover control - FLTK implementation
 *
 * Uses Fl_Window with border(0).
 *
 * See Copyright Notice in "iup.h"
 */

#include <FL/Fl.H>
#include <FL/Fl_Window.H>
#include <FL/Fl_Group.H>
#include <FL/fl_draw.H>

#include <cstring>

extern "C" {
#include "iup.h"
#include "iupcbs.h"
#include "iup_object.h"
#include "iup_layout.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_class.h"
#include "iup_popover.h"
}


class IupFltkPopover : public Fl_Window
{
public:
  Ihandle* iup_handle;
  Fl_Group* content_group;
  int autohide_enabled;

  IupFltkPopover(int w, int h, Ihandle* ih, int autohide)
    : Fl_Window(w, h), iup_handle(ih), content_group(nullptr), autohide_enabled(autohide)
  {
    border(0);
    set_non_modal();

    content_group = new Fl_Group(1, 1, w - 2, h - 2);
    content_group->end();
    content_group->resizable(nullptr);

    end();
  }

protected:
  void draw() override
  {
    Fl_Window::draw();

    fl_color(FL_DARK2);
    fl_rect(0, 0, w(), h());
  }

public:
  int handle(int event) override
  {
    switch (event)
    {
      case FL_HIDE:
      {
        IFni cb = reinterpret_cast<IFni>(IupGetCallback(iup_handle, "SHOW_CB"));
        if (cb)
          cb(iup_handle, IUP_HIDE);
        break;
      }
      case FL_SHOW:
      {
        IFni cb = reinterpret_cast<IFni>(IupGetCallback(iup_handle, "SHOW_CB"));
        if (cb)
          cb(iup_handle, IUP_SHOW);
        break;
      }
      case FL_KEYBOARD:
      {
        if (autohide_enabled && Fl::event_key() == FL_Escape)
        {
          hide();
          return 1;
        }
        break;
      }
      case FL_UNFOCUS:
      {
        if (autohide_enabled)
        {
          Fl_Widget* f = Fl::focus();
          if (f && (f == this || contains(f)))
            break;

          auto* anchor = reinterpret_cast<Ihandle*>(iupAttribGet(iup_handle, "_IUP_POPOVER_ANCHOR"));
          Fl_Widget* below = Fl::belowmouse();
          if (anchor && anchor->handle && below == reinterpret_cast<Fl_Widget*>(anchor->handle))
            break;

          hide();
        }
        break;
      }
    }

    return Fl_Window::handle(event);
  }

};

static int fltkPopoverSetVisibleAttrib(Ihandle* ih, const char* value)
{
  if (iupStrBoolean(value))
  {
    int rx, ry, aw, ah;
    auto* anchor_widget = reinterpret_cast<Fl_Widget*>(iupPopoverGetAnchorHandle(ih, &rx, &ry, &aw, &ah));
    if (!anchor_widget)
      return 0;
    auto* anchor = reinterpret_cast<Ihandle*>(iupAttribGet(ih, "_IUP_POPOVER_ANCHOR"));
    bool is_area = anchor_widget != reinterpret_cast<Fl_Widget*>(anchor->handle);

    if (!ih->handle)
    {
      if (IupMap(ih) == IUP_ERROR)
        return 0;
    }

    auto* popover = reinterpret_cast<IupFltkPopover*>(ih->handle);

    popover->autohide_enabled = iupAttribGetBoolean(ih, "AUTOHIDE");

    if (ih->firstchild && ih->firstchild->handle)
    {
      iupLayoutCompute(ih);
      iupLayoutUpdate(ih->firstchild);
    }

    int ax, ay;
    if (anchor_widget->as_window())
    {
      ax = (static_cast<Fl_Window*>(anchor_widget))->x_root() + rx;
      ay = (static_cast<Fl_Window*>(anchor_widget))->y_root() + ry;
    }
    else
    {
      Fl_Window* win = anchor_widget->window();
      ax = (win ? win->x_root() : 0) + anchor_widget->x() + rx;
      ay = (win ? win->y_root() : 0) + anchor_widget->y() + ry;
    }

    if (!is_area && !iupAttribGet(ih, "ANCHORRECT"))
    {
      aw = anchor_widget->w();
      ah = anchor_widget->h();
    }

    int x, y;
    iupPopoverCalcPosition(ih,
      ax, ay, aw, ah,
      ih->currentwidth, ih->currentheight,
      &x, &y);

    popover->resize(x, y, ih->currentwidth, ih->currentheight);

    if (popover->content_group)
      popover->content_group->resize(1, 1, ih->currentwidth - 2, ih->currentheight - 2);

    popover->show();
  }
  else
  {
    if (ih->handle)
    {
      auto* popover = reinterpret_cast<IupFltkPopover*>(ih->handle);
      popover->hide();
    }
  }

  return 0;
}

static char* fltkPopoverGetVisibleAttrib(Ihandle* ih)
{
  if (!ih->handle)
    return const_cast<char*>("NO");

  auto* popover = reinterpret_cast<IupFltkPopover*>(ih->handle);
  return iupStrReturnBoolean(popover->visible());
}

static void fltkPopoverLayoutUpdateMethod(Ihandle* ih)
{
  if (ih->firstchild)
  {
    ih->iclass->SetChildrenPosition(ih, 1, 1);
    iupLayoutUpdate(ih->firstchild);
  }
}

static void* fltkPopoverGetInnerNativeContainerHandleMethod(Ihandle* ih, Ihandle* child)
{
  (void)child;
  auto* popover = reinterpret_cast<IupFltkPopover*>(ih->handle);
  if (popover)
    return reinterpret_cast<void*>(popover->content_group);
  return nullptr;
}

static int fltkPopoverMapMethod(Ihandle* ih)
{
  int autohide = iupAttribGetBoolean(ih, "AUTOHIDE");

  auto* popover = new IupFltkPopover(100, 100, ih, autohide);

  ih->handle = reinterpret_cast<InativeHandle*>(popover);

  return IUP_NOERROR;
}

static void fltkPopoverUnMapMethod(Ihandle* ih)
{
  auto* popover = reinterpret_cast<IupFltkPopover*>(ih->handle);

  if (popover)
  {
    popover->hide();
    delete popover;
  }

  ih->handle = nullptr;
}

extern "C" IUP_SDK_API void iupdrvPopoverInitClass(Iclass* ic)
{
  ic->Map = fltkPopoverMapMethod;
  ic->UnMap = fltkPopoverUnMapMethod;
  ic->LayoutUpdate = fltkPopoverLayoutUpdateMethod;
  ic->GetInnerNativeContainerHandle = fltkPopoverGetInnerNativeContainerHandleMethod;

  iupClassRegisterAttribute(ic, "VISIBLE", fltkPopoverGetVisibleAttrib, fltkPopoverSetVisibleAttrib, nullptr, nullptr, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
}
