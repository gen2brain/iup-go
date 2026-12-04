/** \file
 * \brief Motif Driver implementation of iupdrvSetGlobal
 *
 * See Copyright Notice in "iup.h"
 */

#include <Xm/Xm.h>

#include <stdlib.h>
#include <stdio.h>

#include "iup.h"
#include "iupcbs.h"

#include "iup_str.h"
#include "iup_drv.h"
#include "iup_key.h"
#include "iup_singleinstance.h"

#include "iupmot_drv.h"

#ifndef __APPLE__
#include "iupunix_hotkey.h"
#endif


static int mot_dispatchers_set = 0;
static int mot_hotkey_dispatch = 0;
static int mot_keypress_dispatch = 0;
static XtEventDispatchProc motKeyPressEventDispatchProc_OLD = NULL;
static XtEventDispatchProc motKeyReleaseEventDispatchProc_OLD = NULL;
static XtEventDispatchProc motMotionNotifyEventDispatchProc_OLD = NULL;
static XtEventDispatchProc motButtonPressEventDispatchProc_OLD = NULL;
static XtEventDispatchProc motButtonReleaseEventDispatchProc_OLD = NULL;


static void motKeyEventGlobalCallback(XEvent* evt)
{
  IFii cb = (IFii)IupGetFunction("GLOBALKEYPRESS_CB");
  if (cb)
  {
    XKeyEvent* evt_key = (XKeyEvent*)evt;
    int pressed = (evt_key->type==KeyPress)? 1: 0;
    int code = iupmotKeyDecode(evt_key);
    if (code != 0)
      cb(code, pressed);
  }
}

static Boolean motKeyPressEventDispatchProc(XEvent* evt)
{
#ifndef __APPLE__
  if (mot_hotkey_dispatch && iupUnixHotKeyPress(evt->xkey.keycode, evt->xkey.state))
    return True;
#endif

  if (mot_dispatchers_set)
    motKeyEventGlobalCallback(evt);

  return motKeyPressEventDispatchProc_OLD(evt);
}

static Boolean motKeyReleaseEventDispatchProc(XEvent* evt)
{
  motKeyEventGlobalCallback(evt);
  return motKeyReleaseEventDispatchProc_OLD(evt);
}

static void motKeyPressDispatchUpdate(void)
{
  int set = mot_dispatchers_set || mot_hotkey_dispatch;
  if (set && !mot_keypress_dispatch)
    motKeyPressEventDispatchProc_OLD = XtSetEventDispatcher(iupmot_display, KeyPress, motKeyPressEventDispatchProc);
  else if (!set && mot_keypress_dispatch)
    XtSetEventDispatcher(iupmot_display, KeyPress, motKeyPressEventDispatchProc_OLD);
  mot_keypress_dispatch = set;
}

static Boolean motMotionNotifyEventDispatchProc(XEvent* evt)
{
  IFiis cb = (IFiis)IupGetFunction("GLOBALMOTION_CB");
  if (cb)
  {
    XMotionEvent* evt_motion = (XMotionEvent*)evt;
    char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
    int x = evt_motion->x;
    int y = evt_motion->y;
    Window child;

    XTranslateCoordinates(iupmot_display, evt_motion->window,
                                          RootWindow(iupmot_display, iupmot_screen),
                                          x, y, &x, &y, &child);

    iupmotButtonKeySetStatus(evt_motion->state, 0, status, 0);
    cb(x, y, status);
  }
  return motMotionNotifyEventDispatchProc_OLD(evt);
}

static Boolean motButtonEventDispatchProc(XEvent* evt)
{
  IFiiiis cb = (IFiiiis)IupGetFunction("GLOBALBUTTON_CB");
  if (cb)
  {
    XButtonEvent* evt_button = (XButtonEvent*)evt;
    static Time last = 0;
    char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
    int x = evt_button->x;
    int y = evt_button->y;
    Window child;
    int doubleclick = 0;
    int b = IUP_BUTTON1+((evt_button->button == 8 || evt_button->button == 9) ? (int)evt_button->button - 5 : (int)evt_button->button - 1);

    if (evt_button->button!=Button1 &&
        evt_button->button!=Button2 &&
        evt_button->button!=Button3 &&
        evt_button->button!=8 &&
        evt_button->button!=9)
    {
      if (evt->type==ButtonPress)
        return motButtonPressEventDispatchProc_OLD(evt);
      else
        return motButtonReleaseEventDispatchProc_OLD(evt);
    }

    XTranslateCoordinates(iupmot_display, evt_button->window,
                                          RootWindow(iupmot_display, iupmot_screen),
                                          x, y, &x, &y, &child);

    /* Double/Single Click */
    if (evt_button->type==ButtonPress)
    {
      unsigned long elapsed = evt_button->time - last;
      last = evt_button->time;
      if ((int)elapsed <= XtGetMultiClickTime(iupmot_display))
        doubleclick = 1;
    }

    iupmotButtonKeySetStatus(evt_button->state, evt_button->button, status, doubleclick);

    cb(b, (evt_button->type==ButtonPress), x, y, status);
  }

  if (evt->type==ButtonPress)
    return motButtonPressEventDispatchProc_OLD(evt);
  else
    return motButtonReleaseEventDispatchProc_OLD(evt);
}

