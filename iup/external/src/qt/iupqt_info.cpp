/** \file
 * \brief Qt System Information
 *
 * See Copyright Notice in "iup.h"
 */

#include <cstdio>
#include <cstdlib>

#include <QScreen>
#include <QGuiApplication>
#include <QRect>
#include <QString>
#include <QSysInfo>
#include <QOperatingSystemVersion>
#include <QDir>
#include <QStandardPaths>
#include <QWidget>

#ifndef _WIN32
#include <unistd.h>
#include <pwd.h>
#include <langinfo.h>
#include <sys/utsname.h>
#else
#include <windows.h>
#endif

#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>
#endif

#ifdef __HAIKU__
#include <LocaleRoster.h>
#include <Message.h>
#endif

#include "iup.h"
#include "iup_export.h"
#include "iup_str.h"
#include "iup_drvinfo.h"
#include "iup_varg.h"

#include "iupqt_drv.h"

#if QT_VERSION >= QT_VERSION_CHECK(6, 2, 0) && !defined(Q_OS_WIN) && !defined(Q_OS_MACOS) && !defined(Q_OS_HAIKU)
  #include <QtGui/qguiapplication_platform.h>
  #define IUP_QT_HAS_X11_APP 1
#endif

#ifdef IUPX11_USE_DLOPEN
extern "C" {
#include "iupunix_x11.h"
}
#elif defined(IUP_QT_HAS_X11_APP)
#include <X11/Xlib.h>
#include <X11/XKBlib.h>
#endif

/****************************************************************************
 * Screen Information
 ****************************************************************************/

/* Qt ignores _NET_WORKAREA when more than one monitor is attached */
static QRect qtGetWorkArea(QScreen* screen)
{
  QRect geom = screen->geometry();
  QRect area = screen->availableGeometry();

#ifdef IUP_QT_HAS_X11_APP
  if (QGuiApplication::platformName() != QLatin1String("xcb"))
    return area;

  auto* x11_app = qGuiApp->nativeInterface<QNativeInterface::QX11Application>();
  Display* xdisplay = x11_app ? x11_app->display() : nullptr;
  if (!xdisplay)
    return area;

#ifdef IUPX11_USE_DLOPEN
  if (!iupX11Open() || !XGetWindowProperty || !XFree)
    return area;
#endif

  Atom type;
  int format;
  unsigned long count = 0, after = 0;
  unsigned char* data = nullptr;

  if (XGetWindowProperty(xdisplay, XRootWindow(xdisplay, XDefaultScreen(xdisplay)), XInternAtom(xdisplay, "_NET_WORKAREA", 0), 0, 4, 0, AnyPropertyType,
                         &type, &format, &count, &after, &data) == Success && data)
  {
    if (format == 32 && count == 4)
    {
      long* value = reinterpret_cast<long*>(data);
      qreal ratio = screen->devicePixelRatio();
      QRect native(geom.topLeft(), geom.size() * ratio);
      QRect work = native & QRect(static_cast<int>(value[0]), static_cast<int>(value[1]), static_cast<int>(value[2]), static_cast<int>(value[3]));
      if (!work.isEmpty())
        area = QRect(geom.topLeft() + (work.topLeft() - native.topLeft()) / ratio, work.size() / ratio);
    }
    XFree(data);
  }
#endif

  return area;
}

extern "C" IUP_SDK_API void iupdrvAddScreenOffset(int* x, int* y, int add)
{
  QScreen* screen = QGuiApplication::primaryScreen();
  if (!screen || add == 0)
    return;

  QPoint offset = qtGetWorkArea(screen).topLeft() - screen->geometry().topLeft();
  if (add < 0)
    offset = -offset;

  if (x) *x += offset.x();
  if (y) *y += offset.y();
}

extern "C" IUP_SDK_API void iupdrvGetScreenSize(int* width, int* height)
{
  QScreen* screen = QGuiApplication::primaryScreen();

  if (screen)
  {
    QRect area = qtGetWorkArea(screen);
    *width = area.width();
    *height = area.height();
  }
  else
  {
    *width = 800;
    *height = 600;
  }
}

