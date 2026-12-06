/** \file
 * \brief Qt Base Functions
 *
 * See Copyright Notice in "iup.h"
 */

#include <cstdio>
#include <cstdlib>

#include <QWidget>
#include <QAbstractScrollArea>
#include <QLayout>
#include <QWindow>
#include <QApplication>
#include <QStyleHints>
#include <QStyleFactory>
#include <QProxyStyle>
#include <QPalette>
#include <QCursor>
#include <QThread>
#include <QElapsedTimer>
#include <QLineEdit>
#include <QListWidget>
#include <QHelpEvent>
#include <QString>
#include <QColor>
#include <QPushButton>
#include <QAbstractButton>
#include <QLabel>
#include <QMenuBar>
#include <QAction>
#include <QMainWindow>
#include <QPixmap>

extern "C" {
#include "iup.h"
#include "iupcbs.h"
#include "iup_object.h"
#include "iup_childtree.h"
#include "iup_key.h"
#include "iup_str.h"
#include "iup_class.h"
#include "iup_attrib.h"
#include "iup_drv.h"
#include "iup_drvinfo.h"
#include "iup_dialog.h"
#include "iup_dlglist.h"
#include "iup_image.h"
}

#include "iupqt_drv.h"


/****************************************************************************
 * Native Container (for absolute positioning like GTK's GtkFixed)
 ****************************************************************************/

IUP_DRV_API QWidget* iupqtNativeContainerNew(int has_window)
{
  auto* widget = new QWidget();

  if (has_window)
  {
    widget->setAttribute(Qt::WA_NativeWindow, true);
  }

  return widget;
}

IUP_DRV_API void iupqtNativeContainerAdd(QWidget* container, QWidget* widget)
{
  if (container && widget)
  {
    widget->setParent(container);
    widget->move(0, 0);
  }
}

IUP_DRV_API void iupqtNativeContainerMove(QWidget* container, QWidget* widget, int x, int y)
{
  (void)container;

  if (widget)
    widget->move(x, y);
}

/****************************************************************************
 * Helper Functions
 ****************************************************************************/

static QWidget* qtGetNativeParent(Ihandle* ih)
{
  return reinterpret_cast<QWidget*>(iupChildTreeGetNativeParentHandle(ih));
}

IUP_DRV_API QWidget* iupqtGetParentWidget(Ihandle* ih)
{
  InativeHandle* parent = iupDialogGetNativeParent(ih);
  if (parent)
    return reinterpret_cast<QWidget*>(parent);

  {
    Ihandle* ih_focus = IupGetFocus();
    if (ih_focus)
    {
      Ihandle* dlg = IupGetDialog(ih_focus);
      if (dlg && dlg->handle)
        return reinterpret_cast<QWidget*>(dlg->handle);
    }
  }

  {
    Ihandle* dlg_iter = iupDlgListFirst();
    while (dlg_iter)
    {
      if (dlg_iter->handle && dlg_iter != ih && iupdrvIsVisible(dlg_iter))
        return reinterpret_cast<QWidget*>(dlg_iter->handle);
      dlg_iter = iupDlgListNext();
    }
  }

  return nullptr;
}

IUP_DRV_API void iupqtUpdateMnemonic(Ihandle* ih)
{
  /* Qt handles & mnemonics itself */
  (void)ih;
}

/****************************************************************************
 * Driver Base Functions
 ****************************************************************************/

extern "C" IUP_SDK_API void iupdrvActivate(Ihandle* ih)
{
  auto* widget = reinterpret_cast<QWidget*>(ih->handle);

  if (!widget)
    return;

  auto* button = qobject_cast<QAbstractButton*>(widget);
  if (button)
  {
    button->click();
    return;
  }

  auto* line_edit = qobject_cast<QLineEdit*>(widget);
  if (line_edit)
  {
    emit line_edit->returnPressed();
    return;
  }
}

extern "C" IUP_SDK_API void iupdrvReparent(Ihandle* ih)
{
  QWidget* new_parent = qtGetNativeParent(ih);
  auto* widget = reinterpret_cast<QWidget*>(iupAttribGet(ih, "_IUP_EXTRAPARENT"));

  if (!widget)
    widget = reinterpret_cast<QWidget*>(ih->handle);

  if (widget && new_parent)
  {
    QWidget* old_parent = widget->parentWidget();

    if (old_parent != new_parent)
    {
      bool hidden = widget->isHidden();
      widget->setParent(new_parent);
      if (!hidden)
        widget->show();
    }
  }
}

