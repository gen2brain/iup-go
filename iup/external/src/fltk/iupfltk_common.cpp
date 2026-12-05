/** \file
 * \brief FLTK Base Functions
 *
 * See Copyright Notice in "iup.h"
 */

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <chrono>

#include <FL/Fl.H>
#include <FL/platform.H>
#include <FL/filename.H>
#include <FL/Fl_Widget.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Window.H>
#include <FL/Fl_RGB_Image.H>
#include <FL/Fl_Menu_Bar.H>
#include <FL/fl_draw.H>
#include <FL/Enumerations.H>

extern "C" {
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
}

#include "iupfltk_drv.h"

#ifdef IUPX11_USE_DLOPEN
#include "iupunix_x11.h"
#endif

#ifdef _WIN32
#define iupStrtokR strtok_s
#else
#define iupStrtokR strtok_r
#endif


/****************************************************************************
 * Native Container (for absolute positioning)
 ****************************************************************************/

IUP_DRV_API Fl_Group* iupfltkNativeContainerNew()
{
  auto* group = new Fl_Group(0, 0, 1, 1);
  group->end();
  group->resizable(nullptr);
  return group;
}

IUP_DRV_API void iupfltkNativeContainerAdd(Fl_Group* container, Fl_Widget* widget)
{
  if (container && widget)
  {
    container->add(widget);
    widget->position(0, 0);
  }
}

/****************************************************************************
 * Helper Functions
 ****************************************************************************/

static Fl_Group* fltkGetNativeParent(Ihandle* ih)
{
  return reinterpret_cast<Fl_Group*>(iupChildTreeGetNativeParentHandle(ih));
}

IUP_DRV_API Fl_Window* iupfltkGetParentWidget(Ihandle* ih)
{
  InativeHandle* parent = iupDialogGetNativeParent(ih);
  if (parent)
    return reinterpret_cast<Fl_Window*>(parent);

  Ihandle* ih_focus = IupGetFocus();
  if (ih_focus)
  {
    Ihandle* dlg = IupGetDialog(ih_focus);
    if (dlg && dlg->handle)
      return reinterpret_cast<Fl_Window*>(dlg->handle);
  }

  Ihandle* dlg_iter = iupDlgListFirst();
  while (dlg_iter)
  {
    if (dlg_iter->handle && dlg_iter != ih && iupdrvIsVisible(dlg_iter))
      return reinterpret_cast<Fl_Window*>(dlg_iter->handle);
    dlg_iter = iupDlgListNext();
  }

  return nullptr;
}

IUP_DRV_API void iupfltkAddToParent(Ihandle* ih)
{
  Fl_Group* parent = fltkGetNativeParent(ih);
  auto* widget = reinterpret_cast<Fl_Widget*>(iupAttribGet(ih, "_IUP_EXTRAPARENT"));

  if (!widget)
    widget = reinterpret_cast<Fl_Widget*>(ih->handle);

  if (!parent || !widget)
    return;

  auto* menubar = dynamic_cast<Fl_Menu_Bar*>(widget);
  if (menubar)
  {
    Fl_Group* dialog_parent = parent;
    while (dialog_parent)
    {
      Fl_Window* win = dialog_parent->as_window();
      if (win)
      {
        win->add(menubar);
        return;
      }
      dialog_parent = dialog_parent->parent();
    }
  }

  iupfltkNativeContainerAdd(parent, widget);
}

static void fltkTextLabelDraw(const Fl_Label* o, int X, int Y, int W, int H, Fl_Align align)
{
  fl_font(o->font, o->size);
  fl_color(static_cast<Fl_Color>(o->color));
  fl_draw(o->value, X, Y, W, H, align, o->image, 0, o->spacing);
}

static void fltkTextLabelMeasure(const Fl_Label* o, int& W, int& H)
{
  fl_font(o->font, o->size);
  fl_measure(o->value, W, H, 0);
  if (o->image)
  {
    int iw = o->image->w(), ih = o->image->h();
    if (o->align_ & FL_ALIGN_IMAGE_BACKDROP)
      return;
    if (o->align_ & FL_ALIGN_IMAGE_NEXT_TO_TEXT)
    {
      W += iw + o->spacing;
      if (ih > H) H = ih;
    }
    else
    {
      if (iw > W) W = iw;
      H += ih + o->spacing;
    }
  }
}