extern "C" IUP_SDK_API void iupdrvGetFullSize(int* width, int* height)
{
  QScreen* screen = QGuiApplication::primaryScreen();

  if (screen)
  {
    QRect geom = screen->geometry();
    *width = geom.width();
    *height = geom.height();
  }
  else
  {
    *width = 800;
    *height = 600;
  }
}

extern "C" IUP_SDK_API int iupdrvGetScreenDepth(void)
{
  QScreen* screen = QGuiApplication::primaryScreen();

  if (screen)
    return screen->depth();

  return 24;
}

extern "C" IUP_SDK_API double iupdrvGetScreenDpi(void)
{
  QScreen* screen = QGuiApplication::primaryScreen();

  if (screen)
  {
    /* IUP sizes want the logical DPI setting, not the panel's physical DPI */
    qreal dpi_x = screen->logicalDotsPerInchX();
    qreal dpi_y = screen->logicalDotsPerInchY();

    return (dpi_x + dpi_y) / 2.0;
  }

  return 96.0;
}

extern "C" IUP_SDK_API double iupdrvGetScreenScale(void)
{
  QScreen* screen = QGuiApplication::primaryScreen();
  return screen ? screen->devicePixelRatio() : 1.0;
}

extern "C" IUP_SDK_API double iupdrvGetDevicePixelRatio(void)
{
  return iupdrvGetScreenScale();
}

/****************************************************************************
 * Cursor and Keyboard State
 ****************************************************************************/

extern "C" IUP_SDK_API void iupdrvGetCursorPos(int* x, int* y)
{
  QPoint pos = QCursor::pos();

  if (x) *x = pos.x();
  if (y) *y = pos.y();

  iupdrvAddScreenOffset(x, y, -1);
}

extern "C" IUP_SDK_API void iupdrvGetLockKeyState(char* key)
{
  key[0] = key[1] = key[2] = ' ';
  key[3] = 0;

#if defined(Q_OS_WIN)
  if (GetKeyState(VK_CAPITAL) & 1) key[0] = 'C';
  if (GetKeyState(VK_NUMLOCK) & 1) key[1] = 'N';
  if (GetKeyState(VK_SCROLL) & 1) key[2] = 'S';
#elif defined(IUP_QT_HAS_X11_APP)
  if (QGuiApplication::platformName() != QLatin1String("xcb"))
    return;

  auto* x11_app = qGuiApp->nativeInterface<QNativeInterface::QX11Application>();
  Display* xdisplay = x11_app ? x11_app->display() : nullptr;
  if (!xdisplay)
    return;

#ifdef IUPX11_USE_DLOPEN
  if (iupX11Open())
    iupX11GetLockKeyState(xdisplay, key);
#else
  static const char* names[3] = {"Caps Lock", "Num Lock", "Scroll Lock"};
  static const char letters[3] = {'C', 'N', 'S'};
  for (int i = 0; i < 3; i++)
  {
    Atom atom = XInternAtom(xdisplay, names[i], True);
    Bool on = False;
    if (atom && XkbGetNamedIndicator(xdisplay, atom, nullptr, &on, nullptr, nullptr) && on)
      key[i] = letters[i];
  }
#endif
#endif
}

extern "C" IUP_SDK_API void iupdrvGetKeyState(char* key)
{
  Qt::KeyboardModifiers modifiers = QGuiApplication::keyboardModifiers();

  /* Shift */
  if (modifiers & Qt::ShiftModifier)
    key[0] = 'S';
  else
    key[0] = ' ';

  if (modifiers & Qt::ControlModifier)
    key[1] = 'C';
  else
    key[1] = ' ';

  /* Alt */
  if (modifiers & Qt::AltModifier)
    key[2] = 'A';
  else
    key[2] = ' ';

  if (modifiers & Qt::MetaModifier)
    key[3] = 'Y';
  else
    key[3] = ' ';

  key[4] = 0;
}

/****************************************************************************
 * System Information
 ****************************************************************************/

extern "C" IUP_SDK_API char* iupdrvGetComputerName(void)
{
  QString hostname = QSysInfo::machineHostName();
  return iupStrReturnStr(hostname.toUtf8().constData());
}