IUP_DRV_API void iupqtAddToParent(Ihandle* ih)
{
  QWidget* parent = qtGetNativeParent(ih);
  auto* widget = reinterpret_cast<QWidget*>(iupAttribGet(ih, "_IUP_EXTRAPARENT"));

  if (!widget)
    widget = reinterpret_cast<QWidget*>(ih->handle);

  if (ih->handle)
    reinterpret_cast<QWidget*>(ih->handle)->setProperty("_iup_ih", QVariant::fromValue(reinterpret_cast<quintptr>(ih)));

  if (parent && widget)
  {
    /* a QMenuBar goes on the QMainWindow via setMenuBar(); the parent here may be its central widget */
    auto* menubar = qobject_cast<QMenuBar*>(widget);
    if (menubar)
    {
      QWidget* window_parent = parent;
      while (window_parent)
      {
        auto* mainwindow = qobject_cast<QMainWindow*>(window_parent);
        if (mainwindow)
        {
          mainwindow->setMenuBar(menubar);
          menubar->adjustSize();

          return;
        }
        window_parent = window_parent->parentWidget();
      }
    }

    iupqtNativeContainerAdd(parent, widget);
  }
}

IUP_DRV_API void iupqtSetPosSize(QWidget* parent, QWidget* widget, int x, int y, int width, int height)
{
  (void)parent;

  if (widget)
  {
    iupqtNativeContainerMove(parent, widget, x, y);

    if (width > 0 && height > 0)
    {
      widget->resize(width, height);

      auto* listWidget = qobject_cast<QListWidget*>(widget);
      if (listWidget)
      {
        int contentHeight = 0;
        for (int i = 0; i < listWidget->count(); i++)
        {
          QListWidgetItem* item = listWidget->item(i);
          if (item)
            contentHeight += listWidget->visualItemRect(item).height();
        }
      }
    }
  }
}

extern "C" IUP_SDK_API void iupdrvBaseLayoutUpdateMethod(Ihandle* ih)
{
  QWidget* parent = qtGetNativeParent(ih);
  auto* widget = reinterpret_cast<QWidget*>(iupAttribGet(ih, "_IUP_EXTRAPARENT"));

  if (!widget)
    widget = reinterpret_cast<QWidget*>(ih->handle);

  if (widget)
    iupqtSetPosSize(parent, widget, ih->x, ih->y, ih->currentwidth, ih->currentheight);
}

extern "C" IUP_SDK_API void iupdrvBaseUnMapMethod(Ihandle* ih)
{
  if (ih->iclass->nativetype == IUP_TYPEVOID ||
      ih->iclass->nativetype == IUP_TYPEMENU)
    return;

  iupqtDragDropCleanup(ih);

  auto* widget = reinterpret_cast<QWidget*>(iupAttribGet(ih, "_IUP_EXTRAPARENT"));

  if (!widget)
    widget = reinterpret_cast<QWidget*>(ih->handle);

  if (widget)
  {
    widget->hide();
    widget->setParent(nullptr);
    delete widget;
  }

  ih->handle = nullptr;
}

static void qtRedrawInvalidateBuffer(Ihandle* ih)
{
  auto* buffer = reinterpret_cast<QPixmap*>(iupAttribGet(ih, "_IUPQT_CANVAS_BUFFER"));
  if (buffer)
  {
    delete buffer;
    iupAttribSet(ih, "_IUPQT_CANVAS_BUFFER", nullptr);
  }
}

extern "C" IUP_SDK_API void iupdrvPostRedraw(Ihandle* ih)
{
  QWidget* canvas = iupqtCanvasGetWidget(ih);
  if (canvas)
  {
    qtRedrawInvalidateBuffer(ih);
    canvas->update();
    return;
  }

  auto* widget = reinterpret_cast<QWidget*>(ih->handle);
  if (widget)
    widget->update();
}

extern "C" IUP_SDK_API void iupdrvRedrawNow(Ihandle* ih)
{
  QWidget* canvas = iupqtCanvasGetWidget(ih);
  if (canvas)
  {
    qtRedrawInvalidateBuffer(ih);
    canvas->repaint();
    return;
  }

  auto* widget = reinterpret_cast<QWidget*>(ih->handle);
  if (widget)
    widget->repaint();
}

