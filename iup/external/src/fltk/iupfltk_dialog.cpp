/** \file
 * \brief IupDialog - FLTK Implementation
 *
 * See Copyright Notice in "iup.h"
 */

#include <FL/Fl.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Menu_Bar.H>
#include <FL/fl_draw.H>
#include <FL/platform.H>

#include <cstring>
#include <climits>

extern "C" {
#include "iup.h"
#include "iupcbs.h"
#include "iup_class.h"
#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_drv.h"
#include "iup_drvinfo.h"
#include "iup_focus.h"
#include "iup_str.h"
#define _IUPDLG_PRIVATE
#include "iup_dialog.h"
#include "iup_dlglist.h"
#include "iup_image.h"
}

#include "iupfltk_drv.h"

#ifdef IUPX11_USE_DLOPEN
#include "iupunix_x11.h"
#endif


class IupFltkDialogInner : public Fl_Group
{
public:
  Fl_Image* bg_image;
  Ihandle* iup_handle;

  IupFltkDialogInner(int x, int y, int w, int h, Ihandle* ih)
    : Fl_Group(x, y, w, h), bg_image(nullptr), iup_handle(ih) {}

protected:
  void draw() override
  {
    if (bg_image)
    {
      fl_push_clip(x(), y(), w(), h());

      if (iup_handle && iupAttribGetBoolean(iup_handle, "BACKIMAGEZOOM"))
      {
        Fl_Image* scaled = bg_image->copy(w(), h());
        if (scaled)
        {
          scaled->draw(x(), y());
          delete scaled;
        }
      }
      else
      {
        for (int iy = y(); iy < y() + h(); iy += bg_image->h())
          for (int ix = x(); ix < x() + w(); ix += bg_image->w())
            bg_image->draw(ix, iy);
      }

      fl_pop_clip();
      draw_children();
    }
    else
      Fl_Group::draw();
  }
};

static int fltk_frame_left = -1;
static int fltk_frame_top = -1;

static int fltkDialogReadFrameExtents(Fl_Window* window, int* left, int* top)
{
#if defined(FLTK_USE_X11)
  if (!window || !iupfltkIsX11() || !window->shown() || !window->visible() || !fl_xid(window))
    return 0;
#ifdef IUPX11_USE_DLOPEN
  if (!iupX11Open() || !XGetWindowProperty || !XFree)
    return 0;
#endif

  Atom extents = XInternAtom(fl_display, "_NET_FRAME_EXTENTS", 1);
  Atom type;
  int format, found = 0;
  unsigned long count, after;
  unsigned char* data = nullptr;

  if (extents && XGetWindowProperty(fl_display, fl_xid(window), extents, 0, 4, 0, AnyPropertyType,
                                    &type, &format, &count, &after, &data) == Success && data)
  {
    if (format == 32 && count == 4)
    {
      long* value = reinterpret_cast<long*>(data);
      float scale = Fl::screen_scale(window->screen_num());
      *left = static_cast<int>(value[0] / scale);
      *top = static_cast<int>(value[2] / scale);
      found = 1;
    }
    XFree(data);
  }
  return found;
#else
  (void)window;
  (void)left;
  (void)top;
  return 0;
#endif
}

/* FLTK windows use StaticGravity, their position is the client area, IUP positions the frame */
static void fltkDialogGetFrameOffset(Ihandle* ih, Fl_Window* window, int* dx, int* dy)
{
  int border, caption, menu;

  if (fltkDialogReadFrameExtents(window, dx, dy))
  {
    if (ih)
    {
      iupAttribSetInt(ih, "_IUPFLTK_FRAME_LEFT", *dx);
      iupAttribSetInt(ih, "_IUPFLTK_FRAME_TOP", *dy);
    }
    fltk_frame_left = *dx;
    fltk_frame_top = *dy;
    return;
  }

  if (!ih)
  {
    *dx = fltk_frame_left >= 0 ? fltk_frame_left : 0;
    *dy = fltk_frame_left >= 0 ? fltk_frame_top : 0;
    return;
  }

  if (iupAttribGet(ih, "_IUPFLTK_FRAME_LEFT"))
  {
    *dx = iupAttribGetInt(ih, "_IUPFLTK_FRAME_LEFT");
    *dy = iupAttribGetInt(ih, "_IUPFLTK_FRAME_TOP");
    return;
  }

  iupdrvDialogGetDecoration(ih, &border, &caption, &menu);
  if (fltk_frame_left >= 0 && caption)
  {
    *dx = fltk_frame_left;
    *dy = fltk_frame_top;
    return;
  }

  *dx = border;
  *dy = border + caption;
}

class IupFltkDialog : public Fl_Double_Window
{
public:
  Ihandle* iup_handle;
  IupFltkDialogInner* inner_group;

  IupFltkDialog(int w, int h, Ihandle* ih)
    : Fl_Double_Window(w, h), iup_handle(ih), inner_group(nullptr)
  {
  }

  IupFltkDialog(int x, int y, int w, int h, Ihandle* ih)
    : Fl_Double_Window(x, y, w, h), iup_handle(ih), inner_group(nullptr)
  {
  }

  /* position() sets FORCE_POSITION only when the position changes, so a window already at x,y is placed by the WM */
  void placeAt(int x, int y)
  {
    position(x, y);
    force_position(1);
  }

