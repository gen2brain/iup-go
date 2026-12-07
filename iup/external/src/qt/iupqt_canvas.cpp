/** \file
 * \brief Canvas Control - Qt Implementation
 *
 * See Copyright Notice in "iup.h"
 */

#include <QWidget>
#include <QWindow>
#include <QPainter>
#include <QScrollBar>
#include <QTimer>
#include <QHBoxLayout>
#include <QWheelEvent>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QVarLengthArray>
#include <QGesture>

extern "C" {
#include "iup.h"
#include "iupcbs.h"
#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_drv.h"
#include "iup_canvas.h"
#include "iup_key.h"
}

#include "iupqt_drv.h"

#if QT_VERSION >= QT_VERSION_CHECK(6, 2, 0) && !defined(Q_OS_WIN) && !defined(Q_OS_MACOS) && !defined(Q_OS_HAIKU)
  #include <QtGui/qguiapplication_platform.h>
  #define IUP_QT_HAS_X11_APP 1
#endif

#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0) && !defined(Q_OS_WIN) && !defined(Q_OS_MACOS) && !defined(Q_OS_HAIKU)
  #define IUP_QT_HAS_WAYLAND_POINTER 1
  extern "C" {
  #include "iupunix_wlpointer.h"
  }
#endif

#ifdef IUP_QT_HAS_X11_APP
#ifdef IUPX11_USE_DLOPEN
extern "C" {
#include "iupunix_x11.h"
}
#else
#include <X11/Xlib.h>
#endif

static Window qt_confine_window = 0;

static Display* qtCanvasX11Display(void)
{
  if (QGuiApplication::platformName() != QLatin1String("xcb"))
    return nullptr;

  auto* x11_app = qGuiApp->nativeInterface<QNativeInterface::QX11Application>();
  Display* xdisplay = x11_app ? x11_app->display() : nullptr;

#ifdef IUPX11_USE_DLOPEN
  if (xdisplay && (!iupX11Open() || !XGrabPointer || !XUngrabPointer || !XCreateWindow || !XMapWindow || !XDestroyWindow || !XWarpPointer || !XSync))
    return nullptr;
#endif
  return xdisplay;
}

static void qtCanvasX11Sync(void)
{
  Display* xdisplay = qtCanvasX11Display();
  if (xdisplay)
    XSync(xdisplay, 0);
}

static void qtCanvasX11WarpCenter(QWidget* widget)
{
  Display* xdisplay = qtCanvasX11Display();
  QWidget* top = widget->window();
  qreal ratio = widget->devicePixelRatioF();
  QPoint center = widget->mapTo(top, QPoint(widget->width() / 2, widget->height() / 2));

  if (xdisplay)
    XWarpPointer(xdisplay, None, (Window)top->winId(), 0, 0, 0, 0, (int)(center.x() * ratio), (int)(center.y() * ratio));
}
#endif

static void qtCanvasRelMotion(Ihandle* ih, double dx, double dy)
{
  IFndds cb = (IFndds)IupGetCallback(ih, "RELMOTION_CB");
  if (cb)
  {
    char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
    iupqtButtonKeySetStatus(QGuiApplication::keyboardModifiers(), QGuiApplication::mouseButtons(), 0, status, 0);
    if (cb(ih, dx, dy, status) == IUP_CLOSE)
      IupExitLoop();
  }
}

static bool qtCanvasLockMotion(QWidget* widget, QMouseEvent* event, Ihandle* ih)
{
#ifdef IUP_QT_HAS_X11_APP
  if (!iupStrEqual(iupAttribGet(ih, "_IUPQT_PGRAB_X11"), "LOCK"))
    return false;

  QPointF pos = event->position();
  double dx = pos.x() - widget->width() / 2, dy = pos.y() - widget->height() / 2;
  if (dx != 0 || dy != 0)
  {
    qtCanvasRelMotion(ih, dx, dy);
    if (iupObjectCheck(ih) && iupAttribGet(ih, "_IUPQT_PGRAB_X11"))
      qtCanvasX11WarpCenter(widget);
  }
  return true;
#else
  (void)widget;
  (void)event;
  (void)ih;
  return false;
#endif
}


/****************************************************************************
 * Custom Canvas Widget Class
 ****************************************************************************/

class IupQtCanvas : public QWidget
{
public:
  Ihandle* ih;

  IupQtCanvas(QWidget* parent = nullptr) : QWidget(parent), ih(nullptr)
  {
    setMouseTracking(true);

    setFocusPolicy(Qt::StrongFocus);

    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    setAcceptDrops(true);

    setAttribute(Qt::WA_OpaquePaintEvent, true);

    setAttribute(Qt::WA_AcceptTouchEvents, true);
    setAttribute(Qt::WA_InputMethodEnabled, true);

    grabGesture(Qt::PinchGesture);
    grabGesture(Qt::PanGesture);
    grabGesture(Qt::SwipeGesture);
    grabGesture(Qt::TapGesture);
    grabGesture(Qt::TapAndHoldGesture);
  }

  static int gestureState(Qt::GestureState s)
  {
    switch (s)
    {
      case Qt::GestureStarted:  return IUP_GESTURE_BEGIN;
      case Qt::GestureUpdated:  return IUP_GESTURE_CHANGED;
      case Qt::GestureFinished: return IUP_GESTURE_END;
      default:                  return IUP_GESTURE_CANCEL;
    }
  }

  void fireGesture(int gesture, int state, const QPointF& global_pt, double v1, double v2)
  {
    auto cb = reinterpret_cast<IFniiiidd>(IupGetCallback(ih, "GESTURE_CB"));
    if (!cb)
      return;
    QPoint local = mapFromGlobal(global_pt.toPoint());
    if (cb(ih, gesture, state, local.x(), local.y(), v1, v2) == IUP_CLOSE)
      IupExitLoop();
  }

