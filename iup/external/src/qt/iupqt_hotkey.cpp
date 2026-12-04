/** \file
 * \brief System-wide hot keys, shared by the Qt and Qt Quick drivers
 *
 * See Copyright Notice in "iup.h"
 */

#include <QCoreApplication>
#include <QGuiApplication>
#include <QByteArray>

extern "C" {
#include "iup.h"
#include "iup_drv.h"
}

#if QT_VERSION >= QT_VERSION_CHECK(6, 2, 0) && !defined(Q_OS_WIN) && !defined(Q_OS_MACOS) && !defined(Q_OS_HAIKU)
  #include <QAbstractNativeEventFilter>
  #include <QtGui/qguiapplication_platform.h>
  #include <QSocketNotifier>
  #include "iupunix_hotkey.h"
  #include "iupunix_portal.h"
  #define IUP_QT_HOTKEY_X11 1
#endif

#ifdef IUP_QT_HOTKEY_X11
struct IupQtXcbKeyPress
{
  quint8 response_type;
  quint8 detail;
  quint16 sequence;
  quint32 time;
  quint32 root;
  quint32 event;
  quint32 child;
  qint16 root_x, root_y, event_x, event_y;
  quint16 state;
  quint8 same_screen;
  quint8 pad0;
};

class IupQtHotKeyFilter : public QAbstractNativeEventFilter
{
public:
  bool nativeEventFilter(const QByteArray& eventType, void* message, qintptr* result) override
  {
    (void)result;
    if (eventType != "xcb_generic_event_t")
      return false;
    auto* ev = static_cast<IupQtXcbKeyPress*>(message);
    return (ev->response_type & ~0x80) == 2 && iupUnixHotKeyPress(ev->detail, ev->state);
  }
};

static IupQtHotKeyFilter* qt_hotkey_filter = nullptr;

static void* qtHotKeyDisplay(void)
{
  if (QGuiApplication::platformName() != QLatin1String("xcb"))
    return nullptr;
  auto* x11_app = qGuiApp->nativeInterface<QNativeInterface::QX11Application>();
  return x11_app ? (void*)x11_app->display() : nullptr;
}
#endif

#ifdef IUP_QT_HOTKEY_X11
static int qtHotKeyRegister(int key)
{
  void* xdisplay = qtHotKeyDisplay();
  if (!xdisplay || !iupUnixHotKeyGrab(xdisplay, 0, key))
    return 0;
  if (!qt_hotkey_filter)
  {
    qt_hotkey_filter = new IupQtHotKeyFilter();
    QCoreApplication::instance()->installNativeEventFilter(qt_hotkey_filter);
  }
  return 1;
}
#endif

static void qtHotKeyUnregisterAll(void)
{
#ifdef IUP_QT_HOTKEY_X11
  void* xdisplay = qtHotKeyDisplay();
  if (xdisplay)
    iupUnixHotKeyUngrabAll(xdisplay, 0);
  if (qt_hotkey_filter)
  {
    if (QCoreApplication::instance())
      QCoreApplication::instance()->removeNativeEventFilter(qt_hotkey_filter);
    delete qt_hotkey_filter;
    qt_hotkey_filter = nullptr;
  }
#endif
}

#ifdef IUP_QT_HOTKEY_X11
static QSocketNotifier* qt_hotkey_portal_notifier = nullptr;
#endif

extern "C" IUP_SDK_API void iupdrvHotKeySet(const int* keys, const char** descs, int count, int* granted)
{
  int i;

  qtHotKeyUnregisterAll();
  for (i = 0; i < count; i++)
    granted[i] = 0;

#ifdef IUP_QT_HOTKEY_X11
  if (qtHotKeyDisplay())
  {
    for (i = 0; i < count; i++)
      granted[i] = qtHotKeyRegister(keys[i]);
    return;
  }

  {
    int fd = iupUnixPortalHotKeysSet(keys, descs, count);
    if (fd >= 0 && !qt_hotkey_portal_notifier)
    {
      qt_hotkey_portal_notifier = new QSocketNotifier(fd, QSocketNotifier::Read);
      QObject::connect(qt_hotkey_portal_notifier, &QSocketNotifier::activated, []() {
        if (!iupUnixPortalHotKeysDispatch() && qt_hotkey_portal_notifier)
        {
          qt_hotkey_portal_notifier->setEnabled(false);
          qt_hotkey_portal_notifier->deleteLater();
          qt_hotkey_portal_notifier = nullptr;
        }
      });
    }
  }
#else
  (void)keys;
  (void)descs;
#endif
}
