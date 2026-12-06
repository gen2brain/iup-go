/** \file
 * \brief GTK4 Driver keyboard mapping
 *
 * See Copyright Notice in "iup.h"
 */

#include <gtk/gtk.h>

#include <stdlib.h>
#ifdef _WIN32
#include <windows.h>
#endif

#include "iup.h"
#include "iupkey.h"

#include "iup_object.h"
#include "iup_key.h"
#include "iup_attrib.h"
#include "iup_canvas.h"
#include "iup_str.h"
#include "iup_drv.h"

#include "iupgtk4_drv.h"


typedef struct _Igtk2iupkey
{
  guint keyval;
  int iupcode;
} Igtk2iupkey;

static Igtk2iupkey keypad_remap[] = {
  { GDK_KEY_KP_F1,        K_F1   },
  { GDK_KEY_KP_F2,        K_F2   },
  { GDK_KEY_KP_F3,        K_F3   },
  { GDK_KEY_KP_F4,        K_F4   },
  { GDK_KEY_KP_Space,     K_SP   },
  { GDK_KEY_KP_Tab,       K_TAB  },
};

static Igtk2iupkey other_remap[] = {
  { GDK_KEY_BackSpace,       K_BS  },
  { GDK_KEY_Tab,             K_TAB },
  { GDK_KEY_ISO_Left_Tab,    K_TAB },
  { GDK_KEY_Return,          K_CR  },
  { 0xFE03,                  K_RALT},
  { GDK_KEY_dead_tilde,      K_tilde },
  { GDK_KEY_dead_acute,      K_acute },
  { GDK_KEY_dead_grave,      K_grave },
  { GDK_KEY_dead_circumflex, K_circum},
  { GDK_KEY_dead_diaeresis,  K_diaeresis},
};

IUP_SDK_API void iupdrvKeyEncode(int key, unsigned int* keyval, unsigned int* state)
{
  *keyval = (unsigned int)iup_XkeyBase(key);

  if (*keyval == K_BS)  *keyval = GDK_KEY_BackSpace;
  if (*keyval == K_TAB) *keyval = GDK_KEY_Tab;
  if (*keyval == K_CR)  *keyval = GDK_KEY_Return;
  if (*keyval > 0xFF && (*keyval < 0xFF00 || *keyval > 0xFFFF))
    *keyval = gdk_unicode_to_keyval(*keyval);

  *state = 0;
  if (iup_isCtrlXkey(key))
    *state |= GDK_CONTROL_MASK;

  if (iup_isAltXkey(key))
    *state |= GDK_ALT_MASK;

  if (iup_isSysXkey(key))
    *state |= GDK_SUPER_MASK;

  if (iup_isShiftXkey(key))
    *state |= GDK_SHIFT_MASK;
}

static int gtk4KeyMap2Iup(guint keyval, GdkModifierType state)
{
  int code = (int)keyval;

  if (state & (GDK_CONTROL_MASK|GDK_ALT_MASK|GDK_SUPER_MASK))
  {
    /* If it has some of the other modifiers then use upper case version */
    if (keyval >= K_a && keyval <= K_z)
      code = iup_toupper(keyval);
    else if (keyval==K_ccedilla)
      code = K_Ccedilla;
  }

  if (state & GDK_SHIFT_MASK)
  {
    /* only add Shift modifiers for non-ASCii codes, except for K_SP and bellow, and except when other modifiers are used */
    if ((keyval < K_exclam || keyval > K_tilde) ||
        (state & (GDK_CONTROL_MASK|GDK_ALT_MASK|GDK_SUPER_MASK)))
      code = iup_XkeyShift(code);
  }

  if (state & GDK_CONTROL_MASK)
    code = iup_XkeyCtrl(code);

  if (state & GDK_ALT_MASK)
    code = iup_XkeyAlt(code);

  if (state & GDK_SUPER_MASK)
    code = iup_XkeySys(code);

  return code;
}

static guint gtk4KeyLatinKeyval(guint keycode)
{
  GdkKeymapKey* keys = NULL;
  guint* keyvals = NULL;
  guint latin = 0;
  int n, i, group = -1;

  if (!gdk_display_map_keycode(gdk_display_get_default(), keycode, &keys, &keyvals, &n))
    return 0;

  for (i = 0; i < n; i++)
  {
    if (keys[i].level == 0 && keyvals[i] >= K_exclam && keyvals[i] <= K_tilde && (group < 0 || keys[i].group < group))
    {
      latin = keyvals[i];
      group = keys[i].group;
    }
  }

  g_free(keys);
  g_free(keyvals);
  return latin;
}