extern "C" IUP_SDK_API char* iupdrvGetUserName(void)
{
#ifdef _WIN32
  wchar_t name[257];
  DWORD size = 257;
  if (GetUserNameW(name, &size))
    return iupStrReturnStr(QString::fromWCharArray(name).toUtf8().constData());

  QString username = qgetenv("USERNAME");
  return iupStrReturnStr(username.isEmpty() ? "unknown" : username.toUtf8().constData());
#else
  struct passwd* pwd = getpwuid(getuid());
  const char* username = (pwd && pwd->pw_name && pwd->pw_name[0]) ? pwd->pw_name : getenv("USER");

  if (username)
    return iupStrReturnStr(username);

  return iupStrReturnStr("unknown");
#endif
}

/****************************************************************************
 * Additional System Info
 ****************************************************************************/

extern "C" IUP_SDK_API char* iupdrvGetSystemName(void)
{
#if defined(Q_OS_MACOS)
  return iupStrReturnStr("macOS");
#elif defined(Q_OS_WIN)
  QOperatingSystemVersion os = QOperatingSystemVersion::current();
  if (os.majorVersion() == 10)
    return iupStrReturnStr(os.microVersion() >= 22000 ? "Win11" : "Win10");
  return iupStrReturnStr("Windows");
#else
  struct utsname un;
  if (uname(&un) == 0)
    return iupStrReturnStr(un.sysname);
  return iupStrReturnStr(QSysInfo::kernelType().toUtf8().constData());
#endif
}

extern "C" IUP_SDK_API char* iupdrvGetSystemVersion(void)
{
#ifdef Q_OS_MACOS
  QString os_version = QSysInfo::productVersion();
#else
  QString os_version = QSysInfo::kernelVersion();
#endif
  return iupStrReturnStr(os_version.toUtf8().constData());
}

/****************************************************************************
 * Directory and File Functions
 ****************************************************************************/

extern "C" IUP_SDK_API char* iupdrvGetCurrentDirectory(void)
{
  QDir current = QDir::current();
  QByteArray path = current.absolutePath().toUtf8();
  char* buffer = iupStrGetMemory(path.length() + 1);
  iupStrCopyN(buffer, path.length() + 1, path.constData());
  return buffer;
}

extern "C" IUP_SDK_API int iupdrvSetCurrentDirectory(const char* dir)
{
  return QDir::setCurrent(QString::fromUtf8(dir)) ? 1 : 0;
}

extern "C" IUP_SDK_API int iupdrvGetPreferencePath(char* filename, const char* app_name, int use_system)
{
  if (!app_name || !app_name[0])
  {
    filename[0] = '\0';
    return 0;
  }

  if (use_system)
  {
    char root[10240];
    if (!iupdrvGetUserDir(root, sizeof(root), IUP_USER_DIR_CONFIG))
    {
      filename[0] = '\0';
      return 0;
    }
    QString app_dir = QString::fromUtf8(root) + "/" + QString::fromUtf8(app_name);
    QDir dir(app_dir);
    if (!dir.exists())
      dir.mkpath(".");

#ifdef _WIN32
    QString config_file = app_dir + "/config.cfg";
#else
    QString config_file = app_dir + "/config";
#endif

    QByteArray path_bytes = config_file.toUtf8();
    iupStrCopyN(filename, 10240, path_bytes.constData());
    return 1;
  }

  QString home_dir = QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
  if (home_dir.isEmpty())
  {
    filename[0] = '\0';
    return 0;
  }

#ifdef _WIN32
  QString config_file = home_dir + "/" + QString::fromUtf8(app_name) + ".cfg";
#else
  QString config_file = home_dir + "/." + QString::fromUtf8(app_name);
#endif

  QByteArray path_bytes = config_file.toUtf8();
  iupStrCopyN(filename, 10240, path_bytes.constData());
  return 1;
}

