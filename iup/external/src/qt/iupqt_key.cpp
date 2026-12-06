/** \file
 * \brief Qt Driver Keyboard Mapping
 *
 * See Copyright Notice in "iup.h"
 */

#include <Qt>
#include <QKeyEvent>
#include <QWidget>
#include <QVariant>
#include <QApplication>

extern "C" {
#include "iup.h"
#include "iupkey.h"
#include "iup_object.h"
#include "iup_key.h"
#include "iup_str.h"
#include "iup_drv.h"
}

#include "iupqt_drv.h"

#if QT_VERSION >= QT_VERSION_CHECK(6, 2, 0) && !defined(Q_OS_WIN) && !defined(Q_OS_MACOS) && !defined(Q_OS_HAIKU)
  #include <QtGui/qguiapplication_platform.h>
  #define IUP_QT_HAS_X11_APP 1
#endif

#if defined(IUP_QT_HAS_X11_APP) && defined(IUPX11_USE_DLOPEN)
extern "C" {
#include "iupunix_x11.h"
}
#endif


/****************************************************************************
 * Key Mapping Structures
 ****************************************************************************/

typedef struct _Iqt2iupkey
{
  int qtkey;
  int iupcode;
} Iqt2iupkey;

static Iqt2iupkey keypad_remap[] = {
  { Qt::Key_0,        K_KP_0  },
  { Qt::Key_1,        K_KP_1  },
  { Qt::Key_2,        K_KP_2  },
  { Qt::Key_3,        K_KP_3  },
  { Qt::Key_4,        K_KP_4  },
  { Qt::Key_5,        K_KP_5  },
  { Qt::Key_6,        K_KP_6  },
  { Qt::Key_7,        K_KP_7  },
  { Qt::Key_8,        K_KP_8  },
  { Qt::Key_9,        K_KP_9  },
  { Qt::Key_Asterisk, K_KP_MULT },
  { Qt::Key_Plus,     K_KP_PLUS     },
  { Qt::Key_Minus,    K_KP_MINUS    },
  { Qt::Key_Period,   K_KP_DECIMAL   },
  { Qt::Key_Slash,    K_KP_DIV    },
  { Qt::Key_Comma,    K_KP_SEP    },
  { Qt::Key_F1,       K_F1   },
  { Qt::Key_F2,       K_F2   },
  { Qt::Key_F3,       K_F3   },
  { Qt::Key_F4,       K_F4   },
  { Qt::Key_Space,    K_SP   },
  { Qt::Key_Tab,      K_TAB  },
  { Qt::Key_Equal,    K_KP_EQUAL},
  { Qt::Key_Enter,    K_KP_CR   },
  { Qt::Key_Return,   K_KP_CR   },
  { Qt::Key_Home,     K_KP_HOME },
  { Qt::Key_Up,       K_KP_UP   },
  { Qt::Key_PageUp,   K_KP_PGUP },
  { Qt::Key_Left,     K_KP_LEFT },
  { Qt::Key_Clear,    K_KP_MIDDLE},
  { Qt::Key_Right,    K_KP_RIGHT},
  { Qt::Key_End,      K_KP_END  },
  { Qt::Key_Down,     K_KP_DOWN },
  { Qt::Key_PageDown, K_KP_PGDN },
  { Qt::Key_Insert,   K_KP_INS  },
  { Qt::Key_Delete,   K_KP_DEL  },
};