/****************************************************************************
 * Screen/Client Coordinate Conversion
 ****************************************************************************/

extern "C" IUP_SDK_API void iupdrvScreenToClient(Ihandle* ih, int* x, int* y)
{
  auto* widget = reinterpret_cast<QWidget*>(ih->handle);

  if (widget)
  {
    QPoint global_pos(*x, *y);
    QPoint local_pos = widget->mapFromGlobal(global_pos);

    *x = local_pos.x();
    *y = local_pos.y();
  }
}

extern "C" IUP_SDK_API void iupdrvClientToScreen(Ihandle* ih, int* x, int* y)
{
  auto* widget = reinterpret_cast<QWidget*>(ih->handle);

  if (widget)
  {
    QPoint local_pos(*x, *y);
    QPoint global_pos = widget->mapToGlobal(local_pos);

    *x = global_pos.x();
    *y = global_pos.y();
  }
}

/****************************************************************************
 * Event Handlers
 ****************************************************************************/

IUP_DRV_API int iupqtEnterLeaveEvent(QWidget* widget, QEvent* evt, Ihandle* ih)
{
  Icallback cb = nullptr;
  (void)widget;

  if (evt->type() == QEvent::Enter)
    cb = IupGetCallback(ih, "ENTERWINDOW_CB");
  else if (evt->type() == QEvent::Leave)
    cb = IupGetCallback(ih, "LEAVEWINDOW_CB");

  if (cb)
    cb(ih);

  return 0;
}

IUP_DRV_API int iupqtSetMnemonicTitle(Ihandle* ih, QWidget* widget, const char* value)
{
  char c = '&';
  char* str;

  if (!value)
    value = "";

  str = iupStrProcessMnemonic(value, &c, 1);

  if (str != value)
  {
    QString text = QString::fromUtf8(str);

    if (qobject_cast<QPushButton*>(widget))
      qobject_cast<QPushButton*>(widget)->setText(text);
    else if (qobject_cast<QLabel*>(widget))
      qobject_cast<QLabel*>(widget)->setText(text);

    free(str);
    return 1;
  }
  else
  {
    QString text = QString::fromUtf8(str);

    if (qobject_cast<QPushButton*>(widget))
      qobject_cast<QPushButton*>(widget)->setText(text);
    else if (qobject_cast<QLabel*>(widget))
      qobject_cast<QLabel*>(widget)->setText(text);
  }

  return 0;
}

extern "C" IUP_SDK_API int iupdrvBaseSetZorderAttrib(Ihandle* ih, const char* value)
{
  auto* widget = reinterpret_cast<QWidget*>(ih->handle);

  if (widget && iupdrvIsVisible(ih))
  {
    if (iupStrEqualNoCase(value, "TOP"))
      widget->raise();
    else
      widget->lower();
  }

  return 0;
}

/****************************************************************************
 * Visibility and Active State
 ****************************************************************************/

extern "C" IUP_SDK_API void iupdrvSetVisible(Ihandle* ih, int enable)
{
  if (ih->iclass->nativetype == IUP_TYPEVOID || ih->iclass->nativetype == IUP_TYPEMENU)
    return;

  auto* container = reinterpret_cast<QWidget*>(iupAttribGet(ih, "_IUP_EXTRAPARENT"));
  auto* widget = reinterpret_cast<QWidget*>(ih->handle);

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

  auto* widget = reinterpret_cast<QWidget*>(ih->handle);

  if (!widget)
    return 0;

  if (widget->isVisible())
  {
    Ihandle* parent = ih->parent;
    while (parent)
    {
      if (parent->iclass->nativetype != IUP_TYPEVOID)
      {
        auto* parent_widget = reinterpret_cast<QWidget*>(parent->handle);
        if (parent_widget && !parent_widget->isVisible())
          return 0;
      }

      parent = parent->parent;
    }
    return 1;
  }

  return 0;
}

extern "C" IUP_SDK_API int iupdrvIsActive(Ihandle* ih)
{
  if (ih->iclass->nativetype == IUP_TYPEVOID || ih->iclass->nativetype == IUP_TYPEMENU)
    return 1;

  auto* widget = reinterpret_cast<QWidget*>(ih->handle);
  return widget ? widget->isEnabled() : 0;
}