  void handleGestureEvent(QGestureEvent* ge)
  {
    if (QGesture* g = ge->gesture(Qt::PinchGesture))
    {
      auto* p = static_cast<QPinchGesture*>(g);
      int st = gestureState(p->state());
      fireGesture(IUP_GESTURE_PINCH, st, p->centerPoint(), p->totalScaleFactor(), 0.0);
      fireGesture(IUP_GESTURE_ROTATE, st, p->centerPoint(), p->totalRotationAngle(), 0.0);
    }
    if (QGesture* g = ge->gesture(Qt::PanGesture))
    {
      auto* p = static_cast<QPanGesture*>(g);
      QPointF off = p->offset();
      fireGesture(IUP_GESTURE_PAN, gestureState(p->state()), p->hotSpot(), off.x(), off.y());
    }
    if (QGesture* g = ge->gesture(Qt::SwipeGesture))
    {
      auto* p = static_cast<QSwipeGesture*>(g);
      if (p->state() == Qt::GestureFinished)
      {
        int dir;
        if (p->horizontalDirection() == QSwipeGesture::Left)       dir = IUP_GESTURE_SWIPE_LEFT;
        else if (p->horizontalDirection() == QSwipeGesture::Right) dir = IUP_GESTURE_SWIPE_RIGHT;
        else if (p->verticalDirection() == QSwipeGesture::Up)      dir = IUP_GESTURE_SWIPE_UP;
        else                                                       dir = IUP_GESTURE_SWIPE_DOWN;
        fireGesture(IUP_GESTURE_SWIPE, IUP_GESTURE_END, p->hotSpot(), dir, 0.0);
      }
    }
    if (QGesture* g = ge->gesture(Qt::TapGesture))
    {
      if (g->state() == Qt::GestureFinished)
        fireGesture(IUP_GESTURE_TAP, IUP_GESTURE_END, g->hotSpot(), 1.0, 0.0);
    }
    if (QGesture* g = ge->gesture(Qt::TapAndHoldGesture))
    {
      if (g->state() == Qt::GestureFinished)
        fireGesture(IUP_GESTURE_LONGPRESS, IUP_GESTURE_END, g->hotSpot(), 0.0, 0.0);
    }
  }

  QPaintEngine* paintEngine() const override
  {
    if (ih && iupAttribGet(ih, "_IUP_GLCONTROLDATA"))
    {
      /* GL canvases render through EGL; a null paint engine keeps Qt from painting them */
      return nullptr;
    }
    return QWidget::paintEngine();
  }

protected:
  void paintEvent(QPaintEvent* event) override
  {
    if (!ih)
      return;

    if (iupAttribGet(ih, "_IUP_GLCONTROLDATA"))
    {
      IFn cb = static_cast<IFn>(IupGetCallback(ih, "ACTION"));

      if (iupAttribGet(ih, "_IUPGL_COMPOSITE"))
      {
        if (!iupAttribGet(ih, "_IUPGL_COMPOSITE_FRESH"))
        {
          iupAttribSet(ih, "_IUPGL_IN_DRAW", "1");
          if (cb && !(ih->data->inside_resize))
            cb(ih);
          iupAttribSet(ih, "_IUPGL_IN_DRAW", nullptr);
        }
        iupAttribSet(ih, "_IUPGL_COMPOSITE_FRESH", nullptr);

        auto* px = reinterpret_cast<unsigned char*>(iupAttribGet(ih, "_IUPGL_COMPOSITE_PIXELS"));
        int pw = iupAttribGetInt(ih, "_IUPGL_COMPOSITE_W");
        int ph = iupAttribGetInt(ih, "_IUPGL_COMPOSITE_H");
        if (px && pw > 0 && ph > 0)
        {
          QImage img(px, pw, ph, pw * 4, QImage::Format_ARGB32);
          QPainter painter(this);
          painter.drawImage(this->rect(), img);
        }
        event->accept();
        return;
      }

      if (cb && !(ih->data->inside_resize))
      {
        iupAttribSetStrf(ih, "CLIPRECT", "%d %d %d %d",
                         event->rect().left(), event->rect().top(),
                         event->rect().right(), event->rect().bottom());
        cb(ih);
        iupAttribSet(ih, "CLIPRECT", nullptr);
      }
      event->accept();
      return;
    }

    auto* buffer = reinterpret_cast<QPixmap*>(iupAttribGet(ih, "_IUPQT_CANVAS_BUFFER"));
    if (buffer && !buffer->isNull() && iupqtCanvasBufferMatches(buffer, this) && !iupAttribGet(ih, "_IUPQT_UPDATERECT"))
    {
      QPainter painter(this);
      painter.drawPixmap(0, 0, *buffer);
      /* a buffer left by SCROLL_CB is shown as is; ACTION would redraw at 0,0 over the scrolled content */
      event->accept();
      return;
    }

    IFn cb = static_cast<IFn>(IupGetCallback(ih, "ACTION"));
    iupAttribSet(ih, "_IUPQT_UPDATERECT", nullptr);
    if (cb && !(ih->data->inside_resize))
    {
      iupAttribSetStrf(ih, "CLIPRECT", "%d %d %d %d",
                       event->rect().left(), event->rect().top(),
                       event->rect().right(), event->rect().bottom());

      cb(ih);

      iupAttribSet(ih, "CLIPRECT", nullptr);

      buffer = reinterpret_cast<QPixmap*>(iupAttribGet(ih, "_IUPQT_CANVAS_BUFFER"));
      if (buffer && !buffer->isNull())
      {
        QPainter painter(this);
        painter.drawPixmap(0, 0, *buffer);
      }
    }
    else
    {
      QPainter painter(this);
      unsigned char r = 255, g = 255, b = 255;
      char* bgcolor = iupAttribGet(ih, "BGCOLOR");
      if (!bgcolor || !iupStrToRGB(bgcolor, &r, &g, &b))
        iupStrToRGB(iupBaseNativeParentGetBgColor(ih), &r, &g, &b);
      painter.fillRect(rect(), QColor(r, g, b));
    }

    event->accept();
  }

  void resizeEvent(QResizeEvent* event) override
  {
    QWidget::resizeEvent(event);

    if (!ih)
      return;

    /* Qt6 sends 0x0 resize events during window setup; they would collapse the EGL window to 1x1 */
    if (width() <= 0 || height() <= 0)
      return;

    auto cb = reinterpret_cast<IFnii>(IupGetCallback(ih, "RESIZE_CB"));
    if (cb && !ih->data->inside_resize)
    {
      ih->data->inside_resize = 1;
      cb(ih, width(), height());
      ih->data->inside_resize = 0;
    }

    update();
  }

  void mousePressEvent(QMouseEvent* event) override
  {
    if (ih)
      iupqtMouseButtonEvent(this, event, ih);
    QWidget::mousePressEvent(event);
  }

  void mouseReleaseEvent(QMouseEvent* event) override
  {
    if (ih)
      iupqtMouseButtonEvent(this, event, ih);
    QWidget::mouseReleaseEvent(event);
  }

  void mouseMoveEvent(QMouseEvent* event) override
  {
    if (ih && qtCanvasLockMotion(this, event, ih))
      return;
    if (ih)
      iupqtMouseMoveEvent(this, event, ih);
    QWidget::mouseMoveEvent(event);
  }