IUP_DRV_API void iupfltkSetTextLabel(Fl_Widget* widget)
{
  static const Fl_Labeltype text_label = static_cast<Fl_Labeltype>(FL_FREE_LABELTYPE + 1);
  static int registered = 0;

  if (!registered)
  {
    Fl::set_labeltype(text_label, fltkTextLabelDraw, fltkTextLabelMeasure);
    registered = 1;
  }

  widget->labeltype(text_label);
}

IUP_DRV_API char* iupfltkEscapeSymbols(const char* str)
{
  size_t len = strlen(str), count = 0;
  for (const char* c = str; *c; c++)
    if (*c == '@')
      count++;

  char* out = static_cast<char*>(malloc(len + count + 1));
  char* o = out;
  for (const char* c = str; *c; c++)
  {
    if (*c == '@')
      *o++ = '@';
    *o++ = *c;
  }
  *o = 0;
  return out;
}

IUP_DRV_API void iupfltkSetPosSize(Fl_Widget* widget, int x, int y, int width, int height)
{
  if (widget)
  {
    if (x != widget->x() || y != widget->y() ||
        width != widget->w() || height != widget->h())
    {
      Fl_Window* win = widget->window();
      if (win)
        win->damage(FL_DAMAGE_ALL);

      widget->resize(x, y, width, height);
    }
  }
}

/****************************************************************************
 * Driver Base Functions
 ****************************************************************************/

extern "C" IUP_SDK_API void iupdrvBaseLayoutUpdateMethod(Ihandle* ih)
{
  auto* widget = reinterpret_cast<Fl_Widget*>(iupAttribGet(ih, "_IUP_EXTRAPARENT"));

  if (!widget)
    widget = reinterpret_cast<Fl_Widget*>(ih->handle);

  if (!widget)
    return;

  /* ih->x, ih->y are parent-relative, FLTK resize() wants window-relative */
  int x = ih->x;
  int y = ih->y;

  Fl_Group* parent = widget->parent();
  if (parent && !parent->as_window())
  {
    x += parent->x();
    y += parent->y();
  }

  iupfltkSetPosSize(widget, x, y, ih->currentwidth, ih->currentheight);
}

extern "C" IUP_SDK_API void iupdrvBaseUnMapMethod(Ihandle* ih)
{
  if (ih->iclass->nativetype == IUP_TYPEVOID ||
      ih->iclass->nativetype == IUP_TYPEMENU)
    return;

  iupfltkTipsRemove(ih);

  auto* extra_parent = reinterpret_cast<Fl_Widget*>(iupAttribGet(ih, "_IUP_EXTRAPARENT"));

  if (extra_parent)
  {
    extra_parent->hide();

    Fl_Group* parent = extra_parent->parent();
    if (parent)
      parent->remove(extra_parent);

    delete extra_parent;
    iupAttribSet(ih, "_IUP_EXTRAPARENT", nullptr);
  }
  else if (ih->handle)
  {
    auto* widget = reinterpret_cast<Fl_Widget*>(ih->handle);
    widget->hide();

    Fl_Group* parent = widget->parent();
    if (parent)
      parent->remove(widget);

    delete widget;
  }

  ih->handle = nullptr;
}

extern "C" IUP_SDK_API void iupdrvPostRedraw(Ihandle* ih)
{
  auto* widget = reinterpret_cast<Fl_Widget*>(ih->handle);
  if (widget)
  {
    auto* parent = reinterpret_cast<Fl_Widget*>(iupAttribGet(ih, "_IUP_EXTRAPARENT"));
    if (parent)
      parent->redraw();
    else
      widget->redraw();
  }
}

extern "C" IUP_SDK_API void iupdrvRedrawNow(Ihandle* ih)
{
  auto* widget = reinterpret_cast<Fl_Widget*>(ih->handle);
  if (widget)
  {
    auto* parent = reinterpret_cast<Fl_Widget*>(iupAttribGet(ih, "_IUP_EXTRAPARENT"));
    if (parent)
      parent->redraw();
    else
      widget->redraw();

    Fl_Window* win = widget->as_window();
    if (!win) win = widget->window();
    if (win) win->flush();
  }
}

extern "C" IUP_SDK_API void iupdrvWarpPointer(int x, int y)
{
  iupdrvAddScreenOffset(&x, &y, 1);
#if defined(FLTK_USE_X11)
  if (iupfltkIsX11()
#ifdef IUPX11_USE_DLOPEN
      && iupX11Open()
#endif
      )
    XWarpPointer(fl_display, 0, XRootWindow(fl_display, fl_screen), 0, 0, 0, 0, x, y);
#else
  (void)x;
  (void)y;
#endif
}