  int handle(int event) override
  {
    switch (event)
    {
      case FL_FOCUS:
        iupCallGetFocusCb(iup_handle);
        break;

      case FL_UNFOCUS:
        iupCallKillFocusCb(iup_handle);
        break;

      case FL_ENTER:
      case FL_LEAVE:
        iupfltkEnterLeaveEvent(this, iup_handle, event);
        break;

      case FL_SHORTCUT:
      case FL_KEYBOARD:
      {
        if (iupfltkKeyPressEvent(this, iup_handle))
          return 1;

        if (Fl::event_key() == FL_Escape)
          return 1;

        break;
      }

      case FL_DND_ENTER:
      case FL_DND_DRAG:
      case FL_DND_LEAVE:
      case FL_DND_RELEASE:
      case FL_PASTE:
        if (iupfltkDragDropHandleEvent(this, iup_handle, event))
          return 1;
        break;
    }

    return Fl_Double_Window::handle(event);
  }

  void resize(int x, int y, int w, int h) override
  {
    int old_x = x_root();
    int old_y = y_root();
    int old_w = this->w();
    int old_h = this->h();

    Fl_Double_Window::resize(x, y, w, h);

    if (!iup_handle)
      return;

    int menu_h = 0;
    if (iup_handle->data->menu && iup_handle->data->menu->handle)
    {
      menu_h = iupdrvMenuGetMenuBarSize(iup_handle->data->menu);
      auto* menubar = reinterpret_cast<Fl_Menu_Bar*>(iup_handle->data->menu->handle);
      menubar->resize(0, 0, w, menu_h);
    }
    if (inner_group)
      inner_group->resize(0, 0, w, h);

    if (iup_handle->data->ignore_resize)
      return;

    if (!visible())
      return;

    int left, top;
    if (iupAttribGet(iup_handle, "_IUPFLTK_PLACEX") && !maximize_active() && fltkDialogReadFrameExtents(this, &left, &top))
    {
      int dx, dy;
      int place_x = iupAttribGetInt(iup_handle, "_IUPFLTK_PLACEX");
      int place_y = iupAttribGetInt(iup_handle, "_IUPFLTK_PLACEY");
      fltkDialogGetFrameOffset(iup_handle, this, &dx, &dy);
      iupAttribSet(iup_handle, "_IUPFLTK_PLACEX", nullptr);
      if (dx != iupAttribGetInt(iup_handle, "_IUPFLTK_PLACEDX") || dy != iupAttribGetInt(iup_handle, "_IUPFLTK_PLACEDY"))
      {
        int laid_out = iupAttribGet(iup_handle, "_IUPFLTK_FIRSTLAYOUT") != nullptr;
        placeAt(place_x + dx, place_y + dy);
        if (laid_out && (w != old_w || h != old_h))
          relayout(w, h);
        return;
      }
    }

    if ((x_root() != old_x || y_root() != old_y) && iupAttribGet(iup_handle, "_IUPFLTK_FIRSTLAYOUT"))
    {
      auto move_cb = reinterpret_cast<IFnii>(IupGetCallback(iup_handle, "MOVE_CB"));
      if (move_cb)
      {
        int dx, dy;
        int cb_x, cb_y;
        fltkDialogGetFrameOffset(iup_handle, this, &dx, &dy);
        cb_x = x_root() - dx;
        cb_y = y_root() - dy;
        iupdrvAddScreenOffset(&cb_x, &cb_y, -1);
        move_cb(iup_handle, cb_x, cb_y);
      }
    }

    /* the first post-show relayout must run even if the size is unchanged; some layouts settle only on a second pass */
    if (iupAttribGet(iup_handle, "_IUPFLTK_FIRSTLAYOUT"))
    {
      if (w == old_w && h == old_h)
        return;
    }
    else
      iupAttribSet(iup_handle, "_IUPFLTK_FIRSTLAYOUT", "1");

    relayout(w, h);
  }

  void relayout(int w, int h)
  {
    int border = 0, caption = 0, menu = 0;
    iupdrvDialogGetDecoration(iup_handle, &border, &caption, &menu);

    int new_width = w + 2 * border;
    int new_height = h + 2 * border + caption;

    iup_handle->currentwidth = new_width;
    iup_handle->currentheight = new_height;

    int client_w = w;
    int client_h = h - menu;

    auto cb = reinterpret_cast<IFnii>(IupGetCallback(iup_handle, "RESIZE_CB"));
    if (!cb || cb(iup_handle, client_w, client_h) != IUP_IGNORE)
    {
      iup_handle->data->ignore_resize = 1;
      IupRefresh(iup_handle);
      iup_handle->data->ignore_resize = 0;
    }

    iupDialogUpdateClientSize(iup_handle);
  }
};

IUP_DRV_API void iupfltkX11SetSkipTaskbar(Fl_Window* window, int skip)
{
#if defined(FLTK_USE_X11)
  if (!window || !iupfltkIsX11() || !fl_xid(window))
    return;
#ifdef IUPX11_USE_DLOPEN
  if (!iupX11Open())
    return;
#endif

  Atom net_wm_state = XInternAtom(fl_display, "_NET_WM_STATE", 0);
  Atom skip_taskbar = XInternAtom(fl_display, "_NET_WM_STATE_SKIP_TASKBAR", 0);
  Window root = XRootWindow(fl_display, fl_screen);

  XEvent xev;
  memset(&xev, 0, sizeof(xev));
  xev.xclient.type = ClientMessage;
  xev.xclient.window = fl_xid(window);
  xev.xclient.message_type = net_wm_state;
  xev.xclient.format = 32;
  xev.xclient.data.l[0] = skip? 1: 0;
  xev.xclient.data.l[1] = static_cast<long>(skip_taskbar);

  XSendEvent(fl_display, root, 0, SubstructureNotifyMask | SubstructureRedirectMask, &xev);
#else
  (void)window;
  (void)skip;
#endif
}

