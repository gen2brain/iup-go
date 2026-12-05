/** \file
 * \brief IupDialog - Qt Implementation
 *
 * See Copyright Notice in "iup.h"
 */

#include <QMainWindow>
#include <QDialog>
#include <QWindow>
#include <QTimer>
#include <QApplication>
#include <QGuiApplication>
#include <QMoveEvent>
#include <QString>
#include <QIcon>
#include <QPixmap>
#include <QBitmap>
#include <QPainterPath>
#include <QPainter>
#include <QPalette>

#include <cstdarg>

extern "C" {
#include "iup.h"
#include "iupcbs.h"
#include "iup_class.h"
#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_drv.h"
#include "iup_drvinfo.h"
#include "iup_globalattrib.h"
#include "iup_str.h"
#define _IUPDLG_PRIVATE
#include "iup_dialog.h"
#include "iup_image.h"
}

#include "iupqt_drv.h"

#if QT_VERSION >= QT_VERSION_CHECK(6, 2, 0) && !defined(Q_OS_WIN) && !defined(Q_OS_MACOS) && !defined(Q_OS_HAIKU)
  #include <QtGui/qguiapplication_platform.h>
  #define IUP_QT_HAS_X11_APP 1
#endif

#ifdef IUPX11_USE_DLOPEN
extern "C" {
#include "iupunix_x11.h"
}
#elif !defined(_WIN32) && !defined(__APPLE__) && !defined(__HAIKU__)
#include <X11/Xlib.h>
#endif


/****************************************************************************
 * Qt Dialog Widget with Event Handling
 ****************************************************************************/

/* Re-resolve SAMEASSYSTEM color defaults (now pointing at refreshed DLGFGCOLOR/DLGBGCOLOR)
   for every widget that doesn't have a user-set color, so baked palette entries follow the new theme. */
class IupQtDialog : public QMainWindow
{
public:
  Ihandle* iup_handle;
  QPixmap opacity_image;

  IupQtDialog(Ihandle* ih) : QMainWindow(nullptr), iup_handle(ih)
  {
    updateWindowFlags();
  }

  void ensureWindowHandle()
  {
    if (!testAttribute(Qt::WA_WState_Created))
      create();
  }

  void updateWindowFlags()
  {
    if (!iup_handle)
      return;

    Qt::WindowFlags flags = iupDialogGetNativeParent(iup_handle) ? Qt::Dialog : Qt::Window;

    int has_titlebar = iupAttribGet(iup_handle, "TITLE") ||
                       iupAttribGetBoolean(iup_handle, "RESIZE") ||
                       iupAttribGetBoolean(iup_handle, "MAXBOX") ||
                       iupAttribGetBoolean(iup_handle, "MINBOX") ||
                       iupAttribGetBoolean(iup_handle, "MENUBOX");

    if (!has_titlebar && !iupAttribGetBoolean(iup_handle, "BORDER"))
      flags |= Qt::FramelessWindowHint;

    if (has_titlebar)
      flags |= Qt::WindowTitleHint;

    if (!iupAttribGetBoolean(iup_handle, "MENUBOX"))
      flags |= Qt::WindowSystemMenuHint;
    else
      flags |= Qt::WindowCloseButtonHint;

    if (iupAttribGetBoolean(iup_handle, "MINBOX"))
      flags |= Qt::WindowMinimizeButtonHint;

    if (iupAttribGetBoolean(iup_handle, "MAXBOX"))
      flags |= Qt::WindowMaximizeButtonHint;

    if (iupAttribGetBoolean(iup_handle, "DIALOGHINT"))
      flags |= Qt::Dialog;

    if (iupAttribGetBoolean(iup_handle, "TOOLBOX"))
      flags |= Qt::Tool;

    if (iupAttribGetBoolean(iup_handle, "HIDETITLEBAR"))
      flags |= Qt::FramelessWindowHint;

    if (iupAttribGetBoolean(iup_handle, "TOPMOST"))
      flags |= Qt::WindowStaysOnTopHint;

    if (isVisible())
    {
      bool was_active = isActiveWindow();
      setWindowFlags(flags);
      show();
      if (was_active)
      {
        raise();
        activateWindow();
      }
    }
    else if (windowHandle())
      setWindowFlags(flags);
    else
      overrideWindowFlags(flags);
  }

protected:
  void paintEvent(QPaintEvent* event) override
  {
    if (opacity_image.isNull())
    {
      QMainWindow::paintEvent(event);
      return;
    }

    QPainter painter(this);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.drawPixmap(0, 0, opacity_image);
  }

  void closeEvent(QCloseEvent* event) override
  {
    if (iupqtDialogCloseEvent(this, event, iup_handle))
      event->ignore();
    else
      event->accept();
  }

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
  void enterEvent(QEnterEvent* event) override
#else
  void enterEvent(QEvent* event) override
#endif
  {
    if (iup_handle)
      iupqtEnterLeaveEvent(this, event, iup_handle);
    QMainWindow::enterEvent(event);
  }

  void leaveEvent(QEvent* event) override
  {
    if (iup_handle)
      iupqtEnterLeaveEvent(this, event, iup_handle);
    QMainWindow::leaveEvent(event);
  }

  void showEvent(QShowEvent* event) override
  {
    QMainWindow::showEvent(event);

    if (!iup_handle)
      return;

    if (iupAttribGet(iup_handle, "_IUPQT_FIRST_SHOW_DONE") == nullptr)
    {
      iupAttribSet(iup_handle, "_IUPQT_FIRST_SHOW_DONE", "1");

      int x = iupAttribGetInt(iup_handle, "_IUPQT_OLD_X");
      int y = iupAttribGetInt(iup_handle, "_IUPQT_OLD_Y");

      move(x, y);
    }
  }

