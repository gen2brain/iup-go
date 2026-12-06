/** \file
 * \brief GTK Driver keyboard mapping
 *
 * See Copyright Notice in "iup.h"
 */

#include <gtk/gtk.h>
#if !GTK_CHECK_VERSION(3, 0, 0)
#include <gdk/gdkkeysyms.h>
#endif

#include "iup.h"
#include "iupkey.h"

#include "iup_object.h"
#include "iup_key.h"
#include "iup_str.h"
#include "iup_attrib.h"
#include "iup_canvas.h"

#include "iup_drv.h"
#include "iupgtk_drv.h"


typedef struct _Igtk2iupkey
{
  guint keyval;
  int iupcode;
} Igtk2iupkey;

static Igtk2iupkey keypad_remap[] = {
  { GDK_KEY_KP_F1,        K_F1       },
  { GDK_KEY_KP_F2,        K_F2       },
  { GDK_KEY_KP_F3,        K_F3       },
  { GDK_KEY_KP_F4,        K_F4       },
  { GDK_KEY_KP_Space,     K_SP       },
  { GDK_KEY_KP_Tab,       K_TAB      },
};

static Igtk2iupkey other_remap[] = {
  { GDK_KEY_BackSpace,       K_BS        },
  { GDK_KEY_Tab,             K_TAB       },
  { GDK_KEY_ISO_Left_Tab,    K_TAB       },
  { GDK_KEY_Return,          K_CR        },
  { 0xFE03,                  K_RALT      },
  { GDK_KEY_dead_tilde,      K_tilde     },
  { GDK_KEY_dead_acute,      K_acute     },
  { GDK_KEY_dead_grave,      K_grave     },
  { GDK_KEY_dead_circumflex, K_circum    },
  { GDK_KEY_dead_diaeresis,  K_diaeresis },
};

IUP_SDK_API void iupdrvKeyEncode(int key, unsigned int* keyval, unsigned int* state)
{
  *keyval = (unsigned int)iup_XkeyBase(key);

  /* Only need to un-remap these */
  if (*keyval == K_BS)  *keyval = GDK_KEY_BackSpace;
  if (*keyval == K_TAB) *keyval = GDK_KEY_Tab;
  if (*keyval == K_CR)  *keyval = GDK_KEY_Return;
  if (*keyval > 0xFF && (*keyval < 0xFF00 || *keyval > 0xFFFF))
    *keyval = gdk_unicode_to_keyval(*keyval);

  *state = 0;
  if (iup_isCtrlXkey(key))
    *state |= GDK_CONTROL_MASK;

  if (iup_isAltXkey(key))
    *state |= GDK_MOD1_MASK;

  if (iup_isSysXkey(key))
    *state |= GDK_MOD4_MASK;

  if (iup_isShiftXkey(key))
    *state |= GDK_SHIFT_MASK;
}

static int gtkKeyMap2Iup(guint keyval, int state)
{
  int code = (int)keyval;

  if (state & (GDK_CONTROL_MASK|GDK_MOD1_MASK|GDK_MOD5_MASK|GDK_MOD4_MASK))
  {
    /* If it has some of the other modifiers then use upper case version */
    if (keyval >= K_a && keyval <= K_z)
      code = iup_toupper(keyval);
    else if (keyval==K_ccedilla)
      code = K_Ccedilla;
  }

  if (state & GDK_SHIFT_MASK)  /* Shift */
  {
    /* only add Shift modifiers for non-ASCii codes, except for K_SP and bellow,
       and except when other modifiers are used */
    if ((keyval < K_exclam || keyval > K_tilde) ||
        (state & (GDK_CONTROL_MASK|GDK_MOD1_MASK|GDK_MOD5_MASK|GDK_MOD4_MASK)))
      code = iup_XkeyShift(code);
  }

  if (state & GDK_CONTROL_MASK)   /* Ctrl */
    code = iup_XkeyCtrl(code);

  if (state & GDK_MOD1_MASK ||
      state & GDK_MOD5_MASK)      /* Alt */
    code = iup_XkeyAlt(code);

  if (state & GDK_MOD4_MASK)      /* Apple/Win */
    code = iup_XkeySys(code);

  return code;
}

