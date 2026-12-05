/** \file
 * \brief Tabs Control
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdlib.h>
#include <stdint.h>

#include <jni.h>

#include "iup.h"

#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_drvfont.h"
#include "iup_image.h"
#include "iup_drvinfo.h"
#include "iup_tabs.h"

#include "iupandroid_drv.h"
#include "iupandroid_jnimacros.h"


IUPJNI_DECLARE_CLASS_STATIC(IupTabsHelper);

static jclass androidTabsFindHelper(JNIEnv* jni_env)
{
  return IUPJNI_FindClass(IupTabsHelper, jni_env, "io/github/gen2brain/iupgo/IupTabsHelper");
}

IUP_SDK_API int iupdrvTabsExtraDecor(Ihandle* ih)
{
  (void)ih;
  return 0;
}

IUP_SDK_API int iupdrvTabsExtraMargin(void)
{
  return -3;
}

IUP_SDK_API int iupdrvTabsGetLineCountAttrib(Ihandle* ih)
{
  (void)ih;
  return 1;
}

IUP_SDK_API void iupdrvTabsSetCurrentTab(Ihandle* ih, int pos)
{
  if (!ih->handle) return;
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = androidTabsFindHelper(jni_env);
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "setCurrentTab", "(Landroid/view/View;I)V");
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, (jobject)ih->handle, (jint)pos);
  iupAndroid_CheckException(jni_env, "IupTabsHelper.setCurrentTab");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
}

IUP_SDK_API int iupdrvTabsGetCurrentTab(Ihandle* ih)
{
  if (!ih->handle) return 0;
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = androidTabsFindHelper(jni_env);
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "getCurrentTab", "(Landroid/view/View;)I");
  jint pos = (*jni_env)->CallStaticIntMethod(jni_env, java_class, method_id, (jobject)ih->handle);
  iupAndroid_CheckException(jni_env, "IupTabsHelper.getCurrentTab");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
  return (int)pos;
}

IUP_SDK_API int iupdrvTabsIsTabVisible(Ihandle* child, int pos)
{
  Ihandle* parent = child ? child->parent : NULL;
  if (!parent || !parent->handle) return 1;

  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTabsFindHelper(jni_env);
  jmethodID m = (*jni_env)->GetStaticMethodID(jni_env, cls, "getTabVisible", "(Landroid/view/View;I)Z");
  jboolean v = (*jni_env)->CallStaticBooleanMethod(jni_env, cls, m, (jobject)parent->handle, (jint)pos);
  iupAndroid_CheckException(jni_env, "IupTabsHelper.getTabVisible");
  (*jni_env)->DeleteLocalRef(jni_env, cls);
  return v ? 1 : 0;
}

static int androidTabsStripHeight(Ihandle* ih)
{
  int strip_h = 0;

  if (ih->handle)
  {
    JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
    jclass java_class = androidTabsFindHelper(jni_env);
    jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "getStripHeight", "(Landroid/view/View;)I");
    strip_h = iupAndroid_PxToDp((float)(*jni_env)->CallStaticIntMethod(jni_env, java_class, method_id, (jobject)ih->handle));
    iupAndroid_CheckException(jni_env, "IupTabsHelper.getStripHeight");
    (*jni_env)->DeleteLocalRef(jni_env, java_class);
  }

  if (strip_h <= 0)
    strip_h = 48;

  return strip_h;
}

IUP_SDK_API void iupdrvTabsGetTabSize(Ihandle* ih, const char* tab_title, const char* tab_image, int* tab_width, int* tab_height)
{
  int w = 0, h = 0;
  if (tab_title)
    iupdrvFontGetMultiLineStringSize(ih, tab_title, &w, &h);
  if (tab_image)
  {
    int iw = 0, ih_img = 0;
    iupImageGetInfo(tab_image, &iw, &ih_img, NULL);
    iupTabsScaleImageSize(ih, iw, ih_img, &iw, &ih_img);
    w += iw + 8;
    if (ih_img > h) h = ih_img;
  }
  if (tab_width) *tab_width = w + 32;
  if (tab_height)
  {
    int strip_h = androidTabsStripHeight(ih);
    *tab_height = (h + 16 > strip_h) ? h + 16 : strip_h;
  }
}

static int androidTabsIconSizePx(Ihandle* ih)
{
  int box_w = 0, box_h = 0;
  iupTabsGetImageBoxSize(ih, &box_w, &box_h);
  int side = box_w > box_h ? box_w : box_h;
  return side > 0 ? iupAndroid_DpToPx(side) : 0;
}

static int androidTabsAppendChild(Ihandle* ih, Ihandle* child, int pos)
{
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = androidTabsFindHelper(jni_env);
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "addTab", "(Landroid/view/View;ILjava/lang/String;Landroid/graphics/Bitmap;I)Landroid/view/View;");

  const char* title = iupAttribGet(child, "TABTITLE");
  if (!title)
  {
    title = iupAttribGetId(ih, "TABTITLE", pos);
    if (title) iupAttribSetStr(child, "TABTITLE", title);
  }
  char* stripped_title = title ? iupStrProcessMnemonic(title, NULL, 0) : NULL;
  jstring j_title = stripped_title ? iupAndroid_NewStringUTF(jni_env, stripped_title) : NULL;

  const char* image = iupAttribGetId(ih, "TABIMAGE", pos);
  if (!image) image = iupAttribGet(child, "TABIMAGE");
  jobject j_bitmap = image ? (jobject)iupImageGetImage(image, ih, 0, NULL) : NULL;
  jint icon_size = (jint)androidTabsIconSizePx(ih);

  jobject page = (*jni_env)->CallStaticObjectMethod(jni_env, java_class, method_id, (jobject)ih->handle, (jint)pos, j_title, j_bitmap, icon_size);
  iupAndroid_CheckException(jni_env, "IupTabsHelper.addTab");

  if (j_title) (*jni_env)->DeleteLocalRef(jni_env, j_title);
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
  if (stripped_title && stripped_title != title) free(stripped_title);

  if (!page) return IUP_ERROR;

  jobject page_global = (*jni_env)->NewGlobalRef(jni_env, page);
  (*jni_env)->DeleteLocalRef(jni_env, page);
  iupAttribSet(child, "_IUPTAB_CONTAINER", (char*)page_global);

  if (iupTabsGetTabForeColor(ih, child, pos))
    iupdrvTabsSetTabForeColor(ih, pos, iupAttribGet(child, "TABFORECOLOR"));
  return IUP_NOERROR;
}

IUP_SDK_API void iupdrvTabsSetTabForeColor(Ihandle* ih, int pos, const char* color)
{
  unsigned char r = 0, g = 0, b = 0;
  jboolean set = iupStrToRGB(color, &r, &g, &b) ? JNI_TRUE : JNI_FALSE;
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTabsFindHelper(jni_env);
  jmethodID m = (*jni_env)->GetStaticMethodID(jni_env, cls, "setTabFgColor", "(Landroid/view/View;IZI)V");
  (*jni_env)->CallStaticVoidMethod(jni_env, cls, m, (jobject)ih->handle, (jint)pos, set, (jint)(0xFF000000u | (r << 16) | (g << 8) | b));
  iupAndroid_CheckException(jni_env, "IupTabsHelper.setTabFgColor");
  (*jni_env)->DeleteLocalRef(jni_env, cls);
}

static void androidTabsChildAddedMethod(Ihandle* ih, Ihandle* child)
{
  if (iupAttribGet(ih, "_IUPTABS_REORDERING")) return;
  if (!iupAttribGetHandleName(child)) iupAttribSetHandleName(child);
  if (!ih->handle) return;
  int pos = IupGetChildPos(ih, child);
  androidTabsAppendChild(ih, child, pos);
}

static void androidTabsChildRemovedMethod(Ihandle* ih, Ihandle* child, int pos)
{
  if (!ih->handle) return;
  if (iupAttribGet(ih, "_IUPTABS_REORDERING")) return;

  jobject page = (jobject)iupAttribGet(child, "_IUPTAB_CONTAINER");
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  int was_current = (iupdrvTabsGetCurrentTab(ih) == pos);

  jclass java_class = androidTabsFindHelper(jni_env);
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "removeTab", "(Landroid/view/View;I)V");
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, (jobject)ih->handle, (jint)pos);
  iupAndroid_CheckException(jni_env, "IupTabsHelper.removeTab");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);

  if (page) (*jni_env)->DeleteGlobalRef(jni_env, page);
  iupAttribSet(child, "_IUPTAB_CONTAINER", NULL);

  if (was_current && ih->firstchild)
    iupTabsSelectNearestTab(ih, pos);
}

static int androidTabsMapMethod(Ihandle* ih)
{
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = androidTabsFindHelper(jni_env);
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "createTabs", "(J)Landroid/view/View;");

  jobject widget = (*jni_env)->CallStaticObjectMethod(jni_env, java_class, method_id, (jlong)(intptr_t)ih);
  iupAndroid_CheckException(jni_env, "IupTabsHelper.createTabs");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);

  if (!widget) return IUP_ERROR;

  ih->handle = (*jni_env)->NewGlobalRef(jni_env, widget);
  (*jni_env)->DeleteLocalRef(jni_env, widget);

  iupAndroid_AddWidgetToParent(jni_env, ih);

  Ihandle* child = ih->firstchild;
  int pos = 0;
  while (child)
  {
    if (androidTabsAppendChild(ih, child, pos) != IUP_NOERROR)
      break;
    child = child->brother;
    pos++;
  }

  return IUP_NOERROR;
}

static void androidTabsUnMapMethod(Ihandle* ih)
{
  if (!ih || !ih->handle) return;

  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();

  Ihandle* child = ih->firstchild;
  while (child)
  {
    jobject page = (jobject)iupAttribGet(child, "_IUPTAB_CONTAINER");
    if (page) (*jni_env)->DeleteGlobalRef(jni_env, page);
    iupAttribSet(child, "_IUPTAB_CONTAINER", NULL);
    child = child->brother;
  }

  iupAndroid_RemoveFromParent(jni_env, ih);
  iupAndroid_ReleaseIhandle(jni_env, ih);
}

static int androidTabsSetTabTitleAttribId(Ihandle* ih, int pos, const char* value)
{
  Ihandle* child = IupGetChild(ih, pos);
  if (child) iupAttribSetStr(child, "TABTITLE", value);
  if (!ih->handle) return 1;

  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTabsFindHelper(jni_env);
  jmethodID m = (*jni_env)->GetStaticMethodID(jni_env, cls, "setTabTitle", "(Landroid/view/View;ILjava/lang/String;)V");

  /* TABTITLE supports mnemonic '&' just like TITLE; strip on Android. */
  char* stripped = value ? iupStrProcessMnemonic(value, NULL, 0) : NULL;
  const char* effective = stripped ? stripped : value;
  jstring j_title = effective ? iupAndroid_NewStringUTF(jni_env, effective) : NULL;
  (*jni_env)->CallStaticVoidMethod(jni_env, cls, m, (jobject)ih->handle, (jint)pos, j_title);
  iupAndroid_CheckException(jni_env, "IupTabsHelper.setTabTitle");
  if (j_title) (*jni_env)->DeleteLocalRef(jni_env, j_title);
  (*jni_env)->DeleteLocalRef(jni_env, cls);
  if (stripped && stripped != value) free(stripped);
  return 1;
}