  void wheelAxis(bool horizontal, float delta, int x, int y, Qt::KeyboardModifiers modifiers)
  {
    auto cb = reinterpret_cast<IFnfiis>(IupGetCallback(ih, horizontal ? "HWHEEL_CB" : "WHEEL_CB"));
    if (cb)
    {
      char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
      iupqtButtonKeySetStatus(modifiers, Qt::NoButton, 0, status, 0);
      cb(ih, delta, x, y, status);
      return;
    }

    int op;
    if (!horizontal)
    {
      double posy = ih->data->posy;
      posy -= delta * iupAttribGetDouble(ih, "DY") / 10.0;
      IupSetDouble(ih, "POSY", posy);
      op = delta > 0 ? IUP_SBUP : IUP_SBDN;
    }
    else
    {
      double posx = ih->data->posx;
      posx -= delta * iupAttribGetDouble(ih, "DX") / 10.0;
      IupSetDouble(ih, "POSX", posx);
      op = delta > 0 ? IUP_SBLEFT : IUP_SBRIGHT;
    }

    auto scb = reinterpret_cast<IFniff>(IupGetCallback(ih, "SCROLL_CB"));
    if (scb)
      scb(ih, op, static_cast<float>(ih->data->posx), static_cast<float>(ih->data->posy));
  }

  void wheelEvent(QWheelEvent* event) override
  {
    if (!ih)
      return;

    if (iupAttribGetBoolean(ih, "WHEELDROPFOCUS"))
    {
      Ihandle* ih_focus = IupGetFocus();
      if (iupObjectCheck(ih_focus))
        iupAttribSetClassObject(ih_focus, "SHOWDROPDOWN", "NO");
    }

    QPoint angle = event->angleDelta();
    int x = event->position().x();
    int y = event->position().y();

    if (angle.y() != 0)
      wheelAxis(false, angle.y() / 120.0f, x, y, event->modifiers());
    if (angle.x() != 0 && iupObjectCheck(ih))
      wheelAxis(true, angle.x() / 120.0f, x, y, event->modifiers());

    event->accept();
  }

  void keyPressEvent(QKeyEvent* event) override
  {
    if (ih && iupqtKeyPressEvent(this, event, ih))
    {
      event->accept();
      return;
    }
    QWidget::keyPressEvent(event);
  }

  void keyReleaseEvent(QKeyEvent* event) override
  {
    if (ih && iupqtKeyReleaseEvent(this, event, ih))
    {
      event->accept();
      return;
    }
    QWidget::keyReleaseEvent(event);
  }

  void inputMethodEvent(QInputMethodEvent* event) override
  {
    if (ih && !event->commitString().isEmpty() && IupGetCallback(ih, "TEXTINPUT_CB"))
    {
      if (iupKeyCallTextInputCb(ih, event->commitString().toUtf8().constData()) == IUP_IGNORE)
      {
        event->accept();
        return;
      }
    }
    QWidget::inputMethodEvent(event);
  }

  void focusInEvent(QFocusEvent* event) override
  {
    if (ih)
      iupqtFocusInOutEvent(this, event, ih);
    QWidget::focusInEvent(event);
  }

  void focusOutEvent(QFocusEvent* event) override
  {
    if (ih)
      iupqtFocusInOutEvent(this, event, ih);
    QWidget::focusOutEvent(event);
  }

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
  void enterEvent(QEnterEvent* event) override
#else
  void enterEvent(QEvent* event) override
#endif
  {
    if (ih)
      iupqtEnterLeaveEvent(this, event, ih);
    QWidget::enterEvent(event);
  }

  void leaveEvent(QEvent* event) override
  {
    if (ih)
      iupqtEnterLeaveEvent(this, event, ih);
    QWidget::leaveEvent(event);
  }

  bool event(QEvent* event) override
  {
    if (!ih)
      return QWidget::event(event);

    if (event->type() == QEvent::ShortcutOverride && iupCanvasKeyboardGrabActive(ih))
    {
      event->accept();
      return true;
    }

    if (event->type() == QEvent::TouchBegin ||
        event->type() == QEvent::TouchUpdate ||
        event->type() == QEvent::TouchEnd)
    {
      auto single_cb = reinterpret_cast<IFniiis>(IupGetCallback(ih, "TOUCH_CB"));
      auto multi_cb = reinterpret_cast<IFniIIII>(IupGetCallback(ih, "MULTITOUCH_CB"));
      if (single_cb || multi_cb)
      {
        auto* touchEvent = static_cast<QTouchEvent*>(event);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        const QList<QEventPoint>& points = touchEvent->points();
#else
        QList<QTouchEvent::TouchPoint> points = touchEvent->touchPoints();
#endif
        int count = points.size();
        if (count > 0)
        {
          QVarLengthArray<int> ids(count), xs(count), ys(count), states(count);

          for (int i = 0; i < count; i++)
          {
            const auto& tp = points[i];
            int id = tp.id();
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
            int x = static_cast<int>(tp.position().x());
            int y = static_cast<int>(tp.position().y());
            bool down = (tp.state() == QEventPoint::Pressed);
            bool up = (tp.state() == QEventPoint::Released);
#else
            int x = static_cast<int>(tp.pos().x());
            int y = static_cast<int>(tp.pos().y());
            bool down = (tp.state() == Qt::TouchPointPressed);
            bool up = (tp.state() == Qt::TouchPointReleased);
#endif
            ids[i] = id;
            xs[i] = x;
            ys[i] = y;
            states[i] = down ? 'D' : (up ? 'U' : 'M');

            if (single_cb)
            {
              const char* str;
              if (i == 0)
                str = down ? "DOWN-PRIMARY" : (up ? "UP-PRIMARY" : "MOVE-PRIMARY");
              else
                str = down ? "DOWN" : (up ? "UP" : "MOVE");
              if (single_cb(ih, id, x, y, const_cast<char*>(str)) == IUP_CLOSE)
                IupExitLoop();
            }
          }

          if (multi_cb)
          {
            if (multi_cb(ih, count, ids.data(), xs.data(), ys.data(), states.data()) == IUP_CLOSE)
              IupExitLoop();
          }

          event->accept();
          return true;
        }
      }
    }

    if (event->type() == QEvent::Gesture)
    {
      if (IupGetCallback(ih, "GESTURE_CB"))
      {
        handleGestureEvent(static_cast<QGestureEvent*>(event));
        event->accept();
        return true;
      }
    }

    if (event->type() == QEvent::HoverMove || event->type() == QEvent::HoverEnter)
    {
      if (iupAttribGetBoolean(ih, "HTTRANSPARENT"))
      {
        event->ignore();
        return false;
      }
    }

    return QWidget::event(event);
  }
};