static void fltkDialogActivateX11(Fl_Window* window)
{
#if defined(FLTK_USE_X11)
  if (!window || !iupfltkIsX11() || !fl_xid(window))
    return;
#ifdef IUPX11_USE_DLOPEN
  if (!iupX11Open())
    return;
#endif

  Atom net_active = XInternAtom(fl_display, "_NET_ACTIVE_WINDOW", 0);
  Window root = XRootWindow(fl_display, fl_screen);

  XEvent xev;
  memset(&xev, 0, sizeof(xev));
  xev.xclient.type = ClientMessage;
  xev.xclient.window = fl_xid(window);
  xev.xclient.message_type = net_active;
  xev.xclient.format = 32;
  xev.xclient.data.l[0] = 1;

  XSendEvent(fl_display, root, 0, SubstructureNotifyMask | SubstructureRedirectMask, &xev);
#else
  (void)window;
#endif
}

static int fltkDialogGetMenuSize(Ihandle* ih)
{
  if (ih->data->menu)
    return iupdrvMenuGetMenuBarSize(ih->data->menu);
  return 0;
}

static int fltk_last_border = -1, fltk_last_caption = -1;

extern "C" IUP_SDK_API void iupdrvDialogGetDecoration(Ihandle* ih, int* border, int* caption, int* menu)
{
  /* Estimate used until the native window frame can be measured. */
  const int est_border = fltk_last_border >= 0 ? fltk_last_border : 1;
  const int est_caption = fltk_last_caption >= 0 ? fltk_last_caption : 25;

  *menu = fltkDialogGetMenuSize(ih);

  if (iupAttribGetBoolean(ih, "CUSTOMFRAME") || iupAttribGetBoolean(ih, "HIDETITLEBAR") ||
      (ih->handle && (reinterpret_cast<IupFltkDialog*>(ih->handle))->fullscreen_active()))
  {
    *border = 0;
    *caption = 0;
    return;
  }

  int has_titlebar = iupAttribGetBoolean(ih, "RESIZE") ||
                     iupAttribGetBoolean(ih, "MAXBOX") ||
                     iupAttribGetBoolean(ih, "MINBOX") ||
                     iupAttribGetBoolean(ih, "MENUBOX") ||
                     iupAttribGet(ih, "TITLE");

  int has_border = has_titlebar ||
                   iupAttribGetBoolean(ih, "RESIZE") ||
                   iupAttribGetBoolean(ih, "BORDER");

  if (ih->handle)
  {
    auto* dialog = reinterpret_cast<IupFltkDialog*>(ih->handle);
    int dw = dialog->decorated_w() - dialog->w();
    int dh = dialog->decorated_h() - dialog->h();

    if (dw > 0 || dh > 0)
    {
      int new_border = dw / 2;
      int new_caption = dh - dw > 0 ? dh - dw : 0;
      int old_border = iupAttribGet(ih, "_IUPFLTK_DECOR_BORDER") ? iupAttribGetInt(ih, "_IUPFLTK_DECOR_BORDER") : est_border;
      int old_caption = iupAttribGet(ih, "_IUPFLTK_DECOR_CAPTION") ? iupAttribGetInt(ih, "_IUPFLTK_DECOR_CAPTION") : est_caption;

      /* keep the client size when the measured frame replaces the one the current size was computed with */
      if (ih->currentwidth > 0 && ih->currentheight > 0)
      {
        int border_delta = has_border ? new_border - old_border : 0;
        int caption_delta = has_titlebar ? new_caption - old_caption : 0;
        ih->currentwidth += 2 * border_delta;
        ih->currentheight += 2 * border_delta + caption_delta;
      }

      iupAttribSetInt(ih, "_IUPFLTK_DECOR_BORDER", new_border);
      iupAttribSetInt(ih, "_IUPFLTK_DECOR_CAPTION", new_caption);
      if (has_border && has_titlebar && !dialog->maximize_active())
      {
        fltk_last_border = new_border;
        fltk_last_caption = new_caption;
      }
    }
  }

  if (iupAttribGet(ih, "_IUPFLTK_DECOR_BORDER"))
  {
    *border = has_border ? iupAttribGetInt(ih, "_IUPFLTK_DECOR_BORDER") : 0;
    *caption = has_titlebar ? iupAttribGetInt(ih, "_IUPFLTK_DECOR_CAPTION") : 0;
    return;
  }

  *border = has_border ? est_border : 0;
  *caption = has_titlebar ? est_caption : 0;
}

extern "C" IUP_SDK_API void iupdrvDialogGetPosition(Ihandle* ih, InativeHandle* handle, int* x, int* y)
{
  IupFltkDialog* dialog;

  if (!handle)
    handle = ih->handle;

  dialog = reinterpret_cast<IupFltkDialog*>(handle);

  if (dialog && iupfltkIsWayland())
  {
    if (x) *x = 0;
    if (y) *y = 0;
  }
  else if (dialog)
  {
    int dx, dy;
    fltkDialogGetFrameOffset(ih, dialog, &dx, &dy);
    if (x) *x = dialog->x_root() - dx;
    if (y) *y = dialog->y_root() - dy;
    iupdrvAddScreenOffset(x, y, -1);
  }
}

extern "C" IUP_SDK_API void iupdrvDialogSetPosition(Ihandle* ih, int x, int y)
{
  auto* dialog = reinterpret_cast<IupFltkDialog*>(ih->handle);
  if (dialog)
  {
    int dx, dy;
    fltkDialogGetFrameOffset(ih, dialog, &dx, &dy);
    dialog->placeAt(x + dx, y + dy);

    if (!dialog->visible())
    {
      /* the frame is known only once the WM manages the window, the first resize that reads it corrects the estimate */
      iupAttribSetInt(ih, "_IUPFLTK_PLACEX", x);
      iupAttribSetInt(ih, "_IUPFLTK_PLACEY", y);
      iupAttribSetInt(ih, "_IUPFLTK_PLACEDX", dx);
      iupAttribSetInt(ih, "_IUPFLTK_PLACEDY", dy);
    }
  }
}