static int androidTabsSetTabImageAttribId(Ihandle* ih, int pos, const char* value)
{
  Ihandle* child = IupGetChild(ih, pos);
  if (child) iupAttribSetStr(child, "TABIMAGE", value);
  if (!ih->handle) return 1;

  jobject bitmap = value ? (jobject)iupImageGetImage(value, ih, 0, NULL) : NULL;

  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTabsFindHelper(jni_env);
  jmethodID m = (*jni_env)->GetStaticMethodID(jni_env, cls, "setTabIcon", "(Landroid/view/View;ILandroid/graphics/Bitmap;I)V");
  jint icon_size = (jint)androidTabsIconSizePx(ih);
  (*jni_env)->CallStaticVoidMethod(jni_env, cls, m, (jobject)ih->handle, (jint)pos, bitmap, icon_size);
  iupAndroid_CheckException(jni_env, "IupTabsHelper.setTabIcon");
  (*jni_env)->DeleteLocalRef(jni_env, cls);
  return 1;
}

static int androidTabsSetTabVisibleAttribId(Ihandle* ih, int pos, const char* value)
{
  if (!ih->handle) return 1;
  if (!iupStrBoolean(value))
    iupTabsCheckCurrentTab(ih, pos, 0);
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTabsFindHelper(jni_env);
  jmethodID m = (*jni_env)->GetStaticMethodID(jni_env, cls, "setTabVisible", "(Landroid/view/View;IZ)V");
  (*jni_env)->CallStaticVoidMethod(jni_env, cls, m, (jobject)ih->handle, (jint)pos, (jboolean)iupStrBoolean(value));
  iupAndroid_CheckException(jni_env, "IupTabsHelper.setTabVisible");
  (*jni_env)->DeleteLocalRef(jni_env, cls);
  return 1;
}

