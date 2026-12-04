/** \file
 * \brief Canvas Control
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>

#include <jni.h>

#include "iup.h"
#include "iupcbs.h"

#include "iup_object.h"
#include "iup_layout.h"
#include "iup_attrib.h"
#include "iup_dialog.h"
#include "iup_str.h"
#include "iup_drv.h"
#include "iup_drvinfo.h"
#include "iup_drvfont.h"
#include "iup_canvas.h"
#include "iup_classbase.h"
#include "iup_key.h"

#include "iupandroid_drv.h"
#include "iupandroid_jnimacros.h"


IUPJNI_DECLARE_CLASS_STATIC(IupCanvasHelper);

static int androidCanvasMapMethod(Ihandle* ih)
{
  IUPJNI_DECLARE_METHOD_ID_STATIC(IupCanvasHelper_createCanvas);

  /* Cache SCROLLBAR mask so POSX/POSY setters accept writes. */
  ih->data->sb = iupBaseGetScrollbar(ih);

  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = IUPJNI_FindClass(IupCanvasHelper, jni_env, "io/github/gen2brain/iupgo/IupCanvasHelper");
  jmethodID method_id = IUPJNI_GetStaticMethodID(IupCanvasHelper_createCanvas, jni_env, java_class, "createCanvas", "(J)Lio/github/gen2brain/iupgo/IupAndroidCanvas;");

  jobject view = (*jni_env)->CallStaticObjectMethod(jni_env, java_class, method_id, (jlong)(intptr_t)ih);
  iupAndroid_CheckException(jni_env, "IupCanvasHelper.createCanvas");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);

  if (!view)
    return IUP_ERROR;

  ih->handle = (*jni_env)->NewGlobalRef(jni_env, view);
  (*jni_env)->DeleteLocalRef(jni_env, view);

  iupAndroid_AddWidgetToParent(jni_env, ih);
  return IUP_NOERROR;
}

static char* androidCanvasGetDrawSizeAttrib(Ihandle* ih)
{
  return iupStrReturnIntInt(ih->currentwidth, ih->currentheight, 'x');
}

static int androidCanvasSetBgColorAttrib(Ihandle* ih, const char* value)
{
  IUPJNI_DECLARE_METHOD_ID_STATIC(IupCanvasHelper_setBgColor);
  unsigned char r, g, b;

  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;
  if (!ih->handle)
    return 1;

  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = IUPJNI_FindClass(IupCanvasHelper, jni_env, "io/github/gen2brain/iupgo/IupCanvasHelper");
  jmethodID method_id = IUPJNI_GetStaticMethodID(IupCanvasHelper_setBgColor, jni_env, java_class, "setBgColor", "(Landroid/view/View;III)V");

  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, ih->handle, (jint)r, (jint)g, (jint)b);
  iupAndroid_CheckException(jni_env, "IupCanvasHelper.setBgColor");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);

  return 1;
}

static int androidCanvasSetGestureAttrib(Ihandle* ih, const char* value)
{
  IUPJNI_DECLARE_METHOD_ID_STATIC(IupCanvasHelper_setGestures);

  if (!ih->handle || iupStrBoolean(value))
    return 0;

  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = IUPJNI_FindClass(IupCanvasHelper, jni_env, "io/github/gen2brain/iupgo/IupCanvasHelper");
  jmethodID method_id = IUPJNI_GetStaticMethodID(IupCanvasHelper_setGestures, jni_env, java_class, "setGestures", "(Lio/github/gen2brain/iupgo/IupAndroidCanvas;Z)V");

  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, ih->handle, JNI_FALSE);
  iupAndroid_CheckException(jni_env, "IupCanvasHelper.setGestures");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);

  return 0;
}

/* No native scrollbars; track DX/DY/POSX/POSY only. */
static int androidCanvasSetDXAttrib(Ihandle* ih, const char* value)
{
  double dx;
  if (iupStrToDoubleDef(value, &dx, 0.1))
    iupAttribSetDouble(ih, "DX", dx);
  return 1;
}

static int androidCanvasSetDYAttrib(Ihandle* ih, const char* value)
{
  double dy;
  if (iupStrToDoubleDef(value, &dy, 0.1))
    iupAttribSetDouble(ih, "DY", dy);
  return 1;
}