extern "C" IUP_SDK_API void iupdrvSleep(int time)
{
  Fl_Timestamp start = Fl::now();

  while (Fl::seconds_since(start) * 1000.0 < static_cast<double>(time))
  {
    double remaining = (time / 1000.0) - Fl::seconds_since(start);
    if (remaining <= 0) break;
    double wait = (remaining > 0.1) ? 0.1 : remaining;
    Fl::wait(wait);
  }
}

extern "C" IUP_SDK_API unsigned int iupdrvGetTickCount(void)
{
  auto now = std::chrono::steady_clock::now().time_since_epoch();
  return static_cast<unsigned int>(std::chrono::duration_cast<std::chrono::milliseconds>(now).count());
}

/****************************************************************************
 * Screen/Client Coordinate Conversion
 ****************************************************************************/

extern "C" IUP_SDK_API void iupdrvScreenToClient(Ihandle* ih, int* x, int* y)
{
  auto* widget = reinterpret_cast<Fl_Widget*>(ih->handle);
  if (!widget)
    return;

  Fl_Window* win = widget->as_window();
  if (win)
  {
    *x -= win->x_root();
    *y -= win->y_root();
  }
  else
  {
    win = widget->window();
    if (win)
    {
      *x -= win->x_root() + widget->x();
      *y -= win->y_root() + widget->y();
    }
  }
}

extern "C" IUP_SDK_API void iupdrvClientToScreen(Ihandle* ih, int* x, int* y)
{
  auto* widget = reinterpret_cast<Fl_Widget*>(ih->handle);
  if (!widget)
    return;

  Fl_Window* win = widget->as_window();
  if (win)
  {
    *x += win->x_root();
    *y += win->y_root();
  }
  else
  {
    win = widget->window();
    if (win)
    {
      *x += win->x_root() + widget->x();
      *y += win->y_root() + widget->y();
    }
  }
}

/****************************************************************************
 * Cursor Management
 ****************************************************************************/

static int fltkFindCursorShape(const char* name, Fl_Cursor* shape)
{
  struct {
    const char* iupname;
    Fl_Cursor flcursor;
  } table[] = {
    { "NONE",           FL_CURSOR_NONE },
    { "NULL",           FL_CURSOR_NONE },
    { "ARROW",          FL_CURSOR_ARROW },
    { "BUSY",           FL_CURSOR_WAIT },
    { "CROSS",          FL_CURSOR_CROSS },
    { "HAND",           FL_CURSOR_HAND },
    { "HELP",           FL_CURSOR_HELP },
    { "IUP",            FL_CURSOR_HELP },
    { "MOVE",           FL_CURSOR_MOVE },
    { "PEN",            FL_CURSOR_CROSS },
    { "RESIZE_N",       FL_CURSOR_N },
    { "RESIZE_S",       FL_CURSOR_S },
    { "RESIZE_NS",      FL_CURSOR_NS },
    { "SPLITTER_HORIZ", FL_CURSOR_NS },
    { "RESIZE_W",       FL_CURSOR_W },
    { "RESIZE_E",       FL_CURSOR_E },
    { "RESIZE_WE",      FL_CURSOR_WE },
    { "SPLITTER_VERT",  FL_CURSOR_WE },
    { "RESIZE_NE",      FL_CURSOR_NE },
    { "RESIZE_SE",      FL_CURSOR_SE },
    { "RESIZE_NW",      FL_CURSOR_NW },
    { "RESIZE_SW",      FL_CURSOR_SW },
    { "TEXT",           FL_CURSOR_INSERT },
    { "UPARROW",        FL_CURSOR_ARROW },
  };

  int i, count = sizeof(table) / sizeof(table[0]);

  for (i = 0; i < count; i++)
  {
    if (iupStrEqualNoCase(name, table[i].iupname))
    {
      *shape = table[i].flcursor;
      return 1;
    }
  }

  return 0;
}

static void fltkWindowSetCursor(Fl_Window* win, const char* name)
{
  Fl_Cursor shape;
  if (fltkFindCursorShape(name, &shape))
  {
    win->cursor(shape);
    return;
  }

  auto* image = static_cast<Fl_RGB_Image*>(iupImageGetCursor(name));
  if (image)
  {
    int hx = 0, hy = 0;
    Ihandle* image_ih = iupImageGetImageFromName(name);
    if (image_ih)
      iupStrToIntInt(iupAttribGet(image_ih, "HOTSPOT"), &hx, &hy, ':');
    win->cursor(image, hx, hy);
    return;
  }

  win->cursor(FL_CURSOR_ARROW);
}