/****************************************************************************
 * Canvas Container Structure
 ****************************************************************************/

struct IupQtCanvasContainer
{
  QWidget* container;
  IupQtCanvas* canvas;
  QScrollBar* sb_horiz;
  QScrollBar* sb_vert;
};

/****************************************************************************
 * Get Canvas Container
 ****************************************************************************/

static IupQtCanvasContainer* qtCanvasGetContainer(Ihandle* ih)
{
  return reinterpret_cast<IupQtCanvasContainer*>(iupAttribGet(ih, "_IUPQT_CANVAS_CONTAINER"));
}

IUP_DRV_API QWidget* iupqtCanvasGetWidget(Ihandle* ih)
{
  IupQtCanvasContainer* container = qtCanvasGetContainer(ih);
  if (container)
    return container->canvas;
  return nullptr;
}

/****************************************************************************
 * Scrollbar Callbacks
 ****************************************************************************/

static void qtCanvasScrollCallback(Ihandle* ih, QScrollBar* scrollbar, int orientation, int op)
{
  auto cb = reinterpret_cast<IFniff>(IupGetCallback(ih, "SCROLL_CB"));
  if (cb)
  {
    auto posx = static_cast<float>(ih->data->posx);
    auto posy = static_cast<float>(ih->data->posy);

    cb(ih, op, posx, posy);
  }
  else
  {
    IFn action_cb = static_cast<IFn>(IupGetCallback(ih, "ACTION"));
    if (action_cb)
      iupdrvRedrawNow(ih);
  }
}

static int qtCanvasSliderActionToIup(int action, int is_vert)
{
  switch (action)
  {
    case QAbstractSlider::SliderSingleStepAdd: return is_vert ? IUP_SBDN : IUP_SBRIGHT;
    case QAbstractSlider::SliderSingleStepSub: return is_vert ? IUP_SBUP : IUP_SBLEFT;
    case QAbstractSlider::SliderPageStepAdd:   return is_vert ? IUP_SBPGDN : IUP_SBPGRIGHT;
    case QAbstractSlider::SliderPageStepSub:   return is_vert ? IUP_SBPGUP : IUP_SBPGLEFT;
    default:                                   return is_vert ? IUP_SBPOSV : IUP_SBPOSH;
  }
}

static void qtCanvasProcessScroll(Ihandle* ih, QScrollBar* scrollbar, int orientation)
{
  if (!ih || !scrollbar)
    return;

  double xmin, xmax, ymin, ymax, dx, dy;
  double* pos_ptr, line_val;
  int op = IUP_SBPOSH;  /* default */
  int is_vert = (orientation == Qt::Vertical);

  xmin = iupAttribGetDouble(ih, "XMIN");
  xmax = iupAttribGetDouble(ih, "XMAX");
  ymin = iupAttribGetDouble(ih, "YMIN");
  ymax = iupAttribGetDouble(ih, "YMAX");
  dx = iupAttribGetDouble(ih, "DX");
  dy = iupAttribGetDouble(ih, "DY");

  if (is_vert)
  {
    pos_ptr = &ih->data->posy;
    line_val = iupAttribGetDouble(ih, "LINEY");
    if (line_val == 0)
      line_val = dy / 10.0;
    op = IUP_SBPOSV;
  }
  else
  {
    pos_ptr = &ih->data->posx;
    line_val = iupAttribGetDouble(ih, "LINEX");
    if (line_val == 0)
      line_val = dx / 10.0;
    op = IUP_SBPOSH;
  }

  int scrollbar_val = scrollbar->value();
  int scrollbar_max = scrollbar->maximum();

  double range = is_vert ? (ymax - ymin - dy) : (xmax - xmin - dx);
  double min_val = is_vert ? ymin : xmin;

  if (scrollbar_max > 0)
  {
    *pos_ptr = min_val + (range * scrollbar_val / scrollbar_max);
  }
  else
  {
    *pos_ptr = min_val;
  }

  {
    const char* opname = is_vert ? "_IUPQT_SBOP_V" : "_IUPQT_SBOP_H";
    if (iupAttribGet(ih, opname))
    {
      op = iupAttribGetInt(ih, opname);
      iupAttribSet(ih, opname, nullptr);
    }
  }

  qtCanvasScrollCallback(ih, scrollbar, orientation, op);
}

/****************************************************************************
 * Scrollbar DX/DY Attributes
 ****************************************************************************/

static void qtCanvasUpdateScrollbarVisibility(Ihandle* ih, QScrollBar* sb, const char* hidden_attr)
{
  if (ih->data->inside_resize)
    QTimer::singleShot(0, sb, [ih, sb, hidden_attr]() { sb->setVisible(!iupAttribGetBoolean(ih, hidden_attr)); });
  else
    sb->setVisible(!iupAttribGetBoolean(ih, hidden_attr));
}

static int qtCanvasSetDXAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->sb & IUP_SB_HORIZ)
  {
    double dx;
    if (!iupStrToDoubleDef(value, &dx, 0.1))
      return 1;

    IupQtCanvasContainer* container_data = qtCanvasGetContainer(ih);
    if (container_data && container_data->sb_horiz)
    {
      double xmin = iupAttribGetDouble(ih, "XMIN");
      double xmax = iupAttribGetDouble(ih, "XMAX");
      double linex = iupAttribGetDouble(ih, "LINEX");
      if (linex == 0) linex = dx / 10.0;
      if (linex == 0) linex = 1;

      QScrollBar* sb = container_data->sb_horiz;

      if (dx >= (xmax - xmin))
      {
        if (iupAttribGetBoolean(ih, "XAUTOHIDE"))
        {
          iupAttribSet(ih, "SB_RESIZE", "YES");
          iupAttribSet(ih, "XHIDDEN", "YES");
          qtCanvasUpdateScrollbarVisibility(ih, sb, "XHIDDEN");
        }
        else
        {
          sb->setEnabled(false);
        }
        ih->data->posx = xmin;
      }
      else
      {
        iupAttribSet(ih, "XHIDDEN", "NO");
        qtCanvasUpdateScrollbarVisibility(ih, sb, "XHIDDEN");
        iupAttribSet(ih, "SB_RESIZE", "YES");
        sb->setEnabled(true);

        int range = static_cast<int>(xmax - xmin - dx);
        if (range < 0) range = 0;
        sb->setRange(0, range);
        sb->setPageStep(static_cast<int>(dx));
        sb->setSingleStep(static_cast<int>(linex));
      }
    }
  }
  return 1;
}