extern "C" IUP_SDK_API void iupdrvDialogGetSize(Ihandle* ih, InativeHandle* handle, int* w, int* h)
{
  int border = 0, caption = 0, menu = 0;

  if (!handle)
    handle = ih->handle;

  auto* dialog = reinterpret_cast<IupFltkDialog*>(handle);

  if (dialog)
  {
    if (ih)
      iupdrvDialogGetDecoration(ih, &border, &caption, &menu);

    if (w) *w = dialog->w() + 2 * border;
    if (h) *h = dialog->h() + 2 * border + caption;
  }
}

static void fltkDialogSetTransient(Fl_Window* dialog, Fl_Window* parent)
{
#if defined(FLTK_USE_X11)
  if (iupfltkIsX11() && fl_xid(dialog) && fl_xid(parent)
#ifdef IUPX11_USE_DLOPEN
      && iupX11Open()
#endif
      )
    XSetTransientForHint(fl_display, fl_xid(dialog), fl_xid(parent));
#else
  (void)dialog;
  (void)parent;
#endif
}

static void fltkDialogSetTaskBarButton(Ihandle* ih, const char* value)
{
  auto* dialog = reinterpret_cast<IupFltkDialog*>(ih->handle);

  if (value && dialog)
    iupfltkX11SetSkipTaskbar(dialog, iupStrEqualNoCase(value, "HIDE"));
}

static int fltkDialogSetTaskBarButtonAttrib(Ihandle* ih, const char* value)
{
  auto* dialog = reinterpret_cast<IupFltkDialog*>(ih->handle);

  if (dialog && dialog->visible())
    fltkDialogSetTaskBarButton(ih, value);
  return 1;
}

extern "C" IUP_SDK_API void iupdrvDialogSetVisible(Ihandle* ih, int visible)
{
  auto* dialog = reinterpret_cast<IupFltkDialog*>(ih->handle);
  if (!dialog)
    return;

  if (visible)
  {
    /* show() would bring a minimized window back */
    if (!(ih->data->show_state == IUP_MINIMIZE && dialog->shown()))
      dialog->show();

#ifdef __APPLE__
    if (dialog->visible() && !iupAttribGet(ih, "_IUPFLTK_FIRSTLAYOUT"))
    {
      iupAttribSet(ih, "_IUPFLTK_FIRSTLAYOUT", "1");
      dialog->relayout(dialog->w(), dialog->h());
    }
#endif

    if (ih->data->show_state == IUP_MAXIMIZE && !dialog->maximize_active())
      dialog->maximize();

#if defined(FLTK_USE_X11)
    if (iupfltkIsX11() && fl_xid(dialog)
#ifdef IUPX11_USE_DLOPEN
        && iupX11Open()
#endif
        )
    {
      if (iupAttribGetBoolean(ih, "CUSTOMFRAME") && !iupAttribGet(ih, "_IUPFLTK_CUSTOMFRAME_FIXED"))
      {
        Atom net_wm_state = XInternAtom(fl_display, "_NET_WM_STATE", 0);
        XDeleteProperty(fl_display, fl_xid(dialog), net_wm_state);
        iupAttribSet(ih, "_IUPFLTK_CUSTOMFRAME_FIXED", "1");
      }
    }
#endif

    if (iupDialogGetNativeParent(ih))
    {
      iupfltkX11SetSkipTaskbar(dialog, 1);
      fltkDialogSetTransient(dialog, reinterpret_cast<Fl_Window*>(iupDialogGetNativeParent(ih)));
    }

    fltkDialogSetTaskBarButton(ih, iupAttribGet(ih, "TASKBARBUTTON"));

    const char* cursor = iupAttribGetStr(ih, "CURSOR");
    if (cursor)
      iupdrvBaseSetCursorAttrib(ih, cursor);
  }
  else
    dialog->hide();
}

extern "C" IUP_SDK_API int iupdrvDialogIsVisible(Ihandle* ih)
{
  auto* dialog = reinterpret_cast<IupFltkDialog*>(ih->handle);
  if (!dialog)
    return 0;
  return dialog->visible();
}

static void fltkDialogSaveNormalRect(Ihandle* ih, IupFltkDialog* dialog)
{
  if (dialog->fullscreen_active() || iupAttribGet(ih, "_IUPFLTK_FS_W"))
    return;

  iupAttribSetInt(ih, "_IUPFLTK_FS_X", dialog->x());
  iupAttribSetInt(ih, "_IUPFLTK_FS_Y", dialog->y());
  iupAttribSetInt(ih, "_IUPFLTK_FS_W", dialog->w());
  iupAttribSetInt(ih, "_IUPFLTK_FS_H", dialog->h());
  iupAttribSetInt(ih, "_IUPFLTK_FS_WIDTH", ih->currentwidth);
  iupAttribSetInt(ih, "_IUPFLTK_FS_HEIGHT", ih->currentheight);
}