static int fltkWidgetHasMouse(Fl_Widget* widget)
{
  Fl_Widget* below = Fl::belowmouse();
  return below && (below == widget || below->inside(widget));
}

extern "C" IUP_SDK_API int iupdrvBaseSetCursorAttrib(Ihandle* ih, const char* value)
{
  if (!ih->handle || !value)
    return 0;

  auto* widget = reinterpret_cast<Fl_Widget*>(ih->handle);
  Fl_Window* win = widget->as_window();

  if (win)
  {
    Fl_Cursor shape;
    if (fltkFindCursorShape(value, &shape))
      win->default_cursor(shape);
    else
      fltkWindowSetCursor(win, value);
  }
  else if (fltkWidgetHasMouse(widget) && widget->window())
    fltkWindowSetCursor(widget->window(), value);

  return 1;
}

/****************************************************************************
 * Event Handlers
 ****************************************************************************/

IUP_DRV_API int iupfltkEnterLeaveEvent(Fl_Widget* widget, Ihandle* ih, int event)
{
  if (!widget->active())
    return 0;

  if (event == FL_ENTER)
  {
    Icallback cb = IupGetCallback(ih, "ENTERWINDOW_CB");
    if (cb) cb(ih);

    char* cursor = iupAttribGet(ih, "CURSOR");
    Fl_Window* win = widget->window();
    if (cursor && win)
      fltkWindowSetCursor(win, cursor);
  }
  else if (event == FL_LEAVE)
  {
    Icallback cb = IupGetCallback(ih, "LEAVEWINDOW_CB");
    if (cb) cb(ih);

    Fl_Window* win = widget->window();
    if (iupAttribGet(ih, "CURSOR") && win)
      win->cursor(FL_CURSOR_DEFAULT);
  }

  return 0;
}

IUP_DRV_API int iupfltkMouseMoveEvent(Fl_Widget* widget, Ihandle* ih)
{
  IFniis cb;

  cb = reinterpret_cast<IFniis>(IupGetCallback(ih, "MOTION_CB"));
  if (cb)
  {
    int x = Fl::event_x() - widget->x();
    int y = Fl::event_y() - widget->y();
    char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
    iupfltkButtonKeySetStatus(Fl::event_state(), 0, status, 0);
    cb(ih, x, y, status);
  }

  return 0;
}

IUP_DRV_API int iupfltkMouseButtonEvent(Fl_Widget* widget, Ihandle* ih, int event)
{
  auto cb = reinterpret_cast<IFniiiis>(IupGetCallback(ih, "BUTTON_CB"));
  if (cb)
  {
    int doubleclick = 0, ret, press = 1;
    int button = IUP_BUTTON1;
    char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;

    if (event == FL_RELEASE)
      press = 0;

    if (event == FL_PUSH && Fl::event_clicks() == 1)
      doubleclick = 1;

    int fl_button = Fl::event_button();
    if (fl_button == FL_LEFT_MOUSE)
      button = IUP_BUTTON1;
    else if (fl_button == FL_MIDDLE_MOUSE)
      button = IUP_BUTTON2;
    else if (fl_button == FL_RIGHT_MOUSE)
      button = IUP_BUTTON3;
    else if (fl_button == FL_BACK_MOUSE)
      button = IUP_BUTTON4;
    else if (fl_button == FL_FORWARD_MOUSE)
      button = IUP_BUTTON5;

    iupfltkButtonKeySetStatus(Fl::event_state(), button, status, doubleclick);

    if (doubleclick)
    {
      status[5] = ' ';
      ret = cb(ih, button, 0, Fl::event_x() - widget->x(), Fl::event_y() - widget->y(), status);
      if (ret == IUP_CLOSE)
      {
        IupExitLoop();
        return 1;
      }
      if (ret == IUP_IGNORE)
        return 1;
      status[5] = 'D';
    }

    ret = cb(ih, button, press, Fl::event_x() - widget->x(), Fl::event_y() - widget->y(), status);
    if (ret == IUP_CLOSE)
      IupExitLoop();
    else if (ret == IUP_IGNORE)
      return 1;
  }

  (void)widget;
  return 0;
}

/****************************************************************************
 * Button/Key Status String
 ****************************************************************************/