IUP_DRV_API int iupqtIsSelfActive(Ihandle* ih)
{
  auto* widget = reinterpret_cast<QWidget*>(ih->handle);
  return widget ? !widget->testAttribute(Qt::WA_ForceDisabled) : 0;
}

extern "C" IUP_SDK_API void iupdrvSetActive(Ihandle* ih, int enable)
{
  if (ih->iclass->nativetype == IUP_TYPEVOID)
    return;

  if (ih->iclass->nativetype == IUP_TYPEMENU)
  {
    if (ih->handle && (iupStrEqual(ih->iclass->name, "menuitem") || iupStrEqual(ih->iclass->name, "submenu")))
      (reinterpret_cast<QAction*>(ih->handle))->setEnabled(enable);
    return;
  }

  auto* container = reinterpret_cast<QWidget*>(iupAttribGet(ih, "_IUP_EXTRAPARENT"));
  auto* widget = reinterpret_cast<QWidget*>(ih->handle);

  if (container)
    container->setEnabled(enable);

  if (widget)
    widget->setEnabled(enable);
}

/****************************************************************************
 * Mouse Event Handlers
 ****************************************************************************/

IUP_DRV_API int iupqtMouseMoveEvent(QWidget* widget, QEvent* evt, Ihandle* ih)
{
  IFniis cb;
  (void)widget;

  auto* mouse_evt = static_cast<QMouseEvent*>(evt);

  cb = reinterpret_cast<IFniis>(IupGetCallback(ih, "MOTION_CB"));
  if (cb)
  {
    char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
    iupqtButtonKeySetStatus(mouse_evt->modifiers(), mouse_evt->buttons(), 0, status, 0);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    cb(ih, static_cast<int>(mouse_evt->position().x()), static_cast<int>(mouse_evt->position().y()), status);
#else
    cb(ih, mouse_evt->x(), mouse_evt->y(), status);
#endif
  }

  return 0;
}

IUP_DRV_API int iupqtMouseButtonEvent(QWidget* widget, QEvent* evt, Ihandle* ih)
{
  auto cb = reinterpret_cast<IFniiiis>(IupGetCallback(ih, "BUTTON_CB"));
  if (cb)
  {
    auto* mouse_evt = static_cast<QMouseEvent*>(evt);
    int doubleclick = 0, ret, press = 1;
    int button = IUP_BUTTON1;
    char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;

    if (evt->type() == QEvent::MouseButtonRelease)
      press = 0;

    if (evt->type() == QEvent::MouseButtonDblClick)
      doubleclick = 1;

    if (mouse_evt->button() == Qt::LeftButton)
      button = IUP_BUTTON1;
    else if (mouse_evt->button() == Qt::MiddleButton)
      button = IUP_BUTTON2;
    else if (mouse_evt->button() == Qt::RightButton)
      button = IUP_BUTTON3;
    else if (mouse_evt->button() == Qt::XButton1)
      button = IUP_BUTTON4;
    else if (mouse_evt->button() == Qt::XButton2)
      button = IUP_BUTTON5;

    iupqtButtonKeySetStatus(mouse_evt->modifiers(), mouse_evt->button(), button, status, doubleclick);

    if (doubleclick)
    {
      status[5] = ' '; /* clear double click */

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
      ret = cb(ih, button, 0, static_cast<int>(mouse_evt->position().x()), static_cast<int>(mouse_evt->position().y()), status);  /* release */
#else
      ret = cb(ih, button, 0, mouse_evt->x(), mouse_evt->y(), status);  /* release */
#endif
      if (ret == IUP_CLOSE)
        IupExitLoop();
      else if (ret == IUP_IGNORE)
        return 1;

      status[5] = 'D'; /* restore double click */
    }

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    ret = cb(ih, button, press, static_cast<int>(mouse_evt->position().x()), static_cast<int>(mouse_evt->position().y()), status);
#else
    ret = cb(ih, button, press, mouse_evt->x(), mouse_evt->y(), status);
#endif
    if (ret == IUP_CLOSE)
      IupExitLoop();
    else if (ret == IUP_IGNORE)
      return 1;
  }

  (void)widget;
  return 0;
}