static int qtCanvasSetDYAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->sb & IUP_SB_VERT)
  {
    double dy;
    if (!iupStrToDoubleDef(value, &dy, 0.1))
      return 1;

    IupQtCanvasContainer* container_data = qtCanvasGetContainer(ih);
    if (container_data && container_data->sb_vert)
    {
      double ymin = iupAttribGetDouble(ih, "YMIN");
      double ymax = iupAttribGetDouble(ih, "YMAX");
      double liney = iupAttribGetDouble(ih, "LINEY");
      if (liney == 0) liney = dy / 10.0;
      if (liney == 0) liney = 1;

      QScrollBar* sb = container_data->sb_vert;

      if (dy >= (ymax - ymin))
      {
        if (iupAttribGetBoolean(ih, "YAUTOHIDE"))
        {
          iupAttribSet(ih, "SB_RESIZE", "YES");
          iupAttribSet(ih, "YHIDDEN", "YES");
          qtCanvasUpdateScrollbarVisibility(ih, sb, "YHIDDEN");
        }
        else
        {
          sb->setEnabled(false);
        }
        ih->data->posy = ymin;
      }
      else
      {
        iupAttribSet(ih, "YHIDDEN", "NO");
        qtCanvasUpdateScrollbarVisibility(ih, sb, "YHIDDEN");
        iupAttribSet(ih, "SB_RESIZE", "YES");
        sb->setEnabled(true);

        int range = static_cast<int>(ymax - ymin - dy);
        if (range < 0) range = 0;
        sb->setRange(0, range);
        sb->setPageStep(static_cast<int>(dy));
        sb->setSingleStep(static_cast<int>(liney));
      }
    }
  }
  return 1;
}

class IupQtCanvasChildArea : public QWidget
{
public:
  IupQtCanvas* canvas;

  IupQtCanvasChildArea() : QWidget(), canvas(nullptr) {}

protected:
  void wheelEvent(QWheelEvent* event) override
  {
    if (!canvas)
    {
      QWidget::wheelEvent(event);
      return;
    }

    QPointF pos = canvas->mapFrom(this, event->position().toPoint());
    QPointF global = event->globalPosition();
    QWheelEvent forwarded(pos, global, event->pixelDelta(), event->angleDelta(), event->buttons(),
                          event->modifiers(), event->phase(), event->inverted());
    QCoreApplication::sendEvent(canvas, &forwarded);
    event->setAccepted(forwarded.isAccepted());
  }
};

/****************************************************************************
 * Map Canvas to Native Control
 ****************************************************************************/

static int qtCanvasMapMethod(Ihandle* ih)
{
  auto* container_data = new IupQtCanvasContainer();

  /* the extra parent has no layout, so IUP children can be placed with move() */
  auto* child_area = new IupQtCanvasChildArea();
  QWidget* extra_parent = child_area;

  auto* container = new QWidget(extra_parent);
  container_data->container = container;

  auto* canvas = new IupQtCanvas();
  canvas->ih = ih;
  container_data->canvas = canvas;
  child_area->canvas = canvas;
  QWidget* canvas_widget = canvas;

  if (iupAttribGet(ih, "_IUP_GLCONTROLDATA") && !IupClassMatch(ih, "glbackgroundbox"))
  {
    /* Wayland: GL renders into a subsurface on the dialog's wl_surface, not a canvas-owned one */
    const char* windowing = IupGetGlobal("WINDOWING");
    if (!(windowing && strcmp(windowing, "WAYLAND") == 0))
    {
      canvas->setAttribute(Qt::WA_NativeWindow, true);
      canvas->setAttribute(Qt::WA_DontCreateNativeAncestors, true);
      canvas->setAttribute(Qt::WA_NoSystemBackground, true);
      canvas->setAttribute(Qt::WA_PaintOnScreen, true);
    }
    iupAttribSet(ih, "_IUPQT_CANVAS_WIDGET", reinterpret_cast<char*>(canvas_widget));
  }

  ih->data->sb = iupBaseGetScrollbar(ih);

  int has_sb = (ih->data->sb != IUP_SB_NONE);

  if (has_sb)
  {
    auto* vbox = new QVBoxLayout(container);
    vbox->setContentsMargins(0, 0, 0, 0);
    vbox->setSpacing(0);

    auto* hbox = new QHBoxLayout();
    hbox->setContentsMargins(0, 0, 0, 0);
    hbox->setSpacing(0);

    hbox->addWidget(canvas_widget);

    if (ih->data->sb & IUP_SB_VERT)
    {
      auto* sb_vert = new QScrollBar(Qt::Vertical);
      container_data->sb_vert = sb_vert;
      hbox->addWidget(sb_vert);

      QObject::connect(sb_vert, &QScrollBar::actionTriggered, [ih](int action) {
        iupAttribSetInt(ih, "_IUPQT_SBOP_V", qtCanvasSliderActionToIup(action, 1));
      });
      QObject::connect(sb_vert, &QScrollBar::valueChanged, [ih, sb_vert]() {
        qtCanvasProcessScroll(ih, sb_vert, Qt::Vertical);
      });
    }
    else
    {
      container_data->sb_vert = nullptr;
    }

    vbox->addLayout(hbox);

    if (ih->data->sb & IUP_SB_HORIZ)
    {
      auto* sb_horiz = new QScrollBar(Qt::Horizontal);
      container_data->sb_horiz = sb_horiz;
      vbox->addWidget(sb_horiz);

      QObject::connect(sb_horiz, &QScrollBar::actionTriggered, [ih](int action) {
        iupAttribSetInt(ih, "_IUPQT_SBOP_H", qtCanvasSliderActionToIup(action, 0));
      });
      QObject::connect(sb_horiz, &QScrollBar::valueChanged, [ih, sb_horiz]() {
        qtCanvasProcessScroll(ih, sb_horiz, Qt::Horizontal);
      });
    }
    else
    {
      container_data->sb_horiz = nullptr;
    }
  }
  else
  {
    auto* layout = new QHBoxLayout(container);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(canvas_widget);

    container_data->sb_horiz = nullptr;
    container_data->sb_vert = nullptr;
  }

  iupAttribSet(ih, "_IUPQT_CANVAS_CONTAINER", reinterpret_cast<char*>(container_data));

  ih->handle = reinterpret_cast<InativeHandle*>(container);
  iupAttribSet(ih, "_IUP_EXTRAPARENT", reinterpret_cast<char*>(extra_parent));

  if (IupGetCallback(ih, "DROPFILES_CB"))
    iupAttribSet(ih, "DROPFILESTARGET", "YES");

  iupqtAddToParent(ih);

  qtCanvasSetDXAttrib(ih, nullptr);
  qtCanvasSetDYAttrib(ih, nullptr);

  return IUP_NOERROR;
}