IUP_SDK_API int iupdrvSetGlobal(const char* name, const char* value)
{
  if (iupStrEqual(name, "SINGLEINSTANCE"))
  {
    if (iupdrvSingleInstanceSet(value))
      return 0;
    else
      return 1;
  }
  if (iupStrEqual(name, "INPUTCALLBACKS"))
  {
    if (iupStrBoolean(value))
    {
      if (!mot_dispatchers_set)
      {
        motKeyReleaseEventDispatchProc_OLD = XtSetEventDispatcher(iupmot_display, KeyRelease, motKeyReleaseEventDispatchProc);
        motMotionNotifyEventDispatchProc_OLD = XtSetEventDispatcher(iupmot_display, MotionNotify, motMotionNotifyEventDispatchProc);
        motButtonPressEventDispatchProc_OLD = XtSetEventDispatcher(iupmot_display, ButtonPress, motButtonEventDispatchProc);
        motButtonReleaseEventDispatchProc_OLD = XtSetEventDispatcher(iupmot_display, ButtonRelease, motButtonEventDispatchProc);
        mot_dispatchers_set = 1;
        motKeyPressDispatchUpdate();
      }
    }
    else if (mot_dispatchers_set)
    {
      XtSetEventDispatcher(iupmot_display, KeyRelease, motKeyReleaseEventDispatchProc_OLD);
      XtSetEventDispatcher(iupmot_display, MotionNotify, motMotionNotifyEventDispatchProc_OLD);
      XtSetEventDispatcher(iupmot_display, ButtonPress, motButtonPressEventDispatchProc_OLD);
      XtSetEventDispatcher(iupmot_display, ButtonRelease, motButtonReleaseEventDispatchProc_OLD);
      mot_dispatchers_set = 0;
      motKeyPressDispatchUpdate();
    }
    return 1;
  }
  if (iupStrEqual(name, "AUTOREPEAT"))
  {
    XKeyboardControl values;
    if (iupStrBoolean(value))
      values.auto_repeat_mode = 1;
    else
      values.auto_repeat_mode = 0;
    XChangeKeyboardControl(iupmot_display, KBAutoRepeatMode, &values);
    return 0;
  }
  if (iupStrEqual(name, "UTF8MODE"))
  {
    iupmotStrSetUTF8Mode(iupStrBoolean(value));
    return 1;
  }
  if (iupStrEqual(name, "UTF8MODE_FILE"))
  {
    iupmotStrSetUTF8ModeFile(iupStrBoolean(value));
    return 1;
  }
  return 1;
}

IUP_SDK_API char* iupdrvGetGlobal(const char* name)
{
  if (iupStrEqual(name, "UTF8MODE"))
    return iupStrReturnBoolean(iupmotStrGetUTF8Mode());
  if (iupStrEqual(name, "UTF8MODE_FILE"))
    return iupStrReturnBoolean(iupmotStrGetUTF8ModeFile());
  if (iupStrEqual(name, "SANDBOX"))
  {
    if (getenv("FLATPAK_ID"))
      return "FLATPAK";
    if (getenv("SNAP"))
      return "SNAP";
    if (getenv("APPIMAGE"))
      return "APPIMAGE";
    return NULL;
  }
  return NULL;
}

static int motHotKeyRegister(int key)
{
#ifndef __APPLE__
  if (!iupmot_display || !iupUnixHotKeyGrab(iupmot_display, DefaultRootWindow(iupmot_display), key))
    return 0;
  mot_hotkey_dispatch = 1;
  motKeyPressDispatchUpdate();
  return 1;
#else
  (void)key;
  return 0;
#endif
}

static void motHotKeyUnregisterAll(void)
{
#ifndef __APPLE__
  if (!iupmot_display)
    return;
  iupUnixHotKeyUngrabAll(iupmot_display, DefaultRootWindow(iupmot_display));
  mot_hotkey_dispatch = 0;
  motKeyPressDispatchUpdate();
#endif
}

IUP_SDK_API void iupdrvHotKeySet(const int* keys, const char** descs, int count, int* granted)
{
  int i;
  (void)descs;
  motHotKeyUnregisterAll();
  for (i = 0; i < count; i++)
    granted[i] = motHotKeyRegister(keys[i]);
}