extern "C" IUP_SDK_API int iupdrvDialogSetPlacement(Ihandle* ih)
{
  auto* dialog = reinterpret_cast<IupFltkDialog*>(ih->handle);
  if (!dialog)
    return 0;

  char* placement;
  int old_state = ih->data->show_state;

  int was_minimized = iupAttribGetBoolean(ih, "MINIMIZED");

  ih->data->show_state = IUP_SHOW;
  iupAttribSet(ih, "MAXIMIZED", nullptr);
  iupAttribSet(ih, "MINIMIZED", nullptr);

  if (iupAttribGetBoolean(ih, "FULLSCREEN"))
  {
    fltkDialogSaveNormalRect(ih, dialog);
    dialog->fullscreen();
    return 1;
  }

  placement = iupAttribGet(ih, "PLACEMENT");
  if (!placement)
  {
    int restore = 0;

    if (dialog->maximize_active())
    {
      dialog->un_maximize();
      restore = 1;
    }
    if (was_minimized)
    {
      dialog->show();
      restore = 1;
    }

    if (old_state == IUP_MAXIMIZE || old_state == IUP_MINIMIZE)
      ih->data->show_state = IUP_RESTORE;
    return restore;
  }

  if (iupStrEqualNoCase(placement, "MINIMIZED"))
  {
    ih->data->show_state = IUP_MINIMIZE;
    iupAttribSet(ih, "MINIMIZED", "Yes");
    dialog->iconize();
  }
  else if (iupStrEqualNoCase(placement, "MAXIMIZED"))
  {
    ih->data->show_state = IUP_MAXIMIZE;
    iupAttribSet(ih, "MAXIMIZED", "Yes");
    dialog->maximize();
  }
  else if (iupStrEqualNoCase(placement, "NORMAL") || placement[0] == 0)
  {
    if (dialog->maximize_active())
      dialog->un_maximize();
    else
      dialog->show();
    ih->data->show_state = IUP_RESTORE;
  }
  else if (iupStrEqualNoCase(placement, "FULL"))
  {
    int width, height;
    int border, caption, menu, dx, dy;
    iupdrvDialogGetDecoration(ih, &border, &caption, &menu);
    fltkDialogGetFrameOffset(ih, dialog, &dx, &dy);

#ifdef __APPLE__
    /* macOS keeps windows below the menu bar, FULL fills the visible area */
    int fx = 0, fy = 0;
    iupdrvGetScreenSize(&width, &height);
    width -= 2 * border;
    height -= 2 * border + caption;
    iupdrvAddScreenOffset(&fx, &fy, 1);
    (void)dx;
    (void)dy;
#else
    int fx = -dx;
    int fy = -(dy + menu);

    iupdrvGetFullSize(&width, &height);
    height += menu;
#endif

    dialog->size(width, height);
    iupdrvDialogSetPosition(ih, fx, fy);

    if (old_state == IUP_MAXIMIZE || old_state == IUP_MINIMIZE)
      ih->data->show_state = IUP_RESTORE;
  }

  iupAttribSet(ih, "PLACEMENT", nullptr);
  return 1;
}

extern "C" IUP_SDK_API void iupdrvDialogSetParent(Ihandle* ih, InativeHandle* parent)
{
  auto* dialog = reinterpret_cast<IupFltkDialog*>(ih->handle);
  if (!dialog)
    return;

  if (parent)
  {
    dialog->set_non_modal();
    fltkDialogSetTransient(dialog, reinterpret_cast<Fl_Window*>(parent));
  }
  else
    dialog->clear_modal_states();
}

static int fltkDialogSetTitleAttrib(Ihandle* ih, const char* value)
{
  auto* dialog = reinterpret_cast<IupFltkDialog*>(ih->handle);
  if (dialog)
    dialog->copy_label(value ? value : "");
  return 1;
}

static int fltkDialogSetResizeAttrib(Ihandle* ih, const char* value)
{
  auto* dialog = reinterpret_cast<IupFltkDialog*>(ih->handle);
  if (dialog)
  {
    if (iupStrBoolean(value))
    {
      dialog->resizable(dialog->inner_group);
      dialog->size_range(1, 1);
    }
    else
    {
      dialog->resizable(nullptr);
      dialog->size_range(dialog->w(), dialog->h(), dialog->w(), dialog->h());
    }
  }
  return 1;
}

static void fltkDialogSetMinMax(Ihandle* ih, int min_w, int min_h, int max_w, int max_h, const char* resize_inc)
{
  auto* dialog = reinterpret_cast<IupFltkDialog*>(ih->handle);
  int inc_w = 0, inc_h = 0;

  int border = 0, caption = 0, menu = 0;
  iupdrvDialogGetDecoration(ih, &border, &caption, &menu);

  int cw = min_w - 2 * border;
  int ch = min_h - 2 * border - caption;
  if (cw < 1) cw = 1;
  if (ch < 1) ch = 1;

  int mw = max_w > 0 ? max_w - 2 * border : 0;
  int mh = max_h > 0 ? max_h - 2 * border - caption : 0;

  /* FLTK sets the hint only when both increments are given */
  if (iupStrToIntInt(resize_inc, &inc_w, &inc_h, 'x') && (inc_w > 1 || inc_h > 1))
  {
    if (inc_w < 1) inc_w = 1;
    if (inc_h < 1) inc_h = 1;
  }
  else
  {
    inc_w = 0;
    inc_h = 0;
  }

  dialog->size_range(cw, ch, mw, mh, inc_w, inc_h);
}

static int fltkDialogSetMinSizeAttrib(Ihandle* ih, const char* value)
{
  if (!ih->handle)
    return iupBaseSetMinSizeAttrib(ih, value);

  int min_w = 1, min_h = 1;
  int max_w = 0, max_h = 0;
  iupStrToIntInt(value, &min_w, &min_h, 'x');
  iupStrToIntInt(iupAttribGet(ih, "MAXSIZE"), &max_w, &max_h, 'x');

  fltkDialogSetMinMax(ih, min_w, min_h, max_w, max_h, iupAttribGet(ih, "RESIZEINC"));

  return iupBaseSetMinSizeAttrib(ih, value);
}

static int fltkDialogSetMaxSizeAttrib(Ihandle* ih, const char* value)
{
  if (!ih->handle)
    return iupBaseSetMaxSizeAttrib(ih, value);

  int min_w = 1, min_h = 1;
  int max_w = 0, max_h = 0;
  iupStrToIntInt(value, &max_w, &max_h, 'x');
  iupStrToIntInt(iupAttribGet(ih, "MINSIZE"), &min_w, &min_h, 'x');

  fltkDialogSetMinMax(ih, min_w, min_h, max_w, max_h, iupAttribGet(ih, "RESIZEINC"));

  return iupBaseSetMaxSizeAttrib(ih, value);
}