IUP_DRV_API void iupfltkButtonKeySetStatus(int state, int button, char* status, int doubleclick)
{
  if (state & FL_SHIFT)
    iupKEY_SETSHIFT(status);

  if (state & FL_CTRL)
    iupKEY_SETCONTROL(status);

  if ((state & FL_BUTTON1) || button == IUP_BUTTON1)
    iupKEY_SETBUTTON1(status);

  if ((state & FL_BUTTON2) || button == IUP_BUTTON2)
    iupKEY_SETBUTTON2(status);

  if ((state & FL_BUTTON3) || button == IUP_BUTTON3)
    iupKEY_SETBUTTON3(status);

  if (state & FL_ALT)
    iupKEY_SETALT(status);

  if (state & FL_META)
    iupKEY_SETSYS(status);

  if (doubleclick)
    iupKEY_SETDOUBLE(status);
}

/****************************************************************************
 * Color Attributes
 ****************************************************************************/

extern "C" IUP_SDK_API int iupdrvBaseSetBgColorAttrib(Ihandle* ih, const char* value)
{
  if (!ih->handle || !value)
    return 0;

  unsigned char r, g, b;
  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;

  auto* widget = reinterpret_cast<Fl_Widget*>(ih->handle);
  widget->color(fl_rgb_color(r, g, b));
  widget->redraw();

  return 1;
}

extern "C" IUP_SDK_API int iupdrvBaseSetFgColorAttrib(Ihandle* ih, const char* value)
{
  if (!ih->handle || !value)
    return 0;

  unsigned char r, g, b;
  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;

  auto* widget = reinterpret_cast<Fl_Widget*>(ih->handle);
  widget->labelcolor(fl_rgb_color(r, g, b));
  widget->redraw();

  return 1;
}

/****************************************************************************
 * Visibility and Active State
 ****************************************************************************/

extern "C" IUP_SDK_API void iupdrvSetVisible(Ihandle* ih, int enable)
{
  if (ih->iclass->nativetype == IUP_TYPEVOID || ih->iclass->nativetype == IUP_TYPEMENU)
    return;

  auto* container = reinterpret_cast<Fl_Widget*>(iupAttribGet(ih, "_IUP_EXTRAPARENT"));
  auto* widget = reinterpret_cast<Fl_Widget*>(ih->handle);

  if (enable)
  {
    if (container) container->show();
    if (widget) widget->show();
  }
  else
  {
    if (container) container->hide();
    if (widget) widget->hide();
  }
}

extern "C" IUP_SDK_API int iupdrvIsVisible(Ihandle* ih)
{
  if (ih->iclass->nativetype == IUP_TYPEVOID || ih->iclass->nativetype == IUP_TYPEMENU)
    return 1;

  auto* widget = reinterpret_cast<Fl_Widget*>(ih->handle);

  if (!widget)
    return 0;

  if (!widget->visible())
    return 0;

  Fl_Group* parent = widget->parent();
  while (parent)
  {
    if (!parent->visible())
      return 0;
    parent = parent->parent();
  }

  return 1;
}

extern "C" IUP_SDK_API int iupdrvIsActive(Ihandle* ih)
{
  if (ih->iclass->nativetype == IUP_TYPEVOID || ih->iclass->nativetype == IUP_TYPEMENU)
    return 1;

  auto* widget = reinterpret_cast<Fl_Widget*>(ih->handle);
  return widget ? widget->active() : 0;
}

extern "C" IUP_SDK_API void iupdrvSetActive(Ihandle* ih, int enable)
{
  if (ih->iclass->nativetype == IUP_TYPEVOID || ih->iclass->nativetype == IUP_TYPEMENU)
    return;

  auto* container = reinterpret_cast<Fl_Widget*>(iupAttribGet(ih, "_IUP_EXTRAPARENT"));
  auto* widget = reinterpret_cast<Fl_Widget*>(ih->handle);

  if (enable)
  {
    if (container) container->activate();
    if (widget) widget->activate();
  }
  else
  {
    if (container) container->deactivate();
    if (widget) widget->deactivate();
  }
}

/****************************************************************************
 * Z-Order
 ****************************************************************************/

extern "C" IUP_SDK_API int iupdrvBaseSetZorderAttrib(Ihandle* ih, const char* value)
{
  (void)ih;
  (void)value;
  return 0;
}

/****************************************************************************
 * Activate and Reparent
 ****************************************************************************/