extern "C" IUP_SDK_API int iupdrvGetUserDir(char* path, int size, int kind)
{
  if (!path || size <= 0) return 0;
  path[0] = '\0';

  QStandardPaths::StandardLocation loc;
  switch (kind)
  {
    case IUP_USER_DIR_CACHE:  loc = QStandardPaths::GenericCacheLocation; break;
    case IUP_USER_DIR_DATA:   loc = QStandardPaths::GenericDataLocation; break;
    case IUP_USER_DIR_CONFIG: loc = QStandardPaths::GenericConfigLocation; break;
    case IUP_USER_DIR_TEMP:   loc = QStandardPaths::TempLocation; break;
    default: return 0;
  }

  QString root = QStandardPaths::writableLocation(loc);
  if (root.isEmpty()) return 0;

  QByteArray bytes = root.toUtf8();
  iupStrCopyN(path, size, bytes.constData());
  return 1;
}

/****************************************************************************
 * Locale Information
 ****************************************************************************/

extern "C" IUP_SDK_API char* iupdrvLocaleInfo(void)
{
#ifndef _WIN32
  return iupStrReturnStr(nl_langinfo(CODESET));
#else
  UINT codepage = GetACP();
  if (codepage == CP_UTF8)
    return const_cast<char*>("UTF-8");
  return iupStrReturnStrf("CP%u", codepage);
#endif
}

extern "C" IUP_SDK_API char* iupdrvExeFileName(void)
{
  QByteArray path = QCoreApplication::applicationFilePath().toUtf8();
  if (path.isEmpty())
    return nullptr;
  return iupStrReturnStr(path.constData());
}

extern "C" IUP_SDK_API char* iupdrvLanguageInfo(void)
{
#if defined(_WIN32)
  WCHAR wname[LOCALE_NAME_MAX_LENGTH];
  char name[LOCALE_NAME_MAX_LENGTH];

  if (!LCIDToLocaleName(MAKELCID(GetUserDefaultUILanguage(), SORT_DEFAULT), wname, LOCALE_NAME_MAX_LENGTH, 0))
    return nullptr;
  if (!WideCharToMultiByte(CP_UTF8, 0, wname, -1, name, sizeof(name), nullptr, nullptr))
    return nullptr;
  return iupStrLanguageTag(name);
#elif defined(__APPLE__)
  char name[64];
  char* tag = nullptr;
  CFArrayRef languages = CFLocaleCopyPreferredLanguages();

  if (!languages)
    return nullptr;
  if (CFArrayGetCount(languages) > 0 &&
      CFStringGetCString(static_cast<CFStringRef>(CFArrayGetValueAtIndex(languages, 0)), name, sizeof(name), kCFStringEncodingUTF8))
    tag = iupStrLanguageTag(name);
  CFRelease(languages);
  return tag;
#elif defined(__HAIKU__)
  BMessage languages;
  const char* language;

  if (BLocaleRoster::Default()->GetPreferredLanguages(&languages) != B_OK)
    return nullptr;
  if (languages.FindString("language", 0, &language) != B_OK)
    return nullptr;
  return iupStrLanguageTag(language);
#else
  return iupStrLanguageTagFromEnv();
#endif
}

/****************************************************************************
 * Logging Functions
 ****************************************************************************/

extern "C" IUP_API void IupLogV(const char* type, const char* format, va_list arglist)
{
  char buffer[2048];
  vsnprintf(buffer, sizeof(buffer), format, arglist);

  QtMsgType msg_type = QtDebugMsg;

  if (iupStrEqualNoCase(type, "DEBUG"))
    msg_type = QtDebugMsg;
  else if (iupStrEqualNoCase(type, "INFO"))
    msg_type = QtInfoMsg;
  else if (iupStrEqualNoCase(type, "WARNING"))
    msg_type = QtWarningMsg;
  else if (iupStrEqualNoCase(type, "ERROR") || iupStrEqualNoCase(type, "CRITICAL") ||
           iupStrEqualNoCase(type, "ALERT") || iupStrEqualNoCase(type, "EMERGENCY"))
    msg_type = QtCriticalMsg;

  qt_message_output(msg_type, QMessageLogContext(), QString::fromUtf8(buffer));
}

extern "C" IUP_API void IupLog(const char* type, const char* format, ...)
{
  va_list arglist;
  va_start(arglist, format);
  IupLogV(type, format, arglist);
  va_end(arglist);
}