static int fltkDialogSetResizeIncAttrib(Ihandle* ih, const char* value)
{
  if (!ih->handle)
    return 1;

  int min_w = 1, min_h = 1;
  int max_w = 0, max_h = 0;
  iupStrToIntInt(iupAttribGet(ih, "MINSIZE"), &min_w, &min_h, 'x');
  iupStrToIntInt(iupAttribGet(ih, "MAXSIZE"), &max_w, &max_h, 'x');

  fltkDialogSetMinMax(ih, min_w, min_h, max_w, max_h, value);

  return 1;
}

static int fltkDialogSetHideTitleBarAttrib(Ihandle* ih, const char* value)
{
  auto* dialog = reinterpret_cast<IupFltkDialog*>(ih->handle);
  if (!dialog)
    return 1;
  int visible = dialog->visible();
  dialog->border(iupStrBoolean(value) ? 0 : 1);
  if (visible)
  {
    dialog->hide();
    dialog->show();
  }
  return 1;
}

static char* fltkDialogGetActiveWindowAttrib(Ihandle* ih)
{
  auto* dialog = reinterpret_cast<IupFltkDialog*>(ih->handle);
  if (!dialog || !dialog->shown())
    return iupStrReturnBoolean(0);

#if defined(FLTK_USE_X11)
  if (iupfltkIsX11() && fl_xid(dialog)
#ifdef IUPX11_USE_DLOPEN
      && iupX11Open()
#endif
      )
  {
    Atom net_active = XInternAtom(fl_display, "_NET_ACTIVE_WINDOW", 1);
    Atom type;
    int format, active = 0;
    unsigned long count, after;
    unsigned char* data = nullptr;

    if (net_active && XGetWindowProperty(fl_display, XRootWindow(fl_display, fl_screen), net_active, 0, 1, 0, AnyPropertyType,
                                         &type, &format, &count, &after, &data) == Success && data)
    {
      if (format == 32 && count == 1)
        active = (*reinterpret_cast<Window*>(data) == fl_xid(dialog));
      XFree(data);
      return iupStrReturnBoolean(active);
    }
  }
#endif

  Fl_Widget* focus = Fl::focus();
  return iupStrReturnBoolean(focus && (focus == dialog || focus->top_window() == dialog));
}

static int fltkDialogSetBringFrontAttrib(Ihandle* ih, const char* value)
{
  if (iupStrBoolean(value))
  {
    auto* dialog = reinterpret_cast<IupFltkDialog*>(ih->handle);
    if (dialog)
    {
      dialog->show();
      fltkDialogActivateX11(dialog);
    }
  }
  return 0;
}


static int fltkDialogSetIconAttrib(Ihandle* ih, const char* value)
{
  auto* dialog = reinterpret_cast<IupFltkDialog*>(ih->handle);
  if (!dialog)
    return 1;

  if (!value)
  {
    dialog->icon(static_cast<const Fl_RGB_Image*>(nullptr));
    return 1;
  }

  auto* icon = static_cast<Fl_RGB_Image*>(iupImageGetIcon(value));
  if (icon)
    dialog->icon(icon);

  return 1;
}

static int fltkDialogSetBgColorAttrib(Ihandle* ih, const char* value)
{
  unsigned char r, g, b;
  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;

  auto* dialog = reinterpret_cast<IupFltkDialog*>(ih->handle);
  if (dialog)
  {
    Fl_Color c = fl_rgb_color(r, g, b);
    dialog->color(c);
    if (dialog->inner_group)
      dialog->inner_group->color(c);
    dialog->redraw();
  }

  return 1;
}

static int fltkDialogSetBackgroundAttrib(Ihandle* ih, const char* value)
{
  unsigned char r, g, b;
  auto* dialog = reinterpret_cast<IupFltkDialog*>(ih->handle);
  if (!dialog)
    return 0;

  if (iupStrToRGB(value, &r, &g, &b))
  {
    Fl_Color c = fl_rgb_color(r, g, b);
    dialog->color(c);
    if (dialog->inner_group)
    {
      dialog->inner_group->color(c);
      dialog->inner_group->bg_image = nullptr;
    }
    dialog->redraw();
    return 1;
  }
  else
  {
    auto* image = static_cast<Fl_Image*>(iupImageGetImage(value, ih, 0, nullptr));
    if (image)
    {
      if (dialog->inner_group)
        dialog->inner_group->bg_image = image;
      dialog->redraw();
      return 1;
    }
  }

  return 0;
}

static int fltkDialogSetShapeImageAttrib(Ihandle* ih, const char* value)
{
  auto* dialog = reinterpret_cast<IupFltkDialog*>(ih->handle);
  if (!dialog) return 0;
  if (!value)
  {
    dialog->shape(nullptr);
    dialog->redraw();
    return 1;
  }
  auto* image = static_cast<Fl_Image*>(iupImageGetImage(value, ih, 0, nullptr));
  if (!image) return 0;
  dialog->shape(image);
  dialog->redraw();
  return 1;
}