static int androidCanvasSetPosXAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->sb & IUP_SB_HORIZ)
  {
    double posx, xmin, xmax, dx;
    if (!iupStrToDouble(value, &posx)) return 1;
    xmin = iupAttribGetDouble(ih, "XMIN");
    xmax = iupAttribGetDouble(ih, "XMAX");
    dx = iupAttribGetDouble(ih, "DX");
    if (dx >= xmax - xmin) return 0;
    if (posx < xmin) posx = xmin;
    if (posx > (xmax - dx)) posx = xmax - dx;
    ih->data->posx = posx;
  }
  return 1;
}

static int androidCanvasSetBorderAttrib(Ihandle* ih, const char* value)
{
  IUPJNI_DECLARE_METHOD_ID_STATIC(IupCanvasHelper_setBorder);
  if (!ih->handle)
    return 1;

  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = IUPJNI_FindClass(IupCanvasHelper, jni_env, "io/github/gen2brain/iupgo/IupCanvasHelper");
  jmethodID method_id = IUPJNI_GetStaticMethodID(IupCanvasHelper_setBorder, jni_env, java_class, "setBorder", "(Landroid/view/View;Z)V");
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, ih->handle, (jboolean)iupStrBoolean(value));
  iupAndroid_CheckException(jni_env, "IupCanvasHelper.setBorder");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
  return 1;
}

static int androidCanvasSetPosYAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->sb & IUP_SB_VERT)
  {
    double posy, ymin, ymax, dy;
    if (!iupStrToDouble(value, &posy)) return 1;
    ymin = iupAttribGetDouble(ih, "YMIN");
    ymax = iupAttribGetDouble(ih, "YMAX");
    dy = iupAttribGetDouble(ih, "DY");
    if (dy >= ymax - ymin) return 0;
    if (posy < ymin) posy = ymin;
    if (posy > (ymax - dy)) posy = ymax - dy;
    ih->data->posy = posy;
  }
  return 1;
}

IUP_SDK_API int iupAndroid_CanvasIsScrollable(Ihandle* ih)
{
  if (!ih->data) return 0;
  if ((ih->data->sb & IUP_SB_HORIZ) && iupAttribGetDouble(ih, "DX") < iupAttribGetDouble(ih, "XMAX") - iupAttribGetDouble(ih, "XMIN"))
    return 1;
  if ((ih->data->sb & IUP_SB_VERT) && iupAttribGetDouble(ih, "DY") < iupAttribGetDouble(ih, "YMAX") - iupAttribGetDouble(ih, "YMIN"))
    return 1;
  return 0;
}

IUP_SDK_API int iupAndroid_CanvasScrollBy(Ihandle* ih, float move_x, float move_y, int width, int height)
{
  double posx, posy;
  IFniff scroll_cb;
  if (!ih->data) return 0;

  posx = ih->data->posx;
  posy = ih->data->posy;

  if ((ih->data->sb & IUP_SB_HORIZ) && move_x != 0 && width > 0)
    IupSetDouble(ih, "POSX", posx - move_x * iupAttribGetDouble(ih, "DX") / width);
  if ((ih->data->sb & IUP_SB_VERT) && move_y != 0 && height > 0)
    IupSetDouble(ih, "POSY", posy - move_y * iupAttribGetDouble(ih, "DY") / height);

  if (ih->data->posx == posx && ih->data->posy == posy)
    return 0;

  scroll_cb = (IFniff)IupGetCallback(ih, "SCROLL_CB");
  if (scroll_cb)
  {
    if (ih->data->posx != posx && scroll_cb(ih, IUP_SBPOSH, (float)ih->data->posx, (float)ih->data->posy) == IUP_CLOSE)
      IupExitLoop();
    if (iupObjectCheck(ih) && ih->data->posy != posy && scroll_cb(ih, IUP_SBPOSV, (float)ih->data->posx, (float)ih->data->posy) == IUP_CLOSE)
      IupExitLoop();
  }
  else if (IupGetCallback(ih, "ACTION"))
    iupdrvRedrawNow(ih);
  return 1;
}