extern "C" IUP_SDK_API void iupdrvActivate(Ihandle* ih)
{
  auto* widget = reinterpret_cast<Fl_Widget*>(ih->handle);

  if (!widget)
    return;

  widget->do_callback();
}

extern "C" IUP_SDK_API void iupdrvReparent(Ihandle* ih)
{
  Fl_Group* new_parent = fltkGetNativeParent(ih);
  auto* widget = reinterpret_cast<Fl_Widget*>(iupAttribGet(ih, "_IUP_EXTRAPARENT"));

  if (!widget)
    widget = reinterpret_cast<Fl_Widget*>(ih->handle);

  if (widget && new_parent)
  {
    Fl_Group* old_parent = widget->parent();

    if (old_parent != new_parent)
    {
      int was_visible = widget->visible();
      if (old_parent)
        old_parent->remove(widget);
      new_parent->add(widget);
      if (was_visible)
        widget->show();
    }
  }
}

/****************************************************************************
 * Registration
 ****************************************************************************/

extern "C" IUP_SDK_API void iupdrvBaseRegisterCommonAttrib(Iclass* ic)
{
  const char* font_id_name = iupfltkGetNativeFontIdName();
  if (font_id_name)
    iupClassRegisterAttribute(ic, font_id_name, nullptr, nullptr, nullptr, nullptr, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT | IUPAF_NO_STRING);
}

extern "C" IUP_SDK_API void iupdrvBaseRegisterVisualAttrib(Iclass* ic)
{
  iupClassRegisterAttribute(ic, "TIPMARKUP", nullptr, nullptr, nullptr, nullptr, IUPAF_NOT_SUPPORTED|IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "TIPICON", nullptr, nullptr, nullptr, nullptr, IUPAF_NOT_SUPPORTED|IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "ACCESSIBLETITLE", nullptr, nullptr, nullptr, nullptr, IUPAF_NOT_SUPPORTED|IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "ACCESSIBLEDESCRIPTION", nullptr, nullptr, nullptr, nullptr, IUPAF_NOT_SUPPORTED|IUPAF_DEFAULT);
}

/****************************************************************************
 * Scrollbar and Accessibility
 ****************************************************************************/

extern "C" IUP_SDK_API int iupdrvGetScrollbarSize(void)
{
  return Fl::scrollbar_size();
}

extern "C" IUP_SDK_API void iupdrvSetAccessibleTitle(Ihandle* ih, const char* title)
{
  (void)ih;
  (void)title;
}

extern "C" IUP_SDK_API void iupdrvSetAccessibleDescription(Ihandle* ih, const char* description)
{
  (void)ih;
  (void)description;
}

IUP_DRV_API int iupfltkIsUriList(const char* text)
{
  int count = 0;

  if (!text)
    return 0;

  while (*text)
  {
    const char* line = text;
    int len;

    while (*text && *text != '\r' && *text != '\n')
      text++;
    len = static_cast<int>(text - line);
    while (*text == '\r' || *text == '\n')
      text++;

    if (len == 0 || line[0] == '#')
      continue;

    if (len < 7 || strncmp(line, "file://", 7) != 0)
      return 0;

    count++;
  }

  return count;
}

IUP_DRV_API int iupfltkHandleDropFiles(Ihandle* ih)
{
  const char* text = Fl::event_text();
  if (!iupfltkIsUriList(text))
    return 0;

  Ihandle* cb_ih = ih;
  auto cb = reinterpret_cast<IFnsiii>(IupGetCallback(ih, "DROPFILES_CB"));
  if (!cb)
  {
    Ihandle* dlg = IupGetDialog(ih);
    if (dlg)
    {
      cb = reinterpret_cast<IFnsiii>(IupGetCallback(dlg, "DROPFILES_CB"));
      if (cb)
        cb_ih = dlg;
    }
  }
  if (!cb)
    return 0;

  int x = Fl::event_x();
  int y = Fl::event_y();
  char* buf = strdup(text);
  char* saveptr;
  char* line = iupStrtokR(buf, "\r\n", &saveptr);
  int count = 0;

  while (line)
  {
    if (line[0] && line[0] != '#' && strncmp(line, "file://", 7) == 0)
    {
      char* filename = line + 7;
      fl_decode_uri(filename);
      cb(cb_ih, filename, count, x, y);
      count++;
    }
    line = iupStrtokR(nullptr, "\r\n", &saveptr);
  }

  free(buf);
  return 1;
}