static Iqt2iupkey other_remap[] = {
  { Qt::Key_Backspace,  K_BS  },
  { Qt::Key_Tab,        K_TAB },
  { Qt::Key_Backtab,    K_TAB },
  { Qt::Key_Return,     K_CR  },
  { Qt::Key_Enter,      K_CR  },
  { Qt::Key_Escape,     K_ESC },
  { Qt::Key_Pause,      K_PAUSE },
  { Qt::Key_Print,      K_Print },
  { Qt::Key_Menu,       K_Menu },
  { Qt::Key_Help,       K_HELP },

  { Qt::Key_Dead_Tilde,      K_tilde },
  { Qt::Key_Dead_Acute,      K_acute },
  { Qt::Key_Dead_Grave,      K_grave },
  { Qt::Key_Dead_Circumflex, K_circum },
  { Qt::Key_Dead_Diaeresis,  K_diaeresis },

  { Qt::Key_F1,  K_F1  },
  { Qt::Key_F2,  K_F2  },
  { Qt::Key_F3,  K_F3  },
  { Qt::Key_F4,  K_F4  },
  { Qt::Key_F5,  K_F5  },
  { Qt::Key_F6,  K_F6  },
  { Qt::Key_F7,  K_F7  },
  { Qt::Key_F8,  K_F8  },
  { Qt::Key_F9,  K_F9  },
  { Qt::Key_F10, K_F10 },
  { Qt::Key_F11, K_F11 },
  { Qt::Key_F12, K_F12 },
  { Qt::Key_F13, K_F13 },
  { Qt::Key_F14, K_F14 },
  { Qt::Key_F15, K_F15 },
  { Qt::Key_F16, K_F16 },
  { Qt::Key_F17, K_F17 },
  { Qt::Key_F18, K_F18 },
  { Qt::Key_F19, K_F19 },
  { Qt::Key_F20, K_F20 },

  { Qt::Key_Home,     K_HOME },
  { Qt::Key_Left,     K_LEFT },
  { Qt::Key_Up,       K_UP   },
  { Qt::Key_Right,    K_RIGHT},
  { Qt::Key_Down,     K_DOWN },
  { Qt::Key_PageUp,   K_PGUP },
  { Qt::Key_PageDown, K_PGDN },
  { Qt::Key_End,      K_END  },
  { Qt::Key_Insert,   K_INS  },
  { Qt::Key_Delete,   K_DEL  },
  { Qt::Key_Clear,    K_MIDDLE },

  { Qt::Key_NumLock,    K_NUM    },
  { Qt::Key_ScrollLock, K_SCROLL },
  { Qt::Key_CapsLock,   K_CAPS   },

  { Qt::Key_Shift,   K_LSHIFT },
  { Qt::Key_Control, K_LCTRL  },
  { Qt::Key_Alt,     K_LALT   },
  { Qt::Key_AltGr,   K_RALT   },
  { Qt::Key_Super_L, K_LSUPER },
  { Qt::Key_Super_R, K_RSUPER },
};

/****************************************************************************
 * Key Encoding (IUP to Qt)
 ****************************************************************************/

extern "C" IUP_SDK_API void iupdrvKeyEncode(int key, unsigned int* keyval, unsigned int* state)
{
  int base = iup_XkeyBase(key);
  int i, count;

  *keyval = static_cast<unsigned int>(base);
  *state = 0;

  if (base >= K_a && base <= K_z)
    *keyval = static_cast<unsigned int>(iup_toupper(base));
  else if (base >= 0xA0 && (base < 0xFF00 || base > 0xFFFF))
    *keyval = static_cast<unsigned int>(QChar::toUpper(static_cast<char32_t>(base)));

  count = sizeof(other_remap) / sizeof(other_remap[0]);
  for (i = 0; i < count; i++)
  {
    if (other_remap[i].iupcode == base)
    {
      *keyval = other_remap[i].qtkey;
      break;
    }
  }

  count = sizeof(keypad_remap) / sizeof(keypad_remap[0]);
  for (i = 0; i < count; i++)
  {
    if (keypad_remap[i].iupcode == base && base >= K_KP_CR && base <= K_KP_EQUAL)
    {
      *keyval = keypad_remap[i].qtkey;
      *state |= Qt::KeypadModifier;
      break;
    }
  }

  if (iup_isCtrlXkey(key))
    *state |= Qt::ControlModifier;

  if (iup_isAltXkey(key))
    *state |= Qt::AltModifier;

  if (iup_isSysXkey(key))
    *state |= Qt::MetaModifier;

  if (iup_isShiftXkey(key))
    *state |= Qt::ShiftModifier;
}


/****************************************************************************
 * Key Mapping (Qt to IUP)
 ****************************************************************************/

static int qtKeyMap2Iup(int keyval, Qt::KeyboardModifiers modifiers)
{
  int code = keyval;

  if (modifiers & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
  {
    if (keyval >= K_a && keyval <= K_z)
      code = iup_toupper(keyval);
    else if (keyval == K_ccedilla)
      code = K_Ccedilla;
  }

  if (modifiers & Qt::ShiftModifier)
  {
    if ((keyval < K_exclam || keyval > K_tilde) ||
        (modifiers & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)))
      code = iup_XkeyShift(code);
  }

  if (modifiers & Qt::ControlModifier)
    code = iup_XkeyCtrl(code);

  if (modifiers & Qt::AltModifier)
    code = iup_XkeyAlt(code);

  if (modifiers & Qt::MetaModifier)
    code = iup_XkeySys(code);

  return code;
}

/****************************************************************************
 * Key Decoding (Qt event to IUP code)
 ****************************************************************************/

static int qtKeyScanCode(QKeyEvent* evt)
{
#if defined(Q_OS_WIN)
  quint32 sc = evt->nativeScanCode();
  if (evt->key() == Qt::Key_Pause)
    return 0xE046;
  if (evt->key() == Qt::Key_NumLock)
    return 0x45;
  return iupKeyScanCodeFromWin((int)(sc & 0xFF), (sc & 0x100) != 0);
#elif defined(Q_OS_MACOS)
  return iupKeyScanCodeFromMac((int)evt->nativeVirtualKey());
#else
  return iupKeyScanCodeFromEvdev((int)evt->nativeScanCode() - 8);
#endif
}