IUP_DRV_API int iupgtk4KeyDecode(guint keyval, guint keycode, GdkModifierType state)
{
  int i;

  if ((state & GDK_LOCK_MASK) &&
      (keyval >= GDK_KEY_KP_Home) &&
      (keyval <= GDK_KEY_KP_Delete))
  {
    /* remap to numeric keys */
    guint remap_numkey[] = {GDK_KEY_KP_7, GDK_KEY_KP_4, GDK_KEY_KP_8, GDK_KEY_KP_6, GDK_KEY_KP_2,
                            GDK_KEY_KP_9, GDK_KEY_KP_3, GDK_KEY_KP_1, GDK_KEY_KP_5, GDK_KEY_KP_0, GDK_KEY_KP_Decimal};
    keyval = remap_numkey[keyval-GDK_KEY_KP_Home];
  }

  if (keyval >= 0xFF80 && keyval < 0xFFC0)
  {
    /* remap keypad KeySyms */
    int count = sizeof(keypad_remap)/sizeof(keypad_remap[0]);
    for (i = 0; i < count; i++)
    {
      if (keypad_remap[i].keyval == keyval)
      {
        keyval = (guint)keypad_remap[i].iupcode;
        break;
      }
    }
  }

  {
    /* Other maps */
    int count = sizeof(other_remap)/sizeof(other_remap[0]);
    for (i = 0; i < count; i++)
    {
      if (other_remap[i].keyval == keyval)
      {
        keyval = (guint)other_remap[i].iupcode;
        break;
      }
    }
  }

  if ((keyval > 0xFF && keyval < 0xFE00) || keyval >= 0x1000000)
  {
    guint latin = 0;
    if (state & (GDK_CONTROL_MASK | GDK_SUPER_MASK))
      latin = gtk4KeyLatinKeyval(keycode);
    if (latin)
      keyval = latin;
    else
    {
      guint32 unicode = gdk_keyval_to_unicode(keyval);
      if (unicode >= 0xA0 && (unicode < 0xFF00 || unicode > 0xFFFF))
        keyval = unicode;
    }
  }

  return gtk4KeyMap2Iup(keyval, state);
}

static int iupObjectIsNativeContainer(Ihandle* ih)
{
  if (ih->iclass->childtype != IUP_CHILDNONE &&
      ih->iclass->nativetype != IUP_TYPEVOID)
    return 1;
  else
    return 0;
}

static void gtk4KeyImCommit(GtkIMContext* context, const char* str, Ihandle* ih)
{
  (void)context;
  if (iupKeyCallTextInputCb(ih, str) == IUP_IGNORE)
    iupAttribSet(ih, "_IUPGTK4_IM_CONSUMED", "1");
}

/* a commit consumed by TEXTINPUT_CB suppresses the K_ANY for that key */
static gboolean gtk4KeyImFilter(GtkEventControllerKey* controller, guint keyval, guint keycode, GdkModifierType state, Ihandle* ih)
{
  GtkWidget* widget;
  GtkIMContext* context;
  GdkEvent* event;
  int code;

  if (!IupGetCallback(ih, "TEXTINPUT_CB"))
    return FALSE;
  code = iupgtk4KeyDecode(keyval, keycode, state);
  if (iup_isKeyPadXkey(code) || iup_isSysXkey(code))
    return FALSE;

  widget = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(controller));
  context = (GtkIMContext*)g_object_get_data(G_OBJECT(widget), "_IUP_IM_CONTEXT");
  if (!context)
  {
    context = gtk_im_multicontext_new();
    gtk_im_context_set_client_widget(context, widget);
    g_signal_connect(context, "commit", G_CALLBACK(gtk4KeyImCommit), ih);
    g_object_set_data_full(G_OBJECT(widget), "_IUP_IM_CONTEXT", context, g_object_unref);
    gtk_im_context_focus_in(context);
  }

  event = gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(controller));
  if (event)
    gtk_im_context_filter_keypress(context, event);
  if (iupAttribGet(ih, "_IUPGTK4_IM_CONSUMED"))
  {
    iupAttribSet(ih, "_IUPGTK4_IM_CONSUMED", NULL);
    return TRUE;
  }
  return FALSE;
}

static int gtk4KeyScanCode(guint keycode)
{
#if defined(_WIN32)
  int sc;
  if (keycode == VK_PAUSE)
    return 0xE046;
  sc = (int)MapVirtualKeyW(keycode, MAPVK_VK_TO_VSC_EX);
  return iupKeyScanCodeFromWin(sc & 0xFF, (sc & 0xFF00) != 0);
#elif defined(__APPLE__)
  return iupKeyScanCodeFromMac((int)keycode);
#else
  return iupKeyScanCodeFromEvdev((int)keycode - 8);
#endif
}