static int androidCanvasWheelAxis(Ihandle* ih, int horizontal, float delta, int x, int y, char* status)
{
  IFnfiis wheel_cb = (IFnfiis)IupGetCallback(ih, horizontal ? "HWHEEL_CB" : "WHEEL_CB");
  IFniff scroll_cb;

  if (wheel_cb)
  {
    if (wheel_cb(ih, delta, x, y, status) == IUP_CLOSE)
      IupExitLoop();
    return 1;
  }

  if (!iupAndroid_CanvasIsScrollable(ih) || !(ih->data->sb & (horizontal ? IUP_SB_HORIZ : IUP_SB_VERT)))
    return 0;

  scroll_cb = (IFniff)IupGetCallback(ih, "SCROLL_CB");
  if (horizontal)
  {
    IupSetDouble(ih, "POSX", ih->data->posx - delta * iupAttribGetDouble(ih, "DX") / 10.0);
    if (scroll_cb && scroll_cb(ih, delta > 0 ? IUP_SBLEFT : IUP_SBRIGHT, (float)ih->data->posx, (float)ih->data->posy) == IUP_CLOSE)
      IupExitLoop();
  }
  else
  {
    IupSetDouble(ih, "POSY", ih->data->posy - delta * iupAttribGetDouble(ih, "DY") / 10.0);
    if (scroll_cb && scroll_cb(ih, delta > 0 ? IUP_SBUP : IUP_SBDN, (float)ih->data->posx, (float)ih->data->posy) == IUP_CLOSE)
      IupExitLoop();
  }
  if (!scroll_cb && iupObjectCheck(ih) && IupGetCallback(ih, "ACTION"))
    iupdrvRedrawNow(ih);
  return 1;
}

IUP_SDK_API int iupAndroid_CanvasWheel(Ihandle* ih, float vertical, float horizontal, int x, int y, char* status)
{
  int handled = 0;
  if (!ih->data) return 0;

  if (vertical != 0)
    handled = androidCanvasWheelAxis(ih, 0, vertical, x, y, status);
  if (horizontal != 0 && iupObjectCheck(ih))
    handled = androidCanvasWheelAxis(ih, 1, -horizontal, x, y, status) || handled;
  return handled;
}

IUP_SDK_API void iupdrvCanvasKeyboardGrab(Ihandle* ih, int grab)
{
  if (grab)
    iupCanvasKeyboardGrabChanged(ih, 0);
}

IUP_SDK_API void iupdrvCanvasPointerGrab(Ihandle* ih, const char* mode)
{
  if (mode)
    iupCanvasPointerGrabChanged(ih, NULL);
}

IUP_SDK_API void iupdrvCanvasInitClass(Iclass* ic)
{
  ic->Map = androidCanvasMapMethod;
  ic->UnMap = iupdrvBaseUnMapMethod;

  iupClassRegisterAttribute(ic, "DRAWSIZE", androidCanvasGetDrawSizeAttrib, NULL, NULL, NULL, IUPAF_READONLY|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "BGCOLOR", NULL, androidCanvasSetBgColorAttrib, IUPAF_SAMEASSYSTEM, "DLGBGCOLOR", IUPAF_DEFAULT);

  iupClassRegisterAttribute(ic, "DRAWABLE", NULL, NULL, NULL, NULL, IUPAF_NOT_SUPPORTED|IUPAF_NO_STRING|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "BORDER", NULL, androidCanvasSetBorderAttrib, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "POSX", iupCanvasGetPosXAttrib, androidCanvasSetPosXAttrib, "0", NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "POSY", iupCanvasGetPosYAttrib, androidCanvasSetPosYAttrib, "0", NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "DX", NULL, androidCanvasSetDXAttrib, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "DY", NULL, androidCanvasSetDYAttrib, NULL, NULL, IUPAF_NO_INHERIT);

  iupClassRegisterCallback(ic, "TOUCH_CB", "iiis");
  iupClassRegisterCallback(ic, "MULTITOUCH_CB", "iIIII");
  iupClassRegisterCallback(ic, "GESTURE_CB", "iiiidd");

  iupClassRegisterAttribute(ic, "TOUCH", NULL, NULL, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "GESTURE", NULL, androidCanvasSetGestureAttrib, NULL, NULL, IUPAF_NO_INHERIT);
}