static int qtKeyDecode(QKeyEvent* evt)
{
  int key = evt->key();
  Qt::KeyboardModifiers modifiers = evt->modifiers();
  if (key == Qt::Key_Backtab)
    modifiers |= Qt::ShiftModifier;

#ifndef Q_OS_MACOS
  if (key == Qt::Key_Meta)
    key = (qtKeyScanCode(evt) == 0xE05C) ? Qt::Key_Super_R : Qt::Key_Super_L;
#endif

  bool remapped = false;
  if (modifiers & Qt::KeypadModifier)
  {
    int count = sizeof(keypad_remap) / sizeof(keypad_remap[0]);
    for (int i = 0; i < count; i++)
    {
      if (keypad_remap[i].qtkey == key)
      {
        key = keypad_remap[i].iupcode;
        remapped = true;
        break;
      }
    }
  }
  if (!remapped)
  {
    int count = sizeof(other_remap) / sizeof(other_remap[0]);
    for (int i = 0; i < count; i++)
    {
      if (other_remap[i].qtkey == key)
      {
        key = other_remap[i].iupcode;
        break;
      }
    }
  }

  {
    int sc = qtKeyScanCode(evt);
    if (key == K_LSHIFT && sc == 0x36)
      key = K_RSHIFT;
    else if (key == K_LCTRL && sc == 0xE01D)
      key = K_RCTRL;
    else if (key == K_LALT && sc == 0xE038)
      key = K_RALT;
  }

  QString text = evt->text();
  if (text.length() == 1 && !(modifiers & (Qt::ControlModifier | Qt::KeypadModifier)))
  {
    QChar ch = text[0];
    if (ch.isPrint() && ch.unicode() < 128)
      key = ch.unicode();
  }

  if ((modifiers & (Qt::ControlModifier | Qt::MetaModifier)) && key > 0xFF && key <= 0x10FFFF && (key < 0xFF00 || key > 0xFFFF))
  {
#if defined(Q_OS_WIN)
    quint32 vk = evt->nativeVirtualKey();
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9'))
      key = static_cast<int>(vk >= 'A' ? vk + ('a' - 'A') : vk);
#elif defined(IUP_QT_HAS_X11_APP) && defined(IUPX11_USE_DLOPEN)
    if (QGuiApplication::platformName() == QLatin1String("xcb") && iupX11Open())
    {
      auto* x11_app = qGuiApp->nativeInterface<QNativeInterface::QX11Application>();
      unsigned long latin = x11_app ? iupX11KeycodeLatinKeysym(x11_app->display(), evt->nativeScanCode()) : 0;
      if (latin)
        key = static_cast<int>(latin);
    }
#endif
  }

  if (key >= 0xA0 && key <= 0x10FFFF && (key < 0xFF00 || key > 0xFFFF))
  {
    auto ucs4 = text.toUcs4();
    if (ucs4.size() == 1 && ucs4[0] >= 0xA0 && QChar::isPrint(static_cast<char32_t>(ucs4[0])))
      key = static_cast<int>(ucs4[0]);
    else if (!(modifiers & Qt::ShiftModifier))
      key = static_cast<int>(QChar::toLower(static_cast<char32_t>(key)));
  }

  return qtKeyMap2Iup(key, modifiers);
}

/****************************************************************************
 * Key Event Handlers (exported to C)
 ****************************************************************************/

static int iupObjectIsNativeContainer(Ihandle* ih)
{
  if (ih->iclass->childtype != IUP_CHILDNONE &&
      ih->iclass->nativetype != IUP_TYPEVOID)
    return 1;
  else
    return 0;
}