/* pos == IUP_INVALID_ID: global SHOWCLOSE; else per-tab override. */
static int androidTabsSetShowCloseAttribId(Ihandle* ih, int pos, const char* value)
{
  if (pos == IUP_INVALID_ID)
    ih->data->show_close = iupStrBoolean(value);
  if (!ih->handle) return 1;

  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTabsFindHelper(jni_env);
  if (pos == IUP_INVALID_ID)
  {
    jmethodID m = (*jni_env)->GetStaticMethodID(jni_env, cls, "setShowClose", "(Landroid/view/View;Z)V");
    (*jni_env)->CallStaticVoidMethod(jni_env, cls, m, (jobject)ih->handle, (jboolean)ih->data->show_close);
    iupAndroid_CheckException(jni_env, "IupTabsHelper.setShowClose");
  }
  else
  {
    jmethodID m = (*jni_env)->GetStaticMethodID(jni_env, cls, "setShowCloseAt", "(Landroid/view/View;IZ)V");
    (*jni_env)->CallStaticVoidMethod(jni_env, cls, m, (jobject)ih->handle, (jint)pos, (jboolean)iupStrBoolean(value));
    iupAndroid_CheckException(jni_env, "IupTabsHelper.setShowCloseAt");
  }
  (*jni_env)->DeleteLocalRef(jni_env, cls);
  return 1;
}