static int fltkDialogSetFullScreenAttrib(Ihandle* ih, const char* value)
{
  auto* dialog = reinterpret_cast<IupFltkDialog*>(ih->handle);
  if (!dialog)
    return 0;

  if (iupStrBoolean(value))
  {
    fltkDialogSaveNormalRect(ih, dialog);
    dialog->fullscreen();
  }
  else
  {
    if (iupAttribGet(ih, "_IUPFLTK_FS_W"))
    {
      int fs_x = iupAttribGetInt(ih, "_IUPFLTK_FS_X"), fs_y = iupAttribGetInt(ih, "_IUPFLTK_FS_Y");
      int fs_w = iupAttribGetInt(ih, "_IUPFLTK_FS_W"), fs_h = iupAttribGetInt(ih, "_IUPFLTK_FS_H");

      dialog->fullscreen_off(fs_x, fs_y, fs_w, fs_h);
      dialog->resize(fs_x, fs_y, fs_w, fs_h);
      ih->currentwidth = iupAttribGetInt(ih, "_IUPFLTK_FS_WIDTH");
      ih->currentheight = iupAttribGetInt(ih, "_IUPFLTK_FS_HEIGHT");
      iupAttribSet(ih, "_IUPFLTK_FS_X", nullptr);
      iupAttribSet(ih, "_IUPFLTK_FS_Y", nullptr);
      iupAttribSet(ih, "_IUPFLTK_FS_W", nullptr);
      iupAttribSet(ih, "_IUPFLTK_FS_H", nullptr);
      iupAttribSet(ih, "_IUPFLTK_FS_WIDTH", nullptr);
      iupAttribSet(ih, "_IUPFLTK_FS_HEIGHT", nullptr);
    }
    else
      dialog->fullscreen_off();
  }

  return 1;
}

static char* fltkDialogGetClientSizeAttrib(Ihandle* ih)
{
  if (ih->handle)
  {
    auto* dialog = reinterpret_cast<IupFltkDialog*>(ih->handle);
    int menu = fltkDialogGetMenuSize(ih);
    return iupStrReturnIntInt(dialog->w(), dialog->h() - menu, 'x');
  }
  return iupDialogGetClientSizeAttrib(ih);
}

static char* fltkDialogGetClientOffsetAttrib(Ihandle* ih)
{
  (void)ih;
  return const_cast<char*>("0x0");
}

static void fltkDialogSetChildrenPositionMethod(Ihandle* ih, int x, int y)
{
  if (ih->firstchild)
  {
    char* offset = iupAttribGet(ih, "CHILDOFFSET");
    x = 0;
    y = 0;
    if (offset) iupStrToIntInt(offset, &x, &y, 'x');

    y += fltkDialogGetMenuSize(ih);

    iupBaseSetPosition(ih->firstchild, x, y);
  }
}

static void* fltkDialogGetInnerNativeContainerHandleMethod(Ihandle* ih, Ihandle* child)
{
  (void)child;
  auto* dialog = reinterpret_cast<IupFltkDialog*>(ih->handle);
  if (dialog)
    return reinterpret_cast<void*>(dialog->inner_group);
  return nullptr;
}

static void fltkDialogCloseCallback(Fl_Widget* w, void* data)
{
  auto* ih = static_cast<Ihandle*>(data);

  if (!iupdrvIsActive(ih))
    return;

  Icallback cb = IupGetCallback(ih, "CLOSE_CB");
  if (cb)
  {
    int ret = cb(ih);
    if (ret == IUP_IGNORE)
      return;
    if (ret == IUP_CLOSE)
      IupExitLoop();
  }

  IupHide(ih);
}

static void fltkDialogDefaultXClass()
{
  static int done = 0;
  if (done)
    return;
  done = 1;

  if (IupGetGlobal("_IUP_APPID_INTERNAL"))
    return;

  const char* exe = iupdrvExeFileName();
  if (!exe)
    return;

  const char* base = strrchr(exe, '/');
#if defined(_WIN32)
  const char* back = strrchr(exe, '\\');
  if (back && (!base || back > base))
    base = back;
#endif
  Fl_Window::default_xclass(base ? base + 1 : exe);
}

static int fltkDialogMapMethod(Ihandle* ih)
{
  fltkDialogDefaultXClass();

  auto* dialog = new IupFltkDialog(100, 100, ih);
  dialog->end();

  ih->handle = reinterpret_cast<InativeHandle*>(dialog);

  dialog->begin();
  auto* inner = new IupFltkDialogInner(0, 0, 100, 100, ih);
  inner->end();
  inner->box(FL_FLAT_BOX);
  inner->resizable(nullptr);
  dialog->end();
  dialog->inner_group = inner;

  if (iupAttribGetBoolean(ih, "RESIZE"))
  {
    dialog->resizable(inner);
    dialog->size_range(1, 1);
  }
  else
    dialog->resizable(nullptr);

  const char* title = iupAttribGetStr(ih, "TITLE");
  if (title)
    dialog->copy_label(title);

  if (iupAttribGetBoolean(ih, "CUSTOMFRAME") || iupAttribGetBoolean(ih, "HIDETITLEBAR"))
  {
    dialog->border(0);
  }
  else
  {
    int has_border = iupAttribGetBoolean(ih, "BORDER") ||
                     iupAttribGetBoolean(ih, "RESIZE") ||
                     iupAttribGet(ih, "TITLE");
    if (!has_border)
      dialog->border(0);
  }

  if (iupDialogGetNativeParent(ih))
    dialog->set_non_modal();

  if (ih->data->menu && !ih->data->menu->handle)
  {
    ih->data->menu->parent = ih;
    IupMap(ih->data->menu);
  }

  dialog->callback(fltkDialogCloseCallback, reinterpret_cast<void*>(ih));

  if (iupAttribGetBoolean(ih, "CUSTOMFRAME"))
    iupDialogCustomFrameSimulateCheckCallbacks(ih);

  iupAttribSet(ih, "VISIBLE", nullptr);

  return IUP_NOERROR;
}