/* a commit consumed by TEXTINPUT_CB suppresses the K_ANY for that key */
static int qtKeyTextInput(QKeyEvent* evt, Ihandle* ih)
{
  if (!IupGetCallback(ih, "TEXTINPUT_CB"))
    return 0;
  if (evt->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
    return 0;
  if (evt->modifiers() & Qt::KeypadModifier)
    return 0;
  QString text = evt->text();
  if (text.isEmpty())
    return 0;
  QChar ch = text.at(0);
  if (ch.unicode() < 0x20 || ch.unicode() == 0x7F)
    return 0;
  return iupKeyCallTextInputCb(ih, text.toUtf8().constData()) == IUP_IGNORE;
}

static QKeyEvent* qt_routed_tab = nullptr;
static quint64 qt_routed_tab_time = 0;
static int qt_routed_tab_key = 0;

static bool qtKeyIsRoutedTab(QKeyEvent* evt)
{
  return evt == qt_routed_tab && evt->timestamp() == qt_routed_tab_time && evt->key() == qt_routed_tab_key;
}

IUP_DRV_API bool iupqtKeyRouteTab(QObject* receiver, QKeyEvent* evt)
{
  if (!qtKeyIsRoutedTab(evt))
    qt_routed_tab = nullptr;

  if ((evt->key() != Qt::Key_Tab && evt->key() != Qt::Key_Backtab) ||
      (evt->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) ||
      !receiver->isWidgetType() || qtKeyIsRoutedTab(evt))
    return false;

  for (QWidget* widget = static_cast<QWidget*>(receiver); widget; widget = widget->parentWidget())
  {
    QVariant v = widget->property("_iup_ih");
    if (!v.isValid())
      continue;

    auto* ih = reinterpret_cast<Ihandle*>(v.value<quintptr>());
    if (!iupObjectCheck(ih))
      return false;

    if (iupqtKeyPressEvent(widget, evt, ih) || !iupObjectCheck(ih))
      return true;
    qt_routed_tab = evt;
    qt_routed_tab_time = evt->timestamp();
    qt_routed_tab_key = evt->key();
    return false;
  }
  return false;
}

IUP_DRV_API int iupqtKeyPressEvent(QWidget* widget, QKeyEvent* evt, Ihandle* ih)
{
  int result;
  int code;

  if (qtKeyIsRoutedTab(evt))
  {
    qt_routed_tab = nullptr;
    return 0;
  }

  if (qtKeyTextInput(evt, ih))
    return 1;

  code = qtKeyDecode(evt);
  if (code == 0)
    return 0;

  /* Avoid duplicate calls if a child of a native container has focus */
  if (iupObjectIsNativeContainer(ih))
  {
    QWidget* focused = QApplication::focusWidget();
    if (focused && focused != widget)
      return 0;
  }

  iupKeySetScanCode(qtKeyScanCode(evt));
  result = iupKeyCallKeyCb(ih, code);
  if (result == IUP_CLOSE)
  {
    IupExitLoop();
    return 0;
  }
  if (result == IUP_IGNORE)
    return 1;

  /* In the previous callback the dialog could be destroyed */
  if (iupObjectCheck(ih))
  {
    /* This is called only for canvas */
    if (ih->iclass->nativetype == IUP_TYPECANVAS)
    {
      result = iupKeyCallKeyPressCb(ih, code, 1);
      if (result == IUP_CLOSE)
      {
        IupExitLoop();
        return 0;
      }
      if (result == IUP_IGNORE)
        return 1;
    }

    if (evt->modifiers() & Qt::AltModifier)
    {
      int base_code = iup_XkeyBase(code);
      if (base_code < 128 && iupKeyProcessMnemonic(ih, base_code))
        return 1;
    }

    if (iupKeyProcessNavigation(ih, code, evt->modifiers() & Qt::ShiftModifier))
      return 1;

    if (code == K_F1)
    {
      Icallback cb = IupGetCallback(ih, "HELP_CB");
      if (cb)
      {
        if (cb(ih) == IUP_CLOSE)
          IupExitLoop();
      }
    }
  }

  return 0;
}

IUP_DRV_API int iupqtKeyReleaseEvent(QWidget* widget, QKeyEvent* evt, Ihandle* ih)
{
  /* This is called only for canvas */
  int result;
  int code = qtKeyDecode(evt);
  if (code == 0)
    return 0;

  iupKeySetScanCode(qtKeyScanCode(evt));
  result = iupKeyCallKeyPressCb(ih, code, 0);
  if (result == IUP_CLOSE)
  {
    IupExitLoop();
    return 0;
  }
  if (result == IUP_IGNORE)
    return 1;

  (void)widget;
  return 0;
}

/****************************************************************************
 * Button/Key Status String
 ****************************************************************************/

IUP_DRV_API void iupqtButtonKeySetStatus(Qt::KeyboardModifiers modifiers, Qt::MouseButtons buttons, int button, char* status, int doubleclick)
{
  if (modifiers & Qt::ShiftModifier)
    iupKEY_SETSHIFT(status);

  if (modifiers & Qt::ControlModifier)
    iupKEY_SETCONTROL(status);

  if ((buttons & Qt::LeftButton) || button == 1)
    iupKEY_SETBUTTON1(status);

  if ((buttons & Qt::MiddleButton) || button == 2)
    iupKEY_SETBUTTON2(status);

  if ((buttons & Qt::RightButton) || button == 3)
    iupKEY_SETBUTTON3(status);

  if ((buttons & Qt::XButton1) || button == 4)
    iupKEY_SETBUTTON4(status);

  if ((buttons & Qt::XButton2) || button == 5)
    iupKEY_SETBUTTON5(status);

  if (modifiers & Qt::AltModifier)
    iupKEY_SETALT(status);

  if (modifiers & Qt::MetaModifier)
    iupKEY_SETSYS(status);

  if (doubleclick)
    iupKEY_SETDOUBLE(status);
}