/****************************************************************************
 * Cursor Management
 ****************************************************************************/

static int qtGetCursorShape(const char* name, Qt::CursorShape* shape)
{
  struct {
    const char* iupname;
    Qt::CursorShape qtshape;
  } table[] = {
    { "NONE",           Qt::BlankCursor },
    { "NULL",           Qt::BlankCursor },
    { "ARROW",          Qt::ArrowCursor },
    { "BUSY",           Qt::WaitCursor },
    { "CROSS",          Qt::CrossCursor },
    { "HAND",           Qt::PointingHandCursor },
    { "HELP",           Qt::WhatsThisCursor },
    { "IUP",            Qt::WhatsThisCursor },
    { "MOVE",           Qt::SizeAllCursor },
    { "PEN",            Qt::CrossCursor },
    { "RESIZE_N",       Qt::SizeVerCursor },
    { "RESIZE_S",       Qt::SizeVerCursor },
    { "RESIZE_NS",      Qt::SizeVerCursor },
    { "SPLITTER_HORIZ", Qt::SizeVerCursor },
    { "RESIZE_W",       Qt::SizeHorCursor },
    { "RESIZE_E",       Qt::SizeHorCursor },
    { "RESIZE_WE",      Qt::SizeHorCursor },
    { "SPLITTER_VERT",  Qt::SizeHorCursor },
    { "RESIZE_NE",      Qt::SizeBDiagCursor },
    { "RESIZE_SE",      Qt::SizeFDiagCursor },
    { "RESIZE_NW",      Qt::SizeFDiagCursor },
    { "RESIZE_SW",      Qt::SizeBDiagCursor },
    { "TEXT",           Qt::IBeamCursor },
    { "UPARROW",        Qt::UpArrowCursor }
  };

  int i, count = sizeof(table)/sizeof(table[0]);

  for (i = 0; i < count; i++)
  {
    if (iupStrEqualNoCase(name, table[i].iupname))
    {
      *shape = table[i].qtshape;
      return 1;
    }
  }

  return 0;
}

extern "C" IUP_SDK_API int iupdrvBaseSetCursorAttrib(Ihandle* ih, const char* value)
{
  if (!ih->handle || !value)
    return 0;

  auto* widget = reinterpret_cast<QWidget*>(ih->handle);
  Qt::CursorShape shape;

  if (qtGetCursorShape(value, &shape))
    widget->setCursor(QCursor(shape));
  else
  {
    auto* cursor = static_cast<QCursor*>(iupImageGetCursor(value));
    if (cursor)
      widget->setCursor(*cursor);
    else
      widget->setCursor(QCursor(Qt::ArrowCursor));
  }

  return 1;
}

IUP_DRV_API void iupqtSetWidgetPalette(QWidget* widget, const QPalette& palette)
{
  widget->setPalette(palette);

  auto* scroll_area = qobject_cast<QAbstractScrollArea*>(widget);
  if (scroll_area && scroll_area->viewport())
    scroll_area->viewport()->setPalette(palette);
}

IUP_DRV_API void iupqtPaletteSetForeground(QPalette& palette, int role, const QColor& color)
{
  QColor disabled(color);
  disabled.setAlphaF(0.5);
  palette.setColor(QPalette::Active, static_cast<QPalette::ColorRole>(role), color);
  palette.setColor(QPalette::Inactive, static_cast<QPalette::ColorRole>(role), color);
  palette.setColor(QPalette::Disabled, static_cast<QPalette::ColorRole>(role), disabled);
}

IUP_DRV_API void iupqtPaletteUnsetRole(QPalette& palette, int role)
{
  QPalette bits;
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
  bits.setResolveMask(0);
  bits.setColor(static_cast<QPalette::ColorRole>(role), Qt::black);
  palette.setResolveMask(palette.resolveMask() & ~bits.resolveMask());
#else
  bits.resolve(0);
  bits.setColor(static_cast<QPalette::ColorRole>(role), Qt::black);
  palette.resolve(palette.resolve() & ~bits.resolve());
#endif
}