  void resizeEvent(QResizeEvent* event) override
  {
    QMainWindow::resizeEvent(event);

    if (!iup_handle)
      return;

    if (iup_handle->data->ignore_resize)
      return;

    int border = 0, caption = 0, menu = 0;
    iupdrvDialogGetDecoration(iup_handle, &border, &caption, &menu);

    int new_width = width() + 2*border;
    int new_height = height() + 2*border + caption;

    iup_handle->currentwidth = new_width;
    iup_handle->currentheight = new_height;
    iupAttribSetInt(iup_handle, "_IUPQT_SIZED_WIDTH", new_width);
    iupAttribSetInt(iup_handle, "_IUPQT_SIZED_HEIGHT", new_height);

    auto cb = reinterpret_cast<IFnii>(IupGetCallback(iup_handle, "RESIZE_CB"));
    if (!cb || cb(iup_handle, width(), height() - menu) != IUP_IGNORE)
    {
      iup_handle->data->ignore_resize = 1;
      IupRefresh(iup_handle);
      iup_handle->data->ignore_resize = 0;
    }

    if (!(windowState() & (Qt::WindowMaximized | Qt::WindowFullScreen)))
      iupDialogUpdateClientSize(iup_handle);

    if (iupAttribGetBoolean(iup_handle, "BACKIMAGEZOOM"))
    {
      auto* pixmap = reinterpret_cast<QPixmap*>(iupAttribGet(iup_handle, "_IUPQT_BACKGROUND_IMAGE"));
      if (pixmap)
      {
        QPalette palette = this->palette();
        QPixmap scaled = pixmap->scaled(this->size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        palette.setBrush(QPalette::Window, QBrush(scaled));
        this->setPalette(palette);
      }
    }
  }

  void moveEvent(QMoveEvent* event) override
  {
    QMainWindow::moveEvent(event);

    if (!iup_handle || QGuiApplication::platformName() == "wayland")
      return;

    QPoint pos = this->pos();

    auto cb = reinterpret_cast<IFnii>(IupGetCallback(iup_handle, "MOVE_CB"));
    if (cb)
    {
      int cb_x = pos.x(), cb_y = pos.y();
      iupdrvAddScreenOffset(&cb_x, &cb_y, -1);
      cb(iup_handle, cb_x, cb_y);
    }

    iupAttribSetInt(iup_handle, "_IUPQT_OLD_X", pos.x());
    iupAttribSetInt(iup_handle, "_IUPQT_OLD_Y", pos.y());
  }

  void changeEvent(QEvent* event) override
  {
    QMainWindow::changeEvent(event);

    if (!iup_handle)
      return;

    if (event->type() == QEvent::WindowStateChange)
    {
      Qt::WindowStates new_state = windowState();

      int iup_state = -1;

      if (new_state & Qt::WindowMinimized)
        iup_state = IUP_MINIMIZE;
      else if (new_state & Qt::WindowMaximized)
        iup_state = IUP_MAXIMIZE;
      else if (new_state & Qt::WindowFullScreen)
        iup_state = IUP_MAXIMIZE;
      else
        iup_state = IUP_RESTORE;

      if (iup_handle->data->show_state != iup_state)
      {
        IFni cb = reinterpret_cast<IFni>(IupGetCallback(iup_handle, "SHOW_CB"));
        iup_handle->data->show_state = iup_state;
        if (cb && cb(iup_handle, iup_state) == IUP_CLOSE)
          IupExitLoop();
      }
    }
    else if (event->type() == QEvent::ActivationChange)
    {
      if (isActiveWindow())
      {
        iupqtDialogSetFocus(iup_handle);
      }
    }
  }

  void keyPressEvent(QKeyEvent* event) override
  {
    if (!iup_handle)
    {
      QMainWindow::keyPressEvent(event);
      return;
    }

    if (iupqtKeyPressEvent(this, event, iup_handle))
    {
      event->accept();
      return;
    }

    QMainWindow::keyPressEvent(event);
  }

  bool event(QEvent* event) override
  {
    /* not PaletteChange, it also fires when the application sets a widget color */
    if (event->type() == QEvent::StyleChange)
    {
      if (iup_handle && iupqtSystemPaletteChanged())
      {
        iupqtUpdateSystemPalette();
        iupqtSetGlobalColors();

        iupGlobalNotifyThemeChanged();
        iupGlobalUpdateThemeColors();
      }
    }

    return QMainWindow::event(event);
  }
};

/****************************************************************************
 * Dialog Event Handlers
 ****************************************************************************/

IUP_DRV_API int iupqtDialogCloseEvent(QWidget* widget, QEvent* evt, Ihandle* ih)
{
  Icallback cb;
  (void)widget;
  (void)evt;

  /* Even when ACTIVE=NO the dialog gets this event */
  if (!iupdrvIsActive(ih))
    return 1;

  cb = IupGetCallback(ih, "CLOSE_CB");
  if (cb)
  {
    int ret = cb(ih);
    if (ret == IUP_IGNORE)
      return 1;
    if (ret == IUP_CLOSE)
      IupExitLoop();
  }

  IupHide(ih);

  return 0;
}

/****************************************************************************
 * Dialog Utilities
 ****************************************************************************/

static void qtDialogDisconnectParent(Ihandle* ih)
{
  auto* conn = reinterpret_cast<QMetaObject::Connection*>(iupAttribGet(ih, "_IUPQT_PARENT_DESTROYED"));
  if (conn)
  {
    QObject::disconnect(*conn);
    delete conn;
    iupAttribSet(ih, "_IUPQT_PARENT_DESTROYED", nullptr);
  }
}

extern "C" IUP_SDK_API void iupdrvDialogSetParent(Ihandle* ih, InativeHandle* parent)
{
  auto* dialog = reinterpret_cast<IupQtDialog*>(ih->handle);
  if (!dialog)
    return;

  dialog->updateWindowFlags();
  qtDialogDisconnectParent(ih);

  if (parent)
  {
    auto* parent_widget = reinterpret_cast<QWidget*>(parent);

    dialog->ensureWindowHandle();

    QWindow* dw = dialog->windowHandle();
    QWindow* pw = parent_widget->windowHandle();
    if (dw && pw)
      dw->setTransientParent(pw);

    QMetaObject::Connection conn = QObject::connect(parent_widget, &QObject::destroyed, [ih]() {
      qtDialogDisconnectParent(ih);
      iupAttribSet(ih, "PARENTDIALOG", nullptr);
      iupAttribSet(ih, "NATIVEPARENT", nullptr);
      QTimer::singleShot(0, [ih]() {
        if (iupObjectCheck(ih))
          IupDestroy(ih);
      });
    });
    iupAttribSet(ih, "_IUPQT_PARENT_DESTROYED", reinterpret_cast<char*>(new QMetaObject::Connection(conn)));
  }
}

extern "C" IUP_SDK_API int iupdrvDialogIsVisible(Ihandle* ih)
{
  return iupdrvIsVisible(ih);
}

extern "C" IUP_SDK_API void iupdrvDialogGetSize(Ihandle* ih, InativeHandle* handle, int* w, int* h)
{
  QWidget* widget;
  int border = 0, caption = 0, menu = 0;

  if (!handle)
    handle = ih->handle;

  widget = reinterpret_cast<QWidget*>(handle);

  if (widget)
  {
    QSize size = widget->size();

    if (ih)
      iupdrvDialogGetDecoration(ih, &border, &caption, &menu);

    int result_w = size.width() + 2*border;
    int result_h = size.height() + 2*border + caption;

    if (w) *w = result_w;
    if (h) *h = result_h;
  }
}

static void qtDialogSetResizeInc(Ihandle* ih, const char* value, int min_w, int min_h)
{
  auto* widget = reinterpret_cast<QWidget*>(ih->handle);
  int inc_w = 0, inc_h = 0;

  if (!widget || !widget->windowHandle())
    return;

  if (!iupStrToIntInt(value, &inc_w, &inc_h, 'x') || (inc_w <= 1 && inc_h <= 1))
  {
    widget->setSizeIncrement(0, 0);
    return;
  }

  int border = 0, caption = 0, menu = 0;
  iupdrvDialogGetDecoration(ih, &border, &caption, &menu);

  int decorwidth = 2*border;
  int decorheight = 2*border + caption;

  widget->setBaseSize(min_w > decorwidth? min_w - decorwidth: 0,
                      min_h > decorheight? min_h - decorheight: 0);
  widget->setSizeIncrement(inc_w > 1? inc_w: 1, inc_h > 1? inc_h: 1);
}

static void qtDialogSetTaskBarButton(Ihandle* ih, const char* value)
{
#ifdef IUP_QT_HAS_X11_APP
  auto* widget = reinterpret_cast<QWidget*>(ih->handle);

  if (!value || !widget || !widget->windowHandle())
    return;

  if (QGuiApplication::platformName() != QLatin1String("xcb"))
    return;

  auto* x11_app = qApp->nativeInterface<QNativeInterface::QX11Application>();
  if (!x11_app)
    return;

  Display* xdisplay = x11_app->display();
  if (!xdisplay)
    return;

#ifdef IUPX11_USE_DLOPEN
  if (!iupX11Open())
    return;
#endif

  Atom net_wm_state = XInternAtom(xdisplay, "_NET_WM_STATE", 0);
  Atom skip_taskbar = XInternAtom(xdisplay, "_NET_WM_STATE_SKIP_TASKBAR", 0);

  XEvent evt;
  memset(&evt, 0, sizeof(evt));
  evt.xclient.type = ClientMessage;
  evt.xclient.window = static_cast<Window>(widget->winId());
  evt.xclient.message_type = net_wm_state;
  evt.xclient.format = 32;
  evt.xclient.data.l[0] = iupStrEqualNoCase(value, "HIDE")? 1: 0;
  evt.xclient.data.l[1] = static_cast<long>(skip_taskbar);
  evt.xclient.data.l[3] = 1;

  XSendEvent(xdisplay, XRootWindow(xdisplay, XDefaultScreen(xdisplay)), 0,
             SubstructureNotifyMask | SubstructureRedirectMask, &evt);
#else
  (void)ih;
  (void)value;
#endif
}

static int qtDialogSetTaskBarButtonAttrib(Ihandle* ih, const char* value)
{
  if (ih->handle && (reinterpret_cast<QWidget*>(ih->handle))->isVisible())
    qtDialogSetTaskBarButton(ih, value);
  return 1;
}

extern "C" IUP_SDK_API void iupdrvDialogSetVisible(Ihandle* ih, int visible)
{
  auto* widget = reinterpret_cast<QWidget*>(ih->handle);

  if (widget)
  {
    if (visible)
    {
      int no_activate = iupAttribGetBoolean(ih, "SHOWNOACTIVATE");
      widget->setAttribute(Qt::WA_ShowWithoutActivating, no_activate);
      if (widget->windowHandle())
        widget->windowHandle()->setProperty("_q_showWithoutActivating", QVariant(no_activate != 0));

      /* activateWindow/raise would un-minimize; keep a minimized window minimized. */
      if (no_activate || (widget->windowState() & Qt::WindowMinimized))
        widget->show();
      else
      {
        widget->show();
        widget->activateWindow();
        widget->raise();
      }

      qtDialogSetTaskBarButton(ih, iupAttribGet(ih, "TASKBARBUTTON"));

      /* Qt keeps the size hints in the widget until the native window exists */
      if (iupAttribGet(ih, "RESIZEINC"))
      {
        int min_w = 1, min_h = 1;
        iupStrToIntInt(iupAttribGet(ih, "MINSIZE"), &min_w, &min_h, 'x');
        qtDialogSetResizeInc(ih, iupAttribGet(ih, "RESIZEINC"), min_w, min_h);
      }
    }
    else
    {
      widget->hide();
    }
  }
}

extern "C" IUP_SDK_API void iupdrvDialogGetPosition(Ihandle* ih, InativeHandle* handle, int* x, int* y)
{
  QWidget* widget;

  if (!handle)
    handle = ih->handle;

  widget = reinterpret_cast<QWidget*>(handle);

  if (QGuiApplication::platformName() == "wayland")
  {
    if (x) *x = 0;
    if (y) *y = 0;
  }
  else if (widget && widget->isVisible())
  {
    QPoint pos = widget->pos();
    if (ih && widget->frameGeometry().topLeft() == widget->geometry().topLeft() &&
        !(widget->windowState() & (Qt::WindowMaximized | Qt::WindowFullScreen)))
    {
      int border, caption, menu;
      iupdrvDialogGetDecoration(ih, &border, &caption, &menu);
      pos -= QPoint(border, border + caption);
    }
    if (x) *x = pos.x();
    if (y) *y = pos.y();
  }
  else if (ih)
  {
    if (x) *x = iupAttribGetInt(ih, "_IUPQT_OLD_X");
    if (y) *y = iupAttribGetInt(ih, "_IUPQT_OLD_Y");
  }

  if (QGuiApplication::platformName() != "wayland")
    iupdrvAddScreenOffset(x, y, -1);
}

extern "C" IUP_SDK_API void iupdrvDialogSetPosition(Ihandle* ih, int x, int y)
{
  auto* widget = reinterpret_cast<QWidget*>(ih->handle);

  if (widget)
  {
    /* until the frame is known, move() of an existing native window places the client area */
    if (!widget->isVisible() && widget->testAttribute(Qt::WA_WState_Created) &&
        widget->frameGeometry().topLeft() == widget->geometry().topLeft())
    {
      int border, caption, menu;
      iupdrvDialogGetDecoration(ih, &border, &caption, &menu);
      widget->move(x + border, y + border + caption);
    }
    else
      widget->move(x, y);

    iupAttribSetInt(ih, "_IUPQT_OLD_X", x);
    iupAttribSetInt(ih, "_IUPQT_OLD_Y", y);
  }
}

static int qtDialogGetMenuSize(Ihandle* ih)
{
  if (ih->data->menu)
    return iupdrvMenuGetMenuBarSize(ih->data->menu);
  else
    return 0;
}

static int qtDialogGetFrameExtents(QWindow* window, QMargins* margins)
{
#ifdef IUP_QT_HAS_X11_APP
  static int supported = -1;
  Atom extents, type;
  int format, found = -1;
  unsigned long count = 0, after = 0;
  unsigned char* data = nullptr;

  if (QGuiApplication::platformName() != QLatin1String("xcb"))
    return 0;

  auto* x11_app = qApp->nativeInterface<QNativeInterface::QX11Application>();
  Display* xdisplay = x11_app ? x11_app->display() : nullptr;
  if (!xdisplay)
    return 0;

#ifdef IUPX11_USE_DLOPEN
  if (!iupX11Open() || !XGetWindowProperty || !XFree)
    return 0;
#endif

  extents = XInternAtom(xdisplay, "_NET_FRAME_EXTENTS", 0);

  if (supported < 0)
  {
    supported = 0;
    if (XGetWindowProperty(xdisplay, XRootWindow(xdisplay, XDefaultScreen(xdisplay)), XInternAtom(xdisplay, "_NET_SUPPORTED", 0), 0, 4096, 0, AnyPropertyType,
                           &type, &format, &count, &after, &data) == Success && data)
    {
      Atom* atoms = reinterpret_cast<Atom*>(data);
      for (unsigned long i = 0; i < count; i++)
      {
        if (atoms[i] == extents)
          supported = 1;
      }
      XFree(data);
      data = nullptr;
    }
  }
  if (!supported)
    return 0;

  if (XGetWindowProperty(xdisplay, static_cast<Window>(window->winId()), extents, 0, 4, 0, AnyPropertyType,
                         &type, &format, &count, &after, &data) == Success && data)
  {
    if (format == 32 && count == 4)
    {
      long* value = reinterpret_cast<long*>(data);
      qreal ratio = window->devicePixelRatio();
      *margins = QMargins(qRound(value[0] / ratio), qRound(value[2] / ratio), qRound(value[1] / ratio), qRound(value[3] / ratio));
      found = 1;
    }
    XFree(data);
  }
  return found;
#else
  (void)window;
  (void)margins;
  return 0;
#endif
}

static int qt_last_border = 0, qt_last_caption = 0;

extern "C" IUP_SDK_API void iupdrvDialogGetDecoration(Ihandle* ih, int* border, int* caption, int* menu)
{
  /* Estimate used until the native window frame can be measured. */
  const int est_border = qt_last_caption ? qt_last_border : 5;
  const int est_caption = qt_last_caption ? qt_last_caption : 25;

#ifdef Q_OS_MACOS
  /* On macOS, Qt uses the native global menu bar */
  *menu = 0;
#else
  *menu = qtDialogGetMenuSize(ih);
#endif

  if (iupAttribGetBoolean(ih, "CUSTOMFRAME") || iupAttribGetBoolean(ih, "HIDETITLEBAR"))
  {
    *border = 0;
    *caption = 0;
    return;
  }

  int native_border = iupAttribGetInt(ih, "_IUPQT_NATIVE_BORDER");
  int native_caption = iupAttribGetInt(ih, "_IUPQT_NATIVE_CAPTION");

  int has_titlebar = iupAttribGetBoolean(ih, "RESIZE")  ||
                     iupAttribGetBoolean(ih, "MAXBOX")  ||
                     iupAttribGetBoolean(ih, "MINBOX")  ||
                     iupAttribGetBoolean(ih, "MENUBOX") ||
                     iupAttribGet(ih, "TITLE");

  int has_border = has_titlebar ||
                   iupAttribGetBoolean(ih, "RESIZE") ||
                   iupAttribGetBoolean(ih, "BORDER");

  auto* state_widget = ih->handle ? reinterpret_cast<QWidget*>(ih->handle) : nullptr;
  bool state_frame = state_widget && (state_widget->windowState() & (Qt::WindowMaximized | Qt::WindowFullScreen));

  /* prefer the cache; the live frame query races with a window resize */
  if (native_border > 0 && native_caption > 0 && !state_frame)
  {
    *border = has_border ? native_border : 0;
    *caption = has_titlebar ? native_caption : 0;
    return;
  }

  if (ih->handle && iupdrvDialogIsVisible(ih))
  {
    auto* widget = reinterpret_cast<QWidget*>(ih->handle);
    QWindow* window = widget->windowHandle();

    if (window)
    {
      QRect frame_geom = window->frameGeometry();
      QRect window_geom = window->geometry();
      QMargins extents;
      int extents_found = qtDialogGetFrameExtents(window, &extents);
      if (extents_found > 0)
        frame_geom = window_geom.marginsAdded(extents);
      else if (extents_found < 0)
        frame_geom = window_geom;

      int left = window_geom.left() - frame_geom.left(), right = frame_geom.right() - window_geom.right();
      int top = window_geom.top() - frame_geom.top(), bottom = frame_geom.bottom() - window_geom.bottom();

      /* Qt reports identical frame and window geometry until the decorations exist */
      if ((frame_geom.width() != window_geom.width() || frame_geom.height() != window_geom.height()) &&
          left == right && top >= bottom)
      {
        int win_border = (frame_geom.width() - window_geom.width()) / 2;
        int win_caption = frame_geom.height() - window_geom.height() - 2 * win_border;

        if (win_border >= 0 && win_border < 100 && win_caption >= 0 && win_caption < 200)
        {
          *border = has_border ? win_border : 0;
          *caption = has_titlebar ? win_caption : 0;

          if (state_frame)
            return;

          /* Correct the current size, sized below with the estimate, by the real-vs-estimate delta. */
          if (!native_border && !native_caption && ih->currentheight > 0)
          {
            int est_b = has_border ? est_border : 0, est_c = has_titlebar ? est_caption : 0;
            ih->currentwidth  += 2 * (*border - est_b);
            ih->currentheight += 2 * (*border - est_b) + (*caption - est_c);
          }

          if (win_border > 0)
            iupAttribSetInt(ih, "_IUPQT_NATIVE_BORDER", win_border);
          if (win_caption > 0)
            iupAttribSetInt(ih, "_IUPQT_NATIVE_CAPTION", win_caption);
          if (win_caption > 0 && has_border && has_titlebar)
          {
            qt_last_border = win_border;
            qt_last_caption = win_caption;
          }

          return;
        }
      }
    }
  }

  *border = 0;
  if (has_border)
    *border = native_border ? native_border : est_border;

  *caption = 0;
  if (has_titlebar)
    *caption = native_caption ? native_caption : est_caption;
}

static void qtDialogGetClientSize(Ihandle* ih, int* width, int* height)
{
  auto* widget = reinterpret_cast<QWidget*>(ih->handle);

  if (widget)
  {
    QSize size = widget->size();

    int menu = qtDialogGetMenuSize(ih);

    *width = size.width();
    *height = size.height() - menu;
  }
}

extern "C" IUP_SDK_API int iupdrvDialogSetPlacement(Ihandle* ih)
{
  auto* widget = reinterpret_cast<QWidget*>(ih->handle);
  if (!widget)
    return 0;

  char* placement;
  int old_state = ih->data->show_state;

  ih->data->show_state = IUP_SHOW;

  if (iupAttribGetBoolean(ih, "FULLSCREEN"))
  {
    widget->setWindowState(widget->windowState() | Qt::WindowFullScreen);
    return 1;
  }

  placement = iupAttribGet(ih, "PLACEMENT");
  if (!placement)
  {
    if (old_state == IUP_MAXIMIZE || old_state == IUP_MINIMIZE)
      ih->data->show_state = IUP_RESTORE;

    if (widget->isVisible())
      widget->setWindowState(widget->windowState() & ~(Qt::WindowMaximized | Qt::WindowMinimized | Qt::WindowFullScreen));

    if (iupAttribGetBoolean(ih, "CUSTOMFRAMESIMULATE") && iupDialogCustomFrameRestore(ih))
    {
      ih->data->show_state = IUP_RESTORE;
      return 1;
    }

    return 0;
  }

  if (iupAttribGetBoolean(ih, "CUSTOMFRAMESIMULATE") && iupStrEqualNoCase(placement, "MAXIMIZED"))
  {
    iupDialogCustomFrameMaximize(ih);
    iupAttribSet(ih, "PLACEMENT", nullptr);
    ih->data->show_state = IUP_MAXIMIZE;
    return 1;
  }

  if (iupStrEqualNoCase(placement, "MINIMIZED"))
  {
    ih->data->show_state = IUP_MINIMIZE;
    widget->setWindowState(widget->windowState() | Qt::WindowMinimized);
  }
  else if (iupStrEqualNoCase(placement, "MAXIMIZED"))
  {
    ih->data->show_state = IUP_MAXIMIZE;
    widget->setWindowState(widget->windowState() | Qt::WindowMaximized);
  }
  else if (iupStrEqualNoCase(placement, "FULL"))
  {
    int width, height, x, y;
    int border, caption, menu;
    iupdrvDialogGetDecoration(ih, &border, &caption, &menu);

    /* Position the decoration outside the screen */
    x = -(border);
    y = -(border+caption+menu);

    iupdrvGetFullSize(&width, &height);

    height += menu; /* menu is inside the client area */

    widget->resize(width, height);
    iupdrvDialogSetPosition(ih, x, y);

    if (old_state == IUP_MAXIMIZE || old_state == IUP_MINIMIZE)
      ih->data->show_state = IUP_RESTORE;
  }

  iupAttribSet(ih, "PLACEMENT", nullptr);
  return 1;
}

/****************************************************************************
 * Dialog Attributes
 ****************************************************************************/

static void qtDialogSetMinMax(Ihandle* ih, int min_w, int min_h, int max_w, int max_h)
{
  auto* widget = reinterpret_cast<QWidget*>(ih->handle);
  if (!widget)
    return;

  int border = 0, caption = 0, menu = 0;
  iupdrvDialogGetDecoration(ih, &border, &caption, &menu);

  int decorwidth = 2*border;
  int decorheight = 2*border + caption;

  QSize minSize(1, 1);
  if (min_w > decorwidth)
    minSize.setWidth(min_w - decorwidth);
  if (min_h > decorheight)
    minSize.setHeight(min_h - decorheight);

  QSize maxSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
  if (max_w < 65535 && max_w > decorwidth && max_w > minSize.width())
    maxSize.setWidth(max_w - decorwidth);
  if (max_h < 65535 && max_h > decorheight && max_h > minSize.height())
    maxSize.setHeight(max_h - decorheight);

  widget->setMinimumSize(minSize);
  widget->setMaximumSize(maxSize);
}

static int qtDialogSetMinSizeAttrib(Ihandle* ih, const char* value)
{
  if (!ih->handle)
    return iupBaseSetMinSizeAttrib(ih, value);

  int min_w = 1, min_h = 1;
  int max_w = 65535, max_h = 65535;
  iupStrToIntInt(value, &min_w, &min_h, 'x');

  iupStrToIntInt(iupAttribGet(ih, "MAXSIZE"), &max_w, &max_h, 'x');

  qtDialogSetMinMax(ih, min_w, min_h, max_w, max_h);

  /* the base follows MINSIZE */
  qtDialogSetResizeInc(ih, iupAttribGet(ih, "RESIZEINC"), min_w, min_h);

  return iupBaseSetMinSizeAttrib(ih, value);
}

static int qtDialogSetMaxSizeAttrib(Ihandle* ih, const char* value)
{
  if (!ih->handle)
    return iupBaseSetMaxSizeAttrib(ih, value);

  int min_w = 1, min_h = 1;
  int max_w = 65535, max_h = 65535;
  iupStrToIntInt(value, &max_w, &max_h, 'x');

  iupStrToIntInt(iupAttribGet(ih, "MINSIZE"), &min_w, &min_h, 'x');

  qtDialogSetMinMax(ih, min_w, min_h, max_w, max_h);

  return iupBaseSetMaxSizeAttrib(ih, value);
}


static int qtDialogSetResizeIncAttrib(Ihandle* ih, const char* value)
{
  int min_w = 1, min_h = 1;

  iupStrToIntInt(iupAttribGet(ih, "MINSIZE"), &min_w, &min_h, 'x');
  qtDialogSetResizeInc(ih, value, min_w, min_h);

  return 1;
}

static char* qtDialogGetClientSizeAttrib(Ihandle* ih)
{
  if (ih->handle)
  {
    int width, height;
    qtDialogGetClientSize(ih, &width, &height);
    return iupStrReturnIntInt(width, height, 'x');
  }

  return iupDialogGetClientSizeAttrib(ih);
}

static char* qtDialogGetClientOffsetAttrib(Ihandle* ih)
{
  (void)ih;
  /* In Qt, menu is part of the window, not client area */
  return const_cast<char*>("0x0");
}

static int qtDialogSetResizeAttrib(Ihandle* ih, const char* value)
{
  iupAttribSetStr(ih, "RESIZE", value);
  if (ih->handle)
  {
    auto* dialog = reinterpret_cast<IupQtDialog*>(ih->handle);
    dialog->updateWindowFlags();
  }
  return 1;
}

static int qtDialogSetMinBoxAttrib(Ihandle* ih, const char* value)
{
  iupAttribSetStr(ih, "MINBOX", value);
  if (ih->handle)
  {
    auto* dialog = reinterpret_cast<IupQtDialog*>(ih->handle);
    dialog->updateWindowFlags();
  }
  return 1;
}

static int qtDialogSetMaxBoxAttrib(Ihandle* ih, const char* value)
{
  iupAttribSetStr(ih, "MAXBOX", value);
  if (ih->handle)
  {
    auto* dialog = reinterpret_cast<IupQtDialog*>(ih->handle);
    dialog->updateWindowFlags();
  }
  return 1;
}

static int qtDialogSetMenuBoxAttrib(Ihandle* ih, const char* value)
{
  iupAttribSetStr(ih, "MENUBOX", value);
  if (ih->handle)
  {
    auto* dialog = reinterpret_cast<IupQtDialog*>(ih->handle);
    dialog->updateWindowFlags();
  }
  return 1;
}

static int qtDialogSetBorderAttrib(Ihandle* ih, const char* value)
{
  iupAttribSetStr(ih, "BORDER", value);
  if (ih->handle)
  {
    auto* dialog = reinterpret_cast<IupQtDialog*>(ih->handle);
    dialog->updateWindowFlags();
  }
  return 1;
}

static int qtDialogSetTitleAttrib(Ihandle* ih, const char* value)
{
  auto* widget = reinterpret_cast<QWidget*>(ih->handle);
  if (widget)
  {
    QString title = value ? QString::fromUtf8(value) : QString();
    widget->setWindowTitle(title);
  }

  if (iupAttribGetBoolean(ih, "CUSTOMFRAME") || iupAttribGetBoolean(ih, "CUSTOMFRAMESIMULATE"))
    return 0;

  return 1;
}

static int qtDialogSetFullScreenAttrib(Ihandle* ih, const char* value)
{
  auto* widget = reinterpret_cast<QWidget*>(ih->handle);
  if (!widget)
    return 0;

  if (iupStrBoolean(value))
  {
    if (!iupAttribGet(ih, "_IUPQT_FS_STYLE"))
    {
      iupAttribSetStr(ih, "_IUPQT_FS_MAXBOX", iupAttribGet(ih, "MAXBOX"));
      iupAttribSetStr(ih, "_IUPQT_FS_MINBOX", iupAttribGet(ih, "MINBOX"));
      iupAttribSetStr(ih, "_IUPQT_FS_MENUBOX", iupAttribGet(ih, "MENUBOX"));
      iupAttribSetStr(ih, "_IUPQT_FS_RESIZE", iupAttribGet(ih, "RESIZE"));
      iupAttribSetStr(ih, "_IUPQT_FS_BORDER", iupAttribGet(ih, "BORDER"));
      iupAttribSetStr(ih, "_IUPQT_FS_TITLE", iupAttribGet(ih, "TITLE"));
      iupAttribSetInt(ih, "_IUPQT_FS_WIDTH", ih->currentwidth);
      iupAttribSetInt(ih, "_IUPQT_FS_HEIGHT", ih->currentheight);

      iupAttribSet(ih, "MAXBOX", "NO");
      iupAttribSet(ih, "MINBOX", "NO");
      iupAttribSet(ih, "MENUBOX", "NO");
      IupSetAttribute(ih, "TITLE", nullptr);
      iupAttribSet(ih, "RESIZE", "NO");
      iupAttribSet(ih, "BORDER", "NO");

      widget->setWindowState(widget->windowState() | Qt::WindowFullScreen);

      iupAttribSet(ih, "_IUPQT_FS_STYLE", "YES");
    }
  }
  else
  {
    if (iupAttribGet(ih, "_IUPQT_FS_STYLE"))
    {
      iupAttribSet(ih, "_IUPQT_FS_STYLE", nullptr);

      iupAttribSetStr(ih, "MAXBOX", iupAttribGet(ih, "_IUPQT_FS_MAXBOX"));
      iupAttribSetStr(ih, "MINBOX", iupAttribGet(ih, "_IUPQT_FS_MINBOX"));
      iupAttribSetStr(ih, "MENUBOX", iupAttribGet(ih, "_IUPQT_FS_MENUBOX"));
      IupSetStrAttribute(ih, "TITLE", iupAttribGet(ih, "_IUPQT_FS_TITLE"));
      iupAttribSetStr(ih, "RESIZE", iupAttribGet(ih, "_IUPQT_FS_RESIZE"));
      iupAttribSetStr(ih, "BORDER", iupAttribGet(ih, "_IUPQT_FS_BORDER"));

      widget->setWindowState(widget->windowState() & ~Qt::WindowFullScreen);

      if (iupAttribGetInt(ih, "_IUPQT_FS_WIDTH") > 0)
      {
        ih->currentwidth = iupAttribGetInt(ih, "_IUPQT_FS_WIDTH");
        ih->currentheight = iupAttribGetInt(ih, "_IUPQT_FS_HEIGHT");
        iupAttribSetInt(ih, "_IUPQT_SIZED_WIDTH", ih->currentwidth);
        iupAttribSetInt(ih, "_IUPQT_SIZED_HEIGHT", ih->currentheight);
      }

      /* Clean up */
      iupAttribSet(ih, "_IUPQT_FS_MAXBOX", nullptr);
      iupAttribSet(ih, "_IUPQT_FS_MINBOX", nullptr);
      iupAttribSet(ih, "_IUPQT_FS_MENUBOX", nullptr);
      iupAttribSet(ih, "_IUPQT_FS_TITLE", nullptr);
      iupAttribSet(ih, "_IUPQT_FS_RESIZE", nullptr);
      iupAttribSet(ih, "_IUPQT_FS_BORDER", nullptr);
      iupAttribSet(ih, "_IUPQT_FS_WIDTH", nullptr);
      iupAttribSet(ih, "_IUPQT_FS_HEIGHT", nullptr);
    }
  }

  return 1;
}

static int qtDialogSetDialogHintAttrib(Ihandle* ih, const char* value)
{
  iupAttribSetStr(ih, "DIALOGHINT", value);
  if (ih->handle)
  {
    auto* dialog = reinterpret_cast<IupQtDialog*>(ih->handle);
    dialog->updateWindowFlags();
  }
  return 1;
}

static int qtDialogSetToolBoxAttrib(Ihandle* ih, const char* value)
{
  iupAttribSetStr(ih, "TOOLBOX", value);
  if (ih->handle)
  {
    auto* dialog = reinterpret_cast<IupQtDialog*>(ih->handle);
    dialog->updateWindowFlags();
  }
  return 1;
}

static int qtDialogSetHideTitleBarAttrib(Ihandle* ih, const char* value)
{
  iupAttribSetStr(ih, "HIDETITLEBAR", value);
  if (ih->handle)
  {
    auto* dialog = reinterpret_cast<IupQtDialog*>(ih->handle);
    dialog->updateWindowFlags();
  }
  return 1;
}

static char* qtDialogGetActiveWindowAttrib(Ihandle* ih)
{
  auto* widget = reinterpret_cast<QWidget*>(ih->handle);
  if (!widget)
    return nullptr;

  return iupStrReturnBoolean(widget->isActiveWindow());
}

static int qtDialogSetTopMostAttrib(Ihandle* ih, const char* value)
{
  iupAttribSetStr(ih, "TOPMOST", value);
  if (ih->handle)
  {
    auto* dialog = reinterpret_cast<IupQtDialog*>(ih->handle);
    dialog->updateWindowFlags();
  }
  return 1;
}

static int qtDialogSetBringFrontAttrib(Ihandle* ih, const char* value)
{
  if (iupStrBoolean(value))
  {
    auto* widget = reinterpret_cast<QWidget*>(ih->handle);
    if (widget)
    {
      widget->raise();
      widget->activateWindow();
    }
  }
  return 0;
}

static int qtDialogSetOpacityAttrib(Ihandle* ih, const char* value)
{
  auto* widget = reinterpret_cast<QWidget*>(ih->handle);
  if (!widget)
    return 0;

  int opacity;
  if (iupStrToInt(value, &opacity))
  {
    if (opacity < 0) opacity = 0;
    if (opacity > 255) opacity = 255;
    widget->setWindowOpacity(static_cast<qreal>(opacity) / 255.0);
    return 1;
  }
  return 0;
}

static int qtDialogSetIconAttrib(Ihandle* ih, const char* value)
{
  auto* widget = reinterpret_cast<QWidget*>(ih->handle);
  if (!widget)
    return 0;

  if (!value)
  {
    widget->setWindowIcon(QIcon());
  }
  else
  {
    auto* pixmap = static_cast<QPixmap*>(iupImageGetIcon(value));
    if (pixmap)
    {
      QIcon icon(*pixmap);
      widget->setWindowIcon(icon);
      return 1;
    }
  }

  return 0;
}

static int qtDialogSetBgColorAttrib(Ihandle* ih, const char* value)
{
  auto* widget = reinterpret_cast<QWidget*>(ih->handle);
  unsigned char r, g, b;
  if (!widget || !iupStrToRGB(value, &r, &g, &b))
    return 0;

  QPalette palette = widget->palette();
  if (iupClassObjectIsGlobalDefaultColor(ih, "BGCOLOR", value))
    iupqtPaletteUnsetRole(palette, QPalette::Window);
  else
    palette.setColor(QPalette::Window, QColor(r, g, b));
  widget->setPalette(palette);
  widget->setAutoFillBackground(true);
  return 1;
}

static int qtDialogSetBackgroundAttrib(Ihandle* ih, const char* value)
{
  auto* widget = reinterpret_cast<QWidget*>(ih->handle);
  if (!widget)
    return 0;

  unsigned char r, g, b;
  if (iupStrToRGB(value, &r, &g, &b))
  {
    QPalette palette = widget->palette();
    if (iupClassObjectIsGlobalDefaultColor(ih, "BACKGROUND", value))
      iupqtPaletteUnsetRole(palette, QPalette::Window);
    else
      palette.setColor(QPalette::Window, QColor(r, g, b));
    widget->setPalette(palette);
    widget->setAutoFillBackground(true);
    iupAttribSet(ih, "_IUPQT_BACKGROUND_IMAGE", nullptr);
    return 1;
  }
  else
  {
    auto* pixmap = static_cast<QPixmap*>(iupImageGetImage(value, ih, 0, nullptr));
    if (pixmap)
    {
      QPalette palette = widget->palette();
      iupAttribSet(ih, "_IUPQT_BACKGROUND_IMAGE", reinterpret_cast<char*>(pixmap));

      if (iupAttribGetBoolean(ih, "BACKIMAGEZOOM"))
      {
        QPixmap scaled = pixmap->scaled(widget->size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        palette.setBrush(QPalette::Window, QBrush(scaled));
      }
      else
        palette.setBrush(QPalette::Window, QBrush(*pixmap));

      widget->setPalette(palette);
      widget->setAutoFillBackground(true);
      return 1;
    }
  }

  return 0;
}

static int qtDialogSetShapeImageAttrib(Ihandle* ih, const char* value)
{
  auto* widget = reinterpret_cast<QWidget*>(ih->handle);
  if (!widget)
    return 0;

  if (!value)
  {
    widget->clearMask();
    return 1;
  }

  auto* pixmap = static_cast<QPixmap*>(iupImageGetImage(value, ih, 0, nullptr));
  if (pixmap)
  {
    widget->setMask(pixmap->mask());
    return 1;
  }

  return 0;
}

static int qtDialogSetOpacityImageAttrib(Ihandle* ih, const char* value)
{
  auto* dialog = dynamic_cast<IupQtDialog*>(reinterpret_cast<QWidget*>(ih->handle));
  if (!dialog)
    return 0;

  if (!value)
  {
    dialog->opacity_image = QPixmap();
    dialog->setAttribute(Qt::WA_TranslucentBackground, false);
    dialog->update();
    return 0;
  }

  auto* pixmap = static_cast<QPixmap*>(iupImageGetImage(value, ih, 0, nullptr));
  if (!pixmap)
    return 0;

  dialog->opacity_image = *pixmap;
  dialog->setAttribute(Qt::WA_TranslucentBackground);
  dialog->update();

  return 1;
}

static char* qtDialogGetMaximizedAttrib(Ihandle* ih)
{
  auto* widget = reinterpret_cast<QWidget*>(ih->handle);
  if (!widget)
    return nullptr;

  return iupStrReturnBoolean(widget->isMaximized());
}

static char* qtDialogGetMinimizedAttrib(Ihandle* ih)
{
  auto* widget = reinterpret_cast<QWidget*>(ih->handle);
  if (!widget)
    return nullptr;

  return iupStrReturnBoolean(widget->isMinimized());
}

/****************************************************************************
 * Dialog Methods
 ****************************************************************************/

static void qtDialogSetChildrenPositionMethod(Ihandle* ih, int x, int y)
{
  if (ih->firstchild)
  {
    char* offset = iupAttribGet(ih, "CHILDOFFSET");

    /* Native container, position is reset */
    x = 0;
    y = 0;

    if (offset) iupStrToIntInt(offset, &x, &y, 'x');

    iupBaseSetPosition(ih->firstchild, x, y);
  }
}

static void* qtDialogGetInnerNativeContainerHandleMethod(Ihandle* ih, Ihandle* child)
{
  (void)child;
  auto* main_window = reinterpret_cast<QMainWindow*>(ih->handle);
  if (main_window)
    return reinterpret_cast<void*>(main_window->centralWidget());
  return nullptr;
}

extern "C" int qtDialogMapMethod(Ihandle* ih)
{
  auto* dialog = new IupQtDialog(ih);

  ih->handle = reinterpret_cast<InativeHandle*>(dialog);

  if (iupAttribGetBoolean(ih, "CUSTOMFRAME"))
  {
    dialog->setWindowFlags(dialog->windowFlags() | Qt::FramelessWindowHint);
    iupDialogCustomFrameSimulateCheckCallbacks(ih);
  }

  QWidget* central = iupqtNativeContainerNew(0);
  dialog->setCentralWidget(central);

  const char* title = iupAttribGetStr(ih, "TITLE");
  if (title)
    dialog->setWindowTitle(QString::fromUtf8(title));

  if (ih->data->menu && !ih->data->menu->handle)
  {
    ih->data->menu->parent = ih;

    IupMap(ih->data->menu);
  }

  if (IupGetCallback(ih, "DROPFILES_CB"))
    iupAttribSet(ih, "DROPFILESTARGET", "YES");

  InativeHandle* parent = iupDialogGetNativeParent(ih);
  if (parent)
    iupdrvDialogSetParent(ih, parent);

  qtDialogSetMinMax(ih, 1, 1, 65535, 65535);

  /* the ARGB visual has to be requested before the native window exists */
  if (iupAttribGet(ih, "OPACITYIMAGE"))
    dialog->setAttribute(Qt::WA_TranslucentBackground);

  /* Ignore VISIBLE before mapping */
  iupAttribSet(ih, "VISIBLE", nullptr);

  return IUP_NOERROR;
}

extern "C" void qtDialogUnMapMethod(Ihandle* ih)
{
  auto* widget = reinterpret_cast<QWidget*>(ih->handle);

  if (widget)
  {
    if (ih->data->menu)
    {
      ih->data->menu->handle = nullptr;
      IupDestroy(ih->data->menu);
      ih->data->menu = nullptr;
    }

    iupAttribSet(ih, "_IUPQT_FIRST_SHOW_DONE", nullptr);
    qtDialogDisconnectParent(ih);

    /* Qt will handle widget deletion */
    delete widget;
    ih->handle = nullptr;
  }
}

extern "C" void qtDialogLayoutUpdateMethod(Ihandle* ih)
{
  int border, caption, menu;
  int width, height;

  auto* widget = reinterpret_cast<QWidget*>(ih->handle);

  if (ih->data->ignore_resize ||
      iupAttribGet(ih, "_IUPQT_FS_STYLE"))
  {
    return;
  }

  ih->data->ignore_resize = 1;

  iupdrvDialogGetDecoration(ih, &border, &caption, &menu);

  width = ih->currentwidth - 2*border;
  height = ih->currentheight - 2*border - caption;

  if (width <= 0) width = 1;
  if (height <= 0) height = 1;

  if (widget && !(widget->windowState() & (Qt::WindowMaximized | Qt::WindowFullScreen)) &&
      (ih->currentwidth != iupAttribGetInt(ih, "_IUPQT_SIZED_WIDTH") || ih->currentheight != iupAttribGetInt(ih, "_IUPQT_SIZED_HEIGHT")))
  {
    widget->resize(width, height);
    iupAttribSetInt(ih, "_IUPQT_SIZED_WIDTH", ih->currentwidth);
    iupAttribSetInt(ih, "_IUPQT_SIZED_HEIGHT", ih->currentheight);
  }

  if (!iupAttribGetBoolean(ih, "RESIZE"))
  {
    qtDialogSetMinMax(ih, ih->currentwidth, ih->currentheight,
                      ih->currentwidth, ih->currentheight);
  }

  ih->data->ignore_resize = 0;
}

static int qtDialogSetBackImageZoomAttrib(Ihandle* ih, const char* value)
{
  (void)value;
  char* background = iupAttribGet(ih, "BACKGROUND");
  if (background)
    qtDialogSetBackgroundAttrib(ih, background);
  return 1;
}

extern "C" IUP_SDK_API void iupdrvDialogInitClass(Iclass* ic)
{
  /* Driver Dependent Class methods */
  ic->Map = qtDialogMapMethod;
  ic->UnMap = qtDialogUnMapMethod;
  ic->LayoutUpdate = qtDialogLayoutUpdateMethod;
  ic->GetInnerNativeContainerHandle = qtDialogGetInnerNativeContainerHandleMethod;
  ic->SetChildrenPosition = qtDialogSetChildrenPositionMethod;

  /* Base Container */
  iupClassRegisterAttribute(ic, "CLIENTSIZE", qtDialogGetClientSizeAttrib, iupDialogSetClientSizeAttrib, nullptr, nullptr, IUPAF_NOT_MAPPED | IUPAF_NO_SAVE | IUPAF_NO_DEFAULTVALUE | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CLIENTOFFSET", qtDialogGetClientOffsetAttrib, nullptr, nullptr, nullptr, IUPAF_NOT_MAPPED | IUPAF_NO_DEFAULTVALUE | IUPAF_READONLY | IUPAF_NO_INHERIT);

  /* IupDialog */
  iupClassRegisterAttribute(ic, "BGCOLOR", nullptr, qtDialogSetBgColorAttrib, "DLGBGCOLOR", nullptr, IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "BACKGROUND", nullptr, qtDialogSetBackgroundAttrib, IUPAF_SAMEASSYSTEM, "DLGBGCOLOR", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "BACKIMAGEZOOM", nullptr, qtDialogSetBackImageZoomAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ICON", nullptr, qtDialogSetIconAttrib, nullptr, nullptr, IUPAF_IHANDLENAME|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FULLSCREEN", nullptr, qtDialogSetFullScreenAttrib, nullptr, nullptr, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "MINSIZE", nullptr, qtDialogSetMinSizeAttrib, IUPAF_SAMEASSYSTEM, "1x1", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "RESIZEINC", nullptr, qtDialogSetResizeIncAttrib, nullptr, nullptr, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "MAXSIZE", nullptr, qtDialogSetMaxSizeAttrib, IUPAF_SAMEASSYSTEM, "65535x65535", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TITLE", nullptr, qtDialogSetTitleAttrib, nullptr, nullptr, IUPAF_NO_DEFAULTVALUE|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "RESIZE", nullptr, qtDialogSetResizeAttrib, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "BORDER", nullptr, qtDialogSetBorderAttrib, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "MINBOX", nullptr, qtDialogSetMinBoxAttrib, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "MAXBOX", nullptr, qtDialogSetMaxBoxAttrib, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "MENUBOX", nullptr, qtDialogSetMenuBoxAttrib, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NO_INHERIT);

  /* IupDialog Windows and GTK Only */
  iupClassRegisterAttribute(ic, "ACTIVEWINDOW", qtDialogGetActiveWindowAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TOPMOST", nullptr, qtDialogSetTopMostAttrib, nullptr, nullptr, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "DIALOGHINT", nullptr, qtDialogSetDialogHintAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "OPACITY", nullptr, qtDialogSetOpacityAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "OPACITYIMAGE", nullptr, qtDialogSetOpacityImageAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SHAPEIMAGE", nullptr, qtDialogSetShapeImageAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "BRINGFRONT", nullptr, qtDialogSetBringFrontAttrib, nullptr, nullptr, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "HIDETITLEBAR", nullptr, qtDialogSetHideTitleBarAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "IGNORELASTFOCUS", nullptr, nullptr, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "MAXIMIZED", qtDialogGetMaximizedAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "MINIMIZED", qtDialogGetMinimizedAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY|IUPAF_NO_INHERIT);

  /* Native Window Handle (platform-specific: XWINDOW, WL_SURFACE, HWND, NSVIEW) */
  iupClassRegisterAttribute(ic, iupqtGetNativeWindowHandleName(), iupqtGetNativeWindowHandleAttrib, nullptr, nullptr, nullptr, IUPAF_NO_STRING|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "COMPOSITED", nullptr, nullptr, nullptr, nullptr, IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TOOLBOX", nullptr, qtDialogSetToolBoxAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);
#ifdef IUP_QT_HAS_X11_APP
  iupClassRegisterAttribute(ic, "TASKBARBUTTON", nullptr, qtDialogSetTaskBarButtonAttrib, IUPAF_SAMEASSYSTEM, nullptr, IUPAF_NO_INHERIT);
#else
  iupClassRegisterAttribute(ic, "TASKBARBUTTON", nullptr, nullptr, nullptr, nullptr, IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
#endif
  iupClassRegisterAttribute(ic, "HELPBUTTON", nullptr, nullptr, nullptr, nullptr, IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SHOWNOACTIVATE", nullptr, nullptr, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CUSTOMFRAME", nullptr, nullptr, IUPAF_SAMEASSYSTEM, nullptr, IUPAF_NO_INHERIT);

  /* Not Supported */
  iupClassRegisterAttribute(ic, "SAVEUNDER", nullptr, nullptr, nullptr, nullptr, IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CONTROL", nullptr, nullptr, nullptr, nullptr, IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
}