/****************************************************************************
 * Unmap Canvas
 ****************************************************************************/

static void qtCanvasLayoutUpdateMethod(Ihandle* ih)
{
  iupdrvBaseLayoutUpdateMethod(ih);

  auto* container = reinterpret_cast<QWidget*>(ih->handle);
  if (container)
  {
    container->move(0, 0);
    container->resize(ih->currentwidth, ih->currentheight);
  }
}

/****************************************************************************
 * Update Canvas
 ****************************************************************************/

void qtCanvasUpdate(Ihandle* ih)
{
  IupQtCanvasContainer* container_data = qtCanvasGetContainer(ih);

  if (!container_data || !container_data->canvas)
    return;

  container_data->canvas->update();
}

/****************************************************************************
 * Get Canvas Native Graphics Context
 ****************************************************************************/

IUP_DRV_API void* iupqtCanvasGetContext(Ihandle* ih)
{
  IupQtCanvasContainer* container_data = qtCanvasGetContainer(ih);

  if (container_data && container_data->canvas)
  {
    return reinterpret_cast<void*>(container_data->canvas);
  }

  return nullptr;
}

/****************************************************************************
 * Scrollbar Management
 ****************************************************************************/

void qtCanvasUpdateScrollPos(Ihandle* ih, float posx, float posy)
{
  IupQtCanvasContainer* container_data = qtCanvasGetContainer(ih);

  if (!container_data)
    return;

  double xmin = iupAttribGetDouble(ih, "XMIN");
  double xmax = iupAttribGetDouble(ih, "XMAX");
  double ymin = iupAttribGetDouble(ih, "YMIN");
  double ymax = iupAttribGetDouble(ih, "YMAX");
  double dx = iupAttribGetDouble(ih, "DX");
  double dy = iupAttribGetDouble(ih, "DY");

  if (container_data->sb_horiz)
  {
    int max = container_data->sb_horiz->maximum();
    double range = xmax - xmin - dx;
    int pos = 0;
    if (range > 0)
      pos = static_cast<int>((posx - xmin) * max / range);

    container_data->sb_horiz->blockSignals(true);
    container_data->sb_horiz->setValue(pos);
    container_data->sb_horiz->blockSignals(false);
  }

  if (container_data->sb_vert)
  {
    int max = container_data->sb_vert->maximum();
    double range = ymax - ymin - dy;
    int pos = 0;
    if (range > 0)
      pos = static_cast<int>((posy - ymin) * max / range);

    container_data->sb_vert->blockSignals(true);
    container_data->sb_vert->setValue(pos);
    container_data->sb_vert->blockSignals(false);
  }
}

/****************************************************************************
 * Attributes
 ****************************************************************************/

static int qtCanvasSetPosXAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->sb & IUP_SB_HORIZ)
  {
    double posx;
    if (!iupStrToDouble(value, &posx))
      return 1;

    double xmin = iupAttribGetDouble(ih, "XMIN");
    double xmax = iupAttribGetDouble(ih, "XMAX");
    double dx = iupAttribGetDouble(ih, "DX");

    if (dx >= xmax - xmin)
      return 0;

    if (posx < xmin) posx = xmin;
    if (posx > (xmax - dx)) posx = xmax - dx;
    ih->data->posx = posx;

    qtCanvasUpdateScrollPos(ih, static_cast<float>(posx), static_cast<float>(ih->data->posy));
  }
  return 1;
}

static int qtCanvasSetPosYAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->sb & IUP_SB_VERT)
  {
    double posy;
    if (!iupStrToDouble(value, &posy))
      return 1;

    double ymin = iupAttribGetDouble(ih, "YMIN");
    double ymax = iupAttribGetDouble(ih, "YMAX");
    double dy = iupAttribGetDouble(ih, "DY");

    if (dy >= ymax - ymin)
      return 0;

    if (posy < ymin) posy = ymin;
    if (posy > (ymax - dy)) posy = ymax - dy;
    ih->data->posy = posy;

    qtCanvasUpdateScrollPos(ih, static_cast<float>(ih->data->posx), static_cast<float>(posy));
  }
  return 1;
}

static int qtCanvasSetBgColorAttrib(Ihandle* ih, const char* value)
{
  IupQtCanvasContainer* container_data = qtCanvasGetContainer(ih);

  if (container_data && container_data->canvas)
  {
    unsigned char r, g, b;
    if (iupStrToRGB(value, &r, &g, &b))
    {
      QPalette palette = container_data->canvas->palette();
      if (iupClassObjectIsGlobalDefaultColor(ih, "BGCOLOR", value))
        iupqtPaletteUnsetRole(palette, QPalette::Window);
      else
        palette.setColor(QPalette::Window, QColor(r, g, b));
      container_data->canvas->setPalette(palette);
      container_data->canvas->setAutoFillBackground(true);
      return 1;
    }
  }

  return 0;
}

static int qtCanvasSetBorderAttrib(Ihandle* ih, const char* value)
{
  IupQtCanvasContainer* container_data = qtCanvasGetContainer(ih);

  if (container_data && container_data->canvas)
  {
    if (iupStrBoolean(value))
      container_data->canvas->setStyleSheet("QWidget { border: 1px solid palette(mid); }");
    else
      container_data->canvas->setStyleSheet(QString());
    return 1;
  }

  return 0;
}

static char* qtCanvasGetDrawSizeAttrib(Ihandle* ih)
{
  IupQtCanvasContainer* container_data = qtCanvasGetContainer(ih);

  if (container_data && container_data->canvas)
  {
    int w = container_data->canvas->width();
    int h = container_data->canvas->height();
    return iupStrReturnIntInt(w, h, 'x');
  }

  return nullptr;
}

static char* qtCanvasGetDrawableAttrib(Ihandle* ih)
{
  return static_cast<char*>(iupqtCanvasGetContext(ih));
}