static guint gtkKeyLatinKeyval(guint keycode)
{
  GdkKeymapKey* keys = NULL;
  guint* keyvals = NULL;
  guint latin = 0;
  gint n, i, group = -1;

  if (!gdk_keymap_get_entries_for_keycode(gdk_keymap_get_for_display(gdk_display_get_default()), keycode, &keys, &keyvals, &n))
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

IUP_DRV_API int iupgtkKeyDecode(GdkEventKey* evt)
{
  int i;
  guint keyval = evt->keyval;

  if ((evt->state & GDK_MOD2_MASK) && /* NumLock */
      (keyval >= GDK_KEY_KP_Home) &&
      (keyval <= GDK_KEY_KP_Delete))
  {
    /* remap to numeric keys */
    guint remap_numkey[] = {GDK_KEY_KP_7, GDK_KEY_KP_4, GDK_KEY_KP_8, GDK_KEY_KP_6, GDK_KEY_KP_2, GDK_KEY_KP_9, GDK_KEY_KP_3, GDK_KEY_KP_1, GDK_KEY_KP_5, GDK_KEY_KP_0, GDK_KEY_KP_Decimal};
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
    if (evt->state & (GDK_CONTROL_MASK | GDK_MOD4_MASK))
      latin = gtkKeyLatinKeyval(evt->hardware_keycode);
    if (latin)
      keyval = latin;
    else
    {
      guint32 unicode = gdk_keyval_to_unicode(keyval);
      if (unicode >= 0xA0 && (unicode < 0xFF00 || unicode > 0xFFFF))
        keyval = unicode;
    }
  }

  return gtkKeyMap2Iup(keyval, evt->state);
}

static int iupObjectIsNativeContainer(Ihandle* ih)
{
  if (ih->iclass->childtype != IUP_CHILDNONE &&
      ih->iclass->nativetype != IUP_TYPEVOID)
    return 1;
  else
    return 0;
}

static void gtkKeyImCommit(GtkIMContext* context, const char* str, Ihandle* ih)
{
  (void)context;
  if (iupKeyCallTextInputCb(ih, str) == IUP_IGNORE)
    iupAttribSet(ih, "_IUPGTK_IM_CONSUMED", "1");
}

static GtkIMContext* gtkKeyGetImContext(GtkWidget* widget, Ihandle* ih)
{
  GtkIMContext* context = (GtkIMContext*)g_object_get_data(G_OBJECT(widget), "_IUP_IM_CONTEXT");
  if (!context)
  {
    context = gtk_im_multicontext_new();
    gtk_im_context_set_client_window(context, iupgtkGetWindow(widget));
    g_signal_connect(context, "commit", G_CALLBACK(gtkKeyImCommit), ih);
    g_object_set_data_full(G_OBJECT(widget), "_IUP_IM_CONTEXT", context, g_object_unref);
    gtk_im_context_focus_in(context);
  }
  return context;
}

/* a commit consumed by TEXTINPUT_CB suppresses the K_ANY for that key */
static gboolean gtkKeyImFilter(GtkWidget* widget, GdkEventKey* evt, Ihandle* ih)
{
  int code;

  if (!IupGetCallback(ih, "TEXTINPUT_CB"))
    return FALSE;
  code = iupgtkKeyDecode(evt);
  if (iup_isKeyPadXkey(code) || iup_isSysXkey(code))
    return FALSE;
  gtk_im_context_filter_keypress(gtkKeyGetImContext(widget, ih), evt);
  if (iupAttribGet(ih, "_IUPGTK_IM_CONSUMED"))
  {
    iupAttribSet(ih, "_IUPGTK_IM_CONSUMED", NULL);
    return TRUE;
  }
  return FALSE;
}

static int gtkKeyScanCode(GdkEventKey* evt)
{
#if defined(_WIN32) && GTK_CHECK_VERSION(3, 22, 0)
  int sc = gdk_event_get_scancode((GdkEvent*)evt);
  return iupKeyScanCodeFromWin(sc & 0xFF, (sc & 0x100) != 0);
#elif defined(__APPLE__)
  return iupKeyScanCodeFromMac(evt->hardware_keycode);
#else
  return iupKeyScanCodeFromEvdev((int)evt->hardware_keycode - 8);
#endif
}

IUP_DRV_API gboolean iupgtkKeyPressEvent(GtkWidget* widget, GdkEventKey* evt, Ihandle* ih)
{
  int result;
  int code;

  if (gtkKeyImFilter(widget, evt, ih))
    return TRUE;

  code = iupgtkKeyDecode(evt);
  if (code == 0)
    return FALSE;

  /* Avoid duplicate calls if a child of a native container contains the focus.
     GTK will call the callback for the child and for the container.
     Ignore the one sent to the parent. For now only IupDialog and IupTabs
     have keyboard signals intercepted.
     */
  if (iupObjectIsNativeContainer(ih))
  {
    GtkWindow* win = (GtkWindow*)IupGetDialog(ih)->handle;
    GtkWidget* widget_focus = gtk_window_get_focus(win);
    if (widget_focus && widget_focus != widget)
    {
      if (GTK_IS_WINDOW(widget) && iupCanvasKeyboardGrabActive(IupGetFocus()))
      {
        gtk_window_propagate_key_event(GTK_WINDOW(widget), evt);
        return TRUE;
      }
      return FALSE;
    }
  }

  iupKeySetScanCode(gtkKeyScanCode(evt));
  result = iupKeyCallKeyCb(ih, code);
  if (result == IUP_CLOSE)
  {
    IupExitLoop();
    return FALSE;
  }
  if (result == IUP_IGNORE)
    return TRUE;

  /* in the previous callback the dialog could be destroyed */
  if (iupObjectCheck(ih))
  {
    /* this is called only for canvas */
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

    if (iupKeyProcessNavigation(ih, code, evt->state & GDK_SHIFT_MASK))
      return TRUE;

    /* compensate the show-help limitation.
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
  }

  (void)widget;
  return FALSE;
}

IUP_DRV_API gboolean iupgtkKeyReleaseEvent(GtkWidget* widget, GdkEventKey* evt, Ihandle* ih)
{
  /* this is called only for canvas */
  int result;
  int code;

  if (gtkKeyImFilter(widget, evt, ih))
    return TRUE;

  code = iupgtkKeyDecode(evt);
  if (code == 0)
    return FALSE;

  iupKeySetScanCode(gtkKeyScanCode(evt));
  result = iupKeyCallKeyPressCb(ih, code, 0);
  if (result == IUP_CLOSE)
  {
    IupExitLoop();
    return FALSE;
  }
  if (result == IUP_IGNORE)
    return TRUE;

  (void)widget;
  return FALSE;
}

IUP_DRV_API void iupgtkButtonKeySetStatus(guint state, unsigned int but, char* status, int doubleclick)
{
  if (state & GDK_SHIFT_MASK)
    iupKEY_SETSHIFT(status);

  if (state & GDK_CONTROL_MASK)
    iupKEY_SETCONTROL(status);

  if ((state & GDK_BUTTON1_MASK) || but==1)
    iupKEY_SETBUTTON1(status);

  if ((state & GDK_BUTTON2_MASK) || but==2)
    iupKEY_SETBUTTON2(status);

  if ((state & GDK_BUTTON3_MASK) || but==3)
    iupKEY_SETBUTTON3(status);

  if ((state & GDK_BUTTON4_MASK) || but==4)
    iupKEY_SETBUTTON4(status);

  if ((state & GDK_BUTTON5_MASK) || but==5)
    iupKEY_SETBUTTON5(status);

  if (state & GDK_MOD1_MASK || state & GDK_MOD5_MASK) /* Alt */
    iupKEY_SETALT(status);

  if (state & GDK_MOD4_MASK) /* Apple/Win */
    iupKEY_SETSYS(status);

  if (doubleclick)
    iupKEY_SETDOUBLE(status);
}