static int androidTabsSetAllowReorderAttrib(Ihandle* ih, const char* value)
{
  if (!ih->handle) return 1;
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = androidTabsFindHelper(jni_env);
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "setReorderable", "(Landroid/view/View;Z)V");
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, (jobject)ih->handle, (jboolean)iupStrBoolean(value));
  iupAndroid_CheckException(jni_env, "IupTabsHelper.setReorderable");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
  return 1;
}

static int androidTabsSetFgColorAttrib(Ihandle* ih, const char* value)
{
  unsigned char r, g, b;
  if (!ih->handle || !iupStrToRGB(value, &r, &g, &b)) return 1;

  jint color = (jint)(0xFF000000 | (r << 16) | (g << 8) | b);

  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = androidTabsFindHelper(jni_env);
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "setFgColor", "(Landroid/view/View;ZI)V");
  jboolean themed = iupStrEqualNoCase(value, IupGetGlobal("DLGFGCOLOR")) ? JNI_TRUE : JNI_FALSE;
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, (jobject)ih->handle, themed, color);
  iupAndroid_CheckException(jni_env, "IupTabsHelper.setFgColor");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
  return 1;
}

static int androidTabsSetTabTypeAttrib(Ihandle* ih, const char* value)
{
  if (iupStrEqualNoCase(value, "BOTTOM"))
    ih->data->type = ITABS_BOTTOM;
  else
    ih->data->type = ITABS_TOP;

  if (!ih->handle) return 1;

  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = IUPJNI_FindClass(IupTabsHelper, env, "io/github/gen2brain/iupgo/IupTabsHelper");
  jmethodID m = (*env)->GetStaticMethodID(env, cls, "setTabType", "(Landroid/view/View;Z)V");
  (*env)->CallStaticVoidMethod(env, cls, m, ih->handle, (jboolean)(ih->data->type == ITABS_BOTTOM ? JNI_TRUE : JNI_FALSE));
  iupAndroid_CheckException(env, "IupTabsHelper.setTabType");
  (*env)->DeleteLocalRef(env, cls);
  return 1;
}