static char* qtCanvasGetScrollVisibleAttrib(Ihandle* ih)
{
  IupQtCanvasContainer* container_data = qtCanvasGetContainer(ih);

  if (!container_data)
    return nullptr;

  int horiz_visible = 0;
  int vert_visible = 0;

  if (container_data->sb_horiz && container_data->sb_horiz->isVisible())
    horiz_visible = 1;

  if (container_data->sb_vert && container_data->sb_vert->isVisible())
    vert_visible = 1;

  if (horiz_visible && vert_visible)
    return const_cast<char*>("YES");
  else if (horiz_visible)
    return const_cast<char*>("HORIZONTAL");
  else if (vert_visible)
    return const_cast<char*>("VERTICAL");
  else
    return const_cast<char*>("NO");
}

/****************************************************************************
 * Get Inner Native Container Handle
 ****************************************************************************/

static int qtCanvasSetUpdateRectAttrib(Ihandle* ih, const char* value)
{
  QWidget* canvas = iupqtCanvasGetWidget(ih);
  int x1, y1, x2, y2;
  if (canvas && value && iupStrToRect(value, &x1, &y1, &x2, &y2))
  {
    iupAttribSet(ih, "_IUPQT_UPDATERECT", "1");
    canvas->update(QRect(QPoint(x1, y1), QPoint(x2, y2)));
  }
  else
    iupdrvPostRedraw(ih);
  return 0;
}

static void* qtCanvasGetInnerNativeContainerHandleMethod(Ihandle* ih, Ihandle* child)
{
  (void)child;
  auto* extra_parent = reinterpret_cast<QWidget*>(iupAttribGet(ih, "_IUP_EXTRAPARENT"));
  if (extra_parent)
    return reinterpret_cast<void*>(extra_parent);
  return ih->handle;
}

/****************************************************************************
 * Canvas Driver Initialization
 ****************************************************************************/

extern "C" IUP_SDK_API void iupdrvCanvasKeyboardGrab(Ihandle* ih, int grab)
{
  QWidget* widget = reinterpret_cast<QWidget*>(ih->handle);
  QWindow* window = widget ? widget->window()->windowHandle() : nullptr;

  if (!grab)
  {
    if (window && iupAttribGet(ih, "_IUPCANVAS_GRAB_ACTIVE"))
    {
      window->setKeyboardGrabEnabled(false);
#ifdef IUP_QT_HAS_X11_APP
      qtCanvasX11Sync();
#endif
      iupCanvasKeyboardGrabChanged(ih, 0);
    }
    return;
  }

  bool granted = window && window->setKeyboardGrabEnabled(true);
  if (!granted && window && !window->isActive())
  {
    if (iupAttribGet(ih, "_IUPQT_GRAB_WAIT"))
      return;
    iupAttribSet(ih, "_IUPQT_GRAB_WAIT", "1");
    QMetaObject::Connection* connection = new QMetaObject::Connection();
    *connection = QObject::connect(window, &QWindow::activeChanged, window, [ih, window, connection]() {
      if (!window->isActive())
        return;
      QObject::disconnect(*connection);
      delete connection;
      if (!iupObjectCheck(ih))
        return;
      iupAttribSet(ih, "_IUPQT_GRAB_WAIT", nullptr);
      if (iupAttribGet(ih, "_IUPCANVAS_GRAB_REQUEST") && ih == IupGetFocus())
        iupCanvasKeyboardGrabChanged(ih, window->setKeyboardGrabEnabled(true) ? 1 : 0);
    });
    return;
  }

  iupCanvasKeyboardGrabChanged(ih, granted ? 1 : 0);
}

static int qtCanvasPointerUngrab(Ihandle* ih)
{
  int released = 0;

#ifdef IUP_QT_HAS_X11_APP
  if (iupAttribGet(ih, "_IUPQT_PGRAB_X11"))
  {
    Display* xdisplay = qtCanvasX11Display();
    if (xdisplay)
    {
      XUngrabPointer(xdisplay, CurrentTime);
      if (qt_confine_window)
        XDestroyWindow(xdisplay, qt_confine_window);
      XSync(xdisplay, 0);
    }
    qt_confine_window = 0;
    iupAttribSet(ih, "_IUPQT_PGRAB_X11", nullptr);
    released = 1;
  }
#endif
#ifdef IUP_QT_HAS_WAYLAND_POINTER
  if (iupAttribGet(ih, "_IUPQT_PGRAB_WAYLAND"))
  {
    iupUnixWlPointerRelease(ih);
    iupAttribSet(ih, "_IUPQT_PGRAB_WAYLAND", nullptr);
    released = 1;
  }
#endif

  if (iupAttribGet(ih, "_IUPQT_PGRAB_HIDDEN"))
  {
    iupAttribSet(ih, "_IUPQT_PGRAB_HIDDEN", nullptr);
    iupdrvBaseSetCursorAttrib(ih, iupAttribGetStr(ih, "CURSOR"));
  }

  return released;
}

extern "C" IUP_SDK_API void iupdrvCanvasPointerGrab(Ihandle* ih, const char* mode)
{
  QWidget* widget = iupqtCanvasGetWidget(ih);
  int lock = iupStrEqual(mode, "LOCK");

  if (!mode)
  {
    if (qtCanvasPointerUngrab(ih) && iupAttribGet(ih, "_IUPCANVAS_PGRAB_ACTIVE"))
      iupCanvasPointerGrabChanged(ih, nullptr);
    return;
  }

  if (!widget)
  {
    iupCanvasPointerGrabChanged(ih, nullptr);
    return;
  }

#ifdef IUP_QT_HAS_X11_APP
  if (Display* xdisplay = qtCanvasX11Display())
  {
    QWidget* top = widget->window();
    Window parent = (Window)top->winId();
    qreal ratio = widget->devicePixelRatioF();
    QPoint origin = widget->mapTo(top, QPoint(0, 0));

    if (qt_confine_window)
      XDestroyWindow(xdisplay, qt_confine_window);
    qt_confine_window = XCreateWindow(xdisplay, parent, (int)(origin.x() * ratio), (int)(origin.y() * ratio),
                                      (unsigned int)(widget->width() * ratio), (unsigned int)(widget->height() * ratio), 0,
                                      CopyFromParent, InputOnly, CopyFromParent, 0, nullptr);
    XMapWindow(xdisplay, qt_confine_window);

    if (XGrabPointer(xdisplay, parent, 1, ButtonPressMask | ButtonReleaseMask | PointerMotionMask,
                     GrabModeAsync, GrabModeAsync, qt_confine_window, None, CurrentTime) != GrabSuccess)
    {
      XDestroyWindow(xdisplay, qt_confine_window);
      qt_confine_window = 0;
      iupCanvasPointerGrabChanged(ih, nullptr);
      return;
    }

    iupAttribSet(ih, "_IUPQT_PGRAB_X11", lock ? "LOCK" : "CONFINE");
    if (lock)
    {
      iupAttribSet(ih, "_IUPQT_PGRAB_HIDDEN", "1");
      iupdrvBaseSetCursorAttrib(ih, "NONE");
      qtCanvasX11WarpCenter(widget);
    }
    iupCanvasPointerGrabChanged(ih, mode);
    return;
  }
#endif

#ifdef IUP_QT_HAS_WAYLAND_POINTER
  if (QGuiApplication::platformName() == QLatin1String("wayland"))
  {
    auto* wayland_app = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    QWidget* top = widget->window();
    QPoint origin = widget->mapTo(top, QPoint(0, 0));
    QWindow* window = top->windowHandle();

    if (wayland_app && window &&
        iupUnixWlPointerGrab(ih, wayland_app->display(), reinterpret_cast<struct wl_surface*>(window->winId()), wayland_app->pointer(),
                             origin.x(), origin.y(), widget->width(), widget->height(), lock, qtCanvasRelMotion))
    {
      iupAttribSet(ih, "_IUPQT_PGRAB_WAYLAND", "1");
      if (lock)
      {
        iupAttribSet(ih, "_IUPQT_PGRAB_HIDDEN", "1");
        iupdrvBaseSetCursorAttrib(ih, "NONE");
      }
      return;
    }
  }
#endif

  iupCanvasPointerGrabChanged(ih, nullptr);
}

