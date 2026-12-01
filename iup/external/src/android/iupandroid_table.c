/** \file
 * \brief Table Control (Android)
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdint.h>

#include <jni.h>

#include "iup.h"
#include "iupcbs.h"

#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_drvfont.h"
#include "iup_image.h"
#include "iup_table.h"

#include "iupandroid_drv.h"
#include "iupandroid_jnimacros.h"


IUPJNI_DECLARE_CLASS_STATIC(IupTableHelper);

#define IUPANDROID_TYPEFACE_NORMAL      0
#define IUPANDROID_TYPEFACE_BOLD        1
#define IUPANDROID_TYPEFACE_ITALIC      2
#define IUPANDROID_TYPEFACE_BOLD_ITALIC 3
#define IUPANDROID_COMPLEX_UNIT_DIP     1
#define IUPANDROID_COMPLEX_UNIT_SP      2

static jclass androidTableFindClass(JNIEnv* jni_env)
{
  return IUPJNI_FindClass(IupTableHelper, jni_env, "io/github/gen2brain/iupgo/IupTableHelper");
}

static void androidTableCallVoid(Ihandle* ih, const char* method, const char* sig)
{
  if (!ih->handle) return;
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, method, sig);
  (*env)->CallStaticVoidMethod(env, cls, m, ih->handle);
  iupAndroid_CheckException(env, method);
  (*env)->DeleteLocalRef(env, cls);
}

static int androidTableCallInt(Ihandle* ih, const char* method, const char* sig)
{
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, method, sig);
  jint r = (*env)->CallStaticIntMethod(env, cls, m, ih->handle);
  iupAndroid_CheckException(env, method);
  (*env)->DeleteLocalRef(env, cls);
  return iupAndroid_PxToDp((int)r);
}

IUP_SDK_API void iupdrvTableSetNumLin(Ihandle* ih, int num_lin)
{
  ih->data->num_lin = num_lin;
  if (!ih->handle) return;
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, "setNumLin", "(Landroid/view/View;I)V");
  (*env)->CallStaticVoidMethod(env, cls, m, ih->handle, (jint)num_lin);
  iupAndroid_CheckException(env, "IupTableHelper.setNumLin");
  (*env)->DeleteLocalRef(env, cls);
}

IUP_SDK_API void iupdrvTableSetNumCol(Ihandle* ih, int num_col)
{
  ih->data->num_col = num_col;
  if (!ih->handle) return;
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, "setNumCol", "(Landroid/view/View;I)V");
  (*env)->CallStaticVoidMethod(env, cls, m, ih->handle, (jint)num_col);
  iupAndroid_CheckException(env, "IupTableHelper.setNumCol");
  (*env)->DeleteLocalRef(env, cls);
}

IUP_SDK_API void iupdrvTableAddLin(Ihandle* ih, int pos)
{
  if (!ih->handle) return;
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, "addLin", "(Landroid/view/View;I)V");
  (*env)->CallStaticVoidMethod(env, cls, m, ih->handle, (jint)pos);
  iupAndroid_CheckException(env, "IupTableHelper.addLin");
  (*env)->DeleteLocalRef(env, cls);
  ih->data->num_lin++;
}

IUP_SDK_API void iupdrvTableDelLin(Ihandle* ih, int pos)
{
  if (!ih->handle) return;
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, "delLin", "(Landroid/view/View;I)V");
  (*env)->CallStaticVoidMethod(env, cls, m, ih->handle, (jint)pos);
  iupAndroid_CheckException(env, "IupTableHelper.delLin");
  (*env)->DeleteLocalRef(env, cls);
  if (ih->data->num_lin > 0) ih->data->num_lin--;
}

IUP_SDK_API void iupdrvTableAddCol(Ihandle* ih, int pos)
{
  if (!ih->handle) return;
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, "addCol", "(Landroid/view/View;I)V");
  (*env)->CallStaticVoidMethod(env, cls, m, ih->handle, (jint)pos);
  iupAndroid_CheckException(env, "IupTableHelper.addCol");
  (*env)->DeleteLocalRef(env, cls);
  ih->data->num_col++;
}

IUP_SDK_API void iupdrvTableDelCol(Ihandle* ih, int pos)
{
  if (!ih->handle) return;
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, "delCol", "(Landroid/view/View;I)V");
  (*env)->CallStaticVoidMethod(env, cls, m, ih->handle, (jint)pos);
  iupAndroid_CheckException(env, "IupTableHelper.delCol");
  (*env)->DeleteLocalRef(env, cls);
  if (ih->data->num_col > 0) ih->data->num_col--;
}

IUP_SDK_API void iupdrvTableSetCellValue(Ihandle* ih, int lin, int col, const char* value)
{
  if (iupAttribGetBoolean(ih, "VIRTUALMODE")) return;
  if (!ih->handle) return;
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, "setCellValue", "(Landroid/view/View;IILjava/lang/String;)V");
  jstring j_text = value ? iupAndroid_NewStringUTF(env, value) : NULL;
  (*env)->CallStaticVoidMethod(env, cls, m, ih->handle, (jint)lin, (jint)col, j_text);
  iupAndroid_CheckException(env, "IupTableHelper.setCellValue");
  if (j_text) (*env)->DeleteLocalRef(env, j_text);
  (*env)->DeleteLocalRef(env, cls);
}

IUP_SDK_API char* iupdrvTableGetCellValue(Ihandle* ih, int lin, int col)
{
  if (iupAttribGetBoolean(ih, "VIRTUALMODE"))
  {
    char* v = iupTableGetCellValueCb(ih, lin, col);
    return v ? iupStrReturnStr(v) : NULL;
  }
  if (!ih->handle) return NULL;
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, "getCellValue", "(Landroid/view/View;II)Ljava/lang/String;");
  jstring j_text = (jstring)(*env)->CallStaticObjectMethod(env, cls, m, ih->handle, (jint)lin, (jint)col);
  iupAndroid_CheckException(env, "IupTableHelper.getCellValue");
  char* result = iupAndroid_JStringToReturnStr(env, j_text);
  (*env)->DeleteLocalRef(env, cls);
  return result;
}

IUP_SDK_API void iupdrvTableSetCellImage(Ihandle* ih, int lin, int col, const char* image)
{
  if (!ih->handle) return;
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, "setCellImage", "(Landroid/view/View;IILandroid/graphics/Bitmap;)V");
  jobject bmp = image ? (jobject)iupImageGetImage(image, ih, 0, NULL) : NULL;
  (*env)->CallStaticVoidMethod(env, cls, m, ih->handle, (jint)lin, (jint)col, bmp);
  iupAndroid_CheckException(env, "IupTableHelper.setCellImage");
  (*env)->DeleteLocalRef(env, cls);
}

IUP_SDK_API void iupdrvTableSetColTitle(Ihandle* ih, int col, const char* title)
{
  if (!ih->handle) return;
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, "setColTitle", "(Landroid/view/View;ILjava/lang/String;)V");
  jstring j_text = title ? iupAndroid_NewStringUTF(env, title) : NULL;
  (*env)->CallStaticVoidMethod(env, cls, m, ih->handle, (jint)col, j_text);
  iupAndroid_CheckException(env, "IupTableHelper.setColTitle");
  if (j_text) (*env)->DeleteLocalRef(env, j_text);
  (*env)->DeleteLocalRef(env, cls);
}

IUP_SDK_API char* iupdrvTableGetColTitle(Ihandle* ih, int col)
{
  if (!ih->handle) return NULL;
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, "getColTitle", "(Landroid/view/View;I)Ljava/lang/String;");
  jstring j_text = (jstring)(*env)->CallStaticObjectMethod(env, cls, m, ih->handle, (jint)col);
  iupAndroid_CheckException(env, "IupTableHelper.getColTitle");
  char* result = iupAndroid_JStringToReturnStr(env, j_text);
  (*env)->DeleteLocalRef(env, cls);
  return result;
}

IUP_SDK_API void iupdrvTableSetSortSign(Ihandle* ih, int col, int sign)
{
  if (!ih->handle) return;
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, "setSortSign", "(Landroid/view/View;II)V");
  (*env)->CallStaticVoidMethod(env, cls, m, ih->handle, (jint)col, (jint)sign);
  iupAndroid_CheckException(env, "IupTableHelper.setSortSign");
  (*env)->DeleteLocalRef(env, cls);
}

IUP_SDK_API int iupdrvTableGetSortSign(Ihandle* ih, int col)
{
  if (!ih->handle) return 0;
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, "getSortSign", "(Landroid/view/View;I)I");
  jint sign = (*env)->CallStaticIntMethod(env, cls, m, ih->handle, (jint)col);
  iupAndroid_CheckException(env, "IupTableHelper.getSortSign");
  (*env)->DeleteLocalRef(env, cls);
  return (int)sign;
}

IUP_SDK_API void iupdrvTableSetColWidth(Ihandle* ih, int col, int width)
{
  if (!ih->handle) return;
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, "setColWidth", "(Landroid/view/View;II)V");
  (*env)->CallStaticVoidMethod(env, cls, m, ih->handle, (jint)col, (jint)iupAndroid_DpToPx(width));
  iupAndroid_CheckException(env, "IupTableHelper.setColWidth");
  (*env)->DeleteLocalRef(env, cls);
}

IUP_SDK_API int iupdrvTableGetColWidth(Ihandle* ih, int col)
{
  if (!ih->handle) return 0;
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, "getColWidth", "(Landroid/view/View;I)I");
  jint w = (*env)->CallStaticIntMethod(env, cls, m, ih->handle, (jint)col);
  iupAndroid_CheckException(env, "IupTableHelper.getColWidth");
  (*env)->DeleteLocalRef(env, cls);
  return iupAndroid_PxToDp((int)w);
}

IUP_SDK_API void iupdrvTableSetFocusCell(Ihandle* ih, int lin, int col)
{
  if (!ih->handle) return;
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, "setFocusCell", "(Landroid/view/View;II)V");
  (*env)->CallStaticVoidMethod(env, cls, m, ih->handle, (jint)lin, (jint)col);
  iupAndroid_CheckException(env, "IupTableHelper.setFocusCell");
  (*env)->DeleteLocalRef(env, cls);
}

IUP_SDK_API void iupdrvTableGetFocusCell(Ihandle* ih, int* lin, int* col)
{
  if (lin) *lin = 1;
  if (col) *col = 1;
  if (!ih->handle) return;
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID ml = (*env)->GetStaticMethodID(env, cls, "getFocusCellLin", "(Landroid/view/View;)I");
  jint l = (*env)->CallStaticIntMethod(env, cls, ml, ih->handle);
  jmethodID mc = (*env)->GetStaticMethodID(env, cls, "getFocusCellCol", "(Landroid/view/View;)I");
  jint c = (*env)->CallStaticIntMethod(env, cls, mc, ih->handle);
  iupAndroid_CheckException(env, "IupTableHelper.getFocusCell");
  (*env)->DeleteLocalRef(env, cls);
  if (lin) *lin = (int)l;
  if (col) *col = (int)c;
}

IUP_SDK_API int iupdrvTableIsLinSelected(Ihandle* ih, int lin)
{
  if (!ih->handle) return 0;
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, "isLinSelected", "(Landroid/view/View;I)Z");
  jboolean selected = (*env)->CallStaticBooleanMethod(env, cls, m, ih->handle, (jint)lin);
  iupAndroid_CheckException(env, "IupTableHelper.isLinSelected");
  (*env)->DeleteLocalRef(env, cls);
  return selected == JNI_TRUE ? 1 : 0;
}

IUP_SDK_API void iupdrvTableSelectLin(Ihandle* ih, int lin, int select)
{
  if (!ih->handle) return;
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, "selectLin", "(Landroid/view/View;IZ)V");
  (*env)->CallStaticVoidMethod(env, cls, m, ih->handle, (jint)lin, (jboolean)(select ? JNI_TRUE : JNI_FALSE));
  iupAndroid_CheckException(env, "IupTableHelper.selectLin");
  (*env)->DeleteLocalRef(env, cls);
}

IUP_SDK_API int* iupdrvTableGetSelectedLins(Ihandle* ih, int* count)
{
  *count = 0;
  if (!ih->handle) return NULL;

  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, "getSelectedLins", "(Landroid/view/View;)[I");
  jintArray array = (jintArray)(*env)->CallStaticObjectMethod(env, cls, m, ih->handle);
  iupAndroid_CheckException(env, "IupTableHelper.getSelectedLins");
  (*env)->DeleteLocalRef(env, cls);

  if (!array) return NULL;

  jsize total = (*env)->GetArrayLength(env, array);
  int* lins = NULL;

  if (total > 0)
  {
    lins = (int*)malloc(sizeof(int) * total);
    (*env)->GetIntArrayRegion(env, array, 0, total, (jint*)lins);
    *count = (int)total;
  }

  (*env)->DeleteLocalRef(env, array);
  return lins;
}

static void androidTableScroll(Ihandle* ih, const char* method, int lin, int col)
{
  if (!ih->handle) return;
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, method, "(Landroid/view/View;II)Z");
  jboolean pending = (*env)->CallStaticBooleanMethod(env, cls, m, ih->handle, (jint)lin, (jint)col);
  iupAndroid_CheckException(env, method);
  (*env)->DeleteLocalRef(env, cls);
  if (pending && iupAttribGet(ih, "_IUPTABLE_IGNORE_SCROLL"))
    iupAttribSet(ih, "_IUPTABLE_SCROLL_PENDING", "1");
}

IUP_SDK_API void iupdrvTableScrollToCell(Ihandle* ih, int lin, int col)
{
  androidTableScroll(ih, "scrollToCell", lin, col);
}

IUP_SDK_API void iupdrvTableSetOrigin(Ihandle* ih, int lin, int col)
{
  androidTableScroll(ih, "setOrigin", lin, col);
}

IUP_SDK_API void iupdrvTableGetOrigin(Ihandle* ih, int* lin, int* col)
{
  *lin = 0;
  *col = 0;
  if (!ih->handle) return;
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, "getOrigin", "(Landroid/view/View;)I");
  jint v = (*env)->CallStaticIntMethod(env, cls, m, ih->handle);
  iupAndroid_CheckException(env, "IupTableHelper.getOrigin");
  (*env)->DeleteLocalRef(env, cls);
  *lin = (int)(v >> 16);
  *col = (int)(v & 0xFFFF);
}

IUP_SDK_API void iupdrvTableRedraw(Ihandle* ih)
{
  androidTableCallVoid(ih, "redraw", "(Landroid/view/View;)V");
}

IUP_SDK_API void iupdrvTableSetShowGrid(Ihandle* ih, int show)
{
  if (!ih->handle) return;
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, "setShowGrid", "(Landroid/view/View;Z)V");
  (*env)->CallStaticVoidMethod(env, cls, m, ih->handle, (jboolean)(show ? JNI_TRUE : JNI_FALSE));
  iupAndroid_CheckException(env, "IupTableHelper.setShowGrid");
  (*env)->DeleteLocalRef(env, cls);
}

IUP_SDK_API int iupdrvTableGetRowHeight(Ihandle* ih)
{
  if (ih->handle)
    return androidTableCallInt(ih, "getRowHeight", "(Landroid/view/View;)I");

  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, "defaultRowHeightPx", "()I");
  jint r = (*env)->CallStaticIntMethod(env, cls, m);
  iupAndroid_CheckException(env, "IupTableHelper.defaultRowHeightPx");
  (*env)->DeleteLocalRef(env, cls);
  return iupAndroid_PxToDp((int)r);
}

IUP_SDK_API int iupdrvTableGetHeaderHeight(Ihandle* ih)
{
  if (ih->handle)
    return androidTableCallInt(ih, "getHeaderHeight", "(Landroid/view/View;)I");

  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, "defaultHeaderHeightPx", "()I");
  jint r = (*env)->CallStaticIntMethod(env, cls, m);
  iupAndroid_CheckException(env, "IupTableHelper.defaultHeaderHeightPx");
  (*env)->DeleteLocalRef(env, cls);
  return iupAndroid_PxToDp((int)r);
}

IUP_SDK_API void iupdrvTableAddBorders(Ihandle* ih, int* w, int* h)
{
  (void)ih;
  (void)w;
  (void)h;
}

static int androidTableParseRgb(const char* value, int* r, int* g, int* b)
{
  unsigned char rr, gg, bb;
  if (!value || !iupStrToRGB(value, &rr, &gg, &bb))
  {
    *r = -1; *g = -1; *b = -1;
    return 0;
  }
  *r = rr; *g = gg; *b = bb;
  return 1;
}

static void androidTableCallRgb(Ihandle* ih, const char* method, int r, int g, int b)
{
  if (!ih->handle) return;
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, method, "(Landroid/view/View;III)V");
  (*env)->CallStaticVoidMethod(env, cls, m, ih->handle, (jint)r, (jint)g, (jint)b);
  iupAndroid_CheckException(env, method);
  (*env)->DeleteLocalRef(env, cls);
}

static void androidTableCallRgbId2(Ihandle* ih, const char* method, int lin, int col, int r, int g, int b)
{
  if (!ih->handle) return;
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, method, "(Landroid/view/View;IIIII)V");
  (*env)->CallStaticVoidMethod(env, cls, m, ih->handle, (jint)lin, (jint)col, (jint)r, (jint)g, (jint)b);
  iupAndroid_CheckException(env, method);
  (*env)->DeleteLocalRef(env, cls);
}

static void androidTableApplyBgColor(Ihandle* ih, int lin, int col, const char* value)
{
  int r, g, b;
  androidTableParseRgb(value, &r, &g, &b);
  androidTableCallRgbId2(ih, "setBgColor", lin, col, r, g, b);
}

static void androidTableApplyFgColor(Ihandle* ih, int lin, int col, const char* value)
{
  int r, g, b;
  androidTableParseRgb(value, &r, &g, &b);
  androidTableCallRgbId2(ih, "setFgColor", lin, col, r, g, b);
}

static void androidTableApplyFont(Ihandle* ih, int lin, int col, const char* value)
{
  if (!ih->handle) return;

  const char* family = NULL;
  int style = IUPANDROID_TYPEFACE_NORMAL;
  int size_unit = IUPANDROID_COMPLEX_UNIT_SP;
  float size_value = 0.0f;

  char typeface[1024] = "";
  int size = 0, is_bold = 0, is_italic = 0, is_underline = 0, is_strikeout = 0;
  int parsed = 0;
  if (value && value[0])
    parsed = iupGetFontInfo(value, typeface, sizeof(typeface), &size, &is_bold, &is_italic, &is_underline, &is_strikeout);

  if (parsed)
  {
    family = typeface[0] ? typeface : NULL;
    if (is_bold && is_italic) style = IUPANDROID_TYPEFACE_BOLD_ITALIC;
    else if (is_bold)         style = IUPANDROID_TYPEFACE_BOLD;
    else if (is_italic)       style = IUPANDROID_TYPEFACE_ITALIC;
    if (size < 0) { size_unit = IUPANDROID_COMPLEX_UNIT_DIP; size_value = (float)(-size); }
    else          { size_unit = IUPANDROID_COMPLEX_UNIT_SP; size_value = (float)size; }
  }

  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, "setCellFont", "(Landroid/view/View;IILjava/lang/String;IIF)V");
  jstring j_family = family ? iupAndroid_NewStringUTF(env, family) : NULL;
  (*env)->CallStaticVoidMethod(env, cls, m, ih->handle, (jint)lin, (jint)col, j_family, (jint)style, (jint)size_unit, (jfloat)size_value);
  iupAndroid_CheckException(env, "IupTableHelper.setCellFont");
  if (j_family) (*env)->DeleteLocalRef(env, j_family);
  (*env)->DeleteLocalRef(env, cls);
}

static int androidTableSetAlignmentIdAttrib(Ihandle* ih, int col, const char* value)
{
  if (!ih->handle) return 1;
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, "setColAlignment", "(Landroid/view/View;ILjava/lang/String;)V");
  jstring j_value = value ? iupAndroid_NewStringUTF(env, value) : NULL;
  (*env)->CallStaticVoidMethod(env, cls, m, ih->handle, (jint)col, j_value);
  iupAndroid_CheckException(env, "IupTableHelper.setColAlignment");
  if (j_value) (*env)->DeleteLocalRef(env, j_value);
  (*env)->DeleteLocalRef(env, cls);
  return 1;
}

static void androidTableApplyRowColors(Ihandle* ih)
{
  int r, g, b;
  androidTableParseRgb(iupTableGetAlternateColor(ih, 2), &r, &g, &b);
  androidTableCallRgb(ih, "setEvenRowColor", r, g, b);
  androidTableParseRgb(iupTableGetAlternateColor(ih, 1), &r, &g, &b);
  androidTableCallRgb(ih, "setOddRowColor", r, g, b);
}

static int androidTableSetAlternateRowsAttrib(Ihandle* ih, const char* value)
{
  if (!ih->handle) return 1;
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, "setAlternateColor", "(Landroid/view/View;Z)V");
  (*env)->CallStaticVoidMethod(env, cls, m, ih->handle, (jboolean)(iupStrBoolean(value) ? JNI_TRUE : JNI_FALSE));
  iupAndroid_CheckException(env, "IupTableHelper.setAlternateColor");
  (*env)->DeleteLocalRef(env, cls);
  iupAttribSetStr(ih, "ALTERNATEROWS", value);
  androidTableApplyRowColors(ih);
  return 1;
}

static int androidTableSetEvenRowColorAttrib(Ihandle* ih, const char* value)
{
  iupAttribSetStr(ih, "EVENROWCOLOR", value);
  androidTableApplyRowColors(ih);
  return 1;
}

static int androidTableSetOddRowColorAttrib(Ihandle* ih, const char* value)
{
  iupAttribSetStr(ih, "ODDROWCOLOR", value);
  androidTableApplyRowColors(ih);
  return 1;
}

static int androidTableSetFgColorAttrib(Ihandle* ih, const char* value)
{
  int r, g, b;
  if (!androidTableParseRgb(value, &r, &g, &b)) return 1;
  androidTableCallRgb(ih, "setDefaultFgColor", r, g, b);
  return 1;
}

static int androidTableSetBgColorAttrib(Ihandle* ih, const char* value)
{
  int r, g, b;
  if (!androidTableParseRgb(value, &r, &g, &b)) return 1;
  androidTableCallRgb(ih, "setDefaultBgColor", r, g, b);
  return 1;
}

IUP_SDK_API void iupdrvTableUpdateCellStyle(Ihandle* ih, int lin, int col)
{
  if (lin == 0 && col == 0)
  {
    int lin1, col1, lin2, col2;
    unsigned char r, g, b;
    jint bg = 0, fg = 0;
    JNIEnv* env;
    jclass cls;
    jmethodID m;

    androidTableSetBgColorAttrib(ih, iupAttribGetStr(ih, "BGCOLOR"));
    androidTableSetFgColorAttrib(ih, iupAttribGetStr(ih, "FGCOLOR"));
    androidTableApplyRowColors(ih);

    iupTableCellsGetRange(ih, &lin1, &col1, &lin2, &col2);
    if (iupStrToRGB(iupTableCellsBgColor(), &r, &g, &b))
      bg = (jint)(0xFF000000u | ((unsigned)r << 16) | ((unsigned)g << 8) | b);
    if (iupStrToRGB(iupTableCellsFgColor(), &r, &g, &b))
      fg = (jint)(0xFF000000u | ((unsigned)r << 16) | ((unsigned)g << 8) | b);

    env = iupAndroid_GetEnvThreadSafe();
    cls = androidTableFindClass(env);
    m = (*env)->GetStaticMethodID(env, cls, "setCellRange", "(Landroid/view/View;IIIIII)V");
    (*env)->CallStaticVoidMethod(env, cls, m, ih->handle, (jint)lin1, (jint)col1, (jint)lin2, (jint)col2, bg, fg);
    iupAndroid_CheckException(env, "IupTableHelper.setCellRange");
    (*env)->DeleteLocalRef(env, cls);
    return;
  }

  androidTableApplyBgColor(ih, lin, col, iupAttribGetId2(ih, "BGCOLOR", lin, col));
  androidTableApplyFgColor(ih, lin, col, iupAttribGetId2(ih, "FGCOLOR", lin, col));
  androidTableApplyFont(ih, lin, col, iupAttribGetId2(ih, "FONT", lin, col));
}

static int androidTableSetEditableAttrib(Ihandle* ih, const char* value)
{
  if (!ih->handle) return 1;
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, "setEditableAll", "(Landroid/view/View;Z)V");
  (*env)->CallStaticVoidMethod(env, cls, m, ih->handle, (jboolean)(iupStrBoolean(value) ? JNI_TRUE : JNI_FALSE));
  iupAndroid_CheckException(env, "IupTableHelper.setEditableAll");
  (*env)->DeleteLocalRef(env, cls);
  return 1;
}

static void androidTableCallBool(Ihandle* ih, const char* method, int v)
{
  if (!ih->handle) return;
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, method, "(Landroid/view/View;Z)V");
  (*env)->CallStaticVoidMethod(env, cls, m, ih->handle, (jboolean)(v ? JNI_TRUE : JNI_FALSE));
  iupAndroid_CheckException(env, method);
  (*env)->DeleteLocalRef(env, cls);
}

static char* androidTableGetSortableAttrib(Ihandle* ih)
{
  return iupStrReturnBoolean(ih->data->sortable);
}

static int androidTableSetSortableAttrib(Ihandle* ih, const char* value)
{
  int on = iupStrBoolean(value);
  ih->data->sortable = on;
  androidTableCallBool(ih, "setSortable", on);
  return 0;
}

static char* androidTableGetUserResizeAttrib(Ihandle* ih)
{
  return iupStrReturnBoolean(ih->data->user_resize);
}

static int androidTableSetUserResizeAttrib(Ihandle* ih, const char* value)
{
  int on = iupStrBoolean(value);
  ih->data->user_resize = on;
  androidTableCallBool(ih, "setUserResize", on);
  return 0;
}

static char* androidTableGetAllowReorderAttrib(Ihandle* ih)
{
  return iupStrReturnBoolean(ih->data->allow_reorder);
}

int iupAndroidTableReorder(Ihandle* ih, int from_col, int to_col)
{
  IFnii cb = (IFnii)IupGetCallback(ih, "REORDER_CB");
  if (cb)
  {
    int ret = cb(ih, from_col, to_col);
    if (ret == IUP_CLOSE) IupExitLoop();
    if (ret == IUP_IGNORE) return 0;
  }

  iupTableMoveColAttribs(ih, from_col, to_col);
  return 1;
}

void iupAndroidTableNotifyScroll(Ihandle* ih)
{
  iupTableNotifyScroll(ih);
}

void iupAndroidTableScrollDone(Ihandle* ih)
{
  iupTableScrollDone(ih);
}

char* iupAndroidTableCellValue(Ihandle* ih, int lin, int col)
{
  return iupTableGetCellValueCb(ih, lin, col);
}

char* iupAndroidTableCellImage(Ihandle* ih, int lin, int col)
{
  return iupTableGetCellImageCb(ih, lin, col);
}

int iupAndroidTableCellColor(Ihandle* ih, const char* cb_name, int lin, int col, int* r, int* g, int* b)
{
  return iupTableGetCellColorCb(ih, cb_name, lin, col, r, g, b);
}

void iupAndroidTableCellsCollapse(Ihandle* ih)
{
  iupTableCellsCollapse(ih);
}

void iupAndroidTableCellsExtendTo(Ihandle* ih, int lin, int col)
{
  iupTableCellsExtendTo(ih, lin, col);
}

void iupAndroidTableSortOrder(Ihandle* ih, const int* order, int count)
{
  if (count == ih->data->num_lin)
    iupTableSortLinAttribs(ih, order);
}

int iupAndroidTableRowDragDrop(Ihandle* ih, int from, int to)
{
  int from0 = from - 1;
  int to0 = to - 1;
  int drop0 = (to0 > from0) ? to0 + 1 : to0;
  int is_ctrl = 0;

  if (iupTableCallDragDropCb(ih, from0, drop0, &is_ctrl) != IUP_CONTINUE)
    return 0;

  iupTableMoveLinAttribs(ih, from, to);
  return 1;
}

static int androidTableSetAllowReorderAttrib(Ihandle* ih, const char* value)
{
  int on = iupStrBoolean(value);
  ih->data->allow_reorder = on;
  androidTableCallBool(ih, "setAllowReorder", on);
  return 0;
}

static int androidTableSetVirtualModeAttrib(Ihandle* ih, const char* value)
{
  androidTableCallBool(ih, "setVirtualMode", iupStrBoolean(value));
  return 1;
}

static int androidTableSetFocusRectAttrib(Ihandle* ih, const char* value)
{
  androidTableCallBool(ih, "setFocusRect", iupStrBoolean(value));
  return 1;
}

static int androidTableSetSelectionModeAttrib(Ihandle* ih, const char* value)
{
  if (!ih->handle) return 1;
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, "setSelectionMode", "(Landroid/view/View;Ljava/lang/String;)V");
  jstring jmode = iupAndroid_NewStringUTF(env, value ? value : "SINGLE");
  (*env)->CallStaticVoidMethod(env, cls, m, ih->handle, jmode);
  iupAndroid_CheckException(env, "IupTableHelper.setSelectionMode");
  (*env)->DeleteLocalRef(env, jmode);
  (*env)->DeleteLocalRef(env, cls);
  return 1;
}

static int androidTableSetEditableIdAttrib(Ihandle* ih, int col, const char* value)
{
  if (!ih->handle) return 1;
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, "setEditableCol", "(Landroid/view/View;IZ)V");
  (*env)->CallStaticVoidMethod(env, cls, m, ih->handle, (jint)col, (jboolean)(iupStrBoolean(value) ? JNI_TRUE : JNI_FALSE));
  iupAndroid_CheckException(env, "IupTableHelper.setEditableCol");
  (*env)->DeleteLocalRef(env, cls);
  return 1;
}

static void androidTableApplyImageFlags(Ihandle* ih)
{
  if (!ih->handle) return;
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID ms = (*env)->GetStaticMethodID(env, cls, "setShowImage", "(Landroid/view/View;Z)V");
  (*env)->CallStaticVoidMethod(env, cls, ms, ih->handle, (jboolean)(ih->data->show_image ? JNI_TRUE : JNI_FALSE));
  jmethodID mf = (*env)->GetStaticMethodID(env, cls, "setFitImage", "(Landroid/view/View;Z)V");
  (*env)->CallStaticVoidMethod(env, cls, mf, ih->handle, (jboolean)(ih->data->fit_image ? JNI_TRUE : JNI_FALSE));
  iupAndroid_CheckException(env, "IupTableHelper.setShowImage/setFitImage");
  (*env)->DeleteLocalRef(env, cls);
}

static void androidTableReplayStoredColumns(Ihandle* ih)
{
  int c;
  for (c = 1; c <= ih->data->num_col; c++)
  {
    char name[64];
    char* v;

    snprintf(name, sizeof(name), "TITLE%d", c);
    v = iupAttribGet(ih, name);
    if (v) iupdrvTableSetColTitle(ih, c, v);

    snprintf(name, sizeof(name), "RASTERWIDTH%d", c);
    v = iupAttribGet(ih, name);
    if (!v)
    {
      snprintf(name, sizeof(name), "WIDTH%d", c);
      v = iupAttribGet(ih, name);
    }
    if (v)
    {
      int width;
      if (iupStrToInt(v, &width) && width > 0)
        iupdrvTableSetColWidth(ih, c, width);
    }

    snprintf(name, sizeof(name), "ALIGNMENT%d", c);
    v = iupAttribGet(ih, name);
    if (v) androidTableSetAlignmentIdAttrib(ih, c, v);

    snprintf(name, sizeof(name), "EDITABLE%d", c);
    v = iupAttribGet(ih, name);
    if (v) androidTableSetEditableIdAttrib(ih, c, v);
  }
}

static int androidTableParseCellKey(const char* key, const char** name, int* lin, int* col)
{
  static const char* names[5] = { "BGCOLOR", "FGCOLOR", "FONT", "IMAGE", "" };
  int i;
  for (i = 0; i < 5; i++)
  {
    size_t len = strlen(names[i]);
    if (strncmp(key, names[i], len) == 0)
    {
      int end = 0;
      if (sscanf(key + len, "%d:%d%n", lin, col, &end) == 2 && key[len + end] == 0)
      {
        *name = names[i];
        return 1;
      }
    }
  }
  return 0;
}

static void androidTableReplayStoredCells(Ihandle* ih)
{
  int l, c, i, pass, count, n = 0;
  const char* name;
  char** keys;
  char* key;
  char* v;

  for (c = 1; c <= ih->data->num_col; c++)
  {
    v = iupAttribGetId2(ih, "BGCOLOR", 0, c);
    if (v) androidTableApplyBgColor(ih, 0, c, v);
    v = iupAttribGetId2(ih, "FGCOLOR", 0, c);
    if (v) androidTableApplyFgColor(ih, 0, c, v);
    v = iupAttribGetId2(ih, "FONT", 0, c);
    if (v) androidTableApplyFont(ih, 0, c, v);
  }

  count = iupTableCount(ih->attrib);
  keys = (char**)malloc((count + 1) * sizeof(char*));
  for (key = iupTableFirst(ih->attrib); key; key = iupTableNext(ih->attrib))
  {
    if (androidTableParseCellKey(key, &name, &l, &c) && l >= 1 && l <= ih->data->num_lin && c >= 0 && c <= ih->data->num_col)
      keys[n++] = iupStrDup(key);
  }

  for (pass = 0; pass < 2; pass++)
  {
    for (i = 0; i < n; i++)
    {
      androidTableParseCellKey(keys[i], &name, &l, &c);
      if ((c == 0) != (pass == 0))
        continue;
      v = iupAttribGet(ih, keys[i]);
      if (!v)
        continue;
      if (name[0] == 0)
      {
        if (c > 0) iupdrvTableSetCellValue(ih, l, c, v);
      }
      else if (name[0] == 'B')
        androidTableApplyBgColor(ih, l, c, v);
      else if (name[0] == 'F' && name[1] == 'G')
        androidTableApplyFgColor(ih, l, c, v);
      else if (name[0] == 'F')
        androidTableApplyFont(ih, l, c, v);
      else if (c > 0 && ih->data->show_image)
        iupdrvTableSetCellImage(ih, l, c, v);
    }
  }

  for (i = 0; i < n; i++)
    free(keys[i]);
  free(keys);
}

static int androidTableMapMethod(Ihandle* ih)
{
  JNIEnv* env = iupAndroid_GetEnvThreadSafe();
  jclass cls = androidTableFindClass(env);
  jmethodID m = (*env)->GetStaticMethodID(env, cls, "createTable", "(J)Landroid/view/View;");
  jobject widget = (*env)->CallStaticObjectMethod(env, cls, m, (jlong)(intptr_t)ih);
  iupAndroid_CheckException(env, "IupTableHelper.createTable");
  (*env)->DeleteLocalRef(env, cls);
  if (!widget) return IUP_ERROR;

  ih->handle = (*env)->NewGlobalRef(env, widget);
  (*env)->DeleteLocalRef(env, widget);

  int num_col = ih->data->num_col;
  int num_lin = ih->data->num_lin;
  if (iupAttribGetBoolean(ih, "VIRTUALMODE")) androidTableCallBool(ih, "setVirtualMode", 1);
  if (num_col > 0) iupdrvTableSetNumCol(ih, num_col);
  if (num_lin > 0) iupdrvTableSetNumLin(ih, num_lin);
  androidTableReplayStoredColumns(ih);

  char* v = iupAttribGet(ih, "SHOWGRID");
  if (v) iupdrvTableSetShowGrid(ih, iupStrBoolean(v));

  androidTableApplyImageFlags(ih);

  v = iupAttribGet(ih, "EDITABLE");
  if (v) androidTableSetEditableAttrib(ih, v);

  if (ih->data->sortable) androidTableCallBool(ih, "setSortable", 1);
  if (ih->data->user_resize) androidTableCallBool(ih, "setUserResize", 1);
  if (ih->data->allow_reorder) androidTableCallBool(ih, "setAllowReorder", 1);
  if (ih->data->show_dragdrop) androidTableCallBool(ih, "setShowDragDrop", 1);
  v = iupAttribGet(ih, "FOCUSFEEDBACK");
  if (v) androidTableCallBool(ih, "setFocusRect", iupStrBoolean(v));
  androidTableCallBool(ih, "setStretchLast", ih->data->stretch_last);

  v = iupAttribGet(ih, "BGCOLOR");
  if (v) androidTableSetBgColorAttrib(ih, v);
  v = iupAttribGet(ih, "FGCOLOR");
  if (v) androidTableSetFgColorAttrib(ih, v);
  v = iupAttribGet(ih, "ALTERNATEROWS");
  if (v) androidTableSetAlternateRowsAttrib(ih, v);

  androidTableReplayStoredCells(ih);

  v = iupAttribGet(ih, "FOCUSCELL");
  if (v)
  {
    int l, c;
    if (iupStrToIntInt(v, &l, &c, ':') == 2)
      iupdrvTableSetFocusCell(ih, l, c);
  }

  {
    jclass cls2 = androidTableFindClass(env);
    m = (*env)->GetStaticMethodID(env, cls2, "autoSizeColumns", "(Landroid/view/View;)V");
    (*env)->CallStaticVoidMethod(env, cls2, m, ih->handle);
    iupAndroid_CheckException(env, "IupTableHelper.autoSizeColumns");
    (*env)->DeleteLocalRef(env, cls2);
  }

  iupAndroid_AddWidgetToParent(env, ih);
  return IUP_NOERROR;
}

IUP_SDK_API void iupdrvTableInitClass(Iclass* ic)
{
  ic->Map = androidTableMapMethod;
  ic->UnMap = iupdrvBaseUnMapMethod;

  iupClassRegisterAttributeId(ic, "ALIGNMENT", NULL, androidTableSetAlignmentIdAttrib, IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "ALTERNATEROWS", NULL, androidTableSetAlternateRowsAttrib, IUPAF_SAMEASSYSTEM, "NO", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "EVENROWCOLOR", NULL, androidTableSetEvenRowColorAttrib, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ODDROWCOLOR", NULL, androidTableSetOddRowColorAttrib, NULL, NULL, IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "EDITABLE", NULL, androidTableSetEditableAttrib, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "EDITABLE", NULL, androidTableSetEditableIdAttrib, IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "SORTABLE", androidTableGetSortableAttrib, androidTableSetSortableAttrib, NULL, NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "USERRESIZE", androidTableGetUserResizeAttrib, androidTableSetUserResizeAttrib, NULL, NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ALLOWREORDER", androidTableGetAllowReorderAttrib, androidTableSetAllowReorderAttrib, NULL, NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "VIRTUALMODE", NULL, androidTableSetVirtualModeAttrib, IUPAF_SAMEASSYSTEM, "NO", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FOCUSFEEDBACK", NULL, androidTableSetFocusRectAttrib, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SELECTIONMODE", NULL, androidTableSetSelectionModeAttrib, IUPAF_SAMEASSYSTEM, "SINGLE", IUPAF_NO_INHERIT);
}