/* the application never repolishes the base style a proxy style owns */
IUP_DRV_API void iupqtProxyStyleUpdateBase(QProxyStyle* style)
{
  QStyle* app_style = QApplication::style();
  QString name;

#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
  name = app_style->name();
#endif
  if (name.isEmpty())
    name = app_style->objectName();
  if (name.isEmpty())
    name = QStringLiteral("Fusion");

  QString key = name;
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
  key += QString::number(static_cast<int>(QGuiApplication::styleHints()->colorScheme()));
#endif
  if (style->property("_IUPQT_BASEKEY").toString() == key)
    return;

  QStyle* base = QStyleFactory::create(name);
  if (!base)
    return;

  style->setProperty("_IUPQT_BASEKEY", key);
  style->setBaseStyle(base);
}

IUP_DRV_API void iupqtUpdatePlaceholderColor(QWidget* widget)
{
  QPalette palette = widget->palette();
  QPalette app_palette = QApplication::palette(widget);

  if (!palette.isBrushSet(QPalette::Active, QPalette::Text) &&
      app_palette.color(QPalette::Active, QPalette::PlaceholderText) != app_palette.color(QPalette::Active, QPalette::Text))
    return;

  bool changed = false;
  for (int group = 0; group < QPalette::NColorGroups; group++)
  {
    auto color_group = static_cast<QPalette::ColorGroup>(group);
    QColor color = palette.color(color_group, QPalette::Text);
    color.setAlpha(color.alpha() / 2);
    if (palette.color(color_group, QPalette::PlaceholderText) != color)
    {
      palette.setColor(color_group, QPalette::PlaceholderText, color);
      changed = true;
    }
  }

  if (changed)
    widget->setPalette(palette);
}

extern "C" IUP_SDK_API int iupdrvBaseSetBgColorAttrib(Ihandle* ih, const char* value)
{
  if (!ih->handle || !value)
    return 0;

  unsigned char r, g, b;
  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;

  auto* widget = reinterpret_cast<QWidget*>(ih->handle);
  QPalette palette = widget->palette();
  if (iupClassObjectIsGlobalDefaultColor(ih, "BGCOLOR", value))
  {
    iupqtPaletteUnsetRole(palette, QPalette::Window);
    iupqtPaletteUnsetRole(palette, QPalette::Base);
    iupqtPaletteUnsetRole(palette, widget->backgroundRole());
    iupqtSetWidgetPalette(widget, palette);
    return 1;
  }

  QColor color(r, g, b);
  palette.setColor(QPalette::Window, color);
  palette.setColor(QPalette::Base, color);
  palette.setColor(widget->backgroundRole(), color);  /* a button fills from Button, not from Window */
  iupqtSetWidgetPalette(widget, palette);
  widget->setAutoFillBackground(true);

  return 1;
}

extern "C" IUP_SDK_API int iupdrvBaseSetFgColorAttrib(Ihandle* ih, const char* value)
{
  if (!ih->handle || !value)
    return 0;

  unsigned char r, g, b;
  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;

  auto* widget = reinterpret_cast<QWidget*>(ih->handle);
  QPalette palette = widget->palette();
  if (iupClassObjectIsGlobalDefaultColor(ih, "FGCOLOR", value))
  {
    iupqtPaletteUnsetRole(palette, QPalette::WindowText);
    iupqtPaletteUnsetRole(palette, QPalette::ButtonText);
    iupqtPaletteUnsetRole(palette, QPalette::Text);
  }
  else
  {
    iupqtPaletteSetForeground(palette, QPalette::WindowText, QColor(r, g, b));
    iupqtPaletteSetForeground(palette, QPalette::ButtonText, QColor(r, g, b));
    iupqtPaletteSetForeground(palette, QPalette::Text, QColor(r, g, b));
  }
  iupqtSetWidgetPalette(widget, palette);

  return 1;
}

extern "C" IUP_SDK_API void iupdrvBaseRegisterCommonAttrib(Iclass* ic)
{
  (void)ic;
}

extern "C" IUP_SDK_API void iupdrvBaseRegisterVisualAttrib(Iclass* ic)
{
  iupClassRegisterAttribute(ic, "TIPMARKUP", nullptr, nullptr, nullptr, nullptr, IUPAF_NOT_SUPPORTED|IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "TIPICON", nullptr, nullptr, nullptr, nullptr, IUPAF_NOT_SUPPORTED|IUPAF_DEFAULT);
}

/****************************************************************************
 * Scrollbar and Menu
 ****************************************************************************/