static void fltkDialogDestroyChildDialogs(Ihandle* ih)
{
  Ihandle* dlg = iupDlgListFirst();
  while (dlg)
  {
    if (dlg != ih && dlg->handle && iupDialogGetNativeParent(dlg) == ih->handle)
    {
      IupDestroy(dlg);
      dlg = iupDlgListFirst();
    }
    else
      dlg = iupDlgListNext();
  }
}

static void fltkDialogUnMapMethod(Ihandle* ih)
{
  auto* dialog = reinterpret_cast<IupFltkDialog*>(ih->handle);
  if (dialog)
  {
    fltkDialogDestroyChildDialogs(ih);

    if (ih->data->menu)
    {
      ih->data->menu->handle = nullptr;
      IupDestroy(ih->data->menu);
      ih->data->menu = nullptr;
    }

    delete dialog;
    ih->handle = nullptr;
  }
}

static void fltkDialogLayoutUpdateMethod(Ihandle* ih)
{
  int border, caption, menu;
  int width, height;

  auto* dialog = reinterpret_cast<IupFltkDialog*>(ih->handle);

  if (ih->data->ignore_resize || (dialog && dialog->fullscreen_active()))
    return;

  ih->data->ignore_resize = 1;

  iupdrvDialogGetDecoration(ih, &border, &caption, &menu);

  width = ih->currentwidth - 2 * border;
  height = ih->currentheight - 2 * border - caption;

  if (width <= 0) width = 1;
  if (height <= 0) height = 1;

  if (dialog)
  {
    dialog->size(width, height);

    if (ih->data->menu && ih->data->menu->handle)
    {
      auto* menubar = reinterpret_cast<Fl_Menu_Bar*>(ih->data->menu->handle);
      menubar->resize(0, 0, width, menu);
    }

    if (dialog->inner_group)
    {
      dialog->inner_group->resize(0, 0, width, height);
    }
  }

  if (!iupAttribGetBoolean(ih, "RESIZE"))
  {
    dialog->resizable(nullptr);
    dialog->size_range(width, height, width, height);
  }
  else
  {
    if (!dialog->resizable())
      dialog->resizable(dialog->inner_group);
  }

  ih->data->ignore_resize = 0;
}

extern "C" IUP_SDK_API void iupdrvDialogInitClass(Iclass* ic)
{
  ic->Map = fltkDialogMapMethod;
  ic->UnMap = fltkDialogUnMapMethod;
  ic->LayoutUpdate = fltkDialogLayoutUpdateMethod;
  ic->GetInnerNativeContainerHandle = fltkDialogGetInnerNativeContainerHandleMethod;
  ic->SetChildrenPosition = fltkDialogSetChildrenPositionMethod;

  iupClassRegisterAttribute(ic, "CLIENTSIZE", fltkDialogGetClientSizeAttrib, iupDialogSetClientSizeAttrib, nullptr, nullptr, IUPAF_NOT_MAPPED | IUPAF_NO_SAVE | IUPAF_NO_DEFAULTVALUE | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CLIENTOFFSET", fltkDialogGetClientOffsetAttrib, nullptr, nullptr, nullptr, IUPAF_NOT_MAPPED | IUPAF_NO_DEFAULTVALUE | IUPAF_READONLY | IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "BGCOLOR", nullptr, fltkDialogSetBgColorAttrib, "DLGBGCOLOR", nullptr, IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "BACKGROUND", nullptr, fltkDialogSetBackgroundAttrib, IUPAF_SAMEASSYSTEM, "DLGBGCOLOR", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ICON", nullptr, fltkDialogSetIconAttrib, nullptr, nullptr, IUPAF_IHANDLENAME | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FULLSCREEN", nullptr, fltkDialogSetFullScreenAttrib, nullptr, nullptr, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "MINSIZE", nullptr, fltkDialogSetMinSizeAttrib, IUPAF_SAMEASSYSTEM, "1x1", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "MAXSIZE", nullptr, fltkDialogSetMaxSizeAttrib, IUPAF_SAMEASSYSTEM, "65535x65535", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "RESIZEINC", nullptr, fltkDialogSetResizeIncAttrib, nullptr, nullptr, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TITLE", nullptr, fltkDialogSetTitleAttrib, nullptr, nullptr, IUPAF_NO_DEFAULTVALUE | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "RESIZE", nullptr, fltkDialogSetResizeAttrib, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "BORDER", nullptr, nullptr, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "MINBOX", nullptr, nullptr, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "MAXBOX", nullptr, nullptr, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "MENUBOX", nullptr, nullptr, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, iupfltkGetNativeWindowHandleName(), iupfltkGetNativeWindowHandleAttrib, nullptr, nullptr, nullptr, IUPAF_NO_INHERIT | IUPAF_NO_STRING);

  iupClassRegisterAttribute(ic, "BRINGFRONT", nullptr, fltkDialogSetBringFrontAttrib, nullptr, nullptr, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ACTIVEWINDOW", fltkDialogGetActiveWindowAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TOPMOST", nullptr, nullptr, nullptr, nullptr, IUPAF_NOT_SUPPORTED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TASKBARBUTTON", nullptr, fltkDialogSetTaskBarButtonAttrib, IUPAF_SAMEASSYSTEM, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "OPACITY", nullptr, nullptr, nullptr, nullptr, IUPAF_NOT_SUPPORTED | IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "CUSTOMFRAME", nullptr, nullptr, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "HIDETITLEBAR", nullptr, fltkDialogSetHideTitleBarAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "SAVEUNDER", nullptr, nullptr, nullptr, nullptr, IUPAF_NOT_SUPPORTED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "COMPOSITED", nullptr, nullptr, nullptr, nullptr, IUPAF_NOT_SUPPORTED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CONTROL", nullptr, nullptr, nullptr, nullptr, IUPAF_NOT_SUPPORTED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SHAPEIMAGE", nullptr, fltkDialogSetShapeImageAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);
}