IUP_DRV_API gboolean iupgtk4KeyPressEvent(GtkEventControllerKey* controller, guint keyval, guint keycode, GdkModifierType state, Ihandle* ih)
{
  int result;
  int code;
  GtkWidget* widget;

  if (gtk4KeyImFilter(controller, keyval, keycode, state, ih))
    return TRUE;

  code = iupgtk4KeyDecode(keyval, keycode, state);
  if (code == 0)
    return FALSE;

  widget = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(controller));

  /* Avoid duplicate calls if a child of a native container contains the focus.
     GTK will call the callback for the child and for the container. Ignore the one sent to the parent. */
  if (iupObjectIsNativeContainer(ih))
  {
    GtkWindow* win = (GtkWindow*)IupGetDialog(ih)->handle;
    GtkWidget* widget_focus = gtk_window_get_focus(win);
    if (widget_focus && widget_focus != widget)
      return FALSE;
  }

  iupKeySetScanCode(gtk4KeyScanCode(keycode));
  result = iupKeyCallKeyCb(ih, code);
  if (result == IUP_CLOSE)
  {
    IupExitLoop();
    return FALSE;
  }
  if (result == IUP_IGNORE)
  {
    return TRUE;
  }

  if (iupObjectCheck(ih))
  {
    if (ih->iclass->nativetype == IUP_TYPECANVAS)
    {
      result = iupKeyCallKeyPressCb(ih, code, 1);
      if (result == IUP_CLOSE)
      {
        IupExitLoop();
        return FALSE;
      }
      if (result == IUP_IGNORE)
        return TRUE;
    }

    if (iupKeyProcessNavigation(ih, code, state & GDK_SHIFT_MASK))
      return TRUE;

    /* Compensate the show-help limitation.
     * It is not called on F1, only on Shift+F1 and Ctrl+F1. */
    if (code == K_F1)
    {
      Icallback cb = IupGetCallback(ih, "HELP_CB");
      if (cb)
      {
        if (cb(ih) == IUP_CLOSE)
          IupExitLoop();
      }
    }

    if (iupObjectCheck(ih) && iupCanvasKeyboardGrabActive(ih))
      return TRUE;
  }

  return FALSE;
}

IUP_DRV_API gboolean iupgtk4KeyReleaseEvent(GtkEventControllerKey* controller, guint keyval, guint keycode, GdkModifierType state, Ihandle* ih)
{
  int result;
  int code;

  if (gtk4KeyImFilter(controller, keyval, keycode, state, ih))
    return TRUE;

  code = iupgtk4KeyDecode(keyval, keycode, state);

  if (code == 0)
    return FALSE;

  iupKeySetScanCode(gtk4KeyScanCode(keycode));
  result = iupKeyCallKeyPressCb(ih, code, 0);
  if (result == IUP_CLOSE)
  {
    IupExitLoop();
    return FALSE;
  }
  if (result == IUP_IGNORE)
    return TRUE;

  return FALSE;
}

IUP_DRV_API void iupgtk4ButtonKeySetStatus(GdkModifierType state, unsigned int but, char* status, int doubleclick)
{
  if (state & GDK_SHIFT_MASK)
    iupKEY_SETSHIFT(status);

  if (state & GDK_CONTROL_MASK)
    iupKEY_SETCONTROL(status);

  /* Button masks still exist but deprecated, use button number parameter instead */
  if (but==1)
    iupKEY_SETBUTTON1(status);

  if (but==2)
    iupKEY_SETBUTTON2(status);

  if (but==3)
    iupKEY_SETBUTTON3(status);

  if (but==4)
    iupKEY_SETBUTTON4(status);

  if (but==5)
    iupKEY_SETBUTTON5(status);

  if (but == 0)
  {
    if (state & GDK_BUTTON1_MASK)
      iupKEY_SETBUTTON1(status);

    if (state & GDK_BUTTON2_MASK)
      iupKEY_SETBUTTON2(status);

    if (state & GDK_BUTTON3_MASK)
      iupKEY_SETBUTTON3(status);

    if (state & GDK_BUTTON4_MASK)
      iupKEY_SETBUTTON4(status);

    if (state & GDK_BUTTON5_MASK)
      iupKEY_SETBUTTON5(status);
  }

  if (state & GDK_ALT_MASK)
    iupKEY_SETALT(status);

  if (state & GDK_SUPER_MASK)
    iupKEY_SETSYS(status);

  if (doubleclick)
    iupKEY_SETDOUBLE(status);
}

IUP_DRV_API void iupgtk4SetupKeyEvents(GtkWidget* widget, Ihandle* ih)
{
  GtkEventController* key_controller = gtk_event_controller_key_new();
  if (GTK_IS_EDITABLE(widget))
    gtk_event_controller_set_propagation_phase(key_controller, GTK_PHASE_CAPTURE);
  gtk_widget_add_controller(widget, key_controller);
  g_signal_connect(key_controller, "key-pressed", G_CALLBACK(iupgtk4KeyPressEvent), ih);
}