extern "C" IUP_SDK_API int iupdrvGetScrollbarSize(void)
{
  QStyle* style = QApplication::style();
  if (style)
  {
    int size = style->pixelMetric(QStyle::PM_ScrollBarExtent);
    return size > 0 ? size : 16;
  }

  return 16;
}

extern "C" IUP_SDK_API void iupdrvWarpPointer(int x, int y)
{
  iupdrvAddScreenOffset(&x, &y, 1);
  QCursor::setPos(x, y);
}

extern "C" IUP_SDK_API void iupdrvSleep(int time)
{
  QThread::msleep(time);
}

extern "C" IUP_SDK_API unsigned int iupdrvGetTickCount(void)
{
  QElapsedTimer timer;
  timer.start();
  return static_cast<unsigned int>(timer.msecsSinceReference());
}

/* App-local synthesis via QCoreApplication::postEvent: events fire IUP callbacks but the OS cursor is not moved. */

extern "C" IUP_SDK_API void iupdrvSendKey(int key, int press)
{
  unsigned int keyval = 0, state = 0;
  iupdrvKeyEncode(key, &keyval, &state);
  if (!keyval) return;

  QWidget* receiver = QApplication::focusWidget();
  if (!receiver) receiver = QApplication::activeWindow();
  if (!receiver) return;

  Qt::KeyboardModifiers mods(static_cast<int>(state));
  QString text;
  char32_t base = static_cast<char32_t>(iup_XkeyBase(key));
  if (base >= 0xA0 && (base < 0xFF00 || base > 0xFFFF))
    text = QString::fromUcs4(&base, 1);
  else if (iup_isprint(static_cast<int>(base)) && !iup_isCtrlXkey(key) && !iup_isAltXkey(key) && !iup_isSysXkey(key))
    text = QString(QChar(base));
  if (press & 0x01)
    QCoreApplication::postEvent(receiver, new QKeyEvent(QEvent::KeyPress, static_cast<int>(keyval), mods, text));
  if (press & 0x02)
    QCoreApplication::postEvent(receiver, new QKeyEvent(QEvent::KeyRelease, static_cast<int>(keyval), mods, text));
}

extern "C" IUP_SDK_API void iupdrvSendMouse(int x, int y, int bt, int status)
{
  QPoint global(x, y);
  QWindow* receiver = QGuiApplication::topLevelAt(global);
  if (!receiver) return;
  QPoint local = receiver->mapFromGlobal(global);

  if (bt == 'W')
  {
    QPoint angle(0, status * 120);
    QCoreApplication::postEvent(receiver,
                                new QWheelEvent(QPointF(local), QPointF(global), QPoint(), angle,
                                  Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false));
    return;
  }

  Qt::MouseButton button = Qt::NoButton;
  switch (bt)
  {
    case IUP_BUTTON1: button = Qt::LeftButton;   break;
    case IUP_BUTTON2: button = Qt::MiddleButton; break;
    case IUP_BUTTON3: button = Qt::RightButton;  break;
    default:
      if (status != -1)
        return;
      break;
  }

  QEvent::Type type;
  Qt::MouseButtons buttons = Qt::NoButton;
  if (status == -1)
  {
    type = QEvent::MouseMove;
    buttons = button;
    button = Qt::NoButton;
  }
  else if (status == 0)
  {
    type = QEvent::MouseButtonRelease;
  }
  else
  {
    type = (status == 2) ? QEvent::MouseButtonDblClick : QEvent::MouseButtonPress;
    buttons = button;
  }

  QCoreApplication::postEvent(receiver,
                              new QMouseEvent(type, QPointF(local), QPointF(global),
                                              button, buttons, Qt::NoModifier));
}

extern "C" IUP_SDK_API void iupdrvSetAccessibleTitle(Ihandle* ih, const char* title)
{
  auto* widget = reinterpret_cast<QWidget*>(ih->handle);
  if (widget)
    widget->setAccessibleName(title ? QString::fromUtf8(title) : QString());
}

extern "C" IUP_SDK_API void iupdrvSetAccessibleDescription(Ihandle* ih, const char* description)
{
  auto* widget = reinterpret_cast<QWidget*>(ih->handle);
  if (widget)
    widget->setAccessibleDescription(description ? QString::fromUtf8(description) : QString());
}
