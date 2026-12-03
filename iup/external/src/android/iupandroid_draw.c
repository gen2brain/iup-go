/** \file
 * \brief Draw Functions
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdlib.h>
#include <stdio.h>
#include <math.h>
#include <string.h>
#include <stdint.h>

#include <jni.h>
#include <android/bitmap.h>
#include <android/log.h>

#include "iup.h"

#include "iup_attrib.h"
#include "iup_class.h"
#include "iup_str.h"
#include "iup_object.h"
#include "iup_image.h"
#include "iup_drvdraw.h"
#include "iup_drvfont.h"
#include "iup_drvinfo.h"
#include "iup_draw.h"

#include "iupandroid_drv.h"
#include "iupandroid_jnimacros.h"


IUPJNI_DECLARE_CLASS_STATIC(IupCanvasHelper);

typedef struct _IdrawLayer {
  int clip_x1, clip_y1, clip_x2, clip_y2;
  int clipped;
  struct _IdrawLayer* next;
} IdrawLayer;

struct _IdrawCanvas
{
  Ihandle* ih;
  jobject view;
  int w, h;
  int clip_x1, clip_y1, clip_x2, clip_y2;
  int clipped;
  IdrawLayer* layers;
};

static int androidPackColor(long color)
{
  unsigned int a = iupDrawAlpha(color);
  unsigned int r = iupDrawRed(color);
  unsigned int g = iupDrawGreen(color);
  unsigned int b = iupDrawBlue(color);
  return (int)((a << 24) | (r << 16) | (g << 8) | b);
}

static jclass androidDrawFindHelper(JNIEnv* jni_env)
{
  return IUPJNI_FindClass(IupCanvasHelper, jni_env, "io/github/gen2brain/iupgo/IupCanvasHelper");
}

static jintArray androidDrawGradientColors(JNIEnv* jni_env, const long* colors, int count)
{
  jint packed[IUP_GRADIENT_MAX_STOPS];
  jintArray arr = (*jni_env)->NewIntArray(jni_env, count);
  int i;
  for (i = 0; i < count; i++)
    packed[i] = (jint)androidPackColor(colors[i]);
  (*jni_env)->SetIntArrayRegion(jni_env, arr, 0, count, packed);
  return arr;
}

IUP_SDK_API IdrawCanvas* iupdrvDrawCreateCanvas(Ihandle* ih)
{
  IdrawCanvas* dc = calloc(1, sizeof(IdrawCanvas));
  dc->ih = ih;
  dc->clipped = 0;

  dc->view = (jobject)iupAttribGet(ih, "_IUP_PRINT_CONTEXT");
  if (dc->view)
  {
    dc->w = iupAttribGetInt(ih, "_IUP_PRINT_WIDTH");
    dc->h = iupAttribGetInt(ih, "_IUP_PRINT_HEIGHT");
    iupAttribSet(ih, "DRAWDRIVER", "ANDROID");
    return dc;
  }

  dc->view = (jobject)ih->handle;
  dc->w = ih->currentwidth;
  dc->h = ih->currentheight;

  if (ih->handle)
  {
    JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
    jclass java_class = androidDrawFindHelper(jni_env);
    jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "ensureBackBuffer", "(Lio/github/gen2brain/iupgo/IupAndroidCanvas;)V");
    (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, ih->handle);
    iupAndroid_CheckException(jni_env, "IupCanvasHelper.ensureBackBuffer");
    (*jni_env)->DeleteLocalRef(jni_env, java_class);
  }

  iupAttribSet(ih, "DRAWDRIVER", "ANDROID");
  return dc;
}

IUP_SDK_API int iupdrvDrawBeginLayer(IdrawCanvas* dc, int alpha)
{
  IdrawLayer* layer;
  if (!dc) return 0;
  layer = (IdrawLayer*)malloc(sizeof(IdrawLayer));
  if (!layer) return 0;

  layer->clip_x1 = dc->clip_x1;
  layer->clip_y1 = dc->clip_y1;
  layer->clip_x2 = dc->clip_x2;
  layer->clip_y2 = dc->clip_y2;
  layer->clipped = dc->clipped;
  layer->next = dc->layers;
  dc->layers = layer;

  dc->clip_x1 = 0;
  dc->clip_y1 = 0;
  dc->clip_x2 = 0;
  dc->clip_y2 = 0;
  dc->clipped = 0;

  if (dc->view)
  {
    JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
    jclass java_class = androidDrawFindHelper(jni_env);
    jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "beginLayer", "(Lio/github/gen2brain/iupgo/IupAndroidCanvas;I)V");
    if (!method_id)
    {
      iupAndroid_CheckException(jni_env, "IupCanvasHelper");
      (*jni_env)->DeleteLocalRef(jni_env, java_class);
      return 1;
    }
    (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, dc->view, (jint)alpha);
    iupAndroid_CheckException(jni_env, "IupCanvasHelper.beginLayer");
    (*jni_env)->DeleteLocalRef(jni_env, java_class);
  }
  return 1;
}

IUP_SDK_API void iupdrvDrawEndLayer(IdrawCanvas* dc, int alpha)
{
  IdrawLayer* layer;
  (void)alpha;
  if (!dc || !dc->layers) return;
  layer = dc->layers;

  if (dc->view)
  {
    JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
    jclass java_class = androidDrawFindHelper(jni_env);
    jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "endLayer", "(Lio/github/gen2brain/iupgo/IupAndroidCanvas;)V");
    if (method_id)
      (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, dc->view);
    iupAndroid_CheckException(jni_env, "IupCanvasHelper.endLayer");
    (*jni_env)->DeleteLocalRef(jni_env, java_class);
  }

  dc->clip_x1 = layer->clip_x1;
  dc->clip_y1 = layer->clip_y1;
  dc->clip_x2 = layer->clip_x2;
  dc->clip_y2 = layer->clip_y2;
  dc->clipped = layer->clipped;
  dc->layers = layer->next;
  free(layer);
}

IUP_SDK_API void iupdrvDrawKillCanvas(IdrawCanvas* dc)
{
  if (!dc) return;
  while (dc->layers)
    iupdrvDrawEndLayer(dc, 255);
  free(dc);
}

IUP_SDK_API void iupdrvDrawSetTransform(IdrawCanvas* dc, const IupDrawMatrix* matrix)
{
  JNIEnv* jni_env;
  jclass java_class;
  jmethodID method_id;
  if (!dc || !dc->view) return;
  jni_env = iupAndroid_GetEnvThreadSafe();
  java_class = androidDrawFindHelper(jni_env);
  method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "setTransform", "(Lio/github/gen2brain/iupgo/IupAndroidCanvas;FFFFFF)V");
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, dc->view,
                                   (jfloat)matrix->a, (jfloat)matrix->b, (jfloat)matrix->c,
                                   (jfloat)matrix->d, (jfloat)matrix->e, (jfloat)matrix->f);
  iupAndroid_CheckException(jni_env, "IupCanvasHelper.setTransform");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
}

IUP_SDK_API void iupdrvDrawFlush(IdrawCanvas* dc)
{
  if (!dc || !dc->ih || !dc->view) return;
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = androidDrawFindHelper(jni_env);
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "flush", "(Lio/github/gen2brain/iupgo/IupAndroidCanvas;)V");
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, dc->view);
  iupAndroid_CheckException(jni_env, "IupCanvasHelper.flush");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
}

IUP_SDK_API void iupdrvDrawGetSize(IdrawCanvas* dc, int* w, int* h)
{
  if (w) *w = dc ? dc->w : 0;
  if (h) *h = dc ? dc->h : 0;
}

static void androidDrawSetStroke(IdrawCanvas* dc, int style)
{
  IupDrawStroke stroke;
  JNIEnv* jni_env;
  jclass java_class;
  jmethodID method_id;
  jfloatArray arr = NULL;

  if (!dc || !dc->view) return;

  iupDrawGetStroke(dc->ih, style, &stroke);

  jni_env = iupAndroid_GetEnvThreadSafe();
  java_class = androidDrawFindHelper(jni_env);
  method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "setStroke", "(II[FF)V");
  if (!method_id)
  {
    iupAndroid_CheckException(jni_env, "IupCanvasHelper.setStroke");
    (*jni_env)->DeleteLocalRef(jni_env, java_class);
    return;
  }

  if (stroke.dash_count > 0)
  {
    jfloat lengths[IUP_DRAW_MAX_DASHES];
    int i;
    for (i = 0; i < stroke.dash_count; i++)
      lengths[i] = (jfloat)stroke.dashes[i];
    arr = (*jni_env)->NewFloatArray(jni_env, stroke.dash_count);
    if (arr)
      (*jni_env)->SetFloatArrayRegion(jni_env, arr, 0, stroke.dash_count, lengths);
  }

  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, (jint)stroke.cap, (jint)stroke.join, arr, (jfloat)stroke.dash_offset);
  iupAndroid_CheckException(jni_env, "IupCanvasHelper.setStroke");
  if (arr) (*jni_env)->DeleteLocalRef(jni_env, arr);
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
}

static void androidDrawRect(IdrawCanvas* dc, const char* method_name, int x1, int y1, int x2, int y2, long color, int style, int width)
{
  if (!dc || !dc->view) return;
  androidDrawSetStroke(dc, style);
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = androidDrawFindHelper(jni_env);
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, method_name, "(Lio/github/gen2brain/iupgo/IupAndroidCanvas;IIIIIII)V");
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, dc->view, (jint)x1, (jint)y1, (jint)x2, (jint)y2, (jint)androidPackColor(color), (jint)style, (jint)width);
  iupAndroid_CheckException(jni_env, method_name);
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
}

IUP_SDK_API void iupdrvDrawLine(IdrawCanvas* dc, int x1, int y1, int x2, int y2, long color, int style, int line_width)
{
  androidDrawRect(dc, "drawLine", x1, y1, x2, y2, color, style, line_width);
}

IUP_SDK_API void iupdrvDrawRectangle(IdrawCanvas* dc, int x1, int y1, int x2, int y2, long color, int style, int line_width)
{
  androidDrawRect(dc, "drawRectangle", x1, y1, x2, y2, color, style, line_width);
}

IUP_SDK_API void iupdrvDrawEllipse(IdrawCanvas* dc, int x1, int y1, int x2, int y2, long color, int style, int line_width)
{
  androidDrawRect(dc, "drawEllipse", x1, y1, x2, y2, color, style, line_width);
}

IUP_SDK_API void iupdrvDrawArc(IdrawCanvas* dc, int x1, int y1, int x2, int y2, double a1, double a2, long color, int style, int line_width)
{
  if (!dc || !dc->view) return;
  androidDrawSetStroke(dc, style);
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = androidDrawFindHelper(jni_env);
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "drawArc", "(Lio/github/gen2brain/iupgo/IupAndroidCanvas;IIIIFFIII)V");

  float start, sweep;

  while (a2 < a1)
    a2 += 360;
  start = (float)a1;
  sweep = (float)(a2 - a1);

  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, dc->view, (jint)x1, (jint)y1, (jint)x2, (jint)y2, (jfloat)start, (jfloat)sweep, (jint)androidPackColor(color), (jint)style, (jint)line_width);
  iupAndroid_CheckException(jni_env, "IupCanvasHelper.drawArc");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
}

IUP_SDK_API void iupdrvDrawPolygon(IdrawCanvas* dc, int* points, int count, long color, int style, int line_width)
{
  if (!dc || !dc->view || count <= 0) return;
  androidDrawSetStroke(dc, style);
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = androidDrawFindHelper(jni_env);
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "drawPolygon", "(Lio/github/gen2brain/iupgo/IupAndroidCanvas;[IIII)V");

  jintArray arr = (*jni_env)->NewIntArray(jni_env, count * 2);
  (*jni_env)->SetIntArrayRegion(jni_env, arr, 0, count * 2, (const jint*)points);
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, dc->view, arr, (jint)androidPackColor(color), (jint)style, (jint)line_width);
  iupAndroid_CheckException(jni_env, "IupCanvasHelper.drawPolygon");
  (*jni_env)->DeleteLocalRef(jni_env, arr);
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
}

IUP_SDK_API void iupdrvDrawPixel(IdrawCanvas* dc, int x, int y, long color)
{
  if (!dc || !dc->view) return;
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = androidDrawFindHelper(jni_env);
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "drawPixel", "(Lio/github/gen2brain/iupgo/IupAndroidCanvas;III)V");
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, dc->view, (jint)x, (jint)y, (jint)androidPackColor(color));
  iupAndroid_CheckException(jni_env, "IupCanvasHelper.drawPixel");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
}

IUP_SDK_API void iupdrvDrawRoundedRectangle(IdrawCanvas* dc, int x1, int y1, int x2, int y2, int corner_radius, long color, int style, int line_width)
{
  if (!dc || !dc->view) return;
  androidDrawSetStroke(dc, style);
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = androidDrawFindHelper(jni_env);
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "drawRoundedRectangle", "(Lio/github/gen2brain/iupgo/IupAndroidCanvas;IIIIIIII)V");
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, dc->view, (jint)x1, (jint)y1, (jint)x2, (jint)y2, (jint)corner_radius, (jint)androidPackColor(color), (jint)style, (jint)line_width);
  iupAndroid_CheckException(jni_env, "IupCanvasHelper.drawRoundedRectangle");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
}

IUP_SDK_API void iupdrvDrawBezier(IdrawCanvas* dc, int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, long color, int style, int line_width)
{
  if (!dc || !dc->view) return;
  androidDrawSetStroke(dc, style);
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = androidDrawFindHelper(jni_env);
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "drawBezier", "(Lio/github/gen2brain/iupgo/IupAndroidCanvas;IIIIIIIIIII)V");
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, dc->view, (jint)x1, (jint)y1, (jint)x2, (jint)y2, (jint)x3, (jint)y3, (jint)x4, (jint)y4, (jint)androidPackColor(color), (jint)style, (jint)line_width);
  iupAndroid_CheckException(jni_env, "IupCanvasHelper.drawBezier");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
}

IUP_SDK_API void iupdrvDrawQuadraticBezier(IdrawCanvas* dc, int x1, int y1, int x2, int y2, int x3, int y3, long color, int style, int line_width)
{
  if (!dc || !dc->view) return;
  androidDrawSetStroke(dc, style);
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = androidDrawFindHelper(jni_env);
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "drawQuadraticBezier", "(Lio/github/gen2brain/iupgo/IupAndroidCanvas;IIIIIIIII)V");
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, dc->view, (jint)x1, (jint)y1, (jint)x2, (jint)y2, (jint)x3, (jint)y3, (jint)androidPackColor(color), (jint)style, (jint)line_width);
  iupAndroid_CheckException(jni_env, "IupCanvasHelper.drawQuadraticBezier");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
}

IUP_SDK_API void iupdrvDrawLinearGradient(IdrawCanvas* dc, int x1, int y1, int x2, int y2, double angle, const long* colors, const float* offsets, int count)
{
  if (!dc || !dc->view) return;
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = androidDrawFindHelper(jni_env);
  jintArray jcolors = androidDrawGradientColors(jni_env, colors, count);
  jfloatArray joffsets = (*jni_env)->NewFloatArray(jni_env, count);
  (*jni_env)->SetFloatArrayRegion(jni_env, joffsets, 0, count, offsets);

  double rad = -angle * M_PI / 180.0;
  double w = (double)(x2 - x1);
  double h = (double)(y2 - y1);
  int sx = (int)(x1 + w / 2.0 - (w * cos(rad)) / 2.0);
  int sy = (int)(y1 + h / 2.0 - (h * sin(rad)) / 2.0);
  int ex = (int)(x1 + w / 2.0 + (w * cos(rad)) / 2.0);
  int ey = (int)(y1 + h / 2.0 + (h * sin(rad)) / 2.0);

  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "drawLinearGradient", "(Lio/github/gen2brain/iupgo/IupAndroidCanvas;IIIIIIII[I[F)V");
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, dc->view, (jint)x1, (jint)y1, (jint)x2, (jint)y2, (jint)sx, (jint)sy, (jint)ex, (jint)ey, jcolors, joffsets);
  iupAndroid_CheckException(jni_env, "IupCanvasHelper.drawLinearGradient");
  (*jni_env)->DeleteLocalRef(jni_env, jcolors);
  (*jni_env)->DeleteLocalRef(jni_env, joffsets);
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
}

IUP_SDK_API void iupdrvDrawRadialGradient(IdrawCanvas* dc, int cx, int cy, int radius, const long* colors, const float* offsets, int count)
{
  if (!dc || !dc->view) return;
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = androidDrawFindHelper(jni_env);
  jintArray jcolors = androidDrawGradientColors(jni_env, colors, count);
  jfloatArray joffsets = (*jni_env)->NewFloatArray(jni_env, count);
  (*jni_env)->SetFloatArrayRegion(jni_env, joffsets, 0, count, offsets);
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "drawRadialGradient", "(Lio/github/gen2brain/iupgo/IupAndroidCanvas;III[I[F)V");
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, dc->view, (jint)cx, (jint)cy, (jint)radius, jcolors, joffsets);
  iupAndroid_CheckException(jni_env, "IupCanvasHelper.drawRadialGradient");
  (*jni_env)->DeleteLocalRef(jni_env, jcolors);
  (*jni_env)->DeleteLocalRef(jni_env, joffsets);
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
}

IUP_SDK_API void iupdrvDrawText(IdrawCanvas* dc, const char* text, int len, int x, int y, int w, int h, long color, const char* font, int flags, double text_orientation)
{
  char* text_buffer = NULL;

  if (!dc || !dc->view || !text) return;

  if (len >= 0)
  {
    text_buffer = (char*)malloc(len + 1);
    if (!text_buffer) return;
    memcpy(text_buffer, text, len);
    text_buffer[len] = 0;
    text = text_buffer;
  }

  char typeface[1024] = "";
  const char* family = NULL;
  int size = 0, is_bold = 0, is_italic = 0, is_underline = 0, is_strikeout = 0;
  if (font && font[0])
  {
    iupGetFontInfo(font, typeface, sizeof(typeface), &size, &is_bold, &is_italic, &is_underline, &is_strikeout);
    if (size < 0) size = -iupAndroid_DpToPx(-size);
    family = iupFontGetAndroidName(typeface);
    if (!family) family = typeface;
  }

  int style = 0;
  if (is_bold && is_italic) style = 3;
  else if (is_bold)         style = 1;
  else if (is_italic)       style = 2;

  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = androidDrawFindHelper(jni_env);
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "drawText",
    "(Lio/github/gen2brain/iupgo/IupAndroidCanvas;Ljava/lang/String;IIIIIIFLjava/lang/String;IIZZ)V");

  jstring j_text = iupAndroid_NewStringUTF(jni_env, text);
  jstring j_family = (family && family[0]) ? iupAndroid_NewStringUTF(jni_env, family) : NULL;
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id,
    dc->view, j_text,
    (jint)x, (jint)y, (jint)w, (jint)h,
    (jint)androidPackColor(color), (jint)flags, (jfloat)text_orientation,
    j_family, (jint)style, (jint)size,
    (jboolean)(is_underline ? 1 : 0), (jboolean)(is_strikeout ? 1 : 0));

  free(text_buffer);
  iupAndroid_CheckException(jni_env, "IupCanvasHelper.drawText");
  (*jni_env)->DeleteLocalRef(jni_env, j_text);
  if (j_family) (*jni_env)->DeleteLocalRef(jni_env, j_family);
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
}

IUP_SDK_API int iupdrvDrawBitmap(IdrawCanvas* dc, const unsigned char* data, int width, int height, int stride, int x, int y, int w, int h, int quality)
{
  JNIEnv* jni_env;
  jclass java_class;
  jmethodID method_id;
  jintArray pixels;
  jint* buf;
  int xx, yy;

  if (!dc || !dc->view || width <= 0 || height <= 0)
    return 0;

  buf = (jint*)malloc((size_t)width * height * sizeof(jint));
  if (!buf)
    return 0;

  for (yy = 0; yy < height; yy++)
  {
    const unsigned char* sp = data + (size_t)yy * stride;
    jint* dp = buf + (size_t)yy * width;
    for (xx = 0; xx < width; xx++, sp += 4)
      dp[xx] = (jint)(0xFF000000u | ((unsigned int)sp[2] << 16) | ((unsigned int)sp[1] << 8) | sp[0]);
  }

  jni_env = iupAndroid_GetEnvThreadSafe();
  pixels = (*jni_env)->NewIntArray(jni_env, width * height);
  if (!pixels)
  {
    free(buf);
    return 0;
  }
  (*jni_env)->SetIntArrayRegion(jni_env, pixels, 0, width * height, buf);
  free(buf);

  java_class = androidDrawFindHelper(jni_env);
  method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "drawPixels", "(Lio/github/gen2brain/iupgo/IupAndroidCanvas;[IIIIIIIZ)V");
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, dc->view, pixels, (jint)width, (jint)height,
                                   (jint)x, (jint)y, (jint)w, (jint)h, (jboolean)(quality != IUP_DRAW_IMAGE_NEAREST));
  iupAndroid_CheckException(jni_env, "IupCanvasHelper.drawPixels");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
  (*jni_env)->DeleteLocalRef(jni_env, pixels);
  return 1;
}

IUP_SDK_API void iupdrvDrawImage(IdrawCanvas* dc, const char* name, int make_inactive, const char* bgcolor, long tint, int opacity, int x, int y, int w, int h, int sx, int sy, int sw, int sh, int quality)
{
  if (!dc || !dc->view) return;

  jobject java_bitmap = (jobject)iupImageGetImageTint(name, dc->ih, make_inactive, bgcolor, tint);
  if (!java_bitmap) return;

  int bpp, img_w, img_h;
  iupdrvImageGetInfo(java_bitmap, &img_w, &img_h, &bpp);

  if (sw <= 0 || sh <= 0)
  {
    sx = 0;
    sy = 0;
    sw = img_w;
    sh = img_h;
  }
  if (w <= 0) w = iupRound(sw / iupImageGetPixelScale(iupImageGetImageFromName(name)));
  if (h <= 0) h = iupRound(sh / iupImageGetPixelScale(iupImageGetImageFromName(name)));

  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = androidDrawFindHelper(jni_env);
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "drawBitmap", "(Lio/github/gen2brain/iupgo/IupAndroidCanvas;Landroid/graphics/Bitmap;IIIIIIIIZI)V");
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, dc->view, java_bitmap, (jint)x, (jint)y, (jint)w, (jint)h,
                                   (jint)sx, (jint)sy, (jint)sw, (jint)sh, (jboolean)(quality != IUP_DRAW_IMAGE_NEAREST), (jint)opacity);
  iupAndroid_CheckException(jni_env, "IupCanvasHelper.drawBitmap");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
}

IUP_SDK_API void iupdrvDrawSetClipRect(IdrawCanvas* dc, int x1, int y1, int x2, int y2)
{
  if (!dc || !dc->view) return;
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = androidDrawFindHelper(jni_env);
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "setClipRect", "(Lio/github/gen2brain/iupgo/IupAndroidCanvas;IIII)V");
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, dc->view, (jint)x1, (jint)y1, (jint)x2, (jint)y2);
  iupAndroid_CheckException(jni_env, "IupCanvasHelper.setClipRect");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);

  dc->clip_x1 = x1;
  dc->clip_y1 = y1;
  dc->clip_x2 = x2;
  dc->clip_y2 = y2;
  dc->clipped = 1;
}

IUP_SDK_API void iupdrvDrawSetClipRoundedRect(IdrawCanvas* dc, int x1, int y1, int x2, int y2, int corner_radius)
{
  if (!dc || !dc->view) return;
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = androidDrawFindHelper(jni_env);
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "setClipRoundedRect", "(Lio/github/gen2brain/iupgo/IupAndroidCanvas;IIIII)V");
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, dc->view, (jint)x1, (jint)y1, (jint)x2, (jint)y2, (jint)corner_radius);
  iupAndroid_CheckException(jni_env, "IupCanvasHelper.setClipRoundedRect");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);

  dc->clip_x1 = x1;
  dc->clip_y1 = y1;
  dc->clip_x2 = x2;
  dc->clip_y2 = y2;
  dc->clipped = 1;
}

IUP_SDK_API void iupdrvDrawResetClip(IdrawCanvas* dc)
{
  if (!dc) return;
  dc->clip_x1 = 0;
  dc->clip_y1 = 0;
  dc->clip_x2 = 0;
  dc->clip_y2 = 0;
  if (!dc->view || !dc->clipped) return;
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = androidDrawFindHelper(jni_env);
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "resetClip", "(Lio/github/gen2brain/iupgo/IupAndroidCanvas;)V");
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, dc->view);
  iupAndroid_CheckException(jni_env, "IupCanvasHelper.resetClip");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);

  dc->clipped = 0;
}

IUP_SDK_API void iupdrvDrawGetClipRect(IdrawCanvas* dc, int* x1, int* y1, int* x2, int* y2)
{
  if (!dc) return;
  if (x1) *x1 = dc->clip_x1;
  if (y1) *y1 = dc->clip_y1;
  if (x2) *x2 = dc->clip_x2;
  if (y2) *y2 = dc->clip_y2;
}

IUP_SDK_API void iupdrvDrawSelectRect(IdrawCanvas* dc, int x1, int y1, int x2, int y2)
{
  long blue = iupDrawColor(33, 150, 243, 96);
  iupdrvDrawRectangle(dc, x1, y1, x2, y2, blue, IUP_DRAW_FILL, 1);
}

IUP_SDK_API void iupdrvDrawFocusRect(IdrawCanvas* dc, int x1, int y1, int x2, int y2)
{
  long color = iupDrawColor(0, 0, 0, 255);
  iupdrvDrawRectangle(dc, x1, y1, x2, y2, color, IUP_DRAW_STROKE_DOT, 1);
}

static int androidDrawReadBackBuffer(jobject canvas_view, unsigned char* data, int w, int h)
{
  if (canvas_view == NULL || data == NULL || w <= 0 || h <= 0) return 0;

  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = androidDrawFindHelper(jni_env);
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "getBackBufferSnapshot", "(Lio/github/gen2brain/iupgo/IupAndroidCanvas;II)Landroid/graphics/Bitmap;");
  jobject bitmap = (*jni_env)->CallStaticObjectMethod(jni_env, java_class, method_id, canvas_view, (jint)w, (jint)h);
  iupAndroid_CheckException(jni_env, "IupCanvasHelper.getBackBufferSnapshot");
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
  if (bitmap == NULL) return 0;

  unsigned char* pixels = NULL;
  if (AndroidBitmap_lockPixels(jni_env, bitmap, (void**)&pixels) < 0)
  {
    (*jni_env)->DeleteLocalRef(jni_env, bitmap);
    return 0;
  }

  AndroidBitmapInfo info;
  AndroidBitmap_getInfo(jni_env, bitmap, &info);
  int line_size = w * 4;
  for (int y = 0; y < h; y++)
    memcpy(data + y * line_size, pixels + y * info.stride, line_size);

  AndroidBitmap_unlockPixels(jni_env, bitmap);
  (*jni_env)->DeleteLocalRef(jni_env, bitmap);
  return 1;
}

IUP_SDK_API int iupdrvDrawGetImageData(IdrawCanvas* dc, unsigned char* data)
{
  if (!dc || !dc->ih || !dc->view) return 0;
  return androidDrawReadBackBuffer((jobject)dc->view, data, dc->w, dc->h);
}

IUP_SDK_API int iupdrvCanvasGetImageData(Ihandle* ih, unsigned char* data, int w, int h)
{
  if (!ih || !ih->handle) return 0;
  return androidDrawReadBackBuffer((jobject)ih->handle, data, w, h);
}

static jfloatArray androidDrawPathSegmentsToArray(JNIEnv* jni_env, const IupPathSeg* segs, int count)
{
  jfloatArray arr = (*jni_env)->NewFloatArray(jni_env, count * 9);
  jfloat* buf = (jfloat*)malloc((size_t)count * 9 * sizeof(jfloat));
  int i;
  for (i = 0; i < count; i++)
  {
    int base = i * 9;
    buf[base + 0] = (jfloat)segs[i].op;
    buf[base + 1] = (jfloat)segs[i].x1;
    buf[base + 2] = (jfloat)segs[i].y1;
    buf[base + 3] = (jfloat)segs[i].x2;
    buf[base + 4] = (jfloat)segs[i].y2;
    buf[base + 5] = (jfloat)segs[i].x3;
    buf[base + 6] = (jfloat)segs[i].y3;
    if (segs[i].op == IUP_PATHSEG_ARC_TO)
    {
      double a1 = fmod(segs[i].a1, 360.0), span = segs[i].a2 - segs[i].a1;
      while (span < 0) span += 360.0;
      while (span > 360.0) span -= 360.0;
      buf[base + 7] = (jfloat)a1;
      buf[base + 8] = (jfloat)(a1 + span);
    }
    else
    {
      buf[base + 7] = 0;
      buf[base + 8] = 0;
    }
  }
  (*jni_env)->SetFloatArrayRegion(jni_env, arr, 0, count * 9, buf);
  free(buf);
  return arr;
}

IUP_SDK_API void iupdrvDrawPathFill(IdrawCanvas* dc, const IupPathSeg* segs, int count, const IupDrawSource* src, int rule)
{
  if (!dc || !dc->view || !segs || count <= 0) return;
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = androidDrawFindHelper(jni_env);

  if (src->type == IUP_SOURCE_SOLID)
  {
    jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "drawPathFill",
      "(Lio/github/gen2brain/iupgo/IupAndroidCanvas;[FIII)V");
    if (!method_id)
    {
      iupAndroid_CheckException(jni_env, "IupCanvasHelper");
      (*jni_env)->DeleteLocalRef(jni_env, java_class);
      return;
    }
    jfloatArray arr = androidDrawPathSegmentsToArray(jni_env, segs, count);
    (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, dc->view, arr, (jint)androidPackColor(src->color), (jint)count, (jint)rule);
    iupAndroid_CheckException(jni_env, "IupCanvasHelper.drawPathFill");
    (*jni_env)->DeleteLocalRef(jni_env, arr);
  }
  else
  {
    jintArray jcolors = androidDrawGradientColors(jni_env, src->colors, src->count);
    jfloatArray joffsets = (*jni_env)->NewFloatArray(jni_env, src->count);
    (*jni_env)->SetFloatArrayRegion(jni_env, joffsets, 0, src->count, src->offsets);

    if (src->type == IUP_SOURCE_LINEAR_GRADIENT)
    {
      double rad = -src->angle * M_PI / 180.0;
      double w = (double)(src->x2 - src->x1);
      double h = (double)(src->y2 - src->y1);
      int sx = (int)(src->x1 + w / 2.0 - (w * cos(rad)) / 2.0);
      int sy = (int)(src->y1 + h / 2.0 - (h * sin(rad)) / 2.0);
      int ex = (int)(src->x1 + w / 2.0 + (w * cos(rad)) / 2.0);
      int ey = (int)(src->y1 + h / 2.0 + (h * sin(rad)) / 2.0);

      jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "drawPathFillGradient",
        "(Lio/github/gen2brain/iupgo/IupAndroidCanvas;[FIIIIIIIIII[I[F)V");
      if (!method_id)
      {
        iupAndroid_CheckException(jni_env, "IupCanvasHelper");
        (*jni_env)->DeleteLocalRef(jni_env, java_class);
        return;
      }
      jfloatArray arr = androidDrawPathSegmentsToArray(jni_env, segs, count);
      (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, dc->view, arr, (jint)count, (jint)rule,
        (jint)sx, (jint)sy, (jint)ex, (jint)ey, (jint)src->cx, (jint)src->cy, (jint)src->radius,
        (jint)src->type, jcolors, joffsets);
      iupAndroid_CheckException(jni_env, "IupCanvasHelper.drawPathFillGradient");
      (*jni_env)->DeleteLocalRef(jni_env, arr);
    }
    else
    {
      jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "drawPathFillGradient",
        "(Lio/github/gen2brain/iupgo/IupAndroidCanvas;[FIIIIIIIIII[I[F)V");
      if (!method_id)
      {
        iupAndroid_CheckException(jni_env, "IupCanvasHelper");
        (*jni_env)->DeleteLocalRef(jni_env, java_class);
        return;
      }
      jfloatArray arr = androidDrawPathSegmentsToArray(jni_env, segs, count);
      (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, dc->view, arr, (jint)count, (jint)rule,
        (jint)0, (jint)0, (jint)0, (jint)0, (jint)src->cx, (jint)src->cy, (jint)src->radius,
        (jint)src->type, jcolors, joffsets);
      iupAndroid_CheckException(jni_env, "IupCanvasHelper.drawPathFillGradient");
      (*jni_env)->DeleteLocalRef(jni_env, arr);
    }
    (*jni_env)->DeleteLocalRef(jni_env, jcolors);
    (*jni_env)->DeleteLocalRef(jni_env, joffsets);
  }
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
}

IUP_SDK_API void iupdrvDrawPathStroke(IdrawCanvas* dc, const IupPathSeg* segs, int count, const IupDrawSource* src, int style, int line_width)
{
  if (!dc || !dc->view || !segs || count <= 0) return;
  androidDrawSetStroke(dc, style);
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = androidDrawFindHelper(jni_env);

  if (src->type == IUP_SOURCE_SOLID)
  {
    jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "drawPathStroke",
      "(Lio/github/gen2brain/iupgo/IupAndroidCanvas;[FIIII)V");
    if (!method_id)
    {
      iupAndroid_CheckException(jni_env, "IupCanvasHelper");
      (*jni_env)->DeleteLocalRef(jni_env, java_class);
      return;
    }
    jfloatArray arr = androidDrawPathSegmentsToArray(jni_env, segs, count);
    (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, dc->view, arr, (jint)androidPackColor(src->color), (jint)count, (jint)style, (jint)line_width);
    iupAndroid_CheckException(jni_env, "IupCanvasHelper.drawPathStroke");
    (*jni_env)->DeleteLocalRef(jni_env, arr);
  }
  else
  {
    jintArray jcolors = androidDrawGradientColors(jni_env, src->colors, src->count);
    jfloatArray joffsets = (*jni_env)->NewFloatArray(jni_env, src->count);
    (*jni_env)->SetFloatArrayRegion(jni_env, joffsets, 0, src->count, src->offsets);

    if (src->type == IUP_SOURCE_LINEAR_GRADIENT)
    {
      double rad = -src->angle * M_PI / 180.0;
      double w = (double)(src->x2 - src->x1);
      double h = (double)(src->y2 - src->y1);
      int sx = (int)(src->x1 + w / 2.0 - (w * cos(rad)) / 2.0);
      int sy = (int)(src->y1 + h / 2.0 - (h * sin(rad)) / 2.0);
      int ex = (int)(src->x1 + w / 2.0 + (w * cos(rad)) / 2.0);
      int ey = (int)(src->y1 + h / 2.0 + (h * sin(rad)) / 2.0);

      jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "drawPathStrokeGradient",
        "(Lio/github/gen2brain/iupgo/IupAndroidCanvas;[FIIIIIIIIIIII[I[F)V");
      if (!method_id)
      {
        iupAndroid_CheckException(jni_env, "IupCanvasHelper");
        (*jni_env)->DeleteLocalRef(jni_env, java_class);
        return;
      }
      jfloatArray arr = androidDrawPathSegmentsToArray(jni_env, segs, count);
      (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, dc->view, arr, (jint)androidPackColor(src->color), (jint)count, (jint)style, (jint)line_width,
        (jint)sx, (jint)sy, (jint)ex, (jint)ey, (jint)src->cx, (jint)src->cy, (jint)src->radius,
        (jint)src->type, jcolors, joffsets);
      iupAndroid_CheckException(jni_env, "IupCanvasHelper.drawPathStrokeGradient");
      (*jni_env)->DeleteLocalRef(jni_env, arr);
    }
    else
    {
      jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "drawPathStrokeGradient",
        "(Lio/github/gen2brain/iupgo/IupAndroidCanvas;[FIIIIIIIIIIII[I[F)V");
      if (!method_id)
      {
        iupAndroid_CheckException(jni_env, "IupCanvasHelper");
        (*jni_env)->DeleteLocalRef(jni_env, java_class);
        return;
      }
      jfloatArray arr = androidDrawPathSegmentsToArray(jni_env, segs, count);
      (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, dc->view, arr, (jint)androidPackColor(src->color), (jint)count, (jint)style, (jint)line_width,
        (jint)0, (jint)0, (jint)0, (jint)0, (jint)src->cx, (jint)src->cy, (jint)src->radius,
        (jint)src->type, jcolors, joffsets);
      iupAndroid_CheckException(jni_env, "IupCanvasHelper.drawPathStrokeGradient");
      (*jni_env)->DeleteLocalRef(jni_env, arr);
    }
    (*jni_env)->DeleteLocalRef(jni_env, jcolors);
    (*jni_env)->DeleteLocalRef(jni_env, joffsets);
  }
  (*jni_env)->DeleteLocalRef(jni_env, java_class);
}

IUP_SDK_API void iupdrvDrawSetClipPath(IdrawCanvas* dc, const IupPathSeg* segs, int count, int rule)
{
  if (!dc || !dc->view || !segs || count <= 0) return;
  JNIEnv* jni_env = iupAndroid_GetEnvThreadSafe();
  jclass java_class = androidDrawFindHelper(jni_env);
  jmethodID method_id = (*jni_env)->GetStaticMethodID(jni_env, java_class, "setClipPath", "(Lio/github/gen2brain/iupgo/IupAndroidCanvas;[FII)V");
  if (!method_id)
  {
    iupAndroid_CheckException(jni_env, "IupCanvasHelper");
    (*jni_env)->DeleteLocalRef(jni_env, java_class);
    return;
  }
  jfloatArray arr = androidDrawPathSegmentsToArray(jni_env, segs, count);
  (*jni_env)->CallStaticVoidMethod(jni_env, java_class, method_id, dc->view, arr, (jint)count, (jint)rule);
  iupAndroid_CheckException(jni_env, "IupCanvasHelper.setClipPath");
  (*jni_env)->DeleteLocalRef(jni_env, arr);
  (*jni_env)->DeleteLocalRef(jni_env, java_class);

  iupDrawPathGetBBox(segs, count, &dc->clip_x1, &dc->clip_y1, &dc->clip_x2, &dc->clip_y2);
  dc->clipped = 1;
}