static void qtCanvasUnMapMethod(Ihandle* ih)
{
  if (qtCanvasPointerUngrab(ih))
    iupAttribSet(ih, "_IUPCANVAS_PGRAB_ACTIVE", nullptr);

  if (iupAttribGet(ih, "_IUPCANVAS_GRAB_ACTIVE"))
  {
    QWidget* widget = reinterpret_cast<QWidget*>(ih->handle);
    QWindow* window = widget ? widget->window()->windowHandle() : nullptr;
    if (window)
      window->setKeyboardGrabEnabled(false);
#ifdef IUP_QT_HAS_X11_APP
    qtCanvasX11Sync();
#endif
    iupAttribSet(ih, "_IUPCANVAS_GRAB_ACTIVE", nullptr);
  }

  auto* buffer = reinterpret_cast<QPixmap*>(iupAttribGet(ih, "_IUPQT_CANVAS_BUFFER"));
  if (buffer)
  {
    delete buffer;
    iupAttribSet(ih, "_IUPQT_CANVAS_BUFFER", nullptr);
  }

  IupQtCanvasContainer* container_data = qtCanvasGetContainer(ih);

  if (container_data)
  {
    if (container_data->canvas)
    {
      container_data->canvas->ih = nullptr;
    }

    delete container_data;
    iupAttribSet(ih, "_IUPQT_CANVAS_CONTAINER", nullptr);
  }

  auto* extra_parent = reinterpret_cast<QWidget*>(iupAttribGet(ih, "_IUP_EXTRAPARENT"));
  if (extra_parent)
  {
    delete extra_parent;
    iupAttribSet(ih, "_IUP_EXTRAPARENT", nullptr);
    ih->handle = nullptr;
  }
  else if (ih->handle)
  {
    auto* widget = reinterpret_cast<QWidget*>(ih->handle);
    delete widget;
    ih->handle = nullptr;
  }
}

extern "C" IUP_SDK_API void iupdrvCanvasInitClass(Iclass* ic)
{
  /* Driver Dependent Class functions */
  ic->Map = qtCanvasMapMethod;
  ic->UnMap = qtCanvasUnMapMethod;
  ic->LayoutUpdate = qtCanvasLayoutUpdateMethod;
  ic->GetInnerNativeContainerHandle = qtCanvasGetInnerNativeContainerHandleMethod;

  iupClassRegisterAttribute(ic, "BGCOLOR", nullptr, qtCanvasSetBgColorAttrib, IUPAF_SAMEASSYSTEM, "DLGBGCOLOR", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "BORDER", nullptr, qtCanvasSetBorderAttrib, IUPAF_SAMEASSYSTEM, "YES", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "DRAWSIZE", qtCanvasGetDrawSizeAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "DRAWABLE", qtCanvasGetDrawableAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "DX", nullptr, qtCanvasSetDXAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "DY", nullptr, qtCanvasSetDYAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "POSX", iupCanvasGetPosXAttrib, qtCanvasSetPosXAttrib, "0", nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "POSY", iupCanvasGetPosYAttrib, qtCanvasSetPosYAttrib, "0", nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "XMIN", nullptr, nullptr, "0", nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "XMAX", nullptr, nullptr, "1", nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "YMIN", nullptr, nullptr, "0", nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "YMAX", nullptr, nullptr, "1", nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "LINEX", nullptr, nullptr, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "LINEY", nullptr, nullptr, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "XAUTOHIDE", nullptr, nullptr, "YES", nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "YAUTOHIDE", nullptr, nullptr, "YES", nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "XHIDDEN", nullptr, nullptr, nullptr, nullptr, IUPAF_READONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "YHIDDEN", nullptr, nullptr, nullptr, nullptr, IUPAF_READONLY|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "SCROLLVISIBLE", qtCanvasGetScrollVisibleAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY|IUPAF_NO_INHERIT);

  iupClassRegisterCallback(ic, "TOUCH_CB", "iiis");
  iupClassRegisterCallback(ic, "MULTITOUCH_CB", "iIIII");
  iupClassRegisterCallback(ic, "GESTURE_CB", "iiiidd");

  iupClassRegisterAttribute(ic, iupqtGetNativeWindowHandleName(), iupqtGetNativeWindowHandleAttrib, nullptr, nullptr, nullptr, IUPAF_NO_STRING|IUPAF_NO_INHERIT);

  /* Not supported */
  iupClassRegisterAttribute(ic, "TOUCH", nullptr, nullptr, nullptr, nullptr, IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "BACKINGSTORE", nullptr, nullptr, "YES", nullptr, IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "HTTRANSPARENT", nullptr, nullptr, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "WHEELDROPFOCUS", nullptr, nullptr, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CLIPRECT", nullptr, nullptr, nullptr, nullptr, IUPAF_READONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "UPDATERECT", nullptr, qtCanvasSetUpdateRectAttrib, nullptr, nullptr, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
}