static int androidTabsSetBgColorAttrib(Ihandle* ih, const char* value)
{
  unsigned char r, g, b;
  if (!iupStrToRGB(value, &r, &g, &b)) return 0;
  if (!ih->handle) return 1;

  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = IUPJNI_FindClass(IupTabsHelper, env, "io/github/gen2brain/iupgo/IupTabsHelper");
  jmethodID m = (*env)->GetStaticMethodID(env, cls, "setBgColor", "(Landroid/view/View;III)V");
  (*env)->CallStaticVoidMethod(env, cls, m, ih->handle, (jint)r, (jint)g, (jint)b);
  iupAndroid_CheckException(env, "IupTabsHelper.setBgColor");
  (*env)->DeleteLocalRef(env, cls);
  return 1;
}

static int androidTabsSetTabPaddingAttrib(Ihandle* ih, const char* value)
{
  int h = 0, v = 0;
  iupStrToIntInt(value, &h, &v, 'x');
  if (!ih->handle) return 1;

  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = IUPJNI_FindClass(IupTabsHelper, env, "io/github/gen2brain/iupgo/IupTabsHelper");
  jmethodID m = (*env)->GetStaticMethodID(env, cls, "setTabPadding", "(Landroid/view/View;II)V");
  (*env)->CallStaticVoidMethod(env, cls, m, ih->handle, (jint)iupAndroid_DpToPx(h), (jint)iupAndroid_DpToPx(v));
  iupAndroid_CheckException(env, "IupTabsHelper.setTabPadding");
  (*env)->DeleteLocalRef(env, cls);
  return 1;
}

static int androidTabsSetTabTipAttribId(Ihandle* ih, int pos, const char* value)
{
  if (!ih->handle) return 1;

  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = IUPJNI_FindClass(IupTabsHelper, env, "io/github/gen2brain/iupgo/IupTabsHelper");
  jmethodID m = (*env)->GetStaticMethodID(env, cls, "setTabTip", "(Landroid/view/View;ILjava/lang/String;)V");
  jstring js = value ? iupAndroid_NewStringUTF(env, value) : NULL;
  (*env)->CallStaticVoidMethod(env, cls, m, ih->handle, (jint)pos, js);
  iupAndroid_CheckException(env, "IupTabsHelper.setTabTip");
  if (js) (*env)->DeleteLocalRef(env, js);
  (*env)->DeleteLocalRef(env, cls);
  return 1;
}

IUP_SDK_API void iupdrvTabsInitClass(Iclass* ic)
{
  ic->Map = androidTabsMapMethod;
  ic->UnMap = androidTabsUnMapMethod;
  ic->ChildAdded = androidTabsChildAddedMethod;
  ic->ChildRemoved = androidTabsChildRemovedMethod;

  iupClassRegisterCallback(ic, "TABCLOSE_CB", "i");

  iupClassRegisterAttribute(ic, "ALLOWREORDER", NULL, androidTabsSetAllowReorderAttrib, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FGCOLOR", NULL, androidTabsSetFgColorAttrib, IUPAF_SAMEASSYSTEM, "DLGFGCOLOR", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "BGCOLOR", NULL, androidTabsSetBgColorAttrib, IUPAF_SAMEASSYSTEM, "DLGBGCOLOR", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "TABTYPE", iupTabsGetTabTypeAttrib, androidTabsSetTabTypeAttrib, IUPAF_SAMEASSYSTEM, "TOP", IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TABPADDING", NULL, androidTabsSetTabPaddingAttrib, IUPAF_SAMEASSYSTEM, "0x0", IUPAF_NOT_MAPPED);
  iupClassRegisterAttributeId(ic, "TABTIP", NULL, androidTabsSetTabTipAttribId, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TABORIENTATION", NULL, NULL, NULL, NULL, IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);

  iupClassRegisterAttributeId(ic, "TABTITLE", iupTabsGetTitleAttrib, androidTabsSetTabTitleAttribId, IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "TABIMAGE", NULL, androidTabsSetTabImageAttribId, IUPAF_IHANDLENAME|IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "TABVISIBLE", NULL, androidTabsSetTabVisibleAttribId, IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "SHOWCLOSE", NULL, androidTabsSetShowCloseAttribId, IUPAF_NO_INHERIT);
}
